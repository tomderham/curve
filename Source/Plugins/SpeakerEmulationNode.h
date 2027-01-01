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
#include "ConvolutionDsp.h"
#include "InternalParameter.h"
#include "EffectPresets.h"
#include "SpeakerEmulationDsp.h"
#include "WindowViews.h"

#include <atomic>
#include <memory>
#include <mutex>

//==============================================================================
/**
    Two speakers in a room, on headphones: each speaker reaches each ear, with the room's
    reflections and ambience (see SpeakerEmulationDsp.h). Two models: Classic, a control room's
    response through the crossfeed's paths, with Size and Damping; Natural, a room made from its
    dimensions, finish, treatment, reflections and the speakers' kind and place, heard through a measured
    head that Head and Pinna scale to the listener's. The four impulse responses are made for the
    session's rate when it's prepared, and again, on a thread of their own, when a setting changes;
    the new ones crossfade in over 50 ms. Played by a zero-latency convolution.

    It has its own bypass, so its window can have a bypass switch; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms.
*/
class SpeakerEmulationNode : public juce::AudioPluginInstance,
                             public Curve::HasWindowViews,
                             public Curve::HasEffectPresets,
                             private juce::AudioProcessorParameter::Listener,
                             private juce::AsyncUpdater
{
public:
    SpeakerEmulationNode();
    ~SpeakerEmulationNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;   // clears what it's still playing, e.g. when unmuted or unbypassed
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Headphone Speaker Emulation"; }
    bool hasFootswitch() const override { return false; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
    // The factory presets
    int getNumPrograms() override { return presets.getNumFactory(); }
    int getCurrentProgram() override { return presets.getCurrentFactory(); }
    void setCurrentProgram (int index) override { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override { return presets.getFactoryName (index); }
    Curve::EffectPresets& getEffectPresets() override { return presets; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    /** The room (reflections and ambience) against the speakers' direct sound, -30 (off) to +10 dB. */
    InternalParameter& getAmbienceParameter() noexcept { return *ambienceParam; }
    /** The room's times, 50 to 200%. */
    InternalParameter& getSizeParameter() noexcept     { return *sizeParam; }
    /** How much shorter the treble decays, 0 to 100%. */
    InternalParameter& getDampingParameter() noexcept  { return *dampingParam; }
    InternalParameter& getBypassParam() noexcept       { return *bypassParam; }

    /** Classic or Natural. */
    InternalParameter& getModelParameter() noexcept    { return *modelParam; }

    // Natural's: the room in meters, the speakers' distance (m) and angle (degrees), the walls' treatment and
    // how much of a bounce stays a clear reflection (%)
    InternalParameter& getWidthParameter() noexcept     { return *widthParam; }
    InternalParameter& getLengthParameter() noexcept    { return *lengthParam; }
    InternalParameter& getHeightParameter() noexcept    { return *heightParam; }
    InternalParameter& getDistanceParameter() noexcept  { return *distanceParam; }
    InternalParameter& getAngleParameter() noexcept     { return *angleParam; }
    InternalParameter& getTreatmentParameter() noexcept { return *treatmentParam; }
    InternalParameter& getReflectionsParameter() noexcept { return *reflectionsParam; }
    /** What the treatment and the floor are made of: Panels or Wood. */
    InternalParameter& getFinishParameter() noexcept    { return *finishParam; }
    /** The speakers: Mains (flush in the front wall), Midfield, Coaxial or Nearfield. */
    InternalParameter& getMonitorsParameter() noexcept  { return *monitorsParam; }
    /** The listener's head and pinnae, as a share of the measured head's (%). */
    InternalParameter& getHeadParameter() noexcept      { return *headParam; }
    InternalParameter& getPinnaParameter() noexcept     { return *pinnaParam; }
    /** A mixing console in front of the listener (on or off); Room EQ, how far the bass is corrected (%). */
    InternalParameter& getConsoleParameter() noexcept      { return *consoleParam; }
    InternalParameter& getRoomEqParameter() noexcept    { return *roomEqParam; }
    /** On: the speakers' level stays the same at any distance. Off: it falls with distance, as a real one does. */
    InternalParameter& getHoldLevelParameter() noexcept { return *holdLevelParam; }

    /** What the window shows for these values of Distance and Angle: the ones the room allows, with the
        other settings as they are, which may be less than set. */
    juce::String getDistanceText (double set) const;
    juce::String getAngleText (double set) const;

    /** Whether the responses for the current settings are still being made (what plays is the last
        settings'). For the window; never waits for the build. */
    bool isUpdating();

    /** The picture of the responses last made, if they've been made since 'made', which it updates. For
        the window; never waits for a build. */
    bool getNewPicture (int& made, SpeakerEmulationDsp::Tail& picture);

    /** Waits until the responses for the current settings are playing, or about to be. */
    bool waitUntilBuilt (int milliseconds);

    /** Rendering to a file, before the first block: waits for the room, which is then heard from the
        first sample. */
    void settleForRender()    { waitUntilBuilt (10000); player.settle(); }

private:
    class Builder;

    SpeakerEmulationDsp::Settings currentSettings() const;

    /** Monitors changed: Distance, if it's still the last kind's default, moves to the new kind's. */
    void parameterValueChanged (int parameterIndex, float newValue) override;
    void parameterGestureChanged (int, bool) override {}

    /** Makes and hands over the responses for this rate and these settings, unless they're the last
        ones handed over. Any thread but the audio thread. */
    void build (double rate, const SpeakerEmulationDsp::Settings& settings, const SpeakerEmulationDsp::ShouldStop& shouldStop);

    InternalParameter* ambienceParam = nullptr;
    InternalParameter* sizeParam = nullptr;
    InternalParameter* dampingParam = nullptr;
    InternalParameter* bypassParam = nullptr;
    InternalParameter* modelParam = nullptr;
    InternalParameter* widthParam = nullptr;
    InternalParameter* lengthParam = nullptr;
    InternalParameter* heightParam = nullptr;
    InternalParameter* distanceParam = nullptr;
    InternalParameter* angleParam = nullptr;
    InternalParameter* treatmentParam = nullptr;
    InternalParameter* reflectionsParam = nullptr;
    InternalParameter* finishParam = nullptr;
    InternalParameter* monitorsParam = nullptr;
    InternalParameter* headParam = nullptr;
    InternalParameter* pinnaParam = nullptr;
    InternalParameter* consoleParam = nullptr;
    InternalParameter* roomEqParam = nullptr;
    InternalParameter* holdLevelParam = nullptr;
    std::atomic<int> lastMonitors { 0 };
    std::atomic<bool> loadingState { false };   // a preset's own Distance stays

    // Monitors can change on any thread, e.g. a host's audio thread: Distance follows on the message thread
    static constexpr int noMonitors = -1;
    std::atomic<int> monitorsToFollowFrom { noMonitors };   // the kind before the change
    void handleAsyncUpdate() override;

    ConvolutionDsp::Player player;
    std::mutex buildLock;
    double builtRate = 0.0;                       // under buildLock
    SpeakerEmulationDsp::Settings builtSettings;  // under buildLock
    ConvolutionDsp::Matrix builtResponses;        // under buildLock; before the distance's gain
    SpeakerEmulationDsp::Tail builtPicture;       // under buildLock
    int buildsMade = 0;                           // under buildLock
    std::atomic<double> preparedRate { 0.0 };

    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 playing the room, 1 passing the input through
    juce::AudioBuffer<float> dryBuffer;

    std::unique_ptr<Builder> builder;   // after the player: goes first

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, and head and pinna,
    // which are the listener's, as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets();
    Curve::EffectPresets presets { "Headphone Speaker Emulation", makeFactoryPresets(), { "bypass", "head", "pinna" } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpeakerEmulationNode)
};
