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
#include <array>
#include "../Plugins/PluginGraph.h"
#include "SessionRecoveryCore.h"

juce::PropertiesFile* getUserSettings();
juce::String getMacOSOutputDeviceUID (const juce::String& juceDeviceName);

//==============================================================================
/** Keeps the loaded preset's unsaved changes, plug-ins' settings included, to restore when Curve
    opens again (see SessionRecoveryCore for when it asks first), and the master's alongside. Each
    setting is in General Preferences:

    - Keep unsaved changes when Curve quits: kept once, as it quits.
    - Save them every few minutes, in case Curve crashes: while there may be something new,
      which asks every plug-in for its state, as saving does. Some plug-ins hold up their audio
      while they report it, so it's off unless chosen. A clean quit discards what's been saved.

    The changes are kept in one file, written in place of the last: the preset's, and the
    master's, each there only while it has some. Each part goes once there's nothing in it to
    keep: its preset saved or another loaded. The file goes once neither has any, or both
    settings are off. With both off, it's never written, and Curve behaves as it always has.
*/
class SessionRecovery final : private juce::Timer,
                              private juce::ChangeListener
{
public:
    //==============================================================================
    static inline const char* keepOnQuitKey = "keepUnsavedChangesOnQuit";
    static inline const char* saveForCrashesKey = "saveUnsavedChangesForCrashes";

    // Set while Curve asks about kept changes: quitting before answering, it asks again next time
    static inline const char* askingKey = "askingAboutUnsavedChanges";

    static constexpr int snapshotIntervalSeconds = 5 * 60;

    static bool isKeepOnQuitEnabled()      { return getSetting (keepOnQuitKey, true); }
    static bool isSaveForCrashesEnabled()  { return getSetting (saveForCrashesKey, false); }
    static bool wasLeftUnanswered()        { return getSetting (askingKey, false); }

    /** While the prompt about changes kept from before is open (or, before it's decided, left open
        last time). Presets aren't loaded meanwhile, as the answer may replace what they'd load */
    static bool isAsking()                 { return wasLeftUnanswered() || showingStartupAlert.load(); }

    /** While Curve asks whether to open its last preset after it didn't shut down cleanly, with no
        changes kept: presets wait, as for the prompt above, but nothing's saved, so it isn't taken
        as left unanswered next time */
    static void setShowingStartupAlert (bool isShowing)   { showingStartupAlert.store (isShowing); }

    static void setKeepOnQuitEnabled (bool shouldKeep)    { setSetting (keepOnQuitKey, shouldKeep); }
    static void setSaveForCrashesEnabled (bool shouldSave) { setSetting (saveForCrashesKey, shouldSave); }
    static void setAsking (bool isAsking)                  { setSetting (askingKey, isAsking); }

    static juce::File getFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Application Support")
                   .getChildFile (juce::JUCEApplication::getInstance()->getApplicationName())
                   .getChildFile ("Unsaved Changes.xml");
    }

    // The graphs whose changes are kept
    enum class Part { preset, master };

    static void discard()   { getFile().deleteFile(); }

    // One part's changes, leaving the other's; the file goes if that leaves none
    static void discard (Part part)
    {
        if (! getFile().existsAsFile())
            return;

        auto xml = juce::parseXMLIfTagMatches (getFile(), rootTag);

        if (xml == nullptr || findPart (*xml, part) == nullptr)
            return;

        // The root's own child: the preset's graph, or the master's element holding its graph
        xml->removeChildElement (part == Part::preset ? xml->getChildByName ("FILTERGRAPH")
                                                      : xml->getChildByName (masterTag),
                                 true);

        if (findPart (*xml, Part::preset) == nullptr && findPart (*xml, Part::master) == nullptr)
            discard();
        else
            xml->writeTo (getFile(), {});
    }

    //==============================================================================
    struct Kept
    {
        juce::File preset;              // none if they're to an untitled preset
        juce::String deviceUID, deviceName;
        juce::Time keptAt;
        juce::int64 presetModified = 0; // the preset file's modification time when they were kept
        std::unique_ptr<juce::XmlElement> graph;    // none if there are no changes to the preset

        // Changes to the master, as for the preset's
        juce::File masterPreset;
        juce::int64 masterPresetModified = 0;
        std::unique_ptr<juce::XmlElement> master;   // none if there are no changes to the master

        bool isForPreset() const         { return preset != juce::File(); }
        bool presetChangedSince() const  { return changedSince (preset, presetModified); }
        bool masterPresetChangedSince() const  { return changedSince (masterPreset, masterPresetModified); }

        juce::String describePreset() const
        {
            return isForPreset() ? juce::String ("\"") + preset.getFileNameWithoutExtension()
                                     + juce::String ("\"")
                                 : juce::String ("an untitled preset");
        }

        juce::String describeMasterPreset() const
        {
            return masterPreset != juce::File()
                       ? juce::String ("the master preset \"") + masterPreset.getFileNameWithoutExtension()
                             + juce::String ("\"")
                       : juce::String ("an untitled master preset");
        }

    private:
        static bool changedSince (const juce::File& f, juce::int64 modified)
        {
            return f.existsAsFile() && f.getLastModificationTime().toMilliseconds() != modified;
        }
    };

    static std::unique_ptr<Kept> read()
    {
        auto xml = juce::parseXMLIfTagMatches (getFile(), rootTag);

        if (xml == nullptr)
            return nullptr;

        auto* graphXml = findPart (*xml, Part::preset);
        auto* masterElement = xml->getChildByName (masterTag);
        auto* masterXml = findPart (*xml, Part::master);

        if (graphXml == nullptr && masterXml == nullptr)
            return nullptr;

        const auto fileFrom = [] (const juce::String& path)
        {
            return path.isNotEmpty() && juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
        };

        auto kept = std::make_unique<Kept>();
        kept->deviceUID = xml->getStringAttribute ("deviceUID");
        kept->deviceName = xml->getStringAttribute ("deviceName");
        kept->keptAt = juce::Time (xml->getStringAttribute ("keptAt").getLargeIntValue());

        if (graphXml != nullptr)
        {
            kept->preset = fileFrom (xml->getStringAttribute ("preset"));
            kept->presetModified = xml->getStringAttribute ("presetModified").getLargeIntValue();
            kept->graph = std::make_unique<juce::XmlElement> (*graphXml);
        }

        if (masterXml != nullptr)
        {
            kept->masterPreset = fileFrom (masterElement->getStringAttribute ("preset"));
            kept->masterPresetModified = masterElement->getStringAttribute ("presetModified").getLargeIntValue();
            kept->master = std::make_unique<juce::XmlElement> (*masterXml);
        }

        return kept;
    }

    //==============================================================================
    // The preset's graph and the master's, which may be replaced or gone; the output interface's
    // name; and whether a preset is loading, when the graph is half built
    SessionRecovery (std::function<PluginGraph*()> graphGetter,
                     std::function<PluginGraph*()> masterGetter,
                     std::function<juce::String()> deviceNameGetter,
                     std::function<bool()> isLoadingGetter)
        : getDeviceName (std::move (deviceNameGetter)),
          isLoading (std::move (isLoadingGetter))
    {
        watches[(int) Part::preset].get = std::move (graphGetter);
        watches[(int) Part::master].get = std::move (masterGetter);
    }

    ~SessionRecovery() override  { stopWatching(); }

    // Once Curve has opened its preset, and decided what to do with any changes kept: from then on,
    // what's loaded is what to keep
    void start()
    {
        hasStarted = true;
        settingsChanged();
    }

    void settingsChanged()
    {
        if (! hasStarted)
            return;

        if (! (isKeepOnQuitEnabled() || isSaveForCrashesEnabled()))
        {
            stopWatching();
            discard();
            return;
        }

        startWatching();

        for (auto& w : watches)
        {
            if (isSaveForCrashesEnabled())
            {
                if (auto* g = w.graph.get())
                    g->watchPluginStates();

                // Changes made before it was watching are only found by looking
                w.mayHaveChanged = true;
            }
            else if (auto* g = w.graph.get())
            {
                // Only saving for crashes asks: keeping them on quit looks at the graph then
                g->stopWatchingPluginStates();
            }
        }
    }

    // As Curve quits, before the graph goes
    void quitting()
    {
        if (! hasStarted)
            return; // Still asking about changes kept from before: left as they are

        checkPresetsReplaced();

        if (isKeepOnQuitEnabled())
            keep ({ true, true });
        else
            discard();

        stopWatching();
        hasStarted = false;
    }

