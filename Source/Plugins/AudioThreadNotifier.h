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
#include <algorithm>
#include <atomic>
#include <functional>
#include <mach/mach.h>
#include <mach/semaphore.h>
#include <mutex>
#include <vector>

namespace Curve
{
/** A semaphore the audio thread can signal: it takes no lock, and doesn't allocate. */
class AudioThreadSemaphore
{
public:
    AudioThreadSemaphore()    { semaphore_create (mach_task_self(), &semaphore, SYNC_POLICY_FIFO, 0); }
    ~AudioThreadSemaphore()   { semaphore_destroy (mach_task_self(), semaphore); }

    void signal() noexcept    { semaphore_signal (semaphore); }
    void wait() noexcept      { semaphore_wait (semaphore); }

private:
    semaphore_t semaphore {};

    JUCE_DECLARE_NON_COPYABLE (AudioThreadSemaphore)
};

/**
    Has a function called on the message thread, soon after notify(), which the audio thread can
    call: e.g. for a node to report its latency. juce::AsyncUpdater posts a message, which takes a
    lock, can allocate, and wakes the message thread from the audio thread. Here that's done by a
    thread of its own, shared by them all, which sleeps until it's signalled.

    Several calls before the function has run make it run once. Make and delete it on the message
    thread; deleted, its function isn't called any more. A node has it as its last member, so that
    it goes before what the function uses.
*/
class AudioThreadNotifier final : private juce::AsyncUpdater
{
public:
    explicit AudioThreadNotifier (std::function<void()> functionToCall) : function (std::move (functionToCall))
    {
        poster->add (*this);
    }

    ~AudioThreadNotifier() override
    {
        poster->remove (*this);   // waits if it's just being posted
        cancelPendingUpdate();
    }

    /** From any thread. */
    void notify() noexcept
    {
        if (juce::MessageManager::existsAndIsCurrentThread())
            triggerAsyncUpdate();
        else if (! wanted.exchange (true))
            poster->wake.signal();
    }

private:
    void handleAsyncUpdate() override   { function(); }

    // Runs while there are any
    struct Poster final : private juce::Thread
    {
        Poster() : Thread ("Curve Notifier")   { startThread (Priority::normal); }

        ~Poster() override
        {
            signalThreadShouldExit();
            wake.signal();
            stopThread (-1);
        }

        void add (AudioThreadNotifier& n)
        {
            const std::lock_guard<std::mutex> lock (mutex);
            notifiers.push_back (&n);
        }

        void remove (AudioThreadNotifier& n)
        {
            const std::lock_guard<std::mutex> lock (mutex);
            notifiers.erase (std::remove (notifiers.begin(), notifiers.end(), &n), notifiers.end());
        }

        void run() override
        {
            while (! threadShouldExit())
            {
                wake.wait();
                const std::lock_guard<std::mutex> lock (mutex);

                for (auto* n : notifiers)
                    if (n->wanted.exchange (false))
                        n->triggerAsyncUpdate();
            }
        }

        AudioThreadSemaphore wake;
        std::mutex mutex;   // never taken by the audio thread
        std::vector<AudioThreadNotifier*> notifiers;
    };

    std::function<void()> function;
    std::atomic<bool> wanted { false };
    juce::SharedResourcePointer<Poster> poster;

    JUCE_DECLARE_NON_COPYABLE (AudioThreadNotifier)
};
}
