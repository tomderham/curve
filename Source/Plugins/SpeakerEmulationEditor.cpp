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

#include "SpeakerEmulationNode.h"
#include "ScalingEditor.h"

//==============================================================================
class SpeakerEmulationEditor final : public Curve::ScalingEditor
{
public:
    explicit SpeakerEmulationEditor (SpeakerEmulationNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Speaker Emulation", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpKnob (ambienceSlider, ambienceLabel, "Ambience", 0.0,
                   "How loud the room is against the speakers (double-click for 0 dB; all the way down: no room, just the crossfeed)");
        setUpKnob (sizeSlider, sizeLabel, "Size", 100.0,
                   "The room's times: its reflections come later and it rings longer when bigger (double-click for 100%)");
        setUpKnob (dampingSlider, dampingLabel, "Damping", 0.0,
                   "Shortens how long the room's treble rings, for a deader, darker room (double-click for 0%)");

        setCompactName ("Speakers");
        openAtBaseSize();
    }

    ~SpeakerEmulationEditor() override
    {
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 100, knobTop = 40;
    static constexpr int baseWidth = 10 + 3 * slotWidth + 110, baseHeight = 170;

    // The three knobs on the left, the bypass switch on the right
    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        int left = 10;
        for (auto [slider, label] : { std::pair { &ambienceSlider, &ambienceLabel }, std::pair { &sizeSlider, &sizeLabel },
                                      std::pair { &dampingSlider, &dampingLabel } })
        {
            label->setBounds (left, knobTop, slotWidth, 16);
            slider->setBounds (left + 4, knobTop + 16, slotWidth - 8, 100);
            left += slotWidth;
        }
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 3 * slotWidth + 10, knobTop, 90, 118 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    SpeakerEmulationNode& node;
    juce::Label titleLabel, ambienceLabel, sizeLabel, dampingLabel;
    juce::Slider ambienceSlider, sizeSlider, dampingSlider;

    InternalSliderBinding ambienceBinding { node.getAmbienceParameter(), ambienceSlider };
    InternalSliderBinding sizeBinding     { node.getSizeParameter(), sizeSlider };
    InternalSliderBinding dampingBinding  { node.getDampingParameter(), dampingSlider };
    InternalButtonBinding bypassBinding   { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* SpeakerEmulationNode::createEditor()
{
    return new SpeakerEmulationEditor (*this);
}
