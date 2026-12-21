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

#include "VolumeNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "MeterDisplay.h"
#include "../UI/CurveColours.h"

const juce::StringArray VolumeNode::modeNames { "Pedal", "Swell" };

namespace
{
    const juce::Colour accentColour (0xff9fd27a);   // a soft green

    juce::String decibelText (double db)
    {
        return (db > -0.05 ? juce::String ("0.0") : juce::String (db, 1)) + " dB";
    }
}

//==============================================================================
/*  The Volume's window: Pedal or Swell, Position and Min Volume, Rise and Sensitivity, a meter
    of the gain now, and the footswitch.
*/
class VolumeEditor final : public Curve::ScalingEditor
{
public:
    explicit VolumeEditor (VolumeNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Volume", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 2> modeTips {
            "A volume pedal: Position sets the level. Map an expression pedal to it with MIDI Learn",
            "Each new note fades in from silence over Rise, for violin-like swells without touching the volume knob"
        };
        for (size_t i = 0; i < modeButtons.size(); ++i)
        {
            auto& b = modeButtons[i];
            b.setButtonText (VolumeNode::modeNames[(int) i]);
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, accentColour);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            b.setTooltip (modeTips[i]);
            content.addAndMakeVisible (b);
        }

        setUpKnob (positionSlider, positionLabel, "Position", 100.0,
                   "The pedal: from the heel at 0% to the toe at 100%, on an audio taper (-12 dB halfway). It sets the level in Swell too");
        setUpKnob (minVolumeSlider, minVolumeLabel, "Min Volume", (double) VolumeDsp::minVolumeFloorDb - 1.0,
                   "The level at the heel: Off for silence, or up to 0 dB, so the pedal moves between two levels");
        setUpKnob (riseSlider, riseLabel, "Rise", 0.6, "How long each note takes to swell in, from 50 ms to 4 s");
        setUpKnob (sensitivitySlider, sensitivityLabel, "Sensitivity",
                   -45.0, "How soft a note can be and still swell: lower catches softer notes. Notes softer than this stay silent");

        content.addAndMakeVisible (meter);
        modeBinding.onParameterChanged = [this] { showMode(); };

        setAccent (accentColour);
        setCompactName ("Volume");
        setSwitchingSizes ({ baseWidth, baseHeight }, liveWideSize (2), liveNarrowSize (2));   // Swell's
        openAtBaseSize();
        showMode();
    }

    ~VolumeEditor() override
    {
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            if (isSwell())
                layoutLiveControls ({ { { riseSlider, riseLabel } }, { { sensitivitySlider, sensitivityLabel } } });
            else
                layoutLiveControls ({ { { positionSlider, positionLabel } } });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));
        modeButtons[0].setBounds (14, Curve::Faceplate::Layout::tabsTop, 64, 24);   // as far under the title row as other effects' tabs
        modeButtons[1].setBounds (78, Curve::Faceplate::Layout::tabsTop, 64, 24);

        int left = 10;
        for (auto [slider, label] : { std::pair { &positionSlider, &positionLabel }, std::pair { &minVolumeSlider, &minVolumeLabel },
                                      std::pair { &riseSlider, &riseLabel }, std::pair { &sensitivitySlider, &sensitivityLabel } })
        {
            Curve::Faceplate::Layout::placeKnob (*slider, *label, left, knobTop, slotWidth);
            left += slotWidth;
        }
        meter.setBounds (14, knobTop + 108, 4 * slotWidth - 8, 14);
    }

