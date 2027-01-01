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

// The Granular plug-in's window. The panel: Mode and the Speeds, a picture of the pieces two notes give,
// Time (or its note value, with Sync), Density, Repeats, Envelope, Slide (Loops) or Order (Slicer), and Mix; under them, Sync
// and Reverse, with Per Note and Shuffle (Slicer) or Mute Dry (Stutter). Below the panel, what's on the
// pieces alone: Crush, Filter, Resonance, the vibrato's Rate and Depth, Reverb and its Type, and Level; then Hold and On footswitches.

#include "GranularNode.h"
#include "ScalingEditor.h"
#include "FaceplateGraph.h"
#include "ParameterControls.h"
#include "../UI/CurveColours.h"

namespace
{
/** Every piece as a bar: along by when it sounds, up by its pitch, stronger the louder it is; the two notes
    they're made from marked. */
class PiecesView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PiecesView (juce::Colour c) : colour (c)    { setTooltip ("What two notes, at the gray lines, would give: along by time, up by speed"); }

    void setPreview (GranularDsp::Preview p)
    {
        preview = std::move (p);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced (8.0f, 6.0f);
        const auto names = area.removeFromLeft (30.0f);
        const auto xOf = [&] (double seconds) { return area.getX() + area.getWidth() * (float) (seconds / GranularDsp::Preview::seconds); };
        // Two octaves up at the top, one down at the bottom, or two where Slide goes on down
        const auto yOf = [&] (double octaves) { return juce::jmap ((float) octaves, 2.5f, -1.5f, area.getY(), area.getBottom()); };

        g.setFont (juce::FontOptions (9.0f));
        for (int octave = -1; octave <= 2; ++octave)
        {
            const float y = yOf (octave);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            const char* const speeds[] { "1/2x", "1x", "2x", "4x" };
            g.drawText (speeds[octave + 1], names.withY (y - 6.0f).withHeight (12.0f), juce::Justification::centredLeft, false);
        }

        for (double note : GranularDsp::Preview::notes)
        {
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.fillRect (xOf (note) - 0.5f, area.getY(), 1.5f, area.getHeight());
        }

        float loudest = 0.01f;
        for (const auto& b : preview.bars)
            loudest = juce::jmax (loudest, b.level);

        // Side by side in the space around their pitch, by how far left or right they are
        const float lane = area.getHeight() / 4.0f;
        for (const auto& b : preview.bars)
        {
            const float left = xOf (b.from), right = juce::jmin (area.getRight(), xOf (b.to));
            if (right <= left)
                continue;
            const float strength = std::sqrt (b.level / loudest);
            const float y = yOf (juce::jlimit (-1.4, 2.4, b.octaves)) + b.pan * lane * 0.4f;
            g.setColour (colour.withAlpha (0.12f + 0.68f * strength));
            g.fillRoundedRectangle (left, y - 1.5f, juce::jmax (1.5f, right - left - 1.0f), 3.0f, 1.0f);
        }
    }

private:
    const juce::Colour colour;
    GranularDsp::Preview preview;
};
} // namespace

