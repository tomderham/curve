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

#include "TapeEchoNode.h"

//==============================================================================
namespace
{
    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    /** Bass and Treble: shown from -10 to +10 around flat at 50%, as the hardware's panel is. */
    std::unique_ptr<InternalParameter> makeTone (const juce::String& id, const juce::String& name)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v)
        {
            return InternalParameter::withSign ((v - 50.0f) / 5.0f, {});
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            return juce::jlimit (0.0f, 100.0f, 50.0f + 5.0f * t.getFloatValue());
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
    }
}

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> TapeEchoNode::makeFactoryPresets()
{
    return {
        { "Slapback",          { { "mode", "1" }, { "repeatRate", 80.0 }, { "intensity", 15.0 }, { "echo", 55.0 } } },
        { "Classic Echo",      { { "mode", "2" }, { "repeatRate", 50.0 }, { "intensity", 40.0 }, { "echo", 60.0 } } },
        { "Long Repeats",      { { "mode", "3" }, { "repeatRate", 35.0 }, { "intensity", 55.0 }, { "echo", 60.0 } } },
        { "Rhythmic Heads",    { { "mode", "1+2+3" }, { "repeatRate", 45.0 }, { "intensity", 35.0 }, { "echo", 55.0 } } },
        { "Dub Echo",          { { "mode", "2+3" }, { "repeatRate", 40.0 }, { "intensity", 75.0 }, { "echo", 70.0 }, { "bass", 60.0 },
                                 { "treble", 40.0 }, { "darkening", 60.0 } } },
        { "Worn Tape",         { { "mode", "2" }, { "repeatRate", 45.0 }, { "intensity", 45.0 }, { "tapeWear", 75.0 }, { "darkening", 50.0 },
                                 { "noise", true } } },
        { "Runaway",           { { "mode", "1+3" }, { "repeatRate", 50.0 }, { "intensity", 97.0 }, { "echo", 65.0 } } },
        { "Long Tape Ambience", { { "mode", "1+2+3" }, { "long", true }, { "repeatRate", 40.0 }, { "intensity", 60.0 }, { "echo", 55.0 },
                                  { "darkening", 40.0 } } },
        { "Quarter Note Sync", { { "mode", "2" }, { "sync", true }, { "division", "1/4" }, { "intensity", 40.0 } } },
        { "Sliding Head",      { { "model", "Sliding Head" } } },
        { "Tight Slap",        { { "model", "Sliding Head" }, { "slideDelay", "110 ms" }, { "sustain", 12.0 }, { "echoVolume", 22.0 } } },
        { "Lead Echo",         { { "model", "Sliding Head" }, { "slideDelay", "400 ms" }, { "sustain", 47.0 }, { "echoVolume", 15.0 } } },
        { "Bright Lead",       { { "model", "Sliding Head" }, { "slideDelay", "330 ms" }, { "sustain", 41.0 }, { "echoVolume", 15.0 }, { "bright", true } } },
        { "Long Trails",       { { "model", "Sliding Head" }, { "slideDelay", "620 ms" }, { "sustain", 60.0 }, { "echoVolume", 20.0 } } },
        { "Driven Tape",       { { "model", "Sliding Head" }, { "slideDelay", "300 ms" }, { "sustain", 35.0 }, { "echoVolume", 12.0 }, { "recordLevel", 92.0 } } },
        { "Tired Transport",   { { "model", "Sliding Head" }, { "slideDelay", "450 ms" }, { "sustain", 53.0 }, { "echoVolume", 22.0 }, { "tapeWear", 80.0 },
                                 { "noise", true } } },
        { "Slide and Howl",    { { "model", "Sliding Head" }, { "slideDelay", "400 ms" }, { "sustain", 80.0 }, { "echoVolume", 20.0 } } },
        { "Dotted Eighth Slide", { { "model", "Sliding Head" }, { "sync", true }, { "division", "1/8." }, { "sustain", 41.0 }, { "echoVolume", 20.0 } } },
        { "Preamp Only",       { { "model", "Sliding Head" }, { "echoVolume", 0.0 }, { "sustain", 0.0 } } },
    };
}

