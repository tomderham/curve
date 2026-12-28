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

#include "MidiControlEngine.h"
#include "../Plugins/PluginGraph.h"
#include "../UI/MainHostWindow.h"
#include "../UI/IdleReleaseController.h"
#include "../UI/OutputMonitor.h"
#include "../UI/PresetSlots.h"
#include "../UI/SessionRecovery.h"

static constexpr const char* globalMappingsKey = "midiPresetMappings";
static constexpr const char* programChangeSelectsPresetKey = "midiProgramChangeSelectsPreset";

// How soon after a learned CC press a release must arrive for the button to count as momentary
static constexpr uint32 momentaryReleaseWindowMs = 1000;

//==============================================================================
// While learning, reports which parameter of a node the user last moved in the
// plugin's GUI. Holding the node keeps its processor alive, so the listeners
// can always be removed safely.
class MidiControlEngine::ParameterWatcher final : private AudioProcessorParameter::Listener,
                                                  private AsyncUpdater
{
public:
    ParameterWatcher (MidiControlEngine& e, PluginGraph& g, AudioProcessorGraph::Node::Ptr n)
        : node (std::move (n)), graph (g), engine (e)
    {
        for (auto* param : node->getProcessor()->getParameters())
            param->addListener (this);
    }

    ~ParameterWatcher() override
    {
        cancelPendingUpdate();

        for (auto* param : node->getProcessor()->getParameters())
            param->removeListener (this);
    }

    const AudioProcessorGraph::Node::Ptr node;
    PluginGraph& graph;

private:
    // Both may be called on any thread
    void parameterGestureChanged (int index, bool gestureIsStarting) override
    {
        if (! gestureIsStarting)
            return;

        sawGesture = true;
        touched (index, true);
    }

    void parameterValueChanged (int index, float) override
    {
        // Fallback for plugins that never report gestures
        if (! sawGesture)
            touched (index, false);
    }

    void touched (int index, bool fromGesture)
    {
        lastTouchedIndex = index;
        lastTouchWasGesture = fromGesture;
        triggerAsyncUpdate();
    }

    void handleAsyncUpdate() override
    {
        // Without a gesture, only count changes made with the mouse, not the plugin's own updates
        if (! lastTouchWasGesture && ! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
            return;

        engine.parameterTouched (graph, node->nodeID, lastTouchedIndex);
    }

    MidiControlEngine& engine;
    std::atomic<bool> sawGesture { false };
    std::atomic<bool> lastTouchWasGesture { false };
    std::atomic<int> lastTouchedIndex { -1 };
};

//==============================================================================
MidiControlEngine::MidiControlEngine (MidiMessageCollector& collector)
    : passThrough (collector)
{
    if (auto* settings = getUserSettings())
        if (auto xml = settings->getXmlValue (globalMappingsKey))
            globalMappings.restoreFromXml (*xml);

    rebuildTable();
}

MidiControlEngine::~MidiControlEngine()
{
    isAlive->store (false, std::memory_order_release);
    cancelPendingUpdate();
    setGraph (nullptr);
    setMasterGraph (nullptr);
}

void MidiControlEngine::setGraph (PluginGraph* newGraph)          { replaceGraph (graph, newGraph); }
void MidiControlEngine::setMasterGraph (PluginGraph* newGraph)    { replaceGraph (masterGraph, newGraph); }

void MidiControlEngine::setMasterMappingsActive (bool shouldBeActive)
{
    if (masterMappingsActive != shouldBeActive)
    {
        masterMappingsActive = shouldBeActive;
        rebuildTable();
    }
}

void MidiControlEngine::replaceGraph (PluginGraph*& current, PluginGraph* newGraph)
{
    if (current == newGraph)
        return;

    watchers.clear();
    learnTarget.reset();
    learnGraph = nullptr;
    lastLearned.reset();

    if (current != nullptr)
    {
        current->removeChangeListener (this);
        current->graph.removeChangeListener (this);
    }

    current = newGraph;

    if (current != nullptr)
    {
        current->addChangeListener (this);
        current->graph.addChangeListener (this);
    }

    rebuildTable();
    updateWatchers();
}

//==============================================================================
std::shared_ptr<const MidiControlEngine::Table> MidiControlEngine::getTable() const
{
    const SpinLock::ScopedLockType sl (tableLock);
    return table;
}

void MidiControlEngine::rebuildTable()
{
    auto newTable = std::make_shared<Table>();

    const auto addFrom = [&newTable] (const PluginGraph& g, bool inMaster)
    {
        for (const auto& m : g.getMidiMappings().getMappings())
            newTable->entries.push_back ({ m, inMaster, g.getGraphGeneration() });
    };

    if (graph != nullptr)
        addFrom (*graph, false);

    if (masterGraph != nullptr && masterMappingsActive)
        addFrom (*masterGraph, true);

    // A control the preset or the master maps does that instead, as Program Change Selects Preset
    // yields to it
    for (auto& m : globalMappings.getMappings())
        if (std::none_of (newTable->entries.begin(), newTable->entries.end(),
                          [&m] (const Entry& own) { return own.mapping.trigger == m.trigger; }))
            newTable->entries.push_back ({ m });

    newTable->programChangeSelectsPreset = isProgramChangePresetSelectEnabled();

    // Swapped, so the old one is freed after the lock, which the MIDI threads spin on
    std::shared_ptr<const Table> replaced = std::move (newTable);
    const SpinLock::ScopedLockType sl (tableLock);
    std::swap (table, replaced);
}

void MidiControlEngine::updateCapturing()
{
    capturing = learnMode || presetStepTarget.has_value();
}

void MidiControlEngine::updateWatchers()
{
    if (! learnMode)
    {
        watchers.clear();
        return;
    }

    watchers.erase (std::remove_if (watchers.begin(), watchers.end(),
                                    [] (const auto& w) { return w->graph.graph.getNodeForId (w->node->nodeID) != w->node.get(); }),
                    watchers.end());

    for (auto* g : { graph, masterGraph })
    {
        if (g == nullptr)
            continue;

        for (auto* node : g->graph.getNodes())
        {
            auto* processor = node->getProcessor();

            if (processor == nullptr || processor->getParameters().isEmpty())
                continue;

            const bool alreadyWatched = std::any_of (watchers.begin(), watchers.end(),
                                                     [node] (const auto& w) { return w->node.get() == node; });

            if (! alreadyWatched)
                watchers.push_back (std::make_unique<ParameterWatcher> (*this, *g, node));
        }
    }
}

void MidiControlEngine::changeListenerCallback (ChangeBroadcaster*)
{
    rebuildTable();

    if (! learnMode)
        return;

    updateWatchers();

    // Also when another preset loaded, whose node with the same ID is a different plug-in
    if (learnTarget.has_value() && learnGraph != nullptr
        && (learnGraph->getGraphGeneration() != learnTargetGeneration
            || (learnTarget->isNodeTarget() && learnGraph->graph.getNodeForId (learnTarget->nodeID) == nullptr)))
    {
        learnTarget.reset();
        learnGraph = nullptr;
        lastLearned.reset();
        showLearnStatus();

        if (onLearnStateChanged != nullptr)
            onLearnStateChanged();
    }
}

//==============================================================================
void MidiControlEngine::handleIncomingMidiMessage (MidiInput*, const MidiMessage& message)
{
    const bool forLearning = capturing && MidiTrigger::fromMessage (message).has_value();
    bool consume = forLearning;

    if (! consume)
    {
        if (auto t = getTable())
        {
            consume = (t->programChangeSelectsPreset && message.isProgramChange())
                   || std::any_of (t->entries.begin(), t->entries.end(),
                                   [&] (const Entry& e) { return e.mapping.trigger.matches (message); });
        }
    }

    if (! consume)
    {
        forwardToGraph (message);
        return;
    }

    {
        const ScopedLock sl (pendingLock);
        pending.push_back ({ message, forLearning });
    }

    triggerAsyncUpdate();
}

void MidiControlEngine::queueForGraphs (const MidiMessage& message)
{
    passThrough.addMessageToQueue (message);

    if (auto* master = masterPassThrough.load (std::memory_order_acquire))
        master->addMessageToQueue (message);
}

void MidiControlEngine::forwardToGraph (const MidiMessage& message)
{
    // Keep-alive traffic from a controller must neither hold the interface open nor wake it
    if (message.isActiveSense() || message.isMidiClock())
    {
        queueForGraphs (message);
        return;
    }

    auto* idle = getIdleReleaseController();

    const bool isClosed = idle != nullptr && idle->noteMidiActivity();

    {
        const ScopedLock sl (heldLock);

        // Behind any still held, once it's open too
        if (! isClosed && heldWhileReleased.isEmpty())
        {
            queueForGraphs (message);
            return;
        }

        heldWhileReleased.add (message, Time::getMillisecondCounter());
    }

    // Runs after the wake that noteMidiActivity() queued has begun. It may take a while, e.g. if macOS
    // has to be asked about the microphone first
    MessageManager::callAsync ([this, token = isAlive]
    {
        if (! token->load (std::memory_order_acquire))
            return;

        const auto forward = [this, token]
        {
            if (token->load (std::memory_order_acquire))
                forwardHeld();
        };

        if (auto* controller = getIdleReleaseController())
            controller->callWhenOpen (forward);
        else
            forward();
    });
}

void MidiControlEngine::forwardHeld()
{
    const ScopedLock sl (heldLock);
    heldWhileReleased.release (Time::getMillisecondCounter(), [this] (const MidiMessage& m) { queueForGraphs (m); });
}

void MidiControlEngine::handleAsyncUpdate()
{
    std::vector<PendingMessage> messages;

    {
        const ScopedLock sl (pendingLock);
        messages.swap (pending);
    }

    const auto t = getTable();

    // Only the latest value of each absolute mapping matters, so a fast knob doesn't flood the plugin
    std::vector<std::pair<const Entry*, int>> latestAbsoluteValues;
    presetLoaded = false;

    for (auto& p : messages)
    {
        // The rest were meant for the nodes of the previous preset, but a preset control's
        // release still counts, or its next press would be taken for the same one. The master
        // stays through the switch, so its nodes still get theirs, below
        if (presetLoaded && p.message.isController() && ! MidiMapping::isPress (MidiMapping::getControlValue (p.message)))
        {
            stepPresses.release (p.message);
            repeatedPresses.release (p.message);
        }

        if (p.forLearning)
        {
            if (! presetLoaded)
                handleLearnMessage (p.message);

            continue;
        }

        listeners.call ([&p] (Listener& l) { l.mappedMessageReceived (p.message); });

        bool matched = false;
        const bool repeatedPress = isRepeatedPress (p.message);

        for (auto& e : t->entries)
        {
            const auto& m = e.mapping;

            if (! m.trigger.matches (p.message) || (presetLoaded && ! e.inMaster))
                continue;

            matched = true;
            const auto value = MidiMapping::getControlValue (p.message);

            // Learning guessed a latching button, but it sends only presses: toggle from now on. While
            // its node is muted, only corrected, as the press does nothing then
            if (repeatedPress && m.mode == MidiMapping::Mode::follow && m.modeGuessed
                && m.target.kind != MidiMappingTarget::Kind::tapTempo && isCurrent (e))
            {
                auto corrected = e;
                corrected.mapping.mode = MidiMapping::Mode::toggle;
                corrected.mapping.modeGuessed = false;
                const bool skipped = isSkippedWhileMuted (*t, e);
                getGraph (e)->assignMidiMapping (corrected.mapping);

                if (! skipped)
                    applyMapping (corrected, value);

                continue;
            }

            if (isSkippedWhileMuted (*t, e))
                continue;

            if (m.mode != MidiMapping::Mode::absolute)
            {
                applyMapping (e, value);
                continue;
            }

            auto existing = std::find_if (latestAbsoluteValues.begin(), latestAbsoluteValues.end(),
                                          [&e] (const auto& entry) { return entry.first == &e; });

            if (existing != latestAbsoluteValues.end())
                existing->second = value;
            else
                latestAbsoluteValues.emplace_back (&e, value);
        }

        if (! matched && ! presetLoaded && t->programChangeSelectsPreset && p.message.isProgramChange())
            loadPresetForProgram (p.message.getProgramChangeNumber());
    }

    for (auto& [entry, value] : latestAbsoluteValues)
        if (! presetLoaded || entry->inMaster)
            applyMapping (*entry, value);
}

bool MidiControlEngine::isRepeatedPress (const MidiMessage& message)
{
    if (! message.isController())
        return false;

    const auto trigger = MidiTrigger::fromMessage (message);
    return trigger.has_value() && repeatedPresses.isRepeatedPress (*trigger, message.getControllerValue(), Time::getMillisecondCounter());
}

// Not once another preset or master preset has loaded, whose node with the same ID is a different
// plug-in, until the table is made again
bool MidiControlEngine::isCurrent (const Entry& e) const
{
    const auto* g = getGraph (e);
    return g != nullptr && g->getGraphGeneration() == e.generation;
}

bool MidiControlEngine::isSkippedWhileMuted (const Table& t, const Entry& e) const
{
    const auto& m = e.mapping;
    const auto* g = getGraph (e);

    // A control with several targets, e.g. the level of each scene's instrument, leaves muted ones
    // alone: they're not heard, and changing a shared one would change it in every scene. Several in
    // the same graph, so one in the master makes no difference to the preset's
    if (m.target.kind != MidiMappingTarget::Kind::parameter || g == nullptr || ! g->isNodeMuted (m.target.nodeID))
        return false;

    return std::count_if (t.entries.begin(), t.entries.end(), [&e] (const Entry& other)
                          { return other.inMaster == e.inMaster && other.mapping.trigger == e.mapping.trigger; }) > 1;
}

void MidiControlEngine::applyMapping (const Entry& e, int controlValue)
{
    const auto& m = e.mapping;

    if ((m.target.isNodeTarget() || m.target.isHostTarget()) && ! isCurrent (e))
        return;

    // The one its target is in
    auto* const targetGraph = getGraph (e);
    const bool pressed = MidiMapping::isPress (controlValue);

    switch (m.target.kind)
    {
        case MidiMappingTarget::Kind::nextPreset:
        case MidiMappingTarget::Kind::previousPreset:
        case MidiMappingTarget::Kind::pluginWindows:
        case MidiMappingTarget::Kind::windowLayout:
        case MidiMappingTarget::Kind::nextMasterPreset:
        case MidiMappingTarget::Kind::previousMasterPreset:
        case MidiMappingTarget::Kind::outputMono:
        case MidiMappingTarget::Kind::outputDim:
        case MidiMappingTarget::Kind::outputMute:
        {
            // Not every value of a knob, or turning it would step through every preset
            if (m.trigger.type == MidiTrigger::Type::controller ? ! stepPresses.isPress (m.trigger, controlValue, Time::getMillisecondCounter())
                                                                : ! pressed)
                return;

            if (m.target.kind == MidiMappingTarget::Kind::pluginWindows)
            {
                if (onTogglePluginWindows != nullptr)
                    onTogglePluginWindows();
            }
            else if (m.target.kind == MidiMappingTarget::Kind::windowLayout)
            {
                if (onRestoreWindowLayout != nullptr)
                    onRestoreWindowLayout();
            }
            else if (m.target.kind == MidiMappingTarget::Kind::nextMasterPreset
                     || m.target.kind == MidiMappingTarget::Kind::previousMasterPreset)
            {
                if (onStepMasterPreset != nullptr)
                    onStepMasterPreset (m.target.kind == MidiMappingTarget::Kind::nextMasterPreset ? 1 : -1);
            }
            else if (m.target.isOutputSwitch())
            {
                auto& flag = m.target.kind == MidiMappingTarget::Kind::outputMono ? OutputMonitor::mono
                           : m.target.kind == MidiMappingTarget::Kind::outputDim  ? OutputMonitor::dimmed
                                                                                  : OutputMonitor::muted;
                flag.store (! flag.load());
            }
            else
            {
                stepPreset (m.target.kind == MidiMappingTarget::Kind::nextPreset ? 1 : -1);
            }

            return;
        }

        case MidiMappingTarget::Kind::bypass:
        {
            if (targetGraph == nullptr)
                return;

            if (auto* node = targetGraph->graph.getNodeForId (m.target.nodeID))
            {
                if (m.mode == MidiMapping::Mode::follow)
                    targetGraph->setNodeBypassed (m.target.nodeID, pressed != m.invert);
                else if (pressed)
                    targetGraph->setNodeBypassed (m.target.nodeID, ! node->isBypassed());
            }

            return;
        }

        case MidiMappingTarget::Kind::tempo:
        {
            if (targetGraph == nullptr)
                return;

            const auto toTempo = [] (float normalised)
            {
                return MidiMappingTarget::minMappedTempo + (MidiMappingTarget::maxMappedTempo - MidiMappingTarget::minMappedTempo) * normalised;
            };

            const auto from = toTempo (m.minValue), to = toTempo (m.maxValue);

            switch (m.mode)
            {
                case MidiMapping::Mode::absolute:
                    targetGraph->setTempo (toTempo (m.scale (controlValue)));
                    break;

                // Between From and To, e.g. from a footswitch: to whichever is further from the tempo now
                case MidiMapping::Mode::toggle:
                    if (pressed)
                    {
                        const auto now = targetGraph->getTransport().getTempo();
                        targetGraph->setTempo (std::abs (now - from) <= std::abs (now - to) ? to : from);
                    }
                    break;

                case MidiMapping::Mode::follow:
                    targetGraph->setTempo ((pressed != m.invert) ? to : from);
                    break;
            }

            return;
        }

        // A latching button taps on every change, as each press sends the other value; a momentary
        // one on each press, not its release
        case MidiMappingTarget::Kind::tapTempo:
            if (targetGraph != nullptr && (pressed || m.mode == MidiMapping::Mode::follow))
                targetGraph->tapTempo();
            return;

        case MidiMappingTarget::Kind::transport:
            if (targetGraph == nullptr)
                return;

            if (m.mode == MidiMapping::Mode::follow)
                targetGraph->setTransportPlaying (pressed != m.invert);
            else if (pressed)
                targetGraph->setTransportPlaying (! targetGraph->getTransport().isPlaying());
            return;

        case MidiMappingTarget::Kind::mute:
        {
            if (targetGraph == nullptr || targetGraph->graph.getNodeForId (m.target.nodeID) == nullptr)
                return;

            if (m.mode == MidiMapping::Mode::follow)
                targetGraph->setNodeMuted (m.target.nodeID, pressed != m.invert);
            else if (pressed)
                targetGraph->setNodeMuted (m.target.nodeID, ! targetGraph->isNodeMuted (m.target.nodeID));

            return;
        }

        case MidiMappingTarget::Kind::parameter:
        {
            if (targetGraph == nullptr)
                return;

            auto* node = targetGraph->graph.getNodeForId (m.target.nodeID);
            auto* processor = node != nullptr ? node->getProcessor() : nullptr;
            auto* param = processor != nullptr ? m.target.findParameter (*processor) : nullptr;

            if (param == nullptr)
                return;

            float newValue = 0.0f;

            switch (m.mode)
            {
                case MidiMapping::Mode::absolute:
                    newValue = m.scale (controlValue);
                    break;

                case MidiMapping::Mode::toggle:
                    if (! pressed)
                        return;

                    // To whichever end it's furthest from, so it works with From above To
                    newValue = std::abs (param->getValue() - m.minValue) <= std::abs (param->getValue() - m.maxValue)
                                 ? m.maxValue : m.minValue;
                    break;

                case MidiMapping::Mode::follow:
                    newValue = (pressed != m.invert) ? m.maxValue : m.minValue;
                    break;
            }

            if (approximatelyEqual (param->getValue(), newValue))
                return;

            param->beginChangeGesture();
            param->setValueNotifyingHost (newValue);
            param->endChangeGesture();
            return;
        }
    }
}

// As the menu bar panel and Curve's menus list them: each scene group's scenes together, where its
// first comes, so Next and Previous step down the list as it's seen. Program numbers stay
// alphabetical, as assigned, so a controller's buttons keep their presets
static Array<File> getPresetFilesInOrderShown()
{
    const auto files = PluginGraph::getPresetFiles();
    std::vector<std::string> groups;

    for (const auto& file : files)
        groups.push_back (PluginGraph::readSceneGroup (file).toStdString());

    Array<File> shown;

    for (const auto i : PresetSlotsCore::groupedOrder (groups))
        shown.add (files[(int) i]);

    return shown;
}

void MidiControlEngine::stepPreset (int delta)
{
    const auto files = getPresetFilesInOrderShown();

    if (files.isEmpty())
        return;

    // From one that's waiting to load, so presses in quick succession each step on
    const auto waiting = getPendingPreset != nullptr ? getPendingPreset() : File();
    const auto from = waiting != File() ? waiting : graph != nullptr ? graph->getFile() : File();
    const auto current = files.indexOf (from);
    const auto index = current < 0 ? (delta > 0 ? 0 : files.size() - 1)
                                    : (current + delta + files.size()) % files.size();

    loadPreset (files[index]);
}

// As assigned in Preferences > MIDI, the rest following the presets' order (see PresetSlots)
void MidiControlEngine::loadPresetForProgram (int program)
{
    const auto file = PresetSlots::findPreset (PresetSlots::Kind::program, program, PluginGraph::getPresetFiles());

    if (file != File())
        loadPreset (file);
}

void MidiControlEngine::loadPreset (const File& file)
{
    // Not under an open dialog, such as Save Preset, which may be about to save the loaded preset
    // or its scenes, or Audio Settings, nor under the prompt about unsaved changes kept from before,
    // which JUCE doesn't count as modal, and whose answer would replace what this loads
    if (Component::getNumCurrentlyModalComponents() > 0 || SessionRecovery::isAsking())
        return;

    if (file.existsAsFile() && onLoadPreset != nullptr)
    {
        onLoadPreset (file);
        presetLoaded = true;
    }
}

//==============================================================================
void MidiControlEngine::setLearning (bool shouldLearn)
{
    if (learnMode == shouldLearn)
        return;

    learnMode = shouldLearn;
    learnTarget.reset();
    learnGraph = nullptr;
    lastLearned.reset();

    // A preset button's release goes to learning meanwhile, so it mustn't stay held
    stepPresses.clear();

    updateCapturing();
    updateWatchers();
    rebuildTable();
    showLearnStatus();

    if (onLearnStateChanged != nullptr)
        onLearnStateChanged();
}

void MidiControlEngine::selectLearnTarget (const MidiMappingTarget& target, PluginGraph* targetGraph)
{
    if (targetGraph == nullptr)
        targetGraph = graph;

    if (! learnMode || targetGraph == nullptr || (learnGraph == targetGraph && learnTarget == target))
        return;

    learnTarget = target;
    learnGraph = targetGraph;
    learnTargetGeneration = targetGraph->getGraphGeneration();
    lastLearned.reset();
    showLearnStatus();

    if (onLearnStateChanged != nullptr)
        onLearnStateChanged();
}

bool MidiControlEngine::isLearnTarget (const PluginGraph& g, AudioProcessorGraph::NodeID nodeID) const
{
    return learnMode && learnGraph == &g && learnTarget.has_value() && learnTarget->isNodeTarget() && learnTarget->nodeID == nodeID;
}

void MidiControlEngine::parameterTouched (PluginGraph& g, AudioProcessorGraph::NodeID nodeID, int paramIndex)
{
    if (! learnMode)
        return;

    if (auto* node = g.graph.getNodeForId (nodeID))
        if (auto* processor = node->getProcessor(); processor != nullptr && isPositiveAndBelow (paramIndex, processor->getParameters().size()))
            selectLearnTarget (MidiMappingTarget::forParameter (nodeID, *processor, paramIndex), &g);
}

bool MidiControlEngine::learnTargetHasMapping() const
{
    return learnGraph != nullptr && learnTarget.has_value() && learnGraph->getMidiMappings().findFor (*learnTarget) != nullptr;
}

void MidiControlEngine::removeMappingForLearnTarget()
{
    if (! learnTargetHasMapping())
        return;

    learnGraph->removeMidiMappingFor (*learnTarget);
    lastLearned.reset();
    showLearnStatus ("MIDI Learn: removed the mapping for " + describeTarget (*learnGraph, *learnTarget));

    if (onLearnStateChanged != nullptr)
        onLearnStateChanged();
}

void MidiControlEngine::handleLearnMessage (const MidiMessage& message)
{
    const auto trigger = MidiTrigger::fromMessage (message);

    if (! trigger.has_value())
        return;

    const auto value = MidiMapping::getControlValue (message);
    const bool repeatedPress = isRepeatedPress (message);

    if (presetStepTarget.has_value())
    {
        // Wait for a press, so a button's release can't be learned on its own
        if (! MidiMapping::isPress (value))
            return;

        // One button for next or previous, not both
        globalMappings.assign ({ *trigger, *presetStepTarget, MidiMapping::Mode::toggle }, true);
        saveGlobalMappings();
        rebuildTable();

        presetStepTarget.reset();
        updateCapturing();

        if (auto callback = std::exchange (onPresetStepLearned, nullptr))
            callback (*trigger);

        return;
    }

    if (! learnMode || graph == nullptr)
        return;

    if (! learnTarget.has_value() || learnGraph == nullptr)
    {
        showLearnStatus ("MIDI Learn: first move a control in a plugin window, click a bypass button or the tempo controls, or right-click a node and select Mute");
        return;
    }

    // More messages from the control just learned
    if (lastLearned.has_value() && lastLearned->trigger == *trigger)
    {
        // A CC button that sends a value on press and 0 on release is momentary, so toggle on each
        // press; so is one that sends only presses, as a latching one alternates
        if (lastLearned->mode == MidiMapping::Mode::follow
            && ((value == 0 && Time::getMillisecondCounter() - lastLearnedTime < momentaryReleaseWindowMs)
                || repeatedPress))
        {
            lastLearned->mode = MidiMapping::Mode::toggle;
            lastLearned->modeGuessed = false;
            learnGraph->assignMidiMapping (*lastLearned);
        }

        return;
    }

    if (message.isNoteOff())
        return;

    MidiMapping mapping;
    mapping.trigger = *trigger;
    mapping.target = *learnTarget;
    mapping.mode = MidiMapping::getDefaultMode (*trigger, *learnTarget);

    // An on/off parameter, such as Mute or Record, follows a CC button like bypass does: it starts
    // latching, and switches to toggle below if the button turns out to be momentary
    if (mapping.mode == MidiMapping::Mode::absolute && trigger->type == MidiTrigger::Type::controller)
        if (auto* node = learnGraph->graph.getNodeForId (learnTarget->nodeID))
            if (auto* processor = node->getProcessor())
                if (auto* param = learnTarget->findParameter (*processor); param != nullptr && (param->isBoolean() || param->getNumSteps() == 2))
                    mapping.mode = MidiMapping::Mode::follow;

    // Until the button shows itself: a release soon after, or another press, makes it toggle
    mapping.modeGuessed = mapping.mode == MidiMapping::Mode::follow;

    learnGraph->assignMidiMapping (mapping);
    lastLearned = mapping;
    lastLearnedTime = Time::getMillisecondCounter();

    // A control can have several targets, so say what else it controls, in the preset or the master
    StringArray others;
    for (const auto* g : { graph, masterGraph })
        if (g != nullptr)
            for (const auto& m : g->getMidiMappings().getMappings())
                if (m.trigger == *trigger && (g != learnGraph || m.target != *learnTarget))
                    others.add (describeTarget (*g, m.target));

    showLearnStatus ("MIDI Learn: mapped " + trigger->describe() + String::fromUTF8 (" \xe2\x86\x92 ") + describeTarget (*learnGraph, *learnTarget)
                     + (others.isEmpty() ? String() : ", which also controls " + others.joinIntoString (", ")));

    if (onLearnStateChanged != nullptr)
        onLearnStateChanged();
}

void MidiControlEngine::learnPresetStep (bool next, std::function<void (const MidiTrigger&)> onLearned)
{
    presetStepTarget = MidiMappingTarget::forPresetStep (next);
    stepPresses.clear();
    onPresetStepLearned = std::move (onLearned);
    updateCapturing();
}

void MidiControlEngine::learnPluginWindowsControl (std::function<void (const MidiTrigger&)> onLearned)
{
    learnGlobalControl (MidiMappingTarget::forPluginWindows(), std::move (onLearned));
}

void MidiControlEngine::learnGlobalControl (const MidiMappingTarget& target, std::function<void (const MidiTrigger&)> onLearned)
{
    presetStepTarget = target;
    stepPresses.clear();
    onPresetStepLearned = std::move (onLearned);
    updateCapturing();
}

void MidiControlEngine::cancelPresetStepLearn()
{
    presetStepTarget.reset();
    onPresetStepLearned = nullptr;
    updateCapturing();
}

String MidiControlEngine::describeTarget (const PluginGraph& g, const MidiMappingTarget& target) const
{
    if (! target.isNodeTarget())
        return g.describeMidiMappingTarget (target);

    const auto separator = String::fromUTF8 (" \xe2\x80\xba ");
    return (g.isMaster() ? "Master" + separator : String()) + g.getNodeDisplayName (target.nodeID) + separator + g.describeMidiMappingTarget (target);
}

void MidiControlEngine::showLearnStatus (const String& detail)
{
    if (onStatusMessage == nullptr)
        return;

    if (! learnMode)
    {
        onStatusMessage ({});
        return;
    }

    if (detail.isNotEmpty())
    {
        onStatusMessage (detail);
        return;
    }

    if (! learnTarget.has_value() || learnGraph == nullptr)
    {
        onStatusMessage ("MIDI Learn: move a control in a plugin window, click a bypass button or the tempo controls, or right-click a node and select Mute  "
                         + String::fromUTF8 ("\xe2\x80\xa2") + "  Esc to finish");
        return;
    }

    String message = "MIDI Learn: " + describeTarget (*learnGraph, *learnTarget) + " selected, now move a MIDI control";

    if (auto* existing = learnGraph->getMidiMappings().findFor (*learnTarget))
        message << " (currently " << existing->trigger.describe() << ", Delete removes it)";

    onStatusMessage (message);
}

//==============================================================================
void MidiControlEngine::clearGlobalMapping (const MidiMappingTarget& target)
{
    if (globalMappings.removeFor (target))
    {
        saveGlobalMappings();
        rebuildTable();
    }
}

void MidiControlEngine::clearGlobalMappings()
{
    globalMappings.clear();
    stepPresses.clear();
    saveGlobalMappings();
    rebuildTable();
}

void MidiControlEngine::saveGlobalMappings()
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue (globalMappingsKey, globalMappings.toXml().get());
        settings->saveIfNeeded();
    }
}

bool MidiControlEngine::isProgramChangePresetSelectEnabled()
{
    if (auto* settings = getUserSettings())
        return settings->getBoolValue (programChangeSelectsPresetKey, false);

    return false;
}

void MidiControlEngine::setProgramChangePresetSelectEnabled (bool shouldBeEnabled)
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue (programChangeSelectsPresetKey, shouldBeEnabled);
        settings->saveIfNeeded();
    }

    rebuildTable();
}
