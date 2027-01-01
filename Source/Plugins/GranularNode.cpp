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

#include "GranularNode.h"
#include "TremoloDsp.h"

const juce::StringArray GranularNode::modeNames { "Loops", "Texture", "Slicer", "Trails", "Drone", "Stutter" };
const juce::StringArray GranularNode::reverbNames { "Room", "Hall", "Cloud" };

namespace
{
juce::String timeText (double seconds)
{
    if (seconds < 1.0)
        return juce::String (juce::roundToInt (seconds * 1000.0)) + " ms";
    return juce::String (seconds, 2) + " s";
}

juce::StringArray divisionNames()
{
    juce::StringArray names;
    for (const auto& d : TremoloDsp::syncDivisions())
        names.add (d.name);
    return names;
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (v)) + "%"; }
} // namespace

//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> GranularNode::makeFactoryPresets()
{
    return {
        { "Phrase Repeater",  { { "density", 0.0 }, { "repeats", 20.0 }, { "double", false }, { "division", "1/2" } } },
        { "Low Loops",        { { "density", 43.0 }, { "repeats", 40.0 }, { "half", true }, { "double", false }, { "reverb", 25.0 } } },
        { "Music Box",        { { "division", "1/8." }, { "density", 100.0 }, { "repeats", 60.0 }, { "envelope", 85.0 }, { "half", true }, { "quad", true }, { "reverb", 35.0 } } },
        { "Gliding Loops",    { { "density", 29.0 }, { "repeats", 50.0 }, { "slide", 35.0 }, { "reverb", 30.0 } } },
        { "Backwards Loops",  { { "density", 29.0 }, { "repeats", 33.0 }, { "reverse", true }, { "reverb", 25.0 } } },
        { "Fine Grains",      { { "mode", "Texture" }, { "sync", false }, { "time", 90.0 }, { "density", 35.0 }, { "repeats", 40.0 } } },
        { "Soft Wash",        { { "mode", "Texture" }, { "sync", false }, { "time", 350.0 }, { "density", 80.0 }, { "repeats", 65.0 }, { "double", false },
                                { "reverb", 35.0 }, { "reverbType", "Cloud" } } },
        { "Shimmering Wash",  { { "mode", "Texture" }, { "sync", false }, { "time", 400.0 }, { "density", 80.0 }, { "repeats", 70.0 }, { "reverb", 40.0 }, { "reverbType", "Cloud" } } },
        { "Dark Undertow",    { { "mode", "Texture" }, { "sync", false }, { "time", 600.0 }, { "density", 80.0 }, { "repeats", 70.0 }, { "half", true }, { "double", false },
                                { "reverse", true }, { "filter", 1800.0 }, { "reverb", 40.0 }, { "reverbType", "Cloud" } } },
        { "Warbled Memory",   { { "mode", "Texture" }, { "sync", false }, { "time", 500.0 }, { "density", 65.0 }, { "repeats", 60.0 }, { "double", false },
                                { "filter", 2500.0 }, { "rate", 0.7 }, { "depth", 60.0 }, { "reverb", 25.0 } } },
        { "Eight Steps",      { { "mode", "Slicer" }, { "division", "1/8" }, { "density", 43.0 }, { "repeats", 20.0 }, { "double", false }, { "envelope", 60.0 }, { "reverb", 15.0 } } },
        { "Note Runs",        { { "mode", "Slicer" }, { "division", "1/16" }, { "density", 43.0 }, { "repeats", 27.0 }, { "perNote", true }, { "envelope", 80.0 }, { "reverb", 30.0 } } },
        { "Trailing Echoes",  { { "mode", "Trails" }, { "division", "1/8" }, { "density", 43.0 }, { "repeats", 20.0 }, { "double", false }, { "reverb", 25.0 } } },
        { "Rising Flurry",    { { "mode", "Trails" }, { "division", "1/16" }, { "density", 57.0 }, { "repeats", 13.0 }, { "quad", true }, { "envelope", 75.0 }, { "reverb", 40.0 } } },
        { "Still Water",      { { "mode", "Drone" }, { "division", "1/2" }, { "density", 25.0 }, { "repeats", 65.0 }, { "double", false }, { "reverb", 40.0 } } },
        { "Deep Current",     { { "mode", "Drone" }, { "division", "1/2" }, { "density", 70.0 }, { "repeats", 80.0 }, { "half", true }, { "double", false }, { "filter", 1500.0 },
                                { "rate", 0.3 }, { "depth", 40.0 }, { "reverb", 50.0 }, { "reverbType", "Cloud" } } },
        { "Skipping Disc",    { { "mode", "Stutter" }, { "density", 15.0 }, { "repeats", 40.0 }, { "double", false }, { "mix", 60.0 } } },
        { "Shattered",        { { "mode", "Stutter" }, { "density", 85.0 }, { "repeats", 75.0 }, { "half", true }, { "muteDry", false }, { "crush", 45.0 }, { "reverb", 25.0 } } },
    };
}

