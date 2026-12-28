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
#include <dispatch/dispatch.h>
#include <memory>
#include <sys/types.h>

#include "LoopbackRing.h"

struct LoopbackCaptureRequest;
class LoopbackCapture;

//==============================================================================
/**
    Mutes other apps while Curve moves to the output macOS has changed to. The capture mutes them only
    on its own interface, and they move at once, so until Curve has followed, which takes about a
    second, they'd be heard straight, without the preset's processing or volume: perhaps much louder.

    Message thread. macOS removes the mute if Curve ends.
*/
class LoopbackSwitchMute : private juce::Timer
{
public:
    ~LoopbackSwitchMute() override { end(); }

    /** Mutes every app but Curve until isDoneIn says so, or for limitMs. */
    void begin (std::function<bool()> isDoneIn);
    void end();

private:
    /** In case the new interface never opens: other apps' sound comes back, as it is. */
    static constexpr juce::uint32 limitMs = 5000;

    void timerCallback() override;

    std::function<bool()> isDone;
    juce::uint32 tap = 0; // the AudioObjectID
    juce::uint32 startedMs = 0;
};

//==============================================================================
/**
    Runs the capture for Curve, in a helper process when it can.

    macOS won't switch AirPods to another device by itself while one process has audio going both in
    and out, and the tap counts as in. With the tap in a process of its own, Curve only plays, as a
    music app does. The helper is this same app, started with an argument, and ends when Curve does.

    If the helper can't be started, or keeps ending, the capture runs in this process instead.
*/
class LoopbackCaptureHost
{
public:
    LoopbackCaptureHost();
    ~LoopbackCaptureHost();

    /** Captures what other apps play to the output device with this CoreAudio UID. bufferSize is
        asked of the capture's device. Blocks until it's capturing, or couldn't. */
    bool start (const juce::String& outputUID, int bufferSize);
    void stop();

    /** False once stopped, or if the helper ended. */
    bool isActive();

    /** Brings ring.deviceRunning and tapValid up to date. The helper does so by itself. */
    void updateHealth();

    LoopbackRing& getRing() { return *ring; }

    /** The process capturing for Curve, or 0. Any thread. */
    static pid_t getHelperPid() noexcept { return helperPid.load (std::memory_order_acquire); }

    /** Called on the message thread if the helper ends by itself. */
    std::function<void()> onHelperEnded;

    /** At the very start of main(): in a helper, captures until Curve ends and never returns.
        Otherwise does nothing. */
    static void runHelperIfAsked (int argc, char* argv[]);

private:
    enum class Outcome { capturing, refused, unavailable };
    Outcome startHelper (const LoopbackCaptureRequest&);
    void stopHelper();
    void watchHelper (pid_t);
    void helperTrouble (const char* what);

    LoopbackRing* ring = nullptr; // shared memory, kept for as long as Curve runs
    int ringFile = -1;
    std::unique_ptr<LoopbackCapture> inProcess;
    dispatch_source_t exitSource = nullptr;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true); // message thread

    // Helpers that wouldn't start, or ended by themselves, lately: after a few, no more are tried
    static constexpr int maxTroubles = 3;
    static constexpr juce::uint32 troubleForgottenMs = 10 * 60 * 1000;
    int troubles = 0;
    std::atomic<pid_t> foundEnded { 0 };    // the last helper isActive() found had ended
    juce::uint32 lastTroubleMs = 0;

    inline static std::atomic<pid_t> helperPid { 0 };

    JUCE_DECLARE_NON_COPYABLE (LoopbackCaptureHost)
};
