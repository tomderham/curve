/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once
#include <JuceHeader.h>
#include <functional>
#include <map>
#include <vector>

juce::PropertiesFile* getUserSettings();

#include "../Plugins/OutputInterfaceLoopbackNode.h"
#include "../Plugins/LoopbackCapture.h"
#include "MicrophonePermission.h"
#include "AppReplacement.h"
#include "SystemSleepManager.h"
#include "AudioInputNeed.h"
#include "AudioStallWatch.h"
#include "HealthCheckPacing.h"
#include "../AudioDiagnostics.h"
struct MacOSSleepWakeNotifierBase
{
    virtual ~MacOSSleepWakeNotifierBase() = default;
};
std::unique_ptr<MacOSSleepWakeNotifierBase> createMacOSSleepWakeNotifier (std::function<void(bool)> callback);

/** An output device as JUCE's CoreAudio device list names it (with "Name (2)" for duplicates),
    and its CoreAudio UID, which stays the same when devices are renamed or reconnected. */
struct MacOSOutputDevice
{
    juce::String name, uid;
    bool isDefault = false; // macOS's current output
};
std::vector<MacOSOutputDevice> getMacOSOutputDevices();

/** macOS's current output device, named as JUCE's CoreAudio device list names it. Empty if unknown. */
juce::String getMacOSDefaultOutputDeviceName();

/** The CoreAudio UID of the output device JUCE calls juceDeviceName. Empty if it isn't connected. */
juce::String getMacOSOutputDeviceUID (const juce::String& juceDeviceName);

/** See DefaultPresets.h. */
void loadDefaultPresetForOutputDevice (const juce::String& juceDeviceName);

struct MacOSDefaultOutputChangeNotifierBase
{
    virtual ~MacOSDefaultOutputChangeNotifierBase() = default;
};
/** Calls back on the message thread whenever macOS's output device changes. */
std::unique_ptr<MacOSDefaultOutputChangeNotifierBase> createMacOSDefaultOutputChangeNotifier (std::function<void()> callback);

