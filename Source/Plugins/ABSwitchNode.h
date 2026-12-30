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
#include "AudioThreadNotifier.h"
#include "InternalParameter.h"
#include "LoudnessMatch.h"
#include "NodeBuses.h"
#include "WindowViews.h"

//==============================================================================
/**
    Switches between two to four sources or destinations, in one of two modes:

    - Inputs: plays one of its inputs, A (the main input), B, C and D (more inputs of the same
      width), to compare plug-ins or settings fed the same sound. The graph delays the earlier
      inputs to line them all up, as for any node's, so a plug-in's latency doesn't shift one
      against another.
    - Outputs: sends its input to one of its outputs, A (the main output), B, C and D, the others
      silent: to switch between chains whose effects ring out when switched away from, or between
      destinations such as speakers and headphones.

    The mode is the buses: more than one output is Outputs. A switch crossfades over 5 ms, so it
    doesn't click. 0 added latency.

    In Inputs mode, Match Levels listens to all the inputs for a few seconds, then turns the louder
    ones down to the quietest, so that the louder one doesn't sound better for being louder. The
    trims then stay as they are until it's turned off.

    Bypassed, nothing's switched: Outputs sends its input to every output, and Inputs plays A.
*/
class ABSwitchNode : public juce::AudioPluginInstance,
                     public Curve::NodeBuses::BusNames,
                     public Curve::HasLiveView,
                     private juce::AudioProcessorParameter::Listener
{
public:
    enum class Mode { inputs, outputs };

    explicit ABSwitchNode (Mode initialMode = Mode::inputs);
    ~ABSwitchNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool hasSwitchAndCustomViews() const override { return false; }     // live, it's one large button
    const juce::String getName() const override { return "A/B Switch"; }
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
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    /** Buses come and go on the side that switches. One input and one output, on the way from
        one mode to the other (a preset's buses are restored one at a time), is allowed too. */
    bool canAddBus (bool isInput) const override;
    bool canRemoveBus (bool isInput) const override;

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    /** The main buses' names follow the mode: "A" and "Output", or "Input" and "A". */
    juce::String getBusDisplayName (bool isInput, int bus) const override;

    //==============================================================================
    static constexpr int minChoices = 2, maxChoices = 4;
    static constexpr double crossfadeSeconds = 0.005;

    /** Outputs when there's more than one output. */
    Mode getMode() const noexcept { return getBusCount (false) > 1 ? Mode::outputs : Mode::inputs; }

    /** Changes the mode on the message thread, keeping the count and the choice. The main input
        and the main output, and their connections, stay; the other side's buses go. */
    void setMode (Mode);

    /** The inputs or outputs switched between, 2 to 4: A and B, and C and D if added. */
    int getNumChoices() const noexcept { return std::max (getBusCount (true), getBusCount (false)); }

    /** Adds or removes inputs or outputs from the end, on the message thread; the host keeps the
        connections of those that stay. A selection past the last moves to it. */
    void setNumChoices (int count);

    /** 0 = A, 1 = B, 2 = C, 3 = D. */
    InternalParameter& getSelectParameter() noexcept { return *selectParam; }
    InternalParameter& getBypassParam() noexcept    { return *bypassParam; }

    /** The input or output chosen, 0 for A; past the last, the last. */
    int getSelected() const noexcept { return std::min (selectParam->getIndex(), getNumChoices() - 1); }
    void select (int choice);

    /** The one chosen before the current one, for Space: back and forth between two. */
    int getPrevious() const noexcept { return previous.load(); }

    /** The user's name for a choice, e.g. "Clean", or none. Message thread. */
    juce::String getCustomName (int choice) const { return customNames[(size_t) choice]; }
    void setCustomName (int choice, const juce::String& name);
    static constexpr int maxNameLength = 24;

    /** What a choice is shown as: its own name, or its letter. */
    juce::String getDisplayName (int choice) const { return customNames[(size_t) choice].isNotEmpty() ? customNames[(size_t) choice] : choiceName (choice); }

    /** Match Levels, for Inputs mode, on the message thread. Listening, it waits for enough sound,
        and is matched once it has it, if two inputs or more are heard. */
    enum class Match { off, listening, matched };
    Match getMatch() const noexcept { return match.load (std::memory_order_acquire); }
    void startMatching();
    void stopMatching();

    /** How far an input is turned down, in dB: 0 or less. */
    float getTrimDb (int choice) const noexcept { return trimsDb[(size_t) choice].load (std::memory_order_relaxed); }

    static constexpr int matchSeconds = 5;
    static constexpr float maxTrimDb = 24.0f;

    /** A choice's letter: its key, and how it's saved. */
    static juce::String choiceName (int choice) { return juce::String::charToString ((juce::juce_wchar) ('A' + choice)); }

protected:
    bool canApplyBusCountChange (bool isInput, bool isAddingBuses, BusProperties& outNewBusProperties) override;

private:
    static BusesProperties makeBuses (Mode);
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}

    void listen (const juce::AudioBuffer<float>&, int numSamples, int channels);
    void clearTrims() noexcept;
    double getTargetTrim (int k) const noexcept;
    void switchInputs (juce::AudioBuffer<float>&, int numSamples, int channels);
    void switchOutputs (juce::AudioBuffer<float>&, int numSamples, int channels);

    std::array<juce::String, maxChoices> customNames;
    InternalParameter* selectParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    std::atomic<int> current { 0 }, previous { 1 };
    // The crossfade, from a mix (of the inputs, or of the outputs' gains: one of them, or where a
    // fade had got to) to one
    std::array<double, maxChoices> from {};
    int target = 0;                         // the one chosen, or every output when bypassed
    static constexpr int everyOutput = maxChoices;
    int getTarget() const noexcept;
    double targetGain (int k) const noexcept { return k == target || target == everyOutput ? 1.0 : 0.0; }
    double position = 1.0, step = 1.0;   // 0 to 1, per sample

    // Match Levels: asked for on the message thread, worked out on the audio thread
    std::atomic<Match> match { Match::off };
    std::atomic<bool> matchRestart { false };
    std::array<std::atomic<float>, maxChoices> trimsDb {};
    LoudnessMatch loudness { matchSeconds * LoudnessMatch::blocksPerSecond };
    std::array<double, maxChoices> trims { 1.0, 1.0, 1.0, 1.0 };     // the gains as they are, on their way to the trims
    double trimStep = 1.0;

    // Matched, some seconds after it was asked for: the trims are saved, so it's a change. Last, to go first
    Curve::AudioThreadNotifier justMatched { [this] { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABSwitchNode)
};