private:
    static inline const char* rootTag = "CURVEUNSAVEDCHANGES";
    static inline const char* masterTag = "MASTER";   // holds the master's graph, and its preset's file
    static inline std::atomic<bool> showingStartupAlert { false };

    // The preset's graph is the root's FILTERGRAPH; the master's, MASTER's
    static juce::XmlElement* findPart (const juce::XmlElement& root, Part part)
    {
        if (part == Part::preset)
            return root.getChildByName ("FILTERGRAPH");

        auto* master = root.getChildByName (masterTag);
        return master != nullptr ? master->getChildByName ("FILTERGRAPH") : nullptr;
    }

    // One graph, and what's known of its changes
    struct Watch
    {
        std::function<PluginGraph*()> get;
        juce::WeakReference<PluginGraph> graph;
        juce::uint32 lastGeneration = 0, lastSaveGeneration = 0;
        juce::File keptFor; // The preset file the graph had when it was last kept or found as saved
        bool mayHaveChanged = false;
    };

    std::array<Watch, 2> watches;   // by Part
    std::function<juce::String()> getDeviceName;
    std::function<bool()> isLoading;

    bool hasStarted = false;
    int secondsToSnapshot = snapshotIntervalSeconds;

    static bool getSetting (const char* key, bool defaultValue)
    {
        if (auto* s = getUserSettings())
            return s->getBoolValue (key, defaultValue);
        return defaultValue;
    }

    static void setSetting (const char* key, bool value)
    {
        if (auto* s = getUserSettings())
        {
            s->setValue (key, value);
            s->saveIfNeeded();
        }
    }

    void startWatching()
    {
        bool anyNew = false;

        for (auto& w : watches)
        {
            auto* g = w.get != nullptr ? w.get() : nullptr;

            if (g == nullptr || g == w.graph.get())
                continue;

            stopWatching (w);
            w.graph = g;
            g->addChangeListener (this);
            w.lastGeneration = g->getGraphGeneration();
            w.lastSaveGeneration = g->getSaveGeneration();
            w.keptFor = g->getFile();
            w.mayHaveChanged = g->hasChangedSinceSaved();
            anyNew = true;
        }

        if (anyNew)
        {
            secondsToSnapshot = snapshotIntervalSeconds;
            startTimer (1000);
        }
    }

    void stopWatching (Watch& w)
    {
        if (auto* g = w.graph.get())
            g->removeChangeListener (this);

        w.graph = nullptr;
    }

    void stopWatching()
    {
        stopTimer();

        for (auto& w : watches)
            stopWatching (w);
    }

    // Saved, or another preset loaded: what's kept of it is out of date
    void checkPresetsReplaced()
    {
        for (int i = 0; i < (int) watches.size(); ++i)
        {
            auto& w = watches[(size_t) i];
            auto* g = w.graph.get();

            if (g == nullptr || (g->getGraphGeneration() == w.lastGeneration && g->getSaveGeneration() == w.lastSaveGeneration))
                continue;

            w.lastGeneration = g->getGraphGeneration();
            w.lastSaveGeneration = g->getSaveGeneration();
            w.keptFor = g->getFile();
            w.mayHaveChanged = false;
            g->takePluginStateTouched();
            discard ((Part) i);
        }
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        checkPresetsReplaced();

        for (auto& w : watches)
        {
            if (auto* g = w.graph.get())
            {
                // Not as a load completes, which clears the flag
                w.mayHaveChanged = w.mayHaveChanged || g->hasChangedSinceSaved();

                // Any plug-ins added
                if (isSaveForCrashesEnabled())
                    g->watchPluginStates();
            }
        }
    }

    void timerCallback() override
    {
        checkPresetsReplaced();

        if (! isSaveForCrashesEnabled() || --secondsToSnapshot > 0)
            return;

        secondsToSnapshot = snapshotIntervalSeconds;

        std::array<bool, 2> refresh {};

        for (size_t i = 0; i < watches.size(); ++i)
        {
            auto& w = watches[i];
            auto* g = w.graph.get();

            if (g == nullptr)
                continue;

            // Renamed or moved to the Trash in Save Preset since it was kept, which neither changes the
            // graph nor saves it: kept again, so what's kept doesn't name a preset that's gone
            if (g->getFile() != w.keptFor)
                w.mayHaveChanged = true;

            // Only asking the plug-ins for their states when something may have changed since last
            // time, and only that graph's: what's kept of the other is still so
            const bool touched = g->takePluginStateTouched();
            refresh[i] = w.mayHaveChanged || touched;
        }

        if (refresh[0] || refresh[1])
        {
            const auto done = keep (refresh);

            for (size_t i = 0; i < watches.size(); ++i)
                if (refresh[i])
                    watches[i].mayHaveChanged = ! done[i];
        }
    }

    // Writes the graphs asked for as they are now, each only if it isn't as saved, keeping what's
    // kept already of the others; and discards the file if that leaves nothing. For each graph,
    // false if it can't tell yet: a preset loading, or a plug-in still loading or missing, which
    // the graph doesn't have, so what's kept of it already is left as it is
    std::array<bool, 2> keep (std::array<bool, 2> refresh)
    {
        std::array<bool, 2> done {};
        std::array<std::unique_ptr<juce::XmlElement>, 2> parts;
        std::unique_ptr<juce::XmlElement> existing;

        for (size_t i = 0; i < watches.size(); ++i)
        {
            auto& w = watches[i];
            auto* g = w.graph.get();

            if (refresh[i] && g != nullptr && ! isLoading() && g->isFullyLoaded())
            {
                auto current = g->createXml();
                w.keptFor = g->getFile();
                done[i] = true;

                if (! g->differsFromSaved (*current))
                    continue;

                const auto preset = g->getFile().existsAsFile() ? g->getFile() : juce::File();
                auto part = std::make_unique<juce::XmlElement> (masterTag);
                part->setAttribute ("preset", preset.getFullPathName());
                part->setAttribute ("presetModified", juce::String (preset.existsAsFile() ? preset.getLastModificationTime().toMilliseconds() : 0));
                part->addChildElement (current.release());
                parts[i] = std::move (part);
                continue;
            }

            // As kept already
            if (existing == nullptr)
                existing = juce::parseXMLIfTagMatches (getFile(), rootTag);

            if (existing == nullptr)
                continue;

            if (auto* graphXml = findPart (*existing, (Part) i))
            {
                auto part = std::make_unique<juce::XmlElement> (masterTag);
                auto* holder = (Part) i == Part::master ? existing->getChildByName (masterTag) : existing.get();
                part->setAttribute ("preset", holder->getStringAttribute ("preset"));
                part->setAttribute ("presetModified", holder->getStringAttribute ("presetModified"));
                holder->removeChildElement (graphXml, false);
                part->addChildElement (graphXml);
                parts[i] = std::move (part);
            }
        }

        // Neither could tell: what's kept is left as it is
        if (! (done[0] || done[1]))
            return done;

        auto& presetPart = parts[(size_t) Part::preset];
        auto& masterPart = parts[(size_t) Part::master];

        if (presetPart == nullptr && masterPart == nullptr)
        {
            discard();
            return done;
        }

        const auto deviceName = getDeviceName();

        juce::XmlElement root (rootTag);
        root.setAttribute ("deviceName", deviceName);
        root.setAttribute ("deviceUID", deviceName.isNotEmpty() ? getMacOSOutputDeviceUID (deviceName) : juce::String());
        root.setAttribute ("keptAt", juce::String (juce::Time::currentTimeMillis()));

        // The preset's graph at the root, with its file as the root's attributes, as before there
        // was a master
        if (presetPart != nullptr)
        {
            root.setAttribute ("preset", presetPart->getStringAttribute ("preset"));
            root.setAttribute ("presetModified", presetPart->getStringAttribute ("presetModified"));
            auto* graphXml = presetPart->getChildByName ("FILTERGRAPH");
            presetPart->removeChildElement (graphXml, false);
            root.addChildElement (graphXml);
        }

        if (masterPart != nullptr)
            root.addChildElement (masterPart.release());

        // In place of the last, through a temporary file, so a crash while writing leaves that
        getFile().getParentDirectory().createDirectory();

        if (! root.writeTo (getFile(), {}))
            done = {};

        return done;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionRecovery)
};
