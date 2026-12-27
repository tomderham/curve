/*  The NAM Capture's test sound: its parts, and what's told from an answer to it. Then writes it, and what a simple
    overdrive makes of it, for run.sh to train on.

    make_sounds playing.wav folder      playing.wav: the recorded clips, 16-bit mono with a plain 44-byte header or longer
*/

#include "../../Source/Plugins/NamCaptureSignal.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace Signal = NamCaptureSignal;
static int failures = 0;
static void check (const char* what, bool ok, double value = 0.0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "  ok  " : "FAILED", what, value);
    failures += ok ? 0 : 1;
}

static std::vector<float> readWav (const char* path)
{
    std::vector<float> samples;
    if (FILE* f = std::fopen (path, "rb"))
    {
        char id[4];
        std::uint32_t size = 0;
        std::fseek (f, 12, SEEK_SET);
        while (std::fread (id, 1, 4, f) == 4 && std::fread (&size, 4, 1, f) == 1)
        {
            if (std::memcmp (id, "data", 4) == 0)
            {
                std::vector<std::int16_t> pcm (size / 2);
                samples.resize (std::fread (pcm.data(), 2, pcm.size(), f));
                for (size_t i = 0; i < samples.size(); ++i)
                    samples[i] = (float) pcm[i] / 32768.0f;
                break;
            }
            std::fseek (f, (long) (size + size % 2), SEEK_CUR);
        }
        std::fclose (f);
    }
    return samples;
}

static void writeWav (const std::string& path, const std::vector<float>& x)
{
    const std::uint32_t data = (std::uint32_t) x.size() * 4, riff = data + 36, sixteen = 16, rate = Signal::sampleRate, bytes = rate * 4;
    const std::uint16_t isFloat = 3, one = 1, four = 4, bits = 32;
    FILE* f = std::fopen (path.c_str(), "wb");
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&sixteen, 4, 1, f);
    std::fwrite (&isFloat, 2, 1, f); std::fwrite (&one, 2, 1, f); std::fwrite (&rate, 4, 1, f); std::fwrite (&bytes, 4, 1, f);
    std::fwrite (&four, 2, 1, f); std::fwrite (&bits, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&data, 4, 1, f);
    std::fwrite (x.data(), 4, x.size(), f);
    std::fclose (f);
}

int main (int, char** argv)
{
    const auto playing = readWav (argv[1]);
    check ("the recorded clips are all there", (int) playing.size() == Signal::playingLength, (double) playing.size());
    check ("without them there's no sound", Signal::make ({}).empty());
    const auto sound = Signal::make (playing);
    check ("190 s", (int) sound.size() == 190 * 48000);
    if (failures > 0)
        return 1;

    float peak = 0.0f;
    for (float v : sound)
        peak = std::max (peak, std::abs (v));
    check ("it doesn't clip", peak < 1.0f && peak > 0.9f, peak);
    const auto rmsDb = [&] (double from, double to)
    {
        double sum = 0.0;
        for (int i = (int) (from * 48000); i < (int) (to * 48000); ++i)
            sum += (double) sound[(size_t) i] * sound[(size_t) i];
        return 10.0 * std::log10 (sum / ((to - from) * 48000) + 1.0e-20);
    };
    check ("picked strings, louder and softer (dB)", std::abs (rmsDb (15.5, 21.5) + 11.8) < 0.5 && std::abs (rmsDb (21.5, 27.5) + 16.3) < 0.5, rmsDb (15.5, 21.5));
    check ("silent after the clips it's checked with", rmsDb (4.71, 6.33) < -150.0 && rmsDb (7.85, 10.4) < -150.0);
    bool same = true;
    for (int i = 0; i < Signal::repeatLength; ++i)
        same = same && std::equal_to<float>() (sound[(size_t) (Signal::repeatsAt[0] + i)], sound[(size_t) (Signal::repeatsAt[1] + i)]);
    check ("the same clip twice", same);

    // An overdrive with a low-pass after it, late by some samples
    const auto drive = [&] (int late, double tremolo, float echo)
    {
        std::vector<float> y (sound.size());
        float held = 0.0f;
        for (size_t i = (size_t) std::max (0, late); i < y.size() && (int) i - late < (int) sound.size(); ++i)
        {
            held += 0.5f * (std::tanh (5.0f * sound[(size_t) ((int) i - late)]) - held);
            y[i] = held * (float) (1.0 - tremolo * (0.5 + 0.5 * std::sin (2.0 * M_PI * 5.0 * (double) i / 48000)));
            if (i >= 12000)
                y[i] += echo * y[i - 12000];
        }
        return y;
    };
    const auto plain = drive (0, 0.0, 0.0f);
    auto f = Signal::examine (plain);
    check ("an overdrive: nothing to say against it", ! f.silent && ! f.broken && ! f.changesOverTime() && ! f.ringsOn(), f.changeDb);
    check ("on time, less one sample to be safe", f.delay == -1, f.delay);
    for (int late : { 700, 24000 })
        check ("late: found", Signal::examine (drive (late, 0.0, 0.0f)).delay == late - 1, late);
    check ("early, as a linear-phase filter is once its latency is taken off", Signal::examine (drive (-5, 0.0, 0.0f)).delay == -6);
    check ("a tremolo changes over time", Signal::examine (drive (0, 0.6, 0.0f)).changesOverTime());
    f = Signal::examine (drive (0, 0.0, 0.3f));
    check ("an echo rings on, and doesn't change", f.ringsOn() && ! f.changesOverTime(), f.tailDb);
    auto hissing = plain;
    Signal::Random random;
    for (auto& v : hissing)
        v += (float) (0.001 * random.normal());
    f = Signal::examine (hissing);
    check ("hiss isn't taken for ringing on, or for the click", ! f.ringsOn() && std::abs (f.delay + 1) <= 2, f.tailDb);
    check ("silence", Signal::examine (std::vector<float> (sound.size())).silent);
    auto broken = plain;
    broken[5] = NAN;
    check ("not a number", Signal::examine (broken).broken);

    const std::string folder = argv[2];
    writeWav (folder + "/input.wav", sound);
    writeWav (folder + "/target.wav", plain);
    writeWav (folder + "/silent.wav", std::vector<float> (sound.size()));
    writeWav (folder + "/short.wav", std::vector<float> (48000));
    return failures == 0 ? 0 : 1;
}
