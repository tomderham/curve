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

    Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the 
   AGPLv3 license terms as described above.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

#pragma once

#include "../Plugins/PluginGraph.h"
#include "../Plugins/MidiLearnable.h"
#include "CurveAudioDeviceManager.h"
#include "GraphEditorPanel.h"
#include "../Calibration/OnlineCalibrationModels.h"


//==============================================================================
namespace CommandIDs
{
    static const int showPluginListEditor   = 0x30100;
    static const int showAudioSettings      = 0x30200;
    static const int savePreset             = 0x30300; // Cmd-S
    static const int savePresetAs           = 0x30400; // Shift-Cmd-S
    static const int newPreset              = 0x30500; // Cmd-N
}

//==============================================================================
ApplicationCommandManager& getCommandManager();
ApplicationProperties& getAppProperties();
PropertiesFile* getUserSettings();

constexpr const char* processUID = "juceaudiopluginhost";

class SessionRecovery;
class PluginChangeWatcher;

// Longest one plug-in may take to load during a scan. Large instruments can
// take 20s on a cold start, and the worker's IPC thread can't answer pings
// while it waits, so the ping and coordinator limits must both outlast this.
constexpr int pluginScanTimeoutMs = 30000;
constexpr int pluginScanHardLimitMs = pluginScanTimeoutMs + 5000;

//==============================================================================
/** Tooltips beside the pointer, for every window but the editor: plug-in windows, Preferences,
    Audio Settings and other dialogs, which can be open without it. The editor describes what's
    under the pointer in its bottom bar instead. */
class TooltipsOutsideEditor final : public TooltipWindow
{
public:
    explicit TooltipsOutsideEditor (Component& editorWindow) : TooltipWindow (nullptr, 700), editor (editorWindow) {}

    String getTipFor (Component& c) override
    {
        return c.getTopLevelComponent() != &editor ? MidiLearnable::describe (c, TooltipWindow::getTipFor (c)) : String();
    }

private:
    Component& editor;
};

