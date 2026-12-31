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

#include <JuceHeader.h>
#include "GraphEditorPanel.h"
#include "TransportControls.h"
#include "IdleReleaseController.h"
#include "VolumeKeyManager.h"
#include "WindowLayoutPrompts.h"
#include "CurveColours.h"
#include "FilteredAudioDeviceSelectorComponent.h"
#include "GitHubUpdater.h"
#include "GraphLayout.h"
#include "LoopbackAppsComponent.h"
#include "MultiCoreProcessing.h"
#include "../Plugins/DrawnState.h"
#include "../Plugins/InternalPlugins.h"
#include "../Plugins/LooperNode.h"
#include "../Plugins/MeterNode.h"
#include "../Plugins/NamCapture.h"
#include "../Plugins/NodeBuses.h"
#include "MainHostWindow.h"
#include "../Plugins/OutputInterfaceLoopbackNode.h"
#include "../Calibration/AUNBandEQConverter.h"
#include "../Calibration/AutoEQDataManager.h"


//==============================================================================
// Nodes and pins all sit on this grid, so that aligned nodes get straight wires
static constexpr int graphGridSize = 20;

// Pins start this far from a node's left edge, so a straight wire means aligned
// nodes. The minimum width centres a stereo pair of pins.
static constexpr int graphPinInset = 60;
static constexpr int graphMinNodeWidth = graphPinInset * 2 + graphGridSize;

static int snapToGraphGrid (double value)
{
    return roundToInt (value / graphGridSize) * graphGridSize;
}

//==============================================================================
struct GraphEditorPanel::PinComponent final : public Component,
                                              public SettableTooltipClient
{
    PinComponent (GraphEditorPanel& p, AudioProcessorGraph::NodeAndChannel pinToUse, bool isIn)
        : panel (p), graph (p.graph), pin (pinToUse), isInput (isIn)
    {
        if (auto node = graph.graph.getNodeForId (pin.nodeID))
        {
            String tip;

            if (pin.isMIDI())
            {
                tip = isInput ? "MIDI Input"
                              : "MIDI Output";
            }
            else
            {
                auto& processor = *node->getProcessor();
                auto channel = processor.getOffsetInBusBufferForAbsoluteChannelIndex (isInput, pin.channelIndex, busIdx);

                if (auto* bus = processor.getBus (isInput, busIdx))
                    tip = Curve::NodeBuses::busName (processor, isInput, busIdx) + ": " + AudioChannelSet::getAbbreviatedChannelTypeName (bus->getCurrentLayout().getTypeOfChannel (channel));
                else
                    tip = (isInput ? "Main Input: "
                                   : "Main Output: ") + String (pin.channelIndex + 1);

            }

            setTooltip (tip);
        }

        setSize (16, 16);
    }

    void paint (Graphics& g) override
    {
        const auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (9.0f, 9.0f);
        const auto colour = pin.isMIDI() ? Curve::Colours::midiWire : Curve::Colours::audioWire;

        g.setColour (findColour (TextEditor::backgroundColourId));
        g.fillEllipse (dot.expanded (1.5f));

        // A muted node's outputs pass on nothing
        if (! isInput && graph.isNodeMuted (pin.nodeID))
        {
            const auto x = dot.reduced (1.0f);
            Path cross;
            cross.startNewSubPath (x.getTopLeft());
            cross.lineTo (x.getBottomRight());
            cross.startNewSubPath (x.getTopRight());
            cross.lineTo (x.getBottomLeft());

            g.setColour (Colour (0xffff5a52));
            g.strokePath (cross, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
            return;
        }

        g.setColour (colour.withRotatedHue ((float) busIdx / 5.0f));
        g.fillEllipse (dot);
    }

    void mouseDown (const MouseEvent& e) override
    {
        AudioProcessorGraph::NodeAndChannel dummy { {}, 0 };

        panel.beginConnectorDrag (isInput ? dummy : pin,
                                  isInput ? pin : dummy,
                                  e);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        panel.dragConnector (e);
    }

    void mouseUp (const MouseEvent& e) override
    {
        panel.endDraggingConnector (e);
    }

    GraphEditorPanel& panel;
    PluginGraph& graph;
    AudioProcessorGraph::NodeAndChannel pin;
    const bool isInput;
    int busIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PinComponent)
};

//==============================================================================
static String getTooltipForProcessor (const AudioProcessor& processor)
{
    // For hosted 3rd-party plugins (AU, VST3, ARA)
    if (auto* instance = dynamic_cast<const AudioPluginInstance*> (&processor))
    {
        auto desc = instance->getPluginDescription();

        if (desc.pluginFormatName != "Internal")
        {
            String tip = desc.name;
            if (desc.descriptiveName.isNotEmpty() && desc.descriptiveName != desc.name)
                tip << " (" << desc.descriptiveName << ")";
            if (desc.manufacturerName.isNotEmpty())
                tip << " - " << desc.manufacturerName;
            if (desc.pluginFormatName.isNotEmpty())
                tip << " [" << desc.pluginFormatName << "]";
            return tip;
        }
    }

    // Curve Internal Nodes & Audio/MIDI I/O
    const auto name = processor.getName();

    if (name == "Audio Output")
        return "Audio Output: Output interface selected in Audio Settings";

    if (name == "Audio Input")
        return "Audio Input: Input interface selected in Audio Settings";

    if (name == "MIDI Output")
        return "MIDI Output: MIDI output selected in Audio Settings";

    if (name == "MIDI Input")
        return "MIDI Input: MIDI inputs enabled in Audio Settings";

    if (name == "Interface Loopback (In)")
        return "Interface Loopback (In): Audio from macOS and other apps. Connect it on to Audio Output to hear them";

    if (name == "Headphone Speaker Emulation")
        return "Headphone Speaker Emulation: Studio monitors in a room, on headphones";

    if (name == "Headphone Crossfeed")
        return "Headphone Crossfeed: More natural stereo on headphones";

    if (name == "Gain")
        return "Gain: Volume trim (-96 dB to +24 dB) and mute";

    if (name == "Volume")
        return "Volume: Volume pedal, or a swell that fades each note in";

    if (name == "Invert Phase")
        return "Invert Phase: Inverts the polarity of each channel";

    if (name == "A/B Switch")
        return "A/B Switch: Switches between inputs, or between outputs";

    if (name == "A/B Switch (Inputs)")
        return "A/B Switch (Inputs): Plays one of up to four inputs";

    if (name == "A/B Switch (Outputs)")
        return "A/B Switch (Outputs): Sends its input to one of up to four outputs";

    if (name == "Clipper")
        return "Clipper: Hard clips at a ceiling, with no latency";

    if (name == "Meter")
        return "Meter: Shows RMS and true peak levels, VU, LUFS loudness or the frequency spectrum";

    if (name == "Pan")
        return "Pan: Positions a mono input in stereo, or balances a stereo input";

    if (name == "Stereo Utility")
        return "Stereo Utility: Swaps or mixes left and right, and sets stereo width";

    if (name == "Widener")
        return "Widener: Doubles a part, makes mono stereo, or widens stereo";

    if (name == "Mid/Side Encoder")
        return "Mid/Side Encoder: Encodes L/R into Mid (pin 1) and Side (pin 2), to process them separately (pair it with a decoder)";

    if (name == "Mid/Side Decoder")
        return "Mid/Side Decoder: Decodes Mid (pin 1) and Side (pin 2) back to L/R";

    if (name == "Sample Delay")
        return "Sample Delay: Delays each channel, by up to 2 seconds";

    if (name == "BBD Modulation")
        return "BBD Modulation: Flanger, stereo chorus, analog delay, vibrato and bass chorus";

    if (name == "Phaser")
        return "Phaser: JFET, optical and OTA phasers";

    if (name == "Reverb")
        return "Reverb: Rooms, halls, plate, spring and ambient, with shimmer and Freeze";

    if (name == "Digital Delay")
        return "Digital Delay: Vintage or clean delay, with ping-pong, multi-tap and Hold";

    if (name == "Granular")
        return "Granular: Loops, patterns, washes, and drones made from what you just played, with Hold";

    if (name == "Exciter")
        return "Exciter: Adds harmonics, for brightness and presence";
    if (name == "Graphic EQ")
        return "Graphic EQ: Seven-band EQ for guitar or bass";

    if (name == "IR Loader")
        return "IR Loader: Plays impulse responses, such as cabinets and rooms";
    if (name == "Matrix Convolver")
        return "Matrix Convolver: Plays a set of impulse responses, to correct several speakers";
    if (name == "IR Capture")
        return "IR Capture: Makes an impulse response of the plug-ins connected from its output to its input";
    if (name == "NAM Capture")
        return "NAM Capture: Makes a NAM model of the plug-ins connected from its output to its input";
    if (name == "Guitar Amp")
        return "Guitar Amp: Five tube amps, three British and two American; put a cabinet after it";
    if (name == "Bass Amp")
        return "Bass Amp: A tube and a solid-state bass amp; put a cabinet after it";
    if (name == "NAM Loader")
        return "NAM Loader: Plays Neural Amp Modeler captures of amps and pedals";

    if (name == "Resonator")
        return "Resonator: Rings a chord as you play into it";

    if (name == "Noise Gate")
        return "Noise Gate: Cuts the noise between notes";

    if (name == "Compressor")
        return "Compressor: OTA, VCA, FET, optical and tube compressors, and a limiter";

    if (name == "Tuner")
        return "Tuner: Needle and strobe tuner, with an intonation check";

    if (name == "Chords")
        return "Chords: Names the chords in what's playing, a little ahead, to play along to";

    if (name == "Harmony Ideas")
        return "Harmony Ideas: Finds the chords of a loop and suggests where to take them";

    if (name == "Saturation")
        return "Saturation: Tape, transformer and tube";

    if (name == "Drive")
        return "Drive: Overdrive, distortion, fuzz and boost";

    if (name == "Envelope Filter")
        return "Envelope Filter: Auto-wahs, and a wah for an expression pedal";

    if (name == "Pitch")
        return "Pitch: Transposes, bends, harmonizes or adds octaves below";

    if (name == "Tape Echo")
        return "Tape Echo: Echo with three playback heads, or one head that slides";

    if (name == "Rotary")
        return "Rotary: A rotating speaker, with slow, fast and brake";

    if (name == "De-Esser")
        return "De-Esser: Softens the sharp \"s\" sounds of a voice";

    if (name == "Tremolo")
        return "Tremolo: VCA, optical and harmonic tremolos";

    if (name == "Audio Recorder")
        return "Audio Recorder: Records its input to WAV, AIFF or FLAC";

    if (name == "Looper")
        return "Looper: Records, plays and overdubs loops";

    if (name == "Player")
        return "Player: Plays audio files from a playlist";

    if (name == "Loop Player")
        return "Loop Player: Finds and plays loops by tempo, key and kind";

    if (name == "Metronome")
        return "Metronome: A tempo-synced click (connect it to Audio Output to hear it)";

    if (name == "Music Remote")
        return "Music Remote: Controls Music or Spotify";

    if (name == "Transport")
        return "Transport: Tempo, transport and output controls";

    if (name == "Score Viewer")
        return "Score Viewer: Shows a PDF or image, such as a score or lyrics";

    return name;
}

//==============================================================================
// Power glyph that toggles a node's bypass. Stateless: it queries the node so it
// always reflects bypass changes made elsewhere.
class NodeBypassButton final : public Button
{
public:
    NodeBypassButton (std::function<bool()> isBypassedFn, std::function<bool()> isMutedFn, std::function<bool()> isMidiLearningFn)
        : Button ("Bypass"), isBypassed (std::move (isBypassedFn)), isMuted (std::move (isMutedFn)),
          isMidiLearning (std::move (isMidiLearningFn))
    {
        setClickingTogglesState (false);
        setWantsKeyboardFocus (false);
    }

    void resized() override
    {
        const auto glyph = getLocalBounds().toFloat().withSizeKeepingCentre (glyphSize, glyphSize).reduced (1.5f);
        const auto r = glyph.getWidth() * 0.5f;
        const auto c = glyph.getCentre();

        glyphPath.clear();
        glyphPath.addCentredArc (c.x, c.y, r, r, 0.0f,
                                 MathConstants<float>::pi * 0.2f,
                                 MathConstants<float>::twoPi - MathConstants<float>::pi * 0.2f, true);
        glyphPath.startNewSubPath (c.x, glyph.getY() - 0.5f);
        glyphPath.lineTo (c.x, c.y);
    }

