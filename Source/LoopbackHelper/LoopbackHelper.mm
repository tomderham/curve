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

#import <Foundation/Foundation.h>

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "LoopbackHelper.h"
#include "../Plugins/LoopbackTap.h"

#include <csignal>
#include <cstdio>
#include <dispatch/dispatch.h>
#include <sys/mman.h>
#include <unistd.h>

/*  Captures the loopback's audio for Curve, in a process of its own (see LoopbackCaptureHost for why).
    A program of its own too, so it's told apart from Curve in Activity Monitor, and loads none of it.
*/
static bool readLeftOut (const LoopbackRing& ring, juce::StringArray& bundleIDs)
{
    static char text[LoopbackRing::leftOutSize];

    if (! ring.readLeftOut (text))
        return false;

    bundleIDs = juce::StringArray::fromLines (juce::String::fromUTF8 (text));
    bundleIDs.removeEmptyStrings();
    return true;
}

int main (int argc, char* argv[])
{
    if (argc != 4)
    {
        std::fprintf (stderr, "Curve starts this itself, to capture other apps' audio\n");
        return 1;
    }

    const auto parent = (pid_t) std::atoi (argv[1]);

    // Not started by Curve, or Curve has ended already
    if (getppid() != parent)
        _exit (0);

    // Ends with Curve, however Curve ends: left running, it would keep other apps muted
    auto* parentEnded = dispatch_source_create (DISPATCH_SOURCE_TYPE_PROC, (uintptr_t) parent, DISPATCH_PROC_EXIT,
                                                dispatch_get_global_queue (QOS_CLASS_USER_INITIATED, 0));
    dispatch_source_set_event_handler (parentEnded, ^{ _exit (0); });
    dispatch_resume (parentEnded);

    // Again, as it may have ended just before it was watched
    if (getppid() != parent)
        _exit (0);

    auto* memory = mmap (nullptr, sizeof (LoopbackRing), PROT_READ | PROT_WRITE, MAP_SHARED, LoopbackHelper::ringFile, 0);
    if (memory == MAP_FAILED)
        _exit (1);

    auto& ring = *static_cast<LoopbackRing*> (memory);

    @autoreleasepool
    {
        // Not slowed down for having no windows
        [[[NSProcessInfo processInfo] beginActivityWithOptions: NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical
                                                        reason: @"Capturing audio for Curve"] retain];
    }

    static LoopbackTap tap (ring);

    signal (SIGTERM, SIG_IGN);
    auto* asked = dispatch_source_create (DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler (asked, ^{ tap.stop(); _exit (0); });
    dispatch_resume (asked);

    // Curve has changed the apps left out. Told again if that's while this reads them
    signal (SIGUSR1, SIG_IGN);
    auto* leftOutChanged = dispatch_source_create (DISPATCH_SOURCE_TYPE_SIGNAL, SIGUSR1, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler (leftOutChanged, ^{
        @autoreleasepool
        {
            if (juce::StringArray bundleIDs; readLeftOut (ring, bundleIDs))
                tap.setLeftOut (bundleIDs);
        }
    });
    dispatch_resume (leftOutChanged);

    LoopbackCaptureRequest request;
    readLeftOut (ring, request.leftOut);
    request.bufferSize = std::atoi (argv[2]);
    request.outputUID = juce::String::fromUTF8 (argv[3]);
    request.excluded = { parent, getpid() };
    request.onlyTapStreams = true;

    if (const auto error = tap.start (request); error.isNotEmpty())
    {
        error.copyToUTF8 (ring.message, sizeof (ring.message));
        ring.state.store (LoopbackRing::failed);
        _exit (0);
    }

    ring.state.store (LoopbackRing::running);

    auto* health = dispatch_source_create (DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer (health, dispatch_time (DISPATCH_TIME_NOW, NSEC_PER_SEC), 2 * NSEC_PER_SEC, NSEC_PER_SEC / 2);
    dispatch_source_set_event_handler (health, ^{ @autoreleasepool { tap.updateHealth(); } });
    dispatch_resume (health);

    dispatch_main();
}
