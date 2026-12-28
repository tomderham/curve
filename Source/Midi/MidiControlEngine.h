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
#include "HeldMidi.h"
#include "MidiMapping.h"

class PluginGraph;

//==============================================================================
/**
    Receives MIDI from the inputs enabled in Audio Settings and applies MIDI
    mappings to plugin parameters, node bypass and preset selection.

    Mapped messages are consumed; everything else is forwarded unchanged to the
    graph's MIDI input. Matching happens on the MIDI thread, and mappings are
    applied on the message thread.

    In learn mode, moving a control in a plugin's GUI (or clicking a node's
    bypass button) selects a target, and the next CC, note or program change
    received is mapped to it.

    The master's nodes can be mapped as the preset's are. Those mappings are saved with the master
    preset, so they work with every preset that uses it, and a control mapped in both does both.
*/
class MidiControlEngine final : public MidiInputCallback,
                                private AsyncUpdater,
                                private ChangeListener
{
public:
    explicit MidiControlEngine (MidiMessageCollector& passThroughCollector);
    ~MidiControlEngine() override;

    void setGraph (PluginGraph*);
    void setMasterGraph (PluginGraph*);

    /** Whether the master's mappings do anything: while it runs, or is being edited. Otherwise
        the controls they use reach the preset as any others do. */
    void setMasterMappingsActive (bool shouldBeActive);

    /** The master's graph's MIDI input, while it runs, which gets what isn't mapped as the
        preset's does; nullptr while it doesn't. */
    void setMasterPassThrough (MidiMessageCollector* collector)  { masterPassThrough.store (collector, std::memory_order_release); }

    // All called on the message thread
    std::function<void (const File&)> onLoadPreset;
    std::function<File()> getPendingPreset;                 // one asked for that hasn't loaded yet, if any
    std::function<void (const String&)> onStatusMessage;    // an empty string clears it
    std::function<void()> onLearnStateChanged;
    std::function<void()> onTogglePluginWindows;            // from an app-wide control
    std::function<void()> onRestoreWindowLayout;            // from an app-wide control
    std::function<void (int)> onStepMasterPreset;           // next (1) or previous (-1) master preset

    //==============================================================================
    bool isLearning() const                                     { return learnMode; }
    void setLearning (bool shouldLearn);

    const std::optional<MidiMappingTarget>& getLearnTarget() const { return learnTarget; }
    /** In the preset's graph, unless another is given. */
    void selectLearnTarget (const MidiMappingTarget&, PluginGraph* targetGraph = nullptr);
    bool isLearnTarget (const PluginGraph&, AudioProcessorGraph::NodeID) const;
    bool learnTargetHasMapping() const;
    void removeMappingForLearnTarget();

    /** Waits for one MIDI control and assigns it to next/previous preset. */
    void learnPresetStep (bool next, std::function<void (const MidiTrigger&)> onLearned);

    /** Waits for one MIDI control and assigns it to showing and hiding the plug-in windows. */
    void learnPluginWindowsControl (std::function<void (const MidiTrigger&)> onLearned);

    /** Waits for one MIDI control and assigns it to an app-wide control (see MidiMappingTarget::forGlobal()). */
    void learnGlobalControl (const MidiMappingTarget&, std::function<void (const MidiTrigger&)> onLearned);

    /** Stops waiting for either. */
    void cancelPresetStepLearn();

    //==============================================================================
    // App-wide controls, kept in user settings rather than in presets
    const MidiMappingSet& getGlobalMappings() const             { return globalMappings; }
    void clearGlobalMappings();
    void clearGlobalMapping (const MidiMappingTarget&);

    static bool isProgramChangePresetSelectEnabled();
    void setProgramChangePresetSelectEnabled (bool);

    //==============================================================================
    /** Hears each message a mapping gets, e.g. to find the range of values a
        pedal sends. Called on the message thread. */
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void mappedMessageReceived (const MidiMessage&) = 0;
    };

    void addListener (Listener* l)      { listeners.add (l); }
    void removeListener (Listener* l)   { listeners.remove (l); }

    //==============================================================================
    void handleIncomingMidiMessage (MidiInput*, const MidiMessage&) override;

private:
    // A mapping, and the graph its target is in: the preset's, also for app-wide ones, or the master's
    struct Entry
    {
        MidiMapping mapping;
        bool inMaster = false;
        uint32 generation = 0;  // the graph's, when the table was made
    };

    struct Table
    {
        std::vector<Entry> entries;
        bool programChangeSelectsPreset = false;
    };

    struct PendingMessage
    {
        MidiMessage message;
        bool forLearning = false;
    };

    class ParameterWatcher;

    MidiMessageCollector& passThrough;
    std::atomic<MidiMessageCollector*> masterPassThrough { nullptr };
    void queueForGraphs (const MidiMessage&);
    PluginGraph* graph = nullptr;
    PluginGraph* masterGraph = nullptr;
    bool masterMappingsActive = false;
    void replaceGraph (PluginGraph*& current, PluginGraph* newGraph);
    PluginGraph* getGraph (const Entry& e) const    { return e.inMaster ? masterGraph : graph; }
    MidiMappingSet globalMappings;

    SpinLock tableLock;
    std::shared_ptr<const Table> table;

    CriticalSection pendingLock;
    std::vector<PendingMessage> pending;

    /** Passes a message on to the graph. If the audio interface is released for idleness, wakes it
        and holds the message until it's open, because restarting it clears the collector. */
    void forwardToGraph (const MidiMessage&);

    CriticalSection heldLock;
    HeldMidi heldWhileReleased;
    void forwardHeld();
    std::shared_ptr<std::atomic<bool>> isAlive = std::make_shared<std::atomic<bool>> (true);
    bool presetLoaded = false;

    // Learn state (message thread), plus a flag the MIDI thread reads
    bool learnMode = false;
    std::optional<MidiMappingTarget> learnTarget;
    PluginGraph* learnGraph = nullptr;  // the one learnTarget is in
    uint32 learnTargetGeneration = 0;   // that graph's, when learnTarget was selected
    std::optional<MidiMapping> lastLearned;
    uint32 lastLearnedTime = 0;
    std::optional<MidiMappingTarget> presetStepTarget;
    std::function<void (const MidiTrigger&)> onPresetStepLearned;
    std::atomic<bool> capturing { false };

    // Which values of the CC controls mapped to next/previous preset and the like are presses, so a
    // knob or fader steps once per movement rather than on every value (message thread)
    StepPresses stepPresses;

    // A button sending a press after a press sends no release, so it can't be followed, only
    // toggled (message thread)
    StepPresses repeatedPresses;
    bool isRepeatedPress (const MidiMessage&);
    std::vector<std::unique_ptr<ParameterWatcher>> watchers;
    ListenerList<Listener> listeners;

    std::shared_ptr<const Table> getTable() const;
    void rebuildTable();
    void updateCapturing();
    void updateWatchers();
    void saveGlobalMappings();

    void handleAsyncUpdate() override;
    void changeListenerCallback (ChangeBroadcaster*) override;

    void handleLearnMessage (const MidiMessage&);
    void applyMapping (const Entry&, int controlValue);
    bool isCurrent (const Entry&) const;
    bool isSkippedWhileMuted (const Table&, const Entry&) const;
    void stepPreset (int delta);
    void loadPreset (const juce::File& file);
    void loadPresetForProgram (int program);
    void parameterTouched (PluginGraph&, AudioProcessorGraph::NodeID, int paramIndex);
    String describeTarget (const PluginGraph&, const MidiMappingTarget&) const;
    void showLearnStatus (const String& detail = {});

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiControlEngine)
};
