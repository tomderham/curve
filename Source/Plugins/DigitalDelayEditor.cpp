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
// (or its note value, with Sync), Right or Taps, Feedback, the modulation's Rate and Depth, Mix;
// under them, Sync, Reverse and Filter Sweep. Below the panel: Low Cut, High Cut, Drive and Duck, then
// Hold and On footswitches.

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
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Digital Delay", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 3> modelTips {
            "Each repeat darker than the last; turning Time bends the pitch",
            "Clear repeats; turning Time doesn't bend the pitch",
            "Full-range, noise-free repeats"
        };
        setUpButtons (modelButtons, DigitalDelayNode::modelNames, { modelTips[0], modelTips[1], modelTips[2] }, true);

        const std::array<const char*, 4> modeTips {
            "The same repeats on both sides",
            "Separate left and right delays; Right sets the right side's time",
            "Repeats alternate between left and right",
            "Several repeats spread evenly across Time; Taps sets how many"
        };
        setUpButtons (modeButtons, DigitalDelayNode::modeNames, { modeTips[0], modeTips[1], modeTips[2], modeTips[3] }, false);

        setUpKnob (timeSlider, timeLabel, "Time", 375.0, "Delay time");
        setUpKnob (divisionSlider, divisionLabel, "Time", (double) DigitalDelayNode::defaultDivision, "Delay time, as a note value");
        setUpKnob (rightSlider, rightLabel, "Right", 75.0, "Stereo: the right side's delay, as a share of Time");
        setUpKnob (tapsSlider, tapsLabel, "Taps", 4.0, "How many repeats across Time");
        setUpKnob (feedbackSlider, feedbackLabel, "Feedback", 35.0, "Higher gives more repeats");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 20.0, "Cuts lows from the repeats. Off at minimum");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 20000.0, "Cuts highs from the repeats, more each time. Off at maximum");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "Higher saturates and sustains the repeats more");
        setUpKnob (duckSlider, duckLabel, "Duck", 0.0, "Turns the repeats down while you play");
        setUpKnob (rateSlider, rateLabel, "Rate", 0.5, "Modulation speed");
        setUpKnob (depthSlider, depthLabel, "Depth", 0.0, "How much the repeats waver: low for shimmer, high for vibrato");
        setUpKnob (mixSlider, mixLabel, "Mix", 35.0, "Balance of dry sound and repeats");

        for (auto* b : { &syncButton, &reverseButton, &filterSweepButton })
        {
            b->setColour (juce::ToggleButton::tickColourId, accent);
            content.addAndMakeVisible (*b);
        }
        syncButton.setTooltip ("Follows the tempo: Time becomes a note value");
        filterSweepButton.setTooltip ("Rate and Depth sweep a filter on the repeats, instead of the delay");

        // Hold is played, not set: a footswitch of its own, lit while the repeats are held
        holdSwitch.setTooltip ("Loop the current repeats and shut out new input");
        holdSwitch.setLitWhenToggled (true, "Held", "Hold");
        holdSwitch.setLedColour (juce::Colour (0xffbfe3ff));
        content.addAndMakeVisible (holdSwitch);

        for (auto* k : panelKnobs())
            k->setLookAndFeel (&studioLook);

        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (accent);

        syncBinding.onParameterChanged = [this] { showControls(); };
        modeBinding.onParameterChanged = [this] { showControls(); };
        filterSweepBinding.onParameterChanged = [this] { showControls(); };
        depthBinding.onParameterChanged = [this] { showRate(); };

        setAccent (accent);
        setCompactName ("Digital Delay");
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3, 2), liveNarrowSize (3, 2));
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
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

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
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom), Curve::Faceplate::Layout::well (width, 78, 96));

        const int pitch = (width - 20) / 6;
        const auto spread = [&] (juce::Slider& slider, juce::Label& label, int column, int top)
        {
            // With neither Right nor Taps, the other five are centred
            const bool five = ! rightSlider.isVisible() && ! tapsSlider.isVisible();
            const int shift = five ? (column == 0 ? pitch / 2 : -pitch / 2) : 0;
            const int left = 10 + column * pitch + (pitch - slotWidth) / 2 + shift;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth);
        };
        spread (timeSlider, timeLabel, 0, knobsTop);
        spread (divisionSlider, divisionLabel, 0, knobsTop);
        spread (rightSlider, rightLabel, 1, knobsTop);
        spread (tapsSlider, tapsLabel, 1, knobsTop);
        spread (feedbackSlider, feedbackLabel, 2, knobsTop);
        spread (rateSlider, rateLabel, 3, knobsTop);
        spread (depthSlider, depthLabel, 4, knobsTop);
        spread (mixSlider, mixLabel, 5, knobsTop);

        // Each switch under what it changes: Time, the repeats, and the modulation
        const auto centre = [] (const juce::Slider& s) { return s.getBounds().getCentreX(); };
        syncButton.setBounds (centre (timeSlider) - 36, switchesTop, 72, 22);
        reverseButton.setBounds (centre (feedbackSlider) - 46, switchesTop, 92, 22);
        filterSweepButton.setBounds ((centre (rateSlider) + centre (depthSlider)) / 2 - 62, switchesTop, 124, 22);

        // The delay, its modulation, and Mix, apart from each other
        const auto between = [&] (const juce::Slider& a, const juce::Slider& b)
        {
            return juce::Rectangle<int> ((centre (a) + centre (b)) / 2, knobsTop + 4, 1, switchesTop + 20 - knobsTop - 4);
        };
        graph.setDividers ({ between (feedbackSlider, rateSlider), between (depthSlider, mixSlider) });

        // Curve's own below: the repeats' tone and drive, and Duck, then the footswitches
        const int below = panelBottom + 8;
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            const int left = 14 + slot * 90;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, below, slotWidth, Curve::Faceplate::Layout::ownKnobHeight);
        };
        place (lowCutSlider, lowCutLabel, 0);
        place (highCutSlider, highCutLabel, 1);
        place (driveSlider, driveLabel, 2);
        place (duckSlider, duckLabel, 3);
        holdSwitch.setBounds (Curve::Faceplate::Layout::footswitch (width, panelBottom, 1));
    }

