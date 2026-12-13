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

// The Resonator's window: the Chord menu, the five Notes, Transpose, Decay, Tone, Spread and Mix.

#include "ResonatorNode.h"
#include "ScalingEditor.h"
#include "../UI/CurveColours.h"

namespace
{
    /** The Chord menu's roots: C2 to B3. */
    constexpr int lowestRoot = 36, highestRoot = 59;
}

//==============================================================================
class ResonatorEditor final : public Curve::ScalingEditor,
                              private juce::Timer
{
public:
    explicit ResonatorEditor (ResonatorNode& owner)
        : ScalingEditor (owner, baseWidth, 300, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("Resonator", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        chordLabel.setText ("Chord", juce::dontSendNotification);
        chordLabel.setFont (juce::FontOptions (11.0f));
        chordLabel.setJustificationType (juce::Justification::centredRight);
        chordLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (chordLabel);

        for (int root = lowestRoot; root <= highestRoot; ++root)
            rootBox.addItem (ResonatorNode::noteName (root), root - lowestRoot + 1);
        for (size_t i = 0; i < ResonatorDsp::chords().size(); ++i)
            chordBox.addItem (ResonatorDsp::chords()[i].name, (int) i + 1);
        rootBox.setTooltip ("The chord's root: picking one sets the five notes");
        chordBox.setTooltip ("Sets the five notes to a chord on the root. Turn a Note afterwards and it shows Custom");
        rootBox.onChange = [this] { applyChord(); };
        chordBox.onChange = [this] { applyChord(); };
        content.addAndMakeVisible (rootBox);
        content.addAndMakeVisible (chordBox);

        for (int i = 0; i < ResonatorDsp::voices; ++i)
        {
            const auto defaultNote = ResonatorDsp::Controls {}.notes[(size_t) i];
            setUpKnob (noteSliders[(size_t) i], noteLabels[(size_t) i], "Note " + juce::String (i + 1), defaultNote,
                       "The note this resonator rings at, from C1 to C6 (C4 is middle C)");
            noteBindings[(size_t) i] = std::make_unique<InternalSliderBinding> (node.getNoteParameter (i), noteSliders[(size_t) i]);
        }

        setUpKnob (transposeSlider, transposeLabel, "Transpose", 0.0, "Moves every note up or down, by up to an octave: map it to a controller for a key change");
        setUpKnob (decaySlider, decayLabel, "Decay", 3.0, "How long each note rings: the time it takes to fall by 60 dB");
        setUpKnob (toneSlider, toneLabel, "Tone", 50.0, "From dark, where the upper harmonics die away at once and the notes ring almost pure, to bright, where every harmonic rings");
        setUpKnob (spreadSlider, spreadLabel, "Spread", 60.0, "Spreads the five notes across the stereo field, from all in the center to out to the sides");
        setUpKnob (mixSlider, mixLabel, "Mix", 50.0, "The dry sound against the resonators, from dry to all resonators");

        setAccent (accent);
        setCompactName ("Resonator");
        openAtBaseSize();
        showChord();
        startTimerHz (10);
    }

    ~ResonatorEditor() override
    {
        stopTimer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (10, 10, width - 20, 20);

        const int comboWidth = 90;
        int x = width / 2 - comboWidth + 20;
        chordLabel.setBounds (x - 56, 36, 50, 22);
        rootBox.setBounds (x, 36, comboWidth - 20, 22);
        chordBox.setBounds (x + comboWidth - 14, 36, comboWidth + 10, 22);

        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int top, int size)
        {
            const int left = 10 + slot * slotWidth;
            label.setBounds (left, top, slotWidth, 16);
            slider.setBounds (left + 4, top + 16, slotWidth - 8, size);
        };

        for (int i = 0; i < ResonatorDsp::voices; ++i)
            place (noteSliders[(size_t) i], noteLabels[(size_t) i], i, 70, 80);
        place (transposeSlider, transposeLabel, 5, 70, 80);

        place (decaySlider, decayLabel, 0, 176, 80);
        place (toneSlider, toneLabel, 1, 176, 80);
        place (spreadSlider, spreadLabel, 2, 176, 80);
        place (mixSlider, mixLabel, 3, 176, 80);
    }

private:
    static constexpr int slotWidth = 75;   // six slots across the base width
    static constexpr int baseWidth = 20 + 6 * slotWidth;
    const juce::Colour accent { 0xff63b3a8 };   // a sea green

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 4 * slotWidth, 172, 2 * slotWidth, 120 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    /** Picking a root or a chord sets the five notes (a root with no chord yet picks Major). */
    void applyChord()
    {
        if (showingChord)
            return;
        const int rootId = rootBox.getSelectedId(), chordId = chordBox.getSelectedId();
        const int root = rootId > 0 ? lowestRoot + rootId - 1 : lastRoot;
        const size_t chord = (size_t) (chordId > 0 ? chordId - 1 : 0);
        lastRoot = root;
        node.setChord (root, chord);
        showChord();
    }

    /** Shows the chord the notes make, if the menu has it; otherwise Custom. */
    void showChord()
    {
        std::array<int, ResonatorDsp::voices> notes {};
        for (int i = 0; i < ResonatorDsp::voices; ++i)
            notes[(size_t) i] = node.getNoteParameter (i).getIndex();

        const juce::ScopedValueSetter<bool> svs (showingChord, true);
        for (int root = lowestRoot; root <= highestRoot; ++root)
            for (size_t chord = 0; chord < ResonatorDsp::chords().size(); ++chord)
                if (ResonatorDsp::chordNotes (root, chord) == notes)
                {
                    lastRoot = root;
                    rootBox.setSelectedId (root - lowestRoot + 1, juce::dontSendNotification);
                    chordBox.setSelectedId ((int) chord + 1, juce::dontSendNotification);
                    return;
                }
        rootBox.setSelectedId (0, juce::dontSendNotification);
        chordBox.setSelectedId (0, juce::dontSendNotification);
        chordBox.setText ("Custom", juce::dontSendNotification);
    }

    void timerCallback() override
    {
        // Notes may change from a controller or a preset: keep the menu in step
        if (! rootBox.isPopupActive() && ! chordBox.isPopupActive())
            showChord();
    }

    ResonatorNode& node;
    juce::Label titleLabel, chordLabel;
    juce::ComboBox rootBox, chordBox;
    std::array<juce::Slider, ResonatorDsp::voices> noteSliders;
    std::array<juce::Label, ResonatorDsp::voices> noteLabels;
    std::array<std::unique_ptr<InternalSliderBinding>, ResonatorDsp::voices> noteBindings;
    juce::Slider transposeSlider, decaySlider, toneSlider, spreadSlider, mixSlider;
    juce::Label transposeLabel, decayLabel, toneLabel, spreadLabel, mixLabel;
    int lastRoot = 48;
    bool showingChord = false;

    InternalSliderBinding transposeBinding { node.getTransposeParameter(), transposeSlider };
    InternalSliderBinding decayBinding     { node.getDecayParameter(), decaySlider };
    InternalSliderBinding toneBinding      { node.getToneParameter(), toneSlider };
    InternalSliderBinding spreadBinding    { node.getSpreadParameter(), spreadSlider };
    InternalSliderBinding mixBinding       { node.getMixParameter(), mixSlider };
    InternalButtonBinding bypassBinding    { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* ResonatorNode::createEditor()
{
    return new ResonatorEditor (*this);
}
