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
#include "FaceplateGraph.h"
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
/** The unit's panel: a picture of the harmonics it adds, and its four knobs; Solo and the
    footswitch below. */
class ExciterEditor final : public Curve::ScalingEditor,
                            private juce::Timer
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

        setUpKnob (tuneSlider, tuneLabel, "Tune", 3000.0, "Adds harmonics to sound above this frequency");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "Low is mild and clean, high is hard-edged, however loud you play");
        setUpKnob (harmonicsSlider, harmonicsLabel, "Harmonics", 30.0, "Low is subtle and smooth, high is rich and gritty");
        setUpKnob (mixSlider, mixLabel, "Mix", 30.0, "How much of the harmonics is added to the dry sound");

        soloButton.setTooltip ("Hear only what's added");
        soloButton.setColour (juce::TextButton::buttonOnColourId, accentColour);
        soloButton.setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
        content.addAndMakeVisible (soloButton);

        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (accentColour);

        setAccent (accentColour);
        setCompactName ("Exciter");
        openAtBaseSize();
        requestPicture();
        startTimerHz (15);
    }

    ~ExciterEditor() override
    {
        stopTimer();
        for (auto* s : { &tuneSlider, &driveSlider, &harmonicsSlider, &mixSlider })
            s->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        graph.setBounds (content.getLocalBounds());
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom), Curve::Faceplate::Layout::well (width, 46, 96));

        const int pitch = (width - 20) / 4;
        int column = 0;
        for (auto [slider, label] : { std::pair { &tuneSlider, &tuneLabel }, std::pair { &driveSlider, &driveLabel },
                                      std::pair { &harmonicsSlider, &harmonicsLabel }, std::pair { &mixSlider, &mixLabel } })
        {
            const int left = 10 + column++ * pitch + (pitch - slotWidth) / 2;
            Curve::Faceplate::Layout::placeKnob (*slider, *label, left, knobTop, slotWidth);
        }
        soloButton.setBounds (20, panelBottom + 36, 80, 24);
    }

private:
    static constexpr int slotWidth = 100, knobTop = 150, panelBottom = 256;
    static constexpr int baseWidth = 480, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        return key;
    }

    /** A tone at Tune, and the harmonics it adds to it, worked out on the worker by the exciter as set. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const auto controls = node.getControls();
        worker.request ([controls, this]
        {
            auto worked = ExciterDsp::previewHarmonics (controls);
            return std::function<void()> ([this, added = std::move (worked), tune = controls.tuneHz]
            {
                std::vector<Curve::Faceplate::GraphPanel::Partial> partials { { tune, 0.0f, true } };
                for (size_t i = 0; i < added.size(); ++i)
                    partials.push_back ({ tune * (double) (i + 2), (float) added[i] });
                graph.setPartials (std::move (partials), "input", "added harmonics", accentColour, {}, -60.0f, 6.0f);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setColour (juce::Slider::thumbColourId, accentColour.brighter (0.3f));
        slider.setLookAndFeel (&studioLook);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    ExciterNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    juce::Label titleLabel, tuneLabel, driveLabel, harmonicsLabel, mixLabel;
    juce::Slider tuneSlider, driveSlider, harmonicsSlider, mixSlider;
    juce::TextButton soloButton { "Solo" };

    InternalSliderBinding tuneBinding      { node.getTuneParameter(), tuneSlider };
    InternalSliderBinding driveBinding     { node.getDriveParameter(), driveSlider };
    InternalSliderBinding harmonicsBinding { node.getHarmonicsParameter(), harmonicsSlider };
    InternalSliderBinding mixBinding       { node.getMixParameter(), mixSlider };
    InternalButtonBinding soloBinding      { node.getSoloParameter(), soloButton };
    InternalButtonBinding bypassBinding    { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> ExciterNode::makeFactoryPresets()
{
    return {
        { "Vocal Presence",     { { "tune", 2500.0 }, { "harmonics", 25.0 }, { "mix", 30.0 } } },
        { "Air",                { { "tune", 8000.0 }, { "harmonics", 10.0 }, { "mix", 35.0 } } },
        { "Guitar Bite",        { { "tune", 2000.0 }, { "harmonics", 65.0 }, { "mix", 30.0 } } },
        { "Drum Snap",          { { "tune", 3500.0 }, { "harmonics", 50.0 }, { "mix", 35.0 } } },
        { "Mix Polish",         { { "tune", 5000.0 }, { "harmonics", 15.0 }, { "mix", 20.0 } } },
        { "Dull Recording Fix", { { "tune", 3000.0 }, { "harmonics", 40.0 }, { "mix", 50.0 } } },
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
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v)
        {
            const int tenths = juce::roundToInt (v * 10.0f);   // so that 0 has no sign
            return (tenths > 0 ? "+" : "") + juce::String (tenths / 10.0, 1) + " dB";
        };
        driveParam = add (std::make_unique<InternalParameter> ("drive", "Drive", juce::NormalisableRange<float> ((float) ExciterDsp::minDriveDb, (float) ExciterDsp::maxDriveDb, 0.1f), 0.0f, options));
    }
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
    c.driveDb = driveParam->get();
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
    for (auto* p : { tuneParam, harmonicsParam, mixParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("driveDb", (double) driveParam->get());   // "drive" was a percentage in early states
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
    driveParam->set ((float) xml->getDoubleAttribute ("driveDb", 0.0));
    harmonicsParam->set ((float) xml->getDoubleAttribute ("harmonics", 30.0));
    mixParam->set ((float) xml->getDoubleAttribute ("mix", 30.0));
    soloParam->set (xml->getBoolAttribute ("solo", false) ? 1.0f : 0.0f);
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
}
