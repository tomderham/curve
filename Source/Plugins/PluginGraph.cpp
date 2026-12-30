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

#include <JuceHeader.h>
#include "../UI/MainHostWindow.h"
#include "PluginGraph.h"
#include "NodeReplacement.h"
#include "OutputSwitch.h"
#include "InternalPlugins.h"
#include "IRCaptureNode.h"
#include "NamCaptureNode.h"
#include "IRCapturePath.h"
#include "IRLoaderNode.h"
#include "MatrixConvolverNode.h"
#include "SpeakerEmulationNode.h"
#include "MeterNode.h"
#include "GuitarAmpNode.h"
#include "BassAmpNode.h"
#include "NamLoaderNode.h"
#include "SingleInput.h"
#include "TunerNode.h"
#include "ChordsNode.h"
#include "LooperNode.h"
#include "PlayerNode.h"
#include "MasterNodes.h"
#include "OutputInterfaceLoopbackNode.h"
#include "SaturationNode.h"
#include "../UI/GraphEditorPanel.h"
#include "../AudioConstants.h"
#include "../AudioDiagnostics.h"
#include "../UI/CurveColours.h"
#include "../UI/DockIconManager.h"
#include "../UI/IdleReleaseController.h"
#include "../UI/MultiCoreProcessing.h"
#include "../UI/PluginChangeWatcher.h"
#include "../Calibration/AUNBandEQConverter.h"


//==============================================================================
// JUCE invokes AUv3 creation callbacks directly from AudioComponentInstantiate's
// completion handler, which can run on an arbitrary queue. Everything our
// callbacks touch (WeakReference, the graph, UI) is message-thread only.
static AudioPluginFormat::PluginCreationCallback callOnMessageThread (AudioPluginFormat::PluginCreationCallback userCallback)
{
    return [callback = std::move (userCallback)] (std::unique_ptr<AudioPluginInstance> instance, const String& error)
    {
        if (MessageManager::getInstance()->isThisTheMessageThread())
        {
            callback (std::move (instance), error);
            return;
        }

        // std::function must be copyable, so the instance can't be captured as a unique_ptr
        auto heldInstance = std::make_shared<std::unique_ptr<AudioPluginInstance>> (std::move (instance));
        MessageManager::callAsync ([callback, heldInstance, error] { callback (std::move (*heldInstance), error); });
    };
}


//==============================================================================
PluginGraph::PluginGraph (AudioPluginFormatManager& fm, KnownPluginList& kpl, Role r)
    : FileBasedDocument (getFilenameSuffix(),
                         getFilenameWildcard(),
                         "Load a graph",
                         "Save a graph"),
      role (r),
      formatManager (fm),
      knownPlugins (kpl)
{
    // What's played live doesn't wait for a backing track's latency. In a master preset, which can play
    // tracks of its own, that's what comes from the preset (see addPinnedNode)
    graph.setLivePathsFirst (true);

    // Before the new document, as its nodes are watched. Curve's own plug-ins are quick to ask for
    // their settings, as is Apple's EQ, whose settings Curve also changes itself, e.g. from an EQ file
    editWatcher.canCompare = [] (AudioProcessor& processor)
    {
        auto* instance = dynamic_cast<AudioPluginInstance*> (&processor);
        return instance == nullptr
            || instance->getPluginDescription().pluginFormatName == Curve::AudioConstants::internalPluginFormat
            || AUNBandEQConverter::isAUNBandEQ (instance);
    };
    editWatcher.differsFromSaved = [this] (AudioProcessor& processor) { return settingsDifferFromSaved (processor); };
    editWatcher.isMarked = [this] { return hasChangedSinceSaved(); };
    editWatcher.onEdited = [this] { changed(); };

    newDocument();
    graph.addListener (this);

    // On the message thread, and not from inside a rebuild, however a plug-in reports it
    latencyWatcher.getProcessors = [this] { return getPluginProcessors(); };
    latencyWatcher.onLatencyChanged = [this] { graph.rebuild(); };

    // A Tuner set to show its window when muted, e.g. from a footswitch: brought forward, and put
    // away again after if it wasn't open before
    TunerNode::setShowHandler (this, [weakSelf = WeakReference<PluginGraph> (this)] (TunerNode& tuner, bool show)
    {
        auto* self = weakSelf.get();
        if (self == nullptr)
            return;

        for (auto* node : self->graph.getNodes())
        {
            if (node->getProcessor() != &tuner)
                continue;

            if (show)
            {
                const bool wasOpen = self->isWindowShowing (*node, PluginWindow::Type::normal);
                node->properties.set ("tunerOpenedForMute", ! wasOpen);
                if (auto* w = self->getOrCreateWindowFor (node, PluginWindow::Type::normal))
                    w->toFront (false);
            }
            else if (node->properties["tunerOpenedForMute"])
            {
                node->properties.remove ("tunerOpenedForMute");
                self->closeWindowFor (*node, PluginWindow::Type::normal);
            }
        }
    });

    // A locked layout's backdrop shows on the Space its windows are on, once that Space is shown
    backdrop.onActiveSpaceChanged = [weakSelf = WeakReference<PluginGraph> (this)]
    {
        if (auto* self = weakSelf.get())
            self->updateBackdropSoon();
    };

    displayChangeNotifier = createMacOSDisplayChangeNotifier ([weakSelf = WeakReference<PluginGraph> (this)]
    {
        if (auto* self = weakSelf.get())
        {
            // Those macOS moves to fit, e.g. around the Dock, go back where they were, now and as
            // it moves them, as do those it put on the main display while theirs was away
            PluginWindow::screenParametersChanged();

            for (auto* w : self->activePluginWindows)
            {
                w->returnToSavedDisplay();
                w->returnToSavedPlace();
            }

            self->updateBackdropSoon();
        }
    });
}

PluginGraph::~PluginGraph()
{
    TunerNode::removeShowHandler (this);
    graph.removeListener (this);
    graph.removeChangeListener (this);
    closeAnyOpenPluginWindows();
    stopWatchingPluginStates();
    stopWatchingLatencies();
    bypassedLatencyTimer.stopTimer();
    graph.clear();
    keptForLoad.clear();
}

//==============================================================================
PluginGraph::Topology PluginGraph::getTopology() const
{
    Topology topology;

    for (auto* node : graph.getNodes())
        if (auto* processor = node->getProcessor())
            topology.nodes.emplace_back (node->nodeID, processor->getBusesLayout());

    topology.connections = graph.getConnections();
    return topology;
}

void PluginGraph::updateSingleInputs()
{
    std::map<NodeID, int> wired;   // which of a node's first two inputs have wires, as bits

    // A capture tool's don't count: they're silent, and only say what it captures
    const auto isFromCapture = [this] (const AudioProcessorGraph::Connection& c)
    {
        auto* source = graph.getNodeForId (c.source.nodeID);
        return source != nullptr && dynamic_cast<CaptureTool*> (source->getProcessor()) != nullptr;
    };

    for (const auto& c : graph.getConnections())
        if ((c.destination.channelIndex == 0 || c.destination.channelIndex == 1) && ! isFromCapture (c))
            wired[c.destination.nodeID] |= 1 << c.destination.channelIndex;

    for (auto* node : graph.getNodes())
    {
        if (auto* effect = dynamic_cast<Curve::HasSingleInput*> (node->getProcessor()))
        {
            const auto found = wired.find (node->nodeID);
            const int inputs = found != wired.end() ? found->second : 0;
            effect->setSingleInput (inputs == 1 ? 0 : inputs == 2 ? 1 : -1);
        }
    }
}

void PluginGraph::listenForEdits()
{
    updateSingleInputs();
    lastTopology = getTopology();
    graph.addChangeListener (this);
    watchLatencies();
    editWatcher.reset();
}

void PluginGraph::stopWatchingLatencies()
{
    for (auto* node : graph.getNodes())
    {
        node->getProcessor()->removeListener (&latencyWatcher);
        editWatcher.forget (*node->getProcessor());
    }
}

// Not the graph's own input and output nodes, whose latency is always none
Array<AudioProcessor*> PluginGraph::getPluginProcessors() const
{
    Array<AudioProcessor*> processors;

    for (auto* node : graph.getNodes())
        if (auto* processor = node->getProcessor())
            if (dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (processor) == nullptr)
                processors.add (processor);

    return processors;
}

void PluginGraph::watchLatencies()
{
    const auto processors = getPluginProcessors();
    latencyWatcher.remember (processors);

    for (auto* processor : processors)
        processor->addListener (&latencyWatcher);   // once each, if it's already watched

    editWatcher.watch (processors);
}

bool PluginGraph::settingsDifferFromSaved (AudioProcessor& processor) const
{
    for (auto* node : graph.getNodes())
    {
        if (node->getProcessor() != &processor)
            continue;

        // Added since: the preset's marked as changed for that
        const auto saved = statesAsSaved.find (node->nodeID.uid);

        if (saved == statesAsSaved.end())
            return false;

        MemoryBlock now;
        processor.getStateInformation (now);
        const auto text = now.toBase64Encoding();

        return text != saved->second.reported
            && Curve::withoutPlace (text) != Curve::withoutPlace (saved->second.reported);
    }

    return false;
}

void PluginGraph::changeListenerCallback (ChangeBroadcaster*)
{
    if (auto topology = getTopology(); ! (topology == lastTopology))
    {
        updateSingleInputs();
        lastTopology = std::move (topology);
        changed();
        watchLatencies();
    }

    for (int i = activePluginWindows.size(); --i >= 0;)
    {
        if (! graph.getNodes().contains (activePluginWindows.getUnchecked (i)->node))
        {
            activePluginWindows.remove (i);
            updateBackdropSoon();
        }
    }
}

AudioProcessorGraph::Node::Ptr PluginGraph::addPinnedNode (std::unique_ptr<AudioProcessor> processor, std::optional<NodeID> nodeID,
                                                           AudioProcessorGraph::UpdateKind updateKind)
{
    auto node = graph.addNode (std::move (processor), nodeID, AudioProcessorGraph::UpdateKind::none);

    if (node != nullptr)
        Curve::MultiCore::applyToNode (*node);

    if (node != nullptr && isMaster() && isMasterBusNode (*node->getProcessor()))
        node->setLiveSource (true);

    if (auto* capture = node != nullptr ? dynamic_cast<CaptureTool*> (node->getProcessor()) : nullptr)
    {
        // Connected in a loop, which the graph would otherwise break somewhere in what's playing
        node->setInputsLeftOut (true);
        capture->getSource = [weakSelf = WeakReference<PluginGraph> (this), id = node->nodeID]
        {
            auto* self = weakSelf.get();
            return self != nullptr ? self->getCaptureSource (id) : CaptureSource();
        };
        capture->openInLoader = [weakSelf = WeakReference<PluginGraph> (this), id = node->nodeID] (const File& file)
        {
            if (auto* self = weakSelf.get())
                self->openCaptured (file, id);
        };
    }

    if (updateKind != AudioProcessorGraph::UpdateKind::none)
        graph.rebuild();

    return node;
}

CaptureSource PluginGraph::getCaptureSource (NodeID tool)
{
    CaptureSource source;
    source.tool = tool;
    auto* toolNode = graph.getNodeForId (tool);
    const auto toolName = toolNode != nullptr ? toolNode->getProcessor()->getName() : String();
    const bool isMono = toolNode != nullptr && toolNode->getProcessor()->getTotalNumOutputChannels() == 1;

    auto found = IRCapturePath::find (graph.getConnections(), tool, [this] (NodeID id) { return isNodeMuted (id); });
    source.connections = std::move (found.connections);

    if (found.nodes.empty())
        source.error = found.blockedByMute ? "A plug-in in the loop is muted"
                                           : "Connect " + toolName + (isMono ? "'s output to the first plug-in, and the last plug-in's output back to it"
                                                                                   : "'s outputs to the first plug-in, and the last plug-in's outputs back to it");

    // These play or record sound of their own, or would write files
    static const StringArray leftOut { "Looper", "Loop Player", "Player", "Metronome", "Audio Recorder", "IR Capture", "NAM Capture" };

    for (auto id : found.nodes)
    {
        auto* node = graph.getNodeForId (id);
        auto* instance = node != nullptr ? dynamic_cast<AudioPluginInstance*> (node->getProcessor()) : nullptr;

        if (instance == nullptr)
            continue;

        CaptureSource::Item item;
        item.id = id;
        item.description = instance->getPluginDescription();
        item.name = getNodeDisplayName (id);

        if (item.description.pluginFormatName == Curve::AudioConstants::internalPluginFormat && leftOut.contains (instance->getName()))
        {
            source.error = item.name + " can't be captured. Connect " + toolName + " around it";
            return source;
        }

        instance->getStateInformation (item.state);
        item.layout = instance->getBusesLayout();
        item.latency = instance->getLatencySamples();
        item.usesHostBypass = node->usesHostBypass();
        // One bypassed only to compare, with every other effect, is captured as it is otherwise
        item.bypassed = node->isBypassed() && bypassedForComparison.count (id.uid) == 0;
        source.items.push_back (std::move (item));
    }

    source.create = [&formats = formatManager] (const PluginDescription& description, double rate, int blockSize, CaptureSource::Created created)
    {
        formats.createPluginInstanceAsync (description, rate, blockSize,
                                           callOnMessageThread ([created] (std::unique_ptr<AudioPluginInstance> instance, const String& error)
                                           {
                                               if (instance != nullptr)
                                                   PluginChangeWatcher::noteCreated (instance->getPluginDescription());

                                               created (std::move (instance), error);
                                           }));
    };

    source.makeGraph = [tempo = getTransport().getTempo(), signature = getTransport().getTimeSignature()]() -> std::unique_ptr<AudioProcessorGraph>
    {
        auto copy = std::make_unique<TransportGraph>();
        copy->transport.setTempo (tempo);
        copy->transport.setTimeSignature (signature);
        return copy;
    };

    source.waitUntilReady = [] (AudioProcessor& processor, int milliseconds)
    {
        if (auto* ir = dynamic_cast<IRLoaderNode*> (&processor))                return ir->waitUntilLoaded (milliseconds);
        if (auto* matrix = dynamic_cast<MatrixConvolverNode*> (&processor))     return matrix->waitUntilLoaded (milliseconds);
        if (auto* nam = dynamic_cast<NamLoaderNode*> (&processor))              return nam->waitUntilLoaded (milliseconds);
        if (auto* room = dynamic_cast<SpeakerEmulationNode*> (&processor))      return room->waitUntilBuilt (milliseconds);
        return true;
    };

    return source;
}

static void startWithMonoInput (AudioPluginInstance&);

void PluginGraph::openCaptured (const File& file, NodeID beside)
{
    // Either is as loud as what was captured
    std::unique_ptr<AudioPluginInstance> loader;

    if (auto* tool = graph.getNodeForId (beside); tool != nullptr && dynamic_cast<NamCaptureNode*> (tool->getProcessor()) != nullptr)
    {
        auto nam = std::make_unique<NamLoaderNode>();
        nam->getOutputModeParameter().set (0.0f);   // Raw
        nam->setFile (file);
        startWithMonoInput (*nam);
        loader = std::move (nam);
    }
    else
    {
        auto ir = std::make_unique<IRLoaderNode>();
        ir->getAutoLevelParameter().set (0.0f);
        ir->setFile (file);
        loader = std::move (ir);
    }

    const auto position = getNodePosition (beside);

    if (auto node = addPinnedNode (std::move (loader)))
    {
        node->properties.set ("x", jlimit (0.05, 0.95, position.x));
        node->properties.set ("y", jlimit (0.05, 0.95, position.y + 0.12));
        node->properties.set ("useARA", false);
        changed();

        if (auto* w = getOrCreateWindowFor (node, PluginWindow::Type::normal))
            w->toFront (true);
    }
}

AudioProcessorGraph::Node::Ptr PluginGraph::getNodeForName (const String& name) const
{
    for (auto* node : graph.getNodes())
        if (auto p = node->getProcessor())
            if (p->getName().equalsIgnoreCase (name))
                return node;

    return nullptr;
}

void PluginGraph::addPlugin (const PluginDescriptionAndPreference& desc, Point<double> pos)
{
    juce::WeakReference<PluginGraph> weakSelf (this);

    formatManager.createPluginInstanceAsync (desc.pluginDescription,
                                             graph.getSampleRate(),
                                             graph.getBlockSize(),
                                             callOnMessageThread ([weakSelf, pos, useARA = desc.useARA] (std::unique_ptr<AudioPluginInstance> instance, const String& error)
                                             {
                                                 if (auto* self = weakSelf.get())
                                                     self->addPluginCallback (std::move (instance), error, pos, useARA);
                                             }));
}

void PluginGraph::showCouldNotCreate (const String& error)
{
    auto options = MessageBoxOptions::makeOptionsOk (MessageBoxIconType::WarningIcon,
                                                     TRANS ("Couldn't create plugin"),
                                                     error);

    // Native, as Curve's other prompts are, and brought forward: Curve stays in the background,
    // which would leave the box behind other apps' windows
    Process::makeForegroundProcess();
    messageBox = NativeMessageBox::showScopedAsync (options, nullptr);
}

bool PluginGraph::prepareNewInstance (std::unique_ptr<AudioPluginInstance>& instance,
                                      PluginDescriptionAndPreference::UseARA useARA)
{
    // Its code stays loaded until Curve quits, so an update to it needs a restart
    PluginChangeWatcher::noteCreated (instance->getPluginDescription());

   #if JUCE_PLUGINHOST_ARA
    if (useARA == PluginDescriptionAndPreference::UseARA::yes
        && instance->getPluginDescription().hasARAExtension)
    {
        instance = std::make_unique<ARAPluginInstanceWrapper> (std::move (instance));
    }
   #else
    ignoreUnused (useARA);
   #endif

    // A meter starts as a branch: its output stays off until I/O configuration enables it
    if (dynamic_cast<MeterNode*> (instance.get()) == nullptr)
        instance->enableAllBuses();

    // A plug-in with many outputs, such as a multi-output instrument, starts with only its main
    // output, as a DAW loads it, so it isn't a wide block of pins. Configure Audio I/O turns the
    // others on. Inputs stay on, so a sidechain can be connected. One that can't turn its extra
    // outputs off keeps them running, with their pins hidden
    if (instance->getPluginDescription().pluginFormatName != Curve::AudioConstants::internalPluginFormat
        && instance->getBusCount (false) > 1)
    {
        auto layout = instance->getBusesLayout();

        for (int i = 1; i < layout.outputBuses.size(); ++i)
            layout.outputBuses.getReference (i) = AudioChannelSet::disabled();

        return ! instance->setBusesLayout (layout);
    }

    return false;
}

// The NAM Loader, Guitar Amp and Bass Amp mix a stereo input to mono, so they start with one input: a guitar
// connected to only one of two would reach the amp at half its level
static void startWithMonoInput (AudioPluginInstance& instance)
{
    if (dynamic_cast<NamLoaderNode*> (&instance) == nullptr && dynamic_cast<GuitarAmpNode*> (&instance) == nullptr
        && dynamic_cast<BassAmpNode*> (&instance) == nullptr)
        return;

    auto layout = instance.getBusesLayout();
    layout.inputBuses.getReference (0) = AudioChannelSet::mono();
    instance.setBusesLayout (layout);
}

void PluginGraph::addPluginCallback (std::unique_ptr<AudioPluginInstance> instance,
                                     const String& error,
                                     Point<double> pos,
                                     PluginDescriptionAndPreference::UseARA useARA)
{
    if (instance == nullptr)
    {
        showCouldNotCreate (error);
    }
    else
    {
        const bool hideExtraOutputs = prepareNewInstance (instance, useARA);
        startWithMonoInput (*instance);
        const auto numOutputBuses = instance->getBusCount (false);

        if (auto node = addPinnedNode (std::move (instance)))
        {
            node->properties.set ("x", pos.x);
            node->properties.set ("y", pos.y);
            node->properties.set ("useARA", useARA == PluginDescriptionAndPreference::UseARA::yes);

            if (hideExtraOutputs)
                for (int i = 1; i < numOutputBuses; ++i)
                    setBusHidden (node->nodeID, false, i, true);

            changed();
        }
    }
}

bool PluginGraph::canBeReplaced (AudioProcessor& processor)
{
    return dynamic_cast<AudioPluginInstance*> (&processor) != nullptr
        && dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (&processor) == nullptr
        && ! isConfiguredByAudioSettings (processor)
        && ! isMasterBusNode (processor)
        && ! isTool (processor);
}

