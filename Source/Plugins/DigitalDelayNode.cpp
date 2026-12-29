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

#include "DigitalDelayNode.h"
#include "TremoloDsp.h"

const juce::StringArray DigitalDelayNode::modelNames { "12-bit", "16-bit", "Clean" };
const juce::StringArray DigitalDelayNode::modeNames { "Mono", "Stereo", "Ping-Pong", "Multi-Tap" };

juce::String DigitalDelayNode::timeText (double seconds)
{
    if (seconds < 1.0)
        return (seconds < 0.09995 ? juce::String (seconds * 1000.0, 1) : juce::String (juce::roundToInt (seconds * 1000.0))) + " ms";
    return juce::String (seconds, 2) + " s";
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> DigitalDelayNode::makeFactoryPresets()
{
    return {
        { "Slapback",          { { "model", "16-bit" }, { "time", 110.0 }, { "feedback", 10.0 }, { "mix", 30.0 }, { "highCut", 8000.0 } } },
        { "Quarter Note Echo", { { "model", "16-bit" }, { "sync", true }, { "division", "1/4" }, { "feedback", 35.0 }, { "mix", 30.0 } } },
        { "Dotted Eighth",     { { "model", "16-bit" }, { "sync", true }, { "division", "1/8." }, { "feedback", 40.0 }, { "mix", 30.0 } } },
        { "Ping-Pong",         { { "model", "Clean" }, { "mode", "Ping-Pong" }, { "sync", true }, { "division", "1/8" }, { "feedback", 45.0 },
                                 { "mix", 30.0 }, { "lowCut", 150.0 }, { "highCut", 7000.0 } } },
        { "Wide Stereo",       { { "model", "16-bit" }, { "mode", "Stereo" }, { "time", 380.0 }, { "right", 75.0 }, { "feedback", 35.0 }, { "mix", 30.0 } } },
        { "Vintage 12-bit",    { { "model", "12-bit" }, { "time", 450.0 }, { "feedback", 45.0 }, { "mix", 35.0 }, { "rate", 0.6 }, { "depth", 0.8 } } },
        { "Chorused Repeats",  { { "model", "16-bit" }, { "time", 420.0 }, { "feedback", 40.0 }, { "mix", 30.0 }, { "rate", 1.2 }, { "depth", 1.5 } } },
        { "Filter Sweep Echo", { { "model", "16-bit" }, { "time", 375.0 }, { "feedback", 50.0 }, { "mix", 35.0 }, { "filterSweep", true },
                                 { "rate", 0.3 }, { "depth", 3.5 } } },
        { "Backwards",         { { "model", "Clean" }, { "time", 600.0 }, { "feedback", 30.0 }, { "mix", 60.0 }, { "reverse", true } } },
        { "Multi-Tap Rhythm",  { { "model", "16-bit" }, { "mode", "Multi-Tap" }, { "sync", true }, { "division", "1/2" }, { "taps", 4.0 },
                                 { "feedback", 25.0 }, { "mix", 30.0 } } },
        { "Ambient Wash",      { { "model", "16-bit" }, { "mode", "Stereo" }, { "time", 700.0 }, { "right", 140.0 }, { "feedback", 65.0 }, { "mix", 40.0 },
                                 { "lowCut", 200.0 }, { "highCut", 5000.0 }, { "rate", 0.4 }, { "depth", 1.0 } } },
        { "Ducked Quarter",    { { "model", "16-bit" }, { "sync", true }, { "division", "1/4" }, { "feedback", 45.0 }, { "mix", 45.0 }, { "duck", 12.0 } } },
    };
}

DigitalDelayNode::DigitalDelayNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    using namespace DigitalDelayDsp;
    const Controls defaults;

    modelParam = add (InternalParameter::makeChoice ("model", "Model", modelNames, defaults.model));
    modeParam = add (InternalParameter::makeChoice ("mode", "Mode", modeNames, defaults.mode));

    {
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return timeText (v / 1000.0); };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            const double v = t.getDoubleValue();
            const bool seconds = t.endsWith ("s") && ! t.endsWith ("ms");
            return (float) (seconds ? v * 1000.0 : v);
        };
        juce::NormalisableRange<float> range ((float) (minSeconds * 1000.0), (float) (maxSeconds * 1000.0), 0.1f);
        range.setSkewForCentre (300.0f);
        timeParam = add (std::make_unique<InternalParameter> ("time", "Time", range, (float) (defaults.timeSeconds * 1000.0), options));
    }

    syncParam = add (InternalParameter::makeBool ("sync", "Sync", false));
    juce::StringArray divisions;
    for (const auto& d : TremoloDsp::syncDivisions())
        divisions.add (d.name);
    divisionParam = add (InternalParameter::makeChoice ("division", "Division", divisions, defaultDivision));

    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        rightParam = add (std::make_unique<InternalParameter> ("right", "Right",
            juce::NormalisableRange<float> ((float) (minRight * 100.0), (float) (maxRight * 100.0), 1.0f), (float) (defaults.right * 100.0), options));
    }
    {
        InternalParameter::Options options;
        options.isDiscrete = true;
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)); };
        tapsParam = add (std::make_unique<InternalParameter> ("taps", "Taps",
            juce::NormalisableRange<float> ((float) minTaps, (float) maxTaps, 1.0f), (float) defaults.taps, options));
    }

    feedbackParam = addPercent ("feedback", "Feedback", (float) (defaults.feedback * 100.0));
    holdParam = add (InternalParameter::makeBool ("hold", "Hold", false));

    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return v <= 20.01f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; };
        juce::NormalisableRange<float> range (20.0f, 1000.0f, 1.0f);
        range.setSkewForCentre (150.0f);
        lowCutParam = add (std::make_unique<InternalParameter> ("lowCut", "Low Cut", range, 20.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v)
        {
            return v >= 19999.0f ? juce::String ("Off") : (v < 9950.0f ? juce::String (v / 1000.0f, 1) : juce::String (juce::roundToInt (v / 1000.0f))) + " kHz";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            if (t == "off")
                return 20000.0f;
            const float v = t.getFloatValue();
            return t.contains ("k") || v < 100.0f ? v * 1000.0f : v;
        };
        juce::NormalisableRange<float> range (1000.0f, 20000.0f, 10.0f);
        range.setSkewForCentre (5000.0f);
        highCutParam = add (std::make_unique<InternalParameter> ("highCut", "High Cut", range, 20000.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return InternalParameter::withSign (v, "dB"); };
        driveParam = add (std::make_unique<InternalParameter> ("drive", "Drive",
            juce::NormalisableRange<float> (0.0f, (float) maxDriveDb, 0.1f), 0.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; };
        juce::NormalisableRange<float> range (0.05f, 10.0f, 0.01f);
        range.setSkewForCentre (1.0f);
        rateParam = add (std::make_unique<InternalParameter> ("rate", "Rate", range, (float) defaults.modRateHz, options));
    }
    {
        InternalParameter::Options options;
        options.label = "ms";
        // With Filter Sweep, how far the filter sweeps, as a share of the most
        options.valueToText = [this] (float v)
        {
            if (filterSweepParam != nullptr && filterSweepParam->isOn())
                return juce::String (juce::roundToInt (v / (float) maxDepthMs * 100.0f)) + "%";
            return juce::String (v, 2) + " ms";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim();
            return t.endsWith ("%") ? t.getFloatValue() / 100.0f * (float) maxDepthMs : t.getFloatValue();
        };
        depthParam = add (std::make_unique<InternalParameter> ("depth", "Depth",
            juce::NormalisableRange<float> (0.0f, (float) maxDepthMs, 0.01f), 0.0f, options));
    }

    mixParam = addPercent ("mix", "Mix", (float) (defaults.mix * 100.0));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // After the others, so their indices stay as they were
    reverseParam = add (InternalParameter::makeBool ("reverse", "Reverse", false));
    filterSweepParam = add (InternalParameter::makeBool ("filterSweep", "Filter Sweep", false));
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return v < 0.05f ? juce::String ("Off") : juce::String (v, 1) + " dB"; };
        options.textToValue = [] (const juce::String& text) { return std::abs (text.getFloatValue()); };     // "Off" is 0
        duckParam = add (std::make_unique<InternalParameter> ("duck", "Duck",
            juce::NormalisableRange<float> (0.0f, (float) DuckerDsp::maxAmountDb, 0.1f), 0.0f, options));
    }

    presets.attach (*this);
}

