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

#include "FiniteInput.h"
#include "ReverbNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"

//==============================================================================
class ReverbEditor final : public Curve::ScalingEditor,
                           private juce::Timer
{
public:
    explicit ReverbEditor (ReverbNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Reverb", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpKnob (mixSlider, mixLabel, "Mix", 30.0, "Balance of dry sound and reverb. Use 100% on a parallel branch");
        setUpKnob (preDelaySlider, preDelayLabel, "Pre-delay", 10.0, "Gap before the reverb starts, to keep attacks clear");
        setUpKnob (sizeSlider, sizeLabel, "Size", 50.0, "Size of the space");
        setUpKnob (dwellSlider, dwellLabel, "Dwell", 30.0, "How hard the springs are driven: higher is thicker, with more drip");
        setUpKnob (decaySlider, decayLabel, "Decay", 2.0, "How long the reverb lasts");
        setUpKnob (modulationSlider, modulationLabel, "Modulation", 30.0, "Movement in the tail. Lower it if held notes waver");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 100.0, "Cuts lows going into the reverb, to avoid muddiness");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 12000.0, "Cuts highs going into the reverb, for a darker sound");
        setUpKnob (lowDecaySlider, lowDecayLabel, "Low Decay", 60.0, "How long the lows ring, relative to Decay");
        setUpKnob (highDecaySlider, highDecayLabel, "High Decay", 50.0, "How long the highs ring, relative to Decay");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0, "Stereo width of the reverb");
        setUpKnob (duckSlider, duckLabel, "Duck", 0.0, "Turns the reverb down while you play");


        const std::array<const char*, 6> characterTips {
            "Smooth and full-range",
            "Sparser, grainier tail",
            "Dark and gritty, with some noise",
            "Dense and bright, darkening as it fades",
            "Slow-building ambient wash; suits long Decay times",
            "A guitar amp's springs, with their drip"
        };
        for (size_t i = 0; i < characterButtons.size(); ++i)
        {
            auto& b = characterButtons[i];
            b.setButtonText (ReverbNode::characterNames[i]);
            int edges = 0;
            if (i != characterOrder.front()) edges |= juce::Button::ConnectedOnLeft;
            if (i != characterOrder.back())  edges |= juce::Button::ConnectedOnRight;
            b.setConnectedEdges (edges);
            b.setColour (juce::TextButton::buttonOnColourId, colour);
            b.setTooltip (characterTips[i]);
            content.addAndMakeVisible (b);
        }

        // Shimmer and Bloom
        setUpHeading (shimmerLabel, "Shimmer");
        setUpHeading (bloomHeading, "Bloom");
        for (size_t i = 0; i < ReverbNode::shimmerNames.size(); ++i)
            shimmerBox.addItem (ReverbNode::shimmerNames[i], (int) i + 1);
        shimmerBox.setTooltip ("Input shifts what goes in; Regen shifts the tail, climbing with each pass");
        content.addAndMakeVisible (shimmerBox);
        shimmerBinding = std::make_unique<InternalComboBoxBinding> (node.getShimmerParameter(), shimmerBox);

        setUpHeading (shimmerModeLabel, "Mode");
        setUpHeading (intervalLabel, "Interval");
        setUpHeading (interval2Label, "Interval 2");
        for (auto* l : { &shimmerModeLabel, &intervalLabel, &interval2Label })
            l->setJustificationType (juce::Justification::centredLeft);
        interval2Box.addItem ("Off", 1);
        for (size_t i = 0; i < ReverbNode::intervalNames.size(); ++i)
        {
            intervalBox.addItem (ReverbNode::intervalNames[i], (int) i + 1);
            interval2Box.addItem (ReverbNode::intervalNames[i], (int) i + 2);
        }
        intervalBox.setTooltip ("How far Shimmer shifts the pitch");
        interval2Box.setTooltip ("Adds a second interval beside the first");
        content.addAndMakeVisible (intervalBox);
        content.addAndMakeVisible (interval2Box);
        intervalBinding = std::make_unique<InternalComboBoxBinding> (node.getIntervalParameter(), intervalBox);
        interval2Binding = std::make_unique<InternalComboBoxBinding> (node.getInterval2Parameter(), interval2Box);

        setUpKnob (shimmerAmountSlider, shimmerAmountLabel, "Amount", 50.0, "How strong the shimmer is");
        setUpKnob (bloomSlider, bloomLabel, "Time", ReverbNode::bloomOff,
                   "How long the reverb takes to swell in. Off at minimum");
        setUpKnob (bloomFeedbackSlider, bloomFeedbackLabel, "Feedback", 0.0, "Higher gives a longer tail with thinner lows");

        shimmerBinding->onParameterChanged = [this] { showStages(); };
        bloomBinding.onParameterChanged = [this] { showStages(); };
        showStages();

        // Freeze is played, not set: a footswitch of its own, lit while the reverb is held
        freezeSwitch.setTooltip ("Hold the current reverb and shut out new input");
        freezeSwitch.setLitWhenToggled (true, "Frozen", "Freeze");
        freezeSwitch.setLedColour (juce::Colour (0xffbfe3ff));
        content.addAndMakeVisible (freezeSwitch);

        // The unit's own knobs in the panel; Curve's below keep the plain ones
        for (auto* s : panelKnobs())
            s->setLookAndFeel (&studioLook);

        characterBinding.onParameterChanged = [this] { showCharacter(); };
        showCharacter();

        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (colour);

        setAccent (colour);
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (2, 2), liveNarrowSize (2, 2));
        openAtBaseSize();
        requestPicture();
        startTimerHz (15);
    }

    ~ReverbEditor() override
    {
        stopTimer();
        for (auto* s : panelKnobs())
            s->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

private:
    /** The buttons' order, left to right: Spring beside Plate, though it was added last. */
    static constexpr std::array<size_t, 6> characterOrder { 0, 1, 2, 3, 5, 4 };
    static constexpr int ownSlotWidth = 70;     // six in the row below the panel
    static constexpr int slotWidth = 84, baseWidth = 10 + 6 * slotWidth + 96 + 10;

    void layoutContent() override
    {
        if (isReduced())
        {
            layoutLiveControls ({ { { decaySlider, decayLabel } }, { { mixSlider, mixLabel } } }, { &freezeSwitch });
            return;
        }

        titleLabel.setBounds (Curve::Faceplate::Layout::title (content.getWidth()));

        // Curve's own controls, below the panel: smaller than the unit's
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int y)
        {
            const int x = 10 + slot * ownSlotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, x, y, ownSlotWidth, Curve::Faceplate::Layout::ownKnobHeight);
        };

        // The top two rows spread five knobs across the six slots' width
        const auto spread = [&] (juce::Slider& slider, juce::Label& label, int column, int y, bool halfAlong = false)
        {
            const int pitch = (content.getWidth() - 20) / 5;
            const int x = 10 + column * pitch + (pitch - slotWidth) / 2 + (halfAlong ? pitch / 2 : 0);
            Curve::Faceplate::Layout::placeKnob (slider, label, x, y, slotWidth);
        };

        // The unit's panel: Character, the tail, the space, then Shimmer and Bloom
        const int width = content.getWidth();
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom), Curve::Faceplate::Layout::well (width, Curve::Faceplate::Layout::wellTop, 94));

        const int segment = 96;
        const int characterLeft = width / 2 - (int) characterOrder.size() * segment / 2;
        for (size_t i = 0; i < characterButtons.size(); ++i)
            characterButtons[characterOrder[i]].setBounds (characterLeft + (int) i * segment, 46, segment, 22);

        // The space, its movement, and Mix; a plate's three are centred, without Size and Modulation;
        // the springs have Dwell in Size's place, and Mix is centred right of the divider
        const bool hasSize = sizeSlider.isVisible(), hasDwell = dwellSlider.isVisible();
        spread (preDelaySlider, preDelayLabel, hasSize || hasDwell ? 0 : 1, knobsTop);
        spread (dwellSlider, dwellLabel, 1, knobsTop);
        spread (sizeSlider, sizeLabel, 1, knobsTop);
        spread (decaySlider, decayLabel, 2, knobsTop);
        spread (modulationSlider, modulationLabel, 3, knobsTop);
        spread (mixSlider, mixLabel, hasSize ? 4 : 3, knobsTop, hasDwell);

        // Shimmer over the first three columns: its mode and intervals, then Amount; Bloom over the last two
        const int pitch = (width - 20) / 5;
        const int stage = stageTop;
        std::vector<juce::Rectangle<int>> dividers { { 10 + 3 * pitch, knobsTop + 4, 1, 90 }, { 10 + 3 * pitch, stage + 4, 1, 108 },
                                                    { 18, stage - 7, width - 36, 1 } };
        if (hasSize)
            dividers.push_back ({ 10 + 4 * pitch, knobsTop + 4, 1, 90 });
        graph.setDividers (std::move (dividers));
        shimmerLabel.setBounds (14, stage, 3 * pitch - 8, 16);
        bloomHeading.setBounds (10 + 3 * pitch, stage, 2 * pitch, 16);
        const int labelWidth = 62, boxWidth = 2 * pitch - 14 - labelWidth;
        const std::array<std::pair<juce::Label*, juce::ComboBox*>, 3> boxes {
            std::pair<juce::Label*, juce::ComboBox*> { &shimmerModeLabel, &shimmerBox }, { &intervalLabel, &intervalBox }, { &interval2Label, &interval2Box } };
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            const int y = stage + 24 + (int) i * 28;
            boxes[i].first->setBounds (18, y, labelWidth, 22);
            boxes[i].second->setBounds (18 + labelWidth, y, boxWidth, 22);
        }
        spread (shimmerAmountSlider, shimmerAmountLabel, 2, stage + 18);
        spread (bloomSlider, bloomLabel, 3, stage + 18);
        spread (bloomFeedbackSlider, bloomFeedbackLabel, 4, stage + 18);

        // Curve's own below: Width, the tone and Duck, then the Freeze and On footswitches
        const int below = panelBottom + 8;
        place (widthSlider, widthLabel, 0, below);
        place (lowCutSlider, lowCutLabel, 1, below);
        place (highCutSlider, highCutLabel, 2, below);
        place (lowDecaySlider, lowDecayLabel, 3, below);
        place (highDecaySlider, highDecayLabel, 4, below);
        place (duckSlider, duckLabel, 5, below);
        freezeSwitch.setBounds (Curve::Faceplate::Layout::footswitch (width, panelBottom, 1));
    }

    static constexpr int knobsTop = 176, stageTop = 286, panelBottom = 406, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    /** What shapes the picture, to see when it needs working out again. */
    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        return key;
    }

    /** The tail, worked out on the worker by the reverb as set. */
    void requestPicture()
    {
        shownKey = pictureKey();
        worker.request ([this]
        {
            auto worked = node.previewTail (160);
            return std::function<void()> ([this, tail = std::move (worked)]
            {
                graph.setTail ({ tail.seconds, tail.played, tail.left, tail.right, tail.bright }, "played", "reverb", colour);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();
    }

    /** Shimmer's Amount and intervals show while it's on, as Bloom's Feedback does while Bloom is. */
    void showStages()
    {
        const bool shimmer = node.getShimmerParameter().getIndex() != ReverbDsp::shimmerOff;
        const bool bloom = node.getBloomParameter().get() >= (float) ReverbDsp::minBloomSeconds - 0.001f;
        for (juce::Component* c : { (juce::Component*) &shimmerAmountSlider, (juce::Component*) &shimmerAmountLabel,
                                    (juce::Component*) &intervalBox, (juce::Component*) &interval2Box,
                                    (juce::Component*) &intervalLabel, (juce::Component*) &interval2Label })
            c->setVisible (shimmer);
        bloomFeedbackSlider.setVisible (bloom);
        bloomFeedbackLabel.setVisible (bloom);
        if (! isReduced())
            layoutContent();
    }

    /** A plate or a tank of springs is one size and doesn't move: Size and Modulation do nothing with
        them. Dwell is the springs'. */
    void showCharacter()
    {
        const int character = node.getCharacterParameter().getIndex();
        const bool spring = character == ReverbDsp::spring, hasSize = character != ReverbDsp::plate && ! spring;
        sizeSlider.setVisible (hasSize);
        modulationSlider.setVisible (hasSize);
        sizeLabel.setVisible (hasSize);
        modulationLabel.setVisible (hasSize);
        dwellSlider.setVisible (spring);
        dwellLabel.setVisible (spring);
        if (! isReduced())
            layoutContent();
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    std::array<juce::Slider*, 9> panelKnobs()
    {
        return { &dwellSlider, &mixSlider, &preDelaySlider, &sizeSlider, &decaySlider, &modulationSlider,
                 &shimmerAmountSlider, &bloomSlider, &bloomFeedbackSlider };
    }

    void setUpHeading (juce::Label& label, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
        slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    ReverbNode& node;
    const juce::Colour colour { 0xff5f86d9 };    // a cool blue
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    Curve::BypassSwitch freezeSwitch;
    std::array<juce::TextButton, 6> characterButtons;
    juce::Label shimmerLabel, bloomHeading, shimmerModeLabel, intervalLabel, interval2Label;
    juce::ComboBox shimmerBox, intervalBox, interval2Box;
    juce::Slider shimmerAmountSlider, bloomSlider, bloomFeedbackSlider;
    juce::Label shimmerAmountLabel, bloomLabel, bloomFeedbackLabel;
    juce::Slider dwellSlider, duckSlider, mixSlider, preDelaySlider, sizeSlider, decaySlider, modulationSlider,
                 lowCutSlider, highCutSlider, lowDecaySlider, highDecaySlider, widthSlider;
    juce::Label dwellLabel, duckLabel, mixLabel, preDelayLabel, sizeLabel, decayLabel, modulationLabel,
                lowCutLabel, highCutLabel, lowDecayLabel, highDecayLabel, widthLabel;

    InternalSliderBinding mixBinding        { node.getMixParameter(), mixSlider };
    InternalSliderBinding preDelayBinding   { node.getPreDelayParameter(), preDelaySlider };
    InternalSliderBinding sizeBinding       { node.getSizeParameter(), sizeSlider };
    InternalSliderBinding decayBinding      { node.getDecayParameter(), decaySlider };
    InternalSliderBinding modulationBinding { node.getModulationParameter(), modulationSlider };
    InternalSliderBinding lowCutBinding     { node.getLowCutParameter(), lowCutSlider };
    InternalSliderBinding highCutBinding    { node.getHighCutParameter(), highCutSlider };
    InternalSliderBinding lowDecayBinding   { node.getLowDecayParameter(), lowDecaySlider };
    InternalSliderBinding highDecayBinding  { node.getHighDecayParameter(), highDecaySlider };
    InternalSliderBinding widthBinding      { node.getWidthParameter(), widthSlider };
    InternalButtonBinding freezeBinding     { node.getFreezeParameter(), freezeSwitch };
    InternalChoiceButtonsBinding characterBinding { node.getCharacterParameter(),
                                                    { &characterButtons[0], &characterButtons[1], &characterButtons[2], &characterButtons[3],
                                                      &characterButtons[4], &characterButtons[5] }, 1 };
    InternalButtonBinding bypassBinding     { node.getBypassParam(), bypassSwitch };
    InternalSliderBinding shimmerAmountBinding { node.getShimmerAmountParameter(), shimmerAmountSlider };
    InternalSliderBinding bloomBinding         { node.getBloomParameter(), bloomSlider };
    InternalSliderBinding bloomFeedbackBinding { node.getBloomFeedbackParameter(), bloomFeedbackSlider };
    InternalSliderBinding dwellBinding         { node.getDwellParameter(), dwellSlider };
    InternalSliderBinding duckBinding          { node.getDuckParameter(), duckSlider };
    std::unique_ptr<InternalComboBoxBinding> shimmerBinding, intervalBinding, interval2Binding;

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

//==============================================================================
namespace
{
    juce::String hertzText (float hz)
    {
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
    }

    /** "12k", "12 kHz" and "800" all work. */
    float hertzFromText (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        return t.getFloatValue() * (t.containsChar ('k') ? 1000.0f : 1.0f);
    }

    juce::NormalisableRange<float> skewed (float low, float high, float interval, float centre)
    {
        juce::NormalisableRange<float> range (low, high, interval);
        range.setSkewForCentre (centre);
        return range;
    }
}

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
static std::vector<Curve::EffectPresets::Preset> makeReverbPresets()
{
    return {
        { "Small Room",    { { "mix", 20.0 }, { "preDelay", 4.0 }, { "size", 20.0 }, { "decay", 0.6 }, { "modulation", 15.0 },
                             { "lowCut", 150.0 }, { "highCut", 9000.0 }, { "lowDecay", 70.0 }, { "highDecay", 45.0 }, { "width", 80.0 } } },
        { "Large Hall",    { { "mix", 28.0 }, { "preDelay", 30.0 }, { "size", 85.0 }, { "decay", 3.5 }, { "modulation", 30.0 },
                             { "lowCut", 100.0 }, { "highCut", 8000.0 }, { "lowDecay", 90.0 }, { "highDecay", 45.0 } } },
        { "Cathedral",     { { "mix", 35.0 }, { "preDelay", 45.0 }, { "size", 100.0 }, { "decay", 7.0 }, { "modulation", 35.0 },
                             { "lowCut", 80.0 }, { "highCut", 6500.0 }, { "lowDecay", 110.0 }, { "highDecay", 35.0 } } },
        { "Vocal Plate",   { { "character", "Plate" }, { "mix", 22.0 }, { "preDelay", 25.0 }, { "size", 45.0 }, { "decay", 1.8 },
                             { "modulation", 20.0 }, { "lowCut", 200.0 }, { "highCut", 10000.0 }, { "lowDecay", 60.0 }, { "highDecay", 70.0 } } },
        { "Drum Plate",    { { "character", "Plate" }, { "mix", 18.0 }, { "preDelay", 8.0 }, { "size", 35.0 }, { "decay", 1.2 },
                             { "modulation", 10.0 }, { "lowCut", 250.0 }, { "highCut", 12000.0 }, { "lowDecay", 50.0 }, { "highDecay", 80.0 } } },
        { "80s Digital",   { { "character", "Vintage" }, { "mix", 30.0 }, { "preDelay", 20.0 }, { "size", 70.0 }, { "decay", 2.8 },
                             { "modulation", 40.0 }, { "lowCut", 120.0 }, { "highCut", 9000.0 }, { "lowDecay", 80.0 }, { "highDecay", 60.0 } } },
        { "Lo-Fi Room",    { { "character", "Lo-Fi" }, { "mix", 30.0 }, { "preDelay", 10.0 }, { "size", 40.0 }, { "decay", 1.5 },
                             { "modulation", 25.0 }, { "lowCut", 200.0 }, { "highCut", 5000.0 }, { "highDecay", 40.0 } } },
        { "Ambient Cloud", { { "character", "Cloud" }, { "mix", 45.0 }, { "preDelay", 40.0 }, { "size", 90.0 }, { "decay", 8.0 },
                             { "modulation", 60.0 }, { "lowCut", 150.0 }, { "highCut", 7000.0 }, { "lowDecay", 80.0 } } },
        { "Shimmer Pad",   { { "mix", 40.0 }, { "preDelay", 30.0 }, { "size", 85.0 }, { "decay", 6.0 }, { "modulation", 40.0 },
                             { "lowCut", 250.0 }, { "highCut", 10000.0 }, { "lowDecay", 70.0 },
                             { "shimmer", "Regen" }, { "shimmerAmount", 25.0 }, { "shimmerInterval", "Octave Up" } } },
        { "Bloom Swell",   { { "mix", 40.0 }, { "preDelay", 15.0 }, { "size", 75.0 }, { "decay", 4.0 }, { "modulation", 35.0 },
                             { "lowCut", 150.0 }, { "highCut", 9000.0 }, { "bloom", 0.6 }, { "bloomFeedback", 30.0 } } },
        { "Dark Ambience", { { "mix", 35.0 }, { "preDelay", 20.0 }, { "size", 95.0 }, { "decay", 12.0 }, { "modulation", 50.0 },
                             { "lowCut", 60.0 }, { "highCut", 3000.0 }, { "lowDecay", 120.0 }, { "highDecay", 20.0 } } },
        { "Ducked Hall",   { { "mix", 42.0 }, { "preDelay", 30.0 }, { "size", 85.0 }, { "decay", 3.5 }, { "modulation", 30.0 },
                             { "lowCut", 100.0 }, { "highCut", 8000.0 }, { "lowDecay", 90.0 }, { "highDecay", 45.0 }, { "duck", 12.0 } } },
        { "Amp Spring",    { { "character", "Spring" }, { "mix", 25.0 }, { "preDelay", 0.0 }, { "decay", 2.0 }, { "lowCut", 100.0 },
                             { "highDecay", 80.0 }, { "dwell", 30.0 } } },
        { "Surf Drip",     { { "character", "Spring" }, { "mix", 42.0 }, { "preDelay", 0.0 }, { "decay", 3.0 }, { "lowCut", 150.0 },
                             { "highDecay", 90.0 }, { "dwell", 75.0 } } },
        { "Dub Spring",    { { "character", "Spring" }, { "mix", 45.0 }, { "preDelay", 0.0 }, { "decay", 4.5 }, { "lowCut", 250.0 },
                             { "highDecay", 40.0 }, { "dwell", 60.0 } } },
    };
}

ReverbNode::ReverbNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      presets ("Reverb", makeReverbPresets(), { "bypass", "freeze" })
{
    mixParam = addPercent ("mix", "Mix", 0.0f, 100.0f, 30.0f);

    {
        InternalParameter::Options options;
        options.label = "ms";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; };
        preDelayParam = add (std::make_unique<InternalParameter> ("preDelay", "Pre-delay", skewed (0.0f, (float) ReverbDsp::maxPreDelayMs, 1.0f, 40.0f), 10.0f, options));
    }

    sizeParam = addPercent ("size", "Size", 0.0f, 100.0f, 50.0f);

    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; };
        decayParam = add (std::make_unique<InternalParameter> ("decay", "Decay", skewed (0.2f, 30.0f, 0.01f, 3.0f), 2.0f, options));
    }

    modulationParam = addPercent ("modulation", "Modulation", 0.0f, 100.0f, 30.0f);
    lowCutParam = addHertz ("lowCut", "Low Cut", 20.0f, 1000.0f, 150.0f, 100.0f);
    highCutParam = addHertz ("highCut", "High Cut", 1000.0f, 20000.0f, 5000.0f, 12000.0f);
    lowDecayParam = addPercent ("lowDecay", "Low Decay", 10.0f, 150.0f, 60.0f);
    highDecayParam = addPercent ("highDecay", "High Decay", 10.0f, 100.0f, 50.0f);
    widthParam = addPercent ("width", "Width", 0.0f, 100.0f, 100.0f);
    freezeParam = add (InternalParameter::makeBool ("freeze", "Freeze", false));
    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    juce::StringArray characters;
    for (const auto* name : characterNames)
        characters.add (name);
    characterParam = add (InternalParameter::makeChoice ("character", "Character", characters, ReverbDsp::modern));

    // Shimmer and Bloom, after the others so their indices stay as they were
    juce::StringArray modes, intervals, intervals2 { "Off" };
    for (const auto* name : shimmerNames)
        modes.add (name);
    for (const auto* name : intervalNames)
    {
        intervals.add (name);
        intervals2.add (name);
    }
    shimmerParam = add (InternalParameter::makeChoice ("shimmer", "Shimmer", modes, ReverbDsp::shimmerOff));
    shimmerAmountParam = addPercent ("shimmerAmount", "Shimmer Amount", 0.0f, 100.0f, 50.0f);
    intervalParam = add (InternalParameter::makeChoice ("shimmerInterval", "Interval", intervals, intervalIndex (12, 4)));
    interval2Param = add (InternalParameter::makeChoice ("shimmerInterval2", "Interval 2", intervals2, 0));

    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v) { return v < (float) ReverbDsp::minBloomSeconds - 0.001f ? juce::String ("Off") : juce::String (v, 2) + " s"; };
        options.textToValue = [] (const juce::String& t) { return t.trim().equalsIgnoreCase ("off") ? bloomOff : t.getFloatValue(); };
        bloomParam = add (std::make_unique<InternalParameter> ("bloom", "Bloom", juce::NormalisableRange<float> (bloomOff, (float) ReverbDsp::maxBloomSeconds, 0.01f), bloomOff, options));
    }
    bloomFeedbackParam = addPercent ("bloomFeedback", "Bloom Feedback", 0.0f, 100.0f, 0.0f);
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return v < 0.05f ? juce::String ("Off") : juce::String (v, 1) + " dB"; };
        options.textToValue = [] (const juce::String& text) { return std::abs (text.getFloatValue()); };     // "Off" is 0
        duckParam = add (std::make_unique<InternalParameter> ("duck", "Duck",
            juce::NormalisableRange<float> (0.0f, (float) DuckerDsp::maxAmountDb, 0.1f), 0.0f, options));
    }
    dwellParam = addPercent ("dwell", "Dwell", 0.0f, 100.0f, 30.0f);

    presets.attach (*this);
}

