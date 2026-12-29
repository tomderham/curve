/*
  ==============================================================================

   This file is part of the JUCE framework.
   Copyright (c) Raw Material Software Limited

   JUCE is an open source framework subject to commercial or open source
   licensing.

   By downloading, installing, or using the JUCE framework, or combining the
   JUCE framework with any other source code, object code, content or any other
   copyrightable work, you agree to the terms of the JUCE End User Licence
   Agreement, and all incorporated terms including the JUCE Privacy Policy and
   the JUCE Website Terms of Service, as applicable, which will bind you. If you
   do not agree to the terms of these agreements, we will not license the JUCE
   framework to you, and you must discontinue the installation or download
   process and cease use of the JUCE framework.

   JUCE End User Licence Agreement: https://juce.com/legal/juce-8-licence/
   JUCE Privacy Policy: https://juce.com/juce-privacy-policy
   JUCE Website Terms of Service: https://juce.com/juce-website-terms-of-service/

   Or:

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   THE JUCE FRAMEWORK IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

#pragma once

#include "AudioThreadNotifier.h"
#include "EditWatcher.h"
#include "PresetTemplate.h"
#include "../UI/PluginWindow.h"
#include "../UI/LoginItemManager.h"
#include "../Midi/MidiMapping.h"
#include "SceneSync.h"
#include "HostTransport.h"

struct CaptureSource;

//==============================================================================
/** A type that encapsulates a PluginDescription and some preferences regarding
    how plugins of that description should be instantiated.
*/
struct PluginDescriptionAndPreference
{
    enum class UseARA { no, yes };

    PluginDescriptionAndPreference() = default;

    explicit PluginDescriptionAndPreference (PluginDescription pd)
        : pluginDescription (std::move (pd)),
          useARA (pluginDescription.hasARAExtension ? PluginDescriptionAndPreference::UseARA::yes
                                                    : PluginDescriptionAndPreference::UseARA::no)
    {}

    PluginDescriptionAndPreference (PluginDescription pd, UseARA ara)
        : pluginDescription (std::move (pd)), useARA (ara)
    {}

    PluginDescription pluginDescription;
    UseARA useARA = UseARA::no;
};

