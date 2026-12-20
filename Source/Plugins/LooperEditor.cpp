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
}

//==============================================================================
/*  The looper's window: a light for what it's doing, the loop with where it's playing, the main
    button, labelled with what it does next, Stop, Undo and Clear, and the options as a card.
    Made smaller than the options need, e.g. in a stage layout, it keeps only what's played with.
*/
class LooperEditor final : public juce::AudioProcessorEditor,
                           public Curve::ZoomableEditor,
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

        mainButton.onClick = press (looper.getLoopParameter());
        mainButton.setTooltip ("Record, play, overdub and play again, in turn (MIDI-learnable)");
        addAndMakeVisible (mainButton);

        const auto setUp = [&] (juce::TextButton& b, InternalParameter& p, const char* tip)
        {
            b.setTooltip (juce::String (tip) + " (MIDI-learnable)");
            b.onClick = press (p);
            addAndMakeVisible (b);
        };

        setUp (stopButton,  looper.getStopParameter(),  "Stop the loop. While recording, close the loop and play it. Press again while it fades out to stop at once");
        setUp (onceButton,  looper.getPlayOnceParameter(), "Play the loop once from the start, then stop. Press again as it plays to start it over");
        setUp (undoButton,  looper.getUndoParameter(),  "Undo or redo the last overdub");
        setUp (clearButton, looper.getClearParameter(), "Clear the loop");

        stopButton.setButtonText ("Stop");
        onceButton.setButtonText ("Once");
        clearButton.setButtonText ("Clear");

        // The options
        const auto setUpSlider = [this] (juce::Slider& s, juce::Label& l, const char* text, const char* tip)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
            s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            s.setTooltip (tip);
            addAndMakeVisible (s);
            setUpLabel (l, text);
        };

        setUpSlider (levelSlider, levelLabel, "Loop Volume", "Loop playback volume");
        setUpSlider (feedbackSlider, feedbackLabel, "Older Layers",
                     "How much of the earlier layers each overdub keeps. Lower values fade them out");
        levelBinding = std::make_unique<InternalSliderBinding> (looper.getLevelParameter(), levelSlider);
        feedbackBinding = std::make_unique<InternalSliderBinding> (looper.getFeedbackParameter(), feedbackSlider);

        setUpLabel (startLabel, "Start");
        startBox.addItemList ({ "Immediately", "After a 1-Bar Count-in", "When Sound Starts" }, 1);
        startBox.setSelectedItemIndex ((int) looper.getStart(), juce::dontSendNotification);
        startBox.setTooltip ("When the first recording starts: immediately, after a one-bar count-in, or when sound comes in");
        startBox.onChange = [this] { looper.setStart ((LooperNode::Start) startBox.getSelectedItemIndex()); update(); };
        addAndMakeVisible (startBox);

        syncButton.setButtonText ("Sync to Tempo");
        syncButton.setTooltip ("Round the first loop to whole bars at the preset's tempo");
        syncButton.setToggleState (looper.isSyncedToTempo(), juce::dontSendNotification);
        syncButton.onClick = [this] { looper.setSyncedToTempo (syncButton.getToggleState()); };

        fadeButton.setButtonText ("Fade Out on Stop");
        fadeButton.setTooltip ("Fade the loop out over 3 seconds on Stop. Press Stop again to stop at once");
        fadeButton.setToggleState (looper.isFadingOnStop(), juce::dontSendNotification);
        fadeButton.onClick = [this] { looper.setFadingOnStop (fadeButton.getToggleState()); };

        reverseButton.setButtonText ("Reverse");
        reverseButton.setTooltip ("Play the loop in reverse (MIDI-learnable)");
        halfSpeedButton.setButtonText ("Half Speed");
        halfSpeedButton.setTooltip ("Play the loop at half speed, an octave lower. On while the first loop is recorded, it records at half speed: "
                                    "twice as long, and an octave higher at full speed (MIDI-learnable)");
        reverseBinding = std::make_unique<InternalButtonBinding> (looper.getReverseParameter(), reverseButton);
        halfSpeedBinding = std::make_unique<InternalButtonBinding> (looper.getHalfSpeedParameter(), halfSpeedButton);

        for (auto* b : { &syncButton, &fadeButton })
            b->setClickingTogglesState (true);

        for (auto* b : { &syncButton, &fadeButton, &reverseButton, &halfSpeedButton })
            addAndMakeVisible (b);

        saveButton.setButtonText ("Save as File...");
        saveButton.setTooltip ("Export the loop as a 24-bit WAV file. Loops aren't saved with presets");
        saveButton.onClick = [this] { save(); };
        addAndMakeVisible (saveButton);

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
        looper.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        const auto s = looper.getState();
        const auto colour = getStateColour (s);
        const bool aboutToRecord = s == State::waiting || s == State::countIn;
        const auto pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);

        // The state, as a looper pedal's light, pulsing while it waits to record
        const auto light = lightArea.toFloat().reduced (2.0f);
        const auto lightSize = light.getHeight();
        g.setColour (colour.withAlpha (s == State::empty ? 0.12f : aboutToRecord ? 0.1f + 0.25f * pulse : 0.22f));
        g.fillEllipse (light);
        g.setColour (colour.withAlpha (aboutToRecord ? 0.5f + 0.5f * pulse : 1.0f));
        g.drawEllipse (light.reduced (1.5f), 3.0f);

        if (s == State::countIn)
        {
            g.setFont (juce::FontOptions (juce::jmin (34.0f, lightSize * 0.48f), juce::Font::bold));
            g.drawText (juce::String (looper.getCountInBeat()), light, juce::Justification::centred);
        }
        else
        {
            static const char* names[] = { "EMPTY", "WAIT", "COUNT", "REC", "PLAY", "DUB", "STOP" };
            g.setFont (juce::FontOptions (juce::jmin (14.0f, lightSize * 0.24f), juce::Font::bold));
            g.drawText (s == State::playing && looper.isPlayingOnce() ? "ONCE" : names[(int) s], light, juce::Justification::centred);
        }

        // What it's doing, and the loop's length, beside the light
        auto info = infoArea;
        g.setColour (s == State::empty ? Curve::Colours::text : colour);
        g.setFont (juce::FontOptions (isCompact ? 16.0f : 19.0f, juce::Font::bold));
        g.drawText (getTitle(), info.removeFromTop (info.getHeight() / 2), juce::Justification::bottomLeft, true);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
        g.drawText (getDetail(), info.withTrimmedTop (5), juce::Justification::topLeft, true);

        // The loop, with where it's playing
        const auto wave = waveArea.toFloat();

        if (waveArea.getHeight() >= 12)
        {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (wave, 8.0f);

        const auto inner = wave.reduced (6.0f);

        if (! overview.empty())
        {
            const auto mid = inner.getCentreY();
            const auto w = inner.getWidth() / (float) overview.size();
            g.setColour (colour.withAlpha (0.75f));

            for (size_t i = 0; i < overview.size(); ++i)
                if (overview[i] > 0.0f)
                {
                    const auto h = juce::jmax (1.0f, overview[i] * inner.getHeight() * 0.5f);
                    g.fillRoundedRectangle (inner.getX() + (float) i * w, mid - h, juce::jmax (1.0f, w - 1.0f), h * 2.0f, 0.75f);
                }
        }

        if (const auto length = looper.getLoopLength(); length > 0 && s != State::recording)
        {
            const auto x = inner.getX() + inner.getWidth() * (float) looper.getPosition() / (float) length;
            g.setColour (juce::Colours::white.withAlpha (s == State::stopped ? 0.4f : 1.0f));
            g.fillRoundedRectangle (x - 1.0f, wave.getY() + 3.0f, 2.0f, wave.getHeight() - 6.0f, 1.0f);
        }
        else if (aboutToRecord && waveArea.getHeight() >= 24)
        {
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (s == State::waiting ? "Play to begin recording" : "Recording starts after the count-in",
                        wave.toNearestInt(), juce::Justification::centred);
        }
        }

        // The options, as a card: those there's room for, in a small window
        if (! optionsArea.isEmpty())
        {
            g.setColour (Curve::Colours::surface);
            g.fillRoundedRectangle (optionsArea.toFloat(), 8.0f);
        }
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 520, 500 }; }

    void resized() override
    {
        isCompact = getWidth() < fullWidth || getHeight() < fullHeight;

        for (auto* c : std::initializer_list<juce::Component*> { &levelSlider, &feedbackSlider, &levelLabel, &feedbackLabel, &startLabel,
                                                                &startBox, &syncButton, &fadeButton, &reverseButton, &halfSpeedButton,
                                                                &saveButton })
            c->setVisible (! isCompact);

        mainButton.isCompact = isCompact;

        if (isCompact)
        {
            layOutCompact();
            return;
        }

        auto r = getLocalBounds().reduced (18, 16);

        auto top = r.removeFromTop (72);
        lightArea = top.removeFromLeft (72);
        top.removeFromLeft (16);
        infoArea = top;

        r.removeFromTop (14);
        // Taller, the loop takes the extra height, so there's no empty space under the rest
        waveArea = r.removeFromTop (juce::jmax (minWaveHeight, r.getHeight() - belowWave));

        r.removeFromTop (14);
        auto buttons = r.removeFromTop (52);
        const auto small = (buttons.getWidth() - 12 * 4) / 7;
        clearButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (12);
        undoButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (12);
        stopButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (12);
        onceButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (12);
        mainButton.setBounds (buttons);

        r.removeFromTop (16);
        optionsArea = r.removeFromTop (optionsHeight);
        auto options = optionsArea.reduced (14, 10);

        const auto row = [&options] (juce::Label& label)
        {
            auto line = options.removeFromTop (32);
            label.setBounds (line.removeFromLeft (labelWidth));
            line.removeFromLeft (10);
            return line.withSizeKeepingCentre (line.getWidth(), 26);
        };

        levelSlider.setBounds (row (levelLabel));
        feedbackSlider.setBounds (row (feedbackLabel));
        startBox.setBounds (row (startLabel).withWidth (230));

        for (auto pair : { std::pair { &syncButton, &fadeButton }, { &reverseButton, &halfSpeedButton } })
        {
            auto line = options.removeFromTop (32).withTrimmedLeft (labelWidth + 10);
            // Half the row each: taken before it's used, as the call after it would see the row halved
            const auto left = line.removeFromLeft (line.getWidth() / 2);
            pair.first->setBounds (left.withSizeKeepingCentre (left.getWidth(), 26));
            pair.second->setBounds (line.withSizeKeepingCentre (line.getWidth(), 26));
        }

        r.removeFromTop (12);
        saveButton.setBounds (r.removeFromTop (28).removeFromRight (130));
    }

