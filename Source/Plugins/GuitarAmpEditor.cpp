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
#include "GuitarAmpNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "ParameterControls.h"
#include "../UI/CurveColours.h"

namespace
{
    // By model: a gold panel, a copper one, blue on black, red, and orange
    const juce::Colour accentColours[] { juce::Colour (0xffd4af52), juce::Colour (0xffd08a5c), juce::Colour (0xff8fb7d9), juce::Colour (0xffd0564a), juce::Colour (0xfff5862b) };
}

//==============================================================================
/** The amp's panel: the models, the channels or jacks, a picture of its response, and its knobs; Curve's own levels, the
    amp's switches, the oversampling and the footswitch below. */
class GuitarAmpEditor final : public Curve::ScalingEditor,
                              private Curve::ParameterControls,
                              private juce::Timer
{
public:
    explicit GuitarAmpEditor (GuitarAmpNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          ParameterControls (content, [&owner] (const juce::String& id) -> InternalParameter& { return owner.getParameterFor (id); }, 72),
          node (owner)
    {
        titleLabel.setText ("Guitar Amp", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        makeGroup (models, "model", {}, { "British 100", "British 30", "American 85", "American 100", "British 80" }, 4,
                   { "A 100 W lead head, with no master volume", "A 30 W combo with a top boost, vibrato and tremolo", "A clean 85 W combo with spring reverb and tremolo", "A high gain 100 W amp with a master volume, reverb and tremolo", "A 1970s head with a thick middle, for crunch" });
        makeGroup (jacks, "jacks", {}, { "Bright", "Normal", "Bridged" }, 1,
                   { "Plug into the bright channel", "Plug into the normal channel", "Play both channels, with a cable from one to the other" });
        makeGroup (channel30, "channel30", {}, { "Bright", "Normal", "Bridged", "Vib/Trem" }, 5,
                   { "Plug into the bright channel, with the top boost", "Plug into the normal channel", "Play both channels, with a cable from one to the other",
                     "Plug into the vibrato and tremolo channel" });
        makeGroup (channel85, "channel85", {}, { "Vibrato", "Normal" }, 6,
                   { "The channel with the reverb and the tremolo", "The channel without reverb or tremolo" });
        makeGroup (mode100, "mode100", {}, { "Clean", "Vintage", "Blues", "Modern" }, 13,
                   { "Clean, until Gain is well up", "High gain, held in by the power amp's feedback", "From warm to a light distortion", "The most gain, with a looser and louder power amp" });
        makeGroup (circuit80, "circuit80", {}, { "1972", "Mid-70s" }, 16,
                   { "Punchier: clean for longer, then it clips hard", "Softer: it bends the sound from early on" });
        makeGroup (rectifier, "rectifier", "Rectifier", { "Silicon", "Tube" }, 14, { "The tighter, louder power supply", "A power supply that gives more as you play harder" });
        makeGroup (vibTrem, "vibTrem", "Effect", { "Vibrato", "Tremolo" }, 7, { "Bends the pitch", "Moves the level" });
        makeGroup (vibTremSpeed, "vibTremSpeed", "Speed", { "Slow", "Medium", "Fast" }, 8, { "About 6 a second", "About 7 a second", "About 8 a second" });
        makeGroup (bright, "bright", "Bright", { "Off", "On" }, 9, { "The highs as they are", "Lifts the highs, more at a low Volume" });
        makeGroup (tremolo, "tremolo", "Tremolo", { "Off", "On" }, 10, { "A steady level", "Moves the level, as Speed and Intensity are set" });
        makeGroup (sensitivity, "sensitivity", "Sensitivity", { "High", "Low" }, 2,
                   { "The amp's High jack", "The amp's Low jack: half the level" });
        makeGroup (bypassCap, "bypassCap", "Bypass Cap", { "Off", "On" }, 11,
                   { "The bright channel with less gain, as later amps had it", "The bright channel with its full gain" });
        makeGroup (circuit, "circuit", "Circuit", { "1967", "Reissue" }, 15,
                   { "The earlier amp: fuller lows, and cleaner for longer", "The 1990s reissue: tighter, with more gain" });
        makeGroup (plugInto, "plugInto", "Plug Into", { "Bright", "Normal" }, 12,
                   { "The guitar in the bright channel, and the cable on to the normal one", "The guitar in the normal channel, and the cable on to the bright one" });
        makeGroup (oversampling, "oversampling", "Oversampling", { "High", "Low" }, 3,
                   { "Least aliasing", "Less CPU, and more aliasing on hard-driven high notes" });

        addKnob ("volume1", "Bright", "The bright channel's volume: more also distorts more");
        addKnob ("volume2", "Normal", "The normal channel's volume: more also distorts more");
        addKnob ("treble", "Treble", "The amp's treble");
        addKnob ("middle", "Middle", "The amp's middle");
        addKnob ("bass", "Bass", "The amp's bass");
        addKnob ("presence", "Presence", "Adds highs in the power amp, after the other knobs");
        addKnob ("gain", "Gain", "The distortion, before the tone controls");
        addKnob ("master", "Master", "How hard the power amp is driven, and so how loud it is");
        addKnob ("lowCut", "Low Cut", "Takes out more of the lows at each step");
        addKnob ("boost", "Boost", "Adds highs and bite before the power amp");
        addKnob ("master80", "Master", "Turns down what reaches the power tubes: at 10 it does nothing");
        addKnob ("cut", "Cut", "Takes off highs in the power amp: higher is darker");
        addKnob ("vibTremVolume", "Volume", "This channel's volume: more also distorts more");
        addKnob ("vibTremDepth", "Depth", "How strong the vibrato or tremolo is");
        addKnob ("volume", "Volume", "The channel's volume: past about halfway, it distorts");
        addKnob ("reverb", "Reverb", "The spring reverb's level");
        addKnob ("speed", "Speed", "The tremolo's speed");
        addKnob ("intensity", "Intensity", "The tremolo's depth");
        addKnob ("input", "Input Level", "How loud your guitar reaches the amp");
        addKnob ("attenuator", "Attenuator", "Turns the speaker down but not the amp, a notch at a time");
        addKnob ("output", "Output", "The level out, without changing the sound");
        for (auto& [id, k] : knobs)
            if (id != "input" && id != "attenuator" && id != "output")
                k->slider.setLookAndFeel (&studioLook);
        for (const auto* id : { "input", "output" })
            showKnob (id, true);
        showGroup (models, true);
        showGroup (oversampling, true);

        content.addAndMakeVisible (graph);
        graph.toBack();

        setCompactName ("Guitar Amp");
        openAtBaseSize();
        showControls();
        requestPicture();
        startTimerHz (15);
    }

    ~GuitarAmpEditor() override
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
        placeGroup (models, width / 2 - 235, L::tabsTop, 470, L::tabsHeight);
        for (auto* g : { &jacks, &channel30, &channel85, &mode100, &circuit80 })
            placeGroup (*g, width / 2 - g->buttons.size() * 42, channelsTop, g->buttons.size() * 84, 20);

        // The amp's row, in the middle: up to six knobs as wide as each other, or more a little narrower
        const auto row = getRow();
        const int slotWidth = (width - 20) / juce::jmax (6, (int) row.size()), first = (width - slotWidth * (int) row.size()) / 2;
        for (size_t i = 0; i < row.size(); ++i)
        {
            const int x = first + (int) i * slotWidth;
            if (juce::String (row[i]) == "switches")   // two slots wide
            {
                placeGroupWithCaption (vibTrem, x + 8, knobTop, 2 * slotWidth - 16);
                placeGroupWithCaption (vibTremSpeed, x + 8, knobTop + 44, 2 * slotWidth - 16);
            }
            else if (row[i][0] != 0)
            {
                placeKnob (row[i], x, knobTop, slotWidth);
            }
        }

        const int below = panelBottom + L::belowGap;
        placeKnob ("input", 8, below, 78, L::ownKnobHeight);
        placeKnob ("attenuator", 86, below, 78, L::ownKnobHeight);
        for (auto* g : { &bright, &bypassCap })
            placeGroupWithCaption (*g, 87, below + 20, 76);
        placeKnob ("output", 164, below, 78, L::ownKnobHeight);
        placeGroupWithCaption (rectifier, 243, below + 20, 94);
        // British 100 has two switches here, one over the other
        placeGroupWithCaption (circuit, 240, below, 102);
        placeGroupWithCaption (sensitivity, 240, below + 44, 102);
        if (shown[0] == GuitarAmpNode::british100)
            placeGroupWithCaption (plugInto, 240, below + 44, 102);
        else
            placeGroupWithCaption (plugInto, 243, below + 20, 94);
        placeGroupWithCaption (tremolo, shown[0] == GuitarAmpNode::american100 ? 87 : 252, below + 20, 76);   // the rectifier has its place
        placeGroupWithCaption (oversampling, 345, below + 20, 76);
    }

private:
    static constexpr int channelsTop = Curve::Faceplate::Layout::tabsTop + 29, wellTop = channelsTop + 27, wellHeight = 90,
                         knobTop = wellTop + wellHeight + 8, panelBottom = knobTop + 102;
    static constexpr int baseWidth = 520, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    int getIndex (const char* id) const { return node.getParameterFor (id).getIndex(); }

    /** The controls on the panel for the amp and channel shown, left to right. An empty name leaves a slot. */
    std::vector<const char*> getRow() const
    {
        const int model = shown[0], channel = shown[1];
        if (model == GuitarAmpNode::american85)
            return channel == 0 ? std::vector<const char*> { "volume", "treble", "middle", "bass", "reverb", "speed", "intensity" }
                                : std::vector<const char*> { "volume", "treble", "middle", "bass" };
        if (model == GuitarAmpNode::american100)
            return shownTremolo ? std::vector<const char*> { "gain", "treble", "middle", "bass", "presence", "master", "reverb", "speed", "intensity" }
                                : std::vector<const char*> { "gain", "treble", "middle", "bass", "presence", "master", "reverb" };
        if (model == GuitarAmpNode::british80)
            return { "volume", "lowCut", "bass", "treble", "boost", "master80" };
        if (model == GuitarAmpNode::british30)
            switch (channel)
            {
                case GuitarAmpNode::bright:  return { "volume1", "treble", "bass", "cut" };
                case GuitarAmpNode::normal:  return { "volume2", "cut" };
                case GuitarAmpNode::vibTrem: return { "vibTremVolume", "switches", "", "vibTremDepth", "cut" };
                default:                     return { "volume1", "volume2", "treble", "bass", "cut" };
            }
        std::vector<const char*> row;
        if (channel != GuitarAmpNode::normal) row.push_back ("volume1");
        if (channel != GuitarAmpNode::bright) row.push_back ("volume2");
        row.insert (row.end(), { "treble", "middle", "bass", "presence" });
        return row;
    }

    std::array<int, 2> getShown() const
    {
        const int model = node.getModel();
        return { model, getIndex (model == GuitarAmpNode::british30 ? "channel30" : model == GuitarAmpNode::american85 ? "channel85" : model == GuitarAmpNode::american100 ? "mode100" : model == GuitarAmpNode::british80 ? "circuit80" : "jacks") };
    }

    /** Only the controls that the amp and its channel have. */
    void showControls()
    {
        shown = getShown();
        shownTremolo = getIndex ("tremolo") != 0;
        const int model = shown[0], channel = shown[1];
        for (auto& [id, k] : knobs)
            if (id != "input" && id != "output")
                showKnob (id, id == "attenuator" && model == GuitarAmpNode::british100);
        for (const auto* id : getRow())
            if (id[0] != 0 && juce::String (id) != "switches")
                showKnob (id, true);

        showGroup (jacks, model == GuitarAmpNode::british100);
        showGroup (circuit, model == GuitarAmpNode::british100);
        showGroup (sensitivity, model == GuitarAmpNode::british100 && channel != GuitarAmpNode::bridged);
        showGroup (plugInto, model <= GuitarAmpNode::british30 && channel == GuitarAmpNode::bridged);
        showGroup (channel30, model == GuitarAmpNode::british30);
        showGroup (bypassCap, model == GuitarAmpNode::british30 && (channel == GuitarAmpNode::bright || channel == GuitarAmpNode::bridged));
        for (auto* g : { &vibTrem, &vibTremSpeed })
            showGroup (*g, model == GuitarAmpNode::british30 && channel == GuitarAmpNode::vibTrem);
        showGroup (channel85, model == GuitarAmpNode::american85);
        showGroup (bright, model == GuitarAmpNode::american85);
        showGroup (tremolo, model == GuitarAmpNode::american100 || (model == GuitarAmpNode::american85 && channel == ComboDsp::American85Controls::vibrato));
        showGroup (mode100, model == GuitarAmpNode::american100);
        showGroup (rectifier, model == GuitarAmpNode::american100);
        showGroup (circuit80, model == GuitarAmpNode::british80);

        const auto colour = accentColours[juce::jlimit (0, 4, model)];
        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            k->slider.setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
        }
        for (auto* g : { &models, &jacks, &channel30, &channel85, &mode100, &circuit80, &vibTrem, &vibTremSpeed, &bright, &rectifier, &tremolo, &circuit, &sensitivity, &bypassCap, &plugInto, &oversampling })
            for (auto* b : g->buttons)
                b->setColour (juce::TextButton::buttonOnColourId, colour);

        // The channels, a level under the models, as Drive's circuits: only names, the chosen one's on a tint
        for (auto* g : { &jacks, &channel30, &channel85, &mode100, &circuit80 })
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
        for (const auto* id : { "model", "jacks", "channel30", "channel85", "mode100", "rectifier", "gain", "master", "circuit", "sensitivity", "bypassCap", "plugInto", "volume1", "volume2", "volume", "vibTremVolume", "bright", "vibTrem",
                                "treble", "middle", "bass", "presence", "cut", "attenuator", "circuit80", "lowCut", "boost", "master80" })
            key.push_back (node.getParameterFor (id).getValue());
        return key;
    }

    /** The amp's response to a quiet sound, worked out on the worker by the amp as set, around its
        average, so it's the tone that's seen. */
    void requestPicture()
    {
        shownKey = pictureKey();
        auto american = node.getAmerican85Controls();
        american.reverb = 0.0;
        american.vibratoOn = false;
        auto highGain = node.getAmerican100Controls();
        highGain.reverb = 0.0;
        highGain.tremolo = false;
        const int model = node.getModel();
        worker.request ([model, head = node.getControls(), british = node.getBritish30Controls(), american, highGain, seventies = node.getBritish80Controls(), this]
        {
            constexpr double low = Curve::Faceplate::GraphPanel::spectrumLowHz, high = Curve::Faceplate::GraphPanel::spectrumHighHz;
            auto response = model == GuitarAmpNode::british30  ? ComboDsp::previewResponse<ComboDsp::British30> (british, low, high, 160)
                          : model == GuitarAmpNode::american85 ? ComboDsp::previewResponse<ComboDsp::American85> (american, low, high, 160)
                          : model == GuitarAmpNode::american100 ? ComboDsp::previewResponse<ComboDsp::American100> (highGain, low, high, 160)
                          : model == GuitarAmpNode::british80 ? ComboDsp::previewResponse<ComboDsp::British80> (seventies, low, high, 160)
                                                               : AmpDsp::previewResponse (head, low, high, 160);
            return std::function<void()> ([this, model, db = std::move (response)]
            {
                double sum = 0.0;
                for (const double v : db)
                    sum += v;
                const double middle = sum / (double) db.size();
                std::vector<float> line;
                for (const double v : db)
                    line.push_back ((float) (v - middle));
                graph.setSpectrum ({ { std::move (line), "tone, played quietly" } }, accentColours[juce::jlimit (0, 4, model)], {}, -30.0f, 24.0f);
            });
        });
    }

    void timerCallback() override
    {
        if (getShown() != shown || (shown[0] == GuitarAmpNode::american100 && (getIndex ("tremolo") != 0) != shownTremolo))
            showControls();
        if (pictureKey() != shownKey)
            requestPicture();
    }

    GuitarAmpNode& node;
    Curve::Faceplate::GraphPanel graph;
    std::vector<float> shownKey;
    std::array<int, 2> shown {};   // the model and its channel
    bool shownTremolo = false;     // American 100 shows Speed and Intensity only with it on
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    juce::Label titleLabel;
    Group models, jacks, channel30, channel85, mode100, circuit80, rectifier, vibTrem, vibTremSpeed, bright, tremolo, circuit, sensitivity, bypassCap, plugInto, oversampling;
    InternalButtonBinding bypassBinding { node.getBypassParam(), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

juce::AudioProcessorEditor* GuitarAmpNode::createEditor()
{
    return new GuitarAmpEditor (*this);
}
