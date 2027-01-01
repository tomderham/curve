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

#include "WidenerNode.h"
#include "PreviewSpectrum.h"
#include "FiniteInput.h"

const juce::StringArray WidenerNode::modelNames { "Double", "Micro-Pitch", "Spread", "Width" };
const juce::StringArray WidenerNode::sourceNames { "Guitar", "Vocal" };
const juce::StringArray WidenerNode::layoutNames { "Side", "Center" };
const juce::StringArray WidenerNode::qualityNames { "Live", "Studio" };

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> WidenerNode::makeFactoryPresets()
{
    return {
        { "Guitar Double",    { { "model", "Double" }, { "source", "Guitar" }, { "layout", "Side" } } },
        { "Vocal Double",     { { "model", "Double" }, { "source", "Vocal" }, { "layout", "Center" }, { "level", -8.0 } } },
        { "Tight Double",     { { "model", "Double" }, { "tightness", 85.0 }, { "level", -4.0 } } },
        { "Classic Doubler",  { { "model", "Micro-Pitch" }, { "detune", 9.0 }, { "delayLeft", 12.0 }, { "delayRight", 18.0 } } },
        { "Wide Micro-Pitch", { { "model", "Micro-Pitch" }, { "detune", 15.0 }, { "delayLeft", 18.0 }, { "delayRight", 28.0 } } },
        { "Synth Spread",     { { "model", "Spread" }, { "amount", 70.0 }, { "spreadBassMono", 150.0 } } },
        { "Extra Wide",       { { "model", "Width" }, { "width", 160.0 }, { "guard", true }, { "widthBassMono", 120.0 } } },
        { "Narrow",           { { "model", "Width" }, { "width", 60.0 } } },
        { "Mono",             { { "model", "Width" }, { "width", 0.0 } } },
    };
}

WidenerNode::WidenerNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    const WidenerDsp::DoubleControls doubleDefaults;
    const WidenerDsp::SpreadControls spreadDefaults;
    const WidenerDsp::WidthControls widthDefaults;
    const WidenerDsp::MicroPitchControls microDefaults;

    modelParam = add (InternalParameter::makeChoice ("model", "Model", modelNames, doubleModel));
    sourceParam = add (InternalParameter::makeChoice ("source", "Source", sourceNames, (int) doubleDefaults.source));
    layoutParam = add (InternalParameter::makeChoice ("layout", "Layout", layoutNames, (int) doubleDefaults.layout));
    qualityParam = add (InternalParameter::makeChoice ("quality", "Quality", qualityNames, (int) doubleDefaults.quality));
    tightnessParam = addPercent ("tightness", "Tightness", 100.0f, (float) doubleDefaults.tightness * 100.0f);

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return InternalParameter::withSign (v, "dB"); };
        levelParam = add (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f),
                                                               (float) doubleDefaults.levelDb, options));
    }

    monoFoldParam = addPercent ("monoFold", "Mono Fold", 100.0f, (float) doubleDefaults.monoFold * 100.0f);
    doubleBassMonoParam = addBassMono ("doubleBassMono", bassMonoOffHz);
    {
        InternalParameter::Options options;
        options.label = "cents";
        options.valueToText = [] (float v) { return juce::String (v, 1) + " cents"; };
        detuneParam = add (std::make_unique<InternalParameter> ("detune", "Detune", juce::NormalisableRange<float> (0.0f, (float) WidenerDsp::maxDetuneCents, 0.1f),
                                                                (float) microDefaults.detuneCents, options));
    }
    leftDelayParam = addDelay ("delayLeft", "Delay L", (float) microDefaults.leftDelayMs);
    rightDelayParam = addDelay ("delayRight", "Delay R", (float) microDefaults.rightDelayMs);
    microMixParam = addPercent ("microMix", "Mix", 100.0f, (float) microDefaults.mix * 100.0f);
    microBassMonoParam = addBassMono ("microBassMono", bassMonoOffHz);
    amountParam = addPercent ("amount", "Amount", 100.0f, (float) spreadDefaults.amount * 100.0f);
    spreadBassMonoParam = addBassMono ("spreadBassMono", (float) spreadDefaults.bassMonoHz);
    widthParam = addPercent ("width", "Width", 200.0f, (float) widthDefaults.width * 100.0f);
    guardParam = add (InternalParameter::makeBool ("guard", "Guard", widthDefaults.guard));
    widthBassMonoParam = addBassMono ("widthBassMono", bassMonoOffHz);
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // Each instance strays its own way, so two Wideners (on two guitars) don't move together
    static std::atomic<uint32_t> instances { 0 };
    doubler.setSeed (1 + instances.fetch_add (1));

    presets.attach (*this);
}

