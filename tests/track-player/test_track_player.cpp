/*  The Player's track player, and the notifier it tells the message thread with: what's played is
    the track, sample for sample, through jumps, repeats and ends, and the audio thread neither
    waits for the track to be read nor allocates.
*/

#include <JuceHeader.h>
#include "../../Source/Plugins/TrackPlayer.h"
#include <cstdio>
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
#include <thread>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

// Allocations on whichever thread is being watched
static std::atomic<pthread_t> watched { nullptr };
static std::atomic<int> allocations { 0 };
static void onMalloc (const volatile void*, size_t)   { if (pthread_self() == watched.load()) ++allocations; }
static void onFree (const volatile void*)             { if (pthread_self() == watched.load()) ++allocations; }

// Each sample is its position plus one, scaled to stay within float's exact integers, and negative
// on the right; optionally slow to read
struct RampSource final : public juce::PositionableAudioSource
{
    RampSource (juce::int64 l, std::atomic<int>* delay = nullptr) : length (l), delayMs (delay) {}

    void prepareToPlay (int, double) override {}
    void releaseResources() override {}

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        if (delayMs != nullptr && delayMs->load() > 0)
            juce::Thread::sleep (delayMs->load());

        for (int i = 0; i < info.numSamples; ++i, ++position)
        {
            const auto at = looping ? position % length : position;
            const auto value = at < length ? valueAt (at) : 0.0f;
            info.buffer->setSample (0, info.startSample + i, value);
            info.buffer->setSample (1, info.startSample + i, -value);
        }
    }

    static float valueAt (juce::int64 at)                { return (float) (at + 1) / 1048576.0f; }
    void setNextReadPosition (juce::int64 p) override    { position = p; }
    juce::int64 getNextReadPosition() const override     { return position; }
    juce::int64 getTotalLength() const override          { return length; }
    bool isLooping() const override                      { return looping; }
    void setLooping (bool l) override                    { looping = l; }

    juce::int64 position = 0, length;
    bool looping = false;
    std::atomic<int>* delayMs;
};

struct Test
{
    static constexpr int block = 480;
    int numEnded = 0;
    Curve::TrackPlayer player { [this] { ++numEnded; } };
    std::vector<float> left = std::vector<float> (block), right = left;

    void load (juce::int64 length, std::atomic<int>* delay = nullptr)
    {
        player.setSource (std::make_unique<RampSource> (length, delay), 48000.0);
    }

    void read()   { player.read (left.data(), right.data(), block); }

    // Plays until it hears something, as it's read on another thread; that block stays in left
    bool readUntilHeard()
    {
        for (int i = 0; i < 2000; ++i)
        {
            read();

            if (left[0] != 0.0f || left[block - 1] != 0.0f)
                return true;

            juce::Thread::sleep (1);
        }

        return false;
    }

    // Played from a position in the track, to the end of the block, at full level
    bool isTrackFrom (juce::int64 position, juce::int64 length, int from = 0)
    {
        for (int i = from; i < block; ++i)
            if (const auto v = RampSource::valueAt ((position + i) % length); left[(size_t) i] != v || right[(size_t) i] != -v)
                return false;

        return true;
    }

    bool isSilent (int from = 0) const
    {
        return std::all_of (left.begin() + from, left.end(), [] (float v) { return v == 0.0f; });
    }

    static void messages (int ms = 50)   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    __sanitizer_install_malloc_and_free_hooks (onMalloc, onFree);
    constexpr int block = Test::block;

    {
        Test t;
        t.player.prepare (48000.0);
        t.read();
        check ("with no track it's silent", t.isSilent() && ! t.player.hasSource());

        constexpr juce::int64 length = 48000 * 8 + 100;
        t.load (length);
        juce::Thread::sleep (50);
        t.read();
        check ("nor does it play until it's started", t.isSilent() && t.player.getPosition() == 0.0);

        t.player.start();
        bool exact = t.readUntilHeard() && t.isTrackFrom (0, length);

        for (juce::int64 at = block; at + block <= length; at += block)
        {
            t.read();
            exact = exact && t.isTrackFrom (at, length);

            juce::Thread::sleep (2);   // faster than it would be played, but time to read ahead
        }

        check ("it plays the track, sample for sample, from its first", exact);
        check ("its position is where it's played to", std::abs (t.player.getPosition() - (double) (length / block * block) / 48000.0) < 1.0e-9);
        check ("it's still playing just before the end", t.player.isPlaying());

        t.read();
        check ("it ends on the last sample", t.left[99] == RampSource::valueAt (length - 1) && t.isSilent (100));
        check ("at the end it's not playing", ! t.player.isPlaying() && t.player.hasPlayedToEnd());
        t.read();
        t.messages();
        check ("and says so once", t.numEnded == 1);

        t.player.setPosition (0.0);
        check ("moved back, it's no longer at its end", ! t.player.isAtEnd());
        check ("and plays again", t.readUntilHeard() && t.isTrackFrom (0, length));
    }

