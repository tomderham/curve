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

// The Pitch window. Shift: Semitones, Cents and Blend, Quality, what the shift does to A4,
// and Match. Bend: the setting, Quality and the engine, Blend, the treadle (or, with Momentary, a pad to hold
// and the rise and fall times). Octave: Direct, Oct 1, Oct 2 and Range.
// Too small for all that, what's played live: Semitones and Cents, the treadle or pad, or the octave's
// levels, beside the footswitch; smaller still, the footswitch alone.

#include "PitchNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "ParameterControls.h"
#include "../UI/CurveColours.h"

namespace
{
namespace Palette = Curve::Colours;

const juce::Colour shiftColour { 0xff4fb3bf };   // a cool teal
const juce::Colour bendColour  { 0xffd8443c };   // a pedal red
const juce::Colour octaveColour { 0xff9a7fd1 };  // a violet

juce::String signedText (double v, int decimals)
{
    if (decimals == 0)
        v = std::round (v);   // juce::String (v, 0) prints 0.999999 in full
    return (v > 0.0 ? "+" : (v < 0.0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (v), decimals);
}

/** A shift, as short as it can be: "+7 st", "+7.2 st" or, under a semitone, "+15 cents". */
juce::String pitchText (double semitones)
{
    const double cents = 100.0 * semitones;
    if (std::abs (cents) < 99.95)
        return signedText (cents, std::abs (cents - std::round (cents)) < 0.05 ? 0 : 1) + " cents";
    return signedText (semitones, std::abs (semitones - std::round (semitones)) < 0.05 ? 0 : 1) + " st";
}

/** Shift's and Bend's choice of quality, each with the latency it takes, over the two parameters
    it sets: "delay", the three for playing live, and "quality", Shift's Best. Only the choices the
    model and its engine have are listed. */
class QualityBinding final : private juce::AudioProcessorParameter::Listener,
                             private juce::AsyncUpdater
{
public:
    QualityBinding (InternalParameter& qualityParameter, InternalParameter& latencyParameter, juce::ComboBox& b)
        : quality (qualityParameter), latency (latencyParameter), box (b)
    {
        MidiLearnable::mark (box);
        box.onChange = [this]
        {
            const int chosen = box.getSelectedId() - 1;
            if (chosen < 0)
                return;
            const bool best = chosen == bestIndex;
            if (! best)
                change (latency, chosen);
            if (hasBest)
                change (quality, best ? 1 : 0);
        };
        quality.addListener (this);
        latency.addListener (this);
    }

    ~QualityBinding() override
    {
        cancelPendingUpdate();
        quality.removeListener (this);
        latency.removeListener (this);
        box.onChange = nullptr;
    }

    /** Lists the choices there are now. */
    void setChoices (bool withMedium, bool withBest)
    {
        hasMedium = withMedium;
        hasBest = withBest;
        box.clear (juce::dontSendNotification);
        const char* const names[] = { "Medium (5 ms latency)", "High (10 ms latency)", "Very High (20 ms latency)", "Best (200 ms latency)" };
        for (int i = hasMedium ? 0 : 1; i <= (hasBest ? bestIndex : bestIndex - 1); ++i)
            box.addItem (names[i], i + 1);
        show();
    }

private:
    static constexpr int bestIndex = 3;
    bool hasMedium = true, hasBest = true;

    static void change (InternalParameter& p, int index)
    {
        if (p.getIndex() == index)
            return;
        p.beginChangeGesture();
        p.set ((float) index);
        p.endChangeGesture();
    }

    void show()
    {
        // With no Medium, set to it runs at High (see PitchNode::configuration())
        const int chosen = hasBest && quality.getIndex() == 1 ? bestIndex : juce::jmax (hasMedium ? 0 : 1, latency.getIndex());
        box.setSelectedId (chosen + 1, juce::dontSendNotification);
    }

    void parameterValueChanged (int, float) override    { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override   {}
    void handleAsyncUpdate() override                   { show(); }

    InternalParameter& quality;
    InternalParameter& latency;
    juce::ComboBox& box;
};

/** A pad that holds the momentary bend while the mouse is down, and lights while it's engaged by anything
    (a MIDI footswitch too). */
class HoldPad final : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit HoldPad (InternalParameter& p) : parameter (p) {}
    ~HoldPad() override     { release(); }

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
        if (std::exchange (held, true))
            return;

        parameter.beginChangeGesture();
        parameter.set (1.0f);
    }

    void mouseUp (const juce::MouseEvent&) override     { release(); }

    // Hidden while it's held (another model chosen, by MIDI), its mouse-up may not come
    void visibilityChanged() override
    {
        if (! isVisible())
            release();
    }

private:
    void release()
    {
        if (! std::exchange (held, false))
            return;

        parameter.set (0.0f);
        parameter.endChangeGesture();
    }

    bool held = false;
    InternalParameter& parameter;
};
}

