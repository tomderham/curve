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

#include "EnvelopeFilterNode.h"
#include "MeterBallistics.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"

using EnvelopeFilterDsp::Source;

//==============================================================================
namespace
{
    juce::String timeText (float seconds)
    {
        if (seconds < 1.0f)
            return juce::String (juce::roundToInt (seconds * 1000.0f)) + " ms";
        return juce::String (seconds, 2) + " s";
    }

    juce::String hzText (double hz)
    {
        if (hz >= 1000.0)
            return juce::String (hz / 1000.0, hz >= 10000.0 ? 1 : 2) + " kHz";
        return juce::String (hz, hz < 10.0 ? 2 : (hz < 100.0 ? 1 : 0)) + " Hz";
    }

    /** Reads typed text in Hz, or kHz with a k. */
    float hzFromText (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        const double v = t.getDoubleValue();
        return (float) (t.contains ("k") ? v * 1000.0 : v);
    }

    float secondsFromText (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        const double v = t.getDoubleValue();
        return (float) (t.endsWith ("ms") ? v / 1000.0 : v);
    }

    std::unique_ptr<InternalParameter> makePercent (const juce::String& id, const juce::String& name, float defaultPercent)
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        options.textToValue = [] (const juce::String& text) { return juce::jlimit (0.0f, 100.0f, text.trim().getFloatValue()); };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    /** 0-100%, shown through a law in seconds (the trigger's Attack and Decay). */
    std::unique_ptr<InternalParameter> makePercentAsTime (const juce::String& id, const juce::String& name, float defaultPercent, double (*secondsAt) (double))
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [secondsAt] (float v) { return timeText ((float) secondsAt (v / 100.0)); };
        options.textToValue = [secondsAt] (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.endsWithChar ('%'))
                return juce::jlimit (0.0f, 100.0f, t.getFloatValue());
            const double wanted = secondsFromText (t);
            double low = 0.0, high = 1.0;
            for (int i = 0; i < 40; ++i)
            {
                const double mid = 0.5 * (low + high);
                (secondsAt (mid) < wanted ? low : high) = mid;
            }
            return (float) (50.0 * (low + high));
        };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent, options);
    }

    std::unique_ptr<InternalParameter> makeSeconds (const juce::String& id, const juce::String& name, float maxSeconds, float centre, float defaultSeconds)
    {
        InternalParameter::Options options;
        options.label = "s";
        options.valueToText = [] (float v) { return timeText (v); };
        options.textToValue = [] (const juce::String& text) { return secondsFromText (text); };
        juce::NormalisableRange<float> range (0.0f, maxSeconds, 0.001f);
        range.setSkewForCentre (centre);
        return std::make_unique<InternalParameter> (id, name, range, defaultSeconds, options);
    }

    std::unique_ptr<InternalParameter> makeHz (const juce::String& id, const juce::String& name, float low, float high, float defaultHz)
    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return hzText (v); };
        options.textToValue = [] (const juce::String& text) { return hzFromText (text); };
        juce::NormalisableRange<float> range (low, high, 0.0f);
        range.setSkewForCentre (std::sqrt (low * high));
        return std::make_unique<InternalParameter> (id, name, range, defaultHz, options);
    }

    std::unique_ptr<InternalParameter> makeDb (const juce::String& id, const juce::String& name, float low, float high, float defaultDb)
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
        return std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> (low, high, 0.1f), defaultDb, options);
    }
}