    void paintButton (Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        const auto textColour = findColour (TextEditor::textColourId);
        // Muted, nothing passes either, so it's dimmed as when bypassed
        const bool bypassed = (isBypassed != nullptr && isBypassed()) || (isMuted != nullptr && isMuted());

        if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
        {
            g.setColour (textColour.withAlpha (shouldDrawButtonAsDown ? 0.22f : 0.12f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f);
        }

        g.setColour (bypassed ? textColour.withAlpha (0.4f) : Curve::Colours::accent);
        g.strokePath (glyphPath, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    String getTooltip() override
    {
        if (isMidiLearning != nullptr && isMidiLearning())
            return "Click to map a MIDI control to this node's bypass";

        if (isMuted != nullptr && isMuted())
            return "Muted (click to unmute)";

        return (isBypassed != nullptr && isBypassed()) ? "Bypassed (click to turn on)"
                                                       : "On (click to bypass)";
    }

private:
    static constexpr float glyphSize = 14.0f;
    std::function<bool()> isBypassed, isMuted;
    std::function<bool()> isMidiLearning;
    Path glyphPath;
};

//==============================================================================
// A window glyph that opens the node's plug-in window, shown while the pointer is over the node,
// so the window can be found without knowing to double-click
class NodeWindowButton final : public Button
{
public:
    NodeWindowButton() : Button ("Plug-in Window")
    {
        setWantsKeyboardFocus (false);
    }

    // Whether the window's showing, which a click closes, as the menu bar panel's button does
    std::function<bool()> isOpen;

    String getTooltip() override
    {
        return isOpen != nullptr && isOpen() ? "Close the plug-in's window" : "Open the plug-in's window";
    }

    void paintButton (Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        const bool open = isOpen != nullptr && isOpen();
        const auto textColour = open ? Curve::Colours::accent : findColour (TextEditor::textColourId);

        if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
        {
            g.setColour (textColour.withAlpha (shouldDrawButtonAsDown ? 0.22f : 0.12f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f);
        }

        const auto window = getLocalBounds().toFloat().withSizeKeepingCentre (13.0f, 11.0f);
        g.setColour (textColour.withAlpha (shouldDrawButtonAsHighlighted || open ? 0.95f : 0.65f));
        g.drawRoundedRectangle (window, 2.0f, 1.2f);
        g.fillRoundedRectangle (window.withHeight (3.0f), 1.5f);
    }
};

//==============================================================================
struct GraphEditorPanel::PluginComponent final : public Component,
                                                 public SettableTooltipClient,
                                                 public Timer,
                                                 private AudioProcessorParameter::Listener,
                                                 private AsyncUpdater
{
    PluginComponent (GraphEditorPanel& p, AudioProcessorGraph::NodeID id)  : panel (p), graph (p.graph), pluginID (id)
    {
        if (auto f = graph.graph.getNodeForId (pluginID))
        {
            if (auto* processor = f->getProcessor())
            {
                if (auto* bypassParam = processor->getBypassParameter())
                {
                    observedBypassParam = bypassParam;
                    observedBypassParam->addListener (this);
                }

                setTooltip (getTooltipForProcessor (*processor));

                kindColour = getKindColour (*processor);

                if (PluginGraph::canBeBypassed (*processor))
                {
                    bypassButton = std::make_unique<NodeBypassButton> ([this] { return isNodeBypassed(); },
                                                                       [this] { return graph.isNodeMuted (pluginID); },
                                                                       [this] { return isMidiLearning(); });
                    bypassButton->onClick = [this] { bypassButtonClicked(); };
                    addAndMakeVisible (bypassButton.get());

                    // In the slot opposite, which only nodes with a bypass button keep free
                    if (processor->hasEditor() && ! PluginGraph::isConfiguredByAudioSettings (*processor))
                    {
                        windowButton = std::make_unique<NodeWindowButton>();
                        windowButton->isOpen = [this] { return isWindowOpen(); };
                        windowButton->onClick = [this] { toggleWindow(); };
                        addChildComponent (windowButton.get());
                    }
                }

                // A tool is a chip in the strip at the top, with its window button always there
                if (PluginGraph::isTool (*processor))
                {
                    isTool = true;
                    windowButton = std::make_unique<NodeWindowButton>();
                    windowButton->isOpen = [this] { return isWindowOpen(); };
                    windowButton->onClick = [this] { toggleWindow(); };
                    addAndMakeVisible (windowButton.get());
                }
            }
        }

        setSize (150, 60);
    }

    PluginComponent (const PluginComponent&) = delete;
    PluginComponent& operator= (const PluginComponent&) = delete;

    ~PluginComponent() override
    {
        // Don't dereference observedBypassParam blindly: the node is removed from
        // the graph before we're notified (async), so it may already be deleted. Or
        // still open, out of the graph, while a preset that uses it too loads
        if (observedBypassParam != nullptr && graph.isBypassParameterOpen (observedBypassParam))
            observedBypassParam->removeListener (this);
    }

    void mouseDown (const MouseEvent& e) override
    {
        originalPos = localPointToGlobal (Point<int>());

        // Shift takes the rest of the chain along, to make room in it
        nodesMovedAlong.clear();

        if (e.mods.isShiftDown() && ! isTool && ! e.mods.isPopupMenu())
            nodesMovedAlong = findNodesMovedAlong();

        toFront (true);

        if (e.source.isTouch())
        {
            originalTouchPos = e.position.toInt();
            startTimer (750);
        }
        else if (e.mods.isPopupMenu())
        {
            showPopupMenu (e.position.toInt());
        }
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (e.source.isTouch() && e.getDistanceFromDragStart() > 5)
            stopTimer();

        // In the tools' strip, in their order, rather than placed in the graph
        if (isTool)
            return;

        if (! e.mods.isPopupMenu())
        {
            panel.setDraggingNode (true);

            auto pos = originalPos + e.getOffsetFromDragStart();

            if (getParentComponent() != nullptr)
                pos = getParentComponent()->getLocalPoint (nullptr, pos);

            pos += getLocalBounds().getCentre();

            Point<double> target { pos.x / (double) getParentWidth(), pos.y / (double) getParentHeight() };

            // Wholly inside the graph, below the top bar: positions are fractions of its size, so a
            // node left over an edge would stay over it however large the window's made. Taken along
            // with others, they stop together, so the chain keeps its spacing
            if (nodesMovedAlong.empty())
            {
                target = { getCentreRangeX (*this).clipValue (target.x), getCentreRangeY (*this).clipValue (target.y) };
            }
            else
            {
                auto offset = target - dragStartPosition;
                Range<double> allowedX (-1.0e9, 1.0e9), allowedY (-1.0e9, 1.0e9);

                const auto allow = [&] (const Component& comp, Point<double> start)
                {
                    allowedX = allowedX.getIntersectionWith (getCentreRangeX (comp) - start.x);
                    allowedY = allowedY.getIntersectionWith (getCentreRangeY (comp) - start.y);
                };

                allow (*this, dragStartPosition);

                for (const auto& moved : nodesMovedAlong)
                    if (auto* comp = panel.getComponentForPlugin (moved.nodeID))
                        allow (*comp, moved.position);

                // Empty if the chain's larger than the graph: it can't go further either way
                offset = { allowedX.isEmpty() ? 0.0 : allowedX.clipValue (offset.x),
                           allowedY.isEmpty() ? 0.0 : allowedY.clipValue (offset.y) };
                target = dragStartPosition + offset;
            }

            graph.setNodePosition (pluginID, target);

            // Option places the node freely, off the grid
            graph.setNodePositionFree (pluginID, e.mods.isAltDown());

            // Nothing else changes until the node reaches another grid cell
            if (const auto bounds = getBoundsForPosition (getWidth(), getHeight()); bounds != getBounds())
            {
                setBounds (bounds);
                panel.updateConnectorsForNode (pluginID);
            }

            // The same distance as this one, so the chain keeps its spacing
            const auto offset = graph.getNodePosition (pluginID) - dragStartPosition;

            for (const auto& moved : nodesMovedAlong)
            {
                auto* comp = panel.getComponentForPlugin (moved.nodeID);

                if (comp == nullptr)
                    continue;

                graph.setNodePosition (moved.nodeID, moved.position + offset);
                graph.setNodePositionFree (moved.nodeID, e.mods.isAltDown());

                if (const auto bounds = comp->getBoundsForPosition (comp->getWidth(), comp->getHeight()); bounds != comp->getBounds())
                {
                    comp->setBounds (bounds);
                    panel.updateConnectorsForNode (moved.nodeID);
                }
            }
        }
    }

    /** The rest of this node's chain, whichever way it runs: the nodes it feeds, directly or
        through others, by their main or MIDI inputs. A connection into another input, such as
        a sidechain, isn't followed, so the node there, and what comes after it, stays put.
        The graph allows no loops; a node reached by two ways is still moved once. */
    std::vector<SavedNodePosition> findNodesMovedAlong()
    {
        // Where the nodes are drawn, on the grid, rather than where they were dropped
        const auto shownPosition = [this] (const Component& comp)
        {
            const auto centre = comp.getBounds().getCentre().toDouble();
            return Point<double> { centre.x / jmax (1, getParentWidth()), centre.y / jmax (1, getParentHeight()) };
        };

        dragStartPosition = shownPosition (*this);

        std::vector<SavedNodePosition> found;
        std::vector<AudioProcessorGraph::NodeID> toVisit { pluginID };
        std::set<AudioProcessorGraph::NodeID> visited { pluginID };

        const auto connections = graph.graph.getConnections();

        while (! toVisit.empty())
        {
            const auto source = toVisit.back();
            toVisit.pop_back();

            for (const auto& c : connections)
            {
                const auto dest = c.destination.nodeID;

                if (c.source.nodeID != source || visited.count (dest) > 0 || ! isIntoMainInput (c))
                    continue;

                auto* comp = panel.getComponentForPlugin (dest);

                if (comp == nullptr || comp->isTool)
                    continue;

                visited.insert (dest);
                found.push_back ({ dest, shownPosition (*comp), graph.isNodePositionFree (dest) });
                toVisit.push_back (dest);
            }
        }

        return found;
    }

    bool isIntoMainInput (const AudioProcessorGraph::Connection& c) const
    {
        if (c.destination.isMIDI())
            return true;

        const auto node = graph.graph.getNodeForId (c.destination.nodeID);

        if (node == nullptr || node->getProcessor() == nullptr)
            return false;

        int busIndex = 0;
        node->getProcessor()->getOffsetInBusBufferForAbsoluteChannelIndex (true, c.destination.channelIndex, busIndex);
        return busIndex == 0;
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (e.source.isTouch())
        {
            stopTimer();
            callAfterDelay (250, []() { PopupMenu::dismissAllActiveMenus(); });
        }

        panel.setDraggingNode (false);

        // A tool's chip isn't moved by dragging it, so that's no change
        if (e.mouseWasDraggedSinceMouseDown())
        {
            if (! isTool)
                graph.setChangedFlag (true);
        }
        else if (e.getNumberOfClicks() == 2)
        {
            if (auto f = graph.graph.getNodeForId (pluginID))
            {
                // The Master node shows the master, in place of the preset
                if (isMasterSend())
                {
                    showMaster();
                    return;
                }

                // Other nodes without an editor have nothing to show; their I/O
                // configuration stays available from the context menu.
                if (auto* proc = f->getProcessor(); proc != nullptr
                      && (proc->hasEditor() || PluginGraph::isConfiguredByAudioSettings (*proc)))
                    if (auto* w = graph.getOrCreateWindowFor (f, PluginWindow::Type::normal))
                        w->toFront (true);
            }
        }
    }

    bool hitTest (int x, int y) override
    {
        if (isTool)
            return true;

        for (auto* child : getChildren())
            if (child->getBounds().contains (x, y))
                return true;

        return x >= 3 && x < getWidth() - 6 && y >= pinSize && y < getHeight() - pinSize;
    }

    void paint (Graphics& g) override
    {
        if (isTool)
        {
            paintToolChip (g);
            return;
        }

        auto boxArea = getLocalBounds().reduced (4, pinSize);
        const bool isMuted = graph.isNodeMuted (pluginID);
        const bool isBypassed = isNodeBypassed() || isMuted;

        // Stays opaque when bypassed, since wires pass behind the node
        auto boxColour = findColour (TextEditor::backgroundColourId);

        if (isBypassed)
            boxColour = boxColour.interpolatedWith (findColour (ResizableWindow::backgroundColourId), isMuted ? 0.8f : 0.6f);

        const auto box = boxArea.toFloat();

        g.setColour (boxColour);
        g.fillRoundedRectangle (box, cornerSize);

        {
            Path outline;
            outline.addRoundedRectangle (box, cornerSize);

            Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (outline);
            g.setColour (kindColour.withMultipliedAlpha (isBypassed ? 0.4f : 1.0f));
            g.fillRect (box.withWidth (3.0f));
        }

        if (isMidiLearnTarget() || isCropTarget())
        {
            g.setColour (Curve::Colours::accent);
            g.drawRoundedRectangle (box, cornerSize, 2.0f);
        }
        else if (isAffectedByAudioProblem())
        {
            // Silent for a reason outside the graph, said in its tooltip and the status bar
            g.setColour (Curve::Colours::warning);
            g.drawRoundedRectangle (box, cornerSize, 1.5f);
        }
        else if (isMuted)
        {
            // Dashed: nothing passes through it
            Path outline, dashed;
            outline.addRoundedRectangle (box, cornerSize);
            const float dashes[] = { 4.0f, 3.0f };
            PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);

            g.setColour (findColour (TextEditor::outlineColourId).withAlpha (0.6f));
            g.fillPath (dashed);
        }
        else
        {
            g.setColour (findColour (TextEditor::outlineColourId).withAlpha (isBypassed ? 0.3f : 0.6f));
            g.drawRoundedRectangle (box, cornerSize, 1.0f);
        }

        // Reserve the bypass slot on both sides to keep the name centred
        auto textArea = bypassButton != nullptr ? boxArea.reduced (bypassSlot + bypassMargin, 0) : boxArea;

        // The slot opposite the bypass button shows whether the node has MIDI mappings
        if (bypassButton != nullptr && ! isShowingWindowButton() && graph.getMidiMappings().hasMappingsForNode (pluginID))
            drawMidiBadge (g, boxArea.removeFromRight (bypassSlot + bypassMargin)
                                     .withSizeKeepingCentre (bypassSlot, bypassSlot).toFloat());

        if (graph.doesNodeVaryByScene (pluginID))
            drawSceneBadge (g, box);

        g.setColour (findColour (TextEditor::textColourId).withMultipliedAlpha (isMuted ? 0.35f : isBypassed ? 0.5f : 1.0f));
        g.setFont (font);
        g.drawFittedText (getName(), textArea, Justification::centred, 2);

        if (Curve::MultiCore::isLoadShown())
            paintLoad (g, box);
    }

    // Where the load's figure goes: below the box's bottom-right corner, right of the last output
    // pin, clear of the name and the badges
    Rectangle<int> getLoadFigureArea() const
    {
        const auto width = graphPinInset - pinSize / 2 - 6;
        return { getWidth() - 4 - width, getHeight() - pinSize, width, pinSize };
    }

    //==============================================================================
    // Audio Input and Interface Loopback (In), while something outside the graph silences them,
    // e.g. macOS not allowing Curve the microphone (see AudioProblems)
    bool isAffectedByAudioProblem() const
    {
        const auto& problem = panel.getAudioProblem();

        if (auto* proc = getProcessor())
        {
            const auto name = proc->getName();
            return (problem.affectsInput && name == "Audio Input")
                || (problem.affectsLoopback && name == "Interface Loopback (In)");
        }

        return false;
    }

    String getAudioProblemNote() const
    {
        if (isAffectedByAudioProblem())
            return panel.getAudioProblem().detail;

        if (auto* proc = getProcessor(); proc != nullptr && proc->getName() == "Interface Loopback (In)"
                                         && panel.getAudioProblem().loopbackCapturesAllOutputs)
            return "Capturing every output, mixed to stereo, as macOS couldn't capture this interface alone";

        return {};
    }

    void applyTooltip()
    {
        auto tooltip = baseTooltip;

        if (const auto note = getAudioProblemNote(); note.isNotEmpty())
            tooltip << "  " << String::fromUTF8 ("\xe2\x80\xa2") << "  " << note;

        setTooltip (tooltip);
    }

    // With the latency as it is now
    String getTooltip() override
    {
        const auto tooltip = SettableTooltipClient::getTooltip();
        const auto latency = getLatencyNote();

        return latency.isEmpty() ? tooltip : tooltip + "  " + String::fromUTF8 ("\xe2\x80\xa2") + "  " + latency;
    }

    String getLatencyNote() const
    {
        const auto node = graph.graph.getNodeForId (pluginID);

        if (node == nullptr)
            return {};

        const auto& processor = *node->getProcessor();

        // Not for where the sound starts, e.g. Audio Input, whose latency is the interface's, nor for
        // what has no sound, e.g. the Transport
        const bool isInstrument = processor.acceptsMidi() && processor.getTotalNumOutputChannels() > 0;

        if ((processor.getTotalNumInputChannels() == 0 && ! isInstrument)
            || graph.graph.getSampleRate() <= 0.0 || PluginGraph::describeLatencyAt == nullptr)
            return {};

        return PluginGraph::describeLatencyAt (graph, *node);
    }

    void audioProblemChanged()
    {
        applyTooltip();
        repaint();
    }

    // A few times a second: the load's bar and figure repainted only as what they show changes, and
    // once more as they're turned off
    void refreshLoad (bool shown)
    {
        const auto box = getLocalBounds().reduced (4, pinSize);
        auto node = graph.graph.getNodeForId (pluginID);

        if (shown && node != nullptr && node->getProcessor() != nullptr)
        {
            const auto load = node->getProcessingLoad();
            const auto width = (float) box.getWidth();
            loadDrawn.add (load.average < 0.0095f ? -1 : roundToInt (100.0f * load.average));
            loadDrawn.add (load.average < 0.25f ? 0 : load.average < 0.5f ? 1 : 2);
            loadDrawn.add (roundToInt (width * jlimit (0.0f, 1.0f, load.average)));
            loadDrawn.add (roundToInt (width * jlimit (0.0f, 1.0f, load.peak)));
        }
        else
        {
            loadDrawn.add (-2);
        }

        if (loadDrawn.changed())
        {
            repaint (box.withTop (box.getBottom() - 4));
            repaint (getLoadFigureArea());
        }
    }

    // While asked for, for diagnosing: the node's load, as a bar along its bottom edge and a figure,
    // its share of the block's time
    void paintLoad (Graphics& g, Rectangle<float> box)
    {
        auto node = graph.graph.getNodeForId (pluginID);

        if (node == nullptr || node->getProcessor() == nullptr)
            return;

        const auto load = node->getProcessingLoad();
        const auto colour = load.average < 0.25f ? Colours::limegreen
                          : load.average < 0.5f  ? Colours::orange
                                                 : Colours::red;

        {
            Path outline;
            outline.addRoundedRectangle (box, cornerSize);
            Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (outline);

            const auto track = box.withTop (box.getBottom() - 3.0f);
            g.setColour (colour.withAlpha (0.85f));
            g.fillRect (track.withWidth (track.getWidth() * jlimit (0.0f, 1.0f, load.average)));

            // The peak, as a tick
            g.setColour (colour.withAlpha (0.5f));
            g.fillRect (Rectangle<float> (track.getX() + track.getWidth() * jlimit (0.0f, 1.0f, load.peak) - 1.0f,
                                          track.getY(), 2.0f, track.getHeight()));
        }

        const auto figure = load.average < 0.0095f ? String ("<1%") : String (roundToInt (100.0f * load.average)) + "%";

        g.setColour (findColour (TextEditor::textColourId).withAlpha (0.6f));
        g.setFont (FontOptions (9.5f));
        g.drawText (figure, getLoadFigureArea().withTrimmedRight (3).withTrimmedTop (2),
                    Justification::topRight, true);
    }

    // A tool: its name on a chip, with its kind's colour at the left, as a node's box has it, and its
    // window button at the right
    void paintToolChip (Graphics& g)
    {
        const auto box = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (findColour (TextEditor::backgroundColourId));
        g.fillRoundedRectangle (box, cornerSize);

        {
            Path outline;
            outline.addRoundedRectangle (box, cornerSize);

            Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (outline);
            g.setColour (kindColour);
            g.fillRect (box.withWidth (3.0f));
        }

        const bool highlighted = isMidiLearnTarget() || isCropTarget();
        g.setColour (highlighted ? Curve::Colours::accent : findColour (TextEditor::outlineColourId).withAlpha (0.6f));
        g.drawRoundedRectangle (box, cornerSize, highlighted ? 2.0f : 1.0f);

        const auto textArea = getLocalBounds().withTrimmedLeft (toolTextInset).withTrimmedRight (bypassSlot + 6);

        if (graph.doesNodeVaryByScene (pluginID))
            drawSceneBadge (g, box.withTrimmedRight ((float) bypassSlot + 2.0f));

        g.setColour (findColour (TextEditor::textColourId));
        g.setFont (font);
        g.drawFittedText (getName(), textArea, Justification::centredLeft, 1);
    }

    // Two stacked cards in the bottom right corner: the node's settings vary by scene
    static void drawSceneBadge (Graphics& g, Rectangle<float> box)
    {
        const auto card = Rectangle<float> (7.0f, 5.5f);
        const auto corner = box.getBottomRight() - Point<float> (6.0f, 5.0f);

        g.setColour (Curve::Colours::accent);
        g.drawRoundedRectangle (card.withPosition (corner - Point<float> (card.getWidth(), card.getHeight())), 1.2f, 1.0f);
        g.fillRoundedRectangle (card.withPosition (corner - Point<float> (card.getWidth() + 2.5f, card.getHeight() + 2.5f)), 1.2f);
    }

    void resized() override
    {
        if (isTool)
        {
            if (windowButton != nullptr)
                windowButton->setBounds (getLocalBounds().removeFromRight (bypassSlot + 4).withSizeKeepingCentre (bypassSlot, bypassSlot));

            return;
        }

        if (bypassButton != nullptr)
        {
            auto boxArea = getLocalBounds().reduced (4, pinSize);
            bypassButton->setBounds (boxArea.withWidth (bypassSlot)
                                            .withSizeKeepingCentre (bypassSlot, bypassSlot)
                                            .translated (bypassMargin, 0));

            if (windowButton != nullptr)
                windowButton->setBounds (boxArea.withLeft (boxArea.getRight() - bypassSlot)
                                                .withSizeKeepingCentre (bypassSlot, bypassSlot)
                                                .translated (-bypassMargin, 0));
        }

        if (auto f = graph.graph.getNodeForId (pluginID))
        {
            if (auto* processor = f->getProcessor())
            {
                for (auto* pin : pins)
                {
                    const bool isInput = pin->isInput;
                    auto channelIndex = pin->pin.channelIndex;

                    // Pins straddle the box's edge
                    pin->setBounds (graphPinInset + getPinSlot (*processor, isInput, channelIndex) * graphGridSize - pinSize / 2,
                                    pin->isInput ? pinSize / 2 : (getHeight() - pinSize - pinSize / 2),
                                    pinSize, pinSize);
                }
            }
        }
    }

    bool isBusShown (const AudioProcessor& processor, bool isInput, int busIdx) const
    {
        if (busIdx == PluginGraph::midiBus)
            return (isInput ? processor.acceptsMidi() : processor.producesMidi())
                && ! graph.isBusHidden (pluginID, isInput, busIdx);

        return processor.getChannelCountOfBus (isInput, busIdx) > 0
            && ! graph.isBusHidden (pluginID, isInput, busIdx);
    }

    bool isPinShown (const AudioProcessor& processor, bool isInput, int channelIndex) const
    {
        int busIdx = PluginGraph::midiBus;

        if (channelIndex != AudioProcessorGraph::midiChannelIndex)
            processor.getOffsetInBusBufferForAbsoluteChannelIndex (isInput, channelIndex, busIdx);

        return isBusShown (processor, isInput, busIdx);
    }

    // Disabled and hidden buses take no space, and an empty slot sets shown buses apart
    int getPinSlot (const AudioProcessor& processor, bool isInput, int channelIndex) const
    {
        int slot = 0, firstChannel = 0, numShown = 0;

        for (int busIdx = 0; busIdx < processor.getBusCount (isInput); ++busIdx)
        {
            const int numChannels = processor.getChannelCountOfBus (isInput, busIdx);

            if (isBusShown (processor, isInput, busIdx))
            {
                if (numShown++ > 0)
                    ++slot;

                if (channelIndex >= firstChannel && channelIndex < firstChannel + numChannels)
                    return slot + channelIndex - firstChannel;

                slot += numChannels;
            }

            firstChannel += numChannels;
        }

        return slot;
    }

    int getNumPinSlots (const AudioProcessor& processor, bool isInput) const
    {
        return getPinSlot (processor, isInput, AudioProcessorGraph::midiChannelIndex)
             + (isBusShown (processor, isInput, PluginGraph::midiBus) ? 1 : 0);
    }

    // Where a node's centre can be, as a fraction of the graph's width or height, with all of it inside
    // the graph and below the top bar
    Range<double> getCentreRangeX (const Component& comp) const
    {
        const auto half = comp.getWidth() * 0.5 / jmax (1, getParentWidth());
        return { half, jmax (half, 1.0 - half) };
    }

    Range<double> getCentreRangeY (const Component& comp) const
    {
        const auto height = (double) jmax (1, getParentHeight());
        const auto top = (panel.getNodesTop() + comp.getHeight() * 0.5) / height;
        return { top, jmax (top, 1.0 - comp.getHeight() * 0.5 / height) };
    }

    Rectangle<int> getBoundsForPosition (int w, int h) const
    {
        const auto p = graph.getNodePosition (pluginID);
        const auto left = p.x * getParentWidth() - w * 0.5;
        const auto top = p.y * getParentHeight() - h * 0.5;

        // Below the top bar's buttons, and the tools' strip if there is one, whatever its position
        // says, e.g. the inputs' default near the top
        const int belowTopBar = panel.getNodesTop();

        // All of it in the graph, even where its position is over an edge, e.g. in a window made
        // smaller since, so it's never partly hidden
        const auto keepInside = [&] (int x, int y) -> Rectangle<int>
        {
            return { jlimit (0, jmax (0, getParentWidth() - w), x),
                     jlimit (belowTopBar, jmax (belowTopBar, getParentHeight() - h), y), w, h };
        };

        if (graph.isNodePositionFree (pluginID))
            return keepInside (roundToInt (left), roundToInt (top));

        return keepInside (snapToGraphGrid (left), snapToGraphGrid (top));
    }

    Point<float> getPinPos (int index, bool isInput) const
    {
        for (auto* pin : pins)
            if (pin->pin.channelIndex == index && isInput == pin->isInput)
                return getPosition().toFloat() + pin->getBounds().getCentre().toFloat();

        return {};
    }

    void update()
    {
        const AudioProcessorGraph::Node::Ptr f (graph.graph.getNodeForId (pluginID));
        jassert (f != nullptr);

        auto& processor = *f->getProcessor();

        numIns = processor.getTotalNumInputChannels();
        if (processor.acceptsMidi())
            ++numIns;

        numOuts = processor.getTotalNumOutputChannels();
        if (processor.producesMidi())
            ++numOuts;

        int h = 60;

        const auto numSlots = jmax (getNumPinSlots (processor, true), getNumPinSlots (processor, false));

        int w = jmax (graphMinNodeWidth, graphPinInset * 2 + (numSlots - 1) * graphGridSize);

        String displayName = processor.getName();
        if (auto* node = graph.graph.getNodeForId (pluginID))
        {
            auto customName = node->properties.getWithDefault ("customNodeName", juce::String()).toString();
            if (customName.isNotEmpty())
                displayName = customName;
            // The Master node says which master preset it sends to
            else if (isMasterSend() && PluginGraph::describeMaster != nullptr)
                displayName << ": " << PluginGraph::describeMaster();
        }

        const auto textWidth = GlyphArrangement::getStringWidthInt (font, displayName);
        w = jmax (w, 16 + (bypassButton != nullptr ? 2 * (bypassSlot + bypassMargin) : 0) + jmin (textWidth, 300));
        if (textWidth > 300)
            h = 100;

        w = graphGridSize * (int) std::ceil (w / (double) graphGridSize);

        // A tool's chip is as wide as its name, and the panel puts it in the strip
        if (isTool)
            setSize (toolTextInset + jmin (textWidth, 200) + 8 + bypassSlot + 4, toolChipHeight);
        else
            setBounds (getBoundsForPosition (w, h));

        setName (displayName);

        auto tooltip = getTooltipForProcessor (processor);

        if (const auto mappings = graph.describeMidiMappingsForNode (pluginID); mappings.isNotEmpty())
            tooltip << "  " << String::fromUTF8 ("\xe2\x80\xa2") << "  MIDI: " << mappings;

        if (f->properties[PluginGraph::varyBySceneProp])
            tooltip << "  " << String::fromUTF8 ("\xe2\x80\xa2") << "  Settings vary by scene";

        if (f->properties.contains (PluginGraph::hiddenPortsProp))
            tooltip << "  " << String::fromUTF8 ("\xe2\x80\xa2") << "  Some ports hidden in Configure Audio I/O";

        baseTooltip = tooltip;
        applyTooltip();

        // Bypass and mappings can change without any change in size
        repaint();

        const auto newHiddenPorts = f->properties[PluginGraph::hiddenPortsProp].toString();

        if (numIns != numInputs || numOuts != numOutputs || newHiddenPorts != hiddenPorts)
        {
            numInputs = numIns;
            numOutputs = numOuts;
            hiddenPorts = newHiddenPorts;

            pins.clear();

            for (const bool isInput : { true, false })
            {
                const int numChannels = isInput ? processor.getTotalNumInputChannels() : processor.getTotalNumOutputChannels();

                for (int i = 0; i < numChannels; ++i)
                    if (isPinShown (processor, isInput, i))
                        addAndMakeVisible (pins.add (new PinComponent (panel, { pluginID, i }, isInput)));

                if (isPinShown (processor, isInput, AudioProcessorGraph::midiChannelIndex))
                    addAndMakeVisible (pins.add (new PinComponent (panel, { pluginID, AudioProcessorGraph::midiChannelIndex }, isInput)));
            }

            resized();
        }
    }

    AudioProcessor* getProcessor() const
    {
        if (auto node = graph.graph.getNodeForId (pluginID))
            return node->getProcessor();

        return {};
    }

    bool isNodeUsingARA() const
    {
        if (auto node = graph.graph.getNodeForId (pluginID))
            return node->properties["useARA"];

        return false;
    }

    bool isShownInPanel() const
    {
        if (auto node = graph.graph.getNodeForId (pluginID))
            return graph.isShownInPanel (*node);

        return false;
    }

    // A preset's Master node, which sends to the master (see MasterChain.h)
    bool isMasterSend() const
    {
        auto* proc = getProcessor();
        return proc != nullptr && ! graph.isMaster() && PluginGraph::isMasterBusNode (*proc);
    }

    void showMaster()
    {
        if (auto* doc = findParentComponentOfClass<GraphDocumentComponent>())
            doc->showMaster (true);
    }

    void showPopupMenu (Point<int> localPos)
    {
        menu.reset (new PopupMenu);

        if (isMasterSend())
        {
            menu->addItem ("Show Master", [this] { showMaster(); });
        }

        // A preset's end: Audio Output changed for Master, or back, with its connections
        if (graph.canSwitchOutput (pluginID))
        {
            menu->addItem (isMasterSend() ? "Send to Audio Output Instead" : "Send to Master Instead", [this]
            {
                SafePointer<GraphDocumentComponent> doc (findParentComponentOfClass<GraphDocumentComponent>());

                if (const auto whatStays = graph.switchOutput (pluginID); doc != nullptr && whatStays.isNotEmpty())
                    doc->showStatusMessage (whatStays, 8000);
            });
            menu->addSeparator();
        }

        // Bypass passes the input straight through; mute passes on nothing
        if (auto* proc = getProcessor(); proc != nullptr && PluginGraph::canBeBypassed (*proc))
        {
            menu->addItem ("Bypass", true, isNodeBypassed(), [this] { toggleBypass(); });
        }
        // In MIDI Learn, it picks mute as the target, as the bypass button does bypass. A node that
        // passes nothing on, e.g. a Meter without outputs, has nothing to silence: muting it stops
        // it, so it's Turn Off, as the menu bar panel's switch for it
        const auto* muteable = getProcessor();
        const bool passesNothingOn = muteable != nullptr && muteable->getTotalNumOutputChannels() == 0 && ! muteable->producesMidi();
        menu->addItem (passesNothingOn ? "Turn Off" : "Mute", true, graph.isNodeMuted (pluginID), [this]
        {
            if (isMidiLearning())
                panel.midiEngine->selectLearnTarget (MidiMappingTarget::forMute (pluginID), &graph);
            else
                toggleMute();
        });

        menu->addSeparator();
        menu->addItem ("Delete This Node", [this] { graph.removeNode (pluginID); });

        // Another plug-in in its place, taking its connections, rather than deleting it, adding one
        // and wiring it up again
        if (auto* proc = getProcessor(); proc != nullptr && PluginGraph::canBeReplaced (*proc))
        {
            if (auto* mainWindow = findParentComponentOfClass<MainHostWindow>())
            {
                PopupMenu replaceMenu;
                mainWindow->addPluginsToMenu (replaceMenu, true);
                menu->addSubMenu ("Replace With", replaceMenu);
            }
        }

        // A tool's chip has no pins
        if (! isTool)
            menu->addItem ("Disconnect All Pins", [this] { graph.graph.disconnectNode (pluginID); });
        menu->addItem ("Rename This Node", [this]
        {
            promptRenameNode();
        });

        // MIDI Learn itself is in the editor's menu, as it maps any node, the tempo and the transport
        if (graph.getMidiMappings().hasMappingsForNode (pluginID))
        {
            menu->addSeparator();
            menu->addItem ("Clear MIDI Mappings", [this] { graph.removeMidiMappingsForNode (pluginID); });
        }

        // A master preset has no scenes
        if (auto* proc = getProcessor(); proc != nullptr && ! graph.isMaster() && PluginGraph::canVaryByScene (*proc))
        {
            menu->addSeparator();
            menu->addItem ("Vary by Scene", true, graph.doesNodeVaryByScene (pluginID), [this] { toggleVaryByScene(); });
        }

        menu->addSeparator();
        if (auto* proc = getProcessor())
        {
            if (proc->hasEditor() && ! PluginGraph::isConfiguredByAudioSettings (*proc))
            {
                menu->addItem ("Keep Plug-in Window on Top", true, graph.isWindowKeptOnTop (pluginID), [this]
                {
                    graph.setWindowKeptOnTop (pluginID, ! graph.isWindowKeptOnTop (pluginID));
                });

                // Not while the windows are locked, when their edges can't be dragged
                // Once it's cropped, named so it's plain the crop can be changed or undone
                // Nor while it shows its compact view, which is Curve's own
                const auto editing = graph.isEditingWindowCrop (pluginID);
                const auto cropped = graph.isWindowCropped (pluginID);
                menu->addItem (editing ? "Done Cropping Plug-in Window" : cropped ? "Change Plug-in Window Crop" : "Crop Plug-in Window",
                               editing || (! graph.isWindowLocked (pluginID) && graph.canCropWindow (pluginID)), false,
                               [this, editing] { graph.setWindowCropEditing (pluginID, ! editing); });

                // A hosted plug-in's parameters played live, in a window of Curve's own controls
                if (graph.canWindowBeCompact (pluginID) && graph.getWindowViews (pluginID).empty())
                {
                    const bool isCompact = graph.isWindowCompact (pluginID);
                    PopupMenu viewMenu;
                    viewMenu.addItem ("Native UI", true, ! isCompact, [this] { graph.setWindowCompact (pluginID, false); });
                    // Apple's Parametric EQ: Curve's graph of it in place of chosen controls
                    viewMenu.addItem (AUNBandEQConverter::isAUNBandEQ (proc) ? "EQ Graph" : "Custom Controls", true, isCompact,
                                      [this] { graph.setWindowCompact (pluginID, true); });
                    menu->addSubMenu ("Plug-in Window Shows", viewMenu);
                }

                // As right-clicking the window of one of Curve's own effects offers
                if (const auto views = graph.getWindowViews (pluginID); ! views.empty())
                {
                    PopupMenu viewMenu;
                    const auto* const withViews = dynamic_cast<const Curve::HasWindowViews*> (proc);

                    for (const auto view : views)
                        viewMenu.addItem (withViews != nullptr ? withViews->getViewName (view) : Curve::getWindowViewName (view), true, view == graph.getWindowView (pluginID),
                                          [this, view] { graph.setWindowView (pluginID, view); });

                    menu->addSubMenu ("Plug-in Window Shows", viewMenu);
                }

                if (cropped)
                    menu->addItem ("Remove Plug-in Window Crop", [this] { graph.removeWindowCrop (pluginID); });
            }

            // The plug-ins the menu bar panel lists, to bypass them and open their windows
            if (PluginGraph::canBeBypassed (*proc) || proc->hasEditor())
                menu->addItem ("Show in Menu Bar Panel", true, isShownInPanel(), [this]
                {
                    if (auto* node = graph.graph.getNodeForId (pluginID))
                        graph.setShownInPanel (*node, ! isShownInPanel());
                });

            // For a plug-in that crackles or crashes when it runs beside other plug-ins: not for
            // speed, as it then waits for the rest, on the device's thread
            if (const auto key = Curve::MultiCore::getPluginKey (*proc); key.isNotEmpty())
                menu->addItem ("Exclude from Multi-Core Processing", true, Curve::MultiCore::isExcluded (key), [this, key]
                {
                    Curve::MultiCore::setExcluded (key, ! Curve::MultiCore::isExcluded (key));
                    Curve::MultiCore::applyToNodes (graph.graph);

                    // Every instance of it, the master's included
                    if (auto* mainWin = findParentComponentOfClass<MainHostWindow>())
                        if (auto* holder = mainWin->graphHolder.get())
                            for (auto* g : { holder->graph.get(), holder->masterGraph.get() })
                                if (g != nullptr)
                                    Curve::MultiCore::applyToNodes (g->graph);

                    repaint();
                });

            if (AUNBandEQConverter::isAUNBandEQ (proc))
            {
                menu->addItem ("Import EQ from AutoEQ...", [this]
                {
                    if (auto* mainWin = findParentComponentOfClass<MainHostWindow>())
                        if (auto* node = graph.graph.getNodeForId (pluginID))
                            mainWin->showOnlineCalibrationDialogForNode (node);
                });

                menu->addItem ("Import EQ from file...", [this]
                {
                    if (auto* mainWin = findParentComponentOfClass<MainHostWindow>())
                        if (auto* node = graph.graph.getNodeForId (pluginID))
                            mainWin->importCalibrationFileForNode (node);
                });
            }

           #if JUCE_PLUGINHOST_ARA
            if (auto* instance = dynamic_cast<AudioPluginInstance*> (proc))
                if (instance->getPluginDescription().hasARAExtension && isNodeUsingARA())
                    menu->addItem ("Show ARA Host Controls", [this] { showWindow (PluginWindow::Type::araHost); });
           #endif

        }

        menu->addSeparator();

        if (dynamic_cast<OutputInterfaceLoopbackNode*> (getProcessor()) != nullptr)
            menu->addItem (LoopbackAppsComponent::menuText, [this] { LoopbackAppsComponent::show (getTopLevelComponent()); });

        // MIDI I/O nodes have no audio buses to configure
        if (auto* proc = getProcessor(); proc != nullptr && PluginGraph::isConfiguredByAudioSettings (*proc))
            menu->addItem ("Audio Settings...", [this] { showWindow (PluginWindow::Type::audioIO); });
        else if (dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (proc) == nullptr && ! isTool)
            menu->addItem ("Configure Audio I/O", [this] { showWindow (PluginWindow::Type::audioIO); });

        // Rarely needed, so with the other ways of making a plug-in fit: for one with a bypass of its
        // own, which the button uses, that doesn't act on it. Not the Looper's, which must run to
        // switch off: bypassed by Curve, it would stop where it was, with presses waiting
        if (auto* own = getProcessor(); own != nullptr && PluginGraph::canBeBypassed (*own) && PluginGraph::hasOwnBypass (*own)
                                        && dynamic_cast<LooperNode*> (own) == nullptr)
            menu->addItem ("Use Curve's Bypass", true, graph.doesNodeUseCurveBypass (pluginID), [this]
            {
                graph.setNodeUsesCurveBypass (pluginID, ! graph.doesNodeUseCurveBypass (pluginID));
            });

        if (graph.canLivePathsWaitForNode (pluginID))
            menu->addItem ("Delay Live Sound to Match", true, graph.doLivePathsWaitForNode (pluginID), [this]
            {
                graph.setLivePathsWaitForNode (pluginID, ! graph.doLivePathsWaitForNode (pluginID));
            });

        menu->addSeparator();
        menu->addItem ("Save Plug-in State", [this] { savePluginState(); });
        menu->addItem ("Load Plug-in State", [this] { loadPluginState(); });

        // Closed with the node, e.g. as a preset loads from MIDI while it's open, whose items refer to it.
        // Replace With's plug-ins come back by their IDs, as in the editor's own menu
        menu->showMenuAsync (PopupMenu::Options{}.withTargetScreenArea (Rectangle<int>{}.withPosition (localPointToGlobal (localPos)))
                                                 .withDeletionCheck (*this),
                             [safeThis = SafePointer<PluginComponent> (this)] (int result)
                             {
                                 if (safeThis != nullptr && result != 0)
                                     safeThis->replaceWith (result);
                             });
    }

    void replaceWith (int menuID)
    {
        auto* mainWindow = findParentComponentOfClass<MainHostWindow>();
        const auto chosen = mainWindow != nullptr ? mainWindow->getChosenType (menuID) : std::nullopt;

        if (! chosen.has_value())
            return;

        // Told in the status bar what didn't fit, once the new plug-in is in
        graph.replaceNode (pluginID, *chosen, [safeDoc = SafePointer<GraphDocumentComponent> (findParentComponentOfClass<GraphDocumentComponent>())]
                                              (const String& whatWasLeft)
        {
            if (safeDoc != nullptr && whatWasLeft.isNotEmpty())
                safeDoc->showStatusMessage (whatWasLeft + ".", 8000);
        });
    }

    void toggleVaryByScene()
    {
        const bool varies = graph.doesNodeVaryByScene (pluginID);

        const auto apply = [safeThis = SafePointer<PluginComponent> (this), varies]
        {
            if (safeThis != nullptr)
            {
                safeThis->graph.setNodeVariesByScene (safeThis->pluginID, ! varies);
                safeThis->update();
                safeThis->repaint();
            }
        };

        // Sharing it again replaces the other scenes' settings for it when this one is saved. Only
        // scenes still sharing the graph: a save leaves the others as they are
        const auto plan = varies ? graph.prepareSceneSave (graph.getFile(), false) : PluginGraph::SceneSave {};
        if (! varies || (plan.otherScenes.isEmpty() && plan.unchanged.isEmpty()))
        {
            apply();
            return;
        }

        auto options = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon,
                                                               "Share This Node's Settings?",
                                                               "When you save this scene, the scenes it shares with will use the settings "
                                                               + graph.getNodeDisplayName (pluginID) + " has here, instead of their own.",
                                                               "Share Settings", "Cancel");

        // Plain button indices: Share Settings is 0
        NativeMessageBox::showAsync (options, [apply] (int button)
        {
            if (button == 0)
                apply();
        });
    }

    bool isNodeBypassed() const
    {
        if (auto* node = graph.graph.getNodeForId (pluginID))
            return node->isBypassed();

        return false;
    }

    void toggleMute()
    {
        graph.setNodeMuted (pluginID, ! graph.isNodeMuted (pluginID));
        repaint();
    }

    void toggleBypass()
    {
        graph.setNodeBypassed (pluginID, ! isNodeBypassed());
        repaint();
    }

    void bypassButtonClicked()
    {
        // In MIDI learn, the button picks bypass as the target instead of toggling it
        if (isMidiLearning())
            panel.midiEngine->selectLearnTarget (MidiMappingTarget::forBypass (pluginID), &graph);
        else if (graph.isNodeMuted (pluginID))
            toggleMute();
        else
            toggleBypass();
    }

    bool isMidiLearning() const
    {
        return panel.midiEngine != nullptr && panel.midiEngine->isLearning();
    }

    // Its window's crop being edited
    bool isCropTarget() const
    {
        return graph.getWindowCropEditingNode() == pluginID;
    }

    bool isMidiLearnTarget() const
    {
        return panel.midiEngine != nullptr && panel.midiEngine->isLearnTarget (graph, pluginID);
    }

    static Colour getKindColour (AudioProcessor& processor)
    {
        if (dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (&processor) != nullptr
            || PluginGraph::isConfiguredByAudioSettings (processor))
            return Curve::Colours::nodeInterface;

        if (auto* instance = dynamic_cast<AudioPluginInstance*> (&processor))
            if (instance->getPluginDescription().pluginFormatName != "Internal")
                return Curve::Colours::nodeExternal;

        return Curve::Colours::nodeInternal;
    }

    // A small DIN socket: a ring with five pins along its upper half
    static void drawMidiBadge (Graphics& g, Rectangle<float> area)
    {
        const auto socket = area.withSizeKeepingCentre (12.0f, 12.0f);
        const auto centre = socket.getCentre();

        g.setColour (Curve::Colours::accent);
        g.drawEllipse (socket, 1.2f);

        for (int i = 0; i < 5; ++i)
        {
            const auto angle = -MathConstants<float>::halfPi + MathConstants<float>::pi * 0.25f * (float) i;
            g.fillEllipse (Rectangle<float> (1.6f, 1.6f).withCentre (centre.getPointOnCircumference (3.2f, angle)));
        }
    }

    void promptRenameNode()
    {
        auto* node = graph.graph.getNodeForId (pluginID);
        if (node == nullptr || node->getProcessor() == nullptr)
            return;

        juce::String currentName = node->properties.getWithDefault ("customNodeName", juce::String()).toString();
        if (currentName.isEmpty())
            currentName = node->getProcessor()->getName();

        auto* alert = new juce::AlertWindow ("Rename Node",
                                             "Enter a new name for this node:",
                                             juce::AlertWindow::QuestionIcon);
        alert->addTextEditor ("nodeName", currentName, "Name:");
        alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<PluginComponent> safeThis (this);
        alert->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, alert] (int result)
        {
            if (result == 1 && safeThis != nullptr)
            {
                auto rawName = alert->getTextEditorContents ("nodeName").trim();
                if (auto* targetNode = safeThis->graph.graph.getNodeForId (safeThis->pluginID))
                {
                    if (rawName.isNotEmpty())
                        targetNode->properties.set ("customNodeName", rawName);
                    else
                        targetNode->properties.remove ("customNodeName");

                    safeThis->update();
                    safeThis->graph.changed();
                    safeThis->graph.graph.sendChangeMessage();
                }
            }
        }), true);

