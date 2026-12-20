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

#include "PhaserNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"

//==============================================================================
class PhaserEditor final : public Curve::ScalingEditor,
                           private juce::Timer
{
public:
    explicit PhaserEditor (PhaserNode& owner)
        : ScalingEditor (owner, 400, 340, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (graph);

        titleLabel.setText ("Phaser", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments ({ &jfetButton, &opticalButton, &otaButton });
        jfetButton.setTooltip ("Four stages swept by JFETs. Modeled on the circuit of a classic 1970s phaser");
        opticalButton.setTooltip ("Ten stages, six swept by light-dependent resistors. Modeled on the circuit of a classic 1970s phaser");
        otaButton.setTooltip ("Four stages built around OTAs. Modeled on the circuit of a classic 1970s phaser");

        setUpKnob (jfetSpeedSlider, jfetSpeedLabel, "Speed", 50.0, "LFO speed, one sweep every 7 seconds to 8 a second");
        setUpKnob (opticalSpeedSlider, opticalSpeedLabel, "Speed", 50.0, "LFO speed, one sweep every 10 seconds to 10 a second");
        setUpKnob (otaRateSlider, otaRateLabel, "Rate", 50.0, "LFO speed, one sweep every 11 seconds to 16 a second; a third slower with Color on");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "How hard the signal drives the circuit; the level is compensated");

        feedbackButton.setTooltip ("Feeds the last stage back into the second, as the pedal's later version does, for a stronger sweep");
        colorButton.setTooltip ("Feeds the output back to the input, for a deep, resonant sweep. Also widens the sweep and slows the LFO");
        content.addChildComponent (feedbackButton);
        content.addChildComponent (colorButton);

        intensityLabel.setText ("Intensity", juce::dontSendNotification);
        intensityLabel.setFont (juce::FontOptions (11.0f));
        intensityLabel.setJustificationType (juce::Justification::centred);
        intensityLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (intensityLabel);

        setUpSegments ({ &intensityButtons[0], &intensityButtons[1], &intensityButtons[2], &intensityButtons[3] });
        intensityButtons[0].setTooltip ("Narrow sweep");
        intensityButtons[1].setTooltip ("Wide sweep");
        intensityButtons[2].setTooltip ("Narrow sweep, with feedback");
        intensityButtons[3].setTooltip ("Wide sweep, with feedback");

        sweepLabel.setFont (juce::FontOptions (9.0f));
        sweepLabel.setJustificationType (juce::Justification::centredRight);
        sweepLabel.setBorderSize ({});
        sweepLabel.setColour (juce::Label::textColourId, Curve::Colours::text.withAlpha (0.8f));
        sweepLabel.setTooltip ("The swept stages' corner frequency right now");
        content.addAndMakeVisible (sweepLabel);

        // The pedals' knobs as on a pedal; Drive, Curve's own, keeps Curve's
        for (auto* slider : { &jfetSpeedSlider, &opticalSpeedSlider, &otaRateSlider })
            slider->setLookAndFeel (&knobLook);

        modelBinding.onParameterChanged = [this] { showModel(); };
        colorBinding.onParameterChanged = [this] { otaRateSlider.updateText(); };   // the rate shown depends on Color
        showModel();
        setSwitchingSizes ({ 400, 340 }, liveWideSize (3), liveNarrowSize (3));   // the most columns a model has
        openAtBaseSize();
        startTimerHz (15);
    }

    ~PhaserEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            // The pedal's knob, and its switch beside it, if it has one
            const auto model = node.getModel();
            std::vector<LiveColumn> columns { { { jfetSpeedSlider, jfetSpeedLabel }, { opticalSpeedSlider, opticalSpeedLabel }, { otaRateSlider, otaRateLabel } } };
            columns.resize ((size_t) numLiveColumns (model));
            layoutLiveControls (columns);

            if (model == PhaserNode::Model::optical)
            {
                auto area = getLiveColumns (1, 2);
                intensityLabel.setBounds (area.removeFromTop (16));
                area = area.withSizeKeepingCentre (4 * 40, 24).translated (0, -10);    // level with the knob, over its value
                for (auto& b : intensityButtons)
                    b.setBounds (area.removeFromLeft (40));
            }
            else if (model == PhaserNode::Model::ota)
            {
                colorButton.setBounds (getLiveColumns (1, 1).withTrimmedTop (16).withSizeKeepingCentre (72, 22).translated (0, -10));
            }
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);
        const int segmentWidth = 90;
        int x = width / 2 - 3 * segmentWidth / 2;
        for (auto* b : { &jfetButton, &opticalButton, &otaButton })
        {
            b->setBounds (x, 46, segmentWidth, 22);
            x += segmentWidth;
        }

        // The pedal's panel: the model, the stages' sweep and its controls; Curve's own below it
        graph.setBounds (content.getLocalBounds());
        graph.setAreas ({ 6, 38, width - 12, 200 }, { 14, 76, width - 28, 58 });
        graph.toBack();

        // The pedal's knob, and its switches beside it
        const int knobLeft = 10 + juce::roundToInt (0.75f * slotWidth);
        for (auto* l : { &jfetSpeedLabel, &opticalSpeedLabel, &otaRateLabel })
            l->setBounds (knobLeft, 138, slotWidth, 16);
        for (auto* k : { &jfetSpeedSlider, &opticalSpeedSlider, &otaRateSlider })
            k->setBounds (knobLeft + 4, 154, slotWidth - 8, 80);

        const int switchesCentre = 10 + juce::roundToInt (2.5f * slotWidth);
        feedbackButton.setBounds (switchesCentre - 50, 180, 110, 20);
        colorButton.setBounds (switchesCentre - 50, 180, 110, 20);
        intensityLabel.setBounds (switchesCentre - slotWidth, 138, 2 * slotWidth, 16);
        for (int i = 0; i < 4; ++i)
            intensityButtons[i].setBounds (switchesCentre - 80 + 40 * i, 178, 40, 24);

        // Curve's own
        driveLabel.setBounds (10, 244, slotWidth, 16);
        driveSlider.setBounds (14, 260, slotWidth - 8, 60);

        // The corner now, over the sweep's plot
        sweepLabel.setBounds (graph.getPlotArea().removeFromTop (12).removeFromRight (150));
    }