GranularNode::GranularNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    using namespace GranularDsp;
    const Controls defaults;

    modeParam = add (InternalParameter::makeChoice ("mode", "Mode", modeNames, defaults.mode));
    {
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return timeText (v / 1000.0); };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            const double v = t.getDoubleValue();
            return (float) (t.endsWith ("s") && ! t.endsWith ("ms") ? v * 1000.0 : v);
        };
        juce::NormalisableRange<float> range ((float) (minSeconds * 1000.0), (float) (maxSeconds * 1000.0), 1.0f);
        range.setSkewForCentre (400.0f);
        timeParam = add (std::make_unique<InternalParameter> ("time", "Time", range, (float) (defaults.timeSeconds * 1000.0), options));
    }
    syncParam = add (InternalParameter::makeBool ("sync", "Sync", true));
    divisionParam = add (InternalParameter::makeChoice ("division", "Division", divisionNames(), defaultDivision));

    // Typed as they read: "3 loops", "40/s", "4x", "2.5 s"
    densityParam = addPercent ("density", "Density", 0.43, [this] (float v) { return densityText (v); }, [this] (const juce::String& text)
    {
        const double v = text.getDoubleValue();
        if (text.contains ("%"))
            return (float) v;
        if (modeParam->getIndex() == loops)
            return (float) (100.0 * (v - 1.0) / (maxLoops - 1));
        if (modeParam->getIndex() == slicer)
            return (float) (100.0 * (v - minSteps) / (maxSteps - minSteps));
        if (modeParam->getIndex() == trails)
            return (float) (100.0 * (v - 1.0) / (maxTrailNotes - 1));
        if (modeParam->getIndex() != texture)
            return (float) v;
        return (float) (100.0 * std::log (juce::jmax (1.0, v * grainSeconds (getSyncedSeconds()))) / std::log (maxOverlap));
    });
    repeatsParam = addPercent ("repeats", "Repeats", defaults.repeats, [this] (float v) { return repeatsText (v); }, [this] (const juce::String& text)
    {
        const double v = text.getDoubleValue();
        if (text.contains ("%"))
            return (float) v;
        if (repeatsAreCounted())
            return (float) (100.0 * (v - minRepeats) / (maxRepeats - minRepeats));
        if (modeParam->getIndex() == stutter)
            return (float) v;
        return (float) (100.0 * std::log (juce::jmax (minWashSeconds, v) / minWashSeconds) / std::log (maxWashSeconds / minWashSeconds));
    });
    // Either way from the middle: a slow attack, or plucked
    envelopeParam = addPercent ("envelope", "Envelope", defaults.envelope,
        [] (float v)
        {
            const int lean = juce::roundToInt (2.0f * v - 100.0f);
            return lean == 0 ? juce::String ("Even") : (lean < 0 ? "Swell " : "Pluck ") + juce::String (std::abs (lean));
        },
        [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            const float v = std::abs (t.retainCharacters ("0123456789.").getFloatValue());
            return t.startsWith ("e") ? 50.0f : 50.0f + 0.5f * (t.startsWith ("s") ? -v : v);
        });
    slideParam = addPercent ("slide", "Slide", 0.0, [] (float v) { return v < 0.05f ? juce::String ("Off") : percentText (v); });

    const std::array<std::pair<const char*, const char*>, 4> speeds { { { "half", "Half Speed" }, { "normal", "Normal Speed" },
                                                                        { "double", "Double Speed" }, { "quad", "Quad Speed" } } };
    for (size_t i = 0; i < speeds.size(); ++i)
        speedParams[i] = add (InternalParameter::makeBool (speeds[i].first, speeds[i].second, (defaults.speeds & (1 << i)) != 0));

    perNoteParam = add (InternalParameter::makeBool ("perNote", "Per Note", defaults.perNote));
    muteDryParam = add (InternalParameter::makeBool ("muteDry", "Mute Dry", defaults.muteDry));
    {
        InternalParameter::Options options;
        options.isDiscrete = true;
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)); };
        orderParam = add (std::make_unique<InternalParameter> ("order", "Order", juce::NormalisableRange<float> (1.0f, (float) maxOrders, 1.0f), (float) defaults.order, options));
    }
    reverseParam = add (InternalParameter::makeBool ("reverse", "Reverse", false));
    holdParam = add (InternalParameter::makeBool ("hold", "Hold", false));

    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v)
        {
            if (v >= (float) maxFilterHz - 0.5f)
                return juce::String ("Off");
            return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000.0f, 1) + " kHz";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            if (t == "off")
                return (float) maxFilterHz;
            return t.contains ("k") || t.getFloatValue() < 50.0f ? t.getFloatValue() * 1000.0f : t.getFloatValue();
        };
        juce::NormalisableRange<float> range ((float) minFilterHz, (float) maxFilterHz, 1.0f);
        range.setSkewForCentre (1500.0f);
        filterParam = add (std::make_unique<InternalParameter> ("filter", "Filter", range, (float) maxFilterHz, options));
    }
    resonanceParam = addPercent ("resonance", "Resonance", 0.0);
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; };
        juce::NormalisableRange<float> range (0.05f, 10.0f, 0.01f);
        range.setSkewForCentre (1.0f);
        rateParam = add (std::make_unique<InternalParameter> ("rate", "Rate", range, (float) defaults.modRateHz, options));
    }
    depthParam = addPercent ("depth", "Depth", 0.0);
    crushParam = addPercent ("crush", "Crush", 0.0, [] (float v) { return v < 0.05f ? juce::String ("Off") : percentText (v); });
    reverbParam = addPercent ("reverb", "Reverb", 0.0, [] (float v) { return v < 0.05f ? juce::String ("Off") : percentText (v); });
    reverbTypeParam = add (InternalParameter::makeChoice ("reverbType", "Reverb Type", reverbNames, defaults.reverbKind));
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return InternalParameter::withSign (v, "dB"); };
        levelParam = add (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, options));
    }
    mixParam = addPercent ("mix", "Mix", defaults.mix);
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    presets.attach (*this);
    bypassParam->addListener (this);
}