WidenerNode::~WidenerNode()
{
}

InternalParameter* WidenerNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* WidenerNode::addPercent (const juce::String& id, const juce::String& name, float maxPercent, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, maxPercent, 0.1f), defaultPercent, options));
}

InternalParameter* WidenerNode::addBassMono (const juce::String& id, float defaultHz)
{
    InternalParameter::Options options;
    options.label = "Hz";
    options.valueToText = [] (float v) { return v <= bassMonoOffHz + 0.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; };
    options.textToValue = [] (const juce::String& t) { return t.trim().equalsIgnoreCase ("off") ? bassMonoOffHz : t.getFloatValue(); };
    juce::NormalisableRange<float> range (bassMonoOffHz, (float) WidenerDsp::maxBassMonoHz, 1.0f);
    range.setSkewForCentre (120.0f);
    return add (std::make_unique<InternalParameter> (id, "Bass Mono", range, defaultHz, options));
}

InternalParameter* WidenerNode::addDelay (const juce::String& id, const juce::String& name, float defaultMs)
{
    InternalParameter::Options options;
    options.label = "ms";
    options.valueToText = [] (float v) { return juce::String (v, 1) + " ms"; };
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> ((float) WidenerDsp::minMicroDelayMs, (float) WidenerDsp::maxMicroDelayMs, 0.1f),
                                                     defaultMs, options));
}

double WidenerNode::bassMonoHz (const InternalParameter& p) noexcept
{
    const float hz = p.get();
    return hz <= bassMonoOffHz + 0.5f ? 0.0 : (double) hz;
}

WidenerDsp::DoubleControls WidenerNode::doubleControls (WidenerDsp::Quality quality) const
{
    WidenerDsp::DoubleControls d;
    d.source = (WidenerDsp::Source) juce::jlimit (0, 1, sourceParam->getIndex());
    d.layout = (WidenerDsp::Layout) juce::jlimit (0, 1, layoutParam->getIndex());
    d.quality = quality;
    d.tightness = tightnessParam->get() / 100.0;
    d.levelDb = levelParam->get();
    d.monoFold = monoFoldParam->get() / 100.0;
    d.bassMonoHz = bassMonoHz (*doubleBassMonoParam);
    return d;
}

WidenerDsp::MicroPitchControls WidenerNode::microPitchControls() const
{
    WidenerDsp::MicroPitchControls m;
    m.detuneCents = detuneParam->get();
    m.leftDelayMs = leftDelayParam->get();
    m.rightDelayMs = rightDelayParam->get();
    m.mix = microMixParam->get() / 100.0;
    m.bassMonoHz = bassMonoHz (*microBassMonoParam);
    return m;
}

WidenerDsp::SpreadControls WidenerNode::spreadControls() const
{
    WidenerDsp::SpreadControls s;
    s.amount = amountParam->get() / 100.0;
    // Spread has no Off: at the bottom it adds the side all the way down
    s.bassMonoHz = juce::jmax (WidenerDsp::minBassMonoHz, bassMonoHz (*spreadBassMonoParam));
    return s;
}

