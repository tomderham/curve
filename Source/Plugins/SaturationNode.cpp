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
static juce::StringArray boostCircuitNames()      { return { "Treble", "Op-Amp", "JFET", "Tube" }; }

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
        tapeButton.setTooltip ("Rounds off and compresses peaks");
        transformerButton.setTooltip ("Saturates the lows first, thickening the bass");
        tubeButton.setTooltip ("Warm, thick saturation");
        overdriveButton.setTooltip ("Soft clipping");
        distortionButton.setTooltip ("Hard clipping");
        fuzzButton.setTooltip ("Heavy, buzzing clipping");
        boostButton.setTooltip ("Raises the level, to push an amp harder");

        const auto o = overdriveCircuitNames(), d = distortionCircuitNames(), f = fuzzCircuitNames(), b = boostCircuitNames();
        for (int i = 0; i < 5; ++i) overdriveButtons[i].setButtonText (o[i]);
        for (int i = 0; i < 4; ++i) distortionButtons[i].setButtonText (d[i]);
        for (int i = 0; i < 2; ++i) fuzzButtons[i].setButtonText (f[i]);
        for (int i = 0; i < 4; ++i) boostButtons[i].setButtonText (b[i]);

        setUpSegments (overdriveButtons, false);
        overdriveButtons[0].setTooltip ("Mid-forward overdrive");
        overdriveButtons[1].setTooltip ("Tighter bass and more gain");
        overdriveButtons[2].setTooltip ("Flatter response, with Bass and Treble controls");
        overdriveButtons[3].setTooltip ("Smooth and warm, or more gain and mids with Turbo");
        overdriveButtons[4].setTooltip ("Blends in the clean signal, less as Gain goes up");
        setUpSegments (distortionButtons, false);
        distortionButtons[0].setTooltip ("Thick, buzzing distortion");
        distortionButtons[1].setTooltip ("Distortion with scooped mids");
        distortionButtons[2].setTooltip ("Loud, open distortion with Bass, Mid and Treble");
        distortionButtons[3].setTooltip ("High-gain distortion with a mid-scooping Contour");
        setUpSegments (fuzzButtons, false);
        fuzzButtons[0].setTooltip ("Soft, warm fuzz that cleans up as you pick lighter");
        fuzzButtons[1].setTooltip ("Buzzy, mid-heavy fuzz");
        setUpSegments (boostButtons, false);
        boostButtons[0].setTooltip ("Bright, upper-mid boost; breaks up when pushed");
        boostButtons[1].setTooltip ("Flat, clean boost, up to 26 dB");
        boostButtons[2].setTooltip ("Slightly fuller, warmer boost");
        boostButtons[3].setTooltip ("Clean, bright tube boost; warms up when pushed");

        setUpKnob (biasSlider, biasLabel, "Bias", 50.0, "Lower is brighter and grittier, higher is darker");
        setUpKnob (coreSizeSlider, coreSizeLabel, "Core Size", 50.0, "Lower saturates sooner");
        setUpKnob (characterSlider, characterLabel, "Character", 50.0, "Higher adds more even harmonics");
        setUpKnob (gainSlider, gainLabel, "Gain", 50.0, "Higher clips harder");
        setUpKnob (toneSlider, toneLabel, "Tone", 50.0, "Higher is brighter");
        setUpKnob (filterSlider, filterLabel, "Filter", 50.0, "Higher is darker");
        setUpKnob (bassSlider, bassLabel, "Bass", 50.0, "Higher has more bass");
        setUpKnob (midSlider, midLabel, "Mid", 50.0, "Higher has more mids");
        setUpKnob (trebleSlider, trebleLabel, "Treble", 50.0, "Higher is brighter");
        setUpKnob (contourSlider, contourLabel, "Contour", 50.0, "Higher scoops the mids deeper");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "Output level; 0 dB keeps it matched");
        setUpKnob (driveSlider, driveLabel, "Drive", 0.0, "Higher saturates more, at a matched level");
        setUpKnob (blendSlider, blendLabel, "Blend", 100.0, "Balance of clean and saturated sound; 100% is saturated only");

        setUpCaption (speedLabel, "Speed (ips)");
        setUpSegments ({ &speedButtons[0], &speedButtons[1], &speedButtons[2] }, false);
        speedButtons[0].setTooltip ("7.5 inches per second: darkest, saturates soonest");
        speedButtons[1].setTooltip ("15 inches per second");
        speedButtons[2].setTooltip ("30 inches per second: brightest");

        setUpCaption (clipLabel, "Clip");
        setUpSegments ({ &clipButtons[0], &clipButtons[1], &clipButtons[2] }, false);
        clipButtons[0].setTooltip ("Clips soonest, most compressed");
        clipButtons[1].setTooltip ("More headroom, more open");
        clipButtons[2].setTooltip ("Adds even harmonics");

        setUpCaption (rangeLabel, "Range");
        setUpSegments ({ &rangeButtons[0], &rangeButtons[1], &rangeButtons[2] }, false);
        rangeButtons[0].setTooltip ("Boosts the treble only");
        rangeButtons[1].setTooltip ("Boosts the mids too");
        rangeButtons[2].setTooltip ("Boosts more of the lows too");

        for (auto* toggle : { &brightButton, &extraBoostButton })
            content.addChildComponent (toggle);
        brightButton.setTooltip ("Lifts the treble");
        extraBoostButton.setTooltip ("Adds about 3 dB");

        setUpCaption (modeLabel, "Mode");
        setUpSegments ({ &modeButtons[0], &modeButtons[1] }, false);
        modeButtons[0].setTooltip ("Smooth and warm");
        modeButtons[1].setTooltip ("More gain, with a mid hump");

        oversamplingLabel.setText ("Oversampling", juce::dontSendNotification);
        oversamplingLabel.setFont (juce::FontOptions (10.0f));
        oversamplingLabel.setJustificationType (juce::Justification::centredRight);
        oversamplingLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (oversamplingLabel);
        setUpSegments ({ &oversamplingButtons[0], &oversamplingButtons[1] });
        oversamplingButtons[0].setTooltip ("Least aliasing (8x)");
        oversamplingButtons[1].setTooltip ("About half the CPU, with more aliasing at high gain (4x)");

        content.addAndMakeVisible (graph);
        graph.toBack();

        // The studio models' knobs as on studio gear, the pedals' as on pedals; Curve's own
        // (Drive, Blend) keep Curve's
        for (auto* slider : { &biasSlider, &coreSizeSlider, &characterSlider })
            slider->setLookAndFeel (&studioLook);
        for (auto* slider : { &gainSlider, &toneSlider, &filterSlider, &bassSlider, &midSlider, &trebleSlider, &contourSlider, &levelSlider })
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
        for (auto* slider : { &biasSlider, &coreSizeSlider, &characterSlider, &gainSlider, &toneSlider, &filterSlider, &bassSlider,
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
        placeRow (modelButtons(), 46, 96);
        for (const auto& row : circuitRows())
            placeRow (row, 75, 84, 20);

        // The hardware's panel: the model and circuit, a cycle in and out, the controls and switches
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom()),
                        juce::Rectangle<int> (graphLeft(), controlsTop(), width - 14 - graphLeft(), controlsHeight()));

        const auto place = [&] (juce::Slider& slider, juce::Label& label, int left, int slot)
        {
            Curve::Faceplate::Layout::placeKnob (slider, label, left, studioTop, slot);
        };

        // Tape's, Transformer's and Tube's controls to the left of the graph: Tape's knob over its
        // Speed; the others' one knob, larger
        const int studioLeft = 10, studioWidth = studioGraphLeft - 4 - studioLeft;
        place (biasSlider, biasLabel, studioLeft, studioWidth);
        for (auto [slider, label] : { std::make_pair (&coreSizeSlider, &coreSizeLabel), std::make_pair (&characterSlider, &characterLabel) })
            Curve::Faceplate::Layout::placeKnob (*slider, *label, studioLeft, studioTop + 4, studioWidth, 106);

        const int speedTop = studioTop + studioHeight - 22;
        speedLabel.setBounds (studioLeft, speedTop + 3, 74, 16);
        for (int i = 0; i < 3; ++i)
            speedButtons[i].setBounds (studioLeft + 78 + 38 * i, speedTop, 38, 22);

        // A pedal's knobs to the left of the graph, in the pedal's order: the fewer, the larger, and
        // in the middle of the height its switches leave
        constexpr int pedalLeft = 10, pedalWidth = pedalGraphLeft - 4 - pedalLeft, labelHeight = Curve::Faceplate::Layout::labelHeight;
        const auto knobs = pedalKnobs();
        const int count = (int) knobs.size();
        if (count > 0)
        {
            const int room = pedalHeight - (hasSwitches() ? 30 : 0);
            const int slot = juce::jmin (slotWidth, pedalWidth / count);
            const int height = juce::jmin (room - labelHeight, slot + 10, count == 1 ? 110 : 96);
            int left = pedalLeft + (pedalWidth - count * slot) / 2;
            for (auto [slider, label] : knobs)
            {
                Curve::Faceplate::Layout::placeKnob (*slider, *label, left, pedalTop + (room - labelHeight - height) / 2, slot, height);
                left += slot;
            }
        }

        // The circuit's switches in a row under its knobs, their name beside them
        const int switchTop = pedalTop + pedalHeight - 22;
        constexpr int switchWidth = 86;    // wide enough for the longest label at 22 px tall
        constexpr int centre = pedalLeft + pedalWidth / 2, captionWidth = 44;
        const auto placeSwitches = [&] (juce::Label& caption, const std::vector<juce::TextButton*>& buttons)
        {
            int x = centre - (captionWidth + (int) buttons.size() * switchWidth) / 2;
            caption.setBounds (x, switchTop + 3, captionWidth, 16);
            x += captionWidth;
            for (auto* b : buttons)
            {
                b->setBounds (x, switchTop, switchWidth, 22);
                x += switchWidth;
            }
        };
        placeSwitches (clipLabel, asList (clipButtons));
        placeSwitches (rangeLabel, asList (rangeButtons));
        placeSwitches (modeLabel, asList (modeButtons));

        // Two separate switches, a gap between
        brightButton.setBounds (centre - switchWidth - 4, switchTop, switchWidth, 22);
        extraBoostButton.setBounds (centre + 4, switchTop, switchWidth, 22);

        // Curve's own below the panel: Drive, Blend and Oversampling, then Bypass
        const int bottom = panelBottom() + 8;
        const int slot = bottomSlot();
        Curve::Faceplate::Layout::placeKnob (driveSlider, driveLabel, 10, bottom, slot, Curve::Faceplate::Layout::ownKnobHeight);
        Curve::Faceplate::Layout::placeKnob (blendSlider, blendLabel, 10 + slot, bottom, slot, Curve::Faceplate::Layout::ownKnobHeight);

        // Its name beside it, or over it in the narrower window
        const int oversamplingX = 10 + 2 * slot + (isDrive() ? 90 : 26), oversamplingY = bottom + 40;
        oversamplingLabel.setJustificationType (isDrive() ? juce::Justification::centredRight : juce::Justification::centred);
        oversamplingLabel.setBounds (isDrive() ? juce::Rectangle<int> (oversamplingX - 84, oversamplingY + 2, 80, 14)
                                               : juce::Rectangle<int> (oversamplingX - 6, oversamplingY - 18, 100, 14));
        for (int i = 0; i < 2; ++i)
            oversamplingButtons[i].setBounds (oversamplingX + 44 * i, oversamplingY, 44, 18);
    }