GranularNode::~GranularNode()
{
    bypassParam->removeListener (this);
}

InternalParameter* GranularNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    parameters.push_back (raw);
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* GranularNode::addPercent (const juce::String& id, const juce::String& name, double defaultShare,
                                             std::function<juce::String (float)> valueToText, std::function<float (const juce::String&)> textToValue)
{
    InternalParameter::Options options;
    options.label = valueToText == nullptr ? "%" : "";
    options.valueToText = valueToText != nullptr ? std::move (valueToText) : percentText;
    options.textToValue = std::move (textToValue);      // without one, a number, and "Off" is 0
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), (float) (defaultShare * 100.0), options));
}

InternalParameter& GranularNode::getControl (const juce::String& id) const
{
    for (auto* p : parameters)
        if (p->getParameterID() == id)
            return *p;
    jassertfalse;
    return *modeParam;
}

// Loops, steps, notes and repeats as many as play, which with a long Time can be fewer than asked for
juce::String GranularNode::densityText (float percent) const
{
    auto c = getControls();
    c.density = percent / 100.0;
    if (modeParam->getIndex() == GranularDsp::loops)
    {
        const int count = GranularDsp::countsFor (c).parts;
        return juce::String (count) + (count == 1 ? " loop" : " loops");
    }
    if (modeParam->getIndex() == GranularDsp::slicer)
        return juce::String (GranularDsp::countsFor (c).parts) + " steps";
    if (modeParam->getIndex() == GranularDsp::trails)
    {
        const int count = GranularDsp::countsFor (c).parts;
        return juce::String (count) + (count == 1 ? " note" : " notes");
    }
    if (modeParam->getIndex() != GranularDsp::texture)
        return percentText (percent);
    const double grains = GranularDsp::grainsPerSecond (c);
    return (grains < 9.95 ? juce::String (grains, 1) : juce::String (juce::roundToInt (grains))) + "/s";
}

