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

#include "CompressorNode.h"
#include "ScalingEditor.h"
#include "LevelBars.h"
#include "FaceplateGraph.h"

//==============================================================================
/** The window's meter: the gain reduction, as a bar filling from the right over 0 to 30 dB, or
    the output level, as the Meter shows it (RMS, true peak and the held true peak). */
class CompressorMeter final : public MeterDisplay,
                              public juce::SettableTooltipClient
{
public:
    explicit CompressorMeter (CompressorNode& owner) : node (owner)
    {
        setShowsOutput (node.getMeterShowsOutput());
    }

    ~CompressorMeter() override
    {
        node.getOutputMeter().setMeasuring (false);
    }

    void setColour (juce::Colour c) { colour = c; repaint(); }

    /** Called when the view changes other than by setShowsOutput, as when a preset is loaded. */
    std::function<void()> onViewChanged;

    bool showsOutput() const noexcept { return output; }

    void setShowsOutput (bool shouldShow)
    {
        output = shouldShow;
        node.setMeterShowsOutput (shouldShow);
        node.getOutputMeter().setMeasuring (shouldShow && isSeen());
        bars.reset();
        reductionReadout.reset();
        setTooltip (shouldShow ? "Output level: RMS, true peak and held peak"
                               : "Gain reduction");
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto valueColumn = area.removeFromRight (64.0f);
        area.removeFromRight (6.0f);
        auto scale = area.removeFromBottom (13.0f);

        if (output)
        {
            const int channels = numChannelsShown();
            const float gap = 3.0f;
            const float rowHeight = juce::jmin (14.0f, (area.getHeight() - 4.0f - gap * (float) (channels - 1)) / (float) channels);
            auto rows = area.withSizeKeepingCentre (area.getWidth(), rowHeight * (float) channels + gap * (float) (channels - 1));
            float held = LevelBars::noReading;
            for (int ch = 0; ch < channels; ++ch)
            {
                bars.drawBar (g, (size_t) ch, rows.removeFromTop (rowHeight), 3.0f);
                rows.removeFromTop (gap);
                held = juce::jmax (held, bars.getPeakReadoutDb ((size_t) ch));
            }
            LevelBars::drawScale (g, scale);
            drawValue (g, valueColumn, held > LevelBars::noReading ? juce::String (held, 1) : juce::String ("--"), "dBTP");
        }
        else
        {
            auto bar = area.withSizeKeepingCentre (area.getWidth(), 14.0f);
            g.setColour (Curve::Colours::surface);
            g.fillRoundedRectangle (bar, 3.0f);
            const float fraction = juce::jlimit (0.0f, 1.0f, reduction.get() / maxReduction);
            if (fraction > 0.0f)
            {
                g.setColour (colour);
                g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * fraction), 3.0f);
            }

            g.setFont (juce::FontOptions (10.0f));
            g.setColour (Curve::Colours::dimText);
            for (int db = 0; db <= (int) maxReduction; db += 6)
            {
                const float x = scale.getRight() - (float) db / maxReduction * scale.getWidth();
                // The first within the meter's edge, not half cut off by it
                const auto label = juce::Rectangle<float> (x - 15.0f, scale.getY(), 30.0f, scale.getHeight());
                g.drawText (juce::String (db), label.withX (juce::jmax (0.0f, label.getX())),
                            label.getX() < 0.0f ? juce::Justification::centredLeft : juce::Justification::centred);
            }
            drawValue (g, valueColumn, juce::String (juce::jmax (0.0f, reductionReadout.get()), 1), "dB reduction");
        }
    }

private:
    static constexpr float maxReduction = 30.0f;

    static void drawValue (juce::Graphics& g, juce::Rectangle<float> column, const juce::String& value, const juce::String& unit)
    {
        auto block = column.withSizeKeepingCentre (column.getWidth(), 32.0f);
        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (16.0f).withStyle ("Bold"));
        g.drawText (value, block.removeFromTop (19.0f), juce::Justification::centredRight);
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (unit, block, juce::Justification::centredRight);
    }

    // A preset or a restored state can change the view while the window is open
    void followSettings() override
    {
        if (node.getMeterShowsOutput() != output)
        {
            setShowsOutput (! output);
            if (onViewChanged != nullptr)
                onViewChanged();
        }
    }

    // While it can't be seen, nothing is measured; once it can, afresh
    void seenChanged (bool canNowBeSeen) override
    {
        node.getOutputMeter().setMeasuring (output && canNowBeSeen);
        bars.reset();
        reduction.reset();
        reductionReadout.reset();
        latestReduction = 0.0f;
        node.consumeGainReductionDb();   // whatever built up meanwhile
    }

    int numChannelsShown() const    { return juce::jlimit (1, (int) MeterDsp::maxChannels, node.getTotalNumOutputChannels()); }

    void readMeter() override
    {
        if (output)
        {
            auto& meter = node.getOutputMeter();
            const auto blocks = meter.getBlocksProcessed();
            const bool hasAudio = blocks != lastBlocks;
            lastBlocks = blocks;

            std::array<float, MeterDsp::maxChannels> rmsDb, peakDb;
            for (int ch = 0; ch < MeterDsp::maxChannels; ++ch)
            {
                peakDb[(size_t) ch] = juce::Decibels::gainToDecibels (meter.consumeTruePeak (ch), LevelBars::noReading);
                rmsDb[(size_t) ch] = juce::Decibels::gainToDecibels (meter.getRms (ch), LevelBars::noReading);
            }
            bars.update (rmsDb, peakDb, hasAudio);
            return;
        }

        // The most reduction since the last refresh, so brief peaks show; with no audio for a
        // while (stopped), none. The bar rises at once and falls at 20 dB/s, as meters do; the
        // number shows the most reduction of the last 1.5 s, refreshed 4 times a second.
        if (const float value = node.consumeGainReductionDb(); value >= 0.0f)
        {
            latestReduction = value;
            ticksWithoutAudio = 0;
        }
        else if (++ticksWithoutAudio > MeterBallistics::ticksFor (0.25))
        {
            latestReduction = 0.0f;
        }
        reduction.update (latestReduction);
        reductionReadout.update (latestReduction);
    }

    void addDrawn (DrawnState& state) const override
    {
        state.add (output);
        if (output)
        {
            state.add (numChannelsShown());
            bars.addTo (state, numChannelsShown(), getWidth());
        }
        else
        {
            addPixels (state, juce::jlimit (0.0f, 1.0f, reduction.get() / maxReduction) * (float) getWidth());
            state.add (reductionReadout.get(), 0.05);
        }
    }

    CompressorNode& node;
    juce::Colour colour { Curve::Colours::accent };
    bool output = false;
    float latestReduction = 0.0f;
    int ticksWithoutAudio = 0;
    LevelBars bars;
    MeterBallistics::FallingLevel reduction { 0.0f, 20.0f };
    LevelReadout reductionReadout { LevelReadout::Kind::peak };
    std::uint32_t lastBlocks = 0;
};

