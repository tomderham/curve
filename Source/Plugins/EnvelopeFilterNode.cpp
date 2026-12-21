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
#include "ParameterControls.h"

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
                                   private Curve::ParameterControls,
                                   private juce::Timer
{
public:
    explicit EnvelopeFilterEditor (EnvelopeFilterNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          ParameterControls (content, [&owner] (const juce::String& id) -> InternalParameter& { return owner.parameter (id); }, 76),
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

        // Three labels, so the words and "Hz" stay put as the number between them changes
        for (auto* label : { &readoutCaption, &readout, &readoutUnit })
        {
            label->setFont (juce::FontOptions (10.0f));
            label->setJustificationType (juce::Justification::centredRight);
            label->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            label->setBorderSize ({});
            label->setMinimumHorizontalScale (1.0f);
            label->setTooltip ("The filter's frequency now");
            content.addAndMakeVisible (*label);
        }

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
        setSwitchingSizes ({ baseWidth, baseHeight }, liveWideSize (4), liveNarrowSize (4));   // the most knobs a model has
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

    /** One size for every model, so the panel, its picture and what's below stay put as the model
        changes. The hardware's panel holds the models' tabs, the picture, a row of knobs and, for
        Trigger and Synth, a row of switches; Curve's own controls (Source and what goes with it)
        are below it, the footswitch at the right. Wah's panel has what moves its treadle. */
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

        namespace L = Curve::Faceplate::Layout;
        using Model = EnvelopeFilterNode::Model;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        placeGroup (modelGroup, width / 2 - 160, L::tabsTop, 320, L::tabsHeight);

        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width));

        switch (node.getModel())
        {
            case Model::synth:   layoutSynth(); break;
            case Model::trigger: layoutTrigger(); break;
            case Model::optical: layoutOptical(); break;
            case Model::wah:     layoutWah(); break;
        }
        layoutSource();

        // The filter now, and the trigger's light, over the plot
        auto readoutArea = graph.getPlotArea().removeFromTop (12);
        const auto widthOf = [this] (const juce::String& text) { return juce::GlyphArrangement::getStringWidthInt (readout.getFont(), text) + 2; };
        readoutUnit.setBounds (readoutArea.removeFromRight (widthOf (" Hz")));
        readout.setBounds (readoutArea.removeFromRight (widthOf ("00000")));
        readoutCaption.setBounds (readoutArea.removeFromRight (widthOf (readoutCaptionText)));
        triggerLed.setBounds (readoutArea.getRight() - 14, readoutArea.getY() + 1, 10, 10);
    }