class AudioResilienceManager : private juce::MultiTimer,
                               private juce::ChangeListener
{
public:
    using ConfigRestoredCallback = std::function<void()>;

    enum TimerIds
    {
        timerPeriodicHealthCheck = 1,
        timerDebouncedResilience = 2,
        timerWakeRecovery        = 3,
        timerStallWatch          = 4
    };

    /** What decides whether the input chosen is opened (see AudioInputNeed). */
    struct InputUse
    {
        std::function<bool()> isUsed, isRecording, isPlaying;

        /** With true, fades the output out, and holds the interface silent as it next starts;
            with false, fades it in. */
        std::function<void (bool)> holdOutput;
    };

    AudioResilienceManager(juce::AudioDeviceManager& dm, ConfigRestoredCallback callback = nullptr, InputUse inputUseIn = {})
        : deviceManager(dm), inputUse (std::move (inputUseIn)), onConfigRestored(callback)
    {
        deviceManager.addChangeListener(this);
        rememberInputChannels();

        if (auto* device = deviceManager.getCurrentAudioDevice())
        {
            lastDeviceName = device->getName();
            lastInputChannels = device->getActiveInputChannels();
            lastOutputChannels = device->getActiveOutputChannels();
            lastSampleRate = device->getCurrentSampleRate();
            lastBufferSize = device->getCurrentBufferSizeSamples();
        }

        healthCheck.unsettle (juce::Time::getMillisecondCounter());
        updateTargetSettings();
        updateChannelsWhileClosed();

        auto aliveToken = isAlive;
        sleepWakeNotifier = createMacOSSleepWakeNotifier ([this, aliveToken] (bool isWake)
        {
            if (! aliveToken->load (std::memory_order_acquire))
                return;

            isAsleep = ! isWake;

            if (isWake)
            {
                consecutiveEnforceFailures = 0;
                wokeFromSleepFlag = true;
                microphoneConfirmed = false; // macOS may have forgotten it meanwhile: see holdForMicrophonePermission()
                wakeRecoveryStartTimeMs = juce::Time::getMillisecondCounter();
                healthCheck.unsettle (wakeRecoveryStartTimeMs);
                setSuspended (false);
                SystemSleepManager::applyCurrentSetting();

                // Wanted back from an idle release as the Mac went to sleep: now
                if (std::exchange (idleExitHeld, false))
                    exitIdleRelease();
                else
                    doResilience();

                // Schedule wake recovery checks to allow USB/Thunderbolt/Bluetooth peripherals time to enumerate
                startTimer (timerWakeRecovery, 350);
                startTimer (timerDebouncedResilience, 200);
            }
            else
            {
                stopTimer (timerWakeRecovery);
                stopTimer (timerDebouncedResilience);
                setSuspended (true);
                OutputInterfaceLoopbackNode::teardownTap();

                // Closed, not left for CoreAudio to resume on wake: resuming checks the microphone
                // permission, and if macOS has forgotten it, asks, holding the interface's lock until
                // it's answered, which stopped the message thread at its next look at the interface.
                // Reopened on wake, after holdForMicrophonePermission()
                if (! isIdleReleased)
                {
                    isRestarting = true;
                    deviceManager.closeAudioDevice();
                    isRestarting = false;
                }
            }
        });

        defaultOutputNotifier = createMacOSDefaultOutputChangeNotifier ([this, aliveToken]
        {
            if (! aliveToken->load (std::memory_order_acquire))
                return;

            // For "Force macOS system output to this interface". Not at once, so as not to fight anything else that sets it
            healthCheck.request();

            // Follow mode: switch soon after macOS does, rather than at the next health check. While
            // it isn't switching yet, other apps aren't muted either: it could be seconds, or minutes
            if (isFollowingSystemOutput() && isWarmedUp && ! isSuspended && ! isIdleReleased)
            {
                muteAppsWhileFollowing();
                startTimer (timerDebouncedResilience, 200);
            }
        });

        startTimer (timerPeriodicHealthCheck, 5000);
        startTimer (timerStallWatch, (int) AudioStallWatch::readEveryMs);
    }

    //==============================================================================
    // The input chosen in Audio Settings stays in the settings, but is only open while something is
    // connected to an Audio Input node (see AudioInputNeed)

    /** Whether the input was in use when Curve last ran, to open the interface with or without it
        at launch, before the preset that decides it has loaded. */
    static bool wasInputUsed()
    {
        auto* settings = getUserSettings();
        return settings == nullptr || settings->getBoolValue ("audioInputUsed", true);
    }

    /** The input's channels when it was last open. */
    static int getRememberedInputChannels()
    {
        auto* settings = getUserSettings();
        return settings != nullptr ? settings->getIntValue ("audioInputChannels", 2) : 0;
    }

    /** Call when connections change, and once a preset has loaded, with atOnce. Opens or closes
        the input if that's now wanted. canFade: false if the output's faded out and held already.
        Returns true if the input's wanted now but the interface is released while idle, for the
        caller to take it back. */
    bool updateInputNeed (bool atOnce = false, bool canFade = true)
    {
        if (! updateInputNeedOnly (atOnce))
            return false;

        if (isIdleReleased)
            return inputNeed.isOpen();

        applyInputNeed (canFade);
        return false;
    }

    /** The name of the input that's chosen but closed, as nothing's connected to Audio Input. */
    juce::String getClosedInputName() const
    {
        return opensInput() ? juce::String() : targetInputDeviceName;
    }

    /** Audio Settings shows and edits what's open, so the input is opened for it, even if unused.
        Call before suspending this. */
    void audioSettingsOpening()
    {
        updateInputNeedOnly (false);

        // Not in the middle of a recording, which it would end
        isInputShown = ! inputNeed.isOpen() && targetInputDeviceName.isNotEmpty()
                    && isDeviceAvailable (targetInputDeviceName, true, false)
                    && ! (inputUse.isRecording != nullptr && inputUse.isRecording());

        applyInputNeed (true);

        // It may not have opened, e.g. until macOS's microphone question is answered
        const auto openInput = getSetup().inputDeviceName;
        isInputShown = isInputShown && openInput == targetInputDeviceName;
        isInputHidden = targetInputDeviceName.isNotEmpty() && openInput.isEmpty() && deviceManager.getCurrentAudioDevice() != nullptr;
        updateChannelsWhileClosed();
    }

    /** While Audio Settings is open: the input chosen isn't among what it shows, so its having none
        doesn't mean that none was chosen. */
    bool isInputHiddenFromAudioSettings() const
    {
        return isInputHidden;
    }

    /** Call when Audio Settings has closed, its settings are saved, and this is no longer suspended. */
    void audioSettingsClosed()
    {
        rememberInputChannels();
        isInputHidden = false;

        // Closed again now, or if something has started playing or recording meanwhile, after it
        if (std::exchange (isInputShown, false))
            inputNeed.keepOpen();

        updateInputNeedOnly (true);
        updateChannelsWhileClosed();
        applyInputNeed (true);
    }

    //==============================================================================
    // Follow mode ("Use output interface selected in macOS"): Curve's output device is whatever
    // macOS outputs to. The followed device is written into audioDeviceState like any other choice,
    // so turning follow mode off keeps the current device.
    static bool isFollowingSystemOutput()
    {
        if (auto* settings = getUserSettings())
            return settings->getBoolValue ("followSystemOutput", false);
        return false;
    }

    /** Whether "Force macOS system output to this interface" applies: never while following, since macOS's output
        is already Curve's output. */
    static bool shouldForceSystemOutput()
    {
        if (isFollowingSystemOutput())
            return false;
        if (auto* settings = getUserSettings())
            return settings->getBoolValue ("autoSyncSystemOutput", true);
        return true;
    }

    /** Sample rate, buffer size and active outputs last used on each output device, so following
        macOS from a 96 kHz interface to 44.1 kHz speakers and back returns the interface to 96 kHz
        and the outputs that were enabled on it. 0 / empty for a device Curve hasn't used. */
    struct DeviceSettings
    {
        double sampleRate = 0.0;
        int bufferSize = 0;
        juce::BigInteger outputChannels;

        bool matches (const DeviceSettings& other) const
        {
            return std::abs (sampleRate - other.sampleRate) < 0.001
                && bufferSize == other.bufferSize
                && outputChannels == other.outputChannels;
        }

        static DeviceSettings of (juce::AudioIODevice& device)
        {
            return { device.getCurrentSampleRate(), device.getCurrentBufferSizeSamples(), device.getActiveOutputChannels() };
        }
    };

    static std::map<juce::String, DeviceSettings> getAllRememberedDeviceSettings()
    {
        std::map<juce::String, DeviceSettings> result;
        if (auto* settings = getUserSettings())
            if (auto xml = settings->getXmlValue ("outputDeviceSettings"))
                for (auto* e : xml->getChildWithTagNameIterator ("DEVICE"))
                {
                    DeviceSettings d { e->getDoubleAttribute ("rate"), e->getIntAttribute ("bufferSize"), {} };
                    d.outputChannels.parseString (e->getStringAttribute ("outputChannels"), 2);
                    result[e->getStringAttribute ("name")] = d;
                }
        return result;
    }

    static DeviceSettings getRememberedDeviceSettings (const juce::String& deviceName)
    {
        auto all = getAllRememberedDeviceSettings();
        auto it = all.find (deviceName);
        return it != all.end() ? it->second : DeviceSettings {};
    }

    static void rememberDeviceSettings (juce::AudioIODevice* device)
    {
        if (device == nullptr || ! device->isPlaying() || device->getName().isEmpty())
            return;

        const auto current = DeviceSettings::of (*device);
        if (getRememberedDeviceSettings (device->getName()).matches (current))
            return;

        auto* settings = getUserSettings();
        if (settings == nullptr)
            return;

        auto xml = settings->getXmlValue ("outputDeviceSettings");
        if (xml == nullptr)
            xml = std::make_unique<juce::XmlElement> ("OUTPUTDEVICESETTINGS");

        auto* entry = xml->getChildByAttribute ("name", device->getName());
        if (entry == nullptr)
        {
            entry = xml->createNewChildElement ("DEVICE");
            entry->setAttribute ("name", device->getName());
        }

        entry->setAttribute ("rate", current.sampleRate);
        entry->setAttribute ("bufferSize", current.bufferSize);
        entry->setAttribute ("outputChannels", current.outputChannels.toString (2));
        settings->setValue ("outputDeviceSettings", xml.get());
        settings->saveIfNeeded();
    }

    /** The device follow mode should use: macOS's output, unless that's one of Curve's own devices. */
    static juce::String getFollowedOutputDeviceName()
    {
        auto name = getMacOSDefaultOutputDeviceName();
        if (name.containsIgnoreCase ("Curve Loopback"))
            return {};
        return name;
    }

    ~AudioResilienceManager() override
    {
        if (isAlive)
            isAlive->store (false, std::memory_order_release);
        sleepWakeNotifier.reset();
        defaultOutputNotifier.reset();
        stopTimer (timerPeriodicHealthCheck);
        stopTimer (timerDebouncedResilience);
        stopTimer (timerWakeRecovery);
        stopTimer (timerStallWatch);
        deviceManager.removeChangeListener(this);
    }

    void setSuspended (bool suspend)
    {
        isSuspended = suspend;

        // Whatever changed meanwhile, the settings included
        if (! isSuspended)
            healthCheck.request();
    }

    bool isSuspendedNow() const
    {
        return isSuspended;
    }

    bool isSuspendedOrRestarting() const
    {
        return isSuspended || isRestarting;
    }

    // Idle release: the interface is closed on purpose (see IdleReleaseController), so none of
    // the recovery paths below may reopen it until exitIdleRelease() is called.
    void enterIdleRelease()
    {
        idleExitHeld = false; // released again before the microphone question was answered
        onIdleExitDone = nullptr;

        if (isIdleReleased || isRestarting)
            return;

        microphoneConfirmed = false; // as on wake: checked again before reopening

        stopTimer (timerDebouncedResilience);
        stopTimer (timerWakeRecovery);
        isIdleReleased = true;

        isRestarting = true;
        deviceManager.closeAudioDevice();
        OutputInterfaceLoopbackNode::teardownTap();
        isRestarting = false;
    }

    /** onDone is called once the interface is open again, or couldn't be opened: at once, or after
        macOS's answer about the microphone, or the Mac's waking, if it has to wait for one. */
    void exitIdleRelease (std::function<void()> onDone = {})
    {
        if (onDone != nullptr)
            onIdleExitDone = std::move (onDone);

        if (! isIdleReleased)
        {
            finishIdleExit();
            return;
        }

        // Before the microphone check below, which takes a moment, with an app playing already
        muteAppsWhileFollowing();

        // Not while going to sleep, e.g. as the microphone question's answered: on wake. Not
        // isSuspended, which Audio Settings and loading a preset set too, with nothing to reopen it after
        if (isAsleep)
        {
            idleExitHeld = true;
            return;
        }

        // Stays released until macOS's microphone question is answered, then reopens
        if (holdForMicrophonePermission())
        {
            idleExitHeld = true;
            return;
        }

        reopenAfterIdleRelease();
        finishIdleExit();
    }

private:
    void finishIdleExit()
    {
        if (auto done = std::exchange (onIdleExitDone, nullptr))
            done();
    }

    void reopenAfterIdleRelease()
    {
        isIdleReleased = false;
        consecutiveEnforceFailures = 0;
        updateInputNeedOnly (true);

        // Following, and macOS changed output while released: open the new device instead
        if (resolveFollowedTarget())
        {
            enforceConfiguration (cachedAudioState.get(), true /* forceTapReinit */);
            return;
        }

        // Audio Input was connected or disconnected meanwhile
        if (cachedAudioState != nullptr && ! isInputMatching (getSetup()))
        {
            enforceConfiguration (cachedAudioState.get(), true /* forceTapReinit */);
            return;
        }

        // Reopen exactly the setup that was running before the release (including its active
        // channels). Re-initialising from the saved XML instead would enable all input channels
        // whenever an input device name is saved, which would then block the next idle release.
        isRestarting = true;
        deviceManager.restartLastAudioDevice();
        isRestarting = false;

        auto* currentDevice = deviceManager.getCurrentAudioDevice();

        if (currentDevice != nullptr && currentDevice->isPlaying())
        {
            lastDeviceName = currentDevice->getName();
            lastInputChannels = currentDevice->getActiveInputChannels();
            lastOutputChannels = currentDevice->getActiveOutputChannels();
            lastSampleRate = currentDevice->getCurrentSampleRate();
            lastBufferSize = currentDevice->getCurrentBufferSizeSamples();

            if (OutputInterfaceLoopbackNode::isAnyTapActiveInGraph())
                OutputInterfaceLoopbackNode::ensureTapHealthy (targetOutputDeviceName,
                                                               lastSampleRate,
                                                               lastBufferSize,
                                                               true /* forceTapReinit */);

            if (onConfigRestored != nullptr)
                juce::MessageManager::callAsync ([callback = onConfigRestored] {
                    if (callback)
                        callback();
                });

            loadPendingDefaultPreset (currentDevice->getName());
            return;
        }

        // The previous device couldn't be restarted (e.g. unplugged while released): fall back to normal recovery
        updateTargetSettings();

        if (cachedAudioState != nullptr)
            enforceConfiguration (cachedAudioState.get(), true /* forceTapReinit */);
        else
            doResilience();
    }

public:
    /** Called as the stall watch looks, about once a second whatever's open, for what else watches the
        audio: a timer of its own would wake the Mac more often. */
    std::function<void()> onEverySecond;

    void setAlwaysEnforceSampleRate (bool enforce)
    {
        alwaysEnforceSampleRate = enforce;

        if (alwaysEnforceSampleRate)
        {
            if (auto* currentDevice = deviceManager.getCurrentAudioDevice())
            {
                targetSampleRate = currentDevice->getCurrentSampleRate();
                if (cachedAudioState != nullptr && targetSampleRate > 0.0)
                {
                    cachedAudioState->setAttribute ("audioDeviceRate", targetSampleRate);
                    if (auto* settings = getUserSettings())
                    {
                        settings->setValue ("audioDeviceState", cachedAudioState.get());
                        settings->saveIfNeeded();
                    }
                }
            }
        }
    }

    bool isAlwaysEnforcingSampleRate() const
    {
        return alwaysEnforceSampleRate;
    }

    /** After the user changes Audio Settings: what they chose replaces a follow switch that
        hasn't opened yet, whose rate would otherwise be applied on the next attempt to open.
    */
    void userChangedSettings()
    {
        updateTargetSettings();
        followedRateToApply = 0.0;

        if (pendingDefaultPresetDevice != targetOutputDeviceName)
            pendingDefaultPresetDevice.clear();
    }

    void updateTargetSettings()
    {
        auto* settings = getUserSettings();
        if (settings != nullptr)
            alwaysEnforceSampleRate = settings->getBoolValue ("enforceSampleRate", false);

        auto savedState = (settings != nullptr) ? settings->getXmlValue ("audioDeviceState") : nullptr;
        if (savedState != nullptr)
        {
            targetInputDeviceName = savedState->getStringAttribute ("audioInputDeviceName");
            targetOutputDeviceName = savedState->getStringAttribute ("audioOutputDeviceName");
            targetSampleRate = savedState->getDoubleAttribute ("audioDeviceRate", savedState->getDoubleAttribute ("sampleRate", 0.0));
            targetBufferSize = savedState->getIntAttribute ("audioDeviceBufferSize", savedState->getIntAttribute ("bufferSize", 0));
            cachedAudioState = std::move (savedState);
        }
        else
        {
            // Preserve the configured target device when an audio interface is disconnected.
            if (targetOutputDeviceName.isEmpty())
            {
                if (auto* currentDevice = deviceManager.getCurrentAudioDevice())
                {
                    targetOutputDeviceName = currentDevice->getName();
                    targetInputDeviceName = {};
                    targetSampleRate = currentDevice->getCurrentSampleRate();
                    targetBufferSize = currentDevice->getCurrentBufferSizeSamples();
                    cachedAudioState = deviceManager.createStateXml();
                }
                else
                {
                    targetInputDeviceName = "";
                    targetOutputDeviceName = "";
                    targetSampleRate = 0.0;
                    targetBufferSize = 0;
                    cachedAudioState = nullptr;
                }
            }
        }

        if (! alwaysEnforceSampleRate)
        {
            // Not while a switch to another device is pending (following macOS): that device's
            // remembered rate is what's wanted, not the old device's
            auto* currentDevice = deviceManager.getCurrentAudioDevice();
            if (currentDevice != nullptr && currentDevice->getName() == targetOutputDeviceName)
            {
                targetSampleRate = currentDevice->getCurrentSampleRate();
                if (cachedAudioState != nullptr && targetSampleRate > 0.0)
                {
                    cachedAudioState->setAttribute ("audioDeviceRate", targetSampleRate);
                    if (auto* userSettings = getUserSettings())
                    {
                        userSettings->setValue ("audioDeviceState", cachedAudioState.get());
                        userSettings->saveIfNeeded();
                    }
                }
            }
        }

        resolveFollowedTarget();
    }

    /** In follow mode, retargets to macOS's current output device if it has changed and JUCE
        can see it. Returns true if the target changed. */
    bool resolveFollowedTarget()
    {
        if (! isFollowingSystemOutput())
            return false;

        auto name = getFollowedOutputDeviceName();
        if (name.isEmpty() || name == targetOutputDeviceName)
            return false;

        // JUCE rescans on hardware changes itself; scan here only if the new device isn't listed yet
        if (! isDeviceAvailable (name, false, false))
        {
            scanDevices();
            if (! isDeviceAvailable (name, false, false))
                return false; // not enumerated yet; the next pass tries again
        }

        if (cachedAudioState == nullptr)
            cachedAudioState = deviceManager.createStateXml();
        if (cachedAudioState == nullptr)
            cachedAudioState = std::make_unique<juce::XmlElement> ("DEVICESETUP");

        applyFollowedDevice (*cachedAudioState, name);
        targetOutputDeviceName = name;
        targetSampleRate = cachedAudioState->getDoubleAttribute ("audioDeviceRate", 0.0);
        targetBufferSize = cachedAudioState->getIntAttribute ("audioDeviceBufferSize", 0);
        followedRateToApply = targetSampleRate;
        consecutiveEnforceFailures = 0;

        // A real change of interface (restoring the same one never gets here). Its default
        // preset loads once the device has actually opened: see loadPendingDefaultPreset().
        pendingDefaultPresetDevice = name;

        if (auto* settings = getUserSettings())
        {
            settings->setValue ("audioDeviceState", cachedAudioState.get());
            settings->saveIfNeeded();
        }

        return true;
    }

    /** With "Always enforce sample rate" on, the rate in use carries over to every interface,
        instead of each one's remembered rate. Read from the settings, as it's needed at launch too. */
    static bool isSampleRateEnforcedSetting()
    {
        auto* settings = getUserSettings();
        return settings != nullptr && settings->getBoolValue ("enforceSampleRate", false);
    }

    /** Points a saved device state (as createStateXml() writes it) at another output device, with
        that device's remembered rate, buffer size and outputs rather than the previous device's.
        With nothing remembered they're left out, so JUCE keeps the hardware's current rate and
        opens all outputs. Used when following macOS, here and at launch. The rate is kept
        instead if it's enforced. */
    static void applyFollowedDevice (juce::XmlElement& state, const juce::String& deviceName)
    {
        const bool keepRate = isSampleRateEnforcedSetting() && state.getDoubleAttribute ("audioDeviceRate", 0.0) > 0.0;

        state.setAttribute ("audioOutputDeviceName", deviceName);
        const auto remembered = getRememberedDeviceSettings (deviceName);

        if (! remembered.outputChannels.isZero())
            state.setAttribute ("audioDeviceOutChans", remembered.outputChannels.toString (2));
        else
            state.removeAttribute ("audioDeviceOutChans");

        if (keepRate)
        {
            // Enforced on every interface
        }
        else if (remembered.sampleRate > 0.0)
        {
            state.setAttribute ("audioDeviceRate", remembered.sampleRate);
        }
        else
        {
            state.removeAttribute ("audioDeviceRate");
        }

        if (remembered.bufferSize > 0)
            state.setAttribute ("audioDeviceBufferSize", remembered.bufferSize);
        else
            state.removeAttribute ("audioDeviceBufferSize");
    }

    /** Following macOS, an input device that isn't connected doesn't stop the output opening:
        Curve opens without it and adds it back when it reappears. It stays in the saved settings. */
    bool isInputMissingWhileFollowing() const
    {
        return isFollowingSystemOutput()
            && targetInputDeviceName.isNotEmpty()
            && ! isDeviceAvailable (targetInputDeviceName, true, false);
    }

    /** Whether the input chosen is one to open: it's used, or Audio Settings is showing it. */
    bool opensInput() const
    {
        return inputNeed.isOpen() || isInputShown;
    }

    bool isTargetInputPresent() const
    {
        return ! opensInput() || isDeviceAvailable (targetInputDeviceName, true, false) || isInputMissingWhileFollowing();
    }

    // callback when an audio config change occurs
    void changeListenerCallback(juce::ChangeBroadcaster*) override
    {
        // Before the early return: also records changes made in Audio Settings, which suspends this
        if (! isRestarting)
        {
            rememberDeviceSettings (deviceManager.getCurrentAudioDevice());
            rememberInputChannels();
        }

        // Opened in Audio Settings before macOS's answer about the microphone: it isn't to stay silent
        if (auto* device = deviceManager.getCurrentAudioDevice(); idleExitHeld && ! isRestarting && device != nullptr && device->isPlaying())
            finishIdleExit();

        healthCheck.unsettle (juce::Time::getMillisecondCounter());

        if (isRestarting || isSuspended || isIdleReleased) return;

        // Update baseline device properties immediately
        auto* currentDevice = deviceManager.getCurrentAudioDevice();
        juce::String currentName = (currentDevice != nullptr) ? currentDevice->getName() : juce::String();
        juce::BigInteger currentInputChannels = (currentDevice != nullptr) ? currentDevice->getActiveInputChannels() : juce::BigInteger();
        juce::BigInteger currentOutputChannels = (currentDevice != nullptr) ? currentDevice->getActiveOutputChannels() : juce::BigInteger();
        double currentSampleRate = (currentDevice != nullptr) ? currentDevice->getCurrentSampleRate() : 0.0;
        int currentBufferSize = (currentDevice != nullptr) ? currentDevice->getCurrentBufferSizeSamples() : 0;

        bool isDeviceActive = (currentDevice != nullptr && currentDevice->isPlaying() && currentName.isNotEmpty());
        bool devicePropertiesChanged = (currentName != lastDeviceName 
                                        || currentInputChannels != lastInputChannels 
                                        || currentOutputChannels != lastOutputChannels
                                        || std::abs (currentSampleRate - lastSampleRate) > 0.001
                                        || currentBufferSize != lastBufferSize);

        if (devicePropertiesChanged)
        {
            lastDeviceName = currentName;
            lastInputChannels = currentInputChannels;
            lastOutputChannels = currentOutputChannels;
            lastSampleRate = currentSampleRate;
            lastBufferSize = currentBufferSize;
        }

        if (!isWarmedUp) return;

        // Hardware topology changed (e.g. USB plug/unplug): reset backoff so we immediately attempt configuration
        consecutiveEnforceFailures = 0;

        // Update cached target settings
        updateTargetSettings();

        // If target output device was abruptly disconnected, tear down immediately to avoid zombie tap
        scanDevices();
        if (! isDeviceAvailable (targetOutputDeviceName, false, false))
        {
            stopTimer (timerDebouncedResilience);
            forceNullDevice();

            // Following: macOS may not have picked its next output yet. Look again shortly.
            if (isFollowingSystemOutput())
                startTimer (timerDebouncedResilience, 500);
            return;
        }

        // Debounce incoming changes (200ms) to coalesce rapid property cascades
        startTimer (timerDebouncedResilience, 200);

        // Notify listeners asynchronously when device properties change
        if (devicePropertiesChanged && isDeviceActive && onConfigRestored != nullptr)
        {
            juce::MessageManager::callAsync ([callback = onConfigRestored] {
                if (callback)
                    callback();
            });
        }
    }

    void timerCallback (int timerId) override
    {
        if (timerId == timerStallWatch)
        {
            if (onEverySecond != nullptr)
                onEverySecond();

            restartIfStalled();
            return;
        }

        if (isIdleReleased)
        {
            // exitIdleRelease() reconfigures directly, so pending one-shot recovery timers aren't needed
            if (timerId != timerPeriodicHealthCheck)
                stopTimer (timerId);
            return;
        }

        if (isSuspended) return;

        if (timerId == timerWakeRecovery)
        {
            resolveFollowedTarget();
            scanDevices();
            // Waits for the input too, even when following: after wake it's usually still
            // enumerating, and opening without it would mean reopening moments later
            bool isPresent = isDeviceAvailable (targetOutputDeviceName, false, false)
                          && (! opensInput() || isDeviceAvailable (targetInputDeviceName, true, false));

            auto now = juce::Time::getMillisecondCounter();
            bool timedOut = (now - wakeRecoveryStartTimeMs) > 4000;

            if (isPresent || timedOut)
            {
                stopTimer (timerWakeRecovery);
                stopTimer (timerDebouncedResilience);
                doResilience();
            }
            else
            {
                // Peripheral not yet enumerated; retry in 500ms
                startTimer (timerWakeRecovery, 500);
            }
            return;
        }

        if (timerId == timerDebouncedResilience)
        {
            stopTimer (timerDebouncedResilience);

            // If wake recovery is active and device not yet present, let wake recovery continue
            if (wokeFromSleepFlag && isTimerRunning (timerWakeRecovery))
            {
                scanDevices();
                if (! (isDeviceAvailable (targetOutputDeviceName, false, false)
                       && (! opensInput() || isDeviceAvailable (targetInputDeviceName, true, false))))
                {
                    return;
                }
                stopTimer (timerWakeRecovery);
            }

            doResilience();
            return;
        }

        if (timerId == timerPeriodicHealthCheck)
        {
            if (!isWarmedUp)
            {
                isWarmedUp = true;
                startTimer (timerPeriodicHealthCheck, 2500);
                return;
            }

            // Skip periodic check if a debounced update or wake recovery is pending
            if (isTimerRunning (timerDebouncedResilience) || isTimerRunning (timerWakeRecovery))
                return;

            updateInputNeed();

            if (healthCheck.isDue (juce::Time::getMillisecondCounter(), looksWrong()))
                doResilience();

            return;
        }
    }

    // The interface is open, but macOS has stopped asking for audio (see AudioStallWatch)
    void restartIfStalled()
    {
        auto* device = deviceManager.getCurrentAudioDevice();

        AudioStallWatch::Reading reading;
        reading.shouldRun = device != nullptr && device->isPlaying()
                         && ! (isSuspended || isAsleep || isIdleReleased || isRestarting || isWaitingForMicrophone);
        reading.ended = AudioStallWatch::ended.load (std::memory_order_relaxed);
        reading.begun = AudioStallWatch::begun.load (std::memory_order_relaxed);
        reading.dropouts = device != nullptr ? device->getXRunCount() : -1;

        if (! stallWatch.update (juce::Time::getMillisecondCounter(), reading))
            return;

        // Replaced on disk, it couldn't be reopened without macOS asking for permission: says to reopen Curve
        if (holdForMicrophonePermission())
            return;

        CURVE_AUDIO_LOG ("[StallWatch] macOS has stopped asking for audio, with %d dropouts counted: restarting the interface", reading.dropouts);

        // Silent as it starts, then faded in, as what was playing may be loud
        if (inputUse.holdOutput != nullptr)
            inputUse.holdOutput (true);

        // As it was, with the same channels. JUCE waits up to 2 s for a last callback, which won't come
        isRestarting = true;
        deviceManager.closeAudioDevice();
        deviceManager.restartLastAudioDevice();
        isRestarting = false;

        // Finds the loopback in order, or tries again if the interface didn't open
        consecutiveEnforceFailures = 0;
        doResilience();

        if (inputUse.holdOutput != nullptr)
            inputUse.holdOutput (false);

        if (onConfigRestored != nullptr)
            juce::MessageManager::callAsync ([callback = onConfigRestored] { callback(); });

        AudioStallWatch::lastRestartedMs.store (juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter()), std::memory_order_relaxed);
    }

    /** From what Curve knows already, without asking macOS: whether the interface or the loopback
        needs seeing to. */
    bool looksWrong() const
    {
        auto* device = deviceManager.getCurrentAudioDevice();

        return ! isConfigurationMatching (device)
            || wokeFromSleepFlag
            || pendingDefaultPresetDevice.isNotEmpty()
            || OutputInterfaceLoopbackNode::doesTapLookWrong (targetOutputDeviceName, device->getCurrentSampleRate(),
                                                              device->getCurrentBufferSizeSamples());
    }

    /** The full check of the interface and the loopback, which puts right what it finds (see
        HealthCheckPacing for when the health check gets to it). */
    void doResilience()
    {
        if (isSuspended || isIdleReleased)
            return;

        // Before anything that could reopen the interface or the tap (wokeFromSleepFlag is kept for then)
        if (holdForMicrophonePermission())
            return;

        // Defer resilience checks while audio configuration dialogs are modal
        for (int i = 0; i < juce::Component::getNumCurrentlyModalComponents(); ++i)
        {
            if (auto* modal = juce::Component::getCurrentlyModalComponent (i))
            {
                if (containsAudioDeviceSelector (modal))
                    return;
            }
        }

        juce::uint32 nowMonotonic = juce::Time::getMillisecondCounter();

        bool wokeFromSleep = wokeFromSleepFlag;
        wokeFromSleepFlag = false;

        healthCheck.checked (nowMonotonic);

        if (wokeFromSleep)
            consecutiveEnforceFailures = 0;

        resolveFollowedTarget();

        // Use cached settings to avoid parsing XML on every tick
        bool isTargetDeviceSaved = targetOutputDeviceName.isNotEmpty();
        if (!isTargetDeviceSaved || cachedAudioState == nullptr)
            return;

        // Fast path: bypass checks when target device is already active, playing, and matching configured parameters
        auto* currentDevice = deviceManager.getCurrentAudioDevice();
        if (!wokeFromSleep && isConfigurationMatching (currentDevice))
        {
            disconnectedCheckCount = 0;
            consecutiveEnforceFailures = 0;

            // Already on the new interface (e.g. switched from Audio Settings)
            loadPendingDefaultPreset (currentDevice->getName());

            if (shouldForceSystemOutput())
                OutputInterfaceLoopbackNode::syncSystemOutputDevice (targetOutputDeviceName);

            if (OutputInterfaceLoopbackNode::isAnyTapActiveInGraph())
            {
                bool healthy = OutputInterfaceLoopbackNode::ensureTapHealthy (targetOutputDeviceName,
                                                                              currentDevice->getCurrentSampleRate(),
                                                                              currentDevice->getCurrentBufferSizeSamples());
                if (! healthy)
                    startTimer (timerPeriodicHealthCheck, 1000);
                else
                    startTimer (timerPeriodicHealthCheck, 2500);
            }

            return;
        }

        // Rescan hardware devices to discover newly connected interfaces
        scanDevices();

        bool isTargetPhysicallyPresent = isDeviceAvailable(targetOutputDeviceName, false, false)
                                      && isTargetInputPresent();
        if (!isTargetPhysicallyPresent)
        {
            // Allow USB/Thunderbolt interfaces time to enumerate immediately on system wake
            if (wokeFromSleep)
            {
                wokeFromSleepFlag = true;
                return;
            }

            if (currentDevice != nullptr)
                forceNullDevice();
            return;
        }

        disconnectedCheckCount = 0;

        // Exponential backoff between configuration retries to prevent CPU spinning if device is unavailable
        if (consecutiveEnforceFailures > 0 && !wokeFromSleep)
        {
            juce::uint32 backoffMs = juce::jmin (30000u, 1000u * (1u << juce::jmin (5, consecutiveEnforceFailures)));
            if (nowMonotonic - lastEnforceFailureTime < backoffMs)
                return;
        }

        // Apply configuration immediately on wake
        if (wokeFromSleep)
        {
            enforceConfiguration (cachedAudioState.get(), true /* forceTapReinit on wake */);
            return;
        }

        // Apply target configuration if not currently matching configured parameters
        if (! isConfigurationMatching (currentDevice))
        {
            enforceConfiguration (cachedAudioState.get());
        }
    }

    static bool containsAudioDeviceSelector (juce::Component* comp)
    {
        if (comp == nullptr)
            return false;
        if (dynamic_cast<juce::AudioDeviceSelectorComponent*> (comp) != nullptr)
            return true;
        for (int i = 0; i < comp->getNumChildComponents(); ++i)
            if (containsAudioDeviceSelector (comp->getChildComponent (i)))
                return true;
        return false;
    }

    bool isConfigurationMatching (juce::AudioIODevice* currentDevice) const
    {
        if (currentDevice == nullptr || ! currentDevice->isPlaying())
            return false;

        juce::AudioDeviceManager::AudioDeviceSetup currentSetup;
        deviceManager.getAudioDeviceSetup (currentSetup);

        bool isOutputMatching = (currentSetup.outputDeviceName == targetOutputDeviceName);
        bool isBufferMatching = (targetBufferSize <= 0 || currentDevice->getCurrentBufferSizeSamples() == targetBufferSize);

        if (! isOutputMatching || ! isInputMatching (currentSetup) || ! isBufferMatching)
            return false;

        if (alwaysEnforceSampleRate)
        {
            bool isRateMatching = (targetSampleRate <= 0.0 || std::abs (currentDevice->getCurrentSampleRate() - targetSampleRate) < 1.0);
            if (! isRateMatching)
                return false;
        }

        return true;
    }

    /** Whether a setup has the input chosen if it's one to open, and none if it isn't. */
    bool isInputMatching (const juce::AudioDeviceManager::AudioDeviceSetup& setup) const
    {
        if (targetInputDeviceName.isEmpty() || isInputMissingWhileFollowing())
            return true;

        return opensInput() ? setup.inputDeviceName == targetInputDeviceName : setup.inputDeviceName.isEmpty();
    }

