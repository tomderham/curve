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

// The Graphic EQ's window: the voicing, the circuit's response as it plays, and the pedal's seven
// sliders and Level.

#include "GraphicEqNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"

namespace
{
namespace Palette = Curve::Colours;
using GraphicEqDsp::numBands;
using Voicing = GraphicEqDsp::Voicing;

juce::Colour voicingColour (Voicing voicing)
{
    return voicing == Voicing::bass ? juce::Colour (0xff6fa8dc)    // blue
                                    : juce::Colour (0xffe0b25a);   // amber
}

//==============================================================================
/** A pedal's slider: a slot with marks at the ends and the center, and a flat cap. */
class FaderLook final : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float cx = area.getCentreX();
        const auto colour = slider.findColour (juce::Slider::thumbColourId);

        // The marks: +15, 0 and -15, and the quarters between
        g.setColour (Palette::edge);
        for (int i = 0; i <= 4; ++i)
        {
            const float my = area.getY() + area.getHeight() * (float) i / 4.0f;
            const float half = i == 2 ? 9.0f : 6.0f;
            g.fillRect (cx - half - 5.0f, my - 0.5f, half, 1.0f);
            g.fillRect (cx + 5.0f, my - 0.5f, half, 1.0f);
        }

        // The slot, lit from the center to the cap
        const auto slot = juce::Rectangle<float> (cx - 2.0f, area.getY(), 4.0f, area.getHeight());
        g.setColour (Palette::surface.darker (0.4f));
        g.fillRoundedRectangle (slot, 2.0f);
        const float centerY = area.getCentreY();
        g.setColour (colour.withAlpha (slider.isEnabled() ? 0.75f : 0.3f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (cx - 2.0f, juce::jmin (centerY, sliderPos), cx + 2.0f, juce::jmax (centerY, sliderPos)));

        // The cap
        const auto cap = juce::Rectangle<float> (cx - 11.0f, sliderPos - 6.0f, 22.0f, 12.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), 2.5f);
        juce::ColourGradient body (juce::Colour (0xffd9dadf), cap.getX(), cap.getY(), juce::Colour (0xff7d7f86), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (body);
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (colour);
        g.fillRect (cap.getX() + 3.0f, sliderPos - 1.0f, cap.getWidth() - 6.0f, 2.0f);
    }

    juce::Slider::SliderLayout getSliderLayout (juce::Slider& slider) override
    {
        // Room above and below the slot for the cap at the ends
        auto layout = LookAndFeel_V4::getSliderLayout (slider);
        layout.sliderBounds = layout.sliderBounds.reduced (0, 7);
        return layout;
    }

    int getSliderThumbRadius (juce::Slider&) override { return 6; }
};

//==============================================================================
/** The circuit's response, as it plays (the digital circuit, at the rate it runs), from 20 Hz to
    20 kHz and -18 to +18 dB, with the bands' frequencies marked. */
