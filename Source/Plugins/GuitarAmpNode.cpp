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
#include "GuitarAmpNode.h"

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

    /** The attenuator's switch, by notches of 3 dB. */
    std::unique_ptr<InternalParameter> makeAttenuator()
    {
        InternalParameter::Options options;
        options.isDiscrete = true;
        options.valueToText = [] (float v) { const int notch = juce::roundToInt (v); return notch == 0 ? juce::String ("Off") : juce::String (-3 * notch) + " dB"; };
        options.textToValue = [] (const juce::String& t) { return (float) juce::roundToInt (std::abs (t.getFloatValue()) / 3.0f); };
        return std::make_unique<InternalParameter> ("attenuator", "Attenuator", juce::NormalisableRange<float> (0.0f, (float) AmpDsp::attenuatorNotches, 1.0f), 0.0f, options);
    }

    /** British 80's switch of capacitors, by how many it adds. */
    std::unique_ptr<InternalParameter> makeLowCut()
    {
        InternalParameter::Options options;
        options.isDiscrete = true;
        options.valueToText = [] (float v) { const int place = juce::roundToInt (v); return place == 0 ? juce::String ("Off") : juce::String (place); };
        options.textToValue = [] (const juce::String& t) { return (float) t.getIntValue(); };
        return std::make_unique<InternalParameter> ("lowCut", "Low Cut", juce::NormalisableRange<float> (0.0f, (float) (ComboDsp::British80Controls::numLowCuts - 1), 1.0f), 0.0f, options);
    }
}

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> GuitarAmpNode::makeFactoryPresets()
{
    return {
        { "Clean",             { { "jacks", "Normal" }, { "volume2", 3.4 }, { "bass", 3.9 }, { "middle", 5.0 }, { "treble", 7.0 }, { "presence", 5.0 }, { "output", 3.0 } } },
        { "Edge of Breakup",   { { "jacks", "Bridged" }, { "volume1", 3.0 }, { "volume2", 4.3 }, { "bass", 3.9 }, { "middle", 6.0 }, { "treble", 5.0 }, { "presence", 3.0 }, { "output", 2.0 } } },
        { "Classic Crunch",    { { "jacks", "Bright" }, { "volume1", 5.3 }, { "bass", 4.6 }, { "middle", 7.0 }, { "treble", 5.0 }, { "presence", 4.0 } } },
        { "Linked and Loud",   { { "jacks", "Bridged" }, { "volume1", 6.8 }, { "volume2", 5.3 }, { "bass", 3.0 }, { "middle", 8.0 }, { "treble", 6.0 }, { "presence", 4.0 } } },
        { "Everything on Ten", { { "jacks", "Bright" }, { "volume1", 10.0 }, { "bass", 10.0 }, { "middle", 10.0 }, { "treble", 10.0 }, { "presence", 10.0 } } },
        { "Dark Lead",         { { "jacks", "Normal" }, { "volume2", 8.1 }, { "bass", 3.0 }, { "middle", 10.0 }, { "treble", 6.0 }, { "presence", 2.0 } } },

        { "Chiming Clean",     { { "model", "British 30" }, { "channel30", "Bright" }, { "volume1", 2.2 }, { "treble", 5.0 }, { "bass", 4.0 }, { "cut", 3.0 }, { "output", 1.0 } } },
        { "Top Boost Edge",    { { "model", "British 30" }, { "channel30", "Bright" }, { "volume1", 3.4 }, { "treble", 5.0 }, { "bass", 4.0 }, { "cut", 4.0 } } },
        { "Top Boost Bright",  { { "model", "British 30" }, { "channel30", "Bright" }, { "volume1", 5.0 }, { "treble", 6.5 }, { "bass", 5.0 }, { "cut", 0.0 }, { "output", 0.0 } } },
        { "Top Boost Drive",   { { "model", "British 30" }, { "channel30", "Bright" }, { "volume1", 8.0 }, { "treble", 5.5 }, { "bass", 4.0 }, { "cut", 5.0 } } },
        { "Both Channels",     { { "model", "British 30" }, { "channel30", "Bridged" }, { "volume1", 3.9 }, { "volume2", 4.5 }, { "treble", 4.5 }, { "cut", 4.5 } } },
        { "Warm Normal",       { { "model", "British 30" }, { "channel30", "Normal" }, { "volume2", 4.5 }, { "cut", 6.0 } } },
        { "Combo Vibrato",     { { "model", "British 30" }, { "channel30", "Vib/Trem" }, { "vibTrem", "Vibrato" }, { "vibTremVolume", 3.9 }, { "vibTremSpeed", "Medium" }, { "output", 3.0 } } },
        { "Combo Tremolo",     { { "model", "British 30" }, { "channel30", "Vib/Trem" }, { "vibTrem", "Tremolo" }, { "vibTremVolume", 3.9 }, { "vibTremSpeed", "Slow" }, { "output", 6.0 } } },

        { "Bright Clean",      { { "model", "American 85" }, { "volume", 1.6 }, { "bright", true }, { "treble", 5.2 }, { "middle", 5.1 }, { "bass", 4.1 }, { "reverb", 2.5 } } },
        { "Warm Clean",        { { "model", "American 85" }, { "volume", 1.6 }, { "treble", 2.5 }, { "middle", 8.0 }, { "bass", 5.1 }, { "reverb", 2.0 } } },
        { "Surf Reverb",       { { "model", "American 85" }, { "volume", 1.9 }, { "bright", true }, { "treble", 5.9 }, { "middle", 5.5 }, { "bass", 4.1 }, { "reverb", 7.0 } } },
        { "Slow Tremolo",      { { "model", "American 85" }, { "volume", 1.9 }, { "treble", 5.2 }, { "middle", 5.5 }, { "bass", 5.1 }, { "reverb", 4.0 }, { "tremolo", true }, { "speed", 2.5 }, { "intensity", 7.0 } } },
        { "Pushed Clean",      { { "model", "American 85" }, { "volume", 6.7 }, { "treble", 4.1 }, { "middle", 7.2 }, { "bass", 3.4 }, { "reverb", 1.5 }, { "output", -1.0 } } },
        { "Dry Clean",         { { "model", "American 85" }, { "channel85", "Normal" }, { "volume", 1.9 }, { "treble", 4.1 }, { "middle", 5.5 }, { "bass", 5.1 } } },

        { "High Gain Clean",   { { "model", "American 100" }, { "mode100", "Clean" }, { "gain", 4.0 }, { "treble", 5.0 }, { "middle", 5.0 }, { "bass", 4.0 }, { "presence", 4.0 }, { "master", 2.3 }, { "reverb", 2.0 }, { "output", 1.0 } } },
        { "Blues Lead",        { { "model", "American 100" }, { "mode100", "Blues" }, { "gain", 8.0 }, { "treble", 5.5 }, { "middle", 6.0 }, { "bass", 4.0 }, { "presence", 3.0 }, { "master", 2.5 }, { "reverb", 2.0 }, { "rectifier", "Tube" } } },
        { "Vintage Crunch",    { { "model", "American 100" }, { "mode100", "Vintage" }, { "gain", 5.0 }, { "treble", 5.5 }, { "middle", 6.0 }, { "bass", 4.0 }, { "presence", 7.0 }, { "master", 3.3 }, { "reverb", 0.0 }, { "output", 3.0 } } },
        { "Vintage Lead",      { { "model", "American 100" }, { "mode100", "Vintage" }, { "gain", 7.5 }, { "treble", 5.0 }, { "middle", 7.0 }, { "bass", 3.0 }, { "presence", 6.0 }, { "master", 3.3 }, { "output", 5.0 }, { "reverb", 2.5 }, { "rectifier", "Tube" } } },
        { "Modern Rhythm",     { { "model", "American 100" }, { "mode100", "Modern" }, { "gain", 5.5 }, { "treble", 5.5 }, { "middle", 3.5 }, { "bass", 3.0 }, { "presence", 1.0 }, { "master", 1.5 }, { "reverb", 0.0 }, { "output", 2.0 } } },

        { "Seventies Clean",   { { "model", "British 80" }, { "circuit80", "1972" }, { "volume", 2.0 }, { "bass", 5.0 }, { "treble", 5.0 }, { "lowCut", 1.0 }, { "boost", 3.0 } } },
        { "Thick Crunch",      { { "model", "British 80" }, { "circuit80", "Mid-70s" }, { "volume", 5.5 }, { "bass", 4.0 }, { "treble", 5.5 }, { "lowCut", 1.0 }, { "boost", 4.0 } } },
        { "Punchy Crunch",     { { "model", "British 80" }, { "circuit80", "1972" }, { "volume", 5.5 }, { "bass", 4.0 }, { "treble", 5.0 }, { "lowCut", 2.0 }, { "boost", 4.0 } } },
        { "Quiet Crunch",      { { "model", "British 80" }, { "circuit80", "Mid-70s" }, { "volume", 7.0 }, { "bass", 4.5 }, { "treble", 5.5 }, { "lowCut", 1.0 }, { "boost", 4.0 }, { "master80", 3.0 }, { "output", 11.0 } } },
        { "Heavy Riffs",       { { "model", "British 80" }, { "circuit80", "Mid-70s" }, { "volume", 10.0 }, { "bass", 5.0 }, { "treble", 5.0 }, { "lowCut", 1.0 }, { "boost", 5.0 } } },
    };
}

