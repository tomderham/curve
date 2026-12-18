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

#include "ModulationNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"

namespace
{
    /**
        The pedal's part of the window: a panel behind its controls, with a window onto the delay
        chip: its delay over the first seconds after switching on, as the model's own sweep gives
        it at the controls as set. Manual, Depth and Rate (or the model's own) shape it. Drawn
        when the controls change; it doesn't move.
    */
    class SweepPanel final : public juce::Component
    {
    public:
        static constexpr double seconds = 4.0;

        SweepPanel()
        {
            setInterceptsMouseClicks (false, false);
            setBufferedToImage (true);
        }

        void setAreas (juce::Rectangle<int> newPanel, juce::Rectangle<int> newWell)
        {
            panel = newPanel;
            well = newWell;
            repaint();
        }

        void setSweep (std::vector<double> newDelays, juce::Range<double> newRange, juce::Colour newColour, juce::String newCaption)
        {
            echoes.clear();
            delays = std::move (newDelays);
            range = newRange;
            colour = newColour;
            caption = std::move (newCaption);
            repaint();
        }

        /** The echoes instead of a sweep: the output's peaks over the window, after a burst at the start. */
        void setEchoes (std::vector<float> newPeaks, double newDelay, juce::Colour newColour, juce::String newCaption)
        {
            delays.clear();
            echoes = std::move (newPeaks);
            echoDelay = newDelay;
            colour = newColour;
            caption = std::move (newCaption);
            repaint();
        }

        /** Where the plot is, for a readout over it. */
        juce::Rectangle<int> getPlotArea() const { return well.reduced (6, 5); }

        void paint (juce::Graphics& g) override
        {
            if (panel.isEmpty())
                return;

            Curve::Faceplate::drawPanel (g, panel.toFloat(), Curve::Faceplate::panelColour (colour));
            Curve::Faceplate::drawWell (g, well.toFloat());

            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (well.reduced (1));
            if (! echoes.empty())
                drawEchoes (g, well.toFloat().reduced (6.0f, 5.0f));
            else
                drawSweep (g, well.toFloat().reduced (6.0f, 5.0f));
        }

    private:
        /** The caption, the window's length, and what's left for the plot. */
        juce::Rectangle<float> drawFrame (juce::Graphics& g, juce::Rectangle<float> area)
        {
            g.setFont (juce::FontOptions (9.0f));
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.drawText (caption, area.removeFromTop (11.0f), juce::Justification::centredLeft, false);
            g.drawText (juce::String ((int) seconds) + " s", area.withTrimmedTop (area.getHeight() - 11.0f), juce::Justification::centredRight, false);
            return area;
        }

        void drawSeconds (juce::Graphics& g, juce::Rectangle<float> plot)
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            for (int second = 1; second < (int) seconds; ++second)
            {
                const float x = plot.getX() + plot.getWidth() * (float) (second / seconds);
                g.drawVerticalLine (juce::roundToInt (x), plot.getBottom() - 3.0f, plot.getBottom());
            }
        }

        void drawEchoes (juce::Graphics& g, juce::Rectangle<float> area)
        {
            area = drawFrame (g, area);
            auto plot = area.withTrimmedLeft (34.0f).withTrimmedTop (5.0f).withTrimmedBottom (2.0f).withTrimmedRight (18.0f);

            // Level in dB, 0 dBFS at the top, -60 at the bottom
            constexpr float floorDb = -60.0f;
            const auto yFor = [&] (float peak)
            {
                const float db = juce::jlimit (floorDb, 0.0f, 20.0f * std::log10 (peak + 1.0e-9f));
                return plot.getBottom() - plot.getHeight() * (db - floorDb) / -floorDb;
            };
            for (float db : { 0.0f, -30.0f })
            {
                const float y = plot.getBottom() - plot.getHeight() * (db - floorDb) / -floorDb;
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
                g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
                g.drawText (juce::String ((int) db) + " dB", juce::Rectangle<float> (area.getX(), y - 6.0f, 32.0f, 12.0f),
                            juce::Justification::centredRight, false);
            }
            drawSeconds (g, plot);

            // The output's envelope: the burst (the dry, dimmed) and the echoes after it
            juce::Path envelope;
            envelope.startNewSubPath (plot.getBottomLeft());
            for (size_t i = 0; i < echoes.size(); ++i)
            {
                const float x = plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) echoes.size();
                envelope.lineTo (x, yFor (echoes[i]));
            }
            envelope.lineTo (plot.getBottomRight());
            envelope.closeSubPath();

