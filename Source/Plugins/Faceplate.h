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

#pragma once

#include <JuceHeader.h>
#include "../UI/CurveLookAndFeel.h"

namespace Curve::Faceplate
{
/** A small tile of fine speckle, like a powder-coated panel, made once and tiled. */
inline const juce::Image& speckle()
{
    static const juce::Image tile = []
    {
        constexpr int size = 96;
        juce::Image image (juce::Image::ARGB, size, size, true);
        juce::Random random (0x5eed);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const float r = random.nextFloat();
                if (r < 0.18f)
                    image.setPixelAt (x, y, juce::Colours::white.withAlpha (0.02f + 0.03f * random.nextFloat()));
                else if (r < 0.40f)
                    image.setPixelAt (x, y, juce::Colours::black.withAlpha (0.05f + 0.07f * random.nextFloat()));
            }
        return image;
    }();
    return tile;
}

/** A raised panel for the controls the modeled hardware has: a little lighter than the window,
    with a fine texture, a lit top edge and a shadow under it. Drawn from code, no images. */
inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour base, float corner = 7.0f)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (area.translated (0.0f, 1.5f), corner);

    g.setGradientFill (juce::ColourGradient::vertical (base.brighter (0.08f), area.getY(), base.darker (0.12f), area.getBottom()));
    g.fillRoundedRectangle (area, corner);

    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (area, corner);
        g.reduceClipRegion (clip);
        // One speckle to a screen pixel at any size of window: stretched, the grain blurs into blotches
        juce::FillType grain (speckle(), juce::AffineTransform::scale (1.0f / g.getInternalContext().getPhysicalPixelScaleFactor()));
        grain.setOpacity (0.6f);
        g.setFillType (grain);
        g.fillRect (area);
    }

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawLine (area.getX() + corner, area.getY() + 0.5f, area.getRight() - corner, area.getY() + 0.5f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (area, corner, 1.0f);
}

/** A recess in a panel, for a window onto the mechanism. */
inline void drawWell (juce::Graphics& g, juce::Rectangle<float> area, float corner = 5.0f)
{
    g.setColour (juce::Colour (0xff131418));
    g.fillRoundedRectangle (area, corner);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.45f), area.getY(),
                                                       juce::Colours::transparentBlack, area.getY() + 6.0f));
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawLine (area.getX() + corner, area.getBottom() - 0.5f, area.getRight() - corner, area.getBottom() - 0.5f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (area, corner, 1.0f);
}

/** The panel's colour with no tint, for an accent (orange, amber, tan) that would turn it brown. */
const juce::Colour charcoal { 0xff2e2f35 };

/** The panel's colour: the window's, washed with a little of the plug-in's own colour. */
inline juce::Colour panelColour (juce::Colour accent)
{
    return charcoal.interpolatedWith (accent, 0.10f);
}

/** A panel behind an effect's controls, filling its bounds, with thin lines between groups of them
    (in the parent's coordinates); for a window whose picture isn't a GraphPanel. */
class Backdrop final : public juce::Component
{
public:
    Backdrop()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }

    /** What tints the panel; charcoal, for a colour that would turn it brown. */
    void setTint (juce::Colour newTint)
    {
        tint = newTint;
        repaint();
    }

    void setDividers (std::vector<juce::Rectangle<int>> newDividers)
    {
        dividers = std::move (newDividers);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, getLocalBounds().toFloat().reduced (1.0f), panelColour (tint));
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        for (const auto& d : dividers)
            g.fillRect (d - getPosition());
    }

private:
    juce::Colour tint { charcoal };
    std::vector<juce::Rectangle<int>> dividers;
};

/**
    Knobs for the modeled hardware's controls, inside Curve's value arc, in two kinds:
    - studio: a dark skirt with a cream pointer line and a knurled cap, as on rack and studio
      units (tape echoes, plates, optical compressors);
    - pedal: a smaller black knob with a fluted edge and a white line, as on effect pedals.
    In an effect with a footswitch, the knobs on the panel have one of these, and those below it
    keep Curve's plain knobs; its live controls all have the pedal's (see ScalingEditor's
    layoutLiveControls()). A tool with a power button has plain knobs throughout. Set it on the sliders of a faceplate; it must
    outlive them.
*/
class KnobLook final : public ::CurveLookAndFeel
{
public:
    enum class Kind { studio, pedal };

