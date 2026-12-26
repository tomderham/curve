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

#include "DeEsserNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "LevelBars.h"
#include "../UI/CurveColours.h"

namespace
{
    const juce::Colour accentColour (0xffe08fa8);   // rose
}

//==============================================================================
/** How much it's turning down: a bar filling from the right over 0 to 20 dB, with the number. */
class DeEsserMeter final : public MeterDisplay,
                           public juce::SettableTooltipClient
{
public:
    explicit DeEsserMeter (DeEsserNode& owner) : node (owner) { setTooltip ("Gain reduction"); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto value = area.removeFromRight (78.0f);
        auto scale = area.removeFromBottom (14.0f);
        const auto bar = area.withSizeKeepingCentre (area.getWidth(), 14.0f);
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (bar, 3.0f);
        if (const float fraction = shownFraction(); fraction > 0.0f)
        {
            g.setColour (accentColour);
            g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * fraction), 3.0f);
        }

        g.setFont (juce::FontOptions (10.0f));
        g.setColour (Curve::Colours::dimText);
        for (int db = 0; db <= (int) maxReduction; db += 5)
        {
            const float x = scale.getRight() - (float) db / maxReduction * scale.getWidth();
            const auto label = juce::Rectangle<float> (x - 15.0f, scale.getY(), 30.0f, scale.getHeight());
            if (db == 0)
                g.drawText (juce::String (db), label.withRight (scale.getRight()), juce::Justification::centredRight);
            else if (label.getX() < 0.0f)
                g.drawText (juce::String (db), label.withX (0.0f), juce::Justification::centredLeft);
            else
                g.drawText (juce::String (db), label, juce::Justification::centred);
        }

        auto block = value.withSizeKeepingCentre (value.getWidth(), 32.0f);
        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (16.0f).withStyle ("Bold"));
        g.drawText (juce::String (juce::jmax (0.0f, readout.get()), 1), block.removeFromTop (19.0f), juce::Justification::centredRight);
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText ("dB reduction", block, juce::Justification::centredRight);
    }

private:
    static constexpr float maxReduction = (float) DeEsserDsp::maxReductionDb;

    float shownFraction() const { return juce::jlimit (0.0f, 1.0f, reduction.get() / maxReduction); }

    void seenChanged (bool) override
    {
        reduction.reset();
        readout.reset();
        latest = 0.0f;
        node.consumeGainReductionDb();   // whatever built up meanwhile
    }

    void readMeter() override
    {
        if (const float value = node.consumeGainReductionDb(); value >= 0.0f)
        {
            latest = value;
            ticksWithoutAudio = 0;
        }
        else if (++ticksWithoutAudio > MeterBallistics::ticksFor (0.25))
        {
            latest = 0.0f;
        }
        reduction.update (latest);
        readout.update (latest);
    }

    void addDrawn (DrawnState& state) const override
    {
        addPixels (state, shownFraction() * (float) getWidth());
        state.add (readout.get(), 0.05);
    }

    DeEsserNode& node;
    float latest = 0.0f;
    int ticksWithoutAudio = 0;
    MeterBallistics::FallingLevel reduction { 0.0f, 30.0f };
    LevelReadout readout { LevelReadout::Kind::peak };
};

//==============================================================================
/** The panel: Split or Wide, a picture of what it listens to and the most it turns down, and its three
    knobs; Listen, the reduction and the footswitch below. */
