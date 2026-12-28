// Tests the protection from sudden loud sound after an interruption (OutputGuard).

#include "../../Source/UI/OutputGuard.h"
#include <cstdio>
#include <limits>
#include <vector>

using OutputGuard::Event;

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", what);
    failures += ok ? 0 : 1;
}

struct Rig
{
    static constexpr int block = 256;
    static constexpr double rate = 48000.0;

    OutputGuard::Processor guard;
    std::vector<float> loop = std::vector<float> (480, 0.0f);     // 10 ms
    size_t loopPosition = 0;
    double time = 0.0;
    float loopGain = 0.0f;

    // Since run() began
    bool changed = false, watched = false, muted = false, finished = false;
    double mutedAt = 0.0, endPeak = 0.0, peak = 0.0;

    Rig() { guard.prepare (rate); }

    // A sine at this RMS level, the first block 'gap' seconds after the one before
    void run (double seconds, double dB, double gap = 0.0)
    {
        changed = watched = muted = finished = false;
        peak = 0.0;
        const auto start = time;
        const auto amplitude = std::sqrt (2.0) * std::pow (10.0, dB / 20.0);

        for (int b = 0; b * block < seconds * rate; ++b)
        {
            std::vector<float> left (block), right (block);
            for (int i = 0; i < block; ++i)
            {
                left[(size_t) i] = (float) (amplitude * std::sin (time * 2.0 * 3.14159265358979 * 440.0)) + loopGain * loop[(loopPosition + (size_t) i) % loop.size()];
                right[(size_t) i] = 0.5f * left[(size_t) i];
                time += 1.0 / rate;
            }

            const auto before = left;
            float* channels[] = { left.data(), nullptr, right.data() };
            const auto event = guard.process (channels, 3, block, b == 0 && gap > 0.0 ? gap : block / rate);
            changed = changed || left != before;
            watched = watched || event == Event::watching;
            finished = finished || event == Event::finished;

            if (event == Event::muted && ! muted)
            {
                muted = true;
                mutedAt = time - start;
            }

            endPeak = 0.0;
            for (int i = 0; i < block; ++i)
            {
                endPeak = std::max (endPeak, (double) std::abs (left[(size_t) i]));
                loop[(loopPosition + (size_t) i) % loop.size()] = left[(size_t) i];
            }
            peak = std::max (peak, endPeak);
            loopPosition = (loopPosition + block) % loop.size();
        }
    }
};

