/*  NamModel, the NAM Loader's engine: Curve's ConvNet plays what the core's does, by itself and
    inside a container; its resampling is AudioDSPTools' to the bit; and no kind of model allocates
    while it plays.
*/

#include "NamModel.h"
#include "NamRealTime.h"

#include "NAM/get_dsp.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <pthread.h>
#include <random>
#include <sanitizer/allocator_interface.h>

namespace dsp { constexpr int DEFAULT_BLOCK_SIZE = 512; }
#include "dsp/ResamplingContainer/ResamplingContainer.h"

static int failures = 0;

static void check (const std::string& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.c_str());
    failures += ok ? 0 : 1;
}

static std::atomic<bool> watching { false };
static std::atomic<int> allocations { 0 };
static void onMalloc (const volatile void*, size_t)   { if (watching) ++allocations; }
static void onFree (const volatile void*)             { if (watching) ++allocations; }

using Signal = std::vector<std::vector<double>>;
static constexpr int length = 20000;

static std::vector<double> makeInput()
{
    std::vector<double> x (length);
    std::mt19937 random (3);
    std::uniform_real_distribution<double> noise (-0.3, 0.3);
    for (int i = 0; i < length; ++i)
        x[(size_t) i] = 0.4 * std::sin (i * 0.031) + noise (random);
    return x;
}

// In blocks of changing sizes, up to most
static Signal play (int outputs, int most, const std::function<void (double*, double**, int)>& process)
{
    static const auto input = makeInput();
    Signal out ((size_t) outputs, std::vector<double> (length));
    const int sizes[] = { most, 1, most / 2, 37, most, most - 1 };

    for (int at = 0, i = 0; at < length; ++i)
    {
        const int n = std::min ({ length - at, most, sizes[i % 6] });
        double* outs[2] = { out[0].data() + at, out[(size_t) outputs - 1].data() + at };
        process (const_cast<double*> (input.data()) + at, outs, n);
        at += n;
    }
    return out;
}

static double difference (const Signal& a, const Signal& b)
{
    double most = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t c = 0; c < std::min (a.size(), b.size()); ++c)
        for (size_t i = 0; i < a[c].size(); ++i)
            most = std::max (most, std::abs (a[c][i] - b[c][i]));
    return most;
}

static double peak (const Signal& a)   { return difference (a, Signal (a.size(), std::vector<double> (length))); }

static nlohmann::json makeConvNet (int channels, std::vector<int> dilations, bool batchnorm, const char* activation, int outputs, int groups = 1)
{
    std::mt19937 random (channels + outputs);
    std::uniform_real_distribution<float> value (-0.5f, 0.5f);
    std::vector<float> weights;
    const auto add = [&] (int n) { for (int i = 0; i < n; ++i) weights.push_back (value (random)); };

    for (size_t b = 0; b < dilations.size(); ++b)
    {
        add (2 * (b == 0 ? 1 : channels) * channels / (b == 0 ? 1 : groups));
        if (! batchnorm)
            add (channels);
        else
        {
            add (channels);                                                          // mean
            for (int i = 0; i < channels; ++i) weights.push_back (1.0f + value (random));   // variance
            add (2 * channels);                                                      // weight, bias
            weights.push_back (1e-5f);
        }
    }
    add (channels * outputs + outputs);

    return { { "version", "0.5.4" }, { "architecture", "ConvNet" }, { "sample_rate", 48000.0 }, { "weights", weights },
             { "config", { { "channels", channels }, { "dilations", dilations }, { "batchnorm", batchnorm }, { "activation", activation },
                           { "groups", groups }, { "out_channels", outputs } } } };
}

