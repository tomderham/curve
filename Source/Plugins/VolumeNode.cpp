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
const juce::StringArray VolumeNode::curveNames { "Linear", "Audio", "Steep" };
const juce::StringArray VolumeNode::restartNames { "After Pause", "Every Note" };

namespace
{
    const juce::Colour accentColour (0xff9fd27a);   // a soft green

    juce::String decibelText (double db)
    {
        return (db > -0.05 ? juce::String ("0.0") : juce::String (db, 1)) + " dB";
    }
}

//==============================================================================
/*  The Volume's window: Pedal or Swell, Curve, Position and Min Volume, Rise and Sensitivity, a meter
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
            "Position sets the level, for an expression pedal",
            "Each new note fades in from silence"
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

        curveLabel.setText ("Curve", juce::dontSendNotification);
        curveLabel.setFont (juce::FontOptions (11.0f));
        curveLabel.setJustificationType (juce::Justification::centredRight);
        curveLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (curveLabel);

        const std::array<const char*, 3> curveTips {
            "The level follows the pedal or the swell evenly",
            "Like a pedal's audio taper: more of the loudness comes late",
            "Most of the loudness comes near the end"
        };
        for (size_t i = 0; i < curveButtons.size(); ++i)
        {
            auto& b = curveButtons[i];
            b.setButtonText (VolumeNode::curveNames[(int) i]);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
            b.setColour (juce::TextButton::buttonOnColourId, accentColour);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            b.setTooltip (curveTips[i]);
            content.addAndMakeVisible (b);
        }

        restartLabel.setText ("Restart", juce::dontSendNotification);
        restartLabel.setFont (juce::FontOptions (11.0f));
        restartLabel.setJustificationType (juce::Justification::centred);
        restartLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (restartLabel);

        const std::array<const char*, 2> restartTips {
            "Swell again only once the sound has stopped",
            "Swell again on each new note, even over a ringing one"
        };
        for (size_t i = 0; i < restartButtons.size(); ++i)
        {
            auto& b = restartButtons[i];
            b.setButtonText (VolumeNode::restartNames[(int) i]);
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnBottom : juce::Button::ConnectedOnTop);
            b.setColour (juce::TextButton::buttonOnColourId, accentColour);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            b.setTooltip (restartTips[i]);
            content.addChildComponent (b);
        }

        setUpKnob (positionSlider, positionLabel, "Position", 100.0,
                   "Volume, from heel down at 0% to toe down at 100%");
        setUpKnob (minVolumeSlider, minVolumeLabel, "Min Volume", (double) VolumeDsp::minVolumeFloorDb - 1.0,
                   "Level with the pedal at the heel");
        setUpKnob (riseSlider, riseLabel, "Rise", 0.6, "How long each note takes to fade in");
        setUpKnob (sensitivitySlider, sensitivityLabel, "Sensitivity",
                   -45.0, "Lower catches softer notes");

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

        curveLabel.setBounds (176, Curve::Faceplate::Layout::tabsTop, 44, 24);
        for (size_t i = 0; i < curveButtons.size(); ++i)
            curveButtons[i].setBounds (222 + (int) i * 52, Curve::Faceplate::Layout::tabsTop, 52, 24);

        // Only the mode's controls: Swell's fill the four slots, Pedal's two knobs are centered
        const bool swell = isSwell();
        int left = 10 + (swell ? 0 : slotWidth);
        const auto place = [&] (juce::Slider& slider, juce::Label& label)
        {
            Curve::Faceplate::Layout::placeKnob (slider, label, left, knobTop, slotWidth);
            left += slotWidth;
        };
        place (positionSlider, positionLabel);
        if (swell)
        {
            place (riseSlider, riseLabel);
            place (sensitivitySlider, sensitivityLabel);
            restartLabel.setBounds (left, knobTop, slotWidth, 16);
            for (size_t i = 0; i < restartButtons.size(); ++i)
                restartButtons[i].setBounds (left + 2, knobTop + 28 + (int) i * 24, slotWidth - 4, 24);
        }
        else
        {
            place (minVolumeSlider, minVolumeLabel);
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
        // The size it is in every effect, beside the controls: centred on their height
        namespace L = Curve::Faceplate::Layout;
        return { content.getWidth() - 10 - L::footswitchWidth, (L::tabsTop + baseHeight - 12 - L::footswitchHeight) / 2, L::footswitchWidth, L::footswitchHeight };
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
            c->setVisible (swell);
        restartLabel.setVisible (swell);
        for (auto& b : restartButtons)
            b.setVisible (swell);
        minVolumeSlider.setVisible (! swell);
        minVolumeLabel.setVisible (! swell);
        meter.setTooltip (swell ? "Current gain" : "The gain now");

        const int numLive = swell ? 2 : 1;
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (numLive), liveNarrowSize (numLive));
    }

    VolumeNode& node;
    juce::Label titleLabel, curveLabel, restartLabel, positionLabel, minVolumeLabel, riseLabel, sensitivityLabel;
    std::array<juce::TextButton, 2> modeButtons;
    std::array<juce::TextButton, 3> curveButtons;
    std::array<juce::TextButton, 2> restartButtons;
    juce::Slider positionSlider, minVolumeSlider, riseSlider, sensitivitySlider;
    GainMeter meter { node };

    InternalChoiceButtonsBinding modeBinding { node.getModeParameter(), { &modeButtons[0], &modeButtons[1] }, 1 };
    InternalChoiceButtonsBinding curveBinding { node.getCurveParameter(), { &curveButtons[0], &curveButtons[1], &curveButtons[2] }, 2 };
    InternalChoiceButtonsBinding restartBinding { node.getRestartParameter(), { &restartButtons[0], &restartButtons[1] }, 3 };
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
    curveParam = add (InternalParameter::makeChoice ("curve", "Curve", curveNames, audio));   // after bypass: added later
    restartParam = add (InternalParameter::makeChoice ("restart", "Restart", restartNames, VolumeDsp::afterPause));

    for (auto* p : { modeParam, restartParam, bypassParam })
        p->addListener (this);
    setLatencySamples (0);

    presets.attach (*this);
}

VolumeNode::~VolumeNode()
{
    for (auto* p : { modeParam, restartParam, bypassParam })
        p->removeListener (this);
    cancelPendingUpdate();
}

void VolumeNode::handleAsyncUpdate()
{
    setLatencySamples (VolumeDsp::latencySamples (currentSampleRate, getControls()));
}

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
    c.curve = curveParam->getIndex();
    c.restart = restartParam->getIndex();
    c.position = positionParam->get() / 100.0;
    c.minVolumeDb = minVolumeParam->get();
    c.riseSeconds = riseParam->get();
    c.sensitivityDb = sensitivityParam->get();
    c.active = ! bypassParam->isOn();
    return c;
}

void VolumeNode::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    volume.setControls (getControls());
    volume.prepare (currentSampleRate, getMainBusNumInputChannels());
    handleAsyncUpdate();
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
    xml.setAttribute ("curve", curveNames[curveParam->getIndex()]);
    xml.setAttribute ("restart", restartNames[restartParam->getIndex()]);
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
    const int curve = curveNames.indexOf (xml->getStringAttribute ("curve"));
    curveParam->set ((float) (curve >= 0 ? curve : VolumeDsp::audio));
    restartParam->set ((float) juce::jmax (0, restartNames.indexOf (xml->getStringAttribute ("restart"))));
    for (auto* p : { positionParam, minVolumeParam, riseParam, sensitivityParam })
        p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));
    bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
}
