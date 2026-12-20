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
/*  The Speaker Emulation's window: Classic or Natural, then the model's knobs. Classic: Ambience,
    Size and Damping. Natural: the room (Finish, Width, Length, Height, Treatment, Reflections, Ambience)
    above the speakers (Distance, Angle, Monitors, Console), the listener (Head, Pinna) and Room EQ. The footswitch
    on the right.
*/
class SpeakerEmulationEditor final : public Curve::ScalingEditor,
                                     private juce::Timer
{
public:
    explicit SpeakerEmulationEditor (SpeakerEmulationNode& owner)
        : ScalingEditor (owner, baseSizeFor (isNatural (owner)).x, baseSizeFor (isNatural (owner)).y, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Speaker Emulation", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 2> modelTips {
            "A control room's sound, with Size and Damping to change it",
            "A room you set up: its size, its walls, and where the speakers stand"
        };
        for (size_t i = 0; i < modelButtons.size(); ++i)
        {
            auto& b = modelButtons[i];
            b.setButtonText (i == 0 ? "Classic" : "Natural");
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            b.setColour (juce::TextButton::textColourOnId, Curve::Colours::text);
            b.setTooltip (modelTips[i]);
            content.addAndMakeVisible (b);
        }

        setUpKnob (ambienceSlider, ambienceLabel, "Ambience", 0.0,
                   "How loud the room is against the speakers (double-click for 0 dB; all the way down: no room, just the speakers' direct sound)");
        setUpKnob (sizeSlider, sizeLabel, "Size", 100.0,
                   "The room's times: its reflections come later and it rings longer when bigger (double-click for 100%)");
        setUpKnob (dampingSlider, dampingLabel, "Damping", 0.0,
                   "Shortens how long the room's treble rings, for a deader, darker room (double-click for 0%)");

        const SpeakerEmulationDsp::Settings defaults;
        const auto meters = [] (double v) { return juce::String (v, 1) + " m)"; };
        const auto percent = [] (double v) { return juce::String (juce::roundToInt (100.0 * v)) + "%)"; };
        setUpKnob (widthSlider, widthLabel, "Width", defaults.widthMeters,
                   "The room from side to side (double-click for " + meters (defaults.widthMeters));
        setUpKnob (lengthSlider, lengthLabel, "Length", defaults.lengthMeters,
                   "The room from front to back. With Mains you sit where Distance puts you; with the others, 38% of the way back from the front wall, "
                   "or further if the speakers need it (double-click for "
                       + meters (defaults.lengthMeters));
        setUpKnob (heightSlider, heightLabel, "Height", defaults.heightMeters, "Floor to ceiling (double-click for " + meters (defaults.heightMeters));
        setUpKnob (treatmentSlider, treatmentLabel, "Treatment", 100.0 * defaults.treatment,
                   "How much the walls absorb: 0% bare and lively, 100% heavily treated and dead (double-click for " + percent (defaults.treatment));
        setUpKnob (reflectionsSlider, reflectionsLabel, "Reflections", 100.0 * defaults.reflections,
                   "How much of the sound meeting a wall comes back as a clear reflection; the rest the walls scatter into the room's sound "
                   "(double-click for " + percent (defaults.reflections));
        setUpKnob (distanceSlider, distanceLabel, "Distance", defaults.distanceMeters, {});
        setUpKnob (angleSlider, angleLabel, "Angle", defaults.angleDegrees,
                   "How far to each side the speakers are, from 15 to 60 degrees (double-click for 30)");

        setUpKnob (headSlider, headLabel, "Head", 100.0 * defaults.headSize,
                   "Your head's width against the measured head's: a wider head puts the sound's arrival at your two ears further apart "
                   "(double-click for 100%)");
        setUpKnob (pinnaSlider, pinnaLabel, "Pinna", 100.0 * defaults.pinnaSize,
                   "Your outer ears' size against the measured head's: larger ears tune their resonances and notches lower "
                   "(double-click for 100%)");

        setUpKnob (roomEqSlider, roomEqLabel, "Room EQ", 100.0 * defaults.roomEq,
                   "Corrects the room's bass, as a control room's EQ would: a centered sound's bass brought toward the speakers' own, "
                   "below 250 Hz (double-click for 0%)");
        consoleButton.setColour (juce::ToggleButton::tickColourId, Curve::Colours::accent);
        consoleButton.setTooltip ("A mixing console in front of you: its top reflects some of the speakers' sound up to your ears, and it stands in the way of what comes off the floor");
        content.addAndMakeVisible (consoleButton);

        monitorsBox.addItemList ({ "Mains", "Midfield", "Coaxial", "Nearfield" }, 1);
        monitorsBox.setTooltip ("The speakers. Mains: large monitors set into the front wall above the window, narrow and deep. "
                                "Midfield, Coaxial and Nearfield stand free at ear height, each wider and shallower in the bass");
        content.addAndMakeVisible (monitorsBox);
        monitorsLabel.setText ("Monitors", juce::dontSendNotification);
        monitorsLabel.setFont (juce::FontOptions (11.0f));
        monitorsLabel.setJustificationType (juce::Justification::centred);
        monitorsLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (monitorsLabel);
        monitorsBinding = std::make_unique<InternalComboBoxBinding> (node.getMonitorsParameter(), monitorsBox);
        monitorsBinding->onParameterChanged = [this] { showDistanceDefault(); };
        showDistanceDefault();

        finishBox.addItemList ({ "Panels", "Wood" }, 1);
        finishBox.setTooltip ("What the room's treatment and floor are made of. Panels: porous panels and carpet, which absorb the treble "
                              "at least as much as the mids, so the room's sound darkens as it dies away. Wood: slatted wood and a wooden "
                              "floor, which absorb the mids more than the treble, so the room's sound is brighter and brightens as it dies away");
        content.addAndMakeVisible (finishBox);
        finishLabel.setText ("Finish", juce::dontSendNotification);
        finishLabel.setFont (juce::FontOptions (11.0f));
        finishLabel.setJustificationType (juce::Justification::centredRight);
        finishLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (finishLabel);
        finishBinding = std::make_unique<InternalComboBoxBinding> (node.getFinishParameter(), finishBox);

        for (auto* label : { &roomLabel, &speakersLabel, &listenerLabel })
        {
            label->setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
            label->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            content.addAndMakeVisible (label);
        }
        roomLabel.setText ("Room", juce::dontSendNotification);
        speakersLabel.setText ("Speakers", juce::dontSendNotification);
        listenerLabel.setText ("Listener", juce::dontSendNotification);

        // While a change is being made into the new room, the last one plays: say so
        updatingLabel.setText (juce::String::fromUTF8 ("Updating\xe2\x80\xa6"), juce::dontSendNotification);
        updatingLabel.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
        updatingLabel.setColour (juce::Label::textColourId, Curve::Colours::accent);
        updatingLabel.setTooltip ("Making the room for the new settings: until it's ready, you hear the settings before");
        content.addChildComponent (updatingLabel);
        startTimerHz (10);

        modelBinding.onParameterChanged = [this] { showModel(); };
        setCompactName ("Speakers");
        setSwitchingSizes (fullSwitchingSize (baseSizeFor (true), baseSizeFor (false)));
        openAtBaseSize();
        showModel();
    }

    ~SpeakerEmulationEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int slotWidth = 100, knobTop = 72, rowHeight = 128;

    static bool isNatural (SpeakerEmulationNode& n) { return n.getModelParameter().getIndex() == 1; }

    static juce::Point<int> baseSizeFor (bool natural)
    {
        return natural ? juce::Point<int> (10 + 6 * slotWidth + 110, knobTop + 2 * rowHeight)
                       : juce::Point<int> (10 + 3 * slotWidth + 110, knobTop + rowHeight + 4);
    }

    void layoutContent() override
    {
        titleLabel.setBounds (10, 10, content.getWidth() - 20, 20);
        modelButtons[0].setBounds (14, 38, 72, 24);
        modelButtons[1].setBounds (86, 38, 72, 24);
        updatingLabel.setBounds (166, 42, 90, 16);

        const auto place = [] (juce::Slider& slider, juce::Label& label, int slot, int top)
        {
            const int left = 10 + slot * slotWidth;
            label.setBounds (left, top, slotWidth, 16);
            slider.setBounds (left + 4, top + 16, slotWidth - 8, 100);
        };

        if (natural)
        {
            roomLabel.setBounds (14, knobTop - 4, 60, 14);
            finishLabel.setBounds (10 + 3 * slotWidth, 41, 54, 16);
            finishBox.setBounds (10 + 3 * slotWidth + 60, 38, slotWidth + 30, 22);
            speakersLabel.setBounds (14, knobTop + rowHeight - 4, 80, 14);
            listenerLabel.setBounds (14 + 3 * slotWidth, knobTop + rowHeight - 4, 80, 14);
            place (widthSlider, widthLabel, 0, knobTop + 8);
            place (lengthSlider, lengthLabel, 1, knobTop + 8);
            place (heightSlider, heightLabel, 2, knobTop + 8);
            place (treatmentSlider, treatmentLabel, 3, knobTop + 8);
            place (reflectionsSlider, reflectionsLabel, 4, knobTop + 8);
            place (distanceSlider, distanceLabel, 0, knobTop + rowHeight + 8);
            place (angleSlider, angleLabel, 1, knobTop + rowHeight + 8);
            monitorsLabel.setBounds (10 + 2 * slotWidth, knobTop + rowHeight + 8, slotWidth, 16);
            monitorsBox.setBounds (10 + 2 * slotWidth + 6, knobTop + rowHeight + 8 + 46, slotWidth - 12, 22);
            place (ambienceSlider, ambienceLabel, 5, knobTop + 8);
            place (headSlider, headLabel, 3, knobTop + rowHeight + 8);
            place (pinnaSlider, pinnaLabel, 4, knobTop + rowHeight + 8);
            place (roomEqSlider, roomEqLabel, 5, knobTop + rowHeight + 8);
            consoleButton.setBounds (10 + 2 * slotWidth + 6, knobTop + rowHeight + 8 + 76, slotWidth - 12, 22);
        }
        else
        {
            place (ambienceSlider, ambienceLabel, 0, knobTop);
            place (sizeSlider, sizeLabel, 1, knobTop);
            place (dampingSlider, dampingLabel, 2, knobTop);
        }
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + (natural ? 6 : 3) * slotWidth + 10, knobTop - 34, 90, 130 };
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

    /** Each model's knobs, at its own size. */
    void showModel()
    {
        natural = isNatural (node);
        for (auto* c : std::initializer_list<juce::Component*> { &sizeSlider, &sizeLabel, &dampingSlider, &dampingLabel })
            c->setVisible (! natural);
        for (auto* c : std::initializer_list<juce::Component*> { &widthSlider, &widthLabel, &lengthSlider, &lengthLabel, &heightSlider,
                                                                &heightLabel, &treatmentSlider, &treatmentLabel, &reflectionsSlider,
                                                                &reflectionsLabel, &distanceSlider,
                                                                &distanceLabel, &angleSlider, &angleLabel, &monitorsBox, &monitorsLabel,
                                                                &headSlider, &headLabel, &pinnaSlider, &pinnaLabel, &roomEqSlider,
                                                                &roomEqLabel, &consoleButton, &finishBox, &finishLabel,
                                                                &roomLabel, &speakersLabel, &listenerLabel })
            c->setVisible (natural);

        setBaseSizes (baseSizeFor (natural));
        layoutContent();
    }

    /** Distance's default is the speakers' kind's: double-click goes there. */
    void showDistanceDefault()
    {
        const int kind = juce::jlimit (0, SpeakerEmulationDsp::numMonitors - 1, node.getMonitorsParameter().getIndex());
        const double d = SpeakerEmulationDsp::defaultDistanceMeters[kind];
        distanceSlider.setDoubleClickReturnValue (true, d);
        distanceSlider.setTooltip ("How far the speakers are from you. Mains stay in the front wall and you move; the others move, and in a small room "
                                   "may stop short of this. Each kind starts where it's usually listened to from, and changing the kind moves Distance "
                                   "with it until you set Distance yourself (double-click for " + juce::String (d, 1) + " m)");
    }

    void timerCallback() override
    {
        const bool updating = node.isUpdating();
        if (updating != updatingLabel.isVisible())
            updatingLabel.setVisible (updating);
    }

    SpeakerEmulationNode& node;
    bool natural = false;
    juce::Label updatingLabel;
    juce::Label titleLabel, roomLabel, speakersLabel, listenerLabel, monitorsLabel, finishLabel;
    juce::ComboBox monitorsBox, finishBox;
    std::array<juce::TextButton, 2> modelButtons;
    juce::Label ambienceLabel, sizeLabel, dampingLabel, widthLabel, lengthLabel, heightLabel, treatmentLabel, reflectionsLabel, distanceLabel,
                angleLabel, headLabel, pinnaLabel, roomEqLabel;
    juce::Slider ambienceSlider, sizeSlider, dampingSlider, widthSlider, lengthSlider, heightSlider, treatmentSlider, reflectionsSlider, distanceSlider,
                 angleSlider, headSlider, pinnaSlider, roomEqSlider;
    juce::ToggleButton consoleButton { "Console" };

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &modelButtons[0], &modelButtons[1] }, 1 };
    InternalSliderBinding ambienceBinding  { node.getAmbienceParameter(), ambienceSlider };
    InternalSliderBinding sizeBinding      { node.getSizeParameter(), sizeSlider };
    InternalSliderBinding dampingBinding   { node.getDampingParameter(), dampingSlider };
    InternalSliderBinding widthBinding     { node.getWidthParameter(), widthSlider };
    InternalSliderBinding lengthBinding    { node.getLengthParameter(), lengthSlider };
    InternalSliderBinding heightBinding    { node.getHeightParameter(), heightSlider };
    InternalSliderBinding treatmentBinding { node.getTreatmentParameter(), treatmentSlider };
    InternalSliderBinding reflectionsBinding { node.getReflectionsParameter(), reflectionsSlider };
    InternalSliderBinding distanceBinding  { node.getDistanceParameter(), distanceSlider };
    InternalSliderBinding angleBinding     { node.getAngleParameter(), angleSlider };
    InternalSliderBinding headBinding      { node.getHeadParameter(), headSlider };
    InternalSliderBinding pinnaBinding     { node.getPinnaParameter(), pinnaSlider };
    InternalSliderBinding roomEqBinding    { node.getRoomEqParameter(), roomEqSlider };
    InternalButtonBinding consoleBinding      { node.getConsoleParameter(), consoleButton };
    InternalButtonBinding bypassBinding    { node.getBypassParam(), bypassSwitch };
    std::unique_ptr<InternalComboBoxBinding> monitorsBinding, finishBinding;
};

juce::AudioProcessorEditor* SpeakerEmulationNode::createEditor()
{
    return new SpeakerEmulationEditor (*this);
}
