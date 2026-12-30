/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#include "TransportNode.h"
#include "MeterDisplay.h"
#include "../UI/BeatLights.h"
#include "../UI/CurveColours.h"
#include "../UI/OutputMeter.h"
#include "../UI/TransportControls.h"
#include "ScalingEditor.h"

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();
juce::String getCurrentPresetName();
double getPlaybackDelaySeconds();

namespace
{
//==============================================================================
// Curve's output level, as the menu bar panel's meter shows it: left and right, falling back
// gently after a peak
class OutputLevel final : public MeterDisplay,
                          public juce::SettableTooltipClient
{
public:
    OutputLevel()
    {
        numOpen[reader == OutputMeter::transportTool ? 0 : 1]++;
        setTooltip ("Output level");
    }

    ~OutputLevel() override
    {
        OutputMeter::setEnabled (false, reader);
        numOpen[reader == OutputMeter::transportTool ? 0 : 1]--;
    }

    void paint (juce::Graphics& g) override
    {
        const auto gap = 2.0f;
        const auto width = ((float) getWidth() - gap) / 2.0f;

        for (int side = 0; side < 2; ++side)
        {
            const auto bar = juce::Rectangle<float> ((float) side * (width + gap), 0.0f, width, (float) getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.1f));
            g.fillRoundedRectangle (bar, 2.0f);

            const auto db = levels[side].get();
            const auto fraction = fractionOf (db);

            if (fraction <= 0.0f)
                continue;

            g.setColour (db > dangerDb ? Curve::Colours::danger
                       : db > warningDb ? Curve::Colours::warning
                                        : Curve::Colours::success);
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * fraction), 2.0f);
        }
    }

private:
    static constexpr float floorDb = -60.0f, topDb = 6.0f, fallPerSecond = 45.0f;
    static constexpr float warningDb = -12.0f, dangerDb = -3.0f;

    static float fractionOf (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - floorDb) / (topDb - floorDb));
    }

    void readMeter() override
    {
        float peaks[2];
        OutputMeter::read (peaks[0], peaks[1], reader);

        // No higher than the top, from which it falls, so a loud peak doesn't hold it there
        for (int side = 0; side < 2; ++side)
            levels[side].update (juce::jmin (topDb, juce::Decibels::gainToDecibels (peaks[side], floorDb)));
    }

    void addDrawn (DrawnState& state) const override
    {
        for (const auto& level : levels)
        {
            addPixels (state, fractionOf (level.get()) * (float) getHeight());
            state.add (level.get() > dangerDb ? 2 : level.get() > warningDb ? 1 : 0);
        }
    }

    // Nothing's measured for it while it can't be seen
    void seenChanged (bool canNowBeSeen) override
    {
        OutputMeter::setEnabled (canNowBeSeen, reader);

        for (auto& level : levels)
            level.reset();
    }

    // One each for the preset's Transport and the master's, whichever opened first
    static inline int numOpen[2] {};
    const OutputMeter::Reader reader = numOpen[0] == 0 ? OutputMeter::transportTool : OutputMeter::secondTransportTool;

    MeterBallistics::FallingLevel levels[2] { { floorDb, fallPerSecond }, { floorDb, fallPerSecond } };
};

//==============================================================================
// The loaded preset's name, and the master preset's, as the macOS menu bar has them, so they show
// in a stage layout with the editor closed. Only shown: presets are switched from the menu bar icon
// or the editor
class PresetName final : public juce::Component,
                         private juce::Timer
{
public:
    PresetName()
    {
        setInterceptsMouseClicks (false, false);
        timerCallback();
        startTimerHz (4);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (0.75f * r.getHeight()).withStyle ("Bold"));
        g.drawText (name, r, juce::Justification::centredLeft, true);
    }

private:
    void timerCallback() override
    {
        if (auto now = getCurrentPresetName(); now != name)
        {
            name = std::move (now);
            repaint();
        }
    }

    juce::String name;
};

//==============================================================================
// The beats of the bar, the one that's heard lit, to keep time by without a click
class BeatLights final : public juce::Component,
                         private juce::Timer
{
public:
    BeatLights()
    {
        setInterceptsMouseClicks (false, false);
        update();
        startTimerHz (30);
    }

    /** Called when the time signature has another number of beats, which takes another width. */
    std::function<void()> onBeatsChanged;

    int getWidthFor (int height) const
    {
        return juce::roundToInt (lightSize (height) * (float) shown.beatsPerBar + maxGap * (float) (shown.beatsPerBar - 1));
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        Curve::drawBeatLights (g, r.withSizeKeepingCentre (r.getWidth(), lightSize (getHeight())), shown.beatsPerBar, shown.beat, maxGap, true);
    }

private:
    static constexpr float maxGap = 4.0f;
    static float lightSize (int height)    { return 0.65f * (float) height; }

    void timerCallback() override
    {
        if (MeterView::canBeSeen (*this))
            update();
    }

    void update()
    {
        auto* graph = getCurrentPluginGraph();

        if (graph == nullptr)
            return;

        const auto now = graph->getTransport().getBeatHeard (getPlaybackDelaySeconds());
        const bool otherBeats = now.beatsPerBar != shown.beatsPerBar;

        if (! otherBeats && now.beat == shown.beat)
            return;

        shown = now;
        repaint();

        if (otherBeats && onBeatsChanged != nullptr)
            onBeatsChanged();
    }

    HostTransport::Beat shown;
};

