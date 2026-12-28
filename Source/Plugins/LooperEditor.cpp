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


#include "LooperNode.h"
#include "DrawnState.h"
#include "Faceplate.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "../UI/ZoomableEditor.h"

namespace
{
    using State = LooperNode::State;

    juce::Colour getStateColour (State s)
    {
        switch (s)
        {
            case State::waiting:
            case State::countIn:
            case State::recording:   return Curve::Colours::danger;
            case State::playing:     return Curve::Colours::success;
            case State::overdubbing: return Curve::Colours::warning;
            case State::stopped:     return Curve::Colours::link;
            case State::empty:       break;
        }

        return Curve::Colours::dimText;
    }

    const juce::String dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    const juce::Colour accentColour = Curve::Colours::accent;
}

//==============================================================================
/*  The looper's window, as a looper pedal: on its panel, a screen with what it's doing and the
    loop, with where it's playing; knobs for its level and how long layers last, and Reverse and
    Half Speed; then its footswitches: the main one, labelled with what it does next, its light
    in the colour of what it's doing, then Play Once, Stop, Undo, Clear and its own bypass.
    The options are below the panel. An audio file dropped on it is loaded as the loop. Made smaller, e.g. in a stage layout, it keeps the
    footswitches and the screen, then the knobs, and leaves out the options.
*/
class LooperEditor final : public juce::AudioProcessorEditor,
                           public Curve::ZoomableEditor,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit LooperEditor (LooperNode& n) : AudioProcessorEditor (n), looper (n)
    {
        // Through the parameters, with a gesture, so MIDI Learn picks them up when they're clicked
        const auto press = [] (InternalParameter& p)
        {
            return [&p]
            {
                p.beginChangeGesture();
                p.setValueNotifyingHost (1.0f);
                p.endChangeGesture();
            };
        };

        const auto setUp = [&] (Curve::BypassSwitch& b, InternalParameter& p, const char* caption, const char* tip)
        {
            b.setMomentary (caption);
            b.setTooltip (tip);
            MidiLearnable::mark (b);
            b.onClick = press (p);
            addAndMakeVisible (b);
        };

        setUp (mainSwitch,  looper.getLoopParameter(),     "Record", "Record, play or overdub, as its name says");
        setUp (onceSwitch,  looper.getPlayOnceParameter(), "Play Once", "Play the loop once, then stop. Press again to start it over");
        setUp (stopSwitch,  looper.getStopParameter(),     "Stop", "Stop the loop. While recording, close it and play");
        setUp (undoSwitch,  looper.getUndoParameter(),     "Undo", "Undo or redo the last overdub");
        setUp (clearSwitch, looper.getClearParameter(),    "Clear", "Clears the loop");

        bypassSwitch.setLedColour (accentColour);
        bypassSwitch.setTooltip ("Turn the Looper on or off. Off keeps the loop and passes the input through");
        addAndMakeVisible (bypassSwitch);

        // The knobs, as a pedal's
        const auto setUpKnob = [this] (juce::Slider& s, juce::Label& l, const char* text, double defaultValue, const char* tip)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
            s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            s.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
            s.setColour (juce::Slider::thumbColourId, accentColour.brighter (0.3f));
            s.setDoubleClickReturnValue (true, defaultValue);
            s.setLookAndFeel (&knobLook);
            s.setTooltip (tip);
            addAndMakeVisible (s);

            l.setText (text, juce::dontSendNotification);
            l.setFont (juce::FontOptions (11.0f));
            l.setJustificationType (juce::Justification::centred);
            l.setColour (juce::Label::textColourId, Curve::Colours::dimText);
            addAndMakeVisible (l);
        };

        setUpKnob (levelSlider, levelLabel, "Loop Volume", 1.0, "How loud the loop plays");
        setUpKnob (feedbackSlider, feedbackLabel, "Older Layers", 1.0,
                   "How much of the earlier layers each overdub keeps");
        levelBinding = std::make_unique<InternalSliderBinding> (looper.getLevelParameter(), levelSlider);
        feedbackBinding = std::make_unique<InternalSliderBinding> (looper.getFeedbackParameter(), feedbackSlider);

        reverseButton.setButtonText ("Reverse");
        reverseButton.setTooltip ("Play the loop in reverse");
        halfSpeedButton.setButtonText ("Half Speed");
        halfSpeedButton.setTooltip ("Play the loop at half speed, an octave lower");
        reverseBinding = std::make_unique<InternalButtonBinding> (looper.getReverseParameter(), reverseButton);
        halfSpeedBinding = std::make_unique<InternalButtonBinding> (looper.getHalfSpeedParameter(), halfSpeedButton);
        bypassBinding = std::make_unique<InternalButtonBinding> (looper.getBypassParam(), bypassSwitch);

        // The options, below the panel
        startLabel.setText ("Start", juce::dontSendNotification);
        startLabel.setFont (juce::FontOptions (13.0f));
        startLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        startLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (startLabel);

        startBox.addItemList ({ "Immediately", "After a 1-Bar Count-in", "When Sound Starts" }, 1);
        startBox.setSelectedItemIndex ((int) looper.getStart(), juce::dontSendNotification);
        startBox.setTooltip ("How the first recording starts");
        startBox.onChange = [this] { looper.setStart ((LooperNode::Start) startBox.getSelectedItemIndex()); update(); };
        addAndMakeVisible (startBox);

        syncButton.setButtonText ("Sync to Tempo");
        syncButton.setTooltip ("Round the first loop to whole bars");
        syncButton.setToggleState (looper.isSyncedToTempo(), juce::dontSendNotification);
        syncButton.onClick = [this] { looper.setSyncedToTempo (syncButton.getToggleState()); };

        fadeButton.setButtonText ("Fade Out on Stop");
        fadeButton.setTooltip ("Fade out over 3 seconds. Press Stop again to stop at once");
        fadeButton.setToggleState (looper.isFadingOnStop(), juce::dontSendNotification);
        fadeButton.onClick = [this] { looper.setFadingOnStop (fadeButton.getToggleState()); };

        for (auto* b : { &syncButton, &fadeButton })
            b->setClickingTogglesState (true);

        for (auto* b : { &syncButton, &fadeButton, &reverseButton, &halfSpeedButton })
            addAndMakeVisible (b);

        saveButton.setButtonText ("Save as File...");
        saveButton.setTooltip ("Save the loop as a WAV file. Loops aren't saved with presets");
        saveButton.onClick = [this] { save(); };
        addAndMakeVisible (saveButton);

        loadButton.setButtonText ("Load File...");
        loadButton.setTooltip ("Replace the loop with an audio file. You can also drop one here");
        loadButton.onClick = [this] { chooseFileToLoad(); };
        addAndMakeVisible (loadButton);

        shownUndoCount = looper.getUndoCount();

        setResizable (true, false);
        setResizeLimits (300, 150, 1600, 1100);
        setSize (getZoomSize().x, getZoomSize().y);
        startTimerHz (30);
        update();
    }

    ~LooperEditor() override
    {
        stopTimer();
        levelBinding.reset();
        feedbackBinding.reset();
        reverseBinding.reset();
        halfSpeedBinding.reset();
        bypassBinding.reset();

        for (auto* s : { &levelSlider, &feedbackSlider })
            s->setLookAndFeel (nullptr);

        looper.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);
        Curve::Faceplate::drawPanel (g, panelArea.toFloat(), Curve::Faceplate::panelColour (accentColour));
        Curve::Faceplate::drawWell (g, screenArea.toFloat());

        // A file over it, to be dropped
        if (dropHover)
        {
            g.setColour (accentColour);
            g.drawRoundedRectangle (screenArea.toFloat().reduced (1.5f), 5.0f, 2.0f);
        }

        const auto s = looper.getState();
        const bool off = looper.isLooperBypassed();
        const auto colour = off ? Curve::Colours::dimText : getStateColour (s);
        const auto pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);

        // What it's doing, and the loop's length, at the top of the screen
        {
            auto info = statusArea;
            const bool twoLines = info.getHeight() >= 38;

            // Recording, said as a recorder does, top right: the first take, or an overdub
            if (! off && (s == State::recording || s == State::overdubbing))
            {
                auto badge = info.removeFromRight (52).removeFromTop (twoLines ? info.getHeight() / 2 : info.getHeight()).toFloat();
                const auto dotSize = 9.0f;
                g.setColour (Curve::Colours::danger.withAlpha (0.45f + 0.55f * pulse));
                g.fillEllipse (badge.removeFromLeft (dotSize + 4.0f).withSizeKeepingCentre (dotSize, dotSize));
                g.setColour (Curve::Colours::danger);
                g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                g.drawText ("REC", badge.reduced (2.0f, 0.0f), juce::Justification::centredLeft);
            }

            g.setColour (s == State::empty && ! off ? Curve::Colours::text : colour);
            g.setFont (juce::FontOptions (twoLines ? 17.0f : 15.0f, juce::Font::bold));

            if (twoLines)
            {
                g.drawText (getTitle(), info.removeFromTop (info.getHeight() / 2), juce::Justification::bottomLeft, true);
                g.setColour (Curve::Colours::dimText);
                g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
                g.drawText (getDetail(), info.withTrimmedTop (3), juce::Justification::topLeft, true);
            }
            else
            {
                const auto title = getTitle();
                const auto font = juce::FontOptions (15.0f, juce::Font::bold);
                const auto titleWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, title)) + 12;
                g.drawText (title, info.removeFromLeft (titleWidth), juce::Justification::centredLeft, true);
                g.setColour (Curve::Colours::dimText);
                g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
                g.drawText (getDetail(), info, juce::Justification::centredLeft, true);
            }
        }

        if (waveArea.getHeight() < 12)
            return;

        // The loop, with where it's playing
        const auto inner = waveArea.toFloat();
        const auto length = looper.getLoopLength();

        // Overdubbing: what it's recorded over so far this time, behind the loop
        if (! off && s == State::overdubbing && length > 0 && dubTravel > 0)
        {
            g.setColour (Curve::Colours::warning.withAlpha (0.16f));
            const auto toX = [&] (double sample) { return inner.getX() + inner.getWidth() * (float) (sample / length); };
            const auto travel = juce::jmin ((double) length, dubTravel);
            const bool backwards = looper.getReverseParameter().isOn();
            auto from = backwards ? dubStart - travel : dubStart;

            if (from < 0.0)
                from += length;

            const auto to = from + travel;
            const auto fillSpan = [&] (double a, double b) { g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (a), inner.getY(), toX (b), inner.getBottom())); };
            fillSpan (from, juce::jmin (to, (double) length));

            if (to > length)
                fillSpan (0.0, to - length);
        }

        if (! overview.empty())
        {
            const auto mid = inner.getCentreY();
            const auto w = inner.getWidth() / (float) overview.size();
            g.setColour (colour.withAlpha (off ? 0.35f : 0.8f));

            for (size_t i = 0; i < overview.size(); ++i)
                if (overview[i] > 0.0f)
                {
                    const auto h = juce::jmax (1.0f, overview[i] * inner.getHeight() * 0.5f);
                    g.fillRoundedRectangle (inner.getX() + (float) i * w, mid - h, juce::jmax (1.0f, w - 1.0f), h * 2.0f, 0.75f);
                }
        }

        if (length > 0 && s != State::recording && ! off)
        {
            // The playhead; overdubbing, it's the recording head, wider and in the overdub's colour
            const auto x = inner.getX() + inner.getWidth() * (float) looper.getPosition() / (float) length;
            const bool dubbing = s == State::overdubbing;
            const auto headWidth = dubbing ? 3.0f : 2.0f;
            g.setColour (dubbing ? Curve::Colours::warning : juce::Colours::white.withAlpha (s == State::stopped ? 0.4f : 1.0f));
            g.fillRoundedRectangle (x - headWidth * 0.5f, inner.getY() - 2.0f, headWidth, inner.getHeight() + 4.0f, 1.0f);
        }

        // A word in the middle of the screen, when there's no loop to show, or something changed
        // that the loop doesn't show
        juce::String message;
        bool big = false;

        if (dropHover)
            message = "Drop to load it as the loop";
        else if (s == State::countIn && ! off)
        {
            message = juce::String (looper.getCountInBeat());
            big = true;
        }
        else if (flashUntil > juce::Time::getMillisecondCounter())
            message = flash;
        else if (off)
            message = length > 0 ? "The loop is kept" : "";
        else if (s == State::waiting)
            message = "Play to begin recording";
        else if (s == State::empty)
            message = "Press Record to record a loop, or drop an audio file here";

        if (message.isNotEmpty() && waveArea.getHeight() >= 24)
        {
            const auto font = big ? juce::FontOptions (juce::jmin (40.0f, inner.getHeight() * 0.8f), juce::Font::bold) : juce::FontOptions (13.0f);
            const auto textWidth = juce::GlyphArrangement::getStringWidth (font, message) + 24.0f;
            const auto pill = inner.withSizeKeepingCentre (juce::jmin (inner.getWidth(), textWidth), big ? inner.getHeight() : 24.0f);

            // Over the loop, on a backing so it reads
            if (! big && (! overview.empty() || length > 0))
            {
                g.setColour (juce::Colour (0xff131418).withAlpha (0.85f));
                g.fillRoundedRectangle (pill, 12.0f);
            }

            g.setColour (big ? Curve::Colours::danger : Curve::Colours::dimText.brighter (0.2f));
            g.setFont (font);
            g.drawText (message, pill, juce::Justification::centred, true);
        }
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 540, fullHeight + 14 }; }

    void resized() override
    {
        const auto width = getWidth(), height = getHeight();

        // What fits: the footswitches and the screen always; then the knobs; then the options
        const bool small = width < fullWidth || height < fullHeight;
        const bool showsOptions = ! small;
        const auto m = small ? 6 : margin;
        const auto pad = small ? 8 : panelPadding;
        panelArea = juce::Rectangle<int>::leftTopRightBottom (m, m, width - m, showsOptions ? height - belowPanel : height - m);
        auto r = panelArea.reduced (pad);

        // Room for the screen, with the loop at its smallest, the knobs and the footswitches
        const bool showsKnobs = width >= minKnobsWidth
                                 && r.getHeight() >= 12 + statusHeight + 8 + minWaveHeight + gap + knobsHeight + gap + minSwitchHeight;

        for (auto* c : std::initializer_list<juce::Component*> { &startLabel, &startBox, &syncButton, &fadeButton, &saveButton, &loadButton })
            c->setVisible (showsOptions);

        for (auto* c : std::initializer_list<juce::Component*> { &levelSlider, &feedbackSlider, &levelLabel, &feedbackLabel,
                                                                &reverseButton, &halfSpeedButton })
            c->setVisible (showsKnobs);

        // From the bottom: the footswitches, as tall as they're made to be, less if it's small
        const auto spare = r.getHeight() - minStatusHeight - gap - (showsKnobs ? knobsHeight + gap : 0);
        const auto switchHeight = juce::jlimit (juce::jmin (minSwitchHeight, r.getHeight()), switchesHeight, spare - minWaveHeight - gap);
        layOutSwitches (r.removeFromBottom (switchHeight));
        r.removeFromBottom (gap);

        if (showsKnobs)
        {
            layOutKnobs (r.removeFromBottom (knobsHeight));
            r.removeFromBottom (gap);
        }

        // The screen takes the rest: what it's doing on top, then the loop, if there's room
        screenArea = r;
        auto screen = r.reduced (10, 6);
        // In a short one, what it's doing goes on one line, to leave room for the loop
        const auto roomForStatus = screen.getHeight() - 4 - minWaveHeight / 2;
        const bool showsWave = roomForStatus >= minStatusHeight;
        statusArea = screen.removeFromTop (! showsWave ? screen.getHeight() : roomForStatus >= statusHeight ? statusHeight : minStatusHeight);
        waveArea = showsWave ? screen.withTrimmedTop (4).withTrimmedBottom (4) : juce::Rectangle<int>();

        if (showsOptions)
        {
            auto below = juce::Rectangle<int> (margin + 6, panelArea.getBottom() + 10, width - 2 * margin - 12, belowPanel - 10 - 10);
            // The loop's file, in and out, at the right
            auto first = below.removeFromTop (28);
            loadButton.setBounds (first.removeFromRight (120));
            startLabel.setBounds (first.removeFromLeft (42));
            first.removeFromLeft (8);
            startBox.setBounds (first.removeFromLeft (juce::jmin (210, first.getWidth() - 8)));

            below.removeFromTop (6);
            auto second = below.removeFromTop (28);
            saveButton.setBounds (second.removeFromRight (120));
            second.removeFromLeft (50);
            syncButton.setBounds (second.removeFromLeft (140));
            fadeButton.setBounds (second.removeFromLeft (juce::jmin (160, second.getWidth())));
        }
    }