    explicit KnobLook (Kind k = Kind::studio) : kind (k) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto centre = bounds.getCentre();
        const float angle = startAngle + position * (endAngle - startAngle);
        const float alpha = slider.isEnabled() ? 1.0f : 0.45f;

        // The value arc, as on Curve's other knobs, a little finer
        const float arcRadius = radius - 2.0f;
        const float arcWidth = juce::jmax (2.0f, radius * 0.09f);
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (Colours::control.withMultipliedAlpha (alpha));
        g.strokePath (track, juce::PathStrokeType (arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (position > 0.0f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
            auto fill = slider.findColour (juce::Slider::rotarySliderFillColourId);
            if (slider.isMouseOverOrDragging())
                fill = fill.brighter (0.15f);
            g.setColour (fill.withMultipliedAlpha (alpha));
            g.strokePath (value, juce::PathStrokeType (arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (kind == Kind::pedal)
        {
            drawPedalKnob (g, centre, arcRadius - arcWidth * 0.5f - juce::jmax (3.0f, radius * 0.10f), angle, alpha);
            return;
        }

        // The skirt, with its shadow
        const float skirt = arcRadius - arcWidth * 0.5f - juce::jmax (2.5f, radius * 0.08f);
        g.setColour (juce::Colours::black.withAlpha (0.45f * alpha));
        g.fillEllipse (juce::Rectangle<float> (skirt * 2.0f, skirt * 2.0f).withCentre (centre.translated (0.0f, 1.5f)));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2d33).withMultipliedAlpha (alpha), centre.x, centre.y - skirt,
                                                 juce::Colour (0xff121316).withMultipliedAlpha (alpha), centre.x, centre.y + skirt, false));
        g.fillEllipse (juce::Rectangle<float> (skirt * 2.0f, skirt * 2.0f).withCentre (centre));

        // The cap, knurled round its edge
        const float cap = skirt * 0.68f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4b53).withMultipliedAlpha (alpha), centre.x - cap * 0.6f, centre.y - cap,
                                                 juce::Colour (0xff1c1d21).withMultipliedAlpha (alpha), centre.x + cap * 0.6f, centre.y + cap, false));
        g.fillEllipse (juce::Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (centre));
        const int ridges = 28;
        g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
        for (int i = 0; i < ridges; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
            const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
            g.drawLine ({ centre + dir * (cap * 0.82f), centre + dir * cap }, 1.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f * alpha));
        g.drawEllipse (juce::Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (centre).reduced (0.5f), 0.8f);

        // The pointer, painted across skirt and cap
        const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
        g.setColour (juce::Colour (0xffece4cf).withMultipliedAlpha (alpha));
        g.drawLine ({ centre + dir * (cap * 0.25f), centre + dir * (skirt - 1.5f) }, juce::jmax (1.6f, radius * 0.07f));
    }

private:
    /** A pedal's knob: black, its edge fluted, a white line from near the centre to the edge. */
    static void drawPedalKnob (juce::Graphics& g, juce::Point<float> centre, float knob, float angle, float alpha)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f * alpha));
        g.fillEllipse (juce::Rectangle<float> (knob * 2.0f, knob * 2.0f).withCentre (centre.translated (0.0f, 1.5f)));

        // The fluted edge: a ring of ridges, lit from above
        const int flutes = 18;
        juce::Path edge;
        for (int i = 0; i <= flutes * 8; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) (flutes * 8);
            const float r = knob * (0.955f + 0.045f * std::cos (a * (float) flutes));
            const juce::Point<float> p { centre.x + r * std::sin (a), centre.y - r * std::cos (a) };
            if (i == 0)
                edge.startNewSubPath (p);
            else
                edge.lineTo (p);
        }
        edge.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b3c42).withMultipliedAlpha (alpha), centre.x, centre.y - knob,
                                                 juce::Colour (0xff0e0f11).withMultipliedAlpha (alpha), centre.x, centre.y + knob, false));
        g.fillPath (edge);

        // The top, a little smaller and smooth
        const float top = knob * 0.80f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2d2e33).withMultipliedAlpha (alpha), centre.x, centre.y - top,
                                                 juce::Colour (0xff141518).withMultipliedAlpha (alpha), centre.x, centre.y + top, false));
        g.fillEllipse (juce::Rectangle<float> (top * 2.0f, top * 2.0f).withCentre (centre));
        g.setColour (juce::Colours::white.withAlpha (0.08f * alpha));
        g.drawEllipse (juce::Rectangle<float> (top * 2.0f, top * 2.0f).withCentre (centre).reduced (0.5f), 0.8f);

        const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
        g.setColour (juce::Colours::white.withAlpha (0.92f * alpha));
        g.drawLine ({ centre + dir * (knob * 0.30f), centre + dir * (knob - 1.0f) }, juce::jmax (1.8f, knob * 0.09f));
    }

    Kind kind;
};