    {
        Test t;
        constexpr juce::int64 length = 48000 * 10;
        t.player.prepare (48000.0);
        t.load (length);
        t.player.start();
        t.readUntilHeard();

        // A jump while it plays: on without a gap, fading out, then in from the new place
        const auto target = (juce::int64) 48000 * 5;
        t.player.setPosition (5.0);
        check ("a jump shows at once", t.player.getPosition() == 5.0);
        float last = t.left[block - 1], biggestStep = 0.0f;
        bool arrived = false;

        for (int i = 0; i < 500 && ! arrived; ++i)
        {
            t.read();

            for (auto v : t.left)
            {
                biggestStep = juce::jmax (biggestStep, std::abs (v - last));
                last = v;
            }

            arrived = std::abs (last - RampSource::valueAt (target)) < 0.01f;
            juce::Thread::sleep (1);
        }

        const auto at = (juce::int64) std::llround (t.player.getPosition() * 48000.0);
        t.read();
        check ("it carries on from there, sample for sample", arrived && t.isTrackFrom (at, length));
        check ("without a click", biggestStep < 0.002f);

        t.player.stop();
        const auto before = t.left[block - 1];
        t.read();
        check ("stopped, it fades out", std::abs (t.left[0] - before) < 0.002f && t.left[200] > 0.0f && t.isSilent (256));
        t.read();
        check ("and is silent", t.isSilent() && ! t.player.isPlaying());
        const auto paused = t.player.getPosition();
        t.read();
        check ("staying where it was", t.player.getPosition() == paused);
        t.player.start();
        t.read();
        check ("started again, it goes on from there", t.isTrackFrom ((juce::int64) std::llround (paused * 48000.0), length, 256) && t.left[0] < 0.01f);

        // Several jumps at once: only the last counts
        for (int i = 1; i < 60; ++i)
            t.player.setPosition (i * 0.1);

        bool there = false;

        for (int i = 0; i < 500 && ! there; ++i)
        {
            t.read();
            juce::Thread::sleep (1);
            there = i > 50;
        }

        const auto now = (juce::int64) std::llround (t.player.getPosition() * 48000.0);
        t.read();
        check ("of many jumps the last one counts", now > 48000 * 59 / 10 && t.isTrackFrom (now, length));

        // Jumps with the sound off, more than there's room for in the buffer
        for (int i = 0; i < 100; ++i)
        {
            t.player.setPosition (1.0 + i * 0.01);
            juce::Thread::sleep (1);
        }

        t.player.stop();
        t.player.setPosition (3.0);
        juce::Thread::sleep (50);
        t.player.start();

        for (int i = 0; i < 50; ++i)
        {
            t.read();
            juce::Thread::sleep (1);
        }

        const auto after = (juce::int64) std::llround (t.player.getPosition() * 48000.0);
        t.read();
        check ("nor do any get stuck with the sound off", after > 48000 * 3 && t.isTrackFrom (after, length));

        // Another track: nothing of it, or of this one, out of place
        t.load (1000);
        t.player.start();
        bool foundStart = false;

        for (int i = 0; i < 500 && ! foundStart; ++i)
        {
            t.read();

            for (int n = 0; n + 1 < block; ++n)
                foundStart = foundStart || (t.left[(size_t) n] == RampSource::valueAt (0) && t.left[(size_t) n + 1] == RampSource::valueAt (1));

            juce::Thread::sleep (1);
        }

        check ("another track plays from its first sample", foundStart && t.player.getLength() == 1000.0 / 48000.0);

        t.player.setSource (nullptr, 0.0);
        t.read();
        juce::Thread::sleep (20);
        t.read();
        t.read();
        check ("taken away, it's silent", t.isSilent() && t.player.getPosition() == 0.0 && t.player.getLength() == 0.0);
    }

    {
        // Repeats: a track much shorter than what's read ahead, which then ends where it should
        Test t;
        constexpr juce::int64 length = 7001;
        t.player.setLooping (true);
        t.player.prepare (48000.0);
        t.load (length);
        t.player.start();
        bool exact = t.readUntilHeard();
        juce::int64 at = 0;

        for (; at < length * 20; at += block)
        {
            exact = exact && t.isTrackFrom (at, length);
            t.read();
            juce::Thread::sleep (2);
        }

        check ("repeating, it plays around and around without a gap", exact);
        check ("its position stays within the track", t.player.getPosition() <= t.player.getLength());

        t.player.setLooping (false);
        juce::Thread::sleep (50);
        at += block;
        int heard = 0;

        for (int i = 0; i < 40; ++i)
        {
            t.read();
            heard += (int) std::count_if (t.left.begin(), t.left.end(), [] (float v) { return v != 0.0f; });
        }

        check ("set not to repeat, it ends at the end of this time around", heard == (int) (length - at % length));
        t.messages();
        check ("and says so", t.numEnded == 1 && t.player.hasPlayedToEnd());

        // On again while the last time around is played
        t.player.setPosition (0.0);
        t.readUntilHeard();
        t.player.setLooping (true);
        juce::Thread::sleep (50);
        exact = true;

        for (juce::int64 p = block; p < length * 20; p += block)
        {
            t.read();
            exact = exact && t.isTrackFrom (p, length);
            juce::Thread::sleep (2);
        }

        check ("set to repeat before its end, it goes around without a gap", exact);
    }