//==============================================================================
class EnvelopeFilterEditor final : public Curve::ScalingEditor,
                                   private juce::Timer
{
public:
    explicit EnvelopeFilterEditor (EnvelopeFilterNode& owner)
        : ScalingEditor (owner, baseSizeFor (owner.getModel()).x, baseSizeFor (owner.getModel()).y, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Envelope Filter", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        // Models and sources
        makeGroup (modelGroup, "model", "", { "Optical", "Synth", "Trigger", "Wah" }, 1,
                                { "A light-dependent resistor, lit by your playing, tuning a resonant peak. Modeled on the circuit of a classic envelope filter pedal",
                                  "Your playing's envelope, or a gate, sweeping a 24 dB/oct low-pass that can self-oscillate, with a VCA and an LFO. Styled on a classic 1990s studio envelope filter",
                                  "Each note fires a sweep, with its own attack and decay, through an optical high-pass, band-pass or low-pass. Styled on a classic 1990s triggered filter pedal",
                                  "An inductor wah, played with Position. Modeled on the circuit of a classic wah pedal" });
        makeGroup (sourceGroup, "source", "Source", { "Envelope", "Pedal", "LFO" }, 2,
                                 { "Your playing moves the filter",
                                   "Position moves the filter: map an expression pedal to it with MIDI Learn",
                                   "The LFO moves the filter" });

        // The models' knobs
        addKnob ("opticalLevel", "Level", "How hard you need to play to move the filter: turn it up until soft notes barely move it and hard ones open it fully");
        addKnob ("opticalInput", "Input", "How hot your signal is into the pedal's circuit. Through an interface a guitar is often far quieter than a pickup into a pedal: turn this up until Level has room either way. The output level stays the same");
        addKnob ("opticalRange", "Range", "Where the sweep starts: the LED's resting brightness, from dark to dimly lit");

        addKnob ("synthSensitivity", "Sensitivity", "How hard your playing drives the envelope follower; in Gate mode, how loud it must be to open the gate");
        addKnob ("synthAttack", "Attack", "How slowly the envelope may rise: up to 2 s from nothing to full. At 0 it follows your playing");
        addKnob ("synthRelease", "Release", "How slowly the envelope may fall: up to 5 s from full to nothing. At 0 it follows your playing");
        addKnob ("synthSweep", "Env Sweep", "How far, and which way, the envelope moves the cutoff: up to 10 octaves up or down");
        addKnob ("synthCutoff", "Cut Off", "The low-pass filter's cutoff with no envelope");
        addKnob ("synthResonance", "Resonance", "Fatter at low settings, a vocal twang higher up, and near the top the filter oscillates by itself at its cutoff");

        addKnob ("triggerSensitivity", "Sensitivity", "How loud a note must be to fire the sweep");
        addKnob ("triggerAttack", "Attack", "How fast the sweep rises while the note holds the trigger. Too slow with a short Decay, and the sweep barely moves");
        addKnob ("triggerDecay", "Decay", "How fast the sweep falls back: short for a growl, long to sweep slowly through the harmonics");
        addKnob ("triggerIntensity", "Intensity", "How far the sweep moves the filter; with the trigger Off, where the filter sits");
        addKnob ("triggerColor", "Color", "Resonance, up to just short of oscillation");
        addKnob ("triggerBlend", "Blend", "From the dry sound to all filtered. In between, the filter's phase against the dry sound makes its own sweet spots");

        addKnob ("wahSensitivity", "Sensitivity", "How hard your playing drives the envelope follower");
        addKnob ("wahAttack", "Attack", "How slowly the envelope may open the wah");
        addKnob ("wahRelease", "Release", "How slowly the envelope may close the wah");

        addKnob ("position", "Position", "The pedal: heel down at 0%, toe down at 100%. Map an expression pedal to it with MIDI Learn");
        addKnob ("lfoRate", "Rate", "LFO speed, from 0.1 to 100 times a second");
        addKnob ("lfoDepth", "Depth", "How far the LFO moves the filter");
        addKnob ("synthLfoDepth", "LFO Depth", "How far the LFO moves the filter, the level or both. At 0 the LFO is off");

        lfoWaveBox.addItemList ({ "Triangle", "Square", "Ramp Up", "Ramp Down" }, 1);
        lfoWaveBox.setTooltip ("The LFO's shape");
        content.addChildComponent (lfoWaveBox);
        lfoWaveBinding = std::make_unique<InternalComboBoxBinding> (node.parameter ("lfoWave"), lfoWaveBox);

        makeGroup (lfoTargetGroup, "lfoTarget", "LFO to", { "VCA", "Both", "VCF" }, 3,
                                    { "The LFO moves the level", "The LFO moves the level and the filter", "The LFO moves the filter" });

        addToggle ("synthGate", "Gate", "The follower becomes a gate: full on above Sensitivity's threshold, off below it, shaped by Attack and Release");
        addToggle ("synthVca", "VCA", "The envelope sets the level too: quiet notes quieter, and silence between notes, like a noise gate");
        addToggle ("synthKey", "Key Input", "The follower hears the node's Key input instead of its main input: connect another source to the Key pins");
        addToggle ("synthLinked", "Linked", "One envelope for every channel, from their mix. Off, each channel follows itself");
        addToggle ("lfoInverted", "Stereo Inverted", "The right channel gets the LFO upside down, for stereo sweeps and auto-panning");

        makeGroup (triggerRangeGroup, "triggerRange", "Range", { "1", "2", "3", "4" }, 4,
                                       { "Lowest range", "Second range, an octave up", "Third range", "Highest range" });
        makeGroup (triggerFilterGroup, "triggerFilter", "Filter", { "HP", "BP", "LP" }, 5,
                                        { "High-pass, 12 dB/oct", "Band-pass, 6 dB/oct each side", "Low-pass, 12 dB/oct" });
        makeGroup (triggerModeGroup, "triggerMode", "Trigger", juce::StringArray { "Off", "Full", juce::String::fromUTF8 ("\xc2\xbd") }, 6,
                                      { "No trigger: a fixed filter, set by Intensity", "Every note can fire the sweep",
                                        "The trigger ignores the bass below 150 Hz, so high notes fire it more readily" });
        makeGroup (triggerDirectionGroup, "triggerDirection", "Sweep", { "Up", "Down" }, 7,
                                           { "The sweep moves the filter up", "The sweep moves the filter down" });
        makeGroup (triggerSupplyGroup, "triggerSupply", "Supply", { "9 V", "12 V" }, 8,
                                        { "9 volts: clips sooner, especially at high Color", "12 volts: more headroom, less distortion" });

        readout.setFont (juce::FontOptions (10.0f));
        readout.setJustificationType (juce::Justification::centredRight);
        readout.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        readout.setBorderSize ({});
        readout.setTooltip ("The filter's frequency now");
        content.addAndMakeVisible (readout);

        content.addAndMakeVisible (graph);
        graph.toBack();

        // The hardware's knobs as on its pedal or studio unit; Curve's own keep Curve's
        for (const auto* id : { "opticalLevel", "opticalRange", "triggerSensitivity", "triggerAttack", "triggerDecay",
                                "triggerIntensity", "triggerColor", "triggerBlend" })
            knobs[id]->slider.setLookAndFeel (&pedalLook);
        for (const auto* id : { "synthSensitivity", "synthAttack", "synthRelease", "synthSweep", "synthCutoff", "synthResonance", "synthLfoDepth" })
            knobs[id]->slider.setLookAndFeel (&studioLook);

        content.addChildComponent (triggerLed);
        triggerLed.setTooltip ("Lights while the trigger (or gate) is open");

        for (auto* binding : { modelGroup.binding.get(), sourceGroup.binding.get() })
            binding->onParameterChanged = [this] { showModel(); };
        toggles["synthGate"]->binding->onParameterChanged = [this] { showModel(); };

        showModel();
        setSwitchingSizes (fullSwitchingSize (baseSizeFor (EnvelopeFilterNode::Model::synth), baseSizeFor (EnvelopeFilterNode::Model::wah)),
                           liveWideSize (4), liveNarrowSize (4));   // the most knobs a model has
        openAtBaseSize();
        startTimerHz (MeterBallistics::refreshHz);   // its reading of the filter follows the playing, as a meter does
    }

    ~EnvelopeFilterEditor() override
    {
        stopTimer();
        for (auto& [id, k] : knobs)
            k->slider.setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    /** Each model has its own layout. The hardware's panel holds the models' tabs, the picture
        and the hardware's controls; Curve's own (Source and what goes with it, Optical's Input)
        are below it. Synth, the widest, also has a narrow layout for tall windows. */
    void layoutContent() override
    {
        if (isReduced())
        {
            std::vector<LiveColumn> columns;
            for (const auto* id : liveKnobs())
                columns.push_back ({ { knobs[id]->slider, knobs[id]->label } });
            layoutLiveControls (columns);
            return;
        }

        using Model = EnvelopeFilterNode::Model;
        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);
        placeGroup (modelGroup, width / 2 - 160, 46, 320, 22);

        int panelBottom = 0;
        switch (node.getModel())
        {
            case Model::synth:   panelBottom = layoutSynth (width); break;
            case Model::trigger: panelBottom = layoutTrigger (width); break;
            case Model::optical: panelBottom = layoutOptical (width); break;
            case Model::wah:     panelBottom = layoutWah (width); break;
        }

        graph.setBounds (content.getLocalBounds());
        graph.setAreas ({ 6, 38, width - 12, panelBottom - 38 }, { 14, 76, width - 28, 58 });

        // The filter now, and the trigger's light, over the plot
        auto readoutArea = graph.getPlotArea().removeFromTop (12).removeFromRight (120);
        readout.setBounds (readoutArea);
        const int textWidth = juce::GlyphArrangement::getStringWidthInt (readout.getFont(), readout.getText());
        triggerLed.setBounds (readoutArea.getRight() - textWidth - 14, readoutArea.getY() + 1, 10, 10);
    }

private:
    static constexpr int slotWidth = 100, sourceSlotWidth = 80, knobsTop = 138;

    /** Each model's base size, and Synth's narrow one. */
    static juce::Point<int> baseSizeFor (EnvelopeFilterNode::Model model)
    {
        switch (model)
        {
            case EnvelopeFilterNode::Model::synth:   return { 620, 484 };
            case EnvelopeFilterNode::Model::trigger: return { 520, 410 };
            case EnvelopeFilterNode::Model::optical: return { 480, 366 };
            case EnvelopeFilterNode::Model::wah:     break;
        }
        return { 420, 272 };
    }
    static juce::Point<int> narrowSizeFor (EnvelopeFilterNode::Model model)
    {
        return model == EnvelopeFilterNode::Model::synth ? juce::Point<int> { 420, 640 } : juce::Point<int>();
    }

    void placeRow (std::initializer_list<const char*> ids, int left, int top, int perRow, int slot = slotWidth)
    {
        int i = 0;
        for (const auto* id : ids)
        {
            placeKnob (id, left + (i % perRow) * slot, top + (i / perRow) * 106, slot, 80);
            ++i;
        }
    }

    void sourceKnob (const char* id, int slot, int top) { placeKnob (id, 10 + slot * sourceSlotWidth, top, sourceSlotWidth, 72); }

    /** Below the panel: Source, then a row of Curve's knobs (Optical's Input first, if given)
        with the source's: Position, or the LFO's Rate, Depth and shape; the footswitch at the
        right. Returns the panel's bottom. */
    int layoutSource (int width, int panelBottom, const char* firstKnob = nullptr)
    {
        const int top = panelBottom + 8;
        sourceLabel().setBounds (10, top, 50, 20);
        placeGroup (sourceGroup, 60, top, 210, 20);

        const int knobTop = top + 26;
        int slot = 0;
        if (firstKnob != nullptr)
            sourceKnob (firstKnob, slot++, knobTop);
        sourceKnob ("position", slot, knobTop);
        if (node.getModel() == EnvelopeFilterNode::Model::wah)
        {
            sourceKnob ("wahSensitivity", slot, knobTop);
            sourceKnob ("wahAttack", slot + 1, knobTop);
            sourceKnob ("wahRelease", slot + 2, knobTop);
        }
        if (node.getModel() != EnvelopeFilterNode::Model::synth)
        {
            sourceKnob ("lfoRate", slot, knobTop);
            sourceKnob ("lfoDepth", slot + 1, knobTop);
            lfoWaveBox.setBounds (10 + (slot + 2) * sourceSlotWidth + 6, knobTop + 34, 110, 22);
        }
        bypassArea = { width - 10 - slotWidth, top, slotWidth, 112 };
        return panelBottom;
    }

    /** Optical: Level and Range on the panel; Input, Curve's, below. */
    int layoutOptical (int width)
    {
        placeRow ({ "opticalLevel", "opticalRange" }, width / 2 - slotWidth, knobsTop, 2);
        return layoutSource (width, 238, "opticalInput");
    }

    /** Wah: the panel has no knobs, its treadle being Position (or the envelope, or the LFO). */
    int layoutWah (int width)
    {
        return layoutSource (width, 142);
    }

    /** Trigger: six knobs, then its five switches. */
    int layoutTrigger (int width)
    {
        placeRow ({ "triggerSensitivity", "triggerAttack", "triggerDecay", "triggerIntensity", "triggerColor", "triggerBlend" }, 10, knobsTop, 6, 83);

        const int groupsTop = 240;
        int x = 10;
        for (auto* g : { &triggerRangeGroup, &triggerFilterGroup, &triggerModeGroup, &triggerDirectionGroup, &triggerSupplyGroup })
        {
            g->caption.setBounds (x, groupsTop, slotWidth - 4, 16);
            placeGroup (*g, x, groupsTop + 16, slotWidth - 4, 20);
            x += slotWidth;
        }
        return layoutSource (width, 284);
    }

    /** Synth. Wide, its six knobs in a row, then the LFO's knobs and column and the switches.
        Narrow, its knobs take two rows of four, then the LFO, then the switches two by two. */
    int layoutSynth (int width)
    {
        const bool narrow = isNarrow();
        placeRow ({ "synthSensitivity", "synthAttack", "synthRelease", "synthSweep", "synthCutoff", "synthResonance" }, 10, knobsTop, narrow ? 4 : 6);

        const int lfoTop = knobsTop + (narrow ? 2 : 1) * 106 - 2;
        sourceKnob ("lfoRate", 0, lfoTop);
        sourceKnob ("synthLfoDepth", 1, lfoTop);

        // The LFO's column: its shape, where it goes and the stereo switch
        const int columnA = 10 + 2 * sourceSlotWidth + 6, columnAWidth = 140;
        lfoWaveBox.setBounds (columnA, lfoTop + 16, columnAWidth, 22);
        lfoTargetGroup.caption.setBounds (columnA, lfoTop + 42, columnAWidth, 16);
        placeGroup (lfoTargetGroup, columnA, lfoTop + 58, columnAWidth, 20);
        toggles["lfoInverted"]->button.setBounds (columnA, lfoTop + 88, columnAWidth, 20);

        int panelBottom;
        if (narrow)
        {
            const int top = lfoTop + 114;
            int i = 0;
            for (const auto* id : { "synthGate", "synthVca", "synthKey", "synthLinked" })
            {
                toggles[id]->button.setBounds (14 + (i % 2) * 200, top + (i / 2) * 26, 190, 20);
                ++i;
            }
            panelBottom = top + 54;
        }
        else
        {
            const int columnB = columnA + columnAWidth + 12;
            int y = lfoTop + 6;
            for (const auto* id : { "synthGate", "synthVca", "synthKey", "synthLinked" })
            {
                toggles[id]->button.setBounds (columnB, y, 140, 20);
                y += 26;
            }
            panelBottom = lfoTop + 116;
        }
        return layoutSource (width, panelBottom);
    }

    juce::Rectangle<int> bypassArea;

    juce::Rectangle<int> getBypassArea() const override { return bypassArea; }

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<InternalSliderBinding> binding;
    };

    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<InternalButtonBinding> binding;
    };

    struct Group
    {
        juce::Label caption;
        juce::OwnedArray<juce::TextButton> buttons;
        std::unique_ptr<InternalChoiceButtonsBinding> binding;
    };

    void addKnob (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto k = std::make_unique<Knob>();
        auto& parameter = node.parameter (id);
        k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
        k->slider.setTooltip (tooltip);
        k->binding = std::make_unique<InternalSliderBinding> (parameter, k->slider);
        k->slider.setDoubleClickReturnValue (true, parameter.getRange().convertFrom0to1 (parameter.getDefaultValue()));
        content.addChildComponent (k->slider);

        k->label.setText (name, juce::dontSendNotification);
        k->label.setFont (juce::FontOptions (11.0f));
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (k->label);
        knobs[id] = std::move (k);
    }

    void addToggle (const juce::String& id, const juce::String& name, const juce::String& tooltip)
    {
        auto t = std::make_unique<Toggle>();
        t->button.setButtonText (name);
        t->button.setTooltip (tooltip);
        t->binding = std::make_unique<InternalButtonBinding> (node.parameter (id), t->button);
        content.addChildComponent (t->button);
        toggles[id] = std::move (t);
    }

    void makeGroup (Group& g, const juce::String& id, const juce::String& caption, const juce::StringArray& names, int radioGroup, const juce::StringArray& tips)
    {
        g.caption.setText (caption, juce::dontSendNotification);
        g.caption.setFont (juce::FontOptions (11.0f));
        g.caption.setJustificationType (juce::Justification::centred);
        g.caption.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addChildComponent (g.caption);

        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = g.buttons.add (new juce::TextButton (names[i]));
            int edges = 0;
            if (i > 0)                 edges |= juce::Button::ConnectedOnLeft;
            if (i < names.size() - 1)  edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->setTooltip (tips[i]);
            content.addChildComponent (b);
        }

        auto& p = node.parameter (id);
        auto& b = g.buttons;
        switch (b.size())
        {
            case 2:  g.binding = std::make_unique<InternalChoiceButtonsBinding> (p, std::initializer_list<juce::Button*> { b[0], b[1] }, radioGroup); break;
            case 3:  g.binding = std::make_unique<InternalChoiceButtonsBinding> (p, std::initializer_list<juce::Button*> { b[0], b[1], b[2] }, radioGroup); break;
            default: g.binding = std::make_unique<InternalChoiceButtonsBinding> (p, std::initializer_list<juce::Button*> { b[0], b[1], b[2], b[3] }, radioGroup); break;
        }
    }

    juce::Label& sourceLabel() { return sourceGroup.caption; }

    static void placeGroup (Group& g, int x, int y, int width, int height)
    {
        const int each = width / juce::jmax (1, g.buttons.size());
        for (int i = 0; i < g.buttons.size(); ++i)
            g.buttons[i]->setBounds (x + i * each, y, each, height);
    }

    void placeKnob (const juce::String& id, int x, int y, int width, int sliderHeight)
    {
        auto& k = *knobs[id];
        k.label.setBounds (x, y, width, 16);
        k.slider.setBounds (x + 2, y + 16, width - 4, sliderHeight);
    }

    static void showGroup (Group& g, bool visible)
    {
        g.caption.setVisible (visible && g.caption.getText().isNotEmpty());
        for (auto* b : g.buttons)
            b->setVisible (visible);
    }

    /** Each model takes a color from what it's modeled on. */
    static juce::Colour modelColour (EnvelopeFilterNode::Model model)
    {
        switch (model)
        {
            case EnvelopeFilterNode::Model::optical: return juce::Colour (0xff5cc35a);   // bright green
            case EnvelopeFilterNode::Model::synth:   return juce::Colour (0xff7d9cc4);   // brushed blue-gray
            case EnvelopeFilterNode::Model::trigger: return juce::Colour (0xffc8693e);   // a warm brown-orange
            case EnvelopeFilterNode::Model::wah:     return juce::Colour (0xffd24a4a);   // red on black
        }
        return Curve::Colours::accent;
    }

    static juce::String modelName (EnvelopeFilterNode::Model model)
    {
        switch (model)
        {
            case EnvelopeFilterNode::Model::optical: return "Optical Envelope Filter";
            case EnvelopeFilterNode::Model::synth:   return "Synth Envelope Filter";
            case EnvelopeFilterNode::Model::trigger: return "Trigger Envelope Filter";
            case EnvelopeFilterNode::Model::wah:     return "Wah";
        }
        return {};
    }

    /** The reduced layout's knobs: the model's main ones while it follows the playing, otherwise
        what moves the filter. */
    std::vector<const char*> liveKnobs() const
    {
        using Model = EnvelopeFilterNode::Model;
        const auto model = node.getModel();

        switch (node.getSource())
        {
            case Source::pedal:    return { "position" };
            case Source::lfo:      return { "lfoRate", model == Model::synth ? "synthLfoDepth" : "lfoDepth" };
            case Source::envelope: break;
        }

        switch (model)
        {
            case Model::optical: return { "opticalLevel", "opticalRange" };
            case Model::synth:   return { "synthSensitivity", "synthCutoff", "synthResonance" };
            case Model::trigger: return { "triggerSensitivity", "triggerDecay", "triggerIntensity", "triggerColor" };
            case Model::wah:     break;
        }
        return { "wahSensitivity" };
    }

    void showModel()
    {
        using Model = EnvelopeFilterNode::Model;
        const auto model = node.getModel();
        const auto source = node.getSource();
        const auto colour = modelColour (model);
        setAccent (colour);
        setCompactName (modelName (model).replace ("Envelope Filter", "Filter"));
        const int numLive = (int) liveKnobs().size();
        setBaseSizes (baseSizeFor (model), narrowSizeFor (model), liveWideSize (numLive), liveNarrowSize (numLive));

        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            k->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto& [id, t] : toggles)
            t->button.setColour (juce::ToggleButton::tickColourId, colour);
        for (auto* g : { &modelGroup, &sourceGroup, &lfoTargetGroup, &triggerRangeGroup, &triggerFilterGroup,
                         &triggerModeGroup, &triggerDirectionGroup, &triggerSupplyGroup })
            for (auto* b : g->buttons)
                b->setColour (juce::TextButton::buttonOnColourId, colour);

        const bool optical = model == Model::optical, synth = model == Model::synth;
        const bool triggerModel = model == Model::trigger, wah = model == Model::wah;
        const bool envelope = source == Source::envelope, pedal = source == Source::pedal, lfo = source == Source::lfo;

        const auto show = [this] (bool visible, std::initializer_list<const char*> ids)
        {
            for (const auto* id : ids)
            {
                knobs[id]->slider.setVisible (visible);
                knobs[id]->label.setVisible (visible);
            }
        };
        show (optical, { "opticalInput", "opticalLevel", "opticalRange" });
        show (synth, { "synthSensitivity", "synthAttack", "synthRelease", "synthSweep", "synthCutoff", "synthResonance" });
        show (triggerModel, { "triggerSensitivity", "triggerAttack", "triggerDecay", "triggerIntensity", "triggerColor", "triggerBlend" });
        show (wah && envelope, { "wahSensitivity", "wahAttack", "wahRelease" });
        show (pedal, { "position" });
        show (lfo || synth, { "lfoRate" });
        show (lfo && ! synth, { "lfoDepth" });
        show (synth, { "synthLfoDepth" });
        lfoWaveBox.setVisible (lfo || synth);
        showGroup (lfoTargetGroup, synth);
        for (const auto* id : { "synthGate", "synthVca", "synthKey", "synthLinked", "lfoInverted" })
            toggles[id]->button.setVisible (synth);

        for (auto* g : { &triggerRangeGroup, &triggerFilterGroup, &triggerModeGroup, &triggerDirectionGroup, &triggerSupplyGroup })
            showGroup (*g, triggerModel);

        showGroup (modelGroup, true);
        showGroup (sourceGroup, true);
        triggerLed.setVisible (triggerModel || (synth && node.parameter ("synthGate").isOn()));
        triggerLed.colour = colour;

        // The LFO's Rate is the Synth's own; for the others it's Curve's
        knobs["lfoRate"]->slider.setLookAndFeel (synth ? &studioLook : nullptr);

        layoutContent();   // Position and the LFO's knobs move with the model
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

    /** The filter over time, worked out on the worker: the whole model playing two picked notes. */
    void requestPicture()
    {
        using Model = EnvelopeFilterNode::Model;
        shownKey = pictureKey();
        const auto model = node.getModel();
        const auto source = node.getSource();
        juce::String caption;
        std::vector<double> marks;
        if (source == Source::pedal)
            caption = model == Model::wah ? "The wah's peak, set by Position (the treadle)" : "The filter, set by Position";
        else if (source == Source::lfo)
            caption = "The filter, moved by the LFO";
        else if (model == Model::trigger && node.parameter ("triggerMode").getIndex() == 0)
            caption = "The filter, set by Intensity (the trigger is off)";
        else
        {
            caption = "The filter as two notes are picked, the second 12 dB softer";
            marks.assign (PreviewNotes::onsets.begin(), PreviewNotes::onsets.end());
        }
        if (model == Model::synth && source != Source::lfo && node.parameter ("synthLfoDepth").get() > 0.0f && node.parameter ("lfoTarget").getIndex() != 0)
            caption << ", and the LFO";

        worker.request ([this, model, caption, marks]
        {
            auto worked = node.previewFilterHz (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, model, caption, marks, hz = std::move (worked)]
            {
                // The range shown: what it covers, at least an octave and a half
                double low = 1.0e9, high = 0.0;
                for (auto v : hz)
                {
                    low = std::min (low, v);
                    high = std::max (high, v);
                }
                if (hz.empty() || low <= 0.0)
                    return;
                const double centre = std::sqrt (low * high), minimum = std::pow (2.0, 1.5);
                if (high / low < minimum)
                {
                    low = centre / std::sqrt (minimum);
                    high = centre * std::sqrt (minimum);
                }
                graph.setTrace (std::move (hz), { low, high }, Curve::Faceplate::GraphPanel::Scale::hertz(), modelColour (model), caption, marks);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();

        const double hz = node.getFilterHz();
        const auto text = hz > 0.0 ? "Now " + hzText (hz) : juce::String();   // nothing to show before it's prepared
        if (readout.getText() != text)
        {
            readout.setText (text, juce::dontSendNotification);
            const int textWidth = juce::GlyphArrangement::getStringWidthInt (readout.getFont(), text);
            triggerLed.setTopLeftPosition (readout.getRight() - textWidth - 14, triggerLed.getY());
        }

        if (triggerLed.lit != node.isTriggered())
        {
            triggerLed.lit = node.isTriggered();
            triggerLed.repaint();
        }
    }

    struct Led final : public juce::Component,
                       public juce::SettableTooltipClient
    {
        bool lit = false;
        juce::Colour colour = Curve::Colours::accent;

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (lit ? colour : colour.withAlpha (0.18f));
            g.fillEllipse (r);
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.drawEllipse (r, 1.0f);
        }
    };

    EnvelopeFilterNode& node;
    // Before the sliders, so they outlive them
    Curve::Faceplate::KnobLook pedalLook { Curve::Faceplate::KnobLook::Kind::pedal }, studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    juce::Label titleLabel, readout;
    Led triggerLed;
    std::map<juce::String, std::unique_ptr<Knob>> knobs;
    std::map<juce::String, std::unique_ptr<Toggle>> toggles;
    Group modelGroup, sourceGroup, lfoTargetGroup;
    Group triggerRangeGroup, triggerFilterGroup, triggerModeGroup, triggerDirectionGroup, triggerSupplyGroup;
    juce::ComboBox lfoWaveBox;
    std::unique_ptr<InternalComboBoxBinding> lfoWaveBinding;
    InternalButtonBinding bypassBinding { node.parameter ("bypass"), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

//==============================================================================
//==============================================================================
// The factory presets, after Default. Controls not named are at their default.
std::vector<Curve::EffectPresets::Preset> EnvelopeFilterNode::makeFactoryPresets()
{
    return {
        { "Funky Quack",       { { "model", "Optical" }, { "opticalLevel", 60.0 }, { "opticalRange", 40.0 } } },
        { "Deep Sweep",        { { "model", "Optical" }, { "opticalLevel", 70.0 }, { "opticalRange", 15.0 } } },
        { "Synth Bass Filter", { { "model", "Synth" }, { "synthSensitivity", 36.0 }, { "synthCutoff", 120.0 }, { "synthSweep", 5.0 },
                                 { "synthResonance", 50.0 }, { "synthRelease", 0.3 } } },
        { "Downward Sweep",    { { "model", "Synth" }, { "synthSweep", -5.0 }, { "synthCutoff", 4000.0 }, { "synthResonance", 45.0 } } },
        { "Gated Synth",       { { "model", "Synth" }, { "synthGate", true }, { "synthVca", true }, { "synthCutoff", 300.0 }, { "synthSweep", 4.0 },
                                 { "synthResonance", 40.0 }, { "synthAttack", 0.01 }, { "synthRelease", 0.2 } } },
        { "Slow Filter Sweep", { { "model", "Synth" }, { "synthSweep", 0.0 }, { "synthCutoff", 400.0 }, { "synthResonance", 50.0 },
                                 { "synthLfoDepth", 70.0 }, { "lfoRate", 0.25 }, { "lfoTarget", "VCF" } } },
        { "Trigger Growl",     { { "model", "Trigger" }, { "triggerIntensity", 80.0 }, { "triggerDecay", 30.0 }, { "triggerColor", 60.0 } } },
        { "Trigger Band-Pass", { { "model", "Trigger" }, { "triggerFilter", "Band-Pass" }, { "triggerIntensity", 75.0 }, { "triggerColor", 70.0 } } },
        { "Auto-Wah",          { { "model", "Wah" }, { "wahSensitivity", 30.0 }, { "wahRelease", 0.2 } } },
        { "LFO Wah",           { { "model", "Wah" }, { "source", "LFO" }, { "lfoRate", 2.0 }, { "lfoDepth", 70.0 } } },
    };
}

EnvelopeFilterNode::EnvelopeFilterNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                           .withInput ("Key", juce::AudioChannelSet::stereo(), true))
{
    using EnvelopeFilterDsp::Trigger;

    modelParam = add (InternalParameter::makeChoice ("model", "Model", { "Optical", "Synth", "Trigger", "Wah" }, 0));
    sourceParam = add (InternalParameter::makeChoice ("source", "Source", { "Envelope", "Pedal", "LFO" }, 0));
    params.position = add (makePercent ("position", "Position", 50.0f));

    params.opticalInput = add (makeDb ("opticalInput", "Optical Input", -12.0f, 36.0f, 12.0f));
    params.opticalLevel = add (makePercent ("opticalLevel", "Optical Level", 50.0f));
    params.opticalRange = add (makePercent ("opticalRange", "Optical Range", 50.0f));

    params.synthSensitivity = add (makeDb ("synthSensitivity", "Synth Sensitivity", -12.0f, 60.0f, 30.0f));
    params.synthAttack = add (makeSeconds ("synthAttack", "Synth Attack", 2.0f, 0.2f, 0.0f));
    params.synthRelease = add (makeSeconds ("synthRelease", "Synth Release", 5.0f, 0.5f, 0.3f));
    {
        InternalParameter::Options options;
        options.label = "oct";
        options.valueToText = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " oct"; };
        params.synthSweep = add (std::make_unique<InternalParameter> ("synthSweep", "Synth Env Sweep", juce::NormalisableRange<float> (-10.0f, 10.0f, 0.1f), 4.0f, options));
    }
    params.synthCutoff = add (makeHz ("synthCutoff", "Synth Cut Off", 20.0f, 20000.0f, 200.0f));
    params.synthResonance = add (makePercent ("synthResonance", "Synth Resonance", 30.0f));
    params.synthGate = add (InternalParameter::makeBool ("synthGate", "Synth Gate", false));
    params.synthVca = add (InternalParameter::makeBool ("synthVca", "Synth VCA", false));
    params.synthKey = add (InternalParameter::makeBool ("synthKey", "Synth Key Input", false));
    params.synthLinked = add (InternalParameter::makeBool ("synthLinked", "Synth Linked", false));

    params.lfoRate = add (makeHz ("lfoRate", "LFO Rate", (float) EnvelopeFilterDsp::Lfo::minHz, (float) EnvelopeFilterDsp::Lfo::maxHz, 1.0f));
    params.lfoWave = add (InternalParameter::makeChoice ("lfoWave", "LFO Wave", { "Triangle", "Square", "Ramp Up", "Ramp Down" }, 0));
    params.lfoDepth = add (makePercent ("lfoDepth", "LFO Depth", 50.0f));
    params.synthLfoDepth = add (makePercent ("synthLfoDepth", "Synth LFO Depth", 0.0f));
    params.lfoTarget = add (InternalParameter::makeChoice ("lfoTarget", "LFO Target", { "VCA", "Both", "VCF" }, 2));
    params.lfoInverted = add (InternalParameter::makeBool ("lfoInverted", "LFO Stereo Inverted", false));

    params.triggerSensitivity = add (makePercent ("triggerSensitivity", "Trigger Sensitivity", 50.0f));
    params.triggerAttack = add (makePercentAsTime ("triggerAttack", "Trigger Attack", 20.0f, &Trigger::attackFor));
    params.triggerDecay = add (makePercentAsTime ("triggerDecay", "Trigger Decay", 50.0f, &Trigger::decayFor));
    params.triggerIntensity = add (makePercent ("triggerIntensity", "Trigger Intensity", 70.0f));
    params.triggerColor = add (makePercent ("triggerColor", "Trigger Color", 50.0f));
    params.triggerBlend = add (makePercent ("triggerBlend", "Trigger Blend", 100.0f));
    params.triggerRange = add (InternalParameter::makeChoice ("triggerRange", "Trigger Range", { "1", "2", "3", "4" }, 2));
    params.triggerFilter = add (InternalParameter::makeChoice ("triggerFilter", "Trigger Filter", { "High-Pass", "Band-Pass", "Low-Pass" }, 2));
    params.triggerMode = add (InternalParameter::makeChoice ("triggerMode", "Trigger", { "Off", "Full", "Half" }, 1));
    params.triggerDirection = add (InternalParameter::makeChoice ("triggerDirection", "Trigger Sweep", { "Up", "Down" }, 0));
    params.triggerSupply = add (InternalParameter::makeChoice ("triggerSupply", "Trigger Supply", { "9 V", "12 V" }, 0));

    params.wahSensitivity = add (makeDb ("wahSensitivity", "Wah Sensitivity", -12.0f, 48.0f, 24.0f));
    params.wahAttack = add (makeSeconds ("wahAttack", "Wah Attack", 2.0f, 0.2f, 0.01f));
    params.wahRelease = add (makeSeconds ("wahRelease", "Wah Release", 5.0f, 0.5f, 0.25f));

    bypassParam = add (InternalParameter::makeBool ("bypass", "Bypass", false));

    presets.attach (*this);
}

EnvelopeFilterNode::~EnvelopeFilterNode() = default;

InternalParameter* EnvelopeFilterNode::add (std::unique_ptr<InternalParameter> p)
{
    auto* raw = p.get();
    parameters.push_back (raw);
    addHostedParameter (std::move (p));
    return raw;
}

InternalParameter& EnvelopeFilterNode::parameter (const juce::String& id) const
{
    for (auto* p : parameters)
        if (p->getParameterID() == id)
            return *p;

    jassertfalse;
    return *parameters.front();
}

namespace
{
    double value (const InternalParameter* q) { return (double) q->get(); }
    int index (const InternalParameter* q)    { return q->getIndex(); }
    bool on (const InternalParameter* q)      { return q->isOn(); }
}

// Straight from the parameters held: no lookups by ID, nothing allocated on the audio thread
EnvelopeFilterDsp::SourceControls EnvelopeFilterNode::sourceControls() const
{
    EnvelopeFilterDsp::SourceControls source;
    source.source = getSource();
    source.position = value (params.position) / 100.0;
    source.lfo.hz = value (params.lfoRate);
    source.lfo.wave = index (params.lfoWave);
    source.lfo.depth = value (params.lfoDepth) / 100.0;
    return source;
}

EnvelopeFilterDsp::OpticalControls EnvelopeFilterNode::opticalControls() const
{
    EnvelopeFilterDsp::OpticalControls o;
    o.inputDb = value (params.opticalInput);
    o.level = value (params.opticalLevel) / 100.0;
    o.range = value (params.opticalRange) / 100.0;
    o.source = sourceControls();
    return o;
}

EnvelopeFilterDsp::SynthControls EnvelopeFilterNode::synthControls() const
{
    EnvelopeFilterDsp::SynthControls s;
    s.follower.sensitivityDb = value (params.synthSensitivity);
    s.follower.attack = value (params.synthAttack);
    s.follower.release = value (params.synthRelease);
    s.follower.gate = on (params.synthGate);
    s.sweepOctaves = value (params.synthSweep);
    s.cutoffHz = value (params.synthCutoff);
    s.resonance = value (params.synthResonance) / 100.0;
    s.lfoTarget = index (params.lfoTarget);
    s.vca = on (params.synthVca);
    s.keyInput = on (params.synthKey);
    s.linked = on (params.synthLinked);
    s.invertedStereo = on (params.lfoInverted);
    s.source = sourceControls();
    s.source.lfo.depth = value (params.synthLfoDepth) / 100.0;   // the Synth's LFO has a Depth of its own, off at first
    return s;
}

EnvelopeFilterDsp::TriggerControls EnvelopeFilterNode::triggerControls() const
{
    EnvelopeFilterDsp::TriggerControls t;
    t.sensitivity = value (params.triggerSensitivity) / 100.0;
    t.attack = value (params.triggerAttack) / 100.0;
    t.decay = value (params.triggerDecay) / 100.0;
    t.intensity = value (params.triggerIntensity) / 100.0;
    t.color = value (params.triggerColor) / 100.0;
    t.blend = value (params.triggerBlend) / 100.0;
    t.range = index (params.triggerRange);
    t.mode = index (params.triggerFilter);
    t.trigger = index (params.triggerMode);
    t.down = index (params.triggerDirection) == 1;
    t.twelveVolts = index (params.triggerSupply) == 1;
    t.source = sourceControls();
    return t;
}

EnvelopeFilterDsp::WahControls EnvelopeFilterNode::wahControls() const
{
    EnvelopeFilterDsp::WahControls w;
    w.follower.sensitivityDb = value (params.wahSensitivity);
    w.follower.attack = value (params.wahAttack);
    w.follower.release = value (params.wahRelease);
    w.source = sourceControls();
    return w;
}

void EnvelopeFilterNode::updateControls()
{
    optical.setControls (opticalControls());
    synth.setControls (synthControls());
    trigger.setControls (triggerControls());
    wah.setControls (wahControls());
}

std::vector<double> EnvelopeFilterNode::previewFilterHz (double seconds, int points) const
{
    using namespace EnvelopeFilterDsp;
    switch (getModel())
    {
        case Model::synth:   return EnvelopeFilterDsp::previewFilterHz<Synth> (synthControls(), seconds, points);
        case Model::trigger: return EnvelopeFilterDsp::previewFilterHz<Trigger> (triggerControls(), seconds, points);
        case Model::wah:     return EnvelopeFilterDsp::previewFilterHz<Wah> (wahControls(), seconds, points);
        case Model::optical: break;
    }
    return EnvelopeFilterDsp::previewFilterHz<Optical> (opticalControls(), seconds, points);
}

void EnvelopeFilterNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int channels = juce::jmax (1, getMainBusNumInputChannels());

    updateControls();
    optical.prepare (currentSampleRate, channels);
    synth.prepare (currentSampleRate, channels);
    trigger.prepare (currentSampleRate, channels);
    wah.prepare (currentSampleRate, channels);

    runningModel = getModel();
    resetModel (runningModel);
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
    dryBuffer.setSize (channels, juce::jmax (1, samplesPerBlock));
    partPointers.assign ((size_t) juce::jmax (channels, getTotalNumOutputChannels()), nullptr);
}