//==============================================================================
class GranularEditor final : public Curve::ScalingEditor,
                             private Curve::ParameterControls,
                             private juce::Timer
{
public:
    explicit GranularEditor (GranularNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          ParameterControls (content, [&owner] (const juce::String& id) -> InternalParameter& { return owner.getControl (id); }, 72),
          node (owner)
    {
        titleLabel.setText ("Granular", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        makeGroup (modes, "mode", {}, GranularNode::modeNames, 1, { "Short loops of what you just played, overlapping",
                                                                    "A wash of many small pieces of what you just played",
                                                                    "What you just played, cut up into a repeating pattern",
                                                                    "Each note brings back the last few, ringing on",
                                                                    "The latest note, sustained",
                                                                    "Bursts of stutters and rearranged slices" });
        showGroup (modes, true);
        for (auto* b : modes.buttons)
            b->setColour (juce::TextButton::buttonOnColourId, accent);

        addKnob ("time", "Time", "How long the pieces are");
        addKnob ("division", "Time", "How long the pieces are, as a note value");
        addKnob ("density", "Density", "How many pieces sound at once");
        addKnob ("repeats", "Repeats", "How long they go on for");
        addKnob ("envelope", "Envelope", "Left swells each piece in, right plucks it");
        addKnob ("slide", "Slide", "Slides between the speeds chosen; higher is faster");
        addKnob ("order", "Order", "Which slices play when: each number is its own pattern");
        addKnob ("mix", "Mix", "Balance of dry sound and pieces");
        addKnob ("crush", "Crush", "Makes the pieces rough and digital");
        addKnob ("filter", "Filter", "Cuts highs from the pieces. Off at maximum");
        addKnob ("resonance", "Resonance", "Emphasizes the sound at the Filter's cutoff");
        addKnob ("rate", "Rate", "Vibrato speed");
        addKnob ("depth", "Depth", "How far the pieces waver in pitch");
        addKnob ("reverb", "Reverb", "Reverb on the pieces, not on the dry sound");
        addKnob ("reverbType", "Reverb Type", "The kind of reverb");
        addKnob ("level", "Level", "How loud the pieces are");
        for (auto& [id, k] : knobs)
        {
            k->slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
            k->slider.setColour (juce::Slider::thumbColourId, accent.brighter (0.3f));
        }
        showKnobs (true, { "density", "repeats", "envelope", "mix", "crush", "filter", "resonance", "rate", "depth", "reverb", "reverbType", "level" });
        for (const auto* id : panelKnobs)
            knobs[id]->slider.setLookAndFeel (&studioLook);

        addToggle ("sync", "Sync", "Follows the tempo: Time becomes a note value");
        addToggle ("reverse", "Reverse", "Plays the pieces backwards");
        addToggle ("perNote", "Per Note", "Cuts at each note you played, not on the beat");
        addToggle ("muteDry", "Mute Dry", "Bursts replace your playing instead of sounding over it");
        for (auto& [id, t] : toggles)
            t->button.setColour (juce::ToggleButton::tickColourId, accent);
        toggles["sync"]->button.setVisible (true);
        toggles["reverse"]->button.setVisible (true);

        // Another at random, never the same again
        shuffle.setButtonText ("Shuffle");
        shuffle.setTooltip ("Picks another Order at random");
        shuffle.onClick = [this]
        {
            auto& order = node.getControl ("order");
            const int others = juce::Random::getSystemRandom().nextInt (GranularDsp::maxOrders - 1) + 1;
            order.beginChangeGesture();
            order.set ((float) (1 + (order.getIndex() - 1 + others) % GranularDsp::maxOrders));
            order.endChangeGesture();
        };
        content.addChildComponent (shuffle);

        speedsLabel.setText ("Speeds", juce::dontSendNotification);
        styleCaption (speedsLabel);
        speedsLabel.setJustificationType (juce::Justification::centredRight);
        content.addAndMakeVisible (speedsLabel);
        const std::array<const char*, 4> speedNames { "1/2x", "1x", "2x", "4x" };
        const std::array<const char*, 4> speedTips { "Pieces at half speed, an octave down", "Pieces as they were played",
                                                     "Pieces at double speed, an octave up", "Pieces at four times the speed, two octaves up" };
        for (size_t i = 0; i < speeds.size(); ++i)
        {
            auto& b = speeds[i];
            b.setButtonText (speedNames[i]);
            b.setTooltip (speedTips[i]);
            b.setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.3f));
            b.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            content.addAndMakeVisible (b);
        }

        // Hold is played, not set: a footswitch of its own, lit while something's held
        holdSwitch.setTooltip ("Keep the effect going on one note, and play over it dry");
        showHold();
        content.addAndMakeVisible (holdSwitch);

        graph.setColour (accent);
        content.addAndMakeVisible (graph);
        graph.toBack();
        content.addAndMakeVisible (pieces);

        modes.binding->onParameterChanged = [this] { showControls(); };
        toggles["sync"]->binding->onParameterChanged = [this] { showControls(); };
        knobs["depth"]->binding->onParameterChanged = [this] { showUnused(); };
        knobs["reverb"]->binding->onParameterChanged = [this] { showUnused(); };
        knobs["filter"]->binding->onParameterChanged = [this] { showUnused(); };

        setAccent (accent);
        setCompactName ("Granular");
        setBaseSizes ({ baseWidth, baseHeight }, {}, liveWideSize (3, 2), liveNarrowSize (3, 2));
        openAtBaseSize();
        showControls();
        requestPicture();
        startTimerHz (15);
    }

    ~GranularEditor() override
    {
        stopTimer();
        for (const auto* id : panelKnobs)
            knobs[id]->slider.setLookAndFeel (nullptr);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace Layout = Curve::Faceplate::Layout;
        const auto live = [this] (const char* id) -> std::pair<juce::Slider&, juce::Label&> { return { knobs[id]->slider, knobs[id]->label }; };
        if (isReduced())
        {
            const auto time = live ("time"), division = live ("division"), density = live ("density"), mix = live ("mix");
            layoutLiveControls ({ { { time.first, time.second }, { division.first, division.second } },
                                  { { density.first, density.second } },
                                  { { mix.first, mix.second } } },
                                { &holdSwitch });
            return;
        }

        const int width = content.getWidth();
        titleLabel.setBounds (Layout::title (width));
        placeGroup (modes, 14, 46, 6 * 74, 24);
        for (size_t i = 0; i < speeds.size(); ++i)
            speeds[i].setBounds (width - 14 - (4 - (int) i) * 46 + 2, 46, 44, 24);
        speedsLabel.setBounds (width - 14 - 4 * 46 - 70, 46, 64, 24);

        graph.setBounds (content.getLocalBounds());
        const auto well = Layout::well (width, 78, 96);
        graph.setAreas (Layout::panel (width, panelBottom), well);
        pieces.setBounds (well);

        // Six across, or without Slide or Order five, centered
        const int mode = node.getControl ("mode").getIndex();
        const bool six = mode == GranularDsp::loops || mode == GranularDsp::slicer;
        const int pitch = (width - 20) / 6;
        const auto spread = [&] (const char* id, int column)
        {
            const int shift = six ? 0 : (column < 5 ? pitch / 2 : -pitch / 2);
            placeKnob (id, 10 + column * pitch + (pitch - slotWidth) / 2 + shift, knobsTop, slotWidth);
        };
        spread ("time", 0);
        spread ("division", 0);
        spread ("density", 1);
        spread ("repeats", 2);
        spread ("envelope", 3);
        spread ("slide", 4);
        spread ("order", 4);
        spread ("mix", 5);

        const auto centre = [this] (const char* id) { return knobs[id]->slider.getBounds().getCentreX(); };
        toggles["sync"]->button.setBounds (centre ("time") - 36, switchesTop, 72, 22);
        toggles["reverse"]->button.setBounds (centre ("envelope") - 46, switchesTop, 92, 22);
        shuffle.setBounds (centre ("order") - 32, switchesTop, 64, 22);
        for (const auto* id : { "perNote", "muteDry" })
            toggles[id]->button.setBounds (centre ("density") - 48, switchesTop, 96, 22);

        int x = 12;
        for (const auto* id : { "crush", "filter", "resonance", "rate", "depth", "reverb", "reverbType", "level" })
        {
            placeKnob (id, x, panelBottom + 8, belowSlot, Layout::ownKnobHeight);
            x += belowSlot;
        }
        holdSwitch.setBounds (Layout::footswitch (width, panelBottom, 1));
    }

private:
    static constexpr int slotWidth = 92, belowSlot = 72, knobsTop = 180, switchesTop = 282, panelBottom = 314;
    static constexpr int baseWidth = 760, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr std::array<const char*, 8> panelKnobs { "time", "division", "density", "repeats", "envelope", "slide", "order", "mix" };
    const juce::Colour accent { 0xffc58ad0 };   // a soft orchid

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    void showControls()
    {
        const bool synced = node.getControl ("sync").isOn();
        showKnob ("time", ! synced);
        showKnob ("division", synced);
        if (! isReduced())
        {
            const int mode = node.getControl ("mode").getIndex();
            showKnob ("slide", mode == GranularDsp::loops);
            showKnob ("order", mode == GranularDsp::slicer);
            shuffle.setVisible (mode == GranularDsp::slicer);
            toggles["perNote"]->button.setVisible (mode == GranularDsp::slicer);
            toggles["muteDry"]->button.setVisible (mode == GranularDsp::stutter);
            layoutContent();
        }
        showUnused();
        showTexts();
    }

    /** What does nothing yet, dim: Resonance without Filter, Rate without Depth, Reverb's Type without Reverb. */
    void showUnused()
    {
        const auto dim = [this] (const char* id, bool used)
        {
            knobs[id]->slider.setAlpha (used ? 1.0f : 0.45f);
            knobs[id]->label.setAlpha (used ? 1.0f : 0.45f);
        };
        dim ("resonance", node.getControl ("filter").get() < (float) GranularDsp::maxFilterHz);
        dim ("rate", node.getControl ("depth").get() > 0.0f);
        dim ("reverbType", node.getControl ("reverb").get() > 0.0f);
    }

    /** What Density and Repeats come to depends on Mode and Time, and the note's length on the tempo. */
    void showTexts()
    {
        // Each mode's own
        struct Tips { const char* time; const char* densityName; const char* density; const char* repeatsName; const char* repeats; };
        static constexpr std::array<Tips, GranularDsp::numModes> tips { {
            { "How long each loop is", "Loops", "How many loops play at once", "Repeats", "How many times each loop plays" },
            { "How long the pieces are", "Density", "How many pieces sound at once, and from how far back", "Decay", "How long the wash lasts after you stop" },
            { "How long each step is", "Steps", "How many steps the pattern has", "Repeats", "How many times the pattern plays" },
            { "How far apart the notes are", "Notes", "How many notes are in each trail", "Repeats", "How many times each trail plays" },
            { "How long the overlapping pieces are", "Motion", "How much the sound moves", "Decay", "How long it lasts after you stop" },
            { "How long a burst is", "Scramble", "How much the slices are rearranged", "Chance", "How often bursts come" } } };
        const auto& tip = tips[(size_t) juce::jlimit (0, (int) tips.size() - 1, node.getControl ("mode").getIndex())];
        knobs["time"]->slider.setTooltip (tip.time);
        knobs["division"]->slider.setTooltip (juce::String (tip.time) + ", as a note value");
        knobs["density"]->slider.setTooltip (tip.density);
        knobs["density"]->label.setText (tip.densityName, juce::dontSendNotification);
        knobs["repeats"]->label.setText (tip.repeatsName, juce::dontSendNotification);
        knobs["repeats"]->slider.setTooltip (tip.repeats);

        knobs["density"]->slider.updateText();
        knobs["repeats"]->slider.updateText();
        const double seconds = node.getSyncedSeconds();
        knobs["division"]->label.setText ("Time  " + (node.isSyncTooLong() ? juce::String ("4 s (max)")
                                                        : seconds < 1.0 ? juce::String (juce::roundToInt (seconds * 1000.0)) + " ms"
                                                                        : juce::String (seconds, 2) + " s"),
                                          juce::dontSendNotification);
    }

    /** What shapes the picture, to see when it needs working out again. */
    std::vector<double> pictureKey() const
    {
        const auto c = node.getControls();
        return { (double) c.mode, c.timeSeconds, c.density, c.repeats, c.envelope, (double) c.speeds, c.slide, c.reverse ? 1.0 : 0.0, c.perNote ? 1.0 : 0.0, (double) c.order,
                 node.isSyncTooLong() ? 1.0 : 0.0 };
    }

    void requestPicture()
    {
        shownKey = pictureKey();
        worker.request ([this, controls = node.getControls()]
        {
            auto worked = GranularDsp::preview (controls);
            return std::function<void()> ([this, preview = std::move (worked)] { pieces.setPreview (preview); });
        });
    }

    /** Its lamp blinks while it's on and waits for a note. With the effect off there's nothing to hold. */
    void showHold()
    {
        const bool off = node.getControl ("bypass").isOn();
        const bool waiting = ! off && node.getControl ("hold").isOn() && ! node.isHolding();
        const bool dark = off || (waiting && (juce::Time::getMillisecondCounter() / 300) % 2 == 0);
        holdSwitch.setLedColour (dark ? holdColour.withMultipliedBrightness (0.2f) : holdColour);
        holdSwitch.setEnabled (! off);
        if (const float alpha = off ? 0.4f : 1.0f; ! juce::approximatelyEqual (holdSwitch.getAlpha(), alpha))
            holdSwitch.setAlpha (alpha);
        const juce::String caption = off ? "Hold" : waiting ? "Waiting" : "Held";
        if (std::exchange (holdCaption, caption) != caption)
            holdSwitch.setLitWhenToggled (true, caption, "Hold");
    }

    void timerCallback() override
    {
        showHold();

        if (pictureKey() != shownKey)
        {
            showTexts();
            requestPicture();
        }
    }

    GranularNode& node;
    Curve::Faceplate::GraphPanel graph;
    PiecesView pieces { accent };
    std::vector<double> shownKey;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };
    Curve::BypassSwitch holdSwitch;
    const juce::Colour holdColour { 0xffbfe3ff };
    juce::String holdCaption;
    juce::TextButton shuffle;
    juce::Label titleLabel, speedsLabel;
    Group modes;
    std::array<juce::TextButton, 4> speeds;

    InternalButtonBinding halfBinding   { node.getControl ("half"), speeds[0] };
    InternalButtonBinding normalBinding { node.getControl ("normal"), speeds[1] };
    InternalButtonBinding doubleBinding { node.getControl ("double"), speeds[2] };
    InternalButtonBinding quadBinding   { node.getControl ("quad"), speeds[3] };
    InternalButtonBinding holdBinding   { node.getControl ("hold"), holdSwitch };
    InternalButtonBinding bypassBinding { node.getControl ("bypass"), bypassSwitch };

    // Last, so it stops before anything its results use goes
    Curve::Faceplate::PreviewWorker worker;
};

juce::AudioProcessorEditor* GranularNode::createEditor()
{
    return new GranularEditor (*this);
}