WidenerDsp::WidthControls WidenerNode::widthControls() const
{
    WidenerDsp::WidthControls w;
    w.width = widthParam->get() / 100.0;
    w.guard = guardParam->isOn();
    w.bassMonoHz = bassMonoHz (*widthBassMonoParam);
    return w;
}

void WidenerNode::updateControls()
{
    // Studio only once its latency is the one running (see processBlock)
    doubler.setControls (doubleControls (runningLatency > 0 ? WidenerDsp::Quality::studio : WidenerDsp::Quality::live));
    microPitch.setControls (microPitchControls());
    spread.setControls (spreadControls());
    width.setControls (widthControls());
}

WidenerNode::Picture WidenerNode::previewLevels (int points) const
{
    // Pink noise in the center; for Width, which needs a stereo sound, with more at the sides, less of it in
    // the lows and nearly the center's level in the highs, as in a mix: enough for Guard to act when widened
    constexpr double rate = 48000.0;
    const int model = juce::jlimit (0, models - 1, modelParam->getIndex());
    const int start = (int) (0.5 * rate), length = start + 3 * PreviewSpectrum::frameLength;
    const auto noise = PreviewSpectrum::pinkNoise (2 * length, -20.0);
    std::vector<float> left (noise.begin(), noise.begin() + length), right = left;
    const auto reference = PreviewSpectrum::bandLevels (left, (size_t) start, rate, points);
    if (model == widthModel && ! hasMonoInput())
    {
        const auto pole = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 1000.0 / rate);
        float low = 0.0f;
        for (int n = 0; n < length; ++n)
        {
            const float x = noise[(size_t) (length + n)];
            low = x + pole * (low - x);
            const float side = 0.35f * x + 0.55f * (x - low);
            left[(size_t) n] += side;
            right[(size_t) n] -= side;
        }
    }

    const auto run = [&] (auto effect, const auto& controls, auto... mono)
    {
        effect->setControls (controls);
        effect->prepare (rate);
        for (int at = 0; at < length; at += 256)
            effect->process (left.data() + at, right.data() + at, mono..., juce::jmin (256, length - at));
    };
    switch (model)
    {
        case doubleModel:     run (std::make_unique<decltype (doubler)>(), doubleControls (WidenerDsp::Quality::live), true); break;
        case microPitchModel: run (std::make_unique<decltype (microPitch)>(), microPitchControls(), true); break;
        case spreadModel:     run (std::make_unique<decltype (spread)>(), spreadControls(), true); break;
        default:              if (! hasMonoInput()) run (std::make_unique<decltype (width)>(), widthControls()); break;
    }

    for (int n = 0; n < length; ++n)
    {
        const float l = left[(size_t) n], r = right[(size_t) n];
        left[(size_t) n] = 0.5f * (l + r);
        right[(size_t) n] = 0.5f * (l - r);
    }
    Picture picture { PreviewSpectrum::bandLevels (left, (size_t) start, rate, points),
                      PreviewSpectrum::bandLevels (right, (size_t) start, rate, points) };
    PreviewSpectrum::relativeTo (reference, { &picture.center, &picture.sides });
    return picture;
}

std::vector<WidenerNode::Copy> WidenerNode::previewCopies() const
{
    std::vector<Copy> copies;
    if (modelParam->getIndex() == microPitchModel)
    {
        const auto m = microPitchControls();
        const double turn = 0.5 * juce::MathConstants<double>::pi * m.mix;   // as MicroPitch's own Mix
        copies = { { Copy::Kind::dry, 0.0, 0.0, std::cos (turn) },
                   { Copy::Kind::left, m.leftDelayMs, m.detuneCents, std::sin (turn) },
                   { Copy::Kind::right, m.rightDelayMs, -m.detuneCents, std::sin (turn) } };
        return copies;
    }

    const auto c = doubleControls ((WidenerDsp::Quality) juce::jlimit (0, 1, qualityParam->getIndex()));
    copies.push_back ({});
    const auto doubles = WidenerDsp::previewTakes (c, c.layout == WidenerDsp::Layout::center ? 12 : 20);
    for (size_t d = 0; d < doubles.size(); ++d)
        for (const auto& take : doubles[d])
            copies.push_back ({ doubles.size() == 2 && d == 0 ? Copy::Kind::left : Copy::Kind::right, take.ms, take.cents, take.gain });
    return copies;
}

