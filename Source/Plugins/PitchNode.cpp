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

#include "PitchNode.h"
#include "FiniteInput.h"

namespace
{
    // The configurations a switch moves between: the model with its quality or engine, and the latency (Live,
    // Classic and Chords; Classic has no 5 ms); and bypassed, the input straight through with no latency
    enum Config { shiftLive = 0, shiftHigh = 1, bendClassic = 2, bendChords = 3, shiftLiveShort = 4, bendChordsShort = 5,
                  shiftLiveBass = 6, bendClassicBass = 7, bendChordsBass = 8, octaveDivider = 9,
                  numConfigs = 10, passThrough = numConfigs };

    bool isBend (int config) noexcept
    {
        return config == bendClassic || config == bendChords || config == bendChordsShort || config == bendClassicBass || config == bendChordsBass;
    }

    bool isShift (int config) noexcept
    {
        return config == shiftLive || config == shiftHigh || config == shiftLiveShort || config == shiftLiveBass;
    }

    bool isClassic (int config) noexcept { return config == bendClassic || config == bendClassicBass; }

    PitchDsp::LowDelayShifter::Delay delayOf (int config) noexcept
    {
        using Delay = PitchDsp::LowDelayShifter::Delay;
        if (config == shiftLiveShort || config == bendChordsShort) return Delay::short5;
        if (config == shiftLiveBass || config == bendClassicBass || config == bendChordsBass) return Delay::long20;
        return Delay::long10;
    }

    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    std::unique_ptr<InternalParameter> makeSeconds (const juce::String& id, const juce::String& name, float maxSeconds, float centre, float defaultSeconds)
    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v)
        {
            return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            const double v = t.getDoubleValue();
            return (float) (t.endsWith ("ms") ? v / 1000.0 : v);
        };
        juce::NormalisableRange<float> range (0.0f, maxSeconds, 0.001f);
        range.setSkewForCentre (centre);
        return std::make_unique<InternalParameter> (id, name, range, defaultSeconds, options);
    }

    juce::StringArray settingNames()
    {
        juce::StringArray names;
        for (const auto& s : PitchDsp::Bend::settings())
            names.add (s.name);
        return names;
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> PitchNode::makeFactoryPresets()
{
    return {
        { "Octave Down",     { { "model", "Shift" }, { "semitones", -12.0 }, { "blend", 50.0 } } },
        { "Octave Up",       { { "model", "Shift" }, { "semitones", 12.0 }, { "blend", 50.0 } } },
        { "Fifth Up",        { { "model", "Shift" }, { "semitones", 7.0 }, { "blend", 50.0 } } },
        { "Half Step Down",  { { "model", "Shift" }, { "semitones", -1.0 } } },
        { "Whole Step Down", { { "model", "Shift" }, { "semitones", -2.0 } } },
        { "Dive Bomb",       { { "model", "Bend" }, { "setting", "Dive Bomb" } } },
        { "Octave Up Bend",  { { "model", "Bend" }, { "setting", "1 Oct Up" } } },
        { "Harmony Bend",    { { "model", "Bend" }, { "setting", "2nd to 3rd Up" } } },
        { "Sub Octave",      { { "model", "Octave" }, { "direct", 100.0 }, { "oct1", 70.0 } } },
        { "Deep Octaves",    { { "model", "Octave" }, { "direct", 80.0 }, { "oct1", 70.0 }, { "oct2", 50.0 } } },
        { "Bass Octave",     { { "model", "Octave" }, { "range", "Bass" }, { "direct", 100.0 }, { "oct1", 60.0 } } },
    };
}

PitchNode::PitchNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                           .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true))
{
    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "Shift", "Bend", "Octave" }, 0));

    {
        InternalParameter::Options options;
        options.label = "st";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " st"; };
        options.textToValue = [] (const juce::String& text) { return (float) text.trim().getIntValue(); };
        semitonesParam = add (std::make_unique<InternalParameter> ("semitones", "Semitones", juce::NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "cents";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " cents"; };
        options.textToValue = [] (const juce::String& text) { return text.trim().getFloatValue(); };
        centsParam = add (std::make_unique<InternalParameter> ("cents", "Cents", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, options));
    }
    qualityParam = add (InternalParameter::makeChoice ("quality", "Best Quality", { "Off", "On" }, 0));
    delayParam = add (InternalParameter::makeChoice ("delay", "Quality", { "Medium (5 ms latency)", "High (10 ms latency)", "Very High (20 ms latency)" }, 2));   // "delay": saved presets

    settingParam = add (InternalParameter::makeChoice ("setting", "Setting", settingNames(), 1));
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        treadleParam = add (std::make_unique<InternalParameter> ("treadle", "Pedal", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, options));
    }
    engineParam = add (InternalParameter::makeChoice ("engine", "Engine", { "Classic", "Chords" }, 0));
    momentaryParam = add (InternalParameter::makeBool ("momentary", "Momentary", false));
    engageParam = add (InternalParameter::makeBool ("engage", "Engage", false));
    riseParam = add (makeSeconds ("rise", "Rise", 2.0f, 0.3f, 0.1f));
    fallParam = add (makeSeconds ("fall", "Fall", 2.0f, 0.3f, 0.3f));

    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // After Bypass, so the parameters before it keep their places
    blendParam = add (makePercent ("blend", "Blend", 100.0f));
    directParam = add (makePercent ("direct", "Direct", 100.0f));
    oct1Param = add (makePercent ("oct1", "Oct 1", 70.0f));
    oct2Param = add (makePercent ("oct2", "Oct 2", 0.0f));
    rangeParam = add (InternalParameter::makeChoice ("range", "Range", { "Guitar", "Bass" }, 0));

    runningConfig = configuration();
    setLatencySamples (latencyFor (runningConfig));

    presets.attach (*this);
}