TapeEchoNode::TapeEchoNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "Three Heads", "Sliding Head" }, threeHeads);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    auto input = makePercent ("input", "Input", (float) (100.0 * TapeEchoDsp::defaultInput));
    inputParam = input.get();
    addHostedParameter (std::move (input));

    juce::StringArray modes;
    for (const auto* m : TapeEchoDsp::modeNames)
        modes.add (m);
    auto mode = InternalParameter::makeChoice ("mode", "Mode", modes, 0);
    modeParam = mode.get();
    addHostedParameter (std::move (mode));

    {
        // Shown as the shortest selected head's delay; typing ms finds the position
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [this] (float v)
        {
            const double ratio = TapeEchoDsp::shortestRatio (modeParam != nullptr ? modeParam->getIndex() : 0) * longFactor();
            return juce::String (juce::roundToInt (1000.0 * ratio * TapeEchoDsp::repeatRateDelay (v / 100.0))) + " ms";
        };
        options.textToValue = [this] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            const double ratio = TapeEchoDsp::shortestRatio (modeParam != nullptr ? modeParam->getIndex() : 0) * longFactor();
            const double want = 0.001 * t.getDoubleValue() / ratio;
            double low = 0.0, high = 1.0;   // the delay falls as the rate rises
            for (int i = 0; i < 40; ++i)
            {
                const double mid = 0.5 * (low + high);
                (TapeEchoDsp::repeatRateDelay (mid) > want ? low : high) = mid;
            }
            return (float) (50.0 * (low + high));
        };
        auto rate = std::make_unique<InternalParameter> ("repeatRate", "Repeat Rate", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
        repeatRateParam = rate.get();
        addHostedParameter (std::move (rate));
    }

    auto intensity = makePercent ("intensity", "Intensity", 40.0f);
    intensityParam = intensity.get();
    addHostedParameter (std::move (intensity));

    auto echo = makePercent ("echo", "Echo", 60.0f);
    echoParam = echo.get();
    addHostedParameter (std::move (echo));

    auto bass = makeTone ("bass", "Bass");
    bassParam = bass.get();
    addHostedParameter (std::move (bass));

    auto treble = makeTone ("treble", "Treble");
    trebleParam = treble.get();
    addHostedParameter (std::move (treble));

    auto wear = makePercent ("tapeWear", "Tape Wear", 20.0f);
    wearParam = wear.get();
    addHostedParameter (std::move (wear));

    auto darkening = makePercent ("darkening", "Darkening", (float) (100.0 * TapeEchoDsp::defaultDarkening));
    darkeningParam = darkening.get();
    addHostedParameter (std::move (darkening));

    auto mix = makePercent ("mix", "Mix", 50.0f);
    mixParam = mix.get();
    addHostedParameter (std::move (mix));

    auto noise = InternalParameter::makeBool ("noise", "Noise", false);
    noiseParam = noise.get();
    addHostedParameter (std::move (noise));

    auto sync = InternalParameter::makeBool ("sync", "Sync", false);
    syncParam = sync.get();
    addHostedParameter (std::move (sync));

    auto longTape = InternalParameter::makeBool ("long", "Long", false);
    longParam = longTape.get();
    addHostedParameter (std::move (longTape));

    juce::StringArray divisions;
    for (const auto& d : TremoloDsp::syncDivisions())
        divisions.add (d.name);
    auto division = InternalParameter::makeChoice ("division", "Division", divisions, defaultDivision);
    divisionParam = division.get();
    addHostedParameter (std::move (division));

    {
        // The record head's place along the slide, shown as the delay
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; };
        options.textToValue = [] (const juce::String& text) { return text.trim().getFloatValue(); };
        auto delay = std::make_unique<InternalParameter> ("slideDelay", "Echo Delay",
                                                          juce::NormalisableRange<float> ((float) (1000.0 * TapeEchoDsp::Slide::shortestDelay),
                                                                                          (float) (1000.0 * TapeEchoDsp::Slide::longestDelay), 1.0f),
                                                          defaultSlideDelay, options);
        slideDelayParam = delay.get();
        addHostedParameter (std::move (delay));
    }

    auto sustain = makePercent ("sustain", "Echo Sustain", defaultSustain);
    sustainParam = sustain.get();
    addHostedParameter (std::move (sustain));

    auto echoVolume = makePercent ("echoVolume", "Echo Volume", defaultEchoVolume);
    echoVolumeParam = echoVolume.get();
    addHostedParameter (std::move (echoVolume));

    auto recordLevel = makePercent ("recordLevel", "Record Level", defaultRecordLevel);
    recordLevelParam = recordLevel.get();
    addHostedParameter (std::move (recordLevel));

    auto bright = InternalParameter::makeBool ("bright", "Bright", false);
    brightParam = bright.get();
    addHostedParameter (std::move (bright));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    presets.attach (*this);
}

TapeEchoNode::~TapeEchoNode() = default;

double TapeEchoNode::syncSeconds (double bpm) const
{
    const int index = juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex());
    return TremoloDsp::syncDivisions()[(size_t) index].quarterNotes * 60.0 / bpm;
}

