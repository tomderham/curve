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

const juce::StringArray WidenerNode::modelNames { "Double", "Spread", "Width" };
const juce::StringArray WidenerNode::sourceNames { "Guitar", "Vocal" };
const juce::StringArray WidenerNode::layoutNames { "Side", "Center" };

//==============================================================================
WidenerNode::WidenerNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    const WidenerDsp::DoubleControls doubleDefaults;
    const WidenerDsp::SpreadControls spreadDefaults;
    const WidenerDsp::WidthControls widthDefaults;

    modelParam = add (InternalParameter::makeChoice ("model", "Model", modelNames, doubleModel));
    sourceParam = add (InternalParameter::makeChoice ("source", "Source", sourceNames, (int) doubleDefaults.source));
    layoutParam = add (InternalParameter::makeChoice ("layout", "Layout", layoutNames, (int) doubleDefaults.layout));
    tightnessParam = addPercent ("tightness", "Tightness", 100.0f, (float) doubleDefaults.tightness * 100.0f);

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        levelParam = add (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f),
                                                               (float) doubleDefaults.levelDb, options));
    }

    monoFoldParam = addPercent ("monoFold", "Mono Fold", 100.0f, (float) doubleDefaults.monoFold * 100.0f);
    doubleBassMonoParam = addBassMono ("doubleBassMono", bassMonoOffHz);
    amountParam = addPercent ("amount", "Amount", 100.0f, (float) spreadDefaults.amount * 100.0f);
    spreadBassMonoParam = addBassMono ("spreadBassMono", (float) spreadDefaults.bassMonoHz);
    widthParam = addPercent ("width", "Width", 200.0f, (float) widthDefaults.width * 100.0f);
    guardParam = add (InternalParameter::makeBool ("guard", "Guard", widthDefaults.guard));
    widthBassMonoParam = addBassMono ("widthBassMono", bassMonoOffHz);
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    // Each instance strays its own way, so two Wideners (on two guitars) don't move together
    static std::atomic<uint32_t> instances { 0 };
    doubler.setSeed (1 + instances.fetch_add (1));
}

WidenerNode::~WidenerNode() = default;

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

double WidenerNode::bassMonoHz (const InternalParameter& p) noexcept
{
    const float hz = p.get();
    return hz <= bassMonoOffHz + 0.5f ? 0.0 : (double) hz;
}

void WidenerNode::updateControls()
{
    WidenerDsp::DoubleControls d;
    d.source = (WidenerDsp::Source) juce::jlimit (0, 1, sourceParam->getIndex());
    d.layout = (WidenerDsp::Layout) juce::jlimit (0, 1, layoutParam->getIndex());
    d.tightness = tightnessParam->get() / 100.0;
    d.levelDb = levelParam->get();
    d.monoFold = monoFoldParam->get() / 100.0;
    d.bassMonoHz = bassMonoHz (*doubleBassMonoParam);
    doubler.setControls (d);

    WidenerDsp::SpreadControls s;
    s.amount = amountParam->get() / 100.0;
    // Spread has no Off: at the bottom it adds the side all the way down
    s.bassMonoHz = juce::jmax (WidenerDsp::minBassMonoHz, bassMonoHz (*spreadBassMonoParam));
    spread.setControls (s);

    WidenerDsp::WidthControls w;
    w.width = widthParam->get() / 100.0;
    w.guard = guardParam->isOn();
    w.bassMonoHz = bassMonoHz (*widthBassMonoParam);
    width.setControls (w);
}

void WidenerNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    activeModel = juce::jlimit (0, 2, modelParam->getIndex());
    fadingModel = -1;
    modelFade = 1.0f;
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    modelBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    // Allocates their delay lines and designs the decorrelators, off the audio thread
    doubler.prepare (currentSampleRate);
    spread.prepare (currentSampleRate);
    width.prepare (currentSampleRate);
}

void WidenerNode::releaseResources()
{
}

void WidenerNode::reset()
{
    updateControls();
    doubler.reset();
    spread.reset();
    width.reset();
}

void WidenerNode::processModel (int model, float* left, float* right, bool monoInput, int length) noexcept
{
    switch (model)
    {
        case doubleModel:
            doubler.process (left, right, monoInput, length);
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

void WidenerNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

    // A new model starts from clean state and fades in over the old one
    const int model = juce::jlimit (0, 2, modelParam->getIndex());
    if (model != activeModel)
    {
        fadingModel = activeModel;
        activeModel = model;
        modelFade = 0.0f;
        switch (model)
        {
            case doubleModel: doubler.reset(); break;
            case spreadModel: spread.reset(); break;
            default:          width.reset(); break;
        }
    }

    // Bypassed and faded out: the input passes through (to both sides, from a mono input), and
    // nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        if (monoInput)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
        fadingModel = -1;
        return;
    }

    // Switched back on: from clean state, rather than what was left when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        reset();

    // In pieces no longer than the copies prepared, so nothing is allocated here
    const int chunk = dryBuffer.getNumSamples();
    if (! bypassed && bypassMix <= 0.0f)
    {
        for (int start = 0; start < numSamples; start += chunk)
            processEffect (buffer, start, juce::jmin (chunk, numSamples - start), monoInput);
        return;
    }

    // Fading the bypass
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
        dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        processEffect (buffer, start, length, monoInput);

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
    for (auto* p : { tightnessParam, levelParam, monoFoldParam, doubleBassMonoParam, amountParam, spreadBassMonoParam,
                     widthParam, widthBassMonoParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    for (auto* p : { guardParam, bypassParam })
        xml.setAttribute (p->getParameterID(), p->isOn());
    copyXmlToBinary (xml, destData);
}

void WidenerNode::setStateInformation (const void* data, int sizeInBytes)
{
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

    for (auto* p : { tightnessParam, levelParam, monoFoldParam, doubleBassMonoParam, amountParam, spreadBassMonoParam,
                     widthParam, widthBassMonoParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) defaultOf (p)));
    for (auto* p : { guardParam, bypassParam })
        p->set (xml->getBoolAttribute (p->getParameterID(), defaultOf (p) >= 0.5f) ? 1.0f : 0.0f);
}