class ResponseView final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    ResponseView()
    {
        setTooltip ("The EQ's response: how much each frequency is boosted or cut, with the bands and Level as set. "
                    "Neighboring bands add up, and a band narrows as its slider goes further, as on the pedal");
    }

    void setControls (const GraphicEqDsp::Controls& c, double sampleRate, juce::Colour newColour)
    {
        if (hasControls && c.voicing == controls.voicing && c.sliderDb == controls.sliderDb
            && juce::exactlyEqual (c.levelDb, controls.levelDb) && juce::exactlyEqual (sampleRate, rate) && newColour == colour)
            return;
        hasControls = true;
        controls = c;
        rate = sampleRate;
        colour = newColour;

        circuit.design (c.voicing, GraphicEqDsp::wipersFor (c.voicing, c.sliderDb), rate);
        const double top = juce::jmin (highHz, 0.49 * rate);
        for (size_t i = 0; i < pointsDb.size(); ++i)
        {
            const double hz = lowHz * std::pow (top / lowHz, (double) i / (double) (pointsDb.size() - 1));
            pointsDb[i] = 20.0 * std::log10 (juce::jmax (1e-9, std::abs (circuit.response (hz, rate)))) + GraphicEqDsp::levelGainDb (c.levelDb);
            pointsHz[i] = hz;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        Curve::Faceplate::drawWell (g, area);
        const auto plot = area.reduced (6.0f, 7.0f);

        const auto xFor = [&] (double hz) { return plot.getX() + plot.getWidth() * (float) (std::log (hz / lowHz) / std::log (highHz / lowHz)); };
        const auto yFor = [&] (double dB) { return plot.getCentreY() - plot.getHeight() * 0.5f * (float) (juce::jlimit (-rangeDb, rangeDb, dB) / rangeDb); };

        // The grid: every 6 dB, and 100 Hz, 1 kHz and 10 kHz, with their labels
        g.setFont (juce::FontOptions (9.0f));
        for (int dB = -12; dB <= 12; dB += 6)
        {
            g.setColour (dB == 0 ? Palette::edge : Palette::edge.withAlpha (0.45f));
            g.fillRect (plot.getX(), yFor (dB) - 0.5f, plot.getWidth(), 1.0f);
            if (dB != 0)
            {
                g.setColour (Palette::dimText.withAlpha (0.7f));
                g.drawText ((dB > 0 ? "+" : "") + juce::String (dB), juce::Rectangle<float> (plot.getX() + 2.0f, yFor (dB) - 11.0f, 24.0f, 10.0f),
                            juce::Justification::centredLeft);
            }
        }
        for (double hz : { 100.0, 1000.0, 10000.0 })
        {
            g.setColour (Palette::edge.withAlpha (0.45f));
            g.fillRect (xFor (hz) - 0.5f, plot.getY(), 1.0f, plot.getHeight());
            g.setColour (Palette::dimText.withAlpha (0.7f));
            g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz),
                        juce::Rectangle<float> (xFor (hz) + 2.0f, plot.getBottom() - 11.0f, 26.0f, 10.0f), juce::Justification::centredLeft);
        }

        // The bands: a tick at each panel frequency
        g.setColour (colour.withAlpha (0.5f));
        for (const auto& band : GraphicEqDsp::bandNames (controls.voicing))
            g.fillRect (xFor (band.hz) - 0.5f, plot.getBottom() - 4.0f, 1.0f, 4.0f);

        if (! hasControls)
            return;

        juce::Path curve;
        for (size_t i = 0; i < pointsDb.size(); ++i)
        {
            const float px = xFor (pointsHz[i]), py = yFor (pointsDb[i]);
            if (i == 0) curve.startNewSubPath (px, py);
            else        curve.lineTo (px, py);
        }
        auto fill = curve;
        fill.lineTo (xFor (pointsHz.back()), yFor (0.0));
        fill.lineTo (xFor (pointsHz.front()), yFor (0.0));
        fill.closeSubPath();
        g.setColour (colour.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (curve, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    static constexpr double lowHz = 20.0, highHz = 20000.0, rangeDb = 18.0;
    GraphicEqDsp::Circuit circuit;
    GraphicEqDsp::Controls controls;
    double rate = 48000.0;
    bool hasControls = false;
    juce::Colour colour { Palette::accent };
    std::array<double, 240> pointsDb {}, pointsHz {};
};
}

//==============================================================================
/** The pedal's panel, behind its controls. */
class PedalPanel final : public juce::Component
{
public:
    PedalPanel()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }

    void setColour (juce::Colour c) { colour = c; repaint(); }

    void paint (juce::Graphics& g) override
    {
        Curve::Faceplate::drawPanel (g, getLocalBounds().toFloat().reduced (1.0f), Curve::Faceplate::panelColour (colour));
    }

private:
    juce::Colour colour { Palette::accent };
};

//==============================================================================
class GraphicEqEditor final : public Curve::ScalingEditor,
                              private juce::Timer
{
public:
    explicit GraphicEqEditor (GraphicEqNode& owner)
        : ScalingEditor (owner, baseWidth, 330, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Graphic EQ", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        int i = 0;
        for (auto* b : { &guitarButton, &bassButton })
        {
            b->setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            content.addAndMakeVisible (b);
            ++i;
        }
        guitarButton.setTooltip ("Seven bands from 100 Hz to 6.4 kHz, for guitar. Modeled on the circuit of a classic graphic EQ pedal");
        bassButton.setTooltip ("Seven bands from 62 Hz to 4 kHz, for bass. Modeled on the circuit of the same pedal's bass version");

        content.addAndMakeVisible (panel);
        panel.toBack();
        content.addAndMakeVisible (response);

        for (int v = 0; v < 2; ++v)
        {
            const auto voicing = (Voicing) v;
            for (int k = 0; k < numBands; ++k)
            {
                auto& fader = faders[(size_t) v][(size_t) k];
                const juce::String label (GraphicEqDsp::bandNames (voicing)[(size_t) k].label);
                setUpFader (fader.slider, fader.label, label,
                            "Boosts or cuts around " + (label.endsWithChar ('k') ? label.dropLastCharacters (1) + " kHz" : label + " Hz")
                                + ", by up to 15 dB. The further it goes, the narrower the band");
                fader.binding = std::make_unique<InternalSliderBinding> (node.getBandParameter (voicing, k), fader.slider);
                showShortText (fader.slider);
            }
            auto& level = levels[(size_t) v];
            setUpFader (level.slider, level.label, "Level", "The output level, from -15 to +15 dB");
            level.binding = std::make_unique<InternalSliderBinding> (node.getLevelParameter (voicing), level.slider);
            showShortText (level.slider);
        }

        modelBinding.onParameterChanged = [this] { showVoicing(); };
        showVoicing();
        setBaseSizes ({ baseWidth, baseHeight }, {}, { reducedWidth, reducedHeight });
        openAtBaseSize();
        timerCallback();
        startTimerHz (30);
    }

    ~GraphicEqEditor() override
    {
        stopTimer();
        for (auto& voicing : faders)
            for (auto& f : voicing)
                f.slider.setLookAndFeel (nullptr);
        for (auto& l : levels)
            l.slider.setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        // Reduced, for a small window, e.g. in a stage layout: the sliders, Level and the
        // footswitch alone, in a row
        const bool reduced = isReduced();
        for (auto* c : std::initializer_list<juce::Component*> { &titleLabel, &guitarButton, &bassButton, &response, &panel })
            c->setVisible (! reduced);

        const int width = content.getWidth();
        const int sliderWidth = reduced ? reducedFaderWidth : faderWidth;
        const int top = reduced ? 10 : 184;

        if (! reduced)
        {
            titleLabel.setBounds (Curve::Faceplate::Layout::title (width));
            const int segmentWidth = 90;
            // The pedal's panel: the voicing, its response and the sliders; the footswitch beside it
            const int panelRight = 14 + numBands * sliderWidth + 14 + sliderWidth + 8;
            panel.setBounds (6, 38, panelRight - 6, baseHeight - 4 - 38);
            const int centre = (6 + panelRight) / 2;
            guitarButton.setBounds (centre - segmentWidth, 46, segmentWidth, 22);
            bassButton.setBounds (centre, 46, segmentWidth, 22);
            response.setBounds (14, 76, panelRight - 22, 98);
        }

        // Seven bands, a gap, Level, then the footswitch
        const auto place = [&] (Fader& f, int left)
        {
            f.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, sliderWidth - 2, 16);
            f.slider.setBounds (left, top, sliderWidth, 118);
            f.label.setBounds (left - 4, top + 120, sliderWidth + 8, 16);
        };
        for (auto& voicing : faders)
            for (int k = 0; k < numBands; ++k)
                place (voicing[(size_t) k], 14 + k * sliderWidth);
        const int levelLeft = 14 + numBands * sliderWidth + 14;
        for (auto& l : levels)
            place (l, levelLeft);

        const int switchWidth = reduced ? 84 : 96;
        bypassArea = { width - 14 - switchWidth, top + 4, switchWidth, 132 };
    }

