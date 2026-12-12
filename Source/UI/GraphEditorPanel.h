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
#include "../Midi/MidiControlEngine.h"
#include "../AudioDiagnostics.h"
#include "../AudioConstants.h"
#include "IdleReleaseController.h"
#include "OutputVolume.h"

namespace CurveControls { class OutputStrip; class TransportStrip; }
#include "OutputMeter.h"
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

    /** Arranges the nodes by signal flow; the previous layout can be restored. */
    void tidyLayout();
    void undoTidyLayout();

    /** Resizes the window to the size the loaded preset's graph was laid out at, if it has one. */
    void applyPresetEditorSize();

    //==============================================================================
    void showPopupMenu (Point<int> position);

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

    class BurgerButton;
    std::unique_ptr<BurgerButton> burgerButton;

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

    //==============================================================================
    Point<int> originalTouchPos;

    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraphEditorPanel)
};


//==============================================================================
class FadingAudioProcessorPlayer final : public AudioIODeviceCallback
{
public:
    FadingAudioProcessorPlayer() : player (true) {}

    void setProcessor (AudioProcessor* proc)
    {
        player.setProcessor (proc);
    }

    AudioProcessor* getCurrentProcessor() const
    {
        return player.getCurrentProcessor();
    }

    MidiMessageCollector& getMidiMessageCollector()
    {
        return player.getMidiMessageCollector();
    }

    void setMidiOutput (MidiOutput* midiOutputToUse)
    {
        player.setMidiOutput (midiOutputToUse);
    }

    void audioDeviceAboutToStart (AudioIODevice* device) override
    {
        player.audioDeviceAboutToStart (device);
        double sr = (device != nullptr) ? device->getCurrentSampleRate() : Curve::AudioConstants::defaultSampleRate;
        currentSampleRate.store (sr, std::memory_order_relaxed);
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
    }

    void audioDeviceStopped() override
    {
        player.audioDeviceStopped();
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

    bool isFullyFadedOut() const
    {
        return isFadedOut.load (std::memory_order_acquire);
    }

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const AudioIODeviceCallbackContext& context) override
    {
        auto startTicks = juce::Time::getHighResolutionTicks();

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

        player.audioDeviceIOCallbackWithContext (inputChannelData, numInputChannels,
                                                 outputChannelData, numOutputChannels,
                                                 numSamples, context);

        IdleAudioActivity::noteBlock (outputChannelData, numOutputChannels, numSamples);

        auto endTicks = juce::Time::getHighResolutionTicks();
        double elapsedSec = juce::Time::highResolutionTicksToSeconds (endTicks - startTicks);
        uint32_t elapsedUs = static_cast<uint32_t> (elapsedSec * 1000000.0);

        double sr = currentSampleRate.load (std::memory_order_relaxed);
        if (sr <= 0.0) sr = Curve::AudioConstants::defaultSampleRate;
        uint32_t deadlineUs = static_cast<uint32_t> ((numSamples / sr) * 1000000.0);

        AudioDiagnostics::getInstance().recordCallbackTiming (elapsedUs, deadlineUs);

        float target = targetGain.load (std::memory_order_acquire);
        if (std::abs (fadeGain.getTargetValue() - target) > 0.0001f)
            fadeGain.setTargetValue (target);

        // Curve's output volume (set above) is applied on top of the preset fade
        if (fadeGain.isSmoothing() || volumeGain.isSmoothing())
        {
            if (numOutputChannels == 2 && outputChannelData[0] != nullptr && outputChannelData[1] != nullptr)
            {
                auto* out0 = outputChannelData[0];
                auto* out1 = outputChannelData[1];
                for (int s = 0; s < numSamples; ++s)
                {
                    float g = fadeGain.getNextValue() * volumeGain.getNextValue();
                    out0[s] *= g;
                    out1[s] *= g;
                }
            }
            else
            {
                for (int s = 0; s < numSamples; ++s)
                {
                    float g = fadeGain.getNextValue() * volumeGain.getNextValue();
                    for (int ch = 0; ch < numOutputChannels; ++ch)
                    {
                        if (auto* out = outputChannelData[ch])
                            out[s] *= g;
                    }
                }
            }

            if (! fadeGain.isSmoothing() && fadeGain.getCurrentValue() <= 0.0001f)
                isFadedOut.store (true, std::memory_order_release);
        }
        else
        {
            if (fadeGain.getCurrentValue() <= 0.0001f)
                isFadedOut.store (true, std::memory_order_release);

            const float g = fadeGain.getCurrentValue() * volumeGain.getCurrentValue();

            if (g <= 0.0001f)
            {
                for (int ch = 0; ch < numOutputChannels; ++ch)
                {
                    if (outputChannelData[ch] != nullptr)
                        juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
                }
            }
            else if (g != 1.0f) // untouched at full volume, so the output stays bit-perfect
            {
                for (int ch = 0; ch < numOutputChannels; ++ch)
                {
                    if (outputChannelData[ch] != nullptr)
                        juce::FloatVectorOperations::multiply (outputChannelData[ch], g, numSamples);
                }
            }
        }

        // Mute, Dim and Mono, last, so they apply whatever the preset plays
        monitor.process (outputChannelData, numOutputChannels, numSamples);

        // What's heard, for the menu bar panel's meter while it's open
        OutputMeter::measure (outputChannelData, numOutputChannels, numSamples);
    }

private:
    AudioProcessorPlayer player;
    juce::LinearSmoothedValue<float> fadeGain { 1.0f };
    juce::LinearSmoothedValue<float> volumeGain { 1.0f };
    OutputMonitor::Processor monitor; // audio thread only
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

    //==============================================================================
    std::unique_ptr<PluginGraph> graph;

    void resized() override;
    void releaseGraph();

    //==============================================================================
    std::unique_ptr<GraphEditorPanel> graphPanel;
    std::unique_ptr<MidiControlEngine> midiEngine;

    //==============================================================================
    void propagateDeviceSettingsToNodes();

    void startPresetTransition() { graphPlayer.startFadeOut(); }
    void endPresetTransition()   { graphPlayer.startFadeIn(); }
    void holdOutputUntilFadeIn() { graphPlayer.holdSilentUntilFadeIn(); }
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
    MidiOutput* midiOutput = nullptr;

    class UpdateBannerComponent;
    std::unique_ptr<UpdateBannerComponent> updateBanner;

    struct TooltipBar;
    std::unique_ptr<TooltipBar> statusBar;

    //==============================================================================
    void changeListenerCallback (ChangeBroadcaster*) override;
    void handleAsyncUpdate() override;

    // The node whose window's crop is being edited, as the status bar shows it
    AudioProcessorGraph::NodeID croppingNode;
    void updateCropStatus();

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
