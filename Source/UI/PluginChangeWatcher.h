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
#include "PluginChangesCore.h"

/*  Which plug-in formats Curve uses: the ones Scan for New Plug-ins scans, and checks for changes.
    All of them unless the user leaves one out in the Plug-in Manager.
*/
namespace PluginFormatChoice
{
    inline constexpr const char* excludedKey = "pluginFormatsExcluded";

    inline bool isIncluded (juce::PropertiesFile& props, const juce::String& formatName)
    {
        return ! juce::StringArray::fromTokens (props.getValue (excludedKey), ",", {}).contains (formatName);
    }

    inline void setIncluded (juce::PropertiesFile& props, const juce::String& formatName, bool include)
    {
        auto excluded = juce::StringArray::fromTokens (props.getValue (excludedKey), ",", {});
        excluded.removeString (formatName);

        if (! include)
            excluded.add (formatName);

        excluded.removeEmptyStrings();
        props.setValue (excludedKey, excluded.joinIntoString (","));
    }

    // Apple's AUs, built into macOS, are part of Curve whichever formats are used: calibration's
    // AUNBandEQ among them. Leaving AU out takes out only other makers' AUs
    inline bool isAlwaysKept (const juce::PluginDescription& desc)
    {
        return desc.pluginFormatName == "AudioUnit" && desc.fileOrIdentifier.containsIgnoreCase (",appl");
    }

    // As users know it: AU, not JUCE's "AudioUnit"
    inline juce::String getDisplayName (const juce::String& formatName)
    {
        return formatName == "AudioUnit" ? juce::String ("AU") : formatName;
    }
}

/*  Curve's own plug-ins for other hosts (see fx/), which Curve has built in. They aren't offered in
    its menus, nor asked about when they're installed or updated, but a preset that uses one still
    loads it, and a scan lists them in the Plug-in Manager.
*/
namespace CurveFxPlugins
{
    inline bool isOne (const juce::PluginDescription& desc)
    {
        return desc.pluginFormatName != "Internal" && desc.manufacturerName == "Curve FX";
    }

    /** Whether the bundle at this path is one. */
    bool isOne (const juce::File& bundle);
}

/*  Notices plug-ins installed, updated or removed while Curve runs, or while it wasn't running,
    and asks whether to update the plug-in list, which otherwise goes stale until a scan.

    It looks only at what's installed (an AU's version, a bundle's date), loading nothing, and
    compares that with what it saw when the user last answered, or a scan last finished. So a
    plug-in removed from the list isn't asked about as new, and a "Not Now" isn't asked again.

    Checks a little after launch, when macOS says AUs were registered or removed, and every few
    minutes. A change is asked about once it has stayed the same for a few seconds, so an
    installer that's still running isn't caught halfway.
*/
class PluginChangeWatcher final : private juce::Timer,
                                  private juce::AsyncUpdater
{
public:
    /** The first time Curve runs, plug-ins already in knownPlugins, and Apple's AUs, count as seen:
        any others are offered for a first scan, as a newly installed one would be. */
    PluginChangeWatcher (juce::AudioPluginFormatManager&, juce::PropertiesFile&, const juce::KnownPluginList& knownPlugins);
    ~PluginChangeWatcher() override;

    // Asked before asking the user: false puts the question off a little (a preset loading, a
    // scan running, a dialog open)
    std::function<bool()> canAskNow;

    // "Update List" was chosen. Given the names of updated plug-ins that Curve has had loaded since
    // it started: macOS keeps a plug-in's code loaded once it has been, so the new version of
    // one of those only runs after Curve restarts
    std::function<void (const juce::StringArray& needingRestart)> onUpdateList;

    // Each plug-in Curve creates is noted, to know which updates need a restart (see onUpdateList)
    static void noteCreated (const juce::PluginDescription&);

    static bool isEnabled (juce::PropertiesFile&);
    void setEnabled (bool);

    // What's installed now is taken as known: after a scan, or a format included or left out
    void acknowledgeCurrent();

private:
    struct Found
    {
        PluginChangesCore::Snapshot snapshot;   // key: format and identifier; value: stamp, tab, name
    };

    Found takeSnapshot() const;
    std::vector<std::string> getIncludedPrefixes() const;
    PluginChangesCore::Snapshot getAcknowledged() const;
    void setAcknowledged (const PluginChangesCore::Snapshot&);

    // The key a plug-in has in a snapshot, from its description
    static juce::String keyFor (const juce::PluginDescription&);

    void check();
    void ask (const PluginChangesCore::Snapshot& now, const PluginChangesCore::Changes&);
    void checkIn (int milliseconds);

    void timerCallback() override;
    void handleAsyncUpdate() override;

    juce::AudioPluginFormatManager& formatManager;
    juce::PropertiesFile& properties;

    PluginChangesCore::Snapshot pending;   // seen changed at the last check, to see it's settled
    bool hasPending = false, isAsking = false;

    // Curve's first run: the question offers a first scan of what's installed, rather than
    // saying plug-ins have changed
    bool isFirstScanOffer = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginChangeWatcher)
    JUCE_DECLARE_NON_COPYABLE (PluginChangeWatcher)
};
