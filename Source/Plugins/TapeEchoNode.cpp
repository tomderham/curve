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

#include "TapeEchoNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"

namespace
{
    // The hardware's finish: a muted green panel with cream lettering
    const juce::Colour panelGreen { 0xff48664f }, cream { 0xffeae6d2 }, lampGreen { 0xff9fce8c };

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
        heads at their spacing. The heads Mode selects are lit.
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
            whether Sync's note is held at a limit. */
        void setDelays (std::array<int, 3> ms, bool isHeld)
        {
            if (delays != ms || held != isHeld)
            {
                delays = ms;
                held = isHeld;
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

        void setAccent (juce::Colour c) { accent = c; }

        void paint (juce::Graphics& g) override
        {
            if (panel.isEmpty())
                return;

            // The unit's front: a green control panel, its top part black, a bright trim between
            Curve::Faceplate::drawPanel (g, panel.toFloat(), panelGreen);
            g.setColour (juce::Colour (0xff17181b));
            g.fillRoundedRectangle (deck.toFloat(), 5.0f);
            g.setColour (cream.withAlpha (0.75f));
            g.fillRect (juce::Rectangle<float> ((float) deck.getX(), (float) deck.getBottom() + 3.0f, (float) deck.getWidth(), 1.0f));
            Curve::Faceplate::drawWell (g, well.toFloat());
            juce::Graphics::ScopedSaveState state (g);
            juce::Path inside;
            inside.addRoundedRectangle (well.toFloat().reduced (1.0f), 5.0f);
            g.reduceClipRegion (inside);
            drawTapePath (g, well.toFloat().reduced (8.0f, 4.0f));
        }

    private:
        void drawTapePath (juce::Graphics& g, juce::Rectangle<float> area)
        {
            // Seen from the front, as in the service notes' head alignment figure: the heads'
            // faces, the tape across their middle. Along the tape, in head 1's distances from
            // the record head: the erase head before it, the playback heads at their spacing
            constexpr float from = -1.6f, to = 3.45f, eraseAt = -1.0f;
            const auto xAt = [&] (double d) { return area.getX() + (float) ((d - from) / (to - from)) * area.getWidth(); };

            const float headTop = area.getY() + 15.0f, headHeight = 31.0f, headWidth = 22.0f;
            const float tapeHeight = 11.0f, tapeTop = headTop + (headHeight - tapeHeight) / 2.0f;
            const float labelTop = headTop + headHeight + 1.0f;

            // The heads: a face with its gap down the middle, in a shield
            const auto head = [&] (float at, const juce::String& label, bool isLit, int ms = 0)
            {
                const auto body = juce::Rectangle<float> (headWidth, headHeight).withCentre ({ xAt (at), headTop + headHeight / 2.0f });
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

                g.setColour (isLit ? accent : Curve::Colours::dimText);
                g.setFont (juce::FontOptions (10.0f));
                g.drawText (label, juce::Rectangle<float> (44.0f, 12.0f).withCentre ({ body.getCentreX(), labelTop + 6.0f }),
                            juce::Justification::centred, false);
                if (ms > 0)
                {
                    g.setColour (held ? juce::Colour (0xfff0a040) : cream);
                    g.drawText (juce::String (ms) + " ms" + (held ? " max" : ""),
                                juce::Rectangle<float> (60.0f, 12.0f).withCentre ({ body.getCentreX(), labelTop + 18.0f }),
                                juce::Justification::centred, false);
                }
            };
            head (eraseAt, "Erase", false);
            head (0.0f, "Record", true);
            for (int k = 0; k < 3; ++k)
                head ((float) TapeEchoDsp::headRatios[(size_t) k], juce::String (k + 1), ((lit >> k) & 1) != 0, delays[(size_t) k]);

            // The tape across them, edge to edge of the window
            const auto tape = juce::Rectangle<float> (area.getX() - 10.0f, tapeTop, area.getWidth() + 20.0f, tapeHeight);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRect (tape.translated (0.0f, 1.0f));
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6a4b35), tape.getY(), juce::Colour (0xff3b2a1e), tape.getBottom()));
            g.fillRect (tape);
            g.setColour (juce::Colour (0xffb08a66).withAlpha (0.45f));
            g.drawHorizontalLine (juce::roundToInt (tape.getY() + 1.0f), tape.getX(), tape.getRight());
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawHorizontalLine (juce::roundToInt (tape.getBottom() - 1.0f), tape.getX(), tape.getRight());
        }

        juce::Rectangle<int> panel, deck, well;
        std::array<int, 3> delays {};
        bool held = false;
        int lit = 0;
        juce::Colour accent;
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
        machine.setAccent (accent);
        content.addAndMakeVisible (machine);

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

        for (auto* b : { &syncButton, &noiseButton, &longButton })
            content.addAndMakeVisible (b);
        longButton.setTooltip ("Doubles the delay and darkens the echoes");
        syncButton.setTooltip ("Follows the tempo: Repeat Rate becomes a note value");
        noiseButton.setTooltip ("Adds tape hiss");

        lamp.setTooltip ("Lights when the input drives the tape above its nominal level");
        content.addAndMakeVisible (lamp);

        for (auto* slider : { &inputSlider, &repeatRateSlider, &divisionSlider, &intensitySlider, &echoSlider,
                              &bassSlider, &trebleSlider, &wearSlider, &darkeningSlider, &mixSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
            slider->setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        }
        for (auto* b : { &syncButton, &noiseButton, &longButton })
            b->setColour (juce::ToggleButton::tickColourId, accent);
        setAccent (accent);
        setCompactName ("Tape Echo");

        syncBinding.onParameterChanged = [this] { showSync(); };
        modeBinding.onParameterChanged = [this] { repeatRateSlider.updateText(); showHeads(); };
        divisionBinding.onParameterChanged = [this] { showHeads(); };
        repeatRateBinding.onParameterChanged = [this] { showHeads(); };
        showHeads();

        // The hardware's knobs as on its panel; Curve's own keep Curve's
        for (auto* slider : panelKnobs())
            slider->setLookAndFeel (&knobLook);
        longBinding.onParameterChanged = [this] { repeatRateSlider.updateText(); };
        showSync();
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3), liveNarrowSize (3));
        openAtBaseSize();
        timerCallback();
        startTimerHz (15);
    }

    ~TapeEchoEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        colourPanelKnobs();

        if (isReduced())
        {
            layoutLiveControls ({ { { repeatRateSlider, repeatRateLabel }, { divisionSlider, divisionLabel } },
                                  { { intensitySlider, intensityLabel } },
                                  { { echoSlider, echoLabel } } });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        // The hardware's panel: the tape's path and Mode's dial on its black part, its controls
        // on the green below; Curve's own below the panel
        const juce::Rectangle<int> deck (10, 42, width - 20, 104);
        machine.setBounds (content.getLocalBounds());
        machine.setAreas ({ 6, 38, width - 12, 220 }, deck, { 14, 46, width - 28 - dialArea, 96 - 6 });
        machine.toBack();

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

        place (inputSlider, inputLabel, 0, 156, 80);
        place (repeatRateSlider, repeatRateLabel, 1, 156, 80);
        place (divisionSlider, divisionLabel, 1, 156, 80);
        place (intensitySlider, intensityLabel, 2, 156, 80);
        place (echoSlider, echoLabel, 3, 156, 80);
        place (bassSlider, bassLabel, 4, 156, 80);
        place (trebleSlider, trebleLabel, 5, 156, 80);
        lamp.setBounds (10 + slotWidth - 22, 156, 16, 16);

        // The switches in two columns
        noiseButton.setBounds (14, 274, slotWidth - 4, 22);
        syncButton.setBounds (14 + slotWidth, 274, slotWidth - 4, 22);
        longButton.setBounds (14, 300, slotWidth - 4, 22);
        place (wearSlider, wearLabel, 2, 266, Curve::Faceplate::Layout::ownKnobHeight);
        place (darkeningSlider, darkeningLabel, 3, 266, Curve::Faceplate::Layout::ownKnobHeight);
        place (mixSlider, mixLabel, 4, 266, Curve::Faceplate::Layout::ownKnobHeight);
    }

