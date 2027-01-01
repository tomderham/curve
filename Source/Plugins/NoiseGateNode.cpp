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

// The Noise Gate node: parameters, the models' mapping onto the engine, the sidechain, bypass and
// state. Its window is in NoiseGateEditor.cpp.

#include "NoiseGateNode.h"

namespace
{
std::unique_ptr<InternalParameter> makeDecibels (const juce::String& id, const juce::String& name, float low, float high,
                                                  float defaultDb, const juce::String& unit,
                                                  std::function<juce::String (float)> text = {})
{
    InternalParameter::Options options;
    options.label = unit;
    options.valueToText = text != nullptr ? text : [unit] (float v) { return juce::String (v, 1) + " " + unit; };
    return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (low, high, 0.1f), defaultDb, options);
}

std::unique_ptr<InternalParameter> makeTime (const juce::String& id, const juce::String& name, float low, float high,
                                              float centre, float defaultMs)
{
    InternalParameter::Options options;
    options.label = "ms";
    options.valueToText = [] (float v)
    {
        if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " s";
        if (v >= 10.0f)   return juce::String (juce::roundToInt (v)) + " ms";
        if (v >= 1.0f)    return juce::String (v, 1) + " ms";
        return juce::String (v, 2) + " ms";
    };
    juce::NormalisableRange<float> range (low, high, 0.0f);
    range.setSkewForCentre (centre);
    return std::make_unique<InternalParameter> (id, name, range, defaultMs, options);
}

std::unique_ptr<InternalParameter> makeFrequency (const juce::String& id, const juce::String& name, float low, float high,
                                                   float centre, float defaultHz, float offAt)
{
    InternalParameter::Options options;
    options.label = "Hz";
    options.valueToText = [offAt] (float v)
    {
        if (std::abs (v - offAt) < 0.5f) return juce::String ("Off");
        return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    };
    juce::NormalisableRange<float> range (low, high, 0.0f);
    range.setSkewForCentre (centre);
    return std::make_unique<InternalParameter> (id, name, range, defaultHz, options);
}

/** A parameter's default, in its own units: what a setting missing from a saved preset gets. */
float defaultOf (const InternalParameter& parameter)
{
    return parameter.getRange().convertFrom0to1 (parameter.getDefaultValue());
}

void setWithGesture (InternalParameter& parameter, float value)
{
    parameter.beginChangeGesture();
    parameter.set (value);
    parameter.endChangeGesture();
}

constexpr float keyHighPassOff = 20.0f, keyLowPassOff = 20000.0f;
constexpr float ratioGate = (float) NoiseGateDsp::gateRatio;
}

//==============================================================================
//==============================================================================
// The factory presets: each model's default, then its others. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> NoiseGateNode::makeFactoryPresets()
{
    return {
        { "Guitar Default",   { { "model", "Guitar" } } },
        { "Guitar Hiss",      { { "model", "Guitar" }, { "threshold", -60.0 }, { "decay", 200.0 } } },
        { "High-Gain Guitar", { { "model", "Guitar" }, { "threshold", -50.0 }, { "decay", 120.0 } } },
        { "Soft Gate",        { { "model", "Guitar" }, { "threshold", -66.0 }, { "decay", 600.0 } } },
        { "Studio Default",   { { "model", "Studio" } } },
        { "Snare Gate",       { { "model", "Studio" }, { "threshold", -35.0 }, { "range", -20.0 }, { "attack", 0.1 }, { "hold", 50.0 },
                                { "release", 150.0 }, { "keyHighPass", 200.0 } } },
        { "Tom Gate",         { { "model", "Studio" }, { "threshold", -40.0 }, { "range", -30.0 }, { "attack", 0.5 }, { "hold", 120.0 },
                                { "release", 400.0 }, { "keyLowPass", 2000.0 } } },
        { "Gentle Vocal Gate", { { "model", "Studio" }, { "threshold", -45.0 }, { "ratio", 2.0 }, { "range", -15.0 }, { "knee", 6.0 },
                                { "attack", 2.0 }, { "hold", 20.0 }, { "release", 250.0 } } },
    };
}