        // JUCE gives a dialog's buttons the focus first; the field takes it, and its text selected, so typing replaces it
        alert->getTextEditor ("nodeName")->grabKeyboardFocus();
    }

    void showWindow (PluginWindow::Type type)
    {
        if (auto node = graph.graph.getNodeForId (pluginID))
            if (auto* w = graph.getOrCreateWindowFor (node, type))
                w->toFront (true);
    }

    bool isWindowOpen() const
    {
        auto* node = graph.graph.getNodeForId (pluginID);
        return node != nullptr && graph.isWindowShowing (*node, PluginWindow::Type::normal);
    }

    // The window button: closes the window if it's showing, else opens it or brings it back, e.g.
    // hidden with the others or minimised. Double-clicking the node only ever opens it
    void toggleWindow()
    {
        if (auto* node = graph.graph.getNodeForId (pluginID); node != nullptr && isWindowOpen())
            graph.closeWindowFor (*node, PluginWindow::Type::normal);
        else
            showWindow (PluginWindow::Type::normal);

        if (windowButton != nullptr)
            windowButton->repaint();
    }

    void timerCallback() override
    {
        stopTimer();
        showPopupMenu (originalTouchPos);
    }

    void parameterValueChanged (int, float) override
    {
        // Parameter changes might come from the audio thread or elsewhere, but
        // we can only call repaint from the message thread.
        triggerAsyncUpdate();
    }

    void parameterGestureChanged (int, bool) override  {}

    void handleAsyncUpdate() override { repaint(); }

    void savePluginState()
    {
        fileChooser = std::make_unique<FileChooser> ("Save plugin state");

        const auto onChosen = [ref = SafePointer<PluginComponent> (this)] (const FileChooser& chooser)
        {
            if (ref == nullptr)
                return;

            const auto result = chooser.getResult();

            if (result == File())
                return;

            if (auto* node = ref->graph.graph.getNodeForId (ref->pluginID))
            {
                MemoryBlock block;
                node->getProcessor()->getStateInformation (block);
                result.replaceWithData (block.getData(), block.getSize());
            }
        };

        fileChooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, onChosen);
    }

    void loadPluginState()
    {
        fileChooser = std::make_unique<FileChooser> ("Load plugin state");

        const auto onChosen = [ref = SafePointer<PluginComponent> (this)] (const FileChooser& chooser)
        {
            if (ref == nullptr)
                return;

            const auto result = chooser.getResult();

            if (result == File())
                return;

            if (auto* node = ref->graph.graph.getNodeForId (ref->pluginID))
            {
                if (auto stream = result.createInputStream())
                {
                    MemoryBlock block;
                    stream->readIntoMemoryBlock (block);
                    node->getProcessor()->setStateInformation (block.getData(), (int) block.getSize());
                }
            }
        };

        fileChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, onChosen);
    }

    GraphEditorPanel& panel;
    PluginGraph& graph;
    const AudioProcessorGraph::NodeID pluginID;
    AudioProcessor* const processorAtCreation = getProcessor();
    OwnedArray<PinComponent> pins;
    int numInputs = 0, numOutputs = 0;
    int pinSize = 16;
    Point<int> originalPos, originalTouchPos;
    Point<double> dragStartPosition;
    std::vector<SavedNodePosition> nodesMovedAlong;
    Font font = FontOptions { 13.0f };
    int numIns = 0, numOuts = 0;
    String hiddenPorts;
    std::unique_ptr<PopupMenu> menu;
    std::unique_ptr<FileChooser> fileChooser;
    AudioProcessorParameter* observedBypassParam = nullptr;
    static constexpr int bypassSlot = 20;
    static constexpr int bypassMargin = 6;
    static constexpr float cornerSize = 6.0f;
    std::unique_ptr<NodeBypassButton> bypassButton;
    DrawnState loadDrawn;
    String baseTooltip; // without the note about an audio problem (see applyTooltip())
    std::unique_ptr<NodeWindowButton> windowButton;

public:
    // While the pointer is over the node (see GraphEditorPanel::setHoverTarget())
    void setHovered (bool isHovered)
    {
        if (isTool)
            return;

        if (windowButton != nullptr && windowButton->isVisible() != isHovered)
        {
            windowButton->setVisible (isHovered);
            repaint();
        }
    }

    bool isShowingWindowButton() const { return windowButton != nullptr && windowButton->isVisible(); }

    Colour kindColour = Curve::Colours::nodeInternal;

    // One of Curve's tools, shown as a chip in the strip at the top (see PluginGraph::isTool())
    bool isTool = false;
    static constexpr int toolChipHeight = 26, toolTextInset = 12;
};