bool GranularNode::repeatsAreCounted() const
{
    const int mode = modeParam->getIndex();
    return mode == GranularDsp::loops || mode == GranularDsp::slicer || mode == GranularDsp::trails;
}

juce::String GranularNode::repeatsText (float percent) const
{
    if (repeatsAreCounted())
    {
        auto c = getControls();
        c.repeats = percent / 100.0;
        return juce::String (GranularDsp::countsFor (c).repeats) + "x";
    }
    if (modeParam->getIndex() == GranularDsp::stutter)
        return percentText (percent);
    return juce::String (GranularDsp::washSeconds (percent / 100.0), 1) + " s";
}

GranularDsp::Controls GranularNode::makeControls (double bpm, bool* tooLong) const
{
    GranularDsp::Controls c;
    c.mode = modeParam->getIndex();
    c.timeSeconds = timeParam->get() / 1000.0;
    if (tooLong != nullptr)
        *tooLong = false;
    if (syncParam->isOn())
    {
        const auto& divisions = TremoloDsp::syncDivisions();
        const double seconds = divisions[(size_t) juce::jlimit (0, (int) divisions.size() - 1, divisionParam->getIndex())].quarterNotes * 60.0 / juce::jmax (1.0, bpm);
        if (tooLong != nullptr)
            *tooLong = seconds > GranularDsp::maxSeconds;
        c.timeSeconds = juce::jlimit (GranularDsp::minSeconds, GranularDsp::maxSeconds, seconds);
    }
    c.density = densityParam->get() / 100.0;
    c.repeats = repeatsParam->get() / 100.0;
    c.envelope = envelopeParam->get() / 100.0;
    c.slide = slideParam->get() / 100.0;
    c.speeds = 0;
    for (size_t i = 0; i < speedParams.size(); ++i)
        c.speeds |= speedParams[i]->isOn() ? 1 << i : 0;
    c.order = orderParam->getIndex();
    c.crush = crushParam->get() / 100.0;
    c.perNote = perNoteParam->isOn();
    c.muteDry = muteDryParam->isOn();
    c.reverse = reverseParam->isOn();
    c.hold = holdParam->isOn();
    c.filterHz = filterParam->get();
    c.resonance = resonanceParam->get() / 100.0;
    c.modRateHz = rateParam->get();
    c.modDepth = depthParam->get() / 100.0;
    c.reverb = reverbParam->get() / 100.0;
    c.reverbKind = reverbTypeParam->getIndex();
    c.levelDb = levelParam->get();
    c.mix = mixParam->get() / 100.0;
    return c;
}

double GranularNode::getSyncedSeconds() const   { return getControls().timeSeconds; }