private:
    static constexpr int slotWidth = 130;   // Drive's widest
    // Saturation's graph, beside its models' controls
    static constexpr int studioTop = 78, studioHeight = 128, studioGraphLeft = 214;
    // Drive's, beside as many as five knobs, and under its row of circuits
    static constexpr int pedalTop = 104, pedalHeight = 140, pedalGraphLeft = 392;
    bool isDrive() const noexcept { return node.getKind() == SaturationNode::Kind::drive; }
    int controlsTop() const noexcept { return isDrive() ? pedalTop : studioTop; }
    int controlsHeight() const noexcept { return isDrive() ? pedalHeight : studioHeight; }
    int graphLeft() const noexcept { return isDrive() ? pedalGraphLeft : studioGraphLeft; }
    int bottomSlot() const noexcept { return isDrive() ? slotWidth : 104; }
    int panelBottom() const noexcept { return controlsTop() + controlsHeight() + 8; }

    /** Whether the pedal circuit has switches under its knobs. */
    bool hasSwitches() const
    {
        switch (node.getModel())
        {
            case Model::overdrive: return node.getOverdriveCircuit() == OverdriveCircuit::transparent
                                       || node.getOverdriveCircuit() == OverdriveCircuit::turbo;
            case Model::boost:     return node.getBoostCircuit() == BoostCircuit::treble || node.getBoostCircuit() == BoostCircuit::jfet;
            case Model::distortion:
            case Model::fuzz:
            case Model::tape:
            case Model::transformer:
            case Model::tube:      break;
        }
        return false;
    }

    static juce::Point<int> baseSizeFor (SaturationNode::Kind kind)
    {
        return kind == SaturationNode::Kind::drive ? juce::Point<int> { 620, pedalTop + pedalHeight + 8 + Curve::Faceplate::Layout::belowHeight }
                                                     : juce::Point<int> { 480, studioTop + studioHeight + 8 + Curve::Faceplate::Layout::belowHeight };
    }

    std::vector<juce::TextButton*> modelButtons()
    {
        if (isDrive())
            return { &overdriveButton, &distortionButton, &fuzzButton, &boostButton };
        return { &tapeButton, &transformerButton, &tubeButton };
    }

    /** Each pedal model's circuits. */
    std::array<std::vector<juce::TextButton*>, 4> circuitRows()
    {
        return { asList (overdriveButtons), asList (distortionButtons), asList (fuzzButtons), asList (boostButtons) };
    }

    using Model = SaturationNode::Model;
    using OverdriveCircuit = SaturationNode::OverdriveCircuit;
    using DistortionCircuit = SaturationNode::DistortionCircuit;
    using FuzzCircuit = SaturationNode::FuzzCircuit;
    using BoostCircuit = SaturationNode::BoostCircuit;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom());
    }

    template <size_t size>
    static std::vector<juce::TextButton*> asList (juce::TextButton (&buttons)[size])
    {
        std::vector<juce::TextButton*> list;
        for (auto& b : buttons)
            list.push_back (&b);
        return list;
    }

    void placeRow (const std::vector<juce::TextButton*>& buttons, int y, int segmentWidth, int height = 22)
    {
        int x = content.getWidth() / 2 - (int) buttons.size() * segmentWidth / 2;
        for (auto* b : buttons)
        {
            b->setBounds (x, y, segmentWidth, height);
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
                    case BoostCircuit::tube:   return juce::Colour (0xffd8574a);   // the echo pedal's red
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
        const auto filter = std::make_pair (&self->filterSlider, &self->filterLabel);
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
                    case DistortionCircuit::filter:  return { gain, filter, level };
                    case DistortionCircuit::scooped: return { gain, tone, level };
                }
                break;
            case Model::fuzz:
                return { gain, level };
            case Model::boost:
                return { gain, level };   // the pedal's one knob, and an output volume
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
            case Model::tape:        return with (biasSlider, biasLabel);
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

        for (auto* slider : { &biasSlider, &coreSizeSlider, &characterSlider, &gainSlider, &toneSlider, &filterSlider,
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
        for (auto* b : buttons)
        {
            b->setColour (juce::TextButton::buttonOnColourId, colour);
            if (pale)
                b->setColour (juce::TextButton::textColourOnId, Curve::Colours::canvas);
            else
                b->removeColour (juce::TextButton::textColourOnId);
        }

        // The circuits, a level under the models: only names, the chosen one's on a tint of the
        // accent, so that the two rows don't read as one set of buttons
        for (const auto& row : circuitRows())
            for (auto* b : row)
            {
                b->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
                b->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.3f));
            }

        const bool isTape = model == Model::tape;
        for (auto* c : std::initializer_list<juce::Component*> { &biasSlider, &biasLabel, &speedLabel,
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
        for (auto* c : std::initializer_list<juce::Component*> { &gainSlider, &gainLabel, &toneSlider, &toneLabel, &filterSlider, &filterLabel, &bassSlider, &bassLabel,
                                                                 &midSlider, &midLabel, &trebleSlider, &trebleLabel, &contourSlider,
                                                                 &contourLabel, &levelSlider, &levelLabel })
            c->setVisible (false);
        for (auto [slider, label] : pedalKnobs())
        {
            slider->setVisible (true);
            label->setVisible (true);
        }

        const bool isFuzz = model == Model::fuzz, isBoost = model == Model::boost;
        const bool volume = isFuzz || isBoost || (model == Model::distortion && circuit != (int) DistortionCircuit::scooped);
        levelLabel.setText (volume ? "Volume" : "Level", juce::dontSendNotification);
        levelSlider.setTooltip (isBoost ? "Output level; 0 dB is the pedal's own" : "Output level; 0 dB keeps it matched");
        gainLabel.setText (isFuzz ? "Fuzz" : isBoost ? "Boost" : "Gain", juce::dontSendNotification);
        gainSlider.setTooltip (isBoost ? "Boost amount; raises the output level"
                               : ! isFuzz ? "Higher clips harder"
                               : circuit == (int) FuzzCircuit::twoStage ? "Higher is darker and fuller"
                                                                        : "Higher adds gain and fuzz");
        toneSlider.setTooltip (model == Model::distortion && circuit == (int) DistortionCircuit::scooped
                                   ? "Higher is brighter; mids are scooped in between"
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

        // Not "saturates more": an overdrive that passes the clean sound too can get cleaner
        driveSlider.setTooltip (isDrive() ? "How hard the signal hits the circuit, at a matched level"
                                          : "Higher saturates more, at a matched level");
        driveSlider.setVisible (true);
        driveLabel.setVisible (true);
        blendSlider.setVisible (true);
        blendLabel.setVisible (true);

        // The circuit's knobs differ in number and order: lay them out again, in the full layout
        // or the reduced one, whose size they set
        const int numLive = (int) liveKnobs().size();
        setBaseSizes (baseSizeFor (node.getKind()), {}, liveWideSize (numLive), liveNarrowSize (numLive));
        graph.setColour (colour);
        // Amber, or a pedal's yellow or orange, would turn the panel brown: charcoal, with the
        // accent left to what's lit
        const float hue = colour.getHue();
        const bool brown = model == Model::tube || (isDrive() && hue > 0.04f && hue < 0.17f);
        graph.setPanelTint (brown ? juce::Colour (0xff2e2f35) : juce::Colour());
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
                const auto in = "in (" + juce::String (juce::roundToInt (node.previewDb())) + " dBFS)";
                // Drive's level changes with the circuit and its knobs: on a fixed scale
                graph.setCycle ({ { cycle[1], "out", false }, { cycle[0], in, true } }, colour, {},
                                juce::String (juce::roundToInt (1000.0 * SaturationNode::previewCycles / node.previewHz())) + " ms",
                                isDrive() ? std::optional<int> (-18) : std::nullopt);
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
    juce::TextButton overdriveButtons[5], distortionButtons[4], fuzzButtons[2], boostButtons[4];
    juce::TextButton rangeButtons[3] { juce::TextButton ("Treble"), juce::TextButton ("Mid"), juce::TextButton ("Full") };
    juce::TextButton brightButton { "Bright" }, extraBoostButton { "+Boost" };
    juce::TextButton clipButtons[3] { juce::TextButton ("Compressed"), juce::TextButton ("Open"), juce::TextButton ("Asymmetric") };
    juce::TextButton modeButtons[2] { juce::TextButton ("Normal"), juce::TextButton ("Turbo") };
    juce::TextButton speedButtons[3] { juce::TextButton ("7.5"), juce::TextButton ("15"), juce::TextButton ("30") };
    juce::Slider biasSlider, coreSizeSlider, characterSlider, gainSlider, toneSlider, filterSlider, bassSlider, midSlider,
                 trebleSlider, contourSlider, levelSlider, driveSlider, blendSlider;
    juce::Label biasLabel, coreSizeLabel, characterLabel, gainLabel, toneLabel, filterLabel, bassLabel, midLabel, trebleLabel,
                contourLabel, levelLabel, driveLabel, blendLabel, speedLabel, clipLabel, modeLabel, rangeLabel;
    juce::TextButton oversamplingButtons[2] { juce::TextButton ("High"), juce::TextButton ("Low") };
    juce::Label oversamplingLabel;

    std::unique_ptr<InternalChoiceButtonsBinding> modelBinding;
    InternalSliderBinding biasBinding         { node.getBiasParameter(), biasSlider };
    InternalChoiceButtonsBinding speedBinding { node.getSpeedParameter(), { &speedButtons[0], &speedButtons[1], &speedButtons[2] }, 2 };
    InternalSliderBinding coreSizeBinding     { node.getCoreSizeParameter(), coreSizeSlider };
    InternalSliderBinding characterBinding    { node.getCharacterParameter(), characterSlider };
    InternalSliderBinding gainBinding         { node.getGainParameter(), gainSlider };
    InternalSliderBinding toneBinding         { node.getToneParameter(), toneSlider };
    InternalSliderBinding filterBinding       { node.getFilterParameter(), filterSlider };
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
    InternalChoiceButtonsBinding boostBinding { node.getBoostCircuitParameter(), { &boostButtons[0], &boostButtons[1], &boostButtons[2], &boostButtons[3] }, 9 };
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
            { "Classic Distortion", { { "model", "Distortion" }, { "distortionCircuit", "Rodent" }, { "gain", 60.0 }, { "filter", 55.0 } } },
            { "Heavy Distortion",   { { "model", "Distortion" }, { "distortionCircuit", "Shred" }, { "gain", 80.0 }, { "bass", 60.0 }, { "contour", 60.0 },
                                      { "treble", 60.0 } } },
            { "Vintage Fuzz",       { { "model", "Fuzz" }, { "fuzzCircuit", "Face" }, { "gain", 80.0 } } },
            { "Bass Fuzz Blend",    { { "model", "Fuzz" }, { "fuzzCircuit", "FY" }, { "gain", 80.0 }, { "blend", 60.0 } } },
            { "Treble Boost",       { { "model", "Boost" }, { "boostCircuit", "Treble" }, { "gain", 60.0 } } },
        };

    return {
        { "Subtle Tape",        { { "model", "Tape" }, { "drive", 2.0 } } },
        { "Pushed Tape",        { { "model", "Tape" }, { "drive", 10.0 } } },
        { "Mix Bus Tape",       { { "model", "Tape" }, { "speed", "30 ips" } } },
        { "Dark Tape",          { { "model", "Tape" }, { "speed", "7.5 ips" }, { "bias", 65.0 }, { "drive", 6.0 } } },
        { "Gritty Tape",        { { "model", "Tape" }, { "bias", 15.0 }, { "drive", 8.0 } } },
        { "Subtle Transformer", { { "model", "Transformer" }, { "coreSize", 70.0 }, { "drive", -3.0 } } },
        { "Pushed Transformer", { { "model", "Transformer" }, { "coreSize", 50.0 }, { "drive", 4.0 } } },
        { "Subtle Tube",        { { "model", "Tube" }, { "character", 30.0 }, { "drive", -6.0 } } },
        { "Pushed Tube",        { { "model", "Tube" }, { "character", 50.0 }, { "drive", 3.0 } } },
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
    // Rodent's own tone knob, darker as it goes up as on the pedal; it shared Tone, turned round
    filterParam = addPercent ("filter", "Filter", 50.0f, pedals);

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
    t.bias = biasParam->get() / 100.0;
    t.speed = juce::jlimit (0, 2, speedParam->getIndex());
    t.driveDb = drive;

    SaturationDsp::TransformerControls x;
    x.coreSize = coreSizeParam->get() / 100.0;
    x.driveDb = drive;

    SaturationDsp::Pedals::Knobs u;
    u.gain = characterParam->get() / 100.0;
    u.driveDb = drive;

    SaturationDsp::OverdriveControls o;
    o.variant = getOverdriveCircuit() == OverdriveCircuit::asymmetric ? 1 : 0;
    o.gain = gainParam->get() / 100.0;
    o.tone = toneParam->get() / 100.0;
    o.driveDb = drive;
    o.levelDb = levelParam->get();

    SaturationDsp::DistortionControls d;
    d.gain = o.gain;
    d.tone = 1.0 - filterParam->get() / 100.0;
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

    // The boosts: the switches each has (Range, or Bright and +Boost) as its clip
    std::array<SaturationDsp::Pedals::Knobs, 4> b { k, k, k, k };
    for (auto& boost : b)
        boost.clip = 0;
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
        }, previewRate, previewHz(), previewDb(), points, previewCycles);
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
    if (model == Model::tube)
        return &tube;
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
            case BoostCircuit::tube:   return &tubeBoost;
            case BoostCircuit::treble: break;
        }
        return &trebleBoost;
    }
    return nullptr;
}