//==============================================================================
struct GraphEditorPanel::ConnectorComponent final : public Component,
                                                    public SettableTooltipClient
{
    explicit ConnectorComponent (GraphEditorPanel& p)
        : panel (p), graph (p.graph)
    {
    }

    void setInput (AudioProcessorGraph::NodeAndChannel newSource)
    {
        if (connection.source != newSource)
        {
            connection.source = newSource;
            update();
        }
    }

    void setOutput (AudioProcessorGraph::NodeAndChannel newDest)
    {
        if (connection.destination != newDest)
        {
            connection.destination = newDest;
            update();
        }
    }

    void dragStart (Point<float> pos)
    {
        lastInputPos = pos;
        resizeToFit();
    }

    void dragEnd (Point<float> pos)
    {
        lastOutputPos = pos;
        resizeToFit();
    }

    void update()
    {
        Point<float> p1, p2;
        getPoints (p1, p2);

        if (lastInputPos != p1 || lastOutputPos != p2)
            resizeToFit();
    }

    void resizeToFit()
    {
        Point<float> p1, p2;
        getPoints (p1, p2);

        lastInputPos = p1;
        lastOutputPos = p2;

        // The curve stays within its control points; the margin covers the arrow
        const auto route = getRoute();
        const Point<float> points[] { route.start, route.end, route.spineStart, route.spineEnd, route.control1, route.control2 };
        auto newBounds = Rectangle<float>::findAreaContainingPoints (points, (int) std::size (points))
                             .expanded (8.0f).getSmallestIntegerContainer();

        if (newBounds != getBounds())
            setBounds (newBounds);
        else
            resized();

        repaint();
    }

    void getPoints (Point<float>& p1, Point<float>& p2) const
    {
        p1 = lastInputPos;
        p2 = lastOutputPos;

        if (auto* src = panel.getComponentForPlugin (connection.source.nodeID))
            p1 = src->getPinPos (connection.source.channelIndex, false);

        if (auto* dest = panel.getComponentForPlugin (connection.destination.nodeID))
            p2 = dest->getPinPos (connection.destination.channelIndex, true);
    }

    // Wires leave and enter their pins vertically, however the nodes are placed. Going
    // down, the reach stays within the gap, so that close nodes get a flat S, not a loop.
    static std::pair<Point<float>, Point<float>> getControlPoints (Point<float> p1, Point<float> p2)
    {
        const auto drop = p2.y - p1.y;
        const auto reach = drop > 0.0f ? jmax (6.0f, drop * 0.5f)
                                       : jmax (20.0f, -drop * 0.5f);

        return { p1.translated (0.0f, reach), p2.translated (0.0f, -reach) };
    }

    // Consecutive channels between the same two nodes share one line (the spine),
    // which forks out to each pin
    struct Route
    {
        Point<float> start, spineStart, control1, control2, spineEnd, end;
        float forkLength = 0.0f;
        bool bundled = false;
    };

    Route getRoute() const
    {
        Route r;
        getPoints (r.start, r.end);

        auto* src = panel.getComponentForPlugin (connection.source.nodeID);
        auto* dest = panel.getComponentForPlugin (connection.destination.nodeID);

        r.spineStart = r.start;
        r.spineEnd = r.end;

        if (isInBundle() && src != nullptr && dest != nullptr)
        {
            const auto middleOfPins = [this] (PluginComponent& node, int channel, bool isInput)
            {
                return (node.getPinPos (channel - bundleBefore, isInput)
                        + node.getPinPos (channel + bundleAfter, isInput)) * 0.5f;
            };

            const auto from = middleOfPins (*src, connection.source.channelIndex, false);
            const auto to = middleOfPins (*dest, connection.destination.channelIndex, true);
            const auto drop = to.y - from.y;

            // Close, aligned nodes look best with their wires left parallel
            if (drop >= 48.0f || (drop >= 24.0f && std::abs (to.x - from.x) >= 1.0f))
            {
                r.bundled = true;
                r.forkLength = jmin (16.0f, drop / 3.0f);
                r.spineStart = from.translated (0.0f, r.forkLength);
                r.spineEnd = to.translated (0.0f, -r.forkLength);
            }
        }

        std::tie (r.control1, r.control2) = getControlPoints (r.spineStart, r.spineEnd);
        return r;
    }

    bool isInBundle() const { return bundleBefore + bundleAfter > 0; }

    void setBundle (int channelsBefore, int channelsAfter)
    {
        if (bundleBefore != channelsBefore || bundleAfter != channelsAfter)
        {
            bundleBefore = channelsBefore;
            bundleAfter = channelsAfter;
            resizeToFit();
        }
    }

    bool sharesBundleWith (const ConnectorComponent& other) const
    {
        const auto offset = connection.source.channelIndex - other.connection.source.channelIndex;

        return connection.source.nodeID == other.connection.source.nodeID
            && connection.destination.nodeID == other.connection.destination.nodeID
            && connection.destination.channelIndex - other.connection.destination.channelIndex == offset
            && offset >= -other.bundleBefore && offset <= other.bundleAfter;
    }

    void setStyle (Colour newColour)
    {
        if (colour != newColour)
        {
            colour = newColour;
            repaint();
        }
    }

    Colour getBaseColour() const
    {
        return connection.source.isMIDI() || connection.destination.isMIDI() ? Curve::Colours::midiWire
                                                                             : Curve::Colours::audioWire;
    }

    void paint (Graphics& g) override
    {
        g.setColour (colour);
        g.fillPath (linePath);
    }

    bool hitTest (int x, int y) override
    {
        auto pos = Point<int> (x, y).toFloat();

        if (hitPath.contains (pos))
        {
            double distanceFromStart, distanceFromEnd;
            getDistancesFromEnds (getPosition().toFloat() + pos, distanceFromStart, distanceFromEnd);

            // avoid clicking the connector when over a pin
            return distanceFromStart > 7.0 && distanceFromEnd > 7.0;
        }

        return false;
    }

    void mouseDown (const MouseEvent&) override
    {
        dragging = false;
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging)
        {
            panel.dragConnector (e);
        }
        else if (e.mouseWasDraggedSinceMouseDown())
        {
            dragging = true;

            auto conn = connection;
            double distanceFromStart, distanceFromEnd;
            getDistancesFromEnds (getPosition().toFloat() + e.position, distanceFromStart, distanceFromEnd);
            const bool isNearerSource = (distanceFromStart < distanceFromEnd);

            AudioProcessorGraph::NodeAndChannel dummy { {}, 0 };

            panel.beginConnectorDrag (isNearerSource ? dummy : conn.source,
                                      isNearerSource ? conn.destination : dummy,
                                      e);

            graph.graph.removeConnection (conn);
        }
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (dragging)
            panel.endDraggingConnector (e);
    }

    void resized() override
    {
        Point<float> p1, p2;
        getPoints (p1, p2);

        lastInputPos = p1;
        lastOutputPos = p2;

        p1 -= getPosition().toFloat();
        p2 -= getPosition().toFloat();

        const auto origin = getPosition().toFloat();
        const auto route = getRoute();
        const auto s1 = route.spineStart - origin, s2 = route.spineEnd - origin;
        const auto c1 = route.control1 - origin, c2 = route.control2 - origin;

        // Only the first wire of a bundle draws the spine, so that it isn't drawn twice
        Path spine;

        if (! route.bundled || bundleBefore == 0)
        {
            spine.startNewSubPath (s1);
            spine.cubicTo (c1, c2, s2);
        }

        Path forks;

        if (route.bundled)
        {
            const auto bend = route.forkLength * 0.5f;

            forks.startNewSubPath (p1);
            forks.cubicTo (p1.translated (0.0f, bend), s1.translated (0.0f, -bend), s1);
            forks.startNewSubPath (s2);
            forks.cubicTo (s2.translated (0.0f, bend), p2.translated (0.0f, -bend), p2);
        }

        Path centreLine (forks);
        centreLine.addPath (spine);

        PathStrokeType wideStroke (8.0f);
        wideStroke.createStrokedPath (hitPath, centreLine);

        PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (linePath, forks);

        Path strokedSpine;
        // Thicker with each channel, so a bundle can't be taken for a mono wire
        const auto spineWidth = route.bundled ? jmin (6.0f, 2.0f + (float) (1 + bundleBefore + bundleAfter)) : 2.0f;

        PathStrokeType (spineWidth, PathStrokeType::curved, PathStrokeType::rounded)
            .createStrokedPath (strokedSpine, spine);

        linePath.addPath (strokedSpine);
        linePath.setUsingNonZeroWinding (true);

        // Flow is top to bottom, so only a wire clearly going against it needs an arrow
        if (p2.y < p1.y - 40.0f)
        {
            const auto middle = (p1 + (c1 + c2) * 3.0f + p2) / 8.0f;
            const auto direction = (p2 + c2) - (p1 + c1);

            Path arrow;
            arrow.addTriangle (-4.0f, 5.0f, -4.0f, -5.0f, 4.0f, 0.0f);
            arrow.applyTransform (AffineTransform::rotation (std::atan2 (direction.y, direction.x))
                                                  .translated (middle));

            linePath.addPath (arrow);
        }
    }

    void getDistancesFromEnds (Point<float> p, double& distanceFromStart, double& distanceFromEnd) const
    {
        Point<float> p1, p2;
        getPoints (p1, p2);

        distanceFromStart = p1.getDistanceFrom (p);
        distanceFromEnd   = p2.getDistanceFrom (p);
    }

    GraphEditorPanel& panel;
    PluginGraph& graph;
    AudioProcessorGraph::Connection connection { { {}, 0 }, { {}, 0 } };
    Point<float> lastInputPos, lastOutputPos;
    Path linePath, hitPath;
    Colour colour = Curve::Colours::audioWire;
    int bundleBefore = 0, bundleAfter = 0;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectorComponent)
};


//==============================================================================
/*  Beside the menu: the plug-ins to add, in a list with a search field. */
class GraphEditorPanel::AddButton final : public Button
{
public:
    AddButton() : Button ("AddButton") { setWantsKeyboardFocus (false); }

    void paintButton (Graphics& g, bool highlighted, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

        if (highlighted || down)
        {
            g.setColour (Colours::white.withAlpha (down ? 0.22f : 0.12f));
            g.fillRoundedRectangle (bounds, 4.0f);
        }

        g.setColour (Colours::white.withAlpha (highlighted ? 0.95f : 0.65f));
        const auto c = bounds.getCentre();
        g.fillRoundedRectangle (c.x - 7.0f, c.y - 1.0f, 14.0f, 2.0f, 1.0f);
        g.fillRoundedRectangle (c.x - 1.0f, c.y - 7.0f, 2.0f, 14.0f, 1.0f);
    }
};

//==============================================================================
/*  The add menu's plug-ins in one list to type into: every word typed is found in a plug-in's
    name or the menu it's under. Up and Down move through the list; Return adds the one selected,
    as a click does; Escape closes it.
*/
class GraphEditorPanel::PluginPicker final : public Component,
                                             private ListBoxModel,
                                             private KeyListener
{
public:
    PluginPicker (const PopupMenu& menuToList, std::function<void (int)> chosen)
        : onChosen (std::move (chosen))
    {
        collect (menuToList, {}, entries);

        search.setTextToShowWhenEmpty ("Search plug-ins", Curve::Colours::dimText);
        search.setFont (FontOptions (14.0f));
        search.setIndents (6, 4);
        search.onTextChange = [this] { refilter(); };
        search.onReturnKey = [this] { choose (list.getSelectedRow()); };
        search.onEscapeKey = [this] { close(); };
        search.addKeyListener (this);
        addAndMakeVisible (search);

        list.setModel (this);
        list.setRowHeight (22);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        list.setColour (ListBox::outlineColourId, Colours::transparentBlack);
        addAndMakeVisible (list);

        refilter();
        setSize (400, 440);

        // Ready to type into once it's on the screen
        MessageManager::callAsync ([safe = SafePointer<PluginPicker> (this)]
        {
            if (safe != nullptr)
                safe->search.grabKeyboardFocus();
        });
    }

    ~PluginPicker() override
    {
        search.removeKeyListener (this);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8);
        search.setBounds (area.removeFromTop (26));
        area.removeFromTop (6);
        list.setBounds (area);
    }

    void paint (Graphics& g) override
    {
        if (shown.empty())
        {
            g.setColour (Curve::Colours::dimText);
            g.setFont (FontOptions (13.0f));
            g.drawText ("No plug-ins match", list.getBounds().removeFromTop (40), Justification::centred);
        }
    }

    void visibilityChanged() override
    {
        if (isShowing())
            search.grabKeyboardFocus();
    }

private:
    struct Entry
    {
        String name, path;   // The item's text, and the menus and heading it's under
        int menuID = 0;
    };

    std::vector<Entry> entries;
    std::vector<size_t> shown;   // Indexes into entries, in the order listed
    std::function<void (int)> onChosen;
    TextEditor search;
    ListBox list;

    /** Every item that can be chosen, in the menu's order, with where it is in the menu. */
    static void collect (const PopupMenu& menu, const String& path, std::vector<Entry>& out)
    {
        const String arrow (CharPointer_UTF8 (" \xe2\x80\xba "));
        String heading;

        for (PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            const auto& item = it.getItem();

            if (item.isSectionHeader)
            {
                heading = item.text;
                continue;
            }

            if (item.isSeparator)
            {
                heading = {};
                continue;
            }

            const auto where = heading.isEmpty() ? path : path.isEmpty() ? heading : path + arrow + heading;

            if (item.subMenu != nullptr)
                collect (*item.subMenu, where.isEmpty() ? item.text : where + arrow + item.text, out);
            else if (item.itemID != 0 && item.isEnabled)
                out.push_back ({ item.text, where, item.itemID });
        }
    }

    void refilter()
    {
        const auto words = StringArray::fromTokens (search.getText().trim(), false);

        // Those whose names start with what's typed first, then those it's all in the name of
        std::vector<std::pair<int, size_t>> ranked;

        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& e = entries[i];
            const auto all = e.name + " " + e.path;
            bool matches = true, allInName = true;

            for (const auto& w : words)
            {
                if (! all.containsIgnoreCase (w))
                {
                    matches = false;
                    break;
                }

                allInName = allInName && e.name.containsIgnoreCase (w);
            }

            if (! matches)
                continue;

            const int rank = words.isEmpty() ? 0
                           : allInName && e.name.startsWithIgnoreCase (words[0]) ? 0
                           : allInName ? 1 : 2;
            ranked.push_back ({ rank, i });
        }

        std::stable_sort (ranked.begin(), ranked.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });

        shown.clear();

        for (const auto& r : ranked)
            shown.push_back (r.second);

        list.updateContent();
        list.repaint();

        if (! shown.empty())
            list.selectRow (0);

        repaint();
    }

    int getNumRows() override   { return (int) shown.size(); }

    void paintListBoxItem (int row, Graphics& g, int width, int height, bool selected) override
    {
        if (! isPositiveAndBelow (row, (int) shown.size()))
            return;

        const auto& e = entries[shown[(size_t) row]];

        if (selected)
        {
            g.setColour (Curve::Colours::accent.withAlpha (0.35f));
            g.fillRoundedRectangle (Rectangle<float> ((float) width, (float) height).reduced (1.0f), 3.0f);
        }

        auto r = Rectangle<int> (width, height).reduced (6, 0);

        g.setColour (Curve::Colours::dimText);
        g.setFont (FontOptions (11.0f));
        g.drawText (e.path, r.removeFromRight (r.getWidth() * 9 / 20), Justification::centredRight, true);

        g.setColour (Curve::Colours::text);
        g.setFont (FontOptions (13.0f));
        g.drawText (e.name, r.withTrimmedRight (8), Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const MouseEvent&) override
    {
        choose (row);
    }

    // The search field's keys, as its listener
    using Component::keyPressed;

    bool keyPressed (const KeyPress& key, Component*) override
    {
        const int count = (int) shown.size();
        const int page = jmax (1, list.getHeight() / list.getRowHeight() - 1);
        int row = list.getSelectedRow();

        if (key == KeyPress::upKey)             row -= 1;
        else if (key == KeyPress::downKey)      row += 1;
        else if (key == KeyPress::pageUpKey)    row -= page;
        else if (key == KeyPress::pageDownKey)  row += page;
        else return false;

        if (count > 0)
            list.selectRow (jlimit (0, count - 1, row));

        return true;
    }

    void choose (int row)
    {
        if (shown.empty())
            return;

        if (! isPositiveAndBelow (row, (int) shown.size()))
            row = 0;

        const auto menuID = entries[shown[(size_t) row]].menuID;
        const auto callback = onChosen;
        close();

        if (callback != nullptr)
            callback (menuID);
    }

    void close()
    {
        if (auto* box = findParentComponentOfClass<CallOutBox>())
            box->dismiss();
    }
};

//==============================================================================
class GraphEditorPanel::BurgerButton final : public Button
{
public:
    BurgerButton() : Button ("BurgerButton") {}

    void paintButton (Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.0f);

        if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
        {
            g.setColour (Colours::white.withAlpha (shouldDrawButtonAsDown ? 0.22f : 0.12f));
            g.fillRoundedRectangle (bounds, 4.0f);
        }

        g.setColour (Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.95f : 0.65f));

        const float lineW = 14.0f;
        const float lineH = 2.0f;
        const float x = bounds.getCentreX() - lineW * 0.5f;
        const float cy = bounds.getCentreY();
        const float spacing = 4.0f;

        g.fillRoundedRectangle (x, cy - spacing - lineH * 0.5f, lineW, lineH, 1.0f);
        g.fillRoundedRectangle (x, cy - lineH * 0.5f, lineW, lineH, 1.0f);
        g.fillRoundedRectangle (x, cy + spacing - lineH * 0.5f, lineW, lineH, 1.0f);
    }
};