int ReverbNode::intervalIndex (int semitones, int fallback)
{
    for (size_t i = 0; i < ReverbDsp::shimmerIntervals.size(); ++i)
        if (ReverbDsp::shimmerIntervals[i] == semitones)
            return (int) i;
    return fallback;
}

double ReverbNode::bloomSeconds() const
{
    const float v = bloomParam->get();
    return v < (float) ReverbDsp::minBloomSeconds - 0.001f ? 0.0 : juce::jlimit (ReverbDsp::minBloomSeconds, ReverbDsp::maxBloomSeconds, (double) v);
}

ReverbNode::~ReverbNode() = default;

InternalParameter* ReverbNode::add (std::unique_ptr<InternalParameter> parameter)
{
    auto* raw = parameter.get();
    addHostedParameter (std::move (parameter));
    return raw;
}

InternalParameter* ReverbNode::addPercent (const juce::String& id, const juce::String& name, float low, float high, float defaultPercent)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return add (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (low, high, 0.1f), defaultPercent, options));
}

InternalParameter* ReverbNode::addHertz (const juce::String& id, const juce::String& name, float low, float high, float centre, float defaultHz)
{
    InternalParameter::Options options;
    options.label = "Hz";
    options.valueToText = hertzText;
    options.textToValue = hertzFromText;
    return add (std::make_unique<InternalParameter> (id, name, skewed (low, high, 1.0f, centre), defaultHz, options));
}