private:
    static constexpr int faderWidth = 50, reducedFaderWidth = 42;
    static constexpr int baseWidth = 14 + 8 * faderWidth + 14 + 8 + 96 + 16, baseHeight = 334;
    static constexpr int reducedWidth = 14 + 8 * reducedFaderWidth + 14 + 84 + 14, reducedHeight = 150;

    struct Fader
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<InternalSliderBinding> binding;
    };

    juce::Rectangle<int> getBypassArea() const override { return bypassArea; }

    void setUpFader (juce::Slider& slider, juce::Label& label, const juce::String& name, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::LinearVertical);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, faderWidth - 2, 16);
        slider.setDoubleClickReturnValue (true, 0.0);
        slider.setTooltip (tooltip);
        slider.setLookAndFeel (&faderLook);
        content.addChildComponent (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Palette::dimText);
        content.addChildComponent (label);
    }

    /** The value under a fader without its unit, "+6.0", to fit its narrow box (typing "6 dB" still works). */
    static void showShortText (juce::Slider& slider)
    {
        slider.textFromValueFunction = [] (double v)
        {
            const double shown = std::abs (v) < 0.05 ? 0.0 : v;
            return (shown > 0.0 ? "+" : "") + juce::String (shown, 1);
        };
        slider.updateText();
    }

    void showVoicing()
    {
        const auto voicing = node.getVoicing();
        const auto colour = voicingColour (voicing);
        setAccent (colour);
        panel.setColour (colour);
        setCompactName (voicing == Voicing::bass ? "Bass EQ" : "Graphic EQ");
        for (auto* b : { &guitarButton, &bassButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        for (int v = 0; v < 2; ++v)
        {
            const bool shown = (Voicing) v == voicing;
            for (auto& f : faders[(size_t) v])
            {
                f.slider.setColour (juce::Slider::thumbColourId, colour);
                f.slider.setVisible (shown);
                f.label.setVisible (shown);
            }
            levels[(size_t) v].slider.setColour (juce::Slider::thumbColourId, colour);
            levels[(size_t) v].slider.setVisible (shown);
            levels[(size_t) v].label.setVisible (shown);
        }
        timerCallback();
    }

    void timerCallback() override
    {
        const auto voicing = node.getVoicing();
        response.setControls (node.getControls (voicing), node.getPreparedSampleRate(), voicingColour (voicing));
    }

    GraphicEqNode& node;
    FaderLook faderLook;
    juce::Label titleLabel;
    juce::TextButton guitarButton { "Guitar" }, bassButton { "Bass" };
    PedalPanel panel;
    ResponseView response;
    juce::Rectangle<int> bypassArea;
    std::array<std::array<Fader, numBands>, 2> faders;
    std::array<Fader, 2> levels;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &guitarButton, &bassButton }, 1 };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* GraphicEqNode::createEditor()
{
    return new GraphicEqEditor (*this);
}
