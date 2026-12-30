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

#include <JuceHeader.h>
#include "../Plugins/PluginGraph.h"
#include "../Plugins/MidiLearnable.h"
#include "MultiCoreProcessing.h"
#include "../Midi/MidiControlEngine.h"
#include "../AudioDiagnostics.h"
#include "../Plugins/OutputInterfaceLoopbackNode.h"
#include "../AudioConstants.h"
#include "IdleReleaseController.h"
#include "AudioInputNeed.h"
#include "AudioInputChannels.h"
#include "AudioProblems.h"
#include "AudioStallWatch.h"
#include "OverloadWatch.h"
#include "OutputVolume.h"
#include "../Plugins/MasterChain.h"

namespace CurveControls { class OutputStrip; class TransportStrip; }
#include "OutputMeter.h"
#include "LatencyText.h"
#include "OutputGuard.h"
#include "OutputMonitor.h"

class MainHostWindow;

//==============================================================================
/**
    A panel that displays and edits a PluginGraph.
*/
class GraphEditorPanel final : public Component,
                               public ChangeListener,
                               private Timer
{
public:
    //==============================================================================
    GraphEditorPanel (PluginGraph& graph);
    ~GraphEditorPanel() override;

    void createNewPlugin (const PluginDescriptionAndPreference&, Point<int> position);

    /** Where nodes start, below the top bar, and the tools' strip if the preset has tools */
    int getNodesTop() const noexcept    { return nodesTop; }

    void paint (Graphics&) override;
    void resized() override;

    void paintOverChildren (Graphics&) override;

    void mouseDown (const MouseEvent&) override;
    void mouseUp   (const MouseEvent&) override;
    void mouseDrag (const MouseEvent&) override;
    bool keyPressed (const KeyPress&) override;

    void changeListenerCallback (ChangeBroadcaster*) override;

    /** Called when MIDI learn starts or stops, or its target changes. */
    void midiLearnStateChanged();

    /** Called when a plug-in window's crop starts or stops being edited. */
    void cropStateChanged();

    //==============================================================================
    void updateComponents();

    /** What keeps Curve from hearing what it should, for the nodes it affects to show: Audio Input
        and Interface Loopback (In). Repaints them only when it changes. */
    void setAudioProblem (const AudioProblems::Problem&);
    const AudioProblems::Problem& getAudioProblem() const noexcept  { return audioProblem; }

    /** Arranges the nodes by signal flow; the previous layout can be restored. */
    void tidyLayout();
    void undoTidyLayout();

    /** Resizes the window to the size the loaded preset's graph was laid out at, if it has one. */
    void applyPresetEditorSize();

    //==============================================================================
    void showPopupMenu (Point<int> position);

    /** The plug-ins the add menu has, in a list with a search field, beside the given area of
        the screen. What's chosen is added at the position given, or in a free space. */
    void showPluginPicker (Rectangle<int> screenArea, std::optional<Point<int>> position);

    /** Returns the AudioProcessorGraph node located under the given panel coordinate, if any. */
    AudioProcessorGraph::Node::Ptr getNodeAt (Point<int> position) const;

    //==============================================================================
    void beginConnectorDrag (AudioProcessorGraph::NodeAndChannel source,
                             AudioProcessorGraph::NodeAndChannel dest,
                             const MouseEvent&);
    void dragConnector (const MouseEvent&);
    void endDraggingConnector (const MouseEvent&);

    //==============================================================================
    PluginGraph& graph;
    MidiControlEngine* midiEngine = nullptr;

private:
    struct PluginComponent;
    struct ConnectorComponent;
    struct PinComponent;

    OwnedArray<PluginComponent> nodes;
    OwnedArray<ConnectorComponent> connectors;
    std::unique_ptr<ConnectorComponent> draggingConnector;
    std::unique_ptr<PopupMenu> menu;
    // Repaints the nodes while their loads are shown, and once more as they're hidden
    TimedCallback loadRefresh { [this] { refreshLoads(); } };
    bool wasShowingLoad = false;
    AudioProblems::Problem audioProblem;
    void refreshLoads();

    class BurgerButton;
    std::unique_ptr<BurgerButton> burgerButton;

    // Beside the menu: adding a plug-in from a list to search, not only from the right-click menu
    class AddButton;
    std::unique_ptr<AddButton> addButton;
    class PluginPicker;
    Component::SafePointer<CallOutBox> pluginPicker;

    /** Adds what the add menu's item, or the picker's row, with this ID is. */
    void addFromMenuID (int menuID, Point<int> position);

    /** Where a node added without a position goes: the free space nearest the middle. */
    Point<int> findSpaceForNewNode() const;

    // Locking and arranging the plug-in windows, beside the menu
    class WindowTools;
    std::unique_ptr<WindowTools> windowTools;

    // Mono, Dim, Mute and the volume, as the menu bar panel has them, and the preset's tempo and
    // the transport, top right (see TransportControls.h)
    std::unique_ptr<CurveControls::OutputStrip> outputStrip;

    // The tools' strip, under the top bar's buttons, and where nodes start below it
    static constexpr int topBarBottom = 36, toolStripTop = 40;
    int nodesTop = topBarBottom;
    std::unique_ptr<CurveControls::TransportStrip> transportStrip;

    // The master's editor: back to the preset's, and which master preset this is. It has no
    // transport of its own, as it follows the preset's
    std::unique_ptr<TextButton> backButton;
    Label masterTitle;
    void updateMasterTitle();

    PluginComponent* getComponentForPlugin (AudioProcessorGraph::NodeID) const;
    ConnectorComponent* getComponentForConnection (const AudioProcessorGraph::Connection&) const;
    PinComponent* findPinAt (Point<float>) const;

    void updateConnectorsForNode (AudioProcessorGraph::NodeID);
    bool isSameBus (AudioProcessorGraph::NodeID, bool isInput, int channelA, int channelB) const;
    void updateConnectorBundles();
    void updateConnectorStyles();
    void setHoverTarget (Component*);
    void setDraggingNode (bool);

    //==============================================================================
    // Set to what's under the mouse; a node's pins and buttons count as the node
    struct HoverTracker final : public MouseListener
    {
        explicit HoverTracker (GraphEditorPanel& p) : panel (p) {}

        void mouseEnter (const MouseEvent& e) override  { panel.setHoverTarget (e.eventComponent); }
        void mouseExit (const MouseEvent&) override     { panel.setHoverTarget (nullptr); }

        GraphEditorPanel& panel;
    };

    HoverTracker hoverTracker { *this };
    AudioProcessorGraph::NodeID hoveredNode;
    ConnectorComponent* hoveredConnector = nullptr;

    bool draggingNode = false;
    Image gridTile;
    bool gridTileForDragging = false;

    struct SavedNodePosition
    {
        AudioProcessorGraph::NodeID nodeID;
        Point<double> position;
        bool isFree = false;
    };

    std::vector<SavedNodePosition> layoutBeforeTidy;
    Rectangle<int> windowBeforeTidy;

    // The preset whose editor size was last taken, so it's taken once each load
    uint32 editorSizeGeneration = 0;

    // Resizes the window, within its limits and its display, so this panel is the size given
    void resizeWindowForPanelSize (Point<int>);

    // The nodes kept where they are at this panel's size, which becomes the graph's editor size
    void matchEditorSizeToPanel();

    //==============================================================================
    Point<int> originalTouchPos;

    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphEditorPanel)
};


