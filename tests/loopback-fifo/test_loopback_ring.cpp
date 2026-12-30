// Tests the ring that carries the loopback tap's audio to Curve's nodes (LoopbackRing).

#include "../../Source/Plugins/LoopbackRing.h"

#include <string>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

static int failures = 0;

static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok)
        ++failures;
}

static std::unique_ptr<LoopbackRing> makeRing()
{
    auto ring = std::make_unique<LoopbackRing>();
    std::memset ((void*) ring.get(), 0, sizeof (LoopbackRing)); // as new shared memory is
    ring->beginGeneration();
    return ring;
}

// Each frame carries its number: exact in a float up to 2^24
static float valueAt (std::uint64_t frame, int ch) { return (float) ((frame * 3 + (std::uint64_t) ch) % (1 << 23)); }

static void writeFrames (LoopbackRing& ring, std::uint64_t& next, int channels, int frames, bool interleaved)
{
    std::vector<float> data ((std::size_t) (channels * frames));
    for (int i = 0; i < frames; ++i)
        for (int ch = 0; ch < channels; ++ch)
            data[(std::size_t) (interleaved ? i * channels + ch : ch * frames + i)] = valueAt (next + (std::uint64_t) i, ch);

    ring.write ([&] (int ch) { return data.data() + (interleaved ? ch : ch * frames); }, interleaved ? channels : 1, channels, frames);
    next += (std::uint64_t) frames;
}

struct Expect
{
    std::uint64_t next = 0;
    bool exact = true;

    void operator() (const float* const* data, int channels, int frames)
    {
        for (int i = 0; i < frames; ++i, ++next)
            for (int ch = 0; ch < channels; ++ch)
                exact = exact && data[ch][i] == valueAt (next, ch);
    }
};

int main()
{
    for (const bool interleaved : { false, true })
        for (const int channels : { 1, 2, 14, 32 })
        {
            auto ring = makeRing();
            LoopbackRing::Reader a, b; // two nodes, reading at different times
            Expect gotA, gotB;
            std::uint64_t next = 0;
            a.pull (*ring, std::ref (gotA));
            b.pull (*ring, std::ref (gotB));

            for (int i = 0; i < 400; ++i)
            {
                writeFrames (*ring, next, channels, 1 + (i * 37) % 512, interleaved);
                a.pull (*ring, std::ref (gotA));
                if (i % 7 == 6)
                    b.pull (*ring, std::ref (gotB));
            }
            b.pull (*ring, std::ref (gotB));

            check (gotA.exact && gotB.exact && gotA.next == next && gotB.next == next && next > 2 * LoopbackRing::capacity,
                   (std::to_string (channels) + (interleaved ? " channels, interleaved" : " channels, separate") + ": every frame, exactly, to both readers").c_str());
        }

    {
        auto ring = makeRing();
        LoopbackRing::Reader reader;
        std::uint64_t next = 0;
        int frames = 0;
        auto count = [&] (const float* const*, int, int n) { frames += n; };

        writeFrames (*ring, next, 2, 512, true);
        check (! reader.pull (*ring, count) && frames == 0, "a new reader starts from the newest");
        writeFrames (*ring, next, 2, 512, true);
        check (reader.pull (*ring, count) && frames == 512, "then gets what follows");

        for (int i = 0; i < 40; ++i)
            writeFrames (*ring, next, 2, 512, true);
        frames = 0;
        check (! reader.pull (*ring, count) && frames == 0, "left far behind, it starts again from the newest");

        writeFrames (*ring, next, 2, 512, true);
        ring->beginGeneration();
        check (! reader.pull (*ring, count) && frames == 0, "what's left of an old tap is skipped");
        writeFrames (*ring, next, 2, 512, true);
        check (reader.pull (*ring, count) && frames == 512, "and the new tap's audio follows");

        const float one[4] { 1, 1, 1, 1 };
        ring->write ([&] (int ch) { return ch == 0 ? one : nullptr; }, 1, 2, 4);
        bool silent = false;
        reader.pull (*ring, [&] (const float* const* d, int, int) { silent = d[0][0] == 1.0f && d[1][0] == 0.0f && d[1][3] == 0.0f; });
        check (silent, "a missing channel is silent");
    }

    {
        // The list of apps left out
        auto ring = makeRing();
        static char text[LoopbackRing::leftOutSize];
        check (ring->readLeftOut (text) && text[0] == 0, "no apps are left out to begin with");
        ring->writeLeftOut ("com.example.one\ncom.example.two");
        check (ring->readLeftOut (text) && std::string (text) == "com.example.one\ncom.example.two", "the apps left out arrive");
        ring->writeLeftOut ("com.example.one");
        check (ring->readLeftOut (text) && std::string (text) == "com.example.one", "and a shorter list after them");

        std::string many;
        while (many.size() < 2 * LoopbackRing::leftOutSize) many += "com.example.app\n";
        ring->writeLeftOut (many.c_str());
        const bool whole = ring->readLeftOut (text);
        const std::string got (text);
        check (whole && got.size() > LoopbackRing::leftOutSize - 32 && got.size() % 16 == 15 && many.compare (0, got.size(), got) == 0, "one that's too long loses whole apps");

        // Never half of one list and half of another
        std::atomic<bool> stop { false };
        const std::string a (3000, 'a'), b (5000, 'b');
        std::thread writer ([&] { while (! stop) { ring->writeLeftOut (a.c_str()); ring->writeLeftOut (b.c_str()); std::this_thread::yield(); } });
        bool torn = false; int reads = 0;
        for (int i = 0; i < 200000 && reads < 2000; ++i)
            if (ring->readLeftOut (text)) { const std::string t (text); if (t[0] == 'c') continue; ++reads; torn = torn || (t != a && t != b); }
        stop = true; writer.join();
        check (reads > 0 && ! torn, "read while it changes, it's one list or the other");
    }

    {
        // A writer and reader at once
        auto ring = makeRing();
        LoopbackRing::Reader reader;
        Expect got;
        reader.pull (*ring, std::ref (got));
        constexpr std::uint64_t total = 4000000;
        std::atomic<std::uint64_t> taken { 0 };
        bool kept = true;

        std::thread writer ([&]
        {
            std::uint64_t next = 0;
            while (next < total)
            {
                while (next - taken.load() > 8192) std::this_thread::yield();
                writeFrames (*ring, next, 2, 64, true);
            }
        });

        while (got.next < total && kept)
        {
            kept = reader.pull (*ring, std::ref (got));
            taken = got.next;
        }
        taken = total; // lets the writer finish if it failed
        writer.join();
        check (kept && got.exact && got.next >= total, "4 million frames across threads, exactly");
    }

    std::printf ("%s\n", failures == 0 ? "All passed" : "FAILED");
    return failures == 0 ? 0 : 1;
}