void ReverbNode::updateControls()
{
    reverb.setControls (makeControls());
}

ReverbDsp::Tail ReverbNode::previewTail (int points) const
{
    return ReverbDsp::previewTail (makeControls(), points, [] { return juce::Thread::currentThreadShouldExit(); });
}

ReverbDsp::Controls ReverbNode::makeControls() const
{
    ReverbDsp::Controls c;
    c.mix = mixParam->get() / 100.0;
    c.preDelayMs = preDelayParam->get();
    c.size = sizeParam->get() / 100.0;
    c.decaySeconds = decayParam->get();
    c.modulation = modulationParam->get() / 100.0;
    c.lowCutHz = lowCutParam->get();
    c.highCutHz = highCutParam->get();
    c.lowDecay = lowDecayParam->get() / 100.0;
    c.highDecay = highDecayParam->get() / 100.0;
    c.width = widthParam->get() / 100.0;
    c.freeze = freezeParam->isOn();
    c.character = juce::jlimit (0, (int) characterNames.size() - 1, characterParam->getIndex());
    c.shimmerMode = juce::jlimit (0, (int) shimmerNames.size() - 1, shimmerParam->getIndex());
    c.shimmerAmount = shimmerAmountParam->get() / 100.0;
    c.shimmerInterval = intervalSemitones (intervalParam->getIndex());
    c.shimmerInterval2 = interval2Param->getIndex() <= 0 ? 0 : intervalSemitones (interval2Param->getIndex() - 1);
    c.bloomSeconds = bloomSeconds();
    c.bloomFeedback = bloomFeedbackParam->get() / 100.0;
    c.duckDb = duckParam->get();
    c.dwell = dwellParam->get() / 100.0;
    return c;
}

