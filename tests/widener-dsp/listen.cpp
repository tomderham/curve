// Renders a WAV file through the Widener, for listening. Spread (the default): several Amounts, and each side
// alone (as one speaker of a pair would play it). Double ("guitar" or "vocal", its Source): loose, medium and
// tight (Tightness 0, 50 and 100%), in both layouts; at medium, the mono sum, Complementary, and for guitar the
// double's attacks not turned down; and a fixed 15 ms copy to compare. A stereo file is summed to
// mono first. The mono sum of every render is the (mono) input. Writes 32-bit float WAVs.
//
// Build: clang++ -std=c++17 -O2 tests/widener-dsp/listen.cpp -o listen
// Usage: listen input.wav output-folder [spread | guitar | vocal | micro]

#include "../../Source/Plugins/WidenerDsp.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace WidenerDsp;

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

Channels doubled (const Channels& in, double rate, const DoubleControls& c)
{
    Double d;
    d.setControls (c);
    d.prepare (rate);
    Channels out { in[0], in.size() > 1 ? in[1] : in[0] };
    for (size_t at = 0; at < out[0].size(); at += 256)
        d.process (out[0].data() + at, out[1].data() + at, in.size() == 1, (int) std::min<size_t> (256, out[0].size() - at));
    // Studio holds everything back by its latency, which the host makes up for: take it off again here.
    const auto latency = (size_t) d.latencySamples();
    for (auto& channel : out)
    {
        channel.erase (channel.begin(), channel.begin() + (std::ptrdiff_t) latency);
        channel.resize (channel.size() + latency, 0.0f);
    }
    return out;
}

Channels microPitch (const Channels& in, double rate, const MicroPitchControls& c)
{
    MicroPitch m;
    m.setControls (c);
    m.prepare (rate);
    Channels out { in[0], in.size() > 1 ? in[1] : in[0] };
    for (size_t at = 0; at < out[0].size(); at += 256)
        m.process (out[0].data() + at, out[1].data() + at, in.size() == 1, (int) std::min<size_t> (256, out[0].size() - at));
    return out;
}

/** The old way, for comparison: the dry sound on the left, a copy 15 ms later on the right. */
Channels fixedCopy (const Channels& in, double rate)
{
    const auto lag = (size_t) (0.015 * rate);
    Channels out { in[0], std::vector<float> (in[0].size(), 0.0f) };
    for (size_t i = lag; i < in[0].size(); ++i) out[1][i] = in[0][i - lag];
    return out;
}

Channels monoSum (const Channels& s)
{
    std::vector<float> m (s[0].size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (s[0][i] + s[1][i]);
    return { m, m };
}

Channels spread (const Channels& in, double rate, const SpreadControls& c)
{
    Spread s;
    s.setControls (c);
    s.prepare (rate);
    Channels out { in[0], in.size() > 1 ? in[1] : in[0] };
    for (size_t at = 0; at < out[0].size(); at += 256)
        s.process (out[0].data() + at, out[1].data() + at, in.size() == 1, (int) std::min<size_t> (256, out[0].size() - at));
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "usage: listen input.wav output-folder [spread | guitar | vocal | micro]\n");
        return 1;
    }
    Channels in;
    double rate = 0.0;
    if (! readWav (argv[1], in, rate))
    {
        std::fprintf (stderr, "can't read %s\n", argv[1]);
        return 1;
    }
    const std::string folder = argv[2];
    // Spread is for making stereo from a mono sound, so a stereo file is summed to mono first.
    if (in.size() == 2)
    {
        for (size_t i = 0; i < in[0].size(); ++i)
            in[0][i] = 0.5f * (in[0][i] + in[1][i]);
        in.resize (1);
        std::printf ("stereo input: summed to mono\n");
    }

    writeWav (folder + "/dry.wav", { in[0], in.size() > 1 ? in[1] : in[0] }, rate);

    const std::string model = argc > 3 ? argv[3] : "spread";
    if (model == "guitar" || model == "vocal")
    {
        const auto copy = fixedCopy (in, rate);
        writeWav (folder + "/compare-fixed-15ms-copy.wav", copy, rate);
        writeWav (folder + "/compare-fixed-15ms-copy-mono-sum.wav", monoSum (copy), rate);
        for (double tightness : { 0.0, 0.5, 1.0 })
            for (auto layout : { Layout::side, Layout::center })
            {
                DoubleControls c;
                c.source = model == "vocal" ? Source::vocal : Source::guitar;
                c.tightness = tightness;
                c.layout = layout;
                const auto out = doubled (in, rate, c);
                const std::string name = std::string ("/double-") + (layout == Layout::side ? "side-" : "center-")
                                       + (tightness == 0.0 ? "loose" : tightness == 0.5 ? "medium" : "tight");
                writeWav (folder + name + ".wav", out, rate);
                if (tightness == 0.5)
                {
                    writeWav (folder + name + "-mono-sum.wav", monoSum (out), rate);
                    c.monoFold = 1.0;
                    writeWav (folder + name + "-complementary.wav", doubled (in, rate, c), rate);
                    c.monoFold = 0.0;
                    if (layout == Layout::side)
                    {
                        c.quality = Quality::studio;
                        const auto studio = doubled (in, rate, c);
                        writeWav (folder + name + "-studio.wav", studio, rate);
                        writeWav (folder + name + "-studio-mono-sum.wav", monoSum (studio), rate);
                        c.tightness = 0.0;
                        writeWav (folder + "/double-side-loose-studio.wav", doubled (in, rate, c), rate);
                        c.tightness = 0.5;
                        c.quality = Quality::live;
                    }
                    if (model == "guitar")
                    {
                        c.monoFold = 0.0;
                        c.attackDuckScale = 0.0;
                        writeWav (folder + name + "-no-attack-duck.wav", doubled (in, rate, c), rate);
                    }
                }
            }
        return 0;
    }
    if (model == "micro")
    {
        for (double detune : { 5.0, 9.0, 15.0 })
        {
            MicroPitchControls c;
            c.detuneCents = detune;
            const auto out = microPitch (in, rate, c);
            char name[64];
            std::snprintf (name, sizeof name, "/micro-pitch-%02.0f-cents.wav", detune);
            writeWav (folder + name, out, rate);
            if (detune == 9.0)
            {
                writeWav (folder + "/micro-pitch-09-cents-mono-sum.wav", monoSum (out), rate);
                c.bassMonoHz = 150.0;
                writeWav (folder + "/micro-pitch-09-cents-bass-mono-150.wav", microPitch (in, rate, c), rate);
            }
        }
        return 0;
    }
    for (double amount : { 0.4, 0.7, 1.0 })
    {
        SpreadControls c;
        c.amount = amount;
        const auto out = spread (in, rate, c);
        char name[64];
        std::snprintf (name, sizeof name, "/spread-%03.0f.wav", amount * 100.0);
        writeWav (folder + name, out, rate);
        std::snprintf (name, sizeof name, "/spread-%03.0f-left-only.wav", amount * 100.0);
        writeWav (folder + name, { out[0], out[0] }, rate);
        std::snprintf (name, sizeof name, "/spread-%03.0f-right-only.wav", amount * 100.0);
        writeWav (folder + name, { out[1], out[1] }, rate);
    }
    return 0;
}
