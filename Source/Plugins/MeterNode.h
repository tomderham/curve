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
#include "LoudnessMatch.h"
#include "MeterDsp.h"
#include "NodeBuses.h"
#include "SpectrumDsp.h"

//==============================================================================
/**
    An internal AudioProcessor that shows levels, VU, loudness, a spectrum or the stereo
    image of its input. It has no outputs by default, so it can branch off any pin. Outputs
    can be enabled to put it inline, where audio passes through untouched, with 0 latency.

    With a second input, B, it compares the two. The graph delays the earlier one to line them
    up, as for any node's inputs. Only the first, A, is passed through.

    It only measures while its window is open, so a closed meter costs nothing.
    The spectrum's FFT runs on the message thread, from samples copied through a
    FIFO only while that view is showing.
*/
class MeterNode : public juce::AudioPluginInstance,
                  public Curve::NodeBuses::BusNames
{
public:
    enum class Mode { levels = 0, vu, loudness, spectrum, stereo };
    enum class SpectrumStyle { combined = 0, split, spectrogram };

    static constexpr int maxInputs = 2;

    MeterNode();

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Meter"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    /** A second input, as wide as the first, can come and go; no more outputs can. */
    bool canAddBus (bool isInput) const override       { return isInput && getBusCount (true) < maxInputs; }
    bool canRemoveBus (bool isInput) const override    { return isInput && getBusCount (true) > 1; }
    juce::String getBusDisplayName (bool isInput, int bus) const override;

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    /** Of the first input, A, or the second, B. */
    MeterDsp& getDsp (int input = 0) noexcept { return dsps[(size_t) input]; }

    /** Whether it has a second input to compare with. */
    bool isComparing() const noexcept { return getBusCount (true) > 1; }

    /** Adds or removes the second input, on the message thread. The host keeps the first's connections. */
    void setComparing (bool shouldCompare);

    /** How much louder B is than A, in LU, over the moments both were heard; or noOffset. */
    static constexpr float noOffset = MeterDsp::noLoudness;
    float getLoudnessOffset() const noexcept { return loudnessOffset.load (std::memory_order_relaxed); }

    /** Whether B's curves are drawn as if it were as loud as A. */
    bool getMatchLevels() const noexcept { return matchLevels; }
    void setMatchLevels (bool shouldMatch) noexcept { matchLevels = shouldMatch; }

    /** How long the comparison averages over. */
    static constexpr int averageSeconds[] { 3, 10, 30, 300 };
    int getAverageSeconds() const noexcept { return averageTime.load (std::memory_order_relaxed); }
    void setAverageSeconds (int seconds) noexcept;

    /** Starts the averages of both inputs, and their loudness, again. */
    void resetComparison() noexcept;

    /** It measures while anything shows it: its window, or the menu bar panel. Message thread. */
    void addMeasurer()      { if (measurers++ == 0) setMeasuring (true); }
    void removeMeasurer()   { if (measurers > 0 && --measurers == 0) setMeasuring (false); }
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }

    Mode getMode() const noexcept { return mode; }
    void setMode (Mode newMode) noexcept { mode = newMode; }

    static constexpr int vuReferences[] { -20, -18, -14, -10 };   // common 0 VU alignments, in dBFS
    int getVuReferenceDb() const noexcept { return vuReferenceDb; }
    void setVuReferenceDb (int newReference) noexcept { vuReferenceDb = newReference; }

    SpectrumStyle getSpectrumStyle() const noexcept { return spectrumStyle; }
    void setSpectrumStyle (SpectrumStyle newStyle) noexcept { spectrumStyle = newStyle; }

    struct Size { int x, y; };
    Size getEditorSize() const noexcept { return editorSize; }
    void setEditorSize (Size newSize) noexcept { editorSize = newSize; }

    // Message thread, by one reader at a time: the samples, at the rate they were played at
    void setSpectrumWanted (bool shouldCopy) noexcept { spectrumWanted.store (shouldCopy, std::memory_order_relaxed); }
    SpectrumDsp::Fifo& getSpectrumFifo (int input = 0) noexcept { return spectrumFifos[(size_t) input]; }

protected:
    bool canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties) override;

private:
    void setMeasuring (bool shouldMeasure) noexcept;

    std::array<MeterDsp, maxInputs> dsps;
    LoudnessMatch loudnessMatch { averageSeconds[std::size (averageSeconds) - 1] * LoudnessMatch::blocksPerSecond };
    std::atomic<float> loudnessOffset { noOffset };
    std::atomic<int> averageTime { 10 };
    std::atomic<bool> matchResetRequested { false };
    bool matchLevels = true;

    int measurers = 0;
    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<bool> spectrumWanted { false }, measuring { false };

    std::array<SpectrumDsp::Fifo, maxInputs> spectrumFifos;

    Mode mode = Mode::levels;
    int vuReferenceDb = -18;
    SpectrumStyle spectrumStyle = SpectrumStyle::combined;
    Size editorSize { 450, 230 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeterNode)
};
