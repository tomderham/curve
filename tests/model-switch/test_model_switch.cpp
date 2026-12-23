// Checks ModelSwitch: a model switched to dips down on the old one, starts afresh, and comes up again, without a
// jump, whatever the block size; at once while nothing's heard; and nothing touched with no switch.
// Build and run: tests/model-switch/run.sh

#include <JuceHeader.h>
#include "../../Source/Plugins/ModelSwitch.h"
#include <cstdio>

static int failures = 0;

static void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

int main()
{
    for (int blockSize : { 1, 7, 64, 512, 4096 })
    {
        ModelSwitch s;
        s.prepare (48000.0);
        int running = 0, chosen = 0, changes = 0, played = 0;
        std::vector<float> out;

        const auto block = [&] (bool atOnce)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            int next = 0;
            s.process (buffer, 2, atOnce, [&] { return chosen != running; }, [&] { running = chosen; ++changes; },
                       [&] (juce::AudioBuffer<float>& part, int start)
            {
                if (start != next)
                    check ("parts in order", false);
                next = start + part.getNumSamples();
                played += part.getNumSamples();
                for (int ch = 0; ch < 2; ++ch)
                    juce::FloatVectorOperations::fill (part.getWritePointer (ch), running == 0 ? 1.0f : -1.0f, part.getNumSamples());
            });
            out.insert (out.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + blockSize);
        };

        block (false);
        const bool untouched = out.back() == 1.0f && changes == 0;
        chosen = 1;
        while (out.size() < 4096 + 1000)
            block (false);

        float step = 0.0f;
        size_t dipped = 0;
        for (size_t i = 1; i < out.size(); ++i)
        {
            step = std::max (step, std::abs (out[i] - out[i - 1]));
            dipped += std::abs (out[i]) < 0.999f ? 1 : 0;
        }

        std::printf ("Blocks of %d\n", blockSize);
        check ("no switch: untouched", untouched);
        check ("switched once, to the new one", changes == 1 && running == 1 && out.back() == -1.0f);
        check ("no jump", step < 0.01f);
        check ("a dip of about 10 ms", dipped > 440 && dipped < 500);
        check ("every sample played once", played == (int) out.size());

        chosen = 0;
        block (true);
        check ("at once when it isn't heard", running == 0 && out.back() == 1.0f);
    }

    std::printf ("%s\n", failures == 0 ? "All model switch tests passed" : "Some model switch tests FAILED");
    return failures == 0 ? 0 : 1;
}