private:
    std::array<juce::Slider*, 7> panelKnobs()
    {
        return { &inputSlider, &repeatRateSlider, &divisionSlider, &intensitySlider, &echoSlider, &bassSlider, &trebleSlider };
    }

    /** Cream on the green panel, their values without boxes; as every effect's among the live controls. */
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
        for (auto* label : { &inputLabel, &repeatRateLabel, &divisionLabel, &intensityLabel, &echoLabel, &bassLabel, &trebleLabel })
            label->setColour (juce::Label::textColourId, onPanel ? cream : Curve::Colours::dimText);
    }

    static constexpr int slotWidth = 75;   // six slots across the base width
    static constexpr int baseWidth = 20 + 6 * slotWidth;
    static constexpr int panelBottom = 258, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr int dialArea = 130;   // the black part's right end, round Mode's dial
    static constexpr float dialSweep = 2.1f;   // the dial's end positions, in radians from the top
    const juce::Colour accent { lampGreen };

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

    void showSync()
    {
        const bool synced = node.getSyncParameter().isOn();
        longButton.setEnabled (! synced);   // the note sets the speed
        longButton.setTooltip (synced ? "Not available with Sync on"
                                      : "Doubles the delay and darkens the echoes");
        repeatRateSlider.setVisible (! synced);
        repeatRateLabel.setVisible (! synced);
        divisionSlider.setVisible (synced);
        divisionLabel.setVisible (synced);

        for (auto& b : modeButtons)
            b.setTooltip (synced ? "Which playback heads are on, at half (1), one (2) and one and a half (3) times the note"
                                 : "Which playback heads are on; head 1 is the shortest delay, head 3 the longest");
    }

    /** The lit heads, and their delays where the settings put them: not the motor's on its way there. */
    void showHeads()
    {
        const int heads = TapeEchoDsp::modeHeads[(size_t) juce::jlimit (0, 6, node.getModeParameter().getIndex())];
        machine.setHeads (heads);

        std::array<int, 3> ms {};
        for (size_t k = 0; k < 3; ++k)
            if (((heads >> k) & 1) != 0)
                ms[k] = juce::roundToInt (node.getSetDelayMs (k));
        machine.setDelays (ms, node.isSyncHeld());
    }

    void timerCallback() override
    {
        showHeads();   // the tempo and the settings; repaints only on a change
        lamp.setLit (node.isPeakLit());
    }

    TapeEchoNode& node;
    Curve::Faceplate::KnobLook knobLook;   // before the sliders, so it outlives them
    Machine machine;
    juce::Label titleLabel, modeLabel;
    std::array<juce::TextButton, 7> modeButtons;
    juce::ToggleButton syncButton { "Sync" }, noiseButton { "Noise" }, longButton { "Long" };
    juce::Slider inputSlider, repeatRateSlider, divisionSlider, intensitySlider, echoSlider, bassSlider, trebleSlider, wearSlider,
                 darkeningSlider, mixSlider;
    juce::Slider modeDial;
    juce::Label inputLabel, repeatRateLabel, divisionLabel, intensityLabel, echoLabel, bassLabel, trebleLabel, wearLabel,
                darkeningLabel, mixLabel;
    PeakLamp lamp;

    InternalChoiceButtonsBinding modeBinding { node.getModeParameter(),
                                               { &modeButtons[0], &modeButtons[1], &modeButtons[2], &modeButtons[3],
                                                 &modeButtons[4], &modeButtons[5], &modeButtons[6] }, 1 };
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

