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

#include "RotaryNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "MeterDisplay.h"
#include "../UI/CurveColours.h"

namespace
{
    const juce::Colour accentColour (0xffc98f6a);   // polished walnut
}

//==============================================================================
/** The cabinet from above, its horn and drum and the microphones round it, and how fast each rotor is
    turning. The rotors are drawn still; only the speeds move. */
class RotorView final : public MeterDisplay
{
public:
    explicit RotorView (RotaryNode& owner) : node (owner) { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        Curve::Faceplate::drawWell (g, area);
        area = area.reduced (10.0f, 6.0f);

        paintCabinet (g, area.removeFromLeft (area.getWidth() * 0.42f));
        area.removeFromLeft (12.0f);

        const bool solo = node.isDrumOnly();
        const float rowHeight = 30.0f;
        auto rows = area.withSizeKeepingCentre (area.getWidth(), solo ? rowHeight : 2.0f * rowHeight + 6.0f);
        if (! solo)
        {
            paintSpeed (g, rows.removeFromTop (rowHeight), "Horn", node.getHornRpm());
            rows.removeFromTop (6.0f);
        }
        paintSpeed (g, rows, "Drum", node.getDrumRpm());
    }

private:
    static constexpr float mostRpm = 600.0f;

    void readMeter() override {}

    void addDrawn (DrawnState& state) const override
    {
        state.add (node.isDrumOnly());
        state.add ((double) node.getHornRpm(), 1.0);
        state.add ((double) node.getDrumRpm(), 1.0);
        state.add ((double) node.getDistanceParameter().get(), 1.0);
        state.add ((double) node.getWidthParameter().get(), 1.0);
    }

    static void paintSpeed (juce::Graphics& g, juce::Rectangle<float> row, const juce::String& name, float rpm)
    {
        auto text = row.removeFromTop (16.0f);
        g.setFont (juce::FontOptions (11.0f));
        g.setColour (Curve::Colours::dimText);
        g.drawText (name, text, juce::Justification::centredLeft, false);
        g.setColour (Curve::Colours::text);
        g.drawText (juce::String (juce::roundToInt (rpm)) + " rpm", text, juce::Justification::centredRight, false);

        const auto bar = row.withHeight (6.0f).translated (0.0f, 2.0f);
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (bar, 3.0f);
        if (const float fraction = juce::jlimit (0.0f, 1.0f, rpm / mostRpm); fraction > 0.0f)
        {
            g.setColour (accentColour);
            g.fillRoundedRectangle (bar.withWidth (juce::jmax (4.0f, bar.getWidth() * fraction)), 3.0f);
        }
    }

