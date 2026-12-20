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

// The Digital Delay's window. The unit's panel: Model and Mode, a picture of the repeats, Time
// (or its note value, with Sync), Right or Taps, Feedback, the modulation's Rate and Depth, Mix,
// Reverse and Filter Sweep. Below: Low Cut, High Cut, Drive and Sync, then Hold and On footswitches.

#include "DigitalDelayNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "../UI/CurveColours.h"

//==============================================================================
class DigitalDelayEditor final : public Curve::ScalingEditor,
                                 private juce::Timer
{
public:
    explicit DigitalDelayEditor (DigitalDelayNode& owner)
        : ScalingEditor (owner, baseWidth, 402, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Digital Delay", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 3> modelTips {
            "An early-1980s rack delay: 12-bit converters behind a compander, on a clock that slows for longer delays, so the repeats darken as Time goes up (a 16 kHz band up to 0.8 s, 6.5 kHz at 2 s) and bend in pitch as you turn it",
            "A late-1980s rack delay: 16-bit converters at 32 kHz, with a 14 kHz band. Turning Time crossfades to the new delay",
            "No converters: full-range and noise-free. Turning Time crossfades to the new delay"
        };
        setUpButtons (modelButtons, DigitalDelayNode::modelNames, { modelTips[0], modelTips[1], modelTips[2] });

        const std::array<const char*, 4> modeTips {
            "The input summed to mono, one delay, on both sides",
            "Left and right each their own delay; Right sets the right's time, as a share of Time",
            "The input summed into the left, whose repeat feeds the right, whose repeat feeds back the left: the repeats alternate sides",
            "One delay heard at Taps points spread evenly across Time, alternately left and right; the last, in the center, feeds back"
        };
        setUpButtons (modeButtons, DigitalDelayNode::modeNames, { modeTips[0], modeTips[1], modeTips[2], modeTips[3] });

        setUpKnob (timeSlider, timeLabel, "Time", 375.0, "The delay, from 2 ms to 4 s");
        setUpKnob (divisionSlider, divisionLabel, "Time", (double) DigitalDelayNode::defaultDivision, "The delay, as a note value at the tempo");
        setUpKnob (rightSlider, rightLabel, "Right", 75.0, "Stereo: the right side's delay, as a share of Time");
        setUpKnob (tapsSlider, tapsLabel, "Taps", 4.0, "Multi-Tap: how many points the delay is heard at, spread evenly across Time");
        setUpKnob (feedbackSlider, feedbackLabel, "Feedback", 35.0, "How much of each repeat goes back in, for more repeats");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 20.0, "Takes the lows off the repeats, each time round: Off at the bottom");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 20000.0, "Takes the highs off the repeats, each time round, so they darken as they go: Off at the top");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "Pushes the analog input stage into saturation, with its level made up: the more Drive, the more the repeats saturate and sustain");
        setUpKnob (rateSlider, rateLabel, "Rate", 0.5, "The modulation's speed");
        setUpKnob (depthSlider, depthLabel, "Depth", 0.0, "How far the modulation sweeps the delay: a little for a chorus-like shimmer, more for vibrato");
        setUpKnob (mixSlider, mixLabel, "Mix", 35.0, "The dry sound against the repeats, from dry to all repeats");

        for (auto* b : { &syncButton, &reverseButton, &filterSweepButton })
        {
            b->setColour (juce::ToggleButton::tickColourId, accent);
            content.addAndMakeVisible (*b);
        }
        syncButton.setTooltip ("Follows the tempo: Time becomes a note value");
        filterSweepButton.setTooltip ("Rate and Depth sweep a filter over the repeats, around 1 kHz, instead of the delay: a talking, wah-like movement. "
                                      "At Depth 0 it holds still, for thin, telephone-like repeats");

        // Hold is played, not set: a footswitch of its own, lit while the repeats are held
        holdSwitch.setTooltip ("Loops what's in the delay for as long as it's on, without it fading or darkening, and shuts the input out. Time stays as it was until you let go");
        holdSwitch.setLitWhenToggled (true, "Held", "Hold");
        holdSwitch.setLedColour (juce::Colour (0xffbfe3ff));
        content.addAndMakeVisible (holdSwitch);

        for (auto* k : panelKnobs())
            k->setLookAndFeel (&studioLook);

        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (accent);

        syncedLabel.setFont (juce::FontOptions (11.0f));
        syncedLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        syncedLabel.setJustificationType (juce::Justification::centredLeft);
        content.addAndMakeVisible (syncedLabel);

        syncBinding.onParameterChanged = [this] { showControls(); };
        modeBinding.onParameterChanged = [this] { showControls(); };
        filterSweepBinding.onParameterChanged = [this] { showControls(); };

        setAccent (accent);
        setCompactName ("Digital Delay");
        setBaseSizes ({ baseWidth, 402 }, {}, liveWideSize (3, 2), liveNarrowSize (3, 2));
        openAtBaseSize();
        showControls();
        requestPicture();
        startTimerHz (15);
    }

    ~DigitalDelayEditor() override
    {
        stopTimer();
        for (auto* k : panelKnobs())
            k->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            layoutLiveControls ({ { { timeSlider, timeLabel }, { divisionSlider, divisionLabel } },
                                  { { feedbackSlider, feedbackLabel } },
                                  { { mixSlider, mixLabel } } },
                                { &holdSwitch });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);

        // Each button as wide as its text needs, at the buttons' own size
        const auto widthOf = [this] (juce::TextButton& b)
        {
            return juce::GlyphArrangement::getStringWidthInt (getLookAndFeel().getTextButtonFont (b, 24), b.getButtonText()) + 24;
        };
        int x = 14;
        for (auto& b : modelButtons)
        {
            const int w = widthOf (b);
            b.setBounds (x, 46, w, 24);
            x += w;
        }
        x = width - 14;
        for (auto it = modeButtons.rbegin(); it != modeButtons.rend(); ++it)
        {
            const int w = widthOf (*it);
            x -= w;
            it->setBounds (x, 46, w, 24);
        }

        // The unit's panel: Model and Mode, the repeats, the knobs, then Reverse and Filter Sweep
        graph.setBounds (content.getLocalBounds());
        graph.setAreas ({ 6, 38, width - 12, panelBottom - 38 }, { 14, 78, width - 28, 58 });

        const int pitch = (width - 20) / 6;
        const auto spread = [&] (juce::Slider& slider, juce::Label& label, int column, int top)
        {
            const int left = 10 + column * pitch + (pitch - slotWidth) / 2;
            label.setBounds (left, top, slotWidth, 16);
            slider.setBounds (left + 4, top + 16, slotWidth - 8, 80);
        };
        spread (timeSlider, timeLabel, 0, 140);
        spread (divisionSlider, divisionLabel, 0, 140);
        spread (rightSlider, rightLabel, 1, 140);
        spread (tapsSlider, tapsLabel, 1, 140);
        spread (feedbackSlider, feedbackLabel, 2, 140);
        spread (rateSlider, rateLabel, 3, 140);
        spread (depthSlider, depthLabel, 4, 140);
        spread (mixSlider, mixLabel, 5, 140);

        reverseButton.setBounds (width / 2 - 140, 244, 110, 22);
        filterSweepButton.setBounds (width / 2 + 10, 244, 140, 22);

        // Curve's own below: the repeats' tone and drive, Sync, then the footswitches
        const int below = panelBottom + 8;
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            const int left = 10 + slot * slotWidth;
            label.setBounds (left, below, slotWidth, 16);
            slider.setBounds (left + 4, below + 16, slotWidth - 8, 80);
        };
        place (lowCutSlider, lowCutLabel, 0);
        place (highCutSlider, highCutLabel, 1);
        place (driveSlider, driveLabel, 2);
        syncButton.setBounds (14 + 3 * slotWidth, below + 30, 96, 22);
        syncedLabel.setBounds (14 + 3 * slotWidth + 8, below + 56, 96, 18);
        holdSwitch.setBounds (width - 10 - 2 * switchWidth - 8, below, switchWidth, 110);
    }