//==============================================================================
/*  Beside the menu: locking the plug-in windows' positions, which is done often while laying them
    out, so it's to hand rather than only in the menu.
*/
class GraphEditorPanel::WindowTools final : public Component,
                                            private Timer
{
public:
    explicit WindowTools (PluginGraph& g) : graph (g)
    {
        // The preset's window layout, with a dot while the windows are other than it has them
        layoutButton.isOn = [] { return false; };
        layoutButton.drawGlyph = [this] (Graphics& gr, Rectangle<float> r, Colour c) { drawLayout (gr, r, c, showsChanged); };
        layoutButton.setTooltip ("Restore or save the plug-in window layout");
        layoutButton.onClick = [this] { showLayoutMenu(); };
        addAndMakeVisible (layoutButton);
        startTimer (500);

        lockButton.isOn = [this] { return graph.arePluginWindowsLocked(); };

        // With a dot while a new window's still free, for a click to lock too
        lockButton.drawGlyph = [this] (Graphics& gr, Rectangle<float> r, Colour c)
        {
            drawLock (gr, r, c, graph.arePluginWindowsLocked());

            if (graph.hasPluginWindowsLeftFree())
                drawDot (gr, r);
        };

        updateLockTooltip();
        lockButton.onClick = [this]
        {
            Curve::WindowLayoutPrompts::toggleLock (graph);
            update();
        };

        addAndMakeVisible (lockButton);
    }

    static constexpr int preferredWidth = 24 + 4 + 24;

    void resized() override
    {
        auto r = getLocalBounds();
        lockButton.setBounds (r.removeFromLeft (24));
        r.removeFromLeft (4);
        layoutButton.setBounds (r.removeFromLeft (24));
    }

    // The lock can change from the menus, and with the scene
    void update()
    {
        updateLockTooltip();
        lockButton.repaint();
        timerCallback();
    }

private:
    void updateLockTooltip()
    {
        lockButton.setTooltip (graph.hasPluginWindowsLeftFree() ? "Lock the new plug-in windows in place too"
                               : graph.isMaster()               ? "Lock the master's plug-in windows in place"
                                                                : "Lock this preset's plug-in windows in place");
    }

    // Windows move without telling the graph, so it's looked at now and then
    void timerCallback() override
    {
        const bool changed = graph.getFile().existsAsFile() && graph.windowsDifferFromLayout();

        if (changed != showsChanged)
        {
            showsChanged = changed;
            layoutButton.setTooltip (changed ? "Plug-in windows differ from the saved layout"
                                             : "Restore or save the plug-in window layout");
            layoutButton.repaint();
        }
    }

    void showLayoutMenu()
    {
        const auto file = graph.getFile();
        const bool isSaved = file.existsAsFile();
        const auto name = file.getFileNameWithoutExtension();

        PopupMenu m;
        m.addItem ("Restore Window Layout", isSaved, false, [this] { graph.restoreWindowLayout(); });
        m.addItem (isSaved ? "Save Window Layout to " + String::fromUTF8 ("\xe2\x80\x9c") + name + String::fromUTF8 ("\xe2\x80\x9d")
                           : String ("Save Window Layout (save the preset first)"),
                   isSaved, false, [this] { confirmSaveLayout(); });
        m.addSeparator();
        m.addItem ("Arrange Plug-in Windows", graph.getNumPluginWindows() > 0, false, [this] { graph.arrangePluginWindows(); });

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&layoutButton));
    }

    // It writes to the preset's file at once, so it asks first, saying what it saves and what it doesn't
    void confirmSaveLayout()
    {
        const auto quote = [] (const String& name) { return String::fromUTF8 ("\xe2\x80\x9c") + name + String::fromUTF8 ("\xe2\x80\x9d"); };
        const auto name = graph.getFile().getFileNameWithoutExtension();
        const auto isScene = graph.getSceneGroup().isNotEmpty();

        auto message = "Save the plug-in windows as they are now as the window layout of " + String (isScene ? "the scene " : "")
                     + quote (name) + "? This replaces its saved layout: which windows open with it, where, and how each is cropped "
                       "and kept on top.";

        if (isScene)
            message << " The other scenes keep their own layouts.";

        message << (graph.hasChangedSinceSaved() ? "\n\nOnly the windows are saved. Your other changes to the preset stay unsaved."
                                                 : "\n\nOnly the windows are saved.");

        auto options = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon, "Save Window Layout?",
                                                               message, "Save Window Layout", "Cancel", this);

        scopedAlert = AlertWindow::showScopedAsync (options, [safeThis = SafePointer<WindowTools> (this)] (int result)
        {
            if (result == 1 && safeThis != nullptr)
                safeThis->saveLayout();
        });
    }

    void saveLayout()
    {
        const auto name = graph.getFile().getFileNameWithoutExtension();
        const auto isScene = graph.getSceneGroup().isNotEmpty();
        const auto result = graph.saveWindowLayout();

        if (result.failed())
        {
            NativeMessageBox::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Couldn't Save Window Layout", result.getErrorMessage());
            return;
        }

        // Only the windows: anything else changed is still to be saved
        auto message = String ("Window layout saved to ") + (isScene ? "the scene " : "")
                     + String::fromUTF8 ("\xe2\x80\x9c") + name + String::fromUTF8 ("\xe2\x80\x9d") + ".";

        if (graph.hasChangedSinceSaved())
            message << " Other changes aren" << String::fromUTF8 ("\xe2\x80\x99") << "t saved.";

        if (auto* doc = findParentComponentOfClass<GraphDocumentComponent>())
            doc->showStatusMessage (message, 6000);

        timerCallback();
    }

    // Two windows, one in front of the other, and a dot at the top right if changed
    static void drawLayout (Graphics& g, Rectangle<float> r, Colour c, bool changed)
    {
        g.setColour (c);
        const auto back = Rectangle<float> (r.getX(), r.getY() + 1.0f, 9.0f, 7.0f);
        const auto front = Rectangle<float> (r.getX() + 4.0f, r.getY() + 5.5f, 10.0f, 8.0f);

        // The back one hidden behind the front one, whatever's behind the button
        {
            Graphics::ScopedSaveState state (g);
            g.excludeClipRegion (front.expanded (1.0f).getSmallestIntegerContainer());
            g.drawRoundedRectangle (back.reduced (0.6f), 1.2f, 1.2f);
        }

        g.drawRoundedRectangle (front.reduced (0.6f), 1.2f, 1.2f);
        g.fillRect (front.getX() + 0.6f, front.getY() + 0.6f, front.getWidth() - 1.2f, 2.0f);

        if (changed)
            drawDot (g, r);
    }

    static void drawDot (Graphics& g, Rectangle<float> r)
    {
        g.setColour (Curve::Colours::accent);
        g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getRight() + 1.0f, r.getY() }));
    }

    struct GlyphButton final : public Button
    {
        std::function<void (Graphics&, Rectangle<float>, Colour)> drawGlyph;
        std::function<bool()> isOn;

        GlyphButton() : Button ({}) { setWantsKeyboardFocus (false); }

        void paintButton (Graphics& g, bool highlighted, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = isOn != nullptr && isOn();

            if (highlighted || down)
            {
                g.setColour (Colours::white.withAlpha (down ? 0.22f : 0.12f));
                g.fillRoundedRectangle (bounds, 4.0f);
            }

            const auto colour = on ? Curve::Colours::accent
                                   : Colours::white.withAlpha (! isEnabled() ? 0.25f : highlighted ? 0.95f : 0.65f);
            drawGlyph (g, bounds.withSizeKeepingCentre (14.0f, 14.0f), colour);
        }
    };

    static void drawLock (Graphics& g, Rectangle<float> r, Colour c, bool closed)
    {
        // A body no wider than a padlock's, whatever room it's given, so it isn't stretched
        auto body = r.removeFromBottom (8.0f);
        body = body.withSizeKeepingCentre (jmin (body.getWidth(), 10.0f), body.getHeight());
        g.setColour (c);
        g.fillRoundedRectangle (body, 1.5f);

        // The shackle, open to the right when unlocked
        Path shackle;
        const auto w = body.getWidth() - 5.0f;
        const auto x = body.getX() + 2.5f + (closed ? 0.0f : 2.5f);
        shackle.startNewSubPath (x, body.getY());
        shackle.lineTo (x, r.getY() + 3.0f);
        shackle.addCentredArc (x + w * 0.5f, r.getY() + 3.0f, w * 0.5f, 3.0f, 0.0f,
                               -MathConstants<float>::halfPi, MathConstants<float>::halfPi);
        shackle.lineTo (x + w, closed ? body.getY() : r.getY() + 4.5f);
        g.strokePath (shackle, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    PluginGraph& graph;

    GlyphButton lockButton, layoutButton;
    bool showsChanged = false;
    ScopedMessageBox scopedAlert;
};

//==============================================================================
GraphEditorPanel::GraphEditorPanel (PluginGraph& g)  : graph (g)
{
    // The nodes' loads, while they're shown
    loadRefresh.startTimer (250);

    burgerButton = std::make_unique<BurgerButton>();
    burgerButton->onClick = [this]
    {
        // The master's own menu: its presets, and back to the preset
        if (auto* mw = findParentComponentOfClass<MainHostWindow>())
        {
            if (graph.isMaster())
                mw->showMasterMenu (burgerButton.get());
            else
                mw->showAppMenu (burgerButton.get());
        }
    };
    addAndMakeVisible (burgerButton.get());

    addButton = std::make_unique<AddButton>();
    addButton->setTooltip ("Add a plug-in");
    addButton->onClick = [this] { showPluginPicker (addButton->getScreenBounds(), std::nullopt); };
    addAndMakeVisible (addButton.get());

    windowTools = std::make_unique<WindowTools> (graph);
    addAndMakeVisible (windowTools.get());

    outputStrip = std::make_unique<CurveControls::OutputStrip>();
    addAndMakeVisible (outputStrip.get());

    if (graph.isMaster())
    {
        backButton = std::make_unique<TextButton> (String::fromUTF8 ("\xe2\x80\xb9 Preset"));
        backButton->setTooltip ("Back to the preset's graph (Esc)");
        backButton->onClick = [this]
        {
            if (auto* doc = findParentComponentOfClass<GraphDocumentComponent>())
                doc->showMaster (false);
        };
        addAndMakeVisible (backButton.get());

        masterTitle.setFont (FontOptions (13.0f, Font::bold));
        masterTitle.setColour (Label::textColourId, Curve::Colours::accent);
        masterTitle.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (masterTitle);
        updateMasterTitle();
    }
    else
    {
        transportStrip = std::make_unique<CurveControls::TransportStrip> (graph, [this] { return midiEngine; });
        addAndMakeVisible (transportStrip.get());
    }

    graph.addChangeListener (this);
    setOpaque (true);
    setWantsKeyboardFocus (graph.isMaster());

    addMouseListener (&hoverTracker, true);
}

GraphEditorPanel::~GraphEditorPanel()
{
    removeMouseListener (&hoverTracker);
    graph.removeChangeListener (this);
    if (pluginPicker != nullptr)
        pluginPicker->dismiss();

    burgerButton = nullptr;
    addButton = nullptr;
    windowTools = nullptr;
    outputStrip = nullptr;
    transportStrip = nullptr;
    backButton = nullptr;
    draggingConnector = nullptr;
    nodes.clear();
    connectors.clear();
}

void GraphEditorPanel::paint (Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (ResizableWindow::backgroundColourId));

    // The grid the nodes snap to: faint, and clearer while dragging a node. A cached tile at
    // device resolution, as this redraws throughout a drag
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto tileSize = roundToInt ((float) graphGridSize * scale);

    if (gridTile.getWidth() != tileSize || gridTileForDragging != draggingNode)
    {
        gridTile = Image (Image::ARGB, tileSize, tileSize, true);
        gridTileForDragging = draggingNode;
        Graphics tile (gridTile);
        tile.setColour (Colours::white.withAlpha (draggingNode ? 0.16f : 0.06f));
        tile.fillEllipse (gridTile.getBounds().toFloat().withSizeKeepingCentre (2.0f * scale, 2.0f * scale));
    }

    // The dot is mid-tile, so move it onto the grid's intersections
    const auto halfGrid = (float) graphGridSize * 0.5f;

    g.setFillType (FillType (gridTile, AffineTransform::scale (1.0f / scale).translated (halfGrid, halfGrid)));
    g.fillRect (getLocalBounds());
}

void GraphEditorPanel::paintOverChildren (Graphics& g)
{
    // A mode, which Esc finishes: MIDI Learn, or editing a window's crop
    if ((midiEngine != nullptr && midiEngine->isLearning()) || graph.getWindowCropEditingNode() != AudioProcessorGraph::NodeID())
    {
        g.setColour (Curve::Colours::accent);
        g.drawRect (getLocalBounds().toFloat(), 2.0f);
    }
}

bool GraphEditorPanel::keyPressed (const KeyPress& key)
{
    if (const auto cropping = graph.getWindowCropEditingNode();
        cropping != AudioProcessorGraph::NodeID() && (key == KeyPress::escapeKey || key == KeyPress::returnKey))
    {
        graph.setWindowCropEditing (cropping, false);
        return true;
    }

    const bool learning = midiEngine != nullptr && midiEngine->isLearning();

    // The master's editor: Esc goes back to the preset's
    if (! learning && graph.isMaster() && key == KeyPress::escapeKey)
    {
        if (auto* doc = findParentComponentOfClass<GraphDocumentComponent>())
            doc->showMaster (false);

        return true;
    }

    if (! learning)
        return false;

    if (key == KeyPress::escapeKey)
    {
        midiEngine->setLearning (false);
        return true;
    }

    if (key == KeyPress::deleteKey || key == KeyPress::backspaceKey)
    {
        midiEngine->removeMappingForLearnTarget();
        return true;
    }

    return false;
}

void GraphEditorPanel::cropStateChanged()
{
    // Takes Esc, to finish
    setWantsKeyboardFocus (graph.isMaster() || (midiEngine != nullptr && midiEngine->isLearning()) || graph.getWindowCropEditingNode() != AudioProcessorGraph::NodeID());
    updateComponents();
    repaint();
}

void GraphEditorPanel::midiLearnStateChanged()
{
    const bool learning = midiEngine != nullptr && midiEngine->isLearning();

    // Takes Esc and Delete while learning, or editing a crop
    setWantsKeyboardFocus (graph.isMaster() || learning || graph.getWindowCropEditingNode() != AudioProcessorGraph::NodeID());

    if (learning && isShowing())
        grabKeyboardFocus();

    updateComponents();
    repaint();

    // Its MIDI Learn highlight
    if (transportStrip != nullptr)
        transportStrip->repaint();
}

void GraphEditorPanel::mouseDown (const MouseEvent& e)
{
    if (e.source.isTouch())
    {
        originalTouchPos = e.position.toInt();
        startTimer (750);
    }
    else if (e.mods.isPopupMenu())
    {
        showPopupMenu (e.position.toInt());
    }
}

void GraphEditorPanel::mouseUp (const MouseEvent& e)
{
    if (e.source.isTouch())
    {
        stopTimer();
        callAfterDelay (250, []() { PopupMenu::dismissAllActiveMenus(); });
    }
}

void GraphEditorPanel::mouseDrag (const MouseEvent& e)
{
    if (e.source.isTouch() && e.getDistanceFromDragStart() > 5)
        stopTimer();
}

void GraphEditorPanel::createNewPlugin (const PluginDescriptionAndPreference& desc, Point<int> position)
{
    // Master only in a preset, From Preset only in a master preset, and one of it; no Audio
    // Input in a master preset
    if (desc.pluginDescription.pluginFormatName == "Internal")
    {
        if (! graph.allowsNode (desc.pluginDescription.name))
            return;

        if (PluginGraph::isMasterBusNodeName (desc.pluginDescription.name) && graph.findMasterBusNode() != nullptr)
            return;
    }

    // A preset has at most one of each tool: asked for again, it's the one there is, in front
    if (desc.pluginDescription.pluginFormatName == "Internal" && PluginGraph::isToolName (desc.pluginDescription.name))
    {
        if (auto* existing = graph.findTool (desc.pluginDescription.name))
        {
            if (auto* window = graph.getOrCreateWindowFor (existing, PluginWindow::Type::normal))
                window->toFront (true);

            return;
        }
    }

    const double w = getWidth() > 0 ? (double) getWidth() : 800.0;
    const double h = getHeight() > 0 ? (double) getHeight() : 600.0;
    graph.addPlugin (desc, { jlimit (0.0, 1.0, (double) position.x / w),
                             jlimit (0.0, 1.0, (double) position.y / h) });
}

GraphEditorPanel::PluginComponent* GraphEditorPanel::getComponentForPlugin (AudioProcessorGraph::NodeID nodeID) const
{
    for (auto* fc : nodes)
       if (fc->pluginID == nodeID)
            return fc;

    return nullptr;
}

AudioProcessorGraph::Node::Ptr GraphEditorPanel::getNodeAt (Point<int> pos) const
{
    for (auto* fc : nodes)
    {
        if (fc != nullptr && fc->getBounds().contains (pos))
            return graph.graph.getNodeForId (fc->pluginID);
    }

    return nullptr;
}

GraphEditorPanel::ConnectorComponent* GraphEditorPanel::getComponentForConnection (const AudioProcessorGraph::Connection& conn) const
{
    for (auto* cc : connectors)
        if (cc->connection == conn)
            return cc;

    return nullptr;
}

GraphEditorPanel::PinComponent* GraphEditorPanel::findPinAt (Point<float> pos) const
{
    for (auto* fc : nodes)
    {
        auto* comp = fc->getComponentAt (pos.toInt() - fc->getPosition());

        if (auto* pin = dynamic_cast<PinComponent*> (comp))
            return pin;
    }

    return nullptr;
}

void GraphEditorPanel::resized()
{
    if (burgerButton != nullptr)
        burgerButton->setBounds (10, 8, 24, 24);

    if (addButton != nullptr)
        addButton->setBounds (42, 8, 24, 24);

    if (windowTools != nullptr)
        windowTools->setBounds (74, 8, WindowTools::preferredWidth, 24);

    // The tempo and transport, then the output, as the Transport tool's window has them: the
    // output at the right, in whatever room there is beside the menu, lock and transport
    constexpr int transportWidth = 170 + CurveControls::TransportStrip::signatureWidth + 6, gap = 16;
    const auto outputRight = getWidth() - 10;
    const auto outputWidth = jmin (3 * CurveControls::OutputStrip::switchWidth + 8 + CurveControls::OutputStrip::volumeWidth,
                                   outputRight - transportWidth - gap - 140);

    if (outputStrip != nullptr)
        outputStrip->setBounds (outputRight - outputWidth, 8, jmax (0, outputWidth), 24);

    if (transportStrip != nullptr)
        transportStrip->setBounds (outputRight - jmax (0, outputWidth) - gap - transportWidth, 8, transportWidth, 24);

    if (backButton != nullptr)
    {
        const auto left = 74 + WindowTools::preferredWidth + 12;
        backButton->setBounds (left, 8, 72, 24);
        masterTitle.setBounds (left + 80, 8, jmax (0, outputRight - jmax (0, outputWidth) - gap - left - 80), 24);
    }

    matchEditorSizeToPanel();
    updateComponents();
}

void GraphEditorPanel::matchEditorSizeToPanel()
{
    // The nodes stay where they are, so a larger window has room for more rather than spreading
    // them out. The size their positions are now fractions of is saved with the preset
    if (getWidth() > 0 && getHeight() > 0)
    {
        graph.keepNodePositionsForEditorSize ({ getWidth(), getHeight() });
        graph.setEditorSize ({ getWidth(), getHeight() });
    }
}

void GraphEditorPanel::updateMasterTitle()
{
    if (! graph.isMaster())
        return;

    const auto file = graph.getFile();
    String title ("Master: ");
    title << (file.existsAsFile() ? file.getFileNameWithoutExtension() : String ("Untitled"));

    if (graph.hasChangedSinceSaved() && ! graph.hasOnlyDefaultNodes())
        title << String::fromUTF8 ("  \xe2\x80\xa2 Modified");

    masterTitle.setText (title, dontSendNotification);
}

void GraphEditorPanel::changeListenerCallback (ChangeBroadcaster*)
{
    updateMasterTitle();

    // Another preset loaded: the size its graph was laid out at, if this graph is the one shown
    // (the window is the other's while it's hidden, e.g. a master preset loaded from the menu bar)
    if (graph.getGraphGeneration() != editorSizeGeneration)
    {
        if (isVisible())
            applyPresetEditorSize();
        else
            editorSizeGeneration = graph.getGraphGeneration();

        // Where the window couldn't be resized (full screen, hidden, or at its limits), the nodes
        // are kept at this panel's size, as a resize would; showing it again may not resize it
        matchEditorSizeToPanel();
    }

    updateComponents();
}

void GraphEditorPanel::applyPresetEditorSize()
{
    editorSizeGeneration = graph.getGraphGeneration();

    // A preset without one leaves it as the editor has it
    if (const auto size = graph.getEditorSize(); size.x > 0 && size.y > 0)
        resizeWindowForPanelSize (size);
}

void GraphEditorPanel::resizeWindowForPanelSize (Point<int> size)
{
    auto* window = dynamic_cast<ResizableWindow*> (getTopLevelComponent());

    if (window == nullptr || window->isFullScreen() || window->isMinimised()
        || getWidth() <= 0 || getHeight() <= 0 || size == Point<int> (getWidth(), getHeight()))
        return;

    // The window around this panel: its title bar, and the status bar, and an update banner
    auto bounds = window->getBounds();
    bounds.setSize (bounds.getWidth() + size.x - getWidth(), bounds.getHeight() + size.y - getHeight());

    if (auto* constrainer = window->getConstrainer())
        bounds.setSize (jlimit (constrainer->getMinimumWidth(), constrainer->getMaximumWidth(), bounds.getWidth()),
                        jlimit (constrainer->getMinimumHeight(), constrainer->getMaximumHeight(), bounds.getHeight()));

    // Growing from the top left, but kept on the display it's on
    if (auto* display = Desktop::getInstance().getDisplays().getDisplayForRect (window->getBounds()))
        bounds = bounds.constrainedWithin (display->userBounds.toNearestInt());

    window->setBounds (bounds);
}

void GraphEditorPanel::updateComponents()
{
    // A preset load can reuse a node ID for a different processor, so rebuild those too
    for (int i = nodes.size(); --i >= 0;)
    {
        auto* comp = nodes.getUnchecked (i);
        auto* node = graph.graph.getNodeForId (comp->pluginID);

        if (node == nullptr || node->getProcessor() != comp->processorAtCreation)
        {
            // The node may be mid-drag, and its ID may come back as a different node
            setDraggingNode (false);
            layoutBeforeTidy.clear();

            if (comp->pluginID == hoveredNode)
                hoveredNode = {};

            nodes.remove (i);
        }
    }

    for (int i = connectors.size(); --i >= 0;)
    {
        if (! graph.graph.isConnected (connectors.getUnchecked (i)->connection))
        {
            if (connectors.getUnchecked (i) == hoveredConnector)
                hoveredConnector = nullptr;

            connectors.remove (i);
        }
    }

    // Room for the tools' strip, if the preset has tools, before the nodes are placed below it
    bool hasTools = false;

    for (auto* f : graph.graph.getNodes())
        if (auto* processor = f->getProcessor(); processor != nullptr && PluginGraph::isTool (*processor))
            hasTools = true;

    nodesTop = hasTools ? toolStripTop + PluginComponent::toolChipHeight + 10 : topBarBottom;

    for (auto* fc : nodes)
        fc->update();

    for (auto* f : graph.graph.getNodes())
    {
        if (getComponentForPlugin (f->nodeID) == nullptr)
        {
            auto* comp = nodes.add (new PluginComponent (*this, f->nodeID));
            addAndMakeVisible (comp);
            comp->update();
        }
    }

    // The tools along the top, in their order, outside the signal flow
    {
        int x = 10;

        for (const auto& name : PluginGraph::getToolNames())
            for (auto* comp : nodes)
                if (comp->isTool && comp->getProcessor() != nullptr && comp->getProcessor()->getName() == name)
                {
                    comp->setTopLeftPosition (x, toolStripTop);
                    x += comp->getWidth() + 8;
                }
    }

    // Above the nodes, which are added after them
    for (Component* c : { (Component*) burgerButton.get(), (Component*) addButton.get(), (Component*) windowTools.get(), (Component*) outputStrip.get(), (Component*) transportStrip.get(), (Component*) backButton.get(), (Component*) &masterTitle })
        if (c != nullptr)
            c->toFront (false);

    if (windowTools != nullptr)
        windowTools->update();

    // After creating nodes, so connectors see rebuilt nodes' pins
    for (auto* cc : connectors)
        cc->update();

    for (auto& c : graph.graph.getConnections())
    {
        if (getComponentForConnection (c) == nullptr)
        {
            auto* comp = connectors.add (new ConnectorComponent (*this));
            addAndMakeVisible (comp);

            // Behind the nodes, so that wires never cross a node's name
            comp->toBack();

            comp->setInput (c.source);
            comp->setOutput (c.destination);
        }
    }

    updateConnectorBundles();
    updateConnectorStyles();
}

bool GraphEditorPanel::isSameBus (AudioProcessorGraph::NodeID nodeID, bool isInput, int channelA, int channelB) const
{
    auto* node = graph.graph.getNodeForId (nodeID);

    if (node == nullptr || node->getProcessor() == nullptr)
        return false;

    int busA = 0, busB = 0;
    node->getProcessor()->getOffsetInBusBufferForAbsoluteChannelIndex (isInput, channelA, busA);
    node->getProcessor()->getOffsetInBusBufferForAbsoluteChannelIndex (isInput, channelB, busB);

    return busA == busB;
}

void GraphEditorPanel::updateConnectorBundles()
{
    for (auto* cc : connectors)
    {
        const auto countConnected = [this, cc] (int step)
        {
            int count = 0;

            if (cc->connection.source.isMIDI() || cc->connection.destination.isMIDI())
                return count;

            for (auto c = cc->connection;; ++count)
            {
                c.source.channelIndex += step;
                c.destination.channelIndex += step;

                // Separate buses stay separate wires, e.g. a main input and a sidechain
                if (! graph.graph.isConnected (c)
                    || ! isSameBus (c.source.nodeID, false, cc->connection.source.channelIndex, c.source.channelIndex)
                    || ! isSameBus (c.destination.nodeID, true, cc->connection.destination.channelIndex, c.destination.channelIndex))
                    return count;
            }
        };

        cc->setBundle (countConnected (-1), countConnected (1));
    }
}

void GraphEditorPanel::updateConnectorsForNode (AudioProcessorGraph::NodeID nodeID)
{
    for (auto* cc : connectors)
        if (cc->connection.source.nodeID == nodeID || cc->connection.destination.nodeID == nodeID)
            cc->update();
}

void GraphEditorPanel::updateConnectorStyles()
{
    const auto isMeter = [this] (AudioProcessorGraph::NodeID nodeID)
    {
        auto* node = graph.graph.getNodeForId (nodeID);
        return node != nullptr && dynamic_cast<MeterNode*> (node->getProcessor()) != nullptr;
    };

    for (auto* cc : connectors)
    {
        const auto& c = cc->connection;
        const bool touchesHoveredNode = hoveredNode != AudioProcessorGraph::NodeID()
                                     && (c.source.nodeID == hoveredNode || c.destination.nodeID == hoveredNode);

        auto colour = cc->getBaseColour();

        // A meter only taps the signal, so its wires recede from the signal path
        if (isMeter (c.destination.nodeID))
            colour = colour.withMultipliedAlpha (0.4f);

        if (touchesHoveredNode || (hoveredConnector != nullptr && cc->sharesBundleWith (*hoveredConnector)))
            colour = Curve::Colours::accent;
        else if (hoveredNode != AudioProcessorGraph::NodeID())
            colour = colour.withMultipliedAlpha (0.45f);

        cc->setStyle (colour);
    }
}

