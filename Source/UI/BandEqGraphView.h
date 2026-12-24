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

#pragma once

#include <JuceHeader.h>
#include "CurveColours.h"
#include "../Calibration/AUNBandEQConverter.h"
#include "../Plugins/DrawnState.h"
#include "../Plugins/MidiLearnable.h"
#include "../Plugins/SpectrumTap.h"

namespace Curve
{

/**
    Curve's own view of Apple's Parametric EQ (AUNBandEQ), beside Apple's (see PluginWindow): its
    response as a graph, with a dot for each band that's on, and a list of the bands below.

    It works only through the audio unit's parameters, so it changes what Apple's view and the
    preset have. The curve is the audio unit's own (kAudioUnitProperty_FrequencyResponse), so it's
    what's heard, for every filter type, with the global gain. It's read again when a parameter
    changes, not polled.

    Behind the curve, the spectrum of what goes into the EQ, by default, or of what comes out, or
    both, on a scale of its own in dBFS on the right. Through the node's tap (see SpectrumTap), at
    the rate the EQ plays at, which it follows as the device's changes. It's analysed only while
    shown and the window can be seen: a timer at the meters' rate, stopped with the spectrum off.

    On the graph: drag a band's dot to change its frequency and gain; scroll or swipe on it, or
    pinch, to change its width; double-click an empty place to switch on a band there, or a dot to
    switch its band off. The list shows width as Q and as octaves, and either can be typed.
*/
class BandEqGraphView final : public juce::AudioProcessorEditor,
                              public juce::FileDragAndDropTarget,
                              private juce::AsyncUpdater,
                              private juce::AudioProcessorListener,
                              private juce::Timer
{
public:
    /** Switches the window to Apple's view. */
    std::function<void()> showPluginWindow;

    /** What the graph shows behind the response: the spectrum of what goes into the EQ, of what
        comes out, both, or neither. Input first, as it's the default. */
    enum class Spectrum { input = 0, off, output, both };

    /** Called when a spectrum's chosen from the view's menu, to keep it with the window's settings. */
    std::function<void()> onSpectrumChosen;

    /** Called when an EQ file's dropped on the view, to import it into this EQ. */
    std::function<void (const juce::File&)> onFileDropped;

    /** The node is the EQ's, for its spectrum; without one, there's none. */
    BandEqGraphView (juce::AudioProcessor& p, juce::AudioProcessorGraph::Node::Ptr eqNode)
        : juce::AudioProcessorEditor (p), node (std::move (eqNode))
    {
        addAndMakeVisible (graph);

        globalLabel.setText ("Global Gain", juce::dontSendNotification);
        globalLabel.setFont (juce::FontOptions (12.0f));
        globalLabel.setColour (juce::Label::textColourId, Colours::dimText);
        addAndMakeVisible (globalLabel);

        globalGain.setTooltip ("Gain after every band. Drag, or double-click to type");
        globalGain.getText = [this] { return formatGain (globalGainDb); };
        globalGain.onDragStart = [this] { beginGesture ({ AUNBandEQConverter::globalGainParam }); };
        globalGain.onDragEnd = [this] { endGestures(); };
        globalGain.onDrag = [this] (float dy, bool fine)
        {
            setParameter (AUNBandEQConverter::globalGainParam, globalGainDb - dy * (fine ? 0.025f : 0.1f));
        };
        globalGain.onTextEntered = [this] (const juce::String& t)
        {
            if (const auto v = parseNumber (t))
                setParameter (AUNBandEQConverter::globalGainParam, *v);
        };
        MidiLearnable::mark (globalGain);
        addAndMakeVisible (globalGain);

        hint.setText ("Double-click to add a band. Drag a dot to move it; scroll, swipe or pinch on it to change its width",
                      juce::dontSendNotification);
        hint.setFont (juce::FontOptions (11.0f));
        hint.setColour (juce::Label::textColourId, Colours::dimText);
        hint.setJustificationType (juce::Justification::centredRight);
        hint.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (hint);

        addAndMakeVisible (header);
        rowsView.setViewedComponent (&rowsHolder, false);
        rowsView.setScrollBarsShown (true, false);
        rowsView.setScrollBarThickness (8);
        addAndMakeVisible (rowsView);

        processor.addListener (this);
        mapParameters();
        refresh();
        setSpectrum (Spectrum::input);

        setResizable (true, false);
        setResizeLimits (minWidth, minHeight, 2400, 1600);
        setSize (defaultWidth, defaultHeight);
    }

    ~BandEqGraphView() override
    {
        stopTimer();
        endGestures();
        processor.removeListener (this);
        cancelPendingUpdate();
    }

    void setSpectrum (Spectrum newSpectrum)
    {
        spectrum = newSpectrum;
        updateSpectrumTapping();
        graph.repaint();
    }

    Spectrum getSpectrum() const noexcept   { return spectrum; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::canvas);
    }

    // An outline while a file that can be dropped is over the view
    void paintOverChildren (juce::Graphics& g) override
    {
        if (fileOver)
        {
            g.setColour (findColour (juce::TextEditor::focusedOutlineColourId));
            g.drawRect (getLocalBounds(), 2);
        }
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return onFileDropped != nullptr && files.size() == 1
                && juce::File (files[0]).hasFileExtension ("txt;csv;tsv;eq");
    }

