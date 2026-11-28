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

#include "MetronomeNode.h"
#include "ClickSound.h"

// The node's processing and state. Its window is in MetronomeEditor.cpp, so tests can build this
// without JUCE's UI

//==============================================================================
MetronomeNode::MetronomeNode()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options levelOptions;
    levelOptions.valueToText = [] (float v) { return juce::String (v, 1) + " dB"; };
    levelOptions.textToValue = [] (const juce::String& t) { return t.getFloatValue(); };
    auto level = std::make_unique<InternalParameter> ("level", "Volume", juce::NormalisableRange<float> (-40.0f, 6.0f, 0.5f), 0.0f, levelOptions);
    levelParam = level.get();
    addHostedParameter (std::move (level));

    auto accent = InternalParameter::makeBool ("accent", "Accent", true);
    accentParam = accent.get();
    addHostedParameter (std::move (accent));

    auto clicks = InternalParameter::makeChoice ("clicks", "Clicks", { "While the transport plays", "First bar only (count-in)" }, 0);
    clicksParam = clicks.get();
    addHostedParameter (std::move (clicks));
}

void MetronomeNode::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    lastBeat = -1;
    clickPosition = -1.0;
}

void MetronomeNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    juce::AudioPlayHead::TimeSignature sig;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
            ppq = pos->getPpqPosition().orFallback (0.0);

            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

            if (const auto t = pos->getTimeSignature(); t.hasValue() && t->numerator > 0 && t->denominator > 0)
                sig = *t;
        }
    }

    beatsPerBar.store (sig.numerator, std::memory_order_relaxed);

    // Stopped, the next start clicks its first beat. A click already sounding finishes
    if (! playing)
    {
        lastBeat = -1;
        beat.store (0, std::memory_order_relaxed);
        pastCountIn.store (false, std::memory_order_relaxed);
    }

    // From the last block's level to this one's across it, so a change mid-click doesn't step
    const auto gain = juce::Decibels::decibelsToGain (levelParam->get());
    const auto fromGain = lastGain < 0.0f ? gain : lastGain;
    const auto gainStep = (gain - fromGain) / (float) juce::jmax (1, buffer.getNumSamples());
    lastGain = gain;
    const bool accent = accentParam->isOn();
    const bool firstBarOnly = clicksParam->getIndex() == (int) Clicks::firstBar;
    const auto beatLength = 4.0 / sig.denominator;               // In quarter notes, as ppq is
    const auto quartersPerSample = bpm / 60.0 / sampleRate;
    const auto clickLength = Curve::Click::lengthSeconds * sampleRate;

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        if (playing)
        {
            // A little allowance, so a beat that falls on a sample isn't taken for the one before
            const auto thisBeat = (juce::int64) std::floor ((ppq + i * quartersPerSample) / beatLength + 1.0e-9);

            if (thisBeat != lastBeat)
            {
                lastBeat = thisBeat;
                // Before the start, as a pre-roll can be, counted back from the bar that starts there
                const auto inBar = (int) (((thisBeat % sig.numerator) + sig.numerator) % sig.numerator);
                const bool sounds = ! firstBarOnly || thisBeat < sig.numerator;

                if (sounds)
                {
                    clickPosition = 0.0;
                    clickIsFirstBeat = accent && inBar == 0;
                }

                beat.store (sounds ? inBar + 1 : 0, std::memory_order_relaxed);
                pastCountIn.store (! sounds, std::memory_order_relaxed);
            }
        }

        if (clickPosition < 0.0)
            continue;

        const auto sample = Curve::Click::sample (clickPosition, sampleRate, clickIsFirstBeat) * (fromGain + gainStep * (float) i);

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.getWritePointer (ch)[i] = sample;

        clickPosition += 1.0;

        if (clickPosition >= clickLength)
            clickPosition = -1.0;
    }
}

//==============================================================================
void MetronomeNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("METRONOME");
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("accent", accentParam->isOn());
    xml.setAttribute ("clicks", clicksParam->getIndex());
    copyXmlToBinary (xml, destData);
}

void MetronomeNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        levelParam->setValueNotifyingHost (levelParam->getRange().convertTo0to1 ((float) xml->getDoubleAttribute ("level", 0.0)));
        accentParam->setValueNotifyingHost (xml->getBoolAttribute ("accent", true) ? 1.0f : 0.0f);
        clicksParam->setValueNotifyingHost (clicksParam->getRange().convertTo0to1 ((float) juce::jlimit (0, 1, xml->getIntAttribute ("clicks"))));
    }
}

bool MetronomeNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void MetronomeNode::describe (juce::PluginDescription& description)
{
    description.name = "Metronome";
    description.descriptiveName = "Clicks on each beat while the transport plays";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Metronome";
    description.uniqueId = (int) uniqueId;
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 2;
}
