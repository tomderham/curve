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

#include <map>
#include <memory>
#include "SavedPath.h"

/*  Scenes: presets that share their plug-ins and connections.

    Each scene is an ordinary preset file holding its whole graph, as it sounds, so older
    versions of Curve open it as a preset. Scenes that share have the same sceneGroup on
    FILTERGRAPH, and are equals: none is the original. Each scene has its own bypass for every node, and its own state for nodes
    marked varyByScene; everything else is shared. Saving a scene rewrites the others of its
    group from it, keeping those parts of theirs.

    Needs juce_core only, so tests/preset-scenes can check it.
*/
namespace Curve::Scenes
{
inline constexpr const char* groupAttribute = "sceneGroup";
inline constexpr const char* varyAttribute  = "varyByScene";
inline constexpr const char* mutedAttribute = "muted";
inline constexpr const char* tempoAttribute = "tempo";
inline constexpr const char* timeSignatureAttribute = "timeSignature"; // e.g. "3/4"; none is 4/4
inline constexpr const char* windowsLockedAttribute = "pluginWindowsLocked"; // its plug-in windows locked in place

// The size of the editor's graph, which the nodes' positions are fractions of. Saving a scene
// writes it to the others, as it does where the nodes are, but scenes that differ still share
// their graph: it's only how they're shown
inline constexpr const char* editorWidthAttribute  = "editorWidth";
inline constexpr const char* editorHeightAttribute = "editorHeight";

/** What saving the live graph would do to the preset file it's saved over. A plug-in that's still
    loading, or didn't load, isn't in the graph, so the file would lose it, with its settings,
    connections and MIDI mappings. */
enum class SaveCheck
{
    complete,           // nothing's lost
    stillLoading,       // not yet: it's there once it's loaded
    removesPlugins      // a file that has them would lose the plug-ins that didn't load
};

inline SaveCheck checkSave (bool isStillLoading, bool arePluginsMissing, bool replacesFile)
{
    if (isStillLoading)
        return SaveCheck::stillLoading; // a new file too, as it'd be saved without them

    return arePluginsMissing && replacesFile ? SaveCheck::removesPlugins : SaveCheck::complete;
}

/** Removes what a plug-in's description records about when it was read, which is new each
    time the plug-in is created, and its version, which an update changes, so a preset just
    loaded and saved has the same description, even with an updated plug-in.
*/
inline void removeDescriptionTimes (juce::XmlElement& node)
{
    if (auto* plugin = node.getChildByName ("PLUGIN"))
    {
        plugin->removeAttribute ("infoUpdateTime");
        plugin->removeAttribute ("fileTime");
        plugin->removeAttribute ("version");
    }
}

/** Whether a node attribute is about its plug-in window: where it is, its size, which display it's
    on, how far forward it is, what it shows, whether it's open, and whether it opens with the preset
    (every one of PluginWindow::getArrangementProps(), which tests/preset-scenes checks). Each scene has its own, so one scene can show the windows
    of the instruments it uses, and just opening or moving a window isn't a change to the shared graph.
*/
inline bool isWindowAttribute (const juce::String& name)
{
    for (const auto* prefix : { "uiopen_", "uiLastX_", "uiLastY_", "uiLastW_", "uiLastH_",
                                "uiDisplay_", "uiDisplayX_", "uiDisplayY_", "uiStack_", "uiOnTop_",
                                "uiCropL_", "uiCropT_", "uiCropR_", "uiCropB_", "uiZoomW_", "uiZoomH_",
                                "uiCompact_", "uiCompactW_", "uiCompactH_", "uiCompactCtl_", "uiCompactPrg_",
                                "uiView_", "uiSpectrum_" })
        if (name.startsWith (prefix))
            return true;

    return name == "openWithPreset";
}

inline void removeWindowAttributes (juce::XmlElement& node)
{
    for (int i = node.getNumAttributes(); --i >= 0;)
        if (isWindowAttribute (node.getAttributeName (i)))
            node.removeAttribute (node.getAttributeName (i));
}

// Marks a preset whose window layout says which windows open with it, in their uiopen_
// attributes. Before, only the windows of nodes set to openWithPreset opened, and uiopen_ said
// only which happened to be open when it was saved
inline constexpr const char* windowLayoutAttribute = "windowLayout";

/** Gives a preset from before window layouts the layout it opened with: the plug-in windows of
    the nodes set to open with it, where they were saved. Nothing else changes. */
inline void upgradeWindowLayout (juce::XmlElement& graph)
{
    if (graph.getBoolAttribute (windowLayoutAttribute))
        return;

    for (auto* node : graph.getChildWithTagNameIterator ("FILTER"))
    {
        const bool opens = node->getBoolAttribute ("openWithPreset");

        for (int i = node->getNumAttributes(); --i >= 0;)
            if (node->getAttributeName (i).startsWith ("uiopen_"))
                node->removeAttribute (node->getAttributeName (i));

        node->removeAttribute ("openWithPreset");

        if (opens)
            node->setAttribute ("uiopen_Normal", 1);
    }

    graph.setAttribute (windowLayoutAttribute, 1);
}

/** Gives a preset's MIDI mappings the same range they had when it was saved. A mapping's From and To
    are shares of its parameter's range, so where a later version of Curve gave a parameter a wider
    range, or more choices, they'd reach further than they did. Nothing else changes.

    Raise mappingRangesVersion, and add what changed to the list, whenever a built-in parameter's
    range or number of choices changes, with that version. The version is on the mappings, not the preset, as they're
    copied from one scene to another. */
inline constexpr const char* mappingRangesAttribute = "ranges";
inline constexpr int mappingRangesVersion = 2;

inline void upgradeMidiMappings (juce::XmlElement& graph)
{
    auto* mappings = graph.getChildByName ("MIDIMAPPINGS");

    const int savedVersion = mappings != nullptr ? mappings->getIntAttribute (mappingRangesAttribute) : mappingRangesVersion;

    if (savedVersion >= mappingRangesVersion)
        return;

    // The version that changed it, and the old range's ends, as shares of the new one
    struct Change { int version; const char* node; const char* parameter; double from, to; };
    static constexpr Change changes[]
    {
        { 1, "IR Loader",  "level",        0.25, 0.75 },       // +/-24 dB, then +/-48 dB
        { 1, "Reverb",     "character",    0.0,  4.0 / 5.0 },  // Spring added
        { 1, "Compressor", "model",        0.0,  3.0 / 6.0 },  // FET, Variable-Mu and Tube Opto added
        { 1, "Drive",      "boostCircuit", 0.0,  2.0 / 3.0 },  // Tube added
        { 1, "Saturation", "boostCircuit", 0.0,  2.0 / 3.0 },
        { 2, "Guitar Amp", "model",        0.0,  3.0 / 4.0 },  // British 80 added
    };

    std::map<int, juce::String> nodes;

    for (auto* node : graph.getChildWithTagNameIterator ("FILTER"))
        if (const auto* plugin = node->getChildByName ("PLUGIN"); plugin != nullptr && plugin->getStringAttribute ("format") == "Internal")
            nodes[node->getIntAttribute ("uid")] = plugin->getStringAttribute ("file");

    for (auto* m : mappings->getChildWithTagNameIterator ("MAPPING"))
    {
        const auto node = nodes.find (m->getIntAttribute ("node"));

        if (node == nodes.end() || m->getStringAttribute ("target") != "parameter")
            continue;

        for (const auto& c : changes)
        {
            if (savedVersion >= c.version || node->second != c.node || m->getStringAttribute ("paramID") != c.parameter)
                continue;

            for (const auto& [name, otherwise] : { std::pair ("min", 0.0), std::pair ("max", 1.0) })
                m->setAttribute (name, c.from + (c.to - c.from) * m->getDoubleAttribute (name, otherwise));
        }
    }

    mappings->setAttribute (mappingRangesAttribute, mappingRangesVersion);
}

/** Presets from before files' paths were saved from ~ (see SavedPath.h) have them in full, with the
    user's name. A node that isn't changed is saved as its file has it, so they're put right as
    they're read, or they'd keep the name however often they're saved. */
inline void upgradeFilePaths (juce::XmlElement& graph)
{
    // As AudioProcessor::copyXmlToBinary() writes it: this, the text's length, the text and a zero
    constexpr juce::uint32 xmlMagic = 0x21324356;
    constexpr size_t headerSize = 8;

    static const juce::StringArray nodesWithFiles { "IR Loader", "NAM Loader", "Matrix Convolver", "Score Viewer", "Player", "LoopPlayer" };

    for (auto* node : graph.getChildWithTagNameIterator ("FILTER"))
    {
        const auto* plugin = node->getChildByName ("PLUGIN");
        auto* state = node->getChildByName ("STATE");

        if (plugin == nullptr || state == nullptr || plugin->getStringAttribute ("format") != "Internal"
            || ! nodesWithFiles.contains (plugin->getStringAttribute ("file")))
            continue;

        juce::MemoryBlock data;

        if (! data.fromBase64Encoding (state->getAllSubText()) || data.getSize() <= headerSize
            || juce::ByteOrder::littleEndianInt (data.getData()) != xmlMagic)
            continue;

        const auto text = juce::String::fromUTF8 (static_cast<const char*> (data.getData()) + headerSize, (int) (data.getSize() - headerSize));
        auto xml = juce::parseXML (text);

        if (xml == nullptr)
            continue;

        bool changed = false;

        const auto upgrade = [&changed] (juce::XmlElement& e, const auto& self) -> void
        {
            for (const auto* name : { "file", "path", "root" })
            {
                const auto path = e.getStringAttribute (name);

                if (const auto saved = SavedPath::fromPath (path); saved != path)
                {
                    e.setAttribute (name, saved);
                    changed = true;
                }
            }

            for (auto* child : e.getChildIterator())
                self (*child, self);
        };

        upgrade (*xml, upgrade);

        if (! changed)
            continue;

        const auto upgraded = xml->toString (juce::XmlElement::TextFormat().singleLine());
        juce::MemoryBlock out;
        {
            juce::MemoryOutputStream stream (out, false);
            stream.writeInt ((int) xmlMagic);
            stream.writeInt ((int) upgraded.getNumBytesAsUTF8());
            stream.write (upgraded.toRawUTF8(), upgraded.getNumBytesAsUTF8() + 1);
        }

        state->deleteAllTextElements();
        state->addTextElement (out.toBase64Encoding());
    }
}

/** The Audio Input and Audio Output nodes, whose channel count is the audio interface's, not
    something set in the preset: it's whatever interface was in use when the scene was saved.
    It's in their LAYOUT, and in numInputs and numOutputs on their PLUGIN description. And the
    ends of the master's bus, Master and From Preset, whose channel count is the bus's setting.
*/
inline bool isAudioDeviceNode (const juce::XmlElement& node)
{
    auto* plugin = node.getChildByName ("PLUGIN");
    if (plugin == nullptr || ! plugin->getStringAttribute ("format").equalsIgnoreCase ("Internal"))
        return false;

    for (const auto* name : { "Audio Input", "Audio Output", "Master", "From Preset" })
        if (plugin->getStringAttribute ("name").equalsIgnoreCase (name)
            || plugin->getStringAttribute ("file").equalsIgnoreCase (name))
            return true;

    return false;
}

/** The graph's I/O nodes and meters, which can't be bypassed (see PluginGraph::canBeBypassed()),
    so are added to another scene as they are.
*/
inline bool isNeverBypassed (const juce::XmlElement& node)
{
    auto* plugin = node.getChildByName ("PLUGIN");
    if (plugin == nullptr || ! plugin->getStringAttribute ("format").equalsIgnoreCase ("Internal"))
        return false;

    // And those with no audio or MIDI to bypass (see PluginGraph::canBeBypassed())
    for (const auto* name : { "Audio Input", "Audio Output", "MIDI Input", "MIDI Output", "Meter", "Score Viewer", "Music Remote", "Transport", "Tuner", "IR Capture", "NAM Capture",
                              "Master", "From Preset" })
        if (plugin->getStringAttribute ("name").equalsIgnoreCase (name)
            || plugin->getStringAttribute ("file").equalsIgnoreCase (name))
            return true;

    return false;
}

/** The part of a scene's graph that every scene of its group has: without its tempo and time signature, its bypass and mute flags,
    the state of nodes that vary by scene, or the Audio Input and Output nodes' channel layout.
    Connections, including those to those nodes, are shared.
*/
inline std::unique_ptr<juce::XmlElement> getSharedPart (const juce::XmlElement& graph)
{
    auto shared = std::make_unique<juce::XmlElement> (graph);
    upgradeMidiMappings (*shared);     // a scene from before means the same by what it has
    upgradeFilePaths (*shared);
    shared->removeAttribute (groupAttribute);
    shared->removeAttribute (tempoAttribute);
    shared->removeAttribute (timeSignatureAttribute);
    shared->removeAttribute (windowsLockedAttribute);
    shared->removeAttribute (editorWidthAttribute);
    shared->removeAttribute (editorHeightAttribute);
    shared->removeAttribute (windowLayoutAttribute);

    for (auto* node : shared->getChildWithTagNameIterator ("FILTER"))
    {
        node->removeAttribute ("bypassed");
        node->removeAttribute (mutedAttribute);
        removeWindowAttributes (*node);
        removeDescriptionTimes (*node);

        if (node->getBoolAttribute (varyAttribute))
            if (auto* state = node->getChildByName ("STATE"))
                node->removeChildElement (state, true);

        if (isAudioDeviceNode (*node))
        {
            if (auto* layout = node->getChildByName ("LAYOUT"))
                node->removeChildElement (layout, true);

            if (auto* plugin = node->getChildByName ("PLUGIN"))
            {
                plugin->removeAttribute ("numInputs");
                plugin->removeAttribute ("numOutputs");
            }
        }
    }

    return shared;
}

/** Whether two scenes of a group still share their graph. Saving writes it the same in every
    scene, so anything else means a file was changed elsewhere, e.g. copied from another Mac.
*/
inline bool shareGraph (const juce::XmlElement& a, const juce::XmlElement& b)
{
    return getSharedPart (a)->isEquivalentTo (getSharedPart (b).get(), true);
}

/** The node attributes a scene switched to in place sets as it has them, so they needn't match:
    where a node is on the graph, its name, whether it's in the menu bar panel, and whether it
    varies by scene.
*/
inline constexpr const char* settableNodeAttributes[] = { "x", "y", "freePosition", "customNodeName", "hiddenFromPanel", varyAttribute };

inline std::unique_ptr<juce::XmlElement> getStructure (const juce::XmlElement& graph)
{
    auto part = getSharedPart (graph);

    for (auto* node : part->getChildWithTagNameIterator ("FILTER"))
    {
        if (auto* state = node->getChildByName ("STATE"))
            node->removeChildElement (state, true);

        for (const auto* attribute : settableNodeAttributes)
            node->removeAttribute (attribute);
    }

    return part;
}

/** Whether two graphs share their structure: their nodes, connections, channel layouts and MIDI
    mappings, whatever their plug-ins' state, where the nodes are and what they're called. A scene
    with the same structure as the live graph can be switched to by setting the plug-ins' state,
    without loading them again.
*/
inline bool shareStructure (const juce::XmlElement& a, const juce::XmlElement& b)
{
    return getStructure (a)->isEquivalentTo (getStructure (b).get(), true);
}


/** Another scene of the group once `saved` has been saved: the saved graph, with the other
    scene's own bypass and mute for each node, its own state for each node that varies by scene, and its
    own Audio Input and Output layout (see isAudioDeviceNode()), and its own plug-in windows,
    including which open with it. Nodes
    it doesn't have yet are bypassed in it, so adding a node doesn't change how it sounds, except
    those that can't be bypassed (see isNeverBypassed()), which pass on nothing but what they're connected to.
*/
inline std::unique_ptr<juce::XmlElement> createOtherScene (const juce::XmlElement& saved, const juce::XmlElement& otherAsSaved)
{
    // Its windows as the layout it opened with, as saved has its own
    juce::XmlElement other (otherAsSaved);
    upgradeWindowLayout (other);

    std::map<int, const juce::XmlElement*> otherNodes;

    for (auto* node : other.getChildWithTagNameIterator ("FILTER"))
        otherNodes[node->getIntAttribute ("uid")] = node;

    auto result = std::make_unique<juce::XmlElement> (saved);

    // Its own tempo and time signature, and its own lock on its plug-in windows, as it has its own
    // window layout
    for (const auto* attribute : { tempoAttribute, timeSignatureAttribute, windowsLockedAttribute })
    {
        if (other.hasAttribute (attribute))
            result->setAttribute (attribute, other.getStringAttribute (attribute));
        else
            result->removeAttribute (attribute);
    }

    for (auto* node : result->getChildWithTagNameIterator ("FILTER"))
    {
        auto own = otherNodes.find (node->getIntAttribute ("uid"));

        if (own == otherNodes.end())
        {
            // Doesn't open with the other scenes, where it's bypassed
            node->removeAttribute (mutedAttribute);
            removeWindowAttributes (*node);

            if (! isNeverBypassed (*node))
                node->setAttribute ("bypassed", true);
            continue;
        }

        if (own->second->getBoolAttribute ("bypassed"))
            node->setAttribute ("bypassed", true);
        else
            node->removeAttribute ("bypassed");

        if (own->second->getBoolAttribute (mutedAttribute))
            node->setAttribute (mutedAttribute, true);
        else
            node->removeAttribute (mutedAttribute);

        // Its own plug-in windows
        removeWindowAttributes (*node);

        for (int i = 0; i < own->second->getNumAttributes(); ++i)
            if (const auto name = own->second->getAttributeName (i); isWindowAttribute (name))
                node->setAttribute (name, own->second->getAttributeValue (i));

        // Its own count of the interface's channels, as saved with whichever interface it was on
        if (isAudioDeviceNode (*node))
        {
            if (auto* layout = node->getChildByName ("LAYOUT"))
                node->removeChildElement (layout, true);

            if (auto* ownLayout = own->second->getChildByName ("LAYOUT"))
                node->addChildElement (new juce::XmlElement (*ownLayout));

            auto* plugin = node->getChildByName ("PLUGIN");
            auto* ownPlugin = own->second->getChildByName ("PLUGIN");

            if (plugin != nullptr && ownPlugin != nullptr)
                for (const auto* attribute : { "numInputs", "numOutputs" })
                    if (ownPlugin->hasAttribute (attribute))
                        plugin->setAttribute (attribute, ownPlugin->getStringAttribute (attribute));
        }

        // Its own state, or none if it had none. Curve always writes one, but a file may be edited
        if (node->getBoolAttribute (varyAttribute))
        {
            auto* state = node->getChildByName ("STATE");
            auto* ownState = own->second->getChildByName ("STATE");

            if (ownState == nullptr)
                node->removeChildElement (state, true);
            else if (state != nullptr)
                node->replaceChildElement (state, new juce::XmlElement (*ownState));
            else
                node->addChildElement (new juce::XmlElement (*ownState));
        }
    }

    upgradeFilePaths (*result);     // the nodes that stay its own have theirs from its file
    return result;
}

/** What a node is called in the graph: its custom name, else its plug-in's. */
inline juce::String getNodeName (const juce::XmlElement& node)
{
    const auto custom = node.getStringAttribute ("customNodeName");

    if (custom.isNotEmpty())
        return custom;

    if (auto* plugin = node.getChildByName ("PLUGIN"))
        if (const auto name = plugin->getStringAttribute ("name"); name.isNotEmpty())
            return name;

    return "Node " + node.getStringAttribute ("uid");
}

/** How saving a scene changes how another scene of its group sounds, so it can be said first.
    Bypass and mute are each scene's own, and nodes are added bypassed, so neither is a change in sound.
*/
struct SharedChanges
{
    juce::StringArray changedNodes;   // settings or channel layout
    juce::Array<int> changedStateUIDs; // of those, the nodes whose settings change, which Vary by Scene would keep
    juce::StringArray addedNodes;     // bypassed in the other scene
    juce::StringArray addedIONodes;   // I/O nodes and meters, which can't be bypassed (see isNeverBypassed())
    juce::StringArray removedNodes;
    bool connectionsChanged = false;
    bool midiMappingsChanged = false;

