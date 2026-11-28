/*  JUCE's BufferingAudioSource, as the Player reads backing tracks through it (with Curve's fork):
    what it plays is what the source has, sample for sample, and the audio thread doesn't wait for
    the source, which may be reading from disk and decoding, slowly.
*/

#include <JuceHeader.h>
#include <atomic>
#include <cstdio>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

// Each sample is its position, on both channels, scaled to stay within float's exact integers;
// optionally slow, as a disk read can be
struct RampSource final : public juce::PositionableAudioSource
{
    std::atomic<juce::int64> position { 0 };
    std::atomic<int> delayMs { 0 };
    juce::int64 length = 48000 * 20;

    void prepareToPlay (int, double) override {}
    void releaseResources() override {}

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        if (const auto delay = delayMs.load(); delay > 0)
            juce::Thread::sleep (delay);

        for (int i = 0; i < info.numSamples; ++i)
        {
            const auto value = (float) (position.load() + i) / 1048576.0f;

            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->setSample (ch, info.startSample + i, value);
        }

        position += info.numSamples;
    }

    void setNextReadPosition (juce::int64 p) override    { position = p; }
    juce::int64 getNextReadPosition() const override     { return position; }
    juce::int64 getTotalLength() const override          { return length; }
    bool isLooping() const override                      { return false; }
};

int main()
{
    juce::MessageManager::getInstance();

    constexpr int blockSize = 512;
    juce::TimeSliceThread thread ("reader");
    thread.startThread();

    {
        RampSource ramp;
        juce::BufferingAudioSource buffered (&ramp, thread, false, 48000, 2, true);
        buffered.prepareToPlay (blockSize, 48000.0);

        juce::AudioBuffer<float> block (2, blockSize);
        bool exact = true;

        for (int b = 0; b < 400 && exact; ++b)
        {
            // Waits for the read-ahead, so this checks the samples rather than the timing
            buffered.waitForNextAudioBlockReady (juce::AudioSourceChannelInfo (block), 1000);
            const auto start = buffered.getNextReadPosition();
            buffered.getNextAudioBlock (juce::AudioSourceChannelInfo (block));

            for (int i = 0; i < blockSize && exact; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    exact = exact && block.getSample (ch, i) == (float) (start + i) / 1048576.0f;
        }

        check ("what it plays is the source's, sample for sample, on both channels", exact);

        // Moving: from there, as soon as it has read it
        buffered.setNextReadPosition (300000);
        buffered.waitForNextAudioBlockReady (juce::AudioSourceChannelInfo (block), 1000);
        buffered.getNextAudioBlock (juce::AudioSourceChannelInfo (block));
        check ("after moving, from where it moved to", block.getSample (0, 0) == 300000.0f / 1048576.0f
                                                         && block.getSample (1, blockSize - 1) == (300000.0f + blockSize - 1) / 1048576.0f);
        buffered.releaseResources();
    }

    {
        // Each read of the source takes 50 ms. The audio thread, asking for a block every few
        // milliseconds, gets silence when it has run out, but never waits for a read
        RampSource ramp;
        juce::BufferingAudioSource buffered (&ramp, thread, false, 48000, 2, true);
        buffered.prepareToPlay (blockSize, 48000.0);
        ramp.delayMs = 50;

        juce::AudioBuffer<float> block (2, blockSize);
        double longest = 0.0;

        for (int b = 0; b < 300; ++b)
        {
            const auto before = juce::Time::getMillisecondCounterHiRes();
            buffered.getNextAudioBlock (juce::AudioSourceChannelInfo (block));
            longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - before);
            juce::Thread::sleep (2);
        }

        std::printf ("        (the longest block took %.2f ms)\n", longest);
        check ("the audio thread never waits for a slow read", longest < 35.0); // well under the 50 ms read, with room for a busy machine

        ramp.delayMs = 0;
        buffered.releaseResources();
    }

    thread.stopThread (2000);
    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d buffered reading checks failed\n", failures);
        return 1;
    }

    std::printf ("All buffered reading tests passed\n");
    return 0;
}