private:
    juce::AudioDeviceManager& deviceManager;
    LoopbackSwitchMute switchMute;
    InputUse inputUse;
    AudioInputNeed inputNeed { wasInputUsed() };
    AudioStallWatch stallWatch;
    bool isInputShown = false; // open for Audio Settings, though it isn't used
    bool isInputHidden = false; // chosen, but not open while Audio Settings is

    juce::AudioDeviceManager::AudioDeviceSetup getSetup() const
    {
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        deviceManager.getAudioDeviceSetup (setup);
        return setup;
    }

    // Decides, without opening or closing anything. Returns true if it changed
    bool updateInputNeedOnly (bool atOnce)
    {
        if (inputUse.isUsed == nullptr)
            return false;

        AudioInputNeed::State state;
        state.isUsed = inputUse.isUsed();

        // The rest only matters if that's a change
        if (state.isUsed != inputNeed.isOpen())
        {
            state.isAvailable = isFollowingSystemOutput() || isDeviceAvailable (targetInputDeviceName, true, false);
            state.isRecording = inputUse.isRecording != nullptr && inputUse.isRecording();
            state.isPlaying = inputUse.isPlaying != nullptr && inputUse.isPlaying();
        }

        if (! inputNeed.update (state, juce::Time::getMillisecondCounter(), atOnce))
            return false;

        if (auto* settings = getUserSettings())
            settings->setValue ("audioInputUsed", inputNeed.isOpen());

        updateChannelsWhileClosed();
        CURVE_AUDIO_LOG ("[InputNeed] Audio Input is %s", inputNeed.isOpen() ? "used: the input opens" : "unused: the input closes");
        return true;
    }

    // macOS has changed output, other apps with it, and Curve is about to follow: they're muted until
    // the loopback has them there (see LoopbackSwitchMute). Not on resuming to the same interface,
    // which would lose the start of the sound that woke Curve, all of it if it's an alert
    void muteAppsWhileFollowing()
    {
        if (! isFollowingSystemOutput() || isAsleep || ! OutputInterfaceLoopbackNode::isAnyTapActiveInGraph())
            return;

        const auto name = getFollowedOutputDeviceName();

        // Only if making a tap can't make macOS ask anything
        if (name.isEmpty() || name == targetOutputDeviceName
            || MicrophonePermission::isUndetermined() || SystemAudioPermission::isDenied() || AppReplacement::holdIfReplaced())
            return;

        switchMute.begin ([]
        {
            return ! isFollowingSystemOutput() || ! OutputInterfaceLoopbackNode::isAnyTapActiveInGraph()
                || OutputInterfaceLoopbackNode::isCapturingFrom (getFollowedOutputDeviceName());
        });
    }

    // Restarts the interface with or without the input, if it isn't as wanted
    void applyInputNeed (bool canFade)
    {
        // Suspended, asleep or released: as wanted when the interface next opens or is checked
        if (isSuspended || isAsleep || isIdleReleased || isRestarting || isInputMatching (getSetup()))
            return;

        auto* device = deviceManager.getCurrentAudioDevice();
        const bool fades = canFade && inputUse.holdOutput != nullptr && device != nullptr && device->isPlaying();

        if (fades)
            inputUse.holdOutput (true);

        consecutiveEnforceFailures = 0;
        doResilience();

        if (fades)
            inputUse.holdOutput (false);
    }

    // The input's channels, for the Audio Input node to keep while it's closed
    void rememberInputChannels()
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        auto* settings = getUserSettings();

        if (device == nullptr || settings == nullptr || getSetup().inputDeviceName.isEmpty())
            return;

        if (const auto channels = device->getActiveInputChannels().countNumberOfSetBits(); channels != getRememberedInputChannels())
            settings->setValue ("audioInputChannels", channels);
    }

    void updateChannelsWhileClosed()
    {
        AudioInputNeed::channelsWhileClosed = targetInputDeviceName.isEmpty() || opensInput() ? 0 : getRememberedInputChannels();
    }

    HealthCheckPacing healthCheck;
    bool isRestarting = false;
    bool isWarmedUp = false;
    bool isSuspended = false;
    bool isIdleReleased = false;
    bool isWaitingForMicrophone = false; // see holdForMicrophonePermission()
    bool isAsleep = false;               // from just before the Mac sleeps until it wakes
    bool idleExitHeld = false;           // exitIdleRelease() waits for the answer, or for the Mac to wake
    std::function<void()> onIdleExitDone; // see exitIdleRelease()
    bool microphoneConfirmed = true;     // false after wake or an idle release, until checked
    bool microphoneStatusRead = false;   // see holdForMicrophonePermission()
    bool wokeFromSleepFlag = false;
    juce::uint32 wakeRecoveryStartTimeMs = 0;
    std::shared_ptr<std::atomic<bool>> isAlive = std::make_shared<std::atomic<bool>> (true);
    std::unique_ptr<MacOSSleepWakeNotifierBase> sleepWakeNotifier;
    std::unique_ptr<MacOSDefaultOutputChangeNotifierBase> defaultOutputNotifier;
    int disconnectedCheckCount = 0;
    int consecutiveEnforceFailures = 0;
    juce::uint32 lastEnforceFailureTime = 0;
    juce::String lastDeviceName;
    juce::BigInteger lastInputChannels;
    juce::BigInteger lastOutputChannels;
    double lastSampleRate = 0.0;
    int lastBufferSize = 0;

    juce::String targetInputDeviceName;
    juce::String targetOutputDeviceName;
    double targetSampleRate = 0.0;
    int targetBufferSize = 0;
    bool alwaysEnforceSampleRate = false;
    double followedRateToApply = 0.0;
    juce::String pendingDefaultPresetDevice;

    // After onConfigRestored, so the preset loads against the device that's now open
    void loadPendingDefaultPreset (const juce::String& openedDeviceName)
    {
        if (pendingDefaultPresetDevice.isEmpty() || pendingDefaultPresetDevice != openedDeviceName)
            return;

        pendingDefaultPresetDevice.clear();
        juce::MessageManager::callAsync ([name = openedDeviceName] { loadDefaultPresetForOutputDevice (name); });
    }
    std::unique_ptr<juce::XmlElement> cachedAudioState;

    void scanDevices()
    {
        for (auto* type : deviceManager.getAvailableDeviceTypes())
            type->scanForDevices();
    }

    bool isDeviceAvailable(const juce::String& name, bool isInput, bool forceScan) const
    {
        if (name.isEmpty())
            return true; // No device required/specified for input

        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            if (forceScan)
                type->scanForDevices();

            if (type->getDeviceNames(isInput).contains(name)) return true;
        }
        return false;
    }

    // Opening an input, or the loopback tap, before macOS knows whether Curve may use the microphone
    // makes macOS ask, and blocks the message thread until it's answered: after wake, while devices
    // and displays come back. Asked first instead (see MicrophonePermission); true while it's being
    // asked, and what was held up runs once it's answered
    bool holdForMicrophonePermission()
    {
        if (isWaitingForMicrophone)
            return true;

        const bool usesInput = targetInputDeviceName.isNotEmpty() && opensInput();

        if (! usesInput && ! OutputInterfaceLoopbackNode::isAnyTapActiveInGraph())
            return false;

        // Replaced on disk, macOS would take Curve for another app and ask again, each time: left
        // closed until Curve is reopened (see AppReplacement)
        if (AppReplacement::holdIfReplaced())
            return true;

        auto aliveToken = isAlive;
        auto onAnswered = [this, aliveToken]
        {
            if (! aliveToken->load (std::memory_order_acquire))
                return;

            isWaitingForMicrophone = false;
            microphoneConfirmed = true;
            microphoneStatusRead = true;

            if (std::exchange (idleExitHeld, false))
                exitIdleRelease();
            else
                doResilience();
        };

        // Read once: this process keeps the answer it started with (see MicrophonePermission), so
        // reading it again, a round trip to macOS on this thread at every health check, tells nothing new
        if (! microphoneStatusRead)
        {
            if (MicrophonePermission::askIfUndetermined (onAnswered))
            {
                isWaitingForMicrophone = true;
                return true;
            }

            microphoneStatusRead = true;
        }

        // After wake or an idle release, before reopening. macOS forgets the answer when another copy
        // of Curve is given access, but this process still reads the one it started with, so CoreAudio,
        // which checks each time, is asked
        if (! microphoneConfirmed)
        {
            isWaitingForMicrophone = true;
            MicrophonePermission::checkInAnotherProcess (usesInput ? targetInputDeviceName : juce::String(), std::move (onAnswered));
            return true;
        }

        return false;
    }

    void enforceConfiguration(juce::XmlElement* savedState, bool forceTapReinit = false)
    {
        if (isRestarting) return;
        isRestarting = true;
        // Re-initialize device using saved configuration without default fallback
        deviceManager.closeAudioDevice();
        int numInputs = targetInputDeviceName.isNotEmpty() ? 256 : 0;

        if (savedState != nullptr)
        {
            if (followedRateToApply > 0.0)
                savedState->setAttribute ("audioDeviceRate", followedRateToApply); // once, on a follow switch
            else if (alwaysEnforceSampleRate && targetSampleRate > 0.0)
                savedState->setAttribute ("audioDeviceRate", targetSampleRate);
            else if (! alwaysEnforceSampleRate)
                savedState->removeAttribute ("audioDeviceRate");

            if (targetBufferSize > 0)
                savedState->setAttribute ("audioDeviceBufferSize", targetBufferSize);
        }

        // Without an input that isn't used (see AudioInputNeed), or, following, that isn't connected
        // (see isInputMissingWhileFollowing()). numInputs stays, as JUCE keeps it for the next setup
        std::unique_ptr<juce::XmlElement> withoutInput;
        if (savedState != nullptr && targetInputDeviceName.isNotEmpty() && (! opensInput() || isInputMissingWhileFollowing()))
        {
            withoutInput = std::make_unique<juce::XmlElement> (*savedState);
            withoutInput->removeAttribute ("audioInputDeviceName");
            withoutInput->removeAttribute ("audioDeviceInChans");
        }

        updateChannelsWhileClosed();
        auto error = deviceManager.initialise (numInputs, 256, withoutInput != nullptr ? withoutInput.get() : savedState, false);
        isRestarting = false;

        auto* currentDevice = deviceManager.getCurrentAudioDevice();
        if (currentDevice != nullptr && currentDevice->isPlaying() && error.isEmpty())
        {
            consecutiveEnforceFailures = 0;
            followedRateToApply = 0.0; // applied; kept for a retry if opening failed
            lastDeviceName = currentDevice->getName();
            lastInputChannels = currentDevice->getActiveInputChannels();
            lastOutputChannels = currentDevice->getActiveOutputChannels();
            lastSampleRate = currentDevice->getCurrentSampleRate();
            lastBufferSize = currentDevice->getCurrentBufferSizeSamples();

            // Adapt targets to actual hardware capabilities to prevent repeated enforcement cycles
            targetSampleRate = lastSampleRate;
            targetBufferSize = lastBufferSize;

            if (OutputInterfaceLoopbackNode::isAnyTapActiveInGraph())
            {
                OutputInterfaceLoopbackNode::ensureTapHealthy (targetOutputDeviceName,
                                                               currentDevice->getCurrentSampleRate(),
                                                               currentDevice->getCurrentBufferSizeSamples(),
                                                               forceTapReinit);
            }

            if (onConfigRestored != nullptr)
            {
                // Defer asynchronously to ensure CoreAudio device stop/restart notifications complete first
                juce::MessageManager::callAsync ([callback = onConfigRestored] {
                    if (callback)
                        callback();
                });
            }

            loadPendingDefaultPreset (currentDevice->getName());
        }
        else
        {
            consecutiveEnforceFailures++;
            lastEnforceFailureTime = juce::Time::getMillisecondCounter();
        }
    }

    void forceNullDevice()
    {
        if (isRestarting) return;
        isRestarting = true;
        // Close audio device to maintain silence when target hardware is disconnected
        deviceManager.closeAudioDevice();
        OutputInterfaceLoopbackNode::teardownTap();
        isRestarting = false;
    }

    ConfigRestoredCallback onConfigRestored;
};

AudioResilienceManager* getResilienceManager();