class DeEsserEditor final : public Curve::ScalingEditor,
                            private juce::Timer
{
public:
    explicit DeEsserEditor (DeEsserNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner), meter (owner)
    {
        titleLabel.setText ("De-Esser", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        splitButton.setTooltip ("Turn down only the highs");
        wideButton.setTooltip ("Turn down the whole sound");
        splitButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        wideButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
        listenButton.setTooltip ("Hear only what it takes away");
        for (auto* b : { &splitButton, &wideButton, &listenButton })
        {
            b->setColour (juce::TextButton::buttonOnColourId, accentColour);
            b->setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            content.addAndMakeVisible (b);
        }

        setUpKnob (frequencySlider, frequencyLabel, "Frequency", node.getFrequencyParameter(), "Where the harsh sounds start", true);
        setUpKnob (sensitivitySlider, sensitivityLabel, "Sensitivity", node.getSensitivityParameter(), "Higher catches softer \"s\" sounds too", true);
        setUpKnob (reductionSlider, reductionLabel, "Reduction", node.getReductionParameter(), "The most it turns them down", true);

        content.addAndMakeVisible (meter);
        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (accentColour);

        setAccent (accentColour);
        setCompactName ("De-Esser");
        openAtBaseSize();
        showPicture();
        startTimerHz (15);
    }

    ~DeEsserEditor() override
    {
        stopTimer();
        for (auto* s : { &frequencySlider, &sensitivitySlider, &reductionSlider })
            s->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 110, wellHeight = 88, knobTop = 172, panelBottom = 274;
    static constexpr int baseWidth = 440, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        L::placeTabs ({ &splitButton, &wideButton }, width, 96);
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width, L::wellTop, wellHeight));

        const int pitch = (width - 20) / 3;
        int left = 10 + (pitch - slotWidth) / 2;
        for (auto [slider, label] : { std::pair { &frequencySlider, &frequencyLabel }, std::pair { &sensitivitySlider, &sensitivityLabel },
                                      std::pair { &reductionSlider, &reductionLabel } })
        {
            L::placeKnob (*slider, *label, left, knobTop, slotWidth);
            left += pitch;
        }

        const int below = panelBottom + L::belowGap;
        listenButton.setBounds (12, below + 4, 80, 22);
        meter.setBounds (12, below + 34, getBypassArea().getX() - 12 - 12, 48);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    std::vector<float> pictureKey() const
    {
        return { node.getModeParameter().getValue(), node.getFrequencyParameter().getValue(), node.getReductionParameter().getValue() };
    }

    /** What it turns down, at the most, over frequency, and what it listens to. */
    void showPicture()
    {
        shownKey = pictureKey();
        const auto controls = node.getControls();
        constexpr int points = 160;
        using Graph = Curve::Faceplate::GraphPanel;
        Graph::Level cut { {}, "most cut" }, heard { {}, "listens to", true };
        for (int i = 0; i < points; ++i)
        {
            const double hz = Graph::spectrumLowHz * std::pow (Graph::spectrumHighHz / Graph::spectrumLowHz, i / (double) (points - 1));
            const double db = controls.mode == DeEsserDsp::wide ? -controls.reductionDb : DeEsserDsp::shelfDb (hz, controls.frequencyHz, -controls.reductionDb);
            const double w4 = std::pow (hz / controls.frequencyHz, 4.0);    // a fourth-order high-pass
            cut.values.push_back ((float) db);
            heard.values.push_back ((float) juce::Decibels::gainToDecibels (w4 / (1.0 + w4)));
        }
        graph.setSpectrum ({ std::move (cut), std::move (heard) }, accentColour, {}, -24.0f, 6.0f, { controls.frequencyHz });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            showPicture();
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, InternalParameter& parameter,
                    const juce::String& tooltip, bool onPanel)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, (double) parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setColour (juce::Slider::thumbColourId, accentColour.brighter (0.3f));
        if (onPanel)
            slider.setLookAndFeel (&studioLook);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    DeEsserNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    juce::Label titleLabel, frequencyLabel, sensitivityLabel, reductionLabel;
    juce::Slider frequencySlider, sensitivitySlider, reductionSlider;
    juce::TextButton splitButton { "Split" }, wideButton { "Wide" }, listenButton { "Listen" };
    DeEsserMeter meter;

    InternalChoiceButtonsBinding modeBinding { node.getModeParameter(), { &splitButton, &wideButton }, 1 };
    InternalSliderBinding frequencyBinding   { node.getFrequencyParameter(), frequencySlider };
    InternalSliderBinding sensitivityBinding { node.getSensitivityParameter(), sensitivitySlider };
    InternalSliderBinding reductionBinding   { node.getReductionParameter(), reductionSlider };
    InternalButtonBinding listenBinding      { node.getListenParameter(), listenButton };
    InternalButtonBinding bypassBinding      { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
juce::AudioProcessorEditor* DeEsserNode::createEditor()
{
    return new DeEsserEditor (*this);
}