private:
    static constexpr int slotWidth = 84, switchWidth = 86, panelBottom = 276;
    static constexpr int baseWidth = 580;
    const juce::Colour accent { 0xff6f9fd8 };   // a cool blue

    juce::Rectangle<int> getBypassArea() const override
    {
        return { content.getWidth() - 10 - switchWidth, panelBottom + 8, switchWidth, 110 };
    }

    std::array<juce::Slider*, 8> panelKnobs()
    {
        return { &timeSlider, &divisionSlider, &rightSlider, &tapsSlider, &feedbackSlider, &rateSlider, &depthSlider, &mixSlider };
    }

    /** What shapes the picture, to see when it needs working out again: the settings, and the
        tempo's delay while synced. */
    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        key.push_back ((float) node.getSyncedSeconds());
        return key;
    }

    /** The repeats, worked out on the worker by the delay as set. */
    void requestPicture()
    {
        shownKey = pictureKey();
        worker.request ([this]
        {
            auto worked = node.previewEchoes (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, echoes = std::move (worked)]
            {
                graph.setEnvelope (echoes, 0.0, accent, "The repeats alone, after a short burst of noise at -12 dBFS");
            });
        });
    }

    template <size_t N>
    void setUpButtons (std::array<juce::TextButton, N>& buttons, const juce::StringArray& names, std::array<const char*, N> tips)
    {
        for (size_t i = 0; i < N; ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (names[(int) i]);
            int edges = 0;
            if (i > 0)     edges |= juce::Button::ConnectedOnLeft;
            if (i + 1 < N) edges |= juce::Button::ConnectedOnRight;
            b.setConnectedEdges (edges);
            b.setColour (juce::TextButton::buttonOnColourId, accent);
            b.setTooltip (tips[i]);
            content.addAndMakeVisible (b);
        }
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    /** Sync swaps Time's knob for the note value's; Mode shows Right (Stereo) or Taps (Multi-Tap). */
    void showControls()
    {
        const bool synced = node.getSyncParameter().isOn();
        timeSlider.setVisible (! synced);
        timeLabel.setVisible (! synced);
        divisionSlider.setVisible (synced);
        divisionLabel.setVisible (synced);
        syncedLabel.setVisible (synced);

        const int mode = node.getModeParameter().getIndex();
        const bool multiTap = mode == DigitalDelayDsp::multiTap;
        tapsSlider.setVisible (multiTap);
        tapsLabel.setVisible (multiTap);
        rightSlider.setVisible (! multiTap);
        rightLabel.setVisible (! multiTap);
        const bool stereo = mode == DigitalDelayDsp::stereo;
        rightSlider.setEnabled (stereo);
        rightLabel.setEnabled (stereo);
        rightSlider.setTooltip (stereo ? "The right side's delay, as a share of Time"
                                       : "Stereo only: the right side's delay, as a share of Time");

        reverseButton.setEnabled (! multiTap);
        reverseButton.setTooltip (multiTap ? "Not in Multi-Tap"
                                           : "Plays each stretch of Time backwards. What's fed back is reversed again, so alternate repeats play forwards");

        const bool sweep = node.getFilterSweepParameter().isOn();
        depthSlider.setTooltip (sweep ? "How far the filter sweeps, up to two octaves each way"
                                      : "How far the modulation sweeps the delay: a little for a chorus-like shimmer, more for vibrato");
        depthSlider.updateText();
        showSynced();
    }

    void showSynced()
    {
        if (! node.getSyncParameter().isOn())
            return;
        syncedLabel.setText (node.isSyncTooLong() ? "4 s (max)" : DigitalDelayNode::timeText (node.getSyncedSeconds()),
                             juce::dontSendNotification);
    }

    void timerCallback() override
    {
        showSynced();
        if (pictureKey() != shownKey)
            requestPicture();
    }

    DigitalDelayNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    Curve::BypassSwitch holdSwitch;
    juce::Label titleLabel, syncedLabel;
    std::array<juce::TextButton, 3> modelButtons;
    std::array<juce::TextButton, 4> modeButtons;
    juce::Slider timeSlider, divisionSlider, rightSlider, tapsSlider, feedbackSlider, lowCutSlider, highCutSlider,
                 driveSlider, rateSlider, depthSlider, mixSlider;
    juce::Label timeLabel, divisionLabel, rightLabel, tapsLabel, feedbackLabel, lowCutLabel, highCutLabel,
                driveLabel, rateLabel, depthLabel, mixLabel;
    juce::ToggleButton syncButton { "Sync" }, reverseButton { "Reverse" }, filterSweepButton { "Filter Sweep" };

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &modelButtons[0], &modelButtons[1], &modelButtons[2] }, 1 };
    InternalChoiceButtonsBinding modeBinding  { node.getModeParameter(), { &modeButtons[0], &modeButtons[1], &modeButtons[2], &modeButtons[3] }, 2 };
    InternalSliderBinding timeBinding         { node.getTimeParameter(), timeSlider };
    InternalSliderBinding divisionBinding     { node.getDivisionParameter(), divisionSlider };
    InternalSliderBinding rightBinding        { node.getRightParameter(), rightSlider };
    InternalSliderBinding tapsBinding         { node.getTapsParameter(), tapsSlider };
    InternalSliderBinding feedbackBinding     { node.getFeedbackParameter(), feedbackSlider };
    InternalSliderBinding lowCutBinding       { node.getLowCutParameter(), lowCutSlider };
    InternalSliderBinding highCutBinding      { node.getHighCutParameter(), highCutSlider };
    InternalSliderBinding driveBinding        { node.getDriveParameter(), driveSlider };
    InternalSliderBinding rateBinding         { node.getRateParameter(), rateSlider };
    InternalSliderBinding depthBinding        { node.getDepthParameter(), depthSlider };
    InternalSliderBinding mixBinding          { node.getMixParameter(), mixSlider };
    InternalButtonBinding syncBinding         { node.getSyncParameter(), syncButton };
    InternalButtonBinding holdBinding         { node.getHoldParameter(), holdSwitch };
    InternalButtonBinding reverseBinding      { node.getReverseParameter(), reverseButton };
    InternalButtonBinding filterSweepBinding  { node.getFilterSweepParameter(), filterSweepButton };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

juce::AudioProcessorEditor* DigitalDelayNode::createEditor()
{
    return new DigitalDelayEditor (*this);
}