double TapeEchoNode::getSlideDelayMs() const
{
    if (! syncParam->isOn())
        return slideDelayParam->get();

    return 1000.0 * juce::jlimit (TapeEchoDsp::Slide::syncShortestDelay, TapeEchoDsp::Slide::syncLongestDelay, syncSeconds (currentBpm.load()));
}

double TapeEchoNode::getSetDelayMs (size_t head) const
{
    if (syncParam->isOn())
    {
        const double seconds = syncSeconds (currentBpm.load());
        const double headOne = juce::jlimit (TapeEchoDsp::syncShortestDelay, TapeEchoDsp::syncLongestDelay, seconds / TapeEchoDsp::syncRatios[1]);
        return 1000.0 * headOne * TapeEchoDsp::syncRatios[head];
    }

    return 1000.0 * longFactor() * TapeEchoDsp::repeatRateDelay (repeatRateParam->get() / 100.0) * TapeEchoDsp::headRatios[head];
}

int TapeEchoNode::getSyncLimit() const
{
    if (! syncParam->isOn())
        return 0;

    const double seconds = syncSeconds (currentBpm.load());
    const bool sliding = getModel() == slidingHead;
    if (sliding ? TapeEchoDsp::Slide::SlideEcho::syncInRange (seconds) : TapeEchoDsp::TapeEcho::syncInRange (seconds))
        return 0;

    return seconds < (sliding ? TapeEchoDsp::Slide::syncLongestDelay : TapeEchoDsp::syncLongestDelay) ? -1 : 1;
}

void TapeEchoNode::updateControls (double bpm)
{
    TapeEchoDsp::Controls c;
    c.input = inputParam->get() / 100.0;
    c.mode = modeParam->getIndex();
    c.repeatRate = repeatRateParam->get() / 100.0;
    c.intensity = intensityParam->get() / 100.0;
    c.echo = echoParam->get() / 100.0;
    c.bass = bassParam->get() / 100.0;
    c.treble = trebleParam->get() / 100.0;
    c.wear = wearParam->get() / 100.0;
    c.mix = mixParam->get() / 100.0;
    c.darkening = darkeningParam->get() / 100.0;
    c.noise = noiseParam->isOn();
    c.longTape = longParam->isOn() && ! syncParam->isOn();   // synced, the note sets the speed

    if (syncParam->isOn())
        c.syncSeconds = syncSeconds (bpm);

    engine.setControls (c);

    TapeEchoDsp::Slide::Controls s;
    s.delay = (0.001 * slideDelayParam->get() - TapeEchoDsp::Slide::shortestDelay) / (TapeEchoDsp::Slide::longestDelay - TapeEchoDsp::Slide::shortestDelay);
    s.sustain = sustainParam->get() / 100.0;
    s.volume = echoVolumeParam->get() / 100.0;
    s.recordLevel = recordLevelParam->get() / 100.0;
    s.wear = c.wear;
    s.bright = brightParam->isOn();
    s.noise = c.noise;
    s.syncSeconds = c.syncSeconds;
    slideEngine.setControls (s);
}

void TapeEchoNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int channels = juce::jmax (1, getTotalNumInputChannels());

    updateControls (120.0);
    engine.prepare (currentSampleRate, channels);   // works out its calibration and loss filters, off the audio thread
    slideEngine.prepare (currentSampleRate, channels);
    runningModel = getModel();
    modelSwitch.prepare (currentSampleRate);
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    partPointers.assign ((size_t) juce::jmax (channels, getTotalNumOutputChannels()), nullptr);
}

void TapeEchoNode::releaseResources()
{
}

void TapeEchoNode::reset()
{
    engine.reset();
    slideEngine.reset();
}

void TapeEchoNode::resetModel()
{
    if (runningModel == slidingHead)
        slideEngine.reset();
    else
        engine.reset();
}

void TapeEchoNode::processModel (float* const* data, int numChannels, int numSamples)
{
    if (runningModel == slidingHead)
        slideEngine.process (data, numChannels, numSamples);
    else
        engine.process (data, numChannels, numSamples);
}

void TapeEchoNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

    updateControls (bpm);
    currentBpm.store (bpm);

    if (dryBuffer.getNumSamples() <= 0)    // not yet prepared: the input passes through
        return;

    // A model switched to starts with blank tape
    modelSwitch.process (buffer, numChannels, bypassParam->isOn() && bypassMix >= 1.0f,
                         [this] { return getModel() != runningModel; },
                         [this]
                         {
                             runningModel = getModel();
                             resetModel();
                         },
                         [&] (juce::AudioBuffer<float>& part, int) { processRunning (part, numChannels); });
}

