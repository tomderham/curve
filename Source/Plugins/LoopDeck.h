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

#include "LoopPlayerNode.h"
#include "Faceplate.h"
#include "MeterDisplay.h"
#include "../Loops/LoopLibrary.h"
#include "../UI/CurveColours.h"
#include "../UI/TransportControls.h"

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();

//==============================================================================
/** How the Loop Player's window writes what it knows of loops. */
namespace LoopText
{
    inline const juce::String dot = juce::String::fromUTF8 ("  \xc2\xb7  ");

    inline const juce::String arrow = juce::String::fromUTF8 (" \xe2\x86\x92 ");

    inline const char* noteNames[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

    inline juce::String note (double midi)
    {
        const auto n = juce::roundToInt (midi);
        return juce::String (noteNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }

    inline juce::String semitones (double st)
    {
        if (std::abs (st) < 0.005)
            return "0 st";

        const auto text = juce::String (st, 2);
        return (st > 0 ? "+" : "") + (text.containsChar ('.') ? text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : text) + " st";
    }

    inline juce::String tempo (double bpm)
    {
        return std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1);
    }

    inline juce::String percent (double share)
    {
        const auto n = juce::roundToInt (share * 100.0);
        return (n > 0 ? "+" : "") + juce::String (n) + "%";
    }

    /** Bars, to a quarter of one; nothing for none. */
    inline juce::String bars (double bars)
    {
        if (bars <= 0.0)
            return {};

        const auto quarters = std::round (bars * 4.0) / 4.0;
        return std::abs (quarters - std::round (quarters)) < 0.01 ? juce::String (juce::roundToInt (quarters)) : juce::String (quarters, 2);
    }

    /** A length in beats: "2 bars", or "3 beats" if it isn't whole bars. */
    inline juce::String length (double beats, int beatsPerBar)
    {
        const auto count = beats / juce::jmax (1, beatsPerBar);

        if (count >= 0.99 && std::abs (count - std::round (count)) < 0.01)
            return juce::String (juce::roundToInt (count)) + (juce::roundToInt (count) == 1 ? " bar" : " bars");

        return (std::abs (beats - std::round (beats)) < 0.01 ? juce::String (juce::roundToInt (beats)) : juce::String (beats, 1))
             + (std::abs (beats - 1.0) < 0.01 ? " beat" : " beats");
    }

    inline juce::String capitalized (const juce::String& s)     { return s.substring (0, 1).toUpperCase() + s.substring (1); }

    inline juce::String kind (int k)
    {
        return (Loops::Kind) k == Loops::Kind::unknown ? juce::String() : capitalized (Loops::kindName ((Loops::Kind) k));
    }

    inline juce::String key (int root, bool minor)
    {
        return juce::String (Loops::Key { root, minor ? Loops::Key::Mode::minor : Loops::Key::Mode::major }.name());
    }
}

/** A control pressed through its parameter, with a gesture, so MIDI Learn picks it up. */
inline void pressLoopParameter (InternalParameter& p)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (1.0f);
    p.endChangeGesture();
}

/** The lengths a loop may have, each with the tempo it gives; `choose` is told how many bars. */
inline void addLoopLengths (juce::PopupMenu& menu, double seconds, int beatsPerBar, double barsNow, const std::function<void (int)>& choose)
{
    for (int bars = 1; bars <= 32; bars *= 2)
    {
        const auto bpm = bars * juce::jmax (1, beatsPerBar) * 60.0 / juce::jmax (0.001, seconds);

        // What no loop is: slower or faster than anyone plays
        if (bpm < 30.0 || bpm > 300.0)
            continue;

        menu.addItem (juce::String (bars) + (bars == 1 ? " Bar" : " Bars") + " (" + LoopText::tempo (bpm) + " BPM)", true,
                      std::abs (barsNow - bars) < 0.05, [choose, bars] { choose (bars); });
    }
}

//==============================================================================
/** A value to drag sideways, filled from its middle or its resting place, which a double-click puts it
    back to. A click on the number itself opens it to type in, where it stands. */