template <int factor>
void SaturationNode::Models<factor>::setControls (const SaturationDsp::TapeControls& t, const SaturationDsp::TransformerControls& x,
                                                  const SaturationDsp::Pedals::Knobs& u, const SaturationDsp::OverdriveControls& o,
                                                  const SaturationDsp::DistortionControls& d, const SaturationDsp::Pedals::Knobs& k,
                                                  const std::array<SaturationDsp::Pedals::Knobs, 4>& boostKnobs) noexcept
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
        case Model::overdrive:   overdrive.prepare (sampleRate, channels); break;
        case Model::distortion:  distortion.prepare (sampleRate, channels); break;
        case Model::tape:        tape.prepare (sampleRate, channels); break;
        case Model::tube:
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
        case Model::overdrive:   overdrive.reset(); break;
        case Model::distortion:  distortion.reset(); break;
        case Model::tape:        tape.reset(); break;
        case Model::tube:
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
        case Model::overdrive:   overdrive.process (data, numChannels, numSamples); break;
        case Model::distortion:  distortion.process (data, numChannels, numSamples); break;
        case Model::tape:        tape.process (data, numChannels, numSamples); break;
        case Model::tube:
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
    modelSwitch.prepare (currentSampleRate);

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
    if (dryBuffer.getNumSamples() <= 0)
        return;

    updateControls();

    // A model, circuit or oversampling switched to starts afresh, after a short dip (the Turbo's
    // switch picks one of two circuits)
    const auto model = getModel();
    const int circuit = getCircuit (model);
    const bool turbo = turboFor (model, circuit), useLow = lowOversampling();

    // Switched back on: afresh
    if (! bypassParam->isOn() && bypassMix >= 1.0f)
        resetModel (runningModel, runningCircuit, runningTurbo, runningLow);

    modelSwitch.process (buffer, numChannels, bypassMix >= 1.0f,
                         [&] { return model != runningModel || circuit != runningCircuit || turbo != runningTurbo || useLow != runningLow; },
                         [&]
                         {
                             runningModel = model;
                             runningCircuit = circuit;
                             runningTurbo = turbo;
                             runningLow = useLow;
                             resetModel (model, circuit, turbo, useLow);
                         },
                         [&] (juce::AudioBuffer<float>& part, int) { processRunning (part, numChannels); });
}

