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

// The Noise Gate's window. The unit's panel: the model, a meter of what the gate hears against its
// thresholds with the gate light, and the gate's main knobs. Below: Calibrate (and its steps),
// Reset, the key and lookahead switches and the finer controls, then the footswitch.

#include "NoiseGateNode.h"
#include "MeterDisplay.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"

namespace
{
namespace Palette = Curve::Colours;
using NoiseGateDsp::State;

constexpr int timerHz = 30;

juce::FontOptions fontOf (float height, bool bold = false)
{
    return bold ? juce::FontOptions (height).withStyle ("Bold") : juce::FontOptions (height);
}

juce::Colour modelColour (NoiseGateNode::Model model)
{
    return model == NoiseGateNode::Model::guitar ? juce::Colour (0xff5fb8a8)    // teal
                                                 : juce::Colour (0xffb58ad8);   // violet
}

juce::Colour stateColour (State state)
{
    switch (state)
    {
        case State::open:   return Palette::success;
        case State::fading: return Palette::warning;
        case State::closed: return Palette::danger;
    }
    return Palette::dimText;
}

//==============================================================================
/** What the gate hears (the detector's level, as a bar over -96 to 0 dBFS) against its open and
    close thresholds and where it's fully closed, with the calibrated floor and softest note; the
    gain below it; and the gate light. */
class GateMeter final : public MeterDisplay,
                        public juce::SettableTooltipClient
{
public:
    explicit GateMeter (NoiseGateNode& owner) : node (owner)
    {
        setTooltip ("What the gate hears, against where it opens (bright line) and closes (dim line); the shaded part is where it fades a decaying note out");
    }

    void setColour (juce::Colour c) { colour = c; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();

        // The gate light and its word
        auto lightColumn = area.removeFromLeft (56.0f);
        const auto light = lightColumn.removeFromTop (30.0f).withSizeKeepingCentre (16.0f, 16.0f);
        const auto lit = hasAudio ? stateColour (state) : Palette::control;
        g.setColour (lit.withAlpha (0.25f));
        g.fillEllipse (light.expanded (4.0f));
        g.setColour (lit);
        g.fillEllipse (light);
        g.setColour (Palette::dimText);
        g.setFont (fontOf (10.0f));
        const char* word = ! hasAudio ? "--" : state == State::open ? "Open" : state == State::fading ? "Fading" : "Closed";
        g.drawText (word, lightColumn.removeFromTop (14.0f), juce::Justification::centred);

        area.removeFromLeft (4.0f);
        auto scale = area.removeFromBottom (13.0f);
        auto gainRow = area.removeFromBottom (10.0f);
        area.removeFromBottom (4.0f);
        auto bar = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (16.0f, area.getHeight()));

        const auto x = [&] (double db) { return bar.getX() + (float) juce::jlimit (0.0, 1.0, (db - lowDb) / -lowDb) * bar.getWidth(); };

        g.setColour (Palette::surface);
        g.fillRoundedRectangle (bar, 3.0f);

        // The fade zone, between the close threshold and fully closed
        const double threshold = node.parameter ("threshold").get();
        const double closeAt = threshold - node.currentHysteresisDb();
        const double closedAt = closeAt - node.currentFadeDb();
        g.setColour (colour.withAlpha (0.12f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (closedAt), bar.getY(), x (closeAt), bar.getBottom()));

        // The level, and the latest peak as a tick
        if (level.get() > lowDb)
        {
            g.setColour (colour.withAlpha (0.85f));
            g.fillRoundedRectangle (bar.withRight (x (level.get())), 3.0f);
        }
        if (peakDb > lowDb)
        {
            g.setColour (Palette::text.withAlpha (0.6f));
            g.fillRect (x (peakDb) - 0.5f, bar.getY() + 2.0f, 1.0f, bar.getHeight() - 4.0f);
        }

        // The thresholds
        g.setColour (Palette::text);
        g.fillRect (x (threshold) - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f);
        g.setColour (Palette::dimText);
        g.fillRect (x (closeAt) - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);

        // The calibrated floor and softest note, as small marks under the bar
        const auto mark = [&] (double db, juce::Colour c)
        {
            if (std::isnan (db))
                return;
            juce::Path p;
            const float mx = x (db), top = bar.getBottom() + 1.0f;
            p.addTriangle (mx - 4.0f, top + 5.0f, mx + 4.0f, top + 5.0f, mx, top);
            g.setColour (c);
            g.fillPath (p);
        };
        mark (node.getCalibratedFloorDb(), Palette::danger.withAlpha (0.8f));
        mark (node.getCalibratedSoftestDb(), Palette::success.withAlpha (0.8f));

        // The gain: full at the right, shut at the left
        auto gainBar = gainRow.withTrimmedTop (2.0f).withTrimmedBottom (2.0f);
        g.setColour (Palette::surface);
        g.fillRoundedRectangle (gainBar, 2.0f);
        const float open = getOpenShare();
        g.setColour (Palette::dimText.withAlpha (0.7f));
        g.fillRoundedRectangle (gainBar.withWidth (gainBar.getWidth() * open), 2.0f);

        g.setFont (fontOf (10.0f));
        g.setColour (Palette::dimText);
        // Fewer numbers where there's no room for them all, e.g. in the reduced layout
        const int step = scale.getWidth() >= 220.0f ? 12 : scale.getWidth() >= 130.0f ? 24 : 48;
        for (int db = -96; db <= 0; db += step)
        {
            // The ends' numbers stay inside the meter
            const float tx = juce::jlimit (scale.getX() + 15.0f, scale.getRight() - 15.0f, x (db));
            const auto justification = db == 0 ? juce::Justification::centredRight : db == -96 ? juce::Justification::centredLeft : juce::Justification::centred;
            const float left = db == 0 ? scale.getRight() - 30.0f : db == -96 ? scale.getX() : tx - 15.0f;
            g.drawText (juce::String (db), juce::Rectangle<float> (left, scale.getY(), 30.0f, scale.getHeight()), justification);
        }
    }

private:
    static constexpr double lowDb = -96.0;
    static constexpr float noLevel = -120.0f;