            const float dryEnd = plot.getX() + plot.getWidth() * (float) (0.5 * echoDelay / seconds);
            {
                juce::Graphics::ScopedSaveState dry (g);
                g.reduceClipRegion (juce::Rectangle<float> (plot.getX(), plot.getY(), dryEnd - plot.getX(), plot.getHeight()).toNearestInt());
                g.setColour (Curve::Colours::dimText.withAlpha (0.6f));
                g.fillPath (envelope);
            }
            g.reduceClipRegion (juce::Rectangle<float> (dryEnd, plot.getY(), plot.getRight() - dryEnd, plot.getHeight() + 1.0f).toNearestInt());
            g.setColour (colour.withAlpha (0.35f));
            g.fillPath (envelope);
            g.setColour (colour.brighter (0.25f));
            g.strokePath (envelope, juce::PathStrokeType (1.2f));
        }

        void drawSweep (juce::Graphics& g, juce::Rectangle<float> area)
        {
            area = drawFrame (g, area);

            auto plot = area.withTrimmedLeft (34.0f).withTrimmedTop (5.0f).withTrimmedBottom (2.0f).withTrimmedRight (18.0f);
            if (delays.size() < 2 || range.getStart() <= 0.0)
                return;

            // Longer delays up, on a log scale, with a little room above and below
            const double low = range.getStart() / 1.15, high = range.getEnd() * 1.15;
            const auto yFor = [&] (double d)
            {
                const double t = std::log (std::max (d, 1e-9) / low) / std::log (high / low);
                return plot.getBottom() - (float) t * plot.getHeight();
            };

            // Grid lines at round delays, as many as fit
            static constexpr double ticksMs[] = { 0.2, 0.3, 0.5, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 15, 20, 30, 50, 75, 100, 150, 200, 300, 500 };
            float lastY = 1.0e9f;
            for (auto ms : ticksMs)
            {
                const double d = ms / 1000.0;
                if (d < low || d > high)
                    continue;
                const float y = yFor (d);
                if (lastY - y < 13.0f)
                    continue;
                lastY = y;
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
                g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
                g.drawText (juce::String (ms, ms < 1.0 ? 1 : 0) + " ms", juce::Rectangle<float> (area.getX(), y - 6.0f, 32.0f, 12.0f),
                            juce::Justification::centredRight, false);
            }

            drawSeconds (g, plot);

            juce::Path trace;
            for (size_t i = 0; i < delays.size(); ++i)
            {
                const juce::Point<float> p { plot.getX() + plot.getWidth() * (float) i / (float) (delays.size() - 1), yFor (delays[i]) };
                if (i == 0)
                    trace.startNewSubPath (p);
                else
                    trace.lineTo (p);
            }
            g.setColour (colour.withAlpha (0.25f));
            g.strokePath (trace, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (colour.brighter (0.25f));
            g.strokePath (trace, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::Rectangle<int> panel, well;
        std::vector<double> delays;
        std::vector<float> echoes;
        double echoDelay = 0.0;
        juce::Range<double> range;
        juce::Colour colour;
        juce::String caption;
    };
}

//==============================================================================
class ModulationEditor final : public Curve::ScalingEditor,
                               private juce::Timer
{
public:
    explicit ModulationEditor (ModulationNode& owner)
        : ScalingEditor (owner, 400, 340, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (sweepPanel);

        titleLabel.setText ("BBD Modulation", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments ({ &flangerButton, &chorusButton, &delayButton, &vibratoButton, &bassChorusButton });
        for (auto* b : { &flangerButton, &chorusButton, &delayButton, &vibratoButton })
            b->setTooltip ("Modeled on the circuit of a classic 1980s BBD pedal");
        bassChorusButton.setTooltip ("Modeled on the circuit of a classic 1980s BBD bass chorus pedal, with the Low Filter of a later one");

        setUpKnob (manualSlider, manualLabel, "Manual", 50.0, "The delay when Depth is low");
        setUpKnob (depthSlider, depthLabel, "Depth", 50.0, "How far the LFO sweeps the delay");
        setUpKnob (rateSlider, rateLabel, "Rate", 30.0, "LFO speed");
        setUpKnob (resonanceSlider, resonanceLabel, "Res", 30.0, "Feedback; can oscillate by itself near the top");
        setUpKnob (chorusRateSlider, chorusRateLabel, "Rate", 30.0, "LFO speed, 3 s to 270 ms a sweep");
        setUpKnob (chorusDepthSlider, chorusDepthLabel, "Depth", 50.0, "How far the LFO sweeps the delay");
        setUpKnob (chorusWidthSlider, chorusWidthLabel, "Width", 100.0, "How far apart left and right are: 100% is the pedal's two outputs, 0% its left output on both sides, as into one amp");
        setUpKnob (repeatRateSlider, repeatRateLabel, "Repeat Rate", 50.0, "The delay, 300 ms to 20 ms");
        setUpKnob (echoSlider, echoLabel, "Echo", 50.0, "The level of the echoes");
        setUpKnob (intensitySlider, intensityLabel, "Intensity", 30.0, "How many repeats; from about 90% they run away");
        setUpKnob (vibratoRateSlider, vibratoRateLabel, "Rate", 30.0, "LFO speed, 2 to 14 Hz");
        setUpKnob (vibratoDepthSlider, vibratoDepthLabel, "Depth", 50.0, "How far the pitch swings");
        setUpKnob (riseTimeSlider, riseTimeLabel, "Rise Time", 0.0, "How long the vibrato takes to come up when switched on, up to about 3 s");
        setUpKnob (bassRateSlider, bassRateLabel, "Rate", 30.0, "LFO speed, 0.3 to 3.6 Hz");
        setUpKnob (bassDepthSlider, bassDepthLabel, "Depth", 50.0, "How far the LFO sweeps the delay");
        setUpKnob (bassLevelSlider, bassLevelLabel, "E.Level", 100.0, "The chorus's level against the dry, -16 dB to equal; the circuit takes more lows out of the chorus as it rises");
        setUpKnob (lowFilterSlider, lowFilterLabel, "Low Filter", 100.0, "Keeps the lows out of the chorus: below 1 kHz at the knob's minimum, down to below 22 Hz, the pedal, at its maximum. Not on the pedal");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "How hard the signal drives the circuit; the level is compensated");
        setUpKnob (noiseSlider, noiseLabel, "Noise", -40.0, "The delay chip's hiss; 0 dB is the pedal's own level");

        modeLabel.setText ("Mode", juce::dontSendNotification);
        modeLabel.setFont (juce::FontOptions (11.0f));
        modeLabel.setJustificationType (juce::Justification::centred);
        modeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (modeLabel);

        setUpSegments ({ &modeOneButton, &modeTwoButton });
        smoothButton.setTooltip ("Filters out the delay chip's sampling images, a metallic hash at long delays. Not on the pedal");
        content.addChildComponent (smoothButton);

        modeOneButton.setTooltip ("Left: dry + chorus. Right: dry - chorus");
        modeTwoButton.setTooltip ("Left: chorus only. Right: dry");

        delayLabel.setFont (juce::FontOptions (9.0f));
        delayLabel.setJustificationType (juce::Justification::centredRight);
        delayLabel.setBorderSize ({});
        delayLabel.setColour (juce::Label::textColourId, Curve::Colours::text.withAlpha (0.8f));
        delayLabel.setTooltip ("The delay right now");
        content.addAndMakeVisible (delayLabel);

        // The pedal's knobs as on a pedal; Curve's own (Width, Low Filter, Drive, Noise) keep Curve's
        for (auto* slider : { &manualSlider, &depthSlider, &rateSlider, &resonanceSlider, &chorusRateSlider, &chorusDepthSlider,
                              &repeatRateSlider, &echoSlider, &intensitySlider, &vibratoRateSlider, &vibratoDepthSlider, &riseTimeSlider,
                              &bassRateSlider, &bassDepthSlider, &bassLevelSlider })
            slider->setLookAndFeel (&knobLook);

        modelBinding.onParameterChanged = [this] { showModel(); };
        showModel();
        openAtBaseSize();
        startTimerHz (15);
    }

    ~ModulationEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 95;   // four slots across the base width

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);
        // Each model's tab as wide as its name, the room left shared out, so every name is at the
        // same size (an equal width would shrink the longer names to fit)
        const std::array<juce::TextButton*, 5> tabs { &flangerButton, &chorusButton, &delayButton, &vibratoButton, &bassChorusButton };
        const int tabsWidth = 380;
        std::array<int, 5> textWidths {};
        int totalText = 0;
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            const auto font = tabs[i]->getLookAndFeel().getTextButtonFont (*tabs[i], 22);
            textWidths[i] = juce::GlyphArrangement::getStringWidthInt (font, tabs[i]->getButtonText());
            totalText += textWidths[i];
        }
        const int padding = juce::jmax (0, tabsWidth - totalText) / (int) tabs.size();
        int x = width / 2 - tabsWidth / 2;
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            const int w = i + 1 < tabs.size() ? textWidths[i] + padding : width / 2 + tabsWidth / 2 - x;
            tabs[i]->setBounds (x, 46, w, 22);
            x += w;
        }

        // The pedal's panel: the model, the delay's sweep and its controls; Curve's own below it
        sweepPanel.setBounds (content.getLocalBounds());
        sweepPanel.setAreas ({ 6, 38, width - 12, 200 }, { 14, 76, width - 28, 58 });
        sweepPanel.toBack();

        // The pedal's controls in a row on the panel (three centred), then Curve's own below it
        const auto place = [&] (juce::Slider& slider, juce::Label& label, float slot)
        {
            const int left = 10 + juce::roundToInt (slot * slotWidth);
            label.setBounds (left, 138, slotWidth, 16);
            slider.setBounds (left + 4, 154, slotWidth - 8, 80);
        };

        place (manualSlider, manualLabel, 0);
        place (depthSlider, depthLabel, 1);
        place (rateSlider, rateLabel, 2);
        place (resonanceSlider, resonanceLabel, 3);

        place (repeatRateSlider, repeatRateLabel, 0.5f);
        place (echoSlider, echoLabel, 1.5f);
        place (intensitySlider, intensityLabel, 2.5f);

        place (vibratoRateSlider, vibratoRateLabel, 0.5f);
        place (vibratoDepthSlider, vibratoDepthLabel, 1.5f);
        place (riseTimeSlider, riseTimeLabel, 2.5f);

        place (bassRateSlider, bassRateLabel, 0.5f);
        place (bassDepthSlider, bassDepthLabel, 1.5f);
        place (bassLevelSlider, bassLevelLabel, 2.5f);

        place (chorusRateSlider, chorusRateLabel, 0.5f);
        place (chorusDepthSlider, chorusDepthLabel, 1.5f);
        const int modeLeft = 10 + juce::roundToInt (2.5f * slotWidth);
        modeLabel.setBounds (modeLeft, 138, slotWidth, 16);
        const int modeX = modeLeft + slotWidth / 2 - 40;
        modeOneButton.setBounds (modeX, 178, 40, 24);
        modeTwoButton.setBounds (modeX + 40, 178, 40, 24);

        // Curve's own: Drive, Noise and the model's addition (Width, Low Filter or Smooth)
        const auto placeOwn = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            label.setBounds (10 + slot * slotWidth, 244, slotWidth, 16);
            slider.setBounds (14 + slot * slotWidth, 260, slotWidth - 8, 60);
        };
        placeOwn (driveSlider, driveLabel, 0);
        placeOwn (noiseSlider, noiseLabel, 1);
        placeOwn (chorusWidthSlider, chorusWidthLabel, 2);
        placeOwn (lowFilterSlider, lowFilterLabel, 2);
        smoothButton.setBounds (10 + 2 * slotWidth + 10, 270, slotWidth - 20, 24);

        // The delay now, over the sweep's plot
        delayLabel.setBounds (sweepPanel.getPlotArea().removeFromTop (12).removeFromRight (150));
    }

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

    /** Each model takes the colour of the pedal it's modeled on. */
    static juce::Colour modelColour (ModulationNode::Model model)
    {
        switch (model)
        {
            case ModulationNode::Model::flanger: return juce::Colour (0xffa24fc4);   // grape
            case ModulationNode::Model::chorus:  return juce::Colour (0xff3fa3a8);   // metallic blue-green
            case ModulationNode::Model::delay:   return juce::Colour (0xffc4516f);   // reddish pink
            case ModulationNode::Model::vibrato: return juce::Colour (0xff3d6fd6);   // blue
            case ModulationNode::Model::bassChorus: return juce::Colour (0xff285f98);   // dark blue
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (ModulationNode::Model model)
    {
        switch (model)
        {
            case ModulationNode::Model::flanger: return "Flanger";
            case ModulationNode::Model::chorus:  return "Chorus";
            case ModulationNode::Model::delay:   return "Analog Delay";
            case ModulationNode::Model::vibrato: return "Vibrato";
            case ModulationNode::Model::bassChorus: return "Bass Chorus";
        }
        return {};
    }

    void showModel()
    {
        const auto model = node.getModel();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (modelName (model));

        for (auto* slider : { &manualSlider, &depthSlider, &rateSlider, &resonanceSlider, &chorusRateSlider, &chorusDepthSlider, &chorusWidthSlider,
                              &repeatRateSlider, &echoSlider, &intensitySlider, &vibratoRateSlider, &vibratoDepthSlider,
                              &riseTimeSlider, &bassRateSlider, &bassDepthSlider, &bassLevelSlider, &lowFilterSlider, &driveSlider, &noiseSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }

        for (auto* b : { &flangerButton, &chorusButton, &delayButton, &vibratoButton, &bassChorusButton, &modeOneButton, &modeTwoButton, &smoothButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        const bool isChorus = model == ModulationNode::Model::chorus;
        const bool isDelay = model == ModulationNode::Model::delay;
        const bool isVibrato = model == ModulationNode::Model::vibrato;

        for (auto* c : std::initializer_list<juce::Component*> { &manualSlider, &manualLabel, &depthSlider, &depthLabel,
                                                                 &rateSlider, &rateLabel, &resonanceSlider, &resonanceLabel })
            c->setVisible (model == ModulationNode::Model::flanger);

        for (auto* c : std::initializer_list<juce::Component*> { &repeatRateSlider, &repeatRateLabel, &echoSlider, &echoLabel,
                                                                 &intensitySlider, &intensityLabel, &smoothButton })
            c->setVisible (isDelay);

        for (auto* c : std::initializer_list<juce::Component*> { &chorusRateSlider, &chorusRateLabel, &chorusDepthSlider, &chorusDepthLabel,
                                                                 &chorusWidthSlider, &chorusWidthLabel, &modeLabel, &modeOneButton, &modeTwoButton })
            c->setVisible (isChorus);

        for (auto* c : std::initializer_list<juce::Component*> { &vibratoRateSlider, &vibratoRateLabel, &vibratoDepthSlider,
                                                                 &vibratoDepthLabel, &riseTimeSlider, &riseTimeLabel })
            c->setVisible (isVibrato);

        for (auto* c : std::initializer_list<juce::Component*> { &bassRateSlider, &bassRateLabel, &bassDepthSlider, &bassDepthLabel,
                                                                 &bassLevelSlider, &bassLevelLabel, &lowFilterSlider, &lowFilterLabel })
            c->setVisible (model == ModulationNode::Model::bassChorus);

        for (auto* c : std::initializer_list<juce::Component*> { &driveSlider, &driveLabel, &noiseSlider, &noiseLabel })
            c->setVisible (true);

        showSweep();
    }

    /** The controls that shape the sweep, with the model, to see when it needs drawing again. */
    std::array<float, 16> sweepKey() const
    {
        return { (float) node.getModel(), node.getManualParameter().get(), node.getDepthParameter().get(), node.getRateParameter().get(),
                 node.getChorusRateParameter().get(), node.getChorusDepthParameter().get(), node.getRepeatRateParameter().get(),
                 node.getEchoParameter().get(), node.getIntensityParameter().get(), node.getDriveParameter().get(),
                 node.getSmoothParameter().isOn() ? 1.0f : 0.0f,
                 node.getVibratoRateParameter().get(), node.getVibratoDepthParameter().get(), node.getRiseTimeParameter().get(),
                 node.getBassRateParameter().get(), node.getBassDepthParameter().get() };
    }

    void showSweep()
    {
        shownKey = sweepKey();
        const auto model = node.getModel();
        const int stages = model == ModulationNode::Model::flanger ? 512 : model == ModulationNode::Model::delay ? 4096 : 1024;

        // The clock moves the samples along the chip, stage by stage: the delay is the stages
        // over twice the clock
        const auto kHz = [stages] (double delay) { return 0.5 * stages / delay / 1000.0; };
        const auto clockText = [] (double k) { return k < 10.0 ? juce::String (k, 1) : juce::String (juce::roundToInt (k)); };

        if (model == ModulationNode::Model::delay)
        {
            const double delay = ModulationDsp::AnalogDelay::delaySecondsForRate (node.getRepeatRateParameter().get() / 100.0);
            sweepPanel.setEchoes (node.previewEchoes (SweepPanel::seconds, 800), delay, modelColour (model),
                                  "Echoes every " + juce::String (juce::roundToInt (1000.0 * delay)) + " ms: " + juce::String (stages)
                                      + " stages at " + clockText (kHz (delay)) + " kHz");
            return;
        }

        auto delays = node.previewDelays (SweepPanel::seconds, 400);
        const auto [shortest, longest] = std::minmax_element (delays.begin(), delays.end());
        const auto lowClock = kHz (*longest), highClock = kHz (*shortest);
        const auto clock = std::abs (highClock - lowClock) < 0.05 * lowClock ? clockText (lowClock) + " kHz"
                                                                             : clockText (lowClock) + "-" + clockText (highClock) + " kHz";
        sweepPanel.setSweep (std::move (delays), ModulationNode::delayRange (model), modelColour (model),
                             "Delay: " + juce::String (stages) + " stages, clock " + clock);
    }

    void timerCallback() override
    {
        if (sweepKey() != shownKey)
            showSweep();

        // The delay now, while it sweeps (the Analog Delay's caption already has its delay)
        const double ms = node.getDelayMs();
        const auto text = ms > 0.0 && node.getModel() != ModulationNode::Model::delay ? "Now " + juce::String (ms, 2) + " ms" : juce::String();
        if (delayLabel.getText() != text)
            delayLabel.setText (text, juce::dontSendNotification);
    }

    ModulationNode& node;
    Curve::Faceplate::KnobLook knobLook { Curve::Faceplate::KnobLook::Kind::pedal };   // before the sliders, so it outlives them
    SweepPanel sweepPanel;
    std::array<float, 16> shownKey {};
    juce::Label titleLabel;
    juce::TextButton flangerButton { "Flanger" }, chorusButton { "Chorus" }, delayButton { "Analog Delay" }, vibratoButton { "Vibrato" },
                     bassChorusButton { "Bass Chorus" };
    juce::TextButton modeOneButton { "I" }, modeTwoButton { "II" };
    juce::TextButton smoothButton { "Smooth" };
    juce::Slider manualSlider, depthSlider, rateSlider, resonanceSlider, chorusRateSlider, chorusDepthSlider, chorusWidthSlider,
                 repeatRateSlider, echoSlider, intensitySlider, vibratoRateSlider, vibratoDepthSlider, riseTimeSlider, driveSlider, noiseSlider,
                 bassRateSlider, bassDepthSlider, bassLevelSlider, lowFilterSlider;
    juce::Label manualLabel, depthLabel, rateLabel, resonanceLabel, chorusRateLabel, chorusDepthLabel, chorusWidthLabel,
                repeatRateLabel, echoLabel, intensityLabel, vibratoRateLabel, vibratoDepthLabel, riseTimeLabel, driveLabel, noiseLabel, modeLabel,
                bassRateLabel, bassDepthLabel, bassLevelLabel, lowFilterLabel;
    juce::Label delayLabel;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &flangerButton, &chorusButton, &delayButton, &vibratoButton, &bassChorusButton }, 1 };
    InternalSliderBinding manualBinding      { node.getManualParameter(), manualSlider };
    InternalSliderBinding depthBinding       { node.getDepthParameter(), depthSlider };
    InternalSliderBinding rateBinding        { node.getRateParameter(), rateSlider };
    InternalSliderBinding resonanceBinding   { node.getResonanceParameter(), resonanceSlider };
    InternalSliderBinding chorusRateBinding  { node.getChorusRateParameter(), chorusRateSlider };
    InternalSliderBinding chorusDepthBinding { node.getChorusDepthParameter(), chorusDepthSlider };
    InternalSliderBinding chorusWidthBinding { node.getChorusWidthParameter(), chorusWidthSlider };
    InternalChoiceButtonsBinding modeBinding  { node.getChorusModeParameter(), { &modeOneButton, &modeTwoButton }, 2 };
    InternalSliderBinding repeatRateBinding  { node.getRepeatRateParameter(), repeatRateSlider };
    InternalSliderBinding echoBinding        { node.getEchoParameter(), echoSlider };
    InternalSliderBinding intensityBinding   { node.getIntensityParameter(), intensitySlider };
    InternalButtonBinding smoothBinding      { node.getSmoothParameter(), smoothButton };
    InternalButtonBinding bypassBinding      { node.getBypassParam(), bypassSwitch };
    InternalSliderBinding vibratoRateBinding { node.getVibratoRateParameter(), vibratoRateSlider };
    InternalSliderBinding vibratoDepthBinding { node.getVibratoDepthParameter(), vibratoDepthSlider };
    InternalSliderBinding riseTimeBinding    { node.getRiseTimeParameter(), riseTimeSlider };
    InternalSliderBinding driveBinding       { node.getDriveParameter(), driveSlider };
    InternalSliderBinding noiseBinding       { node.getNoiseParameter(), noiseSlider };
    InternalSliderBinding bassRateBinding    { node.getBassRateParameter(), bassRateSlider };
    InternalSliderBinding bassDepthBinding   { node.getBassDepthParameter(), bassDepthSlider };
    InternalSliderBinding bassLevelBinding   { node.getBassLevelParameter(), bassLevelSlider };
    InternalSliderBinding lowFilterBinding   { node.getLowFilterParameter(), lowFilterSlider };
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

    /** Typed text in a unit (e.g. "241 ms", "5 Hz") to the position; "%" typed is taken as a position. */
    float parseInUnit (const juce::String& text, const std::function<double (double)>& atPosition)
    {
        const auto t = text.trim();
        if (t.endsWithChar ('%'))
            return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
        return positionFor (t.getDoubleValue(), atPosition);
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> ModulationNode::makeFactoryPresets()
{
    return {
        { "Jet Flanger",     { { "model", "Flanger" }, { "manual", 40.0 }, { "depth", 70.0 }, { "rate", 25.0 }, { "resonance", 70.0 } } },
        { "Subtle Flanger",  { { "model", "Flanger" }, { "manual", 60.0 }, { "depth", 40.0 }, { "rate", 15.0 }, { "resonance", 20.0 } } },
        { "Classic Chorus",  { { "model", "Chorus" }, { "chorusRate", 30.0 }, { "chorusDepth", 50.0 } } },
        { "Lush Chorus",     { { "model", "Chorus" }, { "chorusRate", 20.0 }, { "chorusDepth", 80.0 } } },
        { "Chorus Vibrato",  { { "model", "Chorus" }, { "chorusMode", "II" }, { "chorusRate", 50.0 }, { "chorusDepth", 60.0 } } },
        { "Analog Echo",     { { "model", "Analog Delay" }, { "repeatRate", 30.0 }, { "echo", 50.0 }, { "intensity", 45.0 } } },
        { "Analog Slapback", { { "model", "Analog Delay" }, { "repeatRate", 75.0 }, { "echo", 45.0 }, { "intensity", 10.0 } } },
        { "Warble",          { { "model", "Vibrato" }, { "vibratoRate", 35.0 }, { "vibratoDepth", 55.0 } } },
        { "Bass Chorus",     { { "model", "Bass Chorus" }, { "bassRate", 25.0 }, { "bassDepth", 50.0 }, { "bassLevel", 70.0 } } },
    };
}

ModulationNode::ModulationNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto model = InternalParameter::makeChoice ("model", "Model", { "Flanger", "Chorus", "Analog Delay", "Vibrato", "Bass Chorus" }, 0);
    modelParam = model.get();
    addHostedParameter (std::move (model));

    manualParam = addPercent ("manual", "Manual", 50.0f);
    depthParam = addPercent ("depth", "Depth", 50.0f);
    rateParam = addRate ("rate", "Rate", 30.0f, &ModulationDsp::Flanger::lfoHz);
    resonanceParam = addPercent ("resonance", "Resonance", 30.0f);

    chorusRateParam = addRate ("chorusRate", "Chorus Rate", 30.0f, &ModulationDsp::Chorus::lfoHz);
    chorusDepthParam = addPercent ("chorusDepth", "Chorus Depth", 50.0f);

    // Curve's addition to the chorus: 100% is the pedal's two outputs, 0% output A on both sides
    chorusWidthParam = addPercent ("chorusWidth", "Chorus Width", 100.0f);

    auto mode = InternalParameter::makeChoice ("chorusMode", "Chorus Mode", { "I", "II" }, 0);
    chorusModeParam = mode.get();
    addHostedParameter (std::move (mode));

    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (1000.0 * ModulationDsp::AnalogDelay::delaySecondsForRate (v / 100.0))) + " ms"; };
        options.textToValue = [] (const juce::String& t)
        {
            return parseInUnit (t, [] (double x) { return 1000.0 * ModulationDsp::AnalogDelay::delaySecondsForRate (x); });
        };
        auto repeatRate = std::make_unique<InternalParameter> ("repeatRate", "Repeat Rate", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
        repeatRateParam = repeatRate.get();
        addHostedParameter (std::move (repeatRate));
    }

    echoParam = addPercent ("echo", "Echo", 50.0f);
    intensityParam = addPercent ("intensity", "Intensity", 30.0f);

    // Curve's addition to the delay: filters out the BBD's images (off is the pedal)
    auto smooth = InternalParameter::makeBool ("smooth", "Smooth Echoes", false);
    smoothParam = smooth.get();
    addHostedParameter (std::move (smooth));

    vibratoRateParam = addRate ("vibratoRate", "Vibrato Rate", 30.0f, &ModulationDsp::Vibrato::lfoHz);
    vibratoDepthParam = addPercent ("vibratoDepth", "Vibrato Depth", 50.0f);
    riseTimeParam = addPercent ("riseTime", "Rise Time", 0.0f);

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
        auto drive = std::make_unique<InternalParameter> ("drive", "Drive", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, options);
        driveParam = drive.get();
        addHostedParameter (std::move (drive));
    }

    {
        // Relative to the pedal's own hiss; the bottom of the range is off
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return v <= -40.0f ? juce::String ("Off") : juce::String (v, 1) + " dB"; };
        options.textToValue = [] (const juce::String& t) { return t.trim().equalsIgnoreCase ("off") ? -40.0f : t.getFloatValue(); };
        auto noise = std::make_unique<InternalParameter> ("noise", "BBD Noise", juce::NormalisableRange<float> (-40.0f, 0.0f, 0.5f), -40.0f, options);
        noiseParam = noise.get();
        addHostedParameter (std::move (noise));
    }

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    bassRateParam = addRate ("bassRate", "Bass Chorus Rate", 30.0f, &ModulationDsp::BassChorus::lfoHz);
    bassDepthParam = addPercent ("bassDepth", "Bass Chorus Depth", 50.0f);
    bassLevelParam = addPercent ("bassLevel", "Bass Chorus E.Level", 100.0f);

    {
        // Curve's addition to the bass chorus, from a later pedal: the wet's high-pass, whose corner
        // falls as the knob rises (at the top, 22 Hz, the pedal)
        const auto hz = [] (double x) { return ModulationDsp::BassChorus::lowFilterHz (x); };
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [hz] (float v) { return juce::String (juce::roundToInt (hz (v / 100.0))) + " Hz"; };
        options.textToValue = [hz] (const juce::String& t) { return parseInUnit (t, hz); };
        auto lowFilter = std::make_unique<InternalParameter> ("lowFilter", "Bass Chorus Low Filter", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, options);
        lowFilterParam = lowFilter.get();
        addHostedParameter (std::move (lowFilter));
    }

    presets.attach (*this);
}

