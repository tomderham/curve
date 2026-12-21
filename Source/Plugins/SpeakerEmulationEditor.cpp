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
#include "Faceplate.h"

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
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Speaker Emulation", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 2> modelTips {
            "A ready-made control room, adjusted with Size and Damping",
            "A room you set up: size, walls and speakers"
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
                   "Level of the room sound. At minimum, you hear only the speakers");
        setUpKnob (sizeSlider, sizeLabel, "Size", 100.0,
                   "Larger rooms reflect later and ring longer");
        setUpKnob (dampingSlider, dampingLabel, "Damping", 0.0,
                   "Higher makes the room darker and deader");

        const SpeakerEmulationDsp::Settings defaults;
        setUpKnob (widthSlider, widthLabel, "Width", defaults.widthMeters,
                   "Room width, side to side");
        setUpKnob (lengthSlider, lengthLabel, "Length", defaults.lengthMeters,
                   "Room length, front to back");
        setUpKnob (heightSlider, heightLabel, "Height", defaults.heightMeters, "Room height");
        setUpKnob (treatmentSlider, treatmentLabel, "Treatment", 100.0 * defaults.treatment,
                   "How much the walls absorb: 0% is lively, 100% dead");
        setUpKnob (reflectionsSlider, reflectionsLabel, "Reflections", 100.0 * defaults.reflections,
                   "How clear the wall reflections are; lower scatters them");
        setUpKnob (distanceSlider, distanceLabel, "Distance", defaults.distanceMeters, {});
        setUpKnob (angleSlider, angleLabel, "Angle", defaults.angleDegrees,
                   "How far to each side the speakers are");

        setUpKnob (headSlider, headLabel, "Head", 100.0 * defaults.headSize,
                   "Raise for a wider head, lower for a narrower one");
        setUpKnob (pinnaSlider, pinnaLabel, "Pinna", 100.0 * defaults.pinnaSize,
                   "Raise for larger ears, lower for smaller ones");

        setUpKnob (roomEqSlider, roomEqLabel, "Room EQ", 100.0 * defaults.roomEq,
                   "Evens out the room's bass");
        consoleButton.setColour (juce::ToggleButton::tickColourId, Curve::Colours::accent);
        consoleButton.setTooltip ("Adds the reflections of a mixing console in front of you");
        content.addAndMakeVisible (consoleButton);

        monitorsBox.addItemList ({ "Mains", "Midfield", "Coaxial", "Nearfield" }, 1);
        monitorsBox.setTooltip ("Speaker type. Mains are set into the front wall; the others stand free");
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
        finishBox.setTooltip ("Panels give a darker room, Wood a brighter one");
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
        updatingLabel.setTooltip ("You hear the previous settings until the new room is ready");
        content.addChildComponent (updatingLabel);
        startTimerHz (10);

        modelBinding.onParameterChanged = [this] { showModel(); };
        setCompactName ("Speakers");
        setSwitchingSizes ({ baseWidth, baseHeight });
        openAtBaseSize();
        showModel();
    }

    ~SpeakerEmulationEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

private:
    // One size for both models, Natural's, so switching doesn't rescale the window's controls
    static constexpr int slotWidth = 100, knobTop = 80, rowHeight = 128;
    static constexpr int baseWidth = 10 + 6 * slotWidth + 110, baseHeight = knobTop + 2 * rowHeight;

    // Classic's three knobs, larger, in the middle of the room Natural's two rows take
    static constexpr int classicSlot = 140, classicKnob = 130;

    static bool isNatural (SpeakerEmulationNode& n) { return n.getModelParameter().getIndex() == 1; }

    void layoutContent() override
    {
        titleLabel.setBounds (Curve::Faceplate::Layout::title (content.getWidth()));
        const int rowTop = Curve::Faceplate::Layout::tabsTop;   // as far under the title row as other effects' tabs
        modelButtons[0].setBounds (14, rowTop, 72, 24);
        modelButtons[1].setBounds (86, rowTop, 72, 24);
        updatingLabel.setBounds (166, rowTop + 4, 90, 16);

        const auto place = [] (juce::Slider& slider, juce::Label& label, int slot, int top)
        {
            const int left = 10 + slot * slotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth, 100);
        };

        if (natural)
        {
            roomLabel.setBounds (14, knobTop - 4, 60, 14);
            finishLabel.setBounds (10 + 3 * slotWidth, rowTop + 3, 54, 16);
            finishBox.setBounds (10 + 3 * slotWidth + 60, rowTop, slotWidth + 30, 22);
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
            const int left = 10 + (6 * slotWidth - 3 * classicSlot) / 2;
            const int classicTop = knobTop + (2 * rowHeight - 16 - classicKnob) / 2;
            int x = left;
            for (auto [slider, label] : { std::pair { &ambienceSlider, &ambienceLabel }, std::pair { &sizeSlider, &sizeLabel },
                                          std::pair { &dampingSlider, &dampingLabel } })
            {
                Curve::Faceplate::Layout::placeKnob (*slider, *label, x, classicTop, classicSlot, classicKnob);
                x += classicSlot;
            }
        }
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 6 * slotWidth + 10, knobTop - 34, 90, 130 };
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

    /** Each model's knobs. */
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

        setBaseSizes ({ baseWidth, baseHeight });
        layoutContent();
    }

    /** Distance's default is the speakers' kind's: double-click goes there. */
    void showDistanceDefault()
    {
        const int kind = juce::jlimit (0, SpeakerEmulationDsp::numMonitors - 1, node.getMonitorsParameter().getIndex());
        const double d = SpeakerEmulationDsp::defaultDistanceMeters[kind];
        distanceSlider.setDoubleClickReturnValue (true, d);
        distanceSlider.setTooltip ("How far the speakers are from you; a small room may limit it");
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