private:
    static constexpr int slotWidth = 95;   // four slots across the base width

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 3 * slotWidth, 240, slotWidth, 86 };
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

    /** The reduced layout's columns: the knob, then Optical's Intensity, which takes two, or OTA's Color. */
    static int numLiveColumns (PhaserNode::Model model)
    {
        return model == PhaserNode::Model::optical ? 3 : model == PhaserNode::Model::ota ? 2 : 1;
    }

    /** Each model takes the colour of the pedal it's modeled on. */
    static juce::Colour modelColour (PhaserNode::Model model)
    {
        switch (model)
        {
            case PhaserNode::Model::jfet:    return juce::Colour (0xffe8772e);   // orange
            case PhaserNode::Model::optical: return juce::Colour (0xff6f8fa8);   // slate blue-grey
            case PhaserNode::Model::ota:     return juce::Colour (0xffb84a4a);   // red on silver
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (PhaserNode::Model model)
    {
        switch (model)
        {
            case PhaserNode::Model::jfet:    return "JFET Phaser";
            case PhaserNode::Model::optical: return "Optical Phaser";
            case PhaserNode::Model::ota:     return "OTA Phaser";
        }
        return {};
    }

    void showModel()
    {
        const auto model = node.getModel();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (modelName (model));

        for (auto* slider : { &jfetSpeedSlider, &opticalSpeedSlider, &otaRateSlider, &driveSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }

        for (auto* b : { &feedbackButton, &colorButton })
            b->setColour (juce::ToggleButton::tickColourId, colour);

        for (auto* b : { &jfetButton, &opticalButton, &otaButton,
                         &intensityButtons[0], &intensityButtons[1], &intensityButtons[2], &intensityButtons[3] })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        const bool isJfet = model == PhaserNode::Model::jfet;
        const bool isOptical = model == PhaserNode::Model::optical;
        const bool isOta = model == PhaserNode::Model::ota;

        for (auto* c : std::initializer_list<juce::Component*> { &jfetSpeedSlider, &jfetSpeedLabel, &feedbackButton })
            c->setVisible (isJfet);

        for (auto* c : std::initializer_list<juce::Component*> { &opticalSpeedSlider, &opticalSpeedLabel, &intensityLabel,
                                                                 &intensityButtons[0], &intensityButtons[1], &intensityButtons[2], &intensityButtons[3] })
            c->setVisible (isOptical);

        for (auto* c : std::initializer_list<juce::Component*> { &otaRateSlider, &otaRateLabel, &colorButton })
            c->setVisible (isOta);

        driveSlider.setVisible (true);
        driveLabel.setVisible (true);

        const int numLive = numLiveColumns (model);
        setBaseSizes ({ 400, 340 }, {}, liveWideSize (numLive), liveNarrowSize (numLive));
        showSweep();
    }

    static juce::String hzText (double hz)
    {
        return hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
    }

    /** The controls that shape the sweep, with the model, to see when it needs drawing again. */
    std::array<float, 7> sweepKey() const
    {
        return { (float) node.getModel(), node.getJfetSpeedParameter().get(), node.getFeedbackParameter().isOn() ? 1.0f : 0.0f,
                 node.getOpticalSpeedParameter().get(), (float) node.getIntensityParameter().getIndex(),
                 node.getOtaRateParameter().get(), node.getColorParameter().isOn() ? 1.0f : 0.0f };
    }

    void showSweep()
    {
        shownKey = sweepKey();
        const auto model = node.getModel();
        auto hz = node.previewStageHz (Curve::Faceplate::GraphPanel::seconds, 400);
        const auto [lowest, highest] = std::minmax_element (hz.begin(), hz.end());
        const juce::String stages = model == PhaserNode::Model::jfet    ? "4 stages swept by JFETs"
                                  : model == PhaserNode::Model::optical ? "10 stages, 6 swept by LDRs"
                                                                        : "4 OTA stages";
        const auto caption = stages + ": corner " + hzText (*lowest) + " to " + hzText (*highest);
        graph.setTrace (std::move (hz), PhaserNode::stageRange (model), Curve::Faceplate::GraphPanel::Scale::hertz(), modelColour (model), caption);
    }

    void timerCallback() override
    {
        if (sweepKey() != shownKey)
            showSweep();

        const double hz = node.getStageHz();
        const auto text = hz > 0.0 ? "Now " + (hz >= 1000.0 ? juce::String (hz / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz")
                                   : juce::String();
        if (sweepLabel.getText() != text)
            sweepLabel.setText (text, juce::dontSendNotification);
    }

    PhaserNode& node;
    Curve::Faceplate::KnobLook knobLook { Curve::Faceplate::KnobLook::Kind::pedal };   // before the sliders, so it outlives them
    Curve::Faceplate::GraphPanel graph;
    std::array<float, 7> shownKey {};
    juce::Label titleLabel;
    juce::TextButton jfetButton { "JFET" }, opticalButton { "Optical" }, otaButton { "OTA" };
    juce::ToggleButton feedbackButton { "Feedback" }, colorButton { "Color" };
    juce::TextButton intensityButtons[4] { juce::TextButton ("1"), juce::TextButton ("2"), juce::TextButton ("3"), juce::TextButton ("4") };
    juce::Slider jfetSpeedSlider, opticalSpeedSlider, otaRateSlider, driveSlider;
    juce::Label jfetSpeedLabel, opticalSpeedLabel, otaRateLabel, driveLabel, intensityLabel;
    juce::Label sweepLabel;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &jfetButton, &opticalButton, &otaButton }, 1 };
    InternalSliderBinding jfetSpeedBinding    { node.getJfetSpeedParameter(), jfetSpeedSlider };
    InternalButtonBinding feedbackBinding     { node.getFeedbackParameter(), feedbackButton };
    InternalSliderBinding opticalSpeedBinding { node.getOpticalSpeedParameter(), opticalSpeedSlider };
    InternalChoiceButtonsBinding intensityBinding { node.getIntensityParameter(),
                                                    { &intensityButtons[0], &intensityButtons[1], &intensityButtons[2], &intensityButtons[3] }, 2 };
    InternalSliderBinding otaRateBinding      { node.getOtaRateParameter(), otaRateSlider };
    InternalButtonBinding colorBinding        { node.getColorParameter(), colorButton };
    InternalSliderBinding driveBinding        { node.getDriveParameter(), driveSlider };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
namespace
{
    /** The 0-100% position where a monotonic function of the 0-1 position gives value (clamped to its ends). */
    float positionFor (double value, const std::function<double (double)>& atPosition)
    {
        const bool rising = atPosition (1.0) > atPosition (0.0);
        double low = 0.0, high = 1.0;
        for (int i = 0; i < 40; ++i)
        {
            const double mid = 0.5 * (low + high);
            ((atPosition (mid) < value) == rising ? low : high) = mid;
        }
        return (float) (100.0 * 0.5 * (low + high));
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> PhaserNode::makeFactoryPresets()
{
    return {
        { "Classic Swirl",  { { "model", "JFET" }, { "jfetSpeed", 35.0 } } },
        { "Vocal Phase",    { { "model", "JFET" }, { "jfetSpeed", 25.0 }, { "feedback", true } } },
        { "Slow Optical",   { { "model", "Optical" }, { "opticalSpeed", 20.0 }, { "intensity", "2" } } },
        { "Liquid Optical", { { "model", "Optical" }, { "opticalSpeed", 40.0 }, { "intensity", "4" } } },
        { "Deep OTA",       { { "model", "OTA" }, { "otaRate", 30.0 }, { "color", true } } },
        { "Fast Warble",    { { "model", "OTA" }, { "otaRate", 75.0 } } },
    };
}

PhaserNode::PhaserNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "JFET", "Optical", "OTA" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    jfetSpeedParam = addRate ("jfetSpeed", "JFET Speed", 50.0f, &PhaserDsp::Jfet::lfoHz);

    auto feedback = InternalParameter::makeBool ("feedback", "Feedback", false);
    feedbackParam = feedback.get();
    addHostedParameter (std::move (feedback));

    opticalSpeedParam = addRate ("opticalSpeed", "Optical Speed", 50.0f, &PhaserDsp::Optical::lfoHz);

    auto intensity = InternalParameter::makeChoice ("intensity", "Intensity", { "1", "2", "3", "4" }, 1);
    intensityParam = intensity.get();
    addHostedParameter (std::move (intensity));

    // Color changes the LFO too, so the rate shown follows it
    otaRateParam = addRate ("otaRate", "OTA Rate", 50.0f, [this] (double rate)
    {
        return PhaserDsp::Ota::lfoHz (rate, colorParam != nullptr && colorParam->isOn());
    });

    auto color = InternalParameter::makeBool ("color", "Color", false);
    colorParam = color.get();
    addHostedParameter (std::move (color));

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
        auto drive = std::make_unique<InternalParameter> ("drive", "Drive", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, options);
        driveParam = drive.get();
        addHostedParameter (std::move (drive));
    }

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    presets.attach (*this);
}

PhaserNode::~PhaserNode() = default;

InternalParameter* PhaserNode::addRate (const juce::String& id, const juce::String& name, float defaultPercent, std::function<double (double)> hz)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [hz] (float v) { return juce::String (hz (v / 100.0), 2) + " Hz"; };
    options.textToValue = [hz] (const juce::String& text)
    {
        const auto t = text.trim();
        if (t.endsWithChar ('%'))
            return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
        return positionFor (t.getDoubleValue(), hz);
    };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

PhaserDsp::JfetControls PhaserNode::jfetControls() const
{
    PhaserDsp::JfetControls j;
    j.speed = jfetSpeedParam->get() / 100.0;
    j.feedback = feedbackParam->isOn();
    j.driveDb = driveParam->get();
    return j;
}

PhaserDsp::OpticalControls PhaserNode::opticalControls() const
{
    PhaserDsp::OpticalControls o;
    o.speed = opticalSpeedParam->get() / 100.0;
    o.intensity = juce::jlimit (0, 3, intensityParam->getIndex());
    o.driveDb = driveParam->get();
    return o;
}

PhaserDsp::OtaControls PhaserNode::otaControls() const
{
    PhaserDsp::OtaControls t;
    t.rate = otaRateParam->get() / 100.0;
    t.color = colorParam->isOn();
    t.driveDb = driveParam->get();
    return t;
}

void PhaserNode::updateControls()
{
    jfet.setControls (jfetControls());
    optical.setControls (opticalControls());
    ota.setControls (otaControls());
}

std::vector<double> PhaserNode::previewStageHz (double seconds, int points) const
{
    switch (getModel())
    {
        case Model::jfet:    return PhaserDsp::previewStageHz<PhaserDsp::Jfet> (jfetControls(), seconds, points);
        case Model::optical: return PhaserDsp::previewStageHz<PhaserDsp::Optical> (opticalControls(), seconds, points);
        case Model::ota:     return PhaserDsp::previewStageHz<PhaserDsp::Ota> (otaControls(), seconds, points);
    }
    return {};
}

juce::Range<double> PhaserNode::stageRange (Model model)
{
    // The sweeps at their widest and fastest, over a few cycles; worked out once
    static const std::array<juce::Range<double>, 3> ranges = []
    {
        std::array<juce::Range<double>, 3> r;
        const auto add = [] (juce::Range<double>& range, const std::vector<double>& hz)
        {
            for (auto v : hz)
                range = range.getStart() <= 0.0 ? juce::Range<double> (v, v) : range.getUnionWith (v);
        };
        for (bool feedback : { false, true })
        {
            PhaserDsp::JfetControls j;
            j.speed = 1.0;
            j.feedback = feedback;
            add (r[(size_t) Model::jfet], PhaserDsp::previewStageHz<PhaserDsp::Jfet> (j, 2.0, 800));
        }
        for (int intensity = 0; intensity < 4; ++intensity)
        {
            PhaserDsp::OpticalControls o;
            o.speed = 1.0;
            o.intensity = intensity;
            add (r[(size_t) Model::optical], PhaserDsp::previewStageHz<PhaserDsp::Optical> (o, 2.0, 800));
        }
        for (bool color : { false, true })
        {
            PhaserDsp::OtaControls t;
            t.rate = 1.0;
            t.color = color;
            add (r[(size_t) Model::ota], PhaserDsp::previewStageHz<PhaserDsp::Ota> (t, 2.0, 800));
        }
        return r;
    }();
    return ranges[(size_t) juce::jlimit (0, 2, (int) model)];
}

void PhaserNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls();
    runningModel = getModel();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (juce::jmax (1, getTotalNumInputChannels()), juce::jmax (1, samplesPerBlock));

    const int channels = juce::jmax (1, getTotalNumInputChannels());
    jfet.prepare (currentSampleRate, channels);
    optical.prepare (currentSampleRate, channels);
    ota.prepare (currentSampleRate, channels);
}

void PhaserNode::releaseResources()
{
}

void PhaserNode::reset()
{
    updateControls();
    jfet.reset();
    optical.reset();
    ota.reset();
}

void PhaserNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    updateControls();

    // A model switched to starts afresh, at the start of its LFO's cycle
    const auto model = getModel();
    if (model != runningModel)
    {
        runningModel = model;
        resetModel (model);
    }

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: afresh, as when the pedal is switched on
    if (! bypassed && bypassMix >= 1.0f)
        resetModel (model);

    if (! bypassed && bypassMix <= 0.0f)
    {
        processModel (model, buffer.getArrayOfWritePointers(), numChannels, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        juce::AudioBuffer<float> piece (data, numChannels, start, length);
        processModel (model, piece.getArrayOfWritePointers(), numChannels, length);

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

double PhaserNode::getStageHz() const noexcept
{
    switch (getModel())
    {
        case Model::optical: return optical.getStageHz();
        case Model::ota:     return ota.getStageHz();
        case Model::jfet:    break;
    }
    return jfet.getStageHz();
}

void PhaserNode::resetModel (Model model)
{
    if (model == Model::optical)
        optical.reset();
    else if (model == Model::ota)
        ota.reset();
    else
        jfet.reset();
}

void PhaserNode::processModel (Model model, float* const* data, int numChannels, int numSamples)
{
    if (model == Model::optical)
        optical.process (data, numChannels, numSamples);
    else if (model == Model::ota)
        ota.process (data, numChannels, numSamples);
    else
        jfet.process (data, numChannels, numSamples);
}

juce::AudioProcessorEditor* PhaserNode::createEditor()
{
    return new PhaserEditor (*this);
}

bool PhaserNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void PhaserNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Phaser";
    description.uniqueId = 0x50485352; // "PHSR"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void PhaserNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("PHASER_SETTINGS");
    const auto model = getModel();
    xml.setAttribute ("model", model == Model::ota ? "ota" : model == Model::optical ? "optical" : "jfet");
    xml.setAttribute ("jfetSpeed", (double) jfetSpeedParam->get());
    xml.setAttribute ("feedback", feedbackParam->isOn());
    xml.setAttribute ("opticalSpeed", (double) opticalSpeedParam->get());
    xml.setAttribute ("intensity", intensityParam->getIndex() + 1);
    xml.setAttribute ("otaRate", (double) otaRateParam->get());
    xml.setAttribute ("color", colorParam->isOn());
    xml.setAttribute ("drive", (double) driveParam->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void PhaserNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("PHASER_SETTINGS"))
        {
            const auto model = xml->getStringAttribute ("model", "jfet");
            modelParam->set (model == "ota" ? 2.0f : model == "optical" ? 1.0f : 0.0f);
            jfetSpeedParam->set ((float) xml->getDoubleAttribute ("jfetSpeed", 50.0));
            feedbackParam->set (xml->getBoolAttribute ("feedback", false) ? 1.0f : 0.0f);
            opticalSpeedParam->set ((float) xml->getDoubleAttribute ("opticalSpeed", 50.0));
            intensityParam->set ((float) (juce::jlimit (1, 4, xml->getIntAttribute ("intensity", 2)) - 1));
            otaRateParam->set ((float) xml->getDoubleAttribute ("otaRate", 50.0));
            colorParam->set (xml->getBoolAttribute ("color", false) ? 1.0f : 0.0f);
            driveParam->set ((float) xml->getDoubleAttribute ("drive", 0.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