PitchNode::~PitchNode()
{
    cancelPendingUpdate();
}

InternalParameter* PitchNode::add (std::unique_ptr<InternalParameter> p)
{
    auto* raw = p.get();
    parameters.push_back (raw);
    addHostedParameter (std::move (p));
    return raw;
}

InternalParameter& PitchNode::parameter (const juce::String& id) const
{
    for (auto* p : parameters)
        if (p->getParameterID() == id)
            return *p;

    jassertfalse;
    return *parameters.front();
}

//==============================================================================
int PitchNode::configuration() const noexcept
{
    if (bypassParam->isOn())
        return passThrough;
    const int latency = delayParam->getIndex();   // 5, 10 or 20 ms
    if (getModel() == Model::octave)
        return octaveDivider;
    if (getModel() == Model::shift)
        return qualityParam->getIndex() == 1 ? shiftHigh : latency == 0 ? shiftLiveShort : latency == 1 ? shiftLive : shiftLiveBass;
    if (engineParam->getIndex() == 0)
        return latency == 2 ? bendClassicBass : bendClassic;
    return latency == 0 ? bendChordsShort : latency == 1 ? bendChords : bendChordsBass;
}

int PitchNode::latencyFor (int config) const noexcept
{
    // From the engines once they're prepared; before that, at 48 kHz, as they'd work it out
    if (prepared)
    {
        switch (config)
        {
            case shiftLive:
            case shiftLiveShort:
            case shiftLiveBass:   return shift.latencySamples (PitchDsp::Shift::Quality::live, delayOf (config));
            case shiftHigh:       return shift.latencySamples (PitchDsp::Shift::Quality::high, delayOf (config));
            case bendClassic:
            case bendClassicBass: return bend.latencySamples (PitchDsp::Bend::Engine::classic, delayOf (config));
            case bendChords:
            case bendChordsShort:
            case bendChordsBass:  return bend.latencySamples (PitchDsp::Bend::Engine::chords, delayOf (config));
            default: break;
        }
    }

    switch (config)
    {
        case shiftLive:       return 512;
        case shiftLiveShort:  return 256;
        case shiftHigh:       return 9600;
        case bendClassic:     return 480;
        case bendChords:      return 512;
        case bendChordsShort: return 256;
        case shiftLiveBass:   return 1024;
        case bendClassicBass: return 960;
        case bendChordsBass:  return 1024;
        default: break;   // the octave divider: none
    }
    return 0;
}