private:
    static constexpr const char* readoutCaptionText = "Current filter center:";
    static constexpr int slotWidth = 100, sourceSlotWidth = 80, sourceKnobHeight = 72;
    static constexpr int switchesTop = 240, panelBottom = 284;
    static constexpr int sourceTop = panelBottom + Curve::Faceplate::Layout::belowGap, sourceKnobsTop = sourceTop + 26;
    static constexpr int baseWidth = 620, baseHeight = sourceKnobsTop + 16 + sourceKnobHeight + 6;

    /** For a model with only a row of knobs on its panel: that row, lower, in the middle of the
        room the other models' switches take. */
    static constexpr int singleRowTop = Curve::Faceplate::Layout::knobsTop
                                      + (panelBottom - Curve::Faceplate::Layout::knobsTop - 16 - Curve::Faceplate::Layout::knobHeight) / 2;

    /** Knobs side by side across the panel, centred. */
    void placePanelRow (std::initializer_list<const char*> ids, int top = Curve::Faceplate::Layout::knobsTop)
    {
        int left = content.getWidth() / 2 - (int) ids.size() * slotWidth / 2;
        for (const auto* id : ids)
        {
            placeKnob (id, left, top, slotWidth);
            left += slotWidth;
        }
    }

    void sourceKnob (const char* id, int slot) { placeKnob (id, 10 + slot * sourceSlotWidth, sourceKnobsTop, sourceSlotWidth, sourceKnobHeight); }

    /** Below the panel: Source, then a row of what moves the filter (Position, or the LFO's Rate,
        Depth and shape) after Optical's Input, or the Synth's own LFO, with where it goes; the
        footswitch at the right. */
    void layoutSource()
    {
        using Model = EnvelopeFilterNode::Model;
        const int width = content.getWidth();
        sourceGroup.caption.setBounds (10, sourceTop, 50, 20);
        placeGroup (sourceGroup, 60, sourceTop, 210, 20);
        bypassArea = { width - 10 - slotWidth, sourceTop, slotWidth, 112 };

        const auto model = node.getModel();
        if (model == Model::wah)
            return;

        if (model == Model::synth)
        {
            // Position with Pedal; the LFO's knobs and column at fixed places, whatever the source
            sourceKnob ("position", 0);
            sourceKnob ("lfoRate", 1);
            sourceKnob ("synthLfoDepth", 2);
            const int column = 10 + 3 * sourceSlotWidth + 6, columnWidth = 140;
            lfoWaveBox.setBounds (column, sourceKnobsTop, columnWidth, 22);
            lfoTargetGroup.caption.setBounds (column, sourceKnobsTop + 26, columnWidth, 16);
            placeGroup (lfoTargetGroup, column, sourceKnobsTop + 42, columnWidth, 20);
            toggles["lfoInverted"]->button.setBounds (column, sourceKnobsTop + 68, columnWidth, 20);
            return;
        }

        int slot = 0;
        if (model == Model::optical)
            sourceKnob ("opticalInput", slot++);
        sourceKnob ("position", slot);
        sourceKnob ("lfoRate", slot);
        sourceKnob ("lfoDepth", slot + 1);
        lfoWaveBox.setBounds (10 + (slot + 2) * sourceSlotWidth + 6, sourceKnobsTop + 34, 110, 22);
    }

    /** Optical: Level and Range. */
    void layoutOptical()
    {
        placePanelRow ({ "opticalLevel", "opticalRange" }, singleRowTop);
    }

    /** Wah: its treadle is Position, or the envelope, or the LFO: whichever's knobs, on the panel. */
    void layoutWah()
    {
        placePanelRow ({ "wahSensitivity", "wahAttack", "wahRelease" }, singleRowTop);
        placePanelRow ({ "position" }, singleRowTop);
        const int left = content.getWidth() / 2 - 3 * slotWidth / 2;
        placeKnob ("lfoRate", left, singleRowTop, slotWidth);
        placeKnob ("lfoDepth", left + slotWidth, singleRowTop, slotWidth);
        lfoWaveBox.setBounds (left + 2 * slotWidth + 6, singleRowTop + 44, slotWidth - 4, 22);
    }

    /** Trigger: six knobs, then its five switches. */
    void layoutTrigger()
    {
        placePanelRow ({ "triggerSensitivity", "triggerAttack", "triggerDecay", "triggerIntensity", "triggerColor", "triggerBlend" });

        const auto groups = { &triggerRangeGroup, &triggerFilterGroup, &triggerModeGroup, &triggerDirectionGroup, &triggerSupplyGroup };
        int x = content.getWidth() / 2 - (int) groups.size() * slotWidth / 2;
        for (auto* g : groups)
        {
            placeGroupWithCaption (*g, x + 2, switchesTop, slotWidth - 4);
            x += slotWidth;
        }
    }

    /** Synth: six knobs, then its switches; its LFO is below the panel, with the other models'. */
    void layoutSynth()
    {
        placePanelRow ({ "synthSensitivity", "synthAttack", "synthRelease", "synthSweep", "synthCutoff", "synthResonance" });

        const int toggleWidth = 130;
        int x = content.getWidth() / 2 - 2 * toggleWidth + 24;
        for (const auto* id : { "synthGate", "synthVca", "synthKey", "synthLinked" })
        {
            toggles[id]->button.setBounds (x, switchesTop + 12, toggleWidth - 10, 20);
            x += toggleWidth;
        }
    }

    juce::Rectangle<int> bypassArea;

    juce::Rectangle<int> getBypassArea() const override { return bypassArea; }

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
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (numLive), liveNarrowSize (numLive));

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
        // The notes are marked where they're what moves the filter
        std::vector<double> marks;
        juce::StringArray markNames;
        const bool triggerOff = model == Model::trigger && node.parameter ("triggerMode").getIndex() == 0;
        if (source == Source::envelope && ! triggerOff)
        {
            marks.assign (PreviewNotes::onsets.begin(), PreviewNotes::onsets.end());
            for (const auto db : { PreviewNotes::firstDb, PreviewNotes::secondDb })
                markNames.add (juce::String (juce::roundToInt (db)) + " dBFS note");
        }

        worker.request ([this, model, marks, markNames]
        {
            auto worked = node.previewFilterHz (Curve::Faceplate::GraphPanel::seconds, 400);
            return std::function<void()> ([this, model, marks, markNames, hz = std::move (worked)]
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
                graph.setTrace (std::move (hz), { low, high }, Curve::Faceplate::GraphPanel::Scale::hertz(), modelColour (model), {}, marks, markNames);
            });
        });
    }

    void timerCallback() override
    {
        if (pictureKey() != shownKey)
            requestPicture();

        const double hz = node.getFilterHz();
        const bool known = hz > 0.0;   // nothing to show before it's prepared
        readoutCaption.setText (known ? readoutCaptionText : "", juce::dontSendNotification);
        readout.setText (known ? juce::String (juce::roundToInt (hz)) : juce::String(), juce::dontSendNotification);
        readoutUnit.setText (known ? "Hz" : "", juce::dontSendNotification);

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
    juce::Label titleLabel, readoutCaption, readout, readoutUnit;
    Led triggerLed;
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
