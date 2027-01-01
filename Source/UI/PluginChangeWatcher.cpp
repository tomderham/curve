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

// Before JuceHeader.h, whose "using namespace juce" makes Point and AudioBuffer ambiguous
#if defined (__APPLE__)
 #include <AudioToolbox/AudioToolbox.h>
#endif

#include "PluginChangeWatcher.h"
#include <mutex>
#include <set>

namespace
{
    constexpr const char* enabledKey = "pluginChangeCheck";
    constexpr const char* acknowledgedKey = "pluginChangeSnapshot";

    constexpr int firstCheckMs   = 15 * 1000;       // after launch, once the preset has loaded
    constexpr int periodMs       = 5 * 60 * 1000;   // for VST3 and LV2, which macOS says nothing about
    constexpr int settleMs       = 10 * 1000;       // a change seen again after this is asked about
    constexpr int putOffMs       = 30 * 1000;       // when it can't be asked about now
    constexpr int maxNamesListed = 6;

    // A snapshot's value: the stamp that changes with an update, then the name to show
    std::string makeValue (const juce::String& stamp, const juce::String& name)
    {
        return (stamp + "\t" + name.replaceCharacters ("\t\r\n", "   ")).toStdString();
    }

    // Plug-ins created since Curve started, by snapshot key. Only touched on the message thread
    std::set<juce::String>& getCreatedKeys()
    {
        static std::set<juce::String> keys;
        return keys;
    }

    // The watchers macOS's notification may reach: it's posted on any thread, and may be on its
    // way to one that's being deleted, so it's passed on only to one still here
    std::mutex& getLiveWatchersLock()
    {
        static std::mutex lock;
        return lock;
    }

    std::set<void*>& getLiveWatchers()
    {
        static std::set<void*> watchers;
        return watchers;
    }

    juce::String nameFromValue (const std::string& value)
    {
        const auto tab = value.find ('\t');
        return juce::String (tab == std::string::npos ? std::string() : value.substr (tab + 1));
    }

   #if JUCE_MAC
    // Every AU of the types JUCE's AU format lists, keyed by its type, subtype and manufacturer,
    // stamped with its version. Reads what macOS has registered, without loading any of them
    void addAudioUnits (PluginChangesCore::Snapshot& snapshot, const juce::String& prefix)
    {
        AudioComponent component = nullptr;

        for (;;)
        {
            AudioComponentDescription desc {};
            component = AudioComponentFindNext (component, &desc);

            if (component == nullptr)
                break;

            if (AudioComponentGetDescription (component, &desc) != noErr)
                continue;

            if (! (desc.componentType == kAudioUnitType_MusicDevice
                    || desc.componentType == kAudioUnitType_MusicEffect
                    || desc.componentType == kAudioUnitType_Effect
                    || desc.componentType == kAudioUnitType_Generator
                    || desc.componentType == kAudioUnitType_Panner
                    || desc.componentType == kAudioUnitType_Mixer
                    || desc.componentType == kAudioUnitType_MIDIProcessor))
                continue;

            // Curve's own, for other hosts
            if (desc.componentManufacturer == 'Crve')
                continue;

            UInt32 version = 0;
            AudioComponentGetVersion (component, &version);

            juce::String name;
            CFStringRef cfName = nullptr;

            if (AudioComponentCopyName (component, &cfName) == noErr && cfName != nullptr)
            {
                name = juce::String::fromCFString (cfName);
                CFRelease (cfName);
            }

            const auto key = prefix + juce::String::toHexString ((int) desc.componentType)
                                    + "," + juce::String::toHexString ((int) desc.componentSubType)
                                    + "," + juce::String::toHexString ((int) desc.componentManufacturer);

            snapshot[key.toStdString()] = makeValue (juce::String::toHexString ((int) version), name);
        }
    }
   #endif
}