void PitchNode::updateControls()
{
    const double total = semitonesParam->get() + centsParam->get() / 100.0;
    shift.setShift (total, 0.0);
    bend.setSetting (settingParam->getIndex());
    bend.setTreadle (treadleParam->get() / 100.0);
    if (runningConfig != passThrough)   // bypassed, the engines stay as they were until it's switched on
    {
        shift.setQuality (runningConfig == shiftHigh ? PitchDsp::Shift::Quality::high : PitchDsp::Shift::Quality::live);
        shift.setDelay (delayOf (runningConfig));
        bend.setEngine (isClassic (runningConfig) ? PitchDsp::Bend::Engine::classic : PitchDsp::Bend::Engine::chords);
        bend.setDelay (delayOf (runningConfig));
    }
    bend.setMomentary (momentaryParam->isOn());
    bend.setMomentaryOn (engageParam->isOn());
    bend.setRiseFall (riseParam->get(), fallParam->get());
    bend.setBlend (blendParam->get() / 100.0);
    octave.setLevels (directParam->get() / 100.0, oct1Param->get() / 100.0, oct2Param->get() / 100.0);
    octave.setRange (rangeParam->getIndex() == 1 ? PitchDsp::OctaveDivider::Range::bass : PitchDsp::OctaveDivider::Range::guitar);
}

void PitchNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock = juce::jmax (1, samplesPerBlock);
    channelsInUse = juce::jmax (1, juce::jmin (getMainBusNumInputChannels(), getMainBusNumOutputChannels()));

    shift.prepare (currentSampleRate, channelsInUse, maxBlock);
    bend.prepare (currentSampleRate, channelsInUse, maxBlock);
    octave.prepare (currentSampleRate, channelsInUse);
    matchMain.prepare (currentSampleRate);
    matchKey.prepare (currentSampleRate);
    matchMono.assign ((size_t) maxBlock, 0.0f);
    prepared = true;

    runningConfig = configuration();
    updateControls();
    resetEngine (runningConfig);
    switching = false;
    switchGain = 1.0f;
    bypassMix = runningConfig == passThrough ? 1.0f : 0.0f;
    silentWarmup = runningConfig != passThrough;    // starting from silence, rather than on the unshifted input
    shiftDry = blendDry();
    shiftWet = blendWet();

    int longest = 0;
    for (int c = 0; c < numConfigs; ++c)
        longest = juce::jmax (longest, latencyFor (c));
    const int ringSize = juce::nextPowerOfTwo (longest + maxBlock + 1);
    dryRing.assign ((size_t) channelsInUse, std::vector<float> ((size_t) ringSize, 0.0f));
    dryMask = ringSize - 1;
    dryWrite = 0;
    scratch.setSize (channelsInUse, maxBlock);
    partPointers.assign ((size_t) juce::jmax (channelsInUse, getTotalNumOutputChannels()), nullptr);

    const int latency = latencyFor (runningConfig);
    wantedLatency.store (latency);
    setLatencySamples (latency);
}

void PitchNode::releaseResources()
{
}

void PitchNode::reset()
{
    // And the dry voice's delay, or it plays what came before the reset as the engine warms up
    for (auto& ring : dryRing)
        std::fill (ring.begin(), ring.end(), 0.0f);

    resetEngine (runningConfig);
    silentWarmup = runningConfig != passThrough;
}

void PitchNode::resetEngine (int config)
{
    if (! prepared)
        return;

    warmup = 0;
    if (config == passThrough)
        return;

    if (config == octaveDivider)
        octave.reset();
    else if (isBend (config))
        bend.reset();
    else
        shift.reset();

    warmup = latencyFor (config) + 64;
}

// Equal power between the dry and the shifted voice (two pitches, so their powers add); exact at the ends
float PitchNode::blendDry() const noexcept
{
    const float b = blendParam->get() / 100.0f;
    return b >= 1.0f ? 0.0f : b <= 0.0f ? 1.0f : std::cos (0.5f * juce::MathConstants<float>::pi * b);
}

float PitchNode::blendWet() const noexcept
{
    const float b = blendParam->get() / 100.0f;
    return b >= 1.0f ? 1.0f : b <= 0.0f ? 0.0f : std::sin (0.5f * juce::MathConstants<float>::pi * b);
}

void PitchNode::processEngine (int config, float* const* data, int numChannels, int numSamples)
{
    if (config == octaveDivider)
    {
        octave.process (data, data, numChannels, numSamples);
    }
    else if (isBend (config))
    {
        bend.process (data, data, numChannels, numSamples);
        shownSemitones.store (bend.currentSemitones(), std::memory_order_relaxed);
        shownPosition.store (bend.currentPosition(), std::memory_order_relaxed);
    }
    else
    {
        shift.process (data, data, numChannels, numSamples);
    }
}

