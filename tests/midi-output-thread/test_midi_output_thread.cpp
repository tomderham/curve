/*  JUCE's thread that sends MIDI at the times it's due (with Curve's fork), which the audio thread
    adds the graph's MIDI to: messages come out on time, in order and whole, and adding one doesn't
    allocate, or wait for the one being sent.
*/

#include <JuceHeader.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
#include <thread>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static std::atomic<pthread_t> watched { nullptr };
static std::atomic<int> allocations { 0 };
static void onMalloc (const volatile void*, size_t)   { if (pthread_self() == watched.load()) ++allocations; }
static void onFree (const volatile void*)             { if (pthread_self() == watched.load()) ++allocations; }

static double now()   { return juce::Time::getMillisecondCounterHiRes(); }

struct Sent
{
    juce::MidiMessage message;
    double at;
};

struct Output
{
    std::mutex mutex;
    std::vector<Sent> sent;
    std::atomic<int> sendingMs { 0 };   // a port that's slow to take one

    juce::MidiOutputThread thread { [this] (const juce::MidiMessage& m)
    {
        if (const auto ms = sendingMs.load(); ms > 0)
            juce::Thread::sleep (ms);

        const std::lock_guard<std::mutex> lock (mutex);
        sent.push_back ({ m, now() });
    } };

    bool add (const juce::MidiMessage& m, double time)   { return thread.addEvent (m.getRawData(), m.getRawDataSize(), time); }

    std::vector<Sent> take()
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return std::exchange (sent, {});
    }
};

int main()
{
    __sanitizer_install_malloc_and_free_hooks (onMalloc, onFree);
    using juce::MidiMessage;

    Output out;
    out.thread.start();

    {
        const auto start = now();
        out.add (MidiMessage::noteOn (1, 62, (juce::uint8) 100), start + 60.0);
        out.add (MidiMessage::noteOn (1, 60, (juce::uint8) 100), start + 20.0);
        out.add (MidiMessage::noteOn (1, 61, (juce::uint8) 100), start + 40.0);
        out.add (MidiMessage::noteOff (1, 61), start + 40.0);
        juce::Thread::sleep (120);
        const auto sent = out.take();

        check ("messages are sent in the order they're due", sent.size() == 4 && sent[0].message.getNoteNumber() == 60
                                                              && sent[1].message.isNoteOn() && sent[2].message.isNoteOff()
                                                              && sent[3].message.getNoteNumber() == 62);
        bool early = false, late = false;

        for (const auto& s : sent)
        {
            early = early || s.at < s.message.getTimeStamp();
            late = late || s.at > s.message.getTimeStamp() + 10.0;
        }

        check ("none early", ! early);
        // A busy machine can hold up any thread for longer
        if (std::getenv ("CI") != nullptr)
            std::printf ("       %s (not checked on CI)\n", late ? "some late" : "none late");
        else
            check ("nor late", ! late);
    }

    {
        std::vector<juce::uint8> data (20000);

        for (size_t i = 0; i < data.size(); ++i)
            data[i] = (juce::uint8) (i % 127);

        bool whole = true;

        // More than the queue's length in all, so it goes around its end
        for (int n = 0; n < 20; ++n)
        {
            const auto sysEx = MidiMessage::createSysExMessage (data.data(), (int) data.size() - n);
            out.add (sysEx, now());
            juce::Thread::sleep (5);
            const auto sent = out.take();
            whole = whole && sent.size() == 1 && sent[0].message.getRawDataSize() == sysEx.getRawDataSize()
                     && std::memcmp (sent[0].message.getRawData(), sysEx.getRawData(), (size_t) sysEx.getRawDataSize()) == 0;
        }

        check ("long messages come out whole", whole);
    }

    {
        // Another added while one waits and a slow one is sent
        out.sendingMs = 20;
        double longest = 0.0;
        const auto note = MidiMessage::noteOn (1, 60, (juce::uint8) 100);

        std::thread ([&]
        {
            watched = pthread_self();

            for (int i = 0; i < 100; ++i)
            {
                const auto start = now();
                out.add (note, start + 5.0);
                longest = juce::jmax (longest, now() - start);
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }

            watched = nullptr;
        }).join();

        out.sendingMs = 0;
        std::printf ("       (the longest took %.3f ms, sending 20 ms)\n", longest);
        check ("adding doesn't wait for one being sent", longest < 5.0);
        check ("nor allocate", allocations == 0);
        juce::Thread::sleep (100);
        out.take();
    }

    {
        std::atomic<int> added { 0 };
        const auto addMany = [&] (int channel)
        {
            for (int i = 0; i < 500; ++i)
                added += out.add (MidiMessage::controllerEvent (channel, 1, i % 128), now()) ? 1 : 0;
        };

        std::thread a (addMany, 1), b (addMany, 2);
        a.join();
        b.join();
        juce::Thread::sleep (150);
        const auto sent = out.take();
        int next[3] = {};
        bool inOrder = true;

        for (const auto& s : sent)
            inOrder = inOrder && s.message.getControllerValue() == next[s.message.getChannel()]++ % 128;

        check ("from two threads at once, all come out, each thread's in order", added == 1000 && sent.size() == 1000 && inOrder);
    }

    {
        out.add (MidiMessage::noteOn (1, 60, (juce::uint8) 100), now() + 50.0);
        juce::Thread::sleep (10);
        out.thread.clearAllPendingMessages();
        juce::Thread::sleep (80);
        check ("cleared, those waiting aren't sent", out.take().empty());

        std::vector<juce::uint8> big (100000);
        const auto first = out.thread.addEvent (big.data(), 100000, now() + 1.0e6);
        const auto second = out.thread.addEvent (big.data(), (1 << 17), now());
        check ("one there's no room for is dropped", first && ! second);

        out.thread.stop();
        out.take();
        out.thread.start();
        out.add (MidiMessage::noteOff (1, 60), now());
        juce::Thread::sleep (30);
        check ("stopped and started again, it sends", out.take().size() == 1);
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
