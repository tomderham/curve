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

// The Tape Echo's window: the model; the tape's path, with its heads; for Three Heads, Mode's dial,
// Input, Repeat Rate, Intensity, Echo, Bass and Treble; for Sliding Head, the head to drag, Echo Delay,
// Echo Sustain, Echo Volume, Record Level and Bright; and Curve's own controls below the panel.

#include "TapeEchoNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"

namespace
{
    // The hardware's finish: a muted green panel with cream lettering
    const juce::Colour panelGreen { 0xff48664f }, cream { 0xffeae6d2 }, lampGreen { 0xff9fce8c },
                       panelBlack { 0xff232427 }, pointerRed { 0xffe0705c };   // the sliding head's: black, a warm red

    /** The record level's lamp, lit while the record amp is driven 2 dB over the nominal level. */
    class PeakLamp final : public juce::Component,
                           public juce::SettableTooltipClient
    {
    public:
        void setLit (bool shouldBeLit)
        {
            if (lit != shouldBeLit)
            {
                lit = shouldBeLit;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat().withSizeKeepingCentre (9.0f, 9.0f);
            const auto red = juce::Colour (0xffe0412f);
            if (lit)
            {
                g.setColour (red.withAlpha (0.35f));
                g.fillEllipse (area.expanded (3.0f));
            }
            g.setColour (lit ? red : red.darker (2.2f));
            g.fillEllipse (area);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawEllipse (area, 1.0f);
        }

    private:
        bool lit = false;
    };

    /**
        The hardware's part of the window: a panel behind its controls, with a window onto the
        tape's path: the tape running past the erase and record heads and the three playback
        heads at their spacing, with the heads Mode selects lit; or the sliding head's place along
        its scale, over the playback head's distance.
        Drawn once, when it changes; it doesn't move.
    */
    class Machine final : public juce::Component
    {
    public:
        Machine()
        {
            setInterceptsMouseClicks (false, false);
            setBufferedToImage (true);
        }

        void setAreas (juce::Rectangle<int> newPanel, juce::Rectangle<int> newDeck, juce::Rectangle<int> newWell)
        {
            panel = newPanel;
            deck = newDeck;
            well = newWell;
            repaint();
        }

        /** The heads' delays at the current settings, in ms (0 for a head that's off), and
            the limit Sync's note is held at: -1 the shortest, 1 the longest, or 0. */
        void setDelays (std::array<int, 3> ms, int newLimit)
        {
            if (delays != ms || limit != newLimit)
            {
                delays = ms;
                limit = newLimit;
                repaint();
            }
        }

        void setHeads (int heads)
        {
            if (lit != heads)
            {
                lit = heads;
                repaint();
            }
        }

        void setAccent (juce::Colour c)
        {
            accent = c;
            repaint();
        }

        /** One playback head and a record head that slides, instead of three playback heads. */
        void setSliding (bool shouldSlide)
        {
            if (sliding != shouldSlide)
            {
                sliding = shouldSlide;
                repaint();
            }
        }

        // The scale the head slides along, in the well: its ends, between which its delay goes from
        // the shortest to the longest
        static constexpr int slideLeft = 96, slideRight = 52;

        void paint (juce::Graphics& g) override
        {
            if (panel.isEmpty())
                return;

            // The unit's front: a green control panel, its top part black, a bright trim between
            Curve::Faceplate::drawPanel (g, panel.toFloat(), sliding ? panelBlack : panelGreen);
            g.setColour (juce::Colour (0xff17181b));
            g.fillRoundedRectangle (deck.toFloat(), 5.0f);
            g.setColour (cream.withAlpha (0.75f));
            g.fillRect (juce::Rectangle<float> ((float) deck.getX(), (float) deck.getBottom() + 3.0f, (float) deck.getWidth(), 1.0f));
            Curve::Faceplate::drawWell (g, well.toFloat());
            juce::Graphics::ScopedSaveState state (g);
            juce::Path inside;
            inside.addRoundedRectangle (well.toFloat().reduced (1.0f), 5.0f);
            g.reduceClipRegion (inside);
            if (sliding)
                drawSlide (g, well.toFloat());
            else
                drawTapePath (g, well.toFloat().reduced (8.0f, 4.0f));
        }

    private:
        static constexpr float headHeight = 31.0f, headWidth = 22.0f, tapeHeight = 11.0f;

        const char* limitText() const   { return limit == 0 ? "" : limit < 0 ? " min" : " max"; }

        /** A head's face with its gap down the middle, in a shield; lit, one that's in use. */
        void drawHead (juce::Graphics& g, juce::Rectangle<float> body, bool isLit) const
        {
            if (isLit)
            {
                g.setColour (accent.withAlpha (0.25f));
                g.fillRoundedRectangle (body.expanded (5.0f, 3.0f), 6.0f);
            }
            const auto light = isLit ? accent.interpolatedWith (juce::Colour (0xffd8dbe1), 0.35f) : juce::Colour (0xffb9bcc4);
            const auto dark = isLit ? accent.darker (0.7f) : juce::Colour (0xff4f535b);
            g.setGradientFill (juce::ColourGradient::horizontal (dark, body.getX(), light, body.getCentreX()));
            g.fillRoundedRectangle (body.withWidth (headWidth / 2.0f + 1.0f), 3.0f);
            g.setGradientFill (juce::ColourGradient::horizontal (light, body.getCentreX(), dark, body.getRight()));
            g.fillRoundedRectangle (body.withTrimmedLeft (headWidth / 2.0f - 1.0f), 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (body, 3.0f, 0.8f);

            // The face's core and gap, seen above and below the tape
            const auto core = body.reduced (headWidth * 0.30f, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRect (core, 0.8f);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawLine (core.getCentreX(), core.getY(), core.getCentreX(), core.getBottom(), 1.0f);
        }

        /** The tape across the heads, edge to edge of the window. */
        static void drawTape (juce::Graphics& g, juce::Rectangle<float> tape)
        {
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRect (tape.translated (0.0f, 1.0f));
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6a4b35), tape.getY(), juce::Colour (0xff3b2a1e), tape.getBottom()));
            g.fillRect (tape);
            g.setColour (juce::Colour (0xffb08a66).withAlpha (0.45f));
            g.drawHorizontalLine (juce::roundToInt (tape.getY() + 1.0f), tape.getX(), tape.getRight());
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawHorizontalLine (juce::roundToInt (tape.getBottom() - 1.0f), tape.getX(), tape.getRight());
        }

        void drawLabel (juce::Graphics& g, const juce::String& text, float centreX, float top, juce::Colour colour) const
        {
            g.setColour (colour);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (text, juce::Rectangle<float> (64.0f, 12.0f).withCentre ({ centreX, top + 6.0f }), juce::Justification::centred, false);
        }

        /** The tape runs from right to left: past the erase and record heads, which slide together,
            to the playback head. The delay is the way between the two. */
        void drawSlide (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float left = area.getX() + (float) slideLeft, right = area.getRight() - (float) slideRight;
            const float headTop = area.getY() + 29.0f, middle = headTop + headHeight / 2.0f;
            const float labelTop = headTop + headHeight + 3.0f;
            const auto xAt = [&] (double ms)
            {
                const double from = 1000.0 * TapeEchoDsp::Slide::shortestDelay, to = 1000.0 * TapeEchoDsp::Slide::longestDelay;
                return left + (float) juce::jlimit (0.0, 1.0, (ms - from) / (to - from)) * (right - left);
            };

            // The scale over the slide, in ms
            g.setFont (juce::FontOptions (9.5f));
            for (int ms = 100; ms <= 800; ms += 50)
            {
                const bool isLong = ms % 100 == 0;
                g.setColour (cream.withAlpha (isLong ? 0.7f : 0.35f));
                g.fillRect (juce::Rectangle<float> (xAt (ms) - 0.5f, area.getY() + 16.0f, 1.0f, isLong ? 6.0f : 4.0f));
                if (isLong)
                    g.drawText (juce::String (ms), juce::Rectangle<float> (30.0f, 11.0f).withCentre ({ xAt (ms), area.getY() + 9.5f }), juce::Justification::centred, false);
            }

            const float playbackAt = area.getX() + 38.0f, recordAt = xAt (delays[0]);
            const auto headAt = [&] (float x) { return juce::Rectangle<float> (headWidth, headHeight).withCentre ({ x, middle }); };

            // The carriage the two heads slide on, and its pointer
            g.setColour (juce::Colour (0xff3a3c43));
            g.fillRoundedRectangle (juce::Rectangle<float> (recordAt - 16.0f, headTop - 4.0f, 60.0f, headHeight + 8.0f), 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (juce::Rectangle<float> (recordAt - 16.0f, headTop - 4.0f, 60.0f, headHeight + 8.0f), 4.0f, 0.8f);
            juce::Path pointer;
            pointer.addTriangle (recordAt - 4.0f, headTop - 4.0f, recordAt + 4.0f, headTop - 4.0f, recordAt, headTop - 10.0f);
            g.setColour (accent);
            g.fillPath (pointer);

            drawHead (g, headAt (playbackAt), true);
            drawHead (g, headAt (recordAt), true);
            drawHead (g, headAt (recordAt + 27.0f), false);
            drawTape (g, { area.getX() - 2.0f, middle - tapeHeight / 2.0f, area.getWidth() + 4.0f, tapeHeight });

            drawLabel (g, "Playback", playbackAt, labelTop, accent);
            drawLabel (g, "Record", recordAt, labelTop, accent);
            drawLabel (g, juce::String (delays[0]) + " ms" + limitText(), recordAt, labelTop + 11.0f, limit != 0 ? juce::Colour (0xfff0a040) : cream);
        }

        void drawTapePath (juce::Graphics& g, juce::Rectangle<float> area)
        {
            // Seen from the front, as in the service notes' head alignment figure: the heads'
            // faces, the tape across their middle. Along the tape, in head 1's distances from
            // the record head: the erase head before it, the playback heads at their spacing
            constexpr float from = -1.6f, to = 3.45f, eraseAt = -1.0f;
            const auto xAt = [&] (double d) { return area.getX() + (float) ((d - from) / (to - from)) * area.getWidth(); };

            const float headTop = area.getY() + 15.0f;
            const float tapeTop = headTop + (headHeight - tapeHeight) / 2.0f;
            const float labelTop = headTop + headHeight + 1.0f;

            // The heads: a face with its gap down the middle, in a shield
            const auto head = [&] (float at, const juce::String& label, bool isLit, int ms = 0)
            {
                const auto body = juce::Rectangle<float> (headWidth, headHeight).withCentre ({ xAt (at), headTop + headHeight / 2.0f });
                drawHead (g, body, isLit);

                g.setColour (isLit ? accent : Curve::Colours::dimText);
                g.setFont (juce::FontOptions (10.0f));
                g.drawText (label, juce::Rectangle<float> (44.0f, 12.0f).withCentre ({ body.getCentreX(), labelTop + 6.0f }),
                            juce::Justification::centred, false);
                if (ms > 0)
                {
                    g.setColour (limit != 0 ? juce::Colour (0xfff0a040) : cream);
                    g.drawText (juce::String (ms) + " ms" + limitText(),
                                juce::Rectangle<float> (60.0f, 12.0f).withCentre ({ body.getCentreX(), labelTop + 18.0f }),
                                juce::Justification::centred, false);
                }
            };
            head (eraseAt, "Erase", false);
            head (0.0f, "Record", true);
            for (int k = 0; k < 3; ++k)
                head ((float) TapeEchoDsp::headRatios[(size_t) k], juce::String (k + 1), ((lit >> k) & 1) != 0, delays[(size_t) k]);

            // The tape across them, edge to edge of the window
            drawTape (g, { area.getX() - 10.0f, tapeTop, area.getWidth() + 20.0f, tapeHeight });
        }

        juce::Rectangle<int> panel, deck, well;
        std::array<int, 3> delays {};
        int limit = 0;
        bool sliding = false;
        int lit = 0;
        juce::Colour accent;
    };

    /** The slide's handle: Machine draws the head, so the slider over it draws nothing. */
    class SlideLook final : public juce::LookAndFeel_V4
    {
    public:
        static constexpr int grip = 24;    // from the slider's ends to its value's, so the head can be held anywhere
        int getSliderThumbRadius (juce::Slider&) override { return grip; }
        void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override {}
    };
}

//==============================================================================
class TapeEchoEditor final : public Curve::ScalingEditor,
                             private juce::Timer
{
public:
    explicit TapeEchoEditor (TapeEchoNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (machine);

        headsButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        slidingButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
        headsButton.setTooltip ("Three fixed playback heads, in any combination");
        slidingButton.setTooltip ("One head that slides to set the delay, with its preamp on the dry sound too");
        content.addAndMakeVisible (headsButton);
        content.addAndMakeVisible (slidingButton);

        titleLabel.setText ("Tape Echo", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        modeLabel.setText ("Mode", juce::dontSendNotification);
        modeLabel.setFont (juce::FontOptions (10.0f));
        modeLabel.setJustificationType (juce::Justification::centred);
        modeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (modeLabel);

        // Mode's selector: a dial, its positions round it
        modeDial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        modeDial.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        modeDial.setRotaryParameters (-dialSweep + juce::MathConstants<float>::twoPi, dialSweep + juce::MathConstants<float>::twoPi, true);
        modeDial.setLookAndFeel (&knobLook);
        modeDial.setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::transparentBlack);   // a selector, not an amount
        content.addAndMakeVisible (modeDial);

        for (size_t i = 0; i < modeButtons.size(); ++i)
        {
            auto& b = modeButtons[i];
            b.setButtonText (TapeEchoDsp::modeNames[i]);
            b.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            b.setColour (juce::TextButton::buttonOnColourId, panelGreen);
            b.setColour (juce::TextButton::textColourOffId, cream.withAlpha (0.75f));
            b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            b.setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
            content.addAndMakeVisible (b);
        }

        setUpKnob (inputSlider, inputLabel, "Input", 100.0 * TapeEchoDsp::defaultInput, "Level onto the tape; higher saturates the echoes more");
        setUpKnob (repeatRateSlider, repeatRateLabel, "Repeat Rate", 50.0, "Delay time; higher is shorter. Turning it bends the echoes' pitch");
        setUpKnob (divisionSlider, divisionLabel, "Repeat Rate", (double) TapeEchoNode::defaultDivision,
                   "Head 2's delay as a note value; head 1 is half of it, head 3 one and a half");
        setUpKnob (intensitySlider, intensityLabel, "Intensity", 40.0,
                   "How many repeats; at high settings they build up by themselves");
        setUpKnob (echoSlider, echoLabel, "Echo", 60.0, "The echoes' level");
        setUpKnob (bassSlider, bassLabel, "Bass", 50.0, "Cuts or boosts the echoes' lows (flat at 0)");
        setUpKnob (trebleSlider, trebleLabel, "Treble", 50.0, "Cuts or boosts the echoes' highs (flat at 0)");
        setUpKnob (wearSlider, wearLabel, "Tape Wear", 20.0, "Higher adds wobble and dulls the echoes");
        setUpKnob (darkeningSlider, darkeningLabel, "Darkening", 100.0 * TapeEchoDsp::defaultDarkening,
                   "How much darker and thinner each repeat gets");
        setUpKnob (mixSlider, mixLabel, "Mix", 50.0, "Balance of dry sound and echoes");

        setUpKnob (delaySlider, delayLabel, "Echo Delay", TapeEchoNode::defaultSlideDelay, "Delay time; moving it bends the echoes' pitch");
        setUpKnob (slideDivisionSlider, slideDivisionLabel, "Echo Delay", (double) TapeEchoNode::defaultDivision, "Delay as a note value");
        setUpKnob (sustainSlider, sustainLabel, "Echo Sustain", TapeEchoNode::defaultSustain, "How many repeats; from about 70% they build up by themselves");
        setUpKnob (echoVolumeSlider, echoVolumeLabel, "Echo Volume", TapeEchoNode::defaultEchoVolume, "From dry only, through both at 50%, to echoes only");
        setUpKnob (recordLevelSlider, recordLevelLabel, "Record Level", TapeEchoNode::defaultRecordLevel, "Level onto the tape; higher makes the echoes louder and dirtier");

        // The head itself, dragged along its scale
        headSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        headSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        headSlider.setSliderSnapsToMousePosition (false);
        headSlider.setLookAndFeel (&slideLook);
        headSlider.setDoubleClickReturnValue (true, TapeEchoNode::defaultSlideDelay);
        headSlider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        headSlider.setTooltip ("Drag the head to change the delay");
        content.addAndMakeVisible (headSlider);

        for (auto* b : { &syncButton, &noiseButton, &longButton, &brightButton })
            content.addAndMakeVisible (b);
        brightButton.setTooltip ("Lifts the highs of the dry sound and the echoes");
        longButton.setTooltip ("Doubles the delay and darkens the echoes");
        noiseButton.setTooltip ("Adds tape hiss");

        lamp.setTooltip ("Lights when the input drives the tape above its nominal level");
        content.addAndMakeVisible (lamp);

        modelBinding.onParameterChanged = [this] { showModel(); };
        slideDelayBinding.onParameterChanged = [this] { showHeads(); };
        syncBinding.onParameterChanged = [this] { showSync(); showHeads(); };
        modeBinding.onParameterChanged = [this] { repeatRateSlider.updateText(); showHeads(); };
        divisionBinding.onParameterChanged = [this] { showHeads(); };
        repeatRateBinding.onParameterChanged = [this] { showHeads(); };

        // The hardware's knobs as on its panel; Curve's own keep Curve's
        for (auto* slider : panelKnobs())
            slider->setLookAndFeel (&knobLook);
        longBinding.onParameterChanged = [this] { repeatRateSlider.updateText(); };
        showModel();
        openAtBaseSize();
        timerCallback();
        startTimerHz (15);
    }

    ~TapeEchoEditor() override
    {
        stopTimer();
        headSlider.setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        colourPanelKnobs();

        if (isReduced())
        {
            layoutLiveControls ({ { { repeatRateSlider, repeatRateLabel }, { divisionSlider, divisionLabel },
                                    { delaySlider, delayLabel }, { slideDivisionSlider, slideDivisionLabel } },
                                  { { intensitySlider, intensityLabel }, { sustainSlider, sustainLabel } },
                                  { { echoSlider, echoLabel }, { echoVolumeSlider, echoVolumeLabel } } });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));
        Curve::Faceplate::Layout::placeTabs ({ &headsButton, &slidingButton }, width, 100);
        const bool sliding = isSliding();

        // The hardware's panel: the tape's path and Mode's dial on its black part, its controls
        // on the green below; Curve's own below the panel
        const juce::Rectangle<int> deck (10, deckTop, width - 20, 104);
        machine.setBounds (content.getLocalBounds());
        const juce::Rectangle<int> well (14, deckTop + 4, width - 28 - (sliding ? 0 : dialArea), 96 - 6);
        machine.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom), deck, well);
        machine.toBack();
        headSlider.setBounds (well.withTrimmedLeft (Machine::slideLeft - SlideLook::grip).withTrimmedRight (Machine::slideRight - SlideLook::grip));

        const juce::Point<int> dial (deck.getRight() - dialArea / 2, deck.getY() + 58);
        modeDial.setBounds (juce::Rectangle<int> (52, 52).withCentre (dial));
        modeLabel.setBounds (juce::Rectangle<int> (50, 12).withCentre (dial.translated (0, 36)));
        for (size_t i = 0; i < modeButtons.size(); ++i)
        {
            // Each name at its position round the dial, the longer ones a little further out
            const float angle = -dialSweep + 2.0f * dialSweep * (float) i / (float) (modeButtons.size() - 1);
            const juce::Point<int> at (dial.x + juce::roundToInt (48.0f * std::sin (angle)),
                                       dial.y - juce::roundToInt (40.0f * std::cos (angle)));
            const int w = juce::String (TapeEchoDsp::modeNames[i]).length() > 3 ? 36 : (juce::String (TapeEchoDsp::modeNames[i]).length() > 1 ? 28 : 18);
            modeButtons[i].setBounds (juce::Rectangle<int> (w, 15).withCentre (at));
        }

        // The hardware's controls in a row, then Curve's own below
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int top, int size)
        {
            const int left = 10 + slot * slotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth, size);
        };

        place (inputSlider, inputLabel, 0, knobsTop, 80);
        place (repeatRateSlider, repeatRateLabel, 1, knobsTop, 80);
        place (divisionSlider, divisionLabel, 1, knobsTop, 80);
        place (intensitySlider, intensityLabel, 2, knobsTop, 80);
        place (echoSlider, echoLabel, 3, knobsTop, 80);
        place (bassSlider, bassLabel, 4, knobsTop, 80);
        place (trebleSlider, trebleLabel, 5, knobsTop, 80);
        lamp.setBounds (10 + slotWidth - 22, knobsTop, 16, 16);

        // The sliding head's four, with Bright beside them, wider apart
        constexpr int wideSlot = 90;
        const auto placeWide = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            Curve::Faceplate::Layout::placeKnob (slider, label, 10 + slot * wideSlot, knobsTop, wideSlot, 80);
        };
        placeWide (delaySlider, delayLabel, 0);
        placeWide (slideDivisionSlider, slideDivisionLabel, 0);
        placeWide (sustainSlider, sustainLabel, 1);
        placeWide (echoVolumeSlider, echoVolumeLabel, 2);
        placeWide (recordLevelSlider, recordLevelLabel, 3);
        brightButton.setBounds (10 + 4 * wideSlot + 8, knobsTop + 38, 76, 22);

        // The switches in two columns
        const int ownTop = panelBottom + Curve::Faceplate::Layout::belowGap;
        noiseButton.setBounds (14, ownTop + 8, slotWidth - 4, 22);
        syncButton.setBounds (14 + slotWidth, ownTop + 8, slotWidth - 4, 22);
        longButton.setBounds (14, ownTop + 34, slotWidth - 4, 22);
        place (wearSlider, wearLabel, 2, ownTop, Curve::Faceplate::Layout::ownKnobHeight);
        place (darkeningSlider, darkeningLabel, 3, ownTop, Curve::Faceplate::Layout::ownKnobHeight);
        place (mixSlider, mixLabel, 4, ownTop, Curve::Faceplate::Layout::ownKnobHeight);
    }

