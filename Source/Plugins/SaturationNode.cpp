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

#include "SaturationNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include <mutex>

//==============================================================================
static juce::StringArray overdriveCircuitNames()  { return { "TS", "SD", "Transparent", "OD", "Clean Blend" }; }
static juce::StringArray distortionCircuitNames() { return { "Rodent", "DS", "Guv", "Shred" }; }
static juce::StringArray fuzzCircuitNames()       { return { "Face", "FY" }; }
static juce::StringArray boostCircuitNames()      { return { "Treble", "Op-Amp", "JFET" }; }

//==============================================================================
class SaturationEditor final : public Curve::ScalingEditor,
                               private juce::Timer
{
public:
    explicit SaturationEditor (SaturationNode& owner)
        : ScalingEditor (owner, baseSizeFor (owner.getKind()).x, baseSizeFor (owner.getKind()).y, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText (node.getName(), juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        setUpSegments (modelButtons());
        const auto models = modelButtons();
        if (isDrive())
            modelBinding = std::make_unique<InternalChoiceButtonsBinding> (node.getModelParameter(),
                                                                           std::initializer_list<juce::Button*> { models[0], models[1], models[2], models[3] }, 1);
        else
            modelBinding = std::make_unique<InternalChoiceButtonsBinding> (node.getModelParameter(),
                                                                           std::initializer_list<juce::Button*> { models[0], models[1], models[2] }, 1);
        tapeButton.setTooltip ("Magnetic tape");
        transformerButton.setTooltip ("An audio transformer, saturating on the lows");
        tubeButton.setTooltip ("A tube preamp stage");
        overdriveButton.setTooltip ("Overdrive pedals: soft clipping over the clean sound");
        distortionButton.setTooltip ("Distortion pedals: hard clipping, diodes to ground");
        fuzzButton.setTooltip ("Fuzz pedals: two transistors driven into clipping, behind a guitar pickup");
        boostButton.setTooltip ("Boost pedals: more level into the amp, clean or treble-heavy, at the pedal's own gain");

        const auto o = overdriveCircuitNames(), d = distortionCircuitNames(), f = fuzzCircuitNames(), b = boostCircuitNames();
        for (int i = 0; i < 5; ++i) overdriveButtons[i].setButtonText (o[i]);
        for (int i = 0; i < 4; ++i) distortionButtons[i].setButtonText (d[i]);
        for (int i = 0; i < 2; ++i) fuzzButtons[i].setButtonText (f[i]);
        for (int i = 0; i < 3; ++i) boostButtons[i].setButtonText (b[i]);

        setUpSegments (overdriveButtons, false);
        overdriveButtons[0].setTooltip ("An op-amp with diodes in its feedback, and a mid hump");
        overdriveButtons[1].setTooltip ("Asymmetric diodes: even harmonics too, and a tighter bass");
        overdriveButtons[2].setTooltip ("A transparent overdrive: a flatter response, with bass and treble controls");
        overdriveButtons[3].setTooltip ("Discrete op-amps: a diode-clipped Normal path and a hotter, mid-heavy Turbo path");
        overdriveButtons[4].setTooltip ("Germanium diodes, with the clean signal blended back in");
        setUpSegments (distortionButtons, false);
        distortionButtons[0].setTooltip ("A slow op-amp, its diodes to ground, and a low-pass Filter");
        distortionButtons[1].setTooltip ("A transistor booster and an op-amp stage, with a mid-scooped tone");
        distortionButtons[2].setTooltip ("Two op-amp stages into red LEDs, with a three-band tone stack");
        distortionButtons[3].setTooltip ("Two op-amp stages into silicon diodes, with a mid Contour control");
        setUpSegments (fuzzButtons, false);
        fuzzButtons[0].setTooltip ("Germanium transistors: a soft, warm fuzz that cleans up as you pick lighter");
        fuzzButtons[1].setTooltip ("Two silicon stages, the second always clipping: a buzzy, mid-heavy fuzz");
        setUpSegments (boostButtons, false);
        boostButtons[0].setTooltip ("A germanium treble booster, behind a guitar pickup: a bright, upper-mid boost that breaks up when pushed");
        boostButtons[1].setTooltip ("An op-amp clean boost: flat, up to 26 dB");
        boostButtons[2].setTooltip ("A JFET boost: a little fuller and warmer than flat, with Bright and +Boost switches");

        setUpKnob (saturationSlider, saturationLabel, "Saturation", 50.0, "Higher saturates sooner");
        setUpKnob (biasSlider, biasLabel, "Bias", 50.0, "Higher is cleaner");
        setUpKnob (coreSizeSlider, coreSizeLabel, "Core Size", 50.0, "A smaller core saturates sooner");
        setUpKnob (characterSlider, characterLabel, "Character", 50.0, "Higher saturates sooner and more softly");
        setUpKnob (gainSlider, gainLabel, "Gain", 50.0, "The pedal's gain: higher clips harder");
        setUpKnob (toneSlider, toneLabel, "Tone", 50.0, "Higher is brighter");
        setUpKnob (bassSlider, bassLabel, "Bass", 50.0, "Higher has more bass");
        setUpKnob (midSlider, midLabel, "Mid", 50.0, "Higher has more mids");
        setUpKnob (trebleSlider, trebleLabel, "Treble", 50.0, "Higher is brighter");
        setUpKnob (contourSlider, contourLabel, "Contour", 50.0, "Higher scoops the mids deeper");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "The pedal's output level; 0 dB keeps it matched");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "How hard the signal drives the model, with the level matched");
        setUpKnob (blendSlider, blendLabel, "Blend", 100.0, "The saturated sound against your own: 100% is the saturated sound alone; less brings the clean sound back under it");

        setUpCaption (speedLabel, "Speed (ips)");
        setUpSegments ({ &speedButtons[0], &speedButtons[1], &speedButtons[2] }, false);
        speedButtons[0].setTooltip ("7.5 inches per second: darkest");
        speedButtons[1].setTooltip ("15 inches per second");
        speedButtons[2].setTooltip ("30 inches per second: brightest");

        setUpCaption (clipLabel, "Clip");
        setUpSegments ({ &clipButtons[0], &clipButtons[1], &clipButtons[2] }, false);
        clipButtons[0].setTooltip ("One diode each way: clips soonest, the most compressed");
        clipButtons[1].setTooltip ("Two diodes each way: more headroom, more open");
        clipButtons[2].setTooltip ("One diode one way and two the other: even harmonics too");

        setUpCaption (rangeLabel, "Range");
        setUpSegments ({ &rangeButtons[0], &rangeButtons[1], &rangeButtons[2] }, false);
        rangeButtons[0].setTooltip ("The input cap alone: the treble only");
        rangeButtons[1].setTooltip ("A larger input cap: down into the mids");
        rangeButtons[2].setTooltip ("The largest input cap: more of the lows too");

        for (auto* toggle : { &brightButton, &extraBoostButton })
            content.addChildComponent (toggle);
        brightButton.setTooltip ("Opens the low-pass before the output: brighter");
        extraBoostButton.setTooltip ("Shorts the output's series resistor: about 3 dB more level");

        setUpCaption (modeLabel, "Mode");
        setUpSegments ({ &modeButtons[0], &modeButtons[1] }, false);
        modeButtons[0].setTooltip ("One stage into asymmetric diodes, then a low-pass");
        modeButtons[1].setTooltip ("Two stages clipping on their own, with a mid hump: more gain");

        oversamplingLabel.setText ("Oversampling", juce::dontSendNotification);
        oversamplingLabel.setFont (juce::FontOptions (10.0f));
        oversamplingLabel.setJustificationType (juce::Justification::centredRight);
        oversamplingLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (oversamplingLabel);
        setUpSegments ({ &oversamplingButtons[0], &oversamplingButtons[1] });
        oversamplingButtons[0].setTooltip ("8x oversampling: the least aliasing");
        oversamplingButtons[1].setTooltip ("4x oversampling: about half the CPU, with more aliasing at high gain");

        content.addAndMakeVisible (graph);
        graph.toBack();

        // The studio models' knobs as on studio gear, the pedals' as on pedals; Curve's own
        // (Drive, Blend) keep Curve's
        for (auto* slider : { &saturationSlider, &biasSlider, &coreSizeSlider, &characterSlider })
            slider->setLookAndFeel (&studioLook);
        for (auto* slider : { &gainSlider, &toneSlider, &bassSlider, &midSlider, &trebleSlider, &contourSlider, &levelSlider })
            slider->setLookAndFeel (&pedalLook);

        for (auto* binding : { modelBinding.get(), &overdriveBinding, &distortionBinding, &fuzzBinding, &boostBinding })
            binding->onParameterChanged = [this] { showModel(); };

        showModel();
        setSwitchingSizes (baseSizeFor (node.getKind()), liveWideSize (isDrive() ? 5 : 3), liveNarrowSize (isDrive() ? 5 : 3));   // the most knobs a pedal has
        openAtBaseSize();
        startTimerHz (15);
    }

    ~SaturationEditor() override
    {
        stopTimer();
        for (auto* slider : { &saturationSlider, &biasSlider, &coreSizeSlider, &characterSlider, &gainSlider, &toneSlider, &bassSlider,
                              &midSlider, &trebleSlider, &contourSlider, &levelSlider })
            slider->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            std::vector<LiveColumn> columns;
            for (auto [slider, label] : liveKnobs())
                columns.push_back ({ { *slider, *label } });
            layoutLiveControls (columns);
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));
        placeRow (modelButtons(), 46, isDrive() ? 96 : 110);
        placeRow (asList (overdriveButtons), 72, 96);
        placeRow (asList (distortionButtons), 72, 96);
        placeRow (asList (fuzzButtons), 72, 96);
        placeRow (asList (boostButtons), 72, 96);

        // The hardware's panel: the model and circuit, a cycle in and out, the controls and switches
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom()), Curve::Faceplate::Layout::well (width, isDrive() ? 102 : 76, 58));

        // The model's own controls in a row, then Drive below, with any switches beside it and
        // Bypass at the end
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int left, int slot)
        {
            Curve::Faceplate::Layout::placeKnob (slider, label, left, knobTop(), slot);
        };

        // Tape's, Transformer's and Tube's controls in four slots, centered
        const int inset = (width - 4 * slotWidth) / 2;
        place (saturationSlider, saturationLabel, inset, slotWidth);
        place (biasSlider, biasLabel, inset + slotWidth, slotWidth);
        place (coreSizeSlider, coreSizeLabel, inset, slotWidth);
        place (characterSlider, characterLabel, inset, slotWidth);

        speedLabel.setBounds (inset + 2 * slotWidth, knobTop(), 2 * slotWidth, 16);
        const int speedX = inset + 3 * slotWidth - 66;
        for (int i = 0; i < 3; ++i)
            speedButtons[i].setBounds (speedX + 44 * i, knobTop() + 40, 44, 24);

        // A pedal's knobs, as many as it has, spread across the row in the pedal's order
        const auto knobs = pedalKnobs();
        const int count = (int) knobs.size();
        if (count > 0)
        {
            const int slot = juce::jmin (slotWidth, (width - 20) / count);
            int left = (width - count * slot) / 2;
            for (auto [slider, label] : knobs)
            {
                place (*slider, *label, left, slot);
                left += slot;
            }
        }

        // The circuit's switches, centred under its knobs, on the panel
        const int switches = knobTop() + 102;
        constexpr int switchWidth = 86;    // wide enough for the longest label at 22 px tall
        const int centre = width / 2;
        for (auto* caption : { &clipLabel, &modeLabel, &rangeLabel })
            caption->setBounds (centre - slotWidth, switches, 2 * slotWidth, 16);
        for (int i = 0; i < 3; ++i)
        {
            clipButtons[i].setBounds (centre - 3 * switchWidth / 2 + switchWidth * i, switches + 18, switchWidth, 22);
            rangeButtons[i].setBounds (centre - 3 * switchWidth / 2 + switchWidth * i, switches + 18, switchWidth, 22);
        }
        for (int i = 0; i < 2; ++i)
            modeButtons[i].setBounds (centre - switchWidth + switchWidth * i, switches + 18, switchWidth, 22);

        // Two separate switches, a gap between
        brightButton.setBounds (centre - switchWidth - 4, switches + 18, switchWidth, 22);
        extraBoostButton.setBounds (centre + 4, switches + 18, switchWidth, 22);

        // Curve's own below the panel: Drive, Blend and Oversampling, then Bypass
        const int bottom = panelBottom() + 8;
        driveLabel.setBounds (10, bottom, slotWidth, 16);
        driveSlider.setBounds (14, bottom + 16, slotWidth - 8, 64);
        blendLabel.setBounds (10 + slotWidth, bottom, slotWidth, 16);
        blendSlider.setBounds (14 + slotWidth, bottom + 16, slotWidth - 8, 64);

        const int oversamplingY = bottom + 40;
        oversamplingLabel.setBounds (10 + 2 * slotWidth + 6, oversamplingY + 2, 80, 14);
        for (int i = 0; i < 2; ++i)
            oversamplingButtons[i].setBounds (10 + 2 * slotWidth + 90 + 44 * i, oversamplingY, 44, 18);
    }

