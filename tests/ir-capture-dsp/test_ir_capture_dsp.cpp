/*  The IR Capture's measurement: that it finds the response of chains whose response is known,
    with the right channels, level and start, and tells what isn't linear or changes. */

#include "../../Source/Plugins/IRCaptureDsp.h"
#include <cstdio>
#include <deque>
#include <random>

using namespace IRCaptureDsp;
static int failures = 0;

static void check (const char* what, bool ok, double value = 0.0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "FAILED", what, value);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;

/** Per sample: left and right in place, given how many samples since the chain began. */
struct Function final : Chain
{
    using Fn = std::function<void (float&, float&, long long)>;
    Function (Fn f, std::function<void()> r = {}) : fn (std::move (f)), onReset (std::move (r)) {}
    void restart (double seconds) override
    {
        if (onReset) onReset();
        ++passes;
        for (int n = 0; n < (int) (seconds * rate); ++n) { float a = 0, b = 0; fn (a, b, time++); }
    }
    void process (float* const* io, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            loudest = std::max (loudest, std::abs (io[0][i]));
            fn (io[0][i], io[1][i], time++);
        }
    }
    void setProgress (double p) override { backwards = backwards || p > 1.0; progress = p; }
    Fn fn;
    std::function<void()> onReset;
    long long time = 0;
    int passes = 0;
    float loudest = 0.0f;
    double progress = 0.0;
    bool backwards = false;
};

/** A delay line, by samples. */
struct Line
{
    explicit Line (int n) : d ((size_t) n, 0.0f) {}
    float push (float v) { if (d.empty()) return v; const float r = d[at]; d[at] = v; at = (at + 1) % d.size(); return r; }
    void reset() { std::fill (d.begin(), d.end(), 0.0f); at = 0; }
    std::vector<float> d;
    size_t at = 0;
};

static double errorDb (const std::vector<float>& got, const std::vector<double>& want)
{
    double e = 0.0, w = 0.0;
    for (size_t n = 0; n < std::max (got.size(), want.size()); ++n)
    {
        const double g = n < got.size() ? got[n] : 0.0, v = n < want.size() ? want[n] : 0.0;
        e += (g - v) * (g - v);
        w += v * v;
    }
    return toDb (e / w);
}

static Result measure (Function& f, Mode mode, int latency = 0) { return Measurement (f, rate, latency, 512).run (mode); }