    float getOpenShare() const    { return hasAudio ? (float) juce::jlimit (0.0, 1.0, 1.0 + gainDb / 60.0) : 0.0f; }

    void readMeter() override
    {
        const auto r = node.consumeReading();
        ticksWithoutAudio = r.hasAudio ? 0 : ticksWithoutAudio + 1;
        hasAudio = ticksWithoutAudio <= MeterBallistics::ticksFor (0.25);

        if (r.hasAudio)
        {
            state = r.state;
            gainDb = r.gainDb;
            level.update (r.levelDb);
            peakDb = r.peakDb;
        }
        else if (! hasAudio)
        {
            level.update (noLevel);
            peakDb = noLevel;
        }
    }

    void addDrawn (DrawnState& drawn) const override
    {
        const auto add = [&] (double db)    // NaN when there's none
        {
            addPixels (drawn, std::isnan (db) ? -1.0f : (float) (juce::jlimit (0.0, 1.0, (db - lowDb) / -lowDb) * getWidth()));
        };

        drawn.add (hasAudio);
        drawn.add ((int) state);
        add (level.get());
        add (peakDb);
        addPixels (drawn, getOpenShare() * (float) getWidth());

        const double closeAt = node.parameter ("threshold").get() - node.currentHysteresisDb();
        add (node.parameter ("threshold").get());
        add (closeAt);
        add (closeAt - node.currentFadeDb());
        add (node.getCalibratedFloorDb());
        add (node.getCalibratedSoftestDb());
    }

    void seenChanged (bool) override
    {
        node.consumeReading();    // whatever built up while it couldn't be seen
        level.reset();
    }

    NoiseGateNode& node;
    juce::Colour colour { Palette::accent };
    MeterBallistics::FallingLevel level { noLevel, 30.0f };     // rises at once and falls at 30 dB/s
    float peakDb = noLevel, gainDb = 0.0f;
    State state = State::closed;
    bool hasAudio = false;
    int ticksWithoutAudio = 0;
};

