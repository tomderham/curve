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
#include "FaceplateGraph.h"

//==============================================================================
/*  The Speaker Emulation's window: Classic or Natural, a picture of what the ears get, then the
    model's knobs. Classic: Ambience, Size and Damping. Natural: the room (Finish, Width, Length,
    Height, Treatment, Reflections, Ambience) above the speakers (Distance, Angle, Monitors, Console),
    the listener (Head, Pinna) and Room EQ. On and off in the title row.
*/
class SpeakerEmulationEditor final : public Curve::ScalingEditor,
                                     private juce::Timer
{
public:
    explicit SpeakerEmulationEditor (SpeakerEmulationNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        content.addAndMakeVisible (graph);
        graph.setColour (Curve::Colours::accent);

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
                   "Level of the room against the speakers");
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
                   "How clear the wall reflections are");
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
        holdLevelButton.setColour (juce::ToggleButton::tickColourId, Curve::Colours::accent);
        holdLevelButton.setTooltip ("Off, the speakers get quieter as Distance goes up");
        content.addAndMakeVisible (holdLevelButton);

        monitorsBox.addItemList ({ "Mains", "Midfield", "Coaxial", "Nearfield" }, 1);
        monitorsBox.setTooltip ("What kind of speakers they are");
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

        // Where the speakers stand, which in a small room may be less than set
        distanceSlider.textFromValueFunction = [this] (double v) { return node.getDistanceText (v); };
        angleSlider.textFromValueFunction = [this] (double v) { return node.getAngleText (v); };
        showPlacement();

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
    static constexpr int slotWidth = 96, rowTop = Curve::Faceplate::Layout::knobsTop, secondRowTop = rowTop + 104;
    static constexpr int panelWidth = 6 * slotWidth + 8, panelBottom = secondRowTop + 100;
    static constexpr int baseWidth = panelWidth + 12, baseHeight = panelBottom + 6;

    // Classic's three knobs, larger, in the middle of the room Natural's two rows take
    static constexpr int classicSlot = 140, classicKnob = 130;

    static bool isNatural (SpeakerEmulationNode& n) { return n.getModelParameter().getIndex() == 1; }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        titleLabel.setBounds (L::title (content.getWidth()));
        graph.setBounds (content.getLocalBounds());
        graph.setAreas ({ 6, L::panelTop, panelWidth, panelBottom - L::panelTop }, { 14, L::wellTop, panelWidth - 16, L::wellHeight });
        modelButtons[0].setBounds (14, L::tabsTop, 80, L::tabsHeight);
        modelButtons[1].setBounds (94, L::tabsTop, 80, L::tabsHeight);
        updatingLabel.setBounds (184, L::tabsTop + 3, 90, 16);

        if (natural)
        {
            const int right = 6 + panelWidth - 8;
            finishBox.setBounds (right - 110, L::tabsTop, 110, L::tabsHeight);
            finishLabel.setBounds (right - 110 - 60, L::tabsTop + 3, 54, 16);

            // The room's size, and what its walls do
            L::placeKnobInSlot (widthSlider, widthLabel, 0, slotWidth, rowTop);
            L::placeKnobInSlot (lengthSlider, lengthLabel, 1, slotWidth, rowTop);
            L::placeKnobInSlot (heightSlider, heightLabel, 2, slotWidth, rowTop);
            L::placeKnobInSlot (treatmentSlider, treatmentLabel, 3, slotWidth, rowTop);
            L::placeKnobInSlot (reflectionsSlider, reflectionsLabel, 4, slotWidth, rowTop);
            L::placeKnobInSlot (ambienceSlider, ambienceLabel, 5, slotWidth, rowTop);

            // The speakers, the listener, and the correction
            L::placeKnobInSlot (distanceSlider, distanceLabel, 0, slotWidth, secondRowTop);
            L::placeKnobInSlot (angleSlider, angleLabel, 1, slotWidth, secondRowTop);
            const int left = 10 + 2 * slotWidth;
            monitorsLabel.setBounds (left, secondRowTop, slotWidth, L::labelHeight);
            monitorsBox.setBounds (left + 2, secondRowTop + 22, slotWidth - 6, 22);
            consoleButton.setBounds (left - 4, secondRowTop + 49, slotWidth + 3, 22);
            holdLevelButton.setBounds (left - 4, secondRowTop + 73, slotWidth + 3, 22);
            L::placeKnobInSlot (headSlider, headLabel, 3, slotWidth, secondRowTop);
            L::placeKnobInSlot (pinnaSlider, pinnaLabel, 4, slotWidth, secondRowTop);
            L::placeKnobInSlot (roomEqSlider, roomEqLabel, 5, slotWidth, secondRowTop);

            const auto divider = [] (int slot, int top) { return juce::Rectangle<int> (10 + slot * slotWidth, top + 6, 1, 84); };
            graph.setDividers ({ divider (3, rowTop), divider (3, secondRowTop), divider (5, secondRowTop) });
        }
        else
        {
            const int classicTop = rowTop + (panelBottom - rowTop - L::labelHeight - classicKnob) / 2;
            int x = 6 + (panelWidth - 3 * classicSlot) / 2;
            for (auto [slider, label] : { std::pair { &ambienceSlider, &ambienceLabel }, std::pair { &sizeSlider, &sizeLabel },
                                          std::pair { &dampingSlider, &dampingLabel } })
            {
                L::placeKnob (*slider, *label, x, classicTop, classicSlot, classicKnob);
                x += classicSlot;
            }
            graph.setDividers ({});
        }
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return getTitleRowBypassArea();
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
                                                                &roomEqLabel, &consoleButton, &holdLevelButton, &finishBox, &finishLabel })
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
        distanceSlider.setTooltip ("How far the speakers are from you");
    }

    /** Distance's and Angle's text: it also depends on the room, the speakers and each other. */
    void showPlacement()
    {
        const auto distance = node.getDistanceText (distanceSlider.getValue()), angle = node.getAngleText (angleSlider.getValue());
        if (distance != distanceShown)
            distanceSlider.updateText();
        if (angle != angleShown)
            angleSlider.updateText();
        distanceShown = distance;
        angleShown = angle;
    }

    void timerCallback() override
    {
        showPlacement();

        const bool updating = node.isUpdating();
        if (updating != updatingLabel.isVisible())
            updatingLabel.setVisible (updating);

        // The room as it's heard: the last one made, until the next is
        if (SpeakerEmulationDsp::Tail tail; node.getNewPicture (pictureShown, tail))
            graph.setTail ({ tail.seconds, 1.0f, std::move (tail.left), std::move (tail.right), std::move (tail.bright) },
                           "speakers", "room", Curve::Colours::accent);
    }

    SpeakerEmulationNode& node;
    bool natural = false;
    int pictureShown = 0;   // which build's
    juce::String distanceShown, angleShown;
    Curve::Faceplate::GraphPanel graph;
    juce::Label updatingLabel;
    juce::Label titleLabel, monitorsLabel, finishLabel;
    juce::ComboBox monitorsBox, finishBox;
    std::array<juce::TextButton, 2> modelButtons;
    juce::Label ambienceLabel, sizeLabel, dampingLabel, widthLabel, lengthLabel, heightLabel, treatmentLabel, reflectionsLabel, distanceLabel,
                angleLabel, headLabel, pinnaLabel, roomEqLabel;
    juce::Slider ambienceSlider, sizeSlider, dampingSlider, widthSlider, lengthSlider, heightSlider, treatmentSlider, reflectionsSlider, distanceSlider,
                 angleSlider, headSlider, pinnaSlider, roomEqSlider;
    juce::ToggleButton consoleButton { "Console" }, holdLevelButton { "Hold Level" };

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
    InternalButtonBinding holdLevelBinding { node.getHoldLevelParameter(), holdLevelButton };
    InternalButtonBinding bypassBinding    { node.getBypassParam(), bypassSwitch };
    std::unique_ptr<InternalComboBoxBinding> monitorsBinding, finishBinding;
};

juce::AudioProcessorEditor* SpeakerEmulationNode::createEditor()
{
    return new SpeakerEmulationEditor (*this);
}
