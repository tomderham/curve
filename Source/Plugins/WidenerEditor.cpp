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
#include "Faceplate.h"
#include "../UI/CurveColours.h"

//==============================================================================
class WidenerEditor final : public Curve::ScalingEditor,
                            private juce::Timer
{
public:
    explicit WidenerEditor (WidenerNode& owner)
        : ScalingEditor (owner, baseWidth, 236, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Widener", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpButtons (modelButtons, WidenerNode::modelNames, {
            "Adds a second take, for a double-tracked sound",
            "Adds two slightly detuned, delayed copies, left and right",
            "Makes a mono sound stereo; summed to mono, it's unchanged",
            "Narrows or widens a stereo input"
        });
        setUpButtons (sourceButtons, WidenerNode::sourceNames, {
            "For guitar and other plucked parts",
            "For vocals"
        });
        setUpButtons (qualityButtons, WidenerNode::qualityNames, {
            "No latency, for playing live",
            "More natural, with 30 ms of latency; for recording and backing tracks"
        });
        setUpButtons (layoutButtons, WidenerNode::layoutNames, {
            "Dry on the left, double on the right",
            "Dry in the center, a double on each side"
        });

        setUpKnob (tightnessSlider, tightnessLabel, "Tightness", 50.0,
                   "How closely the double follows the original");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "Level of the double");
        setUpKnob (monoFoldSlider, monoFoldLabel, "Mono Fold", 0.0,
                   "How much of the double drops out in mono; at 100% only the dry sound is left");
        setUpKnob (doubleBassMonoSlider, doubleBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Keeps lows below this frequency centered. Off at minimum");
        setUpKnob (detuneSlider, detuneLabel, "Detune", 9.0, "How far the copies are detuned: left up, right down");
        setUpKnob (leftDelaySlider, leftDelayLabel, "Delay L", 11.0, "Delay of the left copy");
        setUpKnob (rightDelaySlider, rightDelayLabel, "Delay R", 17.0, "Delay of the right copy");
        setUpKnob (microMixSlider, microMixLabel, "Mix", 50.0, "Balance of dry sound and copies");
        setUpKnob (microBassMonoSlider, microBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Keeps lows below this frequency centered. Off at minimum");
        setUpKnob (amountSlider, amountLabel, "Amount", 70.0,
                   "How wide the sound is");
        setUpKnob (spreadBassMonoSlider, spreadBassMonoLabel, "Bass Mono", 150.0,
                   "Keeps lows below this frequency centered");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0,
                   "0% is mono, 100% unchanged, 200% twice as wide");
        setUpKnob (widthBassMonoSlider, widthBassMonoLabel, "Bass Mono", WidenerNode::bassMonoOffHz,
                   "Makes lows below this frequency mono. Off at minimum");

        guardButton.setColour (juce::ToggleButton::tickColourId, accent);
        guardButton.setTooltip ("Limits widening where it would sound hollow");
        content.addAndMakeVisible (guardButton);

        monoNote.setText ("Width needs a stereo input: set it with Configure Audio I/O", juce::dontSendNotification);
        monoNote.setFont (juce::FontOptions (11.0f));
        monoNote.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        monoNote.setJustificationType (juce::Justification::centredLeft);
        content.addAndMakeVisible (monoNote);

        modelBinding.onParameterChanged = [this] { showControls(); };

        setAccent (accent);
        setCompactName ("Widener");
        openAtBaseSize();
        showControls();
        startTimerHz (2);
    }

    ~WidenerEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        // Each button as wide as its text needs, at the buttons' own size
        const auto widthOf = [this] (juce::TextButton& b)
        {
            return juce::GlyphArrangement::getStringWidthInt (getLookAndFeel().getTextButtonFont (b, 24), b.getButtonText()) + 24;
        };
        const auto row = [&] (auto& buttons, int x, int y, bool fromRight)
        {
            if (fromRight)
                for (auto& b : buttons) x -= widthOf (b);
            for (auto& b : buttons)
            {
                const int w = widthOf (b);
                b.setBounds (x, y, w, 24);
                x += w;
            }
        };
        row (modelButtons, 14, Curve::Faceplate::Layout::tabsTop, false);   // as far under the title row as other effects' tabs
        row (sourceButtons, 14, 78, false);
        int qualityWidth = 0;
        for (auto& b : qualityButtons) qualityWidth += widthOf (b);
        row (qualityButtons, (width - qualityWidth) / 2, 78, false);
        row (layoutButtons, width - 14, 78, true);

        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot)
        {
            const int left = 10 + slot * slotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, knobTop, slotWidth);
        };

        place (tightnessSlider, tightnessLabel, 0);
        place (levelSlider, levelLabel, 1);
        place (monoFoldSlider, monoFoldLabel, 2);
        place (doubleBassMonoSlider, doubleBassMonoLabel, 3);

        place (detuneSlider, detuneLabel, 0);
        place (leftDelaySlider, leftDelayLabel, 1);
        place (rightDelaySlider, rightDelayLabel, 2);
        place (microMixSlider, microMixLabel, 3);
        place (microBassMonoSlider, microBassMonoLabel, 4);

        place (amountSlider, amountLabel, 0);
        place (spreadBassMonoSlider, spreadBassMonoLabel, 1);

        place (widthSlider, widthLabel, 0);
        place (widthBassMonoSlider, widthBassMonoLabel, 1);
        guardButton.setBounds (14 + 2 * slotWidth, knobTop + 46, slotWidth, 22);
        monoNote.setBounds (14, 78, width - 28, 24);
    }

