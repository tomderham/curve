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
#include "ScalingEditor.h"

/**
    Drags a window whose layout stretches (see ScalingEditor::setStretch()) by its edges and corner,
    as macOS does, and checks that it's always filled, that its controls hold still or change size
    evenly, and that it stops where it should. Its layouts are shaped as the Transport's.
*/
class WindowStretchCheck
{
public:
    /** The number of checks that failed. */
    int run()
    {
        juce::AudioProcessorGraph owner;    // any processor will do
        Window w (owner);

        check ("opens at its base size", w.getWidth() == 600 && w.getHeight() == 70 && w.isShaped (600, 70));

        for (const int size : { 1, 2 })
        {
            w.setSize (600 * size, 70 * size);
            auto r = drag (w, 900 * size, 0, false);
            check ("wider: only wider, as far as it stretches", w.getWidth() == juce::jmin (3 * 600, 1020 * size) && w.getHeight() == 70 * size && r.filled);
            check ("wider: the controls hold still", r.smallest >= (float) size - 0.001f && r.largest <= (float) size + 0.001f);

            w.setSize (600 * size, 70 * size);
            r = drag (w, 0, 25 * size, false);
            check ("a little taller: only taller, the controls hold still", w.getWidth() == 600 * size && w.getHeight() == 95 * size && r.filled && r.largest - r.smallest < 0.001f);

            w.setSize (600 * size, 70 * size);
            r = drag (w, 0, 80 * size, false);
            check ("taller still: two rows, evenly", w.isTwoRows() && r.filled && r.biggestStep < 0.02f);
        }

        w.setSize (600, 70);
        auto r = drag (w, -590, 0, false);
        check ("narrower: until it's too small to read", w.getHeight() == 70 && r.filled && r.smallest > 0.64f && w.getWidth() < 300);

        w.setSize (900, 70);
        r = drag (w, 450, 35, false);
        check ("by its corner: scaled in the shape it has", r.filled && r.biggestStep < 0.005f && std::abs (w.getWidth() - 1350) <= 2 && std::abs (w.getHeight() - 105) <= 1);

        w.setSize (900, 140);
        r = drag (w, -300, 0, true);
        check ("by its left edge: the right one stays", r.filled && r.otherEdgeStayed && w.getHeight() == 140);

        // Every shape between the limits, however it got that size, e.g. from a preset
        bool filled = true;
        for (int width = 420; width <= 1700; width += 7)
            for (int height = juce::roundToInt ((float) width / 13.0f); height <= width / 4; height += 3)
            {
                w.setSize (width, height);
                filled = filled && w.isFilled();
            }
        check ("any size: filled", filled);

        std::printf ("Window stretch: %d checks, %s\n", checks, failed == 0 ? "ok" : "FAILED");
        return failed;
    }

private:
    struct Window final : public Curve::ScalingEditor
    {
        explicit Window (juce::AudioProcessor& p) : ScalingEditor (p, 600, 70, Bypass::none)
        {
            setBaseSizes ({ 600, 70 }, { 360, 100 });
            setStretch ({ 1.7f, 1.5f }, { 1.7f, 1.25f });
            openAtBaseSize();
        }

        void layoutContent() override {}
        bool isTwoRows() const { return isNarrow(); }
        bool isShaped (int width, int height) const { return content.getWidth() == width && content.getHeight() == height; }
        float getScale() const { return content.getTransform().mat00; }

        /** To within a pixel of the layout's, and a pixel's rounding. */
        bool isFilled() const
        {
            const float scale = getScale(), spareX = (float) getWidth() - scale * (float) content.getWidth(), spareY = (float) getHeight() - scale * (float) content.getHeight();
            return juce::jmax (spareX, spareY) <= scale + 1.0f && juce::jmin (spareX, spareY) >= -1.0f;
        }
    };

    struct Result
    {
        bool filled = true, otherEdgeStayed = true;
        float smallest = 100.0f, largest = 0.0f, biggestStep = 0.0f;
    };

    /** By the right and bottom edges, or the left, the mouse moving a pixel at a time. */
    static Result drag (Window& w, int across, int down, bool byLeft)
    {
        Result result;
        auto& limits = *w.getConstrainer();
        const juce::Rectangle<int> start (2000, 2000, w.getWidth(), w.getHeight());
        auto now = start;
        float last = w.getScale();
        limits.resizeStart();
        const int steps = juce::jmax (std::abs (across), std::abs (down));

        for (int i = 1; i <= steps; ++i)
        {
            auto asked = start.withSize (start.getWidth() + across * i / steps, start.getHeight() + down * i / steps);
            if (byLeft)
                asked.setX (start.getRight() - asked.getWidth());
            limits.checkBounds (asked, now, { 0, 0, 10000, 10000 }, false, byLeft, down != 0, across != 0 && ! byLeft);
            now = asked;
            w.setSize (now.getWidth(), now.getHeight());

            const float scale = w.getScale();
            result.filled = result.filled && w.isFilled();
            result.otherEdgeStayed = result.otherEdgeStayed && (byLeft ? now.getRight() == start.getRight() : now.getX() == start.getX());
            result.smallest = juce::jmin (result.smallest, scale);
            result.largest = juce::jmax (result.largest, scale);
            result.biggestStep = juce::jmax (result.biggestStep, std::abs (scale / last - 1.0f));
            last = scale;
        }
        limits.resizeEnd();
        return result;
    }

    void check (const char* what, bool passed)
    {
        ++checks;
        if (! passed)
        {
            ++failed;
            std::printf ("    FAILED  %s\n", what);
        }
    }

    int checks = 0, failed = 0;
};
