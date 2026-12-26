// Checks LoudnessMatch: the difference between inputs over the moments they share.
// Build and run: tests/loudness-match/run.sh

#include "../../Source/Plugins/LoudnessMatch.h"

#include <cstdio>
#include <functional>
#include <limits>

static int failures = 0;

static void check (const char* what, double actual, double expected, double tolerance)
{
    const bool ok = std::abs (actual - expected) <= tolerance;
    std::printf ("%-6s %-60s %9.3f (expected %.3f +/- %.3f)\n", ok ? "ok" : "FAILED", what, actual, expected, tolerance);
    failures += ok ? 0 : 1;
}

// A 1 kHz sine into each input, at a gain that may change with time, in uneven blocks
static void feed (LoudnessMatch& match, double rate, double seconds, const std::vector<std::function<double (double)>>& gains)
{
    const int sizes[] = { 64, 777, 128, 2048, 1 };
    std::vector<std::vector<float>> data (gains.size(), std::vector<float> (2048));
    const auto total = (long) (seconds * rate);
    long done = 0;

    for (int b = 0; done < total; ++b)
    {
        const auto n = (int) std::min<long> (sizes[b % 5], total - done);
        LoudnessMatch::Inputs inputs {};

        for (size_t k = 0; k < gains.size(); ++k)
        {
            for (int i = 0; i < n; ++i)
            {
                const auto t = (double) (done + i) / rate;
                data[k][(size_t) i] = (float) (gains[k] (t) * std::sin (2.0 * 3.14159265358979 * 1000.0 * t));
            }
            inputs[k] = { data[k].data(), data[k].data() };
        }

        match.process (inputs, n);
        done += n;
    }
}

static std::function<double (double)> steady (double db)    { return [db] (double) { return std::pow (10.0, db / 20.0); }; }

int main()
{
    for (const double rate : { 44100.0, 48000.0, 192000.0 })
    {
        LoudnessMatch match (100);
        match.prepare (rate);
        feed (match, rate, 2.0, { steady (-23.0), steady (-17.0) });
        check ("a stereo sine at -23 dBFS reads -23 LUFS", match.getLoudness (0), -23.0, 0.1);
        check ("the difference", match.getLoudness (1) - match.getLoudness (0), 6.0, 0.01);
        check ("an input that's not there isn't heard", match.getLoudness (2), LoudnessMatch::noLoudness, 0.0);
    }

    // Notes with gaps, which one of them fills with hiss at -60: only the notes are compared
    {
        LoudnessMatch match (100);
        match.prepare (48000.0);
        const auto isNote = [] (double t) { return std::fmod (t, 1.0) < 0.5; };
        feed (match, 48000.0, 5.0, { [&] (double t) { return isNote (t) ? 0.1 : 0.0; }, [&] (double t) { return isNote (t) ? 0.2 : 0.001; } });
        check ("gaps with hiss aren't compared", match.getLoudness (1) - match.getLoudness (0), 6.02, 0.05);
    }

    // It follows a change within its window, up or down by more than the gate
    for (const double after : { -10.0, -50.0 })
    {
        LoudnessMatch match (100);
        match.prepare (48000.0);
        match.setWindow (30);
        feed (match, 48000.0, 5.0, { steady (-20.0), steady (-20.0) });
        feed (match, 48000.0, 3.2, { steady (-20.0 + after + 20.0), steady (-20.0 + after + 20.0 - 3.0) });
        check ("follows a change", match.getLoudness (1) - match.getLoudness (0), -3.0, 0.05);
        check ("no more blocks than the window", match.getNumBlocks(), 30, 0.0);
    }

    // Silence adds nothing and keeps what it had; a reset clears it
    {
        LoudnessMatch match (100);
        match.prepare (48000.0);
        feed (match, 48000.0, 1.0, { steady (-20.0), steady (-26.0) });
        const auto blocks = match.getNumBlocks();
        feed (match, 48000.0, 3.0, { steady (-200.0), steady (-200.0) });
        check ("silence keeps the difference", match.getLoudness (1) - match.getLoudness (0), -6.0, 0.05);
        check ("and adds at most the block it began in", match.getNumBlocks() - blocks, 0.5, 0.5);

        std::vector<float> bad (4800, std::numeric_limits<float>::quiet_NaN());
        LoudnessMatch::Inputs inputs {};
        inputs[0] = { bad.data(), nullptr };
        match.process (inputs, 4800);
        feed (match, 48000.0, 1.0, { steady (-20.0), steady (-26.0) });
        check ("NaN doesn't stay", match.getLoudness (1) - match.getLoudness (0), -6.0, 0.05);

        match.reset();
        check ("reset", match.getLoudness (0), LoudnessMatch::noLoudness, 0.0);
    }

    std::printf (failures == 0 ? "All loudness match tests passed\n" : "%d loudness match test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