//==============================================================================
/**
    A collection of plugins and some connections between them.
*/
class PluginGraph final : public FileBasedDocument,
                          public AudioProcessorListener,
                          private ChangeListener,
                          private Timer
{
public:
    //==============================================================================
    /** A preset's graph, or the master's, which runs after it (see MasterChain.h). The master's
        presets are kept apart, in the presets folder's Master folder, and start with From Preset
        connected to the Audio Output. */
    enum class Role { preset, master };

    PluginGraph (AudioPluginFormatManager&, KnownPluginList&, Role = Role::preset);
    ~PluginGraph() override;

    Role getRole() const noexcept   { return role; }
    bool isMaster() const noexcept  { return role == Role::master; }

    //==============================================================================
    // The master (see MasterChain.h)

    /** The Master node, in a preset, or From Preset, in a master preset (see MasterBusNode). */
    static bool isMasterBusNode (const AudioProcessor&);
    static bool isMasterBusNodeName (const String& pluginName);

    /** Whether a node of this name may be added to this graph: Master only to a preset, From
        Preset only to a master preset. */
    bool allowsMasterBusNode (const String& pluginName) const;

    /** Whether a node of this name may be added to this graph: allowsMasterBusNode for the bus
        nodes, and no Audio Input in a master preset. It may have Interface Loopback (In), e.g. to
        correct what other apps play while the preset's used for instruments. */
    bool allowsNode (const String& pluginName) const;

    /** This graph's Master node (a preset's) or From Preset node (a master preset's), if it has one:
        a graph has at most one. */
    AudioProcessorGraph::Node* findMasterBusNode() const;
    bool hasMasterNode() const      { return ! isMaster() && findMasterBusNode() != nullptr; }

    /** A Master node that isn't turned off: the master's wanted, and heard, only then. */
    bool sendsToMaster() const;

    /** Whether something is connected to an Audio Input node, a plug-in still loading included. */
    bool usesAudioInput() const;

    /** Sets the Master or From Preset node to the bus's channel count, after the setting changes,
        and drops connections to channels it no longer has. */
    void applyMasterBusWidth();

    /** Whether a node of this graph has this processor. */
    bool hasNodeFor (const AudioProcessor&) const;

    /** A node in this graph changing its own buses (Curve::NodeBuses): the graph released and
        prepared again around the change, and connections left without pins dropped. False, and
        nothing done, if the node isn't in this graph. */
    bool changeNodeBuses (AudioProcessor&, const std::function<void()>& change);

    static File getMasterPresetsDirectory();
    static Array<File> getMasterPresetFiles();

    /** The folder this graph's presets are kept in. */
    File getOwnPresetsDirectory() const  { return isMaster() ? getMasterPresetsDirectory() : getPresetsDirectory(); }

    /** The name of the master preset the preset's Master node sends to, for its label. Set by
        whatever holds the master graph. */
    static inline std::function<String()> describeMaster;

    /** A node's latency, and how late the sound is by there, for its tooltip. Set by whatever holds the
        graphs, as it takes both. */
    static inline std::function<String (const PluginGraph&, const AudioProcessorGraph::Node&)> describeLatencyAt;

    /** Imports an EQ file dropped on a Parametric EQ's window into that node. Set by the main window. */
    static inline std::function<void (PluginGraph&, AudioProcessorGraph::NodeID, const File&)> importEqFile;

    //==============================================================================
    using NodeID = AudioProcessorGraph::NodeID;

    void addPlugin (const PluginDescriptionAndPreference&, Point<double>);

    /** Puts a new plug-in where a node is, in place of it, once the plug-in is made: the node's
        connections, moved bus by bus (see NodeReplacement.h), its place, bypass, mute and settings,
        and where its windows are, but not its name, which was the old plug-in's, nor its MIDI
        mappings to parameters the new plug-in doesn't have. A new node, so saving a scene puts it
        in the others of its group, as deleting a node and adding one does. onReplaced gets what
        was left behind, if anything, to show; it isn't called if the plug-in can't be made. */
    void replaceNode (NodeID, const PluginDescriptionAndPreference&,
                      std::function<void (const String& whatWasLeft)> onReplaced = {});

    /** A plug-in node, which can be replaced: not the graph's I/O, the master's bus, or a tool. */
    static bool canBeReplaced (AudioProcessor&);

    /** Whether a preset's node is an end switchOutput() can change for the other: Audio Output or Master. */
    bool canSwitchOutput (NodeID) const;

    /** Puts Master in Audio Output's place, or Audio Output in Master's, with its connections. If the
        preset has the other already, they go to that. Connections to channels the other doesn't have
        stay, and so does the node: returns what to show about them, or nothing if all were moved. */
    String switchOutput (NodeID);

    AudioProcessorGraph::Node::Ptr getNodeForName (const String& name) const;

    /** As graph.addNode(), with the node kept on the rendering thread if Multi-Core Processing
        must leave it there, before the rebuild lets it play. Add nodes with this. */
    AudioProcessorGraph::Node::Ptr addPinnedNode (std::unique_ptr<AudioProcessor>, std::optional<NodeID> = std::nullopt,
                                                  AudioProcessorGraph::UpdateKind = AudioProcessorGraph::UpdateKind::sync);

    void setNodePosition (NodeID, Point<double>);
    Point<double> getNodePosition (NodeID) const;

    /** A node with a free position ignores the graph editor's grid. */
    void setNodePositionFree (NodeID, bool);
    bool isNodePositionFree (NodeID) const;

    /** The size of the editor's graph, which the nodes' positions are fractions of, saved with the
        preset. The editor keeps it up to date as it's resized, which isn't a change to the preset;
        loading a preset that has one sets it, for the editor to take. Empty if not known yet. */
    void setEditorSize (Point<int> size)  { editorSize = size; }
    Point<int> getEditorSize() const      { return editorSize; }

    /** Keeps the nodes where they are on the screen as the editor's graph is resized to newSize:
        their positions, fractions of its size, are scaled to suit, and may be past its edges. */
    void keepNodePositionsForEditorSize (Point<int> newSize);

    //==============================================================================
    // Remove nodes through these rather than graph.removeNode()/clear() directly,
    // so loopback nodes stop holding the shared tap open as soon as they leave the graph.
    void removeNode (NodeID, AudioProcessorGraph::UpdateKind = AudioProcessorGraph::UpdateKind::sync);
    void clear();

    PluginWindow* getOrCreateWindowFor (AudioProcessorGraph::Node*, PluginWindow::Type);

    // Open plug-in windows are titled as their nodes are named, so after a rename too
    void updatePluginWindowTitles();

    // Device audio I/O and loopback nodes are configured in Audio Settings; any
    // window requested for them opens that instead.
    static bool isConfiguredByAudioSettings (AudioProcessor&);

    // Not the graph's I/O nodes, meters or tuners, which don't change the audio (a tuner mutes with its own footswitch)
    static bool canBeBypassed (AudioProcessor&);

    /** Curve's tools: plug-ins with no audio, only a window, e.g. the Score Viewer, Music Remote and
        Transport. The editor shows them in a strip of their own, outside the signal flow, and a
        preset has at most one of each. */
    static bool isTool (const AudioProcessor&);
    static bool isToolName (const String& pluginName);
    static const StringArray& getToolNames();

    /** The preset's tool of that name, if it has one */
    AudioProcessorGraph::Node* findTool (const String& pluginName) const;
    bool closeAnyOpenPluginWindows();

    // Opens the windows the preset's window layout has open, and brings them to the front together.
    // Called once the preset's audio is running, because plugin editors can be slow to open.
    // Doesn't take keyboard focus from the current app.
    void openPresetPluginWindows();

    //==============================================================================
    // The preset's window layout: which of its plug-ins' own windows are open (see
    // PluginWindow::isLaidOut()), and each one's place, size, display, stacking, Keep on Top and crop.
    // Each scene has its own. Only what the preset's file has is saved: where the windows are now
    // isn't a change to the preset, and saving it keeps the file's layout, unless asked to save that too

    // Makes the windows as the preset's layout has them: opens and places those it has, and closes
    // the others. Nothing else changes
    void restoreWindowLayout();

    // Writes the windows as they are now to the preset's file as its layout, and nothing else, so
    // other changes stay unsaved. With the lock too, if asked. Fails for a preset that's never been saved
    Result saveWindowLayout (bool withLock = false);

    // Whether the windows are other than the preset's layout has them, e.g. moved since it loaded
    bool windowsDifferFromLayout() const;

    // Whether to offer to save the layout (see WindowLayoutPrompts.h): the windows differ from it, and
    // it hasn't been turned down since the preset was loaded
    bool shouldAskToSaveWindowLayout() const;
    void stopAskingToSaveWindowLayout()     { layoutTurnedDownFor = { getFile(), restoreGeneration }; }

    // While set, plug-ins that finish loading in the background don't open the preset's windows, as
    // MainHostWindow opens them once quick switching between presets has settled
    void setPresetWindowsDeferred (bool shouldDefer)  { arePresetWindowsDeferred = shouldDefer; }

    // Brings the open plug-in windows in front of other apps' windows, in the order they were last
    // in, without making Curve the active app
    void bringPluginWindowsToFront();

    // Hides the open plug-in windows, or shows and brings them to the front if they're all hidden,
    // from the menu bar panel, a shortcut or a MIDI control. They stay open while hidden
    void togglePluginWindows();

    // Tidies the open plug-in windows into rows on the display most of them are on
    void arrangePluginWindows();
    void showPluginWindows();
    bool arePluginWindowsHidden() const;
    int getNumPluginWindows() const   { return activePluginWindows.size(); }

    // The open plug-in windows that are minimised, in the order they opened, e.g. for the Dock menu
    // to list, as they're in the Dock icon with no other way back
    Array<Component::SafePointer<PluginWindow>> getMinimisedPluginWindows() const;

    // Shows plug-in windows on every Space, or each only on its own, and remembers the choice
    void setPluginWindowsOnAllSpaces (bool shouldBeOnAll);

    // Keeps a node's plug-in window above other apps' windows. Part of the window layout, as its place is
    void setWindowKeptOnTop (NodeID, bool shouldKeepOnTop);
    bool isWindowKeptOnTop (NodeID) const;

    // Shows only part of a node's plug-in window (see PluginWindow::isCropped()). Editing the crop
    // opens the window if it's closed; locking the windows finishes it
    void setWindowCropEditing (NodeID, bool shouldEdit);
    bool isEditingWindowCrop (NodeID) const;
    bool isWindowCropped (NodeID) const;
    NodeID getWindowCropEditingNode() const;   // The one whose crop is being edited, if any: one at a time
    void removeWindowCrop (NodeID);
    bool canCropWindow (NodeID) const;          // Not while it shows, or would open in, its compact view

    // Gives a hosted plug-in's window a compact view, which it opens in, of the parameters played live
    // (see PluginWindow::hasCompactView()), or takes it away. Opens the window, or opens it again, in
    // the view it now has. Part of the window layout, as its crop is
    void setWindowCompact (NodeID, bool shouldBeCompact);
    bool isWindowCompact (NodeID) const;
    bool canWindowBeCompact (NodeID) const;

    // What the window of one of Curve's own effects shows (see PluginWindow::setView()): the views it
    // has, none if it has no choice, and the one it's set to. Setting it opens the window. Part of the
    // window layout, as its size is
    std::vector<Curve::WindowView> getWindowViews (NodeID) const;
    Curve::WindowView getWindowView (NodeID) const;
    void setWindowView (NodeID, Curve::WindowView);

    // Stops the plug-in windows being dragged, and hides their title bars if that's set. Each scene has
    // its own, saved with it as its window layout is, so changing it is a change to the preset. A master
    // preset has its own too, as its windows stay as presets are switched. Not marked as a change if
    // the caller saves it
    void setPluginWindowPositionsLocked (bool shouldLock, bool marksChanged = true);

    bool arePluginWindowsLocked() const     { return windowsLocked; }

    // While they're locked, a window that's never been open, e.g. a plug-in's just added, opens free, to
    // be put in place. The rest stay locked, and locking them again locks it too, where it is. Whether
    // any that are open are free, and whether a node's window is locked, or would be if it were open
    bool hasPluginWindowsLeftFree() const;
    bool isWindowLocked (NodeID) const;
    void setPluginWindowLockedTitle (PluginWindow::LockedTitle);
    void setPluginWindowBackdropShownWhenLocked (bool shouldShow);

    // Puts the backdrop behind the plug-in windows while they're locked, if that's set, covering them
    // with a margin, or takes it away. Soon, once for any number of changes
    void updateBackdropSoon();

    // The master's graph, for the preset's, whose windows keep out of the way of the master's: while
    // those are locked, the part of the display they take up is reserved for them
    void setMasterGraph (PluginGraph&);

    bool hasWindowFor (const AudioProcessorGraph::Node&, PluginWindow::Type) const;
    bool isWindowShowing (const AudioProcessorGraph::Node&, PluginWindow::Type) const; // open, and not hidden or minimised
    void closeWindowFor (const AudioProcessorGraph::Node&, PluginWindow::Type);

    static inline const Identifier freePositionProp { "freePosition" };

    // Left out of the menu bar panel's plug-in list. Shared by a preset's scenes, as its graph is
    static inline const Identifier hiddenFromPanelProp { "hiddenFromPanel" };

    // The master's plug-ins are listed only when asked for, as most are set and left, e.g. speaker
    // correction, and would crowd out the preset's
    static inline const Identifier shownInPanelProp { "shownInPanel" };

    /** Whether the menu bar panel lists a node: the preset's unless hidden, the master's if shown. */
    bool isShownInPanel (const AudioProcessorGraph::Node& node) const
    {
        return isMaster() ? (bool) node.properties[shownInPanelProp] : ! node.properties[hiddenFromPanelProp];
    }

    void setShownInPanel (AudioProcessorGraph::Node& node, bool shouldShow)
    {
        if (isMaster())
        {
            if (shouldShow) node.properties.set (shownInPanelProp, true);
            else            node.properties.remove (shownInPanelProp);
        }
        else
        {
            if (shouldShow) node.properties.remove (hiddenFromPanelProp);
            else            node.properties.set (hiddenFromPanelProp, true);
        }

        changed();
    }

    // Bypassed by Curve rather than by the plug-in's own bypass, which some plug-ins report but
    // don't act on. Only for plug-ins that have their own: the others are always bypassed by Curve
    static inline const Identifier usesCurveBypassProp { "curveBypass" };
    static inline const Identifier livePathsWaitProp { "livePathsWait" };   // see setLivePathsWaitForNode()
    static inline const Identifier varyBySceneProp { Curve::Scenes::varyAttribute };
    static inline const Identifier mutedProp { Curve::Scenes::mutedAttribute };

    // A hidden bus keeps running but shows no pins in the graph editor, for buses that can't be
    // disabled. Hiding one removes its connections. Pass midiBus for the node's MIDI port.
    static constexpr int midiBus = -1;
    void setBusHidden (NodeID, bool isInput, int busIndex, bool shouldBeHidden);
    bool isBusHidden (NodeID, bool isInput, int busIndex) const;
    static inline const Identifier hiddenPortsProp { "hiddenPorts" };

    // While MIDI learning, plugin windows float above the editor, so clicking the
    // graph (e.g. a bypass button) doesn't hide the controls still to be touched.
    void setPluginWindowsFloating (bool shouldFloat);

    // Sets the node's bypass and notifies the graph, so the UI and the loopback tap follow.
    void setNodeBypassed (NodeID, bool shouldBeBypassed);

    // While MIDI Learn is on, picks a node's bypass as what's learned and returns true; else false.
    // For a compact view's footswitch, which then does as the node's bypass button does
    std::function<bool (NodeID)> learnBypassTarget;

    // Bypasses every effect that's on, to hear the preset's sources without them, and turns them back
    // on. Doesn't change the preset: it isn't marked as changed, and a save keeps them on. Ends when
    // another preset or scene loads. The graph's I/O, loopback, instruments and meters are left alone
    void setBypassingAll (bool shouldBypass);
    bool isBypassingAll() const   { return ! bypassedForComparison.empty(); }

    // A node that varies by scene keeps its own settings in each scene of the preset, rather
    // than sharing them. Bypass always varies by scene.
    void setNodeVariesByScene (NodeID, bool);
    bool doesNodeVaryByScene (NodeID) const;

    // Not the graph's I/O nodes, or those set in Audio Settings, which have no settings of their own
    static bool canVaryByScene (AudioProcessor&);

    // A muted node passes on nothing and isn't processed: unlike bypass, which passes its input
    // straight through, it cuts the path it's on. Like bypass, each scene has its own.
    void setNodeMuted (NodeID, bool shouldBeMuted);
    bool isNodeMuted (NodeID) const;

    // The node's custom name if it has one, otherwise its processor's name.
    String getNodeDisplayName (NodeID) const;

    //==============================================================================
    // MIDI mappings for this preset's nodes. Changing them marks the preset as edited.
    const MidiMappingSet& getMidiMappings() const { return midiMappings; }
    void assignMidiMapping (const MidiMapping&);
    void removeMidiMappingFor (const MidiMappingTarget&);
    void removeMidiMappingsForNode (NodeID);

    // e.g. "CC 21 · Ch 1 → Gain 1, Note C3 · Ch 1 → Bypass"
    String describeMidiMappingsForNode (NodeID) const;
    String describeMidiMappingTarget (const MidiMappingTarget&) const;

    //==============================================================================
    // The graph's own changes mark the preset as changed here, and plug-ins' settings where they're
    // watched for that (see editWatcher). A plug-in's, while its states are watched (see
    // watchPluginStates()), are only noted here, from whichever thread it reports them on
    void audioProcessorParameterChanged (AudioProcessor*, int, float) override { pluginStateTouched.store (true); }
    void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override;

    //==============================================================================
    // Unsaved changes, kept to restore when Curve opens again (see SessionRecovery)

    // Notes a plug-in's parameter or other state changing, whether or not that marks the preset as
    // changed, so it's known whether there may be anything new to keep without asking every
    // plug-in for its state. Watches the plug-ins in the graph now: call it again after adding some
    void watchPluginStates();
    void stopWatchingPluginStates();
    bool takePluginStateTouched()  { return pluginStateTouched.exchange (false); }

    // Whether this graph, from createXml(), isn't the preset as loaded or last saved, plug-ins'
    // settings included. Without a preset file, whether it has anything beyond the default nodes
    // Edits only leaves out what's saved to carry on from, e.g. the track a Player's on, which is
    // kept but doesn't mark the preset as changed (see Curve::withoutPlace())
    enum class Differences { all, editsOnly };
    bool differsFromSaved (const XmlElement& current, Differences = Differences::all) const;
    bool hasOnlyDefaultNodes() const;

    // Whether the plug-in with this bypass parameter is still open: in the graph, or kept while a
    // preset loads. Compares the pointer only, so it may be one already deleted
    bool isBypassParameterOpen (const AudioProcessorParameter*) const;

    // No plug-in still loading, or missing: createXml() then has the whole preset
    bool isFullyLoaded() const  { return pendingAsyncRestores == 0 && pluginsMissingFromLoad.isEmpty(); }

    /** Whether saving to a file would lose plug-ins it has: one still loading, or that didn't load,
        isn't in the graph. saveSeparatePreset() refuses while any are loading, but not when they're
        missing, which is for the user to decide: ask first. */
    Curve::Scenes::SaveCheck checkSave (const File& file) const
    {
        return Curve::Scenes::checkSave (pendingAsyncRestores > 0, ! pluginsMissingFromLoad.isEmpty(), file.existsAsFile());
    }

    /** The plug-ins that didn't load, a line each. */
    String describeMissingPlugins() const   { return pluginsMissingFromLoad.joinIntoString ("\n"); }

    // Loads changes kept from createXml() as the unsaved changes to presetFile, which stays the
    // preset loaded, as saved, for scene saves and switches to compare with. Without it, untitled
    void restoreUnsavedChanges (const XmlElement& kept, const File& presetFile);

    // Changes whenever the loaded preset is saved
    uint32 getSaveGeneration() const  { return saveGeneration; }

    //==============================================================================
    // Without the plug-ins' states, it's quick, e.g. to compare a graph's structure. With the
    // window layout the preset has, or the windows as they are now if withCurrentWindows
    std::unique_ptr<XmlElement> createXml (bool includeStates = true, bool withCurrentWindows = false) const;
    void restoreFromXml (const XmlElement&, bool restorePluginWindows = false);

    void setRestorePluginWindowsOnLoad (bool shouldRestore) { restorePluginWindowsOnLoad = shouldRestore; }
    bool getRestorePluginWindowsOnLoad() const             { return restorePluginWindowsOnLoad; }

    static const char* getFilenameSuffix()      { return ".filtergraph"; }
    static const char* getFilenameWildcard()    { return "*.filtergraph"; }

    static File getPresetsDirectory();

    // Sorted alphabetically: the order of the menu, its number shortcuts and MIDI program changes.
    static Array<File> getPresetFiles();

    //==============================================================================
    // Scenes: presets sharing their plug-ins and connections (see SceneSync.h)

    // The file's scene group, read from its outer element only; empty if it isn't a scene
    static String readSceneGroup (const File&);

    // The presets in a scene group, sorted like getPresetFiles()
    static Array<File> getScenesInGroup (const String& group);

    // The loaded preset's scene group, or empty
    const String& getSceneGroup() const { return sceneGroup; }

    // The colour that marks a group's scenes, the same wherever they're shown
    static Colour getSceneGroupColour (const String& group);

    // Switching to another scene of the loaded group with the same structure as the live graph,
    // e.g. from the menu, sets the plug-ins' state to the scene's where it differs, along with what
    // each scene has of its own (bypass, mute, tempo, windows), rather than loading every plug-in
    // again, so the scene is as saved. Prepare returns the scene to switch to, or nothing if it
    // has to be loaded: not a scene of the group, nodes or connections changed since loading, or a
    // plug-in still loading or missing. Apply it with the audio stopped.
    // whyLoadedInFull: for a scene of the group that has to be loaded in full, why, to show the user
    std::unique_ptr<XmlElement> prepareSceneSwitch (const File&, String* whyLoadedInFull = nullptr) const;
    void switchScene (const File&, const XmlElement& scene);

    // Takes a preset out of its scene group. It sounds the same.
    static Result makeSeparatePreset (const File&, PluginGraph* loadedGraph);

    struct SceneSave
    {
        File file;
        Array<File> otherScenes;   // rewritten with the shared changes
        Array<File> leftOut;       // in the group, but no longer sharing the graph, so left as they are
        Array<File> unchanged;     // in the group and already sharing what's saved, so not rewritten
        Curve::Scenes::SharedChanges changes;   // what saving changes in the scenes rewritten
        uint32 graphGeneration = 0;             // the loaded preset it was prepared for
        bool withWindowLayout = false;          // saves the windows as they are now as its layout
    };

    // Saving the live graph as a scene: over the loaded scene, or as a new scene of the loaded
    // preset, which becomes a scene too if it isn't one yet
    SceneSave prepareSceneSave (const File&, bool isNewScene) const;

    // Whether a preset is a scene of the loaded preset's group that still shares its graph
    bool sharesLoadedGraph (const File&) const;

    // Fails without writing anything if another preset has been loaded since the save was
    // prepared (e.g. a default preset, or a MIDI program change, while a dialog was open):
    // its scene files are the old preset's, and would all be rewritten from the new graph.
    // Also if it would rewrite other scenes while a plug-in failed to load or is still loading,
    // as the live graph doesn't have it, and every scene would lose it.
    // wasPresetSaved: whether save.file was written, even if updating another scene failed
    Result saveScene (const SceneSave&, bool* wasPresetSaved = nullptr);

    // Changes whenever another preset is loaded or started (not when saving)
    uint32 getGraphGeneration() const { return restoreGeneration; }

    // Saves the live graph as a preset of its own
    Result saveSeparatePreset (const File&, bool withWindowLayout = false);

    // The loaded preset's file is gone (e.g. moved to the Trash): it's no longer a scene of its
    // group either, so a later save can't rewrite the scenes it shared with
    void forgetFile() { setFile ({}); sceneGroup.clear(); loadedXml.reset(); }

    //==============================================================================
    void newDocument (Curve::PresetTemplate = Curve::PresetTemplate::blank);   // a master preset has one start only
    String getDocumentTitle() override;
    Result loadDocument (const File& file) override;
    Result saveDocument (const File& file) override;
    File getLastDocumentOpened() override;
    void setLastDocumentOpened (const File& file) override;
    File getSuggestedSaveAsFile (const File& defaultFile) override;

    //==============================================================================
    // Rebuilds the graph when a plug-in's latency changes (as the Pitch plug-in's does when its quality
    // or engine changes), so the delays that line up parallel paths follow it: JUCE's graph reads
    // latencies only when it rebuilds. Declared before the graph, so it outlives the plug-ins it
    // listens to
    // Plug-ins report on whichever thread they like, the audio thread included, so there it's only
    // passed on, and what changed is found on the message thread
    struct LatencyWatcher final : public AudioProcessorListener
    {
        std::function<void()> onLatencyChanged;

        /** The plug-ins there are now. One that's known keeps the latency it was last seen with, so a
            change that's still to be looked at isn't missed. */
        void remember (const Array<AudioProcessor*>& processors)
        {
            std::map<AudioProcessor*, int> now;

            for (auto* processor : processors)
            {
                const auto known = latencies.find (processor);
                now[processor] = known != latencies.end() ? known->second : processor->getLatencySamples();
            }

            latencies = std::move (now);
        }

        void forget (AudioProcessor& processor)   { latencies.erase (&processor); }

        void audioProcessorParameterChanged (AudioProcessor*, int, float) override {}

        void audioProcessorChanged (AudioProcessor*, const ChangeDetails& details) override
        {
            if (details.latencyChanged)
                changed.notify();
        }

        /** The processors in the graph, to look at. */
        std::function<Array<AudioProcessor*>()> getProcessors;

    private:
        // JUCE's default change details say the latency changed whenever anything did, and the
        // graph reports a change to every node it rebuilds with, so only a latency that really is
        // different counts: else each rebuild set off another
        void look()
        {
            bool isDifferent = false;

            for (auto* processor : getProcessors())
            {
                if (const auto known = latencies.find (processor); known != latencies.end())
                {
                    const auto latency = processor->getLatencySamples();
                    isDifferent = isDifferent || known->second != latency;
                    known->second = latency;
                }
            }

            if (isDifferent)
                onLatencyChanged();
        }

        std::map<AudioProcessor*, int> latencies;   // message thread only
        Curve::AudioThreadNotifier changed { [this] { look(); } };
    };
    LatencyWatcher latencyWatcher;
    Array<AudioProcessor*> getPluginProcessors() const;
    void watchLatencies();   // the plug-ins in the graph now; again after adding some
    void stopWatchingLatencies();

    // Marks the preset as changed when a plug-in's settings are, by hand or MIDI. Watches the same
    // plug-ins as latencyWatcher, and before the graph for the same reason
    Curve::EditWatcher editWatcher;
    bool settingsDifferFromSaved (AudioProcessor&) const;

    TransportGraph graph;

    // Has the graph allow for a node being bypassed by it, or not any longer, which changes how late
    // it is (see Node::getLatencyInGraph()): once the bypass has faded, which a rebuild cuts short, and
    // the audio thread has had a large block to do it in
    void bypassedLatencyChanged()   { bypassedLatencyTimer.startTimer (100); }
    TimedCallback bypassedLatencyTimer { [this] { bypassedLatencyTimer.stopTimer(); graph.rebuild(); } };

    //==============================================================================
    // The preset's tempo, which each scene has its own of, and the transport plug-ins follow.
    // Changing the tempo marks the preset as changed; starting and stopping doesn't.
    HostTransport& getTransport()                { return graph.transport; }
    void setTempo (double bpm);
    void setTimeSignature (HostTransport::TimeSignature);

    /** A plug-in that reports a bypass of its own, which the node's bypass button uses, unless the
        node is set to use Curve's (see usesCurveBypassProp). */
    static bool hasOwnBypass (AudioProcessor& processor)   { return processor.getBypassParameter() != nullptr; }

    void setNodeUsesCurveBypass (NodeID, bool shouldUseCurves);
    bool doesNodeUseCurveBypass (NodeID) const;

    /** Has what's played live wait for this node's latency where the two meet, as for paths of the
        same sound. By default it doesn't: only the other paths are lined up (see
        AudioProcessorGraph::setLivePathsFirst()). */
    void setLivePathsWaitForNode (NodeID, bool shouldWait);
    bool doLivePathsWaitForNode (NodeID) const;

    /** Whether that makes a difference: the node has latency, and isn't on a live path itself. */
    bool canLivePathsWaitForNode (NodeID) const;
    void tapTempo();
    void setTransportPlaying (bool);

private:
    PluginWindow* findOpenWindowFor (NodeID) const;

    // A new master preset's From Preset node, connected to the Audio Output
    void addFromPresetToOutput();

    AudioProcessorGraph::Node* findAudioOutput() const;
    AudioProcessorGraph::Node::Ptr addMasterNode (Point<double> pos);
    // What an IR Capture or NAM Capture in it captures, and a loader for what it's saved, beside it
    CaptureSource getCaptureSource (NodeID tool);
    void openCaptured (const File&, NodeID beside);

    void addSystemSoundEQ();   // the EQ of a new preset for the Mac's own sound, connected

    // Whether a node from a preset file is left out as it loads: a Master node in a master preset,
    // From Preset in a preset, or a second of either
    bool skipsNodeOnLoad (const XmlElement& nodeXml, bool& hasBusNode);

    //==============================================================================
    const Role role;
    AudioPluginFormatManager& formatManager;
    KnownPluginList& knownPlugins;
    bool windowsLocked = false;     // before the windows, which look at it
    OwnedArray<PluginWindow> activePluginWindows;
    ScopedMessageBox messageBox;
    bool restorePluginWindowsOnLoad = false;
    bool pluginWindowsFloating = false;
    MidiMappingSet midiMappings;


    std::set<uint32> bypassedForComparison; // by setBypassingAll(), to turn back on
    bool isApplyingComparison = false;      // while setBypassingAll() sets them
    bool arePresetWindowsDeferred = false;

    WindowArrangement::Backdrop backdrop;
    void applyWindowLock (bool shouldLock); // As a scene has it, without changing the preset
    bool opensFreeOfLock (const AudioProcessorGraph::Node&, PluginWindow::Type) const;
    static void forgetLeftFree (AudioProcessorGraph::Node&);
    bool backdropUpdatePending = false;
    void updateBackdrop();
    Curve::WindowPlacement::Rect backdropShownOver;     // empty while it isn't

    WeakReference<PluginGraph> masterGraph;     // the preset's graph's
    WeakReference<PluginGraph> presetGraph;     // the master's graph's

    // The frames of the plug-in windows showing, with their title bars
    std::vector<Curve::WindowPlacement::Rect> getWindowFrames (bool lockedOnly = false) const;

    // The part of the display with this usable area that the windows take up while they're locked, with
    // their backdrop if they have one. Empty if there are none there, or they aren't locked
    Curve::WindowPlacement::Rect getLockedArea (const Curve::WindowPlacement::Rect& usable) const;
    Curve::WindowPlacement::Rect getAreaReservedForMaster (const Curve::WindowPlacement::Rect& usable) const;

    // Brings the master's windows in front of the preset's, once those are as they'll be: as a preset's
    // opened, or only if the preset's backdrop covers them and none of its windows would be covered
    enum class RaiseMaster { always, ifOnlyBackdropCovers };
    void raiseMasterWindowsSoon (RaiseMaster);
    void raiseMasterWindows (RaiseMaster);

    // The display most of these windows are on, or the main one
    static const Curve::WindowPlacement::Display* findLayoutDisplay (const std::vector<Curve::WindowPlacement::Display>&,
                                                                     const Array<PluginWindow*>&);

    // Moves plug-in windows back onto a display when it's connected again
    std::unique_ptr<MacOSDisplayChangeNotifierBase> displayChangeNotifier;

    // State for the preset restore in progress. Plugins that can't be created
    // synchronously (e.g. AUv3) finish restoring after restoreFromXml() returns;
    // restoreGeneration lets those callbacks detect that the graph was replaced.
    uint32 restoreGeneration = 0, saveGeneration = 0;
    uint32 unsavedChangesGeneration = 0;   // restored by restoreUnsavedChanges() as edits, and not saved since
    std::atomic<bool> pluginStateTouched { false };
    int pendingAsyncRestores = 0;

    // Third-party plug-ins of the last preset that the one loading uses too, one of each, kept
    // open (out of the graph) until it has loaded. Some share data between their instances, built
    // when the first opens and freed when the last closes, which can take many seconds
    std::vector<AudioProcessorGraph::Node::Ptr> keptForLoad;
    std::vector<AudioProcessorGraph::Node::Ptr> findPluginsTheLoadAlsoUses (const XmlElement&);
    void releaseKeptPluginsLater();

    StringArray pluginsFailedToRestore;
    StringArray pluginsMissingFromLoad;   // as above, but kept until the next load, for scene saves
    std::vector<AudioProcessorGraph::Connection> restoredConnections;

    // The loaded preset's scene group, and the preset as loaded or last saved, to check that the
    // other scenes still share its graph
    String sceneGroup;
    std::unique_ptr<XmlElement> loadedXml;

    Point<int> editorSize;

    // The window layout the preset's file has, by node: the attributes of its windows that are laid
    // out (see PluginWindow::isLaidOut()), without those of windows that aren't open
    using WindowLayout = std::map<uint32, NamedValueSet>;
    WindowLayout savedLayout;

    // The preset, and the load of it, whose layout the user chose not to save when asked
    std::pair<File, uint32> layoutTurnedDownFor;

    static NamedValueSet readLayout (const XmlElement& node);
    static NamedValueSet readLayout (const NamedValueSet& properties);
    static void writeLayout (const NamedValueSet& layout, XmlElement& node);
    WindowLayout getCurrentLayout() const;

    // Moves the open windows the layout has to where it has them, reopening, later, those it gives
    // another crop or size, and keeps them on top as it has them
    void placeOpenWindowsAsLaidOut();
    static WindowLayout readLayouts (const XmlElement& graph);

    // Each node's state as in the file it was loaded from or saved to, and as the plug-in reported
    // it just after. Many plug-ins don't report back exactly the state they were given, and those
    // with a bypass parameter keep the node's bypass in it, which each scene has its own of. While
    // a plug-in still reports the same, its state is saved and compared as in the file, so an
    // unchanged scene isn't a change to the others (see createXml())
    struct StateAsSaved { String inFile, reported; };
    std::map<uint32, StateAsSaved> statesAsSaved;
    void rememberStateAsSaved (AudioProcessorGraph::Node&, const String& inFile);

    // Configure Audio I/O suspends the plug-in and releases its resources while open, then
    // prepares it again and applies its mute when it closes (see IOConfigurationWindow)
    bool isConfiguringAudioIO (NodeID) const;

    // Mutes or unmutes a node. A muted node first rings out: it's still processed, with no new
    // notes and its output discarded, so its tails, including a plug-in's built-in effects, die
    // away out of earshot. Then it's suspended, so it isn't processed. Unmuted while ringing out,
    // it just carries on; unmuted once suspended, it's reset first, and given all notes off (see
    // the JUCE fork's AudioProcessorGraph), so nothing held while suspended comes back
    void applyMute (AudioProcessorGraph::Node&, bool shouldBeMuted);

    static constexpr uint32 ringOutMs = 5000;
    std::map<uint32, uint32> ringOutEnds;   // node uid -> Time::getMillisecondCounter() to suspend at
    void timerCallback() override;

    // Bypasses a node or not. A node without its own bypass parameter isn't processed while
    // bypassed, so it's reset when unbypassed, for the same reason
    void applyBypass (AudioProcessorGraph::Node&, bool shouldBeBypassed);

    // Under its callback lock, as the audio thread may be processing it
    static void resetProcessor (AudioProcessor&);
    void rememberSavedStates (const XmlElement& saved);

    void createNodeFromXml (const XmlElement&, bool restorePluginWindows = false);
    void createNodeFromXmlAsync (std::shared_ptr<const XmlElement> nodeXml,
                                 std::vector<PluginDescriptionAndPreference> candidates,
                                 bool restorePluginWindows);
    void asyncNodeRestoreFinished (std::unique_ptr<AudioPluginInstance>,
                                   const PluginDescriptionAndPreference&,
                                   const XmlElement& nodeXml,
                                   bool restorePluginWindows);
    bool finishNodeFromXml (std::unique_ptr<AudioPluginInstance>,
                            const XmlElement&,
                            bool restorePluginWindows);
    void showRestoreFailures();
    // Readies a plug-in just made to go in the graph; says whether its extra outputs couldn't be
    // turned off, so their pins are to be hidden
    bool prepareNewInstance (std::unique_ptr<AudioPluginInstance>&, PluginDescriptionAndPreference::UseARA);
    void showCouldNotCreate (const String& error);
    void finishReplacing (NodeID, std::unique_ptr<AudioPluginInstance>, PluginDescriptionAndPreference::UseARA,
                          const std::function<void (const String&)>& onReplaced);

    void addPluginCallback (std::unique_ptr<AudioPluginInstance>,
                            const String& error,
                            Point<double>,
                            PluginDescriptionAndPreference::UseARA useARA);
    void changeListenerCallback (ChangeBroadcaster*) override;

    // The graph also sends change messages when it's prepared or released, as when the device
    // stops for Release audio interface when idle, restarts or changes rate. Only a change to the
    // nodes, their bus layouts or the connections is an edit, so each message is compared with this.
    struct Topology
    {
        std::vector<std::pair<NodeID, AudioProcessor::BusesLayout>> nodes;
        std::vector<AudioProcessorGraph::Connection> connections;
        bool operator== (const Topology& other) const { return nodes == other.nodes && connections == other.connections; }
    };

    Topology getTopology() const;
    void listenForEdits();   // from the graph as it is now

    /** Tells each effect that plays a single wire on both sides which input that is (see Curve::HasSingleInput). */
    void updateSingleInputs();
    Topology lastTopology;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginGraph)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginGraph)
};