void PluginGraph::replaceNode (NodeID nodeID, const PluginDescriptionAndPreference& desc,
                               std::function<void (const String&)> onReplaced)
{
    auto* node = graph.getNodeForId (nodeID);

    if (node == nullptr || ! canBeReplaced (*node->getProcessor()))
        return;

    // The old node plays on while the new plug-in is made. If a preset is loaded meanwhile, or the
    // node is deleted, the new one isn't wanted
    juce::WeakReference<PluginGraph> weakSelf (this);
    auto* oldProcessor = node->getProcessor();

    formatManager.createPluginInstanceAsync (desc.pluginDescription,
                                             graph.getSampleRate(),
                                             graph.getBlockSize(),
                                             callOnMessageThread ([weakSelf, nodeID, oldProcessor, generation = restoreGeneration,
                                                                   useARA = desc.useARA, onDone = std::move (onReplaced)]
                                                                  (std::unique_ptr<AudioPluginInstance> instance, const String& error)
                                             {
                                                 auto* self = weakSelf.get();

                                                 if (self == nullptr || self->restoreGeneration != generation)
                                                     return;

                                                 auto* old = self->graph.getNodeForId (nodeID);

                                                 if (old == nullptr || old->getProcessor() != oldProcessor)
                                                     return;

                                                 if (instance == nullptr)
                                                     self->showCouldNotCreate (error);
                                                 else
                                                     self->finishReplacing (nodeID, std::move (instance), useARA, onDone);
                                             }));
}

static Curve::NodeReplacement::Pins getPins (AudioProcessor& processor)
{
    Curve::NodeReplacement::Pins pins;

    for (int i = 0; i < processor.getBusCount (true); ++i)
        pins.inputBuses.push_back (processor.getChannelCountOfBus (true, i));

    for (int i = 0; i < processor.getBusCount (false); ++i)
        pins.outputBuses.push_back (processor.getChannelCountOfBus (false, i));

    pins.acceptsMidi = processor.acceptsMidi();
    pins.producesMidi = processor.producesMidi();
    return pins;
}

// What a replacing node keeps of its windows: where they are, and Keep on Top. Not their size,
// crop or compact view, which were of the old plug-in's editor
static StringArray getWindowPlacementProps (PluginWindow::Type type)
{
    return { PluginWindow::getLastXProp (type), PluginWindow::getLastYProp (type),
             PluginWindow::getDisplayProp (type), PluginWindow::getDisplayXProp (type), PluginWindow::getDisplayYProp (type),
             PluginWindow::getStackProp (type), PluginWindow::getOnTopProp (type) };
}

static String getHiddenPortToken (bool isInput, int busIndex);

void PluginGraph::finishReplacing (NodeID oldID, std::unique_ptr<AudioPluginInstance> instance,
                                   PluginDescriptionAndPreference::UseARA useARA,
                                   const std::function<void (const String&)>& onReplaced)
{
    namespace NR = Curve::NodeReplacement;
    using UpdateKind = AudioProcessorGraph::UpdateKind;

    auto old = AudioProcessorGraph::Node::Ptr (graph.getNodeForId (oldID));
    jassert (old != nullptr);

    const bool hideExtraOutputs = prepareNewInstance (instance, useARA);
    const auto oldPins = getPins (*old->getProcessor());

    // As a new plug-in does, unless the old one's right input is connected, which would be left out
    const auto currentConnections = graph.getConnections();
    const bool usesRightInput = ! oldPins.inputBuses.empty() && oldPins.inputBuses.front() > 1
                             && std::any_of (currentConnections.begin(), currentConnections.end(), [oldID] (const auto& c)
                                             { return c.destination.nodeID == oldID && c.destination.channelIndex == 1; });

    if (! usesRightInput)
        startWithMonoInput (*instance);

    const auto newPins = getPins (*instance);
    auto& newProcessor = *instance;

    // Its windows, closed first so where they were is in its properties, and opened again for the new one
    std::vector<PluginWindow::Type> openWindows;

    for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
    {
        const auto type = (PluginWindow::Type) i;

        if (hasWindowFor (*old, type))
        {
            if (getWindowCropEditingNode() == oldID)
                setWindowCropEditing (oldID, false);

            openWindows.push_back (type);
            closeWindowFor (*old, type);
        }
    }

    // What the node is set to, apart from its name, kept
    NamedValueSet kept;

    for (const auto& prop : { Identifier ("x"), Identifier ("y"), Identifier (freePositionProp),
                              Identifier (hiddenFromPanelProp), Identifier (shownInPanelProp), Identifier (varyBySceneProp),
                              Identifier (livePathsWaitProp) })
        if (old->properties.contains (prop))
            kept.set (prop, old->properties[prop]);

    for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        for (const auto& prop : getWindowPlacementProps ((PluginWindow::Type) i))
            if (old->properties.contains (prop))
                kept.set (prop, old->properties[prop]);

    // In place of a locked window, the new one's locked there; of one still to be put in place, free
    for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        if (const auto prop = PluginWindow::getLeftFreeProp ((PluginWindow::Type) i); old->properties.contains (prop))
            kept.set (prop, old->properties[prop]);

    const bool wasBypassed = old->isBypassed();
    const bool wasBypassedToCompare = bypassedForComparison.count (oldID.uid) > 0;   // by Bypass All, to turn back on
    const bool wasMuted = old->properties[mutedProp];
    const bool usedCurveBypass = old->properties[usesCurveBypassProp];

    // Its connections, moved
    std::vector<NR::Connection> connections;

    for (const auto& c : graph.getConnections())
        connections.push_back ({ c.source.nodeID.uid, c.source.channelIndex, c.destination.nodeID.uid, c.destination.channelIndex });

    // Its MIDI mappings: bypass and mute, and the parameters the new plug-in has too, by ID
    std::vector<MidiMapping> mappings;
    int mappingsLeft = 0;

    for (const auto& m : midiMappings.getMappings())
    {
        if (! m.target.isNodeTarget() || m.target.nodeID != oldID)
            continue;

        auto moved = m;

        if (m.target.kind == MidiMappingTarget::Kind::parameter)
        {
            AudioProcessorParameter* param = nullptr;

            if (m.target.paramID.isNotEmpty())
                for (auto* p : newProcessor.getParameters())
                    if (getParameterIdentifier (*p) == m.target.paramID)
                        param = p;

            if (param == nullptr)
            {
                ++mappingsLeft;
                continue;
            }

            moved.target.paramIndex = param->getParameterIndex();
        }

        mappings.push_back (moved);
    }

    // The window layout's entry for it, as far as the new one keeps
    std::optional<NamedValueSet> laidOut;

    if (const auto saved = savedLayout.find (oldID.uid); saved != savedLayout.end())
    {
        NamedValueSet placement;

        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        {
            const auto type = (PluginWindow::Type) i;
            auto props = getWindowPlacementProps (type);
            props.add (PluginWindow::getOpenProp (type));

            for (const auto& prop : props)
                if (saved->second.contains (prop))
                    placement.set (prop, saved->second[prop]);
        }

        laidOut = std::move (placement);
        savedLayout.erase (saved);
    }

    // Swapped with one rebuild, so it never plays with half its connections
    removeNode (oldID, UpdateKind::none);
    old = nullptr;

    auto node = addPinnedNode (std::move (instance), std::nullopt, UpdateKind::none);

    if (node == nullptr)
    {
        graph.rebuild();
        changed();
        return;
    }

    const auto newID = node->nodeID;
    const auto mapped = NR::mapConnections (connections, oldID.uid, newID.uid, oldPins, newPins);
    int connectionsLeft = mapped.numDropped;

    for (const auto& [name, value] : kept)
        node->properties.set (name, value);

    node->setLivePathsWait (node->properties[livePathsWaitProp]);
    node->properties.set ("useARA", useARA == PluginDescriptionAndPreference::UseARA::yes);

    // Its outputs past the first hidden, as a new plug-in's are: what was connected to them isn't
    // moved, and counts as left behind
    int firstHiddenOutput = std::numeric_limits<int>::max();

    if (hideExtraOutputs && newPins.outputBuses.size() > 1)
    {
        StringArray tokens;

        for (int i = 1; i < (int) newPins.outputBuses.size(); ++i)
            tokens.add (getHiddenPortToken (false, i));

        node->properties.set (hiddenPortsProp, tokens.joinIntoString (" "));
        firstHiddenOutput = newProcessor.getChannelCountOfBus (false, 0);
    }

    for (const auto& c : mapped.connections)
    {
        const bool fromHidden = c.sourceNode == newID.uid && c.sourceChannel != AudioProcessorGraph::midiChannelIndex
                             && c.sourceChannel >= firstHiddenOutput;

        if (fromHidden || ! graph.addConnection ({ { NodeID (c.sourceNode), c.sourceChannel }, { NodeID (c.destNode), c.destChannel } }, UpdateKind::none))
            ++connectionsLeft;
    }

    updateSingleInputs();

    // Bypassed and muted as the old one was before it first plays: the rebuild starts it so,
    // rather than fading from it playing
    if (usedCurveBypass)
        setNodeUsesCurveBypass (newID, true);

    if (wasBypassedToCompare && canBeBypassed (newProcessor))
    {
        bypassedForComparison.insert (newID.uid);
        const ScopedValueSetter<bool> comparing (isApplyingComparison, true);
        setNodeBypassed (newID, true);
    }
    else if (wasBypassed || wasBypassedToCompare)
    {
        setNodeBypassed (newID, true);
    }

    // Muted: it's never been heard, so there's nothing to ring out
    if (wasMuted)
    {
        node->properties.set (mutedProp, true);
        node->setOutputMuted (true);
        newProcessor.suspendProcessing (true);
    }

    graph.rebuild();

    for (auto m : mappings)
    {
        m.target.nodeID = newID;
        midiMappings.assign (m);
    }

    if (laidOut.has_value())
        savedLayout[newID.uid] = std::move (*laidOut);

    watchLatencies();

    Array<Component*> reopened;

    for (const auto type : openWindows)
        if (auto* window = getOrCreateWindowFor (node.get(), type))
            reopened.add (window);

    if (! reopened.isEmpty())
        WindowArrangement::bringToFront (reopened);

    changed();

    if (onReplaced != nullptr)
    {
        StringArray left;

        if (connectionsLeft > 0)
            left.add (String (connectionsLeft) + (connectionsLeft == 1 ? " connection" : " connections"));

        if (mappingsLeft > 0)
            left.add (String (mappingsLeft) + (mappingsLeft == 1 ? " MIDI mapping" : " MIDI mappings"));

        onReplaced (left.isEmpty() ? String() : left.joinIntoString (" and ") + " didn't fit the new plug-in");
    }
}

void PluginGraph::setNodePosition (NodeID nodeID, Point<double> pos)
{
    if (auto* n = graph.getNodeForId (nodeID))
    {
        // Past the graph's edges once it's been made smaller, which the editor shows at the edge
        n->properties.set ("x", jmax (0.0, pos.x));
        n->properties.set ("y", jmax (0.0, pos.y));
    }
}

void PluginGraph::keepNodePositionsForEditorSize (Point<int> newSize)
{
    if (editorSize.x <= 0 || editorSize.y <= 0 || newSize.x <= 0 || newSize.y <= 0 || newSize == editorSize)
        return;

    const auto scaleX = editorSize.x / (double) newSize.x, scaleY = editorSize.y / (double) newSize.y;

    for (auto* node : graph.getNodes())
    {
        node->properties.set ("x", (double) node->properties["x"] * scaleX);
        node->properties.set ("y", (double) node->properties["y"] * scaleY);
    }

    editorSize = newSize;
}

// For a preset without the editor's size, from before it was saved: the size its positions were
// taken against, the editor's as it loaded, so it's compared with the graph as it is
static void setEditorSizeIfMissing (XmlElement& graphXml, Point<int> size)
{
    if (size.x > 0 && size.y > 0 && ! graphXml.hasAttribute (Curve::Scenes::editorWidthAttribute))
    {
        graphXml.setAttribute (Curve::Scenes::editorWidthAttribute, size.x);
        graphXml.setAttribute (Curve::Scenes::editorHeightAttribute, size.y);
    }
}

Point<double> PluginGraph::getNodePosition (NodeID nodeID) const
{
    if (auto* n = graph.getNodeForId (nodeID))
        return { static_cast<double> (n->properties ["x"]),
                 static_cast<double> (n->properties ["y"]) };

    return {};
}

void PluginGraph::setNodePositionFree (NodeID nodeID, bool isFree)
{
    if (auto* n = graph.getNodeForId (nodeID))
    {
        if (isFree)
            n->properties.set (freePositionProp, true);
        else
            n->properties.remove (freePositionProp);
    }
}

bool PluginGraph::isNodePositionFree (NodeID nodeID) const
{
    auto* n = graph.getNodeForId (nodeID);
    return n != nullptr && n->properties[freePositionProp];
}

// Hidden ports are stored as tokens such as "in1 outMidi"
static String getHiddenPortToken (bool isInput, int busIndex)
{
    return (isInput ? "in" : "out") + (busIndex == PluginGraph::midiBus ? String ("Midi") : String (busIndex));
}

void PluginGraph::setBusHidden (NodeID nodeID, bool isInput, int busIndex, bool shouldBeHidden)
{
    auto* n = graph.getNodeForId (nodeID);

    if (n == nullptr || isBusHidden (nodeID, isInput, busIndex) == shouldBeHidden)
        return;

    auto tokens = StringArray::fromTokens (n->properties[hiddenPortsProp].toString(), false);
    const auto token = getHiddenPortToken (isInput, busIndex);

    if (shouldBeHidden)
        tokens.add (token);
    else
        tokens.removeString (token);

    if (tokens.isEmpty())
        n->properties.remove (hiddenPortsProp);
    else
        n->properties.set (hiddenPortsProp, tokens.joinIntoString (" "));

    if (shouldBeHidden)
    {
        auto& processor = *n->getProcessor();
        int firstChannel = 0, numChannels = 1;

        if (busIndex == midiBus)
        {
            firstChannel = AudioProcessorGraph::midiChannelIndex;
        }
        else
        {
            for (int i = 0; i < busIndex; ++i)
                firstChannel += processor.getChannelCountOfBus (isInput, i);

            numChannels = processor.getChannelCountOfBus (isInput, busIndex);
        }

        for (const auto& c : graph.getConnections())
        {
            const auto& end = isInput ? c.destination : c.source;

            if (end.nodeID == nodeID && end.channelIndex >= firstChannel && end.channelIndex < firstChannel + numChannels)
                graph.removeConnection (c);
        }
    }

    changed();
}

bool PluginGraph::isBusHidden (NodeID nodeID, bool isInput, int busIndex) const
{
    auto* n = graph.getNodeForId (nodeID);

    return n != nullptr
        && StringArray::fromTokens (n->properties[hiddenPortsProp].toString(), false)
               .contains (getHiddenPortToken (isInput, busIndex));
}

//==============================================================================
// The graph deletes removed nodes up to 500ms later (with its old render sequence),
// so deactivate loopback nodes now, or the tap health check rebuilds the tap for
// nodes that are already gone.
static void deactivateIfLoopback (AudioProcessorGraph::Node& node)
{
    if (auto* loopback = dynamic_cast<OutputInterfaceLoopbackNode*> (node.getProcessor()))
        loopback->setActiveState (false);
}

void PluginGraph::removeNode (NodeID nodeID, AudioProcessorGraph::UpdateKind update)
{
    if (auto node = graph.getNodeForId (nodeID))
        deactivateIfLoopback (*node);

    if (auto node = graph.getNodeForId (nodeID))
    {
        node->getProcessor()->removeListener (this);
        node->getProcessor()->removeListener (&latencyWatcher);
        latencyWatcher.forget (*node->getProcessor());
        editWatcher.forget (*node->getProcessor());
    }

    midiMappings.removeForNode (nodeID);
    statesAsSaved.erase (nodeID.uid);
    bypassedForComparison.erase (nodeID.uid);
    ringOutEnds.erase (nodeID.uid);
    graph.removeNode (nodeID, update);
}

void PluginGraph::clear()
{
    bypassedForComparison.clear();
    windowsLocked = false; // A new graph's windows are free, until its scene says otherwise
    ++restoreGeneration;
    pendingAsyncRestores = 0;
    pluginsFailedToRestore.clear();
    pluginsMissingFromLoad.clear();
    restoredConnections.clear();
    midiMappings.clear();
    sceneGroup.clear();
    loadedXml.reset();
    savedLayout.clear();
    statesAsSaved.clear();
    ringOutEnds.clear();
    stopTimer();

    closeAnyOpenPluginWindows();

    for (auto* node : graph.getNodes())
        deactivateIfLoopback (*node);

    stopWatchingPluginStates();
    stopWatchingLatencies();
    graph.clear();
    keptForLoad.clear();   // from a load that hadn't finished
    changed();
}

bool PluginGraph::canBeBypassed (AudioProcessor& processor)
{
    // Nor a node with no audio or MIDI, e.g. the Score Viewer, which has nothing to pass through,
    // nor the ends of the master's bus, which are its I/O
    return dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (&processor) == nullptr
        && ! isMasterBusNode (processor)
        && dynamic_cast<MeterNode*> (&processor) == nullptr
        && dynamic_cast<TunerNode*> (&processor) == nullptr
        && dynamic_cast<CaptureTool*> (&processor) == nullptr
        && (processor.getTotalNumInputChannels() > 0 || processor.getTotalNumOutputChannels() > 0
            || processor.acceptsMidi() || processor.producesMidi());
}

const StringArray& PluginGraph::getToolNames()
{
    // In the order the add menu and the editor's strip show them
    static const StringArray names { "Transport", "Score Viewer", "Music Remote" };
    return names;
}

bool PluginGraph::isToolName (const String& pluginName)
{
    return getToolNames().contains (pluginName);
}

bool PluginGraph::isTool (const AudioProcessor& processor)
{
    if (auto* instance = dynamic_cast<const AudioPluginInstance*> (&processor))
        return instance->getPluginDescription().pluginFormatName == "Internal" && isToolName (processor.getName());

    return false;
}

AudioProcessorGraph::Node* PluginGraph::findTool (const String& pluginName) const
{
    for (auto* node : graph.getNodes())
        if (auto* processor = node->getProcessor(); processor != nullptr && isTool (*processor) && processor->getName() == pluginName)
            return node;

    return nullptr;
}

//==============================================================================
// The master

bool PluginGraph::isMasterBusNode (const AudioProcessor& processor)
{
    return dynamic_cast<const MasterBusNode*> (&processor) != nullptr;
}

bool PluginGraph::isMasterBusNodeName (const String& pluginName)
{
    return pluginName == MasterBusNode::masterName || pluginName == MasterBusNode::fromPresetName;
}

bool PluginGraph::allowsMasterBusNode (const String& pluginName) const
{
    return pluginName == (isMaster() ? MasterBusNode::fromPresetName : MasterBusNode::masterName);
}

bool PluginGraph::allowsNode (const String& pluginName) const
{
    if (isMasterBusNodeName (pluginName))
        return allowsMasterBusNode (pluginName);

    return ! (isMaster() && pluginName == Curve::AudioConstants::audioInputName);
}

AudioProcessorGraph::Node* PluginGraph::findMasterBusNode() const
{
    for (auto* node : graph.getNodes())
        if (auto* processor = node->getProcessor(); processor != nullptr && isMasterBusNode (*processor))
            return node;

    return nullptr;
}

bool PluginGraph::sendsToMaster() const
{
    if (isMaster())
        return false;

    auto* node = findMasterBusNode();
    return node != nullptr && ! (bool) node->properties[mutedProp];
}

void PluginGraph::applyMasterBusWidth()
{
    auto* node = findMasterBusNode();
    auto* busNode = node != nullptr ? dynamic_cast<MasterBusNode*> (node->getProcessor()) : nullptr;

    if (busNode == nullptr)
        return;

    const bool isSend = busNode->getEnd() == MasterBusNode::End::master;
    const auto channels = isSend ? busNode->getTotalNumInputChannels() : busNode->getTotalNumOutputChannels();

    if (channels == MasterBusNode::getBusChannelSet().size())
        return;

    // As Configure Audio I/O changes a node's channels: the graph released and prepared again around it
    const auto sampleRate = graph.getSampleRate();
    const auto blockSize = graph.getBlockSize();
    const bool wasPrepared = sampleRate > 0.0 && blockSize > 0;

    graph.suspendProcessing (true);

    if (wasPrepared)
        graph.releaseResources();

    busNode->applyBusWidth();

    if (wasPrepared)
        graph.prepareToPlay (sampleRate, blockSize);

    graph.removeIllegalConnections();
    graph.suspendProcessing (false);
    changed();
}