//==============================================================================
class CompressorEditor final : public Curve::ScalingEditor,
                               private juce::Timer
{
public:
    explicit CompressorEditor (CompressorNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner),
          meter (owner)
    {
        titleLabel.setText ("Compressor", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments ({ &otaButton, &vcaButton, &fetButton, &opticalButton, &variableMuButton, &tubeOptoButton, &limiterButton });
        otaButton.setTooltip ("Squashed, with a click on the attack");
        vcaButton.setTooltip ("Smooth, with lots of sustain");
        fetButton.setTooltip ("Very fast and forward, with some bite");
        opticalButton.setTooltip ("Gentle, with a slow, smooth release");
        variableMuButton.setTooltip ("Smooth and slow, tubes from end to end");
        tubeOptoButton.setTooltip ("Clean and even, with a warm top");
        limiterButton.setTooltip ("Peaks never pass the ceiling");

        setUpKnob (sensitivitySlider, sensitivityLabel, "Sensitivity", node.getSensitivityParameter(), "How much quiet notes are brought up");
        setUpKnob (outputSlider, outputLabel, "Output", node.getOutputParameter(), "The output level");
        setUpKnob (sustainSlider, sustainLabel, "Sustain", node.getSustainParameter(), "How much quiet notes are brought up");
        setUpKnob (attackSlider, attackLabel, "Attack", node.getAttackParameter(), "Higher keeps more of the pick in each note, even in fast picking");
        setUpKnob (toneSlider, toneLabel, "Tone", node.getToneParameter(), "Treble cut or boost");
        setUpKnob (levelSlider, levelLabel, "Level", node.getLevelParameter(), "The output level");
        setUpKnob (peakReductionSlider, peakReductionLabel, "Peak Reduction", node.getPeakReductionParameter(), "How much it compresses");
        setUpKnob (gainSlider, gainLabel, "Gain", node.getGainParameter(), "Output level, after compression");
        setUpKnob (inputSlider, inputLabel, "Input", node.getInputParameter(), "Higher limits more and sounds louder");
        setUpKnob (ceilingSlider, ceilingLabel, "Ceiling", node.getCeilingParameter(), "Highest output level, in true-peak dB");
        setUpKnob (releaseSlider, releaseLabel, "Release", node.getReleaseParameter(), "How fast the gain recovers after peaks");
        setUpKnob (driveSlider, driveLabel, "Drive", node.getDriveParameter(), "Higher compresses sooner and adds grit");

        setUpKnob (fetInputSlider, fetInputLabel, "Input", node.getFetInputParameter(), "Higher compresses more and sounds louder");
        setUpKnob (fetAttackSlider, fetAttackLabel, "Attack", node.getFetAttackParameter(), "How fast it clamps down; longer lets more of each hit through");
        setUpKnob (fetReleaseSlider, fetReleaseLabel, "Release", node.getFetReleaseParameter(), "How fast the gain recovers");
        setUpKnob (fetOutputSlider, fetOutputLabel, "Output", node.getFetOutputParameter(), "The output level");
        for (size_t i = 0; i < CompressorNode::ratioNames.size(); ++i)
            ratioBox.addItem (CompressorNode::ratioNames[i], (int) i + 1);
        ratioBox.setTooltip ("Higher is firmer; All is the most aggressive");
        content.addChildComponent (ratioBox);
        ratioLabel.setText ("Ratio", juce::dontSendNotification);
        ratioLabel.setFont (juce::FontOptions (11.0f));
        ratioLabel.setJustificationType (juce::Justification::centred);
        ratioLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (ratioLabel);
        ratioBinding = std::make_unique<InternalComboBoxBinding> (node.getRatioParameter(), ratioBox);

        setUpKnob (muInputSlider, muInputLabel, "Input", node.getMuInputParameter(), "Higher compresses more");
        setUpKnob (muBalanceSlider, muBalanceLabel, "Balance", node.getMuBalanceParameter(), "Higher unbalances the output tubes, for some warmth in the lows");
        setUpKnob (muOutputSlider, muOutputLabel, "Output", node.getMuOutputParameter(), "The output level");
        setUpKnob (optoThresholdSlider, optoThresholdLabel, "Threshold", node.getOptoThresholdParameter(), "Lower compresses more");
        setUpKnob (optoRatioSlider, optoRatioLabel, "Ratio", node.getOptoRatioParameter(), "Higher is firmer");
        setUpKnob (optoAttackSlider, optoAttackLabel, "Attack", node.getOptoAttackParameter(), "Higher lets more of each note's start through");
        setUpKnob (optoReleaseSlider, optoReleaseLabel, "Release", node.getOptoReleaseParameter(), "Higher recovers more slowly");
        setUpKnob (optoGainSlider, optoGainLabel, "Gain", node.getOptoGainParameter(), "Output level, after compression");
        setUpChoice (recoveryBox, recoveryLabel, "Recovery", CompressorNode::recoveryNames, "How fast the gain recovers");
        setUpChoice (timingBox, timingLabel, "Timing", CompressorNode::timingNames, "Fixed is quick; Both starts quick and recovers as Release is set");
        recoveryBinding = std::make_unique<InternalComboBoxBinding> (node.getMuRecoveryParameter(), recoveryBox);
        timingBinding = std::make_unique<InternalComboBoxBinding> (node.getOptoTimingParameter(), timingBox);
        doubleButton.setTooltip ("Recover quickly from brief peaks, slowly from long loud passages");
        content.addChildComponent (doubleButton);

        limitButton.setTooltip ("Use a higher ratio, for firmer compression");
        content.addChildComponent (limitButton);

        linkButton.setTooltip ("Compress all channels together, to keep the stereo image steady");
        content.addAndMakeVisible (linkButton);

        content.addAndMakeVisible (meter);

        reductionButton.setTooltip ("Show the gain reduction");
        outputButton.setTooltip ("Show the output level");
        reductionButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        outputButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
        for (auto* b : { &reductionButton, &outputButton })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (2);
            content.addAndMakeVisible (b);
        }
        (meter.showsOutput() ? outputButton : reductionButton).setToggleState (true, juce::dontSendNotification);
        meter.onViewChanged = [this]
        {
            (meter.showsOutput() ? outputButton : reductionButton).setToggleState (true, juce::dontSendNotification);
        };
        reductionButton.onClick = [this] { if (reductionButton.getToggleState()) meter.setShowsOutput (false); };
        outputButton.onClick = [this] { if (outputButton.getToggleState()) meter.setShowsOutput (true); };

        content.addAndMakeVisible (graph);
        graph.toBack();

        // The pedals' knobs as on the pedals, the others' as on a studio
        // unit; Curve's own (Drive), below the panel, keeps Curve's
        for (auto* slider : { &sensitivitySlider, &outputSlider, &sustainSlider, &attackSlider, &toneSlider, &levelSlider })
            slider->setLookAndFeel (&pedalLook);
        for (auto* slider : { &peakReductionSlider, &gainSlider, &fetInputSlider, &fetAttackSlider, &fetReleaseSlider, &fetOutputSlider,
                              &muInputSlider, &muBalanceSlider, &muOutputSlider, &optoThresholdSlider, &optoRatioSlider,
                              &optoAttackSlider, &optoReleaseSlider, &optoGainSlider, &inputSlider, &ceilingSlider, &releaseSlider })
            slider->setLookAndFeel (&studioLook);

        modelBinding.onParameterChanged = [this] { showModel(); };
        showModel();
        setSwitchingSizes ({ baseWidth, baseHeight }, liveWideSize (4), liveNarrowSize (4));   // the most knobs a model has
        openAtBaseSize();
        startTimerHz (15);
    }

    ~CompressorEditor() override
    {
        stopTimer();
        for (auto* slider : { &sensitivitySlider, &outputSlider, &sustainSlider, &attackSlider, &toneSlider, &levelSlider,
                              &peakReductionSlider, &gainSlider, &fetInputSlider, &fetAttackSlider, &fetReleaseSlider, &fetOutputSlider,
                              &muInputSlider, &muBalanceSlider, &muOutputSlider, &optoThresholdSlider, &optoRatioSlider,
                              &optoAttackSlider, &optoReleaseSlider, &optoGainSlider, &inputSlider, &ceilingSlider, &releaseSlider })
            slider->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int panelBottom = 238, baseWidth = 440, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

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
        {
            // Seven models: each tab as wide as its name needs
            const std::pair<juce::Component*, int> tabs[] { { &otaButton, 44 }, { &vcaButton, 44 }, { &fetButton, 42 }, { &opticalButton, 62 },
                                                            { &variableMuButton, 90 }, { &tubeOptoButton, 78 }, { &limiterButton, 60 } };
            int x = (width - 420) / 2;
            for (const auto& [tab, tabWidth] : tabs)
            {
                tab->setBounds (x, L::tabsTop, tabWidth, L::tabsHeight);
                x += tabWidth;
            }
        }

        // The hardware's panel: the model, its playing in and out, and its controls
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width));

        // The model's own controls, centred in a row of five slots
        const int slotWidth = (width - 20) / 5;
        const auto place = [slotWidth] (juce::Slider& slider, juce::Label& label, float slot) { L::placeKnobInSlot (slider, label, slot, slotWidth); };

        place (sensitivitySlider, sensitivityLabel, 1.5f);
        place (outputSlider, outputLabel, 2.5f);
        place (sustainSlider, sustainLabel, 0.5f);
        place (attackSlider, attackLabel, 1.5f);
        place (toneSlider, toneLabel, 2.5f);
        place (levelSlider, levelLabel, 3.5f);
        place (peakReductionSlider, peakReductionLabel, 1.0f);
        place (gainSlider, gainLabel, 3.0f);
        place (inputSlider, inputLabel, 1.0f);
        place (ceilingSlider, ceilingLabel, 2.0f);
        place (releaseSlider, releaseLabel, 3.0f);
        limitButton.setBounds (10 + 2 * slotWidth + 14, 180, slotWidth - 10, 24);
        place (fetInputSlider, fetInputLabel, 0.0f);
        place (fetAttackSlider, fetAttackLabel, 1.0f);
        place (fetReleaseSlider, fetReleaseLabel, 3.0f);
        place (fetOutputSlider, fetOutputLabel, 4.0f);
        ratioLabel.setBounds (10 + 2 * slotWidth, L::knobsTop, slotWidth, L::labelHeight);
        ratioBox.setBounds (10 + 2 * slotWidth + 6, 180, slotWidth - 12, 24);

        place (muInputSlider, muInputLabel, 0.0f);
        recoveryLabel.setBounds (10 + 3 * slotWidth / 2, L::knobsTop, slotWidth, L::labelHeight);
        recoveryBox.setBounds (10 + 3 * slotWidth / 2 - 6, L::knobsTop + L::labelHeight + 6, slotWidth + 12, 24);
        doubleButton.setBounds (10 + 3 * slotWidth / 2 - 2, L::knobsTop + L::labelHeight + 40, slotWidth + 8, 24);
        place (muBalanceSlider, muBalanceLabel, 3.0f);
        place (muOutputSlider, muOutputLabel, 4.0f);
        place (optoThresholdSlider, optoThresholdLabel, 0.0f);
        place (optoRatioSlider, optoRatioLabel, 1.0f);
        place (optoAttackSlider, optoAttackLabel, 2.0f);
        place (optoReleaseSlider, optoReleaseLabel, 3.0f);
        place (optoGainSlider, optoGainLabel, 4.0f);

        // Curve's own below the panel: Link and what the meter shows, over the meter; then Drive,
        // beside the footswitch, so the meter stays put for the models without it
        const int below = panelBottom + L::belowGap, driveLeft = getBypassArea().getX() - slotWidth;
        linkButton.setBounds (10, below + 4, 76, 22);
        outputButton.setBounds (driveLeft - 6 - 76, below + 4, 76, 22);
        reductionButton.setBounds (outputButton.getX() - 76, below + 4, 76, 22);
        meter.setBounds (12, below + 34, driveLeft - 6 - 12, 48);
        L::placeKnob (driveSlider, driveLabel, driveLeft, below, slotWidth, L::ownKnobHeight);
        timingLabel.setBounds (driveLeft, below, slotWidth, L::labelHeight);
        timingBox.setBounds (driveLeft, below + L::labelHeight + 4, slotWidth - 2, 24);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, InternalParameter& parameter, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, (double) parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        slider.setTooltip (tooltip);
        content.addChildComponent (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (label);
    }

    void setUpChoice (juce::ComboBox& box, juce::Label& label, const juce::String& name, const std::array<const char*, 3>& names, const juce::String& tooltip)
    {
        for (size_t i = 0; i < names.size(); ++i)
            box.addItem (names[i], (int) i + 1);
        box.setTooltip (tooltip);
        content.addChildComponent (box);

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

    static juce::String modelName (CompressorNode::Model model)
    {
        switch (model)
        {
            case CompressorNode::Model::ota:     return "OTA";
            case CompressorNode::Model::vca:     return "VCA";
            case CompressorNode::Model::optical: return "Optical";
            case CompressorNode::Model::limiter: return "Limiter";
            case CompressorNode::Model::fet:     return "FET";
            case CompressorNode::Model::variableMu: return "Variable-Mu";
            case CompressorNode::Model::tubeOpto:   return "Tube Opto";
        }
        return {};
    }

    static juce::Colour modelColour (CompressorNode::Model model)
    {
        switch (model)
        {
            case CompressorNode::Model::ota:     return juce::Colour (0xffd8c25a);   // pale yellow
            case CompressorNode::Model::vca:     return juce::Colour (0xff4f8fd8);   // blue
            case CompressorNode::Model::optical: return juce::Colour (0xff9ccf8c);   // panel green
            case CompressorNode::Model::limiter: return juce::Colour (0xffd86a5a);   // red
            case CompressorNode::Model::fet:     return juce::Colour (0xffb59ad6);   // lilac
            case CompressorNode::Model::variableMu: return juce::Colour (0xffc98a4b);   // bronze
            case CompressorNode::Model::tubeOpto:   return juce::Colour (0xff5fb8c4);   // teal
        }
        return Curve::Colours::accent;
    }

    /** The hardware's own knobs, for the reduced layout; the limiter's main two. */
    std::vector<LiveColumn> liveColumns()
    {
        switch (node.getModel())
        {
            case CompressorNode::Model::ota:
                return { { { sensitivitySlider, sensitivityLabel } }, { { outputSlider, outputLabel } } };
            case CompressorNode::Model::vca:
                return { { { sustainSlider, sustainLabel } }, { { attackSlider, attackLabel } }, { { toneSlider, toneLabel } }, { { levelSlider, levelLabel } } };
            case CompressorNode::Model::optical:
                return { { { peakReductionSlider, peakReductionLabel } }, { { gainSlider, gainLabel } } };
            case CompressorNode::Model::limiter:
                return { { { inputSlider, inputLabel } }, { { ceilingSlider, ceilingLabel } } };
            case CompressorNode::Model::fet:
                return { { { fetInputSlider, fetInputLabel } }, { { fetAttackSlider, fetAttackLabel } },
                         { { fetReleaseSlider, fetReleaseLabel } }, { { fetOutputSlider, fetOutputLabel } } };
            case CompressorNode::Model::variableMu:
                return { { { muInputSlider, muInputLabel } }, { { muOutputSlider, muOutputLabel } } };
            case CompressorNode::Model::tubeOpto:
                return { { { optoThresholdSlider, optoThresholdLabel } }, { { optoRatioSlider, optoRatioLabel } }, { { optoGainSlider, optoGainLabel } } };
        }
        return {};
    }

    void showModel()
    {
        const auto model = node.getModel();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (model == CompressorNode::Model::limiter ? modelName (model) : modelName (model) + " Compressor");

        for (auto* slider : { &sensitivitySlider, &outputSlider, &sustainSlider, &attackSlider, &toneSlider, &levelSlider,
                              &peakReductionSlider, &gainSlider, &inputSlider, &ceilingSlider, &releaseSlider, &driveSlider,
                              &fetInputSlider, &fetAttackSlider, &fetReleaseSlider, &fetOutputSlider,
                              &muInputSlider, &muBalanceSlider, &muOutputSlider, &optoThresholdSlider, &optoRatioSlider,
                              &optoAttackSlider, &optoReleaseSlider, &optoGainSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }

        for (auto* b : { &otaButton, &vcaButton, &fetButton, &opticalButton, &variableMuButton, &tubeOptoButton, &limiterButton,
                        &reductionButton, &outputButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);
        for (auto* b : { &limitButton, &linkButton, &doubleButton })
            b->setColour (juce::ToggleButton::tickColourId, colour);
        meter.setColour (colour);

        const auto show = [] (std::initializer_list<juce::Component*> components, bool visible)
        {
            for (auto* c : components)
                c->setVisible (visible);
        };

        using M = CompressorNode::Model;
        show ({ &sensitivitySlider, &sensitivityLabel, &outputSlider, &outputLabel }, model == M::ota);
        show ({ &sustainSlider, &sustainLabel, &attackSlider, &attackLabel, &toneSlider, &toneLabel, &levelSlider, &levelLabel }, model == M::vca);
        show ({ &peakReductionSlider, &peakReductionLabel, &gainSlider, &gainLabel, &limitButton }, model == M::optical);
        show ({ &inputSlider, &inputLabel, &ceilingSlider, &ceilingLabel, &releaseSlider, &releaseLabel }, model == M::limiter);
        show ({ &fetInputSlider, &fetInputLabel, &fetAttackSlider, &fetAttackLabel, &fetReleaseSlider, &fetReleaseLabel,
                &fetOutputSlider, &fetOutputLabel, &ratioBox, &ratioLabel }, model == M::fet);
        show ({ &muInputSlider, &muInputLabel, &recoveryBox, &recoveryLabel, &doubleButton, &muBalanceSlider, &muBalanceLabel,
                &muOutputSlider, &muOutputLabel }, model == M::variableMu);
        show ({ &optoThresholdSlider, &optoThresholdLabel, &optoRatioSlider, &optoRatioLabel, &optoGainSlider, &optoGainLabel,
                &timingBox, &timingLabel }, model == M::tubeOpto);
        showTiming();
        show ({ &driveSlider, &driveLabel }, model == M::ota || model == M::vca);

        const int numLive = (int) liveColumns().size();
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (numLive), liveNarrowSize (numLive));
        graph.setColour (colour);
        // A yellow panel would be brown: charcoal instead
        graph.setPanelTint (model == M::ota ? Curve::Faceplate::charcoal : juce::Colours::transparentBlack);
        requestPicture();
    }

    /** Tube Opto's Attack and Release do nothing at Fixed. */
    void showTiming()
    {
        const bool visible = node.getModel() == CompressorNode::Model::tubeOpto && node.getOptoTimingParameter().getIndex() != 0;
        for (juce::Component* c : { (juce::Component*) &optoAttackSlider, (juce::Component*) &optoAttackLabel,
                                    (juce::Component*) &optoReleaseSlider, (juce::Component*) &optoReleaseLabel })
            c->setVisible (visible && ! isReduced());
    }

    /** What shapes the picture, to see when it needs working out again. */
    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        return key;
    }

    /** The playing in and out, worked out on the worker: the whole model playing two picked notes. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const auto model = node.getModel();
        worker.request ([this, model]
        {
            auto worked = node.previewLevels (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, model, levels = std::move (worked)]
            {
                graph.setLevels ({ { levels[1], "out", false }, { levels[0], "in", true } }, modelColour (model),
                                 {}, true);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
        {
            showTiming();
            requestPicture();
        }
    }

    CompressorNode& node;
    // Before the sliders, so they outlive them
    Curve::Faceplate::KnobLook pedalLook { Curve::Faceplate::KnobLook::Kind::pedal }, studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel;
    juce::TextButton otaButton { "OTA" }, vcaButton { "VCA" }, fetButton { "FET" }, opticalButton { "Optical" },
                     variableMuButton { "Variable-Mu" }, tubeOptoButton { "Tube Opto" }, limiterButton { "Limiter" };
    juce::TextButton reductionButton { "Reduction" }, outputButton { "Output" };
    juce::ToggleButton limitButton { "Limit" }, linkButton { "Link" }, doubleButton { "Double" };
    juce::ComboBox recoveryBox, timingBox;
    juce::Label recoveryLabel, timingLabel;
    juce::Slider muInputSlider, muBalanceSlider, muOutputSlider, optoThresholdSlider, optoRatioSlider, optoAttackSlider, optoReleaseSlider, optoGainSlider;
    juce::Label muInputLabel, muBalanceLabel, muOutputLabel, optoThresholdLabel, optoRatioLabel, optoAttackLabel, optoReleaseLabel, optoGainLabel;
    juce::Slider sensitivitySlider, outputSlider, sustainSlider, attackSlider, toneSlider, levelSlider,
                 peakReductionSlider, gainSlider, inputSlider, ceilingSlider, releaseSlider, driveSlider;
    juce::Label sensitivityLabel, outputLabel, sustainLabel, attackLabel, toneLabel, levelLabel,
                peakReductionLabel, gainLabel, inputLabel, ceilingLabel, releaseLabel, driveLabel;
    juce::Slider fetInputSlider, fetAttackSlider, fetReleaseSlider, fetOutputSlider;
    juce::Label fetInputLabel, fetAttackLabel, fetReleaseLabel, fetOutputLabel, ratioLabel;
    juce::ComboBox ratioBox;
    CompressorMeter meter;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &otaButton, &vcaButton, &opticalButton, &limiterButton, &fetButton, &variableMuButton, &tubeOptoButton }, 1 };
    InternalSliderBinding sensitivityBinding   { node.getSensitivityParameter(), sensitivitySlider };
    InternalSliderBinding outputBinding        { node.getOutputParameter(), outputSlider };
    InternalSliderBinding sustainBinding       { node.getSustainParameter(), sustainSlider };
    InternalSliderBinding attackBinding        { node.getAttackParameter(), attackSlider };
    InternalSliderBinding toneBinding          { node.getToneParameter(), toneSlider };
    InternalSliderBinding levelBinding         { node.getLevelParameter(), levelSlider };
    InternalSliderBinding peakReductionBinding { node.getPeakReductionParameter(), peakReductionSlider };
    InternalSliderBinding gainBinding          { node.getGainParameter(), gainSlider };
    InternalButtonBinding limitBinding         { node.getLimitParameter(), limitButton };
    InternalSliderBinding inputBinding         { node.getInputParameter(), inputSlider };
    InternalSliderBinding ceilingBinding       { node.getCeilingParameter(), ceilingSlider };
    InternalSliderBinding releaseBinding       { node.getReleaseParameter(), releaseSlider };
    InternalSliderBinding driveBinding         { node.getDriveParameter(), driveSlider };
    InternalSliderBinding fetInputBinding      { node.getFetInputParameter(), fetInputSlider };
    InternalSliderBinding fetAttackBinding     { node.getFetAttackParameter(), fetAttackSlider };
    InternalSliderBinding fetReleaseBinding    { node.getFetReleaseParameter(), fetReleaseSlider };
    InternalSliderBinding fetOutputBinding     { node.getFetOutputParameter(), fetOutputSlider };
    std::unique_ptr<InternalComboBoxBinding> ratioBinding, recoveryBinding, timingBinding;
    InternalSliderBinding muInputBinding       { node.getMuInputParameter(), muInputSlider };
    InternalSliderBinding muBalanceBinding     { node.getMuBalanceParameter(), muBalanceSlider };
    InternalSliderBinding muOutputBinding      { node.getMuOutputParameter(), muOutputSlider };
    InternalSliderBinding optoThresholdBinding { node.getOptoThresholdParameter(), optoThresholdSlider };
    InternalSliderBinding optoRatioBinding     { node.getOptoRatioParameter(), optoRatioSlider };
    InternalSliderBinding optoAttackBinding    { node.getOptoAttackParameter(), optoAttackSlider };
    InternalSliderBinding optoReleaseBinding   { node.getOptoReleaseParameter(), optoReleaseSlider };
    InternalSliderBinding optoGainBinding      { node.getOptoGainParameter(), optoGainSlider };
    InternalButtonBinding doubleBinding        { node.getMuDoubleParameter(), doubleButton };
    InternalButtonBinding linkBinding          { node.getLinkParameter(), linkButton };
    InternalButtonBinding bypassBinding        { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

//==============================================================================
//==============================================================================
// The factory presets, from each model's defaults. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> CompressorNode::makeFactoryPresets()
{
    return {
        { "OTA Default",     { { "model", "OTA" } } },
        { "VCA Default",     { { "model", "VCA" } } },
        { "Optical Default", { { "model", "Optical" } } },
        { "Limiter Default", { { "model", "Limiter" } } },
        { "Gentle Leveling", { { "model", "Optical" }, { "peakReduction", 40.0 }, { "gain", 55.0 } } },
        { "Vocal Leveler",   { { "model", "Optical" }, { "peakReduction", 60.0 }, { "gain", 60.0 } } },
        { "Bass Leveler",    { { "model", "Optical" }, { "peakReduction", 55.0 }, { "gain", 58.0 }, { "limit", true } } },
        { "Country Squash",  { { "model", "OTA" }, { "sensitivity", 75.0 }, { "output", 50.0 } } },
        { "Funk Clean",      { { "model", "OTA" }, { "sensitivity", 55.0 }, { "output", 50.0 }, { "drive", -6.0 } } },
        { "Smooth Sustain",  { { "model", "VCA" }, { "sustain", 70.0 }, { "attack", 7.0 }, { "tone", 55.0 } } },
        { "Lead Sustain",    { { "model", "VCA" }, { "sustain", 85.0 }, { "attack", 20.0 }, { "tone", 60.0 }, { "drive", 3.0 } } },
        { "Safety Limiter",  { { "model", "Limiter" }, { "input", 0.0 }, { "ceiling", -1.0 }, { "release", 100.0 } } },
        { "Loud Limiter",    { { "model", "Limiter" }, { "input", 8.0 }, { "ceiling", -1.0 }, { "release", 60.0 } } },
        { "FET Default",     { { "model", "FET" } } },
        { "Vocal Up Front",  { { "model", "FET" }, { "ratio", "4:1" }, { "fetInput", 4.0 }, { "fetAttack", 400.0 }, { "fetRelease", 100.0 } } },
        { "Bass Grip",       { { "model", "FET" }, { "ratio", "8:1" }, { "fetInput", 2.0 }, { "fetAttack", 600.0 }, { "fetRelease", 250.0 } } },
        { "Drum Snap",       { { "model", "FET" }, { "ratio", "4:1" }, { "fetInput", 2.0 }, { "fetAttack", 800.0 }, { "fetRelease", 60.0 } } },
        { "Room Smash",      { { "model", "FET" }, { "ratio", "All" }, { "fetInput", 12.0 }, { "fetAttack", 300.0 }, { "fetRelease", 50.0 } } },
        { "Variable-Mu Default", { { "model", "Variable-Mu" } } },
        { "Aged Leveler",    { { "model", "Variable-Mu" }, { "muBalance", 50.0 } } },
        { "Slow Broadcast",  { { "model", "Variable-Mu" }, { "muInput", 4.0 }, { "muRecovery", "Slow" }, { "muOutput", -1.0 } } },
        { "Tube Opto Default", { { "model", "Tube Opto" } } },
        { "Vocal Polish",    { { "model", "Tube Opto" }, { "optoThreshold", -36.0 }, { "optoRatio", 3.0 } } },
        { "Bass Hold",       { { "model", "Tube Opto" }, { "optoRatio", 6.0 }, { "optoTiming", "Both" }, { "optoAttack", 30.0 }, { "optoRelease", 40.0 }, { "optoGain", 6.0 } } },
    };
}

CompressorNode::CompressorNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "OTA", "VCA", "Optical", "Limiter", "FET", "Variable-Mu", "Tube Opto" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    // At the defaults, OTA, VCA and Optical each take about 8 to 10 dB off playing that peaks around
    // -12 dBFS, at about the same output level; at about 75%, Sensitivity, Sustain and Peak
    // Reduction do the same for playing peaking around -24 dBFS. With Output, Level and Gain at
    // 50%, nothing else takes the output over -1 dBFS (CompressorDsp's output trims).
    sensitivityParam = addPercent ("sensitivity", "Sensitivity", 50.0f);
    outputParam = addPercent ("output", "Output", 50.0f);
    sustainParam = addPercent ("sustain", "Sustain", 50.0f);
    attackParam = addPercent ("attack", "Attack", 50.0f);
    toneParam = addPercent ("tone", "Tone", 50.0f);
    levelParam = addPercent ("level", "Level", 50.0f);
    driveParam = addDecibels ("drive", "Drive", -24.0f, 12.0f, 0.0f, "dB");
    peakReductionParam = addPercent ("peakReduction", "Peak Reduction", 50.0f);
    gainParam = addPercent ("gain", "Gain", 50.0f);

    auto limit = InternalParameter::makeBool ("limit", "Limit", false);
    limitParam = limit.get();
    addHostedParameter (std::move (limit));

    inputParam = addDecibels ("input", "Input", -12.0f, 24.0f, 0.0f, "dB");
    ceilingParam = addDecibels ("ceiling", "Ceiling", -12.0f, 0.0f, -1.0f, "dBTP");

    {
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; };
        juce::NormalisableRange<float> range (10.0f, 1000.0f, 1.0f);
        range.setSkewForCentre (100.0f);
        auto release = std::make_unique<InternalParameter> ("release", "Release", range, 100.0f, options);
        releaseParam = release.get();
        addHostedParameter (std::move (release));
    }

    auto link = InternalParameter::makeBool ("link", "Link", true);
    linkParam = link.get();
    addHostedParameter (std::move (link));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    // Added with the FET model, after the others so that they keep their places
    fetInputParam = addDecibels ("fetInput", "FET Input", -24.0f, 30.0f, 0.0f, "dB");
    fetOutputParam = addDecibels ("fetOutput", "FET Output", -24.0f, 24.0f, 0.0f, "dB");
    const auto addTime = [this] (const char* id, const char* name, const juce::String& unit, float low, float high, float centre, float defaultTime)
    {
        InternalParameter::Options options;
        options.label = unit;
        options.valueToText = [unit] (float v) { return juce::String (juce::roundToInt (v)) + " " + unit; };
        juce::NormalisableRange<float> range (low, high, 1.0f);
        range.setSkewForCentre (centre);
        auto parameter = std::make_unique<InternalParameter> (id, name, range, defaultTime, options);
        auto* raw = parameter.get();
        addHostedParameter (std::move (parameter));
        return raw;
    };
    fetAttackParam = addTime ("fetAttack", "FET Attack", juce::String::fromUTF8 ("\xc2\xb5s"), 20.0f, 800.0f, 200.0f, 200.0f);
    fetReleaseParam = addTime ("fetRelease", "FET Release", "ms", 50.0f, 1100.0f, 250.0f, 250.0f);
    juce::StringArray ratios;
    for (const auto* name : ratioNames)
        ratios.add (name);
    auto ratio = InternalParameter::makeChoice ("ratio", "Ratio", ratios, 0);
    ratioParam = ratio.get();
    addHostedParameter (std::move (ratio));

    // Added with the two tube models, likewise. At the defaults they take about 10 dB off the same playing
    const auto addChoice = [this] (const char* id, const char* name, const std::array<const char*, 3>& names, int defaultIndex)
    {
        auto parameter = InternalParameter::makeChoice (id, name, { names[0], names[1], names[2] }, defaultIndex);
        auto* raw = parameter.get();
        addHostedParameter (std::move (parameter));
        return raw;
    };
    muInputParam = addDecibels ("muInput", "Variable-Mu Input", -20.0f, 20.0f, 0.0f, "dB");
    muRecoveryParam = addChoice ("muRecovery", "Variable-Mu Recovery", recoveryNames, 1);
    auto doubled = InternalParameter::makeBool ("muDouble", "Variable-Mu Double", true);
    muDoubleParam = doubled.get();
    addHostedParameter (std::move (doubled));
    muBalanceParam = addPercent ("muBalance", "Variable-Mu Balance", 0.0f);
    muOutputParam = addDecibels ("muOutput", "Variable-Mu Output", -24.0f, 24.0f, 0.0f, "dB");
    optoThresholdParam = addDecibels ("optoThreshold", "Tube Opto Threshold", -50.0f, 0.0f, -38.0f, "dB");
    {
        InternalParameter::Options options;
        options.valueToText = [] (float v) { return juce::String (v, 1) + ":1"; };
        auto parameter = std::make_unique<InternalParameter> ("optoRatio", "Tube Opto Ratio", juce::NormalisableRange<float> (2.0f, 10.0f, 0.1f), 4.0f, options);
        optoRatioParam = parameter.get();
        addHostedParameter (std::move (parameter));
    }
    optoTimingParam = addChoice ("optoTiming", "Tube Opto Timing", timingNames, 0);
    optoAttackParam = addPercent ("optoAttack", "Tube Opto Attack", 30.0f);
    optoReleaseParam = addPercent ("optoRelease", "Tube Opto Release", 30.0f);
    optoGainParam = addDecibels ("optoGain", "Tube Opto Gain", -10.0f, 30.0f, 4.0f, "dB");

    limiterLatency = CompressorDsp::latencySamples (currentSampleRate);
    setLatencySamples (latencyFor (getModel()));

    presets.attach (*this);
}

CompressorNode::~CompressorNode() = default;

InternalParameter* CompressorNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* CompressorNode::addDecibels (const juce::String& id, const juce::String& name, float low, float high,
                                                float defaultDb, const juce::String& unit)
{
    InternalParameter::Options options;
    options.label = unit;
    options.valueToText = [unit] (float v) { return (v >= 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " " + unit; };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (low, high, 0.1f), defaultDb, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

CompressorDsp::OtaControls CompressorNode::otaControls() const
{
    CompressorDsp::OtaControls o;
    o.sensitivity = sensitivityParam->get() / 100.0;
    o.output = outputParam->get() / 100.0;
    o.driveDb = driveParam->get();
    o.link = linkParam->isOn();
    return o;
}

CompressorDsp::VcaControls CompressorNode::vcaControls() const
{
    CompressorDsp::VcaControls v;
    v.sustain = sustainParam->get() / 100.0;
    v.attack = attackParam->get() / 100.0;
    v.tone = toneParam->get() / 100.0;
    v.level = levelParam->get() / 100.0;
    v.driveDb = driveParam->get();
    v.link = linkParam->isOn();
    return v;
}

CompressorDsp::OpticalControls CompressorNode::opticalControls() const
{
    CompressorDsp::OpticalControls p;
    p.peakReduction = peakReductionParam->get() / 100.0;
    p.gain = gainParam->get() / 100.0;
    p.limit = limitParam->isOn();
    p.link = linkParam->isOn();
    return p;
}

CompressorDsp::LimiterControls CompressorNode::limiterControls() const
{
    CompressorDsp::LimiterControls l;
    l.inputDb = inputParam->get();
    l.ceilingDb = ceilingParam->get();
    l.releaseMs = releaseParam->get();
    l.link = linkParam->isOn();
    return l;
}

CompressorDsp::FetControls CompressorNode::fetControls() const
{
    CompressorDsp::FetControls f;
    f.inputDb = fetInputParam->get();
    f.outputDb = fetOutputParam->get();
    f.attackUs = fetAttackParam->get();
    f.releaseMs = fetReleaseParam->get();
    f.ratio = ratioParam->getIndex();
    f.link = linkParam->isOn();
    return f;
}

CompressorDsp::VariableMuControls CompressorNode::variableMuControls() const
{
    CompressorDsp::VariableMuControls m;
    m.inputDb = muInputParam->get();
    m.recovery = muRecoveryParam->getIndex();
    m.doubled = muDoubleParam->isOn();
    m.balance = muBalanceParam->get() / 100.0;
    m.outputDb = muOutputParam->get();
    m.link = linkParam->isOn();
    return m;
}

CompressorDsp::TubeOptoControls CompressorNode::tubeOptoControls() const
{
    CompressorDsp::TubeOptoControls t;
    t.thresholdDb = optoThresholdParam->get();
    t.ratio = optoRatioParam->get();
    t.timing = optoTimingParam->getIndex();
    t.attack = optoAttackParam->get() / 100.0;
    t.release = optoReleaseParam->get() / 100.0;
    t.gainDb = optoGainParam->get();
    t.link = linkParam->isOn();
    return t;
}

void CompressorNode::updateControls()
{
    ota.setControls (otaControls());
    vca.setControls (vcaControls());
    optical.setControls (opticalControls());
    limiter.setControls (limiterControls());
    fet.setControls (fetControls());
    variableMu.setControls (variableMuControls());
    tubeOpto.setControls (tubeOptoControls());
}

std::array<std::vector<float>, 2> CompressorNode::previewLevels (double seconds, int points) const
{
    using namespace CompressorDsp;
    switch (getModel())
    {
        case Model::vca:     return CompressorDsp::previewLevels<Vca> (vcaControls(), seconds, points);
        case Model::optical: return CompressorDsp::previewLevels<Optical> (opticalControls(), seconds, points);
        case Model::limiter: return CompressorDsp::previewLevels<Limiter> (limiterControls(), seconds, points);
        case Model::fet:     return CompressorDsp::previewLevels<Fet> (fetControls(), seconds, points);
        case Model::variableMu: return CompressorDsp::previewLevels<VariableMuModel> (variableMuControls(), seconds, points);
        case Model::tubeOpto:   return CompressorDsp::previewLevels<TubeOptoModel> (tubeOptoControls(), seconds, points);
        case Model::ota:     break;
    }
    return CompressorDsp::previewLevels<Ota> (otaControls(), seconds, points);
}

void CompressorNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    limiterLatency = CompressorDsp::latencySamples (currentSampleRate);
    updateControls();
    runningModel = incomingModel = getModel();
    wantedLatency.store (latencyFor (runningModel));
    setLatencySamples (latencyFor (runningModel));
    dryLimiterMix = runningModel == Model::limiter ? 1.0f : 0.0f;
    switching = false;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;

    const int channels = juce::jmax (1, getTotalNumInputChannels());
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    incomingBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    dryRings.assign ((size_t) channels, std::vector<float> ((size_t) limiterLatency + 1, 0.0f));
    for (auto& rings : padRings)
        rings.assign ((size_t) channels, std::vector<float> ((size_t) limiterLatency + 1, 0.0f));
    dryPosition = 0;
    padPositions.fill (0);

    ota.prepare (currentSampleRate, channels);
    vca.prepare (currentSampleRate, channels);
    optical.prepare (currentSampleRate, channels);
    limiter.prepare (currentSampleRate, channels);
    fet.prepare (currentSampleRate, channels);
    variableMu.prepare (currentSampleRate, channels);
    tubeOpto.prepare (currentSampleRate, channels);
    outputMeter.prepare (currentSampleRate);
    piecePointers.assign ((size_t) channels, nullptr);
    gainReduction.store (noReduction, std::memory_order_relaxed);
}

void CompressorNode::releaseResources()
{
}

void CompressorNode::reset()
{
    updateControls();
    ota.reset();
    vca.reset();
    optical.reset();
    limiter.reset();
    fet.reset();
    variableMu.reset();
    tubeOpto.reset();
    for (auto& r : dryRings)
        std::fill (r.begin(), r.end(), 0.0f);
    for (auto& rings : padRings)
        for (auto& r : rings)
            std::fill (r.begin(), r.end(), 0.0f);
    runningModel = incomingModel = getModel();
    dryLimiterMix = runningModel == Model::limiter ? 1.0f : 0.0f;
    switching = false;
    gainReduction.store (noReduction, std::memory_order_relaxed);

    // The model may have changed while nothing ran, e.g. bypassed by Curve or muted. At once on the
    // message thread, so the graph lines up with it from the first block
    wantedLatency.store (latencyFor (runningModel));
    if (juce::MessageManager::existsAndIsCurrentThread())
        reportLatency();
    else
        latencyChanged.notify();
}

int CompressorNode::modelLatency (Model model) const noexcept
{
    switch (model)
    {
        case Model::ota:     return CompressorDsp::Ota::latency;
        case Model::limiter: return limiterLatency;
        case Model::fet:     return CompressorDsp::Fet::latency;
        case Model::variableMu: return CompressorDsp::VariableMuModel::latency;
        case Model::tubeOpto:   return CompressorDsp::TubeOptoModel::latency;
        case Model::optical:    return CompressorDsp::Optical::latency;
        case Model::vca: break;
    }
    return 0;
}

int CompressorNode::latencyFor (Model model) const noexcept
{
    return model == Model::limiter ? limiterLatency : CompressorDsp::unlimitedLatencySamples;
}

void CompressorNode::reportLatency()
{
    if (const int latency = wantedLatency.load(); latency != getLatencySamples())
        setLatencySamples (latency);
}

/** How long a model runs unheard before it takes over: Variable-Mu's capacitors take longer to charge. */
int CompressorNode::warmupSamples (Model model) const noexcept
{
    return (int) std::lround ((model == Model::variableMu ? 0.15 : 0.04) * currentSampleRate);
}

void CompressorNode::delayRing (std::vector<std::vector<float>>& rings, int& position, float* const* data, int channels,
                                int start, int numSamples, int delay)
{
    if (rings.empty())
        return;

    const int size = (int) rings[0].size();
    delay = juce::jlimit (0, size - 1, delay);
    int p = position;
    for (int n = 0; n < numSamples; ++n)
    {
        const int read = (p - delay + size) % size;
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& ring = rings[(size_t) ch];
            ring[(size_t) p] = data[ch][start + n];
            data[ch][start + n] = ring[(size_t) read];
        }
        p = p + 1 == size ? 0 : p + 1;
    }
    position = p;
}