int WidenerNode::latencyFor (int model, bool bypassed) const noexcept
{
    if ((bypassed && ! keepsLatencyWhenBypassed()) || model != doubleModel || qualityParam->getIndex() != (int) WidenerDsp::Quality::studio)
        return 0;
    return (int) std::lround (WidenerDsp::studioLatencySeconds * currentSampleRate);
}

void WidenerNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    activeModel = juce::jlimit (0, models - 1, modelParam->getIndex());
    runningBypassed = bypassParam->isOn();
    runningLatency = latencyFor (activeModel, runningBypassed);
    wantedLatency.store (runningLatency);
    setLatencySamples (runningLatency);
    bypassMix = runningBypassed ? 1.0f : 0.0f;
    fadingModel = -1;
    modelFade = 1.0f;
    dipping = false;
    dipGain = 1.0f;
    heardMid = heardSide = 0.0;
    heardSamples = 0;
    soundIsMono.store (false, std::memory_order_relaxed);
    updateControls();
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    dryDelay.prepare (keepsLatencyWhenBypassed() ? 2 : 0, (int) std::lround (WidenerDsp::studioLatencySeconds * currentSampleRate));
    modelBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    // Allocates their delay lines and designs the decorrelators, off the audio thread
    doubler.prepare (currentSampleRate);
    microPitch.prepare (currentSampleRate);
    spread.prepare (currentSampleRate);
    width.prepare (currentSampleRate);
}

void WidenerNode::releaseResources()
{
}

void WidenerNode::reset()
{
    updateControls();
    for (int m = 0; m < models; ++m)
        resetModel (m);
    dryDelay.reset();
}

void WidenerNode::resetModel (int model) noexcept
{
    switch (model)
    {
        case doubleModel:     doubler.reset(); break;
        case microPitchModel: microPitch.reset(); break;
        case spreadModel:     spread.reset(); break;
        default:              width.reset(); break;
    }
}

void WidenerNode::reportLatency()
{
    if (const int latency = wantedLatency.load(); latency != getLatencySamples())
        setLatencySamples (latency);
}

void WidenerNode::processModel (int model, float* left, float* right, bool monoInput, int length) noexcept
{
    switch (model)
    {
        case doubleModel:
            doubler.process (left, right, monoInput, length);
            break;

        case microPitchModel:
            microPitch.process (left, right, monoInput, length);
            break;

        case spreadModel:
            spread.process (left, right, monoInput, length);
            break;

        default:
            if (monoInput)
                std::copy (left, left + length, right);   // a mono input has no width to change
            else
                width.process (left, right, length);
            break;
    }
}

/** The model, or while the model is being switched, a crossfade from the old one to the new. 'length' is no
    longer than the buffers prepared. */
void WidenerNode::processEffect (juce::AudioBuffer<float>& buffer, int start, int length, bool monoInput)
{
    auto* left = buffer.getWritePointer (0, start);
    auto* right = buffer.getWritePointer (1, start);

    if (fadingModel < 0)
    {
        processModel (activeModel, left, right, monoInput, length);
        return;
    }

    modelBuffer.copyFrom (0, 0, buffer, 0, start, length);
    modelBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);
    processModel (fadingModel, modelBuffer.getWritePointer (0), modelBuffer.getWritePointer (1), monoInput, length);
    processModel (activeModel, left, right, monoInput, length);

    const float step = (float) (1.0 / (0.02 * currentSampleRate));
    float fade = modelFade;
    const auto* oldLeft = modelBuffer.getReadPointer (0);
    const auto* oldRight = modelBuffer.getReadPointer (1);
    for (int n = 0; n < length; ++n)
    {
        fade = juce::jmin (1.0f, fade + step);
        const float in = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * fade);
        left[n] = oldLeft[n] + in * (left[n] - oldLeft[n]);
        right[n] = oldRight[n] + in * (right[n] - oldRight[n]);
    }
    modelFade = fade;
    if (modelFade >= 1.0f)
        fadingModel = -1;
}

