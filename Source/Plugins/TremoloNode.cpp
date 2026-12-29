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

#include "TremoloNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"

//==============================================================================
class TremoloEditor final : public Curve::ScalingEditor,
                            private juce::Timer
{
public:
    explicit TremoloEditor (TremoloNode& owner)
        : ScalingEditor (owner, 400, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (graph);

        titleLabel.setText ("Tremolo", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments ({ &vcaButton, &opticalButton, &harmonicButton });
        vcaButton.setTooltip ("Smooth throb to hard chop");
        opticalButton.setTooltip ("Deep, pulsing throb");
        harmonicButton.setTooltip ("Soft swirl between the lows and the highs");

        setUpKnob (rateSlider, rateLabel, "Rate", 50.0, "Tremolo speed");
        setUpKnob (waveSlider, waveLabel, "Wave", 50.0, "Smooth to choppy");
        setUpKnob (depthSlider, depthLabel, "Depth", 50.0, "How far the level dips");
        setUpKnob (opticalSpeedSlider, opticalSpeedLabel, "Speed", 50.0, "Tremolo speed");
        setUpKnob (opticalIntensitySlider, opticalIntensityLabel, "Intensity", 50.0, "How far the level dips");
        setUpKnob (harmonicSpeedSlider, harmonicSpeedLabel, "Speed", 50.0, "Tremolo speed");
        setUpKnob (harmonicIntensitySlider, harmonicIntensityLabel, "Intensity", 50.0, "How far the lows and highs rise and fall");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "Higher adds warmth and compression, at a matched level");
        setUpKnob (divisionSlider, divisionLabel, "Rate", 6.0, "Speed, as a note value");

        syncButton.setTooltip ("Follow the tempo, with the speed as a note value");
        content.addAndMakeVisible (syncButton);

        rateReadout.setTooltip ("Current speed");
        content.addAndMakeVisible (rateReadout);

        // The hardware's knobs as on a pedal or an amp, and Sync's note value, in the rate's
        // place; Curve's own (Drive) keeps Curve's
        for (auto* slider : { &rateSlider, &divisionSlider, &waveSlider, &depthSlider, &opticalSpeedSlider, &opticalIntensitySlider,
                              &harmonicSpeedSlider, &harmonicIntensitySlider })
            slider->setLookAndFeel (&knobLook);

        modelBinding.onParameterChanged = [this] { showModel(); };
        syncBinding.onParameterChanged = [this] { showModel(); };
        showModel();
        setSwitchingSizes ({ 400, baseHeight }, liveWideSize (3), liveNarrowSize (3));   // the most knobs a model has
        openAtBaseSize();
        timerCallback();
        startTimerHz (15);
    }

    ~TremoloEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            layoutLiveControls (liveColumns());
            return;
        }

        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        L::placeTabs ({ &vcaButton, &opticalButton, &harmonicButton }, width, 90);

        // The hardware's panel: the model, its level over time and its controls; Curve's own below it
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width));
        graph.toBack();

        const auto place = [] (juce::Slider& slider, juce::Label& label, float slot) { L::placeKnobInSlot (slider, label, slot, slotWidth); };

        // The pedal's three knobs, or the amp's two, centred
        place (rateSlider, rateLabel, 0.5f);
        place (waveSlider, waveLabel, 1.5f);
        place (depthSlider, depthLabel, 2.5f);
        place (opticalSpeedSlider, opticalSpeedLabel, 1.0f);
        place (opticalIntensitySlider, opticalIntensityLabel, 2.0f);
        place (harmonicSpeedSlider, harmonicSpeedLabel, 1.0f);
        place (harmonicIntensitySlider, harmonicIntensityLabel, 2.0f);
        place (divisionSlider, divisionLabel, node.getModel() == TremoloNode::Model::vca ? 0.5f : 1.0f);

        // Curve's own: Sync, and Drive for the harmonic model
        syncButton.setBounds (14, 266, slotWidth, 22);
        L::placeKnobInSlot (driveSlider, driveLabel, 1.0f, slotWidth, panelBottom + L::belowGap, L::ownKnobHeight);

        // The rate now, over the plot
        rateReadout.setBounds (graph.getPlotArea().removeFromTop (12).removeFromRight (220));
    }