//==============================================================================
class MainHostWindow final : public DocumentWindow,
                             public ApplicationCommandTarget,
                             public ChangeListener,
                             public FileDragAndDropTarget
{
public:
    //==============================================================================
    MainHostWindow();
    ~MainHostWindow() override;

    //==============================================================================
    void closeButtonPressed() override;
    void changeListenerCallback (ChangeBroadcaster*) override;

    bool isInterestedInFileDrag (const StringArray& files) override;
    void fileDragEnter (const StringArray& files, int, int) override;
    void fileDragMove (const StringArray& files, int, int) override;
    void fileDragExit (const StringArray& files) override;
    void filesDropped (const StringArray& files, int, int) override;

    ApplicationCommandTarget* getNextCommandTarget() override;
    void getAllCommands (Array<CommandID>&) override;
    void getCommandInfo (CommandID, ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    void tryToQuitApplication();

    /** Asks first if quitting would stop a NAM Capture, which takes minutes. */
    void askToStopNamCapture (std::function<void()> then);

    void createPlugin (const PluginDescriptionAndPreference&, Point<int> pos);

    // forReplacing: only plug-ins, to put in a node's place (see PluginGraph::replaceNode()), not the
    // I/O, the master's bus, the tools, or the EQ imports
    void addPluginsToMenu (PopupMenu&, bool forReplacing = false);
    std::optional<PluginDescriptionAndPreference> getChosenType (int menuID) const;

    std::unique_ptr<GraphDocumentComponent> graphHolder;

    void showWindow();

    /** Shows it and brings it to the front, without waiting for a Dock icon (see showWindow()). */
    void showNow();
    void hideWindow();
    void showAudioSettings();
    // afterSaving, if given, runs once the dialog has saved the preset, not if it's cancelled
    void saveAsPreset (std::function<void()> afterSaving = nullptr);

    /** Cmd-S: saves over the loaded preset, or master preset if the master is shown, without asking,
        unless the plug-in windows aren't as in its window layout, which it then offers to save too. A scene, whose save can update its other scenes, or a preset not yet saved, opens the Save
        dialog instead, which says what saving does. */
    void savePreset();

    // Saves over a loaded preset, asking first if plug-ins that didn't load would be lost from it, and
    // whether to save the window layout too, if the windows aren't as in it
    void saveOverLoadedPreset (PluginGraph&, std::function<void (bool withWindowLayout)> save);

    // The Save dialog for a preset or a master preset; afterSaving as for saveAsPreset()
    void showSaveDialog (PluginGraph&, std::function<void()> afterSaving = nullptr);
    void showPluginListWindow();
    void showMidiMappingsWindow();
    void loadPreset (juce::File);

    //==============================================================================
    // The master (see MasterChain.h): a graph after the preset's, with presets of its own

    /** The master's editor's menu: its presets, saving, and the bus's width. */
    void showMasterMenu (juce::Component* target);
    void loadMasterPreset (const juce::File&);
    void stepMasterPreset (int delta);

    /** A preset's name as shown, followed by a dot and the master preset's while the master runs,
        i.e. while the preset has a Master node. Just the name if the master isn't a saved preset. */
    juce::String withMasterPresetName (const juce::String& presetName) const;
    void newMasterPreset();
    void saveMasterPreset (bool asNewPreset);

    // Loads unsaved changes kept when Curve quit (see SessionRecovery), as changes to their preset
    void restoreUnsavedChanges (const juce::XmlElement& kept, const juce::File& preset);
    void restoreUnsavedMasterChanges (const juce::XmlElement& kept, const juce::File& masterPreset);
    SessionRecovery* getSessionRecovery() const  { return sessionRecovery.get(); }

    // Clears the graph back to its default audio nodes, asking first if there are unsaved changes
    void newPreset();   // asks what it starts with
    void startNewPreset (Curve::PresetTemplate);
    void showOnlineCalibrationDialogForCreation (juce::Point<int> pos);
    void showOnlineCalibrationDialogForNode (juce::AudioProcessorGraph::Node* node);
    void applyCalibrationProfileAtLocation (const CalibrationProfile& profile, juce::Point<int> pos);
    void importCalibrationFileForCreation (juce::Point<int> pos);
    void importCalibrationFileForNode (juce::AudioProcessorGraph::Node* node);
    void importCalibrationFile (PluginGraph&, juce::AudioProcessorGraph::NodeID, const juce::File&);
    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }
    void showAboutBox();
    void showUpdateBanner (const juce::String& version, const juce::String& downloadUrl);
    void showAppMenu (juce::Component* target = nullptr);
    std::function<void (juce::Component*)> onShowAppMenu;

    /** After the title is set again, e.g. for another preset, so what shows its name follows */
    std::function<void()> onTitleChanged;

    static constexpr int onlineCalibrationCreateMenuID = 0x50000;
    static constexpr int importCalibrationCreateMenuID = 0x50001;

private:
    // Loading presets: coalesced when they're asked for faster than plug-ins can safely be created and
    // destroyed, and never one inside another (see loadPreset())
    juce::File pendingPresetFile;
    bool isLoadingPreset = false, isPresetLoadScheduled = false;

    // The master's unsaved changes were just restored: the preset's status message says so too
    bool restoredMasterChanges = false;
    juce::uint32 lastPresetLoadTime = 0, windowsOpenGeneration = 0;
    void loadPendingPreset();
    void loadPresetNow (juce::File, bool switchingQuickly);
    void openPresetPluginWindows (bool afterSettling);

    std::unique_ptr<SessionRecovery> sessionRecovery;


    //==============================================================================
    CurveAudioDeviceManager deviceManager;
    AudioPluginFormatManager formatManager;

    std::vector<PluginDescription> internalTypes;
    KnownPluginList knownPluginList;
    KnownPluginList::SortMethod pluginSortMethod;
    Array<PluginDescriptionAndPreference> pluginDescriptionsAndPreference;

    class PluginListWindow;
    std::unique_ptr<PluginListWindow> pluginListWindow;
    std::unique_ptr<PluginChangeWatcher> pluginChangeWatcher;

    // Updated plug-ins Curve had loaded, from Update List: once its scan has finished, a restart
    // is offered, as their new versions only run after one
    juce::StringArray restartNeededFor;
    void offerRestartForUpdatedPlugins();
    void restartCurve();
    std::unique_ptr<juce::DocumentWindow> midiMappingsWindow;   // refers to graphHolder's graph
    ScopedMessageBox messageBox;
    TooltipsOutsideEditor tooltips { *this };

    // Fades out and suspends the audio around a change that replaces the whole graph
    void replaceGraph (const std::function<void()>& replace);

    // As replaceGraph(), for the master's graph: the master fades out too
    void replaceMaster (const std::function<void()>& replace);

    // The editor's title: the preset, or the master preset while the master's shown
    void updateTitle();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainHostWindow)
};
