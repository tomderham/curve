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
#include "BassAmpNode.h"

namespace
{
    std::unique_ptr<InternalParameter> makeKnob (const char* id, const char* name, float defaultValue = 5.0f)
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v) { return juce::String (v, 1); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), defaultValue, options);
    }

    std::unique_ptr<InternalParameter> makeLevel (const char* id, const char* name, float low, float high)
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v)
        {
            const int tenths = juce::roundToInt (v * 10.0f);   // so that 0 has no sign
            return (tenths > 0 ? "+" : "") + juce::String (tenths / 10.0, 1) + " dB";
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (low, high, 0.1f), 0.0f, options);
    }

    /** The crossover's knob, as the frequency it's at. */
    std::unique_ptr<InternalParameter> makeCrossover()
    {
        const auto hz = [] (float v) { return ComboDsp::SolidState400Controls::crossoverHz (v / 10.0); };
        InternalParameter::Options options;
        options.label = "Hz";
        // From 1000 as the panel's 1.6k, as "1004 Hz" is wider than the knob
        options.valueToText = [hz] (float v)
        {
            const int f = juce::roundToInt (hz (v));
            return f < 1000 ? juce::String (f) + " Hz" : juce::String (f / 1000.0, 1) + "k";
        };
        options.textToValue = [hz] (const juce::String& t)
        {
            const double typed = t.getDoubleValue() * (t.containsIgnoreCase ("k") ? 1000.0 : 1.0);
            float low = 0.0f, high = 10.0f;
            for (int n = 0; n < 16; ++n)
            {
                const float middle = 0.5f * (low + high);
                (hz (middle) < typed ? low : high) = middle;
            }
            return 0.5f * (low + high);
        };
        return std::make_unique<InternalParameter> ("crossover", "Crossover", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 6.0f, options);
    }
}

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> BassAmpNode::makeFactoryPresets()
{
    return {
        { "Round and Warm",    { { "gain", 3.5 }, { "bass", 5.5 }, { "middle", 5.5 }, { "frequency", "450 Hz" }, { "treble", 3.5 }, { "master", 4.0 } } },
        { "Rock Growl",        { { "gain", 6.0 }, { "bass", 5.0 }, { "middle", 7.0 }, { "frequency", "800 Hz" }, { "treble", 5.5 }, { "master", 4.0 } } },
        { "Pushed Hard",       { { "gain", 8.0 }, { "bass", 4.5 }, { "middle", 7.0 }, { "frequency", "800 Hz" }, { "treble", 5.0 }, { "master", 7.0 } } },
        { "Scooped Slap",      { { "gain", 3.5 }, { "bass", 5.5 }, { "middle", 2.5 }, { "frequency", "450 Hz" }, { "treble", 6.0 }, { "ultraHigh", true }, { "master", 4.5 } } },
        { "Deep and Dark",     { { "gain", 4.5 }, { "bass", 5.0 }, { "ultraLow", true }, { "treble", 3.0 }, { "master", 4.5 } } },
        { "Pick Attack",       { { "gain", 5.5 }, { "bass", 4.5 }, { "middle", 7.0 }, { "frequency", "1.6 kHz" }, { "treble", 6.0 }, { "master", 4.0 } } },

        { "Tight and Clean",   { { "model", "Solid-State 400" }, { "volume", 4.5 }, { "treble", 5.0 }, { "highMid", 5.0 }, { "lowMid", 5.5 }, { "bass", 5.0 }, { "boost", 3.0 }, { "lowMaster", 5.0 }, { "output", 4.0 } } },
        { "Punchy Boost",      { { "model", "Solid-State 400" }, { "volume", 6.5 }, { "treble", 5.0 }, { "highMid", 6.5 }, { "lowMid", 7.0 }, { "bass", 5.5 }, { "boost", 8.0 }, { "lowMaster", 2.0 } } },
        { "Contoured Slap",    { { "model", "Solid-State 400" }, { "volume", 5.0 }, { "contour", true }, { "treble", 5.5 }, { "highMid", 5.0 }, { "lowMid", 5.0 }, { "bass", 6.0 }, { "boost", 4.0 }, { "lowMaster", 4.0 } } },
        { "Bright Fingers",    { { "model", "Solid-State 400" }, { "volume", 4.5 }, { "highBoost", true }, { "treble", 4.0 }, { "highMid", 5.5 }, { "lowMid", 6.5 }, { "bass", 5.5 }, { "boost", 4.0 }, { "lowMaster", 4.0 }, { "output", 3.0 } } },
        { "Bi-Amped",          { { "model", "Solid-State 400" }, { "biAmp", "Bi-Amp" }, { "volume", 4.5 }, { "crossover", 6.0 }, { "treble", 5.0 }, { "highMid", 5.5 }, { "lowMid", 6.0 }, { "bass", 5.5 }, { "boost", 5.0 }, { "highMaster", 2.5 }, { "lowMaster", 5.0 } } },
    };
}

