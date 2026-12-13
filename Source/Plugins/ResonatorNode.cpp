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

#include "ResonatorNode.h"

//==============================================================================
juce::String ResonatorNode::noteName (int note)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((note % 12) + 12) % 12]) + juce::String (note / 12 - 1);
}

int ResonatorNode::noteFromText (const juce::String& text, int fallback)
{
    const auto t = text.trim();
    if (t.isEmpty())
        return fallback;
    if (juce::CharacterFunctions::isDigit (t[0]) || t[0] == '-')
        return t.getIntValue();

    static const int letters[] { 9, 11, 0, 2, 4, 5, 7 };     // A to G
    const auto letter = juce::CharacterFunctions::toUpperCase (t[0]);
    if (letter < 'A' || letter > 'G')
        return fallback;
    int note = letters[letter - 'A'];
    int at = 1;
    if (t[at] == '#')       { ++note; ++at; }
    else if (t[at] == 'b')  { --note; ++at; }
    const auto octave = t.substring (at).trim();
    if (octave.isEmpty() || ! (juce::CharacterFunctions::isDigit (octave[0]) || octave[0] == '-'))
        return fallback;
    return note + 12 * (octave.getIntValue() + 1);
}

//==============================================================================
ResonatorNode::ResonatorNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    const ResonatorDsp::Controls defaults;
    for (int i = 0; i < ResonatorDsp::voices; ++i)
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v) { return noteName (juce::roundToInt (v)); };
        options.textToValue = [] (const juce::String& text)
        {
            return (float) juce::jlimit (ResonatorDsp::lowestKnobNote, ResonatorDsp::highestKnobNote, noteFromText (text, 60));
        };
        noteParams[(size_t) i] = add (std::make_unique<InternalParameter> (
            "note" + juce::String (i + 1), "Note " + juce::String (i + 1),
            juce::NormalisableRange<float> ((float) ResonatorDsp::lowestKnobNote, (float) ResonatorDsp::highestKnobNote, 1.0f),
            (float) defaults.notes[(size_t) i], options));
    }

    {
        InternalParameter::Options options;
        options.label = "st";
        options.valueToText = [] (float v)
        {
            const int st = juce::roundToInt (v);
            return (st > 0 ? "+" : "") + juce::String (st) + " st";
        };
        transposeParam = add (std::make_unique<InternalParameter> ("transpose", "Transpose", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, options));
    }

    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; };
        juce::NormalisableRange<float> range ((float) ResonatorDsp::minDecaySeconds, (float) ResonatorDsp::maxDecaySeconds, 0.01f);
        range.setSkewForCentre (3.0f);
        decayParam = add (std::make_unique<InternalParameter> ("decay", "Decay", range, (float) defaults.decaySeconds, options));
    }

    toneParam = addPercent ("tone", "Tone", 50.0f);
    spreadParam = addPercent ("spread", "Spread", 60.0f);
    mixParam = addPercent ("mix", "Mix", 50.0f);
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));
}

ResonatorNode::~ResonatorNode() = default;

InternalParameter* ResonatorNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* ResonatorNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options));
}

void ResonatorNode::setChord (int root, size_t chord)
{
    const auto notes = ResonatorDsp::chordNotes (root, chord);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        noteParams[i]->beginChangeGesture();
        noteParams[i]->set ((float) notes[i]);
        noteParams[i]->endChangeGesture();
    }
}

void ResonatorNode::updateControls()
{
    ResonatorDsp::Controls c;
    for (size_t i = 0; i < noteParams.size(); ++i)
        c.notes[i] = noteParams[i]->get();
    c.transpose = transposeParam->get();
    c.decaySeconds = decayParam->get();
    c.tone = toneParam->get() / 100.0;
    c.spread = spreadParam->get() / 100.0;
    c.mix = mixParam->get() / 100.0;
    resonator.setControls (c);
}

double ResonatorNode::getTailLengthSeconds() const
{
    // Long enough to fall 100 dB
    return decayParam->get() * 100.0 / 60.0;
}

void ResonatorNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    resonator.prepare (currentSampleRate);   // allocates its delay lines, off the audio thread
}

void ResonatorNode::releaseResources()
{
}

void ResonatorNode::reset()
{
    updateControls();
    resonator.reset();
}

void ResonatorNode::processResonator (juce::AudioBuffer<float>& buffer, int start, int length)
{
    resonator.process (buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), getTotalNumInputChannels() == 1, length);
}

void ResonatorNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // Not yet prepared: the input passes through, before anything reads the DSP's empty buffers
    if (dryBuffer.getNumSamples() <= 0)
        return;

    updateControls();
    const bool monoInput = getTotalNumInputChannels() == 1;

    // Bypassed and faded out: the input passes through (to both sides, from a mono input), and
    // nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        if (monoInput)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
        return;
    }

    // Switched back on: with nothing ringing, rather than what was left when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        resonator.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        processResonator (buffer, 0, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)    // not yet prepared: the input passes through
        return;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
        dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        processResonator (buffer, start, length);

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* out = buffer.getWritePointer (ch, start);
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

bool ResonatorNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void ResonatorNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Resonator";
    description.uniqueId = 0x52534e54; // "RSNT"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ResonatorNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("RESONATOR_SETTINGS");
    for (auto* p : noteParams)
        xml.setAttribute (p->getParameterID(), noteName (juce::roundToInt (p->get())));
    for (auto* p : { transposeParam, decayParam, toneParam, spreadParam, mixParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void ResonatorNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("RESONATOR_SETTINGS"))
        {
            const ResonatorDsp::Controls defaults;
            for (size_t i = 0; i < noteParams.size(); ++i)
            {
                const int fallback = (int) defaults.notes[i];
                noteParams[i]->set ((float) juce::jlimit (ResonatorDsp::lowestKnobNote, ResonatorDsp::highestKnobNote,
                                                          noteFromText (xml->getStringAttribute (noteParams[i]->getParameterID(), noteName (fallback)), fallback)));
            }
            for (auto* p : { transposeParam, decayParam, toneParam, spreadParam, mixParam })
                p->set ((float) xml->getDoubleAttribute (p->getParameterID(),
                                                         (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