NoiseGateNode::NoiseGateNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                           .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true))
{
    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "Guitar", "Studio" }, 0));
    thresholdParam = add (makeDecibels ("threshold", "Threshold", -96.0f, 0.0f, -60.0f, "dBFS"));
    decayParam = add (makeTime ("decay", "Decay", 30.0f, 1500.0f, 200.0f, 120.0f));

    hysteresisParam = add (makeDecibels ("hysteresis", "Hysteresis", 0.0f, 20.0f, 4.0f, "dB"));
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v) { return v >= ratioGate - 0.05f ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1")) : juce::String (v, 1) + ":1"; };
        juce::NormalisableRange<float> range (1.2f, ratioGate, 0.0f);
        range.setSkewForCentre (4.0f);
        ratioParam = add (std::make_unique<InternalParameter> ("ratio", "Ratio", range, ratioGate, options));
    }
    rangeParam = add (makeDecibels ("range", "Range", (float) NoiseGateDsp::muteDb, 0.0f, (float) NoiseGateDsp::muteDb, "dB",
                                    [] (float v) { return v <= (float) NoiseGateDsp::muteDb + 0.05f ? juce::String ("Mute") : juce::String (v, 1) + " dB"; }));
    kneeParam = add (makeDecibels ("knee", "Knee", 0.0f, 24.0f, 0.0f, "dB"));
    attackParam = add (makeTime ("attack", "Attack", 0.02f, 50.0f, 1.0f, 0.3f));
    holdParam = add (makeTime ("hold", "Hold", 0.0f, 500.0f, 50.0f, 20.0f));
    releaseParam = add (makeTime ("release", "Release", 5.0f, 4000.0f, 300.0f, 200.0f));
    keyHighPassParam = add (makeFrequency ("keyHighPass", "Sidechain High-Pass", keyHighPassOff, 5000.0f, 300.0f, keyHighPassOff, keyHighPassOff));
    keyLowPassParam = add (makeFrequency ("keyLowPass", "Sidechain Low-Pass", 500.0f, keyLowPassOff, 4000.0f, keyLowPassOff, keyLowPassOff));
    keyListenParam = add (InternalParameter::makeBool ("keyListen", "Sidechain Listen", false, false));

    keyInputParam = add (InternalParameter::makeBool ("keyInput", "Sidechain", false));
    lookaheadParam = add (InternalParameter::makeBool ("lookahead", "Lookahead", false));
    lookaheadAmountParam = add (makeTime ("lookaheadAmount", "Lookahead Amount", 0.0f, (float) NoiseGateDsp::maxLookaheadMs, 2.0f, 2.0f));
    linkParam = add (InternalParameter::makeBool ("link", "Link", true));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // Lookahead and Bypass change the latency, which is set on the message thread
    for (auto* p : { lookaheadParam, bypassParam })
        p->addListener (this);
    setLatencySamples (0);

    // A factory preset is a complete setting, so a Guitar one also undoes what Calibrate narrowed
    presets.onFactoryLoaded = [this]
    {
        if (getModel() == Model::guitar)
        {
            guitarHysteresis.store (guitarHysteresisDb, std::memory_order_relaxed);
            guitarFade.store (guitarFadeDb, std::memory_order_relaxed);
        }
    };
    presets.attach (*this);
}

NoiseGateNode::~NoiseGateNode()
{
    for (auto* p : { lookaheadParam, bypassParam })
        p->removeListener (this);
    cancelPendingUpdate();
}

InternalParameter* NoiseGateNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    byId[raw->getParameterID()] = raw;
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter& NoiseGateNode::parameter (const juce::String& id) const
{
    auto found = byId.find (id);
    jassert (found != byId.end());
    return *found->second;
}

double NoiseGateNode::currentHysteresisDb() const
{
    return getModel() == Model::guitar ? getGuitarHysteresisDb() : (double) hysteresisParam->get();
}

double NoiseGateNode::currentFadeDb() const
{
    return getModel() == Model::guitar ? getGuitarFadeDb()
                                       : NoiseGateDsp::fadeDepthDb ((double) ratioParam->get(), (double) rangeParam->get());
}