class LoopValueBar final : public juce::Slider,
                           private juce::Timer
{
public:
    LoopValueBar()
    {
        setSliderStyle (juce::Slider::LinearBar);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setSliderSnapsToMousePosition (false);
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        setRestingValue (0.0);
    }

    float fontSize = 16.0f;
    std::vector<double> marks;          // its scale's; a longer one at the resting value
    int sideRoom = 0;                   // kept clear at each end, for buttons over it

    /** Where its fill starts from, and a double-click puts it. */
    void setRestingValue (double v)
    {
        restingValue = v;
        setDoubleClickReturnValue (true, v);
    }

    /** What it says may have changed, though its value hasn't: drawn again if so. */
    void refresh()
    {
        if (getTextFromValue (getValue()) != shownText)
            repaint();
    }

    bool isTyping() const               { return entry != nullptr; }

    /** Opens the number to type in. */
    void startTyping()
    {
        if (entry != nullptr || ! isEnabled())
            return;

        entry = std::make_unique<Entry> (*this);
        entry->setFont (getFont());
        entry->setJustification (juce::Justification::centred);
        entry->setBorder ({});
        entry->setIndents (4, 0);
        entry->setSelectAllWhenFocused (true);
        entry->setColour (juce::TextEditor::backgroundColourId, Curve::Colours::canvas);
        entry->setColour (juce::TextEditor::outlineColourId, Curve::Colours::accent);
        entry->setColour (juce::TextEditor::focusedOutlineColourId, Curve::Colours::accent);
        entry->setText (getTextFromValue (getValue()), juce::dontSendNotification);
        entry->onReturnKey = [this] { finishTyping (true); };
        entry->onEscapeKey = [this] { finishTyping (false); };
        entry->onFocusLost = [this] { finishTyping (true); };
        addAndMakeVisible (*entry);
        placeEntry();
        entry->grabKeyboardFocus();
        entry->selectAll();
        repaint();
    }

    void resized() override
    {
        juce::Slider::resized();
        setMouseDragSensitivity (juce::jmax (60, juce::roundToInt (getTrack().getWidth())));   // the thumb keeps up with the mouse

        if (entry != nullptr)
            placeEntry();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (isOnNumber (e.position) ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::LeftRightResizeCursor);
        juce::Slider::mouseMove (e);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        stopTimer();
        juce::Slider::mouseDown (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseUp (e);
        const auto* engine = getCurrentMidiEngine();

        // In a moment, unless a second click comes
        if (! e.mods.isPopupMenu() && ! e.mods.isAnyModifierKeyDown() && e.getNumberOfClicks() == 1 && ! e.mouseWasDraggedSinceMouseDown()
            && isOnNumber (e.position) && (engine == nullptr || ! engine->isLearning()))
            startTimer (typingDelay);
    }

    void paint (juce::Graphics& g) override
    {
        const auto alpha = isEnabled() ? 1.0f : 0.5f;
        const bool lit = isEnabled() && isMouseOverOrDragging (true);
        Curve::Faceplate::drawWell (g, getLocalBounds().toFloat().reduced (0.5f), 6.0f);

        const auto track = getTrack();
        const auto xOf = [&] (double v) { return track.getX() + track.getWidth() * (float) valueToProportionOfLength (v); };
        const auto from = xOf (restingValue), to = xOf (getValue());
        shownText = getTextFromValue (getValue());

        if (entry == nullptr)
        {
            g.setColour (Curve::Colours::text.withMultipliedAlpha (alpha));
            g.setFont (getFont());
            g.drawFittedText (shownText, getNumberArea(), juce::Justification::centred, 1, 0.8f);
        }

        // The scale, its marks lit as far as the value
        for (const auto m : marks)
        {
            const bool rest = std::abs (m - restingValue) < 1.0e-6;
            const auto x = xOf (m);
            const bool reached = ! rest && x >= juce::jmin (from, to) - 0.5f && x <= juce::jmax (from, to) + 0.5f;
            g.setColour ((reached ? Curve::Colours::link.withAlpha (0.8f) : juce::Colours::white.withAlpha (rest ? 0.45f : 0.18f)).withMultipliedAlpha (alpha));
            g.fillRect (x - 0.5f, track.getBottom() + 5.0f, 1.0f, rest ? 5.0f : 3.0f);
        }

        g.setColour (juce::Colours::white.withAlpha (0.10f * alpha));
        g.fillRoundedRectangle (track, track.getHeight() * 0.5f);

        if (std::abs (to - from) > 0.5f)
        {
            // Brighter toward the thumb
            g.setGradientFill (juce::ColourGradient (Curve::Colours::accent.withAlpha (0.35f * alpha), from, 0.0f,
                                                     Curve::Colours::link.withAlpha (alpha), to, 0.0f, false));
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (from, to), track.getY(), juce::jmax (from, to), track.getBottom()),
                                    track.getHeight() * 0.5f);
        }

        // The thumb, with its glow while it's in use
        const auto thumb = juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ to, track.getCentreY() });

        if (lit)
        {
            g.setColour (Curve::Colours::accent.withAlpha (0.35f));
            g.fillEllipse (thumb.expanded (3.0f));
        }

        g.setColour (juce::Colours::black.withAlpha (0.5f * alpha));
        g.fillEllipse (thumb.translated (0.0f, 1.0f));
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (alpha), thumb.getY(),
                                                           juce::Colour (0xffc3cad6).withAlpha (alpha), thumb.getBottom()));
        g.fillEllipse (thumb);
    }

private:
    static constexpr int typingDelay = 260;     // long enough for most double-clicks

    /** Where the number's typed. The second click of a slow double-click lands on it. */
    struct Entry final : public juce::TextEditor
    {
        explicit Entry (LoopValueBar& b) : bar (b) {}

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (juce::Time::getMillisecondCounter() - opened > 500)
            {
                juce::TextEditor::mouseDoubleClick (e);
                return;
            }

            bar.finishTyping (false);
            bar.type (bar.restingValue);
        }

        LoopValueBar& bar;
        const juce::uint32 opened = juce::Time::getMillisecondCounter();
    };

    juce::Rectangle<float> getTrack() const
    {
        return getLocalBounds().toFloat().reduced ((float) sideRoom + 12.0f, 0.0f).removeFromBottom (17.0f).withHeight (4.0f);
    }

    juce::Rectangle<int> getNumberArea() const  { return getLocalBounds().reduced (sideRoom + 2, 0).withTrimmedTop (4).withTrimmedBottom (20); }
    bool isOnNumber (juce::Point<float> p) const { return getNumberArea().toFloat().contains (p); }
    juce::Font getFont() const          { return juce::Font (juce::FontOptions (fontSize, juce::Font::bold).withFeatureEnabled ("tnum")); }

    // Over the number, no wider than it needs
    void placeEntry()
    {
        const auto area = getNumberArea();
        entry->setBounds (area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 124), area.getHeight()).translated (0, -1));
    }

    void timerCallback() override
    {
        stopTimer();
        startTyping();
    }

    void type (double v)
    {
        if (onDragStart != nullptr)
            onDragStart();

        setValue (v, juce::sendNotificationSync);

        if (onDragEnd != nullptr)
            onDragEnd();
    }

    void finishTyping (bool take)
    {
        if (entry == nullptr)
            return;

        // Gone once its own callback, which this may be in, is done
        std::shared_ptr<Entry> done (entry.release());
        done->onFocusLost = nullptr;
        done->setVisible (false);
        juce::MessageManager::callAsync ([done] {});
        repaint();

        // Left as it was: not read back, which would round it
        if (const auto text = done->getText(); take && text.trim().isNotEmpty() && text != getTextFromValue (getValue()))
            type (getValueFromText (text));
    }

    double restingValue = 0.0;
    juce::String shownText;
    std::unique_ptr<Entry> entry;
};

/** − or +, at an end of a LoopValueBar, over it. */
class LoopStepButton final : public juce::Button
{
public:
    explicit LoopStepButton (bool isUp) : juce::Button (isUp ? "Up" : "Down"), up (isUp) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (24.0f, 24.0f);
        g.setColour (down ? Curve::Colours::accent : juce::Colours::white.withAlpha (over ? 0.16f : 0.07f));
        g.fillEllipse (r);
        g.setColour (over || down ? juce::Colours::white : Curve::Colours::text);
        g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 1.8f).withCentre (r.getCentre()), 0.9f);

        if (up)
            g.fillRoundedRectangle (juce::Rectangle<float> (1.8f, 10.0f).withCentre (r.getCentre()), 0.9f);
    }

private:
    const bool up;
};

//==============================================================================
/** The loop's picture, in a well: its shape, with its bars and beats, where it's playing or paused, and
    the part of it that plays. A drag across it picks a part; the part is moved by dragging it, or by
    either end; a double-click plays the whole loop again. It keeps to the beat, or as the button that
    shows over it says, or to nothing with Option held. */
