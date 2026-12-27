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

#include "ChordListener.h"
#include "ChordModel.h"

#include <thread>

ChordListener::ChordListener (const juce::String& name, double catchUp, double history, std::function<Timing()> timingToUse)
    : juce::Thread (name), catchUpSeconds (catchUp), historySeconds (history), timing (std::move (timingToUse))
{
    jassert (catchUp < ringSeconds);
}

ChordListener::~ChordListener()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (-1);
}

//==============================================================================
void ChordListener::prepare (double rate)
{
    if (! (rate > 0.0))
        return;

    const std::lock_guard<std::mutex> held (ringLock);
    if (const auto size = (size_t) std::ceil (ringSeconds * rate); ring.size() != size)
        ring = std::vector<std::atomic<float>> (size);
    validFrom.store (written.load());
    preparedRate.store (rate);
    restart.store (true);
}

void ChordListener::forget() noexcept
{
    validFrom.store (written.load (std::memory_order_relaxed));
    restart.store (true);
}

void ChordListener::push (const juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    const auto size = (int64_t) ring.size();
    if (size == 0 || numChannels <= 0)
        return;

    const int64_t start = written.load (std::memory_order_relaxed);
    size_t place = (size_t) (start % size);
    const float gain = 1.0f / (float) numChannels;
    const int numSamples = buffer.getNumSamples();
    for (int n = 0; n < numSamples; ++n)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            sum += buffer.getSample (ch, n);
        ring[place].store (sum * gain, std::memory_order_relaxed);
        if (++place == (size_t) size)
            place = 0;
    }
    written.store (start + numSamples);
}

//==============================================================================
void ChordListener::addViewer()
{
    if (viewers++ > 0)
        return;

    restart.store (true);
    listening.store (true);
    wake.signal();
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::normal);     // not low: on a busy Mac the chords would come too late
}

void ChordListener::removeViewer()
{
    if (viewers > 0 && --viewers == 0)
        listening.store (false);
}

// Loads the model on a thread that isn't waited for: the first time on a Mac it takes several seconds and
// can't be cut short, and the node may be removed meanwhile. Whichever's done with it last deletes it
struct ChordListener::Loader
{
    ChordModel model;
    bool loaded = false;            // once it's done
    juce::WaitableEvent done { true };

    static std::shared_ptr<Loader> start()
    {
        auto loader = std::make_shared<Loader>();
        const auto folder = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                .getChildFile ("Contents/Resources/ChordModel").getFullPathName().toStdString();
        std::thread ([loader, folder]
        {
            loader->loaded = loader->model.load (folder);
            loader->done.signal();
        }).detach();
        return loader;
    }
};

void ChordListener::run()
{
    std::shared_ptr<Loader> loader;
    ChordDsp::Detector detector;
    double rate = 0.0;              // the detector's
    int64_t consumed = 0, origin = 0;
    int failedRuns = 0;             // in a row

    const auto fail = [this] (const std::string& error)
    {
        const std::lock_guard<std::mutex> held (lock);
        published.state = State::failed;
        published.error = juce::String (error);
    };
    std::vector<float> chunk (4096);

    while (! threadShouldExit())
    {
        if (! listening.load())
        {
            {
                const std::lock_guard<std::mutex> held (lock);
                if (published.state != State::failed)
                    published.state = State::idle;
            }
            wake.wait (-1);
            continue;
        }

        if (loader == nullptr)
        {
            {
                const std::lock_guard<std::mutex> held (lock);
                published.state = State::loading;
            }

            loader = Loader::start();
            while (! loader->done.wait (20))
                if (threadShouldExit())
                    return;

            if (! loader->loaded)
                return fail (loader->model.getError());

            restart.store (true);
        }

        if (preparedRate.load() <= 0.0)
        {
            // Loaded, but there's no audio yet
            {
                const std::lock_guard<std::mutex> held (lock);
                published.state = State::listening;
            }
            wake.wait (20);
            continue;
        }

        const auto [heardAgo, lookahead] = timing();

        if (restart.exchange (false))
        {
            // Read after the flag's taken: if it changes from here on, the flag is set again
            rate = preparedRate.load();
            failedRuns = 0;

            // From a little before what's heard now, as far as there's anything from then
            const auto back = (int64_t) ((heardAgo + catchUpSeconds) * rate);
            origin = consumed = std::max (validFrom.load(), written.load() - back);

            ChordDsp::Detector::Settings settings;
            settings.lookahead = lookahead;
            detector.prepare (rate, [&model = loader->model, &failedRuns] (const float* in, float* out)
            {
                const bool ran = model.run (in, out);
                failedRuns = ran ? 0 : failedRuns + 1;
                return ran;
            }, settings);
        }

        detector.setLookahead (lookahead);

        while (! threadShouldExit() && ! restart.load() && listening.load())
        {
            int count = 0;
            {
                const std::lock_guard<std::mutex> held (ringLock);
                if (restart.load())     // prepared again since: the ring may be another size
                    break;
                const auto size = (int64_t) ring.size();
                const int64_t ready = written.load() - consumed;

                // Too far behind, so what's next is about to be written over: it starts afresh
                if (ready > size - (int64_t) (0.5 * rate))
                {
                    restart.store (true);
                    break;
                }

                count = (int) std::min<int64_t> (ready, (int64_t) chunk.size());
                for (int i = 0; i < count; ++i)
                    chunk[(size_t) i] = ring[(size_t) ((consumed + i) % size)].load (std::memory_order_relaxed);
            }

            if (count <= 0)
                break;

            detector.push (chunk.data(), count);
            consumed += count;
        }

        // Once may be chance, but not a second or so of it
        if (failedRuns >= 5)
            return fail (loader->model.getError());

        // Its chords would be on the old clock
        if (restart.load() || ! listening.load())
            continue;

        {
            const std::lock_guard<std::mutex> held (lock);
            published.state = State::listening;
            published.settled = detector.getSettledSeconds();
            published.tuning = detector.getTuning();
            published.neuralEngine = loader->model.isOnNeuralEngine();
            publishedOrigin = origin;
            publishedRate = rate;

            // From the last one that began before the window's history
            const auto& all = detector.getChanges();
            const double oldest = published.settled - historySeconds;
            auto first = all.end() - 1;
            while (first != all.begin() && first->start > oldest)
                --first;
            published.changes.assign (first, all.end());
        }

        wake.wait (10);
    }
}

ChordListener::Snapshot ChordListener::getSnapshot() const
{
    const std::lock_guard<std::mutex> held (lock);
    auto s = published;
    if (publishedRate > 0.0)
        s.heard = (double) (written.load() - publishedOrigin) / publishedRate - timing().heardAgo;
    return s;
}
