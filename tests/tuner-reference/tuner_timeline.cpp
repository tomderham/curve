// Runs the Tuner's pitch detection over WAV files and prints what it reads, every 5 ms, for
// evaluate.py to compare with recordings' labels. Run by hand: see evaluate.sh.
//
// Usage: tuner_timeline file.wav [file.wav ...]
// Prints, for each file, a line "# path" and then "time state hz note cents sigma" lines.

#include "../../Source/Plugins/TunerDsp.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{
uint32_t read32 (const unsigned char* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t read16 (const unsigned char* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

/** PCM (16, 24 or 32-bit) or 32-bit float, any channels, mixed to mono. */
bool readWav (const char* path, std::vector<float>& out, double& rate)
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
            out.assign (frames, 0.0f);
            for (size_t f = 0; f < frames; ++f)
            {
                double sum = 0.0;
                for (int c = 0; c < channels; ++c)
                {
                    const auto* s = body + (f * (size_t) channels + (size_t) c) * (size_t) bytes;
                    double v = 0.0;
                    if (format == 3 && bits == 32)      { float x; std::memcpy (&x, s, 4); v = x; }
                    else if (bits == 16)                v = (int16_t) read16 (s) / 32768.0;
                    else if (bits == 24)                v = (double) ((int32_t) (((uint32_t) s[0] << 8) | ((uint32_t) s[1] << 16) | ((uint32_t) s[2] << 24)) >> 8) / 8388608.0;
                    else if (bits == 32)                v = (int32_t) read32 (s) / 2147483648.0;
                    sum += v;
                }
                out[f] = (float) (sum / channels);
            }
            return true;
        }
        pos += 8 + size + (size & 1);
    }
    return false;
}
}

int main (int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
    {
        std::vector<float> audio;
        double rate = 0.0;
        if (! readWav (argv[i], audio, rate))
        {
            std::fprintf (stderr, "Can't read %s\n", argv[i]);
            continue;
        }

        TunerDsp::Tuner tuner;
        tuner.prepare (rate);
        std::printf ("# %s\n", argv[i]);

        const int chunk = (int) std::lround (rate * 0.005);
        for (size_t start = 0; start < audio.size(); start += (size_t) chunk)
        {
            const int n = (int) std::min ((size_t) chunk, audio.size() - start);
            tuner.process (audio.data() + start, n);
            const auto& r = tuner.getReading();
            std::printf ("%.3f %d %.4f %d %.3f %.3f\n", (double) (start + (size_t) n) / rate, (int) r.state, r.hz, r.note, r.cents, r.sigmaCents);
        }
    }
    return 0;
}
