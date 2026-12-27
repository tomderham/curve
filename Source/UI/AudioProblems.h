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
#include "IdleReleaseController.h"
#include "MicrophonePermission.h"
#include "OutputGuard.h"
#include "AudioStallWatch.h"
#include "../Plugins/OutputInterfaceLoopbackNode.h"

//==============================================================================
/** What's keeping Curve from hearing what it should, said where the user looks: the editor's status
    bar, the nodes it affects, and the menu bar panel. Each comes with what fixes it, as a click.

    Otherwise these are silent: macOS gives an app it said no to silence, not an error, and a tap
    that couldn't be made leaves Interface Loopback (In) with nothing to pass on.
*/
namespace AudioProblems
{
    enum class Fix { none, audioSettings, microphoneSettings, systemAudioSettings, lowerOversampling, largerBuffer };

    struct Problem
    {
        juce::String text;    // One line, for the status bar and the panel. Empty if there's none
        juce::String detail;  // More, for a tooltip
        Fix fix = Fix::none;

        // The nodes to mark: Audio Input, Interface Loopback (In)
        bool affectsInput = false, affectsLoopback = false;

        // Not a problem, but worth knowing on the loopback node: it captures every output, in stereo
        bool loopbackCapturesAllOutputs = false;

        bool isEmpty() const noexcept { return text.isEmpty(); }

        bool operator== (const Problem& other) const
        {
            return text == other.text && detail == other.detail && fix == other.fix
                && affectsInput == other.affectsInput && affectsLoopback == other.affectsLoopback
                && loopbackCapturesAllOutputs == other.loopbackCapturesAllOutputs;
        }

        bool operator!= (const Problem& other) const { return ! operator== (other); }
    };

    /** Whether plug-ins that take too long make the audio drop out, and turning the one that takes the
        most down: set by whoever has the graphs. Message thread. */
    inline std::function<Problem()> findOverload;
    inline std::function<void()> lowerOversampling;

    /** The button or link text for a fix. */
    inline juce::String describeFix (Fix fix)
    {
        switch (fix)
        {
            case Fix::audioSettings:       return "Audio Settings...";
            case Fix::microphoneSettings:
            case Fix::systemAudioSettings: return "Open System Settings...";
            case Fix::lowerOversampling:   return "Set Oversampling to Low";
            case Fix::largerBuffer:        return "Try a larger buffer in Audio Settings...";
            case Fix::none:                break;
        }

        return {};
    }

    namespace Detail
    {
        inline juce::uint32 readAtMs = 0;   // when find() last looked, or 0 to look again