private:
    static constexpr int slotWidth = 130;   // five slots across the base width
    /** Drive has a row of circuits under the models, and a row for the circuits' switches. */
    bool isDrive() const noexcept { return node.getKind() == SaturationNode::Kind::drive; }
    int knobTop() const noexcept { return isDrive() ? 164 : 138; }
    int panelBottom() const noexcept { return isDrive() ? 314 : 238; }

    static juce::Point<int> baseSizeFor (SaturationNode::Kind kind)
    {
        return kind == SaturationNode::Kind::drive ? juce::Point<int> { 670, 410 } : juce::Point<int> { 590, 334 };
    }

    std::vector<juce::TextButton*> modelButtons()
    {
        if (isDrive())
            return { &overdriveButton, &distortionButton, &fuzzButton, &boostButton };
        return { &tapeButton, &transformerButton, &tubeButton };
    }

    using Model = SaturationNode::Model;
    using OverdriveCircuit = SaturationNode::OverdriveCircuit;
    using DistortionCircuit = SaturationNode::DistortionCircuit;
    using FuzzCircuit = SaturationNode::FuzzCircuit;
    using BoostCircuit = SaturationNode::BoostCircuit;

    juce::Rectangle<int> getBypassArea() const override
    {
        return { content.getWidth() - 10 - slotWidth, panelBottom() + 6, slotWidth, 86 };
    }

    template <size_t size>
    static std::vector<juce::TextButton*> asList (juce::TextButton (&buttons)[size])
    {
        std::vector<juce::TextButton*> list;
        for (auto& b : buttons)
            list.push_back (&b);
        return list;
    }

    void placeRow (const std::vector<juce::TextButton*>& buttons, int y, int segmentWidth)
    {
        int x = content.getWidth() / 2 - (int) buttons.size() * segmentWidth / 2;
        for (auto* b : buttons)
        {
            b->setBounds (x, y, segmentWidth, 22);
            x += segmentWidth;
        }
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        content.addChildComponent (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (label);
    }

    void setUpCaption (juce::Label& label, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (label);
    }

    /** Segmented buttons, connected edge to edge. visible: shown from the start (the model row);
        the others show with their model. */
    void setUpSegments (const std::vector<juce::TextButton*>& segments, bool visible = true)
    {
        const auto count = (int) segments.size();
        int i = 0;
        for (auto* b : segments)
        {
            int edges = 0;
            if (i > 0)          edges |= juce::Button::ConnectedOnLeft;
            if (i < count - 1)  edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            if (visible)
                content.addAndMakeVisible (b);
            else
                content.addChildComponent (b);
            ++i;
        }
    }

    template <size_t size>
    void setUpSegments (juce::TextButton (&buttons)[size], bool visible)
    {
        setUpSegments (asList (buttons), visible);
    }

    /** The accent: each circuit's, after the pedal it models. */
    static juce::Colour circuitColour (Model model, int circuit)
    {
        switch (model)
        {
            case Model::tape:        return juce::Colour (0xffb07a4a);   // oxide brown
            case Model::transformer: return juce::Colour (0xff8a9aac);   // steel
            case Model::tube:        return juce::Colour (0xffe39b2d);   // filament amber
            case Model::overdrive:
                switch ((OverdriveCircuit) circuit)
                {
                    case OverdriveCircuit::classic:     return juce::Colour (0xff62a65a);   // green
                    case OverdriveCircuit::asymmetric:  return juce::Colour (0xffd8b82c);   // yellow
                    case OverdriveCircuit::transparent: return juce::Colour (0xff9b72c8);   // purple
                    case OverdriveCircuit::turbo:       return juce::Colour (0xffdcab2a);   // yellow, a shade more orange than the asymmetric
                    case OverdriveCircuit::cleanBlend:  return juce::Colour (0xffc9a24a);   // gold
                }
                break;
            case Model::distortion:
                switch ((DistortionCircuit) circuit)
                {
                    case DistortionCircuit::filter:  return juce::Colour (0xffe6e6e6);   // white lettering on black
                    case DistortionCircuit::scooped: return juce::Colour (0xfff08a24);   // orange
                    case DistortionCircuit::led:     return juce::Colour (0xffe0503a);   // LED red
                    case DistortionCircuit::contour: return juce::Colour (0xffb8975a);   // brass
                }
                break;
            case Model::fuzz:
                return (FuzzCircuit) circuit == FuzzCircuit::twoStage ? juce::Colour (0xff7c93b5)    // blue-gray
                                                                      : juce::Colour (0xffb03a3a);   // deep red
            case Model::boost:
                switch ((BoostCircuit) circuit)
                {
                    case BoostCircuit::treble: return juce::Colour (0xffc0c6cc);   // hammered silver
                    case BoostCircuit::opAmp:  return juce::Colour (0xff8fa3b8);   // gray-blue
                    case BoostCircuit::jfet:   return juce::Colour (0xffd07a3a);   // copper
                }
                break;
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (Model model)
    {
        switch (model)
        {
            case Model::tape:        return "Tape";
            case Model::transformer: return "Transformer";
            case Model::tube:        return "Tube";
            case Model::overdrive:   return "Overdrive";
            case Model::distortion:  return "Distortion";
            case Model::fuzz:        return "Fuzz";
            case Model::boost:       return "Boost";
        }
        return {};
    }

    /** Its name for its window's title: the circuit, and what it is where the circuit's name is
        only letters, e.g. "Rodent", but "TS Overdrive". */
    static juce::String shortName (Model model, int circuit)
    {
        const auto named = [circuit, model] (const juce::StringArray& names, const juce::StringArray& alone)
        {
            const auto name = names[circuit];

            if (name.isEmpty())
                return modelName (model);

            return alone.contains (name) ? name : name + " " + modelName (model);
        };

        switch (model)
        {
            case Model::overdrive:   return named (overdriveCircuitNames(), { "Transparent", "Clean Blend" });
            case Model::distortion:  return named (distortionCircuitNames(), { "Rodent", "Shred" });
            case Model::fuzz:        return named (fuzzCircuitNames(), {});
            case Model::boost:       return named (boostCircuitNames(), {});
            case Model::tape:
            case Model::transformer:
            case Model::tube:        break;
        }
        return modelName (model);
    }

    /** The pedal circuit's knobs in its order (none for Tape, Transformer and Tube). */
    std::vector<std::pair<juce::Slider*, juce::Label*>> pedalKnobs() const
    {
        auto* self = const_cast<SaturationEditor*> (this);
        const auto gain = std::make_pair (&self->gainSlider, &self->gainLabel);
        const auto tone = std::make_pair (&self->toneSlider, &self->toneLabel);
        const auto bass = std::make_pair (&self->bassSlider, &self->bassLabel);
        const auto mid = std::make_pair (&self->midSlider, &self->midLabel);
        const auto treble = std::make_pair (&self->trebleSlider, &self->trebleLabel);
        const auto contour = std::make_pair (&self->contourSlider, &self->contourLabel);
        const auto level = std::make_pair (&self->levelSlider, &self->levelLabel);

        const auto model = node.getModel();
        switch (model)
        {
            case Model::overdrive:
                switch (node.getOverdriveCircuit())
                {
                    case OverdriveCircuit::transparent: return { gain, bass, treble, level };
                    case OverdriveCircuit::cleanBlend:  return { gain, treble, level };
                    case OverdriveCircuit::classic:
                    case OverdriveCircuit::asymmetric:
                    case OverdriveCircuit::turbo:       return { gain, tone, level };
                }
                break;
            case Model::distortion:
                switch (node.getDistortionCircuit())
                {
                    case DistortionCircuit::led:     return { gain, bass, mid, treble, level };
                    case DistortionCircuit::contour: return { gain, bass, contour, treble, level };
                    case DistortionCircuit::filter:
                    case DistortionCircuit::scooped: return { gain, tone, level };
                }
                break;
            case Model::fuzz:
                return { gain, level };
            case Model::boost:
                return { gain };   // the pedal's one knob; Level isn't one of its controls
            case Model::tape:
            case Model::transformer:
            case Model::tube:
                break;
        }
        return {};
    }

    /** The knobs of the reduced layout: a pedal's own, or a studio model's main one with Drive and Blend. */
    std::vector<std::pair<juce::Slider*, juce::Label*>> liveKnobs()
    {
        const auto with = [this] (juce::Slider& slider, juce::Label& label)
        {
            return std::vector<std::pair<juce::Slider*, juce::Label*>> { { &slider, &label }, { &driveSlider, &driveLabel }, { &blendSlider, &blendLabel } };
        };

        switch (node.getModel())
        {
            case Model::tape:        return with (saturationSlider, saturationLabel);
            case Model::transformer: return with (coreSizeSlider, coreSizeLabel);
            case Model::tube:        return with (characterSlider, characterLabel);
            case Model::overdrive:
            case Model::distortion:
            case Model::fuzz:
            case Model::boost:       break;
        }
        return pedalKnobs();
    }

    void showModel()
    {
        const auto model = node.getModel();
        const int circuit = node.getCircuit (model);
        const auto colour = circuitColour (model, circuit);
        setAccent (colour);
        setCompactName (shortName (model, circuit));

        for (auto* slider : { &saturationSlider, &biasSlider, &coreSizeSlider, &characterSlider, &gainSlider, &toneSlider,
                              &bassSlider, &midSlider, &trebleSlider, &contourSlider, &levelSlider, &driveSlider, &blendSlider })
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }

        // A pale accent (white, yellow) needs dark text on a selected button
        const bool pale = colour.getPerceivedBrightness() > 0.7f;
        std::vector<juce::TextButton*> buttons { &tapeButton, &transformerButton, &tubeButton, &overdriveButton, &distortionButton, &fuzzButton,
                                                 &boostButton, &speedButtons[0], &speedButtons[1], &speedButtons[2],
                                                 &clipButtons[0], &clipButtons[1], &clipButtons[2], &modeButtons[0], &modeButtons[1],
                                                 &rangeButtons[0], &rangeButtons[1], &rangeButtons[2], &brightButton, &extraBoostButton,
                                                 &oversamplingButtons[0], &oversamplingButtons[1] };
        for (auto& b : overdriveButtons)  buttons.push_back (&b);
        for (auto& b : distortionButtons) buttons.push_back (&b);
        for (auto& b : fuzzButtons)       buttons.push_back (&b);
        for (auto& b : boostButtons)      buttons.push_back (&b);
        for (auto* b : buttons)
        {
            b->setColour (juce::TextButton::buttonOnColourId, colour);
            if (pale)
                b->setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            else
                b->removeColour (juce::TextButton::textColourOnId);
        }

        const bool isTape = model == Model::tape;
        for (auto* c : std::initializer_list<juce::Component*> { &saturationSlider, &saturationLabel, &biasSlider, &biasLabel, &speedLabel,
                                                                 &speedButtons[0], &speedButtons[1], &speedButtons[2] })
            c->setVisible (isTape);
        coreSizeSlider.setVisible (model == Model::transformer);
        coreSizeLabel.setVisible (model == Model::transformer);
        characterSlider.setVisible (model == Model::tube);
        characterLabel.setVisible (model == Model::tube);

        for (auto& b : overdriveButtons)  b.setVisible (model == Model::overdrive);
        for (auto& b : distortionButtons) b.setVisible (model == Model::distortion);
        for (auto& b : fuzzButtons)       b.setVisible (model == Model::fuzz);
        for (auto& b : boostButtons)      b.setVisible (model == Model::boost);

        // The pedal's knobs, named as on the pedal it models
        for (auto* c : std::initializer_list<juce::Component*> { &gainSlider, &gainLabel, &toneSlider, &toneLabel, &bassSlider, &bassLabel,
                                                                 &midSlider, &midLabel, &trebleSlider, &trebleLabel, &contourSlider,
                                                                 &contourLabel, &levelSlider, &levelLabel })
            c->setVisible (false);
        for (auto [slider, label] : pedalKnobs())
        {
            slider->setVisible (true);
            label->setVisible (true);
        }

        const bool isFuzz = model == Model::fuzz, isBoost = model == Model::boost;
        const bool volume = isFuzz || (model == Model::distortion && circuit != (int) DistortionCircuit::scooped);
        levelLabel.setText (volume ? "Volume" : "Level", juce::dontSendNotification);
        gainLabel.setText (isFuzz ? "Fuzz" : isBoost ? "Boost" : "Gain", juce::dontSendNotification);
        gainSlider.setTooltip (isBoost ? (circuit == (int) BoostCircuit::treble ? "The output level, as on the pedal: its transistor's gain is fixed"
                                                                                : "The pedal's gain, and so its level: not matched, as on the pedal")
                               : ! isFuzz ? "The pedal's gain: higher clips harder"
                               : circuit == (int) FuzzCircuit::twoStage ? "Blends the first stage into the second, always clipping: higher is darker and fuller"
                                                                        : "How much of the second transistor's emitter resistor is bypassed: higher is more gain and fuzz");
        toneSlider.setTooltip (model == Model::distortion && circuit == (int) DistortionCircuit::scooped
                                   ? "Blends a low-pass with a high-pass: higher is brighter, the middle scooped"
                                   : "Higher is brighter");

        const bool transparent = model == Model::overdrive && circuit == (int) OverdriveCircuit::transparent;
        for (auto* c : std::initializer_list<juce::Component*> { &clipLabel, &clipButtons[0], &clipButtons[1], &clipButtons[2] })
            c->setVisible (transparent);
        const bool turbo = model == Model::overdrive && circuit == (int) OverdriveCircuit::turbo;
        for (auto* c : std::initializer_list<juce::Component*> { &modeLabel, &modeButtons[0], &modeButtons[1] })
            c->setVisible (turbo);
        const bool range = isBoost && circuit == (int) BoostCircuit::treble;
        for (auto* c : std::initializer_list<juce::Component*> { &rangeLabel, &rangeButtons[0], &rangeButtons[1], &rangeButtons[2] })
            c->setVisible (range);
        const bool jfet = isBoost && circuit == (int) BoostCircuit::jfet;
        brightButton.setVisible (jfet);
        extraBoostButton.setVisible (jfet);

        driveSlider.setTooltip (isBoost ? "How hard the signal drives the pedal: Drive's level is matched, the Boost knob's isn't"
                                        : "How hard the signal drives the model, with the level matched");
        driveSlider.setVisible (true);
        driveLabel.setVisible (true);
        blendSlider.setVisible (true);
        blendLabel.setVisible (true);

        // The circuit's knobs differ in number and order: lay them out again, in the full layout
        // or the reduced one, whose size they set
        const int numLive = (int) liveKnobs().size();
        setBaseSizes (baseSizeFor (node.getKind()), {}, liveWideSize (numLive), liveNarrowSize (numLive));
        graph.setColour (colour);
        requestPicture();
    }

    /** What shapes the picture, to see when it needs working out again. */
    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        return key;
    }

    /** A cycle in and out, worked out on the worker by the model and circuit as set. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const auto colour = circuitColour (node.getModel(), node.getCircuit (node.getModel()));
        worker.request ([this, colour]
        {
            auto worked = node.previewCycle (600);
            return std::function<void()> ([this, colour, cycle = std::move (worked)]
            {
                graph.setCycle ({ { cycle[1], "out", false }, { cycle[0], "in", true } }, colour,
                                "A 110 Hz sine at -12 dBFS, without Blend:",
                                juce::String (juce::roundToInt (1000.0 * SaturationNode::previewCycles / SaturationNode::previewHz)) + " ms");
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();
    }

    SaturationNode& node;
    // Before the sliders, so they outlive them
    Curve::Faceplate::KnobLook pedalLook { Curve::Faceplate::KnobLook::Kind::pedal }, studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel;
    juce::TextButton tapeButton { "Tape" }, transformerButton { "Transformer" }, tubeButton { "Tube" },
                     overdriveButton { "Overdrive" }, distortionButton { "Distortion" }, fuzzButton { "Fuzz" }, boostButton { "Boost" };
    juce::TextButton overdriveButtons[5], distortionButtons[4], fuzzButtons[2], boostButtons[3];
    juce::TextButton rangeButtons[3] { juce::TextButton ("Treble"), juce::TextButton ("Mid"), juce::TextButton ("Full") };
    juce::TextButton brightButton { "Bright" }, extraBoostButton { "+Boost" };
    juce::TextButton clipButtons[3] { juce::TextButton ("Compressed"), juce::TextButton ("Open"), juce::TextButton ("Asymmetric") };
    juce::TextButton modeButtons[2] { juce::TextButton ("Normal"), juce::TextButton ("Turbo") };
    juce::TextButton speedButtons[3] { juce::TextButton ("7.5"), juce::TextButton ("15"), juce::TextButton ("30") };
    juce::Slider saturationSlider, biasSlider, coreSizeSlider, characterSlider, gainSlider, toneSlider, bassSlider, midSlider,
                 trebleSlider, contourSlider, levelSlider, driveSlider, blendSlider;
    juce::Label saturationLabel, biasLabel, coreSizeLabel, characterLabel, gainLabel, toneLabel, bassLabel, midLabel, trebleLabel,
                contourLabel, levelLabel, driveLabel, blendLabel, speedLabel, clipLabel, modeLabel, rangeLabel;
    juce::TextButton oversamplingButtons[2] { juce::TextButton ("High"), juce::TextButton ("Low") };
    juce::Label oversamplingLabel;

    std::unique_ptr<InternalChoiceButtonsBinding> modelBinding;
    InternalSliderBinding saturationBinding   { node.getSaturationParameter(), saturationSlider };
    InternalSliderBinding biasBinding         { node.getBiasParameter(), biasSlider };
    InternalChoiceButtonsBinding speedBinding { node.getSpeedParameter(), { &speedButtons[0], &speedButtons[1], &speedButtons[2] }, 2 };
    InternalSliderBinding coreSizeBinding     { node.getCoreSizeParameter(), coreSizeSlider };
    InternalSliderBinding characterBinding    { node.getCharacterParameter(), characterSlider };
    InternalSliderBinding gainBinding         { node.getGainParameter(), gainSlider };
    InternalSliderBinding toneBinding         { node.getToneParameter(), toneSlider };
    InternalSliderBinding bassBinding         { node.getBassParameter(), bassSlider };
    InternalSliderBinding midBinding          { node.getMidParameter(), midSlider };
    InternalSliderBinding trebleBinding       { node.getTrebleParameter(), trebleSlider };
    InternalSliderBinding contourBinding      { node.getContourParameter(), contourSlider };
    InternalSliderBinding levelBinding        { node.getLevelParameter(), levelSlider };
    InternalChoiceButtonsBinding overdriveBinding  { node.getOverdriveCircuitParameter(), { &overdriveButtons[0], &overdriveButtons[1], &overdriveButtons[2],
                                                                                              &overdriveButtons[3], &overdriveButtons[4] }, 3 };
    InternalChoiceButtonsBinding distortionBinding { node.getDistortionCircuitParameter(), { &distortionButtons[0], &distortionButtons[1],
                                                                                               &distortionButtons[2], &distortionButtons[3] }, 4 };
    InternalChoiceButtonsBinding fuzzBinding       { node.getFuzzCircuitParameter(), { &fuzzButtons[0], &fuzzButtons[1] }, 5 };
    InternalChoiceButtonsBinding clipBinding  { node.getClipParameter(), { &clipButtons[0], &clipButtons[1], &clipButtons[2] }, 6 };
    InternalChoiceButtonsBinding modeBinding  { node.getTurboParameter(), { &modeButtons[0], &modeButtons[1] }, 7 };
    InternalChoiceButtonsBinding oversamplingBinding { node.getOversamplingParameter(), { &oversamplingButtons[0], &oversamplingButtons[1] }, 8 };
    InternalChoiceButtonsBinding boostBinding { node.getBoostCircuitParameter(), { &boostButtons[0], &boostButtons[1], &boostButtons[2] }, 9 };
    InternalChoiceButtonsBinding rangeBinding { node.getRangeParameter(), { &rangeButtons[0], &rangeButtons[1], &rangeButtons[2] }, 10 };
    InternalButtonBinding brightBinding       { node.getBrightParameter(), brightButton };
    InternalButtonBinding extraBoostBinding   { node.getExtraBoostParameter(), extraBoostButton };
    InternalSliderBinding driveBinding        { node.getDriveParameter(), driveSlider };
    InternalSliderBinding blendBinding        { node.getBlendParameter(), blendSlider };
    InternalButtonBinding bypassBinding       { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> SaturationNode::makeFactoryPresets (Kind kind)
{
    if (kind == Kind::drive)
        return {
            { "Mild Overdrive",     { { "model", "Overdrive" }, { "overdriveCircuit", "TS" }, { "gain", 35.0 }, { "tone", 55.0 } } },
            { "Transparent Drive",  { { "model", "Overdrive" }, { "overdriveCircuit", "Transparent" }, { "gain", 40.0 } } },
            { "Classic Distortion", { { "model", "Distortion" }, { "distortionCircuit", "Rodent" }, { "gain", 60.0 }, { "tone", 45.0 } } },
            { "Heavy Distortion",   { { "model", "Distortion" }, { "distortionCircuit", "Shred" }, { "gain", 80.0 }, { "bass", 60.0 }, { "mid", 40.0 },
                                      { "treble", 60.0 } } },
            { "Vintage Fuzz",       { { "model", "Fuzz" }, { "fuzzCircuit", "Face" }, { "gain", 80.0 } } },
            { "Bass Fuzz Blend",    { { "model", "Fuzz" }, { "fuzzCircuit", "FY" }, { "gain", 80.0 }, { "blend", 60.0 } } },
            { "Treble Boost",       { { "model", "Boost" }, { "boostCircuit", "Treble" }, { "gain", 40.0 } } },
        };

    return {
        { "Warm Tape",          { { "model", "Tape" }, { "saturation", 40.0 }, { "bias", 55.0 }, { "speed", "15 ips" }, { "drive", 3.0 } } },
        { "Hot Tape",           { { "model", "Tape" }, { "saturation", 70.0 }, { "bias", 45.0 }, { "speed", "7.5 ips" }, { "drive", 8.0 } } },
        { "Clean 30 ips",       { { "model", "Tape" }, { "saturation", 30.0 }, { "bias", 65.0 }, { "speed", "30 ips" } } },
        { "Transformer Weight", { { "model", "Transformer" }, { "coreSize", 40.0 }, { "drive", 6.0 } } },
        { "Tube Warmth",        { { "model", "Tube" }, { "character", 40.0 }, { "drive", 4.0 } } },
        { "Tube Crunch",        { { "model", "Tube" }, { "character", 75.0 }, { "drive", 12.0 } } },
    };
}

SaturationNode::SaturationNode (Kind k)
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      kind (k),
      presets (k == Kind::drive ? "Drive" : "Saturation", makeFactoryPresets (k), { "bypass", "oversampling" })
{
    moveDriveUserPresets();

    // Each kind hosts its own models' parameters, in the order they've always had
    const bool studio = kind == Kind::saturation, pedals = kind == Kind::drive;
    modelParam = adopt (InternalParameter::makeChoice ("model", "Model", pedals ? juce::StringArray { "Overdrive", "Distortion", "Fuzz", "Boost" }
                                                                                  : juce::StringArray { "Tape", "Transformer", "Tube" }, 0), true);

    saturationParam = addPercent ("saturation", "Saturation", 50.0f, studio);
    biasParam = addPercent ("bias", "Bias", 50.0f, studio);
    speedParam = adopt (InternalParameter::makeChoice ("speed", "Speed", { "7.5 ips", "15 ips", "30 ips" }, 1), studio);
    coreSizeParam = addPercent ("coreSize", "Core Size", 50.0f, studio);
    characterParam = addPercent ("character", "Character", 50.0f, studio);
    gainParam = addPercent ("gain", "Gain", 50.0f, pedals);
    toneParam = addPercent ("tone", "Tone", 50.0f, pedals);
    bassParam = addPercent ("bass", "Bass", 50.0f, pedals);
    midParam = addPercent ("mid", "Mid", 50.0f, pedals);
    trebleParam = addPercent ("treble", "Treble", 50.0f, pedals);
    contourParam = addPercent ("contour", "Contour", 50.0f, pedals);

    const auto addChoice = [this] (const juce::String& id, const juce::String& name, const juce::StringArray& choices, bool hosted)
    {
        return adopt (InternalParameter::makeChoice (id, name, choices, 0), hosted);
    };
    overdriveCircuitParam = addChoice ("overdriveCircuit", "Overdrive Circuit", overdriveCircuitNames(), pedals);
    distortionCircuitParam = addChoice ("distortionCircuit", "Distortion Circuit", distortionCircuitNames(), pedals);
    fuzzCircuitParam = addChoice ("fuzzCircuit", "Fuzz Circuit", fuzzCircuitNames(), pedals);
    clipParam = addChoice ("clip", "Clip", { "Compressed", "Open", "Asymmetric" }, pedals);
    turboParam = addChoice ("turbo", "Mode", { "Normal", "Turbo" }, pedals);

    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
        driveParam = adopt (std::make_unique<InternalParameter> ("drive", "Drive", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, options), true);
        levelParam = adopt (std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f, options), pedals);
    }

    oversamplingParam = addChoice ("oversampling", "Oversampling", { "High", "Low" }, true);
    bypassParam = adopt (InternalParameter::makeBool ("bypass", "Bypass", false), true);

    // Added with Boost: after the others, which keep their places
    boostCircuitParam = addChoice ("boostCircuit", "Boost Circuit", boostCircuitNames(), pedals);
    rangeParam = addChoice ("range", "Range", { "Treble", "Mid", "Full" }, pedals);
    brightParam = adopt (InternalParameter::makeBool ("bright", "Bright", false), pedals);
    extraBoostParam = adopt (InternalParameter::makeBool ("extraBoost", "+Boost", false), pedals);
    // Added with the Pitch bass work: after the others
    blendParam = addPercent ("blend", "Blend", 100.0f, true);

    setLatencySamples (SaturationDsp::latencySamples);

    presets.attach (*this);
}

InternalParameter* SaturationNode::adopt (std::unique_ptr<InternalParameter> parameter, bool hosted)
{
    auto* raw = parameter.get();
    if (hosted)
        addHostedParameter (std::move (parameter));
    else
        unhosted.push_back (std::move (parameter));
    return raw;
}

SaturationNode::~SaturationNode() = default;

InternalParameter* SaturationNode::addPercent (const juce::String& id, const juce::String& name, float defaultPercent, bool hosted)
{
    InternalParameter::Options options;
    options.label = "%";
    options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return adopt (std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options), hosted);
}

SaturationNode::ControlSet SaturationNode::makeControls() const
{
    const double drive = driveParam->get();

    SaturationDsp::TapeControls t;
    t.saturation = saturationParam->get() / 100.0;
    t.bias = biasParam->get() / 100.0;
    t.speed = juce::jlimit (0, 2, speedParam->getIndex());
    t.driveDb = drive;

    SaturationDsp::TransformerControls x;
    x.coreSize = coreSizeParam->get() / 100.0;
    x.driveDb = drive;

    SaturationDsp::TubeControls u;
    u.character = characterParam->get() / 100.0;
    u.driveDb = drive;

    SaturationDsp::OverdriveControls o;
    o.variant = getOverdriveCircuit() == OverdriveCircuit::asymmetric ? 1 : 0;
    o.gain = gainParam->get() / 100.0;
    o.tone = toneParam->get() / 100.0;
    o.driveDb = drive;
    o.levelDb = levelParam->get();

    SaturationDsp::DistortionControls d;
    d.gain = o.gain;
    d.tone = o.tone;
    d.driveDb = drive;
    d.levelDb = o.levelDb;

    SaturationDsp::Pedals::Knobs k;
    k.gain = o.gain;
    k.tone = o.tone;
    k.bass = bassParam->get() / 100.0;
    k.mid = midParam->get() / 100.0;
    k.treble = trebleParam->get() / 100.0;
    k.contour = contourParam->get() / 100.0;
    k.clip = juce::jlimit (0, 2, clipParam->getIndex());
    k.driveDb = drive;
    k.levelDb = o.levelDb;

    // The boosts: no Level; the switches each has (Range, or Bright and +Boost) as its clip
    std::array<SaturationDsp::Pedals::Knobs, 3> b { k, k, k };
    for (auto& boost : b)
    {
        boost.levelDb = 0.0;
        boost.clip = 0;
    }
    b[(size_t) BoostCircuit::treble].clip = juce::jlimit (0, 2, rangeParam->getIndex());
    b[(size_t) BoostCircuit::jfet].clip = (brightParam->isOn() ? 1 : 0) | (extraBoostParam->isOn() ? 2 : 0);
    return { t, x, u, o, d, k, b };
}

void SaturationNode::updateControls()
{
    const auto c = makeControls();
    high.setControls (c.t, c.x, c.u, c.o, c.d, c.k, c.b);
    low.setControls (c.t, c.x, c.u, c.o, c.d, c.k, c.b);
}

std::array<std::vector<float>, 2> SaturationNode::previewCycle (int points) const
{
    // Its own copy of the models, only the one in use prepared, at the oversampling chosen
    const auto model = getModel();
    const int circuit = getCircuit (model);
    const bool turbo = turboFor (model, circuit);
    const auto c = makeControls();
    const auto run = [&] (auto& models)
    {
        models.setControls (c.t, c.x, c.u, c.o, c.d, c.k, c.b);
        models.prepare (model, circuit, turbo, previewRate, 1);
        return SaturationDsp::previewCycle ([&] (float* data, int numSamples)
        {
            float* channels[] = { data };
            models.process (model, circuit, turbo, channels, 1, numSamples);
        }, previewRate, previewHz, previewDb, points, previewCycles);
    };
    if (lowOversampling())
    {
        auto models = std::make_unique<Models<4>>();
        return run (*models);
    }
    auto models = std::make_unique<Models<SaturationDsp::oversampling>>();
    return run (*models);
}

int SaturationNode::getCircuit (Model model) const noexcept
{
    switch (model)
    {
        case Model::overdrive:  return (int) getOverdriveCircuit();
        case Model::distortion: return (int) getDistortionCircuit();
        case Model::fuzz:       return (int) getFuzzCircuit();
        case Model::boost:      return (int) getBoostCircuit();
        case Model::tape:
        case Model::transformer:
        case Model::tube:       break;
    }
    return 0;
}

template <int factor>
typename SaturationNode::Models<factor>::Pedal* SaturationNode::Models<factor>::pedal (Model model, int circuit, bool turbo) noexcept
{
    if (model == Model::overdrive)
    {
        switch ((OverdriveCircuit) circuit)
        {
            case OverdriveCircuit::transparent: return &transparent;
            case OverdriveCircuit::turbo:       return turbo ? &turboBoosted : &turboNormal;
            case OverdriveCircuit::cleanBlend:  return &cleanBlend;
            case OverdriveCircuit::classic:
            case OverdriveCircuit::asymmetric:  break;
        }
    }
    else if (model == Model::distortion)
    {
        switch ((DistortionCircuit) circuit)
        {
            case DistortionCircuit::scooped: return &scooped;
            case DistortionCircuit::led:     return &led;
            case DistortionCircuit::contour: return &contour;
            case DistortionCircuit::filter:  break;
        }
    }
    else if (model == Model::fuzz)
    {
        return circuit == (int) FuzzCircuit::twoStage ? &twoStage : &germanium;
    }
    else if (model == Model::boost)
    {
        switch ((BoostCircuit) circuit)
        {
            case BoostCircuit::opAmp:  return &opAmpBoost;
            case BoostCircuit::jfet:   return &jfetBoost;
            case BoostCircuit::treble: break;
        }
        return &trebleBoost;
    }
    return nullptr;
}

template <int factor>
void SaturationNode::Models<factor>::setControls (const SaturationDsp::TapeControls& t, const SaturationDsp::TransformerControls& x,
                                                  const SaturationDsp::TubeControls& u, const SaturationDsp::OverdriveControls& o,
                                                  const SaturationDsp::DistortionControls& d, const SaturationDsp::Pedals::Knobs& k,
                                                  const std::array<SaturationDsp::Pedals::Knobs, 3>& boostKnobs) noexcept
{
    tape.setControls (t);
    transformer.setControls (x);
    tube.setControls (u);
    overdrive.setControls (o);
    distortion.setControls (d);
    for (auto* p : pedals())
        p->setControls (k);
    const auto b = boosts();
    for (size_t i = 0; i < b.size(); ++i)
        b[i]->setControls (boostKnobs[i]);
}

template <int factor>
void SaturationNode::Models<factor>::prepare (double sampleRate, int channels)
{
    tape.prepare (sampleRate, channels);
    transformer.prepare (sampleRate, channels);
    tube.prepare (sampleRate, channels);
    overdrive.prepare (sampleRate, channels);
    distortion.prepare (sampleRate, channels);
    for (auto* p : pedals())
        p->prepare (sampleRate, channels);
}

template <int factor>
void SaturationNode::Models<factor>::prepare (Model model, int circuit, bool turbo, double sampleRate, int channels)
{
    if (auto* p = pedal (model, circuit, turbo))
    {
        p->prepare (sampleRate, channels);
        return;
    }
    switch (model)
    {
        case Model::transformer: transformer.prepare (sampleRate, channels); break;
        case Model::tube:        tube.prepare (sampleRate, channels); break;
        case Model::overdrive:   overdrive.prepare (sampleRate, channels); break;
        case Model::distortion:  distortion.prepare (sampleRate, channels); break;
        case Model::tape:        tape.prepare (sampleRate, channels); break;
        case Model::fuzz:
        case Model::boost:       break;
    }
}

template <int factor>
void SaturationNode::Models<factor>::reset() noexcept
{
    tape.reset();
    transformer.reset();
    tube.reset();
    overdrive.reset();
    distortion.reset();
    for (auto* p : pedals())
        p->reset();
}

template <int factor>
void SaturationNode::Models<factor>::reset (Model model, int circuit, bool turbo) noexcept
{
    if (auto* p = pedal (model, circuit, turbo))
    {
        p->reset();
        return;
    }
    switch (model)
    {
        case Model::transformer: transformer.reset(); break;
        case Model::tube:        tube.reset(); break;
        case Model::overdrive:   overdrive.reset(); break;
        case Model::distortion:  distortion.reset(); break;
        case Model::tape:        tape.reset(); break;
        case Model::fuzz:
        case Model::boost:       break;
    }
}

template <int factor>
void SaturationNode::Models<factor>::process (Model model, int circuit, bool turbo, float* const* data, int numChannels, int numSamples) noexcept
{
    if (auto* p = pedal (model, circuit, turbo))
    {
        p->process (data, numChannels, numSamples);
        return;
    }
    switch (model)
    {
        case Model::transformer: transformer.process (data, numChannels, numSamples); break;
        case Model::tube:        tube.process (data, numChannels, numSamples); break;
        case Model::overdrive:   overdrive.process (data, numChannels, numSamples); break;
        case Model::distortion:  distortion.process (data, numChannels, numSamples); break;
        case Model::tape:        tape.process (data, numChannels, numSamples); break;
        case Model::fuzz:
        case Model::boost:       break;
    }
}

void SaturationNode::resetModel (Model model, int circuit, bool turbo, bool useLow) noexcept
{
    if (useLow)
        low.reset (model, circuit, turbo);
    else
        high.reset (model, circuit, turbo);
}

void SaturationNode::processModel (Model model, int circuit, bool turbo, bool useLow, float* const* data, int numChannels, int numSamples) noexcept
{
    if (useLow)
        low.process (model, circuit, turbo, data, numChannels, numSamples);
    else
        high.process (model, circuit, turbo, data, numChannels, numSamples);
}

void SaturationNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    setLatencySamples (SaturationDsp::latencySamples);
    updateControls();
    runningModel = getModel();
    runningCircuit = getCircuit (runningModel);
    runningTurbo = turboFor (runningModel, runningCircuit);
    runningLow = lowOversampling();
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    blendMix = blendParam->get() / 100.0f;

    const int channels = juce::jmax (1, getTotalNumInputChannels());
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    dryDelay.assign ((size_t) channels, {});
    dryDelayPosition = 0;

    high.prepare (currentSampleRate, channels);
    low.prepare (currentSampleRate, channels);
}

void SaturationNode::releaseResources()
{
}

void SaturationNode::reset()
{
    updateControls();
    high.reset();
    low.reset();
    for (auto& d : dryDelay)
        d.fill (0.0f);
}

void SaturationNode::delayDry (int channels, int numSamples)
{
    constexpr int length = SaturationDsp::latencySamples;
    int position = dryDelayPosition;
    for (int n = 0; n < numSamples; ++n)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& ring = dryDelay[(size_t) ch];
            float* dry = dryBuffer.getWritePointer (ch);
            const float delayed = ring[(size_t) position];
            ring[(size_t) position] = dry[n];
            dry[n] = delayed;
        }
        position = position + 1 == length ? 0 : position + 1;
    }
    dryDelayPosition = position;
}

void SaturationNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    // Not yet prepared: the input passes through
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0)
        return;

    updateControls();

    // A model, circuit or oversampling switched to starts afresh (the Turbo's switch picks one of
    // two circuits)
    const auto model = getModel();
    const int circuit = getCircuit (model);
    const bool turbo = turboFor (model, circuit), useLow = lowOversampling();
    bool fresh = false;
    if (model != runningModel || circuit != runningCircuit || turbo != runningTurbo || useLow != runningLow)
    {
        runningModel = model;
        runningCircuit = circuit;
        runningTurbo = turbo;
        runningLow = useLow;
        fresh = true;
    }

    const bool bypassed = bypassParam->isOn();

    // Switched back on: afresh. Once, if both
    if (fresh || (! bypassed && bypassMix >= 1.0f))
        resetModel (model, circuit, turbo, useLow);

    // In pieces no longer than the dry copy prepared, so nothing is allocated here. The dry copy
    // always runs through the latency's delay, so bypassing doesn't shift the timing.
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels(), (int) dryDelay.size());
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);
        delayDry (channels, length);

        // Bypassed and faded out: the delayed input passes through, and nothing runs
        if (bypassed && bypassMix >= 1.0f)
        {
            for (int ch = 0; ch < channels; ++ch)
                buffer.copyFrom (ch, start, dryBuffer, ch, 0, length);
            continue;
        }

        juce::AudioBuffer<float> piece (data, numChannels, start, length);
        processModel (model, circuit, turbo, useLow, piece.getArrayOfWritePointers(), numChannels, length);

        // Blend: the model against the input, delayed alike, so they line up. Linear, as the two are
        // the same signal; at 100% the model's output is left as it is
        const float blendTarget = blendParam->get() / 100.0f;
        if (blendTarget < 1.0f || blendMix < 1.0f)
        {
            float b = blendMix;
            for (int n = 0; n < length; ++n)
            {
                b = blendTarget > b ? juce::jmin (blendTarget, b + step) : juce::jmax (blendTarget, b - step);
                for (int ch = 0; ch < channels; ++ch)
                {
                    auto* out = data[ch] + start;
                    const float dry = dryBuffer.getSample (ch, n);
                    out[n] = dry + b * (out[n] - dry);
                }
            }
            blendMix = b;
        }

        if (! bypassed && bypassMix <= 0.0f)
            continue;

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* out = data[ch] + start;
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

static const char* const modelIds[] = { "tape", "transformer", "tube", "overdrive", "distortion", "fuzz", "boost" };
static const char* const overdriveCircuitIds[] = { "classic", "asymmetric", "transparent", "turbo", "cleanBlend" };
static const char* const distortionCircuitIds[] = { "filter", "scooped", "led", "contour" };
static const char* const fuzzCircuitIds[] = { "germanium", "twoStage" };
static const char* const boostCircuitIds[] = { "treble", "opAmp", "jfet" };
static const char* const rangeIds[] = { "treble", "mid", "full" };
static const char* const clipIds[] = { "compressed", "open", "asymmetric" };

/** The index of id in ids, or fallback. */
template <size_t size>
static int indexOf (const juce::String& id, const char* const (&ids)[size], int fallback = 0)
{
    for (int i = 0; i < (int) size; ++i)
        if (id == ids[i])
            return i;
    return fallback;
}

juce::AudioProcessorEditor* SaturationNode::createEditor()
{
    return new SaturationEditor (*this);
}

bool SaturationNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet)
        return false;

    return inSet.size() > 0;
}

