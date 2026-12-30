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
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "LoopbackCapture.h"
#include "LoopbackLeftOutApps.h"
#include "LoopbackTap.h"
#include "../LoopbackHelper/LoopbackHelper.h"
#include "../AudioDiagnostics.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

//==============================================================================
void LoopbackSwitchMute::begin (std::function<bool()> isDoneIn)
{
    isDone = std::move (isDoneIn);
    startedMs = juce::Time::getMillisecondCounter();
    startTimer (25);

    if (tap != 0)
        return;

    @autoreleasepool
    {
        // As in LoopbackTap::start(): Curve's own output is never muted
        const auto self = LoopbackTap::findProcess (getpid());

        if (self == kAudioObjectUnknown)
            return end();

        // Nor the apps the loopback leaves out, which are heard straight anyway
        NSMutableArray* excluded = [NSMutableArray arrayWithObject: @(self)];
        for (const auto process : LoopbackTap::findProcessesOf (LoopbackLeftOutApps::getBundleIDs()))
            [excluded addObject: @(process)];

        CATapDescription* description = [[[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses: excluded] autorelease];
        description.UUID = [NSUUID UUID];
        description.muteBehavior = CATapMuted; // for as long as it's there: nothing reads it

        AudioObjectID made = 0;

        if (AudioHardwareCreateProcessTap (description, &made) != noErr || made == 0)
            return end();

        tap = made;
        CURVE_AUDIO_LOG ("[SwitchMute] Other apps muted while Curve follows macOS's output");
    }
}

void LoopbackSwitchMute::end()
{
    stopTimer();
    isDone = nullptr;

    if (tap == 0)
        return;

    AudioHardwareDestroyProcessTap ((AudioObjectID) std::exchange (tap, 0));
    CURVE_AUDIO_LOG ("[SwitchMute] Unmuted after %u ms", (unsigned) (juce::Time::getMillisecondCounter() - startedMs));
}

void LoopbackSwitchMute::timerCallback()
{
    if (isDone == nullptr || isDone() || juce::Time::getMillisecondCounter() - startedMs > limitMs)
        end();
}

//==============================================================================
LoopbackCaptureHost::LoopbackCaptureHost()
{
    // Memory with no file behind it, and no name once it's open: only a helper given it can reach it
    const auto name = "/curve." + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
    ringFile = shm_open (name.toRawUTF8(), O_RDWR | O_CREAT | O_EXCL, 0600);

    if (ringFile >= 0)
    {
        shm_unlink (name.toRawUTF8());
        fcntl (ringFile, F_SETFD, FD_CLOEXEC); // not for the plug-in scanner, say

        if (ftruncate (ringFile, (off_t) sizeof (LoopbackRing)) == 0)
            if (auto* memory = mmap (nullptr, sizeof (LoopbackRing), PROT_READ | PROT_WRITE, MAP_SHARED, ringFile, 0); memory != MAP_FAILED)
                ring = static_cast<LoopbackRing*> (memory);
    }

    if (ring == nullptr)
    {
        // Only this process's, so there can be no helper
        if (ringFile >= 0)
            close (std::exchange (ringFile, -1));

        ring = static_cast<LoopbackRing*> (std::calloc (1, sizeof (LoopbackRing)));
    }

    inProcess = std::make_unique<LoopbackTap> (*ring);
}

// The ring is left for macOS to take back when Curve ends: a node may still be reading it
LoopbackCaptureHost::~LoopbackCaptureHost()
{
    *alive = false;
    stop();
}

bool LoopbackCaptureHost::start (const juce::String& outputUID, int bufferSize)
{
    stop();
    ring->measuring.store (AudioDiagnostics::isRecording());

    if (troubles > 0 && juce::Time::getMillisecondCounter() - lastTroubleMs > troubleForgottenMs)
        troubles = 0;

    auto* settings = getUserSettings();
    const bool wanted = settings == nullptr || settings->getBoolValue ("loopbackInHelper", true);
    LoopbackCaptureRequest request;
    request.outputUID = outputUID;
    request.bufferSize = bufferSize;
    request.excluded = { getpid() };
    request.leftOut = LoopbackLeftOutApps::getBundleIDs();
    ring->writeLeftOut (request.leftOut.joinIntoString ("\n").toRawUTF8()); // the helper's not there yet

    if (wanted && ringFile >= 0 && troubles < maxTroubles)
    {
        const auto outcome = startHelper (request);

        // Refused by macOS, it would be here too. Tried again by the health check, as ever
        if (outcome != Outcome::unavailable)
            return outcome == Outcome::capturing;
    }

    request.onlyTapStreams = false;
    ring->beginGeneration();
    const auto error = inProcess->start (request);
    CURVE_AUDIO_LOG ("[LoopbackCapture] In Curve's own process: %s", error.isEmpty() ? ring->message : error.toRawUTF8());
    ring->state.store (error.isEmpty() ? LoopbackRing::running : LoopbackRing::failed);
    return error.isEmpty();
}

LoopbackCaptureHost::Outcome LoopbackCaptureHost::startHelper (const LoopbackCaptureRequest& request)
{
    ring->message[0] = 0;
    ring->state.store (LoopbackRing::starting);
    ring->beginGeneration();

    const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                                .getParentDirectory().getSiblingFile ("Helpers").getChildFile (LoopbackHelper::name).getFullPathName();
    const auto parent = juce::String ((int) getpid());
    const auto bufferSize = juce::String (request.bufferSize);
    const char* arguments[] { executable.toRawUTF8(), parent.toRawUTF8(), bufferSize.toRawUTF8(), request.outputUID.toRawUTF8(), nullptr };

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init (&files);
    posix_spawn_file_actions_addopen (&files, 0, "/dev/null", O_RDONLY, 0);

    // Copied to its own number, it would still be closed
    if (ringFile == LoopbackHelper::ringFile)
        posix_spawn_file_actions_addinherit_np (&files, ringFile);
    else
        posix_spawn_file_actions_adddup2 (&files, ringFile, LoopbackHelper::ringFile);

    posix_spawn_file_actions_addinherit_np (&files, 1);
    posix_spawn_file_actions_addinherit_np (&files, 2);

    // Nothing else that's open here, nor this thread's blocked signals
    posix_spawnattr_t attributes;
    posix_spawnattr_init (&attributes);
    sigset_t none, usual;
    sigemptyset (&none);
    sigemptyset (&usual);
    sigaddset (&usual, SIGTERM);
    posix_spawnattr_setsigmask (&attributes, &none);
    posix_spawnattr_setsigdefault (&attributes, &usual);
    posix_spawnattr_setflags (&attributes, (short) (POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF));

    const auto began = juce::Time::getMillisecondCounter();
    pid_t pid = 0;
    const int error = posix_spawn (&pid, executable.toRawUTF8(), &files, &attributes, const_cast<char* const*> (arguments), environ);
    posix_spawn_file_actions_destroy (&files);
    posix_spawnattr_destroy (&attributes);

    if (error != 0)
    {
        helperTrouble ("couldn't be started");
        return Outcome::unavailable;
    }

    helperPid.store (pid, std::memory_order_release);

    // A moment, usually. The device can take a second or two to start after waking
    const char* trouble = nullptr;
    while (ring->state.load() == LoopbackRing::starting && trouble == nullptr)
    {
        int status = 0;

        if (waitpid (pid, &status, WNOHANG) == pid)
        {
            helperPid.store (0, std::memory_order_release);
            CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process ended as it started, status %d", status);

            if (ring->state.load() == LoopbackRing::starting)
                trouble = "ended before capturing";
        }
        else if (juce::Time::getMillisecondCounter() - began > 5000)
        {
            trouble = "took too long to start";
        }
        else
        {
            juce::Thread::sleep (2);
        }
    }

    const auto elapsed = juce::Time::getMillisecondCounter() - began;

    if (trouble != nullptr)
    {
        stopHelper();
        helperTrouble (trouble);
        return Outcome::unavailable;
    }

    juce::ignoreUnused (elapsed);
    CURVE_AUDIO_LOG ("[LoopbackCapture] In a helper process, %d, after %u ms: %s", (int) pid, (unsigned) elapsed, ring->message);

    if (ring->state.load() != LoopbackRing::running)
    {
        stopHelper();
        return Outcome::refused;
    }

    watchHelper (pid);
    return Outcome::capturing;
}

void LoopbackCaptureHost::helperTrouble (const char* what)
{
    ++troubles;
    lastTroubleMs = juce::Time::getMillisecondCounter();
    juce::ignoreUnused (what);
    CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process %s (%d of %d before capturing in Curve's own)", what, troubles, maxTroubles);
}

void LoopbackCaptureHost::watchHelper (pid_t pid)
{
    exitSource = dispatch_source_create (DISPATCH_SOURCE_TYPE_PROC, (uintptr_t) pid, DISPATCH_PROC_EXIT, dispatch_get_main_queue());

    auto stillAlive = alive;
    dispatch_source_set_event_handler (exitSource, ^{
        // Not if it was stopped meanwhile, or another has taken its place
        if (*stillAlive && (helperPid.load() == pid || foundEnded.load() == pid) && onHelperEnded != nullptr)
            onHelperEnded();
    });
    dispatch_resume (exitSource);
}

void LoopbackCaptureHost::stopHelper()
{
    if (exitSource != nullptr)
    {
        dispatch_source_cancel (exitSource);
        dispatch_release (exitSource);
        exitSource = nullptr;
    }

    const auto pid = helperPid.load();
    if (pid <= 0)
        return;

    // Asked first, so the tap is gone in good order before the interface is closed or reopened. It
    // must be gone before another starts, as both would write to the ring
    kill (pid, SIGTERM);
    const auto began = juce::Time::getMillisecondCounter();
    bool killed = false;

    for (;;)
    {
        int status = 0;
        const auto result = waitpid (pid, &status, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD))
            break;

        if (! killed && juce::Time::getMillisecondCounter() - began > 500)
        {
            CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process didn't stop when asked, so it was ended");
            kill (pid, SIGKILL);
            killed = true;
        }

        juce::Thread::sleep (2);
    }

    helperPid.store (0, std::memory_order_release);
}

void LoopbackCaptureHost::updateLeftOutApps()
{
    const auto bundleIDs = LoopbackLeftOutApps::getBundleIDs();
    inProcess->setLeftOut (bundleIDs);

    if (! isActive() || inProcess->isActive())
        return; // read as it next starts

    ring->writeLeftOut (bundleIDs.joinIntoString ("\n").toRawUTF8());

    if (const auto pid = helperPid.load(); pid > 0)
        kill (pid, SIGUSR1);
}

void LoopbackCaptureHost::stop()
{
    stopHelper();
    inProcess->stop();
    ring->state.store (LoopbackRing::idle);
}

bool LoopbackCaptureHost::isActive()
{
    if (inProcess->isActive())
        return true;

    const auto pid = helperPid.load();
    if (pid <= 0)
        return false;

    int status = 0;
    if (waitpid (pid, &status, WNOHANG) != pid)
        return true;

    // Whoever asked may do nothing about it, so onHelperEnded() is still called (see watchHelper())
    foundEnded.store (pid);
    helperPid.store (0, std::memory_order_release);
    helperTrouble ("ended by itself");
    return false;
}

void LoopbackCaptureHost::updateHealth()
{
    ring->measuring.store (AudioDiagnostics::isRecording(), std::memory_order_relaxed);

    if (inProcess->isActive())
        inProcess->updateHealth();
}