/** Delays dryBuffer as the model heard is, crossfading when that changes to or from the Limiter. */
void CompressorNode::delayDry (int channels, int numSamples, Model heard)
{
    const int size = (int) dryRings[0].size();
    const int shorter = juce::jmin (size - 1, CompressorDsp::unlimitedLatencySamples);
    const float target = heard == Model::limiter ? 1.0f : 0.0f;
    const float step = (float) (1.0 / (0.03 * currentSampleRate));
    auto* const* data = dryBuffer.getArrayOfWritePointers();
    int p = dryPosition;
    float mix = dryLimiterMix;
    for (int n = 0; n < numSamples; ++n)
    {
        mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
        const auto early = (size_t) ((p - shorter + size) % size), late = (size_t) ((p + 1) % size);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& ring = dryRings[(size_t) ch];
            ring[(size_t) p] = data[ch][n];
            data[ch][n] = mix <= 0.0f ? ring[early] : mix >= 1.0f ? ring[late] : ring[early] + mix * (ring[late] - ring[early]);
        }
        p = p + 1 == size ? 0 : p + 1;
    }
    dryPosition = p;
    dryLimiterMix = mix;
}

void CompressorNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    updateControls();

    const auto model = getModel();
    const bool bypassed = bypassParam->isOn();
    const bool silent = bypassed && bypassMix >= 1.0f;   // bypassed and faded out: nothing runs

    // Switching models. While nothing runs, the new one simply starts. Otherwise it starts beside
    // the running one, unheard, until its detector has settled on the signal, then the two
    // crossfade. A switch during the crossfade waits for it to finish.
    if (silent)
    {
        if (model != runningModel || switching)
        {
            runningModel = incomingModel = model;
            switching = false;
        }
    }
    else if (! switching && model != runningModel)
    {
        incomingModel = model;
        startModel (model);
        switching = true;
        warmupLeft = warmupSamples (model);
        switchMix = 0.0f;
    }
    else if (switching && switchMix <= 0.0f && model != incomingModel)
    {
        // Still warming up: drop the incoming model, or start the newly chosen one instead
        if (model == runningModel)
            switching = false;
        else
        {
            incomingModel = model;
            startModel (model);
            warmupLeft = warmupSamples (model);
        }
    }

    // Switched back on: afresh
    if (! bypassed && bypassMix >= 1.0f)
        startModel (runningModel);

    // In pieces no longer than the dry copy prepared, so nothing is allocated here. The dry copy
    // always runs through the latency's delay, so bypassing doesn't shift the timing.
    // A model being switched to is the one heard, and its latency the node's, once it has warmed up.
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float switchStep = (float) (1.0 / (0.03 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels(), (int) dryRings.size());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();
    auto* const* incoming = incomingBuffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        if (switching)
            for (int ch = 0; ch < channels; ++ch)
                incomingBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        const auto heard = switching && warmupLeft <= 0 ? incomingModel : runningModel;
        delayDry (channels, length, heard);
        if (const int latency = latencyFor (heard); wantedLatency.exchange (latency) != latency)
            latencyChanged.notify();

        if (bypassed && bypassMix >= 1.0f)
        {
            for (int ch = 0; ch < channels; ++ch)
                buffer.copyFrom (ch, start, dryBuffer, ch, 0, length);
            noteGainReduction (0.0f);
            continue;
        }

        float reduction = processModel (runningModel, data, channels, start, length);

        if (switching)
        {
            const float incomingReduction = processModel (incomingModel, incoming, channels, 0, length);
            float mix = switchMix;
            int warmup = warmupLeft;
            for (int n = 0; n < length; ++n)
            {
                if (warmup > 0)
                    --warmup;
                else
                    mix = juce::jmin (1.0f, mix + switchStep);

                if (mix > 0.0f)
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        auto& out = data[ch][start + n];
                        out += mix * (incoming[ch][n] - out);
                    }
            }
            warmupLeft = warmup;
            switchMix = mix;
            if (mix > 0.5f)
                reduction = incomingReduction;

            if (mix >= 1.0f)
            {
                runningModel = incomingModel;
                switching = false;
            }
        }

        noteGainReduction (reduction);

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

    outputMeter.process (buffer.getArrayOfReadPointers(), numChannels, numSamples);
}