class LoopWaveView final : public juce::Component,
                           public juce::SettableTooltipClient,
                           private juce::Timer
{
public:
    explicit LoopWaveView (LoopPlayerNode& n) : node (n)
    {
        setTooltip ("Drag to loop a part, holding Option to ignore the beat");
        snapButton.setTooltip ("What a part's ends keep to");
        snapButton.onClick = [this] { showSnapMenu(); };
        snapButton.addMouseListener (this, false);
        addChildComponent (snapButton);
        showSnap();
    }

    ~LoopWaveView() override                    { snapButton.removeMouseListener (this); }

    /** The choices of what a part's ends keep to, for a menu. */
    void addSnapChoices (juce::PopupMenu& menu)
    {
        for (const auto& [beats, name] : snaps)
            menu.addItem (name, true, std::abs (getSnap() - beats) < 1.0e-6, [this, to = beats]
            {
                node.getBrowserState().setProperty (snapId, to, nullptr);
                showSnap();
                repaint();
            });
    }

    /** Its right-click menu. */
    std::function<void()> onMenu;

    /** Follows the node: which loop, its part, and whether it plays. */
    void update()
    {
        const auto shown = node.getControlSlot();

        if (shown != slot)
        {
            slot = shown;
            drag = grabbed = Drag::none;
        }

        const auto& s = node.getSlot (slot);
        const auto status = node.getSlotStatus (slot);
        const auto overview = node.getOverview (slot);
        drawn.add ((long long) reinterpret_cast<std::intptr_t> (overview.get()));
        drawn.add (s.rangeStart, 1.0e-6);
        drawn.add (s.rangeEnd, 1.0e-6);
        drawn.add ((int) status.state);
        drawn.add (s.loop.beatsPerBar);
        drawn.add ((long long) (s.loop.path + status.problem).hashCode64());

        if (drawn.changed())
            repaint();

        // The timer only while there's something moving to draw
        if (node.getPlayingSlot() == slot)
        {
            if (! isTimerRunning())
                startTimerHz (30);
        }
        else
        {
            stopTimer();
            moveHead (node.getPausedSlot() == slot ? xOf (node.getPausedPosition()) : -1.0f);
        }

        showSnap();
    }

    void paint (juce::Graphics& g) override
    {
        Curve::Faceplate::drawWell (g, getLocalBounds().toFloat().reduced (0.5f));

        const auto& s = node.getSlot (slot);
        const auto status = node.getSlotStatus (slot);
        const auto overview = node.getOverview (slot);
        const auto area = waveArea();

        if (s.loop.isEmpty() || overview == nullptr || status.problem.isNotEmpty())
        {
            g.setColour (status.problem.isNotEmpty() ? Curve::Colours::danger : Curve::Colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (s.loop.isEmpty() ? juce::String ("Click a loop in the list to play it")
                                         : status.problem.isNotEmpty() ? status.problem : juce::String ("Loading..."),
                        getLocalBounds(), juce::Justification::centred, true);
            return;
        }

        const auto [start, end] = rangeShown (s);
        const bool whole = start <= 0.0 && end >= 1.0;

        if (! whole)
        {
            g.setColour (Curve::Colours::accent.withAlpha (0.16f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (start), 1.5f, xOf (end), (float) getHeight() - 1.5f));
        }

        // Bars, thinned out for a long loop, and beats where there's room
        if (overview->beats > 0.0)
        {
            const auto perBeat = area.getWidth() / (float) overview->beats;
            const auto barBeats = juce::jmax (1, s.loop.beatsPerBar);
            int barStep = 1;

            while (perBeat * (float) (barBeats * barStep) < 30.0f)
                barStep *= 2;

            g.setFont (juce::FontOptions (10.0f));

            for (int beat = 0; beat < juce::roundToInt (std::ceil (overview->beats)); ++beat)
            {
                const bool bar = beat % barBeats == 0;

                if (bar ? (beat / barBeats) % barStep != 0 : (perBeat < 9.0f || barStep > 1))
                    continue;

                const auto x = area.getX() + perBeat * (float) beat;
                g.setColour (juce::Colours::white.withAlpha (bar ? 0.16f : 0.06f));

                if (beat > 0)
                    g.fillRect (x - 0.5f, 2.0f, 1.0f, (float) getHeight() - 4.0f);

                if (bar)
                {
                    g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
                    g.drawText (juce::String (beat / barBeats + 1), juce::Rectangle<float> (x + 3.0f, 2.0f, 26.0f, 11.0f), juce::Justification::topLeft);
                }
            }

            // What a part keeps to, finer than a beat
            if (const auto snap = getSnap(); snap > 0.0 && snap < 1.0 && perBeat * (float) snap >= 7.0f)
            {
                g.setColour (juce::Colours::white.withAlpha (0.10f));

                for (int i = 1; i < juce::roundToInt (overview->beats / snap); ++i)
                    if (std::abs (std::remainder (i * snap, 1.0)) > 1.0e-6)
                        g.fillRect (area.getX() + perBeat * (float) (i * snap) - 0.5f, (float) getHeight() - 7.0f, 1.0f, 5.0f);
            }
        }

        // The loop, as large as fits
        const auto loudest = juce::jmax (1.0e-4f, *std::max_element (overview->peaks.begin(), overview->peaks.end()));
        const auto columns = juce::jmax (1, (int) (area.getWidth() / 3.0f));
        const auto count = (int) overview->peaks.size();

        for (int c = 0; c < columns; ++c)
        {
            const auto from = c * count / columns, to = juce::jmax (from + 1, (c + 1) * count / columns);
            const auto peak = *std::max_element (overview->peaks.begin() + from, overview->peaks.begin() + juce::jmin (to, count)) / loudest;
            const auto height = juce::jmax (1.0f, peak * area.getHeight());
            const auto share = ((double) c + 0.5) / columns;
            const bool plays = share >= start && share <= end;
            g.setColour (plays ? Curve::Colours::link.withAlpha (0.9f) : Curve::Colours::dimText.withAlpha (0.28f));
            g.fillRoundedRectangle (area.getX() + (float) c * area.getWidth() / (float) columns, area.getCentreY() - height * 0.5f, 2.0f, height, 1.0f);
        }

        if (! whole)
        {
            g.setColour (Curve::Colours::link);

            for (const auto x : { xOf (start), xOf (end) })
            {
                g.fillRect (x - 1.0f, 2.0f, 2.0f, (float) getHeight() - 4.0f);
                g.fillRoundedRectangle (x - 3.0f, (float) getHeight() * 0.5f - 8.0f, 6.0f, 16.0f, 2.5f);
            }
        }

        if (headX >= 0.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.95f));
            g.fillRect (headX - 0.75f, 2.0f, 1.5f, (float) getHeight() - 4.0f);
        }
    }

    void resized() override
    {
        snapButton.setBounds (getLocalBounds().reduced (5).removeFromBottom (18).removeFromRight (86));
        headX = -1.0f;
        update();
    }

    void mouseEnter (const juce::MouseEvent&) override  { showSnap(); }
    void mouseExit (const juce::MouseEvent&) override   { showSnap(); }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this)
            return;

        const auto over = hit (e.position.x);
        setMouseCursor (over == Drag::start || over == Drag::end ? juce::MouseCursor::LeftRightResizeCursor
                        : over == Drag::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = Drag::none;
        grabbed = Drag::none;

        if (e.eventComponent != this)
            return;

        if (e.mods.isPopupMenu())
        {
            if (onMenu != nullptr)
                onMenu();

            return;
        }

        if (node.getOverview (slot) == nullptr)
            return;

        const auto& s = node.getSlot (slot);
        dragStart = s.rangeStart;
        dragEnd = s.rangeEnd;
        pressed = shareAt (e.position.x);
        grabbed = hit (e.position.x);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this || grabbed == Drag::none || node.getOverview (slot) == nullptr || (drag == Drag::none && std::abs (e.getDistanceFromDragStartX()) < 4))
            return;

        drag = grabbed;
        const auto& s = node.getSlot (slot);
        const auto now = shareAt (e.position.x);
        const auto step = e.mods.isAltDown() ? 0.0 : stepSize();
        const auto least = step > 0.0 ? step : shortest();
        const auto snap = [step] (double share) { return juce::jlimit (0.0, 1.0, step > 0.0 ? std::round (share / step) * step : share); };

        switch (drag)
        {
            case Drag::start:   dragStart = juce::jlimit (0.0, juce::jmax (0.0, s.rangeEnd - least), snap (now));      dragEnd = s.rangeEnd; break;
            case Drag::end:     dragEnd = juce::jlimit (juce::jmin (1.0, s.rangeStart + least), 1.0, snap (now));      dragStart = s.rangeStart; break;

            case Drag::move:
            {
                const auto length = s.rangeEnd - s.rangeStart;
                dragStart = juce::jlimit (0.0, 1.0 - length, snap (s.rangeStart + now - pressed));
                dragEnd = dragStart + length;
                break;
            }

            // The steps it touches
            case Drag::pick:
                dragStart = juce::jmin (pressed, now);
                dragEnd = juce::jmax (pressed, now);

                if (step > 0.0)
                {
                    dragStart = std::floor (dragStart / step + 1.0e-6) * step;
                    dragEnd = std::ceil (dragEnd / step - 1.0e-6) * step;
                }

                dragStart = juce::jlimit (0.0, 1.0 - least, dragStart);
                dragEnd = juce::jlimit (dragStart + least, 1.0, dragEnd);
                break;

            case Drag::none:    break;
        }

        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (std::exchange (drag, Drag::none) != Drag::none)
        {
            node.setSlotRange (slot, dragStart, dragEnd);
            repaint();
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this)
            node.setSlotRange (slot, 0.0, 1.0);
    }

