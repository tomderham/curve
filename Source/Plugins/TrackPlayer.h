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
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace Curve
{
/**
    Plays one track, for the Player. A thread of its own reads it, decodes it and brings it to the
    interface's rate, ahead of time, into a buffer that the audio thread only copies from: it takes
    no lock, waits for nothing and allocates nothing.

    The buffer is a ring of frames, counted from the start of time. Jumping (another track, another
    place or another rate) starts a new "take" further on in the ring, so what was there plays on
    until the new place is ready, then fades out. The track is always read around and around, so
    whether it repeats is only a matter of where it's set to end, and can change at any time.

    All but read() is called on the message thread.
*/
class TrackPlayer final : private juce::Thread
{
public:
    /** onEnded is called on the message thread once a track has played to its end. */
    explicit TrackPlayer (std::function<void()> onEnded)
        : Thread ("Curve Player"),
          ring (2, std::vector<float> ((size_t) capacity)),
          endedNotifier (std::move (onEnded))
    {
        startThread (Priority::normal);
    }

    ~TrackPlayer() override
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (-1);
    }

    /** A track to play, from its start, or none. It has to have a length and a rate. */
    void setSource (std::unique_ptr<juce::PositionableAudioSource> newSource, double newSourceRate)
    {
        jassert (newSource == nullptr || (newSource->getTotalLength() > 0 && newSourceRate > 0.0));

        const std::lock_guard<std::mutex> lock (requestMutex);
        sourceThere = newSource != nullptr;
        length = sourceThere ? (double) newSource->getTotalLength() / newSourceRate : 0.0;
        request.source = std::move (newSource);
        request.sourceRate = newSourceRate;
        jump (0.0, true);
    }

    bool hasSource() const noexcept      { return sourceThere; }
    double getLength() const noexcept    { return length; }

    /** Doesn't interrupt it if the rate is what it was. */
    void prepare (double newDeviceRate)
    {
        const std::lock_guard<std::mutex> lock (requestMutex);

        if (juce::exactlyEqual (request.deviceRate, newDeviceRate))
            return;

        request.deviceRate = newDeviceRate;
        jump (shownPosition.load(), true);
    }

    void setPosition (double seconds)
    {
        const std::lock_guard<std::mutex> lock (requestMutex);
        jump (juce::jlimit (0.0, length, seconds), false);
    }

    /** Where it is, or where it's about to be. */
    double getPosition() const noexcept    { return shownPosition.load(); }

    void setLooping (bool shouldLoop)
    {
        const std::lock_guard<std::mutex> lock (requestMutex);
        request.looping = shouldLoop;
        requestWaiting.store (true);
        wake.signal();
    }

    void start() noexcept                  { started.store (true); }
    void stop() noexcept                   { started.store (false); }

    /** Started, and not at the end yet. */
    bool isPlaying() const noexcept        { return started.load() && ! isAtEnd(); }

    /** It played to its end, and hasn't been moved since. */
    bool isAtEnd() const noexcept          { return endedTake.load() == requestedTake.load(); }

    /** At its end, and still started: not stopped or moved since. */
    bool hasPlayedToEnd() const noexcept   { return started.load() && isAtEnd(); }

    /** On the audio thread. Fills both sides, with silence where there's nothing to play. */
    void read (float* left, float* right, int numFrames) noexcept
    {
        std::int64_t written = 0;

        for (int done = 0; done < numFrames;)
        {
            // In this order: with frames of a new take come the take and where it ends
            written = writeCount.load (std::memory_order_acquire);
            const auto ready = readyTake.load (std::memory_order_acquire);
            const auto end = endCount.load();
            const auto& take = takes[(size_t) ready % takes.size()];
            const bool isNewTake = ready != playingTake;
            written = juce::jmax (written, take.filledTo.load (std::memory_order_relaxed));

            if (isNewTake && (fade == 0 || readPosition >= take.begin.load (std::memory_order_relaxed)))
            {
                playingTake = ready;
                takeBegin = take.begin.load (std::memory_order_relaxed);
                takeStart = take.startSeconds.load (std::memory_order_relaxed);
                takeLength = take.lengthSeconds.load (std::memory_order_relaxed);
                takeRate = take.rate.load (std::memory_order_relaxed);
                readPosition = takeBegin;
                fade = 0;
                continue;
            }

            const bool isWanted = started.load() && ! isNewTake && playingTake >= heldUntilTake.load();

            // From the very start of the track there's no fade in, which would soften its first note
            if (isWanted && fade == 0 && readPosition == takeBegin && takeStart <= 0.0)
                fade = fadeLength;

            const auto limit = isNewTake ? take.begin.load (std::memory_order_relaxed) : juce::jmin (written, end);
            auto num = (int) juce::jlimit ((std::int64_t) 0, (std::int64_t) (numFrames - done), limit - readPosition);

            if (! isWanted)
                num = juce::jmin (num, fade);

            if (num == 0)
            {
                fade = 0;

                // Nothing left of the old take: on to the new one
                if (isNewTake)
                    continue;

                if (isWanted && readPosition >= end && endedTake.exchange (playingTake) != playingTake)
                    endedNotifier.notify();

                juce::FloatVectorOperations::clear (left + done, numFrames - done);
                juce::FloatVectorOperations::clear (right + done, numFrames - done);
                break;
            }

            for (int i = 0; i < num; ++i)
            {
                fade = isWanted ? juce::jmin (fadeLength, fade + 1) : fade - 1;
                const auto gain = (float) fade / (float) fadeLength;
                const auto index = (size_t) ((readPosition + i) & (capacity - 1));
                left[done + i] = ring[0][index] * gain;
                right[done + i] = ring[1][index] * gain;
            }

            readPosition += num;
            done += num;
        }

        readCount.store (readPosition);

        if (playingTake == requestedTake.load())
            shownPosition.store (positionNow(), std::memory_order_relaxed);

        // After readCount: the thread looks at it once it's said that it's waiting, so one of the
        // two always sees the other
        if (waiting.load() && target - (written - readPosition) >= refill && waiting.exchange (false))
            wake.signal();
    }

private:
    static constexpr int capacity = 1 << 17;       // frames, a power of two
    static constexpr int target = 3 * (capacity / 4);   // how far it reads ahead; the rest is for a new take
    static constexpr int refill = target / 4;      // how much there's room for before it's woken
    static constexpr int chunk = 2048;
    static constexpr int numAhead = 2 * chunk;     // ready before a new take is played
    static constexpr int fadeLength = 256;
    static constexpr auto never = std::numeric_limits<std::int64_t>::max();

    // Under requestMutex
    void jump (double seconds, bool holdUntilReady)
    {
        request.seconds = seconds;
        request.take = requestedTake.load() + 1;

        // What's in the buffer is another track's, or at another rate: it isn't played on with
        if (holdUntilReady)
            heldUntilTake.store (*request.take);

        requestedTake.store (*request.take);
        shownPosition.store (seconds);
        requestWaiting.store (true);
        wake.signal();
    }

    double positionNow() const noexcept
    {
        if (takeRate <= 0.0 || takeLength <= 0.0)
            return 0.0;

        const auto position = takeStart + (double) (readPosition - takeBegin) / takeRate;
        return position > takeLength ? std::fmod (position, takeLength) : position;
    }

    //==============================================================================
    // The reading thread

    void run() override
    {
        while (! threadShouldExit())
        {
            if (requestWaiting.exchange (false))
                takeRequest();

            if (getRoom() >= chunk)
            {
                fill (chunk);
                writeCount.store (writePosition, std::memory_order_release);
                continue;
            }

            // Only when there's more to read does the audio thread wake it
            waiting.store (isReading());

            if (! requestWaiting.load() && getRoom() < refill)
                wake.wait();

            waiting.store (false);
        }
    }

    bool isReading() const noexcept    { return resampler != nullptr && writePosition < endCount.load(); }

    int getRoom() const noexcept
    {
        if (! isReading())
            return 0;

        const auto played = readCount.load();
        const auto ahead = writePosition - juce::jmax (played, beginPosition);
        return (int) juce::jmin (target - ahead, capacity - (writePosition - played));
    }

    void takeRequest()
    {
        std::optional<std::unique_ptr<juce::PositionableAudioSource>> newSource;
        std::optional<std::int64_t> take;
        double seconds = 0.0;

        {
            const std::lock_guard<std::mutex> lock (requestMutex);
            newSource.swap (request.source);
            take.swap (request.take);
            seconds = request.seconds;
            sourceRate = request.sourceRate;
            deviceRate = request.deviceRate;
            looping = request.looping;
        }

        if (newSource.has_value())
        {
            resampler = nullptr;
            source = std::move (*newSource);
        }

        if (! take.has_value())
        {
            endCount.store (findEnd());
            return;
        }

        beginPosition = writePosition;
        resampler = nullptr;

        if (source != nullptr && deviceRate > 0.0)
        {
            totalLength = source->getTotalLength();
            startFrame = juce::jlimit ((juce::int64) 0, totalLength, (juce::int64) std::llround (seconds * sourceRate));
            source->setLooping (true);
            resampler = std::make_unique<juce::ResamplingAudioSource> (source.get(), false, 2);
            resampler->setResamplingRatio (sourceRate / deviceRate);
            resampler->prepareToPlay (chunk, deviceRate);
            source->setNextReadPosition (startFrame);
        }

        // Some of it first, while the old take plays on, if there's room beside that. This doesn't
        // move writeCount: the frames only count as written along with the take
        const auto end = findEnd();

        if (resampler != nullptr)
            for (int n = 0; n < numAhead && writePosition < end && capacity - (writePosition - readCount.load()) >= chunk; n += chunk)
                fill (chunk);

        auto& t = takes[(size_t) *take % takes.size()];
        t.begin.store (beginPosition, std::memory_order_relaxed);
        t.filledTo.store (writePosition, std::memory_order_relaxed);
        t.startSeconds.store (resampler != nullptr ? (double) startFrame / sourceRate : 0.0, std::memory_order_relaxed);
        t.lengthSeconds.store (resampler != nullptr ? (double) totalLength / sourceRate : 0.0, std::memory_order_relaxed);
        t.rate.store (deviceRate, std::memory_order_relaxed);

        endCount.store (end);
        readyTake.store (*take, std::memory_order_release);
        writeCount.store (writePosition, std::memory_order_release);
    }

    // The next time the track comes to its end, from where it's been played to, or never
    std::int64_t findEnd() const noexcept
    {
        if (looping || resampler == nullptr)
            return never;

        const auto framesPerFrame = deviceRate / sourceRate;
        const auto played = juce::jmax (readCount.load(), beginPosition) - beginPosition;
        auto end = (std::int64_t) std::ceil ((double) (totalLength - startFrame) * framesPerFrame);

        if (end < played)
        {
            const auto passes = std::ceil (((double) played / framesPerFrame + (double) startFrame) / (double) totalLength);
            end = (std::int64_t) std::ceil ((passes * (double) totalLength - (double) startFrame) * framesPerFrame);
        }

        return beginPosition + end;
    }

    void fill (int numFrames)
    {
        resampler->getNextAudioBlock (juce::AudioSourceChannelInfo (&readBuffer, 0, numFrames));

        const auto index = (int) (writePosition & (capacity - 1));
        const auto beforeWrap = juce::jmin (numFrames, capacity - index);

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& channel = ring[(size_t) ch];
            const auto* from = readBuffer.getReadPointer (ch);
            std::copy (from, from + beforeWrap, channel.begin() + index);
            std::copy (from + beforeWrap, from + numFrames, channel.begin());
        }

        writePosition += numFrames;
    }

    //==============================================================================
    // What's asked for, the latest of each, until the thread takes it. The audio thread never
    // takes the mutex
    struct Request
    {
        std::optional<std::unique_ptr<juce::PositionableAudioSource>> source;
        std::optional<std::int64_t> take;
        double seconds = 0.0, sourceRate = 0.0, deviceRate = 0.0;
        bool looping = false;
    };

    std::mutex requestMutex;
    Request request;
    std::atomic<bool> requestWaiting { false };
    bool sourceThere = false;
    double length = 0.0;

    // The thread's own
    std::unique_ptr<juce::PositionableAudioSource> source;
    std::unique_ptr<juce::ResamplingAudioSource> resampler;
    juce::AudioBuffer<float> readBuffer { 2, chunk };
    double sourceRate = 0.0, deviceRate = 0.0;
    bool looping = false;
    juce::int64 totalLength = 0, startFrame = 0;
    std::int64_t writePosition = 0, beginPosition = 0;

    // The audio thread's own
    std::int64_t readPosition = 0, playingTake = 0, takeBegin = 0;
    double takeStart = 0.0, takeLength = 0.0, takeRate = 0.0;
    int fade = 0;   // 0 is silent, fadeLength is full

    // Between them. Enough takes that one's never written again while it's looked at
    struct Take
    {
        std::atomic<std::int64_t> begin { 0 }, filledTo { 0 };
        std::atomic<double> startSeconds { 0.0 }, lengthSeconds { 0.0 }, rate { 0.0 };
    };

    std::vector<std::vector<float>> ring;
    std::array<Take, 64> takes;
    std::atomic<std::int64_t> writeCount { 0 }, readCount { 0 }, endCount { never };
    std::atomic<std::int64_t> readyTake { 0 }, requestedTake { 0 }, heldUntilTake { 0 }, endedTake { -1 };
    std::atomic<bool> started { false }, waiting { false };
    std::atomic<double> shownPosition { 0.0 };

    AudioThreadSemaphore wake;
    AudioThreadNotifier endedNotifier;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackPlayer)
};
}