/** Every quarter second or so of sound, notes whether its two sides are the same, to within 50 dB. */
void WidenerNode::watchForMono (const juce::AudioBuffer<float>& buffer, bool monoInput) noexcept
{
    if (monoInput)
    {
        soundIsMono.store (false, std::memory_order_relaxed);   // the input itself is what's mono
        return;
    }

    const int length = buffer.getNumSamples();
    const float* left = buffer.getReadPointer (0);
    const float* right = buffer.getReadPointer (1);
    float mid = 0.0f, side = 0.0f;
    for (int n = 0; n < length; ++n)
    {
        const float m = 0.5f * (left[n] + right[n]), s = 0.5f * (left[n] - right[n]);
        mid += m * m;
        side += s * s;
    }
    if (mid + side < 1.0e-7f * (float) length)   // under -70 dBFS: too quiet to tell
        return;

    heardMid += mid;
    heardSide += side;
    heardSamples += length;
    if (heardSamples >= (int) (0.25 * currentSampleRate))
    {
        soundIsMono.store (heardSide < 1.0e-5 * heardMid, std::memory_order_relaxed);
        heardMid = heardSide = 0.0;
        heardSamples = 0;
    }
}

void WidenerNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

    const bool monoInput = getTotalNumInputChannels() == 1;
    replaceNonFiniteSamples (buffer, monoInput ? 1 : 2);
    const int model = juce::jlimit (0, models - 1, modelParam->getIndex());
    const bool bypassed = bypassParam->isOn();
    if (model == widthModel)
        watchForMono (buffer, monoInput);

    // A switch that changes the latency (to or from Studio, or bypassing it) dips to silence, and the new
    // setting starts afresh with its latency reported. Until then, the running one carries on.
    if (! dipping && latencyFor (model, bypassed) != runningLatency)
        dipping = true;

    updateControls();

    // Otherwise a new model starts from clean state and fades in over the old one, and the bypass fades
    if (! dipping)
    {
        if (model != activeModel)
        {
            fadingModel = activeModel;
            activeModel = model;
            modelFade = 0.0f;
            resetModel (model);
        }
        runningBypassed = bypassed;
    }

    const float bypassStep = (float) (1.0 / (0.015 * currentSampleRate));
    const float dipStep = (float) (1.0 / (0.005 * currentSampleRate));
    const float bypassTarget = runningBypassed ? 1.0f : 0.0f;

    // In pieces no longer than the copies prepared, so nothing is allocated here
    const int chunk = dryBuffer.getNumSamples();
    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);

        // With latency to keep, it runs on while bypassed, so it's ready when switched back on
        const bool keepsLatency = keepsLatencyWhenBypassed(), runsOn = keepsLatency && runningLatency > 0;
        if (keepsLatency)
        {
            const float* in[] = { buffer.getReadPointer (0, start), buffer.getReadPointer (monoInput ? 0 : 1, start) };
            dryDelay.process (in, dryBuffer.getArrayOfWritePointers(), 2, length, runningLatency);
        }

        if (bypassMix >= 1.0f && runningBypassed && ! runsOn)
        {
            // Bypassed and faded out: the input passes through (to both sides, from a mono input)
            if (monoInput)
                buffer.copyFrom (1, start, buffer, 0, start, length);
            fadingModel = -1;
        }
        else
        {
            // Switched back on: from clean state, rather than what was left when it was switched off
            if (bypassMix >= 1.0f && ! runsOn)
                resetModel (activeModel);

            const bool fading = bypassMix > 0.0f || runningBypassed;
            const bool isOff = bypassMix >= 1.0f && runningBypassed;
            if (fading && ! keepsLatency)
            {
                dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
                dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);
            }

            processEffect (buffer, start, length, monoInput);

            if (isOff)
            {
                for (int ch = 0; ch < 2; ++ch)
                    buffer.copyFrom (ch, start, dryBuffer, ch, 0, length);   // exactly
            }
            else if (fading)
            {
                float mix = bypassMix;
                for (int n = 0; n < length; ++n)
                {
                    mix = bypassTarget > mix ? juce::jmin (bypassTarget, mix + bypassStep) : juce::jmax (bypassTarget, mix - bypassStep);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        auto* out = buffer.getWritePointer (ch, start);
                        out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
                    }
                }
                bypassMix = mix;
            }
        }

        // The dip, down while switching and back up after
        if (dipping || dipGain < 1.0f)
        {
            float gain = dipGain;
            for (int n = 0; n < length; ++n)
            {
                gain = dipping ? juce::jmax (0.0f, gain - dipStep) : juce::jmin (1.0f, gain + dipStep);
                for (int ch = 0; ch < 2; ++ch)
                    buffer.getWritePointer (ch, start)[n] *= gain;
            }
            dipGain = gain;

            if (dipping && dipGain <= 0.0f)
            {
                // Silent: switch to the new setting, from clean state, with its latency
                activeModel = model;
                fadingModel = -1;
                runningBypassed = bypassed;
                bypassMix = bypassed ? 1.0f : 0.0f;
                runningLatency = latencyFor (model, bypassed);
                updateControls();
                resetModel (activeModel);
                dipping = false;
                wantedLatency.store (runningLatency);
                latencyChanged.notify();
            }
        }
    }
}

