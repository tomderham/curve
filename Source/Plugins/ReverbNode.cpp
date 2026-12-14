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

//==============================================================================
class ReverbEditor final : public Curve::ScalingEditor
{
public:
    explicit ReverbEditor (ReverbNode& owner)
        : ScalingEditor (owner, 440, 340, Bypass::withSwitch),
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

        const std::array<const char*, 4> characterTips {
            "Today's reverb: smooth and full-range",
            "A late-1980s 16-bit rack reverb: a sparser tail whose echoes stay apart longer, a 15 kHz band, and 16-bit grain at the very end",
            "An early-1980s budget reverb: Vintage's tail through 10-bit converters at 20 kHz, with a 7 kHz band, some aliasing and a gritty noise that follows the level",
            "A studio steel plate of the late 1950s: dense from the start, with no separate echoes, bright, and darker as it fades"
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

        freezeButton.setTooltip ("Holds the reverb as it is, for as long as it's on, and lets nothing new in");
        freezeButton.setColour (juce::TextButton::buttonOnColourId, colour);
        content.addAndMakeVisible (freezeButton);

        characterBinding.onParameterChanged = [this] { showCharacter(); };
        showCharacter();

        setAccent (colour);
        openAtBaseSize();
    }

    ~ReverbEditor() override
    {
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 84;   // five slots across the base width

    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);

        // The space and the amount in the top row, the tone and width below, then the switches
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int y)
        {
            const int x = 10 + slot * slotWidth;
            label.setBounds (x, y, slotWidth, 16);
            slider.setBounds (x + 4, y + 16, slotWidth - 8, 80);
        };

        place (mixSlider, mixLabel, 0, 36);
        place (preDelaySlider, preDelayLabel, 1, 36);
        place (sizeSlider, sizeLabel, 2, 36);
        place (decaySlider, decayLabel, 3, 36);
        place (modulationSlider, modulationLabel, 4, 36);

        place (lowCutSlider, lowCutLabel, 0, 140);
        place (highCutSlider, highCutLabel, 1, 140);
        place (lowDecaySlider, lowDecayLabel, 2, 140);
        place (highDecaySlider, highDecayLabel, 3, 140);
        place (widthSlider, widthLabel, 4, 140);

        freezeButton.setBounds (10 + 3 * slotWidth + 4, 286, slotWidth - 8, 24);

        characterLabel.setBounds (14, 266, 3 * slotWidth - 8, 16);
        const int segment = (3 * slotWidth - 8) / (int) characterButtons.size();
        for (size_t i = 0; i < characterButtons.size(); ++i)
            characterButtons[i].setBounds (14 + (int) i * segment, 286, segment, 24);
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
        return { 10 + 4 * slotWidth, 240, slotWidth, 96 };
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
    juce::Label titleLabel;
    juce::TextButton freezeButton { "Freeze" };
    juce::Label characterLabel;
    std::array<juce::TextButton, 4> characterButtons;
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
    InternalButtonBinding freezeBinding     { node.getFreezeParameter(), freezeButton };
    InternalChoiceButtonsBinding characterBinding { node.getCharacterParameter(),
                                                    { &characterButtons[0], &characterButtons[1], &characterButtons[2], &characterButtons[3] }, 1 };
    InternalButtonBinding bypassBinding     { node.getBypassParam(), bypassSwitch };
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
ReverbNode::ReverbNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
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
    reverb.setControls (c);
}

double ReverbNode::getTailLengthSeconds() const
{
    if (freezeParam->isOn())
        return std::numeric_limits<double>::infinity();

    // Long enough to fall 100 dB, in the band that rings longest
    const double longest = decayParam->get() * juce::jmax (1.0f, lowDecayParam->get() / 100.0f);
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
    xml.setAttribute ("bypass", bypassParam->isOn());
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
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