private:
    bool isSliding() const { return node.getModel() == TapeEchoNode::slidingHead; }

    std::array<juce::Slider*, 12> panelKnobs()
    {
        return { &inputSlider, &repeatRateSlider, &divisionSlider, &intensitySlider, &echoSlider, &bassSlider, &trebleSlider,
                 &delaySlider, &slideDivisionSlider, &sustainSlider, &echoVolumeSlider, &recordLevelSlider };
    }

    /** Cream on the panel, their values without boxes; as every effect's among the live controls. */
    void colourPanelKnobs()
    {
        const bool onPanel = ! isReduced();
        for (auto* slider : panelKnobs())
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, onPanel ? cream : accent);
            if (onPanel)
            {
                slider->setColour (juce::Slider::textBoxTextColourId, cream);
                slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            }
            else
            {
                slider->removeColour (juce::Slider::textBoxTextColourId);
                slider->removeColour (juce::Slider::textBoxOutlineColourId);
            }
        }
        for (auto* label : { &inputLabel, &repeatRateLabel, &divisionLabel, &intensityLabel, &echoLabel, &bassLabel, &trebleLabel,
                             &delayLabel, &slideDivisionLabel, &sustainLabel, &echoVolumeLabel, &recordLevelLabel })
            label->setColour (juce::Label::textColourId, onPanel ? cream : Curve::Colours::dimText);
    }

    static constexpr int slotWidth = 75;   // six slots across the base width
    static constexpr int baseWidth = 20 + 6 * slotWidth;
    static constexpr int deckTop = 72, knobsTop = deckTop + 114;   // under the models' tabs
    static constexpr int panelBottom = 288, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr int dialArea = 130;   // the black part's right end, round Mode's dial
    static constexpr float dialSweep = 2.1f;   // the dial's end positions, in radians from the top
    juce::Colour accent { lampGreen };

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    /** The controls the model has, in its colours. */
    void showModel()
    {
        const bool sliding = isSliding();
        accent = sliding ? pointerRed : lampGreen;
        setAccent (accent);
        setCompactName (sliding ? "Sliding Head Echo" : "Tape Echo");
        machine.setAccent (accent);
        machine.setSliding (sliding);

        for (auto* slider : { &wearSlider, &darkeningSlider, &mixSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
            slider->setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        }
        for (auto* slider : panelKnobs())
            slider->setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        for (auto* b : { &syncButton, &noiseButton, &longButton, &brightButton })
            b->setColour (juce::ToggleButton::tickColourId, accent);
        for (auto* b : { &headsButton, &slidingButton })
            b->setColour (juce::TextButton::buttonOnColourId, accent);

        for (auto* c : std::initializer_list<juce::Component*> { &inputSlider, &inputLabel, &intensitySlider, &intensityLabel, &echoSlider, &echoLabel,
                                                                 &bassSlider, &bassLabel, &trebleSlider, &trebleLabel, &darkeningSlider, &darkeningLabel,
                                                                 &mixSlider, &mixLabel, &longButton, &lamp, &modeDial, &modeLabel })
            c->setVisible (! sliding);
        for (auto& b : modeButtons)
            b.setVisible (! sliding);
        for (auto* c : std::initializer_list<juce::Component*> { &sustainSlider, &sustainLabel, &echoVolumeSlider, &echoVolumeLabel,
                                                                 &recordLevelSlider, &recordLevelLabel, &brightButton })
            c->setVisible (sliding);

        showSync();
        showHeads();
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3), liveNarrowSize (3));   // lays them out again
    }

    void showSync()
    {
        const bool synced = node.getSyncParameter().isOn(), sliding = isSliding();
        longButton.setEnabled (! synced);   // the note sets the speed
        longButton.setTooltip (synced ? "Not available with Sync on"
                                      : "Doubles the delay and darkens the echoes");
        syncButton.setTooltip (sliding ? "Follows the tempo: Echo Delay becomes a note value"
                                       : "Follows the tempo: Repeat Rate becomes a note value");
        const auto show = [] (juce::Slider& slider, juce::Label& label, bool shouldShow)
        {
            slider.setVisible (shouldShow);
            label.setVisible (shouldShow);
        };
        show (repeatRateSlider, repeatRateLabel, ! sliding && ! synced);
        show (divisionSlider, divisionLabel, ! sliding && synced);
        show (delaySlider, delayLabel, sliding && ! synced);
        show (slideDivisionSlider, slideDivisionLabel, sliding && synced);
        headSlider.setVisible (sliding && ! synced);   // the note moves the head

        for (auto& b : modeButtons)
            b.setTooltip (synced ? "Which playback heads are on, at half (1), one (2) and one and a half (3) times the note"
                                 : "Which playback heads are on; head 1 is the shortest delay, head 3 the longest");
    }

    /** The lit heads, and their delays where the settings put them: not the motor's on its way there. */
    void showHeads()
    {
        if (isSliding())
        {
            machine.setDelays ({ juce::roundToInt (node.getSlideDelayMs()), 0, 0 }, node.getSyncLimit());
            return;
        }

        const int heads = TapeEchoDsp::modeHeads[(size_t) juce::jlimit (0, 6, node.getModeParameter().getIndex())];
        machine.setHeads (heads);

        std::array<int, 3> ms {};
        for (size_t k = 0; k < 3; ++k)
            if (((heads >> k) & 1) != 0)
                ms[k] = juce::roundToInt (node.getSetDelayMs (k));
        machine.setDelays (ms, node.getSyncLimit());
    }

    void timerCallback() override
    {
        showHeads();   // the tempo and the settings; repaints only on a change
        lamp.setLit (node.isPeakLit());
    }

    TapeEchoNode& node;
    Curve::Faceplate::KnobLook knobLook;   // before the sliders, so it outlives them
    SlideLook slideLook;
    Machine machine;
    juce::Label titleLabel, modeLabel;
    juce::TextButton headsButton { "Three Heads" }, slidingButton { "Sliding Head" };
    std::array<juce::TextButton, 7> modeButtons;
    juce::ToggleButton syncButton { "Sync" }, noiseButton { "Noise" }, longButton { "Long" }, brightButton { "Bright" };
    juce::Slider delaySlider, slideDivisionSlider, sustainSlider, echoVolumeSlider, recordLevelSlider, headSlider;
    juce::Label delayLabel, slideDivisionLabel, sustainLabel, echoVolumeLabel, recordLevelLabel;
    juce::Slider inputSlider, repeatRateSlider, divisionSlider, intensitySlider, echoSlider, bassSlider, trebleSlider, wearSlider,
                 darkeningSlider, mixSlider;
    juce::Slider modeDial;
    juce::Label inputLabel, repeatRateLabel, divisionLabel, intensityLabel, echoLabel, bassLabel, trebleLabel, wearLabel,
                darkeningLabel, mixLabel;
    PeakLamp lamp;

    InternalChoiceButtonsBinding modeBinding { node.getModeParameter(),
                                               { &modeButtons[0], &modeButtons[1], &modeButtons[2], &modeButtons[3],
                                                 &modeButtons[4], &modeButtons[5], &modeButtons[6] }, 1 };
    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &headsButton, &slidingButton }, 2 };
    InternalSliderBinding slideDelayBinding { node.getSlideDelayParameter(), delaySlider };
    InternalSliderBinding headBinding       { node.getSlideDelayParameter(), headSlider };
    InternalSliderBinding slideDivisionBinding { node.getDivisionParameter(), slideDivisionSlider };
    InternalSliderBinding sustainBinding    { node.getSustainParameter(), sustainSlider };
    InternalSliderBinding echoVolumeBinding { node.getEchoVolumeParameter(), echoVolumeSlider };
    InternalSliderBinding recordLevelBinding { node.getRecordLevelParameter(), recordLevelSlider };
    InternalButtonBinding brightBinding     { node.getBrightParameter(), brightButton };
    InternalSliderBinding modeDialBinding   { node.getModeParameter(), modeDial };
    InternalSliderBinding inputBinding      { node.getInputParameter(), inputSlider };
    InternalSliderBinding repeatRateBinding { node.getRepeatRateParameter(), repeatRateSlider };
    InternalSliderBinding divisionBinding   { node.getDivisionParameter(), divisionSlider };
    InternalSliderBinding intensityBinding  { node.getIntensityParameter(), intensitySlider };
    InternalSliderBinding echoBinding       { node.getEchoParameter(), echoSlider };
    InternalSliderBinding bassBinding       { node.getBassParameter(), bassSlider };
    InternalSliderBinding trebleBinding     { node.getTrebleParameter(), trebleSlider };
    InternalSliderBinding wearBinding       { node.getWearParameter(), wearSlider };
    InternalSliderBinding darkeningBinding  { node.getDarkeningParameter(), darkeningSlider };
    InternalSliderBinding mixBinding        { node.getMixParameter(), mixSlider };
    InternalButtonBinding syncBinding       { node.getSyncParameter(), syncButton };
    InternalButtonBinding noiseBinding      { node.getNoiseParameter(), noiseButton };
    InternalButtonBinding longBinding       { node.getLongParameter(), longButton };
    InternalButtonBinding bypassBinding     { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* TapeEchoNode::createEditor()
{
    return new TapeEchoEditor (*this);
}