    void fileDragEnter (const juce::StringArray&, int, int) override   { setFileOver (true); }
    void fileDragExit (const juce::StringArray&) override              { setFileOver (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        setFileOver (false);
        endGestures();

        if (onFileDropped != nullptr)
            onFileDropped (juce::File (files[0]));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (margin);

        auto bottom = area.removeFromBottom (24);
        globalLabel.setBounds (bottom.removeFromLeft (76));
        globalGain.setBounds (bottom.removeFromLeft (78).reduced (0, 2));
        bottom.removeFromLeft (12);
        hint.setBounds (bottom);
        area.removeFromBottom (6);

        // The list: as many rows as fit up to all of them, and the graph the rest, at least half
        const int listHeight = juce::jmin (headerHeight + rowHeight * (int) rows.size() + 2, area.getHeight() / 2);
        auto list = area.removeFromBottom (listHeight);
        area.removeFromBottom (6);
        graph.setBounds (area);

        header.setBounds (list.removeFromTop (headerHeight));
        rowsView.setBounds (list);
        layoutRows();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu (-1, {});
    }

private:
    //==============================================================================
    // The audio unit's filter types, in its order (see AudioUnitParameters.h)
    static juce::StringArray typeNames()
    {
        return { "Parametric", "Butterworth Low Pass", "Butterworth High Pass", "Resonant Low Pass", "Resonant High Pass",
                 "Band Pass", "Band Stop", "Low Shelf", "High Shelf", "Resonant Low Shelf", "Resonant High Shelf" };
    }

    static juce::StringArray shortTypeNames()
    {
        return { "Bell", "Low Pass", "High Pass", "Res. Low Pass", "Res. High Pass",
                 "Band Pass", "Notch", "Low Shelf", "High Shelf", "Res. Low Shelf", "Res. High Shelf" };
    }

    // Which types gain and width change (checked against the audio unit's own response)
    static bool usesGain (int type)     { return type == 0 || type >= 7; }
    static bool usesWidth (int type)    { return type == 0 || (type >= 3 && type <= 6) || type >= 9; }

    struct Band
    {
        bool on = false;
        int type = 0;
        float hz = 1000.0f, gainDb = 0.0f, octaves = 0.5f;
    };

    static juce::Colour bandColour (int band)
    {
        static const juce::Colour colours[] { juce::Colour (0xff60a5fa), juce::Colour (0xfff59e0b), juce::Colour (0xff4ade80),
                                              juce::Colour (0xfff472b6), juce::Colour (0xffa78bfa), juce::Colour (0xff2dd4bf),
                                              juce::Colour (0xfffb7185), juce::Colour (0xfffacc15) };
        return colours[band % 8];
    }

    //==============================================================================
    static juce::String formatHz (float hz)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";

        return (hz < 100.0f ? juce::String (hz, 1) : juce::String (juce::roundToInt (hz))) + " Hz";
    }

    static juce::String formatGain (float dB)
    {
        return (dB > 0.04f ? "+" : "") + juce::String (dB, 1) + " dB";
    }

    static juce::String formatQ (float octaves)
    {
        return juce::String (AUNBandEQConverter::octaveBandwidthToQFactor (octaves), 2);
    }

    // The number in what's typed; for a frequency, "k" for kHz
    static std::optional<float> parseNumber (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        const auto number = t.retainCharacters ("0123456789.-+");

        if (number.isEmpty() || number.containsOnly ("+-."))
            return {};

        return number.getFloatValue() * (t.containsChar ('k') ? 1000.0f : 1.0f);
    }

    //==============================================================================
    /** A value shown as text: dragged up or down to change it, or double-clicked to type it. */
    class ValueField final : public juce::Component,
                             public juce::SettableTooltipClient
    {
    public:
        std::function<juce::String()> getText;
        std::function<void()> onDragStart, onDragEnd, onClick;
        std::function<void (float, bool)> onDrag;     // Pixels down since the last, and whether it's fine
        std::function<void (const juce::String&)> onTextEntered;

        void setDim (bool shouldBeDim)
        {
            if (std::exchange (dim, shouldBeDim) != shouldBeDim)
                repaint();
        }

        void update()   { repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);

            if (! dim)
            {
                g.setColour (isMouseOverOrDragging() ? Colours::control.brighter (0.08f) : Colours::control);
                g.fillRoundedRectangle (r, 3.0f);
            }

            g.setColour (dim ? Colours::dimText.withAlpha (0.5f) : Colours::text);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (dim ? juce::String::fromUTF8 ("\u2013") : (getText != nullptr ? getText() : juce::String()),
                        getLocalBounds().reduced (4, 0), juce::Justification::centred);
        }

        void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
        void mouseExit (const juce::MouseEvent&) override   { repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (onClick != nullptr)
                onClick();

            if (dim || e.mods.isPopupMenu())
                return;

            lastY = e.position.y;
            dragging = true;

            if (onDragStart != nullptr)
                onDragStart();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;

            const auto dy = e.position.y - lastY;
            lastY = e.position.y;

            if (dy != 0.0f && onDrag != nullptr)
                onDrag (dy, e.mods.isShiftDown() || e.mods.isCommandDown());
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (dragging, false) && onDragEnd != nullptr)
                onDragEnd();
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (dim)
                return;

