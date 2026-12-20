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
#include "../UI/CurveColours.h"
#include "../UI/OutputMeter.h"
#include "../UI/TransportControls.h"
#include "../UI/ZoomableEditor.h"

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();
juce::String getCurrentPresetName();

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
        setTooltip ("Output level");
    }

    ~OutputLevel() override
    {
        OutputMeter::setEnabled (false, OutputMeter::transportTool);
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
        OutputMeter::read (peaks[0], peaks[1], OutputMeter::transportTool);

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
        OutputMeter::setEnabled (canNowBeSeen, OutputMeter::transportTool);

        for (auto& level : levels)
            level.reset();
    }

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
        g.setFont (juce::FontOptions (juce::jlimit (13.0f, 26.0f, r.getHeight() * 0.65f)).withStyle ("Bold"));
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
/*  The tempo and transport, then the output switches, the volume and the level: on one row, or
    on two in a narrower window, so it fits a stage layout either way.
*/
class TransportEditor final : public juce::AudioProcessorEditor,
                              public Curve::ZoomableEditor
{
public:
    explicit TransportEditor (TransportNode& n) : AudioProcessorEditor (n)
    {
        if (auto* graph = getCurrentPluginGraph())
        {
            transport = std::make_unique<CurveControls::TransportStrip> (*graph, [] { return getCurrentMidiEngine(); });
            addAndMakeVisible (*transport);
        }

        addAndMakeVisible (presetName);
        addAndMakeVisible (output);
        addAndMakeVisible (level);

        setResizable (true, false);
        setResizeLimits (160, 52, 1400, 600);
        setSize (getZoomSize().x, getZoomSize().y);
    }

    // So the node makes a new editor next time, rather than reporting this one as still open, which
    // left the window it opened next with JUCE's empty generic editor
    ~TransportEditor() override
    {
        processor.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { oneRowWidth, 88 }; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (padding, 10);

        // The preset's name across the top, if there's room for it above a row of controls, e.g.
        // not in a window sized before it was there
        const auto nameHeight = juce::jlimit (20, 40, r.getHeight() / 4);
        presetName.setVisible (r.getHeight() >= nameHeight + nameGap + 30);

        if (presetName.isVisible())
        {
            presetName.setBounds (r.removeFromTop (nameHeight));
            r.removeFromTop (nameGap);
        }

        // The level down the right, the height of the rows
        level.setBounds (r.removeFromRight (levelWidth));
        r.removeFromRight (12);

        const auto stack = [this] (bool shouldStack)
        {
            if (transport != nullptr)
                transport->setStacked (shouldStack);

            output.setStacked (shouldStack);
        };

        // One row if it's wide enough, unless it's tall enough for two larger ones
        if (getWidth() >= oneRowWidth && r.getHeight() < 2 * 34 + 6)
        {
            stack (false);
            const auto row = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 34));

            if (transport != nullptr)
                transport->setBounds (row.withWidth (transportWidth));

            output.setBounds (row.withTrimmedLeft (transportWidth + 16));
            return;
        }

        // Too narrow for the output's switches and volume side by side, and tall enough: four rows,
        // the transport's two above the output's
        const bool narrow = r.getWidth() < 3 * CurveControls::OutputStrip::switchWidth + 8 + CurveControls::OutputStrip::volumeWidth
                         && r.getHeight() >= 4 * 24 + 3 * 6;
        const auto rows = narrow ? 4 : 2;
        stack (narrow);

        // Rows as tall as there's room for, up to a limit, larger as they're taller, and as wide as
        // the window, centred down it if it's taller still
        const auto gap = juce::jlimit (6, 14, r.getHeight() / (6 * rows));
        const auto rowHeight = juce::jmin (maxRowHeight, (r.getHeight() - (rows - 1) * gap) / rows);
        r = r.withSizeKeepingCentre (r.getWidth(), rows * rowHeight + (rows - 1) * gap);
        level.setBounds (level.getBounds().withY (r.getY()).withHeight (r.getHeight()));

        const auto stripHeight = (rows / 2) * rowHeight + (rows / 2 - 1) * gap;
        auto top = r.removeFromTop (stripHeight);
        r.removeFromTop (gap);

        if (transport != nullptr)
            transport->setBounds (narrow || rowHeight > 34 ? top : top.withWidth (juce::jmin (top.getWidth(), transportWidth)));

        output.setBounds (r.removeFromTop (stripHeight));
    }

private:
    static constexpr int maxRowHeight = 60, nameGap = 6;
    static constexpr int padding = 12, transportWidth = 220 + CurveControls::TransportStrip::signatureWidth + 6, levelWidth = 12;
    static constexpr int oneRowWidth = 2 * padding + transportWidth + 16
                                     + 3 * CurveControls::OutputStrip::switchWidth + 8 + CurveControls::OutputStrip::volumeWidth + 70
                                     + 12 + levelWidth;

    std::unique_ptr<CurveControls::TransportStrip> transport;
    PresetName presetName;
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