bool PluginGraph::hasNodeFor (const AudioProcessor& processor) const
{
    const auto& nodes = graph.getNodes();
    return std::any_of (nodes.begin(), nodes.end(), [&processor] (auto* node) { return node->getProcessor() == &processor; });
}

bool PluginGraph::changeNodeBuses (AudioProcessor& processor, const std::function<void()>& change)
{
    if (! hasNodeFor (processor))
        return false;

    // As applyMasterBusWidth()
    const auto sampleRate = graph.getSampleRate();
    const auto blockSize = graph.getBlockSize();
    const bool wasPrepared = sampleRate > 0.0 && blockSize > 0;

    graph.suspendProcessing (true);

    if (wasPrepared)
        graph.releaseResources();

    change();

    if (wasPrepared)
        graph.prepareToPlay (sampleRate, blockSize);

    graph.removeIllegalConnections();
    graph.suspendProcessing (false);
    changed();
    return true;
}

bool PluginGraph::usesAudioInput() const
{
    using IONode = AudioProcessorGraph::AudioGraphIOProcessor;

    const auto isFromInput = [this] (const AudioProcessorGraph::Connection& connection)
    {
        const auto* node = graph.getNodeForId (connection.source.nodeID);
        const auto* io = node != nullptr ? dynamic_cast<const IONode*> (node->getProcessor()) : nullptr;
        return io != nullptr && io->getType() == IONode::audioInputNode;
    };

    for (const auto& connection : graph.getConnections())
        if (isFromInput (connection))
            return true;

    // Its connections are made once it has loaded
    if (pendingAsyncRestores > 0)
        for (const auto& connection : restoredConnections)
            if (graph.getNodeForId (connection.destination.nodeID) == nullptr && isFromInput (connection))
                return true;

    return false;
}

File PluginGraph::getMasterPresetsDirectory()
{
    return getPresetsDirectory().getChildFile ("Master");
}

Array<File> PluginGraph::getMasterPresetFiles()
{
    auto files = getMasterPresetsDirectory().findChildFiles (File::findFiles, false, getFilenameWildcard());
    files.sort();
    return files;
}

bool PluginGraph::isConfiguredByAudioSettings (AudioProcessor& processor)
{
    using IONode = AudioProcessorGraph::AudioGraphIOProcessor;

    if (auto* ioNode = dynamic_cast<IONode*> (&processor))
        return ioNode->getType() == IONode::audioInputNode || ioNode->getType() == IONode::audioOutputNode;

    if (auto* plugin = dynamic_cast<AudioPluginInstance*> (&processor))
        return plugin->getPluginDescription().category == "Audio I/O";

    return false;
}

PluginWindow* PluginGraph::getOrCreateWindowFor (AudioProcessorGraph::Node* node, PluginWindow::Type type)
{
    jassert (node != nullptr);

    // One already open, which may be hidden with the others (see togglePluginWindows())
    for (auto* w : activePluginWindows)
    {
        if (w->node.get() == node && w->type == type)
        {
            if (w->isMinimised())
                w->setMinimised (false);

            if (! w->isVisible())
            {
                w->setVisible (true);
                sendChangeMessage();
                updateBackdropSoon();
            }

            return w;
        }
    }

    if (auto* processor = node->getProcessor())
    {
        if (isConfiguredByAudioSettings (*processor))
        {
            getCommandManager().invokeDirectly (CommandIDs::showAudioSettings, false);
            return nullptr;
        }

        if (dynamic_cast<AudioPluginInstance*> (processor) != nullptr)
        {
            // A plug-in has only one editor. If one of these windows still has it, e.g. one of
            // another type, that's shown rather than opening another with JUCE's generic controls,
            // which it falls back to. Only these windows are looked in: the plug-in's own record of
            // its editor can outlive the editor if its editor doesn't clear it
            if (type == PluginWindow::Type::normal)
            {
                if (auto* editor = processor->getActiveEditor())
                {
                    for (auto* existing : activePluginWindows)
                    {
                        if (existing->getContentComponent() == editor)
                        {
                            if (existing->isMinimised())
                                existing->setMinimised (false);

                            existing->setVisible (true);
                            return existing;
                        }
                    }
                }
            }

            // Before it's made, as it opens locked or not
            if (windowsLocked && opensFreeOfLock (*node, type))
                node->properties.set (PluginWindow::getLeftFreeProp (type), true);

            auto* window = activePluginWindows.add (new PluginWindow (node,
                                                                      type,
                                                                      activePluginWindows,
                                                                      getCommandManager().getKeyMappings(),
                                                                      windowsLocked,
                                                                      [weakSelf = WeakReference<PluginGraph> (this)] (const Curve::WindowPlacement::Rect& usable)
                                                                      {
                                                                          auto* self = weakSelf.get();
                                                                          return self != nullptr ? self->getAreaReservedForMaster (usable)
                                                                                                 : Curve::WindowPlacement::Rect();
                                                                      }));
            window->setAlwaysOnTop (pluginWindowsFloating || window->isKeptOnTop());

            window->onClosed = [weakSelf = WeakReference<PluginGraph> (this)]
            {
                if (auto* self = weakSelf.get())
                {
                    self->sendChangeMessage();
                    self->updateBackdropSoon();
                }
            };

            // Its backdrop comes with it, over any of the master's windows in the layout's gaps
            window->onBroughtToFront = [weakSelf = WeakReference<PluginGraph> (this)]
            {
                if (auto* self = weakSelf.get())
                    self->raiseMasterWindowsSoon (RaiseMaster::ifOnlyBackdropCovers);
            };

            // Part of the window layout, which isn't a change to the preset
            window->onCropEditingFinished = [weakSelf = WeakReference<PluginGraph> (this)]
            {
                if (auto* self = weakSelf.get())
                    self->sendChangeMessage();
            };

            window->onBoundsChanged = [weakSelf = WeakReference<PluginGraph> (this)]
            {
                if (auto* self = weakSelf.get())
                    self->updateBackdropSoon();
            };

            // The compact view's choice of controls, and which view shows: part of the window layout
            window->onArrangementChanged = window->onViewSwitched = [weakSelf = WeakReference<PluginGraph> (this)]
            {
                if (auto* self = weakSelf.get())
                    self->sendChangeMessage();
            };

            // After its menu's returned, as the window may be made again
            window->onViewChosen = [weakSelf = WeakReference<PluginGraph> (this), nodeID = node->nodeID] (Curve::WindowView view)
            {
                MessageManager::callAsync ([weakSelf, nodeID, view]
                {
                    if (auto* self = weakSelf.get())
                        self->setWindowView (nodeID, view);
                });
            };

            window->onEqFileDropped = [weakSelf = WeakReference<PluginGraph> (this), nodeID = node->nodeID] (const File& file)
            {
                if (auto* self = weakSelf.get(); self != nullptr && importEqFile != nullptr)
                    importEqFile (*self, nodeID, file);
            };

            // Settings that a plug-in doesn't report, e.g. a choice in a menu
            window->onUsed = [weakSelf = WeakReference<PluginGraph> (this), nodeID = node->nodeID]
            {
                if (auto* self = weakSelf.get())
                    if (auto* used = self->graph.getNodeForId (nodeID))
                        self->editWatcher.windowUsed (*used->getProcessor());
            };

            window->onProgramChosen = [weakSelf = WeakReference<PluginGraph> (this), nodeID = node->nodeID]
            {
                if (auto* self = weakSelf.get())
                    if (auto* used = self->graph.getNodeForId (nodeID))
                        self->editWatcher.changed (*used->getProcessor());
            };

            // Its footswitch, as the node's bypass button
            window->onSetBypassed = [weakSelf = WeakReference<PluginGraph> (this), nodeID = node->nodeID] (bool shouldBypass)
            {
                auto* self = weakSelf.get();

                // In MIDI Learn it picks bypass to learn, as the node's bypass button does
                if (self == nullptr || (self->learnBypassTarget != nullptr && self->learnBypassTarget (nodeID)))
                    return;

                self->setNodeBypassed (nodeID, shouldBypass);
            };

            updateBackdropSoon();
            sendChangeMessage();

            // As its node is named, so a renamed one matches. Its format is in the node's tooltip
            window->setBaseName (getNodeDisplayName (node->nodeID));
            return window;
        }
    }

    return nullptr;
}

void PluginGraph::updatePluginWindowTitles()
{
    for (auto* w : activePluginWindows)
        w->setBaseName (getNodeDisplayName (w->node->nodeID));
}

bool PluginGraph::closeAnyOpenPluginWindows()
{
    backdrop.hide();
    backdropShownOver = {};
    DockIconManager::setPluginWindowsOpen (this, false);

    // The area reserved for the master's windows is free again
    if (auto* preset = presetGraph.get())
        preset->updateBackdropSoon();

    bool wasEmpty = activePluginWindows.isEmpty();
    activePluginWindows.clear();

    if (! wasEmpty)
        sendChangeMessage();

    return ! wasEmpty;
}

// Whether a window layout has a node's window of a type open
static bool isOpenInLayout (const std::map<uint32, NamedValueSet>& layout, uint32 uid, PluginWindow::Type type)
{
    const auto found = layout.find (uid);
    return found != layout.end() && (bool) found->second[Identifier (PluginWindow::getOpenProp (type))];
}

bool PluginGraph::opensFreeOfLock (const AudioProcessorGraph::Node& node, PluginWindow::Type type) const
{
    if (! PluginWindow::isLaidOut (type))
        return false;

    if (node.properties[PluginWindow::getLeftFreeProp (type)])
        return true;

    // One the layout has open is locked, even if it doesn't say where, as an old preset may not
    return ! PluginWindow::hasPlace (node.properties, type)
        && ! isOpenInLayout (savedLayout, node.nodeID.uid, type);
}

void PluginGraph::forgetLeftFree (AudioProcessorGraph::Node& node)
{
    for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        node.properties.remove (PluginWindow::getLeftFreeProp ((PluginWindow::Type) i));
}

bool PluginGraph::hasPluginWindowsLeftFree() const
{
    return windowsLocked && std::any_of (activePluginWindows.begin(), activePluginWindows.end(),
                                         [] (const PluginWindow* w) { return w->isLockable() && w->isLeftFree(); });
}

bool PluginGraph::isWindowLocked (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return windowsLocked && node != nullptr && ! opensFreeOfLock (*node, PluginWindow::Type::normal);
}

void PluginGraph::openPresetPluginWindows()
{
    const auto forEachLaidOut = [this] (auto&& fn)
    {
        for (auto* node : graph.getNodes())
            for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
                if (const auto type = (PluginWindow::Type) i;
                    PluginWindow::isLaidOut (type) && isOpenInLayout (savedLayout, node->nodeID.uid, type))
                    fn (node, type);
    };

    // New windows open on the Space being shown. If those already open, which a scene switch
    // keeps, are all on another, they come to this one first, so the set isn't split between two
    bool opensNew = false;
    forEachLaidOut ([&] (AudioProcessorGraph::Node* node, PluginWindow::Type type)
    {
        opensNew = opensNew || ! hasWindowFor (*node, type);
    });

    if (opensNew && ! activePluginWindows.isEmpty())
    {
        const auto anyOnThisSpace = std::any_of (activePluginWindows.begin(), activePluginWindows.end(),
                                                 [] (PluginWindow* w) { return WindowArrangement::isOnActiveSpace (*w); });

        if (! anyOnThisSpace)
            for (auto* w : activePluginWindows)
                WindowArrangement::moveToActiveSpace (*w);
    }

    forEachLaidOut ([this] (AudioProcessorGraph::Node* node, PluginWindow::Type type)
    {
        getOrCreateWindowFor (node, type);
    });

    // Those already open too: a scene switch keeps them, wherever they've got to behind other apps,
    // or hidden
    showPluginWindows();
    raiseMasterWindowsSoon (RaiseMaster::always);
}

//==============================================================================
// Window layouts

// The node properties a window layout has: those of each window type that's laid out
static const StringArray& getLayoutProps()
{
    static const StringArray props = []
    {
        StringArray p;

        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
            if (const auto type = (PluginWindow::Type) i; PluginWindow::isLaidOut (type))
                p.addArray (PluginWindow::getArrangementProps (type));

        return p;
    }();

    return props;
}

static bool isOpenProp (const String& name)    { return name.startsWith ("uiopen_"); }

NamedValueSet PluginGraph::readLayout (const XmlElement& node)
{
    NamedValueSet layout;

    // Not a window that isn't open, which is as if it had nothing
    for (const auto& prop : getLayoutProps())
        if (node.hasAttribute (prop) && ! (isOpenProp (prop) && ! node.getBoolAttribute (prop)))
            layout.set (prop, node.getStringAttribute (prop));

    return layout;
}

NamedValueSet PluginGraph::readLayout (const NamedValueSet& properties)
{
    NamedValueSet layout;

    // As text, as read from a file, so the two compare
    for (const auto& prop : getLayoutProps())
        if (const auto* value = properties.getVarPointer (prop); value != nullptr && ! (isOpenProp (prop) && ! (bool) *value))
            layout.set (prop, value->toString());

    return layout;
}

void PluginGraph::writeLayout (const NamedValueSet& layout, XmlElement& node)
{
    for (const auto& prop : getLayoutProps())
        node.removeAttribute (prop);

    for (const auto& value : layout)
        node.setAttribute (value.name.toString(), value.value.toString());
}

PluginGraph::WindowLayout PluginGraph::readLayouts (const XmlElement& graphXml)
{
    WindowLayout layouts;

    for (auto* e : graphXml.getChildWithTagNameIterator ("FILTER"))
        if (auto layout = readLayout (*e); ! layout.isEmpty())
            layouts[(uint32) e->getIntAttribute ("uid")] = std::move (layout);

    return layouts;
}

PluginGraph::WindowLayout PluginGraph::getCurrentLayout() const
{
    WindowLayout layouts;

    for (auto* node : graph.getNodes())
        if (auto layout = readLayout (node->properties); ! layout.isEmpty())
            layouts[node->nodeID.uid] = std::move (layout);

    return layouts;
}

void PluginGraph::placeOpenWindowsAsLaidOut()
{
    for (int i = activePluginWindows.size(); --i >= 0;)
    {
        auto* w = activePluginWindows.getUnchecked (i);

        if (! PluginWindow::isLaidOut (w->type))
            continue;

        // Opened again by openPresetPluginWindows(), with the crop and size the layout has
        if (! w->moveToSavedPlace())
        {
            activePluginWindows.remove (i);
            continue;
        }

        if (w->isKeptOnTop())
            WindowArrangement::detachFromBackdrop (*w);

        w->setAlwaysOnTop (pluginWindowsFloating || w->isKeptOnTop());
    }
}

void PluginGraph::restoreWindowLayout()
{
    // The layout has its own crops
    for (auto* w : activePluginWindows)
        w->setEditingCrop (false);

    // Those it doesn't have open first, as a closing window records that it's closed in its node
    for (int i = activePluginWindows.size(); --i >= 0;)
    {
        auto* w = activePluginWindows.getUnchecked (i);

        if (PluginWindow::isLaidOut (w->type) && ! isOpenInLayout (savedLayout, w->node->nodeID.uid, w->type))
            activePluginWindows.remove (i);
    }

    // Each node's windows as the layout has them, or as if never opened if it has none
    for (auto* node : graph.getNodes())
    {
        XmlElement laidOut ("FILTER");

        if (const auto saved = savedLayout.find (node->nodeID.uid); saved != savedLayout.end())
            writeLayout (saved->second, laidOut);

        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
            if (const auto type = (PluginWindow::Type) i; PluginWindow::isLaidOut (type))
                PluginWindow::restoreArrangement (laidOut, node->properties, type, true);

        forgetLeftFree (*node);
    }

    // Any that were free are in the layout, so locked where it has them
    for (auto* w : activePluginWindows)
        w->applyLock();

    placeOpenWindowsAsLaidOut();
    openPresetPluginWindows();

    sendChangeMessage();
    updateBackdropSoon();
}

Result PluginGraph::saveWindowLayout (bool withLock)
{
    const auto file = getFile();

    if (! file.existsAsFile())
        return Result::fail ("Save the preset first.");

    auto xml = parseXMLIfTagMatches (file, "FILTERGRAPH");

    if (xml == nullptr)
        return Result::fail ("Couldn't read the preset's file.");

    const auto current = getCurrentLayout();

    // Only the windows: everything else in the file stays as it is. Nodes whose plug-in didn't
    // load, or is still loading, keep the layout the file has, as they have no windows
    const auto writeCurrent = [this, &current, withLock] (XmlElement& graphXml)
    {
        Curve::Scenes::upgradeWindowLayout (graphXml);

        // As createXml() writes it
        if (withLock && arePluginWindowsLocked())
            graphXml.setAttribute (Curve::Scenes::windowsLockedAttribute, true);
        else if (withLock)
            graphXml.removeAttribute (Curve::Scenes::windowsLockedAttribute);

        for (auto* e : graphXml.getChildWithTagNameIterator ("FILTER"))
        {
            const auto uid = (uint32) e->getIntAttribute ("uid");

            if (graph.getNodeForId (NodeID (uid)) == nullptr)
                continue;

            const auto found = current.find (uid);
            writeLayout (found != current.end() ? found->second : NamedValueSet(), *e);
        }
    };

    writeCurrent (*xml);

    if (! xml->writeTo (file, {}))
        return Result::fail ("Couldn't write to the preset's file.");

    // As if saved with it, for comparing with on the next save
    if (loadedXml != nullptr)
        writeCurrent (*loadedXml);

    // Nodes added since it was saved too, so saving the preset saves them with their windows
    for (auto* node : graph.getNodes())
    {
        if (const auto found = current.find (node->nodeID.uid); found != current.end())
            savedLayout[node->nodeID.uid] = found->second;
        else
            savedLayout.erase (node->nodeID.uid);
    }

    sendChangeMessage();
    return Result::ok();
}

bool PluginGraph::shouldAskToSaveWindowLayout() const
{
    return getFile().existsAsFile()
        && layoutTurnedDownFor != std::make_pair (getFile(), restoreGeneration)
        && windowsDifferFromLayout();
}

bool PluginGraph::windowsDifferFromLayout() const
{
    // Not which is in front, which changes with every click on one
    const auto withoutStacking = [] (NamedValueSet layout)
    {
        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
            layout.remove (PluginWindow::getStackProp ((PluginWindow::Type) i));

        return layout;
    };

    for (auto* node : graph.getNodes())
    {
        const auto saved = savedLayout.find (node->nodeID.uid);

        if (withoutStacking (readLayout (node->properties))
              != withoutStacking (saved != savedLayout.end() ? saved->second : NamedValueSet()))
            return true;
    }

    return false;
}

void PluginGraph::setBypassingAll (bool shouldBypass)
{
    if (shouldBypass == isBypassingAll())
        return;

    // As restoring does: the bypasses notify the graph, which would mark the preset as changed. What
    // was changed just before is looked at first, as listening again forgets it
    editWatcher.lookNow();
    const bool wasChanged = hasChangedSinceSaved();
    graph.removeChangeListener (this);

    if (shouldBypass)
    {
        for (auto* node : graph.getNodes())
        {
            auto* processor = node->getProcessor();

            // Effects only: an instrument, with no audio in, would go silent, as would a loop or a
            // backing track, which are what's being played along to rather than an effect on it. And
            // Chords would make the song jump ahead by its delay
            if (processor == nullptr || ! canBeBypassed (*processor) || isConfiguredByAudioSettings (*processor)
                || dynamic_cast<LooperNode*> (processor) != nullptr || dynamic_cast<PlayerNode*> (processor) != nullptr
                || dynamic_cast<ChordsNode*> (processor) != nullptr || processor->getTotalNumInputChannels() == 0
                || node->isBypassed() || isNodeMuted (node->nodeID))
                continue;

            bypassedForComparison.insert (node->nodeID.uid);
            const ScopedValueSetter<bool> comparing (isApplyingComparison, true);
            setNodeBypassed (node->nodeID, true);
        }
    }
    else
    {
        const ScopedValueSetter<bool> comparing (isApplyingComparison, true);

        for (const auto uid : std::exchange (bypassedForComparison, {}))
            setNodeBypassed (NodeID (uid), false);
    }

    setChangedFlag (wasChanged);

    // Not if a preset has loaded meanwhile: that load listens again itself, after its own change
    // messages, which listening now would take for edits
    MessageManager::callAsync ([weakSelf = WeakReference<PluginGraph> (this), wasChanged, generation = restoreGeneration]
    {
        if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
        {
            self->setChangedFlag (wasChanged);
            self->listenForEdits();
        }
    });

    sendChangeMessage();
}