DigitalDelayNode::~DigitalDelayNode() = default;

InternalParameter* DigitalDelayNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* DigitalDelayNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options));
}

DigitalDelayDsp::Controls DigitalDelayNode::makeControls (double bpm, bool* tooLong) const
{
    DigitalDelayDsp::Controls c;
    c.model = modelParam->getIndex();
    c.mode = modeParam->getIndex();
    c.timeSeconds = timeParam->get() / 1000.0;
    if (tooLong != nullptr)
        *tooLong = false;
    if (syncParam->isOn())
    {
        const int index = juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex());
        const double seconds = TremoloDsp::syncDivisions()[(size_t) index].quarterNotes * 60.0 / juce::jmax (1.0, bpm);
        if (tooLong != nullptr)
            *tooLong = seconds > DigitalDelayDsp::maxSeconds;
        c.timeSeconds = juce::jlimit (DigitalDelayDsp::minSeconds, DigitalDelayDsp::maxSeconds, seconds);
    }
    c.right = rightParam->get() / 100.0;
    c.taps = tapsParam->getIndex();
    c.feedback = feedbackParam->get() / 100.0;
    c.hold = holdParam->isOn();
    c.lowCutHz = lowCutParam->get();
    c.highCutHz = highCutParam->get();
    c.driveDb = driveParam->get();
    c.modRateHz = rateParam->get();
    c.modDepthMs = depthParam->get();
    c.mix = mixParam->get() / 100.0;
    c.reverse = reverseParam->isOn();
    c.filterSweep = filterSweepParam->isOn();
    c.duckDb = duckParam->get();
    return c;
}