    /** To scale: the cabinet's back at the top, the microphones below and round it. */
    void paintCabinet (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        using namespace RotaryDsp;
        const float metre = area.getHeight() / 1.12f;
        const juce::Point<float> axis { area.getCentreX(), area.getY() + (float) cabinetHalfDepth * metre + 1.0f };
        const auto box = juce::Rectangle<float> (2.0f * (float) cabinetHalfWidth * metre, 2.0f * (float) cabinetHalfDepth * metre).withCentre (axis);
        g.setColour (accentColour.withAlpha (0.18f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (accentColour.withAlpha (0.75f));
        g.drawRoundedRectangle (box, 3.0f, 1.2f);

        const float drumRadius = 0.21f * metre;
        g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
        g.drawEllipse (juce::Rectangle<float> (2.0f * drumRadius, 2.0f * drumRadius).withCentre (axis), 1.0f);

        if (node.isDrumOnly())
        {
            // The drum's opening
            juce::Path opening;
            opening.addCentredArc (axis.x, axis.y, drumRadius, drumRadius, 0.0f, 2.3f, 4.0f, true);
            g.setColour (accentColour.brighter (0.4f));
            g.strokePath (opening, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            // The horn and its dummy, flaring from the axis
            juce::Path horns;
            for (const float side : { 1.0f, -1.0f })
            {
                const float reach = (float) hornRadius * metre;
                horns.startNewSubPath (axis.translated (0.0f, -1.5f));
                horns.lineTo (axis.translated (side * reach, -0.34f * reach));
                horns.lineTo (axis.translated (side * reach, 0.34f * reach));
                horns.lineTo (axis.translated (0.0f, 1.5f));
                horns.closeSubPath();
            }
            g.setColour (accentColour.brighter (0.4f));
            g.fillPath (horns);
        }

        // Far microphones are drawn nearer than they are, to stay in the picture
        const float distance = node.getDistanceParameter().get() / 100.0f;
        const float shown = ((float) cabinetHalfDepth + 0.05f + 0.55f * distance / (distance + 0.5f)) * metre;
        for (const float side : { -1.0f, 1.0f })
        {
            const float angle = side * juce::MathConstants<float>::halfPi * node.getWidthParameter().get() / 100.0f;
            const auto mic = axis.translated (1.25f * shown * std::sin (angle), shown * std::cos (angle));
            const auto towards = (axis - mic) / juce::jmax (1.0f, axis.getDistanceFrom (mic));
            g.setColour (Curve::Colours::text);
            g.drawLine ({ mic, mic - towards * 9.0f }, 2.0f);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (mic));
        }
    }

    RotaryNode& node;
};

//==============================================================================
/** The cabinet's panel: its model, the picture and its knobs; the microphones below, then the Speed,
    Brake and On footswitches. */
class RotaryEditor final : public Curve::ScalingEditor
{
public:
    explicit RotaryEditor (RotaryNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner), view (owner)
    {
        titleLabel.setText ("Rotary", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        const std::array<const char*, 2> tips { "An organ's cabinet: a horn for the highs, a drum for the lows",
                                                "A guitarist's cabinet: one speaker and one drum" };
        for (size_t i = 0; i < modelButtons.size(); ++i)
        {
            auto& b = modelButtons[i];
            b.setButtonText (RotaryNode::modelNames[i]);
            b.setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setColour (juce::TextButton::buttonOnColourId, accentColour);
            b.setTooltip (tips[i]);
            content.addAndMakeVisible (b);
        }

        setUpKnob (driveSlider, driveLabel, "Drive", node.getDriveParameter(), "How hard the cabinet's amp is driven", true);
        setUpKnob (slowSlider, slowLabel, "Slow", node.getSlowParameter(), "The slow speed, as a share of the cabinet's own", true);
        setUpKnob (fastSlider, fastLabel, "Fast", node.getFastParameter(), "The fast speed, as a share of the cabinet's own", true);
        setUpKnob (accelerationSlider, accelerationLabel, "Acceleration", node.getAccelerationParameter(), "How quickly the rotors change speed", true);
        setUpKnob (balanceSlider, balanceLabel, "Balance", node.getBalanceParameter(), "The drum's level against the horn's", true);
        setUpKnob (distanceSlider, distanceLabel, "Distance", node.getDistanceParameter(), "How far the microphones are: closer is choppier", false);
        setUpKnob (widthSlider, widthLabel, "Width", node.getWidthParameter(), "How far apart the microphones are, for a wider sound", false);

        speedSwitch.setTooltip ("Switch between slow and fast");
        speedSwitch.setLitWhenToggled (true, "Fast", "Slow");
        speedSwitch.setLedColour (accentColour);
        content.addAndMakeVisible (speedSwitch);
        brakeSwitch.setTooltip ("Let the rotors run down to a stop; again to start them");
        brakeSwitch.setLitWhenToggled (true, "Brake", "Brake");
        brakeSwitch.setLedColour (juce::Colour (0xffe0564a));
        content.addAndMakeVisible (brakeSwitch);

        speakerButton.setTooltip ("Turn off to use a cabinet IR in place of the amp and speaker");
        speakerButton.setColour (juce::ToggleButton::tickColourId, accentColour);
        content.addChildComponent (speakerButton);

        content.addAndMakeVisible (view);
        content.addAndMakeVisible (backdrop);
        backdrop.toBack();      // charcoal: walnut would turn the panel brown

        modelBinding.onParameterChanged = [this] { showModel(); };
        speakerBinding.onParameterChanged = [this] { showModel(); };
        showModel();

        setAccent (accentColour);
        setCompactName ("Rotary");
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (1, 3), liveNarrowSize (1, 3));
        openAtBaseSize();
    }

    ~RotaryEditor() override
    {
        for (auto* s : { &driveSlider, &slowSlider, &fastSlider, &accelerationSlider, &balanceSlider })
            s->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

private:
    static constexpr int viewHeight = 96, knobTop = 180, panelBottom = 282;
    static constexpr int baseWidth = 480, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    void layoutContent() override
    {
        showUsed();
        if (isReduced())
        {
            // Without the amp, Distance takes Drive's place
            layoutLiveControls ({ { { driveSlider, driveLabel }, { distanceSlider, distanceLabel } } }, { &speedSwitch, &brakeSwitch });
            return;
        }

        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        backdrop.setBounds (L::panel (width, panelBottom));
        L::placeTabs ({ &modelButtons[0], &modelButtons[1] }, width, 120);
        speakerButton.setBounds (width / 2 + 132, L::tabsTop, 90, L::tabsHeight);
        view.setBounds (L::well (width, L::wellTop, viewHeight));

        const int slotWidth = (width - 20) / 5;
        // The knobs the model uses, in the middle
        float slot = ! node.isDrumOnly() ? 0.0f : node.hasAmp() ? 0.5f : 0.0f;
        for (auto [slider, label] : { std::pair { &driveSlider, &driveLabel }, std::pair { &slowSlider, &slowLabel }, std::pair { &fastSlider, &fastLabel },
                                      std::pair { &accelerationSlider, &accelerationLabel }, std::pair { &balanceSlider, &balanceLabel } })
            L::placeKnobInSlot (*slider, *label, slot++, slotWidth, knobTop);

        const int below = panelBottom + L::belowGap;
        L::placeKnobInSlot (distanceSlider, distanceLabel, 0.0f, 84, below, L::ownKnobHeight);
        L::placeKnobInSlot (widthSlider, widthLabel, 1.0f, 84, below, L::ownKnobHeight);
        speedSwitch.setBounds (L::footswitch (width, panelBottom, 2));
        brakeSwitch.setBounds (L::footswitch (width, panelBottom, 1));
    }

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    /** One drum has nothing to balance, and only it can do without its amp and speaker. */
    void showUsed()
    {
        balanceSlider.setVisible (! node.isDrumOnly());
        balanceLabel.setVisible (! node.isDrumOnly());
        speakerButton.setVisible (node.isDrumOnly());
        driveSlider.setVisible (node.hasAmp());
        driveLabel.setVisible (node.hasAmp());
        distanceSlider.setVisible (! isReduced() || ! node.hasAmp());
        distanceLabel.setVisible (! isReduced() || ! node.hasAmp());
    }

    void showModel()
    {
        showUsed();
        if (! isReduced())
            layoutContent();
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, InternalParameter& parameter,
                    const juce::String& tooltip, bool onPanel)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, (double) parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setColour (juce::Slider::thumbColourId, accentColour.brighter (0.3f));
        if (onPanel)
            slider.setLookAndFeel (&studioLook);
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    RotaryNode& node;
    Curve::Faceplate::Backdrop backdrop;
    RotorView view;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
    std::array<juce::TextButton, 2> modelButtons;
    juce::ToggleButton speakerButton { "Speaker" };
    Curve::BypassSwitch speedSwitch, brakeSwitch;
    juce::Label titleLabel, driveLabel, slowLabel, fastLabel, accelerationLabel, balanceLabel, distanceLabel, widthLabel;
    juce::Slider driveSlider, slowSlider, fastSlider, accelerationSlider, balanceSlider, distanceSlider, widthSlider;

    InternalChoiceButtonsBinding modelBinding { node.getModelParameter(), { &modelButtons[0], &modelButtons[1] }, 1 };
    InternalSliderBinding driveBinding        { node.getDriveParameter(), driveSlider };
    InternalSliderBinding slowBinding         { node.getSlowParameter(), slowSlider };
    InternalSliderBinding fastBinding         { node.getFastParameter(), fastSlider };
    InternalSliderBinding accelerationBinding { node.getAccelerationParameter(), accelerationSlider };
    InternalSliderBinding balanceBinding      { node.getBalanceParameter(), balanceSlider };
    InternalSliderBinding distanceBinding     { node.getDistanceParameter(), distanceSlider };
    InternalSliderBinding widthBinding        { node.getWidthParameter(), widthSlider };
    InternalButtonBinding speedBinding        { node.getSpeedParameter(), speedSwitch };
    InternalButtonBinding brakeBinding        { node.getBrakeParameter(), brakeSwitch };
    InternalButtonBinding speakerBinding      { node.getSpeakerParameter(), speakerButton };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };
};

//==============================================================================
juce::AudioProcessorEditor* RotaryNode::createEditor()
{
    return new RotaryEditor (*this);
}