//==============================================================================
/**
    Plays the preset's graph, and the master's after it while the preset has a Master node (see
    MasterChain.h), then Curve's volume, Mute, Dim and Mono.

    A preset switch fades out only what the preset plays: what it sends straight to the interface,
    and what it sends to the master. The master keeps running through it, so its plug-ins aren't
    interrupted. Switching master presets fades the master out as well.
*/
class FadingAudioProcessorPlayer final : public AudioIODeviceCallback,
                                         private AudioProcessorListener
{
public:
    FadingAudioProcessorPlayer() : player (true), masterPlayer (true)
    {
        masterMidiDrain.ensureSize (4096);
    }

    ~FadingAudioProcessorPlayer() override
    {
        setMasterProcessor (nullptr);
    }

    void setProcessor (AudioProcessor* proc)
    {
        player.setProcessor (proc);
        presetGraph.store (dynamic_cast<AudioProcessorGraph*> (proc), std::memory_order_release);
    }

    /** The master's graph, which runs after the preset's while the master is wanted. */
    void setMasterProcessor (AudioProcessor* proc)
    {
        if (auto* old = masterPlayer.getCurrentProcessor())
            old->removeListener (this);

        masterPlayer.setProcessor (proc);
        masterGraph.store (dynamic_cast<AudioProcessorGraph*> (proc), std::memory_order_release);

        // Its latency as the message thread sets it, for the audio thread to read
        masterLatency.store (latencyFromPreset (proc), std::memory_order_relaxed);

        if (proc != nullptr)
            proc->addListener (this);
    }

    AudioProcessor* getCurrentProcessor() const
    {
        return player.getCurrentProcessor();
    }

    MidiMessageCollector& getMidiMessageCollector()
    {
        return player.getMidiMessageCollector();
    }

    MidiMessageCollector& getMasterMidiMessageCollector()
    {
        return masterPlayer.getMidiMessageCollector();
    }

    Curve::Master::Chain& getMasterChain()  { return masterChain; }
    const Curve::Master::Chain& getMasterChain() const  { return masterChain; }

    void setMidiOutput (MidiOutput* midiOutputToUse)
    {
        player.setMidiOutput (midiOutputToUse);
    }

    void audioDeviceAboutToStart (AudioIODevice* device) override
    {
        player.audioDeviceAboutToStart (device);
        keepInputChannels (device);
        masterPlayer.audioDeviceAboutToStart (device);

        double sr = (device != nullptr) ? device->getCurrentSampleRate() : Curve::AudioConstants::defaultSampleRate;
        currentSampleRate.store (sr, std::memory_order_relaxed);
        AudioDiagnostics::deviceStarting();
        lastStartTicks = 0;
        fadeGain.reset (sr, 0.02);

        // After an idle release, stay silent until startFadeIn() (the tap may not be attached yet)
        const float startGain = holdSilentOnStart.load (std::memory_order_acquire) ? 0.0f : 1.0f;
        fadeGain.setCurrentAndTargetValue (startGain);
        targetGain.store (startGain, std::memory_order_relaxed);

        volumeGain.reset (sr, 0.05);
        const auto volume = OutputVolume::setting.load (std::memory_order_relaxed);
        volumeTarget = volume.target;
        volumeGain.setCurrentAndTargetValue (volume.outputGain());
        isFadedOut.store (false, std::memory_order_release);
        monitor.prepare (sr);

        // Curve opens its input only while it's used, which restarts the interface (see AudioInputNeed)
        const bool hasInput = device != nullptr && ! device->getActiveInputChannels().isZero();
        guard.prepare (sr, hasInput != std::exchange (hadInput, hasInput));

        // Room for the largest block the device may give, and the master's output for it
        const int numOuts = device != nullptr ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;
        const int blockSize = device != nullptr ? jmax (device->getCurrentBufferSizeSamples(),
                                                        device->getDefaultBufferSize()) * 2 : 1024;
        masterChain.prepare (sr, numOuts, jmin (blockSize, Curve::Master::maxBlockSize));
    }

    void audioDeviceStopped() override
    {
        player.audioDeviceStopped();
        masterPlayer.audioDeviceStopped();
    }

    void startFadeOut()
    {
        targetGain.store (0.0f, std::memory_order_release);
        isFadedOut.store (false, std::memory_order_release);
    }

    /** Makes the next device start begin silent, until startFadeIn() is called. */
    void holdSilentUntilFadeIn()
    {
        holdSilentOnStart.store (true, std::memory_order_release);
    }

    void startFadeIn()
    {
        holdSilentOnStart.store (false, std::memory_order_release);
        targetGain.store (1.0f, std::memory_order_release);
        isFadedOut.store (false, std::memory_order_release);
    }

    /** Fading out, or faded out, until startFadeIn(). */
    bool isHeldSilent() const
    {
        return targetGain.load (std::memory_order_acquire) <= 0.0f;
    }

    bool isFullyFadedOut() const
    {
        return isFadedOut.load (std::memory_order_acquire);
    }

    /** The latency the master adds to the preset's sound, while it runs. */
    int getMasterLatencySamples() const
    {
        return masterChain.isRunning() ? masterLatency.load (std::memory_order_relaxed) : 0;
    }

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const AudioIODeviceCallbackContext& context) override
    {
        // For everything played on this thread: plug-ins that don't see to it themselves, and the
        // graphs' own delays and fades, as on the threads that help it (see AudioGraphWorkers)
        const ScopedNoDenormals noDenormals;

        AudioStallWatch::begun.fetch_add (1, std::memory_order_relaxed);
        const auto diagnostics = AudioDiagnostics::beginCallback (numSamples, currentSampleRate.load (std::memory_order_relaxed));

        // Blocks missed, e.g. as the last callback took too long, which the loopback's health check
        // needs to know of
        const auto startTicks = Time::getHighResolutionTicks();
        const auto rate = currentSampleRate.load (std::memory_order_relaxed);

        if (const auto last = std::exchange (lastStartTicks, startTicks); last != 0 && rate > 0.0)
            if (const auto missed = LoopbackFifo::missedBlocks (Time::highResolutionTicksToSeconds (startTicks - last), numSamples / rate); missed > 0)
                OutputInterfaceLoopbackNode::missedBlocks.fetch_add ((uint32) missed, std::memory_order_relaxed);

        // Curve's volume from the volume keys, read once for the whole callback. When it moves
        // straight between the output and the loopback nodes, both jump to their new gain
        // together, so the loopback audio's level doesn't change; opposite ramps would make it
        // swell. Taking or releasing the keys ramps, as does any change of level.
        const auto volume = OutputVolume::setting.load (std::memory_order_relaxed);
        OutputVolume::blockLoopbackGain.store (volume.loopbackGain(), std::memory_order_relaxed);

        const bool switchedTarget = volume.target != volumeTarget
                                 && volume.target != OutputVolume::none
                                 && volumeTarget != OutputVolume::none;
        volumeTarget = volume.target;

        if (switchedTarget)
        {
            volumeGain.setCurrentAndTargetValue (volume.outputGain());
            OutputVolume::blockTargetSwitches.fetch_add (1, std::memory_order_relaxed);
        }
        else
        {
            volumeGain.setTargetValue (volume.outputGain());
        }

        // The preset's graph: its Master node, if it has one, fills the bus
        auto& bus = Curve::Master::Bus::get();
        bus.begin();

        player.audioDeviceIOCallbackWithContext (inputChannelData, numInputChannels,
                                                 outputChannelData, numOutputChannels,
                                                 numSamples, context);

        // The preset's fade, on what it plays straight out and what it sends to the master
        float target = targetGain.load (std::memory_order_acquire);
        if (std::abs (fadeGain.getTargetValue() - target) > 0.0001f)
            fadeGain.setTargetValue (target);

        if (fadeGain.isSmoothing())
        {
            auto ramp = fadeGain;   // the same gains for the bus as for the outputs

            for (int s = 0; s < numSamples; ++s)
            {
                const float g = fadeGain.getNextValue();

                for (int ch = 0; ch < numOutputChannels; ++ch)
                    if (auto* out = outputChannelData[ch])
                        out[s] *= g;
            }

            bus.applyGain (numSamples, [&ramp] (int) { return ramp.getNextValue(); });

            if (! fadeGain.isSmoothing() && fadeGain.getCurrentValue() <= 0.0001f)
                isFadedOut.store (true, std::memory_order_release);
        }
        else
        {
            const float g = fadeGain.getCurrentValue();

            if (g <= 0.0001f)
            {
                isFadedOut.store (true, std::memory_order_release);

                for (int ch = 0; ch < numOutputChannels; ++ch)
                    if (outputChannelData[ch] != nullptr)
                        juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

                bus.applyGain (0.0f);
            }
            else if (g != 1.0f)
            {
                for (int ch = 0; ch < numOutputChannels; ++ch)
                    if (outputChannelData[ch] != nullptr)
                        juce::FloatVectorOperations::multiply (outputChannelData[ch], g, numSamples);

                bus.applyGain (g);
            }
        }

        // The master, after the preset, added to what the preset plays straight out
        masterChain.process (outputChannelData, numOutputChannels, numSamples,
                             masterLatency.load (std::memory_order_relaxed),
                             [&] (float* const* masterOuts, int numMasterOuts, int n)
                             {
                                 masterPlayer.audioDeviceIOCallbackWithContext (inputChannelData, numInputChannels,
                                                                                masterOuts, numMasterOuts, n, context);
                             },
                             [this] (int n)
                             {
                                 // MIDI sent to the master while it isn't running isn't kept for later
                                 masterPlayer.getMidiMessageCollector().removeNextBlockOfMessages (masterMidiDrain, n);
                                 masterMidiDrain.clear();
                             });

        // Before the volume keys, so it goes by what's played, not by how loud it's set
        const auto sinceLast = std::exchange (lastGuardTicks, startTicks);
        const auto guardEvent = guard.process (outputChannelData, numOutputChannels, numSamples,
                                               sinceLast != 0 ? Time::highResolutionTicksToSeconds (startTicks - sinceLast) : 0.0);

        if (guardEvent != OutputGuard::Event::none)
            AudioDiagnostics::recordOutputGuard ((int) guardEvent, guard.getLevelDb(), guard.getReferenceDb());

        if (guardEvent == OutputGuard::Event::muted)
            OutputGuard::lastMutedMs.store (jmax ((uint32) 1, Time::getMillisecondCounter()), std::memory_order_relaxed);

        IdleAudioActivity::noteBlock (outputChannelData, numOutputChannels, numSamples);

        // Curve's output volume, on everything
        if (volumeGain.isSmoothing())
        {
            for (int s = 0; s < numSamples; ++s)
            {
                const float g = volumeGain.getNextValue();

                for (int ch = 0; ch < numOutputChannels; ++ch)
                    if (auto* out = outputChannelData[ch])
                        out[s] *= g;
            }
        }
        else if (const float g = volumeGain.getCurrentValue(); g <= 0.0001f)
        {
            for (int ch = 0; ch < numOutputChannels; ++ch)
                if (outputChannelData[ch] != nullptr)
                    juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
        }
        else if (g != 1.0f) // untouched at full volume, so the output stays bit-perfect
        {
            for (int ch = 0; ch < numOutputChannels; ++ch)
                if (outputChannelData[ch] != nullptr)
                    juce::FloatVectorOperations::multiply (outputChannelData[ch], g, numSamples);
        }

        // Mute, Dim and Mono, last, so they apply whatever the preset plays
        monitor.process (outputChannelData, numOutputChannels, numSamples);

        // What's heard, for the menu bar panel's meter while it's open
        OutputMeter::measure (outputChannelData, numOutputChannels, numSamples);

        AudioDiagnostics::endCallback (diagnostics, presetGraph.load (std::memory_order_acquire),
                                       masterGraph.load (std::memory_order_acquire));
        AudioStallWatch::ended.fetch_add (1, std::memory_order_relaxed);
    }