private:
    static constexpr int margin = 8, panelPadding = 10, gap = 8;
    static constexpr int statusHeight = 44, minStatusHeight = 24, minWaveHeight = 40;
    static constexpr int knobsHeight = Curve::Faceplate::Layout::labelHeight + 70, minKnobsWidth = 380;
    static constexpr int switchesHeight = 104, minSwitchHeight = 64;
    static constexpr int belowPanel = 10 + 28 + 6 + 28 + 10;
    static constexpr int fullWidth = 480;
    static constexpr int fullHeight = margin + 2 * panelPadding + 12 + statusHeight + 8 + 70 + gap + knobsHeight + gap + switchesHeight + belowPanel;

    void layOutSwitches (juce::Rectangle<int> row)
    {
        // The looper's five, evenly spaced, then its bypass a little apart, as on a pedal
        const auto apart = juce::jmin (16, row.getWidth() / 30);
        const auto slot = (row.getWidth() - apart) / 6;
        const auto width = juce::jmin (slot, 86);
        int i = 0;

        for (auto* sw : { &mainSwitch, &onceSwitch, &stopSwitch, &undoSwitch, &clearSwitch, &bypassSwitch })
        {
            const auto x = row.getX() + i * slot + (i == 5 ? apart : 0);
            sw->setBounds (juce::Rectangle<int> (x, row.getY(), slot, row.getHeight()).withSizeKeepingCentre (width, row.getHeight()));
            ++i;
        }
    }

    void layOutKnobs (juce::Rectangle<int> row)
    {
        using namespace Curve::Faceplate;
        constexpr int slotWidth = 92;
        Layout::placeKnob (levelSlider, levelLabel, row.getX(), row.getY(), slotWidth, row.getHeight() - Layout::labelHeight);
        Layout::placeKnob (feedbackSlider, feedbackLabel, row.getX() + slotWidth, row.getY(), slotWidth, row.getHeight() - Layout::labelHeight);

        // Reverse and Half Speed, played with as the knobs are, to their right
        auto toggles = row.withTrimmedLeft (2 * slotWidth + 16).withSizeKeepingCentre (juce::jmin (140, row.getWidth() - 2 * slotWidth - 16), 56);
        reverseButton.setBounds (toggles.removeFromTop (26));
        toggles.removeFromTop (4);
        halfSpeedButton.setBounds (toggles.removeFromTop (26));
    }

    juce::String getTitle() const
    {
        if (looper.isLooperBypassed())
            return "Bypassed";

        switch (looper.getState())
        {
            case State::empty:       return "Ready to loop";
            case State::waiting:     return "Waiting for sound";
            case State::countIn:     return "Counting in";
            case State::recording:   return "Recording";
            case State::playing:     return looper.isFadingOut() && looper.isFadingOnStop() ? "Fading out"
                                          : looper.isPlayingOnce() ? "Playing once" : "Playing";
            case State::overdubbing: return "Overdubbing";
            case State::stopped:     return "Stopped";
        }

        return {};
    }

    juce::String getDetail() const
    {
        const auto s = looper.getState();
        const auto rate = looper.getLooperSampleRate();
        auto tempo = juce::String (juce::roundToInt (looper.getTempo())) + " BPM";

        if (looper.getTimeSignature() != "4/4")
            tempo << ", " << looper.getTimeSignature();

        if (looper.isLooperBypassed())
            return looper.getLoopLength() > 0 ? "Switch it on to play the loop" : "Switch it on to record";

        if (s == State::empty || s == State::waiting || s == State::countIn)
        {
            // Only the tempo, when it matters, and how to stop waiting
            juce::String detail = s == State::empty ? juce::String() : juce::String ("Press Cancel to stop waiting");

            if (looper.isSyncedToTempo() || s == State::countIn)
                detail << (detail.isEmpty() ? juce::String() : juce::String (dot)) << tempo;

            return detail;
        }

        // As long as it takes: recorded at half speed, a sample of the loop is two of time, and
        // played at half speed, each is played twice
        const bool halfRecorded = looper.isRecordedAtHalfSpeed();
        const bool halfPlayed = looper.getHalfSpeedParameter().isOn();
        const auto length = s == State::recording ? looper.getRecordedLength() : looper.getLoopLength();
        const auto perSample = s == State::recording ? (halfRecorded ? 2.0 : 1.0) : (halfPlayed ? 2.0 : 1.0);
        juce::String detail = juce::String ((double) length * perSample / rate, 1) + " s";

        // Whole bars at the tempo only when it plays at the speed it was recorded
        if (looper.getBars() > 0 && (s == State::recording || halfRecorded == halfPlayed))
            detail << dot << looper.getBars() << (looper.getBars() == 1 ? " bar at " : " bars at ") << tempo;

        if (looper.getLayers() > 0)
            detail << dot << looper.getLayers() << (looper.getLayers() == 1 ? " layer" : " layers");

        if (looper.getReverseParameter().isOn())   detail << dot << "Reverse";
        if (halfPlayed)                            detail << dot << "Half Speed";

        return detail;
    }

    /*  Scales the loop to its loudest part, so a quiet one, e.g. a guitar's at -20 dBFS, is seen
        being recorded, however small the window. Only so far, so noise alone still looks like silence.
    */
    void scaleOverview (bool recording)
    {
        auto peak = overview.empty() ? 0.0f : *std::max_element (overview.begin(), overview.end());

        // While recording, the scale only ever goes down: the columns' peaks vary a little as they
        // come to stand for more time, which would make it all shiver
        peak = recordingPeak = recording ? juce::jmax (peak, recordingPeak) : peak;

        constexpr float tallest = 0.9f, quietest = 0.03f;   // about -30 dBFS

        if (peak < tallest)
            for (auto& column : overview)
                column *= tallest / juce::jmax (peak, quietest);
    }

    void timerCallback() override
    {
        const auto s = looper.getState();
        const auto length = looper.getLoopLength();
        const auto now = juce::Time::getMillisecondCounter();

        // Not while the layout leaves the loop out, in a small window
        if (waveArea.getHeight() >= 12)
            looper.getOverview (overview, juce::jmax (1, waveArea.getWidth() / 3));
        else
            overview.clear();

        scaleOverview (s == State::recording);

        // Overdubbing: how far it's gone round since it started, to show what it's recorded over
        if (s == State::overdubbing && length > 0)
        {
            const auto position = looper.getPosition();

            if (! wasDubbing)
            {
                dubStart = position;
                dubTravel = 0.0;
            }
            else
            {
                auto moved = looper.getReverseParameter().isOn() ? lastPosition - position : position - lastPosition;

                if (moved < 0)
                    moved += length;

                dubTravel = juce::jmin ((double) length, dubTravel + moved);
            }

            lastPosition = position;
        }

        wasDubbing = s == State::overdubbing;

        // Undone or redone: said for a moment, as the loop may not look any different
        if (const auto count = looper.getUndoCount(); count != shownUndoCount)
        {
            shownUndoCount = count;
            flash = looper.canRedo() ? "Last overdub undone: Redo puts it back" : "Overdub put back: Undo takes it out again";
            flashUntil = now + 2500;
        }

        update();

        // Each part only when what it shows has changed, e.g. only the loop as it plays
        const bool off = looper.isLooperBypassed();
        const bool recording = ! off && (s == State::recording || s == State::overdubbing);

        statusDrawn.add ((int) s);
        statusDrawn.add (off);
        statusDrawn.add (recording ? (int) (now / 16) : 0);   // the REC light pulses
        statusDrawn.add ((long long) (getTitle() + "\n" + getDetail()).hashCode64());

        if (statusDrawn.changed())
            repaint (statusArea);

        waveDrawn.add ((int) s);
        waveDrawn.add (off);
        waveDrawn.add (dropHover);
        waveDrawn.add (s == State::countIn ? looper.getCountInBeat() : 0);
        waveDrawn.add (flashUntil > now);
        waveDrawn.add ((long long) flash.hashCode64());

        for (const auto peak : overview)
            waveDrawn.add ((double) peak, 0.002);

        waveDrawn.add (length > 0 ? (double) looper.getPosition() / (double) length * waveArea.getWidth() : -1.0, 0.25);
        waveDrawn.add (s == State::overdubbing && length > 0 ? dubTravel / length * waveArea.getWidth() : 0.0, 0.5);

        if (waveDrawn.changed())
            repaint (waveArea.expanded (2, 3));
    }

    void update()
    {
        const auto s = looper.getState();
        const bool hasLoop = looper.getLoopLength() > 0;
        const bool off = looper.isLooperBypassed();
        const auto start = looper.getStart();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;

        // The main footswitch: named for what it does next, its light in the colour of what the loop's
        // doing, blinking while it waits to record
        juce::String caption;
        bool lit = true;

        switch (s)
        {
            case State::empty:       caption = "Record";  lit = false; break;
            case State::waiting:
            case State::countIn:     caption = "Cancel";  lit = blink; break;
            case State::recording:   caption = "Play";    break;
            case State::playing:     caption = "Overdub"; break;
            case State::overdubbing: caption = "Play";    break;
            case State::stopped:     caption = "Play";    lit = false; break;
        }

        mainSwitch.setMomentary (caption);
        mainSwitch.setLedColour (getStateColour (s));
        mainSwitch.setToggleState (lit && ! off, juce::dontSendNotification);
        mainSwitch.setTooltip (getMainTip (s, start));

        // Play Once lit while it plays once; Stop, while fading out, stops at once
        onceSwitch.setLedColour (Curve::Colours::success);
        onceSwitch.setToggleState (! off && s == State::playing && looper.isPlayingOnce(), juce::dontSendNotification);
        stopSwitch.setMomentary (s == State::playing && looper.isFadingOut() ? "Stop Now" : "Stop");
        undoSwitch.setMomentary (looper.canRedo() ? "Redo" : "Undo");

        // Off, the footswitches do nothing, so they look it
        setUsable (mainSwitch, ! off);
        setUsable (stopSwitch, ! off && (s == State::playing || s == State::overdubbing || s == State::recording));
        setUsable (onceSwitch, ! off && (s == State::recording || (hasLoop && (s == State::playing || s == State::overdubbing || s == State::stopped))));
        setUsable (undoSwitch, ! off && (looper.canUndo() || looper.canRedo() || s == State::overdubbing));
        setUsable (clearSwitch, ! off && s != State::empty);

        saveButton.setEnabled (hasLoop);
        loadButton.setEnabled (! off);
        startBox.setEnabled (s == State::empty);

        if (syncButton.getToggleState() != looper.isSyncedToTempo())
            syncButton.setToggleState (looper.isSyncedToTempo(), juce::dontSendNotification);

        if (fadeButton.getToggleState() != looper.isFadingOnStop())
            fadeButton.setToggleState (looper.isFadingOnStop(), juce::dontSendNotification);

        if (startBox.getSelectedItemIndex() != (int) start)
            startBox.setSelectedItemIndex ((int) start, juce::dontSendNotification);
    }

    static juce::String getMainTip (State s, LooperNode::Start start)
    {
        switch (s)
        {
            case State::empty:       return start == LooperNode::Start::countIn ? "Records the first loop, after a 1-bar count-in"
                                          : start == LooperNode::Start::onSound ? "Records the first loop when sound starts" : "Records the first loop";
            case State::waiting:
            case State::countIn:     return "Cancels the recording";
            case State::recording:   return "Closes the loop and plays it";
            case State::playing:     return "Overdubs: records over the loop as it plays";
            case State::overdubbing: return "Finishes the overdub, and plays on";
            case State::stopped:     return "Plays the loop from the start";
        }

        return {};
    }

    static void setUsable (juce::Component& c, bool usable)
    {
        if (c.isEnabled() != usable)
        {
            c.setEnabled (usable);
            c.setAlpha (usable ? 1.0f : 0.35f);
        }
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() == 1 && LooperNode::canLoad (juce::File (files[0]));
    }

    void fileDragEnter (const juce::StringArray&, int, int) override    { setDropHover (true); }
    void fileDragExit (const juce::StringArray&) override               { setDropHover (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        setDropHover (false);
        load (juce::File (files[0]));
    }

    void setDropHover (bool hovering)
    {
        if (dropHover != hovering)
        {
            dropHover = hovering;
            repaint (screenArea);
        }
    }

    void chooseFileToLoad()
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        chooser = std::make_unique<juce::FileChooser> ("Load Loop", CurveFolders::get (CurveFolders::Kind::recordings), formats.getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<LooperEditor> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safeThis != nullptr && fc.getResult() != juce::File())
                                      safeThis->load (fc.getResult());
                              });
    }

    // In place of the loop there, once that's agreed to: it can't be undone
    void load (const juce::File& file)
    {
        if (looper.isLooperBypassed())
        {
            showFlash ("Switch the Looper on to load a loop");
            return;
        }

        if (looper.getLoopLength() <= 0 && looper.getState() != State::recording)
        {
            loadNow (file);
            return;
        }

        auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Replace the Loop?",
                                                                    "Loading \"" + file.getFileName() + "\" replaces the loop that's there. "
                                                                    "Save it as a file first to keep it.",
                                                                    "Replace", "Cancel", this);
        juce::NativeMessageBox::showAsync (options, [safeThis = SafePointer<LooperEditor> (this), file] (int result)
        {
            // Replace: showAsync() numbers the buttons from 0, in order
            if (safeThis != nullptr && result == 0)
                safeThis->loadNow (file);
        });
    }

    void loadNow (const juce::File& file)
    {
        switch (looper.loadLoop (file))
        {
            case LooperNode::LoadResult::loaded:
                showFlash ("Loaded " + file.getFileNameWithoutExtension());
                break;

            case LooperNode::LoadResult::shortened:
                showFlash ("Loaded the first " + juce::String (LooperNode::maxSeconds) + " seconds of " + file.getFileNameWithoutExtension());
                break;

            case LooperNode::LoadResult::notReady:
                showFlash ("Switch the Looper on to load a loop");
                break;

            case LooperNode::LoadResult::unreadable:
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't Load the Loop",
                                                             "\"" + file.getFileName() + "\" couldn't be read as audio, or is too short to loop.");
                break;
        }
    }

    void showFlash (const juce::String& text)
    {
        flash = text;
        flashUntil = juce::Time::getMillisecondCounter() + 2500;
    }

    void save()
    {
        const auto suggested = CurveFolders::get (CurveFolders::Kind::recordings)
                                 .getChildFile ("Curve Loop " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S") + ".wav");

        chooser = std::make_unique<juce::FileChooser> ("Save Loop", suggested, "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = SafePointer<LooperEditor> (this)] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();

                                  if (safeThis == nullptr || file == juce::File())
                                      return;

                                  if (! safeThis->looper.saveLoop (file.withFileExtension (".wav")))
                                      juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't Save the Loop",
                                                                                   "Check that Curve can write to the folder, and that the disk has space.");
                              });
    }

    LooperNode& looper;
    Curve::Faceplate::KnobLook knobLook { Curve::Faceplate::KnobLook::Kind::pedal };   // before the sliders, so it outlives them
    Curve::BypassSwitch mainSwitch, onceSwitch, stopSwitch, undoSwitch, clearSwitch, bypassSwitch;
    juce::TextButton saveButton, loadButton;
    juce::Slider levelSlider, feedbackSlider;
    juce::Label levelLabel, feedbackLabel, startLabel;
    juce::ComboBox startBox;
    juce::ToggleButton syncButton, fadeButton, reverseButton, halfSpeedButton;
    std::unique_ptr<InternalSliderBinding> levelBinding, feedbackBinding;
    std::unique_ptr<InternalButtonBinding> reverseBinding, halfSpeedBinding, bypassBinding;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> panelArea, screenArea, statusArea, waveArea;
    std::vector<float> overview;
    float recordingPeak = 0.0f;   // the loudest so far, for the scale it's drawn at
    DrawnState statusDrawn, waveDrawn;

    // Overdubbing: where it started, and how far round it's gone since, in the loop's samples
    bool wasDubbing = false;
    int dubStart = 0, lastPosition = 0;
    double dubTravel = 0.0;

    int shownUndoCount = 0;
    bool dropHover = false;
    juce::String flash;
    juce::uint32 flashUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LooperEditor)
};

//==============================================================================
juce::AudioProcessorEditor* LooperNode::createEditor()
{
    return new LooperEditor (*this);
}