    bool changesSound() const { return ! changedNodes.isEmpty() || ! removedNodes.isEmpty() || connectionsChanged; }

    void add (const SharedChanges& other)
    {
        changedNodes.addArray (other.changedNodes);
        for (auto uid : other.changedStateUIDs)
            changedStateUIDs.addIfNotAlreadyThere (uid);
        addedNodes.addArray (other.addedNodes);
        addedIONodes.addArray (other.addedIONodes);
        removedNodes.addArray (other.removedNodes);
        changedNodes.removeDuplicates (false);
        addedNodes.removeDuplicates (false);
        addedIONodes.removeDuplicates (false);
        removedNodes.removeDuplicates (false);
        connectionsChanged = connectionsChanged || other.connectionsChanged;
        midiMappingsChanged = midiMappingsChanged || other.midiMappingsChanged;
    }
};

inline juce::StringArray getConnections (const juce::XmlElement& graph)
{
    juce::StringArray connections;

    for (auto* c : graph.getChildWithTagNameIterator ("CONNECTION"))
        connections.add (c->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));

    connections.sort (false);
    return connections;
}

inline bool childDiffers (const juce::XmlElement& a, const juce::XmlElement& b, const char* tag)
{
    auto* ca = a.getChildByName (tag);
    auto* cb = b.getChildByName (tag);

    if (ca == nullptr || cb == nullptr)
        return ca != cb;

    return ! ca->isEquivalentTo (cb, true);
}