GuitarAmpNode::GuitarAmpNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // The volumes start low, for a mostly clean sound with Input at 0 dB
    volume1Param = add (makeKnob ("volume1", "Bright Volume", 1.2f));
    volume2Param = add (makeKnob ("volume2", "Normal Volume", 2.0f));
    bassParam = add (makeKnob ("bass", "Bass"));
    middleParam = add (makeKnob ("middle", "Middle"));
    trebleParam = add (makeKnob ("treble", "Treble"));
    presenceParam = add (makeKnob ("presence", "Presence"));
    jacksParam = add (InternalParameter::makeChoice ("jacks", "Channel", { "Bright", "Normal", "Bridged" }, 0));
    sensitivityParam = add (InternalParameter::makeChoice ("sensitivity", "Sensitivity", { "High", "Low" }, 0));
    inputParam = add (makeLevel ("input", "Input Level", -24.0f, 24.0f));
    attenuatorParam = add (makeAttenuator());
    outputParam = add (makeLevel ("output", "Output", -36.0f, 36.0f));
    oversamplingParam = add (InternalParameter::makeChoice ("oversampling", "Oversampling", { "High", "Low" }, 1));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "British 100", "British 30", "American 85", "American 100", "British 80" }, 0));
    channel30Param = add (InternalParameter::makeChoice ("channel30", "British 30 Channel", { "Bright", "Normal", "Bridged", "Vib/Trem" }, 0));
    cutParam = add (makeKnob ("cut", "Cut", 3.0f));
    vibTremVolumeParam = add (makeKnob ("vibTremVolume", "Vib/Trem Volume", 3.0f));
    vibTremParam = add (InternalParameter::makeChoice ("vibTrem", "Vib/Trem", { "Vibrato", "Tremolo" }, 0));
    vibTremSpeedParam = add (InternalParameter::makeChoice ("vibTremSpeed", "Vib/Trem Speed", { "Slow", "Medium", "Fast" }, 1));
    channel85Param = add (InternalParameter::makeChoice ("channel85", "American 85 Channel", { "Vibrato", "Normal" }, 0));
    volumeParam = add (makeKnob ("volume", "Volume", 1.5f));
    brightParam = add (InternalParameter::makeBool ("bright", "Bright Switch", false));
    reverbParam = add (makeKnob ("reverb", "Reverb", 3.0f));
    tremoloParam = add (InternalParameter::makeBool ("tremolo", "Tremolo", false));
    speedParam = add (makeKnob ("speed", "Speed"));
    intensityParam = add (makeKnob ("intensity", "Intensity"));
    vibTremDepthParam = add (makeKnob ("vibTremDepth", "Vib/Trem Depth", 2.1f));   // 100k of the amp's preset
    bypassCapParam = add (InternalParameter::makeBool ("bypassCap", "Bypass Cap", true));
    plugIntoParam = add (InternalParameter::makeChoice ("plugInto", "Plug Into", { "Bright", "Normal" }, 0));
    mode100Param = add (InternalParameter::makeChoice ("mode100", "American 100 Mode", { "Clean", "Vintage", "Blues", "Modern" }, 0));
    gainParam = add (makeKnob ("gain", "Gain", 4.0f));
    masterParam = add (makeKnob ("master", "Master", 3.0f));
    rectifierParam = add (InternalParameter::makeChoice ("rectifier", "Rectifier", { "Silicon", "Tube" }, 0));
    circuitParam = add (InternalParameter::makeChoice ("circuit", "Circuit", { "1967", "Reissue" }, 1));
    circuit80Param = add (InternalParameter::makeChoice ("circuit80", "British 80 Circuit", { "1972", "Mid-70s" }, 1));
    lowCutParam = add (makeLowCut());
    boostParam = add (makeKnob ("boost", "Boost", 3.0f));
    master80Param = add (makeKnob ("master80", "British 80 Master", 10.0f));   // as if the amp had none

    setLatencySamples (AmpDsp::latencySamples);
    presets.attach (*this);
}