double ReverbNode::getTailLengthSeconds() const
{
    if (freezeParam->isOn())
        return std::numeric_limits<double>::infinity();

    // Long enough to fall 100 dB, in the band that rings longest, or Bloom's feedback if that's longer
    double longest = (double) decayParam->get() * juce::jmax (1.0f, lowDecayParam->get() / 100.0f);
    const double bloom = bloomSeconds();
    if (bloom > 0.0)
    {
        const double feedback = bloomFeedbackParam->get() / 100.0;
        const double length = ReverbDsp::bloomLengthSeconds (bloom);
        const double gain = feedback * feedback * ReverbDsp::decayGain (length, ReverbDsp::maxBloomTailSeconds);
        if (gain > 1.0e-6)
            longest = juce::jmax (longest, 3.0 * length / -std::log10 (gain));
        longest += bloom;
    }
    // Regen's climb rings on a little past the reverb's own tail
    const int shimmer = shimmerParam->getIndex();
    if (shimmer == ReverbDsp::shimmerRegen || shimmer == ReverbDsp::shimmerBoth)
        longest *= 1.5;
    return preDelayParam->get() / 1000.0 + longest * 100.0 / 60.0;
}

void ReverbNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    updateControls();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    reverb.prepare (currentSampleRate);
}

void ReverbNode::releaseResources()
{
}