private:
    static constexpr int slotWidth = 92, knobTop = 80;
    static constexpr int baseWidth = 10 + 4 * slotWidth + 110, baseHeight = 214;

    /** The gain now, from -60 dB to unity, and where it is. */
    class GainMeter final : public MeterDisplay,
                            public juce::SettableTooltipClient
    {
    public:
        explicit GainMeter (VolumeNode& owner) : node (owner) {}

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setColour (Curve::Colours::surface);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (accentColour.withAlpha (0.85f));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * getShare()), 3.0f);
        }

    private:
        float getShare() const
        {
            return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (gain, -60.0f) + 60.0f) / 60.0f);
        }

        void readMeter() override                           { gain = node.getCurrentGain(); }
        void addDrawn (DrawnState& state) const override    { addPixels (state, getShare() * (float) getWidth()); }

        VolumeNode& node;
        float gain = 1.0f;
    };

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 4 * slotWidth + 10, knobTop - 34, 90, 130 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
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

    bool isSwell() const { return node.getModeParameter().getIndex() == VolumeDsp::swell; }

    /** Min Volume is the pedal's; Rise and Sensitivity the swell's. */
    void showMode()
    {
        const bool swell = isSwell();
        for (auto* c : { (juce::Component*) &riseSlider, (juce::Component*) &riseLabel,
                         (juce::Component*) &sensitivitySlider, (juce::Component*) &sensitivityLabel })
            c->setEnabled (swell);
        minVolumeSlider.setEnabled (! swell);
        minVolumeLabel.setEnabled (! swell);
        meter.setTooltip (swell ? "The gain now: watch each note swell in" : "The gain now");

        const int numLive = swell ? 2 : 1;
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (numLive), liveNarrowSize (numLive));
    }

    VolumeNode& node;
    juce::Label titleLabel, positionLabel, minVolumeLabel, riseLabel, sensitivityLabel;
    std::array<juce::TextButton, 2> modeButtons;
    juce::Slider positionSlider, minVolumeSlider, riseSlider, sensitivitySlider;
    GainMeter meter { node };

    InternalChoiceButtonsBinding modeBinding { node.getModeParameter(), { &modeButtons[0], &modeButtons[1] }, 1 };
    InternalSliderBinding positionBinding    { node.getPositionParameter(), positionSlider };
    InternalSliderBinding minVolumeBinding   { node.getMinVolumeParameter(), minVolumeSlider };
    InternalSliderBinding riseBinding        { node.getRiseParameter(), riseSlider };
    InternalSliderBinding sensitivityBinding { node.getSensitivityParameter(), sensitivitySlider };
    InternalButtonBinding bypassBinding      { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> VolumeNode::makeFactoryPresets()
{
    return {
        { "Rhythm to Solo", { { "mode", "Pedal" }, { "minVolume", -6.0 } } },
        { "Fast Swell",     { { "mode", "Swell" }, { "rise", 0.3 } } },
        { "Violin Swell",   { { "mode", "Swell" }, { "rise", 0.8 }, { "sensitivity", -50.0 } } },
        { "Slow Swell",     { { "mode", "Swell" }, { "rise", 1.5 } } },
    };
}

VolumeNode::VolumeNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    using namespace VolumeDsp;

    modeParam = add (InternalParameter::makeChoice ("mode", "Mode", modeNames, pedal));
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        positionParam = add (std::make_unique<InternalParameter> ("position", "Position", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return v < (float) minVolumeFloorDb - 0.5f ? juce::String ("Off") : decibelText (v); };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim();
            return t.equalsIgnoreCase ("off") ? (float) minVolumeFloorDb - 1.0f : t.getFloatValue();
        };
        minVolumeParam = add (std::make_unique<InternalParameter> ("minVolume", "Min Volume",
            juce::NormalisableRange<float> ((float) minVolumeFloorDb - 1.0f, 0.0f, 0.1f), (float) minVolumeFloorDb - 1.0f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v) { return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s"; };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim().toLowerCase();
            const float v = t.getFloatValue();
            return t.endsWith ("ms") ? v / 1000.0f : v;
        };
        juce::NormalisableRange<float> range ((float) minRiseSeconds, (float) maxRiseSeconds, 0.01f);
        range.setSkewForCentre (0.6f);
        riseParam = add (std::make_unique<InternalParameter> ("rise", "Rise", range, 0.6f, options));
    }
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " dB"; };
        sensitivityParam = add (std::make_unique<InternalParameter> ("sensitivity", "Sensitivity",
            juce::NormalisableRange<float> ((float) minSensitivityDb, (float) maxSensitivityDb, 1.0f), -45.0f, options));
    }
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    presets.attach (*this);
}

VolumeNode::~VolumeNode() = default;

InternalParameter* VolumeNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

VolumeDsp::Controls VolumeNode::getControls() const noexcept
{
    VolumeDsp::Controls c;
    c.mode = modeParam->getIndex();
    c.position = positionParam->get() / 100.0;
    c.minVolumeDb = minVolumeParam->get();
    c.riseSeconds = riseParam->get();
    c.sensitivityDb = sensitivityParam->get();
    c.active = ! bypassParam->isOn();
    return c;
}

void VolumeNode::prepareToPlay (double sampleRate, int)
{
    volume.setControls (getControls());
    volume.prepare (sampleRate > 0.0 ? sampleRate : 48000.0);
    prepared = true;
}

void VolumeNode::reset()
{
    volume.setControls (getControls());
    volume.reset();
}

void VolumeNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended() || ! prepared)
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || numChannels == 0)
        return;

    volume.setControls (getControls());
    volume.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);
    currentGain.store (volume.currentGain(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* VolumeNode::createEditor()
{
    return new VolumeEditor (*this);
}

bool VolumeNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void VolumeNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Volume";
    description.uniqueId = 0x564f4c4d; // "VOLM"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void VolumeNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("VOLUME_SETTINGS");
    xml.setAttribute ("mode", modeNames[modeParam->getIndex()]);
    for (auto* p : { positionParam, minVolumeParam, riseParam, sensitivityParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void VolumeNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("VOLUME_SETTINGS"))
        return;

    const int mode = modeNames.indexOf (xml->getStringAttribute ("mode"));
    modeParam->set ((float) juce::jmax (0, mode));
    for (auto* p : { positionParam, minVolumeParam, riseParam, sensitivityParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
}
