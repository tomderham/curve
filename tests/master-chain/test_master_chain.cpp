// Checks the master's bus and chain: what the preset sends reaches the master, the master is
// skipped without a Master node, fades in and out, and the direct path lines up with it.
// Build and run: tests/master-chain/run.sh

#include "../../Source/Plugins/MasterChain.h"

#include <cstdio>
#include <memory>

namespace
{
int failures = 0;

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

void checkNear (const char* name, float actual, float expected, float tolerance = 1.0e-5f)
{
    const bool ok = std::abs (actual - expected) <= tolerance;
    std::printf ("%-4s %-56s %9.5f (expected %.5f)\n", ok ? "ok" : "FAIL", name, actual, expected);
    failures += ok ? 0 : 1;
}

constexpr int block = 64, outs = 2;
constexpr double rate = 48000.0;

struct Outputs
{
    float data[outs][block] {};
    float* pointers[outs] { data[0], data[1] };

    void fill (float value) { for (auto& ch : data) for (auto& s : ch) s = value; }
};

// Runs one block: the preset sends `direct` straight out and `toMaster` to its Master node (if it
// has one); the master graph passes what From Preset gives it, times masterGain
struct Rig
{
    std::unique_ptr<Curve::Master::Bus> bus = std::make_unique<Curve::Master::Bus>();
    Curve::Master::Chain chain;
    int masterRuns = 0, drains = 0, latency = 0;
    float masterGain = 1.0f;

    Rig() { chain.prepare (rate, outs, block); }

    void run (Outputs& o, float direct, float toMaster, bool hasMasterNode)
    {
        bus->begin();
        o.fill (direct);

        if (hasMasterNode)
        {
            float sent[outs][block];
            for (auto& ch : sent) for (auto& s : ch) s = toMaster;
            const float* p[outs] { sent[0], sent[1] };
            bus->write (p, outs, block);
        }

        chain.process (o.pointers, outs, block, latency,
                       [this] (float* const* masterOuts, int n, int samples)
                       {
                           ++masterRuns;
                           bus->read (masterOuts, n, samples);
                           for (int ch = 0; ch < n; ++ch)
                               for (int s = 0; s < samples; ++s)
                                   masterOuts[ch][s] *= masterGain;
                       },
                       [this] (int) { ++drains; });
    }
};
}