BassAmpNode::BassAmpNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "Tube 300", "Solid-State 400" }, 0));
    bassParam = add (makeKnob ("bass", "Bass"));
    trebleParam = add (makeKnob ("treble", "Treble"));
    padParam = add (InternalParameter::makeBool ("pad", "Pad", false));
    jackParam = add (InternalParameter::makeChoice ("jack", "Input", { "Normal", "Bright", "-15 dB" }, 0));

    gainParam = add (makeKnob ("gain", "Gain", 4.0f));
    middleParam = add (makeKnob ("middle", "Middle"));
    frequencyParam = add (InternalParameter::makeChoice ("frequency", "Middle Frequency", { "220 Hz", "450 Hz", "800 Hz", "1.6 kHz", "3 kHz" }, 2));
    masterParam = add (makeKnob ("master", "Master", 4.0f));
    ultraLowParam = add (InternalParameter::makeBool ("ultraLow", "Ultra Low", false));
    ultraHighParam = add (InternalParameter::makeBool ("ultraHigh", "Ultra High", false));
    clampParam = add (InternalParameter::makeBool ("clamp", "Clamp", true));

    volumeParam = add (makeKnob ("volume", "Volume", 4.5f));
    highMidParam = add (makeKnob ("highMid", "High Mid"));
    lowMidParam = add (makeKnob ("lowMid", "Low Mid"));
    boostParam = add (makeKnob ("boost", "Boost", 4.0f));
    boostOnParam = add (InternalParameter::makeBool ("boostOn", "Boost Switch", true));
    lowCutParam = add (InternalParameter::makeBool ("lowCut", "Low Cut", false));
    contourParam = add (InternalParameter::makeBool ("contour", "Contour", false));
    highBoostParam = add (InternalParameter::makeBool ("highBoost", "High Boost", false));
    biAmpParam = add (InternalParameter::makeChoice ("biAmp", "Power Amps", { "Full Range", "Bi-Amp" }, 0));
    crossoverParam = add (makeCrossover());
    lowMasterParam = add (makeKnob ("lowMaster", "Low Master", 4.0f));
    highMasterParam = add (makeKnob ("highMaster", "High Master", 4.0f));

    inputParam = add (makeLevel ("input", "Input Level", -24.0f, 24.0f));
    outputParam = add (makeLevel ("output", "Output", -36.0f, 36.0f));
    oversamplingParam = add (InternalParameter::makeChoice ("oversampling", "Oversampling", { "High", "Low" }, 1));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    setLatencySamples (AmpDsp::latencySamples);
    presets.attach (*this);
}

BassAmpNode::~BassAmpNode() = default;

InternalParameter* BassAmpNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    all.push_back (raw);
    return raw;
}

InternalParameter& BassAmpNode::getParameterFor (const juce::String& id) const
{
    for (auto* p : all)
        if (p->getParameterID() == id)
            return *p;
    jassertfalse;
    return *bypassParam;
}