        inline Problem find (juce::AudioDeviceManager& deviceManager)
        {
            Problem p;
            auto* device = deviceManager.getCurrentAudioDevice();

            // Since when there's been no interface: a moment without one, as it restarts for a new
            // sample rate or comes back after wake, isn't worth a warning
            static juce::uint32 noDeviceSinceMs = 0;
            const auto now = juce::Time::getMillisecondCounter();

            if (device != nullptr)
                noDeviceSinceMs = 0;
            else if (noDeviceSinceMs == 0)
                noDeviceSinceMs = juce::jmax ((juce::uint32) 1, now);

            if (device == nullptr)
            {
                // Closed on purpose while idle, and taken back when sound starts: nothing to fix
                if (auto* idle = getIdleReleaseController(); idle != nullptr && idle->isReleased())
                    return p;

                if (now - noDeviceSinceMs < 2000)
                    return p;

                p.text = "No audio interface: click to choose one in Audio Settings";
                p.detail = "Curve has no audio interface open, so it plays nothing. Choose one in Audio Settings";
                p.fix = Fix::audioSettings;
                return p;
            }

            // Otherwise a moment's silence would be a mystery
            if (const auto mutedMs = OutputGuard::lastMutedMs.load (std::memory_order_relaxed); mutedMs != 0 && now - mutedMs < 10000)
            {
                p.text = "Output muted for a moment: it was suddenly very loud";
                p.detail = "Curve does this to protect your ears from feedback. It can be turned off in Preferences > General";
                return p;
            }

            if (const auto restartedMs = AudioStallWatch::lastRestartedMs.load (std::memory_order_relaxed); restartedMs != 0 && now - restartedMs < 10000)
            {
                p.text = "The audio stopped, so Curve restarted the interface";
                p.detail = "macOS had stopped asking Curve for audio, as it can when plug-ins take nearly all the time there is. "
                           "If it happens again, bypass some plug-ins, or choose a larger buffer in Audio Settings";
                return p;
            }

            const bool inputInUse = device->getActiveInputChannels().countNumberOfSetBits() > 0;
            const auto tap = OutputInterfaceLoopbackNode::getTapStatus();
            p.loopbackCapturesAllOutputs = tap.capturesAllOutputs;

            if ((inputInUse || tap.wanted) && MicrophonePermission::isDenied())
            {
                p.affectsInput = inputInUse;
                p.affectsLoopback = tap.wanted;
                p.fix = Fix::microphoneSettings;
                p.text = inputInUse ? "Microphone access is off for Curve, so its input is silent"
                                    : "Microphone access is off for Curve, so Interface Loopback may be silent";
                p.detail = "macOS gives Curve silence from audio inputs until it's allowed. Turn Curve on in "
                           "System Settings > Privacy & Security > Microphone";
                return p;
            }

            if (tap.wanted && SystemAudioPermission::isDenied())
            {
                p.affectsLoopback = true;
                p.fix = Fix::systemAudioSettings;
                p.text = "System audio recording is off for Curve, so Interface Loopback is silent";
                p.detail = "Interface Loopback (In) records what other apps play, which macOS allows only once it's "
                           "turned on: System Settings > Privacy & Security > Screen & System Audio Recording, "
                           "under System Audio Recording Only";
                return p;
            }

            if (tap.failing)
            {
                p.affectsLoopback = true;
                p.text = "Interface Loopback couldn't start capturing from " + device->getName();
                p.detail = "macOS didn't let Curve tap the output interface. Curve keeps trying; choosing the "
                           "interface again in Audio Settings may help";
                p.fix = Fix::audioSettings;
                return p;
            }

            if (findOverload != nullptr)
                if (auto overload = findOverload(); ! overload.isEmpty())
                {
                    overload.loopbackCapturesAllOutputs = p.loopbackCapturesAllOutputs;
                    return overload;
                }

            return p;
        }
    }

    /** The problem now, if any: the most pressing one. Read again at most twice a second, as asking
        macOS about permissions isn't free and the status bar asks often. Message thread. */
    inline Problem find (juce::AudioDeviceManager& deviceManager)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        static Problem last;
        static juce::AudioDeviceManager* readFor = nullptr;

        auto& readAtMs = Detail::readAtMs;
        const auto now = juce::Time::getMillisecondCounter();

        if (readFor != &deviceManager || readAtMs == 0 || now - readAtMs >= 500)
        {
            last = Detail::find (deviceManager);
            readAtMs = juce::jmax ((juce::uint32) 1, now);
            readFor = &deviceManager;
        }

        return last;
    }

    /** Does what the problem's fix says: showAudioSettings for Audio Settings, else System Settings. */
    inline void applyFix (Fix fix, const std::function<void()>& showAudioSettings)
    {
        Detail::readAtMs = 0;   // so that what's fixed isn't shown any longer

        switch (fix)
        {
            case Fix::audioSettings:
            case Fix::largerBuffer:        if (showAudioSettings != nullptr) showAudioSettings(); break;
            case Fix::microphoneSettings:  MicrophonePermission::openSettings(); break;
            case Fix::systemAudioSettings: SystemAudioPermission::openSettings(); break;
            case Fix::lowerOversampling:   if (lowerOversampling != nullptr) lowerOversampling(); break;
            case Fix::none:                break;
        }
    }
}