    {
        // Another rate: 1 s of the track is still 1 s, and a changed rate stays at its place
        Test t;
        t.player.prepare (96000.0);
        t.load (48000 * 2);
        t.player.start();
        t.readUntilHeard();
        int numBlocks = 1;

        for (; numBlocks < 5000 && ! t.player.isAtEnd(); ++numBlocks)
        {
            t.read();

            if (numBlocks == 200)
                check ("at twice the rate, its position goes by the track", std::abs (t.player.getPosition() - 201.0 * block / 96000.0) < 1.0e-6);

            juce::Thread::sleep (2);
        }

        check ("and it's as long as it was", std::abs (numBlocks * block - 96000 * 2) <= block);

        t.player.setPosition (1.0);
        t.player.stop();
        t.player.prepare (44100.0);
        check ("a new rate leaves it where it was", t.player.getPosition() == 1.0);
        t.player.start();
        check ("and it plays there", t.readUntilHeard());
        t.read();
        const auto expected = RampSource::valueAt ((juce::int64) (t.player.getPosition() * 48000.0));
        check ("at the new rate", std::abs (t.left[block - 1] - expected) < 0.0005f);

        const auto position = t.player.getPosition();
        t.player.prepare (44100.0);
        t.read();
        check ("prepared again at the same rate, it isn't interrupted", ! t.isSilent (0) && t.left[0] != 0.0f && t.player.getPosition() > position);
    }

    {
        // The audio thread, with a track that's slow to read, jumped about in meanwhile
        std::atomic<int> delay { 30 };
        Test t;
        t.player.prepare (48000.0);
        t.load (48000 * 20, &delay);
        t.player.start();
        std::atomic<bool> stop { false };
        std::atomic<double> longest { 0.0 };

        std::thread audio ([&]
        {
            watched = pthread_self();

            while (! stop)
            {
                const auto start = juce::Time::getMillisecondCounterHiRes();
                t.read();
                longest = juce::jmax (longest.load(), juce::Time::getMillisecondCounterHiRes() - start);
                std::this_thread::sleep_for (std::chrono::milliseconds (2));
            }

            watched = nullptr;
        });

        juce::Random random (1);

        for (int i = 0; i < 150; ++i)
        {
            const auto what = random.nextInt (8);

            if (what < 3)         t.player.setPosition (random.nextDouble() * 20.0);
            else if (what == 3)   t.player.setLooping (random.nextBool());
            else if (what == 4)   t.player.stop();
            else if (what == 5)   t.load (1000 + random.nextInt (200000), &delay);
            else                  t.player.start();

            if (i == 75)
                delay = 0;

            t.messages (10);
        }

        t.load (2000);
        t.player.setLooping (false);
        t.player.start();
        t.numEnded = 0;

        for (int i = 0; i < 100 && t.numEnded == 0; ++i)
            t.messages (10);

        stop = true;
        audio.join();
        check ("the audio thread allocates nothing, through jumps, new tracks and ends", allocations == 0);
        std::printf ("       (its longest read took %.2f ms, reading the track 30 ms and more)\n", longest.load());
        check ("nor does it wait for the track", longest < 15.0);
        check ("an end on the audio thread is told on the message thread", t.numEnded == 1);
    }

    {
        // The notifier by itself
        int calls = 0;
        bool onMessageThread = true;
        auto notifier = std::make_unique<Curve::AudioThreadNotifier> ([&]
        {
            ++calls;
            onMessageThread = onMessageThread && juce::MessageManager::existsAndIsCurrentThread();
        });

        allocations = 0;
        const auto fromAnotherThread = [&]
        {
            std::thread ([&]
            {
                watched = pthread_self();

                for (int i = 0; i < 100; ++i)
                    notifier->notify();

                watched = nullptr;
            }).join();
        };

        fromAnotherThread();
        Test::messages();
        check ("a notifier calls on the message thread, soon after, a few times at most", calls >= 1 && calls < 100 && onMessageThread);
        check ("without allocating where it's told", allocations == 0);

        calls = 0;
        notifier->notify();
        Test::messages();
        check ("told on the message thread, it calls too, later", calls == 1);

        fromAnotherThread();
        calls = 0;
        notifier = nullptr;
        Test::messages();
        check ("deleted, it doesn't call any more", calls == 0);
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