ModulationNode::~ModulationNode() = default;

InternalParameter* ModulationNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* ModulationNode::addRate (const juce::String& id, const juce::String& name, float defaultPercent, double (*hz) (double))
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [hz] (float v) { return juce::String (hz (v / 100.0), 2) + " Hz"; };
    options.textToValue = [hz] (const juce::String& t) { return parseInUnit (t, hz); };

    auto parameter = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

double ModulationNode::noiseGain() const
{
    const float db = noiseParam->get();
    return db <= -40.0f ? 0.0 : std::pow (10.0, db / 20.0);
}

ModulationDsp::Controls ModulationNode::flangerControls() const
{
    ModulationDsp::Controls f;
    f.manual = manualParam->get() / 100.0;
    f.depth = depthParam->get() / 100.0;
    f.rate = rateParam->get() / 100.0;
    f.resonance = resonanceParam->get() / 100.0;
    f.driveDb = driveParam->get();
    f.noise = noiseGain();
    return f;
}

ModulationDsp::ChorusControls ModulationNode::chorusControls() const
{
    ModulationDsp::ChorusControls c;
    c.rate = chorusRateParam->get() / 100.0;
    c.depth = chorusDepthParam->get() / 100.0;
    c.mode = chorusModeParam->getIndex();
    c.width = chorusWidthParam->get() / 100.0;
    c.driveDb = driveParam->get();
    c.noise = noiseGain();
    return c;
}