//==============================================================================
namespace
{
    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    /** Bass and Treble: shown from -10 to +10 around flat at 50%, as the hardware's panel is. */
    std::unique_ptr<InternalParameter> makeTone (const juce::String& id, const juce::String& name)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v)
        {
            return InternalParameter::withSign ((v - 50.0f) / 5.0f, {});
        };
        options.textToValue = [] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            return juce::jlimit (0.0f, 100.0f, 50.0f + 5.0f * t.getFloatValue());
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> TapeEchoNode::makeFactoryPresets()
{
    return {
        { "Slapback",          { { "mode", "1" }, { "repeatRate", 80.0 }, { "intensity", 15.0 }, { "echo", 55.0 } } },
        { "Classic Echo",      { { "mode", "2" }, { "repeatRate", 50.0 }, { "intensity", 40.0 }, { "echo", 60.0 } } },
        { "Long Repeats",      { { "mode", "3" }, { "repeatRate", 35.0 }, { "intensity", 55.0 }, { "echo", 60.0 } } },
        { "Rhythmic Heads",    { { "mode", "1+2+3" }, { "repeatRate", 45.0 }, { "intensity", 35.0 }, { "echo", 55.0 } } },
        { "Dub Echo",          { { "mode", "2+3" }, { "repeatRate", 40.0 }, { "intensity", 75.0 }, { "echo", 70.0 }, { "bass", 60.0 },
                                 { "treble", 40.0 }, { "darkening", 60.0 } } },
        { "Worn Tape",         { { "mode", "2" }, { "repeatRate", 45.0 }, { "intensity", 45.0 }, { "tapeWear", 75.0 }, { "darkening", 50.0 },
                                 { "noise", true } } },
        { "Runaway",           { { "mode", "1+3" }, { "repeatRate", 50.0 }, { "intensity", 97.0 }, { "echo", 65.0 } } },
        { "Long Tape Ambience", { { "mode", "1+2+3" }, { "long", true }, { "repeatRate", 40.0 }, { "intensity", 60.0 }, { "echo", 55.0 },
                                  { "darkening", 40.0 } } },
        { "Quarter Note Sync", { { "mode", "2" }, { "sync", true }, { "division", "1/4" }, { "intensity", 40.0 } } },
    };
}