GuitarAmpNode::~GuitarAmpNode() = default;

InternalParameter* GuitarAmpNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    all.push_back (raw);
    return raw;
}

InternalParameter& GuitarAmpNode::getParameterFor (const juce::String& id) const
{
    for (auto* p : all)
        if (p->getParameterID() == id)
            return *p;
    jassertfalse;
    return *bypassParam;
}

int GuitarAmpNode::getJacks() const noexcept
{
    const int channel = jacksParam->getIndex();
    return channel == bridged ? (int) (plugIntoParam->getIndex() == 0 ? AmpDsp::Jacks::brightToNormal : AmpDsp::Jacks::normalToBright) : channel;
}

int GuitarAmpNode::getChannel30() const noexcept
{
    using C = ComboDsp::British30Controls;
    const int channel = channel30Param->getIndex();
    if (channel == bridged)
        return plugIntoParam->getIndex() == 0 ? (int) C::brilliantToNormal : (int) C::normalToBrilliant;
    return channel == vibTrem ? (int) C::vibTrem : channel;
}

AmpDsp::Controls GuitarAmpNode::getControls() const noexcept
{
    AmpDsp::Controls c;
    c.circuit = circuitParam->getIndex() == 0 ? AmpDsp::Circuit::sixties : AmpDsp::Circuit::reissue;
    c.jacks = (AmpDsp::Jacks) getJacks();
    c.lowSensitivity = sensitivityParam->getIndex() == 1;
    c.volume1 = volume1Param->get() / 10.0;
    c.volume2 = volume2Param->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.middle = middleParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.presence = presenceParam->get() / 10.0;
    c.inputDb = inputParam->get();
    c.outputDb = outputParam->get();
    c.attenuator = attenuatorParam->getIndex();
    return c;
}