int main()
{
    using namespace Curve::Master;

    {
        // Fewer channels than the block before: what's left of the others isn't heard
        auto bus = std::make_unique<Bus>();
        std::vector<float> ones (block, 1.0f), out[3];
        const float* sent[] { ones.data(), ones.data(), ones.data() };
        float* read[3];
        for (int ch = 0; ch < 3; ++ch) { out[ch].assign (block, 9.0f); read[ch] = out[ch].data(); }

        bus->begin();
        bus->write (sent, 3, block);
        bus->applyGain (0.5f);
        bus->read (read, 3, block);
        check ("bus: every channel sent is given out, with the fade", out[0][0] == 0.5f && out[2][block - 1] == 0.5f);

        bus->begin();
        bus->write (sent, 1, block);
        bus->applyGain (block, [] (int) { return 0.25f; });
        bus->read (read, 3, block);
        check ("bus: channels not sent this block are silent", out[0][5] == 0.25f && out[1][0] == 0.0f && out[2][block - 1] == 0.0f);
    }

    {
        Rig rig;
        Outputs o;
        rig.run (o, 0.25f, 0.5f, false);
        check ("not wanted: the master doesn't run", rig.masterRuns == 0 && rig.drains == 1);
        checkNear ("not wanted: the direct output is untouched", o.data[0][10], 0.25f);
        check ("not wanted: faded out", rig.chain.isFadedOut());
    }

    {
        Rig rig;
        rig.chain.setWanted (true);
        Outputs o;

        // Fades in over 20 ms: 960 samples, 15 blocks
        rig.run (o, 0.0f, 1.0f, true);
        check ("wanted: the master runs", rig.masterRuns == 1);
        check ("starting: fades in", o.data[0][0] > 0.0f && o.data[0][0] < 0.01f && o.data[0][block - 1] < 0.1f);

        for (int i = 0; i < 20; ++i)
            rig.run (o, 0.0f, 1.0f, true);

        checkNear ("faded in: the bus reaches the output", o.data[1][5], 1.0f);
        check ("faded in: not faded out", ! rig.chain.isFadedOut());

        // Direct and through the master add up
        rig.run (o, 0.25f, 0.5f, true);
        checkNear ("direct and master add", o.data[0][3], 0.75f);

        // A preset without a Master node: From Preset gives silence
        rig.run (o, 0.0f, 0.5f, false);
        checkNear ("nothing sent: the master gets silence", o.data[0][3], 0.0f);

        // Switching master presets: fades out, keeps running, then back in
        rig.chain.startSwitch();
        check ("switch starts: not faded out yet", ! rig.chain.isFadedOut());

        for (int i = 0; i < 20; ++i)
            rig.run (o, 0.0f, 1.0f, true);

        check ("switching: faded out", rig.chain.isFadedOut());
        checkNear ("switching: silent", o.data[0][block - 1], 0.0f);
        rig.chain.endSwitch();

        for (int i = 0; i < 20; ++i)
            rig.run (o, 0.0f, 1.0f, true);

        checkNear ("switch ends: back", o.data[0][block - 1], 1.0f);

        // Not wanted any more: fades out, then stops
        rig.chain.setWanted (false);
        const int runsBefore = rig.masterRuns;
        rig.run (o, 0.0f, 1.0f, true);
        check ("unwanted: still runs while it fades out", rig.masterRuns == runsBefore + 1 && o.data[0][block - 1] < 1.0f);

        for (int i = 0; i < 20; ++i)
            rig.run (o, 0.0f, 1.0f, true);

        const int runsAfter = rig.masterRuns;
        rig.run (o, 0.0f, 1.0f, true);
        check ("unwanted: stopped once faded out", rig.masterRuns == runsAfter && ! rig.chain.isRunning());
    }

    {
        // The master's latency: the direct path is delayed by as much, so an impulse sent both ways
        // comes out once, together
        Rig rig;
        rig.chain.setWanted (true);
        rig.latency = 100;
        Outputs o;

        for (int i = 0; i < 20; ++i)
            rig.run (o, 0.0f, 0.0f, true);

        // An impulse straight out at the start of a block; the master's delayed copy would come
        // 100 samples later: the direct one does too
        rig.bus->begin();
        o.fill (0.0f);
        o.data[0][0] = 1.0f;
        rig.chain.process (o.pointers, outs, block, rig.latency, [] (float* const* m, int n, int s)
                           { for (int ch = 0; ch < n; ++ch) std::fill (m[ch], m[ch] + s, 0.0f); }, [] (int) {});
        checkNear ("latency: the direct impulse isn't out yet", o.data[0][0], 0.0f);

        o.fill (0.0f);
        rig.chain.process (o.pointers, outs, block, rig.latency, [] (float* const* m, int n, int s)
                           { for (int ch = 0; ch < n; ++ch) std::fill (m[ch], m[ch] + s, 0.0f); }, [] (int) {});
        checkNear ("latency: the direct impulse comes 100 samples later", o.data[0][100 - block], 1.0f);
        checkNear ("latency: and only then", o.data[0][100 - block + 1], 0.0f);
    }

    {
        // The master starting and stopping with a latency: the direct path moves to and from its
        // delay without a gap or a skip, which would click
        Rig rig;
        rig.latency = 100;
        Outputs o;
        double phase = 0.0;
        const double step = 2.0 * 3.14159265358979 * 100.0 / rate;
        float previous = 0.0f, biggestJump = 0.0f;
        bool ranWithLatency = false;

        for (int b = 0; b < 200; ++b)
        {
            if (b == 20)  rig.chain.setWanted (true);
            if (b == 100) { ranWithLatency = rig.chain.isRunning(); rig.chain.setWanted (false); }

            rig.bus->begin();

            for (int s = 0; s < block; ++s, phase += step)
                o.data[0][s] = o.data[1][s] = (float) std::sin (phase);

            rig.chain.process (o.pointers, outs, block, rig.latency, [] (float* const* m, int n, int s)
                               { for (int ch = 0; ch < n; ++ch) std::fill (m[ch], m[ch] + s, 0.0f); }, [] (int) {});

            for (int s = 0; s < block; ++s)
            {
                if (b > 0 || s > 0)
                    biggestJump = std::max (biggestJump, std::abs (o.data[0][s] - previous));

                previous = o.data[0][s];
            }
        }

        check ("master started, then stopped", ranWithLatency && ! rig.chain.isRunning());
        std::printf ("     biggest step %.4f\n", biggestJump);
        check ("master starts and stops: the direct path doesn't jump", biggestJump < 0.03f);
    }

    {
        Bus bus;
        float a[block], b[block];
        std::fill (a, a + block, 0.5f);
        std::fill (b, b + block, -0.5f);
        const float* in[2] { a, b };
        bus.begin();
        bus.write (in, 2, block);
        bus.applyGain (block, [] (int s) { return s < block / 2 ? 0.0f : 1.0f; });

        float r0[block], r1[block], r2[block];
        float* out[3] { r0, r1, r2 };
        std::fill (r2, r2 + block, 9.0f);
        bus.read (out, 3, block);
        checkNear ("bus: the preset's fade applies", r0[0], 0.0f);
        checkNear ("bus: after the fade", r1[block - 1], -0.5f);
        checkNear ("bus: a channel nothing was sent to is silent", r2[3], 0.0f);

        Bus::setNumChannels (40);
        check ("bus width: at most 16", Bus::getNumChannels() == maxBusChannels);
        Bus::setNumChannels (0);
        check ("bus width: at least 1", Bus::getNumChannels() == 1);
    }

    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "passed" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