ModulationDsp::DelayControls ModulationNode::delayControls() const
{
    ModulationDsp::DelayControls d;
    d.repeatRate = repeatRateParam->get() / 100.0;
    d.echo = echoParam->get() / 100.0;
    d.intensity = intensityParam->get() / 100.0;
    d.driveDb = driveParam->get();
    d.noise = noiseGain();
    d.imageFilter = smoothParam->isOn() ? 1.0 : 0.0;
    return d;
}

ModulationDsp::VibratoControls ModulationNode::vibratoControls() const
{
    ModulationDsp::VibratoControls v;
    v.rate = vibratoRateParam->get() / 100.0;
    v.depth = vibratoDepthParam->get() / 100.0;
    v.riseTime = riseTimeParam->get() / 100.0;
    v.driveDb = driveParam->get();
    v.noise = noiseGain();
    return v;
}

ModulationDsp::BassChorusControls ModulationNode::bassChorusControls() const
{
    ModulationDsp::BassChorusControls b;
    b.rate = bassRateParam->get() / 100.0;
    b.depth = bassDepthParam->get() / 100.0;
    b.level = bassLevelParam->get() / 100.0;
    b.lowFilter = lowFilterParam->get() / 100.0;
    b.driveDb = driveParam->get();
    b.noise = noiseGain();
    return b;
}

