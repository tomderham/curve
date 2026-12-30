/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#include "ABSwitchNode.h"

namespace
{
// The crossfade's shape: raised cosine, equal gain (the inputs are near alike; in Outputs mode
// the outputs' gains add up to one)
double shape (double p) { return 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * p); }
}

//==============================================================================
juce::AudioProcessor::BusesProperties ABSwitchNode::makeBuses (Mode mode)
{
    const auto main = BusesProperties().withInput ("A", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    return mode == Mode::outputs ? main.withOutput ("B", juce::AudioChannelSet::stereo(), true)
                                 : main.withInput ("B", juce::AudioChannelSet::stereo(), true);
}

ABSwitchNode::ABSwitchNode (Mode initialMode)
    : AudioPluginInstance (makeBuses (initialMode))
{
    // The parameter's ID stays "select" (MIDI mappings and automation go by it); its name is
    // for either mode
    auto parameter = InternalParameter::makeChoice ("select", "Select", { "A", "B", "C", "D" }, 0);
    selectParam = parameter.get();
    addHostedParameter (std::move (parameter));
    selectParam->addListener (this);

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));
}

ABSwitchNode::~ABSwitchNode()
{
    selectParam->removeListener (this);
}

void ABSwitchNode::select (int choice)
{
    choice = std::clamp (choice, 0, getNumChoices() - 1);
    if (selectParam->getIndex() == choice)
        return;

    selectParam->beginChangeGesture();
    selectParam->set ((float) choice);
    selectParam->endChangeGesture();
}

void ABSwitchNode::parameterValueChanged (int, float)
{
    // From any thread: a click, a key, a MIDI control or a preset
    const int now = selectParam->getIndex();
    if (const int was = current.exchange (now); was != now)
        previous.store (was);
}

void ABSwitchNode::setMode (Mode mode)
{
    if (mode == getMode())
        return;

    const bool toOutputs = mode == Mode::outputs;
    if (toOutputs && getMatch() != Match::off)
        stopMatching();     // only inputs are matched

    // Through one input and one output: the side that switches gives up its extra buses first
    const int count = getNumChoices();
    Curve::NodeBuses::change (*this, [this, toOutputs, count]
    {
        while (getBusCount (toOutputs) > 1 && removeBus (toOutputs)) {}
        while (getBusCount (! toOutputs) < count && addBus (! toOutputs)) {}
    });
}

void ABSwitchNode::setNumChoices (int count)
{
    count = std::clamp (count, minChoices, maxChoices);
    if (count == getNumChoices())
        return;

    const bool isInput = getMode() == Mode::inputs;
    Curve::NodeBuses::change (*this, [this, count, isInput]
    {
        while (getBusCount (isInput) < count && addBus (isInput)) {}
        while (getBusCount (isInput) > count && removeBus (isInput)) {}
    });

    if (selectParam->getIndex() >= getNumChoices())
        select (getNumChoices() - 1);
}

bool ABSwitchNode::canAddBus (bool isInput) const
{
    const int ins = getBusCount (true), outs = getBusCount (false);
    return isInput ? outs == 1 && ins < maxChoices
                   : ins == 1 && outs < maxChoices;
}

bool ABSwitchNode::canRemoveBus (bool isInput) const
{
    return getBusCount (isInput) > 1;
}

bool ABSwitchNode::canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties)
{
    if (! isAddingBuses)
        return canRemoveBus (isInput);
    if (! canAddBus (isInput))
        return false;

    outNewBusProperties.busName = choiceName (getBusCount (isInput));
    outNewBusProperties.defaultLayout = getChannelLayoutOfBus (true, 0);   // as wide as the main input
    outNewBusProperties.isActivatedByDefault = true;
    return true;
}