void CompressorNode::startModel (Model model)
{
    switch (model)
    {
        case Model::ota:     ota.reset(); break;
        case Model::vca:     vca.reset(); break;
        case Model::optical: optical.reset(); break;
        case Model::limiter: limiter.reset(); break;
        case Model::fet:     fet.reset(); break;
        case Model::variableMu: variableMu.reset(); break;
        case Model::tubeOpto:   tubeOpto.reset(); break;
    }

    auto& rings = padRings[(size_t) model];
    for (auto& r : rings)
        std::fill (r.begin(), r.end(), 0.0f);
    padPositions[(size_t) model] = 0;
}

/** Keeps the most reduction until the editor reads it (consumeGainReductionDb). */
void CompressorNode::noteGainReduction (float db) noexcept
{
    auto previous = gainReduction.load (std::memory_order_relaxed);
    while (db > previous && ! gainReduction.compare_exchange_weak (previous, db, std::memory_order_relaxed))
    {
    }
}

/** Runs one model on data[ch][start ..], padded to latencyFor (model); returns its gain reduction. */
float CompressorNode::processModel (Model model, float* const* data, int numChannels, int start, int numSamples)
{
    // The channels from start, in pointers prepareToPlay allocated
    numChannels = juce::jmin (numChannels, (int) piecePointers.size());
    for (int ch = 0; ch < numChannels; ++ch)
        piecePointers[(size_t) ch] = data[ch] + start;
    auto* const* p = piecePointers.data();
    double reduction = 0.0;
    switch (model)
    {
        case Model::ota:     ota.process (p, numChannels, numSamples);      reduction = ota.gainReductionDb(); break;
        case Model::vca:     vca.process (p, numChannels, numSamples);      reduction = vca.gainReductionDb(); break;
        case Model::optical: optical.process (p, numChannels, numSamples);  reduction = optical.gainReductionDb(); break;
        case Model::limiter: limiter.process (p, numChannels, numSamples);  reduction = limiter.gainReductionDb(); break;
        case Model::fet:     fet.process (p, numChannels, numSamples);      reduction = fet.gainReductionDb(); break;
        case Model::variableMu: variableMu.process (p, numChannels, numSamples); reduction = variableMu.gainReductionDb(); break;
        case Model::tubeOpto:   tubeOpto.process (p, numChannels, numSamples);   reduction = tubeOpto.gainReductionDb(); break;
    }

    const auto index = (size_t) model;
    delayRing (padRings[index], padPositions[index], data, numChannels, start, numSamples, latencyFor (model) - modelLatency (model));
    return (float) reduction;
}

