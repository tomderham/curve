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

#include "SaturationNode.h"
#include "ScalingEditor.h"

//==============================================================================
class SaturationEditor final : public Curve::ScalingEditor
{
public:
    explicit SaturationEditor (SaturationNode& owner)
        : ScalingEditor (owner, 400, 270, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Saturation", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments ({ &tapeButton, &transformerButton, &tubeButton });
        tapeButton.setTooltip ("Magnetic tape");
        transformerButton.setTooltip ("An audio transformer, saturating on the lows");
        tubeButton.setTooltip ("A tube preamp stage");

        setUpKnob (saturationSlider, saturationLabel, "Saturation", 50.0, "Higher saturates sooner");
        setUpKnob (biasSlider, biasLabel, "Bias", 50.0, "Higher is cleaner");
        setUpKnob (coreSizeSlider, coreSizeLabel, "Core Size", 50.0, "A smaller core saturates sooner");
        setUpKnob (characterSlider, characterLabel, "Character", 50.0, "Higher saturates sooner and more softly");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "How hard the signal drives the model, with the level matched");

        speedLabel.setText ("Speed (ips)", juce::dontSendNotification);
        speedLabel.setFont (juce::FontOptions (11.0f));
        speedLabel.setJustificationType (juce::Justification::centred);
        speedLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (speedLabel);

        setUpSegments ({ &speedButtons[0], &speedButtons[1], &speedButtons[2] });
        speedButtons[0].setTooltip ("7.5 inches per second: darkest");
        speedButtons[1].setTooltip ("15 inches per second");
        speedButtons[2].setTooltip ("30 inches per second: brightest");

        latencyLabel.setText (juce::String (SaturationDsp::latencySamples) + " samples latency", juce::dontSendNotification);
        latencyLabel.setFont (juce::FontOptions (10.0f));
        latencyLabel.setJustificationType (juce::Justification::centredRight);
        latencyLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (latencyLabel);

        modelBinding.onParameterChanged = [this] { showModel(); };
        showModel();
        openAtBaseSize();
    }

    ~SaturationEditor() override
    {
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);
        const int segmentWidth = 100;
        int x = width / 2 - 3 * segmentWidth / 2;
        for (auto* b : { &tapeButton, &transformerButton, &tubeButton })
        {
            b->setBounds (x, 34, segmentWidth, 22);
            x += segmentWidth;
        }

        // The model's own controls in a row, then Drive below, with Bypass beside it
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            const int left = 10 + slot * slotWidth;
            label.setBounds (left, 64, slotWidth, 16);
            slider.setBounds (left + 4, 80, slotWidth - 8, 80);
        };

        place (saturationSlider, saturationLabel, 0);
        place (biasSlider, biasLabel, 1);
        place (coreSizeSlider, coreSizeLabel, 0);
        place (characterSlider, characterLabel, 0);

        speedLabel.setBounds (10 + 2 * slotWidth, 64, 2 * slotWidth, 16);
        const int speedX = 10 + 3 * slotWidth - 66;
        for (int i = 0; i < 3; ++i)
            speedButtons[i].setBounds (speedX + 44 * i, 104, 44, 24);

        driveLabel.setBounds (10, 168, slotWidth, 16);
        driveSlider.setBounds (14, 184, slotWidth - 8, 60);
        latencyLabel.setBounds (width - 150, content.getHeight() - 18, 142, 14);
    }