//==============================================================================
bool CurveFxPlugins::isOne (const juce::File& bundle)
{
    // Their names all start with this: most others' bundles needn't be read
    if (! bundle.getFileName().startsWith ("Curve "))
        return false;

   #if JUCE_MAC
    const auto path = bundle.getFullPathName().toStdString();
    bool isOurs = false;

    if (auto* url = CFURLCreateFromFileSystemRepresentation (nullptr, reinterpret_cast<const UInt8*> (path.data()), (CFIndex) path.size(), true))
    {
        if (auto* info = CFBundleCopyInfoDictionaryForURL (url))
        {
            if (const auto* id = static_cast<CFStringRef> (CFDictionaryGetValue (info, kCFBundleIdentifierKey)))
                isOurs = CFGetTypeID (id) == CFStringGetTypeID() && CFStringHasPrefix (id, CFSTR ("com.thomasderham.curvefx."));

            CFRelease (info);
        }

        CFRelease (url);
    }

    return isOurs;
   #else
    return false;
   #endif
}

//==============================================================================
PluginChangeWatcher::PluginChangeWatcher (juce::AudioPluginFormatManager& formats, juce::PropertiesFile& props,
                                          const juce::KnownPluginList& knownPlugins)
    : formatManager (formats), properties (props)
{
    // The first time, only what's in the list already counts as seen, with Apple's AUs, which
    // come with macOS and are always listed: the rest is offered for a first scan, rather than
    // left unseen until the user finds Scan for New Plug-ins
    if (! properties.containsKey (acknowledgedKey))
    {
        std::set<std::string> listed;

        for (const auto& desc : knownPlugins.getTypes())
            if (const auto key = keyFor (desc); key.isNotEmpty())
                listed.insert (key.toStdString());

        const auto appleSuffix = "," + juce::String::toHexString ((int) 0x6170706c).toStdString(); // 'appl'
        PluginChangesCore::Snapshot seen;

        for (const auto& [key, value] : takeSnapshot().snapshot)
        {
            const bool isApple = key.rfind ("AudioUnit:", 0) == 0 && key.size() > appleSuffix.size()
                              && key.compare (key.size() - appleSuffix.size(), appleSuffix.size(), appleSuffix) == 0;

            if (isApple || listed.count (key) != 0)
                seen[key] = value;
        }

        setAcknowledged (seen);
        isFirstScanOffer = true;
    }

   #if JUCE_MAC
    {
        const std::lock_guard<std::mutex> lock (getLiveWatchersLock());
        getLiveWatchers().insert (this);
    }

    // Posted on whichever thread registered them, so passed to the message thread
    CFNotificationCenterAddObserver (CFNotificationCenterGetLocalCenter(), this,
                                     [] (CFNotificationCenterRef, void* observer, CFNotificationName, const void*, CFDictionaryRef)
                                     {
                                         const std::lock_guard<std::mutex> lock (getLiveWatchersLock());

                                         if (getLiveWatchers().count (observer) != 0)
                                             static_cast<PluginChangeWatcher*> (observer)->triggerAsyncUpdate();
                                     },
                                     kAudioComponentRegistrationsChangedNotification, nullptr,
                                     CFNotificationSuspensionBehaviorDeliverImmediately);
   #endif

    if (isEnabled (properties))
        checkIn (firstCheckMs);
}

PluginChangeWatcher::~PluginChangeWatcher()
{
   #if JUCE_MAC
    {
        const std::lock_guard<std::mutex> lock (getLiveWatchersLock());
        getLiveWatchers().erase (this);
    }

    CFNotificationCenterRemoveObserver (CFNotificationCenterGetLocalCenter(), this,
                                        kAudioComponentRegistrationsChangedNotification, nullptr);
   #endif

    cancelPendingUpdate();
    stopTimer();
}

bool PluginChangeWatcher::isEnabled (juce::PropertiesFile& props)
{
    return props.getBoolValue (enabledKey, true);
}

void PluginChangeWatcher::setEnabled (bool enabled)
{
    properties.setValue (enabledKey, enabled);
    hasPending = false;

    if (enabled)
    {
        // Turned back on, it starts from what's installed now, not from changes made while off
        acknowledgeCurrent();
        checkIn (periodMs);
    }
    else
    {
        stopTimer();
    }
}

void PluginChangeWatcher::acknowledgeCurrent()
{
    setAcknowledged (takeSnapshot().snapshot);
    hasPending = false;
}