int main()
{
    {
        Function wire ([] (float&, float&, long long) {});
        auto r = measure (wire, Mode::stereo);
        check ("a wire: ok", r.status == Result::Status::ok);
        check ("a wire: left and right only", r.ir.size() == 2, (double) r.ir.size());
        check ("a wire: a single sample, at its level", errorDb (r.ir[0], { 1.0 }) < -80.0, errorDb (r.ir[0], { 1.0 }));
        check ("a wire: nothing to say", ! r.distorts() && ! r.changesOverTime() && ! r.changesWithLevel(), r.distortionDb);
        check ("a wire: at -18 dBFS", r.levelDb == loudestDb && wire.loudest <= 0.1260f, wire.loudest);
        check ("a wire: six passes", wire.passes == 6, wire.passes);
        check ("progress ends near 1", ! wire.backwards && wire.progress > 0.95, wire.progress);
        check ("a wire: a short file", r.ir[0].size() < 2000, (double) r.ir[0].size());
    }
    {
        // Each path a level and delay of its own, and the order of the file's channels
        Line ll (0), lr (100), rl (200), rr (300);
        Function matrix ([&] (float& a, float& b, long long)
                         {
                             const float x = a, y = b;
                             a = 0.9f * ll.push (x) + 0.3f * rl.push (y);
                             b = 0.2f * lr.push (x) - 0.8f * rr.push (y);
                         }, [&] { for (auto* l : { &ll, &lr, &rl, &rr }) l->reset(); });
        auto r = measure (matrix, Mode::stereo);
        const double want[4] = { 0.9, 0.2, 0.3, -0.8 };
        const size_t at[4] = { 0, 100, 200, 300 };
        check ("true stereo: four channels", r.ir.size() == 4, (double) r.ir.size());
        for (size_t c = 0; c < 4 && r.ir.size() == 4; ++c)
        {
            std::vector<double> w (at[c] + 1, 0.0);
            w[at[c]] = want[c];
            check ("true stereo: LL, LR, RL, RR", errorDb (r.ir[c], w) < -70.0, errorDb (r.ir[c], w));
        }
        for (auto* l : { &ll, &lr, &rl, &rr }) l->reset();
        r = measure (matrix, Mode::monoToStereo);
        check ("mono to stereo: two channels", r.ir.size() == 2 && std::abs (r.ir[0][200] - 0.3f) < 0.001f && std::abs (r.ir[1][100] - 0.2f) < 0.001f);
        r = measure (matrix, Mode::mono);
        check ("mono: one channel", r.ir.size() == 1, (double) r.ir.size());
    }
    {
        // A decaying tail, 60 dB in 2.5 s, and 6 dB of gain
        float s1 = 0, s2 = 0;
        const double radius = std::pow (10.0, -3.0 / (2.5 * rate)), w = 2.0 * IRCaptureDsp::pi * 700.0 / rate;
        Function ring ([&] (float& a, float& b, long long)
                       {
                           const double y = 2.0 * a + 2.0 * radius * std::cos (w) * s1 - radius * radius * s2;
                           s2 = s1; s1 = (float) y; a = b = (float) y;
                       }, [&] { s1 = s2 = 0; });
        auto r = measure (ring, Mode::mono);
        std::vector<double> want ((size_t) (4.5 * rate));
        double y1 = 0, y2 = 0;
        for (size_t n = 0; n < want.size(); ++n)
        {
            want[n] = (n == 0 ? 2.0 : 0.0) + 2.0 * radius * std::cos (w) * y1 - radius * radius * y2;
            y2 = y1; y1 = want[n];
        }
        check ("a long tail: right", errorDb (r.ir[0], want) < -60.0, errorDb (r.ir[0], want));
        check ("a long tail: kept to about -80 dB", (double) r.ir[0].size() / rate > 3.0 && (double) r.ir[0].size() / rate < 5.5, (double) r.ir[0].size() / rate);
        check ("a long tail: isn't distortion", ! r.distorts() && ! r.cut, r.distortionDb);
    }
    {
        Line line (500);
        Function delayed ([&] (float& a, float& b, long long) { a = b = line.push (a); }, [&] { line.reset(); });
        auto r = measure (delayed, Mode::mono, 500);
        check ("reported latency is left off", errorDb (r.ir[0], { 1.0 }) < -70.0 && r.earlySeconds < 0.001, r.earlySeconds);
        r = measure (delayed, Mode::mono, 0);
        check ("unreported latency is kept", r.ir[0].size() > 500 && std::abs (r.ir[0][500] - 1.0f) < 0.001f);

        // Linear phase: as much before its peak as after
        Line fir (1001);
        Function linear ([&] (float& a, float& b, long long)
                         {
                             fir.push (a);
                             a = b = 0.0f;
                             for (int k : { 0, 250, 500, 750, 1000 })
                                 a += (k == 500 ? 1.0f : 0.1f) * fir.d[(fir.at + fir.d.size() - 1 - (size_t) k) % fir.d.size()];
                         }, [&] { fir.reset(); });
        r = measure (linear, Mode::mono, 500);
        check ("sound ahead of the latency is kept", std::abs (r.ir[0][500] - 1.0f) < 0.001f && std::abs (r.ir[0][0] - 0.1f) < 0.001f, r.ir[0][500]);
        check ("and how much earlier it starts said", std::abs (r.earlySeconds - 500.0 / rate) < 1.0e-4, r.earlySeconds);
    }
    {
        Function clip ([] (float& a, float& b, long long) { a = std::clamp (a, -0.06f, 0.06f); b = a; });
        auto r = measure (clip, Mode::mono);
        check ("clips at -24 dBFS: measured below it", r.levelDb == -30.0 && ! r.distorts() && ! r.changesWithLevel(), r.levelDb);
        check ("and right", errorDb (r.ir[0], { 1.0 }) < -80.0, errorDb (r.ir[0], { 1.0 }));

        check ("and said to differ when louder", r.isQuieterOnly());

        // Clips louder sound at a level that wanders, as a circuit still settling might
        Function settling ([] (float& a, float& b, long long t)
                           {
                               const float at = 0.06f + 0.02f * (float) std::sin (1.0e-5 * (double) t);
                               a = std::clamp (a, -at, at); b = a;
                           });
        r = measure (settling, Mode::mono);
        check ("changing over time only where it's loud isn't said to", ! r.changesOverTime() && r.isQuieterOnly(), r.timeChangeDb);

        // A little 2nd harmonic, and quiet, as a speaker's overload gives
        Function warm ([] (float& a, float& b, long long) { const float x = a; a = b = 0.01f * (x + 0.09f * x * x); });
        r = measure (warm, Mode::stereo);
        check ("a little 2nd harmonic: nothing to say", ! r.distorts() && ! r.isQuieterOnly() && ! r.changesWithLevel(), r.loudDistortionDb);
        check ("measured for what it is", std::abs (r.loudDistortionDb + 45.0) < 6.0 && r.distortionDb < -60.0, r.distortionDb);
        check ("and not in the IR, nor making it long", errorDb (r.ir[0], { 0.01 }) < -80.0 && r.ir[0].size() < 2000, errorDb (r.ir[0], { 0.01 }));

        Function fuzz ([] (float& a, float& b, long long) { a = b = std::tanh (4000.0f * a); });
        r = measure (fuzz, Mode::mono);
        check ("a fuzz: said to distort", r.status == Result::Status::ok && r.distorts(), r.distortionDb);

        // Quieter below -26 dBFS, by a slow gain: a gate. The loudest level is the right one
        float env = 0, gain = 0;
        Function gate ([&] (float& a, float& b, long long)
                       {
                           env = std::max (std::abs (a), env * 0.99995f);
                           gain += 0.001f * ((env > 0.012f ? 1.0f : 0.0f) - gain);
                           a = b = gain * a;
                       }, [&] { env = gain = 0; });
        r = measure (gate, Mode::mono);
        check ("a gate: measured open", r.levelDb == -18.0 && std::abs (r.ir[0][0] - 1.0f) < 0.05f, r.ir[0][0]);

        // A compressor whose gain follows a slow level, with hardly any harmonics
        float level = 0;
        Function squash ([&] (float& a, float& b, long long)
                         {
                             level += 0.0003f * (a * a - level);
                             a = b = a / std::sqrt (1.0e-9f + level) * 0.05f;
                         }, [&] { level = 0; });
        r = measure (squash, Mode::mono);
        check ("a compressor: said to change with level or distort", r.changesWithLevel() || r.distorts(), r.levelChangeDb);
    }
    {
        // A chorus-like delay that moves, whichever moment it starts from
        std::vector<float> d (2048, 0.0f);
        Function chorus ([&] (float& a, float& b, long long t)
                         {
                             d[(size_t) (t & 2047)] = a;
                             const double back = 400.0 + 200.0 * std::sin (2.0 * IRCaptureDsp::pi * 0.7 * (double) t / rate);
                             const auto whole = (long long) back;
                             const auto f = (float) (back - (double) whole);
                             a = b = 0.5f * a + 0.5f * ((1 - f) * d[(size_t) ((t - whole) & 2047)] + f * d[(size_t) ((t - whole - 1) & 2047)]);
                         });
        auto r = measure (chorus, Mode::mono);
        check ("a chorus: said to change over time", r.changesOverTime() && ! r.distorts(), r.timeChangeDb);

        std::mt19937 random (1);
        std::normal_distribution<float> normal (0.0f, 1.0e-4f);
        Function hiss ([&] (float& a, float& b, long long) { a += normal (random); b = a; });
        r = measure (hiss, Mode::mono);
        check ("a little hiss: nothing to say, nor 30 s of it", ! r.changesOverTime() && ! r.distorts() && ! r.cut && r.ir[0].size() < (size_t) (6.0 * rate), r.timeChangeDb);
    }
    {
        float held = 0;
        Function uneven ([&] (float&, float& b, long long) { held = 0.99998f * held + 0.00002f * b; b = held; }, [&] { held = 0; });
        check ("one side rings far longer: fine", measure (uneven, Mode::stereo).ir.size() == 2);
        Function silent ([] (float& a, float& b, long long) { a = b = 0; });
        check ("nothing comes back: said", measure (silent, Mode::stereo).status == Result::Status::silent);
        Function left ([] (float&, float& b, long long) { b = 0; });
        auto r = measure (left, Mode::stereo);
        check ("only the left connected: fine", r.status == Result::Status::ok && r.ir.size() == 2);
        Function broken ([] (float& a, float&, long long t) { if (t > 100000) a = std::nanf (""); });
        check ("not a number: said", measure (broken, Mode::mono).status == Result::Status::broken);
        Function endless ([] (float& a, float& b, long long t) { a = b = a + 0.05f * (float) std::sin (0.01 * (double) t); });
        r = measure (endless, Mode::mono);
        check ("never ends: stops", r.status == Result::Status::ok && r.ir[0].size() <= (size_t) (longestSeconds * rate), (double) r.ir[0].size() / rate);
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
