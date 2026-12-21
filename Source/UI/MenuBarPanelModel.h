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

#include "MainHostWindow.h"
#include "PanelPlugins.h"
#include "MenuBarPanelState.h"
#include "VolumeKeyManager.h"
#include "OutputVolume.h"
#include "OutputMeter.h"
#include "OutputMonitor.h"
#include "PresetSlots.h"
#include "WindowArrangement.h"
#include "IdleReleaseController.h"
#include "AudioProblems.h"
#include "SessionRecovery.h"
#include "../Plugins/MeterNode.h"
#include "../Plugins/TunerNode.h"

//==============================================================================
/**
    What the menu bar panel shows, and what its controls do, apart from AppKit.

    Everything here runs on the message thread and only reads what the graph and device already
    hold: names, bypass and mute flags, the preset list. It never asks a plug-in for its state or
    takes its callback lock, so the panel can't hold up the audio. It listens for changes only
    while the panel is open (see setListening()), and tells the panel once per batch of changes.
*/
class MenuBarPanelModel final : public MenuBarPanelState::Source,
                                private juce::ChangeListener,
                                private juce::AsyncUpdater
{
public:
    using Preset = MenuBarPanelState::Preset;
    using Plugin = MenuBarPanelState::Plugin;
    using State  = MenuBarPanelState::State;

    explicit MenuBarPanelModel (MainHostWindow& w) : mainWindow (w) {}

    ~MenuBarPanelModel() override
    {
        setListening (false);
        setMetering (false);
        setPluginMetering (false);
    }

    void setListening (bool shouldListen) override
    {
        if (shouldListen == isListening)
            return;

        isListening = shouldListen;

        auto* graph = getGraph();

        if (shouldListen)
        {
            if (graph != nullptr)
            {
                graph->addChangeListener (this);
                graph->graph.addChangeListener (this);
                listenedGraph = graph;
            }

            // Which master preset is loaded, and whether it's changed
            if (auto* master = getMasterGraph())
            {
                master->addChangeListener (this);
                master->graph.addChangeListener (this);
                listenedMaster = master;
            }

            mainWindow.getDeviceManager().addChangeListener (this);
        }
        else
        {
            if (listenedGraph != nullptr)
            {
                listenedGraph->removeChangeListener (this);
                listenedGraph->graph.removeChangeListener (this);
                listenedGraph = nullptr;
            }

            if (listenedMaster != nullptr)
            {
                listenedMaster->removeChangeListener (this);
                listenedMaster->graph.removeChangeListener (this);
                listenedMaster = nullptr;
            }

            mainWindow.getDeviceManager().removeChangeListener (this);
            cancelPendingUpdate();
        }
    }

    State getState() const override
    {
        State state;
        auto* graph = getGraph();

        addPresets (state, graph);
        addMasterPresets (state, graph);

        if (graph != nullptr)
        {
            // Only a saved preset can have changes; a new graph counts as changed from the start
            state.isPresetModified = graph->getFile().existsAsFile() && graph->hasChangedSinceSaved();
            addPlugins (state, *graph);

            // The master's plug-ins asked for, while the preset sends to the master
            if (auto* master = getMasterGraph(); master != nullptr && graph->hasMasterNode()
                    && mainWindow.graphHolder != nullptr && mainWindow.graphHolder->isMasterLoaded())
                addPlugins (state, *master);
            state.latencySamples = mainWindow.graphHolder != nullptr ? mainWindow.graphHolder->getTotalLatencySamples()
                                                                     : graph->graph.getLatencySamples();
            state.numPluginWindows = graph->getNumPluginWindows();
            state.arePluginWindowsHidden = graph->arePluginWindowsHidden();
            state.arePluginWindowPositionsLocked = PluginWindow::arePositionsLocked();
            state.hasWindowLayout = graph->getFile().existsAsFile();
            state.isBypassingAll = graph->isBypassingAll();
        }

        if (auto* device = mainWindow.getDeviceManager().getCurrentAudioDevice())
        {
            state.deviceName = device->getName();
            state.sampleRate = device->getCurrentSampleRate();
            state.bufferSize = device->getCurrentBufferSizeSamples();
        }
        else if (auto* idle = getIdleReleaseController(); idle != nullptr && idle->isReleased())
        {
            // Closed on purpose: say so, rather than that there's no interface
            state.releasedDeviceName = mainWindow.getDeviceManager().getAudioDeviceSetup().outputDeviceName;
        }

        // The header says when there's no interface; anything else is said below it
        if (const auto problem = AudioProblems::find (mainWindow.getDeviceManager());
            ! problem.isEmpty() && state.deviceName.isNotEmpty())
        {
            state.audioProblem = problem.text;
            state.audioProblemDetail = problem.detail;
            state.audioProblemFix = AudioProblems::describeFix (problem.fix);
        }

        addLive (state, graph);
        state.isEditorShowing = mainWindow.isVisible();
        state.isEditorInView = state.isEditorShowing && WindowArrangement::isInView (mainWindow);
        return state;
    }

    // Only the volume, tempo and transport, which the panel follows while it's open, rather than
    // everything, e.g. every preset file
    State getLiveState() const override
    {
        State state;
        addLive (state, getGraph());
        return state;
    }

    static void addLive (State& state, PluginGraph* graph)
    {
        using Kind = MenuBarPanelState::State::VolumeKind;

        switch (VolumeKeyManager::getVolumeControl())
        {
            case VolumeKeyManager::VolumeControl::curve:
                state.volumeKind = Kind::curve;
                state.volumeDescription = VolumeKeyManager::describeVolume();
                break;

            case VolumeKeyManager::VolumeControl::interface:
                state.volumeKind = Kind::interface;
                state.interfaceVolume = VolumeKeyManager::getInterfaceVolume();
                state.volumeDescription = juce::String (juce::roundToInt (state.interfaceVolume * 100.0f)) + "%";
                break;

            case VolumeKeyManager::VolumeControl::none:
                break;
        }

        state.volumeSteps = VolumeKeyManager::getVolumeSteps();
        state.isVolumeMuted = VolumeKeyManager::isVolumeMuted();
        state.maxVolumeSteps = OutputVolume::maxSteps;

        if (graph != nullptr)
        {
            state.tempo = graph->getTransport().getTempo();
            state.timeSignature = graph->getTransport().getTimeSignature().describe();
            state.isTransportPlaying = graph->getTransport().isPlaying();
        }

        state.isMuted = OutputMonitor::muted.load();
        state.isDimmed = OutputMonitor::dimmed.load();
        state.isMono = OutputMonitor::mono.load();
    }

    //==============================================================================
    /** While a dialog is open, or Curve is asking about unsaved changes kept from before, the
        panel's presets, Save and Audio Settings wait: a preset loaded under a dialog would replace
        what it's working on, and a second dialog would open on top of the first. The dialog is
        brought forward instead. MIDI and launch loads wait in the same way */
    static bool isBusy()
    {
        if (auto* modal = juce::Component::getCurrentlyModalComponent())
        {
            modal->toFront (true);
            return true;
        }

        return SessionRecovery::isAsking();
    }

    void loadPreset (const juce::File& file) override
    {
        if (! isBusy())
            mainWindow.loadPreset (file);
    }
    void loadMasterPreset (const juce::File& file) override
    {
        if (! isBusy())
            mainWindow.loadMasterPreset (file);
    }

    void assignKey (const juce::File& file, int slot) override { PresetSlots::assign (PresetSlots::Kind::key, file, slot); }

    void setTempo (double bpm) override
    {
        if (auto* graph = getGraph())
            graph->setTempo (bpm); // as the editor's, a change to the preset
    }

    // Part of the preset, as the editor's menu sets it
    void setTimeSignature (const juce::String& sig) override
    {
        if (auto* graph = getGraph())
            graph->setTimeSignature (HostTransport::TimeSignature::parse (sig));
    }

    void tapTempo() override
    {
        if (auto* graph = getGraph())
            graph->tapTempo();
    }

    void setTransportPlaying (bool shouldPlay) override
    {
        if (auto* graph = getGraph())
            graph->setTransportPlaying (shouldPlay);
    }

    // A Meter plug-in measures only while something shows it, so the panel asks it to while it's open
    MenuBarPanelState::MeterReading readMeter (juce::uint32 id) override
    {
        MenuBarPanelState::MeterReading reading;

        if (! metering)
            return reading;

        pruneMeasured();

        auto [graph, nodeID] = resolve (id);
        auto node = graph != nullptr ? graph->graph.getNodeForId (nodeID) : nullptr;
        auto* meter = node != nullptr ? dynamic_cast<MeterNode*> (node->getProcessor()) : nullptr;

        if (meter == nullptr)
            return reading;

        startMeasuring (node);

        using Mode = MenuBarPanelState::MeterReading::Mode;
        auto& dsp = meter->getDsp();
        const auto channels = juce::jlimit (1, 2, meter->getTotalNumInputChannels());

        reading.isValid = true;
        reading.mode = (Mode) (int) meter->getMode();
        reading.numChannels = channels;
        reading.vuReferenceDb = meter->getVuReferenceDb();
        reading.momentary = dsp.getMomentaryLufs();
        reading.shortTerm = dsp.getShortTermLufs();
        reading.integrated = dsp.getIntegratedLufs();
        reading.correlation = dsp.getCorrelation();

        for (int ch = 0; ch < channels; ++ch)
        {
            reading.peak[ch] = dsp.consumeSecondPeak (ch);
            reading.truePeak[ch] = dsp.consumeSecondTruePeak (ch);
            reading.rms[ch] = dsp.getRms (ch);
            reading.vu[ch] = dsp.getVu (ch);
            reading.over[ch] = dsp.hasOver (ch);
        }

        if (channels == 1)
        {
            reading.peak[1] = reading.peak[0];
            reading.truePeak[1] = reading.truePeak[0];
            reading.rms[1] = reading.rms[0];
            reading.vu[1] = reading.vu[0];
            reading.over[1] = reading.over[0];
        }

        // A plug-in upstream can put out NaN or infinity, which would then read as nothing, or as
        // the other channel, or break the panel's number formatting: shown as silence or as over
        const auto level = [] (float& v) { if (! std::isfinite (v)) v = std::isnan (v) ? 0.0f : 1000.0f; };
        const auto lufs = [] (float& v) { if (! std::isfinite (v)) v = -200.0f; };

        for (int ch = 0; ch < 2; ++ch)
            for (auto* v : { &reading.peak[ch], &reading.truePeak[ch], &reading.rms[ch], &reading.vu[ch] })
                level (*v);

        for (auto* v : { &reading.momentary, &reading.shortTerm, &reading.integrated })
            lufs (*v);

        reading.correlation = std::isfinite (reading.correlation) ? juce::jlimit (-1.0f, 1.0f, reading.correlation) : 0.0f;
        return reading;
    }
    void saveAsPreset() override
    {
        if (! isBusy())
            mainWindow.saveAsPreset();
    }

    void setBypassed (juce::uint32 id, bool shouldBypass) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            graph->setNodeBypassed (nodeID, shouldBypass);
    }

    void setMuted (juce::uint32 id, bool shouldMute) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            graph->setNodeMuted (nodeID, shouldMute);
    }

    // A Tuner, likewise, listens only while something shows it
    MenuBarPanelState::TunerReading readTuner (juce::uint32 id) override
    {
        MenuBarPanelState::TunerReading reading;

        if (! metering)
            return reading;

        pruneMeasured();

        auto [graph, nodeID] = resolve (id);
        auto node = graph != nullptr ? graph->graph.getNodeForId (nodeID) : nullptr;
        auto* tuner = node != nullptr ? dynamic_cast<TunerNode*> (node->getProcessor()) : nullptr;

        if (tuner == nullptr)
            return reading;

        startMeasuring (node);
        tuner->getSnapshot (tunerSnapshot);

        const auto& r = tunerSnapshot.reading;
        const auto sharp = juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xaf"));

        reading.isValid = true;
        reading.isShown = r.isShown() && r.note >= 0;
        reading.isHeld = r.state == TunerDsp::Reading::State::held;
        reading.isSettling = r.state == TunerDsp::Reading::State::settling;
        // As its window has it: a note held after it stops stays green if it ended in tune
        reading.isInTune = r.isInTune() || (r.state == TunerDsp::Reading::State::held && std::abs (r.cents) <= TunerDsp::inTuneCents);
        reading.isMuted = tuner->getMuteParameter().isOn();
        reading.cents = r.cents;
        reading.hz = r.hz;
        reading.string = r.string;

        if (reading.isShown)
        {
            reading.note = juce::String (TunerDsp::noteName (r.note)).replace ("#", sharp);
            reading.octave = TunerDsp::noteOctave (r.note);
        }

        for (const auto midi : tunerSnapshot.stringNotes)
            reading.strings.add (juce::String (TunerDsp::noteName (midi)).replace ("#", sharp) + juce::String (TunerDsp::noteOctave (midi)));

        reading.stringCents = tunerSnapshot.stringCents;
        return reading;
    }

    void setTunerMuted (juce::uint32 id, bool shouldMute) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            if (auto node = graph->graph.getNodeForId (nodeID))
                if (auto* tuner = dynamic_cast<TunerNode*> (node->getProcessor()))
                    tuner->getMuteParameter().set (shouldMute);
    }

    void toggleEditor (juce::uint32 id) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
        {
            if (auto node = graph->graph.getNodeForId (nodeID))
            {
                // Showing: closed. Hidden with the others, or minimised: shown again
                if (graph->isWindowShowing (*node, PluginWindow::Type::normal))
                    graph->closeWindowFor (*node, PluginWindow::Type::normal);
                // In front without taking the keys, which would close the panel
                else if (auto* w = graph->getOrCreateWindowFor (node, PluginWindow::Type::normal))
                    WindowArrangement::bringToFront ({ w });

                triggerAsyncUpdate();
            }
        }
    }

    // Shown again from the node's menu in the graph editor, Show in Menu Bar Panel
    void hideFromPanel (juce::uint32 id) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            if (auto node = graph->graph.getNodeForId (nodeID))
                graph->setShownInPanel (*node, false);
    }

    void setVolume (int steps, bool muted) override  { VolumeKeyManager::setVolume (steps, muted); }
    void setInterfaceVolume (float volume) override  { VolumeKeyManager::setInterfaceVolume (volume); }

    void setWindowKeptOnTop (juce::uint32 id, bool shouldKeepOnTop) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            graph->setWindowKeptOnTop (nodeID, shouldKeepOnTop);
    }

    // In front without taking the keys, which would close the panel (see PluginGraph)
    void setWindowCropEditing (juce::uint32 id, bool shouldEdit) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            graph->setWindowCropEditing (nodeID, shouldEdit);
    }

    void removeWindowCrop (juce::uint32 id) override
    {
        if (auto [graph, nodeID] = resolve (id); graph != nullptr)
            graph->removeWindowCrop (nodeID);
    }

    void setPluginWindowPositionsLocked (bool shouldLock) override
    {
        if (auto* graph = getGraph())
            graph->setPluginWindowPositionsLocked (shouldLock);
    }

    void setMetering (bool shouldMeter) override    { OutputMeter::setEnabled (shouldMeter); }

    // Meters no longer in either graph, deleted or left behind by a preset switch, which holding on
    // to would keep alive until the panel closes
    void pruneMeasured()
    {
        measured.erase (std::remove_if (measured.begin(), measured.end(), [this] (const auto& node)
        {
            for (auto* graph : { getGraph(), getMasterGraph() })
                if (graph != nullptr && graph->graph.getNodeForId (node->nodeID) == node.get())
                    return false;

            stopMeasuring (*node);
            return true;
        }), measured.end());
    }

    // Meters and tuners measure only while something shows them
    void startMeasuring (const juce::AudioProcessorGraph::Node::Ptr& node)
    {
        if (std::any_of (measured.begin(), measured.end(), [&node] (const auto& n) { return n == node; }))
            return;

        if (auto* meter = dynamic_cast<MeterNode*> (node->getProcessor()))
            meter->addMeasurer();
        else if (auto* tuner = dynamic_cast<TunerNode*> (node->getProcessor()))
            tuner->addMeasurer();

        measured.push_back (node);
    }

    static void stopMeasuring (juce::AudioProcessorGraph::Node& node)
    {
        if (auto* meter = dynamic_cast<MeterNode*> (node.getProcessor()))
            meter->removeMeasurer();
        else if (auto* tuner = dynamic_cast<TunerNode*> (node.getProcessor()))
            tuner->removeMeasurer();
    }

    void setPluginMetering (bool shouldMeter) override
    {
        metering = shouldMeter;

        if (! shouldMeter)
        {
            for (auto& node : measured)
                stopMeasuring (*node);

            measured.clear();
        }
    }
    void readOutputPeaks (float& left, float& right) override    { OutputMeter::read (left, right); }

    void setOutputSwitch (MenuBarPanelState::OutputSwitch which, bool on) override
    {
        using S = MenuBarPanelState::OutputSwitch;

        switch (which)
        {
            case S::bypassAll:  if (auto* graph = getGraph()) graph->setBypassingAll (on); break;
            case S::mute:       OutputMonitor::muted.store (on); break;
            case S::dim:        OutputMonitor::dimmed.store (on); break;
            case S::mono:       OutputMonitor::mono.store (on); break;
        }

        triggerAsyncUpdate();
    }

    void togglePluginWindows() override
    {
        if (auto* graph = getGraph())
            graph->togglePluginWindows();
    }

    void restoreWindowLayout() override
    {
        if (auto* graph = getGraph())
            graph->restoreWindowLayout();
    }

    // Hidden if it's in view; brought to the front if it's open but behind other windows, or on
    // another Space, which is easy to lose with no Dock icon to click
    void toggleGraphEditor() override
    {
        if (mainWindow.isVisible() && WindowArrangement::isInView (mainWindow))
            mainWindow.hideWindow();
        else
            mainWindow.showWindow();
    }