void EnvelopeFilterNode::releaseResources()
{
}

void EnvelopeFilterNode::reset()
{
    resetModel (getModel());
}

void EnvelopeFilterNode::resetModel (Model model)
{
    switch (model)
    {
        case Model::synth:   synth.reset();   shownHz.store (synth.getFilterHz()); break;
        case Model::trigger: trigger.reset(); shownHz.store (trigger.getFilterHz()); break;
        case Model::wah:     wah.reset();     shownHz.store (wah.getFilterHz()); break;
        case Model::optical: optical.reset(); shownHz.store (optical.getFilterHz()); break;
    }
    shownTrigger.store (false, std::memory_order_relaxed);
}

void EnvelopeFilterNode::processModel (Model model, float* const* data, int numChannels, int numSamples, const float* const* key, int keyChannels)
{
    switch (model)
    {
        case Model::synth:
            synth.process (data, numChannels, numSamples, key, keyChannels);
            shownHz.store (synth.getFilterHz());
            shownTrigger.store (synth.isGateOpen(), std::memory_order_relaxed);
            break;
        case Model::trigger:
            trigger.process (data, numChannels, numSamples);
            shownHz.store (trigger.getFilterHz());
            shownTrigger.store (trigger.isTriggered(), std::memory_order_relaxed);
            break;
        case Model::wah:
            wah.process (data, numChannels, numSamples);
            shownHz.store (wah.getFilterHz());
            shownTrigger.store (false, std::memory_order_relaxed);
            break;
        case Model::optical:
            optical.process (data, numChannels, numSamples);
            shownHz.store (optical.getFilterHz());
            shownTrigger.store (false, std::memory_order_relaxed);
            break;
    }
}

void EnvelopeFilterNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getMainBusNumInputChannels(), getMainBusNumOutputChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numChannels == 0)
        return;

    updateControls();

    // A model switched to starts afresh
    const auto model = getModel();
    if (model != runningModel)
    {
        runningModel = model;
        resetModel (model);
    }

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: afresh, as when the pedal is switched on
    if (! bypassed && bypassMix >= 1.0f)
        resetModel (model);

    // The Key input, when it's there
    const float* const* key = nullptr;
    int keyChannels = 0;
    if (getBusCount (true) > 1)
    {
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            const int offset = getChannelIndexInProcessBlockBuffer (true, 1, 0);
            keyChannels = juce::jmin (bus->getNumberOfChannels(), buffer.getNumChannels() - offset);
            if (keyChannels > 0)
                key = buffer.getArrayOfReadPointers() + offset;
        }
    }

    if (! bypassed && bypassMix <= 0.0f)
    {
        processModel (model, buffer.getArrayOfWritePointers(), numChannels, numSamples, key, keyChannels);
        return;
    }

    // Fading: in pieces no longer than the dry copy prepared, so nothing is allocated here
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;
    const int channels = juce::jmin (numChannels, dryBuffer.getNumChannels());
    const int chunk = dryBuffer.getNumSamples();
    if (chunk <= 0 || (int) partPointers.size() < numChannels)    // not yet prepared: the input passes through
        return;
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int length = juce::jmin (chunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        std::array<const float*, 8> keyPart {};
        const int keyUsed = juce::jmin (keyChannels, (int) keyPart.size());
        for (int ch = 0; ch < keyUsed; ++ch)
            keyPart[(size_t) ch] = key[ch] + start;

        for (int ch = 0; ch < numChannels; ++ch)
            partPointers[(size_t) ch] = data[ch] + start;
        processModel (model, partPointers.data(), numChannels, length, keyUsed > 0 ? keyPart.data() : nullptr, keyUsed);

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

juce::AudioProcessorEditor* EnvelopeFilterNode::createEditor()
{
    return new EnvelopeFilterEditor (*this);
}

bool EnvelopeFilterNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet != outSet || inSet.size() <= 0)
        return false;

    // The Key input: off, mono or stereo
    if (layouts.inputBuses.size() > 1)
    {
        const auto key = layouts.inputBuses[1];
        if (! key.isDisabled() && key.size() > 2)
            return false;
    }
    return true;
}

void EnvelopeFilterNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Envelope Filter";
    description.uniqueId = 0x454E5646; // "ENVF"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void EnvelopeFilterNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("ENVELOPE_FILTER_SETTINGS");
    for (auto* p : parameters)
        xml.setAttribute (p->getParameterID(), (double) p->get());
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void EnvelopeFilterNode::setStateInformation (const void* data, int sizeInBytes)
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
        if (xml->hasTagName ("ENVELOPE_FILTER_SETTINGS"))
        {
            for (auto* p : parameters)
            {
                const auto id = p->getParameterID();
                const auto fallback = p->getRange().convertFrom0to1 (p->getDefaultValue());
                p->set ((float) xml->getDoubleAttribute (id, (double) fallback));
            }
        }
    }
}