//==============================================================================
/*  The preset's name and the beat over the tempo and transport, then the output switches, the volume and the
    level: on one row, or on two in a narrower window, at the sizes the editor's top bar has them,
    scaled to the window. In a longer one, the volume and tempo are longer; in a taller one, the
    rows are taller, until there's room for two.
*/
class TransportEditor final : public Curve::ScalingEditor
{
public:
    explicit TransportEditor (TransportNode& n)
        : ScalingEditor (n, oneRowSize.x, oneRowSize.y, Bypass::none),
          node (n)
    {
        if (auto* graph = getCurrentPluginGraph())
        {
            transport = std::make_unique<CurveControls::TransportStrip> (*graph, [] { return getCurrentMidiEngine(); });
            content.addAndMakeVisible (*transport);
        }

        content.addAndMakeVisible (presetName);
        content.addAndMakeVisible (beatLights);
        beatLights.onBeatsChanged = [this] { layoutContent(); };
        content.addAndMakeVisible (output);
        content.addAndMakeVisible (level);

        setBaseSizes (oneRowSize, twoRowSize);

        // One row stretches down as far as two rows stretch across, so one or the other fills any window
        setStretch ({ 1.7f, 1.5f }, { 1.7f, 1.25f });
        static_assert ((float) oneRowSize.x / (1.5f * (float) oneRowSize.y) < 1.7f * (float) twoRowSize.x / (float) twoRowSize.y);
        openAtBaseSize();
    }

    // So the node makes a new editor next time, rather than reporting this one as still open, which
    // left the window it opened next with JUCE's empty generic editor
    ~TransportEditor() override
    {
        node.editorBeingDeleted (this);
    }

    // The window's title bar names it, and the preset's name is across the top
    bool hasTitleRow() const override { return false; }

    void layoutContent() override
    {
        const auto base = isNarrow() ? twoRowSize : oneRowSize;
        const int numRows = isNarrow() ? 2 : 1;
        const int spareWidth = juce::jmax (0, content.getWidth() - base.x), spareHeight = juce::jmax (0, content.getHeight() - base.y);

        // In a taller window, taller rows and a larger name, then room around them
        const int rowGrowth = juce::jmin (14, spareHeight / (2 * numRows)), nameGrowth = juce::jmin (6, spareHeight / 4);
        const int height = rowHeight + rowGrowth;
        auto r = content.getLocalBounds().reduced (padding, 10 + (spareHeight - numRows * rowGrowth - nameGrowth) / 2);

        // The name has at least half the row, however many beats there are
        auto top = r.removeFromTop (nameHeight + nameGrowth);
        beatLights.setBounds (top.removeFromRight (juce::jmin (top.getWidth() / 2, beatLights.getWidthFor (top.getHeight()))));
        top.removeFromRight (levelGap);
        presetName.setBounds (top);
        r.removeFromTop (gap);

        // The level down the right, the height of the rows
        level.setBounds (r.removeFromRight (levelWidth));
        r.removeFromRight (levelGap);

        if (transport != nullptr)
            transport->setStacked (false);

        output.setStacked (false);

        if (isNarrow())
        {
            if (transport != nullptr)
                transport->setBounds (r.removeFromTop (height));

            r.removeFromTop (gap);
            output.setBounds (r.removeFromTop (height));
            return;
        }

        if (transport != nullptr)
            transport->setBounds (r.removeFromLeft (transportWidth + rowGrowth + juce::jmin (60, spareWidth / 4)));

        r.removeFromLeft (16);
        output.setBounds (r);
    }

private:
    static constexpr int padding = 12, nameHeight = 18, gap = 6, rowHeight = 24, levelWidth = 10, levelGap = 10;
    static constexpr int transportWidth = 170 + CurveControls::TransportStrip::signatureWidth + 6;
    static constexpr int outputWidth = 3 * CurveControls::OutputStrip::switchWidth + 8 + CurveControls::OutputStrip::volumeWidth + 40;

    static constexpr juce::Point<int> oneRowSize { 2 * padding + transportWidth + 16 + outputWidth + levelGap + levelWidth,
                                                   2 * 10 + nameHeight + gap + rowHeight };
    static constexpr juce::Point<int> twoRowSize { 2 * padding + outputWidth + levelGap + levelWidth,
                                                   2 * 10 + nameHeight + gap + 2 * rowHeight + gap };

    TransportNode& node;
    std::unique_ptr<CurveControls::TransportStrip> transport;
    PresetName presetName;
    BeatLights beatLights;
    CurveControls::OutputStrip output;
    OutputLevel level;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportEditor)
};
}

//==============================================================================
juce::AudioProcessorEditor* TransportNode::createEditor()
{
    return new TransportEditor (*this);
}

void TransportNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = "The preset's tempo and transport, and Curve's output controls, in a window";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = getName();
    description.uniqueId = (int) uniqueId;
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 0;
}