ComboDsp::American300Controls BassAmpNode::getTubeControls() const noexcept
{
    ComboDsp::American300Controls c;
    c.gain = gainParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.middle = middleParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.master = masterParam->get() / 10.0;
    c.frequency = frequencyParam->getIndex();
    c.ultraLow = ultraLowParam->isOn();
    c.ultraHigh = ultraHighParam->isOn();
    c.input = jackParam->getIndex();
    c.clamp = clampParam->isOn();
    return c;
}

ComboDsp::SolidState400Controls BassAmpNode::getSolidStateControls() const noexcept
{
    ComboDsp::SolidState400Controls c;
    c.volume = volumeParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.highMid = highMidParam->get() / 10.0;
    c.lowMid = lowMidParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.boost = boostParam->get() / 10.0;
    c.lowMaster = lowMasterParam->get() / 10.0;
    c.highMaster = highMasterParam->get() / 10.0;
    c.crossover = crossoverParam->get() / 10.0;
    c.pad = padParam->isOn();
    c.lowCut = lowCutParam->isOn();
    c.contour = contourParam->isOn();
    c.highBoost = highBoostParam->isOn();
    c.boostOn = boostOnParam->isOn();
    c.biAmp = biAmpParam->getIndex() == 1;
    return c;
}

//==============================================================================
BassAmpNode::Switches BassAmpNode::getSwitches() const noexcept
{
    Switches s;
    s.model = modelParam->getIndex();
    s.fine = oversamplingParam->getIndex() == 0;
    if (s.model == tube300)
    {
        s.jack = jackParam->getIndex();
        s.frequency = frequencyParam->getIndex();
        s.ultraLow = ultraLowParam->isOn();
        s.ultraHigh = ultraHighParam->isOn();
        s.clamp = clampParam->isOn();
    }
    else
    {
        s.pad = padParam->isOn();
        s.lowCut = lowCutParam->isOn();
        s.contour = contourParam->isOn();
        s.highBoost = highBoostParam->isOn();
        s.biAmp = biAmpParam->getIndex() == 1;
    }
    return s;
}

void BassAmpNode::setAmpControls() noexcept
{
    const double inputDb = inputParam->get(), outputDb = outputParam->get();
    if (running.model == tube300)
    {
        auto c = getTubeControls();
        c.frequency = running.frequency;
        c.ultraLow = running.ultraLow;
        c.ultraHigh = running.ultraHigh;
        c.input = running.jack;
        c.clamp = running.clamp;
        tube.setControls (c, inputDb, outputDb);
    }
    else
    {
        auto c = getSolidStateControls();
        c.pad = running.pad;
        c.lowCut = running.lowCut;
        c.contour = running.contour;
        c.highBoost = running.highBoost;
        c.biAmp = running.biAmp;
        solidState.setControls (c, inputDb, outputDb);
    }
}

/** Under the fade. Another amp or oversampling starts from rest, and so does Solid-State 400 with a switch
    changed, whose capacitors would take the jump on past the fade; Tube 300's switches change as it plays. */
void BassAmpNode::switchTo (const Switches& wanted) noexcept
{
    const bool afresh = wanted.model != running.model || wanted.fine != running.fine || wanted.model == solidState400;
    running = wanted;
    setAmpControls();
    if (! afresh)
        return;
    if (running.model == tube300) tube.startSoftly (running.fine);
    else                          solidState.startSoftly (running.fine);
}

void BassAmpNode::runAmp (float* data, int numSamples) noexcept
{
    if (running.model == tube300) tube.process (data, numSamples);
    else                          solidState.process (data, numSamples);
}

void BassAmpNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    setLatencySamples (AmpDsp::latencySamples);
    running = getSwitches();
    tube.setControls (getTubeControls(), inputParam->get(), outputParam->get());
    tube.prepare (rate);
    tube.startSoftly (running.fine);
    solidState.setControls (getSolidStateControls(), inputParam->get(), outputParam->get());
    solidState.prepare (rate);
    solidState.startSoftly (running.fine);
    fade.prepare (rate);
    wet.setSize (1, juce::jmax (1, samplesPerBlock));
    dryStep = (float) (1.0 / (0.015 * rate));
    dryMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dry = {};
    dryPosition = 0;
    prepared = true;
}

void BassAmpNode::reset()
{
    if (! prepared)
        return;
    running = getSwitches();
    setAmpControls();
    if (running.model == tube300) tube.startSoftly (running.fine);
    else                          solidState.startSoftly (running.fine);
    dry = {};
}

void BassAmpNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numIn = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = juce::jmin (2, getTotalNumOutputChannels(), buffer.getNumChannels());
    if (numIn < 1 || numOut < 1)
        return;

    // The model and its switches change under the switch's fade, and the knobs glide
    const auto wanted = getSwitches();
    setAmpControls();
    const float target = bypassParam->isOn() ? 1.0f : 0.0f;

    for (int start = 0; start < buffer.getNumSamples(); start += wet.getNumSamples())
    {
        const int length = juce::jmin (wet.getNumSamples(), buffer.getNumSamples() - start);
        wet.copyFrom (0, 0, buffer, 0, start, length);
        if (numIn == 2)
        {
            wet.applyGain (0, 0, length, 0.5f);
            wet.addFrom (0, 0, buffer, 1, start, length, 0.5f);
        }

        // Fully bypassed, the amp is left as it is, which takes no CPU
        if (dryMix < 1.0f || target < 1.0f)
        {
            juce::AudioBuffer<float> part (wet.getArrayOfWritePointers(), 1, length);
            fade.process (part, 1, false,
                          [&] { return ! (running == wanted); },
                          [&] { switchTo (wanted); },
                          [this] (juce::AudioBuffer<float>& piece, int) { runAmp (piece.getWritePointer (0), piece.getNumSamples()); });
        }

        const auto* fromAmp = wet.getReadPointer (0);
        for (int n = 0; n < length; ++n)
        {
            dryMix = target > dryMix ? juce::jmin (target, dryMix + dryStep) : juce::jmax (target, dryMix - dryStep);
            float input[2] { buffer.getSample (0, start + n), 0.0f };
            input[1] = numIn == 2 ? buffer.getSample (1, start + n) : input[0];
            if (numOut == 1 && numIn == 2)
                input[0] = input[1] = 0.5f * (input[0] + input[1]);
            for (int ch = 0; ch < numOut; ++ch)
            {
                auto& late = dry[(size_t) ch][(size_t) dryPosition];
                const float played = dryMix > 0.0f ? late * dryMix + (dryMix < 1.0f ? fromAmp[n] * (1.0f - dryMix) : 0.0f) : fromAmp[n];
                late = input[ch];
                buffer.setSample (ch, start + n, played);
            }
            dryPosition = (dryPosition + 1) % AmpDsp::latencySamples;
        }
    }
}

bool BassAmpNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto isMonoOrStereo = [] (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };
    return isMonoOrStereo (layouts.getMainInputChannelSet()) && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void BassAmpNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Bass Amp";
    description.uniqueId = 0x42534150; // "BSAP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void BassAmpNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("BASSAMP_SETTINGS");
    for (auto* p : all)
        xml.setAttribute (p->getParameterID(), p->isDiscrete() ? juce::String (p->getIndex()) : juce::String (p->get(), 3));
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void BassAmpNode::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml != nullptr && xml->hasTagName ("BASSAMP_SETTINGS"))
        for (auto* p : all)
            p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));

    // Last, after the controls: the preset loaded last
    presets.restoreFromState (xml != nullptr ? xml->getStringAttribute ("preset") : juce::String(),
                              xml != nullptr && xml->getBoolAttribute ("presetModified", false));
}
