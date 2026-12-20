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

// The Pitch window. Shift: Semitones, Cents and Blend, Quality and Latency, what the shift does to A4, and
// Match. Bend: the setting, the engine and Latency, Blend, the treadle (or, with Momentary, a pad to hold and
// the rise and fall times). Octave: Direct, Oct 1, Oct 2 and Range.
// Too small for all that, what's played live: Semitones and Cents, the treadle or pad, or the octave's
// levels, beside the footswitch; smaller still, the footswitch alone.

#include "PitchNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
namespace Palette = Curve::Colours;

const juce::Colour shiftColour { 0xff4fb3bf };   // a cool teal
const juce::Colour bendColour  { 0xffd8443c };   // a pedal red
const juce::Colour octaveColour { 0xff9a7fd1 };  // a violet

juce::String signedText (double v, int decimals)
{
    return (v > 0.0 ? "+" : (v < 0.0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (v), decimals);
}

/** A pad that holds the momentary bend while the mouse is down, and lights while it's engaged by anything
    (a MIDI footswitch too). */
class HoldPad final : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit HoldPad (InternalParameter& p) : parameter (p) {}

    juce::Colour colour = bendColour;
    bool lit = false;

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (lit ? colour : Palette::control);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (lit ? colour.brighter (0.4f) : Palette::edge);
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
        g.setColour (lit ? juce::Colours::white : Palette::text);
        g.setFont (juce::FontOptions (14.0f).withStyle ("Bold"));
        g.drawText ("Hold", r, juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        parameter.beginChangeGesture();
        parameter.set (1.0f);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        parameter.set (0.0f);
        parameter.endChangeGesture();
    }

private:
    InternalParameter& parameter;
};
}

