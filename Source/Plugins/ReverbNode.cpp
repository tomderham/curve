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

#include "ReverbNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"

//==============================================================================
class ReverbEditor final : public Curve::ScalingEditor,
                           private juce::Timer
{
public:
    explicit ReverbEditor (ReverbNode& owner)
        : ScalingEditor (owner, baseWidth, 486, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Reverb", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpKnob (mixSlider, mixLabel, "Mix", 30.0, "How much reverb, from dry to all reverb. Set 100% when the reverb is on a branch of its own");
        setUpKnob (preDelaySlider, preDelayLabel, "Pre-delay", 10.0, "A gap before the reverb starts, to keep the attack of notes clear");
        setUpKnob (sizeSlider, sizeLabel, "Size", 50.0, "How big the space is, from a small room to a large hall");
        setUpKnob (decaySlider, decayLabel, "Decay", 2.0, "How long the reverb takes to die away (RT60, through the mids)");
        setUpKnob (modulationSlider, modulationLabel, "Modulation", 30.0, "Slow movement in the tail, which smooths out metallic ringing. Lower it for a steadier pitch on held notes");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 100.0, "Takes the lows out of what goes into the reverb, to keep it from getting muddy");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 12000.0, "Takes the highs out of what goes into the reverb, for a darker sound");
        setUpKnob (lowDecaySlider, lowDecayLabel, "Low Decay", 60.0, "How long the lows (below about 200 Hz) ring, as a share of Decay. Lower keeps the bass tight");
        setUpKnob (highDecaySlider, highDecayLabel, "High Decay", 50.0, "How long the highs (above about 4 kHz) ring, as a share of Decay. Lower gives a darker tail");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0, "The stereo width of the reverb, from mono to full");

        characterLabel.setText ("Character", juce::dontSendNotification);
        characterLabel.setFont (juce::FontOptions (11.0f));
        characterLabel.setJustificationType (juce::Justification::centred);
        characterLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (characterLabel);

        const std::array<const char*, 5> characterTips {
            "Today's reverb: smooth and full-range",
            "A late-1980s 16-bit rack reverb: a sparser tail whose echoes stay apart longer, a 15 kHz band, and 16-bit grain at the very end",
            "An early-1980s budget reverb: Vintage's tail through 10-bit converters at 20 kHz, with a 7 kHz band, some aliasing and a gritty noise that follows the level",
            "A studio steel plate of the late 1950s: dense from the start, with no separate echoes, bright, and darker as it fades",
            "A vast ambient wash: the sound arrives sparse and swells in over about a third of a second, with three times the movement in the tail. "
            "Made for long Decay times"
        };
        for (size_t i = 0; i < characterButtons.size(); ++i)
        {
            auto& b = characterButtons[i];
            b.setButtonText (ReverbNode::characterNames[i]);
            int edges = 0;
            if (i > 0)                           edges |= juce::Button::ConnectedOnLeft;
            if (i + 1 < characterButtons.size()) edges |= juce::Button::ConnectedOnRight;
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
        shimmerBox.setTooltip ("Off; Input shifts what goes into the reverb, so it holds your note and the shifted note together; "
                               "Regen shifts the reverb's own sound and feeds it back in, so the tail climbs another interval on each pass; "
                               "Both does the two together");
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
        interval2Box.setTooltip ("A second interval, shifted alongside the first, each at half the level");
        content.addAndMakeVisible (intervalBox);
        content.addAndMakeVisible (interval2Box);
        intervalBinding = std::make_unique<InternalComboBoxBinding> (node.getIntervalParameter(), intervalBox);
        interval2Binding = std::make_unique<InternalComboBoxBinding> (node.getInterval2Parameter(), interval2Box);

        setUpKnob (shimmerAmountSlider, shimmerAmountLabel, "Amount", 50.0, "How strong Shimmer is. Input: how much of what goes into the reverb is shifted. Regen: how much of the shifted reverb is fed back in, so how high and how long the tail climbs");
        setUpKnob (bloomSlider, bloomLabel, "Time", ReverbNode::bloomOff,
                   "Makes the reverb swell in rather than arrive at once: the time it takes to reach its peak. Turn it right down for Off");
        setUpKnob (bloomFeedbackSlider, bloomFeedbackLabel, "Feedback", 0.0, "Feeds Bloom back on itself, for a longer tail with thinner lows. At full it rings for about 45 s");

        shimmerBinding->onParameterChanged = [this] { showStages(); };
        bloomBinding.onParameterChanged = [this] { showStages(); };
        showStages();

        // Freeze is played, not set: a footswitch of its own, lit while the reverb is held
        freezeSwitch.setTooltip ("Holds the reverb as it is, for as long as it's on, and lets nothing new in");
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
        setBaseSizes ({ baseWidth, 486 }, {}, liveWideSize (2, 2), liveNarrowSize (2, 2));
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
    static constexpr int slotWidth = 84, baseWidth = 10 + 6 * slotWidth + 96 + 10;

    void layoutContent() override
    {
        if (isReduced())
        {
            layoutLiveControls ({ { { decaySlider, decayLabel } }, { { mixSlider, mixLabel } } }, { &freezeSwitch });
            return;
        }

        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);

        // The space and the amount in the top row, the tone and width below, then the switches
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int y)
        {
            const int x = 10 + slot * slotWidth;
            label.setBounds (x, y, slotWidth, 16);
            slider.setBounds (x + 4, y + 16, slotWidth - 8, 80);
        };

        // The top two rows spread five knobs across the six slots' width
        const auto spread = [&] (juce::Slider& slider, juce::Label& label, int column, int y)
        {
            const int pitch = (content.getWidth() - 20) / 5;
            const int x = 10 + column * pitch + (pitch - slotWidth) / 2;
            label.setBounds (x, y, slotWidth, 16);
            slider.setBounds (x + 4, y + 16, slotWidth - 8, 80);
        };

        // The unit's panel: Character, the tail, the space, then Shimmer and Bloom
        const int width = content.getWidth();
        graph.setBounds (content.getLocalBounds());
        graph.setAreas ({ 6, 38, width - 12, panelBottom - 38 }, { 14, 76, width - 28, 58 });

        const int segment = 96;
        const int characterLeft = width / 2 - 5 * segment / 2;
        for (size_t i = 0; i < characterButtons.size(); ++i)
            characterButtons[i].setBounds (characterLeft + (int) i * segment, 46, segment, 22);

        spread (mixSlider, mixLabel, 0, 138);
        spread (preDelaySlider, preDelayLabel, 1, 138);
        spread (sizeSlider, sizeLabel, 2, 138);
        spread (decaySlider, decayLabel, 3, 138);
        spread (modulationSlider, modulationLabel, 4, 138);

        // Shimmer over the first three columns: its mode and intervals, then Amount; Bloom over the last two
        const int pitch = (width - 20) / 5;
        const int stage = 240;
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

        // Curve's own below: Width and the tone, then the Freeze and On footswitches
        const int below = panelBottom + 8;
        place (widthSlider, widthLabel, 0, below);
        place (lowCutSlider, lowCutLabel, 1, below);
        place (highCutSlider, highCutLabel, 2, below);
        place (lowDecaySlider, lowDecayLabel, 3, below);
        place (highDecaySlider, highDecayLabel, 4, below);
        freezeSwitch.setBounds (width - 10 - 2 * switchWidth - 8, below, switchWidth, 110);
        characterLabel.setVisible (false);
    }

    static constexpr int panelBottom = 362, switchWidth = 86;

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
            auto worked = node.previewTail (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, tail = std::move (worked)]
            {
                graph.setEnvelope (tail, 0.0, colour, "The reverb alone, after a short burst of noise at -12 dBFS");
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();
    }

    /** Shimmer's Amount and intervals do nothing while it's Off, as Bloom's Feedback while Bloom is. */
    void showStages()
    {
        const bool shimmer = node.getShimmerParameter().getIndex() != ReverbDsp::shimmerOff;
        const bool bloom = node.getBloomParameter().get() >= (float) ReverbDsp::minBloomSeconds - 0.001f;
        for (juce::Component* c : { (juce::Component*) &shimmerAmountSlider, (juce::Component*) &shimmerAmountLabel,
                                    (juce::Component*) &intervalBox, (juce::Component*) &interval2Box,
                                    (juce::Component*) &intervalLabel, (juce::Component*) &interval2Label })
            c->setEnabled (shimmer);
        bloomFeedbackSlider.setEnabled (bloom);
        bloomFeedbackLabel.setEnabled (bloom);
    }

    /** A plate is one size and doesn't move: Size and Modulation do nothing with it. */
    void showCharacter()
    {
        const bool plate = node.getCharacterParameter().getIndex() == ReverbDsp::plate;
        sizeSlider.setEnabled (! plate);
        modulationSlider.setEnabled (! plate);
        sizeSlider.setTooltip (plate ? "Off for Plate: a plate is one size" : "How big the space is, from a small room to a large hall");
        modulationSlider.setTooltip (plate ? "Off for Plate: a plate doesn't move"
                                           : "Slow movement in the tail, which smooths out metallic ringing. Lower it for a steadier pitch on held notes");
        sizeLabel.setEnabled (! plate);
        modulationLabel.setEnabled (! plate);
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { content.getWidth() - 10 - switchWidth, panelBottom + 8, switchWidth, 110 };
    }

    std::array<juce::Slider*, 8> panelKnobs()
    {
        return { &mixSlider, &preDelaySlider, &sizeSlider, &decaySlider, &modulationSlider,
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
    juce::Label characterLabel;
    std::array<juce::TextButton, 5> characterButtons;
    juce::Label shimmerLabel, bloomHeading, shimmerModeLabel, intervalLabel, interval2Label;
    juce::ComboBox shimmerBox, intervalBox, interval2Box;
    juce::Slider shimmerAmountSlider, bloomSlider, bloomFeedbackSlider;
    juce::Label shimmerAmountLabel, bloomLabel, bloomFeedbackLabel;
    juce::Slider mixSlider, preDelaySlider, sizeSlider, decaySlider, modulationSlider,
                 lowCutSlider, highCutSlider, lowDecaySlider, highDecaySlider, widthSlider;
    juce::Label mixLabel, preDelayLabel, sizeLabel, decayLabel, modulationLabel,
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
                                                      &characterButtons[4] }, 1 };
    InternalButtonBinding bypassBinding     { node.getBypassParam(), bypassSwitch };
    InternalSliderBinding shimmerAmountBinding { node.getShimmerAmountParameter(), shimmerAmountSlider };
    InternalSliderBinding bloomBinding         { node.getBloomParameter(), bloomSlider };
    InternalSliderBinding bloomFeedbackBinding { node.getBloomFeedbackParameter(), bloomFeedbackSlider };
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
                             { "shimmer", "Regen" }, { "shimmerAmount", 40.0 }, { "shimmerInterval", "Octave Up" } } },
        { "Bloom Swell",   { { "mix", 40.0 }, { "preDelay", 15.0 }, { "size", 75.0 }, { "decay", 4.0 }, { "modulation", 35.0 },
                             { "lowCut", 150.0 }, { "highCut", 9000.0 }, { "bloom", 0.6 }, { "bloomFeedback", 30.0 } } },
        { "Dark Ambience", { { "mix", 40.0 }, { "preDelay", 20.0 }, { "size", 95.0 }, { "decay", 12.0 }, { "modulation", 50.0 },
                             { "lowCut", 60.0 }, { "highCut", 3000.0 }, { "lowDecay", 120.0 }, { "highDecay", 20.0 } } },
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