void ABSwitchNode::setCustomName (int choice, const juce::String& name)
{
    const auto trimmed = name.trim().substring (0, maxNameLength).trim();
    const auto kept = trimmed == choiceName (choice) ? juce::String() : trimmed;   // its letter is no name
    if (customNames[(size_t) choice] == kept)
        return;

    customNames[(size_t) choice] = kept;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

juce::String ABSwitchNode::getBusDisplayName (bool isInput, int bus) const
{
    if (getMode() == Mode::outputs)
        return isInput ? juce::String ("Input") : getDisplayName (bus);
    return isInput ? getDisplayName (bus) : juce::String ("Output");
}

void ABSwitchNode::startMatching()
{
    if (getMode() != Mode::inputs)
        return;

    clearTrims();
    matchRestart.store (true, std::memory_order_relaxed);
    match.store (Match::listening, std::memory_order_release);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void ABSwitchNode::stopMatching()
{
    match.store (Match::off, std::memory_order_release);
    clearTrims();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void ABSwitchNode::clearTrims() noexcept
{
    for (auto& t : trimsDb)
        t.store (0.0f, std::memory_order_relaxed);
}

double ABSwitchNode::getTargetTrim (int k) const noexcept
{
    // Only once matched, so that trims half written aren't heard
    const float db = getTrimDb (k);
    return getMatch() != Match::matched || bypassParam->isOn() || db >= 0.0f ? 1.0 : std::pow (10.0, db / 20.0);
}

void ABSwitchNode::listen (const juce::AudioBuffer<float>& buffer, int numSamples, int channels)
{
    if (matchRestart.exchange (false, std::memory_order_relaxed))
        loudness.reset();

    LoudnessMatch::Inputs inputs {};
    const int numInputs = std::min (getBusCount (true), maxChoices);

    for (int k = 0; k < numInputs; ++k)
    {
        const auto* bus = getBus (true, k);
        const int width = bus != nullptr && bus->isEnabled() ? std::min ({ channels, bus->getNumberOfChannels(), LoudnessMatch::maxChannels }) : 0;
        const int first = getChannelIndexInProcessBlockBuffer (true, k, 0);
        for (int c = 0; c < width; ++c)
            if (first + c < buffer.getNumChannels())
                inputs[(size_t) k][(size_t) c] = buffer.getReadPointer (first + c);
    }

    if (! loudness.process (inputs, numSamples) || loudness.getNumBlocks() < matchSeconds * LoudnessMatch::blocksPerSecond)
        return;

    // Down to the quietest of those heard, never up, so matching can't clip
    float quietest = 1000.0f;
    int heard = 0;
    for (int k = 0; k < numInputs; ++k)
        if (const float lufs = loudness.getLoudness (k); lufs > LoudnessMatch::noLoudness)
        {
            quietest = std::min (quietest, lufs);
            ++heard;
        }

    if (heard < 2)
        return;     // it goes on listening, to the latest seconds

    for (int k = 0; k < maxChoices; ++k)
    {
        const float lufs = loudness.getLoudness (k);
        trimsDb[(size_t) k].store (lufs > LoudnessMatch::noLoudness ? std::max (-maxTrimDb, quietest - lufs) : 0.0f, std::memory_order_relaxed);
    }

    // Unless it's been turned off meanwhile
    auto expected = Match::listening;
    if (match.compare_exchange_strong (expected, Match::matched, std::memory_order_acq_rel))
        justMatched.notify();
}

int ABSwitchNode::getTarget() const noexcept
{
    if (bypassParam->isOn())
        return getMode() == Mode::outputs ? everyOutput : 0;
    return getSelected();
}

void ABSwitchNode::prepareToPlay (double sampleRate, int)
{
    step = 1.0 / (crossfadeSeconds * (sampleRate > 0.0 ? sampleRate : 48000.0));
    target = getTarget();
    for (int k = 0; k < maxChoices; ++k)
        from[(size_t) k] = targetGain (k);
    position = 1.0;

    trimStep = 1.0 / (0.02 * (sampleRate > 0.0 ? sampleRate : 48000.0));
    for (int k = 0; k < maxChoices; ++k)
        trims[(size_t) k] = getTargetTrim (k);
    loudness.prepare (sampleRate);
}

void ABSwitchNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int channels = juce::jmin (getMainBusNumInputChannels(), buffer.getNumChannels());
    if (isSuspended() || numSamples == 0 || channels == 0)
        return;

    // A new choice: the fade starts from the mix as it stands, so a change of mind halfway is as
    // smooth as any switch
    if (const int chosen = getTarget(); chosen != target)
    {
        const double s = shape (position);
        for (int k = 0; k < maxChoices; ++k)
            from[(size_t) k] = (1.0 - s) * from[(size_t) k] + s * targetGain (k);
        target = chosen;
        position = 0.0;
    }

    if (getMode() == Mode::outputs)
    {
        switchOutputs (buffer, numSamples, channels);
        return;
    }

    if (getMatch() == Match::listening)
        listen (buffer, numSamples, channels);      // before A's channels become the output's
    switchInputs (buffer, numSamples, channels);
}

void ABSwitchNode::switchInputs (juce::AudioBuffer<float>& buffer, int numSamples, int channels)
{
    const int inputs = std::min (getBusCount (true), maxChoices);

    // Each input's channels, or none where it's off or not that wide; A's are the output's
    std::array<std::array<const float*, 2>, maxChoices> in {};
    for (int k = 1; k < inputs; ++k)
    {
        const auto* bus = getBus (true, k);
        const int width = bus != nullptr && bus->isEnabled() ? bus->getNumberOfChannels() : 0;
        const int first = getChannelIndexInProcessBlockBuffer (true, k, 0);
        for (int c = 0; c < std::min (channels, 2); ++c)
            in[(size_t) k][(size_t) c] = c < width && first + c < buffer.getNumChannels() ? buffer.getReadPointer (first + c) : nullptr;
    }

    // The trims, each on its way to where it should be over some ms, so matching doesn't click
    std::array<double, maxChoices> trimTargets {};
    bool trimsMoving = false;
    for (int k = 0; k < maxChoices; ++k)
    {
        trimTargets[(size_t) k] = getTargetTrim (k);
        trimsMoving = trimsMoving || std::abs (trimTargets[(size_t) k] - trims[(size_t) k]) > 0.0;
    }

    if (position >= 1.0 && ! trimsMoving)   // settled
    {
        const auto trim = (float) trims[(size_t) target];
        if (target == 0)
        {
            if (trim < 1.0f)
                for (int c = 0; c < channels; ++c)
                    buffer.applyGain (c, 0, numSamples, trim);
            return;   // A, already in place
        }
        for (int c = 0; c < channels; ++c)
        {
            if (const auto* x = c < 2 ? in[(size_t) target][(size_t) c] : nullptr)
                buffer.copyFrom (c, 0, x, numSamples, trim);
            else
                buffer.clear (c, 0, numSamples);
        }
        return;
    }

    const double start = position;
    const auto startTrims = trims;
    for (int c = 0; c < std::min (channels, 2); ++c)
    {
        trims = startTrims;
        auto* out = buffer.getWritePointer (c);
        const auto* to = target == 0 ? nullptr : in[(size_t) target][(size_t) c];
        double p = start;
        for (int i = 0; i < numSamples; ++i)
        {
            p = std::min (1.0, p + step);
            const double s = shape (p);
            for (size_t k = 0; k < trims.size(); ++k)
                trims[k] += std::clamp (trimTargets[k] - trims[k], -trimStep, trimStep);
            const double a = trims[0] * out[i];
            double mix = from[0] * a;
            for (int k = 1; k < inputs; ++k)
                if (const auto* x = in[(size_t) k][(size_t) c]; x != nullptr && from[(size_t) k] != 0.0)
                    mix += from[(size_t) k] * trims[(size_t) k] * x[i];
            const double next = target == 0 ? a : (to != nullptr ? trims[(size_t) target] * to[i] : 0.0);
            out[i] = (float) ((1.0 - s) * mix + s * next);
        }
        position = p;
    }
}

void ABSwitchNode::switchOutputs (juce::AudioBuffer<float>& buffer, int numSamples, int channels)
{
    const int outputs = std::min (getBusCount (false), maxChoices);

    // Each output's channels after A, or none where it's off or not that wide; A's are the
    // input's, so they're written last
    std::array<std::array<float*, 2>, maxChoices> out {};
    for (int k = 1; k < outputs; ++k)
    {
        const auto* bus = getBus (false, k);
        const int width = bus != nullptr && bus->isEnabled() ? bus->getNumberOfChannels() : 0;
        const int first = getChannelIndexInProcessBlockBuffer (false, k, 0);
        for (int c = 0; c < std::min (channels, 2); ++c)
            out[(size_t) k][(size_t) c] = c < width && first + c < buffer.getNumChannels() ? buffer.getWritePointer (first + c) : nullptr;
    }

    if (position >= 1.0)   // settled: the input to the target, or to all, silence elsewhere
    {
        for (int k = 1; k < outputs; ++k)
            for (int c = 0; c < std::min (channels, 2); ++c)
                if (auto* y = out[(size_t) k][(size_t) c])
                {
                    if (targetGain (k) > 0.0)
                        juce::FloatVectorOperations::copy (y, buffer.getReadPointer (c), numSamples);
                    else
                        juce::FloatVectorOperations::clear (y, numSamples);
                }
        if (targetGain (0) <= 0.0)
            for (int c = 0; c < channels; ++c)
                buffer.clear (c, 0, numSamples);
        return;
    }

    const double start = position;
    for (int c = 0; c < std::min (channels, 2); ++c)
    {
        auto* x = buffer.getWritePointer (c);
        double p = start;
        for (int i = 0; i < numSamples; ++i)
        {
            p = std::min (1.0, p + step);
            const double s = shape (p);
            const double sample = x[i];
            for (int k = 1; k < outputs; ++k)
                if (auto* y = out[(size_t) k][(size_t) c])
                    y[i] = (float) (((1.0 - s) * from[(size_t) k] + s * targetGain (k)) * sample);
            x[i] = (float) (((1.0 - s) * from[0] + s * targetGain (0)) * sample);
        }
        position = p;
    }
}

bool ABSwitchNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();
    if (inSet.isDisabled() || inSet != outSet || inSet.size() > 2)
        return false;

    // 2-4 inputs and an output, or an input and 2-4 outputs; one of each between the two
    const int ins = layouts.inputBuses.size(), outs = layouts.outputBuses.size();
    if (! ((outs == 1 && ins >= 1 && ins <= maxChoices) || (ins == 1 && outs >= minChoices && outs <= maxChoices)))
        return false;

    // The others: off, or as wide as the main input
    for (const auto* buses : { &layouts.inputBuses, &layouts.outputBuses })
        for (int k = 1; k < buses->size(); ++k)
            if (const auto set = (*buses)[k]; ! set.isDisabled() && set.size() != inSet.size())
                return false;
    return true;
}

void ABSwitchNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.manufacturerName = "Curve";
    description.version = "1.0.0";
    description.fileOrIdentifier = "ABSwitch";
    description.uniqueId = 0x41425357; // "ABSW"
    description.isInstrument = false;
    description.numInputChannels = getTotalNumInputChannels();
    description.numOutputChannels = getTotalNumOutputChannels();
    description.hasSharedContainer = false;
}

