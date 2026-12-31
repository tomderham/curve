// Renders a WAV file through GranularDsp, for listening: each mode at a few settings, with and without Reverb,
// and Hold. A stretch of the file is played and then some silence, so what goes on by itself is heard. With
// a "clean" as the last argument, the guitar goes through the American 85 and a plain speaker filter first.
//
// Build: clang++ -std=c++17 -O2 tests/granular-dsp/listen.cpp -o listen
// Usage: listen input.wav output-folder start-seconds length-seconds gain-dB [clean]
//        input: 32-bit float, two channels, the first used. Each output is gained alike; levels are printed

#include "../../Source/Plugins/GranularDsp.h"
#include "../../Source/Plugins/ComboDsp.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>

using namespace GranularDsp;

namespace
{
struct Stereo { std::vector<float> left, right; };

bool readWav (const char* path, std::vector<float>& out, double& rate)
{
    std::ifstream file (path, std::ios::binary);
    const std::vector<char> d ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    uint16_t channels = 0, bits = 0;
    for (size_t at = 12; at + 8 <= d.size();)
    {
        uint32_t size;
        std::memcpy (&size, &d[at + 4], 4);
        if (at + 8 + size > d.size())
            break;
        if (std::memcmp (&d[at], "fmt ", 4) == 0)
        {
            uint32_t r;
            std::memcpy (&channels, &d[at + 10], 2);
            std::memcpy (&r, &d[at + 12], 4);
            std::memcpy (&bits, &d[at + 22], 2);
            rate = r;
        }
        else if (std::memcmp (&d[at], "data", 4) == 0)
        {
            if (channels < 1 || bits != 32)
                return false;
            out.resize (size / 4 / channels);
            for (size_t i = 0; i < out.size(); ++i)
                std::memcpy (&out[i], &d[at + 8 + i * 4 * channels], 4);
            return true;
        }
        at += 8 + size + (size & 1);
    }
    return false;
}

void writeWav (const std::string& path, const Stereo& s, double rate, float gain)
{
    std::ofstream f (path, std::ios::binary);
    const auto put = [&f] (uint32_t v, int bytes) { f.write (reinterpret_cast<const char*> (&v), bytes); };
    const auto bytes = (uint32_t) (s.left.size() * 6);
    f.write ("RIFF", 4); put (36 + bytes, 4); f.write ("WAVEfmt ", 8);
    put (16, 4); put (1, 2); put (2, 2); put ((uint32_t) rate, 4); put ((uint32_t) rate * 6, 4); put (6, 2); put (24, 2);
    f.write ("data", 4); put (bytes, 4);
    for (size_t i = 0; i < s.left.size(); ++i)
        for (float x : { s.left[i], s.right[i] })
            put ((uint32_t) (int32_t) std::lround (std::clamp (x * gain, -1.0f, 1.0f) * 8388607.0f), 3);
}

double rmsDb (const Stereo& s, double rate, double from, double to)
{
    double sum = 0.0;
    const auto a = (size_t) (from * rate), b = std::min (s.left.size(), (size_t) (to * rate));
    for (size_t i = a; i < b; ++i)
        sum += (double) s.left[i] * s.left[i] + (double) s.right[i] * s.right[i];
    return 10.0 * std::log10 (std::max (1.0e-20, sum / (2.0 * (double) (b - a))));
}

double peakDb (const Stereo& s)
{
    float p = 0.0f;
    for (size_t i = 0; i < s.left.size(); ++i)
        p = std::max ({ p, std::abs (s.left[i]), std::abs (s.right[i]) });
    return 20.0 * std::log10 (std::max (p, 1.0e-10f));
}

void cleanAmp (std::vector<float>& x, double rate)
{
    ComboDsp::Combo<ComboDsp::American85> amp;
    ComboDsp::American85Controls c;
    c.volume = 0.19; c.treble = 0.52; c.middle = 0.55; c.bass = 0.41;
    c.reverb = 0.0;
    amp.setControls (c, 6.0, 0.0);
    amp.prepare (rate);
    amp.startSoftly (true);
    amp.process (x.data(), (int) x.size());

    // A guitar speaker, roughly: 12 dB/octave below 80 Hz, a rise at 2.5 kHz, 24 dB/octave over 4.8 kHz
    struct Biquad { double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0; };
    const auto pass = [rate] (double hz, double q, bool high)
    {
        const double w = 2.0 * pi * hz / rate, k = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 + a, m = high ? 1.0 + k : 1.0 - k;
        return Biquad { m / 2.0 / n, (high ? -m : m) / n, m / 2.0 / n, -2.0 * k / n, (1.0 - a) / n };
    };
    const double w = 2.0 * pi * 2500.0 / rate, g = std::pow (10.0, 4.0 / 40.0), a = std::sin (w) / 2.0, n = 1.0 + a / g;
    std::array<Biquad, 4> filters { pass (80.0, 0.8, true), pass (4800.0, 0.54, false), pass (4800.0, 1.31, false),
                                    Biquad { (1.0 + a * g) / n, -2.0 * std::cos (w) / n, (1.0 - a * g) / n, -2.0 * std::cos (w) / n, (1.0 - a / g) / n } };
    for (auto& v : x)
    {
        double y = v;
        for (auto& f : filters)
        {
            const double o = f.b0 * y + f.z1;
            f.z1 = f.b1 * y - f.a1 * o + f.z2;
            f.z2 = f.b2 * y - f.a2 * o;
            y = o;
        }
        v = (float) y;
    }
}
} // namespace