//==============================================================================
/** Where things go in an effect's window, in base coordinates, so that every effect, and every
    model of one, puts them in the same places: the title row (the presets and help either side of
    the title), then the hardware's panel, with the model's tabs, its well and its row of knobs,
    then Curve's own controls below the panel, the footswitch at the right. An effect whose models
    differ keeps one size for all of them, so switching models moves only what differs. */
namespace Layout
{
    constexpr int titleTop = 10, panelTop = 38, tabsTop = 46, tabsHeight = 22, wellTop = 76, wellHeight = 58,
                  knobsTop = 138, labelHeight = 16, knobHeight = 80, belowGap = 8;

    // The row below the panel: Curve's own knobs, smaller than the hardware's, and the footswitches
    // as tall as they are; belowHeight is from the panel's bottom to the window's
    constexpr int ownKnobHeight = 66, footswitchWidth = 86, footswitchHeight = 88, belowHeight = 98;

    inline juce::Rectangle<int> title (int width) { return { 10, titleTop, width - 20, 20 }; }

    /** The hardware's panel, from under the title row to bottom. */
    inline juce::Rectangle<int> panel (int width, int bottom) { return { 6, panelTop, width - 12, bottom - panelTop }; }

    /** The panel's well, for its graph or meter. */
    inline juce::Rectangle<int> well (int width, int top = wellTop, int height = wellHeight) { return { 14, top, width - 28, height }; }

    /** A footswitch in the row below the panel: the bypass at the right, any others to its left. */
    inline juce::Rectangle<int> footswitch (int width, int panelBottom, int fromRight = 0)
    {
        return { width - 10 - footswitchWidth - fromRight * (footswitchWidth + 8), panelBottom + 4, footswitchWidth, footswitchHeight };
    }

    /** Tabs side by side, e.g. the models, each segmentWidth wide, centred across the width. */
    inline void placeTabs (std::initializer_list<juce::Component*> tabs, int width, int segmentWidth, int top = tabsTop)
    {
        int x = width / 2 - (int) tabs.size() * segmentWidth / 2;
        for (auto* t : tabs)
        {
            t->setBounds (x, top, segmentWidth, tabsHeight);
            x += segmentWidth;
        }
    }

    /** A knob with its name over it, in a slot slotWidth wide. */
    inline void placeKnob (juce::Component& knob, juce::Component& label, int left, int top, int slotWidth, int height = knobHeight)
    {
        label.setBounds (left, top, slotWidth, labelHeight);
        knob.setBounds (left + 4, top + labelHeight, slotWidth - 8, height);
    }

    /** A knob in a row of slots slotWidth wide from x 10: slot counts from 0, and a half places it
        between two, e.g. to centre three knobs in four slots. */
    inline void placeKnobInSlot (juce::Component& knob, juce::Component& label, float slot, int slotWidth,
                                 int top = knobsTop, int height = knobHeight)
    {
        placeKnob (knob, label, 10 + juce::roundToInt (slot * (float) slotWidth), top, slotWidth, height);
    }
} // namespace Layout
} // namespace Curve::Faceplate