private:
    static constexpr int slotWidth = 95;   // four slots across the base width
    static constexpr int panelBottom = 238, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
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

    /** Each model takes a colour from what it's modeled on. */
    static juce::Colour modelColour (TremoloNode::Model model)
    {
        switch (model)
        {
            case TremoloNode::Model::vca:      return juce::Colour (0xff3aa58a);   // green
            case TremoloNode::Model::optical:  return juce::Colour (0xff8fb8c9);   // silver-blue on black
            case TremoloNode::Model::harmonic: return juce::Colour (0xffc08a55);   // brown and tan
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (TremoloNode::Model model)
    {
        switch (model)
        {
            case TremoloNode::Model::vca:      return "VCA Tremolo";
            case TremoloNode::Model::optical:  return "Optical Tremolo";
            case TremoloNode::Model::harmonic: return "Harmonic Tremolo";
        }
        return {};
    }

    /** The hardware's own knobs, for the reduced layout, the note value in the rate's place. */
    std::vector<LiveColumn> liveColumns()
    {
        switch (node.getModel())
        {
            case TremoloNode::Model::vca:
                return { { { rateSlider, rateLabel }, { divisionSlider, divisionLabel } }, { { waveSlider, waveLabel } }, { { depthSlider, depthLabel } } };
            case TremoloNode::Model::optical:
                return { { { opticalSpeedSlider, opticalSpeedLabel }, { divisionSlider, divisionLabel } }, { { opticalIntensitySlider, opticalIntensityLabel } } };
            case TremoloNode::Model::harmonic:
                return { { { harmonicSpeedSlider, harmonicSpeedLabel }, { divisionSlider, divisionLabel } }, { { harmonicIntensitySlider, harmonicIntensityLabel } } };
        }
        return {};
    }

    void showModel()
    {
        const auto model = node.getModel();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (modelName (model));

        for (auto* slider : { &rateSlider, &waveSlider, &depthSlider, &opticalSpeedSlider, &opticalIntensitySlider,
                              &harmonicSpeedSlider, &harmonicIntensitySlider, &driveSlider, &divisionSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        syncButton.setColour (juce::ToggleButton::tickColourId, colour);
        for (auto* b : { &vcaButton, &opticalButton, &harmonicButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        const bool synced = node.getSyncParameter().isOn();
        const bool isVca = model == TremoloNode::Model::vca;
        const bool isOptical = model == TremoloNode::Model::optical;
        const bool isHarmonic = model == TremoloNode::Model::harmonic;

        const auto show = [] (bool visible, std::initializer_list<juce::Component*> components)
        {
            for (auto* c : components)
                c->setVisible (visible);
        };
        show (isVca && ! synced,      { &rateSlider, &rateLabel });
        show (isOptical && ! synced,  { &opticalSpeedSlider, &opticalSpeedLabel });
        show (isHarmonic && ! synced, { &harmonicSpeedSlider, &harmonicSpeedLabel });
        show (synced,                 { &divisionSlider, &divisionLabel });
        show (isVca,                  { &waveSlider, &waveLabel, &depthSlider, &depthLabel });
        show (isOptical,              { &opticalIntensitySlider, &opticalIntensityLabel });
        show (isHarmonic,             { &harmonicIntensitySlider, &harmonicIntensityLabel, &driveSlider, &driveLabel });

        // Laid out again: Sync's note value takes the rate knob's place, which differs by model
        const int numLive = (int) liveColumns().size();
        setBaseSizes ({ 400, baseHeight }, {}, liveWideSize (numLive), liveNarrowSize (numLive));
        graph.setColour (colour);
        // A tan panel would be brown: charcoal instead
        graph.setPanelTint (isHarmonic ? Curve::Faceplate::charcoal : juce::Colours::transparentBlack);
        requestPicture();
    }

    /** What shapes the picture, to see when it needs working out again. */
    std::array<float, 12> pictureKey() const
    {
        return { (float) node.getModel(), node.getRateParameter().get(), node.getWaveParameter().get(), node.getDepthParameter().get(),
                 node.getOpticalSpeedParameter().get(), node.getOpticalIntensityParameter().get(), node.getHarmonicSpeedParameter().get(),
                 node.getHarmonicIntensityParameter().get(), node.getHarmonicDriveParameter().get(),
                 node.getSyncParameter().isOn() ? 1.0f : 0.0f, (float) node.getDivisionParameter().getIndex(), (float) node.getLastBpm() };
    }

    /** The level over time, worked out on the worker: the whole model playing a steady tone. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const auto model = node.getModel();
        worker.request ([this, model]
        {
            auto worked = node.previewLevels (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, model, levels = std::move (worked)]
            {
                std::vector<Curve::Faceplate::GraphPanel::Level> lines;
                if (levels.size() == 2)
                    lines = { { levels[0], "lows (200 Hz)" }, { levels[1], "highs (2 kHz)" } };
                else if (! levels.empty())
                    lines = { { levels[0], "level" } };
                // Harmonic's highs reach about +7 dB at the top of their swing: the same scale at every Intensity
                graph.setLevels (std::move (lines), modelColour (model), {}, false, model == TremoloNode::Model::harmonic ? 2.3f : 1.0f);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();

        const double hz = node.getLfoHz();
        juce::String limit;
        if (node.isSyncHeld())
        {
            const auto model = node.getModel();
            limit = hz > 0.5 * (TremoloNode::minHz (model) + TremoloNode::maxHz (model)) ? " (its fastest)" : " (its slowest)";
        }
        rateReadout.setCaption ("Current speed" + limit + ":");
        rateReadout.setNumber (hz > 0.0 ? juce::String (hz, 2) : juce::String());    // nothing to show before it's prepared
    }

    TremoloNode& node;
    Curve::Faceplate::KnobLook knobLook { Curve::Faceplate::KnobLook::Kind::pedal };   // before the sliders, so it outlives them
    Curve::Faceplate::GraphPanel graph;
    std::array<float, 12> shownKey {};
    juce::Label titleLabel;
    juce::TextButton vcaButton { "VCA" }, opticalButton { "Optical" }, harmonicButton { "Harmonic" };
    juce::ToggleButton syncButton { "Sync" };
    juce::Slider rateSlider, waveSlider, depthSlider, opticalSpeedSlider, opticalIntensitySlider;
    juce::Slider harmonicSpeedSlider, harmonicIntensitySlider, driveSlider, divisionSlider;
    juce::Label rateLabel, waveLabel, depthLabel, opticalSpeedLabel, opticalIntensityLabel;
    juce::Label harmonicSpeedLabel, harmonicIntensityLabel, driveLabel, divisionLabel;
    Curve::Faceplate::LiveReadout rateReadout { "Current speed:", "00.00", "Hz" };

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &vcaButton, &opticalButton, &harmonicButton }, 1 };
    InternalSliderBinding rateBinding              { node.getRateParameter(), rateSlider };
    InternalSliderBinding waveBinding              { node.getWaveParameter(), waveSlider };
    InternalSliderBinding depthBinding             { node.getDepthParameter(), depthSlider };
    InternalSliderBinding opticalSpeedBinding      { node.getOpticalSpeedParameter(), opticalSpeedSlider };
    InternalSliderBinding opticalIntensityBinding  { node.getOpticalIntensityParameter(), opticalIntensitySlider };
    InternalSliderBinding harmonicSpeedBinding     { node.getHarmonicSpeedParameter(), harmonicSpeedSlider };
    InternalSliderBinding harmonicIntensityBinding { node.getHarmonicIntensityParameter(), harmonicIntensitySlider };
    InternalSliderBinding driveBinding             { node.getHarmonicDriveParameter(), driveSlider };
    InternalSliderBinding divisionBinding          { node.getDivisionParameter(), divisionSlider };
    InternalButtonBinding syncBinding              { node.getSyncParameter(), syncButton };
    InternalButtonBinding bypassBinding            { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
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

    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    /** A rate knob, 0-100%, shown in Hz from the model's law; typing Hz finds the position. */
    std::unique_ptr<InternalParameter> makeRate (const juce::String& id, const juce::String& name, double (*hzAt) (double))
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [hzAt] (float v) { return juce::String (hzAt (v / 100.0), 2) + " Hz"; };
        options.textToValue = [hzAt] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            return positionFor (t.getDoubleValue(), hzAt);
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> TremoloNode::makeFactoryPresets()
{
    return {
        { "Smooth Throb",     { { "model", "VCA" }, { "vcaRate", 35.0 }, { "vcaWave", 0.0 }, { "vcaDepth", 50.0 } } },
        { "Hard Chop",        { { "model", "VCA" }, { "vcaRate", 55.0 }, { "vcaWave", 100.0 }, { "vcaDepth", 90.0 } } },
        { "Helicopter",       { { "model", "VCA" }, { "vcaRate", 85.0 }, { "vcaWave", 80.0 }, { "vcaDepth", 100.0 } } },
        { "Amp Tremolo",      { { "model", "Optical" }, { "opticalSpeed", 40.0 }, { "opticalIntensity", 60.0 } } },
        { "Deep Pulse",       { { "model", "Optical" }, { "opticalSpeed", 25.0 }, { "opticalIntensity", 90.0 } } },
        { "Harmonic Swirl",   { { "model", "Harmonic" }, { "harmonicSpeed", 40.0 }, { "harmonicIntensity", 75.0 } } },
        { "Warm Harmonic",    { { "model", "Harmonic" }, { "harmonicSpeed", 30.0 }, { "harmonicIntensity", 85.0 }, { "harmonicDrive", 3.0 } } },
        { "Eighth Note Sync", { { "model", "VCA" }, { "sync", true }, { "division", "1/8" }, { "vcaWave", 60.0 }, { "vcaDepth", 70.0 } } },
    };
}

TremoloNode::TremoloNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "VCA", "Optical", "Harmonic" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    auto rate = makeRate ("vcaRate", "Rate", &TremoloDsp::Vca::lfoHz);
    rateParam = rate.get();
    addHostedParameter (std::move (rate));

    auto wave = makePercent ("vcaWave", "Wave", 50.0f);
    waveParam = wave.get();
    addHostedParameter (std::move (wave));

    auto depth = makePercent ("vcaDepth", "Depth", 50.0f);
    depthParam = depth.get();
    addHostedParameter (std::move (depth));

    auto opticalSpeed = makeRate ("opticalSpeed", "Optical Speed", &TremoloDsp::Optical::speedHz);
    opticalSpeedParam = opticalSpeed.get();
    addHostedParameter (std::move (opticalSpeed));

    auto opticalIntensity = makePercent ("opticalIntensity", "Optical Intensity", 50.0f);
    opticalIntensityParam = opticalIntensity.get();
    addHostedParameter (std::move (opticalIntensity));

    auto harmonicSpeed = makeRate ("harmonicSpeed", "Harmonic Speed", &TremoloDsp::Harmonic::speedHz);
    harmonicSpeedParam = harmonicSpeed.get();
    addHostedParameter (std::move (harmonicSpeed));

    auto harmonicIntensity = makePercent ("harmonicIntensity", "Harmonic Intensity", 50.0f);
    harmonicIntensityParam = harmonicIntensity.get();
    addHostedParameter (std::move (harmonicIntensity));

    {
        // From next to clean at the bottom to well past the grids' clipping at the top
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return InternalParameter::withSign (v, "dB"); };
        auto drive = std::make_unique<InternalParameter> ("harmonicDrive", "Harmonic Drive", juce::NormalisableRange<float> (-24.0f, 18.0f, 0.1f), 0.0f, options);
        harmonicDriveParam = drive.get();
        addHostedParameter (std::move (drive));
    }

    auto sync = InternalParameter::makeBool ("sync", "Sync", false);
    syncParam = sync.get();
    addHostedParameter (std::move (sync));

    juce::StringArray divisions;
    for (const auto& d : TremoloDsp::syncDivisions())
        divisions.add (d.name);
    auto division = InternalParameter::makeChoice ("division", "Division", divisions, 6);   // 1/8
    divisionParam = division.get();
    addHostedParameter (std::move (division));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    presets.attach (*this);
}

TremoloNode::~TremoloNode() = default;

double TremoloNode::minHz (Model model) noexcept
{
    switch (model)
    {
        case Model::optical:  return TremoloDsp::Optical::minHz();
        case Model::harmonic: return TremoloDsp::Harmonic::minHz();
        case Model::vca:      break;
    }
    return TremoloDsp::Vca::minHz();
}

double TremoloNode::maxHz (Model model) noexcept
{
    switch (model)
    {
        case Model::optical:  return TremoloDsp::Optical::maxHz();
        case Model::harmonic: return TremoloDsp::Harmonic::maxHz();
        case Model::vca:      break;
    }
    return TremoloDsp::Vca::maxHz();
}

TremoloDsp::VcaControls TremoloNode::vcaControls (double bpm) const
{
    TremoloDsp::VcaControls v;
    v.rate = rateParam->get() / 100.0;
    v.wave = waveParam->get() / 100.0;
    v.depth = depthParam->get() / 100.0;
    v.syncHz = syncParam->isOn() ? TremoloDsp::syncHz (divisionParam->getIndex(), bpm) : 0.0;
    return v;
}

TremoloDsp::AmpControls TremoloNode::opticalControls (double bpm) const
{
    TremoloDsp::AmpControls o;
    o.speed = opticalSpeedParam->get() / 100.0;
    o.intensity = opticalIntensityParam->get() / 100.0;
    o.syncHz = syncParam->isOn() ? TremoloDsp::syncHz (divisionParam->getIndex(), bpm) : 0.0;
    return o;
}

TremoloDsp::AmpControls TremoloNode::harmonicControls (double bpm) const
{
    TremoloDsp::AmpControls h;
    h.speed = harmonicSpeedParam->get() / 100.0;
    h.intensity = harmonicIntensityParam->get() / 100.0;
    h.driveDb = harmonicDriveParam->get();
    h.syncHz = syncParam->isOn() ? TremoloDsp::syncHz (divisionParam->getIndex(), bpm) : 0.0;
    return h;
}

std::vector<std::vector<float>> TremoloNode::previewLevels (double seconds, int points) const
{
    const double bpm = lastBpm.load();
    const auto model = getModel();
    std::vector<std::vector<float>> levels;
    switch (model)
    {
        case Model::vca:      levels = TremoloDsp::previewLevels<TremoloDsp::Vca> (vcaControls (bpm), { 1000.0 }, seconds, points); break;
        case Model::optical:  levels = TremoloDsp::previewLevels<TremoloDsp::Optical> (opticalControls (bpm), { 1000.0 }, seconds, points); break;
        case Model::harmonic: levels = TremoloDsp::previewLevels<TremoloDsp::Harmonic> (harmonicControls (bpm), { 200.0, 2000.0 }, seconds, points); break;
    }
    const float gain = trimFor (model);
    for (auto& line : levels)
        for (auto& level : line)
            level *= gain;
    return levels;
}

float TremoloNode::trimFor (Model model) const
{
    switch (model)
    {
        // Between flashes the light-dependent resistor recovers to about 46k at the slowest Speed, and
        // less at others, so the level never comes back up to the dry sound's: made up for, it just does
        case Model::optical:  return (float) (1.0 / TremoloDsp::Optical::gain (opticalIntensityParam->get() / 100.0, 46.0e3));

        // Its two bands leave the midrange about 10 dB down, and most sounds about 7
        case Model::harmonic: return 1.68f;   // +4.5 dB
        case Model::vca:      break;
    }
    return 1.0f;
}

void TremoloNode::updateControls (double bpm)
{
    const double synced = syncParam->isOn() ? TremoloDsp::syncHz (divisionParam->getIndex(), bpm) : 0.0;
    lastBpm.store (bpm);
    vca.setControls (vcaControls (bpm));
    optical.setControls (opticalControls (bpm));
    harmonic.setControls (harmonicControls (bpm));

    switch (getModel())
    {
        case Model::optical:
            syncHeld.store (synced > 0.0 && ! optical.syncInRange());
            shownHz.store (optical.currentHz());
            break;
        case Model::harmonic:
            syncHeld.store (synced > 0.0 && ! harmonic.syncInRange());
            shownHz.store (harmonic.currentHz());
            break;
        case Model::vca:
            syncHeld.store (synced > 0.0 && ! vca.syncInRange());
            shownHz.store (vca.currentHz());
            break;
    }
}

void TremoloNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    modelSwitch.prepare (sampleRate > 0.0 ? sampleRate : 48000.0);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int channels = juce::jmax (1, getTotalNumInputChannels());

    // The amp models work out their circuits' rates here, once, off the audio thread
    vca.prepare (currentSampleRate, channels);
    optical.prepare (currentSampleRate, channels);
    harmonic.prepare (currentSampleRate, channels);

    updateControls (120.0);
    runningModel = getModel();
    resetModel (runningModel);
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    partPointers.assign ((size_t) juce::jmax (channels, getTotalNumOutputChannels()), nullptr);
}

void TremoloNode::releaseResources()
{
}

void TremoloNode::reset()
{
    resetModel (getModel());
}

void TremoloNode::resetModel (Model model)
{
    switch (model)
    {
        case Model::optical:  optical.reset(); break;
        case Model::harmonic: harmonic.reset(); break;
        case Model::vca:      vca.reset(); break;
    }
    trim.reset();
}

void TremoloNode::processModel (Model model, float* const* data, int numChannels, int numSamples, const TremoloDsp::SongPosition& song)
{
    switch (model)
    {
        case Model::optical:  optical.process (data, numChannels, numSamples, song); break;
        case Model::harmonic: harmonic.process (data, numChannels, numSamples, song); break;
        case Model::vca:      vca.process (data, numChannels, numSamples); break;
    }
    trim.process (data, numChannels, numSamples, trimFor (model));
}

void TremoloNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    // The tempo, and the song position while the transport plays
    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
            ppq = pos->getPpqPosition().orFallback (0.0);
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;
        }
    }

    updateControls (bpm);

    // Not yet prepared: the input passes through
    if (dryBuffer.getNumSamples() <= 0 || (int) partPointers.size() < numChannels)
        return;

    // A model switched to starts afresh, at the start of its LFO's cycle
    modelSwitch.process (buffer, numChannels, bypassParam->isOn() && bypassMix >= 1.0f,
                         [this] { return getModel() != runningModel; },
                         [this]
                         {
                             runningModel = getModel();
                             resetModel (runningModel);
                         },
                         [&] (juce::AudioBuffer<float>& part, int start) { processRunning (part, numChannels, ppq + start * bpm / 60.0 / currentSampleRate, bpm, playing); });
}