bool WidenerNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void WidenerNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Widener";
    description.uniqueId = 0x5744454e; // "WDEN"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void WidenerNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("WIDENER_SETTINGS");
    xml.setAttribute ("model", modelNames[modelParam->getIndex()]);
    xml.setAttribute ("source", sourceNames[sourceParam->getIndex()]);
    xml.setAttribute ("layout", layoutNames[layoutParam->getIndex()]);
    xml.setAttribute ("quality", qualityNames[qualityParam->getIndex()]);
    for (auto* p : continuousParameters())
        xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : { guardParam, bypassParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void WidenerNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("WIDENER_SETTINGS"))
        return;

    const auto defaultOf = [] (InternalParameter* p) { return p->getRange().convertFrom0to1 (p->getDefaultValue()); };
    const auto choice = [&] (InternalParameter* p, const juce::StringArray& names, const juce::String& attribute)
    {
        const int index = names.indexOf (xml->getStringAttribute (attribute));
        p->set (index >= 0 ? (float) index : defaultOf (p));
    };
    choice (modelParam, modelNames, "model");
    choice (sourceParam, sourceNames, "source");
    choice (layoutParam, layoutNames, "layout");
    choice (qualityParam, qualityNames, "quality");

    for (auto* p : continuousParameters())
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) defaultOf (p)));
    for (auto* p : { guardParam, bypassParam })
        p->set (xml->getBoolAttribute (p->getParameterID(), defaultOf (p) >= 0.5f) ? 1.0f : 0.0f);
}

std::vector<InternalParameter*> WidenerNode::continuousParameters() const
{
    return { tightnessParam, levelParam, monoFoldParam, doubleBassMonoParam, detuneParam, leftDelayParam, rightDelayParam,
             microMixParam, microBassMonoParam, amountParam, spreadBassMonoParam, widthParam, widthBassMonoParam };
}