void PluginGraph::arrangePluginWindows()
{
    using namespace Curve::WindowPlacement;

    showPluginWindows();

    // In the order they're in now, reading across and down, so the result is like the layout it tidies
    Array<PluginWindow*> windows;

    // The plug-ins' own windows, not tools such as Configure I/O
    for (auto* w : activePluginWindows)
        if (w->isVisible() && w->isLockable())
            windows.add (w);

    if (windows.isEmpty())
        return;

    std::stable_sort (windows.begin(), windows.end(), [] (const PluginWindow* a, const PluginWindow* b)
    {
        return a->getY() / 40 != b->getY() / 40 ? a->getY() < b->getY() : a->getX() < b->getX();
    });

    const auto displays = WindowArrangement::getDisplays();
    const auto* target = findLayoutDisplay (displays, windows);

    if (target == nullptr)
        return;

    std::vector<Size> sizes;

    for (auto* w : windows)
        sizes.push_back ({ w->getWidth(), w->getHeight() });

    // Beside the master's windows, if they're locked and there's room for the largest of these
    constexpr int gap = 10;
    const bool anyTitleBars = std::any_of (windows.begin(), windows.end(), [] (const PluginWindow* w) { return w->hasTitleBar(); });
    const auto titleBar = anyTitleBars ? titleBarHeight : 0;
    Size largest;

    for (const auto& size : sizes)
        largest = { jmax (largest.width, size.width), jmax (largest.height, size.height) };

    const auto area = freeArea (target->usable, getAreaReservedForMaster (target->usable),
                                largest.width + 2 * gap, largest.height + titleBar + 2 * gap);
    const auto positions = arrange (sizes, area, titleBar, gap);

    for (int i = 0; i < windows.size(); ++i)
        windows[i]->moveContentTo (positions[(size_t) i].x, positions[(size_t) i].y);

    bringPluginWindowsToFront();
}

const Curve::WindowPlacement::Display* PluginGraph::findLayoutDisplay (const std::vector<Curve::WindowPlacement::Display>& displays,
                                                                       const Array<PluginWindow*>& windows)
{
    using namespace Curve::WindowPlacement;
    std::map<std::string, int> counts;

    for (auto* w : windows)
        if (const auto* d = findDisplayFor (displays, { w->getX(), w->getY(), w->getWidth(), w->getHeight() }))
            ++counts[d->id];

    const Display* target = findMainDisplay (displays);

    for (const auto& [id, count] : counts)
        if (target == nullptr || count > counts[target->id])
            target = findDisplay (displays, id);

    return target;
}

void PluginGraph::setMasterGraph (PluginGraph& master)
{
    jassert (! isMaster() && master.isMaster());
    masterGraph = &master;
    master.presetGraph = this;
}

// Around a locked layout's windows, to its backdrop's edge
static constexpr int backdropMargin = 16;

static Curve::WindowPlacement::Rect getFrame (const PluginWindow& w)
{
    const auto titleBar = w.hasTitleBar() ? Curve::WindowPlacement::titleBarHeight : 0;
    return { w.getX(), w.getY() - titleBar, w.getWidth(), w.getHeight() + titleBar };
}

std::vector<Curve::WindowPlacement::Rect> PluginGraph::getWindowFrames (bool lockedOnly) const
{
    std::vector<Curve::WindowPlacement::Rect> frames;

    for (auto* w : activePluginWindows)
        if (w->isVisible() && ! w->isMinimised() && w->isLockable() && (w->isLocked() || ! lockedOnly))
            frames.push_back (getFrame (*w));

    return frames;
}

Curve::WindowPlacement::Rect PluginGraph::getLockedArea (const Curve::WindowPlacement::Rect& usable) const
{
    using namespace Curve::WindowPlacement;

    if (! windowsLocked)
        return {};

    const auto displays = WindowArrangement::getDisplays();
    const auto* display = findDisplayFor (displays, usable);
    std::vector<Rect> frames;

    for (const auto& frame : getWindowFrames (true))
        if (findDisplayFor (displays, frame) == display)
            frames.push_back (frame);

    return backdropArea (frames, usable, PluginWindow::isBackdropShownWhenLocked() ? backdropMargin : 0);
}

Curve::WindowPlacement::Rect PluginGraph::getAreaReservedForMaster (const Curve::WindowPlacement::Rect& usable) const
{
    auto* master = masterGraph.get();
    return master != nullptr ? master->getLockedArea (usable) : Curve::WindowPlacement::Rect();
}

void PluginGraph::raiseMasterWindowsSoon (RaiseMaster when)
{
    if (auto* master = masterGraph.get(); master == nullptr || master->activePluginWindows.isEmpty())
        return;

    // After a backdrop update that's on its way, which can bring the preset's windows forward
    MessageManager::callAsync ([weakSelf = WeakReference<PluginGraph> (this), when]
    {
        if (auto* self = weakSelf.get())
            self->raiseMasterWindows (when);
    });
}

void PluginGraph::raiseMasterWindows (RaiseMaster when)
{
    auto* master = masterGraph.get();

    if (master == nullptr)
        return;

    if (when == RaiseMaster::ifOnlyBackdropCovers)
    {
        // What the master's cover: its backdrop, if it has one, or each window
        auto covers = master->getWindowFrames();

        if (master->backdropShownOver.w > 0)
            covers.push_back (master->backdropShownOver);

        const auto frames = getWindowFrames();
        bool isCovered = false;

        for (const auto& c : covers)
        {
            isCovered = isCovered || c.overlapArea (backdropShownOver) > 0;

            for (const auto& frame : frames)
                if (c.overlapArea (frame) > 0)
                    return;
        }

        if (! isCovered)
            return;
    }

    Array<PluginWindow*> windows;
    windows.addArray (master->activePluginWindows);

    std::stable_sort (windows.begin(), windows.end(), [] (const PluginWindow* a, const PluginWindow* b)
    {
        return a->getStackPosition() < b->getStackPosition();
    });

    Array<Component*> backToFront, others;
    backToFront.addArray (windows);
    others.addArray (activePluginWindows);
    WindowArrangement::bringInFrontOf (backToFront, others);
}

void PluginGraph::updateBackdropSoon()
{
    if (std::exchange (backdropUpdatePending, true))
        return;

    MessageManager::callAsync ([weakSelf = WeakReference<PluginGraph> (this)]
    {
        if (auto* self = weakSelf.get())
        {
            self->backdropUpdatePending = false;
            self->updateBackdrop();
        }
    });
}

void PluginGraph::updateBackdrop()
{
    using namespace Curve::WindowPlacement;

    // With a Dock icon while any are open, if that's set, to bring them forward by, or show them
    // again if they're hidden
    DockIconManager::setPluginWindowsOpen (this, ! activePluginWindows.isEmpty());

    // The preset's keeps out of the area the master's windows take up
    if (auto* preset = presetGraph.get())
        preset->updateBackdropSoon();

    backdropShownOver = {};

    if (! arePluginWindowsLocked() || ! PluginWindow::isBackdropShownWhenLocked())
    {
        backdrop.hide();
        return;
    }

    // It's behind the locked ones. Those left free are kept in front of it, where they'd otherwise be
    // lost behind it as it came forward, but it isn't made to fit them
    Array<PluginWindow*> windows, locked;

    for (auto* w : activePluginWindows)
    {
        if (w->isVisible() && ! w->isMinimised() && w->isLockable())
        {
            windows.add (w);

            if (w->isLocked())
                locked.add (w);
        }
    }

    const auto displays = WindowArrangement::getDisplays();
    const auto* display = locked.isEmpty() ? nullptr : findLayoutDisplay (displays, locked);

    if (display == nullptr)
    {
        backdrop.hide();
        return;
    }

    // Those on the layout's display, with their title bars if they show them
    std::vector<Rect> frames;
    Array<Component*> inFront;

    // Back to front, as they're stacked
    std::stable_sort (windows.begin(), windows.end(), [] (const PluginWindow* a, const PluginWindow* b)
    {
        return a->getStackPosition() < b->getStackPosition();
    });

    for (auto* w : windows)
    {
        // A window kept on top, or floating for MIDI Learn, would drop to the backdrop's level as its
        // child, so it's left free
        if (w->isAlwaysOnTop())
            continue;

        const auto frame = getFrame (*w);

        if (const auto* d = findDisplayFor (displays, frame); d != nullptr && d->id == display->id)
        {
            if (w->isLocked())
                frames.push_back (frame);

            inFront.add (w);
        }
    }

    backdropShownOver = trimBackdrop (backdropArea (frames, display->usable, backdropMargin), frames,
                                      getAreaReservedForMaster (display->usable));
    backdrop.show (backdropShownOver, inFront, Curve::Colours::canvas, PluginWindow::isShownOnAllSpaces());
}

void PluginGraph::togglePluginWindows()
{
    if (activePluginWindows.isEmpty())
        return;

    const auto anyShowing = std::any_of (activePluginWindows.begin(), activePluginWindows.end(),
                                         [] (PluginWindow* w) { return w->isVisible() && ! w->isMinimised(); });

    if (anyShowing)
    {
        for (auto* w : activePluginWindows)
            w->setVisible (false);
    }
    else
    {
        showPluginWindows();
    }

    sendChangeMessage();
    updateBackdropSoon();
}

bool PluginGraph::arePluginWindowsHidden() const
{
    return ! activePluginWindows.isEmpty()
        && std::none_of (activePluginWindows.begin(), activePluginWindows.end(),
                         [] (PluginWindow* w) { return w->isVisible() && ! w->isMinimised(); });
}

Array<Component::SafePointer<PluginWindow>> PluginGraph::getMinimisedPluginWindows() const
{
    Array<Component::SafePointer<PluginWindow>> minimised;

    for (auto* w : activePluginWindows)
        if (w->isMinimised())
            minimised.add (w);

    return minimised;
}

void PluginGraph::showPluginWindows()
{
    for (auto* w : activePluginWindows)
    {
        if (w->isMinimised())
            w->setMinimised (false);

        w->setVisible (true);
    }

    bringPluginWindowsToFront();
    updateBackdropSoon();
}

void PluginGraph::bringPluginWindowsToFront()
{
    Array<PluginWindow*> windows;

    for (auto* w : activePluginWindows)
        windows.add (w);

    // As they were last stacked. Stable, so windows never brought forward keep the order they opened in
    std::stable_sort (windows.begin(), windows.end(), [] (const PluginWindow* a, const PluginWindow* b)
    {
        return a->getStackPosition() < b->getStackPosition();
    });

    Array<Component*> backToFront;

    for (auto* w : windows)
        backToFront.add (w);

    WindowArrangement::bringToFront (backToFront);
}

bool PluginGraph::hasWindowFor (const AudioProcessorGraph::Node& node, PluginWindow::Type type) const
{
    return std::any_of (activePluginWindows.begin(), activePluginWindows.end(),
                        [&] (const PluginWindow* w) { return w->node.get() == &node && w->type == type; });
}

bool PluginGraph::isWindowShowing (const AudioProcessorGraph::Node& node, PluginWindow::Type type) const
{
    return std::any_of (activePluginWindows.begin(), activePluginWindows.end(), [&] (const PluginWindow* w)
    {
        return w->node.get() == &node && w->type == type && w->isVisible() && ! w->isMinimised();
    });
}

void PluginGraph::closeWindowFor (const AudioProcessorGraph::Node& node, PluginWindow::Type type)
{
    for (int i = activePluginWindows.size(); --i >= 0;)
        if (activePluginWindows.getUnchecked (i)->node.get() == &node && activePluginWindows.getUnchecked (i)->type == type)
            activePluginWindows.remove (i);

    sendChangeMessage();
    updateBackdropSoon();
}

void PluginGraph::setWindowKeptOnTop (NodeID nodeID, bool shouldKeepOnTop)
{
    if (auto* node = graph.getNodeForId (nodeID))
    {
        const auto prop = PluginWindow::getOnTopProp (PluginWindow::Type::normal);

        if (shouldKeepOnTop)
            node->properties.set (prop, true);
        else
            node->properties.remove (prop);

        for (auto* w : activePluginWindows)
        {
            if (w->node.get() == node)
            {
                // Out of the backdrop first, whose child windows keep its level, so the window
                // goes above other apps' at once rather than once the backdrop's next updated
                if (shouldKeepOnTop)
                    WindowArrangement::detachFromBackdrop (*w);

                w->setAlwaysOnTop (pluginWindowsFloating || w->isKeptOnTop());
            }
        }

        // Part of the window layout, which isn't a change to the preset
        sendChangeMessage();
        updateBackdropSoon();
    }
}

bool PluginGraph::isWindowKeptOnTop (NodeID nodeID) const
{
    if (auto* node = graph.getNodeForId (nodeID))
        return node->properties[PluginWindow::getOnTopProp (PluginWindow::Type::normal)];

    return false;
}

PluginWindow* PluginGraph::findOpenWindowFor (NodeID nodeID) const
{
    for (auto* w : activePluginWindows)
        if (w->node != nullptr && w->node->nodeID == nodeID && w->type == PluginWindow::Type::normal)
            return w;

    return nullptr;
}

void PluginGraph::setWindowCropEditing (NodeID nodeID, bool shouldEdit)
{
    auto* node = graph.getNodeForId (nodeID);

    // Locked, its edges can't be dragged, and a compact view is Curve's own: the menus don't offer it
    if (node == nullptr || (shouldEdit && (isWindowLocked (nodeID) || ! canCropWindow (nodeID))))
        return;

    // Shown, if it's hidden or minimised, to be cropped
    auto* window = shouldEdit ? getOrCreateWindowFor (node, PluginWindow::Type::normal) : findOpenWindowFor (nodeID);

    if (window == nullptr)
        return;

    // One at a time, as the editor shows which
    if (shouldEdit)
        for (auto* w : activePluginWindows)
            if (w != window)
                w->setEditingCrop (false);

    window->setEditingCrop (shouldEdit);

    if (shouldEdit)
        WindowArrangement::bringToFront ({ window });

    sendChangeMessage();
}

bool PluginGraph::isEditingWindowCrop (NodeID nodeID) const
{
    auto* window = findOpenWindowFor (nodeID);
    return window != nullptr && window->isEditingCrop();
}

PluginGraph::NodeID PluginGraph::getWindowCropEditingNode() const
{
    for (auto* w : activePluginWindows)
        if (w->isEditingCrop() && w->node != nullptr)
            return w->node->nodeID;

    return {};
}

bool PluginGraph::isWindowCropped (NodeID nodeID) const
{
    if (auto* node = graph.getNodeForId (nodeID))
        return PluginWindow::hasCrop (node->properties, PluginWindow::Type::normal);

    return false;
}

void PluginGraph::removeWindowCrop (NodeID nodeID)
{
    if (auto* window = findOpenWindowFor (nodeID))
    {
        window->setEditingCrop (false);
        window->removeCrop();
    }
    else if (auto* node = graph.getNodeForId (nodeID))
    {
        PluginWindow::removeCrop (node->properties, PluginWindow::Type::normal);
    }

    // Part of the window layout, which isn't a change to the preset
    sendChangeMessage();
    updateBackdropSoon();
}

bool PluginGraph::canCropWindow (NodeID nodeID) const
{
    if (auto* window = findOpenWindowFor (nodeID))
        return ! window->isShowingCompactView();

    return ! isWindowCompact (nodeID);
}

bool PluginGraph::canWindowBeCompact (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr && node->getProcessor() != nullptr && PluginWindow::canBeCompact (*node->getProcessor());
}

bool PluginGraph::isWindowCompact (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr && PluginWindow::hasCompactView (*node);
}

void PluginGraph::setWindowCompact (NodeID nodeID, bool shouldBeCompact)
{
    auto* node = graph.getNodeForId (nodeID);

    if (node == nullptr || ! canWindowBeCompact (nodeID) || shouldBeCompact == isWindowCompact (nodeID))
        return;

    const auto prop = PluginWindow::getCompactProp (PluginWindow::Type::normal);

    // Saved only when it isn't the plug-in's default, so a preset without it has the default
    if (shouldBeCompact == PluginWindow::isCompactByDefault (*node->getProcessor()))
        node->properties.remove (prop);
    else
        node->properties.set (prop, shouldBeCompact);

    // Opened again with the view it now has, where it was: a window can't gain or lose one as it is
    if (auto* window = findOpenWindowFor (nodeID))
        window->setEditingCrop (false);

    closeWindowFor (*node, PluginWindow::Type::normal);

    if (auto* window = getOrCreateWindowFor (node, PluginWindow::Type::normal))
        WindowArrangement::bringToFront ({ window });

    // Part of the window layout, which isn't a change to the preset
    sendChangeMessage();
    updateBackdropSoon();
}

static Curve::HasWindowViews* getWindowViewsOf (const AudioProcessorGraph::Node* node)
{
    return node != nullptr ? dynamic_cast<Curve::HasWindowViews*> (node->getProcessor()) : nullptr;
}

std::vector<Curve::WindowView> PluginGraph::getWindowViews (NodeID nodeID) const
{
    if (auto* owner = getWindowViewsOf (graph.getNodeForId (nodeID)))
        return owner->getWindowViews();

    return {};
}

Curve::WindowView PluginGraph::getWindowView (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);

    if (isWindowCompact (nodeID))
        return Curve::WindowView::custom;

    if (auto* owner = getWindowViewsOf (node))
        return owner->getSupportedView ((int) node->properties[PluginWindow::getViewProp (PluginWindow::Type::normal)]);

    return Curve::WindowView::all;
}

void PluginGraph::setWindowView (NodeID nodeID, Curve::WindowView view)
{
    auto* node = graph.getNodeForId (nodeID);

    if (getWindowViewsOf (node) == nullptr)
        return;

    // Curve's own controls, in a window made again with them, as a hosted plug-in's compact view is
    if (view == Curve::WindowView::custom)
    {
        node->properties.remove (Identifier (PluginWindow::getViewProp (PluginWindow::Type::normal)));
        setWindowCompact (nodeID, true);
    }
    else
    {
        setWindowCompact (nodeID, false);
    }

    // Opened as it was, if it's closed, then changed as an open one is
    if (auto* window = getOrCreateWindowFor (node, PluginWindow::Type::normal))
    {
        if (view != Curve::WindowView::custom)
            window->setView (view);
        else if (! window->isShowingCompactView())
            window->switchView();

        WindowArrangement::bringToFront ({ window });
    }

    // Part of the window layout, which isn't a change to the preset
    sendChangeMessage();
    updateBackdropSoon();
}

void PluginGraph::setPluginWindowPositionsLocked (bool shouldLock, bool marksChanged)
{
    // Those open that were left free are where they're wanted now. One that's closed may never have
    // been put in place, so it's still free when it's next open
    if (shouldLock)
        for (auto* w : activePluginWindows)
            if (w->isLockable())
                w->node->properties.remove (PluginWindow::getLeftFreeProp (w->type));

    const bool changesLock = shouldLock != windowsLocked;
    applyWindowLock (shouldLock);

    // Part of the scene, as its window layout is, so saved with it. Not if only windows left free
    // are locked, as the lock was on already
    if (marksChanged && changesLock)
        changed();
}

void PluginGraph::applyWindowLock (bool shouldLock)
{
    windowsLocked = shouldLock;

    for (auto* w : activePluginWindows)
        w->applyLock();

    sendChangeMessage();
    updateBackdropSoon();
}

void PluginGraph::setPluginWindowBackdropShownWhenLocked (bool shouldShow)
{
    PluginWindow::setBackdropShownWhenLocked (shouldShow);
    updateBackdropSoon();
}

void PluginGraph::setPluginWindowLockedTitle (PluginWindow::LockedTitle title)
{
    PluginWindow::setLockedTitle (title);

    for (auto* w : activePluginWindows)
        w->applyLock();

    updateBackdropSoon();
}