//==============================================================================
void PitchNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), channelsInUse);
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0)
        return;

    replaceNonFiniteSamples (buffer, numChannels);
    feedMatch (buffer, numChannels, numSamples);

    // A switch of quality, engine, model or bypass starts with a dip
    if (configuration() != runningConfig && ! switching)
        switching = true;

    updateControls();

    const float fadeStep = (float) (1.0 / (0.015 * currentSampleRate));
    const float dipStep = (float) (1.0 / (0.005 * currentSampleRate));
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int length = juce::jmin (maxBlock, numSamples - start);
        const int latency = latencyFor (runningConfig);

        // The input into the ring, before it's processed in place
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& ring = dryRing[(size_t) ch];
            const auto* in = data[ch] + start;
            for (int n = 0; n < length; ++n)
                ring[(size_t) ((dryWrite + n) & dryMask)] = in[n];
        }

        const bool passing = runningConfig == passThrough;
        if (! passing)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                partPointers[(size_t) ch] = data[ch] + start;
            processEngine (runningConfig, partPointers.data(), numChannels, length);
        }

        // Blend on Shift: the dry, delayed by the latency, under the shifted (Bend's own is in the engine)
        const bool blending = ! passing && isShift (runningConfig);
        const float dryTarget = blendDry(), wetTarget = blendWet();
        const float blendStep = dipStep;

        float mix = bypassMix, gain = switchGain;
        for (int n = 0; n < length; ++n)
        {
            // Until a reset engine has warmed up (its latency), its output isn't used: after a switch between
            // engines the output stays silent, otherwise the delayed input stands in
            const bool warming = warmup > 0;
            if (warming)
                --warmup;
            else
                silentWarmup = false;

            const float mixTarget = (passing || (warming && ! silentWarmup)) ? 1.0f : 0.0f;
            mix = mixTarget > mix ? juce::jmin (mixTarget, mix + fadeStep) : juce::jmax (mixTarget, mix - fadeStep);
            const bool silent = switching || (warming && silentWarmup);
            gain = silent ? juce::jmax (0.0f, gain - dipStep) : juce::jmin (1.0f, gain + dipStep);
            const int64_t read = dryWrite + n - latency;

            shiftDry = dryTarget > shiftDry ? juce::jmin (dryTarget, shiftDry + blendStep) : juce::jmax (dryTarget, shiftDry - blendStep);
            shiftWet = wetTarget > shiftWet ? juce::jmin (wetTarget, shiftWet + blendStep) : juce::jmax (wetTarget, shiftWet - blendStep);
            const bool blended = blending && (shiftDry > 0.0f || shiftWet < 1.0f);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float dry = dryRing[(size_t) ch][(size_t) (read & dryMask)];
                auto& out = data[ch][start + n];
                if (blended)
                    out = shiftWet * out + shiftDry * dry;
                if (passing || mix >= 1.0f)
                    out = gain >= 1.0f ? dry : gain * dry;
                else
                    out = gain * (out + mix * (dry - out));
            }
        }
        bypassMix = mix;
        switchGain = gain;
        dryWrite += length;

        // Dipped to silence: the new configuration starts afresh and its latency is reported. Between engines
        // it's silent until it has warmed up; to or from bypass the input stands in, straight through, or
        // delayed by the new latency while the engine warms up (the ring has it), so only the dip is heard
        if (switching && switchGain <= 0.0f)
        {
            const bool fromBypass = runningConfig == passThrough;
            runningConfig = configuration();
            updateControls();
            resetEngine (runningConfig);
            const bool viaBypass = fromBypass || runningConfig == passThrough;
            silentWarmup = ! viaBypass;
            if (viaBypass)
                bypassMix = 1.0f;
            switching = false;
            const int newLatency = latencyFor (runningConfig);
            if (newLatency != wantedLatency.load())
            {
                wantedLatency.store (newLatency);
                triggerAsyncUpdate();
            }
        }
    }
}

//==============================================================================
void PitchNode::startMatch()
{
    matchStopRequested = false;
    matchStartRequested = true;
    lastMatch = {};
    lastMatch.state = MatchStatus::State::listening;
}

void PitchNode::stopMatch()
{
    if (matchRunning.load() || matchStartRequested.load())
        matchStopRequested = true;
}

