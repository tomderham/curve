// Renders a WAV file through the Pitch plug-in's engines, for listening: Shift at small and large intervals in
// Live and High quality, and Bend's settings in both engines, with the treadle swept or held. Each output has
// its engine's latency removed, so they line up with dry.wav. Writes 32-bit float WAVs.
//
// Build: clang++ -std=c++17 -O2 tests/pitch-dsp/listen.cpp -o listen
// Usage: listen input.wav output-folder

#include "../../Source/Plugins/PitchHighEngine.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

using namespace PitchDsp;

namespace
{
using Channels = std::vector<std::vector<float>>;

uint32_t read32 (const unsigned char* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t read16 (const unsigned char* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

/** PCM (16, 24 or 32-bit) or 32-bit float; the first two channels. */
bool readWav (const char* path, Channels& out, double& rate)
{
    std::ifstream file (path, std::ios::binary);
    std::vector<unsigned char> data ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    if (data.size() < 12 || std::memcmp (data.data(), "RIFF", 4) != 0 || std::memcmp (data.data() + 8, "WAVE", 4) != 0)
        return false;

    int format = 0, channels = 0, bits = 0;
    size_t pos = 12;
    while (pos + 8 <= data.size())
    {
        const auto size = (size_t) read32 (data.data() + pos + 4);
        const auto* body = data.data() + pos + 8;
        if (pos + 8 + size > data.size())
            break;

        if (std::memcmp (data.data() + pos, "fmt ", 4) == 0)
        {
            format = read16 (body);
            channels = read16 (body + 2);
            rate = read32 (body + 4);
            bits = read16 (body + 14);
            if (format == 0xfffe && size >= 26)
                format = read16 (body + 24);
        }
        else if (std::memcmp (data.data() + pos, "data", 4) == 0 && channels > 0)
        {
            const int bytes = bits / 8;
            const size_t frames = size / (size_t) (bytes * channels);
            const int kept = std::min (channels, 2);
            out.assign ((size_t) kept, std::vector<float> (frames, 0.0f));
            for (size_t f = 0; f < frames; ++f)
                for (int c = 0; c < kept; ++c)
                {
                    const auto* s = body + (f * (size_t) channels + (size_t) c) * (size_t) bytes;
                    double v = 0.0;
                    if (format == 3 && bits == 32)      { float x; std::memcpy (&x, s, 4); v = x; }
                    else if (bits == 16)                v = (int16_t) read16 (s) / 32768.0;
                    else if (bits == 24)                v = (double) ((int32_t) (((uint32_t) s[0] << 8) | ((uint32_t) s[1] << 16) | ((uint32_t) s[2] << 24)) >> 8) / 8388608.0;
                    else if (bits == 32)                v = (int32_t) read32 (s) / 2147483648.0;
                    out[(size_t) c][f] = (float) v;
                }
            return true;
        }
        pos += 8 + size + (size & 1);
    }
    return false;
}

void put32 (std::ofstream& f, uint32_t v) { const unsigned char b[] = { (unsigned char) v, (unsigned char) (v >> 8), (unsigned char) (v >> 16), (unsigned char) (v >> 24) }; f.write ((const char*) b, 4); }
void put16 (std::ofstream& f, uint16_t v) { const unsigned char b[] = { (unsigned char) v, (unsigned char) (v >> 8) }; f.write ((const char*) b, 2); }

void writeWav (const std::string& path, const Channels& in, double rate)
{
    std::ofstream f (path, std::ios::binary);
    const auto channels = (uint16_t) in.size();
    const auto frames = (uint32_t) in[0].size();
    const uint32_t bytes = frames * channels * 4;
    f.write ("RIFF", 4); put32 (f, 36 + bytes); f.write ("WAVE", 4);
    f.write ("fmt ", 4); put32 (f, 16); put16 (f, 3); put16 (f, channels); put32 (f, (uint32_t) rate);
    put32 (f, (uint32_t) rate * channels * 4); put16 (f, (uint16_t) (channels * 4)); put16 (f, 32);
    f.write ("data", 4); put32 (f, bytes);
    for (uint32_t i = 0; i < frames; ++i)
        for (const auto& c : in) f.write ((const char*) &c[i], 4);
    std::printf ("wrote %s\n", path.c_str());
}

/** Runs the input through a processor in 256-sample blocks, with the latency removed. 'control' is called
    before each block with the time in seconds and the length in seconds. */
template <typename Processor>
Channels render (Processor& p, const Channels& in, double rate, const std::function<void (double, double)>& control = {})
{
    const int latency = p.latencySamples();
    const size_t length = in[0].size(), total = length + (size_t) latency;
    const int channels = (int) in.size();
    Channels padded (in.size(), std::vector<float> (total, 0.0f)), out = padded;
    for (int c = 0; c < channels; ++c) std::copy (in[(size_t) c].begin(), in[(size_t) c].end(), padded[(size_t) c].begin());

    for (size_t i = 0; i < total; i += 256)
    {
        const int n = (int) std::min ((size_t) 256, total - i);
        if (control) control ((double) i / rate, (double) length / rate);
        std::array<const float*, 2> ip {};
        std::array<float*, 2> op {};
        for (int c = 0; c < channels; ++c) { ip[(size_t) c] = padded[(size_t) c].data() + i; op[(size_t) c] = out[(size_t) c].data() + i; }
        p.process (ip.data(), op.data(), channels, n);
    }
    for (auto& c : out) c.erase (c.begin(), c.begin() + latency);
    return out;
}

std::string label (double semitones)
{
    char s[32];
    if (std::abs (semitones) < 1.0) std::snprintf (s, sizeof s, "%+.0fc", semitones * 100.0);
    else std::snprintf (s, sizeof s, "%+.0fst", semitones);
    return s;
}

/** Heel to toe and back every 4 s, holding 0.5 s at each end. */
double sweep (double t)
{
    const double phase = std::fmod (t, 4.0);
    if (phase < 0.5) return 0.0;
    if (phase < 2.0) return (phase - 0.5) / 1.5;
    if (phase < 2.5) return 1.0;
    return 1.0 - (phase - 2.5) / 1.5;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "Usage: listen input.wav output-folder\n");
        return 1;
    }

    Channels in;
    double rate = 0.0;
    if (! readWav (argv[1], in, rate))
    {
        std::fprintf (stderr, "Can't read %s\n", argv[1]);
        return 1;
    }
    const std::string dir = argv[2];
    const int channels = (int) in.size();
    writeWav (dir + "/dry.wav", in, rate);

    for (double s : { 0.15, -0.3, 2.0, -2.0, 5.0, -5.0, 12.0, -12.0 })
    {
        GrainShifter live;
        live.prepare (rate, channels, {});
        live.setRatio (semitonesToRatio (s));
        live.reset();
        writeWav (dir + "/shift-live-" + label (s) + ".wav", render (live, in, rate), rate);

        HighShifter high;
        high.prepare (rate, channels, 256);
        high.setSemitones (s);
        high.reset();
        writeWav (dir + "/shift-high-" + label (s) + ".wav", render (high, in, rate), rate);
    }

    struct BendCase { int setting; bool swept; const char* name; };
    const BendCase cases[] = {
        { 1, true, "1-oct-up-sweep" }, { 0, true, "2-oct-up-sweep" }, { 2, true, "1-oct-down-sweep" },
        { 0, false, "2-oct-up-toe" }, { 1, false, "1-oct-up-toe" }, { 2, false, "1-oct-down-toe" },
        { 3, false, "2-oct-down-toe" }, { 4, true, "dive-bomb-sweep" }, { 8, true, "4th-to-5th-up-sweep" },
        { 13, true, "oct-down-to-up-sweep" }, { 10, false, "5th-to-oct-up-toe" },
        { Bend::detuneShallow, false, "detune-shallow" }, { Bend::detuneDeep, false, "detune-deep" },
    };
    for (auto engine : { Bend::Engine::classic, Bend::Engine::chords })
        for (const auto& c : cases)
        {
            Bend b;
            b.prepare (rate, channels, 256);
            b.setEngine (engine);
            b.setSetting (c.setting);
            b.setTreadle (c.swept ? 0.0 : 1.0);
            b.reset();
            const auto out = render (b, in, rate, [&] (double t, double) { if (c.swept) b.setTreadle (sweep (t)); });
            writeWav (dir + "/bend-" + (engine == Bend::Engine::classic ? "classic-" : "chords-") + c.name + ".wav", out, rate);
        }

    TuningEstimator e;
    e.prepare (rate);
    std::vector<float> mono (in[0].size());
    for (size_t i = 0; i < mono.size(); ++i)
    {
        float sum = 0.0f;
        for (const auto& c : in) sum += c[i];
        mono[i] = sum / (float) channels;
    }
    e.push (mono.data(), (int) mono.size());
    const auto r = e.result();
    std::printf ("Match: %+.1f cents from A440 (A4 = %.1f Hz), confidence %.2f, %d frames\n", r.cents,
                 440.0 * std::exp2 (r.cents / 1200.0), r.confidence, r.frames);
    return 0;
}