juce::AudioProcessorEditor* CompressorNode::createEditor()
{
    return new CompressorEditor (*this);
}

bool CompressorNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void CompressorNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Compressor";
    description.uniqueId = 0x434F4D50; // "COMP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void CompressorNode::getStateInformation (juce::MemoryBlock& destData)
{
    static const char* modelNames[] = { "ota", "vca", "optical", "limiter", "fet", "variableMu", "tubeOpto" };
    juce::XmlElement xml ("COMPRESSOR_SETTINGS");
    xml.setAttribute ("model", modelNames[(int) getModel()]);
    xml.setAttribute ("sensitivity", (double) sensitivityParam->get());
    xml.setAttribute ("output", (double) outputParam->get());
    xml.setAttribute ("sustain", (double) sustainParam->get());
    xml.setAttribute ("attack", (double) attackParam->get());
    xml.setAttribute ("tone", (double) toneParam->get());
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("drive", (double) driveParam->get());
    xml.setAttribute ("peakReduction", (double) peakReductionParam->get());
    xml.setAttribute ("gain", (double) gainParam->get());
    xml.setAttribute ("limit", limitParam->isOn());
    xml.setAttribute ("input", (double) inputParam->get());
    xml.setAttribute ("ceiling", (double) ceilingParam->get());
    xml.setAttribute ("release", (double) releaseParam->get());
    xml.setAttribute ("fetInput", (double) fetInputParam->get());
    xml.setAttribute ("fetOutput", (double) fetOutputParam->get());
    xml.setAttribute ("fetAttack", (double) fetAttackParam->get());
    xml.setAttribute ("fetRelease", (double) fetReleaseParam->get());
    xml.setAttribute ("ratio", ratioNames[(size_t) juce::jlimit (0, (int) ratioNames.size() - 1, ratioParam->getIndex())]);
    for (auto* p : { muInputParam, muBalanceParam, muOutputParam, optoThresholdParam, optoRatioParam, optoAttackParam, optoReleaseParam, optoGainParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("muRecovery", recoveryNames[(size_t) juce::jlimit (0, 2, muRecoveryParam->getIndex())]);
    xml.setAttribute ("muDouble", muDoubleParam->isOn());
    xml.setAttribute ("optoTiming", timingNames[(size_t) juce::jlimit (0, 2, optoTimingParam->getIndex())]);
    xml.setAttribute ("link", linkParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    xml.setAttribute ("meterView", getMeterShowsOutput() ? "output" : "reduction");
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

/** A parameter's default, in its own units: what a setting missing from a saved preset gets. */
static float defaultOf (const InternalParameter& parameter)
{
    return parameter.getRange().convertFrom0to1 (parameter.getDefaultValue());
}

void CompressorNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("COMPRESSOR_SETTINGS"))
        {
            const auto model = xml->getStringAttribute ("model", "ota");
            modelParam->set (model == "tubeOpto" ? 6.0f : model == "variableMu" ? 5.0f : model == "fet" ? 4.0f : model == "limiter" ? 3.0f : model == "optical" ? 2.0f : model == "vca" ? 1.0f : 0.0f);
            sensitivityParam->set ((float) xml->getDoubleAttribute ("sensitivity", (double) defaultOf (*sensitivityParam)));
            outputParam->set ((float) xml->getDoubleAttribute ("output", (double) defaultOf (*outputParam)));
            sustainParam->set ((float) xml->getDoubleAttribute ("sustain", (double) defaultOf (*sustainParam)));
            attackParam->set ((float) xml->getDoubleAttribute ("attack", (double) defaultOf (*attackParam)));
            toneParam->set ((float) xml->getDoubleAttribute ("tone", (double) defaultOf (*toneParam)));
            levelParam->set ((float) xml->getDoubleAttribute ("level", (double) defaultOf (*levelParam)));
            driveParam->set ((float) xml->getDoubleAttribute ("drive", (double) defaultOf (*driveParam)));
            peakReductionParam->set ((float) xml->getDoubleAttribute ("peakReduction", (double) defaultOf (*peakReductionParam)));
            gainParam->set ((float) xml->getDoubleAttribute ("gain", (double) defaultOf (*gainParam)));
            limitParam->set (xml->getBoolAttribute ("limit", defaultOf (*limitParam) > 0.5f) ? 1.0f : 0.0f);
            inputParam->set ((float) xml->getDoubleAttribute ("input", (double) defaultOf (*inputParam)));
            ceilingParam->set ((float) xml->getDoubleAttribute ("ceiling", (double) defaultOf (*ceilingParam)));
            releaseParam->set ((float) xml->getDoubleAttribute ("release", (double) defaultOf (*releaseParam)));
            for (auto* p : { fetInputParam, fetOutputParam, fetAttackParam, fetReleaseParam })
                p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) defaultOf (*p)));
            const auto ratio = xml->getStringAttribute ("ratio", ratioNames[0]);
            for (size_t i = 0; i < ratioNames.size(); ++i)
                if (ratio == ratioNames[i])
                    ratioParam->set ((float) i);
            for (auto* p : { muInputParam, muBalanceParam, muOutputParam, optoThresholdParam, optoRatioParam, optoAttackParam, optoReleaseParam, optoGainParam })
                p->set ((float) xml->getDoubleAttribute (p->getParameterID(), (double) defaultOf (*p)));
            muDoubleParam->set (xml->getBoolAttribute ("muDouble", defaultOf (*muDoubleParam) > 0.5f) ? 1.0f : 0.0f);
            const auto restoreChoice = [&xml] (InternalParameter& p, const std::array<const char*, 3>& names)
            {
                const auto saved = xml->getStringAttribute (p.getParameterID());
                const auto found = std::find_if (names.begin(), names.end(), [&saved] (const char* name) { return saved == name; });
                p.set (found != names.end() ? (float) (found - names.begin()) : defaultOf (p));
            };
            restoreChoice (*muRecoveryParam, recoveryNames);
            restoreChoice (*optoTimingParam, timingNames);
            linkParam->set (xml->getBoolAttribute ("link", defaultOf (*linkParam) > 0.5f) ? 1.0f : 0.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
            setMeterShowsOutput (xml->getStringAttribute ("meterView") == "output");
        }
    }
}
