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

#pragma once

#include <JuceHeader.h>
#include "../AudioConstants.h"
#include "LoopbackFifo.h"
#include "LoopbackRing.h"

//==============================================================================
/**
    An internal AudioProcessor that captures macOS output interface loopback
    audio natively via CoreAudio process taps.
*/
class OutputInterfaceLoopbackNode : public juce::AudioPluginInstance
{
public:
    OutputInterfaceLoopbackNode();
    ~OutputInterfaceLoopbackNode() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Interface Loopback (In)"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    void setTargetOutputDeviceName (const juce::String& name);
    void refreshCapture();
    void setActiveState (bool shouldBeActive);
    static void updateGlobalMuteBehavior();
    static void syncSystemOutputDevice (const juce::String& name);
    static bool isAnyTapActiveInGraph();

    /** For telling the user: whether any node wants the tap, whether making it has kept failing
        (for a few seconds, so a device switch's brief gap doesn't count), and whether it had to
        capture every output, in stereo, rather than only the output interface's. Any thread. */
    struct TapStatus
    {
        bool wanted = false, failing = false, capturesAllOutputs = false;
    };

    static TapStatus getTapStatus();
    static void warmUpTap (const juce::String& targetDevice, double sampleRate, int bufferSize = Curve::AudioConstants::defaultTapBufferSize);
    static bool ensureTapHealthy (const juce::String& targetDevice, double sampleRate, int bufferSize = Curve::AudioConstants::defaultTapBufferSize, bool forceReinit = false);
    // bufferSize 0 skips the buffer size check
    static bool isTapHealthy (const juce::String& targetDevice, double sampleRate, int bufferSize = 0);

    /** Whether the tap needs isTapHealthy()'s full check, from what Curve knows already: nothing is
        asked of macOS, which holds up the thread asking. False if no node wants the tap. */
    static bool doesTapLookWrong (const juce::String& targetDevice, double sampleRate, int bufferSize);
    static void teardownTap();

    /** Applies a change to the apps left out (LoopbackLeftOutApps), if anything's being captured. */
    static void updateLeftOutApps();

    /** The bundle IDs of the apps playing anything now. */
    static juce::StringArray findAppsPlaying();

    /** Whether the tap is on this interface and running, so other apps are muted there. */
    static bool isCapturingFrom (const juce::String& deviceName);
    void resetBuffers();

    // Lets the tap's own real-time thread join the same audio workgroup as the main
    // output device's IO thread, so the OS scheduler treats them as one deadline chain.
    void setAudioWorkgroup (const juce::AudioWorkgroup& workgroup);

    // Blocks Curve's audio thread missed, since it opened: the FIFOs' trouble then isn't the tap's
    inline static std::atomic<juce::uint32> missedBlocks { 0 };

private:
    // What the tap captured since the last block, from the ring it writes to into this node's FIFO:
    // audio thread, or under the callback lock
    void takeCapturedAudio (LoopbackRing&);
    void pushCaptured (const float* const* channelData, int numChannels, int numSamples);
    LoopbackRing::Reader ringReader;

    // Lock-free ring buffer components
    static constexpr int maxTapChannels = 32;
    static constexpr int ringBufferCapacity = 32768; // 2^15 samples: power-of-two alignment & fits inside L2/L3 cache
    juce::AbstractFifo fifo { ringBufferCapacity };
    juce::AudioBuffer<float> ringBuffer { maxTapChannels, ringBufferCapacity };
    LoopbackFifo::PreparedChannels preparedChannels; // of ringBuffer and dropFadeBuffer

    std::atomic<bool> isCapturing { false };
    std::atomic<bool> isPrimed { false };
    std::atomic<bool> discardRequested { false }; // set when the tap is made again, taken by processBlock
    std::atomic<bool> hadUnderrunLastBlock { false };
    std::atomic<bool> isActiveInGraph { true };
    std::atomic<int> lastTapChunk { 0 }; // frames in the tap's latest delivery (LoopbackFifo)
    LoopbackFifo::Crossfade dropCrossfade; // audio thread, or under the callback lock

    // What a drop skipped, copied as it's dropped: once it's taken from the FIFO, new audio can go
    // over it, while the crossfade still reads it. 2 ms at up to 384 kHz
    static constexpr int maxDropFade = 1024;
    juce::AudioBuffer<float> dropFadeBuffer { maxTapChannels, maxDropFade };

    // The volume keys' gain, when they control the loopback volume (OutputVolume::blockLoopbackGain)
    juce::LinearSmoothedValue<float> volumeGain { 1.0f };
    std::uint32_t seenTargetSwitches = 0; // audio thread only
    void readCapturedAudio (juce::AudioBuffer<float>&);

    // From silence, once the tap has been made again. Audio thread, or under the callback lock
    juce::LinearSmoothedValue<float> restartFade { 1.0f };

    juce::String targetOutputDeviceName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutputInterfaceLoopbackNode)
};