void PluginGraph::setPluginWindowsOnAllSpaces (bool shouldBeOnAll)
{
    PluginWindow::setShownOnAllSpaces (shouldBeOnAll);

    for (auto* w : activePluginWindows)
        WindowArrangement::setOnAllSpaces (*w, shouldBeOnAll);

    updateBackdropSoon();
}

void PluginGraph::setPluginWindowsFloating (bool shouldFloat)
{
    pluginWindowsFloating = shouldFloat;

    updateBackdropSoon();

    for (auto* w : activePluginWindows)
    {
        // Out of the backdrop first, whose child windows keep its level
        if (shouldFloat)
            WindowArrangement::detachFromBackdrop (*w);

        w->setAlwaysOnTop (shouldFloat || w->isKeptOnTop());

        // Bring back any that the editor covered when learning was switched on
        if (shouldFloat)
            w->toFront (false);
    }
}

void PluginGraph::setNodeBypassed (NodeID nodeID, bool shouldBeBypassed)
{
    // Changed other than by Bypass All, it's no longer only bypassed to compare
    if (! isApplyingComparison)
        bypassedForComparison.erase (nodeID.uid);

    if (auto* node = graph.getNodeForId (nodeID))
    {
        if (node->isBypassed() == shouldBeBypassed
            || (shouldBeBypassed && ! canBeBypassed (*node->getProcessor())))
            return;

        // A plug-in with a bypass parameter keeps it in its state. If that's unchanged since it was
        // loaded or saved apart from this, it still is: bypass is each scene's own
        auto saved = statesAsSaved.find (nodeID.uid);
        bool wasAsSaved = false;

        if (saved != statesAsSaved.end() && node->getProcessor()->getBypassParameter() != nullptr && ! node->usesHostBypass())
        {
            MemoryBlock before;
            node->getProcessor()->getStateInformation (before);
            wasAsSaved = before.toBase64Encoding() == saved->second.reported;
        }

        applyBypass (*node, shouldBeBypassed);

        if (wasAsSaved)
        {
            MemoryBlock after;
            node->getProcessor()->getStateInformation (after);
            saved->second.reported = after.toBase64Encoding();
        }

        graph.sendChangeMessage();

        // Bypass All only compares, and isn't saved
        if (! isApplyingComparison)
            changed();
    }
}

void PluginGraph::setNodeUsesCurveBypass (NodeID nodeID, bool shouldUseCurves)
{
    auto* node = graph.getNodeForId (nodeID);

    if (node == nullptr || ! hasOwnBypass (*node->getProcessor()) || node->usesHostBypass() == shouldUseCurves)
        return;

    // Bypassed the other way from now on, if it's bypassed: the plug-in's own bypass is turned off
    // first when Curve's takes over, so the plug-in isn't left bypassed by it as well
    const bool wasBypassed = node->isBypassed();
    applyBypass (*node, false);
    node->setUsesHostBypass (shouldUseCurves);
    applyBypass (*node, wasBypassed);

    if (shouldUseCurves)
        node->properties.set (usesCurveBypassProp, true);
    else
        node->properties.remove (usesCurveBypassProp);

    changed();
}

bool PluginGraph::doesNodeUseCurveBypass (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr && node->usesHostBypass();
}

void PluginGraph::setLivePathsWaitForNode (NodeID nodeID, bool shouldWait)
{
    auto* node = graph.getNodeForId (nodeID);

    if (node == nullptr || node->doLivePathsWait() == shouldWait)
        return;

    node->setLivePathsWait (shouldWait);

    if (shouldWait)
        node->properties.set (livePathsWaitProp, true);
    else
        node->properties.remove (livePathsWaitProp);

    graph.rebuild();
    changed();
}

bool PluginGraph::doLivePathsWaitForNode (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr && node->doLivePathsWait();
}

bool PluginGraph::canLivePathsWaitForNode (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr
        && (node->doLivePathsWait()
            || (! node->isOnLivePath() && node->getProcessor()->getLatencySamples() > 0
                && node->getProcessor()->getTotalNumOutputChannels() > 0));
}

String PluginGraph::getNodeDisplayName (NodeID nodeID) const
{
    if (auto* node = graph.getNodeForId (nodeID))
    {
        const auto customName = node->properties.getWithDefault ("customNodeName", String()).toString();

        if (customName.isNotEmpty())
            return customName;

        if (auto* processor = node->getProcessor())
            return processor->getName();
    }

    return {};
}

//==============================================================================
void PluginGraph::assignMidiMapping (const MidiMapping& mapping)
{
    midiMappings.assign (mapping);
    changed();
}

void PluginGraph::removeMidiMappingFor (const MidiMappingTarget& target)
{
    if (midiMappings.removeFor (target))
        changed();
}

void PluginGraph::removeMidiMappingsForNode (NodeID nodeID)
{
    if (midiMappings.removeForNode (nodeID))
        changed();
}

String PluginGraph::describeMidiMappingTarget (const MidiMappingTarget& target) const
{
    switch (target.kind)
    {
        case MidiMappingTarget::Kind::bypass:           return "Bypass";
        case MidiMappingTarget::Kind::mute:             return "Mute";
        case MidiMappingTarget::Kind::tempo:            return "Tempo";
        case MidiMappingTarget::Kind::tapTempo:         return "Tap Tempo";
        case MidiMappingTarget::Kind::transport:        return "Start/Stop";
        case MidiMappingTarget::Kind::nextPreset:       return "Next Preset";
        case MidiMappingTarget::Kind::previousPreset:   return "Previous Preset";
        case MidiMappingTarget::Kind::pluginWindows:    return "Show/Hide Plug-in Windows";
        case MidiMappingTarget::Kind::outputMono:       return "Mono";
        case MidiMappingTarget::Kind::outputDim:        return "Dim";
        case MidiMappingTarget::Kind::outputMute:       return "Mute Output";
        case MidiMappingTarget::Kind::windowLayout:     return "Restore Window Layout";
        case MidiMappingTarget::Kind::nextMasterPreset:     return "Next Master Preset";
        case MidiMappingTarget::Kind::previousMasterPreset: return "Previous Master Preset";
        case MidiMappingTarget::Kind::parameter:        break;
    }

    if (auto* node = graph.getNodeForId (target.nodeID))
        if (auto* processor = node->getProcessor())
            if (auto* param = target.findParameter (*processor))
                return param->getName (64);

    return target.paramID.isNotEmpty() ? target.paramID : "Parameter " + String (target.paramIndex + 1);
}

String PluginGraph::describeMidiMappingsForNode (NodeID nodeID) const
{
    StringArray items;

    for (auto& m : midiMappings.getMappings())
        if (m.target.isNodeTarget() && m.target.nodeID == nodeID)
            items.add (m.trigger.describe() + String::fromUTF8 (" \xe2\x86\x92 ") + describeMidiMappingTarget (m.target));

    return items.joinIntoString (", ");
}

//==============================================================================
String PluginGraph::getDocumentTitle()
{
    if (! getFile().exists())
        return "Unnamed";

    return getFile().getFileNameWithoutExtension();
}

File PluginGraph::getPresetsDirectory()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
             .getChildFile ("Application Support")
             .getChildFile (JUCEApplication::getInstance()->getApplicationName())
             .getChildFile ("Presets");
}

Array<File> PluginGraph::getPresetFiles()
{
    auto files = getPresetsDirectory().findChildFiles (File::findFiles, false, getFilenameWildcard());
    files.sort();
    return files;
}

File PluginGraph::getSuggestedSaveAsFile (const File& defaultFile)
{
    return FileBasedDocument::getSuggestedSaveAsFile (getOwnPresetsDirectory().getChildFile (defaultFile.getFileName()));
}

//==============================================================================
static void preConfigureGraphChannels (AudioProcessorGraph& graph, const XmlElement* xml = nullptr)
{
    using namespace Curve::AudioConstants;

    int numIns = defaultNumChannels;
    int numOuts = defaultNumChannels;
    double targetSampleRate = graph.getSampleRate();
    int targetBlockSize = graph.getBlockSize();

    if (auto* settings = getUserSettings())
    {
        if (auto state = settings->getXmlValue ("audioDeviceState"))
        {
            juce::BigInteger inChans, outChans;
            inChans.parseString (state->getStringAttribute ("audioDeviceInChans", defaultStereoBitmask), 2);
            outChans.parseString (state->getStringAttribute ("audioDeviceOutChans", defaultStereoBitmask), 2);

            numIns  = jmax (numIns,  inChans.countNumberOfSetBits());
            numOuts = jmax (numOuts, outChans.countNumberOfSetBits());

            if (targetSampleRate <= 0.0)
                targetSampleRate = state->getDoubleAttribute ("audioDeviceRate", state->getDoubleAttribute ("sampleRate", defaultSampleRate));

            if (targetBlockSize <= 0)
                targetBlockSize = state->getIntAttribute ("audioDeviceBufferSize", state->getIntAttribute ("bufferSize", defaultBufferSize));
        }
    }

    if (xml != nullptr)
    {
        int audioOutputUid = -1;
        int audioInputUid = -1;

        for (auto* filterXml : xml->getChildWithTagNameIterator ("FILTER"))
        {
            int uid = filterXml->getIntAttribute ("uid", -1);

            for (auto* child : filterXml->getChildIterator())
            {
                if (child->hasTagName ("PLUGIN"))
                {
                    PluginDescription desc;
                    const bool loaded = desc.loadFromXml (*child);
                    const bool isInternal = loaded && desc.pluginFormatName.equalsIgnoreCase (internalPluginFormat);

                    const bool isAudioOutput = isInternal && (desc.fileOrIdentifier.equalsIgnoreCase (audioOutputName)
                                                           || desc.name.equalsIgnoreCase (audioOutputName)
                                                           || desc.uniqueId == audioOutputUniqueId);

                    const bool isAudioInput  = isInternal && (desc.fileOrIdentifier.equalsIgnoreCase (audioInputName)
                                                           || desc.name.equalsIgnoreCase (audioInputName)
                                                           || desc.uniqueId == audioInputUniqueId);

                    if (isAudioOutput)
                    {
                        audioOutputUid = uid;

                        if (auto* layoutEntity = filterXml->getChildByName ("LAYOUT"))
                        {
                            if (auto* inputs = layoutEntity->getChildByName ("INPUTS"))
                            {
                                for (auto* bus : inputs->getChildWithTagNameIterator ("BUS"))
                                {
                                    auto layoutStr = bus->getStringAttribute ("layout");
                                    if (layoutStr.isNotEmpty() && ! layoutStr.equalsIgnoreCase ("disabled"))
                                    {
                                        auto set = AudioChannelSet::fromAbbreviatedString (layoutStr);
                                        if (set.size() > 0)
                                            numOuts = jmax (numOuts, set.size());
                                    }
                                }
                            }
                        }
                    }
                    else if (isAudioInput)
                    {
                        audioInputUid = uid;

                        if (auto* layoutEntity = filterXml->getChildByName ("LAYOUT"))
                        {
                            if (auto* outputs = layoutEntity->getChildByName ("OUTPUTS"))
                            {
                                for (auto* bus : outputs->getChildWithTagNameIterator ("BUS"))
                                {
                                    auto layoutStr = bus->getStringAttribute ("layout");
                                    if (layoutStr.isNotEmpty() && ! layoutStr.equalsIgnoreCase ("disabled"))
                                    {
                                        auto set = AudioChannelSet::fromAbbreviatedString (layoutStr);
                                        if (set.size() > 0)
                                            numIns = jmax (numIns, set.size());
                                    }
                                }
                            }
                        }
                    }
                    break;
                }
            }
        }

        // Also check connection indices as a safeguard against sparse channels or missing LAYOUT tags
        for (auto* connXml : xml->getChildWithTagNameIterator ("CONNECTION"))
        {
            if (audioOutputUid >= 0 && connXml->getIntAttribute ("dstFilter") == audioOutputUid)
            {
                int dstChan = connXml->getIntAttribute ("dstChannel");
                numOuts = jmax (numOuts, dstChan + 1);
            }

            if (audioInputUid >= 0 && connXml->getIntAttribute ("srcFilter") == audioInputUid)
            {
                int srcChan = connXml->getIntAttribute ("srcChannel");
                numIns = jmax (numIns, srcChan + 1);
            }
        }
    }

    if (targetSampleRate <= 0.0)
        targetSampleRate = defaultSampleRate;

    if (targetBlockSize <= 0)
        targetBlockSize = defaultBufferSize;

    graph.setPlayConfigDetails (numIns, numOuts, targetSampleRate, targetBlockSize);
}

void PluginGraph::newDocument (Curve::PresetTemplate start)
{
    clear();
    setFile ({});
    graph.transport.setTempo (HostTransport::defaultTempo);
    graph.transport.setTimeSignature ({});

    graph.removeChangeListener (this);

    preConfigureGraphChannels (graph, nullptr);

    InternalPluginFormat internalFormat;
    String errorMessage;

    for (const auto& desc : internalFormat.getAllTypes())
    {
        bool isAudioInput  = (desc.fileOrIdentifier == Curve::AudioConstants::audioInputName || desc.name == Curve::AudioConstants::audioInputName);
        bool isLoopback    = (desc.fileOrIdentifier == Curve::AudioConstants::loopbackIdentifier || desc.name == Curve::AudioConstants::loopbackName || desc.name == "Output Interface Loopback");
        bool isAudioOutput = (desc.fileOrIdentifier == Curve::AudioConstants::audioOutputName || desc.name == Curve::AudioConstants::audioOutputName);

        // A master preset starts with what the preset sends, to the Audio Output (below)
        if (isMaster() && ! isAudioOutput)
            continue;

        // One that sends to the master has Master in its place, and one for the Mac's own sound no input
        if (! isMaster() && ((isAudioOutput && start == Curve::PresetTemplate::withMaster)
                             || (isAudioInput && start == Curve::PresetTemplate::systemSoundEQ)))
            continue;

        if (isAudioInput || isLoopback || isAudioOutput)
        {
            if (auto instance = formatManager.createPluginInstance (desc, graph.getSampleRate(), graph.getBlockSize(), errorMessage))
            {
                instance->enableAllBuses();
                if (auto node = addPinnedNode (std::move (instance)))
                {
                    double xPos = 0.5;
                    double yPos = 0.9;

                    if (isAudioInput)
                    {
                        xPos = 0.35;
                        yPos = 0.1;
                    }
                    else if (isLoopback)
                    {
                        xPos = start == Curve::PresetTemplate::systemSoundEQ ? 0.5 : 0.65;
                        yPos = 0.1;
                    }

                    node->properties.set ("x", xPos);
                    node->properties.set ("y", yPos);
                    node->properties.set ("useARA", false);
                }
            }
        }
    }

    if (isMaster())
        addFromPresetToOutput();
    else if (start == Curve::PresetTemplate::withMaster)
        addMasterNode ({ 0.5, 0.9 });
    else if (start == Curve::PresetTemplate::systemSoundEQ)
        addSystemSoundEQ();

    setChangedFlag (false);
    listenForEdits();
}

AudioProcessorGraph::Node* PluginGraph::findAudioOutput() const
{
    using IONode = AudioProcessorGraph::AudioGraphIOProcessor;

    for (auto* node : graph.getNodes())
        if (auto* io = dynamic_cast<IONode*> (node->getProcessor()); io != nullptr && io->getType() == IONode::audioOutputNode)
            return node;

    return nullptr;
}

AudioProcessorGraph::Node::Ptr PluginGraph::addMasterNode (Point<double> pos)
{
    auto node = addPinnedNode (std::make_unique<MasterBusNode> (MasterBusNode::End::master), std::nullopt,
                               AudioProcessorGraph::UpdateKind::none);

    if (node != nullptr)
    {
        node->properties.set ("x", pos.x);
        node->properties.set ("y", pos.y);
        node->properties.set ("useARA", false);
    }

    return node;
}

void PluginGraph::addSystemSoundEQ()
{
    AudioProcessorGraph::Node* loopback = nullptr;

    for (auto* node : graph.getNodes())
        if (dynamic_cast<OutputInterfaceLoopbackNode*> (node->getProcessor()) != nullptr)
            loopback = node;

    auto* output = findAudioOutput();
    const auto description = AUNBandEQConverter::findAUNBandEQ (knownPlugins);

    if (loopback == nullptr || output == nullptr || ! description.has_value())
        return;

    String error;
    auto instance = formatManager.createPluginInstance (*description, graph.getSampleRate(), graph.getBlockSize(), error);

    // Without it, the loopback is left unconnected, so the Mac's sound plays as it did
    if (instance == nullptr)
    {
        showCouldNotCreate (error);
        return;
    }

    prepareNewInstance (instance, PluginDescriptionAndPreference::UseARA::no);
    auto eq = addPinnedNode (std::move (instance));

    if (eq == nullptr)
        return;

    eq->properties.set ("x", 0.5);
    eq->properties.set ("y", 0.5);
    eq->properties.set ("useARA", false);

    const auto connect = [this] (AudioProcessorGraph::Node& from, AudioProcessorGraph::Node& to)
    {
        const auto channels = jmin (2, from.getProcessor()->getTotalNumOutputChannels(), to.getProcessor()->getTotalNumInputChannels());

        for (int ch = 0; ch < channels; ++ch)
            graph.addConnection ({ { from.nodeID, ch }, { to.nodeID, ch } });
    };

    // To the output first, so what the loopback takes over always has somewhere to go
    connect (*eq, *output);
    connect (*loopback, *eq);
}

bool PluginGraph::canSwitchOutput (NodeID nodeID) const
{
    auto* node = graph.getNodeForId (nodeID);
    return node != nullptr && ! isMaster() && (node == findAudioOutput() || isMasterBusNode (*node->getProcessor()));
}

String PluginGraph::switchOutput (NodeID fromID)
{
    using UpdateKind = AudioProcessorGraph::UpdateKind;

    if (! canSwitchOutput (fromID))
        return {};

    auto from = AudioProcessorGraph::Node::Ptr (graph.getNodeForId (fromID));
    const bool toMaster = ! isMasterBusNode (*from->getProcessor());
    const auto pos = getNodePosition (fromID);

    auto to = AudioProcessorGraph::Node::Ptr (toMaster ? findMasterBusNode() : findAudioOutput());
    const bool isNew = to == nullptr;

    if (isNew && toMaster)
    {
        to = addMasterNode (pos);
    }
    else if (isNew)
    {
        String error;

        for (const auto& desc : InternalPluginFormat().getAllTypes())
        {
            if (desc.name != Curve::AudioConstants::audioOutputName)
                continue;

            auto instance = formatManager.createPluginInstance (desc, graph.getSampleRate(), graph.getBlockSize(), error);

            if (instance == nullptr)
            {
                showCouldNotCreate (error);
                return {};
            }

            instance->enableAllBuses();
            to = addPinnedNode (std::move (instance), std::nullopt, UpdateKind::none);
            break;
        }

        if (to != nullptr)
        {
            to->properties.set ("x", pos.x);
            to->properties.set ("y", pos.y);
            to->properties.set ("useARA", false);
        }
    }

    if (to == nullptr)
        return {};

    const auto toID = to->nodeID;
    const int numLeft = Curve::OutputSwitch::moveInputs (graph, fromID, toID);

    // Turned off, it stays so: switching it mustn't start sound that was stopped
    if (isNew)
        setNodeMuted (toID, isNodeMuted (fromID));

    if (numLeft == 0)
    {
        std::vector<MidiMapping> mappings;

        if (isNew)
            for (const auto& m : midiMappings.getMappings())
                if (m.target.isNodeTarget() && m.target.nodeID == fromID && m.target.kind == MidiMappingTarget::Kind::mute)
                    mappings.push_back (m);

        from = nullptr;
        removeNode (fromID, UpdateKind::none);

        for (auto& m : mappings)
        {
            m.target.nodeID = toID;
            midiMappings.assign (m);
        }
    }
    else if (isNew)
    {
        // Beside the one that stays, on whichever side has room
        setNodePosition (toID, { pos.x > 0.6 ? pos.x - 0.25 : pos.x + 0.25, pos.y });
    }

    graph.rebuild();
    watchLatencies();
    changed();

    if (numLeft == 0)
        return {};

    return String (numLeft) + (numLeft == 1 ? " connection stays on " : " connections stay on ")
         + (toMaster ? "Audio Output: the master's bus doesn't have " : "Master: Audio Output doesn't have ")
         + (numLeft == 1 ? "that channel." : "those channels.");
}

