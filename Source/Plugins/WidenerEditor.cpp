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

// The Widener's window: the model; for Double, Source, Quality, Layout, Tightness, Level, Mono Fold and
// Bass Mono; for Micro-Pitch, Detune, Delay L, Delay R, Mix and Bass Mono; for Spread, Amount and Bass
// Mono; for Width, Width, Guard and Bass Mono.

#include "WidenerNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "../UI/CurveColours.h"

//==============================================================================
class WidenerEditor final : public Curve::ScalingEditor,
                            private juce::Timer
{
public:
    explicit WidenerEditor (WidenerNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (graph);
        graph.setColour (accent);
        graph.setPanelTint (Curve::Faceplate::charcoal);   // an amber panel would be brown

        titleLabel.setText ("Widener", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpButtons (modelButtons, WidenerNode::modelNames, {
            "Adds a second take, for a double-tracked sound",
            "Adds two slightly detuned, delayed copies, left and right",
            "Makes a mono sound stereo, unchanged when summed to mono",
            "Narrows or widens a stereo input"
        });
        setUpButtons (sourceButtons, WidenerNode::sourceNames, {
            "For guitar and other plucked parts",
            "For vocals"
        });
        setUpButtons (layoutButtons, WidenerNode::layoutNames, {
            "Dry on the left, double on the right",
            "Dry in the center, a double on each side"
        });
        // Smaller, and quieter than the models' tabs
        for (auto* b : { &sourceButtons[0], &sourceButtons[1], &layoutButtons[0], &layoutButtons[1] })
            b->setColour (juce::TextButton::buttonOnColourId, accent.withMultipliedSaturation (0.6f).withMultipliedBrightness (0.5f));

        qualityCaption.setText ("Quality", juce::dontSendNotification);
        qualityCaption.setFont (juce::FontOptions (11.0f));
        qualityCaption.setJustificationType (juce::Justification::centred);
        qualityCaption.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (qualityCaption);
        qualityBox.setTooltip ("Studio sounds more natural, but adds latency. For playing live, select Live");
        content.addAndMakeVisible (qualityBox);

        setUpKnob (tightnessSlider, tightnessLabel, "Tightness", 50.0,
                   "How closely the double follows the original");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "Level of the double");
        setUpKnob (monoFoldSlider, monoFoldLabel, "Mono Fold", 0.0,
                   "How much of the double drops out in mono");
        setUpKnob (doubleBassMonoSlider, doubleBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Keeps lows below this frequency centered");
        setUpKnob (detuneSlider, detuneLabel, "Detune", 9.0, "How far the left copy is tuned up and the right one down");
        setUpKnob (leftDelaySlider, leftDelayLabel, "Delay L", 11.0, "Delay of the left copy");
        setUpKnob (rightDelaySlider, rightDelayLabel, "Delay R", 17.0, "Delay of the right copy");
        setUpKnob (microMixSlider, microMixLabel, "Mix", 50.0, "Balance of dry sound and copies");
        setUpKnob (microBassMonoSlider, microBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Keeps lows below this frequency centered");
        setUpKnob (amountSlider, amountLabel, "Amount", 70.0,
                   "How wide the sound is");
        setUpKnob (spreadBassMonoSlider, spreadBassMonoLabel, "Bass Mono", 150.0,
                   "Keeps lows below this frequency centered");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0,
                   "0% is mono, 100% unchanged, 200% twice as wide");
        setUpKnob (widthBassMonoSlider, widthBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Makes lows below this frequency mono");

        // The panel's knobs as on a pedal; Bass Mono, below it, keeps Curve's
        for (auto* slider : { &tightnessSlider, &levelSlider, &monoFoldSlider, &detuneSlider, &leftDelaySlider, &rightDelaySlider,
                              &microMixSlider, &amountSlider, &widthSlider })
            slider->setLookAndFeel (&pedalLook);

        guardButton.setColour (juce::ToggleButton::tickColourId, accent);
        guardButton.setTooltip ("Limits widening where it would sound hollow");
        content.addAndMakeVisible (guardButton);

        monoNote.setFont (juce::FontOptions (11.0f));
        monoNote.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        monoNote.setJustificationType (juce::Justification::centredLeft);
        content.addAndMakeVisible (monoNote);

        modelBinding.onParameterChanged = [this] { showControls(); };

        setAccent (accent);
        setCompactName ("Widener");
        openAtBaseSize();
        showControls();
        requestPicture();
        startTimerHz (10);
    }

    ~WidenerEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width, L::wellTop, 78));
        L::placeTabs ({ &modelButtons[0], &modelButtons[1], &modelButtons[2], &modelButtons[3] }, width, (width - 28) / 4);

        // Each model's knobs, in the middle of the panel
        L::placeKnobInSlot (tightnessSlider, tightnessLabel, 0.5f, slotWidth, knobsTop);
        L::placeKnobInSlot (levelSlider, levelLabel, 1.5f, slotWidth, knobsTop);
        L::placeKnobInSlot (monoFoldSlider, monoFoldLabel, 2.5f, slotWidth, knobsTop);
        L::placeKnobInSlot (detuneSlider, detuneLabel, 0.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (leftDelaySlider, leftDelayLabel, 1.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (rightDelaySlider, rightDelayLabel, 2.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (microMixSlider, microMixLabel, 3.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (amountSlider, amountLabel, 1.5f, slotWidth, knobsTop);
        L::placeKnobInSlot (widthSlider, widthLabel, 1.5f, slotWidth, knobsTop);

        // Below it, Bass Mono, as every model has it, and the model's own switches
        const int top = panelBottom + L::belowGap;
        for (auto [slider, label] : { std::pair { &doubleBassMonoSlider, &doubleBassMonoLabel }, std::pair { &microBassMonoSlider, &microBassMonoLabel },
                                      std::pair { &spreadBassMonoSlider, &spreadBassMonoLabel }, std::pair { &widthBassMonoSlider, &widthBassMonoLabel } })
            L::placeKnob (*slider, *label, 10, top, 84, L::ownKnobHeight);

        const int left = 106, across = getBypassArea().getX() - 14 - left;
        qualityCaption.setBounds (left, top, across, 16);
        qualityBox.setBounds (left, top + 16, across, 24);
        const int pair = (across - 10) / 2;
        int x = left;
        for (auto* buttons : { &sourceButtons, &layoutButtons })
        {
            (*buttons)[0].setBounds (x, top + 52, pair / 2, 22);
            (*buttons)[1].setBounds (x + pair / 2, top + 52, pair / 2, 22);
            x += pair + 10;
        }
        guardButton.setBounds (left, top + 12, 100, 22);
        monoNote.setBounds (left, top + 40, across, 32);
    }

private:
    /** A menu with its items, before a binding selects one. */
    struct FilledBox final : public juce::ComboBox
    {
        explicit FilledBox (const juce::StringArray& items) { addItemList (items, 1); }
    };

    static constexpr int slotWidth = 110;   // four across the panel
    static constexpr int baseWidth = 20 + 4 * slotWidth;
    static constexpr int knobsTop = 158, panelBottom = 258, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    const juce::Colour accent { 0xffc79a5b };   // a warm amber

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (baseWidth, panelBottom);
    }

    std::vector<float> pictureKey() const
    {
        std::vector<float> key { node.hasMonoInput() ? 1.0f : 0.0f };
        for (auto* p : node.getParameters())
            if (p != &node.getBypassParam())
                key.push_back (p->getValue());
        return key;
    }

    /** Double and Micro-Pitch: where each copy sits against the dry sound, in time and tuning, the louder the
        larger. Spread and Width: the levels in the center and at the sides, worked out on the worker by the
        effect itself. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const int model = node.getModelParameter().getIndex();
        if (model == WidenerNode::doubleModel || model == WidenerNode::microPitchModel)
        {
            worker.request ([this, isDouble = model == WidenerNode::doubleModel,
                             center = node.getLayoutParameter().getIndex() == 1, vocal = node.getSourceParameter().getIndex() == 1]
            {
                auto worked = node.previewCopies();
                return std::function<void()> ([this, isDouble, center, vocal, copies = std::move (worked)]
                {
                    // Not of a model chosen since, which has its own coming
                    if ((node.getModelParameter().getIndex() == WidenerNode::doubleModel) == isDouble
                        && (node.getLayoutParameter().getIndex() == 1) == center)
                        showCopies (copies, isDouble, center, vocal);
                });
            });
            return;
        }
        worker.request ([this, floorDb = model == WidenerNode::widthModel ? -24.0f : -30.0f]
        {
            auto worked = node.previewLevels (96);
            return std::function<void()> ([this, floorDb, picture = std::move (worked)]
            {
                graph.setSpectrum ({ { picture.center, "center", true }, { picture.sides, "sides" } }, accent, {}, floorDb, 6.0f);
            });
        });
    }

    void showCopies (const std::vector<WidenerNode::Copy>& copies, bool isDouble, bool center, bool vocal)
    {
        using Kind = WidenerNode::Copy::Kind;
        std::vector<Curve::Faceplate::GraphPanel::Copy> dots;
        double farthest = 0.0;
        for (const auto& c : copies)
        {
            dots.push_back ({ c.ms, c.cents, (float) c.gain, c.kind == Kind::dry ? 0 : c.kind == Kind::left || (isDouble && ! center) ? 1 : 2 });
            farthest = juce::jmax (farthest, std::abs (c.cents));
        }
        juce::StringArray names { "dry", "left copy", "right copy" };
        if (isDouble)
            names = center ? juce::StringArray { "dry", "left double", "right double" } : juce::StringArray { "dry (left)", "double's notes (right)" };
        // Scales that hold still as the knobs turn: Double's hold the loosest notes, Micro-Pitch's one of two
        graph.setCopies (std::move (dots), names, accent, isDouble ? juce::Range<double> (-20.0, 40.0) : juce::Range<double> (0.0, 50.0),
                         isDouble ? (vocal ? 25 : 15) : farthest > 20.0 ? 50 : 20);
    }

    template <size_t N>
    void setUpButtons (std::array<juce::TextButton, N>& buttons, const juce::StringArray& names, std::array<const char*, N> tips)
    {
        for (size_t i = 0; i < N; ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (names[(int) i]);
            int edges = 0;
            if (i > 0)     edges |= juce::Button::ConnectedOnLeft;
            if (i + 1 < N) edges |= juce::Button::ConnectedOnRight;
            b.setConnectedEdges (edges);
            b.setColour (juce::TextButton::buttonOnColourId, accent);
            b.setTooltip (tips[i]);
            content.addAndMakeVisible (b);
        }
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    /** Shows the chosen model's controls only. */
    void showControls()
    {
        const int model = node.getModelParameter().getIndex();
        const bool isDouble = model == WidenerNode::doubleModel, isSpread = model == WidenerNode::spreadModel,
                   isWidth = model == WidenerNode::widthModel, isMicro = model == WidenerNode::microPitchModel;

        for (auto& b : sourceButtons) b.setVisible (isDouble);
        qualityCaption.setVisible (isDouble);
        qualityBox.setVisible (isDouble);
        for (auto* c : std::initializer_list<juce::Component*> { &detuneSlider, &detuneLabel, &leftDelaySlider, &leftDelayLabel, &rightDelaySlider,
                                                                 &rightDelayLabel, &microMixSlider, &microMixLabel, &microBassMonoSlider, &microBassMonoLabel })
            c->setVisible (isMicro);
        for (auto& b : layoutButtons) b.setVisible (isDouble);
        for (auto* c : std::initializer_list<juce::Component*> { &tightnessSlider, &tightnessLabel, &levelSlider, &levelLabel,
                                                                 &monoFoldSlider, &monoFoldLabel, &doubleBassMonoSlider, &doubleBassMonoLabel })
            c->setVisible (isDouble);
        for (auto* c : std::initializer_list<juce::Component*> { &amountSlider, &amountLabel, &spreadBassMonoSlider, &spreadBassMonoLabel })
            c->setVisible (isSpread);
        for (auto* c : std::initializer_list<juce::Component*> { &widthSlider, &widthLabel, &widthBassMonoSlider, &widthBassMonoLabel, &guardButton })
            c->setVisible (isWidth);
        showMonoNote();
    }

    /** Width has nothing to widen in a mono sound: say so, and with a mono input gray its controls too. */
    void showMonoNote()
    {
        const bool isWidth = node.getModelParameter().getIndex() == WidenerNode::widthModel;
        const bool mono = node.hasMonoInput();
        monoNote.setText (mono ? "Width needs a stereo input: set it with Configure Audio I/O"
                               : "This sound is mono, so Width has nothing to change", juce::dontSendNotification);
        monoNote.setVisible (isWidth && (mono || node.isSoundMono()));
        for (auto* c : std::initializer_list<juce::Component*> { &widthSlider, &widthLabel, &widthBassMonoSlider, &widthBassMonoLabel, &guardButton })
            c->setEnabled (! mono);
    }

    void timerCallback() override
    {
        showMonoNote();   // the sound may change, and the input's channels with Configure Audio I/O
        if (pictureKey() != shownKey)
            requestPicture();
    }

    WidenerNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel, monoNote, qualityCaption;
    FilledBox qualityBox { { "Live (no latency)", "Studio (30 ms latency)" } };
    std::array<juce::TextButton, 4> modelButtons;
    std::array<juce::TextButton, 2> sourceButtons, layoutButtons;
    Curve::Faceplate::KnobLook pedalLook { Curve::Faceplate::KnobLook::Kind::pedal };   // before the sliders, so it outlives them
    juce::Slider tightnessSlider, levelSlider, monoFoldSlider, doubleBassMonoSlider, detuneSlider, leftDelaySlider, rightDelaySlider,
                 microMixSlider, microBassMonoSlider, amountSlider, spreadBassMonoSlider, widthSlider, widthBassMonoSlider;
    juce::Label tightnessLabel, levelLabel, monoFoldLabel, doubleBassMonoLabel, detuneLabel, leftDelayLabel, rightDelayLabel,
                microMixLabel, microBassMonoLabel, amountLabel, spreadBassMonoLabel, widthLabel, widthBassMonoLabel;
    juce::ToggleButton guardButton { "Guard" };

    InternalChoiceButtonsBinding modelBinding     { node.getModelParameter(), { &modelButtons[0], &modelButtons[1], &modelButtons[2], &modelButtons[3] }, 1 };
    InternalComboBoxBinding qualityBinding        { node.getQualityParameter(), qualityBox };
    InternalChoiceButtonsBinding sourceBinding    { node.getSourceParameter(), { &sourceButtons[0], &sourceButtons[1] }, 2 };
    InternalChoiceButtonsBinding layoutBinding    { node.getLayoutParameter(), { &layoutButtons[0], &layoutButtons[1] }, 3 };
    InternalSliderBinding tightnessBinding        { node.getTightnessParameter(), tightnessSlider };
    InternalSliderBinding levelBinding            { node.getLevelParameter(), levelSlider };
    InternalSliderBinding monoFoldBinding         { node.getMonoFoldParameter(), monoFoldSlider };
    InternalSliderBinding doubleBassMonoBinding   { node.getDoubleBassMonoParameter(), doubleBassMonoSlider };
    InternalSliderBinding detuneBinding           { node.getDetuneParameter(), detuneSlider };
    InternalSliderBinding leftDelayBinding        { node.getLeftDelayParameter(), leftDelaySlider };
    InternalSliderBinding rightDelayBinding       { node.getRightDelayParameter(), rightDelaySlider };
    InternalSliderBinding microMixBinding         { node.getMicroMixParameter(), microMixSlider };
    InternalSliderBinding microBassMonoBinding    { node.getMicroBassMonoParameter(), microBassMonoSlider };
    InternalSliderBinding amountBinding           { node.getAmountParameter(), amountSlider };
    InternalSliderBinding spreadBassMonoBinding   { node.getSpreadBassMonoParameter(), spreadBassMonoSlider };
    InternalSliderBinding widthBinding            { node.getWidthParameter(), widthSlider };
    InternalSliderBinding widthBassMonoBinding    { node.getWidthBassMonoParameter(), widthBassMonoSlider };
    InternalButtonBinding guardBinding            { node.getGuardParameter(), guardButton };
    InternalButtonBinding bypassBinding           { node.getBypassParam(), bypassSwitch };

    Curve::Faceplate::PreviewWorker worker;   // last: its thread uses the node
};

juce::AudioProcessorEditor* WidenerNode::createEditor()
{
    return new WidenerEditor (*this);
}