void ReverbNode::reset()
{
    updateControls();
    reverb.reset();
}

void ReverbNode::processReverb (juce::AudioBuffer<float>& buffer, int start, int length)
{
    reverb.process (buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), getTotalNumInputChannels() == 1, length);
}

void ReverbNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // One wire to a stereo input: both sides get it
    fillFromSingleInput (buffer, getTotalNumInputChannels());

    // Not yet prepared: the input passes through
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)
        return;

    updateControls();
    const bool monoInput = getTotalNumInputChannels() == 1;
    replaceNonFiniteSamples (buffer, monoInput ? 1 : 2);

    // Bypassed and faded out: the input passes through (to both sides, from a mono input), and
    // nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
    {
        if (monoInput)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
        return;
    }

    // Switched back on: with an empty tail, rather than the one left when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        reverb.reset();

    if (! bypassed && bypassMix <= 0.0f)
    {
        processReverb (buffer, 0, numSamples);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        dryBuffer.copyFrom (0, 0, buffer, 0, start, length);
        dryBuffer.copyFrom (1, 0, buffer, monoInput ? 0 : 1, start, length);

        processReverb (buffer, start, length);

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* out = buffer.getWritePointer (ch, start);
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

juce::AudioProcessorEditor* ReverbNode::createEditor()
{
    return new ReverbEditor (*this);
}

bool ReverbNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (outSet != juce::AudioChannelSet::stereo())
        return false;

    return inSet == juce::AudioChannelSet::mono() || inSet == juce::AudioChannelSet::stereo();
}

void ReverbNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Reverb";
    description.uniqueId = 0x52455642; // "REVB"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void ReverbNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("REVERB_SETTINGS");
    for (auto* p : { mixParam, preDelayParam, sizeParam, decayParam, modulationParam, lowCutParam,
                     highCutParam, lowDecayParam, highDecayParam, widthParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());

    // Not Freeze: what it held isn't saved
    xml.setAttribute ("character", characterNames[(size_t) juce::jlimit (0, (int) characterNames.size() - 1, characterParam->getIndex())]);
    xml.setAttribute ("shimmer", shimmerNames[(size_t) juce::jlimit (0, (int) shimmerNames.size() - 1, shimmerParam->getIndex())]);
    xml.setAttribute ("shimmerAmount", (double) shimmerAmountParam->get());
    xml.setAttribute ("shimmerInterval", intervalSemitones (intervalParam->getIndex()));
    xml.setAttribute ("shimmerInterval2", interval2Param->getIndex() <= 0 ? 0 : intervalSemitones (interval2Param->getIndex() - 1));
    xml.setAttribute ("bloom", bloomSeconds());
    xml.setAttribute ("bloomFeedback", (double) bloomFeedbackParam->get());
    xml.setAttribute ("duck", (double) duckParam->get());
    xml.setAttribute ("dwell", (double) dwellParam->get());
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void ReverbNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("REVERB_SETTINGS"))
        {
            for (auto* p : { mixParam, preDelayParam, sizeParam, decayParam, modulationParam, lowCutParam,
                             highCutParam, lowDecayParam, highDecayParam, widthParam })
                p->set ((float) xml->getDoubleAttribute (p->getParameterID(),
                                                         (double) p->getRange().convertFrom0to1 (p->getDefaultValue())));

            freezeParam->set (0.0f);

            const auto characterName = xml->getStringAttribute ("character", characterNames[ReverbDsp::modern]);
            int character = ReverbDsp::modern;
            for (size_t i = 0; i < characterNames.size(); ++i)
                if (characterName == characterNames[i])
                    character = (int) i;
            characterParam->set ((float) character);

            // Shimmer and Bloom: off in a preset saved before they were added
            const auto shimmerName = xml->getStringAttribute ("shimmer", shimmerNames[ReverbDsp::shimmerOff]);
            int shimmer = ReverbDsp::shimmerOff;
            for (size_t i = 0; i < shimmerNames.size(); ++i)
                if (shimmerName == shimmerNames[i])
                    shimmer = (int) i;
            shimmerParam->set ((float) shimmer);
            shimmerAmountParam->set ((float) xml->getDoubleAttribute ("shimmerAmount", 50.0));
            intervalParam->set ((float) intervalIndex (xml->getIntAttribute ("shimmerInterval", 12), intervalIndex (12, 4)));
            const int second = xml->getIntAttribute ("shimmerInterval2", 0);
            interval2Param->set (second == 0 ? 0.0f : (float) (intervalIndex (second, -1) + 1));
            const double bloom = xml->getDoubleAttribute ("bloom", 0.0);
            bloomParam->set (bloom <= 0.0 ? bloomOff : (float) juce::jlimit (ReverbDsp::minBloomSeconds, ReverbDsp::maxBloomSeconds, bloom));
            bloomFeedbackParam->set ((float) xml->getDoubleAttribute ("bloomFeedback", 0.0));
            duckParam->set ((float) xml->getDoubleAttribute ("duck", 0.0));
            dwellParam->set ((float) xml->getDoubleAttribute ("dwell", 30.0));
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
            presets.restoreFromState (xml->getStringAttribute ("preset"), xml->getBoolAttribute ("presetModified", false));
        }
    }
}