//==============================================================================
/** The unit's panel, with a well for the meter. */
class GatePanel final : public juce::Component
{
public:
    GatePanel()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }

    void setColour (juce::Colour c) { colour = c; repaint(); }

    /** The well, in the panel's parent's coordinates. */
    void setWell (juce::Rectangle<int> r) { well = r; repaint(); }

    void paint (juce::Graphics& g) override
    {
        Curve::Faceplate::drawPanel (g, getLocalBounds().toFloat().reduced (1.0f), Curve::Faceplate::panelColour (colour));
        Curve::Faceplate::drawWell (g, (well - getPosition()).toFloat());
    }

private:
    juce::Colour colour { Palette::accent };
    juce::Rectangle<int> well;
};

//==============================================================================
/** Calibrate's steps, over the controls: a silence, then the softest playing, then the result. */
class CalibratePanel final : public juce::Component
{
public:
    explicit CalibratePanel (NoiseGateNode& owner) : node (owner)
    {
        for (auto* l : { &heading, &body, &detail })
        {
            l->setJustificationType (juce::Justification::topLeft);
            l->setColour (juce::Label::textColourId, Palette::text);
            addAndMakeVisible (l);
        }
        heading.setFont (fontOf (13.0f, true));
        body.setFont (fontOf (12.0f));
        detail.setFont (fontOf (11.0f));
        detail.setColour (juce::Label::textColourId, Palette::dimText);

        for (auto* b : { &primary, &secondary, &cancel })
            addAndMakeVisible (b);
        cancel.setButtonText ("Cancel");
        cancel.onClick = [this] { close(); };
        primary.onClick = [this] { primaryClicked(); };
        secondary.onClick = [this] { secondaryClicked(); };
    }

    ~CalibratePanel() override
    {
        node.getRecorder().stop();
    }

    std::function<void()> onClosed;

    void begin()
    {
        stage = Stage::intro;
        model = node.getModel();
        setVisible (true);
        toFront (false);
        show ("Calibrate: step 1 of 2",
              "Mute the strings and don't play. Leave the guitar's volume up, and everything as when you play.",
              "It listens for 3 seconds to measure the noise, after a moment for the last note to die away.", "Start", {});
    }

    /** Called from the window's timer. */
    void tick()
    {
        if (! isVisible())
            return;

        // Calibrating sets the model's own controls: another model chosen meanwhile (by MIDI, say)
        // ends it, rather than applying one model's calibration to the other
        if (node.getModel() != model)
        {
            close();
            return;
        }

        auto& recorder = node.getRecorder();
        const auto frames = recorder.size();

        if (stage == Stage::silence)
        {
            if (frames == lastFrames && ++stalledTicks > timerHz)
            {
                recorder.stop();
                stage = Stage::result;
                show ("No sound is reaching the gate", "Check that audio is running and the gate is connected, then try again.", {}, "Try Again", {});
                return;
            }
            if (frames != lastFrames)
                stalledTicks = 0;
            lastFrames = frames;

            const int left = juce::jmax (0, (int) std::ceil ((settleFrames + silenceFrames - (double) frames) / 1000.0));
            detail.setText ("Listening... " + juce::String (left) + " s", juce::dontSendNotification);
            if (frames >= (size_t) (settleFrames + silenceFrames))
            {
                // Without the first half second, while the last note dies away and the detector settles
                recorder.stop();
                const auto all = recorder.copy();
                silence.assign (all.begin() + (std::ptrdiff_t) settleFrames, all.begin() + (std::ptrdiff_t) (settleFrames + silenceFrames));
                const auto check = NoiseGateDsp::calibrate (silence, {}, node.currentHysteresisDb(), node.currentFadeDb(), adjustFade());
                if (check.status == NoiseGateDsp::CalibrationStatus::notQuiet)
                {
                    result = check;
                    showResult();
                    return;
                }
                floorDb = check.floorDb;
                stage = Stage::playing;
                lastFrames = 0;
                recorder.start();
                show ("Calibrate: step 2 of 2", "Play a few single notes, as softly as you ever play.", "Notes heard: 0", "Done", "Skip");
                primary.setEnabled (false);
            }
            return;
        }

        if (stage == Stage::playing && frames != lastFrames)
        {
            // Timed by the audio (1 ms frames), not the clock
            lastFrames = frames;
            const auto notes = NoiseGateDsp::findNotes (recorder.copy(), floorDb);
            if ((int) notes.size() != notesHeard)
            {
                notesHeard = (int) notes.size();
                detail.setText ("Notes heard: " + juce::String (notesHeard), juce::dontSendNotification);
                primary.setEnabled (notesHeard > 0);
            }

            // 1.5 s after the 4th note, for its ring; or 15 s in all
            if ((notesHeard >= 4 && frames > notes[3].start + 1500) || frames >= 15000)
                finish (true);
        }
    }

private:
    enum class Stage { intro, silence, playing, result };