private:
    static constexpr int slotWidth = 95;   // four slots across the base width

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 3 * slotWidth, 164, slotWidth, 86 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        content.addChildComponent (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (label);
    }

    void setUpSegments (std::initializer_list<juce::TextButton*> segments)
    {
        const auto count = (int) segments.size();
        int i = 0;
        for (auto* b : segments)
        {
            int edges = 0;
            if (i > 0)          edges |= juce::Button::ConnectedOnLeft;
            if (i < count - 1)  edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            content.addAndMakeVisible (b);
            ++i;
        }
    }

    static juce::Colour modelColour (SaturationNode::Model model)
    {
        switch (model)
        {
            case SaturationNode::Model::tape:        return juce::Colour (0xffb07a4a);   // oxide brown
            case SaturationNode::Model::transformer: return juce::Colour (0xff8a9aac);   // steel
            case SaturationNode::Model::tube:        return juce::Colour (0xffe39b2d);   // filament amber
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (SaturationNode::Model model)
    {
        switch (model)
        {
            case SaturationNode::Model::tape:        return "Tape";
            case SaturationNode::Model::transformer: return "Transformer";
            case SaturationNode::Model::tube:        return "Tube";
        }
        return {};
    }

    void showModel()
    {
        const auto model = node.getModel();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (modelName (model));

        for (auto* slider : { &saturationSlider, &biasSlider, &coreSizeSlider, &characterSlider, &driveSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }

        for (auto* b : { &tapeButton, &transformerButton, &tubeButton,
                         &speedButtons[0], &speedButtons[1], &speedButtons[2] })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        const bool isTape = model == SaturationNode::Model::tape;

        for (auto* c : std::initializer_list<juce::Component*> { &saturationSlider, &saturationLabel, &biasSlider, &biasLabel, &speedLabel,
                                                                 &speedButtons[0], &speedButtons[1], &speedButtons[2] })
            c->setVisible (isTape);

        coreSizeSlider.setVisible (model == SaturationNode::Model::transformer);
        coreSizeLabel.setVisible (model == SaturationNode::Model::transformer);
        characterSlider.setVisible (model == SaturationNode::Model::tube);
        characterLabel.setVisible (model == SaturationNode::Model::tube);

        driveSlider.setVisible (true);
        driveLabel.setVisible (true);
    }

    SaturationNode& node;
    juce::Label titleLabel;
    juce::TextButton tapeButton { "Tape" }, transformerButton { "Transformer" }, tubeButton { "Tube" };
    juce::TextButton speedButtons[3] { juce::TextButton ("7.5"), juce::TextButton ("15"), juce::TextButton ("30") };
    juce::Slider saturationSlider, biasSlider, coreSizeSlider, characterSlider, driveSlider;
    juce::Label saturationLabel, biasLabel, coreSizeLabel, characterLabel, driveLabel, speedLabel;
    juce::Label latencyLabel;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &tapeButton, &transformerButton, &tubeButton }, 1 };
    InternalSliderBinding saturationBinding   { node.getSaturationParameter(), saturationSlider };
    InternalSliderBinding biasBinding         { node.getBiasParameter(), biasSlider };
    InternalChoiceButtonsBinding speedBinding { node.getSpeedParameter(), { &speedButtons[0], &speedButtons[1], &speedButtons[2] }, 2 };
    InternalSliderBinding coreSizeBinding     { node.getCoreSizeParameter(), coreSizeSlider };
    InternalSliderBinding characterBinding    { node.getCharacterParameter(), characterSlider };
    InternalSliderBinding driveBinding        { node.getDriveParameter(), driveSlider };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
SaturationNode::SaturationNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "Tape", "Transformer", "Tube" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    saturationParam = addPercent ("saturation", "Saturation", 50.0f);
    biasParam = addPercent ("bias", "Bias", 50.0f);

    auto speed = InternalParameter::makeChoice ("speed", "Speed", { "7.5 ips", "15 ips", "30 ips" }, 1);
    speedParam = speed.get();
    addHostedParameter (std::move (speed));

    coreSizeParam = addPercent ("coreSize", "Core Size", 50.0f);
    characterParam = addPercent ("character", "Character", 50.0f);

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
        auto drive = std::make_unique<InternalParameter> ("drive", "Drive", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, options);
        driveParam = drive.get();
        addHostedParameter (std::move (drive));
    }

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    setLatencySamples (SaturationDsp::latencySamples);
}

SaturationNode::~SaturationNode() = default;

InternalParameter* SaturationNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

void SaturationNode::updateControls()
{
    const double drive = driveParam->get();

    SaturationDsp::TapeControls t;
    t.saturation = saturationParam->get() / 100.0;
    t.bias = biasParam->get() / 100.0;
    t.speed = juce::jlimit (0, 2, speedParam->getIndex());
    t.driveDb = drive;
    tape.setControls (t);

    SaturationDsp::TransformerControls x;
    x.coreSize = coreSizeParam->get() / 100.0;
    x.driveDb = drive;
    transformer.setControls (x);

    SaturationDsp::TubeControls u;
    u.character = characterParam->get() / 100.0;
    u.driveDb = drive;
    tube.setControls (u);
}

void SaturationNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    setLatencySamples (SaturationDsp::latencySamples);
    updateControls();
    runningModel = getModel();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;

    const int channels = juce::jmax (1, getTotalNumInputChannels());
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    dryDelay.assign ((size_t) channels, {});
    dryDelayPosition = 0;

    tape.prepare (currentSampleRate, channels);
    transformer.prepare (currentSampleRate, channels);
    tube.prepare (currentSampleRate, channels);
}

void SaturationNode::releaseResources()
{
}

void SaturationNode::reset()
{
    updateControls();
    tape.reset();
    transformer.reset();
    tube.reset();
    for (auto& d : dryDelay)
        d.fill (0.0f);
}

void SaturationNode::delayDry (int channels, int numSamples)
{
    constexpr int length = SaturationDsp::latencySamples;
    int position = dryDelayPosition;
    for (int n = 0; n < numSamples; ++n)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& ring = dryDelay[(size_t) ch];
            float* dry = dryBuffer.getWritePointer (ch);
            const float delayed = ring[(size_t) position];
            ring[(size_t) position] = dry[n];
            dry[n] = delayed;
        }
        position = position + 1 == length ? 0 : position + 1;
    }
    dryDelayPosition = position;
}

void SaturationNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    updateControls();

    // A model switched to starts afresh
    const auto model = getModel();
    if (model != runningModel)
    {
        runningModel = model;
        resetModel (model);
    }

    const bool bypassed = bypassParam->isOn();

    // Switched back on: afresh
    if (! bypassed && bypassMix >= 1.0f)
        resetModel (model);

    // In pieces no longer than the dry copy prepared, so nothing is allocated here. The dry copy
    // always runs through the latency's delay, so bypassing doesn't shift the timing.
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels(), (int) dryDelay.size());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);
        delayDry (channels, length);

        // Bypassed and faded out: the delayed input passes through, and nothing runs
        if (bypassed && bypassMix >= 1.0f)
        {
            for (int ch = 0; ch < channels; ++ch)
                buffer.copyFrom (ch, start, dryBuffer, ch, 0, length);
            continue;
        }

        juce::AudioBuffer<float> piece (data, numChannels, start, length);
        processModel (model, piece.getArrayOfWritePointers(), numChannels, length);

        if (! bypassed && bypassMix <= 0.0f)
            continue;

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

void SaturationNode::resetModel (Model model)
{
    if (model == Model::transformer)
        transformer.reset();
    else if (model == Model::tube)
        tube.reset();
    else
        tape.reset();
}

void SaturationNode::processModel (Model model, float* const* data, int numChannels, int numSamples)
{
    if (model == Model::transformer)
        transformer.process (data, numChannels, numSamples);
    else if (model == Model::tube)
        tube.process (data, numChannels, numSamples);
    else
        tape.process (data, numChannels, numSamples);
}

juce::AudioProcessorEditor* SaturationNode::createEditor()
{
    return new SaturationEditor (*this);
}

bool SaturationNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void SaturationNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Saturation";
    description.uniqueId = 0x53415452; // "SATR"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void SaturationNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("SATURATION_SETTINGS");
    const auto model = getModel();
    xml.setAttribute ("model", model == Model::tube ? "tube" : model == Model::transformer ? "transformer" : "tape");
    xml.setAttribute ("saturation", (double) saturationParam->get());
    xml.setAttribute ("bias", (double) biasParam->get());
    xml.setAttribute ("speed", speedParam->getIndex() == 0 ? "7.5" : speedParam->getIndex() == 2 ? "30" : "15");
    xml.setAttribute ("coreSize", (double) coreSizeParam->get());
    xml.setAttribute ("character", (double) characterParam->get());
    xml.setAttribute ("drive", (double) driveParam->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void SaturationNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("SATURATION_SETTINGS"))
        {
            const auto model = xml->getStringAttribute ("model", "tape");
            modelParam->set (model == "tube" ? 2.0f : model == "transformer" ? 1.0f : 0.0f);
            saturationParam->set ((float) xml->getDoubleAttribute ("saturation", 50.0));
            biasParam->set ((float) xml->getDoubleAttribute ("bias", 50.0));
            const auto speed = xml->getStringAttribute ("speed", "15");
            speedParam->set (speed == "7.5" ? 0.0f : speed == "30" ? 2.0f : 1.0f);
            coreSizeParam->set ((float) xml->getDoubleAttribute ("coreSize", 50.0));
            characterParam->set ((float) xml->getDoubleAttribute ("character", 50.0));
            driveParam->set ((float) xml->getDoubleAttribute ("drive", 0.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