private:
    static constexpr int slotWidth = 84, knobsTop = 180, switchesTop = 282, panelBottom = 314;
    static constexpr int baseWidth = 580, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    const juce::Colour accent { 0xff6f9fd8 };   // a cool blue

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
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
            auto worked = node.previewEchoes();
            return std::function<void()> ([this, echoes = std::move (worked)]
            {
                Curve::Faceplate::GraphPanel::Echoes shown { echoes.seconds, echoes.played, {} };
                for (const auto& e : echoes.repeats)
                    shown.repeats.push_back ({ e.at, e.left, e.right, e.bright });
                graph.setEchoes (std::move (shown), "played", "repeats", accent);
            });
        });
    }

    template <size_t N>
    void setUpButtons (std::array<juce::TextButton, N>& buttons, const juce::StringArray& names, std::array<const char*, N> tips, bool main)
    {
        for (size_t i = 0; i < N; ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (names[(int) i]);
            int edges = 0;
            if (i > 0)     edges |= juce::Button::ConnectedOnLeft;
            if (i + 1 < N) edges |= juce::Button::ConnectedOnRight;
            b.setConnectedEdges (edges);
            // Mode's are lighter than Model's, so the two don't read as one row
            b.setColour (juce::TextButton::buttonOnColourId, main ? accent : accent.withAlpha (0.3f));
            if (! main)
                b.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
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

        const int mode = node.getModeParameter().getIndex();
        const bool multiTap = mode == DigitalDelayDsp::multiTap;
        tapsSlider.setVisible (multiTap);
        tapsLabel.setVisible (multiTap);
        const bool stereo = mode == DigitalDelayDsp::stereo;
        rightSlider.setVisible (stereo);
        rightLabel.setVisible (stereo);
        reverseButton.setVisible (! multiTap);
        if (! isReduced())
            layoutContent();

        const bool sweep = node.getFilterSweepParameter().isOn();
        depthSlider.setTooltip (sweep ? "How far the filter sweeps"
                                      : "How much the repeats waver: low for shimmer, high for vibrato");
        depthSlider.updateText();
        showRate();
        showTimes();
    }

    /** With no Depth, Rate does nothing yet. */
    void showRate()
    {
        const float alpha = node.getDepthParameter().get() > 0.0f ? 1.0f : 0.45f;
        rateSlider.setAlpha (alpha);
        rateLabel.setAlpha (alpha);
    }

    /** The times that Sync's note and Right come to, beside their names. */
    void showTimes()
    {
        divisionLabel.setText ("Time  " + (node.isSyncTooLong() ? juce::String ("4 s (max)") : DigitalDelayNode::timeText (node.getSyncedSeconds())),
                               juce::dontSendNotification);
        rightLabel.setText ("Right  " + DigitalDelayNode::timeText (node.getRightSeconds()), juce::dontSendNotification);
    }

    void timerCallback() override
    {
        showTimes();
        if (pictureKey() != shownKey)
            requestPicture();
    }

    DigitalDelayNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    Curve::BypassSwitch holdSwitch;
    juce::Label titleLabel;
    std::array<juce::TextButton, 3> modelButtons;
    std::array<juce::TextButton, 4> modeButtons;
    juce::Slider timeSlider, divisionSlider, rightSlider, tapsSlider, feedbackSlider, lowCutSlider, highCutSlider,
                 driveSlider, duckSlider, rateSlider, depthSlider, mixSlider;
    juce::Label timeLabel, divisionLabel, rightLabel, tapsLabel, feedbackLabel, lowCutLabel, highCutLabel,
                driveLabel, duckLabel, rateLabel, depthLabel, mixLabel;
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
    InternalSliderBinding duckBinding         { node.getDuckParameter(), duckSlider };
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