void GraphEditorPanel::setHoverTarget (Component* target)
{
    AudioProcessorGraph::NodeID newNode;
    ConnectorComponent* newConnector = nullptr;

    if (target != nullptr)
    {
        if (auto* connector = dynamic_cast<ConnectorComponent*> (target))
            newConnector = connector != draggingConnector.get() ? connector : nullptr;
        else if (auto* node = dynamic_cast<PluginComponent*> (target))
            newNode = node->pluginID;
        else if (auto* parent = target->findParentComponentOfClass<PluginComponent>())
            newNode = parent->pluginID;
    }

    if (newNode != hoveredNode || newConnector != hoveredConnector)
    {
        if (newNode != hoveredNode)
        {
            if (auto* old = getComponentForPlugin (hoveredNode))
                old->setHovered (false);

            if (auto* now = getComponentForPlugin (newNode))
                now->setHovered (true);
        }

        hoveredNode = newNode;
        hoveredConnector = newConnector;
        updateConnectorStyles();
    }
}

void GraphEditorPanel::setDraggingNode (bool isDragging)
{
    if (draggingNode != isDragging)
    {
        draggingNode = isDragging;

        // The layout has moved on from the one that undo would restore
        if (isDragging)
            layoutBeforeTidy.clear();

        repaint();
    }
}

void GraphEditorPanel::tidyLayout()
{
    // Every node in the graph needs a component, for its size
    updateComponents();

    if (getWidth() <= 0 || getHeight() <= 0 || nodes.isEmpty())
        return;

    std::vector<Curve::GraphLayout::NodeInfo> infos;
    std::vector<AudioProcessorGraph::NodeID> ids;

    for (auto* comp : nodes)
    {
        // In their own strip
        if (comp->isTool)
            continue;

        auto* io = dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (comp->getProcessor());

        infos.push_back ({ comp->getWidth(), comp->getHeight(), io != nullptr && ! io->isInput(), graphPinInset });
        ids.push_back (comp->pluginID);
    }

    const auto indexOf = [&ids] (AudioProcessorGraph::NodeID nodeID)
    {
        return (int) std::distance (ids.begin(), std::find (ids.begin(), ids.end(), nodeID));
    };

    std::vector<Curve::GraphLayout::Edge> edges;

    for (auto& c : graph.graph.getConnections())
        edges.emplace_back (indexOf (c.source.nodeID), indexOf (c.destination.nodeID));

    Curve::GraphLayout::Options options;
    options.nodeGap = graphGridSize;

    // The window fits the graph, larger or smaller, as nothing can zoom it: the area it needs with
    // its rows as far apart as they go, below the top bar and the tools, with a grid square's room
    // around it, and at least as wide as the tools' strip
    options.areaWidth = getWidth();
    options.areaHeight = 100000;

    Curve::GraphLayout::Extent required;
    Curve::GraphLayout::arrange (infos, edges, options, &required);

    int toolsRight = 0;

    for (auto* comp : nodes)
        if (comp->isTool)
            toolsRight = jmax (toolsRight, comp->getRight() + 10);

    const auto windowBefore = getTopLevelComponent() != nullptr ? getTopLevelComponent()->getBounds() : Rectangle<int>();

    resizeWindowForPanelSize ({ jmax (required.width + 2 * graphGridSize, toolsRight),
                                nodesTop + required.height + 2 * graphGridSize });

    windowBeforeTidy = getTopLevelComponent() != nullptr && getTopLevelComponent()->getBounds() != windowBefore
                         ? windowBefore : Rectangle<int>();

    // Below the top bar and the tools, which the nodes are kept below anyway
    options.areaWidth = getWidth();
    options.areaHeight = jmax (1, getHeight() - nodesTop);

    const auto centres = Curve::GraphLayout::arrange (infos, edges, options);

    layoutBeforeTidy.clear();

    for (size_t i = 0; i < ids.size(); ++i)
    {
        layoutBeforeTidy.push_back ({ ids[i], graph.getNodePosition (ids[i]), graph.isNodePositionFree (ids[i]) });
        graph.setNodePosition (ids[i], { centres[i].x / getWidth(), (centres[i].y + nodesTop) / getHeight() });
        graph.setNodePositionFree (ids[i], false);
    }

    graph.setChangedFlag (true);
    updateComponents();
}

void GraphEditorPanel::undoTidyLayout()
{
    if (auto* window = getTopLevelComponent(); window != nullptr && ! windowBeforeTidy.isEmpty())
        window->setBounds (windowBeforeTidy);

    for (const auto& saved : layoutBeforeTidy)
    {
        graph.setNodePosition (saved.nodeID, saved.position);
        graph.setNodePositionFree (saved.nodeID, saved.isFree);
    }

    layoutBeforeTidy.clear();
    graph.setChangedFlag (true);
    updateComponents();
}

void GraphEditorPanel::setAudioProblem (const AudioProblems::Problem& problem)
{
    if (problem == audioProblem)
        return;

    audioProblem = problem;

    for (auto* node : nodes)
        node->audioProblemChanged();
}

void GraphEditorPanel::refreshLoads()
{
    const auto shown = Curve::MultiCore::isLoadShown();

    if (shown || wasShowingLoad)
        for (auto* node : nodes)
            node->refreshLoad (shown);

    wasShowingLoad = shown;
}

void GraphEditorPanel::showPopupMenu (Point<int> localMousePos)
{
    menu.reset (new PopupMenu);

    if (auto* mainWindow = findParentComponentOfClass<MainHostWindow>())
    {
        menu->addItem ("Search Plug-ins...", [this, localMousePos]
        {
            showPluginPicker (Rectangle<int> (1, 1).withPosition (localPointToGlobal (localMousePos)), localMousePos);
        });
        menu->addSeparator();

        mainWindow->addPluginsToMenu (*menu);

        menu->addSeparator();
        menu->addItem ("Tidy Up Layout", ! nodes.isEmpty(), false, [this] { tidyLayout(); });

        if (! layoutBeforeTidy.empty())
            menu->addItem ("Undo Tidy Up", [this] { undoTidyLayout(); });

        // For diagnosing: each node's load, and the preset's in the status bar
        menu->addItem ("Show Processing Load", true, Curve::MultiCore::isLoadShown(), []
        {
            Curve::MultiCore::setLoadShown (! Curve::MultiCore::isLoadShown());
        });

        menu->showMenuAsync (PopupMenu::Options{}.withTargetScreenArea (Rectangle<int>{}.withPosition (localPointToGlobal (localMousePos)))
                                                 .withDeletionCheck (*this),
                             ModalCallbackFunction::create ([safeThis = SafePointer<GraphEditorPanel> (this), localMousePos] (int r)
                             {
                                 if (safeThis != nullptr)
                                     safeThis->addFromMenuID (r, localMousePos);
                             }));
    }
}

void GraphEditorPanel::addFromMenuID (int menuID, Point<int> position)
{
    if (menuID == 0)
        return;

    if (auto* mainWin = findParentComponentOfClass<MainHostWindow>())
    {
        if (menuID == MainHostWindow::onlineCalibrationCreateMenuID)
            mainWin->showOnlineCalibrationDialogForCreation (position);
        else if (menuID == MainHostWindow::importCalibrationCreateMenuID)
            mainWin->importCalibrationFileForCreation (position);
        else if (const auto chosen = mainWin->getChosenType (menuID))
            createNewPlugin (*chosen, position);
    }
}

void GraphEditorPanel::showPluginPicker (Rectangle<int> screenArea, std::optional<Point<int>> position)
{
    auto* mainWindow = findParentComponentOfClass<MainHostWindow>();

    if (mainWindow == nullptr || pluginPicker != nullptr)
        return;

    // The add menu's items, which the IDs chosen are looked up from as the menu's are
    PopupMenu items;
    mainWindow->addPluginsToMenu (items);

    auto picker = std::make_unique<PluginPicker> (items, [safe = SafePointer<GraphEditorPanel> (this), position] (int menuID)
    {
        if (safe != nullptr)
            safe->addFromMenuID (menuID, position.value_or (safe->findSpaceForNewNode()));
    });

    // On the desktop, as the list can be taller than the editor
    pluginPicker = &CallOutBox::launchAsynchronously (std::move (picker), screenArea, nullptr);
}

Point<int> GraphEditorPanel::findSpaceForNewNode() const
{
    // Room for a node's centre, a little in from the edges and below the top bar
    const auto area = getLocalBounds().withTrimmedTop (getNodesTop()).reduced (90, 40);

    if (area.isEmpty())
        return getLocalBounds().getCentre();

    const auto centre = area.getCentre();
    std::vector<Point<int>> spots;

    for (int y = area.getY(); y <= area.getBottom(); y += 30)
        for (int x = area.getX(); x <= area.getRight(); x += 40)
            spots.push_back ({ x, y });

    std::stable_sort (spots.begin(), spots.end(), [centre] (Point<int> a, Point<int> b)
    {
        return a.getDistanceSquaredFrom (centre) < b.getDistanceSquaredFrom (centre);
    });

    for (const auto spot : spots)
    {
        const auto room = Rectangle<int> (180, 90).withCentre (spot);

        if (std::none_of (nodes.begin(), nodes.end(), [&room] (const PluginComponent* n)
                          { return n != nullptr && n->isVisible() && n->getBounds().intersects (room); }))
            return spot;
    }

    return centre;
}

void GraphEditorPanel::beginConnectorDrag (AudioProcessorGraph::NodeAndChannel source,
                                           AudioProcessorGraph::NodeAndChannel dest,
                                           const MouseEvent& e)
{
    auto* c = dynamic_cast<ConnectorComponent*> (e.originalComponent);
    connectors.removeObject (c, false);
    draggingConnector.reset (c);

    if (draggingConnector == nullptr)
        draggingConnector.reset (new ConnectorComponent (*this));

    draggingConnector->setInput (source);
    draggingConnector->setOutput (dest);

    addAndMakeVisible (draggingConnector.get());
    draggingConnector->setAlwaysOnTop (true);
    draggingConnector->setStyle (Curve::Colours::accent);
    draggingConnector->toFront (false);

    // A wire taken from the graph mustn't stay the hovered one
    setHoverTarget (nullptr);

    dragConnector (e);
}

void GraphEditorPanel::dragConnector (const MouseEvent& e)
{
    auto e2 = e.getEventRelativeTo (this);

    if (draggingConnector != nullptr)
    {
        draggingConnector->setTooltip ({});

        auto pos = e2.position;

        if (auto* pin = findPinAt (pos))
        {
            auto connection = draggingConnector->connection;

            if (connection.source.nodeID == AudioProcessorGraph::NodeID() && ! pin->isInput)
            {
                connection.source = pin->pin;
            }
            else if (connection.destination.nodeID == AudioProcessorGraph::NodeID() && pin->isInput)
            {
                connection.destination = pin->pin;
            }

            if (graph.graph.canConnect (connection))
            {
                pos = (pin->getParentComponent()->getPosition() + pin->getBounds().getCentre()).toFloat();
                draggingConnector->setTooltip (pin->getTooltip());
            }
        }

        if (draggingConnector->connection.source.nodeID == AudioProcessorGraph::NodeID())
            draggingConnector->dragStart (pos);
        else
            draggingConnector->dragEnd (pos);
    }
}

void GraphEditorPanel::endDraggingConnector (const MouseEvent& e)
{
    if (draggingConnector == nullptr)
        return;

    draggingConnector->setTooltip ({});

    auto e2 = e.getEventRelativeTo (this);
    auto connection = draggingConnector->connection;

    draggingConnector = nullptr;

    if (auto* pin = findPinAt (e2.position))
    {
        if (connection.source.nodeID == AudioProcessorGraph::NodeID())
        {
            if (pin->isInput)
                return;

            connection.source = pin->pin;
        }
        else
        {
            if (! pin->isInput)
                return;

            connection.destination = pin->pin;
        }

        graph.graph.addConnection (connection);
    }
}

void GraphEditorPanel::timerCallback()
{
    stopTimer();
    showPopupMenu (originalTouchPos);
}

//==============================================================================
struct GraphDocumentComponent::TooltipBar final : public Component,
                                                  private Timer
{
    TooltipBar()
    {
        startTimer (40);
    }

    void visibilityChanged() override
    {
        if (isShowing())
            startTimer (40);
        else
            stopTimer();
    }

    void parentHierarchyChanged() override
    {
        visibilityChanged();
    }

    // The audio interface and its settings, shown when there's no message or tooltip, and whether
    // to show how to start a graph
    std::function<String()> describeAudio;
    std::function<bool()> isGraphEmpty;

    // What keeps Curve from hearing what it should, shown in place of the audio interface, and
    // fixed by clicking it (see AudioProblems)
    std::function<AudioProblems::Problem()> findProblem;
    std::function<void (const AudioProblems::Problem&)> onProblemChanged;
    std::function<void (AudioProblems::Fix)> onFix;

    bool isShowingProblem() const
    {
        return message.isEmpty() && tip.isEmpty() && ! problem.isEmpty();
    }

    void mouseMove (const MouseEvent&) override
    {
        updateCursor();
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (isShowingProblem() && problem.fix != AudioProblems::Fix::none && ! e.mouseWasDraggedSinceMouseDown() && onFix != nullptr)
            onFix (problem.fix);
    }

    void updateCursor()
    {
        setMouseCursor (isShowingProblem() && problem.fix != AudioProblems::Fix::none ? MouseCursor::PointingHandCursor
                                                                                       : MouseCursor::NormalCursor);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (ResizableWindow::backgroundColourId));
        g.setColour (Curve::Colours::edge.withAlpha (0.6f));
        g.fillRect (getLocalBounds().removeFromTop (1));

        auto bounds = getLocalBounds().reduced (12, 0);
        g.setFont (FontOptions { 12.5f });

        if (message.isNotEmpty())
        {
            g.setColour (Curve::Colours::accent);
            g.drawFittedText (message, bounds, Justification::centred, 1);
        }
        else if (tip.isNotEmpty())
        {
            g.setColour (Curve::Colours::link);
            g.drawFittedText (tip, bounds, Justification::centred, 1);
        }
        else if (! problem.isEmpty())
        {
            // The fix as a link after it, unless the text already says to click
            const auto fixText = problem.text.containsIgnoreCase ("click") ? String() : AudioProblems::describeFix (problem.fix);
            const auto font = g.getCurrentFont();
            const auto textWidth = GlyphArrangement::getStringWidth (font, problem.text);

            g.setColour (Curve::Colours::warning);
            g.drawFittedText (problem.text, bounds, Justification::centredLeft, 1);

            if (fixText.isNotEmpty())
            {
                const auto x = bounds.getX() + roundToInt (textWidth) + 12;

                if (x < bounds.getRight())
                {
                    g.setColour (Curve::Colours::link);
                    g.drawFittedText (fixText, bounds.withLeft (x), Justification::centredLeft, 1);
                }
            }
        }
        else
        {
            if (isGraphEmpty != nullptr && isGraphEmpty())
            {
                const auto hintText = TRANS ("Right-click anywhere to add plug-ins")
                                    + "  " + String::charToString (0x2022) + "  "
                                    + TRANS ("Drag pins to connect audio and MIDI");

                // Only where it fits beside the audio interface, which comes first
                const auto font = g.getCurrentFont();
                const auto needed = GlyphArrangement::getStringWidth (font, audio) + GlyphArrangement::getStringWidth (font, hintText) + 24.0f;

                if (needed <= (float) bounds.getWidth())
                {
                    g.setColour (Curve::Colours::dimText);
                    g.drawFittedText (hintText, bounds, Justification::centredRight, 1);
                }
            }

            g.setColour (Curve::Colours::dimText);
            g.drawFittedText (audio, bounds, Justification::centredLeft, 1);
        }
    }

    void timerCallback() override
    {
        String newTip;

        if (auto* underMouse = Desktop::getInstance().getMainMouseSource().getComponentUnderMouse())
            if (auto* ttc = dynamic_cast<TooltipClient*> (underMouse))
                // Other windows show their own, beside the pointer
                if (underMouse->getTopLevelComponent() == getTopLevelComponent())
                    if (! (underMouse->isMouseButtonDown() || underMouse->isCurrentlyBlockedByAnotherModalComponent()))
                        newTip = MidiLearnable::describe (*underMouse, ttc->getTooltip());

        const auto newAudio = describeAudio != nullptr ? describeAudio() : String();
        const auto newProblem = findProblem != nullptr ? findProblem() : AudioProblems::Problem();

        if (newProblem != problem)
        {
            problem = newProblem;

            if (onProblemChanged != nullptr)
                onProblemChanged (problem);

            repaint();
        }

        if (newTip != tip || newAudio != audio)
        {
            tip = newTip;
            audio = newAudio;
            repaint();
        }

        updateCursor();

        if (transientExpiryMs != 0 && Time::currentTimeMillis() >= transientExpiryMs)
        {
            transientExpiryMs = 0;
            updateMessage();
        }
    }

    // clearAfterMs 0: stays until replaced. Otherwise it's shown over the lasting message for that
    // long, and the lasting message (e.g. a MIDI Learn prompt) comes back afterwards.
    void setMessage (const String& newMessage, int clearAfterMs = 0)
    {
        if (clearAfterMs > 0 && newMessage.isNotEmpty())
        {
            transientMessage = newMessage;
            transientExpiryMs = Time::currentTimeMillis() + clearAfterMs;
        }
        else
        {
            lastingMessage = newMessage;
        }

        updateMessage();
    }

    void updateMessage()
    {
        const auto& newMessage = transientExpiryMs != 0 ? transientMessage : lastingMessage;

        if (newMessage != message)
        {
            message = newMessage;
            repaint();
        }
    }

    String tip, message, lastingMessage, transientMessage, audio;
    AudioProblems::Problem problem;
    int64 transientExpiryMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TooltipBar)
};

// The master bus's width (see MasterChain.h)
static constexpr const char* masterBusChannelsSetting = "masterBusChannels";

GraphDocumentComponent::GraphDocumentComponent (AudioPluginFormatManager& fm,
                                                AudioDeviceManager& dm,
                                                KnownPluginList& kpl)
    : graph (new PluginGraph (fm, kpl)),
      deviceManager (dm)
{
    // Before the master's graph makes its From Preset node, which takes the bus's width
    if (auto* settings = getUserSettings())
        Curve::Master::Bus::setNumChannels (settings->getIntValue (masterBusChannelsSetting, Curve::Master::defaultBusChannels));

    masterGraph = std::make_unique<PluginGraph> (fm, kpl, PluginGraph::Role::master);
    graph->setMasterGraph (*masterGraph);

    midiEngine = std::make_unique<MidiControlEngine> (graphPlayer.getMidiMessageCollector());

    init();

    deviceManager.addChangeListener (graphPanel.get());
    deviceManager.addAudioCallback (&graphPlayer);

    // The engine forwards whatever isn't mapped to the graph's MIDI input
    deviceManager.addMidiInputDeviceCallback ({}, midiEngine.get());
    deviceManager.addChangeListener (this);
}