void NoiseGateNode::updateControls()
{
    NoiseGateDsp::Controls c;
    c.thresholdDb = thresholdParam->get();
    c.link = linkParam->isOn();
    c.lookahead = runningLatency > 0;   // follows the parameter once the output has dipped

    if (getModel() == Model::guitar)
    {
        c.hysteresisDb = getGuitarHysteresisDb();
        c.ratio = NoiseGateDsp::ratioForFade (getGuitarFadeDb());
        c.rangeDb = NoiseGateDsp::muteDb;
        c.kneeDb = 0.0;
        c.attackMs = 0.25;
        c.holdMs = 10.0;
        c.releaseMs = decayParam->get();
        c.keyHighPassHz = 30.0;
        c.keyLowPassHz = 0.0;
        c.steepKeyFilter = false;
        c.keyListen = false;
        c.lookaheadMs = NoiseGateDsp::guitarLookaheadMs;
    }
    else
    {
        c.hysteresisDb = hysteresisParam->get();
        c.ratio = ratioParam->get() >= ratioGate - 0.05f ? NoiseGateDsp::gateRatio : (double) ratioParam->get();
        c.rangeDb = rangeParam->get();
        c.kneeDb = kneeParam->get();
        c.attackMs = attackParam->get();
        c.holdMs = holdParam->get();
        c.releaseMs = releaseParam->get();
        const float high = keyHighPassParam->get(), low = keyLowPassParam->get();
        c.keyHighPassHz = high <= keyHighPassOff + 0.5f ? 0.0 : (double) high;
        c.keyLowPassHz = low >= keyLowPassOff - 0.5f ? 0.0 : (double) low;
        c.steepKeyFilter = true;
        c.keyListen = keyListenParam->isOn();
        c.lookaheadMs = lookaheadAmountParam->get();
    }

    gate.setControls (c);
}

void NoiseGateNode::parameterValueChanged (int, float)
{
    triggerAsyncUpdate();
}

void NoiseGateNode::handleAsyncUpdate()
{
    setLatencySamples (latencyFor (bypassParam->isOn()));
}

int NoiseGateNode::latencyFor (bool bypassed) const noexcept
{
    return NoiseGateDsp::latencySamples (currentSampleRate, lookaheadParam->isOn() && (! bypassed || keepsLatencyWhenBypassed()));
}

void NoiseGateNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int channels = juce::jlimit (1, NoiseGateDsp::Gate::maxChannels, getMainBusNumInputChannels());
    gate.prepare (currentSampleRate, channels);
    gate.setRecorder (&recorder);
    runningBypassed = bypassParam->isOn();
    runningLatency = latencyFor (runningBypassed);
    dipping = false;
    dipGain = 1.0f;
    dipHold = 0;
    updateControls();
    setLatencySamples (runningLatency);

    bypassMix = runningBypassed ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    dryDelay.prepare (keepsLatencyWhenBypassed() ? channels : 0, NoiseGateDsp::latencySamples (currentSampleRate, true));
    windowMinimum = 0.0;
    windowSamples = 0;
}

void NoiseGateNode::reset()
{
    updateControls();
    gate.reset();
    dryDelay.reset();
}

void NoiseGateNode::lowerTo (std::atomic<float>& value, float v) noexcept
{
    auto previous = value.load (std::memory_order_relaxed);
    while (v < previous && ! value.compare_exchange_weak (previous, v, std::memory_order_relaxed)) {}
}

void NoiseGateNode::raiseTo (std::atomic<float>& value, float v) noexcept
{
    auto previous = value.load (std::memory_order_relaxed);
    while (v > previous && ! value.compare_exchange_weak (previous, v, std::memory_order_relaxed)) {}
}

void NoiseGateNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getMainBusNumInputChannels(), getMainBusNumOutputChannels(),
                                        NoiseGateDsp::Gate::maxChannels);
    const int numSamples = buffer.getNumSamples();
    const int chunk = dryBuffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0 || chunk <= 0)   // not yet prepared: the input passes through
        return;

    updateControls();

    // The sidechain, when it's on and there
    const float* const* key = nullptr;
    int keyChannels = 0;
    if (keyInputParam->isOn() && getBusCount (true) > 1)
    {
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            const int offset = getChannelIndexInProcessBlockBuffer (true, 1, 0);
            keyChannels = juce::jmin (bus->getNumberOfChannels(), buffer.getNumChannels() - offset);
            if (keyChannels > 0)
                key = buffer.getArrayOfReadPointers() + offset;
        }
    }

    // A switch that changes the latency dips to silence first; until then, what's running carries on
    const bool bypassed = bypassParam->isOn();
    if (latencyFor (bypassed) != runningLatency)
        dipping = true;
    if (! dipping)
        runningBypassed = bypassed;
    // With latency to keep, it runs on while bypassed, so it's ready when switched back on
    const auto runsOn = [this] { return keepsLatencyWhenBypassed() && runningLatency > 0; };
    if (! runningBypassed && bypassMix >= 1.0f && ! runsOn())
        gate.reset();   // switched back on: afresh

    // In pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float dipStep = (float) (1.0 / (0.005 * currentSampleRate));
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        const float target = runningBypassed ? 1.0f : 0.0f;
        const bool isOff = runningBypassed && bypassMix >= 1.0f;

        for (int ch = 0; ch < channels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        if (keepsLatencyWhenBypassed())
            dryDelay.process (partPointers.data(), dryBuffer.getArrayOfWritePointers(), channels, length, runningLatency);

        // Bypassed and faded out: the input passes through
        if (! isOff || runsOn())
        {
            const bool fading = runningBypassed || bypassMix > 0.0f;
            if (fading && ! keepsLatencyWhenBypassed())
                for (int ch = 0; ch < channels; ++ch)
                    dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

            std::array<const float*, NoiseGateDsp::Gate::maxChannels> keyPart {};
            const int keyUsed = juce::jmin (keyChannels, (int) keyPart.size());
            for (int ch = 0; ch < keyUsed; ++ch)
                keyPart[(size_t) ch] = key[ch] + start;

            gate.process (partPointers.data(), channels, length, keyUsed > 0 ? keyPart.data() : nullptr, keyUsed);

            // The meter's readings, and the recalibrate hint's lowest level over 5 s
            if (! isOff)
            {
                raiseTo (meterLevel, (float) gate.getLevelDb());
                raiseTo (meterPeak, (float) gate.getPeakDb());
                lowerTo (meterGain, (float) gate.getGainDb());
                meterState.store ((int) gate.getState(), std::memory_order_relaxed);
                meterHasAudio.store (true, std::memory_order_relaxed);
                keyFallback.store (gate.isKeyFallback(), std::memory_order_relaxed);

                windowMinimum = windowSamples == 0 ? gate.getLevelDb() : juce::jmin (windowMinimum, gate.getLevelDb());
                windowSamples += length;
                if (windowSamples >= (std::int64_t) (5.0 * currentSampleRate))
                {
                    recentFloor.store (windowMinimum, std::memory_order_relaxed);
                    windowSamples = 0;
                }
            }

            if (isOff)
            {
                for (int ch = 0; ch < channels; ++ch)
                    buffer.copyFrom (ch, start, dryBuffer, ch, 0, length);   // exactly
            }
            else if (fading)
            {
                float mix = bypassMix;
                for (int n = 0; n < length; ++n)
                {
                    mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        auto* out = data[ch] + start;
                        out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
                    }
                }
                bypassMix = mix;
            }
        }

        if (! dipping && dipGain >= 1.0f)
            continue;

        for (int n = 0; n < length; ++n)
        {
            if (dipping)
                dipGain = juce::jmax (0.0f, dipGain - dipStep);
            else if (dipHold > 0)
                --dipHold;
            else
                dipGain = juce::jmin (1.0f, dipGain + dipStep);
            for (int ch = 0; ch < channels; ++ch)
                data[ch][start + n] *= dipGain;
        }

        if (dipping && dipGain <= 0.0f)
        {
            // Silent: switch, with the gate afresh if it wasn't running
            const bool wasOff = bypassMix >= 1.0f;
            dipping = false;
            runningBypassed = bypassed;
            runningLatency = latencyFor (bypassed);
            bypassMix = bypassed ? 1.0f : 0.0f;
            updateControls();
            if (wasOff && ! bypassed)
                gate.reset();
            dipHold = runningLatency;
        }
    }
}