//==============================================================================
juce::String PluginChangeWatcher::keyFor (const juce::PluginDescription& desc)
{
    if (desc.pluginFormatName == "AudioUnit")
    {
        // JUCE's identifier ends with the type, subtype and manufacturer, four characters each
        // and separated by commas, as in "AudioUnit:Effects/aufx,Abcd,Manu"
        const auto& id = desc.fileOrIdentifier;

        if (id.length() < 14)
            return {};

        const auto codes = id.getLastCharacters (14);

        const auto code = [&codes] (int start)
        {
            juce::uint32 value = 0;

            for (int i = 0; i < 4; ++i)
                value = (value << 8) | ((juce::uint32) codes[start + i] & 0xff);

            return juce::String::toHexString ((int) value);
        };

        return "AudioUnit:" + code (0) + "," + code (5) + "," + code (10);
    }

    return desc.pluginFormatName + ":" + desc.fileOrIdentifier;
}

void PluginChangeWatcher::noteCreated (const juce::PluginDescription& desc)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (const auto key = keyFor (desc); key.isNotEmpty())
        getCreatedKeys().insert (key);
}

//==============================================================================
PluginChangeWatcher::Found PluginChangeWatcher::takeSnapshot() const
{
    Found found;

    for (auto* format : formatManager.getFormats())
    {
        if (! format->canScanForPlugins() || ! PluginFormatChoice::isIncluded (properties, format->getName()))
            continue;

        const auto prefix = format->getName() + ":";

       #if JUCE_MAC
        if (format->getName() == juce::AudioUnitPluginFormat::getFormatName())
        {
            addAudioUnits (found.snapshot, prefix);
            continue;
        }
       #endif

        // As Scan for New Plug-ins finds them: in the folders last chosen, or the default ones
        const auto identifiers = format->getDefaultLocationsToSearch().getNumPaths() > 0
                                   ? format->searchPathsForPlugins (juce::PluginListComponent::getLastSearchPath (properties, *format), true, true)
                                   : format->searchPathsForPlugins ({}, false, true);

        for (const auto& identifier : identifiers)
        {
            // A bundle's date, as JUCE decides a VST3 needs scanning again. An LV2's URI has none,
            // so only its arriving or going is noticed
            juce::String stamp, name;

            if (juce::File::isAbsolutePath (identifier))
            {
                const juce::File file (identifier);
                if (CurveFxPlugins::isOne (file))
                    continue;

                stamp = juce::String (file.getLastModificationTime().toMilliseconds());
                name = file.getFileNameWithoutExtension();
            }
            else
            {
                name = format->getNameOfPluginFromIdentifier (identifier);
            }

            found.snapshot[(prefix + identifier).toStdString()] = makeValue (stamp, name);
        }
    }

    return found;
}

std::vector<std::string> PluginChangeWatcher::getIncludedPrefixes() const
{
    std::vector<std::string> prefixes;

    for (auto* format : formatManager.getFormats())
        if (format->canScanForPlugins() && PluginFormatChoice::isIncluded (properties, format->getName()))
            prefixes.push_back ((format->getName() + ":").toStdString());

    return prefixes;
}

PluginChangesCore::Snapshot PluginChangeWatcher::getAcknowledged() const
{
    return PluginChangesCore::decode (properties.getValue (acknowledgedKey).toStdString());
}

void PluginChangeWatcher::setAcknowledged (const PluginChangesCore::Snapshot& snapshot)
{
    properties.setValue (acknowledgedKey, juce::String (PluginChangesCore::encode (snapshot)));
}

//==============================================================================
void PluginChangeWatcher::checkIn (int milliseconds)
{
    startTimer (milliseconds);
}

void PluginChangeWatcher::timerCallback()
{
    stopTimer();
    check();

    // Unless check() asked for an earlier look, the next periodic one
    if (! isTimerRunning() && isEnabled (properties))
        startTimer (periodMs);
}

void PluginChangeWatcher::handleAsyncUpdate()
{
    // Each notification restarts the wait, so an installer registering several is one question
    if (isEnabled (properties) && ! isAsking)
        checkIn (settleMs);
}

