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

#include <juce_audio_basics/juce_audio_basics.h>
#include <CoreAudio/CoreAudio.h>
#include <memory>
#include <sys/types.h>
#include <vector>

#include "LoopbackRing.h"

/*  Used by Curve and by its helper (Source/LoopbackHelper), a small program that captures for it: see
    LoopbackCaptureHost. So this needs no more of JUCE than its core and audio basics.
*/

//==============================================================================
/** What to capture, and how. */
struct LoopbackCaptureRequest
{
    juce::String outputUID;      // the output device's
    int bufferSize = 0;          // asked of the aggregate device
    std::vector<pid_t> excluded; // processes left out of the tap: Curve, and what captures for it
    juce::StringArray leftOut;   // apps left out too, by bundle ID, whether they're open or not

    // Runs only the tap's streams, not the output device's own that come with it in the aggregate
    // device, so the process that captures only takes audio in
    bool onlyTapStreams = false;
};

//==============================================================================
/**
    The loopback tap itself: a process tap on the output device, muting it, in a private aggregate
    device that runs on the output device's clock, with no drift compensation, so what's captured is
    bit-perfect. Writes to a LoopbackRing. Not thread-safe: one thread at a time.
*/
class LoopbackTap
{
public:
    explicit LoopbackTap (LoopbackRing& ringToWrite);
    ~LoopbackTap();

    /** Returns why it couldn't, or an empty string. ring.message says how it's set up. */
    juce::String start (const LoopbackCaptureRequest&);
    void stop();
    bool isActive() const { return procID != nullptr; }

    /** Asks macOS whether the tap and its device are still there, for ring.deviceRunning and tapValid. */
    void updateHealth();

    /** Changes the apps left out, while it captures: what's captured of the others isn't interrupted. */
    void setLeftOut (const juce::StringArray& bundleIDs);

    /** CoreAudio's object for a process, or kAudioObjectUnknown. */
    static AudioObjectID findProcess (pid_t);

    /** CoreAudio's objects for every process of these apps. */
    static std::vector<AudioObjectID> findProcessesOf (const juce::StringArray& bundleIDs);

    /** The apps with a process that's playing now, by bundle ID. */
    static juce::StringArray findAppsPlaying();

private:
    LoopbackRing& ring;
    AudioObjectID tapID = 0, aggregateID = 0;
    AudioDeviceIOProcID procID = nullptr;

    struct Exclusions;
    std::shared_ptr<Exclusions> exclusions; // while there's a tap

    JUCE_DECLARE_NON_COPYABLE (LoopbackTap)
};