private:
    // The input's closed as nothing's connected to it (see AudioInputNeed)
    void keepInputChannels (AudioIODevice* device)
    {
        auto* graph = presetGraph.load (std::memory_order_acquire);
        const auto channels = AudioInputNeed::channelsWhileClosed.load();

        if (graph != nullptr && device != nullptr && channels > 0 && device->getActiveInputChannels().isZero())
            keepAudioInputChannels (*graph, channels);
    }

    // How late the master makes the preset's sound, which its own tracks may be later than
    static int latencyFromPreset (AudioProcessor* master)
    {
        auto* g = dynamic_cast<AudioProcessorGraph*> (master);
        return g != nullptr ? g->getLivePathLatencySamples() : 0;
    }

    // The master graph's latency changes on the message thread, as it's rebuilt
    void audioProcessorChanged (AudioProcessor* proc, const ChangeDetails& details) override
    {
        if (details.latencyChanged && proc == masterPlayer.getCurrentProcessor())
            masterLatency.store (latencyFromPreset (proc), std::memory_order_relaxed);
    }

    void audioProcessorParameterChanged (AudioProcessor*, int, float) override {}

    AudioProcessorPlayer player, masterPlayer;
    std::atomic<AudioProcessorGraph*> presetGraph { nullptr }, masterGraph { nullptr };  // the players', for AudioDiagnostics
    std::atomic<int> masterLatency { 0 };
    Curve::Master::Chain masterChain;
    MidiBuffer masterMidiDrain; // audio thread only
    juce::LinearSmoothedValue<float> fadeGain { 1.0f };
    juce::LinearSmoothedValue<float> volumeGain { 1.0f };
    OutputMonitor::Processor monitor; // audio thread only
    OutputGuard::Processor guard; // audio thread only, and as the device starts
    bool hadInput = false; // as the device last started
    int64 lastGuardTicks = 0; // audio thread only: kept as the device restarts, unlike lastStartTicks
    int64 lastStartTicks = 0; // audio thread only, and as the device starts
    std::uint32_t volumeTarget = OutputVolume::none; // audio thread only
    std::atomic<float> targetGain { 1.0f };
    std::atomic<bool> isFadedOut { false };
    std::atomic<bool> holdSilentOnStart { false };
    std::atomic<double> currentSampleRate { Curve::AudioConstants::defaultSampleRate };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FadingAudioProcessorPlayer)
};

