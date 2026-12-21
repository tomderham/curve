/*
  ==============================================================================

    Curve - AUNBandEQ Converter

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "OnlineCalibrationModels.h"

namespace AUNBandEQConverter
{
    /** Converts a filter quality factor (Q) to bandwidth in octaves (N). */
    double qFactorToOctaveBandwidth (double q);

    /** Converts bandwidth in octaves (N) back to quality factor (Q). */
    double octaveBandwidthToQFactor (double octaves);

    /** Returns true if the plugin description matches Apple's AUNBandEQ. */
    bool isAUNBandEQ (const juce::PluginDescription& desc);

    /** Returns true if the AudioProcessor instance is Apple's AUNBandEQ. */
    bool isAUNBandEQ (juce::AudioProcessor* proc);

    /** Finds the AUNBandEQ plugin description in a KnownPluginList. */
    std::optional<juce::PluginDescription> findAUNBandEQ (const juce::KnownPluginList& knownPlugins);
    std::optional<juce::PluginDescription> findAUNBandEQ (juce::KnownPluginList& knownPlugins);

    /** Applies an online calibration profile to an AUNBandEQ audio unit instance.
        Returns true if parameters were successfully applied.
    */
    bool applyProfileToAUNBandEQ (juce::AudioProcessor* proc, const CalibrationProfile& profile);

    /** Restores an AUNBandEQ audio processor to a previously saved state and notifies host/GUI. */
    bool restoreAUNBandEQState (juce::AudioProcessor* proc, const juce::MemoryBlock& state);

    //==============================================================================
    // For Curve's own view of it (see BandEqGraphView.h): read straight from the audio unit, as
    // the parameters JUCE lists are only those it had when it was loaded

    /** Its parameter IDs: the global gain, then each band's, as the band's index plus these. */
    enum ParameterBase
    {
        globalGainParam = 0,
        bypassBandParam = 1000,
        filterTypeParam = 2000,
        frequencyParam  = 3000,
        gainParam       = 4000,
        bandwidthParam  = 5000
    };

    /** How many bands it has now (8 unless they were changed), or 0 if it isn't an audio unit. */
    int getNumberOfBands (juce::AudioProcessor* proc);

    /** The most bands it can have (16). */
    int getMaxNumberOfBands (juce::AudioProcessor* proc);

    /** Sets how many bands it has, telling its listeners, e.g. Apple's view. False if it can't. A
        band added is off, and is saved with the audio unit's state as the others are. */
    bool setNumberOfBands (juce::AudioProcessor* proc, int numBands);

    /** A parameter's value as the audio unit has it, e.g. Hz or dB, or nothing if it can't be read. */
    std::optional<float> getParameterValue (juce::AudioProcessor* proc, int parameterId);

    /** A parameter's lowest and highest values, as the audio unit gives them. */
    std::optional<juce::Range<float>> getParameterRange (juce::AudioProcessor* proc, int parameterId);

    /** Sets a parameter on the audio unit itself, telling its listeners, JUCE's among them. Not through
        JUCE's parameter: JUCE keeps the range a parameter had when the audio unit was loaded, and
        the frequencies' top follows the sample rate, so its value would be scaled wrongly. */
    void setParameterValue (juce::AudioProcessor* proc, int parameterId, float value);

    /** The response at each of up to 1024 frequencies, in dB, as the audio unit works it out with its
        bands and global gain as they are. False if it can't, e.g. before it's prepared to play. */
    bool getFrequencyResponse (juce::AudioProcessor* proc, const std::vector<double>& frequenciesHz, std::vector<double>& responseDb);
}