void GraphDocumentComponent::init()
{
    updateMidiOutput();

    graphPanel.reset (new GraphEditorPanel (*graph));
    addAndMakeVisible (graphPanel.get());

    // The master's, shown in its place (see showMaster())
    masterPanel.reset (new GraphEditorPanel (*masterGraph));
    addChildComponent (masterPanel.get());
    deviceManager.addChangeListener (masterPanel.get());

    statusBar.reset (new TooltipBar());
    addAndMakeVisible (statusBar.get());

    statusBar->findProblem = [this] { return AudioProblems::find (deviceManager); };

    statusBar->onProblemChanged = [this] (const AudioProblems::Problem& problem)
    {
        graphPanel->setAudioProblem (problem);
        masterPanel->setAudioProblem (problem);
    };

    statusBar->onFix = [this] (AudioProblems::Fix fix)
    {
        AudioProblems::applyFix (fix, [safeThis = SafePointer<GraphDocumentComponent> (this)]
        {
            if (safeThis != nullptr)
                if (auto* mainWindow = safeThis->findParentComponentOfClass<MainHostWindow>())
                    mainWindow->showAudioSettings();
        });
    };

    statusBar->describeAudio = [this]
    {
        auto* device = deviceManager.getCurrentAudioDevice();

        if (device == nullptr)
        {
            // Closed on purpose while idle: say so, rather than that there's no interface
            if (auto* idle = getIdleReleaseController(); idle != nullptr && idle->isReleased())
            {
                const auto name = deviceManager.getAudioDeviceSetup().outputDeviceName;
                return (name.isNotEmpty() ? name + "  " + String::fromUTF8 ("\xc2\xb7") + "  " : String())
                       + "Released while idle";
            }

            return String ("No audio interface");
        }

        const auto rate = device->getCurrentSampleRate();
        const auto dot = "  " + String::fromUTF8 ("\xc2\xb7") + "  ";
        String text = device->getName() + dot
                    + String (rate / 1000.0, roundToInt (rate) % 1000 == 0 ? 0 : 1) + " kHz" + dot
                    + String (device->getCurrentBufferSizeSamples()) + " samples";

        if (graph != nullptr && rate > 0.0)
            if (const auto latency = getTotalLatency(); ! latency.isNone())
                text << dot << "Plug-in latency " << Curve::LatencyText::describe (latency, rate);

        // The menu bar panel's output switches, which apply to everything until switched off
        StringArray switches;
        if (graph != nullptr && graph->isBypassingAll())   switches.add ("All Effects Bypassed");
        if (OutputMonitor::muted.load())                   switches.add ("Muted");
        if (OutputMonitor::dimmed.load())                  switches.add ("Dimmed");
        if (OutputMonitor::mono.load())                    switches.add ("Mono");

        if (! switches.isEmpty())
            text << dot << switches.joinIntoString (", ");

        // While each node's load is shown: that of the graph being edited, the preset's or the
        // master's, as measured (each node's average, as on its bar), and how many cores it's on
        if (auto* edited = getEditedGraph(); edited != nullptr && Curve::MultiCore::isLoadShown())
        {
            const auto info = edited->graph.getParallelInfo();
            float load = 0.0f;

            for (auto* node : edited->graph.getNodes())
                load += node->getProcessingLoad().average;

            text << dot << (edited == masterGraph.get() ? "Master load " : "Load ") << roundToInt (100.0f * load) << "%";

            if (info.numTasks > 0)
                text << ", longest chain " << roundToInt (100.0f * info.measuredCriticalPath) << "%";

            if (info.renderingInParallel && graphWorkers != nullptr)
            {
                const auto stats = graphWorkers->getStats();
                text << ", on " << (graphWorkers->getNumWorkers() + 1) << " cores";

                if (stats.workersInWorkgroup < graphWorkers->getNumWorkers())
                    text << " (" << stats.workersInWorkgroup << " of " << graphWorkers->getNumWorkers() << " in the device's workgroup)";
            }
            else
            {
                text << ", on one core";
            }
        }

        return text;
    };

    // Only the default nodes: Audio Input, Interface Loopback (In), and Audio Output or Master
    statusBar->isGraphEmpty = [this] { return graph != nullptr && graph->graph.getNumNodes() <= 3; };

    graphPlayer.setProcessor (&graph->graph);

    // The master follows the preset's tempo and transport, as its plug-ins play along with it
    masterGraph->graph.setPlayHead (&graph->graph.transport.getMasterPlayHead());
    graphPlayer.setMasterProcessor (&masterGraph->graph);

    Curve::MultiCore::loadLoadShownSetting();
    Curve::MultiCore::applyToNodes (graph->graph);
    Curve::MultiCore::applyToNodes (masterGraph->graph);
    applyMultiCoreProcessing();
    saveBusyLoads.startTimer (60 * 1000);

    AudioDiagnostics::getInstance().setSources ({
        [this] { return describeSetupForDiagnostics(); },
        [this] { return describeLoadForDiagnostics(); },
        [this] (int whichGraph, uint32 nodeID)
        {
            const auto* g = whichGraph == 0 ? graph.get() : masterGraph.get();
            const auto* node = g != nullptr ? g->graph.getNodeForId (AudioProcessorGraph::NodeID (nodeID)) : nullptr;
            return (node != nullptr ? node->getProcessor()->getName() : String ("deleted node")) + " #" + String (nodeID);
        },
        [this]
        {
            auto* device = deviceManager.getCurrentAudioDevice();
            return device != nullptr ? device->getXRunCount() : -1;
        } });

    AudioProblems::findOverload = [this] { return findOverload(); };
    AudioProblems::lowerOversampling = [this] { lowerHeaviestOversampling(); };

    // For the Master node's label
    PluginGraph::describeMaster = [this]
    {
        if (masterGraph == nullptr)
            return String();

        return masterGraph->getFile().existsAsFile() ? masterGraph->getFile().getFileNameWithoutExtension()
                                                     : String ("Untitled");
    };

    // For what's shown pointing at a node
    PluginGraph::describeLatencyAt = [this] (const PluginGraph& in, const AudioProcessorGraph::Node& node)
    {
        const auto latency = getLatencyAt (in, node);
        const auto rate = in.graph.getSampleRate();

        if (node.getProcessor()->getTotalNumOutputChannels() > 0)
            return Curve::LatencyText::describeNode (node.getLatencyInGraph(), latency, rate);

        return Curve::LatencyText::describeEnd (latency, rate);
    };

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        lastDeviceName = device->getName();
        lastSampleRate = device->getCurrentSampleRate();
        lastBufferSize = device->getCurrentBufferSizeSamples();
        lastInputChannels = device->getActiveInputChannels();
        lastOutputChannels = device->getActiveOutputChannels();

        // Before the audio callback starts, so the saved volume applies from the first block.
        // A later notification for this same device is ignored, so this may be the only call.
        VolumeKeyManager::setCurveOutput (lastDeviceName, lastOutputChannels);
    }

    keyState.addListener (&graphPlayer.getMidiMessageCollector());

    graphPanel->midiEngine = midiEngine.get();
    masterPanel->midiEngine = midiEngine.get();
    midiEngine->setGraph (graph.get());
    midiEngine->setMasterGraph (masterGraph.get());
    midiEngine->onStatusMessage = [this] (const String& message) { showStatusMessage (message); };
    midiEngine->onTogglePluginWindows = [this] { if (graph != nullptr) graph->togglePluginWindows(); };
    midiEngine->onRestoreWindowLayout = [this] { if (graph != nullptr && graph->getFile().existsAsFile()) graph->restoreWindowLayout(); };
    // A compact view's footswitch, in MIDI Learn, picks its node's bypass to learn
    for (auto* g : { graph.get(), masterGraph.get() })
    {
        g->learnBypassTarget = [this, g] (AudioProcessorGraph::NodeID nodeID)
        {
            if (midiEngine == nullptr || ! midiEngine->isLearning())
                return false;

            midiEngine->selectLearnTarget (MidiMappingTarget::forBypass (nodeID), g);
            return true;
        };
    }

    midiEngine->onLearnStateChanged = [this]
    {
        for (auto* g : { graph.get(), masterGraph.get() })
            if (g != nullptr)
                g->setPluginWindowsFloating (midiEngine->isLearning());

        for (auto* panel : { graphPanel.get(), masterPanel.get() })
            if (panel != nullptr)
                panel->midiLearnStateChanged();

        // MIDI Learn's prompt had the status bar meanwhile, and clears it as it finishes: a crop
        // still being edited says so again
        if (! midiEngine->isLearning())
        {
            croppingNode = {};
            croppingGraph = nullptr;
            updateCropStatus();
        }
    };

    graph->graph.addChangeListener (this);
    graph->addChangeListener (this);
    masterGraph->graph.addChangeListener (this);
    masterGraph->addChangeListener (this);

    // A node changing its own inputs (the A/B Switch): in whichever graph has it
    Curve::NodeBuses::handler() = [this] (AudioProcessor& processor, const Curve::NodeBuses::Change& change)
    {
        if (! changeNodeBuses (processor, change))
            return false;

        for (auto* panel : { graphPanel.get(), masterPanel.get() })
            if (panel != nullptr)
                panel->updateComponents();

        return true;
    };

    graphPanel->updateComponents();
    masterPanel->updateComponents();
}

GraphDocumentComponent::~GraphDocumentComponent()
{
    deviceManager.removeChangeListener (this);

    if (midiOutput != nullptr)
        midiOutput->stopBackgroundThread();

    releaseGraph();

    keyState.removeListener (&graphPlayer.getMidiMessageCollector());
}

//==============================================================================
class GraphDocumentComponent::UpdateBannerComponent final : public Component
{
public:
    UpdateBannerComponent (const String& version, const String& url, std::function<void()> onUpdate, std::function<void()> onDismiss)
        : downloadUrl (url), updateCallback (std::move (onUpdate)), dismissCallback (std::move (onDismiss))
    {
        label.setText (TRANS ("A new version of Curve (") + version + TRANS (") is available!"), dontSendNotification);
        label.setFont (FontOptions { 13.0f }.withStyle ("Bold"));
        label.setColour (Label::textColourId, Colours::white);
        addAndMakeVisible (label);

        updateButton.setButtonText (TRANS ("Update Now"));
        updateButton.setColour (TextButton::buttonColourId, Colour (0xff2563eb));
        updateButton.setColour (TextButton::textColourOnId, Colours::white);
        updateButton.setColour (TextButton::textColourOffId, Colours::white);
        updateButton.onClick = [this] { if (updateCallback) updateCallback(); };
        addAndMakeVisible (updateButton);

        whatsNewButton.setButtonText (TRANS ("What's New"));
        whatsNewButton.onClick = [] { URL (GitHubUpdater::releasesUrl).launchInDefaultBrowser(); };
        addAndMakeVisible (whatsNewButton);

        dismissButton.setButtonText (String::charToString (0x00D7)); // ×
        dismissButton.onClick = [this] { if (dismissCallback) dismissCallback(); };
        addAndMakeVisible (dismissButton);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff1e293b));
        g.setColour (Colour (0xff3b82f6));
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 4);
        dismissButton.setBounds (r.removeFromRight (24));
        r.removeFromRight (8);
        updateButton.setBounds (r.removeFromRight (95));
        r.removeFromRight (8);
        whatsNewButton.setBounds (r.removeFromRight (90));
        r.removeFromRight (8);
        label.setBounds (r);
    }

private:
    String downloadUrl;
    std::function<void()> updateCallback;
    std::function<void()> dismissCallback;
    Label label;
    TextButton updateButton;
    TextButton whatsNewButton;
    TextButton dismissButton;
};

void GraphDocumentComponent::showUpdateBanner (const String& version, const String& downloadUrl)
{
    if (updateBanner != nullptr)
        return;

    Component::SafePointer<GraphDocumentComponent> safeSelf (this);
    updateBanner = std::make_unique<UpdateBannerComponent> (
        version,
        downloadUrl,
        [downloadUrl]
        {
            if (downloadUrl.isNotEmpty())
            {
                if (downloadUrl.startsWithIgnoreCase ("http"))
                    URL (downloadUrl).launchInDefaultBrowser();
            }
        },
        [safeSelf]
        {
            if (auto* self = safeSelf.getComponent())
            {
                self->updateBanner = nullptr;
                self->resized();
            }
        }
    );

    addAndMakeVisible (updateBanner.get());
    resized();
}

void GraphDocumentComponent::resized()
{
    auto r = getLocalBounds();

    if (updateBanner != nullptr)
        updateBanner->setBounds (r.removeFromTop (32));

    const int statusBarHeight = 24;
    if (statusBar != nullptr)
        statusBar->setBounds (r.removeFromBottom (statusBarHeight));

    if (graphPanel != nullptr)
        graphPanel->setBounds (r);

    if (masterPanel != nullptr)
        masterPanel->setBounds (r);
}

// As MIDI Learn shows its prompt, which has the status bar while it's on
void GraphDocumentComponent::updateCropStatus()
{
    // In the preset's graph or the master's: a crop is edited in one window at a time
    PluginGraph* cropGraph = nullptr;
    auto node = AudioProcessorGraph::NodeID();

    for (auto* g : { graph.get(), masterGraph.get() })
    {
        if (g != nullptr)
        {
            if (const auto n = g->getWindowCropEditingNode(); n != AudioProcessorGraph::NodeID())
            {
                cropGraph = g;
                node = n;
                break;
            }
        }
    }

    if (node == croppingNode && cropGraph == croppingGraph)
        return;

    auto* finishedGraph = croppingNode != AudioProcessorGraph::NodeID() && node == AudioProcessorGraph::NodeID() ? croppingGraph : nullptr;
    croppingNode = node;
    croppingGraph = cropGraph;

    // A crop is part of the window layout, which saving the preset doesn't save
    if (midiEngine == nullptr || ! midiEngine->isLearning())
    {
        if (cropGraph != nullptr)
            showStatusMessage ("Cropping " + cropGraph->getNodeDisplayName (node)
                                 + String::fromUTF8 ("\xe2\x80\x99") + "s window: drag its edges in to crop the plug-in, or out to show more  "
                                 + String::fromUTF8 ("\xe2\x80\xa2") + "  Esc to finish");
        else if (finishedGraph != nullptr && finishedGraph->getFile().existsAsFile() && finishedGraph->windowsDifferFromLayout())
            showStatusMessage ("To keep the crop, select Save Window Layout from the window layout button beside the lock", 8000);
        else
            showStatusMessage ({});
    }

    for (auto* panel : { graphPanel.get(), masterPanel.get() })
        if (panel != nullptr)
            panel->cropStateChanged();
}

void GraphDocumentComponent::showStatusMessage (const String& message, int clearAfterMs)
{
    if (statusBar != nullptr)
        statusBar->setMessage (message, clearAfterMs);
}

void GraphDocumentComponent::createNewPlugin (const PluginDescriptionAndPreference& desc, Point<int> pos)
{
    // Into the graph shown: the master's, while it's being edited
    if (auto* panel = getEditedPanel())
        panel->createNewPlugin (desc, pos);
}

void GraphDocumentComponent::releaseGraph()
{
    deviceManager.removeAudioCallback (&graphPlayer);

    AudioDiagnostics::getInstance().setSources ({});
    AudioProblems::findOverload = nullptr;
    AudioProblems::lowerOversampling = nullptr;

    // Nothing renders now, so the graphs can let go of the workers
    saveBusyLoads.stopTimer();
    saveMultiCoreLoads();

    for (auto* g : { graph.get(), masterGraph.get() })
        if (g != nullptr)
            g->graph.setParallelProcessing (nullptr, AudioProcessorGraph::ParallelMode::off);

    deviceManager.removeMidiInputDeviceCallback ({}, midiEngine.get());

    midiEngine->setLearning (false);
    midiEngine->setGraph (nullptr);
    midiEngine->setMasterGraph (nullptr);
    midiEngine->onStatusMessage = nullptr;
    midiEngine->onTogglePluginWindows = nullptr;
    midiEngine->onRestoreWindowLayout = nullptr;
    midiEngine->onLearnStateChanged = nullptr;
    Curve::NodeBuses::handler() = nullptr;

    for (auto* g : { graph.get(), masterGraph.get() })
        if (g != nullptr)
            g->learnBypassTarget = nullptr;

    if (graphPanel != nullptr)
    {
        deviceManager.removeChangeListener (graphPanel.get());
        graphPanel = nullptr;
    }

    if (masterPanel != nullptr)
    {
        deviceManager.removeChangeListener (masterPanel.get());
        masterPanel = nullptr;
    }

    statusBar = nullptr;

    if (graph != nullptr)
    {
        graph->graph.removeChangeListener (this);
        graph->removeChangeListener (this);
    }

    if (masterGraph != nullptr)
    {
        masterGraph->graph.removeChangeListener (this);
        masterGraph->removeChangeListener (this);
    }

    cancelPendingUpdate();

    midiEngine->setMasterPassThrough (nullptr);
    PluginGraph::describeMaster = nullptr;
    PluginGraph::describeLatencyAt = nullptr;
    graphPlayer.getMasterChain().setWanted (false);
    graphPlayer.setMasterProcessor (nullptr);
    graphPlayer.setProcessor (nullptr);

    if (masterGraph != nullptr)
        masterGraph->graph.setPlayHead (nullptr);

    masterGraph = nullptr;
    graph = nullptr;
}

//==============================================================================
void GraphDocumentComponent::showMaster (bool shouldShow)
{
    if (masterPanel == nullptr || graphPanel == nullptr || shouldShow == isShowingMaster())
        return;

    // Shown to be edited, so it's loaded, even while the preset doesn't send to it
    if (shouldShow)
        ensureMasterLoaded();

    graphPanel->setVisible (! shouldShow);
    masterPanel->setVisible (shouldShow);
    updateMasterMappings();
    resized();

    // Back to a preset with no Master node: nothing uses it now. Kept while it has unsaved changes,
    // which only a preset switch drops
    if (! shouldShow && masterGraph != nullptr && ! masterGraph->hasChangedSinceSaved())
        unloadMasterIfUnused();

    if (auto* shown = getEditedPanel())
    {
        shown->updateComponents();
        shown->grabKeyboardFocus();
    }

    if (onShownGraphChanged != nullptr)
        onShownGraphChanged();
}

bool GraphDocumentComponent::ensureMasterLoaded (const File& chosen)
{
    if (hasLoadedMaster || masterGraph == nullptr)
        return false;

    hasLoadedMaster = true;

    // Not running yet, so nothing to fade. A preset that loads becomes the one chosen last. Its windows
    // stay closed, those of plug-ins that finish loading later too, until a preset sends to it, unless
    // it was chosen (see MainHostWindow::loadMasterPreset())
    masterWindowsDue = true;
    masterGraph->setRestorePluginWindowsOnLoad (false);
    masterGraph->setPresetWindowsDeferred (true);

    for (const auto& file : { chosen, masterGraph->getLastDocumentOpened() })
    {
        if (file.existsAsFile() && masterGraph->loadFrom (file, true).wasOk())
        {
            propagateDeviceSettingsToNodes();
            break;
        }
    }

    return true;
}

bool GraphDocumentComponent::restoreMasterUnsavedChanges (const XmlElement& kept, const File& preset)
{
    if (hasLoadedMaster || masterGraph == nullptr)
        return false;

    hasLoadedMaster = true;

    // Not running yet, so nothing to fade, as in ensureMasterLoaded()
    masterWindowsDue = true;
    masterGraph->setRestorePluginWindowsOnLoad (false);
    masterGraph->setPresetWindowsDeferred (true);
    masterGraph->restoreUnsavedChanges (kept, preset);
    propagateDeviceSettingsToNodes();
    return true;
}

void GraphDocumentComponent::updateMasterWanted (bool atPresetSwitch)
{
    // Through a preset switch, as it was: the preset's faded out, and the master keeps running
    // unless the next one doesn't send to it, which is known once it's loaded
    if (isInPresetTransition || graph == nullptr || masterGraph == nullptr)
        return;

    // A Master node turned off stops it, as a preset without one does
    const bool wanted = graph->sendsToMaster();

    if (wanted == graphPlayer.getMasterChain().isWanted())
    {
        // A preset without a Master node after one whose was turned off: stopped already
        if (atPresetSwitch)
            unloadMasterIfUnused();

        return;
    }

    if (wanted)
    {
        // Loaded now, unless it was already, to be edited or with unsaved changes kept from last time
        ensureMasterLoaded();

        // Stopped, its graph was left as it was, mid-sound: a reverb's tail would carry on from
        // there as it starts again, perhaps loud and from another preset. Cleared first, while
        // nothing's processing it (it starts once it's wanted)
        if (! graphPlayer.getMasterChain().isRunning())
            masterGraph->graph.reset();
    }

    graphPlayer.getMasterChain().setWanted (wanted);
    midiEngine->setMasterPassThrough (wanted ? &graphPlayer.getMasterMidiMessageCollector() : nullptr);
    updateMasterMappings();

    // The first time it runs since it was loaded, its windows open as its layout has them: with the
    // preset's after a switch, at once for a Master node added by hand. After that they stay as they are
    if (wanted && ! atPresetSwitch)
        openMasterWindowsIfDue();

    // A preset with no Master node: unloaded. A Master node turned off or removed by hand only
    // stops it, so turning it on again or undoing is instant
    if (! wanted && atPresetSwitch)
        unloadMasterIfUnused();

    // The Master node's label, and the menu bar panel's Master column
    graph->sendChangeMessage();
}

// While it's edited too, so a mapping just made can be tried with a preset that doesn't use it
void GraphDocumentComponent::updateMasterMappings()
{
    midiEngine->setMasterMappingsActive (isMasterWanted() || isShowingMaster());
}

void GraphDocumentComponent::unloadMasterIfUnused()
{
    if (! hasLoadedMaster || masterGraph == nullptr || graph == nullptr || graph->hasMasterNode() || isShowingMaster())
        return;

    // Stopped just now: it fades out first, as its tails would otherwise cut off
    for (int i = 0; i < 8 && ! graphPlayer.getMasterChain().isFadedOut(); ++i)
        Thread::sleep (5);

    // Back as it was when Curve opened: the master preset chosen last loads again once it's
    // needed (ensureMasterLoaded()). Its windows close with its plug-ins
    hasLoadedMaster = false;
    masterWindowsDue = false;

    masterGraph->graph.suspendProcessing (true);
    masterGraph->newDocument();
    masterGraph->graph.suspendProcessing (false);
}

void GraphDocumentComponent::openMasterWindowsIfDue()
{
    // Still due if nothing sends to it yet
    if (! masterWindowsDue || masterGraph == nullptr || ! hasLoadedMaster || ! isMasterWanted())
        return;

    openMasterWindows();
}

void GraphDocumentComponent::openMasterWindows()
{
    masterWindowsDue = false;
    masterGraph->setPresetWindowsDeferred (false);
    masterGraph->openPresetPluginWindows();
}

void GraphDocumentComponent::startMasterTransition()
{
    graphPlayer.startFadeOut();
    graphPlayer.getMasterChain().startSwitch();
}

void GraphDocumentComponent::endMasterTransition (bool andFadeIn)
{
    forgetOverload();   // another master preset's nodes can have the same IDs
    graphPlayer.getMasterChain().endSwitch();

    if (andFadeIn)
        graphPlayer.startFadeIn();
}

bool GraphDocumentComponent::isMasterTransitionFadedOut() const
{
    return graphPlayer.isFullyFadedOut() && graphPlayer.getMasterChain().isFadedOut();
}

static Curve::LatencyText::Latency getLatencyOf (const AudioProcessorGraph& graph)
{
    Curve::LatencyText::Latency latency;
    latency.longest = graph.getLatencySamples();

    // The graph gives the longest as the live paths' if there are none
    for (const auto* node : graph.getNodes())
        if (node->getProcessor()->getTotalNumOutputChannels() == 0 && node->getInputLatency().live.has_value())
            latency.live = graph.getLivePathLatencySamples();

    return latency;
}

Curve::LatencyText::Latency GraphDocumentComponent::getTotalLatency() const
{
    if (graph == nullptr)
        return {};

    const auto latency = getLatencyOf (graph->graph);

    if (masterGraph == nullptr || ! graphPlayer.getMasterChain().isRunning())
        return latency;

    // What the preset plays is held back by the master's live latency, whichever way it goes out
    Curve::LatencyText::Latency master;
    master.longest = masterGraph->graph.getLatencySamples();
    master.live = graphPlayer.getMasterLatencySamples();
    return latency.through (master);
}