TapeEchoNode::TapeEchoNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto input = makePercent ("input", "Input", (float) (100.0 * TapeEchoDsp::defaultInput));
    inputParam = input.get();
    addHostedParameter (std::move (input));

    juce::StringArray modes;
    for (const auto* m : TapeEchoDsp::modeNames)
        modes.add (m);
    auto mode = InternalParameter::makeChoice ("mode", "Mode", modes, 0);
    modeParam = mode.get();
    addHostedParameter (std::move (mode));

    {
        // Shown as the shortest selected head's delay; typing ms finds the position
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [this] (float v)
        {
            const double ratio = TapeEchoDsp::shortestRatio (modeParam != nullptr ? modeParam->getIndex() : 0) * longFactor();
            return juce::String (juce::roundToInt (1000.0 * ratio * TapeEchoDsp::repeatRateDelay (v / 100.0))) + " ms";
        };
        options.textToValue = [this] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            const double ratio = TapeEchoDsp::shortestRatio (modeParam != nullptr ? modeParam->getIndex() : 0) * longFactor();
            const double want = 0.001 * t.getDoubleValue() / ratio;
            double low = 0.0, high = 1.0;   // the delay falls as the rate rises
            for (int i = 0; i < 40; ++i)
            {
                const double mid = 0.5 * (low + high);
                (TapeEchoDsp::repeatRateDelay (mid) > want ? low : high) = mid;
            }
            return (float) (50.0 * (low + high));
        };
        auto rate = std::make_unique<InternalParameter> ("repeatRate", "Repeat Rate", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, options);
        repeatRateParam = rate.get();
        addHostedParameter (std::move (rate));
    }

    auto intensity = makePercent ("intensity", "Intensity", 40.0f);
    intensityParam = intensity.get();
    addHostedParameter (std::move (intensity));

    auto echo = makePercent ("echo", "Echo", 60.0f);
    echoParam = echo.get();
    addHostedParameter (std::move (echo));

    auto bass = makeTone ("bass", "Bass");
    bassParam = bass.get();
    addHostedParameter (std::move (bass));

    auto treble = makeTone ("treble", "Treble");
    trebleParam = treble.get();
    addHostedParameter (std::move (treble));

    auto wear = makePercent ("tapeWear", "Tape Wear", 20.0f);
    wearParam = wear.get();
    addHostedParameter (std::move (wear));

    auto darkening = makePercent ("darkening", "Darkening", (float) (100.0 * TapeEchoDsp::defaultDarkening));
    darkeningParam = darkening.get();
    addHostedParameter (std::move (darkening));

    auto mix = makePercent ("mix", "Mix", 50.0f);
    mixParam = mix.get();
    addHostedParameter (std::move (mix));

    auto noise = InternalParameter::makeBool ("noise", "Noise", false);
    noiseParam = noise.get();
    addHostedParameter (std::move (noise));

    auto sync = InternalParameter::makeBool ("sync", "Sync", false);
    syncParam = sync.get();
    addHostedParameter (std::move (sync));

    auto longTape = InternalParameter::makeBool ("long", "Long", false);
    longParam = longTape.get();
    addHostedParameter (std::move (longTape));

    juce::StringArray divisions;
    for (const auto& d : TremoloDsp::syncDivisions())
        divisions.add (d.name);
    auto division = InternalParameter::makeChoice ("division", "Division", divisions, defaultDivision);
    divisionParam = division.get();
    addHostedParameter (std::move (division));

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    presets.attach (*this);
}