            editor = std::make_unique<juce::TextEditor>();
            editor->setFont (juce::FontOptions (12.0f));
            editor->setJustification (juce::Justification::centred);
            editor->setText (getText != nullptr ? getText() : juce::String(), false);
            editor->setBounds (getLocalBounds());
            editor->onReturnKey = [this] { finishEditing (true); };
            editor->onEscapeKey = [this] { finishEditing (false); };
            editor->onFocusLost = [this] { finishEditing (true); };
            addAndMakeVisible (*editor);
            editor->selectAll();
            editor->grabKeyboardFocus();
        }

    private:
        void finishEditing (bool keep)
        {
            if (editor == nullptr)
                return;

            const auto text = editor->getText();

            // After the editor's own callback has returned
            juce::MessageManager::callAsync ([safeThis = juce::Component::SafePointer<ValueField> (this), text, keep]
            {
                if (safeThis == nullptr || safeThis->editor == nullptr)
                    return;

                safeThis->editor.reset();

                if (keep && safeThis->onTextEntered != nullptr)
                    safeThis->onTextEntered (text);

                safeThis->repaint();
            });
        }

        std::unique_ptr<juce::TextEditor> editor;
        float lastY = 0.0f;
        bool dragging = false, dim = false;
    };

    //==============================================================================
    /** A band's row in the list. */
    class Row final : public juce::Component
    {
    public:
        Row (BandEqGraphView& o, int b) : owner (o), band (b)
        {
            on.setTooltip ("Turn this band on or off");
            on.onClick = [this] { owner.setWithGesture (AUNBandEQConverter::bypassBandParam + band, on.getToggleState() ? 0.0f : 1.0f); };
            MidiLearnable::mark (on);
            addAndMakeVisible (on);

            type.addItemList (typeNames(), 1);
            type.setTooltip ("Filter type");
            type.onChange = [this]
            {
                if (type.getSelectedItemIndex() >= 0)
                    owner.setWithGesture (AUNBandEQConverter::filterTypeParam + band, (float) type.getSelectedItemIndex());
            };
            MidiLearnable::mark (type);
            addAndMakeVisible (type);

            hz.getText = [this] { return formatHz (owner.bands[(size_t) band].hz); };
            hz.setTooltip ("Frequency. Drag, or double-click to type");
            hz.onDrag = [this] (float dy, bool fine) { owner.setParameter (AUNBandEQConverter::frequencyParam + band,
                                                                           owner.bands[(size_t) band].hz * std::pow (2.0f, -dy / (fine ? 160.0f : 40.0f))); };
            hz.onTextEntered = [this] (const juce::String& t) { if (auto v = parseNumber (t)) owner.setParameter (AUNBandEQConverter::frequencyParam + band, *v); };

            gain.getText = [this] { return formatGain (owner.bands[(size_t) band].gainDb); };
            gain.setTooltip ("Gain. Drag, or double-click to type");
            gain.onDrag = [this] (float dy, bool fine) { owner.setParameter (AUNBandEQConverter::gainParam + band,
                                                                             owner.bands[(size_t) band].gainDb - dy * (fine ? 0.025f : 0.1f)); };
            gain.onTextEntered = [this] (const juce::String& t) { if (auto v = parseNumber (t)) owner.setParameter (AUNBandEQConverter::gainParam + band, *v); };

            q.getText = [this] { return formatQ (owner.bands[(size_t) band].octaves); };
            q.setTooltip ("Q; higher is narrower. Drag, or double-click to type");
            q.onDrag = [this] (float dy, bool fine) { owner.setWidth (band, owner.bands[(size_t) band].octaves * std::pow (2.0f, dy / (fine ? 320.0f : 80.0f))); };
            q.onTextEntered = [this] (const juce::String& t)
            {
                if (auto v = parseNumber (t); v && *v > 0.0f)
                    owner.setWidth (band, (float) AUNBandEQConverter::qFactorToOctaveBandwidth (*v));
            };

            octaves.getText = [this] { return juce::String (owner.bands[(size_t) band].octaves, 2); };
            octaves.setTooltip ("Width in octaves. Drag, or double-click to type");
            octaves.onDrag = [this] (float dy, bool fine) { owner.setWidth (band, owner.bands[(size_t) band].octaves * std::pow (2.0f, -dy / (fine ? 320.0f : 80.0f))); };
            octaves.onTextEntered = [this] (const juce::String& t) { if (auto v = parseNumber (t)) owner.setWidth (band, *v); };

            for (auto* f : { &hz, &gain, &q, &octaves })
            {
                f->onClick = [this] { owner.select (band); };
                MidiLearnable::mark (*f);
                addAndMakeVisible (f);
            }

            hz.onDragStart      = [this] { owner.beginGesture ({ AUNBandEQConverter::frequencyParam + band }); };
            gain.onDragStart    = [this] { owner.beginGesture ({ AUNBandEQConverter::gainParam + band }); };
            q.onDragStart       = [this] { owner.beginGesture ({ AUNBandEQConverter::bandwidthParam + band }); };
            octaves.onDragStart = [this] { owner.beginGesture ({ AUNBandEQConverter::bandwidthParam + band }); };

            for (auto* f : { &hz, &gain, &q, &octaves })
                f->onDragEnd = [this] { owner.endGestures(); };

        }

        void update()
        {
            const auto& b = owner.bands[(size_t) band];
            on.setToggleState (b.on, juce::dontSendNotification);
            type.setSelectedItemIndex (b.type, juce::dontSendNotification);
            gain.setDim (! usesGain (b.type));
            q.setDim (! usesWidth (b.type));
            octaves.setDim (! usesWidth (b.type));

            for (auto* f : { &hz, &gain, &q, &octaves })
                f->update();

            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto& b = owner.bands[(size_t) band];

            // The whole row, so it lines up with what's in it
            if (owner.selected == band)
            {
                g.setColour (bandColour (band).withAlpha (0.16f));
                g.fillRect (getLocalBounds());
            }

            const auto swatch = getLocalBounds().removeFromLeft (columns[0]).toFloat().withSizeKeepingCentre (18.0f, 18.0f);
            g.setColour (b.on ? bandColour (band) : bandColour (band).withAlpha (0.25f));
            g.fillEllipse (swatch);
            g.setColour (b.on ? Colours::canvas : Colours::dimText);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (band + 1), swatch, juce::Justification::centred);

            g.setColour (Colours::edge.withAlpha (0.4f));
            g.fillRect (0, getHeight() - 1, getWidth(), 1);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.select (band);

            if (e.mods.isPopupMenu())
                owner.showMenu (band, {});
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 2);
            r.removeFromLeft (columns[0]);
            on.setBounds (r.removeFromLeft (columns[1]).withSizeKeepingCentre (switchWidth, 20));
            r.removeFromLeft (gap);

            // The type takes what the values leave
            const int values = columns[2] * 4 + gap * 4;
            type.setBounds (r.removeFromLeft (juce::jmax (90, r.getWidth() - values)));

            for (auto* f : { &hz, &gain, &q, &octaves })
            {
                r.removeFromLeft (gap);
                f->setBounds (r.removeFromLeft (columns[2]));
            }
        }

        // The swatch, the On switch, and each value's width
        static constexpr int columns[] { 30, 34, 84 };
        static constexpr int switchWidth = 28;  // as CurveLookAndFeel draws it, 24 wide and 2 in, with 2 after
        static constexpr int gap = 6;

    private:
        BandEqGraphView& owner;
        const int band;
        juce::ToggleButton on;
        juce::ComboBox type;
        ValueField hz, gain, q, octaves;
    };

    /** The list's column names, over the rows. */
    class Header final : public juce::Component
    {
    public:
        void paint (juce::Graphics& g) override
        {
            g.setColour (Colours::dimText);
            g.setFont (juce::FontOptions (11.0f));

            auto r = getLocalBounds();
            r.removeFromLeft (Row::columns[0]);
            g.drawText ("On", r.removeFromLeft (Row::columns[1]), juce::Justification::centred);
            r.removeFromLeft (Row::gap);
            const int values = Row::columns[2] * 4 + Row::gap * 4;
            g.drawText ("Type", r.removeFromLeft (juce::jmax (90, r.getWidth() - values - scrollBar)).reduced (4, 0), juce::Justification::centredLeft);

            for (const auto* name : { "Frequency", "Gain", "Q", "Octaves" })
            {
                r.removeFromLeft (Row::gap);
                g.drawText (name, r.removeFromLeft (Row::columns[2]), juce::Justification::centred);
            }
        }

        int scrollBar = 0;
    };

    //==============================================================================
    /** The graph: the response, from 20 Hz to 20 kHz and -24 to +24 dB, with a dot for each band
        that's on. */
    class Graph final : public juce::Component,
                        public juce::SettableTooltipClient
    {
    public:
        explicit Graph (BandEqGraphView& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            g.setColour (Colours::surface);
            g.fillRoundedRectangle (area, 4.0f);
            g.setColour (Colours::edge);
            g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);

            const auto plot = getPlot();

            // Under the grid, so its labels stay legible
            paintSpectrum (g, plot);

            // The grid: every 6 dB, and each decade's 1, 2 and 5
            g.setFont (juce::FontOptions (10.0f));

            for (int dB = -18; dB <= 18; dB += 6)
            {
                g.setColour (dB == 0 ? Colours::edge.brighter (0.2f) : Colours::edge.withAlpha (0.45f));
                g.fillRect (plot.getX(), yFor ((float) dB) - 0.5f, plot.getWidth(), 1.0f);
                g.setColour (Colours::dimText.withAlpha (0.8f));
                g.drawText ((dB > 0 ? "+" : "") + juce::String (dB), juce::Rectangle<float> (plot.getX() + 3.0f, yFor ((float) dB) - 12.0f, 28.0f, 11.0f),
                            juce::Justification::centredLeft);
            }

            for (float decade : { 10.0f, 100.0f, 1000.0f, 10000.0f })
            {
                for (float step : { 1.0f, 2.0f, 5.0f })
                {
                    const auto hz = decade * step;

                    if (hz < lowHz || hz > highHz)
                        continue;

                    // 20k is at the right edge, so its label goes to the left of its line
                    const bool atEdge = xFor (hz) + 31.0f > plot.getRight();

                    g.setColour (Colours::edge.withAlpha (step == 1.0f ? 0.45f : 0.22f));
                    g.fillRect (xFor (hz) - 0.5f, plot.getY(), 1.0f, plot.getHeight());
                    g.setColour (Colours::dimText.withAlpha (0.8f));
                    g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz),
                                juce::Rectangle<float> (atEdge ? xFor (hz) - 31.0f : xFor (hz) + 3.0f, plot.getBottom() - 12.0f, 28.0f, 11.0f),
                                atEdge ? juce::Justification::centredRight : juce::Justification::centredLeft);
                }
            }

            // The response, the audio unit's own
            if (owner.hasResponse)
            {
                juce::Path curve;

                for (size_t i = 0; i < owner.responseHz.size(); ++i)
                {
                    const auto px = xFor ((float) owner.responseHz[i]);
                    const auto py = yFor ((float) owner.responseDb[i]);

                    if (i == 0) curve.startNewSubPath (px, py);
                    else        curve.lineTo (px, py);
                }

                auto fill = curve;
                fill.lineTo (plot.getRight(), yFor (0.0f));
                fill.lineTo (plot.getX(), yFor (0.0f));
                fill.closeSubPath();

                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (plot.toNearestInt());
                g.setColour (Colours::accent.withAlpha (0.18f));
                g.fillPath (fill);
                g.setColour (Colours::accent.brighter (0.3f));
                g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                g.setColour (Colours::dimText);
                g.setFont (juce::FontOptions (12.0f));
                g.drawText ("The response shows once audio is running", plot.withTrimmedTop (plot.getHeight() * 0.3f).toNearestInt(),
                            juce::Justification::centredTop);
            }

            // The bands that are on, the selected one last, over the others
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int i = 0; i < (int) owner.bands.size(); ++i)
                {
                    if (! owner.bands[(size_t) i].on || (pass == 1) != (i == owner.selected))
                        continue;

                    const auto centre = dotPosition (i);
                    const auto isSelected = i == owner.selected;
                    const auto radius = isSelected || i == hovered ? 9.0f : 8.0f;

                    g.setColour (bandColour (i).withAlpha (isSelected ? 1.0f : 0.85f));
                    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

                    if (isSelected)
                    {
                        g.setColour (Colours::text);
                        g.drawEllipse (juce::Rectangle<float> (radius * 2.0f + 4.0f, radius * 2.0f + 4.0f).withCentre (centre), 1.5f);
                    }

                    g.setColour (Colours::canvas);
                    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                    g.drawText (juce::String (i + 1), juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre),
                                juce::Justification::centred);
                }
            }

            // What the selected band is, in the top-left corner
            if (juce::isPositiveAndBelow (owner.selected, (int) owner.bands.size()))
            {
                const auto& b = owner.bands[(size_t) owner.selected];
                auto text = juce::String (owner.selected + 1) + ": " + typeNames()[b.type] + "   " + formatHz (b.hz);

                if (usesGain (b.type))
                    text << "   " << formatGain (b.gainDb);

                if (usesWidth (b.type))
                    text << "   Q " << formatQ (b.octaves) << " (" << juce::String (b.octaves, 2) << " oct)";

                if (! b.on)
                    text << "   (off)";

                g.setColour (Colours::text);
                g.setFont (juce::FontOptions (12.0f));
                g.drawText (text, plot.withHeight (16.0f).translated (34.0f, 2.0f).withTrimmedRight (34.0f), juce::Justification::centredLeft);
            }
            else if (owner.message.isNotEmpty())
            {
                g.setColour (Colours::warning);
                g.setFont (juce::FontOptions (12.0f));
                g.drawText (owner.message, plot.withHeight (16.0f).translated (34.0f, 2.0f), juce::Justification::centredLeft);
            }
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override
        {
            setHovered (findBandAt (e.position));
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            setHovered (-1);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto band = findBandAt (e.position);
            dragged = -1;

            // An empty place: nothing's selected, so its values don't show over the graph
            owner.select (band);

            if (e.mods.isPopupMenu())
            {
                owner.showMenu (band, { hzFor (e.position.x), dbFor (e.position.y) });
                return;
            }

            if (band < 0)
                return;

            // By how far it's dragged, so the dot doesn't jump to the mouse
            dragged = band;
            lastPosition = e.position;
            dragPoint = { xFor (owner.bands[(size_t) band].hz), yFor (owner.bands[(size_t) band].gainDb) };
            owner.beginGesture ({ AUNBandEQConverter::frequencyParam + band, AUNBandEQConverter::gainParam + band });
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! juce::isPositiveAndBelow (dragged, (int) owner.bands.size()) || ! e.mouseWasDraggedSinceMouseDown())
                return;

            const auto& b = owner.bands[(size_t) dragged];

            // Shift or Command: a quarter as far, for fine changes
            const auto fine = e.mods.isShiftDown() || e.mods.isCommandDown();
            const auto delta = (e.position - lastPosition) * (fine ? 0.25f : 1.0f);
            lastPosition = e.position;

            // Where the drag has taken it, kept here, unclamped, so going past an end and back
            // returns where it was
            dragPoint += delta;

            owner.setParameter (AUNBandEQConverter::frequencyParam + dragged, hzFor (dragPoint.x));

            if (usesGain (b.type))
                owner.setParameter (AUNBandEQConverter::gainParam + dragged, dbFor (dragPoint.y));
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (dragged, -1) >= 0)
                owner.endGestures();
        }

        /** With fewer bands than there were: none that's gone is still held or pointed at. */
        void forgetBandsFrom (int numBands)
        {
            if (hovered >= numBands)
                hovered = -1;

            if (dragged >= numBands)
            {
                dragged = -1;
                owner.endGestures();
            }
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                return;

            if (const auto band = findBandAt (e.position); band >= 0)
                owner.setParameter (AUNBandEQConverter::bypassBandParam + band, 1.0f);
            else
                owner.addBand (hzFor (e.position.x), dbFor (e.position.y));
        }

        // Scrolling or swiping on a dot, or anywhere for the selected band, changes its width: up
        // (the fingers' way, whatever macOS's scroll direction) narrows it
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            auto band = findBandAt (e.position);

            if (band < 0)
                band = owner.selected;

            if (! juce::isPositiveAndBelow (band, (int) owner.bands.size()) || ! usesWidth (owner.bands[(size_t) band].type))
                return;

            const auto up = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
            owner.select (band);
            owner.setWidth (band, owner.bands[(size_t) band].octaves * std::pow (2.0f, -up * (e.mods.isShiftDown() ? 0.5f : 2.0f)));
        }

        // Pinching out widens it
        void mouseMagnify (const juce::MouseEvent& e, float scale) override
        {
            auto band = findBandAt (e.position);

            if (band < 0)
                band = owner.selected;

            if (! juce::isPositiveAndBelow (band, (int) owner.bands.size()) || ! usesWidth (owner.bands[(size_t) band].type) || scale <= 0.0f)
                return;

            owner.select (band);
            owner.setWidth (band, owner.bands[(size_t) band].octaves * scale);
        }

        static constexpr float spectrumTopDb = 0.0f, spectrumBottomDb = -90.0f;    // dBFS, the plot's height

    private:
        static constexpr float lowHz = 20.0f, highHz = 20000.0f, rangeDb = 24.0f;

        juce::Rectangle<float> getPlot() const  { return getLocalBounds().toFloat().reduced (10.0f, 12.0f); }

        float yForDbfs (float dB, juce::Rectangle<float> plot) const
        {
            const auto clamped = juce::jlimit (spectrumBottomDb - 4.0f, spectrumTopDb, dB);
            return plot.getY() + plot.getHeight() * (spectrumTopDb - clamped) / (spectrumTopDb - spectrumBottomDb);
        }

        // A side's spectrum across the plot, up to its rate's Nyquist
        juce::Path spectrumCurve (const SpectrumDsp::Analyser& analyser, juce::Rectangle<float> plot) const
        {
            const auto nyquist = analyser.getSampleRate() / 2.0;
            constexpr float step = 2.0f;
            juce::Path path;

            // One step past the edge, which it's clipped to, so it reaches it at any width
            for (auto x = plot.getX(); x < plot.getRight() + step; x += step)
            {
                const auto from = (double) hzFor (x), to = (double) hzFor (x + step);

                if (from >= nyquist)
                    break;

                const auto y = yForDbfs (analyser.levelBetween (from, juce::jmin (to, nyquist), SpectrumDsp::Analyser::combined), plot);

                if (juce::exactlyEqual (x, plot.getX()))
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }

            return path;
        }

        // Behind the response, so it reads as the sound the EQ works on, not as its curve. The output
        // filled when it's shown, the input otherwise; with both, the input as a line over it
        void paintSpectrum (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto shown = owner.spectrum;

            if (shown == Spectrum::off || owner.node == nullptr)
                return;

            juce::Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (plot.toNearestInt());

            const auto& filled = owner.spectrumSides[showsOutput (shown) ? SpectrumTap::output : SpectrumTap::input];
            const auto line = spectrumCurve (filled.analyser, plot);

            if (! line.isEmpty())
            {
                auto fill = line;
                fill.lineTo (fill.getCurrentPosition().x, plot.getBottom());
                fill.lineTo (plot.getX(), plot.getBottom());
                fill.closeSubPath();

                g.setGradientFill (juce::ColourGradient (Colours::text.withAlpha (0.16f), 0.0f, plot.getY(),
                                                         Colours::text.withAlpha (0.03f), 0.0f, plot.getBottom(), false));
                g.fillPath (fill);
                g.setColour (Colours::text.withAlpha (0.28f));
                g.strokePath (line, juce::PathStrokeType (1.0f));
            }

            if (shown == Spectrum::both)
            {
                g.setColour (Colours::text.withAlpha (0.5f));
                g.strokePath (spectrumCurve (owner.spectrumSides[SpectrumTap::input].analyser, plot), juce::PathStrokeType (1.2f));
            }

            // Its scale, on the right: the gain's is on the left
            g.setFont (juce::FontOptions (10.0f));
            g.setColour (Colours::dimText.withAlpha (0.8f));

            for (int dB = -20; dB >= -80; dB -= 20)
                g.drawText (juce::String (dB), juce::Rectangle<float> (plot.getRight() - 31.0f, yForDbfs ((float) dB, plot) - 12.0f, 28.0f, 11.0f),
                            juce::Justification::centredRight);

            g.drawText ("dBFS", juce::Rectangle<float> (plot.getRight() - 43.0f, plot.getY() + 2.0f, 40.0f, 11.0f), juce::Justification::centredRight);

            if (shown == Spectrum::both)
            {
                // Which is which, beside the scale
                auto legend = juce::Rectangle<float> (plot.getRight() - 120.0f, plot.getY() + 2.0f, 70.0f, 11.0f);
                const auto inArea = legend.removeFromLeft (35.0f);
                g.setColour (Colours::text.withAlpha (0.5f));
                g.fillRect (inArea.getX(), inArea.getCentreY() - 0.6f, 10.0f, 1.2f);
                g.setColour (Colours::dimText.withAlpha (0.8f));
                g.drawText ("In", inArea.withTrimmedLeft (13.0f), juce::Justification::centredLeft);

                g.setColour (Colours::text.withAlpha (0.2f));
                g.fillRect (legend.getX(), legend.getY() + 2.0f, 10.0f, legend.getHeight() - 4.0f);
                g.setColour (Colours::dimText.withAlpha (0.8f));
                g.drawText ("Out", legend.withTrimmedLeft (13.0f), juce::Justification::centredLeft);
            }
        }

        float xFor (float hz) const
        {
            const auto plot = getPlot();
            return plot.getX() + plot.getWidth() * std::log (hz / lowHz) / std::log (highHz / lowHz);
        }

        float yFor (float dB) const
        {
            const auto plot = getPlot();
            return plot.getCentreY() - plot.getHeight() * 0.5f * juce::jlimit (-rangeDb, rangeDb, dB) / rangeDb;
        }

        float hzFor (float x) const
        {
            const auto plot = getPlot();
            return juce::jlimit (lowHz, highHz, lowHz * std::pow (highHz / lowHz, (x - plot.getX()) / plot.getWidth()));
        }

        float dbFor (float y) const
        {
            const auto plot = getPlot();
            return juce::jlimit (-rangeDb, rangeDb, (plot.getCentreY() - y) / (plot.getHeight() * 0.5f) * rangeDb);
        }

        // At its frequency and gain; a band without a gain sits on the response there
        juce::Point<float> dotPosition (int band) const
        {
            const auto& b = owner.bands[(size_t) band];
            const auto plot = getPlot();
            const auto x = juce::jlimit (plot.getX(), plot.getRight(), xFor (b.hz));
            return { x, juce::jlimit (plot.getY() + 9.0f, plot.getBottom() - 9.0f, yFor (usesGain (b.type) ? b.gainDb : owner.responseAt (b.hz))) };
        }

        int findBandAt (juce::Point<float> p) const
        {
            // The selected one first, as it's drawn over the others
            if (juce::isPositiveAndBelow (owner.selected, (int) owner.bands.size()) && owner.bands[(size_t) owner.selected].on
                && dotPosition (owner.selected).getDistanceFrom (p) <= 11.0f)
                return owner.selected;

            int nearest = -1;
            float nearestDistance = 11.0f;

            for (int i = 0; i < (int) owner.bands.size(); ++i)
            {
                if (! owner.bands[(size_t) i].on)
                    continue;

                if (const auto d = dotPosition (i).getDistanceFrom (p); d <= nearestDistance)
                {
                    nearest = i;
                    nearestDistance = d;
                }
            }

            return nearest;
        }

        void setHovered (int band)
        {
            if (std::exchange (hovered, band) != band)
            {
                setMouseCursor (band >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        BandEqGraphView& owner;
        int hovered = -1, dragged = -1;
        juce::Point<float> lastPosition, dragPoint;
    };

    //==============================================================================
    // The JUCE parameters, by the audio unit's IDs, for their gestures, e.g. for MIDI Learn. Values
    // are set on the audio unit itself (see setParameter()). Bands added since it was loaded have none
    void mapParameters()
    {
        parameters.clear();

        for (auto* p : processor.getParameters())
            if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p))
                if (const auto id = hosted->getParameterID(); id.containsOnly ("0123456789") && id.isNotEmpty())
                    parameters[id.getIntValue()] = p;
    }

    void setParameter (int id, float value)
    {
        auto* proc = &processor;
        const auto range = AUNBandEQConverter::getParameterRange (proc, id);

        if (! range)
            return;

        // Straight to the audio unit, in its own range now, which JUCE's parameters don't follow
        // (see AUNBandEQConverter::setParameterValue()). JUCE hears of it as of any other change
        value = range->clipValue (value);
        AUNBandEQConverter::setParameterValue (proc, id, value);
        cache (id, value);

        triggerAsyncUpdate();
    }

    // As it's just been set, so the next step of a drag starts from it, not from what was last read
    void cache (int id, float value)
    {
        if (id == AUNBandEQConverter::globalGainParam)
        {
            globalGainDb = value;
            return;
        }

        const auto band = id % 1000;

        if (! juce::isPositiveAndBelow (band, (int) bands.size()))
            return;

        auto& b = bands[(size_t) band];

        switch (id - band)
        {
            case AUNBandEQConverter::bypassBandParam:   b.on = value < 0.5f; break;
            case AUNBandEQConverter::filterTypeParam:   b.type = juce::jlimit (0, 10, (int) std::lround (value)); break;
            case AUNBandEQConverter::frequencyParam:    b.hz = value; break;
            case AUNBandEQConverter::gainParam:         b.gainDb = value; break;
            case AUNBandEQConverter::bandwidthParam:    b.octaves = value; break;
            default: break;
        }
    }

    void setWidth (int band, float octaves)
    {
        setParameter (AUNBandEQConverter::bandwidthParam + band, octaves);
    }

    void beginGesture (std::initializer_list<int> ids)
    {
        endGestures();

        for (const auto id : ids)
            if (auto it = parameters.find (id); it != parameters.end() && processor.getParameters().contains (it->second))
            {
                it->second->beginChangeGesture();
                inGesture.push_back (it->second);
            }
    }

    void endGestures()
    {
        // Unless the audio unit has made its parameters again since
        for (auto* p : inGesture)
            if (processor.getParameters().contains (p))
                p->endChangeGesture();

        inGesture.clear();
    }

    // For a click, with a gesture, so MIDI Learn picks it up
    void setWithGesture (int id, float value)
    {
        beginGesture ({ id });
        setParameter (id, value);
        endGestures();
    }

    /** Switches on the first band that's off, here, as a bell a half-octave wide, as Apple's are. */
    void addBand (float hz, float dB)
    {
        for (int i = 0; i < (int) bands.size(); ++i)
        {
            if (bands[(size_t) i].on)
                continue;

            beginGesture ({ AUNBandEQConverter::filterTypeParam + i, AUNBandEQConverter::frequencyParam + i,
                            AUNBandEQConverter::gainParam + i, AUNBandEQConverter::bandwidthParam + i,
                            AUNBandEQConverter::bypassBandParam + i });
            setParameter (AUNBandEQConverter::filterTypeParam + i, 0.0f);
            setParameter (AUNBandEQConverter::frequencyParam + i, hz);
            setParameter (AUNBandEQConverter::gainParam + i, dB);
            setParameter (AUNBandEQConverter::bandwidthParam + i, 0.5f);
            setParameter (AUNBandEQConverter::bypassBandParam + i, 0.0f);
            endGestures();

            message.clear();
            select (i);
            return;
        }

        // All on: one more, up to the most it can have
        const auto count = (int) bands.size();

        if (count < AUNBandEQConverter::getMaxNumberOfBands (&processor)
            && AUNBandEQConverter::setNumberOfBands (&processor, count + 1))
        {
            refresh();

            if ((int) bands.size() > count && ! bands[(size_t) count].on)
            {
                addBand (hz, dB);
                return;
            }
        }

        message = "All " + juce::String (count) + " bands are on, the most it can have: switch one off first";
        select (-1);
    }

    void setFileOver (bool isOver)
    {
        fileOver = isOver;
        repaint();
    }

    void select (int band)
    {
        if (std::exchange (selected, band) == band)
            return;

        for (auto& r : rows)
            r->repaint();

        graph.repaint();
    }

    void showMenu (int band, juce::Point<float> hzAndDb)
    {
        juce::PopupMenu menu;

        if (juce::isPositiveAndBelow (band, (int) bands.size()))
        {
            const auto& b = bands[(size_t) band];
            juce::PopupMenu types;

            for (int t = 0; t < typeNames().size(); ++t)
                types.addItem (typeNames()[t], true, b.type == t, [this, band, t]
                {
                    setParameter (AUNBandEQConverter::filterTypeParam + band, (float) t);
                });

            menu.addSectionHeader ("Band " + juce::String (band + 1));
            menu.addSubMenu ("Type", types);
            menu.addItem (b.on ? "Switch Band Off" : "Switch Band On", [this, band, on = b.on]
            {
                setParameter (AUNBandEQConverter::bypassBandParam + band, on ? 1.0f : 0.0f);
            });

            if (usesGain (b.type))
                menu.addItem ("Reset Gain to 0 dB", [this, band] { setParameter (AUNBandEQConverter::gainParam + band, 0.0f); });

            menu.addSeparator();
        }
        else if (hzAndDb.x > 0.0f)
        {
            menu.addItem ("Add Band Here", [this, hzAndDb] { addBand (hzAndDb.x, hzAndDb.y); });
            menu.addSeparator();
        }

        if (node != nullptr)
        {
            juce::PopupMenu spectra;

            for (const auto& [value, name] : { std::pair { Spectrum::input, "Input" }, std::pair { Spectrum::output, "Output" },
                                               std::pair { Spectrum::both, "Input and Output" }, std::pair { Spectrum::off, "Off" } })
            {
                spectra.addItem (name, true, spectrum == value, [this, choice = value]
                {
                    setSpectrum (choice);

                    if (onSpectrumChosen != nullptr)
                        onSpectrumChosen();
                });
            }

            menu.addSubMenu ("Spectrum", spectra);
        }

        menu.addItem ("Show Native UI", [this]
        {
            if (showPluginWindow != nullptr)
                showPluginWindow();
        });

        // The view goes with its window: closed meanwhile, nothing chosen runs
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    //==============================================================================
    float responseAt (float hz) const
    {
        if (! hasResponse || responseHz.empty())
            return 0.0f;

        const auto it = std::lower_bound (responseHz.begin(), responseHz.end(), (double) hz);

        if (it == responseHz.begin())   return (float) responseDb.front();
        if (it == responseHz.end())     return (float) responseDb.back();

        const auto i = (size_t) std::distance (responseHz.begin(), it);
        const auto t = (hz - responseHz[i - 1]) / (responseHz[i] - responseHz[i - 1]);
        return (float) (responseDb[i - 1] + t * (responseDb[i] - responseDb[i - 1]));
    }

    /** Reads the bands and the response again, and the list's rows if the number of bands changed. */
    void refresh()
    {
        auto* proc = &processor;
        const auto read = [proc] (int id, float fallback) { return AUNBandEQConverter::getParameterValue (proc, id).value_or (fallback); };

        const auto numBands = (size_t) juce::jmax (0, AUNBandEQConverter::getNumberOfBands (proc));
        bands.resize (numBands);

        for (size_t i = 0; i < numBands; ++i)
        {
            const auto b = (int) i;
            auto& band = bands[i];
            band.on      = read (AUNBandEQConverter::bypassBandParam + b, 1.0f) < 0.5f;
            band.type    = juce::jlimit (0, 10, (int) std::lround (read (AUNBandEQConverter::filterTypeParam + b, 0.0f)));
            band.hz      = read (AUNBandEQConverter::frequencyParam + b, 1000.0f);
            band.gainDb  = read (AUNBandEQConverter::gainParam + b, 0.0f);
            band.octaves = read (AUNBandEQConverter::bandwidthParam + b, 0.5f);
        }

        globalGainDb = read (AUNBandEQConverter::globalGainParam, 0.0f);

        if (responseHz.empty())
        {
            responseHz.resize (numPoints);

            for (size_t i = 0; i < numPoints; ++i)
                responseHz[i] = 20.0 * std::pow (1000.0, (double) i / (double) (numPoints - 1));
        }

        hasResponse = AUNBandEQConverter::getFrequencyResponse (proc, responseHz, responseDb);

        if (rows.size() != numBands)
        {
            rows.clear();

            for (size_t i = 0; i < numBands; ++i)
                rowsHolder.addAndMakeVisible (*rows.emplace_back (std::make_unique<Row> (*this, (int) i)));

            if (selected >= (int) numBands)
                selected = -1;

            graph.forgetBandsFrom ((int) numBands);

            resized();
        }

        for (auto& r : rows)
            r->update();

        globalGain.update();
        graph.repaint();
    }

    void layoutRows()
    {
        const auto width = rowsView.getMaximumVisibleWidth();
        rowsHolder.setSize (width, rowHeight * (int) rows.size());

        for (size_t i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (0, (int) i * rowHeight, width, rowHeight);

        header.scrollBar = rowsView.getWidth() - width;
        header.repaint();
    }

    void handleAsyncUpdate() override   { refresh(); }

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override   { triggerAsyncUpdate(); }

    void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails& details) override
    {
        // E.g. a headphone profile imported, which can add bands
        if (details.parameterInfoChanged)
            juce::MessageManager::callAsync ([safeThis = juce::Component::SafePointer<BandEqGraphView> (this)]
            {
                if (safeThis != nullptr)
                    safeThis->mapParameters();
            });

        triggerAsyncUpdate();
    }

    //==============================================================================
    static bool showsInput (Spectrum s)     { return s == Spectrum::input || s == Spectrum::both; }
    static bool showsOutput (Spectrum s)    { return s == Spectrum::output || s == Spectrum::both; }

    bool canBeSeen() const
    {
        const auto* peer = getPeer();
        return peer != nullptr && isShowing() && ! peer->isOccluded();
    }

    // Each side's samples are copied only while it's shown and the window can be seen
    void updateSpectrumTapping()
    {
        if (spectrum == Spectrum::off || node == nullptr)
        {
            stopTimer();
            tap.reset();
        }
        else
        {
            if (tap == nullptr)
                tap = std::make_unique<SpectrumTap> (node);

            // On whether it can be seen or not, to notice when it can be again
            if (! isTimerRunning())
                startTimerHz (MeterBallistics::refreshHz);
        }

        const auto seen = tap != nullptr && canBeSeen();

        for (const auto side : { SpectrumTap::input, SpectrumTap::output })
        {
            auto& s = spectrumSides[(size_t) side];
            const auto want = seen && (side == SpectrumTap::input ? showsInput (spectrum) : showsOutput (spectrum));

            if (std::exchange (s.wanted, want) == want)
                continue;

            if (tap != nullptr)
            {
                tap->setWanted (side, want);
                s.analyser.read (tap->getFifo (side));  // drops what was left from before it stopped
            }

            s.analyser.reset();
            s.refreshesWithout = quietRefreshes;
        }
    }

    void timerCallback() override
    {
        updateSpectrumTapping();

        for (const auto side : { SpectrumTap::input, SpectrumTap::output })
        {
            auto& s = spectrumSides[(size_t) side];

            if (! s.wanted)
                continue;

            // No samples for a while: the EQ isn't playing, e.g. it's muted or the device stopped,
            // so the curve falls rather than holding what it last had
            const auto hadNew = s.analyser.read (tap->getFifo (side));
            s.refreshesWithout = hadNew ? 0 : juce::jmin (quietRefreshes, s.refreshesWithout + 1);
            s.analyser.update (hadNew, s.refreshesWithout < quietRefreshes);

            // Below the plot, all the same: in silence, nothing's drawn again
            for (const auto dB : s.analyser.curve (SpectrumDsp::Analyser::combined))
                drawnSpectrum.add (juce::jmax (Graph::spectrumBottomDb - 1.0f, dB), 0.1);
        }

        if (drawnSpectrum.changed())
            graph.repaint();
    }

    //==============================================================================
    static constexpr int margin = 10, rowHeight = 28, headerHeight = 18;
    static constexpr int defaultWidth = 760, defaultHeight = 560, minWidth = 560, minHeight = 380;
    static constexpr size_t numPoints = 400;

    std::vector<Band> bands;
    float globalGainDb = 0.0f;
    int selected = -1;
    bool fileOver = false;
    juce::String message;    // Why a double-click added nothing

    std::vector<double> responseHz, responseDb;
    bool hasResponse = false;

    // The spectrum: what goes in, then what comes out
    struct SpectrumSide
    {
        SpectrumDsp::Analyser analyser;
        bool wanted = false;
        int refreshesWithout = 0;   // refreshes since samples last came
    };

    // Half a second: longer than a block, even with a large buffer at a low rate
    static constexpr int quietRefreshes = MeterBallistics::ticksFor (0.5);

    const juce::AudioProcessorGraph::Node::Ptr node;
    std::unique_ptr<SpectrumTap> tap;     // while a spectrum's chosen
    std::array<SpectrumSide, 2> spectrumSides;     // by SpectrumTap::Side
    DrawnState drawnSpectrum;
    Spectrum spectrum = Spectrum::input;

    std::map<int, juce::AudioProcessorParameter*> parameters;
    std::vector<juce::AudioProcessorParameter*> inGesture;

    Graph graph { *this };
    Header header;
    juce::Viewport rowsView;
    juce::Component rowsHolder;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Label globalLabel, hint;
    ValueField globalGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandEqGraphView)
};

} // namespace Curve