private:
    // What a part's ends keep to, in beats; 0 for nothing. Kept with what the browser shows
    static inline const juce::Identifier snapId { "snap" };
    static constexpr std::pair<double, const char*> snaps[] { { 1.0, "Beat" }, { 0.5, "1/2 Beat" }, { 0.25, "1/4 Beat" }, { 0.0, "Off" } };

    /** What a part's ends keep to, small, over the picture while the mouse is. */
    struct SnapButton final : public juce::Button
    {
        SnapButton() : juce::Button ("Snap") {}

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            g.setColour (Curve::Colours::control.brighter (over ? 0.15f : 0.0f).withAlpha (0.94f));
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            g.setColour (over ? Curve::Colours::text : Curve::Colours::dimText);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, true);
        }
    };

    double getSnap() const                      { return juce::jlimit (0.0, 1.0, (double) node.getBrowserState().getProperty (snapId, 1.0)); }

    void showSnap()
    {
        for (const auto& [beats, name] : snaps)
            if (std::abs (getSnap() - beats) < 1.0e-6)
                snapButton.setButtonText ("Snap: " + juce::String (name));

        const auto overview = node.getOverview (slot);
        snapButton.setVisible (drag == Drag::none && overview != nullptr && overview->beats >= 1.0 && isMouseOver (true));
    }

    void showSnapMenu()
    {
        juce::PopupMenu menu;
        addSnapChoices (menu);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (snapButton).withDeletionCheck (*this));
    }

    float xOf (double share) const
    {
        const auto area = waveArea();
        return area.getX() + (float) share * area.getWidth();
    }

    enum class Drag { none, pick, start, end, move };

    juce::Rectangle<float> waveArea() const     { return getLocalBounds().toFloat().reduced (7.0f, 5.0f).withTrimmedTop (getHeight() > 56 ? 8.0f : 0.0f); }

    double shareAt (float x) const
    {
        const auto area = waveArea();
        return juce::jlimit (0.0, 1.0, (double) ((x - area.getX()) / juce::jmax (1.0f, area.getWidth())));
    }

    /** What a part's ends keep to, as a share of the loop: 0 for nothing, as with no tempo known. */
    double stepSize() const
    {
        const auto overview = node.getOverview (slot);
        return overview != nullptr && overview->beats >= 1.0 ? getSnap() / overview->beats : 0.0;
    }

    /** The shortest part, as a share of the loop. */
    double shortest() const
    {
        const auto overview = node.getOverview (slot);
        return overview != nullptr && overview->seconds > 0.0 ? juce::jmin (1.0, LoopPlayerNode::shortestPart / overview->seconds) : 1.0;
    }

    std::pair<double, double> rangeShown (const LoopPlayerNode::Slot& s) const
    {
        return drag != Drag::none ? std::pair { dragStart, dragEnd } : std::pair { s.rangeStart, s.rangeEnd };
    }

    /** What a drag from there would do. */
    Drag hit (float x) const
    {
        const auto& s = node.getSlot (slot);

        if (s.isWhole())
            return Drag::pick;

        const auto area = waveArea();
        const auto left = area.getX() + (float) s.rangeStart * area.getWidth(), right = area.getX() + (float) s.rangeEnd * area.getWidth();

        if (std::abs (x - left) < 6.0f && std::abs (x - left) <= std::abs (x - right))
            return Drag::start;

        if (std::abs (x - right) < 6.0f)
            return Drag::end;

        return x > left && x < right ? Drag::move : Drag::pick;
    }

    void timerCallback() override
    {
        if (! MeterView::canBeSeen (*this))
            return;

        const auto at = node.getPlayingSlot() == slot ? node.getPlayPosition() : -1.0f;
        const auto& s = node.getSlot (slot);
        const auto area = waveArea();
        moveHead (at < 0.0f ? -1.0f : area.getX() + (float) (s.rangeStart + at * (s.rangeEnd - s.rangeStart)) * area.getWidth());
    }

    // Repaints only where it was and where it is
    void moveHead (float x)
    {
        if (std::abs (x - headX) < 0.5f)
            return;

        for (const auto at : { std::exchange (headX, x), x })
            if (at >= 0.0f)
                repaint (juce::Rectangle<float> (at - 2.0f, 0.0f, 4.0f, (float) getHeight()).getSmallestIntegerContainer());
    }

    LoopPlayerNode& node;
    int slot = LoopPlayerNode::auditionSlot;
    float headX = -1.0f;
    Drag drag = Drag::none, grabbed = Drag::none;
    double dragStart = 0.0, dragEnd = 1.0, pressed = 0.0;
    DrawnState drawn;
    SnapButton snapButton;
};