void PitchNode::feedMatch (const juce::AudioBuffer<float>& buffer, int numChannels, int numSamples)
{
    // A finished match's result is the message thread's until it has read it: a new one waits
    if (matchFinished.load (std::memory_order_acquire))
        return;

    if (matchStartRequested.exchange (false))
    {
        matchMain.reset();
        matchKey.reset();
        keyHeard = false;
        matchSamples = 0;
        matchRunning = true;
    }

    if (! matchRunning.load())
        return;

    // The sidechain, when it's there
    int keyOffset = -1, keyChannels = 0;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            keyOffset = getChannelIndexInProcessBlockBuffer (true, 1, 0);
            keyChannels = juce::jmin (bus->getNumberOfChannels(), buffer.getNumChannels() - keyOffset);
        }

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int length = juce::jmin (maxBlock, numSamples - start);

        for (int n = 0; n < length; ++n)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch) sum += buffer.getSample (ch, start + n);
            matchMono[(size_t) n] = sum / (float) numChannels;
        }
        matchMain.push (matchMono.data(), length);

        if (keyChannels > 0)
        {
            for (int n = 0; n < length; ++n)
            {
                float sum = 0.0f;
                for (int ch = 0; ch < keyChannels; ++ch) sum += buffer.getSample (keyOffset + ch, start + n);
                matchMono[(size_t) n] = std::isfinite (sum) ? sum / (float) keyChannels : 0.0f;
                keyHeard = keyHeard || matchMono[(size_t) n] != 0.0f;
            }
            matchKey.push (matchMono.data(), length);
        }
    }

    matchSamples += numSamples;
    const double seconds = (double) matchSamples.load() / currentSampleRate;
    if (seconds >= matchSeconds || matchStopRequested.load())
        finishMatch();
}

void PitchNode::finishMatch()
{
    mainResult = matchMain.result();
    keyResult = matchKey.result();
    resultFromKey = keyHeard;
    matchRunning = false;
    matchStopRequested = false;
    matchFinished = true;
    triggerAsyncUpdate();
}

PitchNode::MatchStatus PitchNode::getMatchStatus() const
{
    auto status = lastMatch;
    if (matchRunning.load() || matchStartRequested.load())
    {
        status.state = MatchStatus::State::listening;
        status.seconds = (double) matchSamples.load() / currentSampleRate;
    }
    return status;
}

void PitchNode::handleAsyncUpdate()
{
    if (const int latency = wantedLatency.load(); latency != getLatencySamples())
        setLatencySamples (latency);

    if (matchFinished.load (std::memory_order_acquire))
    {
        // Read before matchFinished is cleared, which lets the audio thread start another
        const auto r = resultFromKey ? keyResult : mainResult;
        const bool fromKey = resultFromKey;
        const auto samples = matchSamples.load();
        matchFinished.store (false, std::memory_order_release);

        // Match pressed again meanwhile: that one's the answer wanted
        if (matchStartRequested.load())
            return;

        lastMatch.fromKey = fromKey;
        lastMatch.cents = r.cents;
        lastMatch.confidence = r.confidence;
        lastMatch.seconds = (double) samples / currentSampleRate;

        // Enough heard, and a clear answer: Cents set so the main input matches
        if (lastMatch.seconds >= minimumMatchSeconds && r.frames >= 20 && r.confidence >= minimumConfidence)
        {
            lastMatch.state = MatchStatus::State::applied;
            const double cents = fromKey ? r.cents : -r.cents;
            centsParam->beginChangeGesture();
            centsParam->set ((float) (std::round (cents * 10.0) / 10.0));
            centsParam->endChangeGesture();
        }
        else
        {
            lastMatch.state = MatchStatus::State::refused;
        }
    }
}

//==============================================================================
bool PitchNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet || inSet.size() <= 0 || inSet.size() > 8)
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

void PitchNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Pitch";
    description.uniqueId = 0x50544348; // "PTCH"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void PitchNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("PITCH_SETTINGS");
    for (auto* p : parameters)
        if (p != engageParam)     // a footswitch held when the preset was saved isn't held when it opens
            xml.setAttribute (p->getParameterID(), (double) p->get());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void PitchNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("PITCH_SETTINGS"))
        {
            for (auto* p : parameters)
            {
                const auto id = p->getParameterID();
                const auto fallback = p->getRange().convertFrom0to1 (p->getDefaultValue());
                p->set ((float) xml->getDoubleAttribute (id, (double) fallback));
            }
        }
    }
}