void ModulationNode::updateControls()
{
    flanger.setControls (flangerControls());
    chorus.setControls (chorusControls());
    delay.setControls (delayControls());
    vibrato.setControls (vibratoControls());
    bassChorus.setControls (bassChorusControls());
}

std::vector<double> ModulationNode::previewDelays (double seconds, int points) const
{
    using namespace ModulationDsp;
    switch (getModel())
    {
        case Model::flanger:    return ModulationDsp::previewDelays<Flanger> (flangerControls(), seconds, points);
        case Model::chorus:     return ModulationDsp::previewDelays<Chorus> (chorusControls(), seconds, points);
        case Model::delay:      return ModulationDsp::previewDelays<AnalogDelay> (delayControls(), seconds, points);
        case Model::vibrato:    return ModulationDsp::previewDelays<Vibrato> (vibratoControls(), seconds, points);
        case Model::bassChorus: return ModulationDsp::previewDelays<BassChorus> (bassChorusControls(), seconds, points);
    }
    return {};
}

juce::Range<double> ModulationNode::delayRange (Model model)
{
    // The sweeps at the controls' ends, fast, so a second covers a whole cycle; worked out once
    static const std::array<juce::Range<double>, 5> ranges = []
    {
        using namespace ModulationDsp;
        std::array<juce::Range<double>, 5> r;
        const auto add = [] (juce::Range<double>& range, const std::vector<double>& delays)
        {
            for (auto d : delays)
                range = range.isEmpty() && range.getStart() <= 0.0 ? juce::Range<double> (d, d) : range.getUnionWith (d);
        };

        for (double manual : { 0.0, 1.0 })
            for (double depth : { 0.0, 1.0 })
            {
                Controls f;
                f.manual = manual;
                f.depth = depth;
                f.rate = 1.0;
                add (r[(size_t) Model::flanger], ModulationDsp::previewDelays<Flanger> (f, 1.0, 400));
            }

        ChorusControls c;
        c.depth = 1.0;
        c.rate = 1.0;
        add (r[(size_t) Model::chorus], ModulationDsp::previewDelays<Chorus> (c, 1.0, 400));

        for (double rate : { 0.0, 1.0 })
        {
            DelayControls d;
            d.repeatRate = rate;
            add (r[(size_t) Model::delay], ModulationDsp::previewDelays<AnalogDelay> (d, 0.1, 4));
        }

        VibratoControls v;
        v.depth = 1.0;
        v.rate = 1.0;
        add (r[(size_t) Model::vibrato], ModulationDsp::previewDelays<Vibrato> (v, 2.0, 800));

        BassChorusControls b;
        b.depth = 1.0;
        b.rate = 1.0;
        add (r[(size_t) Model::bassChorus], ModulationDsp::previewDelays<BassChorus> (b, 4.0, 800));
        return r;
    }();
    return ranges[(size_t) juce::jlimit (0, 4, (int) model)];
}

void ModulationNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls();
    runningModel = getModel();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (juce::jmax (1, getTotalNumInputChannels()), juce::jmax (1, samplesPerBlock));

    const int channels = juce::jmax (1, getTotalNumInputChannels());
    flanger.prepare (sampleRate, channels);
    chorus.prepare (sampleRate, channels);
    delay.prepare (sampleRate, channels);
    vibrato.prepare (sampleRate, channels);
    bassChorus.prepare (sampleRate, channels);
}

void ModulationNode::releaseResources()
{
}

void ModulationNode::reset()
{
    updateControls();
    flanger.reset();
    chorus.reset();
    delay.reset();
    vibrato.reset();
    bassChorus.reset();
}

void ModulationNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    updateControls();

    // A model switched to starts afresh: at the top of its sweep, with no echoes, or with the
    // vibrato rising
    const auto model = getModel();
    if (model != runningModel)
    {
        runningModel = model;
        resetModel (model);
    }

    // Bypassed and faded out: the input passes through, and nothing runs (the readout follows
    // the model chosen meanwhile)
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        delayMs.store ((float) (1000.0 * delaySeconds (model)), std::memory_order_relaxed);
        return;
    }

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

double ModulationNode::delaySeconds (Model model) const noexcept
{
    switch (model)
    {
        case Model::vibrato: return vibrato.getDelaySeconds();
        case Model::delay:   return delay.getDelaySeconds();
        case Model::chorus:  return chorus.getDelaySeconds();
        case Model::bassChorus: return bassChorus.getDelaySeconds();
        case Model::flanger: break;
    }
    return flanger.getDelaySeconds();
}