private:
    static constexpr int labelWidth = 92, compactLabelWidth = 84;

    // Below this, what's played with: the light, the loop and the buttons, then as many of the
    // options as there's room for, the most used first. All of them are back in the full layout
    static constexpr int optionsHeight = 5 * 32 + 20, minWaveHeight = 76;
    static constexpr int belowWave = 14 + 52 + 16 + optionsHeight + 12 + 28;
    static constexpr int fullWidth = 460, fullHeight = 2 * 16 + 72 + 14 + minWaveHeight + belowWave;
    bool isCompact = false;

    void layOutCompact()
    {
        auto r = getLocalBounds().reduced (12, 10);

        // A row is a label and its control, or one or two switches: two side by side if there's room
        struct Row { juce::Label* label; juce::Component* first; juce::Component* second; };
        const auto rowWidth = r.getWidth() - 20;
        const bool pairsFit = (rowWidth - compactLabelWidth - 8) / 2 >= 130;

        std::vector<Row> rows { { &levelLabel, &levelSlider, nullptr }, { &startLabel, &startBox, nullptr } };

        for (auto pair : { std::pair<juce::Component*, juce::Component*> { &reverseButton, &halfSpeedButton },
                           { &syncButton, &fadeButton } })
        {
            if (pairsFit)
            {
                rows.push_back ({ nullptr, pair.first, pair.second });
            }
            else
            {
                rows.push_back ({ nullptr, pair.first, nullptr });
                rows.push_back ({ nullptr, pair.second, nullptr });
            }
        }

        rows.push_back ({ &feedbackLabel, &feedbackSlider, nullptr });
        rows.push_back ({ nullptr, &saveButton, nullptr });

        // What's played with first, at a comfortable size; the options in what's left
        constexpr int rowHeight = 30, essentials = 48 + 6 + 60 + 8 + 44 + 8;
        const auto spare = r.getHeight() - essentials - 12;
        const auto shown = spare >= rowHeight ? juce::jmin ((int) rows.size(), spare / rowHeight) : 0;

        if (shown > 0)
        {
            optionsArea = r.removeFromBottom (shown * rowHeight + 12);
            r.removeFromBottom (8);
            auto options = optionsArea.reduced (10, 6);

            for (int i = 0; i < shown; ++i)
            {
                const auto& row = rows[(size_t) i];
                // Switches line up with the controls, after the labels' column
                auto line = options.removeFromTop (rowHeight);
                const auto labelArea = line.removeFromLeft (compactLabelWidth);
                line.removeFromLeft (8);

                if (row.label != nullptr)
                {
                    row.label->setBounds (labelArea);
                    row.label->setVisible (true);
                }

                const auto control = line.withSizeKeepingCentre (line.getWidth(), 24);

                if (row.first == &saveButton)
                {
                    saveButton.setBounds (control.withTrimmedLeft (juce::jmax (0, control.getWidth() - 130)));
                }
                else if (row.second != nullptr)
                {
                    auto left = control;
                    const auto right = left.removeFromRight (left.getWidth() / 2);
                    row.first->setBounds (left);
                    row.second->setBounds (right);
                    row.second->setVisible (true);
                }
                else
                {
                    row.first->setBounds (row.first == &startBox ? control.withWidth (juce::jmin (control.getWidth(), 230)) : control);
                }

                row.first->setVisible (true);
            }
        }
        else
        {
            optionsArea = {};
        }

        auto buttons = r.removeFromBottom (juce::jlimit (36, 52, r.getHeight() / 3));
        r.removeFromBottom (8);

        auto top = r.removeFromTop (juce::jlimit (32, 56, r.getHeight() / 2));
        lightArea = top.removeFromLeft (top.getHeight());
        top.removeFromLeft (10);
        infoArea = top;

        r.removeFromTop (6);
        waveArea = r;

        const auto gap = 8;
        const auto small = juce::jmax (44, (buttons.getWidth() - gap * 4) / 6);
        clearButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (gap);
        undoButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (gap);
        stopButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (gap);
        onceButton.setBounds (buttons.removeFromRight (small));
        buttons.removeFromRight (gap);
        mainButton.setBounds (buttons);
    }

    //==============================================================================
    // The main control, as big as a footswitch, labelled with what it does next, in the colour of
    // what it'll be doing
    struct MainButton final : public juce::Button
    {
        MainButton() : Button ("Loop") {}
        juce::String title, hint;
        juce::Colour colour;
        bool isCompact = false;

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (colour.withMultipliedSaturation (0.85f).withMultipliedBrightness (down ? 0.75f : highlighted ? 0.95f : 0.85f));
            g.fillRoundedRectangle (r, 8.0f);

            auto text = getLocalBounds().reduced (isCompact ? 10 : 14, 6);
            g.setColour (juce::Colours::white);

            // Too short for the hint: the title alone, in the middle
            if (getHeight() < 44)
            {
                g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
                g.drawText (title, text, juce::Justification::centredLeft, true);
                return;
            }

            g.setFont (juce::FontOptions (isCompact ? 15.0f : 17.0f, juce::Font::bold));
            g.drawText (title, text.removeFromTop (text.getHeight() * 11 / 20), juce::Justification::bottomLeft, true);
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (hint, text, juce::Justification::topLeft, true);
        }
    };

    static void setUpLabelStyle (juce::Label& l)
    {
        l.setFont (juce::FontOptions (13.0f));
        l.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        l.setJustificationType (juce::Justification::centredRight);
    }

    void setUpLabel (juce::Label& l, const char* text)
    {
        l.setText (text, juce::dontSendNotification);
        setUpLabelStyle (l);
        addAndMakeVisible (l);
    }

    juce::String getTitle() const
    {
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
        if (looper.getHalfSpeedParameter().isOn()) detail << dot << "Half Speed";

        return detail;
    }

    void timerCallback() override
    {
        // Not while the layout leaves the loop out, in a small window
        if (waveArea.getHeight() >= 12)
            looper.getOverview (overview, juce::jmax (1, (waveArea.getWidth() - 12) / 3));
        else
            overview.clear();

        update();

        // Each part only when what it shows has changed, e.g. only the loop as it plays
        const auto s = looper.getState();
        const bool aboutToRecord = s == State::waiting || s == State::countIn;

        headerDrawn.add ((int) s);
        headerDrawn.add (aboutToRecord ? (int) (juce::Time::getMillisecondCounter() / 16) : 0);   // the light pulses
        headerDrawn.add (s == State::countIn ? looper.getCountInBeat() : 0);
        headerDrawn.add (s == State::playing && looper.isPlayingOnce());
        headerDrawn.add ((long long) (getTitle() + "\n" + getDetail()).hashCode64());

        if (headerDrawn.changed())
            repaint (lightArea.getUnion (infoArea));

        waveDrawn.add ((int) s);

        for (const auto peak : overview)
            waveDrawn.add ((double) peak, 0.002);

        const auto length = looper.getLoopLength();
        waveDrawn.add (length > 0 ? (double) looper.getPosition() / (double) length * waveArea.getWidth() : -1.0, 0.25);

        if (waveDrawn.changed())
            repaint (waveArea);
    }

    void update()
    {
        const auto s = looper.getState();
        const bool hasLoop = looper.getLoopLength() > 0;
        const auto start = looper.getStart();

        // What the main button does next, and the colour of what it'll be doing
        switch (s)
        {
            case State::empty:
                mainButton.title = "Record";
                mainButton.hint = start == LooperNode::Start::countIn ? "after a 1-bar count-in"
                                : start == LooperNode::Start::onSound ? "when sound starts" : "the first loop";
                mainButton.colour = Curve::Colours::danger;
                break;
            case State::waiting:
            case State::countIn:     mainButton.title = "Cancel";  mainButton.hint = "cancel the recording"; mainButton.colour = Curve::Colours::control.brighter (0.3f); break;
            case State::recording:   mainButton.title = "Play";    mainButton.hint = "close the loop and play"; mainButton.colour = Curve::Colours::success.darker (0.3f); break;
            case State::playing:     mainButton.title = "Overdub"; mainButton.hint = "layer over the loop"; mainButton.colour = Curve::Colours::warning.darker (0.35f); break;
            case State::overdubbing: mainButton.title = "Play";    mainButton.hint = "finish the overdub"; mainButton.colour = Curve::Colours::success.darker (0.3f); break;
            case State::stopped:     mainButton.title = "Play";    mainButton.hint = "play from the start"; mainButton.colour = Curve::Colours::success.darker (0.3f); break;
        }

        // Only when it changes
        if (mainButton.title != shownMainTitle || mainButton.hint != shownMainHint || mainButton.colour != shownMainColour)
        {
            shownMainTitle = mainButton.title;
            shownMainHint = mainButton.hint;
            shownMainColour = mainButton.colour;
            mainButton.repaint();
        }

        stopButton.setEnabled (s == State::playing || s == State::overdubbing || s == State::recording);
        onceButton.setEnabled (s == State::recording || (hasLoop && (s == State::playing || s == State::overdubbing || s == State::stopped)));
        undoButton.setButtonText (looper.canRedo() ? "Redo" : "Undo");
        undoButton.setEnabled (looper.canUndo() || looper.canRedo() || s == State::overdubbing);
        clearButton.setEnabled (s != State::empty);
        saveButton.setEnabled (hasLoop);
        startBox.setEnabled (s == State::empty);

        if (syncButton.getToggleState() != looper.isSyncedToTempo())
            syncButton.setToggleState (looper.isSyncedToTempo(), juce::dontSendNotification);

        if (fadeButton.getToggleState() != looper.isFadingOnStop())
            fadeButton.setToggleState (looper.isFadingOnStop(), juce::dontSendNotification);

        if (startBox.getSelectedItemIndex() != (int) start)
            startBox.setSelectedItemIndex ((int) start, juce::dontSendNotification);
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
    MainButton mainButton;
    juce::TextButton onceButton, stopButton, undoButton, clearButton, saveButton;
    juce::Slider levelSlider, feedbackSlider;
    juce::Label levelLabel, feedbackLabel, startLabel;
    juce::ComboBox startBox;
    juce::ToggleButton syncButton, fadeButton, reverseButton, halfSpeedButton;
    std::unique_ptr<InternalSliderBinding> levelBinding, feedbackBinding;
    std::unique_ptr<InternalButtonBinding> reverseBinding, halfSpeedBinding;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> lightArea, infoArea, waveArea, optionsArea;
    std::vector<float> overview;
    DrawnState headerDrawn, waveDrawn;
    juce::String shownMainTitle, shownMainHint;
    juce::Colour shownMainColour;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LooperEditor)
};

//==============================================================================
juce::AudioProcessorEditor* LooperNode::createEditor()
{
    return new LooperEditor (*this);
}
