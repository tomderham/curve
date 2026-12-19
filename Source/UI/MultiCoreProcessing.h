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
#include "../Plugins/PluginGraph.h"

juce::ApplicationProperties& getAppProperties();

/*  Multi-Core Processing: rendering a preset's nodes on several cores, where they're on branches of
    their own, as the graph does with AudioProcessorGraph::setParallelProcessing().

    The settings, kept with the app's: whether it's on, the plug-ins excluded from it, and the load
    each plug-in was last measured at when busy, so an instrument that hasn't been played since its
    preset loaded still counts as it will when it is.
*/
namespace Curve::MultiCore
{
enum class Mode
{
    off = 0,
    automatic = 1,
    always = 2      // whatever the load: for testing, set by hand in the settings file
};

inline constexpr const char* modeKey = "multiCoreProcessing";
inline constexpr const char* excludedKey = "multiCoreExcludedPlugins";
// Saved under a new name since busy loads are averages: those saved before were single blocks,
// some far too high from one slow block, and are dropped (see saveBusyLoads())
inline constexpr const char* busyLoadsKey = "pluginBusyLoadsAveraged";
inline constexpr const char* oldBusyLoadsKey = "pluginBusyLoads";
inline constexpr const char* showLoadKey = "showProcessingLoad";

// A plug-in not measured before counts as this busy, as a fraction of the block, until it has been.
// Curve's own nodes are measured from their first block, and don't wait for notes
inline constexpr float unmeasuredPluginLoad = 0.1f;

inline Mode getMode()
{
    if (auto* settings = getAppProperties().getUserSettings())
        return (Mode) juce::jlimit (0, 2, settings->getIntValue (modeKey, (int) Mode::automatic));

    return Mode::automatic;
}

inline void setMode (Mode mode)
{
    if (auto* settings = getAppProperties().getUserSettings())
    {
        settings->setValue (modeKey, (int) mode);
        settings->saveIfNeeded();
    }
}

inline juce::AudioProcessorGraph::ParallelMode toGraphMode (Mode mode)
{
    switch (mode)
    {
        case Mode::off:       return juce::AudioProcessorGraph::ParallelMode::off;
        case Mode::automatic: return juce::AudioProcessorGraph::ParallelMode::automatic;
        case Mode::always:    return juce::AudioProcessorGraph::ParallelMode::always;
    }

    return juce::AudioProcessorGraph::ParallelMode::automatic;
}

/** What a plug-in is known by in these settings: its identifier, the same for every instance of
    it. Empty for Curve's own nodes. */
inline juce::String getPluginKey (const juce::AudioProcessor& processor)
{
    if (auto* instance = dynamic_cast<const juce::AudioPluginInstance*> (&processor))
    {
        const auto description = instance->getPluginDescription();

        if (description.pluginFormatName != "Internal")
            return description.createIdentifierString();
    }

    return {};
}

//==============================================================================
inline juce::StringArray getExcluded()
{
    if (auto* settings = getAppProperties().getUserSettings())
        return juce::StringArray::fromLines (settings->getValue (excludedKey));

    return {};
}

inline bool isExcluded (const juce::String& key)
{
    return key.isNotEmpty() && getExcluded().contains (key);
}

inline void setExcluded (const juce::String& key, bool shouldBeExcluded)
{
    if (key.isEmpty())
        return;

    auto excluded = getExcluded();
    excluded.removeString (key);

    if (shouldBeExcluded)
        excluded.add (key);

    excluded.removeEmptyStrings();

    if (auto* settings = getAppProperties().getUserSettings())
    {
        settings->setValue (excludedKey, excluded.joinIntoString ("\n"));
        settings->saveIfNeeded();
    }
}

//==============================================================================
/** Whether the editor shows each node's load: for diagnosing, so off unless asked for. */
inline std::atomic<bool>& loadShownFlag()
{
    static std::atomic<bool> shown { false };
    return shown;
}

inline bool isLoadShown()  { return loadShownFlag().load (std::memory_order_relaxed); }

inline void loadLoadShownSetting()
{
    if (auto* settings = getAppProperties().getUserSettings())
        loadShownFlag().store (settings->getBoolValue (showLoadKey, false), std::memory_order_relaxed);
}

inline void setLoadShown (bool shouldBeShown)
{
    loadShownFlag().store (shouldBeShown, std::memory_order_relaxed);

    if (auto* settings = getAppProperties().getUserSettings())
    {
        settings->setValue (showLoadKey, shouldBeShown);
        settings->saveIfNeeded();
    }
}

//==============================================================================
/** Each plug-in's busy load, as saved. */
inline std::map<juce::String, float> getSavedBusyLoads()
{
    std::map<juce::String, float> loads;

    if (auto* settings = getAppProperties().getUserSettings())
        if (auto xml = settings->getXmlValue (busyLoadsKey))
            for (auto* e : xml->getChildIterator())
                loads[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("busy");

    return loads;
}

/** Saves the busy loads of the plug-ins in these graphs, about once a minute. A saved load falls a
    little each time a plug-in doesn't reach it, so one that's become lighter is counted lighter
    over the next half hour or so, rather than at once, as a quiet minute would make it. */
inline void saveBusyLoads (std::initializer_list<juce::AudioProcessorGraph*> graphs)
{
    auto loads = getSavedBusyLoads();
    auto changed = false;
    std::map<juce::String, float> measured;

    for (auto* graph : graphs)
        if (graph != nullptr)
            for (auto* node : graph->getNodes())
                if (auto* processor = node->getProcessor())
                    if (const auto key = getPluginKey (*processor); key.isNotEmpty())
                        measured[key] = juce::jmax (measured[key], node->getProcessingLoad().busy);

    for (const auto& [key, busy] : measured)
    {
        const auto saved = loads.count (key) > 0 ? loads[key] : 0.0f;
        const auto updated = juce::jmax (busy, saved * 0.98f);

        if (std::abs (updated - saved) > 0.001f)
        {
            loads[key] = updated;
            changed = true;
        }
    }

    auto* settings = getAppProperties().getUserSettings();

    if (settings != nullptr && settings->containsKey (oldBusyLoadsKey))
        settings->removeValue (oldBusyLoadsKey);

    if (! changed)
        return;

    juce::XmlElement xml ("BUSYLOADS");

    for (const auto& [key, busy] : loads)
    {
        auto* e = xml.createNewChildElement ("PLUGIN");
        e->setAttribute ("id", key);
        e->setAttribute ("busy", juce::String (busy, 4));
    }

    if (settings != nullptr)
        settings->setValue (busyLoadsKey, &xml);
}

//==============================================================================
/** For one node: keeps the Master node, which writes the bus between the preset and the master,
    and a plug-in excluded, on the rendering thread; and, the first time, gives a plug-in the busy
    load it was last saved at. */
inline void applyToNode (juce::AudioProcessorGraph::Node& node, const juce::StringArray& excluded,
                         std::optional<std::map<juce::String, float>>& savedLoads)
{
    static const juce::Identifier hintedProp { "multiCoreLoadHinted" };

    auto* processor = node.getProcessor();

    if (processor == nullptr)
        return;

    const auto key = getPluginKey (*processor);
    node.setRunsOnRenderingThread (PluginGraph::isMasterBusNode (*processor)
                                   || (key.isNotEmpty() && excluded.contains (key)));

    if (key.isEmpty() || node.properties.contains (hintedProp))
        return;

    node.properties.set (hintedProp, true);

    if (! savedLoads.has_value())
        savedLoads = getSavedBusyLoads();

    const auto it = savedLoads->find (key);
    node.setBusyLoadHint (it != savedLoads->end() ? it->second : unmeasuredPluginLoad);
}

/** For every node of the graph (see applyToNode()). Call when the exclusions change. A node added
    is given its own by PluginGraph::addPinnedNode(), before it can play. */
inline void applyToNodes (juce::AudioProcessorGraph& graph)
{
    const auto excluded = getExcluded();
    std::optional<std::map<juce::String, float>> savedLoads;

    for (auto* node : graph.getNodes())
        applyToNode (*node, excluded, savedLoads);
}

/** For a node just added, before the graph's rebuilt to play it: a plug-in excluded never runs
    beside the others, even for the blocks before the graph's change is heard of. */
inline void applyToNode (juce::AudioProcessorGraph::Node& node)
{
    std::optional<std::map<juce::String, float>> savedLoads;
    applyToNode (node, getExcluded(), savedLoads);
}
} // namespace Curve::MultiCore