ComboDsp::British30Controls GuitarAmpNode::getBritish30Controls() const noexcept
{
    ComboDsp::British30Controls c;
    c.channel = getChannel30();
    c.brilliantVolume = volume1Param->get() / 10.0;
    c.normalVolume = volume2Param->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.cut = cutParam->get() / 10.0;
    c.vibTremVolume = vibTremVolumeParam->get() / 10.0;
    c.tremolo = vibTremParam->getIndex() == 1;
    c.speed = vibTremSpeedParam->getIndex();
    c.depth = vibTremDepthParam->get() / 10.0;
    c.bypassCap = bypassCapParam->isOn();
    return c;
}

ComboDsp::American85Controls GuitarAmpNode::getAmerican85Controls() const noexcept
{
    ComboDsp::American85Controls c;
    c.channel = channel85Param->getIndex();
    c.volume = volumeParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.middle = middleParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.reverb = reverbParam->get() / 10.0;
    c.speed = speedParam->get() / 10.0;
    c.intensity = intensityParam->get() / 10.0;
    c.bright = brightParam->isOn();
    c.vibratoOn = tremoloParam->isOn();
    return c;
}

ComboDsp::American100Controls GuitarAmpNode::getAmerican100Controls() const noexcept
{
    ComboDsp::American100Controls c;
    c.mode = mode100Param->getIndex();
    c.gain = gainParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.middle = middleParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.presence = presenceParam->get() / 10.0;
    c.master = masterParam->get() / 10.0;
    c.reverb = reverbParam->get() / 10.0;
    c.speed = speedParam->get() / 10.0;
    c.depth = intensityParam->get() / 10.0;
    c.tremolo = tremoloParam->isOn();
    c.tubeRectifier = rectifierParam->getIndex() == 1;
    return c;
}