//==============================================================================
/** The loop in hand (what plays, or what played or was chosen last: see
    LoopPlayerNode::getControlSlot()), at the top of the window: Play or Pause, Stop, its name and what's known of
    it, its picture, and its pitch and tempo. Pitch: semitones and cents, and matching the song's key
    (pitched loops) or a note for the kick (drums). Tempo: synced to the Transport, whose tempo is
    set there too, or free, at any speed; and half or double of either. */
class LoopDeck final : public juce::Component
{
public:
    LoopDeck (LoopPlayerNode& n, Loops::LoopLibrary& l) : node (n), library (l), wave (n)
    {
        playButton.isPlaying = [this] { return node.isActive(); };
        stopButton.setTooltip ("Stop, and go back to the start");
        stopButton.onClick = [this]
        {
            // With a gesture, so MIDI Learn picks it up
            auto& p = node.getStopPlayParameter();
            p.beginChangeGesture();
            node.stop();
            p.endChangeGesture();
        };
        MidiLearnable::mark (stopButton);
        addAndMakeVisible (stopButton);
        playButton.onClick = [this]
        {
            if (onPlay != nullptr)
                onPlay();
        };
        MidiLearnable::mark (playButton);
        addAndMakeVisible (playButton);

        launch.addItem ("Bar", 1 + (int) LoopPlayerNode::Launch::bar);
        launch.addItem ("Beat", 1 + (int) LoopPlayerNode::Launch::beat);
        launch.addItem ("Immediately", 1 + (int) LoopPlayerNode::Launch::now);
        launch.onChange = [this] { node.setLaunch ((LoopPlayerNode::Launch) (launch.getSelectedId() - 1)); };
        launch.setTooltip ("When the next loop starts");
        MidiLearnable::mark (launch);
        addAndMakeVisible (launch);

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRange (0.0, 1.0);
        volume.onDragStart = [this] { node.getLevelParameter().beginChangeGesture(); };
        volume.onValueChange = [this] { node.getLevelParameter().set ((float) volume.getValue()); };
        volume.onDragEnd = [this] { node.getLevelParameter().endChangeGesture(); };
        volume.setTooltip ("Volume of every loop");
        MidiLearnable::mark (volume);
        addAndMakeVisible (volume);

        for (auto [label, text] : { std::pair { &launchLabel, "Launch" }, std::pair { &volumeLabel, "Volume" } })
        {
            label->setText (text, juce::dontSendNotification);
            label->setFont (juce::FontOptions (12.0f));
            label->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            label->setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (*label);
        }

        wave.onMenu = [this] { showMenu(); };
        addAndMakeVisible (wave);
        setUpPitch();
        setUpTempo();
        update();
    }

    /** Play or Pause pressed. */
    std::function<void()> onPlay;

    /** A loop's entry in the library, if it has it: its length can be set there. */
    std::function<const Loops::LoopIndex::Entry* (const LoopPlayerNode::Loop&)> findEntry;

    void setPlayButton (bool enabled, const juce::String& tip)
    {
        playButton.setEnabled (enabled);
        playButton.setTooltip (tip);
        stopButton.setEnabled (node.isActive() || node.getPausedSlot() >= 0);
    }

    /** Follows the node. */
    void update()
    {
        const auto index = node.getControlSlot();
        const auto& slot = node.getSlot (index);
        const auto& loop = slot.loop;
        const bool hasTempo = loop.isEmpty() || loop.tempo > 0.0;
        const bool synced = slot.sync && hasTempo;

        if (! volume.isMouseButtonDown())
            volume.setValue (node.getLevelParameter().get(), juce::dontSendNotification);

        launch.setSelectedId (1 + (int) node.getLaunch(), juce::dontSendNotification);

        for (auto [slider, value] : { std::pair<LoopValueBar*, double> { &pitch, slot.semitones }, { &cents, slot.cents }, { &speed, slot.speed } })
        {
            if (! slider->isMouseButtonDown())
                slider->setValue (value, juce::dontSendNotification);

            slider->refresh();   // the speed's says the tempo it gives, which is each loop's own
        }

        showTargets (slot);

        // Not known: Sync asks how long the loop is, if the library can keep the answer
        const bool canSetLength = ! loop.isEmpty() && findEntry != nullptr && findEntry (loop) != nullptr;
        syncButton.setToggleState (synced, juce::dontSendNotification);
        freeButton.setToggleState (! synced, juce::dontSendNotification);
        syncButton.setEnabled (hasTempo || canSetLength);
        syncButton.setTooltip (hasTempo ? "Play at the Transport's tempo" : "Say how long this loop is, to sync it");

        if (transport != nullptr)
            transport->setVisible (synced);

        speed.setVisible (! synced);

        const auto multiple = synced ? slot.time : slot.speed;
        const float each[] { 0.5f, 1.0f, 2.0f };

        for (size_t i = 0; i < timeButtons.size(); ++i)
        {
            timeButtons[i].setToggleState (std::abs (multiple - each[i]) < 0.001f, juce::dontSendNotification);
            timeButtons[i].setTooltip (synced ? (i == 0 ? "Half-time" : i == 1 ? "Normal time" : "Double-time")
                                              : (i == 0 ? "Half speed" : i == 1 ? "Original speed" : "Double speed"));
        }

        wave.update();
        texts = describe();

        if (const auto all = (texts.name + "\n" + texts.about + "\n" + texts.next + "\n" + texts.pitch + "\n" + texts.tempo).hashCode64(); all != shownTexts)
        {
            shownTexts = all;
            repaint();
        }

        playButton.refresh();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
        g.setColour (Curve::Colours::edge.withAlpha (0.6f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, 1.0f);

        auto name = nameArea;
        auto about = name.removeFromBottom (17);
        g.setColour (texts.name.isEmpty() ? Curve::Colours::dimText : Curve::Colours::text);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText (texts.name.isEmpty() ? juce::String ("No loop chosen") : texts.name, name, juce::Justification::centredLeft, true);

        g.setFont (juce::FontOptions (12.5f).withFeatureEnabled ("tnum"));

        if (texts.next.isNotEmpty())
        {
            const auto width = juce::jmin (about.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), texts.next) + 12);
            g.setColour (Curve::Colours::link);
            g.drawText (texts.next, about.removeFromLeft (width), juce::Justification::centredLeft, true);
        }