void SaturationNode::describe (Kind kind, juce::PluginDescription& description)
{
    const bool drive = kind == Kind::drive;
    description.name = drive ? "Drive" : "Saturation";
    description.descriptiveName = description.name;
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = description.name;
    description.uniqueId = drive ? 0x44525645    // "DRVE"
                                 : 0x53415452;   // "SATR"
    description.isInstrument = false;
    description.numInputChannels = 2;
    description.numOutputChannels = 2;
}

void SaturationNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    describe (kind, description);
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

static bool isDriveModelId (const juce::String& id)
{
    return id == "overdrive" || id == "distortion" || id == "fuzz" || id == "boost";
}

bool SaturationNode::isDriveState (const juce::MemoryBlock& state)
{
    const auto xml = getXmlFromBinary (state.getData(), (int) state.getSize());
    return xml != nullptr && xml->hasTagName ("SATURATION_SETTINGS") && isDriveModelId (xml->getStringAttribute ("model"));
}

void SaturationNode::moveDriveUserPresets()
{
    // Once, even if two are made at once, e.g. in hosts that make plug-ins on several threads
    static std::once_flag once;
    std::call_once (once, moveDriveUserPresetsNow);
}

void SaturationNode::moveDriveUserPresetsNow()
{
    const Curve::EffectPresets saturation ("Saturation", {}), drive ("Drive", {});
    for (const auto& file : saturation.getUserFolder().findChildFiles (juce::File::findFiles, false, "*" + juce::String (Curve::EffectPresets::fileSuffix)))
    {
        auto xml = juce::XmlDocument::parse (file);
        auto* settings = xml != nullptr ? xml->getFirstChildElement() : nullptr;
        if (settings == nullptr || ! settings->hasTagName ("SATURATION_SETTINGS") || ! isDriveModelId (settings->getStringAttribute ("model")))
            continue;

        // Into Drive's folder, under a name of its own if Drive has one by that name
        const auto folder = drive.getUserFolder();
        if (! folder.createDirectory())
            return;
        auto target = folder.getChildFile (file.getFileName());
        for (int n = 2; target.exists(); ++n)
            target = folder.getChildFile (file.getFileNameWithoutExtension() + " " + juce::String (n) + file.getFileExtension());
        xml->setAttribute ("effect", "Drive");
        if (xml->writeTo (target))
            file.deleteFile();
    }
}

void SaturationNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("SATURATION_SETTINGS");
    const auto model = getModel();
    xml.setAttribute ("model", modelIds[(int) model]);
    xml.setAttribute ("saturation", (double) saturationParam->get());
    xml.setAttribute ("bias", (double) biasParam->get());
    xml.setAttribute ("speed", speedParam->getIndex() == 0 ? "7.5" : speedParam->getIndex() == 2 ? "30" : "15");
    xml.setAttribute ("coreSize", (double) coreSizeParam->get());
    xml.setAttribute ("character", (double) characterParam->get());
    xml.setAttribute ("gain", (double) gainParam->get());
    xml.setAttribute ("tone", (double) toneParam->get());
    xml.setAttribute ("bass", (double) bassParam->get());
    xml.setAttribute ("mid", (double) midParam->get());
    xml.setAttribute ("treble", (double) trebleParam->get());
    xml.setAttribute ("contour", (double) contourParam->get());
    xml.setAttribute ("overdriveCircuit", overdriveCircuitIds[(int) getOverdriveCircuit()]);
    xml.setAttribute ("distortionCircuit", distortionCircuitIds[(int) getDistortionCircuit()]);
    xml.setAttribute ("fuzzCircuit", fuzzCircuitIds[(int) getFuzzCircuit()]);
    xml.setAttribute ("boostCircuit", boostCircuitIds[(int) getBoostCircuit()]);
    xml.setAttribute ("range", rangeIds[juce::jlimit (0, 2, rangeParam->getIndex())]);
    xml.setAttribute ("bright", brightParam->isOn());
    xml.setAttribute ("extraBoost", extraBoostParam->isOn());
    xml.setAttribute ("clip", clipIds[juce::jlimit (0, 2, clipParam->getIndex())]);
    xml.setAttribute ("turbo", turboParam->getIndex() == 1);
    xml.setAttribute ("drive", (double) driveParam->get());
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("blend", (double) blendParam->get());
    xml.setAttribute ("oversampling", lowOversampling() ? "low" : "high");
    xml.setAttribute ("bypass", bypassParam->isOn());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void SaturationNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("SATURATION_SETTINGS"))
        {
            // A model of the other kind (not expected: graphs and presets from before the split
            // are moved to their kind) falls back to this kind's first
            const int model = indexOf (xml->getStringAttribute ("model", "tape"), modelIds);
            const bool driveModel = model >= (int) Model::overdrive;
            modelParam->set (driveModel != (kind == Kind::drive) ? 0.0f : (float) (driveModel ? model - (int) Model::overdrive : model));
            saturationParam->set ((float) xml->getDoubleAttribute ("saturation", 50.0));
            biasParam->set ((float) xml->getDoubleAttribute ("bias", 50.0));
            const auto speed = xml->getStringAttribute ("speed", "15");
            speedParam->set (speed == "7.5" ? 0.0f : speed == "30" ? 2.0f : 1.0f);
            coreSizeParam->set ((float) xml->getDoubleAttribute ("coreSize", 50.0));
            characterParam->set ((float) xml->getDoubleAttribute ("character", 50.0));
            gainParam->set ((float) xml->getDoubleAttribute ("gain", 50.0));
            toneParam->set ((float) xml->getDoubleAttribute ("tone", 50.0));
            bassParam->set ((float) xml->getDoubleAttribute ("bass", 50.0));
            midParam->set ((float) xml->getDoubleAttribute ("mid", 50.0));
            trebleParam->set ((float) xml->getDoubleAttribute ("treble", 50.0));
            contourParam->set ((float) xml->getDoubleAttribute ("contour", 50.0));
            // Before the circuit choice, Clipping picked the first two overdrive circuits
            const auto fromClipping = xml->getStringAttribute ("clipping") == "asymmetric" ? "asymmetric" : "classic";
            overdriveCircuitParam->set ((float) indexOf (xml->getStringAttribute ("overdriveCircuit", fromClipping), overdriveCircuitIds));
            distortionCircuitParam->set ((float) indexOf (xml->getStringAttribute ("distortionCircuit", "filter"), distortionCircuitIds));
            fuzzCircuitParam->set ((float) indexOf (xml->getStringAttribute ("fuzzCircuit", "germanium"), fuzzCircuitIds));
            boostCircuitParam->set ((float) indexOf (xml->getStringAttribute ("boostCircuit", "treble"), boostCircuitIds));
            rangeParam->set ((float) indexOf (xml->getStringAttribute ("range", "treble"), rangeIds));
            brightParam->set (xml->getBoolAttribute ("bright", false) ? 1.0f : 0.0f);
            extraBoostParam->set (xml->getBoolAttribute ("extraBoost", false) ? 1.0f : 0.0f);
            clipParam->set ((float) indexOf (xml->getStringAttribute ("clip", "compressed"), clipIds));
            turboParam->set (xml->getBoolAttribute ("turbo", false) ? 1.0f : 0.0f);
            driveParam->set ((float) xml->getDoubleAttribute ("drive", 0.0));
            levelParam->set ((float) xml->getDoubleAttribute ("level", 0.0));
            blendParam->set ((float) xml->getDoubleAttribute ("blend", 100.0));   // before Blend: the model alone
            oversamplingParam->set (xml->getStringAttribute ("oversampling", "high") == "low" ? 1.0f : 0.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