void SaturationNode::processRunning (juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    const int numSamples = buffer.getNumSamples(), chunk = dryBuffer.getNumSamples();
    const bool bypassed = bypassParam->isOn();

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
        processModel (runningModel, runningCircuit, runningTurbo, runningLow, piece.getArrayOfWritePointers(), numChannels, length);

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
static const char* const boostCircuitIds[] = { "treble", "opAmp", "jfet", "tube" };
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
    xml.setAttribute ("bias", (double) biasParam->get());
    xml.setAttribute ("speed", speedParam->getIndex() == 0 ? "7.5" : speedParam->getIndex() == 2 ? "30" : "15");
    xml.setAttribute ("coreSize", (double) coreSizeParam->get());
    xml.setAttribute ("character", (double) characterParam->get());
    xml.setAttribute ("gain", (double) gainParam->get());
    xml.setAttribute ("tone", (double) toneParam->get());
    xml.setAttribute ("filter", (double) filterParam->get());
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
    xml.setAttribute ("boostVolume", true);   // Level is Boost's too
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
            biasParam->set ((float) xml->getDoubleAttribute ("bias", 50.0));
            const auto speed = xml->getStringAttribute ("speed", "15");
            speedParam->set (speed == "7.5" ? 0.0f : speed == "30" ? 2.0f : 1.0f);
            coreSizeParam->set ((float) xml->getDoubleAttribute ("coreSize", 50.0));
            characterParam->set ((float) xml->getDoubleAttribute ("character", 50.0));
            gainParam->set ((float) xml->getDoubleAttribute ("gain", 50.0));
            toneParam->set ((float) xml->getDoubleAttribute ("tone", 50.0));
            // Before Filter, Rodent used Tone, the other way round
            filterParam->set ((float) xml->getDoubleAttribute ("filter", 100.0 - xml->getDoubleAttribute ("tone", 50.0)));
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
            // Before Boost had a Volume, it ignored the level another model had been left at
            const bool levelUnused = model == (int) Model::boost && ! xml->getBoolAttribute ("boostVolume", false);
            levelParam->set (levelUnused ? 0.0f : (float) xml->getDoubleAttribute ("level", 0.0));
            blendParam->set ((float) xml->getDoubleAttribute ("blend", 100.0));   // before Blend: the model alone
            oversamplingParam->set (xml->getStringAttribute ("oversampling", "high") == "low" ? 1.0f : 0.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
    }
}