// The inputs or outputs are the node's buses, which the preset keeps with every node's, and the
// mode follows from them (they're restored before the state): "mode" is only for reading
void ABSwitchNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("AB_SWITCH");
    xml.setAttribute ("version", 3);
    xml.setAttribute ("mode", getMode() == Mode::outputs ? "outputs" : "inputs");
    xml.setAttribute ("select", choiceName (selectParam->getIndex()));
    xml.setAttribute ("bypass", bypassParam->isOn());
    for (int k = 0; k < maxChoices; ++k)
        if (customNames[(size_t) k].isNotEmpty())
            xml.setAttribute ("name" + choiceName (k), customNames[(size_t) k]);
    if (getMatch() == Match::matched)
        for (int k = 0; k < maxChoices; ++k)
            xml.setAttribute ("trim" + choiceName (k), getTrimDb (k));
    copyXmlToBinary (xml, destData);
}

void ABSwitchNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("AB_SWITCH"))
    {
        const auto name = xml->getStringAttribute ("select", "A");
        const int choice = name.isNotEmpty() ? (int) name[0] - 'A' : 0;
        selectParam->set ((float) std::clamp (choice, 0, maxChoices - 1));
        bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        for (int k = 0; k < maxChoices; ++k)
            customNames[(size_t) k] = xml->getStringAttribute ("name" + choiceName (k)).trim().substring (0, maxNameLength);

        for (int k = 0; k < maxChoices; ++k)
        {
            const auto db = (float) xml->getDoubleAttribute ("trim" + choiceName (k), 0.0);
            trimsDb[(size_t) k].store (std::isfinite (db) ? std::clamp (db, -maxTrimDb, 0.0f) : 0.0f, std::memory_order_relaxed);
        }
        match.store (xml->hasAttribute ("trimA") ? Match::matched : Match::off, std::memory_order_release);
    }
}