void PluginGraph::addFromPresetToOutput()
{
    auto fromPreset = addPinnedNode (std::make_unique<MasterBusNode> (MasterBusNode::End::fromPreset));

    if (fromPreset == nullptr)
        return;

    fromPreset->properties.set ("x", 0.5);
    fromPreset->properties.set ("y", 0.1);
    fromPreset->properties.set ("useARA", false);

    for (auto* node : graph.getNodes())
    {
        auto* io = dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (node->getProcessor());

        if (io == nullptr || io->getType() != AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode)
            continue;

        // Channel for channel, as far as both go
        const auto channels = jmin (fromPreset->getProcessor()->getTotalNumOutputChannels(), io->getTotalNumInputChannels());

        for (int ch = 0; ch < channels; ++ch)
            graph.addConnection ({ { fromPreset->nodeID, ch }, { node->nodeID, ch } });

        break;
    }
}

Result PluginGraph::loadDocument (const File& file)
{
    if (auto xml = parseXMLIfTagMatches (file, "FILTERGRAPH"))
    {
        graph.removeChangeListener (this);
        restoreFromXml (*xml, restorePluginWindowsOnLoad);

        juce::WeakReference<PluginGraph> weakSelf (this);
        // Only for this load: one started meanwhile has its own, and its listener is its own to add
        MessageManager::callAsync ([weakSelf, generation = restoreGeneration]
        {
            if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
            {
                self->setChangedFlag (false);
                self->listenForEdits();
            }
        });

        return Result::ok();
    }

    return Result::fail ("Not a valid graph file");
}

Result PluginGraph::saveDocument (const File& file)
{
    if (file == getFile() && sceneGroup.isNotEmpty())
        return saveScene (prepareSceneSave (file, false));

    return saveSeparatePreset (file);
}

// The master preset chosen last, which the master loads with
static constexpr const char* masterPresetSetting = "masterPreset";

File PluginGraph::getLastDocumentOpened()
{
    if (isMaster())
    {
        auto* settings = getUserSettings();
        return settings != nullptr ? File (settings->getValue (masterPresetSetting)) : File();
    }

    RecentlyOpenedFilesList recentFiles;
    if (auto* settings = getUserSettings())
        recentFiles.restoreFromString (settings->getValue ("recentFilterGraphFiles"));

    return recentFiles.getFile (0);
}

void PluginGraph::setLastDocumentOpened (const File& file)
{
    if (isMaster())
    {
        if (auto* settings = getUserSettings())
        {
            settings->setValue (masterPresetSetting, file.getFullPathName());
            settings->saveIfNeeded();
        }

        return;
    }

    RecentlyOpenedFilesList recentFiles;
    if (auto* settings = getUserSettings())
    {
        recentFiles.restoreFromString (settings->getValue ("recentFilterGraphFiles"));
        recentFiles.addFile (file);
        settings->setValue ("recentFilterGraphFiles", recentFiles.toString());
        settings->saveIfNeeded();
    }
}

//==============================================================================
static void readBusLayoutFromXml (AudioProcessor::BusesLayout& busesLayout, AudioProcessor& plugin,
                                  const XmlElement& xml, bool isInput)
{
    auto& targetBuses = (isInput ? busesLayout.inputBuses
                                 : busesLayout.outputBuses);
    int maxNumBuses = 0;

    if (auto* buses = xml.getChildByName (isInput ? "INPUTS" : "OUTPUTS"))
    {
        for (auto* e : buses->getChildWithTagNameIterator ("BUS"))
        {
            const int busIdx = e->getIntAttribute ("index");
            maxNumBuses = jmax (maxNumBuses, busIdx + 1);

            // the number of buses on busesLayout may not be in sync with the plugin after adding buses
            // because adding an input bus could also add an output bus
            for (int actualIdx = plugin.getBusCount (isInput) - 1; actualIdx < busIdx; ++actualIdx)
                if (! plugin.addBus (isInput))
                    return;

            for (int actualIdx = targetBuses.size() - 1; actualIdx < busIdx; ++actualIdx)
                targetBuses.add (plugin.getChannelLayoutOfBus (isInput, busIdx));

            auto layout = e->getStringAttribute ("layout");

            if (layout.isNotEmpty() && isPositiveAndBelow (busIdx, targetBuses.size()))
                targetBuses.getReference (busIdx) = AudioChannelSet::fromAbbreviatedString (layout);
        }
    }

    // if the plugin has more buses than specified in the xml, then try to remove them!
    while (maxNumBuses < targetBuses.size())
    {
        if (! plugin.removeBus (isInput))
            return;

        targetBuses.removeLast();
    }
}

//==============================================================================
static XmlElement* createBusLayoutXml (const AudioProcessor::BusesLayout& layout, const bool isInput)
{
    auto& buses = isInput ? layout.inputBuses
                          : layout.outputBuses;

    auto* xml = new XmlElement (isInput ? "INPUTS" : "OUTPUTS");

    for (int busIdx = 0; busIdx < buses.size(); ++busIdx)
    {
        auto& set = buses.getReference (busIdx);

        auto* bus = xml->createNewChildElement ("BUS");
        bus->setAttribute ("index", busIdx);
        bus->setAttribute ("layout", set.isDisabled() ? "disabled" : set.getSpeakerArrangementAsString());
    }

    return xml;
}

static XmlElement* createNodeXml (AudioProcessorGraph::Node* const node, bool includeState) noexcept
{
    if (auto* plugin = dynamic_cast<AudioPluginInstance*> (node->getProcessor()))
    {
        auto e = new XmlElement ("FILTER");

        e->setAttribute ("uid",      (int) node->nodeID.uid);
        e->setAttribute ("x",        node->properties ["x"].toString());
        e->setAttribute ("y",        node->properties ["y"].toString());
        e->setAttribute ("useARA",   node->properties ["useARA"].toString());

        if (node->properties.contains ("customNodeName"))
            e->setAttribute ("customNodeName", node->properties ["customNodeName"].toString());

        if (node->isBypassed())
            e->setAttribute ("bypassed", true);

        if (node->properties[PluginGraph::usesCurveBypassProp])
            e->setAttribute (PluginGraph::usesCurveBypassProp, true);

        if (node->properties[PluginGraph::livePathsWaitProp])
            e->setAttribute (PluginGraph::livePathsWaitProp, true);

        if (node->properties[PluginGraph::mutedProp])
            e->setAttribute (PluginGraph::mutedProp, true);

        if (node->properties[PluginGraph::freePositionProp])
            e->setAttribute (PluginGraph::freePositionProp, true);

        if (node->properties[PluginGraph::hiddenFromPanelProp])
            e->setAttribute (PluginGraph::hiddenFromPanelProp, true);

        if (node->properties[PluginGraph::shownInPanelProp])
            e->setAttribute (PluginGraph::shownInPanelProp, true);

        if (node->properties[PluginGraph::varyBySceneProp])
            e->setAttribute (PluginGraph::varyBySceneProp, true);

        if (node->properties.contains (PluginGraph::hiddenPortsProp))
            e->setAttribute (PluginGraph::hiddenPortsProp, node->properties[PluginGraph::hiddenPortsProp].toString());

        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        {
            auto type = (PluginWindow::Type) i;

            // Whichever it has: Keep on Top can be set before its window has ever opened
            PluginWindow::saveArrangement (node->properties, *e, type);
        }

        {
            PluginDescription pd;
            plugin->fillInPluginDescription (pd);
            e->addChildElement (pd.createXml().release());
        }

        if (includeState)
        {
            MemoryBlock m;
            node->getProcessor()->getStateInformation (m);
            e->createNewChildElement ("STATE")->addTextElement (m.toBase64Encoding());
        }

        auto layout = plugin->getBusesLayout();

        auto layouts = e->createNewChildElement ("LAYOUT");
        layouts->addChildElement (createBusLayoutXml (layout, true));
        layouts->addChildElement (createBusLayoutXml (layout, false));

        return e;
    }

    jassertfalse;
    return nullptr;
}

#if JUCE_PLUGINHOST_ARA
static std::unique_ptr<AudioPluginInstance> wrapInstanceForARA (std::unique_ptr<AudioPluginInstance> instance,
                                                                const PluginDescriptionAndPreference& description)
{
    if (instance
        && description.useARA == PluginDescriptionAndPreference::UseARA::yes
        && description.pluginDescription.hasARAExtension)
    {
        return std::make_unique<ARAPluginInstanceWrapper> (std::move (instance));
    }

    return instance;
}
#else
static std::unique_ptr<AudioPluginInstance> wrapInstanceForARA (std::unique_ptr<AudioPluginInstance> instance,
                                                                const PluginDescriptionAndPreference&)
{
    return instance;
}
#endif

static String getRestoreFailureName (const PluginDescription& description)
{
    return description.name.isNotEmpty() ? description.name : TRANS ("Unknown plugin");
}

void PluginGraph::createNodeFromXml (const XmlElement& xml, bool restorePluginWindows)
{
    PluginDescriptionAndPreference pd;
    const auto nodeUsesARA = xml.getBoolAttribute ("useARA");

    for (auto* e : xml.getChildIterator())
    {
        if (pd.pluginDescription.loadFromXml (*e))
        {
            pd.useARA = nodeUsesARA ? PluginDescriptionAndPreference::UseARA::yes
                                    : PluginDescriptionAndPreference::UseARA::no;
            break;
        }
    }

    // A Saturation node from before Drive was split from it, holding one of Drive's models, is a Drive node now
    if (pd.pluginDescription.pluginFormatName == "Internal" && pd.pluginDescription.fileOrIdentifier == "Saturation")
    {
        if (auto* state = xml.getChildByName ("STATE"))
        {
            MemoryBlock m;
            m.fromBase64Encoding (state->getAllSubText());
            if (SaturationNode::isDriveState (m))
            {
                const auto channels = std::make_pair (pd.pluginDescription.numInputChannels, pd.pluginDescription.numOutputChannels);
                SaturationNode::describe (SaturationNode::Kind::drive, pd.pluginDescription);
                std::tie (pd.pluginDescription.numInputChannels, pd.pluginDescription.numOutputChannels) = channels;
            }
        }
    }

    // The saved description first, then the scanned plugin with the same ID as a fallback
    std::vector<PluginDescriptionAndPreference> candidates { pd };

    {
        const auto allFormats = formatManager.getFormats();
        const auto matchingFormat = std::find_if (allFormats.begin(), allFormats.end(),
                                                  [&] (const AudioPluginFormat* f) { return f->getName() == pd.pluginDescription.pluginFormatName; });

        if (matchingFormat != allFormats.end())
        {
            const auto plugins = knownPlugins.getTypesForFormat (**matchingFormat);
            const auto matchingPlugin = std::find_if (plugins.begin(), plugins.end(),
                                                      [&] (const PluginDescription& desc) { return pd.pluginDescription.uniqueId == desc.uniqueId; });

            if (matchingPlugin != plugins.end())
                candidates.push_back (PluginDescriptionAndPreference { *matchingPlugin });
        }
    }

    for (const auto& description : candidates)
    {
        String errorMessage;

        auto instance = formatManager.createPluginInstance (description.pluginDescription,
                                                            graph.getSampleRate(),
                                                            graph.getBlockSize(),
                                                            errorMessage);

        if (instance != nullptr)
        {
            PluginChangeWatcher::noteCreated (instance->getPluginDescription());

            if (! finishNodeFromXml (wrapInstanceForARA (std::move (instance), description), xml, restorePluginWindows))
            {
                pluginsFailedToRestore.add (getRestoreFailureName (pd.pluginDescription));
                pluginsMissingFromLoad.add (getRestoreFailureName (pd.pluginDescription));
            }

            return;
        }
    }

    // Some formats (e.g. AUv3) can't be created synchronously; retry async.
    CURVE_AUDIO_LOG ("[PresetRestore] '%s' (%s) could not be created synchronously; retrying asynchronously",
                     pd.pluginDescription.name.toRawUTF8(), pd.pluginDescription.pluginFormatName.toRawUTF8());

    ++pendingAsyncRestores;
    createNodeFromXmlAsync (std::make_shared<const XmlElement> (xml), std::move (candidates), restorePluginWindows);
}

void PluginGraph::createNodeFromXmlAsync (std::shared_ptr<const XmlElement> nodeXml,
                                          std::vector<PluginDescriptionAndPreference> candidates,
                                          bool restorePluginWindows)
{
    jassert (! candidates.empty());

    const auto description = candidates.front();
    candidates.erase (candidates.begin());

    juce::WeakReference<PluginGraph> weakSelf (this);

    formatManager.createPluginInstanceAsync (description.pluginDescription,
                                             graph.getSampleRate(),
                                             graph.getBlockSize(),
                                             callOnMessageThread ([weakSelf, nodeXml, description, candidates, restorePluginWindows, generation = restoreGeneration]
                                                                  (std::unique_ptr<AudioPluginInstance> instance, const String&)
                                             {
                                                 auto* self = weakSelf.get();

                                                 // The graph was cleared or another preset was loaded in the meantime
                                                 if (self == nullptr || self->restoreGeneration != generation)
                                                     return;

                                                 if (instance == nullptr && ! candidates.empty())
                                                     self->createNodeFromXmlAsync (nodeXml, candidates, restorePluginWindows);
                                                 else
                                                     self->asyncNodeRestoreFinished (std::move (instance), description, *nodeXml, restorePluginWindows);
                                             }));
}

void PluginGraph::asyncNodeRestoreFinished (std::unique_ptr<AudioPluginInstance> instance,
                                            const PluginDescriptionAndPreference& description,
                                            const XmlElement& nodeXml,
                                            bool restorePluginWindows)
{
    --pendingAsyncRestores;

    const auto addFailure = [&]
    {
        PluginDescription saved;

        for (auto* e : nodeXml.getChildIterator())
            if (saved.loadFromXml (*e))
                break;

        pluginsFailedToRestore.add (getRestoreFailureName (saved));
        pluginsMissingFromLoad.add (getRestoreFailureName (saved));
        CURVE_AUDIO_LOG ("[PresetRestore] Async restore failed for '%s'", getRestoreFailureName (saved).toRawUTF8());
    };

    if (instance == nullptr)
    {
        addFailure();
    }
    else
    {
        PluginChangeWatcher::noteCreated (instance->getPluginDescription());

        // As in loadDocument(): completing the load mustn't mark the preset as edited. Kept
        // changes being restored are, though the flag may not be set again yet, and so is one made
        // just before, which listening again would forget
        editWatcher.lookNow();
        const bool wasChanged = hasChangedSinceSaved() || unsavedChangesGeneration == restoreGeneration;
        graph.removeChangeListener (this);

        if (finishNodeFromXml (wrapInstanceForARA (std::move (instance), description), nodeXml, restorePluginWindows))
        {
            const NodeID nodeID ((uint32) nodeXml.getIntAttribute ("uid"));

            // If the device changed to one with fewer outputs while this plug-in was loading,
            // the Audio Output node has shrunk, and its connections to the higher outputs would be
            // refused. Size the graph to fit them, as preConfigureGraphChannels() does on load.
            using IOProcessor = AudioProcessorGraph::AudioGraphIOProcessor;
            int outputsNeeded = 0;
            IOProcessor* audioOutputNode = nullptr;

            for (const auto& connection : restoredConnections)
                if (connection.source.nodeID == nodeID && connection.destination.channelIndex != AudioProcessorGraph::midiChannelIndex)
                    if (auto* dest = graph.getNodeForId (connection.destination.nodeID))
                        if (auto* io = dynamic_cast<IOProcessor*> (dest->getProcessor()))
                            if (io->getType() == IOProcessor::audioOutputNode)
                            {
                                audioOutputNode = io;
                                outputsNeeded = jmax (outputsNeeded, connection.destination.channelIndex + 1);
                            }

            if (audioOutputNode != nullptr && outputsNeeded > audioOutputNode->getTotalNumInputChannels())
            {
                graph.suspendProcessing (true);
                graph.setPlayConfigDetails (graph.getTotalNumInputChannels(),
                                            jmax (outputsNeeded, graph.getTotalNumOutputChannels()),
                                            graph.getSampleRate(), graph.getBlockSize());
                // No prepareToPlay needed: the graph renders into a buffer as wide as the one the
                // player passes, and the Audio Output node copies only the channels both have, so
                // the extra outputs are silent until the device has them
                // The existing Audio Output node only takes the graph's new size from this
                audioOutputNode->setParentGraph (&graph);
                graph.suspendProcessing (false);
            }

            for (const auto& connection : restoredConnections)
                if (connection.source.nodeID == nodeID || connection.destination.nodeID == nodeID)
                    graph.addConnection (connection);

            // Only this node's connections: pruning the whole graph would also delete connections
            // to Audio Output channels the current device lacks (e.g. outputs 3-4 while following
            // macOS onto 2-channel headphones), which should be kept for when the device returns
            for (const auto& connection : graph.getConnections())
                if ((connection.source.nodeID == nodeID || connection.destination.nodeID == nodeID)
                    && ! graph.isConnectionLegal (connection))
                    graph.removeConnection (connection);

            updateSingleInputs();

            CURVE_AUDIO_LOG ("[PresetRestore] Async restore succeeded for '%s' (node uid=%u)",
                             description.pluginDescription.name.toRawUTF8(), (unsigned) nodeID.uid);
        }
        else
        {
            addFailure();
        }

        changed();
        setChangedFlag (wasChanged);

        juce::WeakReference<PluginGraph> weakSelf (this);
        MessageManager::callAsync ([weakSelf, wasChanged, generation = restoreGeneration]
        {
            if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
            {
                self->setChangedFlag (wasChanged);
                self->listenForEdits();
            }
        });
    }

    if (pendingAsyncRestores == 0)
    {
        showRestoreFailures();
        releaseKeptPluginsLater();

        // Their nodes didn't exist yet when MainHostWindow::loadPreset() opened the others. Unless
        // it's holding them back while presets are switched quickly, and opens them all later
        if (! arePresetWindowsDeferred)
            openPresetPluginWindows();
    }
}

bool PluginGraph::finishNodeFromXml (std::unique_ptr<AudioPluginInstance> instance,
                                     const XmlElement& xml,
                                     bool restorePluginWindows)
{
    if (auto* layoutEntity = xml.getChildByName ("LAYOUT"))
    {
        auto layout = instance->getBusesLayout();

        readBusLayoutFromXml (layout, *instance, *layoutEntity, true);
        readBusLayoutFromXml (layout, *instance, *layoutEntity, false);

        if (! instance->setBusesLayout (layout))
            DBG ("Failed to apply saved bus layout to " + instance->getName());
    }

    if (auto node = addPinnedNode (std::move (instance), NodeID ((uint32) xml.getIntAttribute ("uid"))))
    {
        if (auto* state = xml.getChildByName ("STATE"))
        {
            MemoryBlock m;
            m.fromBase64Encoding (state->getAllSubText());

            node->getProcessor()->setStateInformation (m.getData(), (int) m.getSize());
        }

        if (xml.getBoolAttribute (livePathsWaitProp))
        {
            node->properties.set (livePathsWaitProp, true);
            node->setLivePathsWait (true);
        }

        // Which bypass it uses, before it's bypassed
        if (xml.getBoolAttribute (usesCurveBypassProp) && hasOwnBypass (*node->getProcessor()))
        {
            node->properties.set (usesCurveBypassProp, true);
            node->setUsesHostBypass (true);
        }

        // After STATE, so it overrides any bypass in the plugin's own state, either way: a plug-in
        // with a bypass parameter keeps it in its state, which may be another scene's. Not for a
        // node that can't be bypassed, which another scene's save once added bypassed
        node->setBypassed (xml.getBoolAttribute ("bypassed") && canBeBypassed (*node->getProcessor()));

        if (node->isBypassedByGraph() && node->getProcessor()->getLatencySamples() > 0)
            bypassedLatencyChanged();

        if (auto* state = xml.getChildByName ("STATE"))
            rememberStateAsSaved (*node, state->getAllSubText());

        const double posX = xml.hasAttribute ("x") ? xml.getDoubleAttribute ("x") : 0.5;
        const double posY = xml.hasAttribute ("y") ? xml.getDoubleAttribute ("y") : 0.5;
        node->properties.set ("x", jmax (0.0, posX));
        node->properties.set ("y", jmax (0.0, posY));
        node->properties.set ("useARA", xml.getBoolAttribute ("useARA"));

        if (xml.getBoolAttribute (freePositionProp))
            node->properties.set (freePositionProp, true);

        if (xml.getBoolAttribute (hiddenFromPanelProp))
            node->properties.set (hiddenFromPanelProp, true);

        if (xml.getBoolAttribute (shownInPanelProp))
            node->properties.set (shownInPanelProp, true);

        if (xml.getBoolAttribute (varyBySceneProp))
            node->properties.set (varyBySceneProp, true);

        if (xml.getBoolAttribute (mutedProp))
        {
            // Nothing to ring out yet
            node->properties.set (mutedProp, true);
            node->setOutputMuted (true);
            node->getProcessor()->suspendProcessing (true);
        }

        if (const auto hiddenPorts = xml.getStringAttribute (hiddenPortsProp); hiddenPorts.isNotEmpty())
            node->properties.set (hiddenPortsProp, hiddenPorts);

        if (const auto customName = xml.getStringAttribute ("customNodeName"); customName.isNotEmpty())
            node->properties.set ("customNodeName", customName);

        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
        {
            auto type = (PluginWindow::Type) i;

            PluginWindow::restoreArrangement (xml, node->properties, type, false);

            if (xml.hasAttribute (PluginWindow::getOpenProp (type)))
            {
                if (restorePluginWindows && node->properties[PluginWindow::getOpenProp (type)])
                {
                    jassert (node->getProcessor() != nullptr);

                    if (auto w = getOrCreateWindowFor (node, type))
                        w->toFront (true);
                }
            }
        }

        return true;
    }

    return false;
}