void DigitalDelayNode::updateControls (double bpm)
{
    lastBpm.store (bpm);
    delay.setControls (makeControls (bpm));
}

DigitalDelayDsp::Echoes DigitalDelayNode::previewEchoes() const
{
    return DigitalDelayDsp::previewEchoes (makeControls (lastBpm.load()));
}

double DigitalDelayNode::getSyncedSeconds() const
{
    return makeControls (lastBpm.load()).timeSeconds;
}

bool DigitalDelayNode::isSyncTooLong() const
{
    bool tooLong = false;
    makeControls (lastBpm.load(), &tooLong);
    return tooLong;
}

double DigitalDelayNode::getRightSeconds() const
{
    return juce::jlimit (DigitalDelayDsp::minSeconds, DigitalDelayDsp::maxSeconds, getSyncedSeconds() * rightParam->get() / 100.0);
}

double DigitalDelayNode::getTailLengthSeconds() const
{
    // Long enough for the repeats to fall 100 dB, or the longest delay at Feedback 0
    const double time = getSyncedSeconds();
    const int mode = modeParam->getIndex();
    const double reversed = reverseParam->isOn() && mode != DigitalDelayDsp::multiTap ? 2.0 : 1.0;    // up to two stretches later
    const double longest = reversed * time * (mode == DigitalDelayDsp::stereo ? juce::jmax (1.0f, rightParam->get() / 100.0f) : 1.0);
    const double feedback = juce::jlimit (0.0, 0.99, feedbackParam->get() / 100.0);
    const double repeats = feedback > 0.001 ? std::ceil (-5.0 / std::log10 (feedback)) : 1.0;
    return juce::jmin (60.0, longest * (repeats + 1.0));
}

void DigitalDelayNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls (120.0);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    delay.prepare (currentSampleRate);   // allocates its memory, off the audio thread
}

void DigitalDelayNode::releaseResources()
{
}

void DigitalDelayNode::reset()
{
    updateControls (120.0);
    delay.reset();
}

void DigitalDelayNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // One wire to a stereo input: both sides get it
    fillFromSingleInput (buffer, getTotalNumInputChannels());

    // Not yet prepared: the input passes through, before anything reads the DSP's empty buffers
    if (dryBuffer.getNumSamples() <= 0)
        return;

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;
    updateControls (bpm);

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

    // Switched back on: with no repeats, rather than what was left when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        delay.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        delay.process (buffer.getWritePointer (0), buffer.getWritePointer (1), monoInput, numSamples);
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

        delay.process (buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), monoInput, length);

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

bool DigitalDelayNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void DigitalDelayNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Digital Delay";
    description.uniqueId = 0x4447444c; // "DGDL"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void DigitalDelayNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("DIGITAL_DELAY_SETTINGS");
    xml.setAttribute ("model", modelNames[modelParam->getIndex()]);
    xml.setAttribute ("mode", modeNames[modeParam->getIndex()]);
    xml.setAttribute ("division", TremoloDsp::syncDivisions()[(size_t) juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex())].name);
    for (auto* p : { timeParam, rightParam, tapsParam, feedbackParam, lowCutParam, highCutParam, driveParam, rateParam, depthParam, mixParam, duckParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    // Not Hold: what it held isn't saved
    for (auto* p : { syncParam, bypassParam, reverseParam, filterSweepParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void DigitalDelayNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("DIGITAL_DELAY_SETTINGS"))
        return;

    const auto choice = [&] (InternalParameter* p, const juce::StringArray& names, const juce::String& attribute)
    {
        const int index = names.indexOf (xml->getStringAttribute (attribute));
        p->set ((float) (index >= 0 ? index : juce::roundToInt (p->getRange().convertFrom0to1 (p->getDefaultValue()))));
    };
    choice (modelParam, modelNames, "model");
    choice (modeParam, modeNames, "mode");
    juce::StringArray divisions;
    for (const auto& d : TremoloDsp::syncDivisions())
        divisions.add (d.name);
    choice (divisionParam, divisions, "division");

    for (auto* p : { timeParam, rightParam, tapsParam, feedbackParam, lowCutParam, highCutParam, driveParam, rateParam, depthParam, mixParam, duckParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    holdParam->set (0.0f);
    for (auto* p : { syncParam, bypassParam, reverseParam, filterSweepParam })
        p->set (xml->getBoolAttribute (p->getParameterID(), false) ? 1.0f : 0.0f);
}