ComboDsp::British80Controls GuitarAmpNode::getBritish80Controls() const noexcept
{
    using C = ComboDsp::British80Controls;
    C c;
    c.circuit = circuit80Param->getIndex() == 0 ? C::early : C::later;
    c.lowCut = lowCutParam->getIndex();
    c.volume = volumeParam->get() / 10.0;
    c.bass = bassParam->get() / 10.0;
    c.treble = trebleParam->get() / 10.0;
    c.boost = boostParam->get() / 10.0;
    c.master = master80Param->get() / 10.0;
    return c;
}

//==============================================================================
GuitarAmpNode::Switches GuitarAmpNode::getSwitches() const noexcept
{
    Switches s;
    s.model = modelParam->getIndex();
    s.fine = oversamplingParam->getIndex() == 0;
    if (s.model == british30)
    {
        s.channel = getChannel30();
        s.effect = vibTremParam->getIndex();
        s.bypassCap = bypassCapParam->isOn();
    }
    else if (s.model == american85)
    {
        s.channel = channel85Param->getIndex();
    }
    else if (s.model == american100)
    {
        s.channel = mode100Param->getIndex();
        s.tubeRectifier = rectifierParam->getIndex() == 1;
    }
    else if (s.model == british80)
    {
        s.channel = circuit80Param->getIndex();
        s.lowCut = lowCutParam->getIndex();
    }
    else
    {
        s.sixties = circuitParam->getIndex() == 0;
        s.channel = getJacks();
        s.sensitivity = sensitivityParam->getIndex();
        s.attenuator = attenuatorParam->getIndex();
    }
    return s;
}

void GuitarAmpNode::setAmpControls() noexcept
{
    const double inputDb = inputParam->get(), outputDb = outputParam->get();
    if (running.model == british30)
    {
        auto c = getBritish30Controls();
        c.channel = running.channel;
        c.tremolo = running.effect == 1;
        c.bypassCap = running.bypassCap;
        british.setControls (c, inputDb, outputDb);
    }
    else if (running.model == american85)
    {
        auto c = getAmerican85Controls();
        c.channel = running.channel;
        american.setControls (c, inputDb, outputDb);
    }
    else if (running.model == american100)
    {
        auto c = getAmerican100Controls();
        c.mode = running.channel;
        c.tubeRectifier = running.tubeRectifier;
        highGain.setControls (c, inputDb, outputDb);
    }
    else if (running.model == british80)
    {
        auto c = getBritish80Controls();
        c.circuit = running.channel;
        c.lowCut = running.lowCut;
        seventies.setControls (c, inputDb, outputDb);
    }
    else
    {
        auto c = getControls();
        c.circuit = running.sixties ? AmpDsp::Circuit::sixties : AmpDsp::Circuit::reissue;
        c.jacks = (AmpDsp::Jacks) running.channel;
        c.lowSensitivity = running.sensitivity == 1;
        c.attenuator = running.attenuator;
        amp.setControls (c);
    }
}

/** Under the fade. Another amp, circuit, oversampling or channel of a combo starts from rest; the head's jacks
    and attenuator, Vibrato or Tremolo, and British 80's low cut, change as it plays. */