void PluginGraph::showRestoreFailures()
{
    if (pluginsFailedToRestore.isEmpty())
        return;

    auto options = MessageBoxOptions::makeOptionsOk (MessageBoxIconType::WarningIcon,
                                                     TRANS ("Couldn't load plugins"),
                                                     TRANS ("These plugins could not be loaded and are missing from the preset:")
                                                         + "\n\n" + pluginsFailedToRestore.joinIntoString ("\n"));

    // Native and brought forward, as above: e.g. a preset from a newer Curve, with a plug-in this
    // one doesn't have, loaded at login
    Process::makeForegroundProcess();
    messageBox = NativeMessageBox::showScopedAsync (options, nullptr);
    pluginsFailedToRestore.clear();
}

std::unique_ptr<XmlElement> PluginGraph::createXml (bool includeStates, bool withCurrentWindows) const
{
    auto xml = std::make_unique<XmlElement> ("FILTERGRAPH");
    xml->setAttribute (Curve::Scenes::windowLayoutAttribute, 1);
    xml->setAttribute (Curve::Scenes::tempoAttribute, graph.transport.getTempo());

    // Only another than 4/4, so presets that don't have one are as they were
    if (const auto sig = graph.transport.getTimeSignature(); sig != HostTransport::TimeSignature {})
        xml->setAttribute (Curve::Scenes::timeSignatureAttribute, sig.describe());

    if (arePluginWindowsLocked())
        xml->setAttribute (Curve::Scenes::windowsLockedAttribute, true);

    if (editorSize.x > 0 && editorSize.y > 0)
    {
        xml->setAttribute (Curve::Scenes::editorWidthAttribute, editorSize.x);
        xml->setAttribute (Curve::Scenes::editorHeightAttribute, editorSize.y);
    }

    for (auto* node : graph.getNodes())
    {
        auto* e = createNodeXml (node, includeStates);

        // The preset's window layout, not where the windows are now, unless that's being saved
        if (withCurrentWindows)
        {
            writeLayout (readLayout (node->properties), *e);
        }
        else
        {
            const auto saved = savedLayout.find (node->nodeID.uid);
            writeLayout (saved != savedLayout.end() ? saved->second : NamedValueSet(), *e);
        }

        // Bypassed only to compare, so saved as it was
        if (bypassedForComparison.count (node->nodeID.uid) > 0)
            e->removeAttribute ("bypassed");

        // As in the file, while the plug-in reports what it did when that was loaded or saved
        if (auto saved = statesAsSaved.find (node->nodeID.uid); saved != statesAsSaved.end())
        {
            if (auto* state = e->getChildByName ("STATE"); state != nullptr && state->getAllSubText() == saved->second.reported)
            {
                state->deleteAllTextElements();
                state->addTextElement (saved->second.inFile);
            }
        }

        xml->addChildElement (e);
    }

    for (auto& connection : graph.getConnections())
    {
        auto e = xml->createNewChildElement ("CONNECTION");

        e->setAttribute ("srcFilter", (int) connection.source.nodeID.uid);
        e->setAttribute ("srcChannel", connection.source.channelIndex);
        e->setAttribute ("dstFilter", (int) connection.destination.nodeID.uid);
        e->setAttribute ("dstChannel", connection.destination.channelIndex);
    }

    // Leave out mappings whose node is gone, e.g. a plugin that failed to load
    MidiMappingSet mappingsToSave;

    for (auto& m : midiMappings.getMappings())
        if (! m.target.isNodeTarget() || graph.getNodeForId (m.target.nodeID) != nullptr)
            mappingsToSave.assign (m);

    if (! mappingsToSave.isEmpty())
        xml->addChildElement (mappingsToSave.toXml().release());

    return xml;
}

void PluginGraph::restoreFromXml (const XmlElement& xmlAsSaved, bool restorePluginWindows)
{
    // Found before clear(), which closes their windows and stops watching them as for the rest
    auto kept = findPluginsTheLoadAlsoUses (xmlAsSaved);
    clear();
    keptForLoad = std::move (kept);

    // A preset from before window layouts: the layout it opened with
    XmlElement xml (xmlAsSaved);
    Curve::Scenes::upgradeWindowLayout (xml);
    Curve::Scenes::upgradeMidiMappings (xml);
    Curve::Scenes::upgradeFilePaths (xml);
    savedLayout = readLayouts (xml);

    sceneGroup = xml.getStringAttribute (Curve::Scenes::groupAttribute);
    loadedXml = std::make_unique<XmlElement> (xml);
    setEditorSizeIfMissing (*loadedXml, editorSize);
    graph.transport.setTempo (xml.getDoubleAttribute (Curve::Scenes::tempoAttribute, HostTransport::defaultTempo));
    graph.transport.setTimeSignature (HostTransport::TimeSignature::parse (xml.getStringAttribute (Curve::Scenes::timeSignatureAttribute, "4/4")));

    // Before its windows open, so they open locked. Presets from before had none, and load unlocked
    applyWindowLock (xml.getBoolAttribute (Curve::Scenes::windowsLockedAttribute));

    // Presets from before had none, and keep the editor's size as it is
    if (const Point<int> size { xml.getIntAttribute (Curve::Scenes::editorWidthAttribute),
                                xml.getIntAttribute (Curve::Scenes::editorHeightAttribute) };
        size.x > 0 && size.y > 0)
        editorSize = size;

    preConfigureGraphChannels (graph, &xml);

    for (auto* e : xml.getChildWithTagNameIterator ("CONNECTION"))
    {
        restoredConnections.push_back ({ { NodeID ((uint32) e->getIntAttribute ("srcFilter")), e->getIntAttribute ("srcChannel") },
                                         { NodeID ((uint32) e->getIntAttribute ("dstFilter")), e->getIntAttribute ("dstChannel") } });
    }

    bool hasBusNode = false;

    for (auto* e : xml.getChildWithTagNameIterator ("FILTER"))
        if (! skipsNodeOnLoad (*e, hasBusNode))
            createNodeFromXml (*e, restorePluginWindows);

    for (const auto& connection : restoredConnections)
        graph.addConnection (connection);

    graph.removeIllegalConnections();
    updateSingleInputs();   // edits aren't listened for until the load is done

    // Targets are looked up when a message arrives, so nodes still restoring asynchronously are fine
    if (auto* mappingsXml = xml.getChildByName (MidiMappingSet::xmlTag))
        midiMappings.restoreFromXml (*mappingsXml);

    changed();

    if (pendingAsyncRestores == 0)
    {
        showRestoreFailures();
        releaseKeptPluginsLater();
    }
}

std::vector<AudioProcessorGraph::Node::Ptr> PluginGraph::findPluginsTheLoadAlsoUses (const XmlElement& xml)
{
    const auto keyOf = [] (const PluginDescription& d) { return d.pluginFormatName + ":" + d.fileOrIdentifier; };
    const auto isInternal = [] (const PluginDescription& d)
    {
        return d.pluginFormatName.equalsIgnoreCase (Curve::AudioConstants::internalPluginFormat);
    };

    StringArray wanted;

    for (auto* e : xml.getChildWithTagNameIterator ("FILTER"))
    {
        for (auto* child : e->getChildIterator())
        {
            PluginDescription d;

            if (d.loadFromXml (*child))
            {
                if (! isInternal (d))
                    wanted.addIfNotAlreadyThere (keyOf (d));

                break;
            }
        }
    }

    // Not Curve's own, some of which hold a device or a file: they close as before
    std::vector<AudioProcessorGraph::Node::Ptr> kept;

    for (auto* node : graph.getNodes())
    {
        if (auto* instance = dynamic_cast<AudioPluginInstance*> (node->getProcessor()))
        {
            const auto d = instance->getPluginDescription();

            if (! isInternal (d) && wanted.contains (keyOf (d)))
            {
                wanted.removeString (keyOf (d));
                instance->removeListener (&latencyWatcher);
                latencyWatcher.forget (*instance);
                editWatcher.forget (*instance);
                kept.push_back (node);
            }
        }
    }

    return kept;
}

bool PluginGraph::isBypassParameterOpen (const AudioProcessorParameter* param) const
{
    const auto has = [param] (const AudioProcessorGraph::Node* node)
    {
        auto* processor = node->getProcessor();
        return processor != nullptr && processor->getBypassParameter() == param;
    };

    return std::any_of (graph.getNodes().begin(), graph.getNodes().end(), has)
        || std::any_of (keptForLoad.begin(), keptForLoad.end(), [&] (const auto& node) { return has (node.get()); });
}

void PluginGraph::releaseKeptPluginsLater()
{
    if (keptForLoad.empty())
        return;

    // Closing one can take a second or more: once the new preset's audio is running. Unless
    // another load came first, and kept its own
    MessageManager::callAsync ([weakSelf = WeakReference<PluginGraph> (this), generation = restoreGeneration]
    {
        if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
            self->keptForLoad.clear();
    });
}

bool PluginGraph::skipsNodeOnLoad (const XmlElement& nodeXml, bool& hasBusNode)
{
    const auto* plugin = nodeXml.getChildByName ("PLUGIN");

    if (plugin == nullptr || ! plugin->getStringAttribute ("format").equalsIgnoreCase (Curve::AudioConstants::internalPluginFormat))
        return false;

    const auto name = plugin->getStringAttribute ("name");

    if (! isMasterBusNodeName (name) && ! allowsNode (name))
    {
        pluginsFailedToRestore.add (name + " (not in a master preset)");
        return true;
    }

    if (! isMasterBusNodeName (name))
        return false;

    if (! allowsMasterBusNode (name) || hasBusNode)
    {
        pluginsFailedToRestore.add (name + (hasBusNode ? " (a preset has only one)" : isMaster() ? " (only in a preset)" : " (only in a master preset)"));
        return true;
    }

    hasBusNode = true;
    return false;
}

//==============================================================================
// Unsaved changes

void PluginGraph::audioProcessorChanged (AudioProcessor* processor, const ChangeDetails& details)
{
    // Not the graph's latency, which it reports as it rebuilds: a plug-in such as the Pitch or
    // Noise Gate sets its latency once it's prepared, after a load has cleared the changed flag
    if (processor == &graph)
    {
        if (details.programChanged || details.nonParameterStateChanged || details.parameterInfoChanged)
            changed();
    }
    else
        pluginStateTouched.store (true);
}

void PluginGraph::watchPluginStates()
{
    for (auto* node : graph.getNodes())
        node->getProcessor()->addListener (this);   // once each, if it's already watched
}

void PluginGraph::stopWatchingPluginStates()
{
    for (auto* node : graph.getNodes())
        node->getProcessor()->removeListener (this);
}

bool PluginGraph::hasOnlyDefaultNodes() const
{
    // A preset may start with Master, not connected (see Curve::PresetTemplate). A master preset's
    // default has From Preset, connected to the Audio Output channel for channel (see addFromPresetToOutput())
    const bool master = isMaster();

    const bool onlyDefaultNodes = std::all_of (graph.getNodes().begin(), graph.getNodes().end(), [] (auto* node)
    {
        return isConfiguredByAudioSettings (*node->getProcessor()) || isMasterBusNode (*node->getProcessor());
    });

    if (! onlyDefaultNodes)
        return false;

    const auto connections = graph.getConnections();

    if (! master)
        return connections.empty();

    using IONode = AudioProcessorGraph::AudioGraphIOProcessor;

    return ! connections.empty()
        && std::all_of (connections.begin(), connections.end(), [this] (const AudioProcessorGraph::Connection& c)
    {
        auto* source = graph.getNodeForId (c.source.nodeID);
        auto* destination = graph.getNodeForId (c.destination.nodeID);
        auto* io = destination != nullptr ? dynamic_cast<IONode*> (destination->getProcessor()) : nullptr;

        return source != nullptr && isMasterBusNode (*source->getProcessor())
            && io != nullptr && io->getType() == IONode::audioOutputNode
            && c.source.channelIndex == c.destination.channelIndex;
    });
}

bool PluginGraph::differsFromSaved (const XmlElement& current, Differences which) const
{
    if (! getFile().existsAsFile() || loadedXml == nullptr)
        return ! hasOnlyDefaultNodes();

    // Not what saving adds, or changes without a change to the preset, e.g. a plug-in updated
    const auto normalise = [which] (const XmlElement& xml)
    {
        auto copy = std::make_unique<XmlElement> (xml);
        copy->removeAttribute (Curve::Scenes::groupAttribute);

        // Resizing the editor isn't a change to the preset, though saving it keeps the size. The
        // nodes stay where they are as it's resized, so they're compared where they are, in points
        const auto width = copy->getIntAttribute (Curve::Scenes::editorWidthAttribute);
        const auto height = copy->getIntAttribute (Curve::Scenes::editorHeightAttribute);

        if (width > 0 && height > 0)
        {
            for (auto* node : copy->getChildWithTagNameIterator ("FILTER"))
            {
                if (node->hasAttribute ("x"))
                    node->setAttribute ("x", roundToInt (node->getDoubleAttribute ("x") * width));

                if (node->hasAttribute ("y"))
                    node->setAttribute ("y", roundToInt (node->getDoubleAttribute ("y") * height));
            }
        }

        copy->removeAttribute (Curve::Scenes::editorWidthAttribute);
        copy->removeAttribute (Curve::Scenes::editorHeightAttribute);

        // Presets from before the tempo or time signature were saved have none, which is the default
        if (approximatelyEqual (copy->getDoubleAttribute (Curve::Scenes::tempoAttribute, HostTransport::defaultTempo), HostTransport::defaultTempo))
            copy->removeAttribute (Curve::Scenes::tempoAttribute);

        if (HostTransport::TimeSignature::parse (copy->getStringAttribute (Curve::Scenes::timeSignatureAttribute, "4/4")) == HostTransport::TimeSignature {})
            copy->removeAttribute (Curve::Scenes::timeSignatureAttribute);

        for (auto* node : copy->getChildWithTagNameIterator ("FILTER"))
        {
            Curve::Scenes::removeDescriptionTimes (*node);

            if (auto* state = node->getChildByName ("STATE"); state != nullptr && which == Differences::editsOnly)
            {
                const auto text = Curve::withoutPlace (state->getAllSubText());
                state->deleteAllTextElements();
                state->addTextElement (text);
            }

            // The audio device nodes' channels follow the interface, not the preset, so opening it on
            // one with more or fewer channels isn't a change to it; the master bus's ends follow
            // its width setting
            if (Curve::Scenes::isAudioDeviceNode (*node))
            {
                if (auto* plugin = node->getChildByName ("PLUGIN"))
                {
                    plugin->removeAttribute ("numInputs");
                    plugin->removeAttribute ("numOutputs");
                }

                if (auto* layout = node->getChildByName ("LAYOUT"))
                    node->removeChildElement (layout, true);
            }
        }

        return copy;
    };

    return ! normalise (current)->isEquivalentTo (normalise (*loadedXml).get(), true);
}

void PluginGraph::restoreUnsavedChanges (const XmlElement& kept, const File& presetFile)
{
    graph.removeChangeListener (this);
    restoreFromXml (kept, restorePluginWindowsOnLoad);

    // The preset as saved, not as kept: a scene save rewrites the scenes still sharing it
    auto saved = presetFile.existsAsFile() ? parseXMLIfTagMatches (presetFile, "FILTERGRAPH") : nullptr;

    if (saved != nullptr)
    {
        // Its window layout as the file has it, which Restore Window Layout goes back to
        Curve::Scenes::upgradeWindowLayout (*saved);
        Curve::Scenes::upgradeMidiMappings (*saved);
        Curve::Scenes::upgradeFilePaths (*saved);
        savedLayout = readLayouts (*saved);

        sceneGroup = saved->getStringAttribute (Curve::Scenes::groupAttribute);
        loadedXml = std::move (saved);
        setEditorSizeIfMissing (*loadedXml, editorSize);
        setFile (presetFile);
        setLastDocumentOpened (presetFile);
    }
    else
    {
        sceneGroup.clear();
        loadedXml.reset();
        setFile ({});
    }

    // Not if all that was kept is where it had got to, e.g. a Player's track, which didn't mark the
    // preset as changed before Curve quit either
    const bool isEdited = loadedXml == nullptr || differsFromSaved (kept, Differences::editsOnly);

    if (isEdited)
        unsavedChangesGeneration = restoreGeneration;

    // As loadDocument(), but changed: after the change messages, which loading clears it after. Not
    // if another preset's loaded meanwhile, which these changes aren't to
    juce::WeakReference<PluginGraph> weakSelf (this);
    MessageManager::callAsync ([weakSelf, isEdited, generation = restoreGeneration]
    {
        if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
        {
            self->setChangedFlag (isEdited);
            self->listenForEdits();
        }
    });
}

//==============================================================================
// Scenes

void PluginGraph::setNodeVariesByScene (NodeID nodeID, bool shouldVary)
{
    if (auto* node = graph.getNodeForId (nodeID))
    {
        if ((bool) node->properties[varyBySceneProp] == shouldVary)
            return;

        if (shouldVary)
            node->properties.set (varyBySceneProp, true);
        else
            node->properties.remove (varyBySceneProp);

        changed();
    }
}

bool PluginGraph::doesNodeVaryByScene (NodeID nodeID) const
{
    if (auto* node = graph.getNodeForId (nodeID))
        return node->properties[varyBySceneProp];

    return false;
}

bool PluginGraph::canVaryByScene (AudioProcessor& processor)
{
    return dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (&processor) == nullptr
        && ! isConfiguredByAudioSettings (processor)
        && ! isMasterBusNode (processor); // nothing of its own to vary
}

void PluginGraph::setNodeMuted (NodeID nodeID, bool shouldBeMuted)
{
    if (auto* node = graph.getNodeForId (nodeID))
    {
        if ((bool) node->properties[mutedProp] == shouldBeMuted)
            return;

        applyMute (*node, shouldBeMuted);
        graph.sendChangeMessage();
        changed();
    }
}

void PluginGraph::setTempo (double bpm)
{
    const auto previous = graph.transport.getTempo();
    graph.transport.setTempo (bpm);

    if (! approximatelyEqual (previous, graph.transport.getTempo()))
        changed();
}

void PluginGraph::setTimeSignature (HostTransport::TimeSignature sig)
{
    if (sig == graph.transport.getTimeSignature())
        return;

    graph.transport.setTimeSignature (sig);
    changed();
}

void PluginGraph::tapTempo()
{
    const auto previous = graph.transport.getTempo();

    if (graph.transport.tap() && ! approximatelyEqual (previous, graph.transport.getTempo()))
        changed();
}

// Starting it takes back an interface released while idle: nothing plays without one, and it may
// start an instrument or the Metronome
void PluginGraph::setTransportPlaying (bool shouldPlay)
{
    if (shouldPlay)
        if (auto* idle = getIdleReleaseController())
            idle->resumeIfReleased();

    graph.transport.setPlaying (shouldPlay);
    sendChangeMessage();
}

void PluginGraph::resetProcessor (AudioProcessor& processor)
{
    const ScopedLock sl (processor.getCallbackLock());
    processor.reset();
}