int main (int argc, char** argv)
{
    std::vector<float> all;
    double rate = 48000.0;
    if (argc < 6 || ! readWav (argv[1], all, rate))
    {
        std::puts ("listen input.wav output-folder start-seconds length-seconds gain-dB [clean]");
        return 1;
    }
    const std::string folder = argv[2];
    const double start = std::atof (argv[3]), length = std::atof (argv[4]), tail = 9.0;
    if (argc > 6)
        cleanAmp (all, rate);

    Stereo dry;
    const auto from = std::min (all.size(), (size_t) (start * rate)), to = std::min (all.size(), from + (size_t) (length * rate));
    dry.left.assign (all.begin() + (std::ptrdiff_t) from, all.begin() + (std::ptrdiff_t) to);
    const auto fade = std::min (dry.left.size() / 2, (size_t) (0.02 * rate));
    for (size_t i = 0; i < fade; ++i)
    {
        dry.left[i] *= (float) i / (float) fade;
        dry.left[dry.left.size() - 1 - i] *= (float) i / (float) fade;
    }
    // Brought to -20 dBFS while it plays, a usual level into an effect
    dry.right = dry.left;
    const auto trim = (float) std::pow (10.0, (-20.0 - rmsDb (dry, rate, 0.0, length)) / 20.0);
    for (auto& v : dry.left)
        v *= trim;
    dry.left.resize (dry.left.size() + (size_t) (tail * rate), 0.0f);
    dry.right = dry.left;

    Listener listener;
    listener.prepare (rate, 1 << 20);
    std::printf ("notes at");
    int64_t last = -1;
    for (size_t i = 0; i < dry.left.size(); ++i)
    {
        listener.push ((int64_t) i, dry.left[i], dry.right[i]);
        if (const auto n = listener.noteBefore ((int64_t) i); n != last)
            std::printf (" %.2f", (double) (last = n) / rate);
    }
    std::puts ("");

    struct Take { const char* name; Controls c; double holdAt = -1.0; };
    const auto make = [] (int mode, double time, double density, double repeats, int speeds, double shape = 0.5, double slide = 0.0, bool reverse = false)
    {
        Controls c;
        c.mode = mode; c.timeSeconds = time; c.density = density; c.repeats = repeats;
        c.speeds = speeds; c.envelope = shape; c.slide = slide; c.reverse = reverse;
        return c;
    };
    const int up = normalSpeed | doubleSpeed, down = normalSpeed | halfSpeed, wide = 15;
    std::vector<Take> takes {
        { "01 Loops, one, normal speed",        make (loops, 0.4, 0.0, 0.2, normalSpeed) },
        { "02 Loops, four, octave up",          make (loops, 0.4, 0.43, 0.4, up) },
        { "03 Loops, four, octave down",        make (loops, 0.5, 0.43, 0.4, down) },
        { "04 Loops, eight, all speeds, plucked", make (loops, 0.3, 1.0, 0.6, wide, 0.85) },
        { "05 Loops, three, gliding",           make (loops, 0.5, 0.29, 0.5, up, 0.5, 0.35) },
        { "06 Loops, three, reverse",           make (loops, 0.6, 0.29, 0.35, up, 0.5, 0.0, true) },
        { "07 Texture, thin, short",            make (texture, 0.09, 0.35, 0.4, up) },
        { "08 Texture, thick, normal speed",    make (texture, 0.35, 0.8, 0.65, normalSpeed) },
        { "09 Texture, thick, octave up",       make (texture, 0.4, 0.8, 0.7, up) },
        { "10 Texture, thick, octave down, reverse", make (texture, 0.6, 0.8, 0.7, down, 0.5, 0.0, true) },
        { "11 Texture, held",                   make (texture, 0.4, 0.8, 0.5, up), length * 0.6 },
        { "12 Loops, held",                     make (loops, 0.4, 0.57, 0.4, wide, 0.7), length * 0.6 },
    };

    const auto gain = (float) std::pow (10.0, std::atof (argv[5]) / 20.0);
    writeWav (folder + "/00 Dry.wav", dry, rate, gain);
    std::printf ("%-48s %6s %6s %6s\n", "", "RMS", "peak", "tail");
    std::printf ("%-48s %6.1f %6.1f\n", "Dry", rmsDb (dry, rate, 0.0, length), peakDb (dry));

    auto g = std::make_unique<Granular>();
    for (const auto& take : takes)
        for (int pass = 0; pass < 3; ++pass)        // wet alone, only to measure; mixed; mixed with Reverb
        {
            auto c = take.c;
            c.mix = pass == 0 ? 1.0 : 0.5;
            c.reverb = pass == 2 ? 0.4 : 0.0;
            if (take.holdAt == 0.0)         // armed from the start
                c.hold = true;
            c.reverbKind = c.mode == texture ? cloud : hall;
            g->setControls (c);
            g->prepare (rate);
            Stereo s = dry;
            for (size_t at = 0; at < s.left.size(); at += 256)
            {
                c.hold = take.holdAt >= 0.0 && (double) at / rate > take.holdAt && (double) at / rate < length + tail - 4.0;
                g->setControls (c);
                g->process (s.left.data() + at, s.right.data() + at, false, (int) std::min<size_t> (256, s.left.size() - at));
            }
            if (pass == 0)
                std::printf ("%-48s %6.1f %6.1f %6.1f\n", take.name, rmsDb (s, rate, 1.0, length), peakDb (s), rmsDb (s, rate, length + 1.0, length + 3.0));
            else
                writeWav (folder + "/" + take.name + (pass == 2 ? ", with Reverb" : "") + ".wav", s, rate, gain);
        }
    return 0;
}