void ModulationNode::resetModel (Model model)
{
    if (model == Model::vibrato)
        vibrato.reset();
    else if (model == Model::bassChorus)
        bassChorus.reset();
    else if (model == Model::chorus)
        chorus.reset();
    else if (model == Model::delay)
        delay.reset();
    else
        flanger.reset();
}

void ModulationNode::processModel (Model model, float* const* data, int numChannels, int numSamples)
{
    if (model == Model::vibrato)
        vibrato.process (data, numChannels, numSamples);
    else if (model == Model::bassChorus)
        bassChorus.process (data, numChannels, numSamples);
    else if (model == Model::delay)
        delay.process (data, numChannels, numSamples);
    else if (model == Model::chorus)
        chorus.process (data, numChannels, numSamples);
    else
        flanger.process (data, numChannels, numSamples);

    delayMs.store ((float) (1000.0 * delaySeconds (model)), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* ModulationNode::createEditor()
{
    return new ModulationEditor (*this);
}

bool ModulationNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void ModulationNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "BBDModulation";
    description.uniqueId = 0x4D4F4455; // "MODU"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ModulationNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("MODULATION_SETTINGS");
    const auto model = getModel();
    xml.setAttribute ("model", model == Model::bassChorus ? "bassChorus" : model == Model::vibrato ? "vibrato" : model == Model::delay ? "delay"
                                 : model == Model::chorus ? "chorus" : "flanger");
    xml.setAttribute ("manual", (double) manualParam->get());
    xml.setAttribute ("depth", (double) depthParam->get());
    xml.setAttribute ("rate", (double) rateParam->get());
    xml.setAttribute ("resonance", (double) resonanceParam->get());
    xml.setAttribute ("chorusRate", (double) chorusRateParam->get());
    xml.setAttribute ("chorusDepth", (double) chorusDepthParam->get());
    xml.setAttribute ("chorusMode", chorusModeParam->getIndex() + 1);
    xml.setAttribute ("chorusWidth", (double) chorusWidthParam->get());
    xml.setAttribute ("repeatRate", (double) repeatRateParam->get());
    xml.setAttribute ("echo", (double) echoParam->get());
    xml.setAttribute ("intensity", (double) intensityParam->get());
    xml.setAttribute ("smooth", smoothParam->isOn());
    xml.setAttribute ("vibratoRate", (double) vibratoRateParam->get());
    xml.setAttribute ("vibratoDepth", (double) vibratoDepthParam->get());
    xml.setAttribute ("riseTime", (double) riseTimeParam->get());
    xml.setAttribute ("drive", (double) driveParam->get());
    xml.setAttribute ("noise", (double) noiseParam->get());
    xml.setAttribute ("bassRate", (double) bassRateParam->get());
    xml.setAttribute ("bassDepth", (double) bassDepthParam->get());
    xml.setAttribute ("bassLevel", (double) bassLevelParam->get());
    xml.setAttribute ("lowFilter", (double) lowFilterParam->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void ModulationNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("MODULATION_SETTINGS"))
        {
            const auto model = xml->getStringAttribute ("model", "flanger");
            modelParam->set (model == "bassChorus" ? 4.0f : model == "vibrato" ? 3.0f : model == "delay" ? 2.0f : model == "chorus" ? 1.0f : 0.0f);
            manualParam->set ((float) xml->getDoubleAttribute ("manual", 50.0));
            depthParam->set ((float) xml->getDoubleAttribute ("depth", 50.0));
            rateParam->set ((float) xml->getDoubleAttribute ("rate", 30.0));
            resonanceParam->set ((float) xml->getDoubleAttribute ("resonance", 30.0));
            chorusRateParam->set ((float) xml->getDoubleAttribute ("chorusRate", 30.0));
            chorusDepthParam->set ((float) xml->getDoubleAttribute ("chorusDepth", 50.0));
            chorusModeParam->set ((float) (juce::jlimit (1, 2, xml->getIntAttribute ("chorusMode", 1)) - 1));
            chorusWidthParam->set ((float) xml->getDoubleAttribute ("chorusWidth", 100.0));
            repeatRateParam->set ((float) xml->getDoubleAttribute ("repeatRate", 50.0));
            echoParam->set ((float) xml->getDoubleAttribute ("echo", 50.0));
            intensityParam->set ((float) xml->getDoubleAttribute ("intensity", 30.0));
            smoothParam->set (xml->getBoolAttribute ("smooth", false) ? 1.0f : 0.0f);
            vibratoRateParam->set ((float) xml->getDoubleAttribute ("vibratoRate", 30.0));
            vibratoDepthParam->set ((float) xml->getDoubleAttribute ("vibratoDepth", 50.0));
            riseTimeParam->set ((float) xml->getDoubleAttribute ("riseTime", 0.0));
            driveParam->set ((float) xml->getDoubleAttribute ("drive", 0.0));
            noiseParam->set ((float) xml->getDoubleAttribute ("noise", -40.0));
            bassRateParam->set ((float) xml->getDoubleAttribute ("bassRate", 30.0));
            bassDepthParam->set ((float) xml->getDoubleAttribute ("bassDepth", 50.0));
            bassLevelParam->set ((float) xml->getDoubleAttribute ("bassLevel", 100.0));
            lowFilterParam->set ((float) xml->getDoubleAttribute ("lowFilter", 100.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