void PluginGraph::applyBypass (AudioProcessorGraph::Node& node, bool shouldBeBypassed)
{
    auto& processor = *node.getProcessor();
    // Bypassed by the graph, rather than by the plug-in, it wasn't processed meanwhile
    const bool resetsWhenUnbypassed = node.isBypassedByGraph() && ! shouldBeBypassed;

    // Reset first, as it's not yet being processed again. That can take long, and holds the
    // processor's lock, which the graph doesn't wait for while it's bypassed
    if (resetsWhenUnbypassed)
        resetProcessor (processor);

    const auto latencyBefore = node.getLatencyInGraph();
    node.setBypassed (shouldBeBypassed);

    if (node.getLatencyInGraph() != latencyBefore)
        bypassedLatencyChanged();

    // A compact view's footswitch, however it was changed: the node, MIDI, a scene, Bypass All
    for (auto* w : activePluginWindows)
        if (w->node.get() == &node)
            w->nodeBypassChanged();
}

bool PluginGraph::isConfiguringAudioIO (NodeID nodeID) const
{
    for (auto* w : activePluginWindows)
        if (w->type == PluginWindow::Type::audioIO && w->node->nodeID == nodeID)
            return true;

    return false;
}

void PluginGraph::applyMute (AudioProcessorGraph::Node& node, bool shouldBeMuted)
{
    auto* processor = node.getProcessor();
    const bool wasMuted = node.properties[mutedProp];

    // Already so, e.g. the same in the scene switched to: a ring-out carries on
    if (wasMuted == shouldBeMuted)
        return;

    ringOutEnds.erase (node.nodeID.uid);

    if (shouldBeMuted)
    {
        node.properties.set (mutedProp, true);
        node.setOutputMuted (true);

        // The graph's I/O nodes pass straight to the device as they're processed, so stop at once.
        // So does the Master node: it has no outputs to mute, and sends to the master as it's
        // processed. Stopped, it sends nothing, and the master stops too (see sendsToMaster())
        const bool ringsOut = dynamic_cast<AudioProcessorGraph::AudioGraphIOProcessor*> (processor) == nullptr
                           && ! isMasterBusNode (*processor);

        if (ringsOut && ! processor->isSuspended())
        {
            ringOutEnds[node.nodeID.uid] = Time::getMillisecondCounter() + ringOutMs;
            startTimer (250);
            return;
        }

        // Left to Configure Audio I/O while it's open, which suspends it as it closes
        if (! isConfiguringAudioIO (node.nodeID))
            processor->suspendProcessing (true);

        return;
    }

    node.properties.remove (mutedProp);

    // Left suspended while Configure Audio I/O is open: its resources are released, and the
    // window prepares it again and unmutes it when it closes
    if (isConfiguringAudioIO (node.nodeID))
    {
        node.setOutputMuted (false);
        return;
    }

    // Suspended after ringing out: reset while still suspended, so nothing is processing it.
    // Still ringing out, it was processed all along, so it just carries on
    if (processor->isSuspended())
    {
        resetProcessor (*processor);
        node.setOutputMuted (false);
        processor->suspendProcessing (false);
    }
    else
    {
        node.setOutputMuted (false);
    }
}

void PluginGraph::timerCallback()
{
    const auto now = Time::getMillisecondCounter();

    for (auto it = ringOutEnds.begin(); it != ringOutEnds.end();)
    {
        auto* node = graph.getNodeForId (NodeID (it->first));

        // Gone, or unmuted meanwhile
        if (node == nullptr || ! (bool) node->properties[mutedProp])
        {
            it = ringOutEnds.erase (it);
            continue;
        }

        // Rung out: suspend it, so it isn't processed. Left to Configure Audio I/O while it's open
        if ((int32) (now - it->second) >= 0)
        {
            if (! isConfiguringAudioIO (node->nodeID))
                node->getProcessor()->suspendProcessing (true);

            it = ringOutEnds.erase (it);
            continue;
        }

        ++it;
    }

    if (ringOutEnds.empty())
        stopTimer();
}

bool PluginGraph::isNodeMuted (NodeID nodeID) const
{
    if (auto* node = graph.getNodeForId (nodeID))
        return node->properties[mutedProp];

    return false;
}

Colour PluginGraph::getSceneGroupColour (const String& group)
{
    // From its id, so it's the same each time
    static const uint32 palette[] = { 0xff4aa3ff, 0xffff9f43, 0xff5fd38d, 0xffe066ff,
                                      0xffffd23f, 0xff42d6d6, 0xffff6b81, 0xffa3a8ff };

    return Colour (palette[(size_t) (group.hashCode64() & 0x7fffffff) % std::size (palette)]);
}

std::unique_ptr<XmlElement> PluginGraph::prepareSceneSwitch (const File& file, String* whyLoadedInFull) const
{
    if (sceneGroup.isEmpty() || file == getFile())
        return nullptr;

    auto scene = parseXMLIfTagMatches (file, "FILTERGRAPH");

    if (scene == nullptr || scene->getStringAttribute (Curve::Scenes::groupAttribute) != sceneGroup)
        return nullptr;

    // A scene from before window layouts: the layout it opened with
    Curve::Scenes::upgradeWindowLayout (*scene);
    Curve::Scenes::upgradeMidiMappings (*scene);
    Curve::Scenes::upgradeFilePaths (*scene);

    const auto loadInFull = [&] (const String& why) -> std::unique_ptr<XmlElement>
    {
        if (whyLoadedInFull != nullptr)
            *whyLoadedInFull = why;

        return nullptr;
    };

    if (pendingAsyncRestores > 0)
        return loadInFull ("a plug-in was still loading");

    if (! pluginsMissingFromLoad.isEmpty() || ! pluginsFailedToRestore.isEmpty())
        return loadInFull ("a plug-in didn't load");

    // The live graph's structure: plug-ins' state is set to the scene's as it switches (see
    // switchScene()), but nodes, connections, channel layouts and MIDI mappings changed since
    // loading or saving need the scene loaded in full
    if (! Curve::Scenes::shareStructure (*createXml (false), *scene))
        return loadInFull ("nodes, connections, channel layouts or MIDI mappings changed since it was loaded or saved");

    return scene;
}

void PluginGraph::switchScene (const File& file, const XmlElement& scene)
{
    // The scene sets each node's bypass as it has it
    bypassedForComparison.clear();

    // Setting plug-ins' state changes them, which isn't an edit to this scene
    graph.removeChangeListener (this);

    // Its window layout, exactly: close the windows it doesn't have open, move those it does to
    // where it has them, and openPresetPluginWindows() opens the rest. First, as a closing window
    // records that it's closed in its node
    for (auto* w : activePluginWindows)
        w->setEditingCrop (false);

    savedLayout = readLayouts (scene);

    // Always the others, such as Configure Audio I/O, which prepares its plug-in again as it closes
    for (int i = activePluginWindows.size(); --i >= 0;)
    {
        auto* w = activePluginWindows.getUnchecked (i);

        if (! PluginWindow::isLaidOut (w->type) || ! isOpenInLayout (savedLayout, w->node->nodeID.uid, w->type))
            activePluginWindows.remove (i);
    }

    for (auto* e : scene.getChildWithTagNameIterator ("FILTER"))
    {
        auto* node = graph.getNodeForId (NodeID ((uint32) e->getIntAttribute ("uid")));

        if (node == nullptr)
            continue;

        auto* processor = node->getProcessor();

        // Where it is on the graph, its name, and whether it varies by scene, as the scene has
        // them (see Curve::Scenes::getStructure()). First, as varying decides which state it gets
        node->properties.set ("x", jmax (0.0, e->hasAttribute ("x") ? e->getDoubleAttribute ("x") : 0.5));
        node->properties.set ("y", jmax (0.0, e->hasAttribute ("y") ? e->getDoubleAttribute ("y") : 0.5));

        for (const auto& prop : { freePositionProp, hiddenFromPanelProp, varyBySceneProp })
        {
            if (e->getBoolAttribute (prop))
                node->properties.set (prop, true);
            else
                node->properties.remove (prop);
        }

        if (const auto customName = e->getStringAttribute ("customNodeName"); customName.isNotEmpty())
            node->properties.set ("customNodeName", customName);
        else
            node->properties.remove ("customNodeName");

        // Each node's state as the scene has it: its own for a node that varies by scene, and for
        // a shared one, the saved one, so the scene is as saved, whatever was changed since. A
        // shared node still as loaded or saved is left alone, so most plug-ins aren't touched
        if (auto* state = e->getChildByName ("STATE"))
        {
            const auto sceneState = state->getAllSubText();
            bool isAsScene = false;

            if (! node->properties[varyBySceneProp])
            {
                MemoryBlock now;
                processor->getStateInformation (now);
                const auto nowText = now.toBase64Encoding();
                const auto saved = statesAsSaved.find (node->nodeID.uid);

                isAsScene = nowText == sceneState
                         || (saved != statesAsSaved.end() && saved->second.reported == nowText && saved->second.inFile == sceneState);
            }

            if (! isAsScene)
            {
                MemoryBlock m;
                m.fromBase64Encoding (sceneState);
                processor->setStateInformation (m.getData(), (int) m.getSize());
            }
        }

        // After the state, as when loading
        applyBypass (*node, e->getBoolAttribute ("bypassed") && canBeBypassed (*processor));

        if (auto* state = e->getChildByName ("STATE"))
            rememberStateAsSaved (*node, state->getAllSubText());

        applyMute (*node, e->getBoolAttribute (mutedProp));

        // Where this scene's plug-in windows are
        for (int i = 0; i < (int) PluginWindow::Type::numTypes; ++i)
            PluginWindow::restoreArrangement (*e, node->properties, (PluginWindow::Type) i, true);

        forgetLeftFree (*node);
    }

    placeOpenWindowsAsLaidOut();

    // Named as this scene names their nodes
    updatePluginWindowTitles();

    graph.transport.setTempo (scene.getDoubleAttribute (Curve::Scenes::tempoAttribute, HostTransport::defaultTempo));
    graph.transport.setTimeSignature (HostTransport::TimeSignature::parse (scene.getStringAttribute (Curve::Scenes::timeSignatureAttribute, "4/4")));
    applyWindowLock (scene.getBoolAttribute (Curve::Scenes::windowsLockedAttribute));

    // Another preset is loaded, for anything planned for the previous one, e.g. a save
    ++restoreGeneration;
    // Its nodes' positions are fractions of its editor size, which a scene saved with it has
    if (const Point<int> size { scene.getIntAttribute (Curve::Scenes::editorWidthAttribute),
                                scene.getIntAttribute (Curve::Scenes::editorHeightAttribute) };
        size.x > 0 && size.y > 0)
        editorSize = size;

    loadedXml = std::make_unique<XmlElement> (scene);
    setEditorSizeIfMissing (*loadedXml, editorSize);
    setFile (file);
    setLastDocumentOpened (file);

    graph.sendChangeMessage();
    sendChangeMessage();

    // As loadDocument(): after the change messages, which would mark it as changed, and only for
    // this scene
    juce::WeakReference<PluginGraph> weakSelf (this);
    MessageManager::callAsync ([weakSelf, generation = restoreGeneration]
    {
        if (auto* self = weakSelf.get(); self != nullptr && self->restoreGeneration == generation)
        {
            self->setChangedFlag (false);
            self->listenForEdits();
        }
    });
}

String PluginGraph::readSceneGroup (const File& file)
{
    // Kept until the file changes, as reading it reads the whole file, and Curve's menu asks for
    // every preset's each time it opens (message thread only)
    JUCE_ASSERT_MESSAGE_THREAD
    struct Read { Time modified; int64 size = 0; String group; };
    static std::map<String, Read> cache;

    const auto modified = file.getLastModificationTime();
    const auto size = file.getSize();
    auto& read = cache[file.getFullPathName()];

    if (read.modified == modified && read.size == size && modified != Time())
        return read.group;

    read = { modified, size, {} };
    XmlDocument doc (file);

    if (auto outer = doc.getDocumentElement (true))
        if (outer->hasTagName ("FILTERGRAPH"))
            read.group = outer->getStringAttribute (Curve::Scenes::groupAttribute);

    return read.group;
}

Array<File> PluginGraph::getScenesInGroup (const String& group)
{
    Array<File> scenes;

    if (group.isEmpty())
        return scenes;

    for (const auto& file : getPresetFiles())
        if (readSceneGroup (file) == group)
            scenes.add (file);

    return scenes;
}

Result PluginGraph::makeSeparatePreset (const File& file, PluginGraph* loadedGraph)
{
    auto xml = parseXMLIfTagMatches (file, "FILTERGRAPH");

    if (xml == nullptr)
        return Result::fail ("Not a valid graph file");

    // Each scene's file is the whole preset as it sounds, so this is all it takes
    xml->removeAttribute (Curve::Scenes::groupAttribute);

    if (! xml->writeTo (file, {}))
        return Result::fail ("Couldn't write to the file");

    if (loadedGraph != nullptr && loadedGraph->getFile() == file)
        loadedGraph->sceneGroup.clear();

    return Result::ok();
}

PluginGraph::SceneSave PluginGraph::prepareSceneSave (const File& file, bool isNewScene) const
{
    SceneSave save;
    save.file = file;
    save.graphGeneration = restoreGeneration;

    auto candidates = getScenesInGroup (sceneGroup);

    // A new scene of a preset that isn't a scene yet: the preset joins the new group
    if (isNewScene && getFile().existsAsFile())
        candidates.addIfNotAlreadyThere (getFile());

    candidates.removeAllInstancesOf (file);

    Array<File> otherFiles;
    OwnedArray<XmlElement> otherXmls;
    const auto loadedShared = loadedXml != nullptr ? Curve::Scenes::getSharedPart (*loadedXml) : nullptr;

    // Only rewrite scenes that still share the loaded preset's graph, as every save writes it.
    // A file that merely has the same group, e.g. copied from another Mac, would otherwise lose
    // its plug-ins, and have its own bypass and settings applied to whichever nodes have its uids.
    for (const auto& other : candidates)
    {
        auto xml = parseXMLIfTagMatches (other, "FILTERGRAPH");

        if (xml != nullptr && loadedShared != nullptr
            && Curve::Scenes::getSharedPart (*xml)->isEquivalentTo (loadedShared.get(), true))
        {
            otherFiles.add (other);
            otherXmls.add (std::move (xml));
        }
        else
        {
            save.leftOut.add (other);
        }
    }

    if (otherXmls.isEmpty())
        return save;

    const auto saved = createXml();

    // A scene of the group already sharing what's saved needs no rewriting. One joining the
    // group does, to be given the group
    for (int i = 0; i < otherXmls.size(); ++i)
    {
        const auto& other = *otherXmls[i];

        if (other.getStringAttribute (Curve::Scenes::groupAttribute).isNotEmpty() && Curve::Scenes::shareGraph (*saved, other))
        {
            save.unchanged.add (otherFiles[i]);
            continue;
        }

        save.otherScenes.add (otherFiles[i]);
        save.changes.add (Curve::Scenes::describeChanges (*saved, other));
    }

    return save;
}

bool PluginGraph::sharesLoadedGraph (const File& file) const
{
    if (sceneGroup.isEmpty() || loadedXml == nullptr || readSceneGroup (file) != sceneGroup)
        return false;

    auto xml = parseXMLIfTagMatches (file, "FILTERGRAPH");
    return xml != nullptr && Curve::Scenes::shareGraph (*xml, *loadedXml);
}

static const char* const stillLoadingMessage = "Some plug-ins are still loading. Try again once they've loaded, so they're saved too.";

Result PluginGraph::saveScene (const SceneSave& save, bool* wasPresetSaved)
{
    if (wasPresetSaved != nullptr)
        *wasPresetSaved = false;

    if (save.graphGeneration != restoreGeneration)
        return Result::fail ("Another preset was loaded while this save was being prepared, so nothing was saved.");

    auto toUpdate = save.otherScenes;
    toUpdate.addArray (save.unchanged);

    const auto check = Curve::Scenes::checkSave (pendingAsyncRestores > 0, ! pluginsMissingFromLoad.isEmpty(),
                                                 save.file.existsAsFile() || ! toUpdate.isEmpty());

    if (check == Curve::Scenes::SaveCheck::stillLoading)
        return Result::fail (stillLoadingMessage);

    if (check == Curve::Scenes::SaveCheck::removesPlugins)
        return Result::fail ("These plug-ins didn't load, and saving as a scene would remove them from "
                             + String (toUpdate.isEmpty() ? "it" : "the other scenes too") + ":\n\n"
                             + pluginsMissingFromLoad.joinIntoString ("\n")
                             + "\n\nSave it as a standalone preset instead, or install the plug-ins and load the preset again.");

    auto saved = createXml (true, save.withWindowLayout);
    const auto group = sceneGroup.isNotEmpty() ? sceneGroup : Uuid().toString();
    saved->setAttribute (Curve::Scenes::groupAttribute, group);

    if (! saved->writeTo (save.file, {}))
        return Result::fail ("Couldn't write to the file");

    if (save.withWindowLayout)
        savedLayout = getCurrentLayout();

    if (wasPresetSaved != nullptr)
        *wasPresetSaved = true;

    StringArray failed, changedElsewhere;

    for (const auto& other : toUpdate)
    {
        auto otherXml = parseXMLIfTagMatches (other, "FILTERGRAPH");

        // One that shared what's saved when the save was prepared may not by now
        if (otherXml != nullptr && save.unchanged.contains (other) && Curve::Scenes::shareGraph (*saved, *otherXml))
            continue;

        // Changed elsewhere since the save was prepared, e.g. synced from another Mac: left as it
        // is, as prepareSceneSave() leaves out one that already differed
        if (otherXml != nullptr && loadedXml != nullptr && ! Curve::Scenes::shareGraph (*otherXml, *loadedXml))
        {
            changedElsewhere.add (other.getFileNameWithoutExtension());
            continue;
        }

        if (otherXml == nullptr || ! Curve::Scenes::createOtherScene (*saved, *otherXml)->writeTo (other, {}))
            failed.add (other.getFileNameWithoutExtension());
    }

    setFile (save.file);
    sceneGroup = group;

    // As read back from a file, like the other scenes it's compared with on the next save
    loadedXml = parseXML (saved->toString());
    rememberSavedStates (*saved);
    ++saveGeneration;
    unsavedChangesGeneration = 0;
    editWatcher.reset();
    setChangedFlag (false);

    StringArray problems;

    if (! failed.isEmpty())
        problems.add ("Couldn't update these scenes: " + failed.joinIntoString (", "));

    if (! changedElsewhere.isEmpty())
        problems.add ("Didn't update these scenes, as they were changed elsewhere while saving: " + changedElsewhere.joinIntoString (", "));

    if (! problems.isEmpty())
        return Result::fail (problems.joinIntoString ("\n\n"));

    return Result::ok();
}

void PluginGraph::rememberStateAsSaved (AudioProcessorGraph::Node& node, const String& inFile)
{
    MemoryBlock reported;
    node.getProcessor()->getStateInformation (reported);
    statesAsSaved[node.nodeID.uid] = { inFile, reported.toBase64Encoding() };
}

void PluginGraph::rememberSavedStates (const XmlElement& saved)
{
    // A state written as the plug-in reports it is now the file's. One written as remembered still is
    for (auto* e : saved.getChildWithTagNameIterator ("FILTER"))
    {
        if (auto* state = e->getChildByName ("STATE"))
        {
            const auto uid = (uint32) e->getIntAttribute ("uid");
            const auto text = state->getAllSubText();
            auto it = statesAsSaved.find (uid);

            if (it == statesAsSaved.end() || it->second.inFile != text)
                statesAsSaved[uid] = { text, text };
        }
    }
}

Result PluginGraph::saveSeparatePreset (const File& file, bool withWindowLayout)
{
    if (checkSave (file) == Curve::Scenes::SaveCheck::stillLoading)
        return Result::fail (stillLoadingMessage);

    auto xml = createXml (true, withWindowLayout);

    if (! xml->writeTo (file, {}))
        return Result::fail ("Couldn't write to the file");

    if (withWindowLayout)
        savedLayout = getCurrentLayout();

    setFile (file);
    sceneGroup.clear();
    pluginsMissingFromLoad.clear(); // the preset is now what was saved, without them
    loadedXml = parseXML (xml->toString());
    rememberSavedStates (*xml);
    ++saveGeneration;
    unsavedChangesGeneration = 0;
    editWatcher.reset();
    setChangedFlag (false);
    return Result::ok();
}