/** The changes that saving `saved` makes to `other`, another scene of its group. */
inline SharedChanges describeChanges (const juce::XmlElement& saved, const juce::XmlElement& otherAsSaved)
{
    SharedChanges changes;
    const auto updated = createOtherScene (saved, otherAsSaved);

    // How a path's written isn't a change
    juce::XmlElement other (otherAsSaved);
    upgradeFilePaths (other);

    std::map<int, const juce::XmlElement*> otherNodes;

    for (auto* node : other.getChildWithTagNameIterator ("FILTER"))
        otherNodes[node->getIntAttribute ("uid")] = node;

    for (auto* node : updated->getChildWithTagNameIterator ("FILTER"))
    {
        auto own = otherNodes.find (node->getIntAttribute ("uid"));

        if (own == otherNodes.end())
        {
            (isNeverBypassed (*node) ? changes.addedIONodes : changes.addedNodes).add (getNodeName (*node));
            continue;
        }

        juce::XmlElement nodeWithoutTimes (*node), ownWithoutTimes (*own->second);
        removeDescriptionTimes (nodeWithoutTimes);
        removeDescriptionTimes (ownWithoutTimes);

        const bool stateDiffers = childDiffers (*node, *own->second, "STATE");

        if (childDiffers (nodeWithoutTimes, ownWithoutTimes, "PLUGIN")
            || stateDiffers
            || childDiffers (*node, *own->second, "LAYOUT"))
            changes.changedNodes.add (getNodeName (*node));

        if (stateDiffers)
            changes.changedStateUIDs.addIfNotAlreadyThere (node->getIntAttribute ("uid"));

        otherNodes.erase (own);
    }

    for (const auto& [uid, node] : otherNodes)
        changes.removedNodes.add (getNodeName (*node));

    changes.connectionsChanged = getConnections (*updated) != getConnections (other);

    // Shared too, and not a change in sound until a control is used
    juce::XmlElement upgradedUpdated (*updated), upgradedOther (other);
    upgradeMidiMappings (upgradedUpdated);
    upgradeMidiMappings (upgradedOther);
    const auto* mappings = upgradedUpdated.getChildByName ("MIDIMAPPINGS");
    const auto* ownMappings = upgradedOther.getChildByName ("MIDIMAPPINGS");
    changes.midiMappingsChanged = (mappings == nullptr) != (ownMappings == nullptr)
                               || (mappings != nullptr && ! mappings->isEquivalentTo (ownMappings, true));
    return changes;
}
} // namespace Curve::Scenes
