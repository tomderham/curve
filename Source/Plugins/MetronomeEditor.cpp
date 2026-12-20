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

#include "MetronomeNode.h"
#include "../UI/CurveColours.h"
#include "../UI/TransportControls.h"
#include "../UI/ZoomableEditor.h"
#include <tuple>

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();

//==============================================================================
namespace
{
/*  The beats of the bar, the one it's on lit, the first larger. Then the transport, to start and
    stop it here, and the options, which a small window leaves out.
*/
class MetronomeEditor final : public juce::AudioProcessorEditor,
                              public Curve::ZoomableEditor,
                              private juce::Timer
{
public:
    explicit MetronomeEditor (MetronomeNode& n) : AudioProcessorEditor (n), metronome (n)
    {
        if (auto* graph = getCurrentPluginGraph())
        {
            transport = std::make_unique<CurveControls::TransportStrip> (*graph, [] { return getCurrentMidiEngine(); });
            addAndMakeVisible (*transport);
        }

        const auto setUpLabel = [this] (juce::Label& l, const char* text)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (juce::FontOptions (13.0f));
            l.setColour (juce::Label::textColourId, Curve::Colours::dimText);
            l.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (l);
        };

        setUpLabel (levelLabel, "Volume");
        levelSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        levelSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
        levelSlider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        levelSlider.setTooltip ("Click volume");
        levelSlider.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (levelSlider);
        levelBinding = std::make_unique<InternalSliderBinding> (metronome.getLevelParameter(), levelSlider);

        setUpLabel (clicksLabel, "Clicks");
        clicksBox.addItemList ({ "Continuous", "Count-in (First Bar Only)" }, 1);
        clicksBox.setTooltip ("Click on every beat while the transport plays, or only for the first bar, as a count-in (MIDI-learnable)");
        addAndMakeVisible (clicksBox);
        clicksBinding = std::make_unique<InternalComboBoxBinding> (metronome.getClicksParameter(), clicksBox);

        accentButton.setButtonText ("Accent First Beat");
        accentButton.setTooltip ("Click higher on the first beat of each bar (MIDI-learnable)");
        addAndMakeVisible (accentButton);
        accentBinding = std::make_unique<InternalButtonBinding> (metronome.getAccentParameter(), accentButton);

        setResizable (true, false);
        setResizeLimits (240, 100, 1200, 600);
        setSize (getZoomSize().x, getZoomSize().y);
        startTimerHz (30);
    }

    // So the node makes a new editor next time, rather than reporting this one as still open
    ~MetronomeEditor() override
    {
        stopTimer();
        processor.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        // One light a beat, in a row as wide as there's room for
        const auto beats = juce::jmax (1, metronome.getBeatsPerBar());
        const auto current = metronome.getBeat();
        const auto area = beatsArea.toFloat();
        const auto gap = juce::jmin (8.0f, area.getWidth() / (float) (beats * 4));
        // At least a dot each, however many beats and however narrow the window
        const auto size = juce::jmax (2.0f, juce::jmin (area.getHeight(), (area.getWidth() - gap * (float) (beats - 1)) / (float) beats));
        auto x = area.getCentreX() - (size * (float) beats + gap * (float) (beats - 1)) / 2.0f;

        for (int b = 1; b <= beats; ++b, x += size + gap)
        {
            const auto light = juce::Rectangle<float> (x, area.getCentreY() - size / 2.0f, size, size)
                                   .reduced (b == 1 ? 0.0f : size * 0.15f);
            const bool lit = b == current;

            g.setColour (lit ? (b == 1 ? Curve::Colours::accent : Curve::Colours::accent.withAlpha (0.7f))
                             : juce::Colours::white.withAlpha (0.1f));
            g.fillEllipse (light);
        }

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (describeState(), hintArea, juce::Justification::centred, true);
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 380, 230 }; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);

        // Small, only the beats and the transport
        const bool compact = getHeight() < 200;

        if (transport != nullptr)
            transport->setBounds (r.removeFromBottom (24).withSizeKeepingCentre (juce::jmin (r.getWidth(), transportWidth), 24));

        r.removeFromBottom (8);

        for (auto* c : std::initializer_list<juce::Component*> { &levelLabel, &levelSlider, &clicksLabel, &clicksBox, &accentButton })
            c->setVisible (! compact);

        if (! compact)
        {
            const auto row = [&r] (juce::Label& label)
            {
                auto line = r.removeFromBottom (26);
                r.removeFromBottom (6);
                label.setBounds (line.removeFromLeft (60));
                line.removeFromLeft (8);
                return line;
            };

            accentButton.setBounds (r.removeFromBottom (24).withTrimmedLeft (68));
            r.removeFromBottom (6);
            clicksBox.setBounds (row (clicksLabel));
            levelSlider.setBounds (row (levelLabel));
            r.removeFromBottom (4);
        }

        hintArea = r.removeFromBottom (18);
        // Larger as the window's taller, with some space around them
        beatsArea = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), juce::jmax (36, r.getHeight() - 26)));
    }

private:
    static constexpr int transportWidth = 170 + CurveControls::TransportStrip::signatureWidth + 6;

    juce::String describeState() const
    {
        if (metronome.isPastCountIn())
            return "Count-in complete";

        return {};
    }

    void timerCallback() override
    {
        const auto shown = std::tuple (metronome.getBeat(), metronome.getBeatsPerBar(), metronome.isPastCountIn());

        if (shown != lastShown)
        {
            lastShown = shown;
            repaint();
        }
    }

    MetronomeNode& metronome;
    std::unique_ptr<CurveControls::TransportStrip> transport;
    juce::Label levelLabel, clicksLabel;
    juce::Slider levelSlider;
    juce::ComboBox clicksBox;
    juce::ToggleButton accentButton;
    std::unique_ptr<InternalSliderBinding> levelBinding;
    std::unique_ptr<InternalComboBoxBinding> clicksBinding;
    std::unique_ptr<InternalButtonBinding> accentBinding;
    juce::Rectangle<int> beatsArea, hintArea;
    std::tuple<int, int, bool> lastShown { -1, 0, false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MetronomeEditor)
};
}

juce::AudioProcessorEditor* MetronomeNode::createEditor()
{
    return new MetronomeEditor (*this);
}
