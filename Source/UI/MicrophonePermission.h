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

/** Whether Curve may use the microphone, asked before an input is opened.

    Opening an input (or a loopback tap) while macOS hasn't been told makes macOS ask, and blocks
    the thread that opened it until the question is answered. Curve opens its interface on the
    message thread, at launch and again after the Mac wakes, so the whole app stopped while the
    question was up, in the middle of displays and devices coming back. Asked here first instead,
    without blocking, and the input is opened once it's answered.

    macOS forgets the answer when another copy of Curve, signed differently, is given access (it
    keeps one answer per app), so a Curve that's still running can find it undetermined again. The
    answer read here is the one Curve started with, though: macOS remembers it per process, so it
    doesn't show that. CoreAudio checks each time a device is opened, so checkByOpening() asks it. */
namespace MicrophonePermission
{
    /** True while macOS hasn't been told whether Curve may use the microphone, as far as this
        process knows (see above). Any thread. */
    bool isUndetermined();

    /** True if macOS was told no: CoreAudio then gives Curve silence from every input, and the
        loopback tap, which macOS asks about too, may be silent. Message thread, a few times a
        second at most. */
    bool isDenied();

    /** Opens System Settings at Privacy & Security > Microphone. */
    void openSettings();

    /** If it's undetermined, asks macOS (once, however often this is called meanwhile) and returns
        true; onAnswered, if given, is then called on the message thread once it's answered, either
        way. Returns false if there's nothing to ask, without calling onAnswered. Any thread. */
    bool askIfUndetermined (std::function<void()> onAnswered = nullptr);

    /** Has a copy of Curve open an input (without starting it) and close it again, which makes
        macOS ask if it no longer knows; then calls onDone on the message thread. A moment, when
        macOS knows. In another process because while macOS asks, CoreAudio holds up anything in the
        process that opened the input that reads that device, and Curve reads every device, on the
        message thread, whenever the list changes (as on wake). macOS asks on Curve's behalf all the
        same. The Mac's own microphone is opened if it has one, else Curve's input, named
        fallbackInput. Message thread. */
    void checkInAnotherProcess (const juce::String& fallbackInput, std::function<void()> onDone);

    /** The command line argument that starts the copy checkInAnotherProcess() uses. */
    inline constexpr const char* checkArgument = "--curve-check-microphone";

    /** In that copy, from the start of initialise(): opens the input (macOS asks then, if it
        doesn't know) and closes it, then returns true for the copy to exit. False otherwise. */
    bool runCheckIfAsked (const juce::String& commandLine);
}

/** Whether Curve may record what other apps play (Privacy & Security > Screen & System Audio
    Recording), which Interface Loopback (In)'s tap needs: without it, the tap gives silence. */
namespace SystemAudioPermission
{
    /** True if macOS was told no. Message thread, a few times a second at most. */
    bool isDenied();

    /** Opens System Settings at Privacy & Security > Screen & System Audio Recording. */
    void openSettings();
}