    bool adjustFade() const { return node.getModel() == NoiseGateNode::Model::guitar; }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::canvas);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Palette::edge);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14, 10);
        heading.setBounds (area.removeFromTop (20));
        auto buttons = area.removeFromBottom (24);
        cancel.setBounds (buttons.removeFromRight (80));
        buttons.removeFromRight (6);
        primary.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (6);
        secondary.setBounds (buttons.removeFromRight (90));
        area.removeFromBottom (6);
        detail.setBounds (area.removeFromBottom (juce::jmin (48, area.getHeight() / 2)));
        body.setBounds (area);
    }

    void show (const juce::String& title, const juce::String& text, const juce::String& small,
               const juce::String& primaryText, const juce::String& secondaryText)
    {
        heading.setText (title, juce::dontSendNotification);
        body.setText (text, juce::dontSendNotification);
        detail.setText (small, juce::dontSendNotification);
        primary.setButtonText (primaryText);
        primary.setVisible (primaryText.isNotEmpty());
        primary.setEnabled (true);
        secondary.setButtonText (secondaryText);
        secondary.setVisible (secondaryText.isNotEmpty());
        cancel.setButtonText (stage == Stage::result ? "Close" : "Cancel");
    }

    void primaryClicked()
    {
        switch (stage)
        {
            case Stage::intro:
                stage = Stage::silence;
                lastFrames = 0;
                stalledTicks = 0;
                notesHeard = 0;
                node.getRecorder().start();
                show ("Calibrate: step 1 of 2", "Mute the strings and don't play.", "Listening... 4 s", {}, {});
                break;
            case Stage::playing:
                finish (true);
                break;
            case Stage::result:
                if (result.canApply())
                {
                    node.applyCalibration (result);
                    close();
                }
                else
                {
                    begin();   // try again
                }
                break;
            case Stage::silence:
                break;
        }
    }

    void secondaryClicked()
    {
        if (stage == Stage::playing)
            finish (false);   // Skip: the silence alone
        else if (stage == Stage::result)
            begin();          // try again
    }

    void finish (bool withPlaying)
    {
        auto& recorder = node.getRecorder();
        recorder.stop();
        const auto playing = withPlaying ? recorder.copy() : std::vector<NoiseGateDsp::Frame> {};
        result = NoiseGateDsp::calibrate (silence, playing, node.currentHysteresisDb(), node.currentFadeDb(), adjustFade());
        showResult();
    }

    void showResult()
    {
        using S = NoiseGateDsp::CalibrationStatus;
        stage = Stage::result;
        const auto gap = juce::String (juce::roundToInt (result.gapDb));
        juce::String text;
        switch (result.status)
        {
            case S::roomToSpare: text = "Your softest notes are " + gap + " dB above the noise: plenty of room."; break;
            case S::tight:       text = "Your softest notes are " + gap + " dB above the noise: enough, but tails will be shorter than usual."; break;
            case S::tooClose:    text = "Your softest notes are only " + gap + " dB above the noise, so the gate can't tell them apart reliably. "
                                        "Turn the guitar's volume up, or reduce the noise at its source (for example single coils humming near a screen)."; break;
            case S::silenceOnly: text = "Set from the noise alone, without checking against your playing."; break;
            case S::notQuiet:    text = "It wasn't quiet enough: mute the strings and try again."; break;
            case S::noNotes:     text = "No notes heard: play a little harder than that, or check the input."; break;
        }

        if (! adjustFade() && (result.status == S::tight || result.status == S::tooClose) && node.currentFadeDb() > 6.0)
            text << " A higher Ratio or a shorter Range would leave more room.";

        juce::String small;
        if (result.canApply())
        {
            const auto number = [] (double db) { return juce::String (db, 1); };
            small << "Noise floor " << number (result.floorDb);
            if (result.status != S::silenceOnly)
                small << ", softest note " << number (result.softestDb);
            small << ", threshold " << number (result.thresholdDb) << " dBFS.";
            if (result.status != S::silenceOnly && result.ringSeconds > 0.0)
                small << "\nA note that soft rings for " << juce::String (result.ringSeconds, 1) << " s before the gate fades it.";
        }

        show (result.canApply() ? "Calibrated" : "Calibrate", text, small,
              result.canApply() ? (result.status == S::tooClose ? "Apply Anyway" : "Apply") : "Try Again",
              result.canApply() ? "Try Again" : juce::String());
    }

    void close()
    {
        node.getRecorder().stop();
        setVisible (false);
        if (onClosed != nullptr)
            onClosed();
    }

    NoiseGateNode::Model model {};   // the one being calibrated

    static constexpr double settleFrames = 500.0;     // 0.5 s of 1 ms frames, not used
    static constexpr double silenceFrames = 3000.0;   // then 3 s, measured

    NoiseGateNode& node;
    juce::Label heading, body, detail;
    juce::TextButton primary, secondary, cancel;
    Stage stage = Stage::intro;
    std::vector<NoiseGateDsp::Frame> silence;
    NoiseGateDsp::CalibrationResult result;
    double floorDb = -120.0;
    size_t lastFrames = 0;
    int stalledTicks = 0, notesHeard = 0;
};
}