bool GranularNode::isSyncTooLong() const
{
    bool tooLong = false;
    makeControls (lastBpm.load(), &tooLong);
    return tooLong;
}

//==============================================================================
void GranularNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    granular.setControls (makeControls (lastBpm.load()));
    granular.prepare (currentSampleRate);   // allocates its memory, off the audio thread
}

void GranularNode::releaseResources()
{
}

void GranularNode::reset()
{
    if (dryBuffer.getNumSamples() > 0)
        granular.restart();
}

void GranularNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // One wire to a stereo input: both sides get it
    fillFromSingleInput (buffer, getTotalNumInputChannels());

    // Not yet prepared: the input passes through, before anything reads the engine's empty memory
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)
        return;

    double bpm = 120.0, quarters = 0.0;
    bool playing = false;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0 && std::isfinite (*b))
                bpm = *b;
            if (const auto q = pos->getPpqPosition(); q.hasValue() && std::isfinite (*q) && pos->getIsPlaying())
            {
                quarters = *q;
                playing = true;
            }
        }
    lastBpm.store (bpm);
    granular.setControls (makeControls (bpm));

    const bool monoInput = getTotalNumInputChannels() == 1;
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        // Faded out: the input passes through (to both sides, from a mono input), and nothing runs
        holding.store (false, std::memory_order_relaxed);
        if (monoInput)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
        return;
    }

    // Switched back on: with nothing from before it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        granular.restart();

    // On the song's beats with Sync, while it plays
    const auto follow = [&] (int start)
    {
        granular.setSong (playing && syncParam->isOn(), quarters + start / currentSampleRate * bpm / 60.0, bpm);
    };

    if (! bypassed && bypassMix <= 0.0f)
    {
        follow (0);
        granular.process (buffer.getWritePointer (0), buffer.getWritePointer (1), monoInput, numSamples);
        holding.store (granular.isHolding(), std::memory_order_relaxed);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
        dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        follow (start);
        granular.process (buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), monoInput, length);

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

bool GranularNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet = layouts.getMainInputChannelSet();
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && (inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo());
}

void GranularNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Granular";
    description.uniqueId = 0x47524e4c; // "GRNL"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

//==============================================================================
// Choices are saved by name, so more can come between them. Not Hold: what it held isn't saved
void GranularNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("GRANULAR_SETTINGS");
    for (auto* p : parameters)
    {
        if (p == holdParam)
            continue;
        if (p == modeParam || p == divisionParam || p == reverbTypeParam)
            xml.setAttribute (p->getParameterID(), p->getText (p->getValue(), 32));
        else if (p->isBoolean())
            xml.setAttribute (p->getParameterID(), p->isOn());
        else
            xml.setAttribute (p->getParameterID(), (double) p->get());
    }
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void GranularNode::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    const bool valid = xml != nullptr && xml->hasTagName ("GRANULAR_SETTINGS");
    if (valid)
        for (auto* p : parameters)
        {
            const auto& id = p->getParameterID();
            const float byDefault = p->getRange().convertFrom0to1 (p->getDefaultValue());
            if (p == holdParam)
                p->set (0.0f);
            else if (p == modeParam || p == divisionParam || p == reverbTypeParam)
            {
                const auto names = p == modeParam ? modeNames : p == divisionParam ? divisionNames() : reverbNames;
                const int index = names.indexOf (xml->getStringAttribute (id));
                p->set (index >= 0 ? (float) index : byDefault);
            }
            else if (p->isBoolean())
                p->set (xml->getBoolAttribute (id, byDefault >= 0.5f) ? 1.0f : 0.0f);
            else
                p->set ((float) xml->getDoubleAttribute (id, byDefault));
        }

    // Last, after the controls: the preset loaded last
    presets.restoreFromState (valid ? xml->getStringAttribute ("preset") : juce::String(),
                              valid && xml->getBoolAttribute ("presetModified", false));
}