void TapeEchoNode::processRunning (juce::AudioBuffer<float>& buffer, int numChannels)
{
    const int numSamples = buffer.getNumSamples();

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: blank tape
    if (! bypassed && bypassMix >= 1.0f)
        resetModel();

    if (! bypassed && bypassMix <= 0.0f)
    {
        processModel (buffer.getArrayOfWritePointers(), numChannels, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0 || (int) partPointers.size() < numChannels)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        for (int ch = 0; ch < numChannels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        processModel (partPointers.data(), numChannels, length);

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

bool TapeEchoNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void TapeEchoNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Tape Echo";
    description.uniqueId = 0x54504543; // "TPEC"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void TapeEchoNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("TAPE_ECHO_SETTINGS");
    xml.setAttribute ("model", getModel() == slidingHead ? "slidingHead" : "threeHeads");
    xml.setAttribute ("input", (double) inputParam->get());
    xml.setAttribute ("mode", TapeEchoDsp::modeNames[(size_t) juce::jlimit (0, 6, modeParam->getIndex())]);
    xml.setAttribute ("repeatRate", (double) repeatRateParam->get());
    xml.setAttribute ("intensity", (double) intensityParam->get());
    xml.setAttribute ("echo", (double) echoParam->get());
    xml.setAttribute ("bass", (double) bassParam->get());
    xml.setAttribute ("treble", (double) trebleParam->get());
    xml.setAttribute ("tapeWear", (double) wearParam->get());
    xml.setAttribute ("darkening", (double) darkeningParam->get());
    xml.setAttribute ("mix", (double) mixParam->get());
    xml.setAttribute ("noise", noiseParam->isOn());
    xml.setAttribute ("sync", syncParam->isOn());
    xml.setAttribute ("long", longParam->isOn());
    xml.setAttribute ("division", TremoloDsp::syncDivisions()[(size_t) juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex())].name);
    xml.setAttribute ("slideDelay", (double) slideDelayParam->get());
    xml.setAttribute ("sustain", (double) sustainParam->get());
    xml.setAttribute ("echoVolume", (double) echoVolumeParam->get());
    xml.setAttribute ("recordLevel", (double) recordLevelParam->get());
    xml.setAttribute ("bright", brightParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void TapeEchoNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("TAPE_ECHO_SETTINGS"))
        {
            // Saved before there were two models: Three Heads
            modelParam->set (xml->getStringAttribute ("model") == "slidingHead" ? 1.0f : 0.0f);
            inputParam->set ((float) xml->getDoubleAttribute ("input", 100.0 * TapeEchoDsp::defaultInput));

            const auto modeName = xml->getStringAttribute ("mode", "1");
            int mode = 0;
            for (size_t i = 0; i < TapeEchoDsp::modeNames.size(); ++i)
                if (modeName == TapeEchoDsp::modeNames[i])
                    mode = (int) i;
            modeParam->set ((float) mode);

            repeatRateParam->set ((float) xml->getDoubleAttribute ("repeatRate", 50.0));
            intensityParam->set ((float) xml->getDoubleAttribute ("intensity", 40.0));
            echoParam->set ((float) xml->getDoubleAttribute ("echo", 60.0));
            bassParam->set ((float) xml->getDoubleAttribute ("bass", 50.0));
            trebleParam->set ((float) xml->getDoubleAttribute ("treble", 50.0));
            wearParam->set ((float) xml->getDoubleAttribute ("tapeWear", 20.0));
            darkeningParam->set ((float) xml->getDoubleAttribute ("darkening", 100.0 * TapeEchoDsp::defaultDarkening));
            mixParam->set ((float) xml->getDoubleAttribute ("mix", 50.0));
            noiseParam->set (xml->getBoolAttribute ("noise", false) ? 1.0f : 0.0f);
            syncParam->set (xml->getBoolAttribute ("sync", false) ? 1.0f : 0.0f);
            longParam->set (xml->getBoolAttribute ("long", false) ? 1.0f : 0.0f);

            const auto divisionName = xml->getStringAttribute ("division", TremoloDsp::syncDivisions()[(size_t) defaultDivision].name);
            int division = defaultDivision;
            for (size_t i = 0; i < TremoloDsp::syncDivisions().size(); ++i)
                if (divisionName == TremoloDsp::syncDivisions()[i].name)
                    division = (int) i;
            divisionParam->set ((float) division);

            slideDelayParam->set ((float) xml->getDoubleAttribute ("slideDelay", defaultSlideDelay));
            sustainParam->set ((float) xml->getDoubleAttribute ("sustain", defaultSustain));
            echoVolumeParam->set ((float) xml->getDoubleAttribute ("echoVolume", defaultEchoVolume));
            recordLevelParam->set ((float) xml->getDoubleAttribute ("recordLevel", defaultRecordLevel));
            brightParam->set (xml->getBoolAttribute ("bright", false) ? 1.0f : 0.0f);

            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