        g.setColour (Curve::Colours::dimText);
        g.drawText (texts.about, about, juce::Justification::centredLeft, true);

        // Each group's name, and what comes of its settings
        for (const auto& [area, title, result] : { std::tuple { pitchCaption, "Pitch", texts.pitch }, std::tuple { tempoCaption, "Tempo", texts.tempo } })
        {
            auto r = area;
            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            g.drawText (title, r.removeFromLeft (48), juce::Justification::centredLeft);
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
            g.drawText (result, r, juce::Justification::centredLeft, true);
        }

        g.drawText (showingDrums ? "Tune Kick" : "Match Key", targetCaption, juce::Justification::centredRight, true);
    }

    static constexpr int heightWithoutWave = 148;

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);

        const bool narrow = getWidth() < 800;
        auto top = r.removeFromTop (38);
        playButton.setBounds (top.removeFromLeft (38));
        top.removeFromLeft (4);
        stopButton.setBounds (top.removeFromLeft (28).withSizeKeepingCentre (28, 28));
        top.removeFromLeft (12);

        auto right = top.removeFromRight (narrow ? 288 : 344).withSizeKeepingCentre (narrow ? 288 : 344, 26);
        volume.setBounds (right.removeFromRight (narrow ? 84 : 116));
        volumeLabel.setBounds (right.removeFromRight (54));
        launch.setBounds (right.removeFromRight (narrow ? 100 : 114));
        launchLabel.setBounds (right);
        top.removeFromRight (8);
        nameArea = top;

        auto controls = r.removeFromBottom (46);
        r.removeFromBottom (4);
        auto captions = r.removeFromBottom (22);
        r.removeFromBottom (6);
        r.removeFromTop (4);
        wave.setBounds (r);

        const int between = narrow ? 18 : 26;
        auto left = controls.removeFromLeft ((controls.getWidth() - between) / 2);
        controls.removeFromLeft (between);
        pitchCaption = captions.removeFromLeft (left.getWidth());
        captions.removeFromLeft (between);
        tempoCaption = captions;

        // Beside each group's name, what goes with it
        target.setBounds (pitchCaption.removeFromRight (92));
        pitchCaption.removeFromRight (6);
        targetCaption = pitchCaption.removeFromRight (62);

        for (size_t i = timeButtons.size(); i-- > 0;)
            timeButtons[i].setBounds (tempoCaption.removeFromRight (34));

        tempoCaption.removeFromRight (6);

        cents.setBounds (left.removeFromRight (86));
        left.removeFromRight (8);
        pitch.setBounds (left);
        pitchDown.setBounds (left.removeFromLeft (pitch.sideRoom));
        pitchUp.setBounds (left.removeFromRight (pitch.sideRoom));

        // The bars take the whole height, and the rest keeps to its own
        const auto level = [] (juce::Rectangle<int> area) { return area.withSizeKeepingCentre (area.getWidth(), 28); };
        syncButton.setBounds (level (controls.removeFromLeft (48)));
        freeButton.setBounds (level (controls.removeFromLeft (48)));
        controls.removeFromLeft (8);
        speed.setBounds (controls);

        if (transport != nullptr)
            transport->setBounds (controls.withSizeKeepingCentre (controls.getWidth(), 30));
    }