std::vector<float> ReverbNode::previewTail (double seconds, int points) const
{
    return ReverbDsp::previewTail (makeControls(), seconds, points);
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
    return c;
}

double ReverbNode::getTailLengthSeconds() const
{
    if (freezeParam->isOn())
        return std::numeric_limits<double>::infinity();

    // Long enough to fall 100 dB, in the band that rings longest, or Bloom's feedback if that's longer
    double longest = decayParam->get() * juce::jmax (1.0f, lowDecayParam->get() / 100.0f);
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

    // Not yet prepared: the input passes through
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)
        return;

    updateControls();
    const bool monoInput = getTotalNumInputChannels() == 1;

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

    xml.setAttribute ("freeze", freezeParam->isOn());
    xml.setAttribute ("character", characterNames[(size_t) juce::jlimit (0, (int) characterNames.size() - 1, characterParam->getIndex())]);
    xml.setAttribute ("shimmer", shimmerNames[(size_t) juce::jlimit (0, (int) shimmerNames.size() - 1, shimmerParam->getIndex())]);
    xml.setAttribute ("shimmerAmount", (double) shimmerAmountParam->get());
    xml.setAttribute ("shimmerInterval", intervalSemitones (intervalParam->getIndex()));
    xml.setAttribute ("shimmerInterval2", interval2Param->getIndex() <= 0 ? 0 : intervalSemitones (interval2Param->getIndex() - 1));
    xml.setAttribute ("bloom", bloomSeconds());
    xml.setAttribute ("bloomFeedback", (double) bloomFeedbackParam->get());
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

            freezeParam->set (xml->getBoolAttribute ("freeze", false) ? 1.0f : 0.0f);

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
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
            presets.restoreFromState (xml->getStringAttribute ("preset"), xml->getBoolAttribute ("presetModified", false));
        }
    }
}
