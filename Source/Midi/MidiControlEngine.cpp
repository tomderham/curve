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
    ParameterWatcher (MidiControlEngine& e, AudioProcessorGraph::Node::Ptr n)
        : node (std::move (n)), engine (e)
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

        engine.parameterTouched (node->nodeID, lastTouchedIndex);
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
}

void MidiControlEngine::setGraph (PluginGraph* newGraph)
{
    if (graph == newGraph)
        return;

    watchers.clear();
    learnTarget.reset();
    lastLearned.reset();

    if (graph != nullptr)
    {
        graph->removeChangeListener (this);
        graph->graph.removeChangeListener (this);
    }

    graph = newGraph;

    if (graph != nullptr)
    {
        graph->addChangeListener (this);
        graph->graph.addChangeListener (this);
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

    if (graph != nullptr)
        newTable->mappings = graph->getMidiMappings().getMappings();

    // A control the preset maps does that instead, as Program Change Selects Preset yields to it
    for (auto& m : globalMappings.getMappings())
        if (std::none_of (newTable->mappings.begin(), newTable->mappings.end(),
                          [&m] (const MidiMapping& own) { return own.trigger == m.trigger; }))
            newTable->mappings.push_back (m);

    newTable->programChangeSelectsPreset = isProgramChangePresetSelectEnabled();

    const SpinLock::ScopedLockType sl (tableLock);
    table = std::move (newTable);
}

void MidiControlEngine::updateCapturing()
{
    capturing = learnMode || presetStepTarget.has_value();
}

void MidiControlEngine::updateWatchers()
{
    if (! learnMode || graph == nullptr)
    {
        watchers.clear();
        return;
    }

    watchers.erase (std::remove_if (watchers.begin(), watchers.end(),
                                    [this] (const auto& w) { return graph->graph.getNodeForId (w->node->nodeID) != w->node.get(); }),
                    watchers.end());

    for (auto* node : graph->graph.getNodes())
    {
        auto* processor = node->getProcessor();

        if (processor == nullptr || processor->getParameters().isEmpty())
            continue;

        const bool alreadyWatched = std::any_of (watchers.begin(), watchers.end(),
                                                 [node] (const auto& w) { return w->node.get() == node; });

        if (! alreadyWatched)
            watchers.push_back (std::make_unique<ParameterWatcher> (*this, node));
    }
}

void MidiControlEngine::changeListenerCallback (ChangeBroadcaster*)
{
    rebuildTable();

    if (! learnMode)
        return;

    updateWatchers();

    // Also when another preset loaded, whose node with the same ID is a different plug-in
    if (learnTarget.has_value()
        && (graph->getGraphGeneration() != learnTargetGeneration
            || (learnTarget->isNodeTarget() && graph->graph.getNodeForId (learnTarget->nodeID) == nullptr)))
    {
        learnTarget.reset();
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
                   || std::any_of (t->mappings.begin(), t->mappings.end(),
                                   [&] (const MidiMapping& m) { return m.trigger.matches (message); });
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

    if (idle == nullptr || ! idle->noteMidiActivity())
    {
        queueForGraphs (message);
        return;
    }

    {
        const ScopedLock sl (heldLock);
        heldWhileReleased.push_back (message);
    }

    // Runs after the wake that noteMidiActivity() queued, once the device has restarted
    MessageManager::callAsync ([this, token = isAlive]
    {
        if (! token->load (std::memory_order_acquire))
            return;

        std::vector<MidiMessage> toForward;

        {
            const ScopedLock sl (heldLock);
            toForward.swap (heldWhileReleased);
        }

        for (auto& m : toForward)
            queueForGraphs (m);
    });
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
    std::vector<std::pair<const MidiMapping*, int>> latestAbsoluteValues;
    presetLoaded = false;

    for (auto& p : messages)
    {
        // The rest were meant for the nodes of the previous preset, but a preset control's
        // release still counts, or its next press would be taken for the same one
        if (presetLoaded)
        {
            if (p.message.isController() && ! MidiMapping::isPress (MidiMapping::getControlValue (p.message)))
                stepPresses.release (p.message);

            continue;
        }

        if (p.forLearning)
        {
            handleLearnMessage (p.message);
            continue;
        }

        listeners.call ([&p] (Listener& l) { l.mappedMessageReceived (p.message); });

        bool matched = false;
        const bool repeatedPress = isRepeatedPress (p.message);

        for (auto& m : t->mappings)
        {
            if (! m.trigger.matches (p.message))
                continue;

            matched = true;
            const auto value = MidiMapping::getControlValue (p.message);

            // Learning guessed a latching button, but it sends only presses: toggle from now on. While
            // its node is muted, only corrected, as the press does nothing then
            if (repeatedPress && m.mode == MidiMapping::Mode::follow && m.modeGuessed
                && m.target.kind != MidiMappingTarget::Kind::tapTempo && graph != nullptr)
            {
                auto corrected = m;
                corrected.mode = MidiMapping::Mode::toggle;
                corrected.modeGuessed = false;
                const bool skipped = isSkippedWhileMuted (*t, m);
                graph->assignMidiMapping (corrected);

                if (! skipped)
                    applyMapping (corrected, value);

                continue;
            }

            if (isSkippedWhileMuted (*t, m))
                continue;

            if (m.mode != MidiMapping::Mode::absolute)
            {
                applyMapping (m, value);
                continue;
            }

            auto existing = std::find_if (latestAbsoluteValues.begin(), latestAbsoluteValues.end(),
                                          [&m] (const auto& entry) { return entry.first == &m; });

            if (existing != latestAbsoluteValues.end())
                existing->second = value;
            else
                latestAbsoluteValues.emplace_back (&m, value);
        }

        if (! matched && t->programChangeSelectsPreset && p.message.isProgramChange())
            loadPresetForProgram (p.message.getProgramChangeNumber());
    }

    if (! presetLoaded)
        for (auto& [mapping, value] : latestAbsoluteValues)
            applyMapping (*mapping, value);
}

bool MidiControlEngine::isRepeatedPress (const MidiMessage& message)
{
    if (! message.isController())
        return false;

    auto& last = lastControllerValues[(size_t) ((message.getChannel() - 1) * 128 + message.getControllerNumber())];
    const bool repeated = MidiMapping::isPress (last) && MidiMapping::isPress (message.getControllerValue());
    last = message.getControllerValue();
    return repeated;
}

bool MidiControlEngine::isSkippedWhileMuted (const Table& t, const MidiMapping& m) const
{
    // A control with several targets, e.g. the level of each scene's instrument, leaves muted ones
    // alone: they're not heard, and changing a shared one would change it in every scene
    if (m.target.kind != MidiMappingTarget::Kind::parameter || graph == nullptr || ! graph->isNodeMuted (m.target.nodeID))
        return false;

    return std::count_if (t.mappings.begin(), t.mappings.end(), [&m] (const MidiMapping& other) { return other.trigger == m.trigger; }) > 1;
}

void MidiControlEngine::applyMapping (const MidiMapping& m, int controlValue)
{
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
            if (graph == nullptr)
                return;

            if (auto* node = graph->graph.getNodeForId (m.target.nodeID))
            {
                if (m.mode == MidiMapping::Mode::follow)
                    graph->setNodeBypassed (m.target.nodeID, pressed != m.invert);
                else if (pressed)
                    graph->setNodeBypassed (m.target.nodeID, ! node->isBypassed());
            }

            return;
        }

        case MidiMappingTarget::Kind::tempo:
        {
            if (graph == nullptr)
                return;

            const auto toTempo = [] (float normalised)
            {
                return MidiMappingTarget::minMappedTempo + (MidiMappingTarget::maxMappedTempo - MidiMappingTarget::minMappedTempo) * normalised;
            };

            const auto from = toTempo (m.minValue), to = toTempo (m.maxValue);

            switch (m.mode)
            {
                case MidiMapping::Mode::absolute:
                    graph->setTempo (toTempo (m.scale (controlValue)));
                    break;

                // Between From and To, e.g. from a footswitch: to whichever is further from the tempo now
                case MidiMapping::Mode::toggle:
                    if (pressed)
                    {
                        const auto now = graph->getTransport().getTempo();
                        graph->setTempo (std::abs (now - from) <= std::abs (now - to) ? to : from);
                    }
                    break;

                case MidiMapping::Mode::follow:
                    graph->setTempo ((pressed != m.invert) ? to : from);
                    break;
            }

            return;
        }

        // A latching button taps on every change, as each press sends the other value; a momentary
        // one on each press, not its release
        case MidiMappingTarget::Kind::tapTempo:
            if (graph != nullptr && (pressed || m.mode == MidiMapping::Mode::follow))
                graph->tapTempo();
            return;

        case MidiMappingTarget::Kind::transport:
            if (graph == nullptr)
                return;

            if (m.mode == MidiMapping::Mode::follow)
                graph->setTransportPlaying (pressed != m.invert);
            else if (pressed)
                graph->setTransportPlaying (! graph->getTransport().isPlaying());
            return;

        case MidiMappingTarget::Kind::mute:
        {
            if (graph == nullptr || graph->graph.getNodeForId (m.target.nodeID) == nullptr)
                return;

            if (m.mode == MidiMapping::Mode::follow)
                graph->setNodeMuted (m.target.nodeID, pressed != m.invert);
            else if (pressed)
                graph->setNodeMuted (m.target.nodeID, ! graph->isNodeMuted (m.target.nodeID));

            return;
        }

        case MidiMappingTarget::Kind::parameter:
        {
            if (graph == nullptr)
                return;

            auto* node = graph->graph.getNodeForId (m.target.nodeID);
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

void MidiControlEngine::selectLearnTarget (const MidiMappingTarget& target)
{
    if (! learnMode || learnTarget == target)
        return;

    learnTarget = target;
    learnTargetGeneration = graph != nullptr ? graph->getGraphGeneration() : 0;
    lastLearned.reset();
    showLearnStatus();

    if (onLearnStateChanged != nullptr)
        onLearnStateChanged();
}

void MidiControlEngine::parameterTouched (AudioProcessorGraph::NodeID nodeID, int paramIndex)
{
    if (! learnMode || graph == nullptr)
        return;

    if (auto* node = graph->graph.getNodeForId (nodeID))
        if (auto* processor = node->getProcessor(); processor != nullptr && isPositiveAndBelow (paramIndex, processor->getParameters().size()))
            selectLearnTarget (MidiMappingTarget::forParameter (nodeID, *processor, paramIndex));
}

bool MidiControlEngine::learnTargetHasMapping() const
{
    return graph != nullptr && learnTarget.has_value() && graph->getMidiMappings().findFor (*learnTarget) != nullptr;
}

void MidiControlEngine::removeMappingForLearnTarget()
{
    if (! learnTargetHasMapping())
        return;

    graph->removeMidiMappingFor (*learnTarget);
    lastLearned.reset();
    showLearnStatus ("MIDI Learn: removed the mapping for " + describeTarget (*learnTarget));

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

    if (! learnTarget.has_value())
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
            graph->assignMidiMapping (*lastLearned);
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
        if (auto* node = graph->graph.getNodeForId (learnTarget->nodeID))
            if (auto* processor = node->getProcessor())
                if (auto* param = learnTarget->findParameter (*processor); param != nullptr && (param->isBoolean() || param->getNumSteps() == 2))
                    mapping.mode = MidiMapping::Mode::follow;

    // Until the button shows itself: a release soon after, or another press, makes it toggle
    mapping.modeGuessed = mapping.mode == MidiMapping::Mode::follow;

    graph->assignMidiMapping (mapping);
    lastLearned = mapping;
    lastLearnedTime = Time::getMillisecondCounter();

    // A control can have several targets, so say what else it controls
    StringArray others;
    for (const auto& m : graph->getMidiMappings().getMappings())
        if (m.trigger == *trigger && m.target != *learnTarget)
            others.add (describeTarget (m.target));

    showLearnStatus ("MIDI Learn: mapped " + trigger->describe() + String::fromUTF8 (" \xe2\x86\x92 ") + describeTarget (*learnTarget)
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

String MidiControlEngine::describeTarget (const MidiMappingTarget& target) const
{
    if (graph == nullptr)
        return {};

    if (! target.isNodeTarget())
        return graph->describeMidiMappingTarget (target);

    return graph->getNodeDisplayName (target.nodeID) + String::fromUTF8 (" \xe2\x80\xba ") + graph->describeMidiMappingTarget (target);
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

    if (! learnTarget.has_value())
    {
        onStatusMessage ("MIDI Learn: move a control in a plugin window, click a bypass button or the tempo controls, or right-click a node and select Mute  "
                         + String::fromUTF8 ("\xe2\x80\xa2") + "  Esc to finish");
        return;
    }

    String message = "MIDI Learn: " + describeTarget (*learnTarget) + " selected, now move a MIDI control";

    if (auto* existing = graph->getMidiMappings().findFor (*learnTarget))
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