void TremoloNode::processRunning (juce::AudioBuffer<float>& buffer, int numChannels, double ppq, double bpm, bool playing)
{
    const auto model = runningModel;
    const int numSamples = buffer.getNumSamples();

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: afresh, as when the pedal is switched on
    if (! bypassed && bypassMix >= 1.0f)
        resetModel (model);

    // Synced to a playing transport, the LFO follows the song position: the pedal's phase is set
    // directly (between blocks it runs at exactly the division's rate, so this only moves it when
    // the position jumps); the amp models' oscillators are pulled in by their phase lock
    TremoloDsp::SongPosition song;
    song.playing = syncParam->isOn() && playing;
    song.division = divisionParam->getIndex();
    song.ppq = ppq;
    song.ppqPerSample = bpm / 60.0 / currentSampleRate;
    if (model == Model::vca && song.playing && vca.syncInRange())
        vca.setPhase (TremoloDsp::syncPhase (song.division, ppq));

    if (! bypassed && bypassMix <= 0.0f)
    {
        processModel (model, buffer.getArrayOfWritePointers(), numChannels, numSamples, song);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    const int chunk = dryBuffer.getNumSamples();
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        auto piece = song;
        piece.ppq += start * song.ppqPerSample;
        for (int ch = 0; ch < numChannels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        processModel (model, partPointers.data(), numChannels, length, piece);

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

juce::AudioProcessorEditor* TremoloNode::createEditor()
{
    return new TremoloEditor (*this);
}

bool TremoloNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void TremoloNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Tremolo";
    description.uniqueId = 0x54524D4C; // "TRML"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void TremoloNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("TREMOLO_SETTINGS");
    const auto model = getModel();
    xml.setAttribute ("model", model == Model::harmonic ? "harmonic" : model == Model::optical ? "optical" : "vca");
    xml.setAttribute ("vcaRate", (double) rateParam->get());
    xml.setAttribute ("vcaWave", (double) waveParam->get());
    xml.setAttribute ("vcaDepth", (double) depthParam->get());
    xml.setAttribute ("opticalSpeed", (double) opticalSpeedParam->get());
    xml.setAttribute ("opticalIntensity", (double) opticalIntensityParam->get());
    xml.setAttribute ("harmonicSpeed", (double) harmonicSpeedParam->get());
    xml.setAttribute ("harmonicIntensity", (double) harmonicIntensityParam->get());
    xml.setAttribute ("harmonicDrive", (double) harmonicDriveParam->get());
    xml.setAttribute ("sync", syncParam->isOn());
    xml.setAttribute ("division", TremoloDsp::syncDivisions()[(size_t) juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex())].name);
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void TremoloNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("TREMOLO_SETTINGS"))
        {
            const auto model = xml->getStringAttribute ("model", "vca");
            modelParam->set (model == "harmonic" ? 2.0f : model == "optical" ? 1.0f : 0.0f);
            rateParam->set ((float) xml->getDoubleAttribute ("vcaRate", 50.0));
            waveParam->set ((float) xml->getDoubleAttribute ("vcaWave", 50.0));
            depthParam->set ((float) xml->getDoubleAttribute ("vcaDepth", 50.0));
            opticalSpeedParam->set ((float) xml->getDoubleAttribute ("opticalSpeed", 50.0));
            opticalIntensityParam->set ((float) xml->getDoubleAttribute ("opticalIntensity", 50.0));
            harmonicSpeedParam->set ((float) xml->getDoubleAttribute ("harmonicSpeed", 50.0));
            harmonicIntensityParam->set ((float) xml->getDoubleAttribute ("harmonicIntensity", 50.0));
            harmonicDriveParam->set ((float) xml->getDoubleAttribute ("harmonicDrive", 0.0));
            syncParam->set (xml->getBoolAttribute ("sync", false) ? 1.0f : 0.0f);

            const auto divisionName = xml->getStringAttribute ("division", "1/8");
            int division = 6;
            for (size_t i = 0; i < TremoloDsp::syncDivisions().size(); ++i)
                if (divisionName == TremoloDsp::syncDivisions()[i].name)
                    division = (int) i;
            divisionParam->set ((float) division);

            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