NoiseGateNode::Reading NoiseGateNode::consumeReading() noexcept
{
    Reading r;
    r.levelDb = meterLevel.exchange (-120.0f, std::memory_order_relaxed);
    r.peakDb = meterPeak.exchange (-120.0f, std::memory_order_relaxed);
    r.gainDb = meterGain.exchange (0.0f, std::memory_order_relaxed);
    r.state = (NoiseGateDsp::State) meterState.load (std::memory_order_relaxed);
    r.hasAudio = meterHasAudio.exchange (false, std::memory_order_relaxed);
    return r;
}

void NoiseGateNode::applyCalibration (const NoiseGateDsp::CalibrationResult& result)
{
    if (! result.canApply())
        return;

    setWithGesture (*thresholdParam, (float) result.thresholdDb);
    if (getModel() == Model::guitar)
    {
        guitarHysteresis.store (result.hysteresisDb, std::memory_order_relaxed);
        guitarFade.store (result.fadeDb, std::memory_order_relaxed);
    }
    else
    {
        setWithGesture (*hysteresisParam, (float) result.hysteresisDb);
    }

    calibratedFloor.store (result.floorDb, std::memory_order_relaxed);
    calibratedSoftest.store (result.status == NoiseGateDsp::CalibrationStatus::silenceOnly
                                 ? std::numeric_limits<double>::quiet_NaN() : result.softestDb,
                             std::memory_order_relaxed);
    recentFloor.store (std::numeric_limits<double>::quiet_NaN(), std::memory_order_relaxed);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

bool NoiseGateNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet || inSet.size() <= 0 || inSet.size() > NoiseGateDsp::Gate::maxChannels)
        return false;

    // The sidechain: off, mono or stereo
    if (layouts.inputBuses.size() > 1)
    {
        const auto key = layouts.inputBuses[1];
        if (! key.isDisabled() && key.size() > 2)
            return false;
    }
    return true;
}

void NoiseGateNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Noise Gate";
    description.uniqueId = 0x4E474154; // "NGAT"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void NoiseGateNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("NOISE_GATE_SETTINGS");
    xml.setAttribute ("model", getModel() == Model::studio ? "studio" : "guitar");
    for (const auto& [id, p] : byId)
        if (p != modelParam)
            xml.setAttribute (id, (double) p->get());
    xml.setAttribute ("guitarHysteresis", getGuitarHysteresisDb());
    xml.setAttribute ("guitarFade", getGuitarFadeDb());
    if (! std::isnan (getCalibratedFloorDb()))
        xml.setAttribute ("calibratedFloor", getCalibratedFloorDb());
    if (! std::isnan (getCalibratedSoftestDb()))
        xml.setAttribute ("calibratedSoftest", getCalibratedSoftestDb());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void NoiseGateNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("NOISE_GATE_SETTINGS"))
        return;

    modelParam->set (xml->getStringAttribute ("model") == "studio" ? 1.0f : 0.0f);
    for (const auto& [id, p] : byId)
        if (p != modelParam)
            p->set ((float) xml->getDoubleAttribute (id, (double) defaultOf (*p)));

    guitarHysteresis.store (juce::jlimit (0.0, 20.0, xml->getDoubleAttribute ("guitarHysteresis", guitarHysteresisDb)), std::memory_order_relaxed);
    guitarFade.store (juce::jlimit (0.5, 40.0, xml->getDoubleAttribute ("guitarFade", guitarFadeDb)), std::memory_order_relaxed);
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    calibratedFloor.store (xml->hasAttribute ("calibratedFloor") ? xml->getDoubleAttribute ("calibratedFloor") : nan, std::memory_order_relaxed);
    calibratedSoftest.store (xml->hasAttribute ("calibratedSoftest") ? xml->getDoubleAttribute ("calibratedSoftest") : nan, std::memory_order_relaxed);
    recentFloor.store (nan, std::memory_order_relaxed);
}