//==============================================================================
class PitchEditor final : public Curve::ScalingEditor,
                          private Curve::ParameterControls,
                          private juce::Timer
{
public:
    explicit PitchEditor (PitchNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          ParameterControls (content, [&owner] (const juce::String& id) -> InternalParameter& { return owner.parameter (id); }, 86),
          node (owner),
          holdPad (owner.parameter ("engage"))
    {
        titleLabel.setText ("Pitch", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        makeGroup (modelGroup, "model", "", { "Shift", "Bend", "Octave" }, 1,
                   { "Transpose or fine-tune the whole signal",
                     "Bend, harmonize or detune with an expression pedal",
                     "Add one and two octaves below, for single notes" });

        // Shift
        addKnob ("semitones", "Semitones", "Pitch shift, in semitones");
        addKnob ("cents", "Cents", "Fine tuning, in cents");
        addKnob ("blend", "Blend", "");
        qualityCaption.setText ("Quality", juce::dontSendNotification);
        styleCaption (qualityCaption);
        content.addChildComponent (qualityCaption);
        content.addChildComponent (qualityBox);
        qualityBinding = std::make_unique<QualityBinding> (node.parameter ("quality"), node.parameter ("delay"), qualityBox);


        // The readouts, over the picture's plot
        shiftReadout.setTooltip ("Where the A above middle C comes out");
        bendReadout.setTooltip ("Current pitch shift");
        content.addChildComponent (shiftReadout);
        content.addChildComponent (bendReadout);
        content.addAndMakeVisible (graph);
        graph.toBack();

        matchButton.setTooltip ("Listens to the sidechain, or the input if that's silent, and sets Cents to match its tuning");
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
        settingBox.setTooltip ("Bend your note, add a moving harmony, or add a detuned copy");
        content.addChildComponent (settingBox);
        settingBinding = std::make_unique<InternalComboBoxBinding> (node.parameter ("setting"), settingBox);

        // Octave
        addKnob ("direct", "Direct", "Your own note");
        addKnob ("oct1", "Oct 1", "One octave below your note");
        addKnob ("oct2", "Oct 2", "Two octaves below your note");
        makeGroup (rangeGroup, "range", "Range", { "Guitar", "Bass" }, 5,
                   { "For guitar",
                     "For bass, down to a five-string's low B" });

        makeGroup (engineGroup, "engine", "Engine", { "Classic", "Chords" }, 3,
                   { "For single notes; glitches on chords",
                     "For chords" });

        addToggle ("momentary", "Momentary", "Bend with Hold instead of the expression pedal");
        addKnob ("rise", "Rise", "How long the bend takes");
        addKnob ("fall", "Fall", "How long the return takes");

        treadle.setSliderStyle (juce::Slider::LinearVertical);
        treadle.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        treadle.setTooltip ("Heel at the bottom, toe at the top. Map an expression pedal with MIDI Learn");
        content.addChildComponent (treadle);
        treadleCaption.setText ("Pedal", juce::dontSendNotification);
        styleCaption (treadleCaption);
        content.addChildComponent (treadleCaption);
        treadleBinding = std::make_unique<InternalSliderBinding> (node.parameter ("treadle"), treadle);

        holdPad.setTooltip ("Hold to bend; let go to return");
        MidiLearnable::mark (holdPad);
        content.addChildComponent (holdPad);

        // The panel's knobs as on a pedal; those below it keep Curve's
        for (const auto* id : { "semitones", "cents", "blend", "direct", "oct1", "oct2" })
            knobs[id]->slider.setLookAndFeel (&pedalLook);

        for (auto* binding : { modelGroup.binding.get(), engineGroup.binding.get() })
            binding->onParameterChanged = [this] { showModel(); };
        toggles["momentary"]->binding->onParameterChanged = [this] { showModel(); };
        settingBinding->onParameterChanged = [this] { showModel(); };

        showModel();
        setSwitchingSizes ({ baseWidth, baseHeight }, { liveWideSize (3).x, 228 });   // the reduced ones as wide and as high as any model
        openAtBaseSize();
        startTimerHz (20);
    }

    ~PitchEditor() override
    {
        stopTimer();
        for (auto& [id, k] : knobs)
            k->slider.setLookAndFeel (nullptr);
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
            namespace L = Curve::Faceplate::Layout;
            titleLabel.setBounds (L::title (width));
            placeGroup (modelGroup, width / 2 - 150, L::tabsTop, 300, L::tabsHeight);

            graph.setBounds (content.getLocalBounds());
            graph.setAreas (L::panel (width, panelBottom), L::well (width));
            const auto readoutArea = graph.getPlotArea().removeFromTop (12);
            shiftReadout.setBounds (readoutArea.withLeft (readoutArea.getRight() - shiftReadout.getIdealWidth()));
            bendReadout.setCaption ("Current shift:");
            bendReadout.setBounds (readoutArea.withLeft (readoutArea.getRight() - bendReadout.getIdealWidth()));

            // Below the panel: the first column the same for every model, the footswitch at the right
            bypassArea = L::footswitch (width, panelBottom);
            if (model == PitchNode::Model::shift)       layoutShift();
            else if (model == PitchNode::Model::octave) layoutOctave();
            else                                        layoutBend();
        }

        showControls();
    }

private:
    static constexpr int slotWidth = 100;

    // One size for every model, so the panel and its picture stay put as the model changes. The
    // panel holds the model's main controls; Curve's own are below it
    static constexpr int panelBottom = 238, below = panelBottom + Curve::Faceplate::Layout::belowGap;
    static constexpr int baseWidth = 560, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr int columnWidth = 206, secondColumn = 10 + columnWidth + 20, timeSlotWidth = 80;

    /** Knobs side by side across the panel, centred. */
    void placePanelRow (std::initializer_list<const char*> ids)
    {
        int left = content.getWidth() / 2 - (int) ids.size() * slotWidth / 2;
        for (const auto* id : ids)
        {
            placeKnob (id, left, Curve::Faceplate::Layout::knobsTop, slotWidth);
            left += slotWidth;
        }
    }

    // Reduced: Shift's knobs and the footswitch in a row, or the knobs over the footswitch; Bend's
    // treadle (or pad) beside the footswitch
    static juce::Point<int> reducedSizeFor (PitchNode::Model model)
    {
        switch (model)
        {
            case PitchNode::Model::shift:  return liveWideSize (2, 1, shiftKnobWidth);
            case PitchNode::Model::octave: return liveWideSize (3);
            case PitchNode::Model::bend:
            default:                       return { 190, 228 };
        }
    }

    static juce::Point<int> reducedNarrowSizeFor (PitchNode::Model model)
    {
        return model == PitchNode::Model::bend ? juce::Point<int>() : model == PitchNode::Model::shift ? liveNarrowSize (2, 1, shiftKnobWidth) : liveNarrowSize (3);
    }

    /** Quality, at the same place in Shift and Bend. */
    void placeQuality()
    {
        qualityCaption.setBounds (10, below, columnWidth, 16);
        qualityBox.setBounds (10, below + 16, columnWidth, 24);
    }

    void layoutShift()
    {
        placePanelRow ({ "semitones", "cents", "blend" });
        placeQuality();
        matchButton.setBounds (secondColumn, below + 16, 180, 24);
        matchStatus.setBounds (secondColumn, below + 46, bypassArea.getX() - secondColumn - 10, 40);
    }

    static constexpr int shiftKnobWidth = 86;      // for "+100.0 cents"

    LiveColumn liveKnob (const juce::String& id)
    {
        auto& k = *knobs[id];
        return { { k.slider, k.label } };
    }

    void layoutReducedShift()
    {
        layoutLiveControls ({ liveKnob ("semitones"), liveKnob ("cents") }, {}, shiftKnobWidth);
    }

    void layoutOctave()
    {
        placePanelRow ({ "direct", "oct1", "oct2" });
        placeGroupWithCaption (rangeGroup, 10, below, columnWidth, 22);
    }

    void layoutReducedOctave()
    {
        layoutLiveControls ({ liveKnob ("direct"), liveKnob ("oct1"), liveKnob ("oct2") });
    }

    void layoutReducedBend()
    {
        placePedal ({ 12, 10, 90, 190 });
        bypassArea = { 112, 50, 70, 110 };
    }

    void placePedal (juce::Rectangle<int> pedal)
    {
        treadle.setBounds (pedal);
        holdPad.setBounds (pedal.withSizeKeepingCentre (90, 120));
        bendReadout.setCaption ({});
        bendReadout.setBounds (pedal.withY (pedal.getBottom() + 4).withSizeKeepingCentre (bendReadout.getIdealWidth(), 20)
                                    .withY (pedal.getBottom() + 4));
    }

    /** Bend: Setting and Momentary, then Blend, on the panel; below it the treadle or, with
        Momentary, Rise, Fall and the Hold pad, beside the footswitch. */
    void layoutBend()
    {
        namespace L = Curve::Faceplate::Layout;
        const int left = content.getWidth() / 2 - (columnWidth + 10 + slotWidth) / 2;
        settingCaption.setBounds (left, L::knobsTop, columnWidth, 16);
        settingBox.setBounds (left, L::knobsTop + 22, columnWidth, 24);
        toggles["momentary"]->button.setBounds (left + 4, L::knobsTop + 58, columnWidth - 4, 20);
        placeKnob ("blend", left + columnWidth + 10, L::knobsTop, slotWidth);

        placeQuality();
        placeGroupWithCaption (engineGroup, 10, below + 44, columnWidth, 22);
        const juce::Rectangle<int> pedal { bypassArea.getX() - 8 - 60, below + 16, 60, 66 };
        placeKnob ("rise", pedal.getX() - 6 - 2 * timeSlotWidth, below, timeSlotWidth, L::ownKnobHeight);
        placeKnob ("fall", pedal.getX() - 6 - timeSlotWidth, below, timeSlotWidth, L::ownKnobHeight);
        treadleCaption.setBounds (pedal.withY (below).withHeight (16));
        treadle.setBounds (pedal);
        holdPad.setBounds (pedal);
    }

    Curve::Faceplate::KnobLook pedalLook { Curve::Faceplate::KnobLook::Kind::pedal };
    juce::Rectangle<int> bypassArea;
    juce::Rectangle<int> getBypassArea() const override { return bypassArea; }

    void showModel()
    {
        const auto model = node.getModel();
        const bool isShift = model == PitchNode::Model::shift, isOctave = model == PitchNode::Model::octave;
        const auto colour = isShift ? shiftColour : isOctave ? octaveColour : bendColour;
        setAccent (colour);
        setCompactName (isShift ? "Pitch Shift" : isOctave ? "Octave" : "Pitch Bend");
        setBaseSizes ({ baseWidth, baseHeight }, {}, reducedSizeFor (node.getModel()), reducedNarrowSizeFor (node.getModel()));
        graph.setColour (colour);

        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            k->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto& [id, t] : toggles)
            t->button.setColour (juce::ToggleButton::tickColourId, colour);
        for (auto* g : { &modelGroup, &engineGroup, &rangeGroup })
            for (auto* b : g->buttons)
                b->setColour (juce::TextButton::buttonOnColourId, colour);
        treadle.setColour (juce::Slider::trackColourId, colour);
        treadle.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        holdPad.colour = colour;

        // Classic has no Medium, and only Shift has Best
        qualityBinding->setChoices (isShift || node.parameter ("engine").getIndex() != 0, isShift);
        qualityBox.setTooltip (isShift ? "Higher quality adds latency. Select Very High or Best for bass instruments, and Best for non-live audio"
                                       : "Higher quality adds latency. Select Very High for bass instruments");

        knobs["blend"]->slider.setTooltip (isShift ? "Balance of your note and the shifted sound"
                                                   : "Balance of your note and the bent sound");

        showControls();
        layoutContent();   // the controls in the panel move with the model
        pictureKey.clear();
        timerCallback();
    }

    /** A detuned copy: nothing the pedal or Momentary would move. */
    bool isDetune() const { return node.parameter ("setting").getIndex() >= PitchDsp::Bend::detuneShallow; }

    /** Shows the model's controls: all of them, or in the reduced layout only those played live. */
    void showControls()
    {
        const auto model = node.getModel();
        const bool isShift = model == PitchNode::Model::shift, isOctave = model == PitchNode::Model::octave;
        const bool isBend = model == PitchNode::Model::bend;
        const bool momentary = node.parameter ("momentary").isOn();
        const bool pedalMoves = isBend && ! isDetune();
        const bool full = ! isReduced();

        titleLabel.setVisible (full);

        // Blend: Shift, and Bend's bend settings (the
        // harmonies and detune are always half and half)
        const bool hasBlend = isShift || ! PitchDsp::Bend::settings()[(size_t) node.parameter ("setting").getIndex()].dry;
        showGroup (modelGroup, full);
        showKnob ("semitones", isShift);
        showKnob ("cents", isShift);
        showKnob ("blend", full && ! isOctave && hasBlend);
        showKnob ("direct", isOctave);
        showKnob ("oct1", isOctave);
        showKnob ("oct2", isOctave);
        showGroup (rangeGroup, full && isOctave);
        qualityCaption.setVisible (full && ! isOctave);
        qualityBox.setVisible (full && ! isOctave);
        shiftReadout.setVisible (full && isShift);
        matchButton.setVisible (full && isShift);
        matchStatus.setVisible (full && isShift);

        settingCaption.setVisible (full && isBend);
        settingBox.setVisible (full && isBend);
        showGroup (engineGroup, full && isBend);
        toggles["momentary"]->button.setVisible (full && pedalMoves);
        showKnob ("rise", full && pedalMoves && momentary);
        showKnob ("fall", full && pedalMoves && momentary);
        treadle.setVisible (pedalMoves && ! momentary);
        holdPad.setVisible (pedalMoves && momentary);
        treadleCaption.setVisible (full && pedalMoves && ! momentary);
        bendReadout.setVisible (isBend);
        graph.setVisible (full);
    }

    static void setText (juce::Label& label, const juce::String& text)
    {
        if (label.getText() != text)
            label.setText (text, juce::dontSendNotification);
    }

    /** What the picture shows, to see when it needs drawing again. */
    std::vector<float> currentPictureKey() const
    {
        std::vector<float> key;
        for (const auto* id : { "model", "semitones", "cents", "blend", "direct", "oct1", "oct2", "setting", "momentary", "rise", "fall" })
            key.push_back (node.parameter (id).get());
        return key;
    }

    /** Your note and a voice at a steady shift from it, each as high as Blend leaves it, on a scale of two
        octaves either way, or for a shift in cents alone, a semitone. */
    void showVoices (double shift, bool centsAlone, float dry, float wet, juce::Colour colour)
    {
        using Tick = Curve::Faceplate::GraphPanel::VoiceTick;
        std::vector<Tick> ticks;
        for (int i = -2; i <= 2; ++i)
            ticks.push_back (centsAlone ? Tick { 0.5f * (float) i, i == 0 ? "0" : signedText (50.0 * i, 0) + " cents" }
                                        : Tick { 12.0f * (float) i, i == 0 ? "0" : signedText (12.0 * i, 0) + " st" });
        const float most = centsAlone ? 1.12f : 27.0f;
        if (std::abs (shift) <= 0.0005)
        {
            graph.setVoices ({ { 0.0f, 1.0f, "Input" } }, colour, { -most, most }, std::move (ticks));
            return;
        }
        graph.setVoices ({ { 0.0f, dry, "Input", true }, { (float) shift, wet, pitchText (shift) } }, colour, { -most, most }, std::move (ticks));
    }

    /** What comes out: for Shift and Octave, each voice's pitch and level; for Bend, the pitch over the
        picture's seconds, in semitones from your note. Worked out here, as it's only a few lines, whenever
        a control it shows changes. */
    void updatePicture()
    {
        using Level = Curve::Faceplate::GraphPanel::Level;
        using Label = Curve::Faceplate::GraphPanel::PitchLabel;
        constexpr int points = 160;
        const auto constant = [] (double st) { return std::vector<float> ((size_t) points, (float) st); };
        const auto model = node.getModel();
        const auto colour = model == PitchNode::Model::shift ? shiftColour : model == PitchNode::Model::octave ? octaveColour : bendColour;
        const bool fullBlend = node.parameter ("blend").get() >= 100.0f;

        const auto labelFor = [] (double st) -> Label { return { (float) st, pitchText (st) }; };
        const Label input { 0.0f, "Input", true };

        std::vector<Level> lines;
        std::vector<Label> labels;
        if (model == PitchNode::Model::shift)
        {
            const double shift = node.parameter ("semitones").get() + node.parameter ("cents").get() / 100.0;
            const PitchDsp::Bend::Setting plain { "", 0.0, 0.0, false };   // Shift's Blend has the same law as Bend's
            const double blend = node.parameter ("blend").get() / 100.0;
            const bool centsAlone = std::abs (node.parameter ("semitones").get()) < 0.5f;
            showVoices (shift, centsAlone, PitchDsp::Bend::dryLevelFor (plain, blend), PitchDsp::Bend::wetLevelFor (plain, blend), colour);
        }
        else if (model == PitchNode::Model::octave)
        {
            // Named as their knobs are, each as high as its knob sets it
            const auto level = [&] (const char* id) { return node.parameter (id).get() / 100.0f; };
            graph.setVoices ({ { -24.0f, level ("oct2"), "Oct 2" }, { -12.0f, level ("oct1"), "Oct 1" }, { 0.0f, level ("direct"), "Direct", true } },
                             colour, { -27.0f, 3.0f }, { { -24.0f, signedText (-24.0, 0) + " st" }, { -12.0f, signedText (-12.0, 0) + " st" }, { 0.0f, "0" } });
        }
        else
        {
            const auto& setting = PitchDsp::Bend::settings()[(size_t) node.parameter ("setting").getIndex()];
            if (isDetune())
            {
                const double blend = node.parameter ("blend").get() / 100.0;
                showVoices (setting.toe, true, PitchDsp::Bend::dryLevelFor (setting, blend), PitchDsp::Bend::wetLevelFor (setting, blend), colour);
                return;
            }

            const bool momentary = node.parameter ("momentary").isOn();
            const double rise = node.parameter ("rise").get(), fall = node.parameter ("fall").get();
            constexpr double length = Curve::Faceplate::GraphPanel::seconds, press = 0.5, release = 2.5;
            const double step = length / points;

            // As the node moves it: the treadle heel to toe and back, or Hold pressed and let go
            std::vector<float> bent ((size_t) points);
            double phase = 0.0;
            for (int i = 0; i < points; ++i)
            {
                const double t = (i + 0.5) * step;
                double position;
                if (momentary)
                {
                    phase = t >= press && t < release ? std::min (1.0, phase + step / std::max (0.001, rise))
                                                      : std::max (0.0, phase - (t >= release ? step / std::max (0.001, fall) : 1.0));
                    position = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * phase);
                }
                else
                {
                    position = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * t / length);
                }
                bent[(size_t) i] = (float) (setting.heel + (setting.toe - setting.heel) * position);
            }
            lines.push_back ({ std::move (bent), {} });
            if (setting.dry || ! fullBlend)
                lines.push_back ({ constant (0.0), {}, true });

            labels.push_back (input);
            for (const double st : { setting.heel, setting.toe })
                if (! juce::exactlyEqual (st, 0.0) && ! juce::exactlyEqual ((float) st, labels.back().semitones))
                    labels.push_back (labelFor (st));

            if (momentary)
                graph.setPitches (std::move (lines), std::move (labels), colour, true, { press, release }, { "Hold", "Let go" });
            else
                graph.setPitches (std::move (lines), std::move (labels), colour, false, { 0.0, 0.5 * length }, { "Heel", "Toe" });
        }
    }

    void timerCallback() override
    {
        if (! isReduced())
        {
            auto key = currentPictureKey();
            if (key != pictureKey)
            {
                pictureKey = std::move (key);
                updatePicture();
            }
        }

        if (node.getModel() == PitchNode::Model::shift)
        {
            const double total = node.parameter ("semitones").get() + node.parameter ("cents").get() / 100.0;
            shiftReadout.setNumber (std::abs (total) < 0.0005 ? juce::String() : juce::String (440.0 * std::exp2 (total / 12.0), 1));
            updateMatch();
        }
        else if (node.getModel() == PitchNode::Model::bend)
        {
            const double semitones = node.getBendSemitones();
            bendReadout.setNumber (std::abs (semitones) < 0.05 ? juce::String ("0.0") : signedText (semitones, 1));
            const bool engaged = node.parameter ("engage").isOn();
            if (holdPad.lit != engaged)
            {
                holdPad.lit = engaged;
                holdPad.repaint();
            }
        }
    }

    /** What Match is doing and, for a few seconds after it, what came of it: gone sooner once
        Cents is changed by hand, as it no longer holds. */
    void updateMatch()
    {
        using State = PitchNode::MatchStatus::State;
        const auto status = node.getMatchStatus();
        const auto now = juce::Time::getMillisecondCounter();
        const float cents = node.parameter ("cents").get();

        if (status.state == State::listening)
        {
            setText (matchStatus, "Listening: " + juce::String ((int) status.seconds) + " of " + juce::String ((int) PitchNode::matchSeconds) + " s");
            matchResultUntil = 0;
        }
        else if (shownMatch == State::listening)
        {
            juce::String text;
            if (status.state == State::applied)
                text = juce::String (status.fromKey ? "The sidechain is " : "The input is ")
                     + (std::abs (status.cents) < 0.05 ? juce::String ("in tune")
                                                       : juce::String (std::abs (status.cents), 1) + (status.cents < 0.0 ? " cents flat" : " cents sharp"));
            else if (status.state == State::refused)
                text = status.seconds < PitchNode::minimumMatchSeconds ? "Too short: play at least " + juce::String ((int) PitchNode::minimumMatchSeconds) + " seconds"
                                                                       : juce::String ("Not clear enough: try held notes or chords");
            setText (matchStatus, text);
            matchedCents = cents;
            matchResultUntil = now + 6000;
        }
        else if (matchResultUntil != 0 && (! juce::exactlyEqual (cents, matchedCents) || (int) (now - matchResultUntil) >= 0))
        {
            setText (matchStatus, {});
            matchResultUntil = 0;
        }

        shownMatch = status.state;
        matchButton.setButtonText (status.state == State::listening ? "Stop" : matchText);
    }

    static constexpr const char* matchText = "Match to Audio Source";

    PitchNode& node;
    juce::Label titleLabel, matchStatus, qualityCaption, settingCaption, treadleCaption;
    Curve::Faceplate::LiveReadout shiftReadout { juce::String::fromUTF8 ("A4 (440 Hz) \xe2\x86\x92"), "0000.0", "Hz" },
                                  bendReadout { "Current shift:", juce::String::fromUTF8 ("\xe2\x88\x92") + "00.0", "semitones" };
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> pictureKey;
    Group modelGroup, engineGroup, rangeGroup;
    juce::TextButton matchButton { matchText };
    PitchNode::MatchStatus::State shownMatch = PitchNode::MatchStatus::State::idle;
    juce::uint32 matchResultUntil = 0;      // when its result goes; 0 with none shown
    float matchedCents = 0.0f;
    juce::ComboBox qualityBox, settingBox;
    std::unique_ptr<QualityBinding> qualityBinding;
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
