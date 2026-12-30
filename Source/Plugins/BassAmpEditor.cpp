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
#include "BassAmpNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "ParameterControls.h"
#include "../UI/CurveColours.h"

namespace
{
    // By model: a blue line on silver, and a green one on black
    const juce::Colour accentColours[] { juce::Colour (0xff6fa3cf), juce::Colour (0xff7fbf6a) };
}

//==============================================================================
/** The amp's panel: the models, a row of choices of its own, a picture of its response, its knobs and its switches;
    Curve's own levels, the oversampling and the footswitch below. */
class BassAmpEditor final : public Curve::ScalingEditor,
                            private Curve::ParameterControls,
                            private juce::Timer
{
public:
    explicit BassAmpEditor (BassAmpNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          ParameterControls (content, [&owner] (const juce::String& id) -> InternalParameter& { return owner.getParameterFor (id); }, 72),
          node (owner)
    {
        titleLabel.setText ("Bass Amp", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        makeGroup (models, "model", {}, { "Tube 300", "Solid-State 400" }, 1,
                   { "A 300 W all-tube head", "A solid-state head with a 300 W and a 100 W power amp" });
        makeGroup (frequency, "frequency", {}, { "Mid 220", "Mid 450", "Mid 800", "Mid 1.6k", "Mid 3k" }, 2,
                   { "Middle works at 220 Hz", "Middle works at 450 Hz", "Middle works at 800 Hz", "Middle works at 1.6 kHz", "Middle works at 3 kHz" });
        makeGroup (biAmp, "biAmp", {}, { "Full Range", "Bi-Amp" }, 3,
                   { "Everything through the 300 W power amp", "The lows through the 300 W power amp and the highs through the 100 W one" });
        makeGroup (oversampling, "oversampling", "Oversampling", { "High", "Low" }, 4,
                   { "Least aliasing", "Less CPU, and more aliasing on hard-driven high notes" });
        auto addSwitch = [this, radioGroup = 5] (Group& g, const char* id, const char* name, const char* off, const char* on) mutable
        {
            makeGroup (g, id, name, { "Off", "On" }, radioGroup++, { off, on });
        };
        addSwitch (ultraLow, "ultraLow", "Ultra Low", "The lows as they are", "Deeper lows, with the middle taken out");
        addSwitch (ultraHigh, "ultraHigh", "Ultra High", "The highs as they are", "Lifts the highs");
        addSwitch (clamp, "clamp", "Clamp", "Nothing holds the power amp back, as in the first of these amps", "Holds down what reaches the power amp, for a tighter sound when driven hard");
        addSwitch (lowCut, "lowCut", "Low Cut", "The lows as they are", "Takes out rumble and tightens the lows");
        addSwitch (contour, "contour", "Contour", "The middle as it is", "Takes out the middle, around 500 Hz");
        addSwitch (highBoost, "highBoost", "High Boost", "The highs as they are", "Adds edge, more at a low Volume");
        addSwitch (boostOn, "boostOn", "Boost", "Boost as if at 0", "Boost as its knob is set");
        makeGroup (jack, "jack", "Input", { "Normal", "Bright", "-15 dB" }, 20,
                   { "For most basses", "Fewer lows, and quieter", "For a loud bass: about 15 dB less into the amp" });
        addSwitch (pad, "pad", "Pad", "For most basses", "For a loud bass: about 15 dB less into the amp");

        addKnob ("gain", "Gain", "The preamp's level: more also distorts more");
        addKnob ("bass", "Bass", "The amp's bass");
        addKnob ("middle", "Middle", "Lifts or cuts the middle, at the frequency chosen above");
        addKnob ("treble", "Treble", "The amp's treble");
        addKnob ("master", "Master", "How hard the power amp is driven, and so how loud it is");
        addKnob ("volume", "Volume", "The preamp's level, before the tone controls");
        addKnob ("highMid", "High Mid", "The upper middle, around 1 kHz");
        addKnob ("lowMid", "Low Mid", "The lower middle, around 250 Hz");
        addKnob ("boost", "Boost", "Drives the last preamp stage: past about halfway it growls");
        addKnob ("crossover", "X-over", "Where the lows and the highs are split");
        addKnob ("highMaster", "Highs", "How loud the highs' power amp is");
        addKnob ("lowMaster", "Master", "How loud the 300 W power amp is");
        addKnob ("input", "Input Level", "How loud your bass reaches the amp");
        addKnob ("output", "Output", "The level out, without changing the sound");
        for (auto& [id, k] : knobs)
            if (id != "input" && id != "output")
                k->slider.setLookAndFeel (&studioLook);
        for (const auto* id : { "input", "output" })
            showKnob (id, true);
        showGroup (models, true);
        showGroup (oversampling, true);

        content.addAndMakeVisible (graph);
        graph.toBack();

        setCompactName ("Bass Amp");
        openAtBaseSize();
        showControls();
        requestPicture();
        startTimerHz (15);
    }

    ~BassAmpEditor() override
    {
        stopTimer();
        for (auto& [id, k] : knobs)
            k->slider.setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        graph.setBounds (content.getLocalBounds());
        graph.setAreas (L::panel (width, panelBottom), L::well (width, wellTop, wellHeight));
        placeGroup (models, width / 2 - 140, L::tabsTop, 280, L::tabsHeight);
        for (auto* g : { &frequency, &biAmp })
            placeGroup (*g, width / 2 - g->buttons.size() * 42, choicesTop, g->buttons.size() * 84, 20);

        // The amp's row, in the middle: up to six knobs as wide as each other, or more a little narrower
        const auto row = getRow();
        const int margins = row.size() > 8 ? 8 : 20;   // nine have hardly room for their values
        const int slotWidth = (width - margins) / juce::jmax (6, (int) row.size()), first = (width - slotWidth * (int) row.size()) / 2;
        for (size_t i = 0; i < row.size(); ++i)
            placeKnob (row[i], first + (int) i * slotWidth, knobTop, slotWidth);

        // Its switches under them
        const auto switches = getSwitchRow();
        constexpr int gap = 16;
        const auto widthOf = [this] (const Group* g) { return g == &jack ? 150 : 78; };
        int x = width + gap;
        for (const auto* g : switches)
            x -= widthOf (g) + gap;
        x /= 2;
        for (auto* g : switches)
        {
            placeGroupWithCaption (*g, x, switchTop, widthOf (g));
            x += widthOf (g) + gap;
        }

        const int below = panelBottom + L::belowGap;
        placeKnob ("input", 8, below, 78, L::ownKnobHeight);
        placeKnob ("output", 86, below, 78, L::ownKnobHeight);
        placeGroupWithCaption (oversampling, 345, below + 20, 76);
    }

private:
    static constexpr int choicesTop = Curve::Faceplate::Layout::tabsTop + 29, wellTop = choicesTop + 27, wellHeight = 90,
                         knobTop = wellTop + wellHeight + 8, switchTop = knobTop + 100, panelBottom = switchTop + 46;
    static constexpr int baseWidth = 520, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    int getIndex (const char* id) const { return node.getParameterFor (id).getIndex(); }
    std::array<int, 2> getShown() const { return { node.getModel(), getIndex ("biAmp") }; }

    /** The knobs of the amp shown, left to right. */
    std::vector<const char*> getRow() const
    {
        if (shown[0] == BassAmpNode::tube300)
            return { "gain", "bass", "middle", "treble", "master" };
        std::vector<const char*> row { "volume", "treble", "highMid", "lowMid", "bass", "boost" };
        if (shown[1] == 1)
            row.insert (row.end(), { "crossover", "highMaster" });
        row.push_back ("lowMaster");
        return row;
    }
    std::vector<Group*> getSwitchRow()
    {
        if (shown[0] == BassAmpNode::tube300)
            return { &jack, &ultraLow, &ultraHigh, &clamp };
        return { &pad, &lowCut, &contour, &highBoost, &boostOn };
    }

    /** Only the controls that the amp has. */
    void showControls()
    {
        shown = getShown();
        const bool isTube = shown[0] == BassAmpNode::tube300;
        for (auto& [id, k] : knobs)
            if (id != "input" && id != "output")
                showKnob (id, false);
        for (const auto* id : getRow())
            showKnob (id, true);
        knobs["lowMaster"]->label.setText (shown[1] == 1 ? "Lows" : "Master", juce::dontSendNotification);
        showGroup (frequency, isTube);
        showGroup (biAmp, ! isTube);
        for (auto* g : { &ultraLow, &ultraHigh, &clamp, &lowCut, &contour, &highBoost, &boostOn, &pad, &jack })
            showGroup (*g, false);
        for (auto* g : getSwitchRow())
            showGroup (*g, true);

        const auto colour = accentColours[juce::jlimit (0, 1, shown[0])];
        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            k->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto* g : { &models, &frequency, &biAmp, &ultraLow, &ultraHigh, &clamp, &lowCut, &contour, &highBoost, &boostOn, &pad, &jack, &oversampling })
            for (auto* b : g->buttons)
                b->setColour (juce::TextButton::buttonOnColourId, colour);

        // The choices, a level under the models, as Guitar Amp's channels: only names, the chosen one's on a tint
        for (auto* g : { &frequency, &biAmp })
            for (auto* b : g->buttons)
            {
                b->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
                b->setColour (juce::TextButton::buttonOnColourId, colour.withAlpha (0.3f));
            }
        graph.setColour (colour);
        setAccent (colour);
        layoutContent();
    }

    std::vector<float> pictureKey() const
    {
        std::vector<float> key;
        const auto ids = node.getModel() == BassAmpNode::tube300
                           ? std::vector<const char*> { "model", "gain", "bass", "middle", "treble", "master", "frequency", "ultraLow", "ultraHigh", "jack", "clamp" }
                           : std::vector<const char*> { "model", "volume", "treble", "highMid", "lowMid", "bass", "boost", "boostOn", "biAmp", "crossover", "highMaster",
                                                        "lowMaster", "lowCut", "contour", "highBoost", "pad" };
        for (const auto* id : ids)
            key.push_back (node.getParameterFor (id).getValue());
        return key;
    }

    /** The amp's response to a quiet sound, worked out on the worker by the amp as set, around its
        average, so it's the tone that's seen. */
    void requestPicture()
    {
        shownKey = pictureKey();
        const int model = node.getModel();
        worker.request ([model, tube = node.getTubeControls(), solidState = node.getSolidStateControls(), this]
        {
            constexpr double low = Curve::Faceplate::GraphPanel::spectrumLowHz, high = Curve::Faceplate::GraphPanel::spectrumHighHz;
            auto response = model == BassAmpNode::tube300 ? ComboDsp::previewResponse<ComboDsp::American300> (tube, low, high, 160)
                                                          : ComboDsp::previewResponse<ComboDsp::SolidState400> (solidState, low, high, 160);
            return std::function<void()> ([this, model, db = std::move (response)]
            {
                double sum = 0.0;
                for (const double v : db)
                    sum += v;
                const double middle = sum / (double) db.size();
                std::vector<float> line;
                for (const double v : db)
                    line.push_back ((float) (v - middle));
                graph.setSpectrum ({ { std::move (line), "tone, played quietly" } }, accentColours[juce::jlimit (0, 1, model)], {}, -30.0f, 24.0f);
            });
        });
    }

    void timerCallback() override
    {
        if (getShown() != shown)
            showControls();
        if (pictureKey() != shownKey)
            requestPicture();
    }

    BassAmpNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    std::array<int, 2> shown {};   // the model, and whether the power amps are split
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    juce::Label titleLabel;
    Group models, frequency, biAmp, ultraLow, ultraHigh, clamp, lowCut, contour, highBoost, boostOn, pad, jack, oversampling;
    InternalButtonBinding bypassBinding { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

juce::AudioProcessorEditor* BassAmpNode::createEditor()
{
    return new BassAmpEditor (*this);
}