//==============================================================================
class NoiseGateEditor final : public Curve::ScalingEditor,
                              private juce::Timer
{
public:
    explicit NoiseGateEditor (NoiseGateNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner),
          meter (owner),
          calibratePanel (owner)
    {
        titleLabel.setText ("Noise Gate", juce::dontSendNotification);
        titleLabel.setFont (fontOf (13.0f, true));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        int i = 0;
        for (auto* b : { &guitarButton, &studioButton })
        {
            b->setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            content.addAndMakeVisible (b);
            ++i;
        }
        guitarButton.setTooltip ("Threshold and Decay; the rest is set for guitar, and a decaying note's tail fades with it");
        studioButton.setTooltip ("Every control: ratio, range, timing and key filters, for drums, vocals and mixing");

        knob (thresholdSlider, thresholdLabel, "Threshold", "threshold", "Where it opens; Calibrate sets it from your noise and your softest playing");
        knob (decaySlider, decayLabel, "Decay", "decay", "The fastest it closes, as the time to fall 60 dB; a slowly decaying note fades out more gently than this");
        knob (hysteresisSlider, hysteresisLabel, "Hysteresis", "hysteresis", "How far below the threshold it closes, so it doesn't flutter");
        knob (ratioSlider, ratioLabel, "Ratio", "ratio", "How steeply it turns down below the threshold: \xe2\x88\x9e:1 is a gate, lower ratios expand and follow a decay");
        knob (rangeSlider, rangeLabel, "Range", "range", "The most it turns down; -10 to -20 dB sounds natural on drums");
        knob (kneeSlider, kneeLabel, "Knee", "knee", "Softens the turn at the threshold");
        knob (attackSlider, attackLabel, "Attack", "attack", "How fast it opens; slower for swells");
        knob (holdSlider, holdLabel, "Hold", "hold", "How long it stays open after the level falls below where it closes");
        knob (releaseSlider, releaseLabel, "Release", "release", "How fast it closes, as the time to fall 60 dB");
        knob (keyHighPassSlider, keyHighPassLabel, "Key HPF", "keyHighPass", "Filters lows out of what the gate listens to, such as hum or a kick's bleed");
        knob (keyLowPassSlider, keyLowPassLabel, "Key LPF", "keyLowPass", "Filters highs out of what the gate listens to, such as cymbals");
        knob (lookaheadSlider, lookaheadLabel, "Lookahead Time", "lookaheadAmount", "How early it opens, with Lookahead on");

        toggle (keyInputButton, "Key Input: the gate listens to its Key pins, so it can go later in the chain (after a drive or amp sim) keyed by the clean instrument");
        toggle (keyListenButton, "Hear what the gate listens to, through the key filters");
        toggle (lookaheadButton, "Opens just before each note, so its attack comes through whole; adds 5 ms of latency");
        toggle (linkButton, "All channels share one detector, so the stereo image holds");

        calibrateButton.setTooltip ("Measures your noise and your softest playing, and sets the thresholds between them");
        calibrateButton.onClick = [this] { calibratePanel.begin(); };
        content.addAndMakeVisible (calibrateButton);

        // Studio's finer controls, in a box that opens from Advanced
        for (auto [sl, l] : advancedKnobs())
        {
            advanced.addAndMakeVisible (*sl);
            advanced.addAndMakeVisible (*l);
        }
        advanced.setSize (2 * advancedMargin + 5 * advancedSlot, 2 * advancedMargin + 16 + 80);
        advancedButton.setTooltip ("Hysteresis, Knee, the key filters and Lookahead Time");
        advancedButton.onClick = [this] { showAdvanced(); };
        content.addChildComponent (advancedButton);

        resetButton.setTooltip ("Sets this model's controls back to their defaults");
        resetButton.onClick = [this] { node.resetModelControls(); };
        content.addAndMakeVisible (resetButton);

        content.addAndMakeVisible (panel);
        panel.toBack();
        content.addAndMakeVisible (meter);

        // The unit's own knobs in the panel; Curve's finer ones below keep the plain look
        for (auto* k : panelKnobs())
            k->setLookAndFeel (&studioLook);

        fallbackLabel.setText ("Nothing is on the Key input: listening to the main input", juce::dontSendNotification);
        fallbackLabel.setFont (fontOf (11.0f));
        fallbackLabel.setColour (juce::Label::textColourId, Palette::warning);
        fallbackLabel.setJustificationType (juce::Justification::centredLeft);
        content.addChildComponent (fallbackLabel);

        content.addChildComponent (calibratePanel);

        modelBinding.onParameterChanged = [this] { showModel(); };
        showModel();
        setSwitchingSizes ({ baseWidth, baseHeight }, liveWideSize (3), liveNarrowSize (3));
        openAtBaseSize();
        startTimerHz (timerHz);
    }

    ~NoiseGateEditor() override
    {
        stopTimer();
        for (auto* k : panelKnobs())
            k->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

private:
    // One size for both models, so the panel and its meter stay put as the model changes
    static constexpr int switchWidth = 86, panelBottom = 254, baseWidth = 640, baseHeight = panelBottom + 8 + 110 + 4;

    std::array<juce::Slider*, 7> panelKnobs()
    {
        return { &thresholdSlider, &decaySlider, &ratioSlider, &rangeSlider, &attackSlider, &holdSlider, &releaseSlider };
    }

    bool isGuitar() const { return node.getModel() == NoiseGateNode::Model::guitar; }

    void knob (juce::Slider& slider, juce::Label& label, const juce::String& name, const juce::String& id, const juce::String& tooltip)
    {
        auto& parameter = node.parameter (id);
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        slider.setDoubleClickReturnValue (true, (double) parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        slider.setTooltip (tooltip);
        content.addChildComponent (slider);
        sliderBindings.push_back (std::make_unique<InternalSliderBinding> (parameter, slider));

        label.setText (name, juce::dontSendNotification);
        label.setFont (fontOf (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Palette::dimText);
        content.addChildComponent (label);
    }

    void toggle (juce::ToggleButton& button, const juce::String& tooltip)
    {
        button.setTooltip (tooltip);
        content.addChildComponent (button);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            // The threshold, with the meter beside it to set it by
            layoutLiveControls ({ { { thresholdSlider, thresholdLabel } }, {}, {} });
            meter.setBounds (getLiveColumns (1, 2).reduced (4, 14));
            return;
        }

        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));

        // The unit's panel: the model, the meter in its well, the main knobs
        panel.setBounds (L::panel (width, panelBottom));
        const auto well = L::well (width, 78, 70);
        panel.setWell (well);
        meter.setBounds (well.reduced (8, 5));
        L::placeTabs ({ &guitarButton, &studioButton }, width, 96);

        // A label a little wider than its slot, for "Lookahead Time"
        const auto place = [] (juce::Slider& slider, juce::Label& label, int left, int top, int slotWidth)
        {
            L::placeKnob (slider, label, left, top, slotWidth);
            label.setBounds (label.getBounds().expanded (6, 0));
        };

        // The panel's knobs in a row of six slots: Studio's six, or Guitar's two in the middle
        const int pitch = (width - 20) / 6, knobsTop = 154;
        if (isGuitar())
        {
            place (thresholdSlider, thresholdLabel, 10 + 2 * pitch, knobsTop, pitch);
            place (decaySlider, decayLabel, 10 + 3 * pitch, knobsTop, pitch);
        }
        else
        {
            int column = 0;
            for (auto [sl, l] : { std::pair { &thresholdSlider, &thresholdLabel }, { &ratioSlider, &ratioLabel }, { &rangeSlider, &rangeLabel },
                                  { &attackSlider, &attackLabel }, { &holdSlider, &holdLabel }, { &releaseSlider, &releaseLabel } })
                place (*sl, *l, 10 + pitch * column++, knobsTop, pitch);
        }

        // Below the panel, the same for both models: Calibrate and Reset (and Studio's Advanced), then
        // the switches, those both models have first
        const int below = panelBottom + L::belowGap;
        calibrateButton.setBounds (14, below + 4, 110, 26);
        resetButton.setBounds (132, below + 4, 90, 26);
        advancedButton.setBounds (230, below + 4, 110, 26);

        int x = 14;
        for (auto* b : { &keyInputButton, &lookaheadButton, &keyListenButton, &linkButton })
        {
            b->setBounds (x, below + 44, b == &keyInputButton ? 100 : 96, 24);
            x += b == &keyInputButton ? 104 : 100;
        }
        const int switchLeft = width - 10 - switchWidth;
        fallbackLabel.setBounds (14, below + 74, switchLeft - 22, 18);
        calibratePanel.setBounds (10, 150, isGuitar() ? switchLeft - 18 : width - 20, 200);
    }

    /** Studio's finer knobs, in a row in their box. */
    std::array<std::pair<juce::Slider*, juce::Label*>, 5> advancedKnobs()
    {
        return { { { &hysteresisSlider, &hysteresisLabel }, { &kneeSlider, &kneeLabel }, { &keyHighPassSlider, &keyHighPassLabel },
                   { &keyLowPassSlider, &keyLowPassLabel }, { &lookaheadSlider, &lookaheadLabel } } };
    }

    static constexpr int advancedSlot = 86, advancedMargin = 10;

    /** Opens the box with Studio's finer knobs under Advanced. The knobs stay the editor's: the box
        only holds them while it's open. */
    void showAdvanced()
    {
        int slot = 0;
        for (auto [sl, l] : advancedKnobs())
        {
            Curve::Faceplate::Layout::placeKnob (*sl, *l, advancedMargin + advancedSlot * slot++, advancedMargin, advancedSlot);
            l->setBounds (l->getBounds().expanded (6, 0));   // for "Lookahead Time"
        }

        struct Holder final : public juce::Component
        {
            explicit Holder (juce::Component& c) : held (&c)
            {
                setSize (c.getWidth(), c.getHeight());
                c.setTopLeftPosition (0, 0);
                addAndMakeVisible (c);
            }
            ~Holder() override
            {
                if (held != nullptr)
                    removeChildComponent (held.getComponent());
            }
            juce::Component::SafePointer<juce::Component> held;
        };
        juce::CallOutBox::launchAsynchronously (std::make_unique<Holder> (advanced), advancedButton.getScreenBounds(), nullptr);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { content.getWidth() - 10 - switchWidth, panelBottom + 8, switchWidth, 110 };
    }

    void showModel()
    {
        const bool guitar = isGuitar();
        const auto colour = modelColour (node.getModel());
        setAccent (colour);
        setCompactName (guitar ? "Guitar Gate" : "Studio Gate");

        for (auto* s : { &thresholdSlider, &decaySlider, &hysteresisSlider, &ratioSlider, &rangeSlider, &kneeSlider, &attackSlider,
                         &holdSlider, &releaseSlider, &keyHighPassSlider, &keyLowPassSlider, &lookaheadSlider })
        {
            s->setColour (juce::Slider::rotarySliderFillColourId, colour);
            s->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto* b : { &guitarButton, &studioButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);
        for (auto* b : { &keyInputButton, &keyListenButton, &lookaheadButton, &linkButton })
            b->setColour (juce::ToggleButton::tickColourId, colour);
        meter.setColour (colour);
        panel.setColour (colour);

        const auto show = [] (std::initializer_list<juce::Component*> components, bool visible)
        {
            for (auto* c : components)
                c->setVisible (visible);
        };
        show ({ &thresholdSlider, &thresholdLabel, &keyInputButton, &lookaheadButton }, true);
        show ({ &decaySlider, &decayLabel }, guitar);
        show ({ &ratioSlider, &ratioLabel, &rangeSlider, &rangeLabel, &attackSlider, &attackLabel, &holdSlider, &holdLabel,
                &releaseSlider, &releaseLabel, &advancedButton, &keyListenButton,
                &linkButton }, ! guitar);

        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3), liveNarrowSize (3));
        layoutContent();
    }

    void timerCallback() override
    {
        calibratePanel.tick();

        // The model stays as it is while calibrating
        for (auto* b : { &guitarButton, &studioButton })
            b->setEnabled (! calibratePanel.isVisible());

        fallbackLabel.setVisible (node.parameter ("keyInput").isOn() && node.isKeyFallback());

        // The recalibrate hint: the noise floor has risen 6 dB since calibrating
        const double calibrated = node.getCalibratedFloorDb(), recent = node.getRecentFloorDb();
        const bool risen = ! std::isnan (calibrated) && ! std::isnan (recent) && recent > calibrated + 6.0;
        if (risen != hintShown)
        {
            hintShown = risen;
            calibrateButton.setButtonText (risen ? juce::String (juce::CharPointer_UTF8 ("Calibrate \xe2\x80\xa2")) : juce::String ("Calibrate"));
            calibrateButton.setTooltip (risen ? "The noise floor has risen since you calibrated: calibrate again"
                                              : "Measures your noise and your softest playing, and sets the thresholds between them");
        }
    }

    NoiseGateNode& node;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    juce::Label titleLabel;
    juce::TextButton guitarButton { "Guitar" }, studioButton { "Studio" };
    juce::TextButton calibrateButton { "Calibrate" }, resetButton { "Reset" }, advancedButton { juce::String::fromUTF8 ("Advanced\xe2\x80\xa6") };
    juce::ToggleButton keyInputButton { "Key Input" }, keyListenButton { "Key Listen" }, lookaheadButton { "Lookahead" }, linkButton { "Link" };
    juce::Slider thresholdSlider, decaySlider, hysteresisSlider, ratioSlider, rangeSlider, kneeSlider, attackSlider, holdSlider,
                 releaseSlider, keyHighPassSlider, keyLowPassSlider, lookaheadSlider;
    juce::Label thresholdLabel, decayLabel, hysteresisLabel, ratioLabel, rangeLabel, kneeLabel, attackLabel, holdLabel,
                releaseLabel, keyHighPassLabel, keyLowPassLabel, lookaheadLabel;
    juce::Label fallbackLabel;
    juce::Component advanced;   // after the knobs it holds, so it goes first
    GatePanel panel;
    GateMeter meter;
    CalibratePanel calibratePanel;
    bool hintShown = false;

    std::vector<std::unique_ptr<InternalSliderBinding>> sliderBindings;
    InternalChoiceButtonsBinding modelBinding { node.parameter ("model"), { &guitarButton, &studioButton }, 1 };
    InternalButtonBinding keyInputBinding  { node.parameter ("keyInput"), keyInputButton };
    InternalButtonBinding keyListenBinding { node.parameter ("keyListen"), keyListenButton };
    InternalButtonBinding lookaheadBinding { node.parameter ("lookahead"), lookaheadButton };
    InternalButtonBinding linkBinding      { node.parameter ("link"), linkButton };
    InternalButtonBinding bypassBinding    { node.parameter ("bypass"), bypassSwitch };
};

juce::AudioProcessorEditor* NoiseGateNode::createEditor()
{
    return new NoiseGateEditor (*this);
}