void GuitarAmpNode::switchTo (const Switches& wanted) noexcept
{
    const bool afresh = wanted.model != running.model || wanted.fine != running.fine;
    const bool otherChannel = wanted.channel != running.channel, otherRectifier = wanted.tubeRectifier != running.tubeRectifier, otherCircuit = wanted.sixties != running.sixties;
    running = wanted;
    setAmpControls();
    if (running.model == british30)
    {
        if (afresh || otherChannel)
            british.startSoftly (running.fine);
    }
    else if (running.model == american85)
    {
        if (afresh || otherChannel)
            american.startSoftly (running.fine);
    }
    else if (running.model == american100)
    {
        if (afresh || otherChannel || otherRectifier)
            highGain.startSoftly (running.fine);
    }
    else if (running.model == british80)
    {
        if (afresh || otherChannel)
            seventies.startSoftly (running.fine);
    }
    else
    {
        amp.snapSwitches();
        if (afresh || otherCircuit)
            amp.setFine (running.fine);
    }
}

void GuitarAmpNode::runAmp (float* data, int numSamples) noexcept
{
    if (running.model == british30)       british.process (data, numSamples);
    else if (running.model == american85) american.process (data, numSamples);
    else if (running.model == american100) highGain.process (data, numSamples);
    else if (running.model == british80)  seventies.process (data, numSamples);
    else                                  amp.process (data, numSamples);
}

void GuitarAmpNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    setLatencySamples (AmpDsp::latencySamples);
    running = getSwitches();
    amp.setControls (getControls());
    amp.prepare (rate);
    amp.setFine (running.fine);
    british.setControls (getBritish30Controls(), inputParam->get(), outputParam->get());
    british.prepare (rate);
    british.startSoftly (running.fine);
    american.setControls (getAmerican85Controls(), inputParam->get(), outputParam->get());
    american.prepare (rate);
    american.startSoftly (running.fine);
    highGain.setControls (getAmerican100Controls(), inputParam->get(), outputParam->get());
    highGain.prepare (rate);
    highGain.startSoftly (running.fine);
    seventies.setControls (getBritish80Controls(), inputParam->get(), outputParam->get());
    seventies.prepare (rate);
    seventies.startSoftly (running.fine);
    fade.prepare (rate);
    wet.setSize (1, juce::jmax (1, samplesPerBlock));
    dryStep = (float) (1.0 / (0.015 * rate));
    dryMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dry = {};
    dryPosition = 0;
    prepared = true;
}

void GuitarAmpNode::reset()
{
    if (! prepared)
        return;
    running = getSwitches();
    setAmpControls();
    if (running.model == british30)       british.startSoftly (running.fine);
    else if (running.model == american85) american.startSoftly (running.fine);
    else if (running.model == american100) highGain.startSoftly (running.fine);
    else if (running.model == british80)  seventies.startSoftly (running.fine);
    else                                  amp.setFine (running.fine);
    dry = {};
}

void GuitarAmpNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numIn = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = juce::jmin (2, getTotalNumOutputChannels(), buffer.getNumChannels());
    if (numIn < 1 || numOut < 1)
        return;

    // The model, its channel and its switches change under the switch's fade, and the knobs glide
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

bool GuitarAmpNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto isMonoOrStereo = [] (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };
    return isMonoOrStereo (layouts.getMainInputChannelSet()) && isMonoOrStereo (layouts.getMainOutputChannelSet());
}

void GuitarAmpNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Guitar Amp";
    description.uniqueId = 0x47544150; // "GTAP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void GuitarAmpNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("GUITARAMP_SETTINGS");
    for (auto* p : all)
        xml.setAttribute (p->getParameterID(), p->isDiscrete() ? juce::String (p->getIndex()) : juce::String (p->get(), 3));
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void GuitarAmpNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("GUITARAMP_SETTINGS"))
        return;

    for (auto* p : all)
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));

    // Saved before Plug Into, the two ways to bridge were channels of their own, 2 and 3, before Vib/Trem
    if (! xml->hasAttribute ("plugInto"))
        for (auto* p : { jacksParam, channel30Param })
        {
            const int saved = xml->getIntAttribute (p->getParameterID());
            if (saved >= 3)
                p->set ((float) (saved == 3 ? bridged : vibTrem));
            if (saved == 3 && (p == jacksParam) == (getModel() == british100))
                plugIntoParam->set (1.0f);
        }
}