//==============================================================================
class PitchEditor final : public Curve::ScalingEditor,
                          private juce::Timer
{
public:
    explicit PitchEditor (PitchNode& owner)
        : ScalingEditor (owner, baseSizeFor (owner.getModel()).x, baseSizeFor (owner.getModel()).y, Bypass::withSwitch),
          node (owner),
          holdPad (owner.parameter ("engage"))
    {
        titleLabel.setText ("Pitch", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        makeGroup (modelGroup, "model", "", { "Shift", "Bend", "Octave" }, 1,
                   { "Moves the whole signal by semitones and cents: to transpose, or to tune to a backing track",
                     "Bends the pitch with a treadle, adds a harmony that moves with it, or detunes: an expression-pedal pitch effect",
                     "One and two octaves below your note, with no latency: an analog octave divider, for single notes" });

        // Shift
        addKnob ("semitones", "Semitones", "How far to shift, in semitones: up to two octaves either way");
        addKnob ("cents", "Cents", "Fine tuning, in hundredths of a semitone. Match sets it for you");
        addKnob ("blend", "Blend", "");
        makeGroup (qualityGroup, "quality", "Quality", { "Live", "High" }, 2,
                   { "Low latency (5, 10 or 20 ms, as Latency sets), for an instrument you play through it. Copes with chords too; High is cleaner still",
                     "Best quality, on anything, chords and mixes too, but with about 200 ms of latency: for a backing track, where it isn't heard" });
        makeGroup (delayGroup, "delay", "Latency", { "5 ms", "10 ms", "20 ms" }, 4,
                   { "The least latency, for playing through it: a little rougher. Not for Classic, which needs at least 10 ms",
                     "Cleaner: right for guitar",
                     "For bass: the low strings shift cleanly, and Classic follows notes down to a five-string's low B" });

        shiftReadout.setFont (juce::FontOptions (12.0f));
        shiftReadout.setColour (juce::Label::textColourId, Palette::text);
        content.addChildComponent (shiftReadout);

        matchButton.setTooltip ("Listens for up to 20 seconds and sets Cents so this node's input matches the track. "
                                "With a track on the Key pins, it tunes the input to the track; with nothing there, it measures the input itself "
                                "(Pitch on the backing track) and tunes it to A4 = 440 Hz. It assumes your instrument is tuned to A4 = 440 Hz");
        matchButton.onClick = [this]
        {
            if (node.getMatchStatus().state == PitchNode::MatchStatus::State::listening)
                node.stopMatch();
            else
                node.startMatch();
            timerCallback();
        };
        content.addChildComponent (matchButton);

        matchStatus.setFont (juce::FontOptions (11.0f));
        matchStatus.setColour (juce::Label::textColourId, Palette::dimText);
        matchStatus.setJustificationType (juce::Justification::topLeft);
        matchStatus.setMinimumHorizontalScale (1.0f);
        content.addChildComponent (matchStatus);

        // Bend
        settingCaption.setText ("Setting", juce::dontSendNotification);
        styleCaption (settingCaption);
        content.addChildComponent (settingCaption);
        {
            const auto& settings = PitchDsp::Bend::settings();
            for (int i = 0; i < (int) settings.size(); ++i)
            {
                if (i == 0)                                settingBox.addSectionHeading ("Bend");
                if (i == 5)                                settingBox.addSectionHeading ("Harmony");
                if (i == PitchDsp::Bend::detuneShallow)    settingBox.addSectionHeading ("Detune");
                settingBox.addItem (settings[(size_t) i].name, i + 1);
            }
        }
        settingBox.setTooltip ("Bend: the treadle bends from no shift at the heel to the interval at the toe, with no dry sound. "
                               "Harmony: your note plus a voice that moves from one interval at the heel to another at the toe. "
                               "Detune: your note plus a slightly flat copy, for a doubled sound");
        content.addChildComponent (settingBox);
        settingBinding = std::make_unique<InternalComboBoxBinding> (node.parameter ("setting"), settingBox);

        // Octave
        addKnob ("direct", "Direct", "Your own note");
        addKnob ("oct1", "Oct 1", "One octave below your note");
        addKnob ("oct2", "Oct 2", "Two octaves below your note");
        makeGroup (rangeGroup, "range", "Range", { "Guitar", "Bass" }, 5,
                   { "Tracks guitar notes",
                     "Tracks bass notes, down to a five-string's low B: steadier on the low strings" });

        makeGroup (engineGroup, "engine", "Engine", { "Classic", "Chords" }, 3,
                   { "Tracks single notes, with little latency (10 ms, or 20 ms for bass): the classic sound, glitchy on chords",
                     "Copes with chords, with 5, 10 or 20 ms of latency, as Latency sets" });

        addToggle ("momentary", "Momentary", "No treadle: Hold (or a footswitch mapped to Engage) bends to the toe and back, at the Rise and Fall times");
        addKnob ("rise", "Rise", "How long the bend takes to reach the toe");
        addKnob ("fall", "Fall", "How long it takes to come back");

        treadle.setSliderStyle (juce::Slider::LinearVertical);
        treadle.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        treadle.setTooltip ("The treadle: heel at the bottom, toe at the top. Map an expression pedal to it with MIDI Learn");
        content.addChildComponent (treadle);
        treadleBinding = std::make_unique<InternalSliderBinding> (node.parameter ("treadle"), treadle);

        holdPad.setTooltip ("Hold to bend to the toe; let go to come back. A footswitch mapped to Engage does the same");
        content.addChildComponent (holdPad);

        bendReadout.setFont (juce::FontOptions (12.0f));
        bendReadout.setJustificationType (juce::Justification::centred);
        bendReadout.setColour (juce::Label::textColourId, Palette::text);
        content.addChildComponent (bendReadout);

        for (auto* binding : { modelGroup.binding.get(), qualityGroup.binding.get(), engineGroup.binding.get(), delayGroup.binding.get() })
            binding->onParameterChanged = [this] { showModel(); };
        toggles["momentary"]->binding->onParameterChanged = [this] { showModel(); };
        settingBinding->onParameterChanged = [this] { showModel(); };

        showModel();
        setSwitchingSizes ({ 590, 360 }, { 430, 234 });   // as wide and as high as any model
        openAtBaseSize();
        startTimerHz (20);
    }

    ~PitchEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        const auto model = node.getModel();

        if (isReduced())
        {
            if (model == PitchNode::Model::shift)       layoutReducedShift();
            else if (model == PitchNode::Model::octave) layoutReducedOctave();
            else                                        layoutReducedBend();
        }
        else
        {
            titleLabel.setBounds (10, 8, width - 20, 18);
            placeGroup (modelGroup, width / 2 - 150, 30, 300, 22);

            if (model == PitchNode::Model::shift)       layoutShift (width);
            else if (model == PitchNode::Model::octave) layoutOctave (width);
            else                                        layoutBend (width);
        }

        showControls();
    }

private:
    static constexpr int slotWidth = 100;

    static juce::Point<int> baseSizeFor (PitchNode::Model model)
    {
        switch (model)
        {
            case PitchNode::Model::shift:  return { 590, 300 };
            case PitchNode::Model::octave: return { 460, 240 };
            case PitchNode::Model::bend:
            default:                       return { 440, 360 };
        }
    }

    // Reduced: Shift's knobs and the footswitch in a row, or the knobs over the footswitch; Bend's
    // treadle (or pad) beside the footswitch
    static juce::Point<int> reducedSizeFor (PitchNode::Model model)
    {
        switch (model)
        {
            case PitchNode::Model::shift:  return { 330, 144 };
            case PitchNode::Model::octave: return { 430, 144 };
            case PitchNode::Model::bend:
            default:                       return { 250, 234 };
        }
    }

    static juce::Point<int> reducedNarrowSizeFor (PitchNode::Model model)
    {
        return model == PitchNode::Model::shift ? juce::Point<int> { 220, 250 } : juce::Point<int>();
    }

    void layoutShift (int width)
    {
        placeKnob ("semitones", 10, 66, slotWidth, 84);
        placeKnob ("cents", 10 + slotWidth, 66, slotWidth, 84);
        placeKnob ("blend", 10 + 2 * slotWidth, 66, slotWidth, 84);
        qualityGroup.caption.setBounds (326, 84, 140, 16);
        placeGroup (qualityGroup, 326, 100, 140, 22);
        delayGroup.caption.setBounds (326, 128, 150, 16);
        placeGroup (delayGroup, 326, 144, 150, 22);
        shiftReadout.setBounds (10, 172, width - 130, 20);
        matchButton.setBounds (10, 202, 70, 24);
        matchStatus.setBounds (88, 200, width - 98, 48);
        bypassArea = { width - 10 - slotWidth, 66, slotWidth, 124 };
    }

    void layoutReducedShift()
    {
        placeKnob ("semitones", 10, 10, slotWidth, 84);
        placeKnob ("cents", 10 + slotWidth, 10, slotWidth, 84);
        bypassArea = isNarrow() ? juce::Rectangle<int> { 60, 116, slotWidth, 124 }
                                : juce::Rectangle<int> { 20 + 2 * slotWidth, 10, slotWidth, 124 };
    }

    void layoutOctave (int width)
    {
        placeKnob ("direct", 10, 66, slotWidth, 84);
        placeKnob ("oct1", 10 + slotWidth, 66, slotWidth, 84);
        placeKnob ("oct2", 10 + 2 * slotWidth, 66, slotWidth, 84);
        rangeGroup.caption.setBounds (60, 176, 200, 16);
        placeGroup (rangeGroup, 60, 192, 200, 22);
        bypassArea = { width - 10 - slotWidth, 66, slotWidth, 124 };
    }

    void layoutReducedOctave()
    {
        placeKnob ("direct", 10, 10, slotWidth, 84);
        placeKnob ("oct1", 10 + slotWidth, 10, slotWidth, 84);
        placeKnob ("oct2", 10 + 2 * slotWidth, 10, slotWidth, 84);
        bypassArea = { 20 + 3 * slotWidth, 10, slotWidth, 124 };
    }

    void layoutReducedBend()
    {
        placePedal ({ 25, 10, 90, 190 });
        bypassArea = { 140, 40, slotWidth, 124 };
    }

    void placePedal (juce::Rectangle<int> pedal)
    {
        treadle.setBounds (pedal);
        holdPad.setBounds (pedal.withSizeKeepingCentre (90, 120));
        bendReadout.setBounds (pedal.getX() - 20, pedal.getBottom() + 4, pedal.getWidth() + 40, 20);
    }

    void layoutBend (int width)
    {
        settingCaption.setBounds (10, 62, 190, 16);
        settingBox.setBounds (10, 78, 190, 24);
        engineGroup.caption.setBounds (10, 112, 190, 16);
        placeGroup (engineGroup, 10, 128, 190, 22);
        delayGroup.caption.setBounds (10, 158, 190, 16);
        placeGroup (delayGroup, 10, 174, 190, 22);
        toggles["momentary"]->button.setBounds (10, 206, 190, 20);
        placeKnob ("rise", 10, 232, 90, 64);
        placeKnob ("fall", 105, 232, 90, 64);

        placePedal ({ 214, 66, 90, 200 });
        bypassArea = { width - 10 - slotWidth, 66, slotWidth, 124 };
        placeKnob ("blend", width - 10 - slotWidth, 200, slotWidth, 84);
    }

    juce::Rectangle<int> bypassArea;
    juce::Rectangle<int> getBypassArea() const override { return bypassArea; }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<InternalSliderBinding> binding;
    };

    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<InternalButtonBinding> binding;
    };

    struct Group
    {
        juce::Label caption;
        juce::OwnedArray<juce::TextButton> buttons;
        std::unique_ptr<InternalChoiceButtonsBinding> binding;
    };

    static void styleCaption (juce::Label& l)
    {
        l.setFont (juce::FontOptions (11.0f));
        l.setJustificationType (juce::Justification::centred);
        l.setColour (juce::Label::textColourId, Palette::dimText);
    }

    void addKnob (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto k = std::make_unique<Knob>();
        auto& parameter = node.parameter (id);
        k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        k->slider.setTooltip (tooltip);
        k->binding = std::make_unique<InternalSliderBinding> (parameter, k->slider);
        k->slider.setDoubleClickReturnValue (true, parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        content.addChildComponent (k->slider);

        k->label.setText (name, juce::dontSendNotification);
        styleCaption (k->label);
        content.addChildComponent (k->label);
        knobs[id] = std::move (k);
    }

    void addToggle (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto t = std::make_unique<Toggle>();
        t->button.setButtonText (name);
        t->button.setTooltip (tooltip);
        t->binding = std::make_unique<InternalButtonBinding> (node.parameter (id), t->button);
        content.addChildComponent (t->button);
        toggles[id] = std::move (t);
    }

    void makeGroup (Group& g, const juce::String& id, const juce::String& caption, const juce::StringArray& names, int radioGroup, const juce::StringArray& tips)
    {
        g.caption.setText (caption, juce::dontSendNotification);
        styleCaption (g.caption);
        content.addChildComponent (g.caption);

        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = g.buttons.add (new juce::TextButton (names[i]));
            int edges = 0;
            if (i > 0)                 edges |= juce::Button::ConnectedOnLeft;
            if (i < names.size() - 1)  edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->setTooltip (tips[i]);
            content.addChildComponent (b);
        }

        std::vector<juce::Button*> buttons;
        for (auto* b : g.buttons)
            buttons.push_back (b);
        g.binding = std::make_unique<InternalChoiceButtonsBinding> (node.parameter (id), std::move (buttons), radioGroup);
    }

    static void placeGroup (Group& g, int x, int y, int width, int height)
    {
        const int each = width / juce::jmax (1, g.buttons.size());
        for (int i = 0; i < g.buttons.size(); ++i)
            g.buttons[i]->setBounds (x + i * each, y, each, height);
    }

    static void showGroup (Group& g, bool visible)
    {
        g.caption.setVisible (visible && g.caption.getText().isNotEmpty());
        for (auto* b : g.buttons)
            b->setVisible (visible);
    }

    void placeKnob (const juce::String& id, int x, int y, int width, int sliderHeight)
    {
        auto& k = *knobs[id];
        k.label.setBounds (x, y, width, 16);
        k.slider.setBounds (x + 2, y + 16, width - 4, sliderHeight);
    }

    void showKnob (const char* id, bool visible)
    {
        knobs[id]->slider.setVisible (visible);
        knobs[id]->label.setVisible (visible);
    }

    void showModel()
    {
        const auto model = node.getModel();
        const bool isShift = model == PitchNode::Model::shift, isOctave = model == PitchNode::Model::octave;
        const auto colour = isShift ? shiftColour : isOctave ? octaveColour : bendColour;
        setAccent (colour);
        setCompactName (isShift ? "Pitch Shift" : isOctave ? "Octave" : "Pitch Bend");
        setBaseSizes (baseSizeFor (node.getModel()), {}, reducedSizeFor (node.getModel()), reducedNarrowSizeFor (node.getModel()));

        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            k->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto& [id, t] : toggles)
            t->button.setColour (juce::ToggleButton::tickColourId, colour);
        for (auto* g : { &modelGroup, &qualityGroup, &engineGroup, &delayGroup, &rangeGroup })
            for (auto* b : g->buttons)
                b->setColour (juce::TextButton::buttonOnColourId, colour);
        treadle.setColour (juce::Slider::trackColourId, colour);
        treadle.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        holdPad.colour = colour;

        // Latency: Live, Classic and Chords; shown but off for High, and Classic has no 5 ms
        const bool hasLatency = ! isShift || node.parameter ("quality").getIndex() == 0;
        const bool classic = ! isShift && node.parameter ("engine").getIndex() == 0;
        delayGroup.caption.setEnabled (hasLatency);
        for (int i = 0; i < delayGroup.buttons.size(); ++i)
            delayGroup.buttons[i]->setEnabled (hasLatency && ! (classic && i == 0));

        // Blend: Shift, and Bend's bend settings; the harmonies and detune are always half and half
        const bool hasBlend = isShift || isOctave || ! PitchDsp::Bend::settings()[(size_t) node.parameter ("setting").getIndex()].dry;
        knobs["blend"]->slider.setEnabled (hasBlend);
        knobs["blend"]->label.setEnabled (hasBlend);
        knobs["blend"]->slider.setTooltip (isShift ? "How much of the shifted sound against your own: 100% is the shift alone; less brings your note back under it, "
                                                     "for an octave with the original"
                                                   : hasBlend ? "How much of the bent voice against your own: 100% is the bend alone; less brings your note back under it"
                                                              : "Harmony and Detune settings always mix your note and the voice half and half");

        showControls();
        timerCallback();
    }

    /** Shows the model's controls: all of them, or in the reduced layout only those played live. */
    void showControls()
    {
        const auto model = node.getModel();
        const bool isShift = model == PitchNode::Model::shift, isOctave = model == PitchNode::Model::octave;
        const bool isBend = model == PitchNode::Model::bend;
        const bool momentary = node.parameter ("momentary").isOn();
        const bool full = ! isReduced();

        titleLabel.setVisible (full);
        showGroup (modelGroup, full);
        showKnob ("semitones", isShift);
        showKnob ("cents", isShift);
        showKnob ("blend", full && ! isOctave);
        showKnob ("direct", isOctave);
        showKnob ("oct1", isOctave);
        showKnob ("oct2", isOctave);
        showGroup (rangeGroup, full && isOctave);
        showGroup (qualityGroup, full && isShift);
        shiftReadout.setVisible (full && isShift);
        matchButton.setVisible (full && isShift);
        matchStatus.setVisible (full && isShift);

        settingCaption.setVisible (full && isBend);
        settingBox.setVisible (full && isBend);
        showGroup (engineGroup, full && isBend);
        showGroup (delayGroup, full && ! isOctave);
        toggles["momentary"]->button.setVisible (full && isBend);
        showKnob ("rise", full && isBend && momentary);
        showKnob ("fall", full && isBend && momentary);
        treadle.setVisible (isBend && ! momentary);
        holdPad.setVisible (isBend && momentary);
        bendReadout.setVisible (isBend);
    }

    static void setText (juce::Label& label, const juce::String& text)
    {
        if (label.getText() != text)
            label.setText (text, juce::dontSendNotification);
    }

    void timerCallback() override
    {

        if (node.getModel() == PitchNode::Model::shift)
        {
            const double total = node.parameter ("semitones").get() + node.parameter ("cents").get() / 100.0;
            setText (shiftReadout, total == 0.0 ? juce::String ("No shift: the input passes through")
                                                : "A4 (440 Hz) comes out at " + juce::String (440.0 * std::exp2 (total / 12.0), 1) + " Hz");
            updateMatch();
        }
        else if (node.getModel() == PitchNode::Model::bend)
        {
            const double semitones = node.getBendSemitones();
            setText (bendReadout, std::abs (semitones) < 0.05 ? juce::String ("No shift")
                                                              : signedText (semitones, 1) + " semitones");
            const bool engaged = node.parameter ("engage").isOn();
            if (holdPad.lit != engaged)
            {
                holdPad.lit = engaged;
                holdPad.repaint();
            }
        }
    }

    void updateMatch()
    {
        using State = PitchNode::MatchStatus::State;
        const auto status = node.getMatchStatus();
        const auto a4 = [] (double cents) { return juce::String (440.0 * std::exp2 (cents / 1200.0), 1) + " Hz"; };
        const auto howFar = [] (double cents)
        {
            if (std::abs (cents) < 0.5)
                return juce::String ("in tune with A4 = 440 Hz");
            return juce::String (std::abs (cents), 1) + " cents " + (cents < 0.0 ? "flat" : "sharp");
        };

        juce::String text;
        switch (status.state)
        {
            case State::idle:
                text = "Measures a backing track's tuning and sets Cents to match: put the track on the Key pins, or Pitch on the track itself";
                break;
            case State::listening:
                text = "Listening: " + juce::String ((int) status.seconds) + " s of " + juce::String ((int) PitchNode::matchSeconds)
                     + ". Press Stop once the track has played a while";
                break;
            case State::applied:
                text = status.fromKey
                     ? "The track on the Key pins is " + howFar (status.cents) + " (A4 = " + a4 (status.cents) + "). Cents is set to "
                         + signedText (status.cents, 1) + " to match it"
                     : "The input is " + howFar (status.cents) + " (A4 = " + a4 (status.cents) + "). Cents is set to "
                         + signedText (-status.cents, 1) + " to bring it to A4 = 440 Hz";
                break;
            case State::refused:
                text = status.seconds < PitchNode::minimumMatchSeconds
                     ? juce::String ("Too short to tell: let the track play at least 5 seconds")
                     : juce::String ("Couldn't tell the tuning clearly. Try a passage with held notes or chords (drums alone won't do)");
                break;
        }
        setText (matchStatus, text);
        matchButton.setButtonText (status.state == State::listening ? "Stop" : "Match");
    }

    PitchNode& node;
    juce::Label titleLabel, shiftReadout, matchStatus, settingCaption, bendReadout;
    std::map<juce::String, std::unique_ptr<Knob>> knobs;
    std::map<juce::String, std::unique_ptr<Toggle>> toggles;
    Group modelGroup, qualityGroup, engineGroup, delayGroup, rangeGroup;
    juce::TextButton matchButton { "Match" };
    juce::ComboBox settingBox;
    std::unique_ptr<InternalComboBoxBinding> settingBinding;
    juce::Slider treadle;
    std::unique_ptr<InternalSliderBinding> treadleBinding;
    HoldPad holdPad;
    InternalButtonBinding bypassBinding { node.parameter ("bypass"), bypassSwitch };
};

juce::AudioProcessorEditor* PitchNode::createEditor()
{
    return new PitchEditor (*this);
}