double GraphDocumentComponent::getPlaybackDelaySeconds() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    const auto rate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
    return rate > 0.0 ? (getTotalLatency().longest + device->getOutputLatencyInSamples()) / rate : 0.0;
}

Curve::LatencyText::Latency GraphDocumentComponent::getLatencyAt (const PluginGraph& in, const AudioProcessorGraph::Node& node) const
{
    const auto at = [] (const AudioProcessorGraph::Node& n)
    {
        // A node that puts nothing out is told by what reaches it. One live only in its sidechain isn't
        // live, and an instrument is with no input at all
        const auto input = n.getInputLatency();

        if (n.getProcessor()->getTotalNumOutputChannels() == 0)
            return Curve::LatencyText::Latency { input.longest, input.live };

        const auto added = n.getLatencyInGraph();
        return Curve::LatencyText::Latency { input.longest + added,
                                             n.isOnLivePath() ? std::optional<int> (input.live.value_or (0) + added) : std::nullopt };
    };

    const auto latency = at (node);

    if (in.isMaster())
    {
        const auto* sent = graph != nullptr ? graph->findMasterBusNode() : nullptr;
        return sent != nullptr ? at (*sent).through (latency) : latency;
    }

    // Straight to the interface, it waits for the master, to be in time with what goes through it
    const auto* io = dynamic_cast<const AudioProcessorGraph::AudioGraphIOProcessor*> (node.getProcessor());

    if (io == nullptr || io->getType() != AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode || ! graphPlayer.getMasterChain().isRunning())
        return latency;

    const auto master = graphPlayer.getMasterLatencySamples();
    return latency.through ({ master, master });
}

void GraphDocumentComponent::setMasterBusChannels (int numChannels)
{
    using Curve::Master::Bus;

    if (numChannels == Bus::getNumChannels())
        return;

    if (auto* settings = getUserSettings())
        settings->setValue (masterBusChannelsSetting, jlimit (1, Curve::Master::maxBusChannels, numChannels));

    // Faded out around it, as the graphs are prepared again
    const bool hasDevice = deviceManager.getCurrentAudioDevice() != nullptr;

    const bool isHeld = graphPlayer.isHeldSilent();     // as in changeNodeBuses()

    if (hasDevice)
    {
        startMasterTransition();
        waitForFadeOut ([this] { return isMasterTransitionFadedOut(); });
    }

    Bus::setNumChannels (numChannels);

    if (graph != nullptr)
        graph->applyMasterBusWidth();

    if (masterGraph != nullptr)
        masterGraph->applyMasterBusWidth();

    if (hasDevice)
        endMasterTransition (! isHeld);
}

bool GraphDocumentComponent::changeNodeBuses (AudioProcessor& processor, const std::function<void()>& change)
{
    const auto isIn = [&processor] (const auto& g) { return g != nullptr && g->hasNodeFor (processor); };
    const bool isInMaster = isIn (masterGraph);

    if (! isInMaster && ! isIn (graph))
        return false;

    auto& changing = isInMaster ? *masterGraph : *graph;

    if (deviceManager.getCurrentAudioDevice() == nullptr)
        return changing.changeNodeBuses (processor, change);

    // Something else that has faded it out, e.g. a preset loading, fades it in again itself
    const bool isSilent = graphPlayer.isHeldSilent();
    const bool isHeld = isInMaster ? graphPlayer.getMasterChain().isSwitching() : isSilent;

    if (! isHeld)
    {
        if (isInMaster)
            startMasterTransition();
        else
            graphPlayer.startFadeOut();
    }

    waitForFadeOut ([this, isInMaster] { return isInMaster ? isMasterTransitionFadedOut() : graphPlayer.isFullyFadedOut(); });
    changing.changeNodeBuses (processor, change);

    if (! isHeld)
    {
        if (isInMaster)
            endMasterTransition (! isSilent);
        else
            graphPlayer.startFadeIn();
    }

    return true;
}

void GraphDocumentComponent::waitForFadeOut (const std::function<bool()>& isFadedOut) const
{
    // The fade's 20 ms, begun with the next block and seen once the last one's done
    auto* device = deviceManager.getCurrentAudioDevice();
    const auto rate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
    const auto blockMs = rate > 0.0 ? 1000.0 * device->getCurrentBufferSizeSamples() / rate : 0.0;
    const auto deadline = Time::getMillisecondCounterHiRes() + 30.0 + 2.0 * blockMs;

    while (! isFadedOut() && Time::getMillisecondCounterHiRes() < deadline)
        Thread::sleep (2);
}

void GraphDocumentComponent::applyMultiCoreProcessing()
{
    const auto mode = Curve::MultiCore::getMode();

    if (mode != Curve::MultiCore::Mode::off && graphWorkers == nullptr && AudioGraphWorkers::getDefaultNumWorkers() > 0)
    {
        graphWorkers = std::make_unique<AudioGraphWorkers>();
        lastWorkgroup = {};
        workersBlockSize = 0;
        passDeviceToWorkers();
    }

    for (auto* g : { graph.get(), masterGraph.get() })
        if (g != nullptr)
            g->graph.setParallelProcessing (graphWorkers.get(), graphWorkers != nullptr ? Curve::MultiCore::toGraphMode (mode)
                                                                                         : AudioProcessorGraph::ParallelMode::off);
}

// The device's workgroup, which the workers join, and its block, for their scheduling. Whenever
// the device changes, even if its settings are the same, as a device opened again can have a new
// workgroup
void GraphDocumentComponent::passDeviceToWorkers()
{
    if (graphWorkers == nullptr)
        return;

    auto* device = deviceManager.getCurrentAudioDevice();
    const auto workgroup = deviceManager.getDeviceAudioWorkgroup();
    const auto rate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
    const auto block = device != nullptr ? device->getCurrentBufferSizeSamples() : 0;

    if (workgroup == lastWorkgroup && exactlyEqual (rate, workersSampleRate) && block == workersBlockSize && device != nullptr)
        return;

    lastWorkgroup = workgroup;
    workersSampleRate = rate;
    workersBlockSize = block;
    graphWorkers->setDeviceDetails (workgroup, rate, block);
}

// The device, its latency and Curve's, the settings that matter to both, and the graphs. Only what
// changes when someone changes it, as it's written to the log again whenever it's different
String GraphDocumentComponent::describeSetupForDiagnostics() const
{
    String text;
    const auto indent = String ("      ");
    auto* device = deviceManager.getCurrentAudioDevice();
    const auto rate = device != nullptr ? device->getCurrentSampleRate() : 0.0;

    const auto inMs = [rate] (int samples)
    {
        return String (samples) + " samples" + (rate > 0.0 ? " (" + String (1000.0 * samples / rate, 1) + " ms)" : String());
    };

    if (device != nullptr)
    {
        const auto setup = deviceManager.getAudioDeviceSetup();
        const auto* rm = getResilienceManager();
        const auto closedInput = rm != nullptr ? rm->getClosedInputName() : String();
        text << indent << "Output: " << setup.outputDeviceName << ", " << device->getActiveOutputChannels().countNumberOfSetBits() << " channels\n"
             << indent << "Input: " << (setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : closedInput.isNotEmpty() ? closedInput + " (closed, as Audio Input isn't connected)" : String ("none"))
             << ", " << device->getActiveInputChannels().countNumberOfSetBits() << " channels\n"
             << indent << "Sample rate " << String (rate, 0) << " Hz, buffer " << inMs (device->getCurrentBufferSizeSamples()) << "\n"
             << indent << "Latency: input " << inMs (device->getInputLatencyInSamples())
             << ", output " << inMs (device->getOutputLatencyInSamples())
             << ", plug-ins " << Curve::LatencyText::describe (getTotalLatency(), rate) << "\n";
    }
    else
    {
        text << indent << "No audio device is open\n";
    }

    const auto mode = Curve::MultiCore::getMode();
    text << indent << "Multi-Core Processing: " << (mode == Curve::MultiCore::Mode::off ? "Off" : mode == Curve::MultiCore::Mode::always ? "Always" : "Automatic")
         << ", " << (graphWorkers != nullptr ? graphWorkers->getNumWorkers() : 0) << " workers\n";

    for (auto* g : { graph.get(), masterGraph.get() })
    {
        if (g == nullptr || (g == masterGraph.get() && ! graphPlayer.getMasterChain().isWanted()))
            continue;

        const auto info = g->graph.getParallelInfo();
        text << indent << (g == graph.get() ? "Preset: " : "Master: ") << g->getDocumentTitle()
             << ", latency " << inMs (g->graph.getLatencySamples())
             << ", live " << inMs (g->graph.getLivePathLatencySamples());

        if (info.numTasks > 0)
            text << ", " << info.numTasks << " tasks, at most " << info.width << " at once";

        text << "\n";

        // What each node takes its audio and MIDI from
        std::map<uint32, std::set<uint32>> sources;

        for (const auto& c : g->graph.getConnections())
            sources[c.destination.nodeID.uid].insert (c.source.nodeID.uid);

        for (auto* node : g->graph.getNodes())
        {
            auto* processor = node->getProcessor();
            text << indent << "  #" << String (node->nodeID.uid) << " " << processor->getName();

            if (auto* instance = dynamic_cast<AudioPluginInstance*> (processor))
                if (const auto d = instance->getPluginDescription(); d.pluginFormatName != Curve::AudioConstants::internalPluginFormat)
                    text << " (" << d.pluginFormatName << " " << d.version << ", " << d.manufacturerName << ")";

            if (const auto latency = processor->getLatencySamples(); latency > 0)
                text << ", latency " << latency;

            if (node->isOnLivePath())            text << ", live";
            if (node->doLivePathsWait())         text << ", live paths wait for it";

            if (node->isBypassed())              text << (node->isBypassedByGraph() ? ", bypassed by Curve" : ", bypassed");
            if (node->runsOnRenderingThread())   text << ", kept on the audio thread";

            if (const auto from = sources.find (node->nodeID.uid); from != sources.end())
            {
                text << ", from";

                for (const auto uid : from->second)
                    text << " #" << String (uid);
            }

            text << "\n";
        }
    }

    return text.trimEnd();
}

// Each node's load, the heaviest first, and how the work is spread over the cores
String GraphDocumentComponent::describeLoadForDiagnostics() const
{
    String text;

    for (auto* g : { graph.get(), masterGraph.get() })
    {
        if (g == nullptr || (g == masterGraph.get() && ! graphPlayer.getMasterChain().isWanted()))
            continue;

        std::vector<std::pair<AudioProcessorGraph::Node::ProcessingLoad, AudioProcessorGraph::Node*>> loads;
        float total = 0.0f;

        for (auto* node : g->graph.getNodes())
        {
            loads.emplace_back (node->getProcessingLoad(), node);
            total += loads.back().first.average;
        }

        std::sort (loads.begin(), loads.end(), [] (const auto& a, const auto& b) { return a.first.average > b.first.average; });

        const auto percent = [] (float load) { return String (100.0f * load, 1) + "%"; };
        const auto info = g->graph.getParallelInfo();

        text << (g == graph.get() ? "Preset load " : ". Master load ") << percent (total);

        if (info.numTasks > 0)
            text << ", longest chain " << percent (info.measuredCriticalPath);

        text << (info.renderingInParallel ? ", on several cores" : ", on one core");

        for (size_t i = 0; i < loads.size() && i < 8 && loads[i].first.peak >= 0.01f; ++i)
            text << (i == 0 ? ": " : ", ") << loads[i].second->getProcessor()->getName() << " #" << String (loads[i].second->nodeID.uid)
                 << " " << percent (loads[i].first.average) << " (peak " << percent (loads[i].first.peak) << ")";
    }

    // Counted since Curve opened
    if (graphWorkers != nullptr)
        if (const auto stats = graphWorkers->getStats(); stats.parallelBlocks > 0)
            text << ". Workers since Curve opened: " << String (stats.parallelBlocks) << " blocks, " << String (stats.tasksOnWorkers) << " of "
                 << String (stats.tasksTotal) << " tasks, waking in " << roundToInt (stats.meanWakeMicroseconds) << " us on average, "
                 << String (stats.maxWakeMicroseconds) << " us at most, " << stats.workersInWorkgroup << " of "
                 << graphWorkers->getNumWorkers() << " in the device's workgroup";

    return text;
}

namespace
{
    /** The Oversampling of one of Curve's own plug-ins, or nullptr if it has none or it's at Low. */
    InternalParameter* getOversamplingToLower (AudioProcessorGraph::Node& node)
    {
        for (auto* p : node.getProcessor()->getParameters())
            if (auto* own = dynamic_cast<InternalParameter*> (p); own != nullptr && own->getParameterID() == "oversampling")
                return own->getIndex() == 0 ? own : nullptr;

        return nullptr;
    }
}

// Which graph's in the top half, the node's ID in the bottom one
AudioProcessorGraph::Node* GraphDocumentComponent::getHeaviestNode (uint64 heaviest) const
{
    const auto* g = (heaviest >> 32) == 0 ? graph.get() : masterGraph.get();
    return g != nullptr ? g->graph.getNodeForId (AudioProcessorGraph::NodeID ((uint32) heaviest)) : nullptr;
}

void GraphDocumentComponent::updateOverloadWatch()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    OverloadWatch::Reading reading;
    reading.dropouts = device != nullptr ? device->getXRunCount() : -1;

    for (auto* g : { graph.get(), masterGraph.get() })
    {
        if (g == nullptr || (g == masterGraph.get() && ! graphPlayer.getMasterChain().isWanted()))
            continue;

        float peaks = 0.0f, averages = 0.0f;

        for (auto* node : g->graph.getNodes())
        {
            const auto load = node->getProcessingLoad();
            peaks += load.peak;
            averages += load.average;

            if (load.peak > reading.heaviestLoad)
            {
                reading.heaviestLoad = load.peak;
                reading.heaviest = ((uint64) (g == masterGraph.get() ? 1 : 0) << 32) | node->nodeID.uid;
            }
        }

        // On several cores, only the longest chain has to be done in time
        const auto info = g->graph.getParallelInfo();
        reading.load += info.renderingInParallel && averages > 0.0f ? peaks * jlimit (0.0f, 1.0f, info.measuredCriticalPath / averages) : peaks;
    }

    if (reading.dropouts > lastDropoutCount && lastDropoutCount >= 0)
        NamCapture::noteDropout();
    lastDropoutCount = reading.dropouts;

    overloadWatch.update (Time::getMillisecondCounter(), reading);
}

AudioProblems::Problem GraphDocumentComponent::findOverload()
{
    AudioProblems::Problem p;

    if (! overloadWatch.isWarning())
        return p;

    auto* node = getHeaviestNode (overloadWatch.getHeaviest());

    if (node == nullptr)
    {
        // Deleted, or another preset's been loaded
        overloadWatch.reset();
        return p;
    }

    auto name = node->properties.getWithDefault ("customNodeName", String()).toString();

    if (name.isEmpty())
        name = node->getProcessor()->getName();

    p.text = "Audio is dropping out: " + name + " takes up to " + String (roundToInt (100.0f * overloadWatch.getHeaviestLoad())) + "% of the time there is";

    if (getOversamplingToLower (*node) != nullptr)
    {
        p.detail = "The plug-ins together can't keep up. Set " + name + "'s Oversampling to Low, or choose a larger buffer in Audio Settings";
        p.fix = AudioProblems::Fix::lowerOversampling;
        offeredToLower = overloadWatch.getHeaviest();
    }
    else
    {
        p.detail = "The plug-ins together can't keep up. Choose a larger buffer in Audio Settings, or bypass or replace " + name;
        p.fix = AudioProblems::Fix::largerBuffer;
    }

    return p;
}

void GraphDocumentComponent::lowerHeaviestOversampling()
{
    // The one named, even if the warning's gone since: the panel still shows it
    if (auto* node = offeredToLower != 0 ? getHeaviestNode (std::exchange (offeredToLower, 0)) : nullptr)
    {
        if (auto* oversampling = getOversamplingToLower (*node))
        {
            oversampling->beginChangeGesture();
            oversampling->set (1.0f);
            oversampling->endChangeGesture();
        }
    }

    overloadWatch.reset();
}

void GraphDocumentComponent::saveMultiCoreLoads()
{
    Curve::MultiCore::saveBusyLoads ({ graph != nullptr ? &graph->graph : nullptr,
                                       masterGraph != nullptr ? &masterGraph->graph : nullptr });
}

void GraphDocumentComponent::propagateDeviceSettingsToNodes()
{
    passDeviceToWorkers();

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        juce::String currentDeviceName = device->getName();
        double currentSampleRate = device->getCurrentSampleRate();
        int currentBufferSize = device->getCurrentBufferSizeSamples();
        auto workgroup = deviceManager.getDeviceAudioWorkgroup();

        lastDeviceName = currentDeviceName;
        lastSampleRate = currentSampleRate;
        lastBufferSize = currentBufferSize;
        lastInputChannels = device->getActiveInputChannels();
        lastOutputChannels = device->getActiveOutputChannels();

        bool anyActiveLoopback = false;

        // The preset's, and the master's. While the master isn't run, its nodes are made inactive:
        // left active, they'd keep the tap, which mutes other apps, with nothing playing it
        for (auto* g : { graph.get(), masterGraph.get() })
        {
            if (g == nullptr)
                continue;

            const bool isRun = g == graph.get() || isMasterWanted();

            for (auto* node : g->graph.getNodes())
            {
                if (auto* captureNode = dynamic_cast<OutputInterfaceLoopbackNode*> (node->getProcessor()))
                {
                    bool isBypassed = node->isBypassed() || node->properties[PluginGraph::mutedProp];
                    bool hasOutputConnection = false;
                    for (const auto& conn : g->graph.getConnections())
                    {
                        if (conn.source.nodeID == node->nodeID)
                        {
                            hasOutputConnection = true;
                            break;
                        }
                    }

                    bool shouldBeActive = isRun && (! isBypassed) && hasOutputConnection;
                    if (shouldBeActive)
                        anyActiveLoopback = true;

                    captureNode->setTargetOutputDeviceName (currentDeviceName);
                    captureNode->setActiveState (shouldBeActive);
                    captureNode->setAudioWorkgroup (workgroup);
                }
            }
        }

        if (anyActiveLoopback)
        {
            OutputInterfaceLoopbackNode::warmUpTap (currentDeviceName, currentSampleRate, currentBufferSize);
        }
        else
        {
            OutputInterfaceLoopbackNode::teardownTap();
        }

        if (AudioResilienceManager::shouldForceSystemOutput())
            OutputInterfaceLoopbackNode::syncSystemOutputDevice (currentDeviceName);

        // After the sync, so automatic mode compares against macOS's new output, not the old one
        VolumeKeyManager::setCurveOutput (currentDeviceName, lastOutputChannels);
    }
    else
    {
        lastDeviceName.clear();
        lastSampleRate = 0.0;
        lastBufferSize = 0;
        lastInputChannels.clear();
        lastOutputChannels.clear();
        OutputInterfaceLoopbackNode::teardownTap();
    }
}

bool GraphDocumentComponent::closeAnyOpenPluginWindows()
{
    const bool closedPreset = graphPanel != nullptr && graphPanel->graph.closeAnyOpenPluginWindows();
    const bool closedMaster = masterPanel != nullptr && masterPanel->graph.closeAnyOpenPluginWindows();
    return closedPreset || closedMaster;
}

void GraphDocumentComponent::changeListenerCallback (ChangeBroadcaster* source)
{
    updateMidiOutput();
    updateCropStatus();

    // A node added: kept on the rendering thread if it must be, and told how busy it was last time
    if (graph != nullptr && source == &graph->graph)
        Curve::MultiCore::applyToNodes (graph->graph);

    if (masterGraph != nullptr && source == &masterGraph->graph)
        Curve::MultiCore::applyToNodes (masterGraph->graph);

    if (source == &deviceManager)
        passDeviceToWorkers();

    if (graph != nullptr && source == &graph->graph)
    {
        // Not while a preset loads, which looks once it's in (see MainHostWindow::replaceGraph())
        if (auto* idle = getIdleReleaseController())
        {
            if (auto* rm = getResilienceManager(); rm != nullptr && ! isInPresetTransition && rm->updateInputNeed())
                idle->resumeIfReleased();

            idle->graphChanged();
        }

        // A Master node added or removed
        updateMasterWanted();
    }

    if (source == &deviceManager)
    {
        if (auto* device = deviceManager.getCurrentAudioDevice())
        {
            juce::String currentDeviceName = device->getName();
            double currentSampleRate = device->getCurrentSampleRate();
            int currentBufferSize = device->getCurrentBufferSizeSamples();
            auto currentIn = device->getActiveInputChannels();
            auto currentOut = device->getActiveOutputChannels();

            if (currentDeviceName == lastDeviceName
                && std::abs (currentSampleRate - lastSampleRate) < 0.001
                && currentBufferSize == lastBufferSize
                && currentIn == lastInputChannels
                && currentOut == lastOutputChannels)
            {
                // Audio device parameters haven't changed (e.g. CoreAudio aggregate device tap notification).
                // Do not trigger redundant node propagation cycles.
                return;
            }
        }
        else if (lastDeviceName.isEmpty())
        {
            return;
        }
    }

    triggerAsyncUpdate();
}

void GraphDocumentComponent::handleAsyncUpdate()
{
    propagateDeviceSettingsToNodes();
}

void GraphDocumentComponent::updateMidiOutput()
{
    auto* defaultMidiOutput = deviceManager.getDefaultMidiOutput();

    if (midiOutput != defaultMidiOutput)
    {
        // The old one's thread is stopped once the player has let go of it: without it, the player
        // would send straight from the audio thread
        auto* previous = std::exchange (midiOutput, defaultMidiOutput);

        if (midiOutput != nullptr)
            midiOutput->startBackgroundThread();

        graphPlayer.setMidiOutput (midiOutput);

        if (previous != nullptr)
            previous->stopBackgroundThread();
    }
}