int main()
{
    {
        Rig r;
        r.run (5.0, -40.0);
        const bool quiet = r.changed;
        r.run (5.0, -6.0);
        check ("uninterrupted, playing isn't touched, however suddenly it's louder", ! quiet && ! r.changed && ! r.watched);
        r.run (5.0, -3.02);
        check ("nor a full-scale sine wave", ! r.changed);
        r.run (20.0, 5.0);
        check ("nor what stays far over full scale, as a distorted guitar over music can", ! r.changed && ! r.watched && ! r.muted);
        r.run (1.0, -6.0, 0.05);
        check ("nor after a short dropout", ! r.watched && ! r.changed);
        r.run (1.0, -6.0, 120.0);
        check ("nor when it was stopped for minutes", ! r.watched && ! r.changed);
    }
    {
        Rig r;
        r.run (5.0, -20.0);
        r.run (12.0, -20.0, 0.9);
        check ("after an interruption, playing as before isn't touched", r.watched && ! r.changed && r.finished);
    }
    {
        Rig r;
        r.run (5.0, -20.0);
        r.run (1.0, -15.0, 0.9);
        const auto held = 20.0 * std::log10 (r.endPeak) - 3.01;
        std::printf ("     5 dB louder: comes out %.1f dB louder\n", held + 20.0);
        check ("a little louder is held to 3 dB more, not muted", ! r.muted && std::abs (held + 17.0) < 0.3);
    }
    {
        Rig r;
        r.run (5.0, -20.0);
        r.run (1.0, 0.0, 0.9);
        std::printf ("     20 dB louder: muted after %.2f s\n", r.mutedAt);
        check ("much louder is muted", r.muted && r.mutedAt < 0.4 && r.endPeak == 0.0);
        r.run (13.0, -20.0);
        check ("then comes back by itself", r.finished && ! r.muted && std::abs (r.endPeak - 0.1414) < 0.002);
        r.run (1.0, -20.0);
        check ("and isn't touched any more", ! r.changed);
    }
    {
        Rig r;
        r.run (60.0, -20.0, 0.0);
        r.loopGain = 1.4f;
        r.run (60.0, -20.0, 0.9);
        std::printf ("     loop: muted after %.2f s, highest peak %.2f\n", r.mutedAt, r.peak);
        check ("a loop that starts then is kept down for as long as it's there", r.muted && r.peak < 1.0);
    }
    {
        Rig r;
        r.run (5.0, -4.0);
        r.run (12.0, -2.0, 0.9);
        check ("playing near full scale before and after an interruption isn't touched", r.watched && ! r.changed && r.finished);
    }
    {
        Rig r;
        r.run (5.0, -60.0);
        r.guard.prepare (Rig::rate, true);
        r.run (12.0, -6.0, 0.5);
        check ("after the input's opened or closed, playing isn't touched, however quiet it was before", r.watched && ! r.changed && r.finished);
        r.guard.prepare (Rig::rate, false);
        r.run (240.0, -60.0);
        r.run (1.0, -6.0, 0.5);
        check ("but it is after the next interruption, once it's been quiet for minutes", r.muted);
    }
    {
        Rig r;
        r.run (5.0, -60.0);
        r.guard.prepare (Rig::rate, true);
        r.guard.prepare (Rig::rate, false);
        r.run (1.0, -6.0, 0.5);
        check ("nor when the interface starts twice before it plays", ! r.changed);
    }
    {
        Rig r;
        r.run (5.0, -60.0);
        r.guard.prepare (Rig::rate, true);
        r.loopGain = 1.4f;
        r.run (25.0, -20.0, 0.5);
        std::printf ("     loop as the input opens: muted after %.2f s, highest peak %.2f\n", r.mutedAt, r.peak);
        check ("and a loop that starts then is held down, then muted", r.muted && r.peak < 3.0);
    }
    {
        OutputGuard::Processor guard;
        guard.prepare (48000.0);
        std::vector<float> data (256, 0.1f);
        data[7] = std::numeric_limits<float>::quiet_NaN();
        float* channels[] = { data.data() };
        guard.process (channels, 1, 256, 0.0);
        bool clear = true;
        for (auto s : data)
            clear = clear && s == 0.0f;
        std::fill (data.begin(), data.end(), 0.1f);
        for (int i = 0; i < 200; ++i)
        {
            std::fill (data.begin(), data.end(), 0.1f);
            guard.process (channels, 1, 256, 256 / 48000.0);
        }
        check ("a block that isn't numbers is silenced, and what follows plays", clear && data[255] == 0.1f);
        check ("no channels, or no samples", guard.process (nullptr, 0, 256, 0.0) == Event::none && guard.process (channels, 1, 0, 0.0) == Event::none);
    }

    {
        Rig r;
        r.run (5.0, -20.0);
        r.run (1.0, 0.0, 0.9);
        const bool wasMuted = r.muted && r.endPeak == 0.0;
        OutputGuard::enabled.store (false);
        r.run (1.0, 0.0);
        check ("turned off while it's muted, the sound comes back", wasMuted && r.endPeak > 1.3);
        r.run (3.0, 6.0, 0.9);
        check ("and nothing's touched, however loud, after an interruption or not", ! r.changed && ! r.watched && ! r.muted);
        r.run (20.0, -20.0);
        OutputGuard::enabled.store (true);
        r.run (1.0, 8.0, 0.9);
        check ("turned on again, it mutes", r.muted);
    }
    {
        Rig r;
        r.run (5.0, -60.0);
        OutputGuard::enabled.store (false);
        r.run (5.0, -60.0);
        OutputGuard::enabled.store (true);
        r.run (12.0, -6.0, 0.9);
        check ("interrupted as it's turned on again, playing isn't touched, as what was before isn't known", r.watched && ! r.changed && r.finished);
        r.run (240.0, -60.0);
        r.run (1.0, -6.0, 0.9);
        check ("but it's known again after that", r.muted);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
