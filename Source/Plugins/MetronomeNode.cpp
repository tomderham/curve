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
#include "ClickSound.h"
#include "../UI/CurveColours.h"
#include "../UI/TransportControls.h"

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();

//==============================================================================
MetronomeNode::MetronomeNode()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options levelOptions;
    levelOptions.valueToText = [] (float v) { return juce::String (v, 1) + " dB"; };
    levelOptions.textToValue = [] (const juce::String& t) { return t.getFloatValue(); };
    auto level = std::make_unique<InternalParameter> ("level", "Volume", juce::NormalisableRange<float> (-40.0f, 6.0f, 0.5f), 0.0f, levelOptions);
    levelParam = level.get();
    addHostedParameter (std::move (level));

    auto accent = InternalParameter::makeBool ("accent", "Accent", true);
    accentParam = accent.get();
    addHostedParameter (std::move (accent));

    auto clicks = InternalParameter::makeChoice ("clicks", "Clicks", { "While the transport plays", "First bar only (count-in)" }, 0);
    clicksParam = clicks.get();
    addHostedParameter (std::move (clicks));
}

void MetronomeNode::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    lastBeat = -1;
    clickPosition = -1.0;
}

void MetronomeNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    juce::AudioPlayHead::TimeSignature sig;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
            ppq = pos->getPpqPosition().orFallback (0.0);

            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

            if (const auto t = pos->getTimeSignature(); t.hasValue() && t->numerator > 0 && t->denominator > 0)
                sig = *t;
        }
    }

    beatsPerBar.store (sig.numerator, std::memory_order_relaxed);

    // Stopped, the next start clicks its first beat. A click already sounding finishes
    if (! playing)
    {
        lastBeat = -1;
        beat.store (0, std::memory_order_relaxed);
        pastCountIn.store (false, std::memory_order_relaxed);
    }

    const auto gain = juce::Decibels::decibelsToGain (levelParam->get());
    const bool accent = accentParam->isOn();
    const bool firstBarOnly = clicksParam->getIndex() == (int) Clicks::firstBar;
    const auto beatLength = 4.0 / sig.denominator;               // In quarter notes, as ppq is
    const auto quartersPerSample = bpm / 60.0 / sampleRate;
    const auto clickLength = Curve::Click::lengthSeconds * sampleRate;

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        if (playing)
        {
            // A little allowance, so a beat that falls on a sample isn't taken for the one before
            const auto thisBeat = (juce::int64) std::floor ((ppq + i * quartersPerSample) / beatLength + 1.0e-9);

            if (thisBeat != lastBeat)
            {
                lastBeat = thisBeat;
                const auto inBar = (int) (thisBeat % sig.numerator);
                const bool sounds = ! firstBarOnly || thisBeat < sig.numerator;

                if (sounds)
                {
                    clickPosition = 0.0;
                    clickIsFirstBeat = accent && inBar == 0;
                }

                beat.store (sounds ? inBar + 1 : 0, std::memory_order_relaxed);
                pastCountIn.store (! sounds, std::memory_order_relaxed);
            }
        }

        if (clickPosition < 0.0)
            continue;

        const auto sample = Curve::Click::sample (clickPosition, sampleRate, clickIsFirstBeat) * gain;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.getWritePointer (ch)[i] = sample;

        clickPosition += 1.0;

        if (clickPosition >= clickLength)
            clickPosition = -1.0;
    }
}

//==============================================================================
void MetronomeNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("METRONOME");
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("accent", accentParam->isOn());
    xml.setAttribute ("clicks", clicksParam->getIndex());
    copyXmlToBinary (xml, destData);
}

void MetronomeNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        levelParam->setValueNotifyingHost (levelParam->getRange().convertTo0to1 ((float) xml->getDoubleAttribute ("level", 0.0)));
        accentParam->setValueNotifyingHost (xml->getBoolAttribute ("accent", true) ? 1.0f : 0.0f);
        clicksParam->setValueNotifyingHost (clicksParam->getRange().convertTo0to1 ((float) juce::jlimit (0, 1, xml->getIntAttribute ("clicks"))));
    }
}

bool MetronomeNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void MetronomeNode::describe (juce::PluginDescription& description)
{
    description.name = "Metronome";
    description.descriptiveName = "Clicks on each beat while the transport plays";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Metronome";
    description.uniqueId = (int) uniqueId;
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 2;
}

//==============================================================================
namespace
{
/*  The beats of the bar, the one it's on lit, the first larger. Then the transport, to start and
    stop it here, and the options, which a small window leaves out.
*/
class MetronomeEditor final : public juce::AudioProcessorEditor,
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
        levelSlider.setTooltip ("Click volume (MIDI-learnable)");
        levelSlider.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (levelSlider);
        levelBinding = std::make_unique<InternalSliderBinding> (metronome.getLevelParameter(), levelSlider);

        setUpLabel (clicksLabel, "Clicks");
        clicksBox.addItemList ({ "While the transport plays", "First bar only (count-in)" }, 1);
        clicksBox.setTooltip ("Clicks on every beat while the transport plays, or only for the first bar after it starts");
        addAndMakeVisible (clicksBox);
        clicksBinding = std::make_unique<InternalComboBoxBinding> (metronome.getClicksParameter(), clicksBox);

        accentButton.setButtonText ("Accent the First Beat");
        accentButton.setTooltip ("The first beat of each bar clicks higher (MIDI-learnable)");
        addAndMakeVisible (accentButton);
        accentBinding = std::make_unique<InternalButtonBinding> (metronome.getAccentParameter(), accentButton);

        setResizable (true, false);
        setResizeLimits (240, 100, 1200, 600);
        setSize (380, 230);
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
        const auto gap = 8.0f;
        const auto area = beatsArea.toFloat();
        const auto size = juce::jmin (area.getHeight(), (area.getWidth() - gap * (float) (beats - 1)) / (float) beats);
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
        beatsArea = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 36));
    }

private:
    static constexpr int transportWidth = 170 + CurveControls::TransportStrip::signatureWidth + 6;

    juce::String describeState() const
    {
        if (metronome.getBeat() == 0 && ! metronome.isPastCountIn())
            return "Clicks when the transport plays";

        if (metronome.isPastCountIn())
            return "Count-in done";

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