TapeEchoNode::~TapeEchoNode() = default;

double TapeEchoNode::getSetDelayMs (size_t head) const
{
    if (syncParam->isOn())
    {
        const int index = juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex());
        const double seconds = TremoloDsp::syncDivisions()[(size_t) index].quarterNotes * 60.0 / currentBpm.load();
        const double headOne = juce::jlimit (TapeEchoDsp::syncShortestDelay, TapeEchoDsp::syncLongestDelay, seconds / TapeEchoDsp::syncRatios[1]);
        return 1000.0 * headOne * TapeEchoDsp::syncRatios[head];
    }

    return 1000.0 * longFactor() * TapeEchoDsp::repeatRateDelay (repeatRateParam->get() / 100.0) * TapeEchoDsp::headRatios[head];
}

bool TapeEchoNode::isSyncHeld() const
{
    if (! syncParam->isOn())
        return false;

    const int index = juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex());
    return ! TapeEchoDsp::TapeEcho::syncInRange (TremoloDsp::syncDivisions()[(size_t) index].quarterNotes * 60.0 / currentBpm.load());
}

void TapeEchoNode::updateControls (double bpm)
{
    TapeEchoDsp::Controls c;
    c.input = inputParam->get() / 100.0;
    c.mode = modeParam->getIndex();
    c.repeatRate = repeatRateParam->get() / 100.0;
    c.intensity = intensityParam->get() / 100.0;
    c.echo = echoParam->get() / 100.0;
    c.bass = bassParam->get() / 100.0;
    c.treble = trebleParam->get() / 100.0;
    c.wear = wearParam->get() / 100.0;
    c.mix = mixParam->get() / 100.0;
    c.darkening = darkeningParam->get() / 100.0;
    c.noise = noiseParam->isOn();
    c.longTape = longParam->isOn() && ! syncParam->isOn();   // synced, the note sets the speed

    if (syncParam->isOn())
    {
        const int index = juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex());
        c.syncSeconds = TremoloDsp::syncDivisions()[(size_t) index].quarterNotes * 60.0 / bpm;
    }

    engine.setControls (c);
}

void TapeEchoNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int channels = juce::jmax (1, getTotalNumInputChannels());

    updateControls (120.0);
    engine.prepare (currentSampleRate, channels);   // works out its calibration and loss filters, off the audio thread
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    partPointers.assign ((size_t) juce::jmax (channels, getTotalNumOutputChannels()), nullptr);
}