void PluginChangeWatcher::check()
{
    if (! isEnabled (properties) || isAsking)
        return;

    const auto now = takeSnapshot().snapshot;
    const auto changes = PluginChangesCore::compare (PluginChangesCore::onlyWithPrefixes (getAcknowledged(), getIncludedPrefixes()), now);

    if (changes.isEmpty())
    {
        hasPending = false;
        return;
    }

    // Seen for the first time, or still changing: looked at again once it has settled
    if (! hasPending || pending != now)
    {
        pending = now;
        hasPending = true;
        checkIn (settleMs);
        return;
    }

    if (canAskNow != nullptr && ! canAskNow())
    {
        checkIn (putOffMs);
        return;
    }

    ask (now, changes);
}

void PluginChangeWatcher::ask (const PluginChangesCore::Snapshot& now, const PluginChangesCore::Changes& changes)
{
    const auto acknowledged = getAcknowledged();

    const auto describe = [] (size_t count, const char* what)
    {
        return juce::String ((int) count) + " " + what;
    };

    juce::StringArray parts;

    if (! changes.updated.empty())  parts.add (describe (changes.updated.size(), "updated"));
    if (! changes.added.empty())    parts.add (describe (changes.added.size(), "new"));
    if (! changes.removed.empty())  parts.add (describe (changes.removed.size(), "removed"));

    juce::StringArray lines;

    const auto list = [&] (const std::vector<std::string>& keys, const PluginChangesCore::Snapshot& from, const char* what)
    {
        for (const auto& key : keys)
            if (lines.size() < maxNamesListed)
                if (const auto found = from.find (key); found != from.end())
                    lines.add (nameFromValue (found->second) + " (" + what + ")");
    };

    list (changes.updated, now, "updated");
    list (changes.added, now, "new");
    list (changes.removed, acknowledged, "removed");

    if ((int) changes.size() > lines.size())
        lines.add ("and " + juce::String ((int) changes.size() - lines.size()) + " more");

    auto message = "Since Curve last looked, plug-ins have changed: " + parts.joinIntoString (", ") + ".\n\n"
                   + lines.joinIntoString ("\n") + "\n\n"
                   + "Update the plug-in list now? Plug-ins are scanned again only where they changed.";

    auto title = juce::String ("Plug-ins Have Changed"), yes = juce::String ("Update List");

    // Curve's first run, and only plug-ins it hasn't seen yet: a first scan, said as such
    if (isFirstScanOffer && changes.updated.empty() && changes.removed.empty())
    {
        title = "Scan Your Plug-ins?";
        yes = "Scan Now";
        message = "Curve found " + juce::String ((int) changes.added.size())
                + (changes.added.size() == 1 ? " plug-in" : " plug-ins") + " on this Mac that it hasn't scanned yet.\n\n"
                + lines.joinIntoString ("\n") + "\n\n"
                + "Scan them now, so you can add them to presets? Each is checked in a separate process, so one "
                  "that crashes can't stop Curve. You can scan later in Settings > Plug-in Manager.";
    }

    isFirstScanOffer = false;

    // Updated while loaded: Update List says so, to offer a restart once the list is updated
    juce::StringArray needingRestart;

    for (const auto& key : changes.updated)
        if (getCreatedKeys().count (juce::String (key)) > 0)
            if (const auto found = now.find (key); found != now.end())
                needingRestart.add (nameFromValue (found->second));

    isAsking = true;
    juce::Process::makeForegroundProcess(); // as Curve's other questions: not hidden behind other apps

    const auto options = juce::MessageBoxOptions()
                             .withIconType (juce::MessageBoxIconType::InfoIcon)
                             .withTitle (title)
                             .withMessage (message)
                             .withButton (yes)
                             .withButton ("Not Now");

    juce::NativeMessageBox::showAsync (options, [safeThis = juce::WeakReference<PluginChangeWatcher> (this), now, needingRestart] (int button)
    {
        if (safeThis == nullptr)
            return;

        // Answered either way: not asked about again. A scan that follows acknowledges it again
        safeThis->isAsking = false;
        safeThis->hasPending = false;
        safeThis->setAcknowledged (now);

        if (button == 0 && safeThis->onUpdateList != nullptr)
            safeThis->onUpdateList (needingRestart);
    });
}