//==============================================================================
/**
    A panel that embeds a GraphEditorPanel with a midi keyboard at the bottom.

    It also manages the graph itself, and plays it.
*/
class GraphDocumentComponent final : public Component,
                                     private ChangeListener,
                                     private AsyncUpdater
{
public:
    GraphDocumentComponent (AudioPluginFormatManager& formatManager,
                            AudioDeviceManager& deviceManager,
                            KnownPluginList& pluginList);

    ~GraphDocumentComponent() override;

    //==============================================================================
    void createNewPlugin (const PluginDescriptionAndPreference&, Point<int> position);
    bool closeAnyOpenPluginWindows();

private:
    // Multi-Core Processing's workers, made the first time it's on. Declared before the graphs,
    // which render with them, so they're destroyed after them
    std::unique_ptr<AudioGraphWorkers> graphWorkers;

public:
    //==============================================================================
    std::unique_ptr<PluginGraph> graph;

    void resized() override;
    void releaseGraph();

    //==============================================================================
    std::unique_ptr<GraphEditorPanel> graphPanel;
    std::unique_ptr<MidiControlEngine> midiEngine;

    //==============================================================================
    // The master: a graph after the preset's, with presets of its own (see MasterChain.h). It runs
    // while the loaded preset has a Master node, and the editor shows it in place of the preset's

    std::unique_ptr<PluginGraph> masterGraph;
    std::unique_ptr<GraphEditorPanel> masterPanel;

    bool isShowingMaster() const  { return masterPanel != nullptr && masterPanel->isVisible(); }
    void showMaster (bool shouldShow);
    std::function<void()> onShownGraphChanged;

    /** The graph the editor shows, the preset's or the master's, and its panel. */
    PluginGraph* getEditedGraph() const      { return isShowingMaster() ? masterGraph.get() : graph.get(); }
    GraphEditorPanel* getEditedPanel() const { return isShowingMaster() ? masterPanel.get() : graphPanel.get(); }

    /** Whether the master runs: while the preset has a Master node. Held through a preset switch,
        so a master the next preset also sends to isn't interrupted. */
    void updateMasterWanted (bool atPresetSwitch = false);
    bool isMasterWanted()  { return graphPlayer.getMasterChain().isWanted(); }

    /** Whether the master's plug-ins are loaded. They're unloaded when a preset without a Master
        node is switched to, so a heavy master doesn't hold memory while nothing uses it. */
    bool isMasterLoaded() const  { return hasLoadedMaster; }

    /** The master's saved window layout, if it hasn't been opened since the master was loaded, and the
        master runs: opened with the preset's windows (see MainHostWindow::openPresetPluginWindows()). */
    void openMasterWindowsIfDue();

    /** The same whether or not it's due or the master runs, for a master preset that's chosen. */
    void openMasterWindows();

    /** After the master's replaced with its windows closed: they open once it runs, or now if it does. */
    void setMasterWindowsDue()  { masterWindowsDue = true; openMasterWindowsIfDue(); }

    /** The first time it's called: loads 'chosen', or if that can't be, the master preset chosen last.
        True if it did so now. */
    bool ensureMasterLoaded (const File& chosen = {});

    /** Unsaved changes to the master kept when Curve quit (see SessionRecovery), loaded in place of
        its preset the first time, as ensureMasterLoaded() would load it. False if it's loaded already. */
    bool restoreMasterUnsavedChanges (const XmlElement& kept, const File& preset);

    // Around replacing the master's graph: it fades out, and so does the preset
    void startMasterTransition();
    /** andFadeIn: not if something else has faded it out, and fades it in again itself. */
    void endMasterTransition (bool andFadeIn = true);
    bool isMasterTransitionFadedOut() const;

    /** The latency of the preset's plug-ins, and the master's while it runs. */
    Curve::LatencyText::Latency getTotalLatency() const;

    /** How long after the graph plays something it's heard: the plug-ins' latency and the device's. */
    double getPlaybackDelaySeconds() const;

    /** Of what comes out of a node, or reaches an Audio Output or Master node, in the preset or the
        master. */
    Curve::LatencyText::Latency getLatencyAt (const PluginGraph&, const AudioProcessorGraph::Node&) const;

    /** The bus's width, a setting the same for every preset: sets both ends to it. */
    void setMasterBusChannels (int);

    /** A node changing its own buses (Curve::NodeBuses), in whichever graph has it: faded out around
        it, as that graph is prepared again. False if neither has it. */
    bool changeNodeBuses (AudioProcessor&, const std::function<void()>& change);

    //==============================================================================
    void propagateDeviceSettingsToNodes();

    /** Multi-Core Processing, from its setting: on or off for the preset's graph and the master's
        (see MultiCoreProcessing.h). Call when the setting changes. */
    void applyMultiCoreProcessing();

    /** The workers rendering the graphs with the device's thread, or null while Multi-Core
        Processing has been off since Curve opened. */
    const AudioGraphWorkers* getGraphWorkers() const  { return graphWorkers.get(); }

    void startPresetTransition() { isInPresetTransition = true; graphPlayer.startFadeOut(); }
    void endPresetTransition()
    {
        isInPresetTransition = false;
        forgetOverload();   // another preset's nodes can have the same IDs
        updateMasterWanted (true);
        graphPlayer.startFadeIn();
    }

    void holdOutputUntilFadeIn() { graphPlayer.holdSilentUntilFadeIn(); }
    /** Fades the output out, waiting for it, and holds it silent when the interface next starts. */
    void fadeOutForRestart()
    {
        graphPlayer.startFadeOut();

        waitForFadeOut ([this] { return graphPlayer.isFullyFadedOut(); });
        graphPlayer.holdSilentUntilFadeIn();
    }

    /** Call about once a second, also with the editor closed, as the menu bar panel shows the
        warning too when plug-ins make the audio drop out. */
    void updateOverloadWatch();

    void fadeInOutput()          { graphPlayer.startFadeIn(); }
    bool isTransitionFadedOut() const { return graphPlayer.isFullyFadedOut(); }
    void showUpdateBanner (const String& version, const String& downloadUrl);

    /** Shows a message in the status bar in place of tooltips; an empty string clears it. */
    /** clearAfterMs 0: the message stays until replaced. */
    void showStatusMessage (const String&, int clearAfterMs = 0);

private:
    //==============================================================================
    AudioDeviceManager& deviceManager;

    FadingAudioProcessorPlayer graphPlayer;
    MidiKeyboardState keyState;
    bool isInPresetTransition = false;

    /** Waits for a fade out that's been started, for as long as it can take while the device runs. */
    void waitForFadeOut (const std::function<bool()>& isFadedOut) const;
    bool hasLoadedMaster = false;
    bool masterWindowsDue = false;
    MidiOutput* midiOutput = nullptr;

    // Unloads the master if nothing uses it: the preset has no Master node and it isn't shown.
    // Unsaved changes to it are lost, as a preset's are when another is loaded
    void unloadMasterIfUnused();
    void updateMasterMappings();

    class UpdateBannerComponent;
    std::unique_ptr<UpdateBannerComponent> updateBanner;

    struct TooltipBar;
    std::unique_ptr<TooltipBar> statusBar;

    //==============================================================================
    void changeListenerCallback (ChangeBroadcaster*) override;
    void handleAsyncUpdate() override;

    // The node whose window's crop is being edited, as the status bar shows it
    AudioProcessorGraph::NodeID croppingNode;
    PluginGraph* croppingGraph = nullptr;   // whose window it is
    void updateCropStatus();

    // What the workers (declared above) were last given, and the busy loads, saved each minute
    AudioWorkgroup lastWorkgroup;
    double workersSampleRate = 0.0;
    int workersBlockSize = 0;
    TimedCallback saveBusyLoads { [this] { saveMultiCoreLoads(); } };
    void passDeviceToWorkers();

    // For AudioDiagnostics' log
    String describeSetupForDiagnostics() const;
    String describeLoadForDiagnostics() const;
    void saveMultiCoreLoads();

    // For the warning when plug-ins make the audio drop out
    OverloadWatch overloadWatch;
    int lastDropoutCount = -1;
    uint64 offeredToLower = 0;   // the node whose Oversampling the last warning offered to lower
    void forgetOverload()        { overloadWatch.reset(); offeredToLower = 0; }
    AudioProblems::Problem findOverload();
    void lowerHeaviestOversampling();
    AudioProcessorGraph::Node* getHeaviestNode (uint64 heaviest) const;

    juce::String lastDeviceName;
    double lastSampleRate = 0.0;
    int lastBufferSize = 0;
    juce::BigInteger lastInputChannels;
    juce::BigInteger lastOutputChannels;

    void init();
    void updateMidiOutput();

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphDocumentComponent)
};
