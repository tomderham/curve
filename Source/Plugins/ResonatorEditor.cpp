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

// The Resonator's window. The unit's panel: the Chord menu, a picture of the chord's resonances,
// the five Notes, Transpose, Decay and Tone. Below: Spread and Mix, then the footswitch.

#include "ResonatorNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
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
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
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
        rootBox.setTooltip ("Root note of the chord");
        chordBox.setTooltip ("Set all five notes to a chord");
        rootBox.onChange = [this] { applyChord(); };
        chordBox.onChange = [this] { applyChord(); };
        content.addAndMakeVisible (rootBox);
        content.addAndMakeVisible (chordBox);

        for (int i = 0; i < ResonatorDsp::voices; ++i)
        {
            const auto defaultNote = ResonatorDsp::Controls {}.notes[(size_t) i];
            setUpKnob (noteSliders[(size_t) i], noteLabels[(size_t) i], "Note " + juce::String (i + 1), defaultNote,
                       "Note this resonator rings at");
            noteBindings[(size_t) i] = std::make_unique<InternalSliderBinding> (node.getNoteParameter (i), noteSliders[(size_t) i]);
        }

        setUpKnob (transposeSlider, transposeLabel, "Transpose", 0.0, "Move all five notes, by up to an octave");
        setUpKnob (decaySlider, decayLabel, "Decay", 3.0, "How long the notes ring");
        setUpKnob (toneSlider, toneLabel, "Tone", 50.0, "Higher is brighter");
        setUpKnob (spreadSlider, spreadLabel, "Spread", 60.0, "How far the notes spread across the stereo field");
        setUpKnob (mixSlider, mixLabel, "Mix", 50.0, "Balance of dry sound and resonators");

        for (auto* k : panelKnobs())
            k->setLookAndFeel (&studioLook);

        content.addAndMakeVisible (graph);
        graph.toBack();
        graph.setColour (accent);

        setAccent (accent);
        setCompactName ("Resonator");
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3), liveNarrowSize (3));
        openAtBaseSize();
        showChord();
        requestPicture();
        startTimerHz (15);
    }

    ~ResonatorEditor() override
    {
        stopTimer();
        for (auto* k : panelKnobs())
            k->setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        if (isReduced())
        {
            layoutLiveControls ({ { { transposeSlider, transposeLabel } }, { { decaySlider, decayLabel } }, { { mixSlider, mixLabel } } });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        // The unit's panel: the chord, its resonances, then the knobs in a row
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (Curve::Faceplate::Layout::panel (width, panelBottom), Curve::Faceplate::Layout::well (width, 78, 80));

        const int comboWidth = 90;
        int x = width / 2 - comboWidth + 20;
        chordLabel.setBounds (x - 56, 46, 50, 24);
        rootBox.setBounds (x, 46, comboWidth - 20, 24);
        chordBox.setBounds (x + comboWidth - 14, 46, comboWidth + 10, 24);

        // The chord's notes, then how they ring
        const auto place = [&] (juce::Slider& slider, juce::Label& label, int left, int top, int height = Curve::Faceplate::Layout::knobHeight)
        {
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth, height);
        };
        for (int i = 0; i < ResonatorDsp::voices; ++i)
            place (noteSliders[(size_t) i], noteLabels[(size_t) i], 12 + i * slotWidth, knobsTop);
        place (transposeSlider, transposeLabel, 12 + 5 * slotWidth, knobsTop);
        const int ringLeft = width - 12 - 2 * slotWidth;
        place (decaySlider, decayLabel, ringLeft, knobsTop);
        place (toneSlider, toneLabel, ringLeft + slotWidth, knobsTop);
        graph.setDividers ({ { ringLeft - 5, knobsTop + 4, 1, 90 } });

        // Curve's own below: how the notes sit in the mix
        place (spreadSlider, spreadLabel, 14, panelBottom + 8, Curve::Faceplate::Layout::ownKnobHeight);
        place (mixSlider, mixLabel, 14 + slotWidth + 10, panelBottom + 8, Curve::Faceplate::Layout::ownKnobHeight);
    }

private:
    static constexpr int slotWidth = 76, knobsTop = 164, panelBottom = 264, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr int baseWidth = 642;
    const juce::Colour accent { 0xff63b3a8 };   // a sea green

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    std::vector<juce::Slider*> panelKnobs()
    {
        std::vector<juce::Slider*> knobs { &transposeSlider, &decaySlider, &toneSlider };
        for (auto& s : noteSliders)
            knobs.push_back (&s);
        return knobs;
    }

    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        for (auto* p : node.getParameters())
            key.push_back (p->getValue());
        return key;
    }

    /** The chord's resonances, worked out on the worker by the resonators as set. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const auto controls = node.makeControls();
        std::vector<double> marks;
        for (auto note : controls.notes)
            marks.push_back (ResonatorDsp::noteHz (note + controls.transpose));
        worker.request ([controls, marks, this]
        {
            auto worked = ResonatorDsp::previewSpectrum (controls, 400);
            return std::function<void()> ([this, marks, spectrum = std::move (worked)]
            {
                graph.setSpectrum ({ { spectrum, "resonators" } }, accent, {}, -36.0f, 24.0f, marks);
            });
        });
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
        if (pictureKey() != shownKey)
            requestPicture();

        // Notes may change from a controller or a preset: keep the menu in step
        if (! rootBox.isPopupActive() && ! chordBox.isPopupActive())
            showChord();
    }

    ResonatorNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };    // before the knobs that use it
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

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

juce::AudioProcessorEditor* ResonatorNode::createEditor()
{
    return new ResonatorEditor (*this);
}