void TapeEchoNode::releaseResources()
{
}

void TapeEchoNode::reset()
{
    engine.reset();
}

void TapeEchoNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

    updateControls (bpm);
    currentBpm.store (bpm);

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: blank tape
    if (! bypassed && bypassMix >= 1.0f)
        engine.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        engine.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0 || (int) partPointers.size() < numChannels)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        for (int ch = 0; ch < numChannels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        engine.process (partPointers.data(), numChannels, length);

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

juce::AudioProcessorEditor* TapeEchoNode::createEditor()
{
    return new TapeEchoEditor (*this);
}

bool TapeEchoNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void TapeEchoNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Tape Echo";
    description.uniqueId = 0x54504543; // "TPEC"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void TapeEchoNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("TAPE_ECHO_SETTINGS");
    xml.setAttribute ("input", (double) inputParam->get());
    xml.setAttribute ("mode", TapeEchoDsp::modeNames[(size_t) juce::jlimit (0, 6, modeParam->getIndex())]);
    xml.setAttribute ("repeatRate", (double) repeatRateParam->get());
    xml.setAttribute ("intensity", (double) intensityParam->get());
    xml.setAttribute ("echo", (double) echoParam->get());
    xml.setAttribute ("bass", (double) bassParam->get());
    xml.setAttribute ("treble", (double) trebleParam->get());
    xml.setAttribute ("tapeWear", (double) wearParam->get());
    xml.setAttribute ("darkening", (double) darkeningParam->get());
    xml.setAttribute ("mix", (double) mixParam->get());
    xml.setAttribute ("noise", noiseParam->isOn());
    xml.setAttribute ("sync", syncParam->isOn());
    xml.setAttribute ("long", longParam->isOn());
    xml.setAttribute ("division", TremoloDsp::syncDivisions()[(size_t) juce::jlimit (0, (int) TremoloDsp::syncDivisions().size() - 1, divisionParam->getIndex())].name);
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void TapeEchoNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("TAPE_ECHO_SETTINGS"))
        {
            inputParam->set ((float) xml->getDoubleAttribute ("input", 100.0 * TapeEchoDsp::defaultInput));

            const auto modeName = xml->getStringAttribute ("mode", "1");
            int mode = 0;
            for (size_t i = 0; i < TapeEchoDsp::modeNames.size(); ++i)
                if (modeName == TapeEchoDsp::modeNames[i])
                    mode = (int) i;
            modeParam->set ((float) mode);

            repeatRateParam->set ((float) xml->getDoubleAttribute ("repeatRate", 50.0));
            intensityParam->set ((float) xml->getDoubleAttribute ("intensity", 40.0));
            echoParam->set ((float) xml->getDoubleAttribute ("echo", 60.0));
            bassParam->set ((float) xml->getDoubleAttribute ("bass", 50.0));
            trebleParam->set ((float) xml->getDoubleAttribute ("treble", 50.0));
            wearParam->set ((float) xml->getDoubleAttribute ("tapeWear", 20.0));
            darkeningParam->set ((float) xml->getDoubleAttribute ("darkening", 100.0 * TapeEchoDsp::defaultDarkening));
            mixParam->set ((float) xml->getDoubleAttribute ("mix", 50.0));
            noiseParam->set (xml->getBoolAttribute ("noise", false) ? 1.0f : 0.0f);
            syncParam->set (xml->getBoolAttribute ("sync", false) ? 1.0f : 0.0f);
            longParam->set (xml->getBoolAttribute ("long", false) ? 1.0f : 0.0f);

            const auto divisionName = xml->getStringAttribute ("division", TremoloDsp::syncDivisions()[(size_t) defaultDivision].name);
            int division = defaultDivision;
            for (size_t i = 0; i < TremoloDsp::syncDivisions().size(); ++i)
                if (divisionName == TremoloDsp::syncDivisions()[i].name)
                    division = (int) i;
            divisionParam->set ((float) division);

            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