private:
    static constexpr int slotWidth = 78;   // seven slots across the base width
    static constexpr int baseWidth = 20 + 7 * slotWidth;
    static constexpr int knobTop = 116;
    const juce::Colour accent { 0xffc79a5b };   // a warm amber

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 5 * slotWidth, knobTop - 4, 2 * slotWidth, 116 };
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
        for (auto& b : qualityButtons) b.setVisible (isDouble);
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

    /** Width with a mono input has nothing to widen: say so, and gray its controls. */
    void showMonoNote()
    {
        const bool isWidth = node.getModelParameter().getIndex() == WidenerNode::widthModel;
        const bool mono = node.hasMonoInput();
        monoNote.setVisible (isWidth && mono);
        for (auto* c : std::initializer_list<juce::Component*> { &widthSlider, &widthLabel, &widthBassMonoSlider, &widthBassMonoLabel, &guardButton })
            c->setEnabled (! mono);
    }

    void timerCallback() override    { showMonoNote(); }   // the input's channels may change with Configure Audio I/O

    WidenerNode& node;
    juce::Label titleLabel, monoNote;
    std::array<juce::TextButton, 4> modelButtons;
    std::array<juce::TextButton, 2> sourceButtons, qualityButtons, layoutButtons;
    juce::Slider tightnessSlider, levelSlider, monoFoldSlider, doubleBassMonoSlider, detuneSlider, leftDelaySlider, rightDelaySlider,
                 microMixSlider, microBassMonoSlider, amountSlider, spreadBassMonoSlider, widthSlider, widthBassMonoSlider;
    juce::Label tightnessLabel, levelLabel, monoFoldLabel, doubleBassMonoLabel, detuneLabel, leftDelayLabel, rightDelayLabel,
                microMixLabel, microBassMonoLabel, amountLabel, spreadBassMonoLabel, widthLabel, widthBassMonoLabel;
    juce::ToggleButton guardButton { "Guard" };

    InternalChoiceButtonsBinding modelBinding     { node.getModelParameter(), { &modelButtons[0], &modelButtons[1], &modelButtons[2], &modelButtons[3] }, 1 };
    InternalChoiceButtonsBinding qualityBinding   { node.getQualityParameter(), { &qualityButtons[0], &qualityButtons[1] }, 4 };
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
};

juce::AudioProcessorEditor* WidenerNode::createEditor()
{
    return new WidenerEditor (*this);
}