private:
    using NodeID = juce::AudioProcessorGraph::NodeID;

    // The Meter plug-ins the panel has asked to measure while it's open; held, so one removed from
    // the graph meanwhile can still be told to stop
    bool metering = false;
    std::vector<juce::AudioProcessorGraph::Node::Ptr> measured;
    TunerNode::Snapshot tunerSnapshot; // Kept, so reading a tuner doesn't allocate each time

    PluginGraph* getGraph() const
    {
        return mainWindow.graphHolder != nullptr ? mainWindow.graphHolder->graph.get() : nullptr;
    }

    PluginGraph* getMasterGraph() const
    {
        return mainWindow.graphHolder != nullptr ? mainWindow.graphHolder->masterGraph.get() : nullptr;
    }

    // The panel's ID for a plug-in: its node's, with the top bit set for the master's, as the two
    // graphs number their nodes separately
    static constexpr juce::uint32 masterIdBit = 0x80000000u;

    std::pair<PluginGraph*, NodeID> resolve (juce::uint32 id) const
    {
        if ((id & masterIdBit) != 0)
            return { getMasterGraph(), NodeID (id & ~masterIdBit) };

        return { getGraph(), NodeID (id) };
    }

    void addPresets (State& state, PluginGraph* graph) const
    {
        // Sorted alphabetically, matching MIDI program change numbers
        const auto files = PluginGraph::getPresetFiles();
        const auto current = graph != nullptr ? graph->getFile() : juce::File();

        juce::StringArray groups;
        std::map<juce::String, int> groupSizes;

        for (const auto& file : files)
        {
            groups.add (PluginGraph::readSceneGroup (file));

            if (groups.strings.getLast().isNotEmpty())
                ++groupSizes[groups.strings.getLast()];
        }

        // A group's, if it has others in it: as shown, with each group's scenes together
        juce::StringArray shownGroups;

        for (const auto& g : groups)
            shownGroups.add (g.isNotEmpty() && groupSizes[g] > 1 ? g : juce::String());

        const auto keys = PresetSlots::resolveKeys (files, shownGroups);
        const auto assigned = PresetSlots::load (PresetSlots::Kind::key);

        for (int i = 0; i < files.size(); ++i)
        {
            Preset preset;
            preset.name = files[i].getFileNameWithoutExtension();
            preset.file = files[i];
            preset.isCurrent = files[i] == current;
            preset.keySlot = keys[(size_t) i];
            preset.shortcut = PresetSlots::describeKey (preset.keySlot);
            preset.isKeyAssigned = assigned.count (preset.keySlot) > 0 && juce::String (assigned.at (preset.keySlot)) == preset.name;

            if (groups[i].isNotEmpty() && groupSizes[groups[i]] > 1)
            {
                preset.groupColour = PluginGraph::getSceneGroupColour (groups[i]);
                preset.group = groups[i];
            }

            state.presets.add (preset);
        }
    }

    void addMasterPresets (State& state, PluginGraph* graph) const
    {
        auto* master = mainWindow.graphHolder != nullptr ? mainWindow.graphHolder->masterGraph.get() : nullptr;

        // Only while the preset sends to the master
        if (graph == nullptr || master == nullptr || ! graph->hasMasterNode())
            return;

        state.showsMaster = true;
        state.isMasterModified = master->getFile().existsAsFile() && master->hasChangedSinceSaved();

        for (const auto& file : PluginGraph::getMasterPresetFiles())
        {
            Preset preset;
            preset.name = file.getFileNameWithoutExtension();
            preset.file = file;
            preset.isCurrent = file == master->getFile();
            state.masterPresets.add (preset);
        }
    }

    static void addPlugins (State& state, PluginGraph& graph)
    {
        using IOProcessor = juce::AudioProcessorGraph::AudioGraphIOProcessor;

        std::vector<Curve::PanelPlugins::Node> nodes;
        std::map<juce::uint32, Plugin> plugins;
        std::multimap<juce::String, Plugin> tools; // an older preset may have more than one of a tool

        for (auto* node : graph.graph.getNodes())
        {
            auto* processor = node->getProcessor();

            if (processor == nullptr)
                continue;

            Plugin plugin;
            plugin.isInMaster = graph.isMaster();
            plugin.id = node->nodeID.uid | (plugin.isInMaster ? masterIdBit : 0u);
            plugin.canBypass = PluginGraph::canBeBypassed (*processor);
            plugin.isBypassed = node->isBypassed();
            plugin.isMuted = graph.isNodeMuted (node->nodeID);
            plugin.canTurnOff = ! plugin.canBypass && processor->getTotalNumInputChannels() > 0
                             && processor->getTotalNumOutputChannels() == 0 && ! processor->producesMidi();
            plugin.hasEditor = processor->hasEditor() && ! PluginGraph::isConfiguredByAudioSettings (*processor);
            plugin.isWindowOpen = graph.isWindowShowing (*node, PluginWindow::Type::normal);
            plugin.isWindowKeptOnTop = graph.isWindowKeptOnTop (node->nodeID);
            plugin.isWindowCropped = graph.isWindowCropped (node->nodeID);
            plugin.isEditingWindowCrop = graph.isEditingWindowCrop (node->nodeID);
            if (auto* meter = dynamic_cast<MeterNode*> (processor))
            {
                plugin.isMeter = true;
                plugin.meterMode = (int) meter->getMode();
            }
            else if (auto* tuner = dynamic_cast<TunerNode*> (processor))
            {
                plugin.isTuner = true;
                plugin.isTunerMuted = tuner->getMuteParameter().isOn();
                plugin.tunerHasStrings = tuner->getInstrument() != TunerNode::chromatic;
                plugin.tunerHasOutput = tuner->getTotalNumOutputChannels() > 0;
            }

            // The graph's I/O and the loopback nodes are set up in Audio Settings, not here
            const bool isIO = dynamic_cast<IOProcessor*> (processor) != nullptr
                           || PluginGraph::isConfiguredByAudioSettings (*processor)
                           || PluginGraph::isMasterBusNode (*processor);

            // Curve's tools have a row of their own, not a place among the plug-ins
            if (PluginGraph::isTool (*processor))
            {
                if (graph.isShownInPanel (*node) && plugin.hasEditor)
                {
                    plugin.label = graph.getNodeDisplayName (node->nodeID);
                    plugin.toolName = processor->getName();
                    tools.emplace (processor->getName(), plugin);
                }

                continue;
            }

            const bool listed = ! isIO && graph.isShownInPanel (*node)
                             && (plugin.canBypass || plugin.canTurnOff || plugin.hasEditor);

            nodes.push_back ({ node->nodeID.uid,
                               graph.getNodeDisplayName (node->nodeID).toStdString(),
                               listed,
                               (double) node->properties.getWithDefault ("x", 0.5),
                               (double) node->properties.getWithDefault ("y", 0.5) });

            plugins[node->nodeID.uid] = plugin;   // by the node's own ID, as PanelPlugins lists them
        }

        std::vector<Curve::PanelPlugins::Edge> edges;

        for (const auto& connection : graph.graph.getConnections())
            edges.emplace_back (connection.source.nodeID.uid, connection.destination.nodeID.uid);

        for (const auto& entry : Curve::PanelPlugins::list (nodes, edges))
        {
            auto plugin = plugins[entry.id];
            plugin.label = juce::String (entry.label);
            state.plugins.push_back (plugin);
        }

        for (const auto& name : PluginGraph::getToolNames())
        {
            const auto [first, last] = tools.equal_range (name);

            for (auto tool = first; tool != last; ++tool)
                state.tools.push_back (tool->second);
        }
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        // The graph and device each send their own message; one update covers both
        triggerAsyncUpdate();
    }

    void handleAsyncUpdate() override
    {
        // A preset load can replace the graph, which mustn't be left listened to
        if (isListening && getGraph() != listenedGraph.get())
        {
            setListening (false);
            setListening (true);
        }

        if (onChange != nullptr)
            onChange();
    }

    MainHostWindow& mainWindow;
    bool isListening = false;
    juce::WeakReference<PluginGraph> listenedGraph, listenedMaster;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MenuBarPanelModel)
};