private:
    /** Play and Pause, round: filled while something plays. */
    struct PlayButton final : public juce::Button
    {
        PlayButton() : juce::Button ("Play") {}
        std::function<bool()> isPlaying;

        void refresh()
        {
            if (const bool now = isPlaying(); now != shown)
            {
                shown = now;
                setTitle (now ? "Pause" : "Play");
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            const auto alpha = isEnabled() ? 1.0f : 0.4f;
            auto fill = shown ? Curve::Colours::accent : Curve::Colours::control.brighter (0.08f);
            g.setColour ((down ? fill.brighter (0.2f) : over ? fill.brighter (0.1f) : fill).withMultipliedAlpha (alpha));
            g.fillEllipse (r);

            if (! shown)
            {
                g.setColour (Curve::Colours::edge.withMultipliedAlpha (alpha));
                g.drawEllipse (r.reduced (0.5f), 1.0f);
            }

            const auto glyph = r.withSizeKeepingCentre (13.0f, 13.0f);
            g.setColour (juce::Colours::white.withAlpha (alpha));

            if (shown)
            {
                auto bars = glyph.reduced (1.0f, 0.0f);
                g.fillRoundedRectangle (bars.removeFromLeft (4.0f), 1.0f);
                g.fillRoundedRectangle (bars.removeFromRight (4.0f), 1.0f);
            }
            else
            {
                juce::Path triangle;
                triangle.addTriangle (glyph.getX() + 2.0f, glyph.getY(), glyph.getX() + 2.0f, glyph.getBottom(), glyph.getRight() + 1.5f, glyph.getCentreY());
                g.fillPath (triangle);
            }
        }

    private:
        bool shown = false;
    };

    /** Stop, smaller, beside it. */
    struct StopButton final : public juce::Button
    {
        StopButton() : juce::Button ("Stop") {}

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);

            if (isEnabled() && (over || down))
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.2f : 0.1f));
                g.fillEllipse (r);
            }

            g.setColour (Curve::Colours::text.withMultipliedAlpha (isEnabled() ? 1.0f : 0.35f));
            g.fillRoundedRectangle (r.withSizeKeepingCentre (10.0f, 10.0f), 1.5f);
        }
    };

    struct Texts { juce::String name, about, next, pitch, tempo; };

    Texts describe() const
    {
        using namespace LoopText;
        const auto index = node.getControlSlot();
        const auto& slot = node.getSlot (index);
        const auto& loop = slot.loop;
        const auto status = node.getSlotStatus (index);
        Texts t;

        if (const auto queued = node.getQueuedSlot(); queued >= 0)
        {
            const bool loading = node.getSlotStatus (queued).state == LoopPlayerNode::SlotState::loading;
            t.next = loading ? "Loading" : ! node.isTransportPlaying() && node.getPlayingSlot() < 0 ? "Waiting for the Transport" : "Next";

            if (queued != index)
                t.next << ": " << node.getSlot (queued).loop.getName();
        }

        else if (node.getPausedSlot() >= 0 && node.getPausedSlot() == index)
        {
            t.next = "Paused";
        }

        if (loop.isEmpty())
            return t;

        t.name = loop.getName();
        juce::StringArray about;

        if (index != LoopPlayerNode::auditionSlot)
            about.add ("Slot " + juce::String (index + 1));

        about.add (kind (loop.kind));

        if (const auto overview = node.getOverview (index); overview != nullptr && overview->beats > 0.0)
        {
            const auto whole = length (overview->beats, loop.beatsPerBar);
            const auto part = length ((slot.rangeEnd - slot.rangeStart) * overview->beats, loop.beatsPerBar);
            about.add (slot.isWhole() ? whole : part + " of " + whole);
        }

        about.add (loop.tempo > 0.0 ? tempo (loop.tempo) + " BPM" : juce::String ("Tempo not known"));

        if (loop.keyRoot >= 0)
            about.add (key (loop.keyRoot, loop.keyMinor));
        else if (loop.kickNote > 0)
            about.add ("Kick " + note (loop.kickNote));

        about.add (loop.path.contains ("/") ? loop.path.upToFirstOccurrenceOf ("/", false, false) : juce::String());
        about.removeEmptyStrings();
        t.about = about.joinIntoString (dot);

        // What matching adds, which the controls don't show
        const auto shift = node.getEffectiveSemitones (index), own = slot.semitones + slot.cents / 100.0;

        if (std::abs (shift - own) > 0.005)
            t.pitch = semitones (shift - own) + " to match" + (std::abs (own) > 0.005 ? ", " + semitones (shift) + " in all" : juce::String());

        if (loop.tempo > 0.0)
        {
            const auto played = slot.sync ? node.getTransportTempo() * slot.time : loop.tempo * slot.speed;
            t.tempo = std::abs (played / loop.tempo - 1.0) < 0.001 ? "Original, " + tempo (loop.tempo) + " BPM"
                                                                   : tempo (loop.tempo) + arrow + tempo (played) + " BPM, " + percent (played / loop.tempo - 1.0);
        }

        juce::ignoreUnused (status);
        return t;
    }

    //==============================================================================
    void setUpPitch()
    {
        pitch.setRange (-12.0, 12.0, 1.0);
        pitch.sideRoom = 34;

        for (int i = -12; i <= 12; ++i)
            pitch.marks.push_back (i);

        pitch.textFromValueFunction = [] (double v) { return LoopText::semitones (juce::roundToInt (v)); };
        pitch.valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-.0123456789").getDoubleValue(); };
        pitch.setTooltip ("Pitch in semitones; click the number to type, double-click for 0");

        // With gestures, here and below, so MIDI Learn picks these up
        pitch.onDragStart = [this] { node.getPitchParameter().beginChangeGesture(); };
        pitch.onDragEnd = [this] { node.getPitchParameter().endChangeGesture(); };
        pitch.onValueChange = [this] { setPitch(); };
        MidiLearnable::mark (pitch);
        addAndMakeVisible (pitch);

        for (auto [button, step] : { std::pair { &pitchDown, -1 }, std::pair { &pitchUp, 1 } })
        {
            button->setTooltip (step < 0 ? "Down a semitone" : "Up a semitone");
            button->setRepeatSpeed (450, 110);
            button->onClick = [this, by = step] { pitch.setValue (pitch.getValue() + by, juce::sendNotificationSync); };
            addAndMakeVisible (*button);
        }

        cents.fontSize = 13.0f;
        cents.setRange (-50.0, 50.0, 1.0);
        cents.marks = { -50.0, -25.0, 0.0, 25.0, 50.0 };
        cents.textFromValueFunction = [] (double v) { const auto c = juce::roundToInt (v); return (c > 0 ? "+" : "") + juce::String (c) + " ct"; };
        cents.valueFromTextFunction = pitch.valueFromTextFunction;
        cents.setTooltip ("Fine tuning in cents; double-click for 0");
        cents.onValueChange = [this] { setPitch(); };
        addAndMakeVisible (cents);

        target.onChange = [this] { setTarget(); };
        addAndMakeVisible (target);
    }

    void setPitch()
    {
        node.setSlotPitch (node.getControlSlot(), juce::roundToInt (pitch.getValue()), (float) cents.getValue());
    }

    // The menu's items: this loop as it was recorded, then the notes or keys to match
    enum { noMatch = 1, firstTarget = 10 };

    void showTargets (const LoopPlayerNode::Slot& slot)
    {
        const bool drums = Loops::isDrumKind ((Loops::Kind) slot.loop.kind);

        if (drums != showingDrums || target.getNumItems() == 0)
        {
            showingDrums = drums;
            target.clear (juce::dontSendNotification);
            target.addItem ("Original", noMatch);
            target.addSeparator();

            for (int i = 0; i < 12; ++i)
                target.addItem (LoopText::noteNames[i], drums ? firstTarget + i : firstTarget + i * 2);

            for (int i = 0; i < 12 && ! drums; ++i)
                target.addItem (juce::String (LoopText::noteNames[i]) + "m", firstTarget + 1 + i * 2);
        }

        const auto chosen = drums ? node.getKickTarget() : node.getSongKeyRoot() < 0 ? -1 : node.getSongKeyRoot() * 2 + (node.isSongKeyMinor() ? 1 : 0);
        const bool known = slot.loop.isEmpty() || (drums ? slot.loop.kickNote > 0 : slot.loop.keyRoot >= 0);
        target.setSelectedId (known && slot.follow && chosen >= 0 ? firstTarget + chosen : noMatch, juce::dontSendNotification);
        target.setEnabled (known);
        target.setTooltip (! known ? (drums ? "This loop's kick has no known note" : "This loop's key isn't known")
                                   : drums ? "The note to tune kicks to, for every loop not on Original"
                                           : "The song's key, for every loop not on Original");
    }

    void setTarget()
    {
        const auto id = target.getSelectedId();
        const auto slot = node.getControlSlot();

        if (id == noMatch)
        {
            node.setSlotFollow (slot, false);
            return;
        }

        if (id < firstTarget)
            return;

        const auto chosen = id - firstTarget;
        node.setSlotFollow (slot, true);

        if (showingDrums)
            node.setKickTarget (chosen);
        else
            node.setSongKey (chosen / 2, chosen % 2 == 1);

        update();
    }

    //==============================================================================
    void setUpTempo()
    {
        syncButton.setButtonText ("Sync");
        freeButton.setButtonText ("Free");
        freeButton.setTooltip ("Play at any speed, whatever the Transport's tempo");
        syncButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        freeButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
        syncButton.onClick = [this] { setSync (true); };
        freeButton.onClick = [this] { setSync (false); };

        for (auto* b : { &syncButton, &freeButton })
        {
            MidiLearnable::mark (*b);
            addAndMakeVisible (*b);
        }

        if (auto* graph = getCurrentPluginGraph())
        {
            transport = std::make_unique<CurveControls::TransportStrip> (*graph, [] { return getCurrentMidiEngine(); });
            addChildComponent (*transport);
        }

        speed.setRestingValue (1.0);
        speed.setRange (LoopPlayerNode::slowest, LoopPlayerNode::fastest, 0.001);
        speed.setSkewFactorFromMidPoint (1.0);
        speed.marks = { 0.5, 0.625, 0.75, 0.875, 1.0, 1.25, 1.5, 1.75, 2.0 };
        speed.textFromValueFunction = [this] (double v)
        {
            const auto share = juce::String (juce::roundToInt (v * 100.0)) + "%";
            const auto& loop = node.getSlot (node.getControlSlot()).loop;
            return loop.tempo > 0.0 ? LoopText::tempo (loop.tempo * v) + " BPM" + LoopText::dot + share : share;
        };

        // A tempo, if the loop's own is known; or a percentage, with its sign, or if it isn't
        speed.valueFromTextFunction = [this] (const juce::String& t)
        {
            const auto number = t.retainCharacters ("0123456789.").getDoubleValue();
            const auto own = node.getSlot (node.getControlSlot()).loop.tempo;
            const bool isPercent = own <= 0.0 || (t.containsChar ('%') && ! t.containsIgnoreCase ("bpm"));

            if (t.containsIgnoreCase ("bpm"))
                return own > 0.0 ? t.upToFirstOccurrenceOf ("bpm", false, true).retainCharacters ("0123456789.").getDoubleValue() / own : 1.0;

            return number <= 0.0 ? speed.getValue() : isPercent ? number / 100.0 : number / own;
        };
        speed.setTooltip ("Speed, at the same pitch; double-click for the original");
        speed.onDragStart = [this] { node.getSpeedParameter().beginChangeGesture(); };
        speed.onDragEnd = [this] { node.getSpeedParameter().endChangeGesture(); };
        speed.onValueChange = [this] { node.setSlotSpeed (node.getControlSlot(), (float) speed.getValue()); };
        MidiLearnable::mark (speed);
        addChildComponent (speed);

        const char* names[] { "\xc2\xbd\xc3\x97", "1\xc3\x97", "2\xc3\x97" };
        const float values[] { 0.5f, 1.0f, 2.0f };

        for (size_t i = 0; i < timeButtons.size(); ++i)
        {
            auto& b = timeButtons[i];
            b.setButtonText (juce::String::fromUTF8 (names[i]));
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < timeButtons.size() ? juce::Button::ConnectedOnRight : 0));
            b.onClick = [this, value = values[i]] { setTime (value); };
            MidiLearnable::mark (b);
            addAndMakeVisible (b);
        }
    }

    void setSync (bool shouldSync)
    {
        const auto index = node.getControlSlot();
        const auto& loop = node.getSlot (index).loop;

        if (shouldSync && ! loop.isEmpty() && loop.tempo <= 0.0)
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("How long is this loop?");
            addLengths (menu, true);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (syncButton).withDeletionCheck (*this));
            return;
        }

        auto& p = node.getSyncParameter();
        p.beginChangeGesture();
        node.setSlotSync (index, shouldSync);
        p.endChangeGesture();
        update();
    }

    void setTime (float value)
    {
        const auto index = node.getControlSlot();
        const auto& slot = node.getSlot (index);
        const bool synced = slot.sync && (slot.loop.isEmpty() || slot.loop.tempo > 0.0);
        auto& p = synced ? node.getTimeParameter() : node.getSpeedParameter();
        p.beginChangeGesture();

        if (synced)
            node.setSlotTime (index, value);
        else
            node.setSlotSpeed (index, value);

        p.endChangeGesture();
        update();
    }

    // The loop's length, set in the library, which gives its tempo; and synced once it has one
    void addLengths (juce::PopupMenu& menu, bool thenSync)
    {
        const auto loop = node.getSlot (node.getControlSlot()).loop;
        const auto* entry = findEntry != nullptr ? findEntry (loop) : nullptr;

        if (entry == nullptr)
            return;

        const auto now = loop.tempo > 0.0 ? entry->info.seconds * loop.tempo / 60.0 / juce::jmax (1, loop.beatsPerBar) : 0.0;
        addLoopLengths (menu, entry->info.seconds, loop.beatsPerBar, now, [this, loop, thenSync] (int bars)
        {
            library.setBars (juce::File (loop.root), loop.path.toStdString(), bars);

            if (const auto index = node.getControlSlot(); thenSync && node.getSlot (index).loop == loop)
                node.setSlotSync (index, true);
        });
    }

    void showMenu()
    {
        if (! node.getSlot (node.getControlSlot()).loop.isEmpty())
            makeMenu().showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    juce::PopupMenu makeMenu()
    {
        const auto index = node.getControlSlot();
        const auto& slot = node.getSlot (index);
        const auto* entry = findEntry != nullptr ? findEntry (slot.loop) : nullptr;
        const bool oneShot = entry != nullptr && entry->info.role.value == Loops::Role::oneShot;

        juce::PopupMenu menu, lengths, snapping;
        const auto file = slot.loop.getFile();
        wave.addSnapChoices (snapping);
        addLengths (lengths, false);
        menu.addItem ("Play the Whole Loop", ! slot.isWhole(), false, [this, index] { node.setSlotRange (index, 0.0, 1.0); });

        // With no tempo there are no beats to snap to, until it's told its length; a single sound has neither
        if (slot.loop.tempo > 0.0)
            menu.addSubMenu ("Snap To", snapping);

        if (! oneShot && lengths.getNumItems() > 0)
            menu.addSubMenu (slot.loop.tempo > 0.0 ? "Length" : "Set Length to Snap", lengths);

        menu.addSeparator();
        menu.addItem ("Show in Finder", file.existsAsFile(), false, [file] { file.revealToUser(); });
        return menu;
    }

    LoopPlayerNode& node;
    Loops::LoopLibrary& library;
    PlayButton playButton;
    StopButton stopButton;
    LoopWaveView wave;
    juce::ComboBox launch, target;
    juce::Slider volume;
    juce::Label launchLabel, volumeLabel;
    LoopValueBar pitch, cents, speed;
    LoopStepButton pitchDown { false }, pitchUp { true };
    juce::TextButton syncButton, freeButton;
    std::array<juce::TextButton, 3> timeButtons;
    std::unique_ptr<CurveControls::TransportStrip> transport;
    juce::Rectangle<int> nameArea, pitchCaption, targetCaption, tempoCaption;
    Texts texts;
    juce::int64 shownTexts = 0;
    bool showingDrums = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopDeck)
};
