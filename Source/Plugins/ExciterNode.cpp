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

#include "ExciterNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
    const juce::Colour accentColour (0xff7fcfe0);   // a pale cyan: air

    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }
}

//==============================================================================
class ExciterEditor final : public Curve::ScalingEditor
{
public:
    explicit ExciterEditor (ExciterNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Exciter", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpKnob (tuneSlider, tuneLabel, "Tune", 3000.0, "Where the band starts: harmonics are made from what's above it");
        setUpKnob (driveSlider, driveLabel, "Drive", 50.0, "How hard the band drives the shaper: more harmonics, not more level");
        setUpKnob (harmonicsSlider, harmonicsLabel, "Harmonics", 30.0, "Odd harmonics (crisp, edgy) to even (smooth, an octave up)");
        setUpKnob (mixSlider, mixLabel, "Mix", 30.0, "How much of the band and its harmonics is added under the dry signal");

        soloButton.setTooltip ("Plays only what's added, to hear it on its own");
        soloButton.setColour (juce::TextButton::buttonOnColourId, accentColour);
        soloButton.setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
        content.addAndMakeVisible (soloButton);

        setAccent (accentColour);
        setCompactName ("Exciter");
        openAtBaseSize();
    }

    ~ExciterEditor() override
    {
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);
        int left = 10;
        for (auto [slider, label] : { std::pair { &tuneSlider, &tuneLabel }, std::pair { &driveSlider, &driveLabel },
                                      std::pair { &harmonicsSlider, &harmonicsLabel }, std::pair { &mixSlider, &mixLabel } })
        {
            label->setBounds (left, knobTop, slotWidth, 16);
            slider->setBounds (left + 4, knobTop + 16, slotWidth - 8, 80);
            left += slotWidth;
        }
        soloButton.setBounds (10 + 3 * slotWidth + (slotWidth - 64) / 2, knobTop + 110, 64, 22);
    }

private:
    static constexpr int slotWidth = 100, knobTop = 40;
    static constexpr int baseWidth = 10 + 4 * slotWidth + 110, baseHeight = 184;

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 4 * slotWidth + 10, knobTop, 90, 120 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setColour (juce::Slider::thumbColourId, accentColour.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    ExciterNode& node;
    juce::Label titleLabel, tuneLabel, driveLabel, harmonicsLabel, mixLabel;
    juce::Slider tuneSlider, driveSlider, harmonicsSlider, mixSlider;
    juce::TextButton soloButton { "Solo" };

    InternalSliderBinding tuneBinding      { node.getTuneParameter(), tuneSlider };
    InternalSliderBinding driveBinding     { node.getDriveParameter(), driveSlider };
    InternalSliderBinding harmonicsBinding { node.getHarmonicsParameter(), harmonicsSlider };
    InternalSliderBinding mixBinding       { node.getMixParameter(), mixSlider };
    InternalButtonBinding soloBinding      { node.getSoloParameter(), soloButton };
    InternalButtonBinding bypassBinding    { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> ExciterNode::makeFactoryPresets()
{
    return {
        { "Vocal Presence",     { { "tune", 3000.0 }, { "drive", 45.0 }, { "harmonics", 60.0 }, { "mix", 35.0 } } },
        { "Air",                { { "tune", 8000.0 }, { "drive", 40.0 }, { "harmonics", 70.0 }, { "mix", 30.0 } } },
        { "Guitar Bite",        { { "tune", 2500.0 }, { "drive", 60.0 }, { "harmonics", 25.0 }, { "mix", 35.0 } } },
        { "Drum Snap",          { { "tune", 4000.0 }, { "drive", 55.0 }, { "harmonics", 35.0 }, { "mix", 30.0 } } },
        { "Mix Polish",         { { "tune", 6000.0 }, { "drive", 35.0 }, { "harmonics", 65.0 }, { "mix", 20.0 } } },
        { "Dull Recording Fix", { { "tune", 4500.0 }, { "drive", 60.0 }, { "harmonics", 50.0 }, { "mix", 50.0 } } },
    };
}

ExciterNode::ExciterNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v)
        {
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        };
        options.textToValue = [] (const juce::String& text)
        {
            const float v = text.trim().getFloatValue();
            return text.containsIgnoreCase ("k") ? v * 1000.0f : v;
        };
        juce::NormalisableRange<float> range ((float) ExciterDsp::minTuneHz, (float) ExciterDsp::maxTuneHz, 1.0f);
        range.setSkewForCentre ((float) std::sqrt (ExciterDsp::minTuneHz * ExciterDsp::maxTuneHz));
        tuneParam = add (std::make_unique<InternalParameter> ("tune", "Tune", range, 3000.0f, options));
    }
    driveParam = add (makePercent ("drive", "Drive", 50.0f));
    harmonicsParam = add (makePercent ("harmonics", "Harmonics", 30.0f));
    mixParam = add (makePercent ("mix", "Mix", 30.0f));
    soloParam = add (InternalParameter::makeBool ("solo", "Solo", false));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    setLatencySamples (ExciterDsp::latencySamples);

    presets.attach (*this);
}

ExciterNode::~ExciterNode() = default;

InternalParameter* ExciterNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

ExciterDsp::Controls ExciterNode::getControls() const noexcept
{
    ExciterDsp::Controls c;
    c.active = ! bypassParam->isOn();
    c.tuneHz = tuneParam->get();
    c.drive = driveParam->get() / 100.0;
    c.harmonics = harmonicsParam->get() / 100.0;
    c.mix = mixParam->get() / 100.0;
    c.solo = soloParam->isOn();
    return c;
}

void ExciterNode::prepareToPlay (double sampleRate, int)
{
    setLatencySamples (ExciterDsp::latencySamples);
    exciter.setControls (getControls());
    exciter.prepare (sampleRate > 0.0 ? sampleRate : 48000.0, juce::jmax (1, getTotalNumInputChannels()));
    prepared = true;
}

void ExciterNode::releaseResources()
{
}

void ExciterNode::reset()
{
    exciter.setControls (getControls());
    exciter.reset();
}

void ExciterNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0)
        return;

    // Bypass fades what's added and keeps the delay, inside the exciter
    exciter.setControls (getControls());
    exciter.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);
}

juce::AudioProcessorEditor* ExciterNode::createEditor()
{
    return new ExciterEditor (*this);
}

bool ExciterNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void ExciterNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Exciter";
    description.uniqueId = 0x45584354; // "EXCT"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ExciterNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("EXCITER_SETTINGS");
    for (auto* p : { tuneParam, driveParam, harmonicsParam, mixParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("solo", soloParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void ExciterNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("EXCITER_SETTINGS"))
        return;

    tuneParam->set ((float) xml->getDoubleAttribute ("tune", 3000.0));
    driveParam->set ((float) xml->getDoubleAttribute ("drive", 50.0));
    harmonicsParam->set ((float) xml->getDoubleAttribute ("harmonics", 30.0));
    mixParam->set ((float) xml->getDoubleAttribute ("mix", 30.0));
    soloParam->set (xml->getBoolAttribute ("solo", false) ? 1.0f : 0.0f);
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
}