int main (int argc, char** argv)
{
    if (argc < 3)
        return 1;

    __sanitizer_install_malloc_and_free_hooks (onMalloc, onFree);
    watching = true;
    {
        void* volatile something = std::malloc (1000);   // volatile, or the compiler leaves it out
        std::free (something);
    }
    watching = false;
    check ("allocations are counted", allocations == 2);
    const std::filesystem::path models = argv[1], folder = argv[2];
    const auto write = [&] (const std::string& name, const nlohmann::json& json)
    {
        std::ofstream (folder / name) << json;
        return folder / name;
    };
    const auto load = [] (const std::filesystem::path& file, double rate, int block)
    {
        std::string error;
        auto model = NamDsp::Model::load (file.string(), rate, block, 1.0, error);
        if (model == nullptr)
            check ("loads " + file.filename().string() + ": " + error, false);
        return model;
    };
    const auto playModel = [] (NamDsp::Model& model, int most)
    {
        return play (model.info().outputs, most, [&] (double* in, double** out, int n) { model.process (in, out, n); });
    };

    const std::pair<const char*, nlohmann::json> convNets[] = {
        { "ConvNet, 4 channels", makeConvNet (4, { 1, 2, 4, 8 }, false, "Tanh", 1) },
        { "ConvNet, batchnorm", makeConvNet (8, { 1, 2, 4, 8, 16, 32 }, true, "Tanh", 1) },
        { "ConvNet, two outputs", makeConvNet (12, { 1, 3, 9 }, false, "ReLU", 2) }
    };

    for (const auto& [name, json] : convNets)
    {
        const auto file = write ("convnet.nam", json);
        auto core = nam::get_dsp (file);
        core->Reset (48000.0, 256);
        allocations = 0;
        const auto expected = play (core->NumOutputChannels(), 256, [&] (double* in, double** out, int n)
        {
            double* ins[1] = { in };
            watching = true;
            core->process (ins, out, n);
            watching = false;
        });
        std::printf ("       (the core's: %d allocations and frees)\n", allocations.load());

        if (auto model = load (file, 48000.0, 256))
        {
            const auto got = playModel (*model, 256);
            const auto d = difference (got, expected);
            std::printf ("       (peak %.3f, furthest apart %.2g)\n", peak (expected), d);
            check (std::string (name) + ": plays what the core's does", peak (expected) > 0.01 && d < 1e-5 * std::max (1.0, peak (expected)));
            check ("and is still called ConvNet", model->info().architecture == "ConvNet");
        }
    }

    {
        const auto& inner = convNets[1].second;
        const auto alone = write ("alone.nam", inner);
        const auto container = write ("container.nam", { { "version", "0.7.0" }, { "architecture", "SlimmableContainer" }, { "sample_rate", 48000.0 },
                                                         { "weights", nlohmann::json::array() },
                                                         { "config", { { "submodels", { { { "max_value", 1.0 }, { "model", inner } } } } } } });
        auto a = load (alone, 48000.0, 128), b = load (container, 48000.0, 128);
        if (a != nullptr && b != nullptr)
            check ("a ConvNet in a container plays the same", difference (playModel (*a, 128), playModel (*b, 128)) == 0.0);
    }

    // Against AudioDSPTools' container
    for (const double host : { 44100.0, 88200.0, 96000.0, 192000.0 })
        for (const int most : { 64, 441, 1024 })
        {
            const auto file = models / "lstm.nam";
            auto core = nam::get_dsp (file);
            const int modelFrames = (int) std::ceil (most * 48000.0 / host) + 1;
            core->Reset (48000.0, modelFrames);
            dsp::ResamplingContainer<double, 1, 12, 1> container (48000.0);
            container.Reset (host, most);
            const auto expected = play (1, most, [&] (double* in, double** out, int n)
            {
                double* ins[1] = { in };
                container.ProcessBlock (ins, out, n, [&] (double** i, double** o, int f) { core->process (i, o, f); });
            });

            if (auto model = load (file, host, most))
                check ("resampled from " + std::to_string ((int) host) + " Hz in blocks of " + std::to_string (most) + ", as AudioDSPTools does",
                       model->latency() == container.GetLatency() && difference (playModel (*model, most), expected) == 0.0);
        }

    // Every kind of model, at its own rate and resampled
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator (models))
        if (entry.path().extension() == ".nam")
            files.push_back (entry.path());
    std::sort (files.begin(), files.end());
    for (const auto& [name, json] : convNets)
        files.push_back (write (std::string (name) + ".nam", json));
    for (const int taps : { 64, 8192 })
        files.push_back (write ("Linear " + std::to_string (taps) + ".nam",
                                { { "version", "0.5.4" }, { "architecture", "Linear" }, { "sample_rate", 48000.0 },
                                  { "weights", std::vector<float> ((size_t) taps, 0.001f) }, { "config", { { "receptive_field", taps }, { "bias", false } } } }));

    for (const auto& file : files)
        for (const double host : { 48000.0, 44100.0, 96000.0 })
        {
            std::string error;
            auto model = NamDsp::Model::load (file.string(), host, 256, 1.0, error);
            const auto name = file.stem().string() + " at " + std::to_string ((int) host) + " Hz";
            if (model == nullptr)
            {
                if (host == 48000.0)
                    std::printf ("       (%s isn't played: %s)\n", name.c_str(), error.c_str());
                continue;
            }
            allocations = 0;
            const auto out = play (model->info().outputs, 256, [&] (double* in, double** o, int n)
            {
                watching = true;
                model->process (in, o, n);
                watching = false;
            });
            if (allocations > 0)
                std::printf ("       (%d)\n", allocations.load());
            check (name + ": allocates nothing as it plays", allocations == 0 && std::isfinite (peak (out)));
        }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
