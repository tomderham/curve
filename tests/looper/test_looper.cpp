/*  The Looper, pressed as a footswitch would press it: its count-in clicks a bar of the preset's
    time signature at its tempo and then records; synced to the tempo, a loop is rounded to whole
    bars of the time signature; and a loop plays back what was recorded, overdubs onto it, and
    undoes and clears.

    Built against Curve's own LooperNode.cpp (see run.sh). Presses reach the audio thread through
    the message thread, as in Curve, so the test runs a message loop between blocks.
*/

#include "../../Source/Plugins/HostTransport.h"
#include "../../Source/Plugins/LooperNode.h"
#include <cstdio>
#include <vector>

juce::AudioProcessorEditor* LooperNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 480;

using State = LooperNode::State;

//==============================================================================
struct Rig
{
    LooperNode looper;
    HostTransport transport; // only its tempo and time signature: the Looper doesn't need it playing
    juce::AudioBuffer<float> buffer { 2, blockSize };
    juce::MidiBuffer midi;
    std::vector<float> out;

    explicit Rig (double bpm, HostTransport::TimeSignature sig = {})
    {
        transport.setTempo (bpm);
        transport.setTimeSignature (sig);
        looper.setPlayHead (&transport);
        looper.prepareToPlay (rate, blockSize);
    }

    // As a footswitch mapped to it would: the press is taken on the message thread
    void press (InternalParameter& button)
    {
        button.setValueNotifyingHost (1.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }

    // This many samples through it, each input sample from the function, keeping what comes out
    template <typename Input>
    void process (int numSamples, Input input)
    {
        for (int done = 0; done < numSamples; done += blockSize)
        {
            for (int i = 0; i < blockSize; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, input (done + i));

            transport.beginBlock (rate);
            looper.processBlock (buffer, midi);
            transport.endBlock (blockSize);

            for (int i = 0; i < blockSize; ++i)
                out.push_back (buffer.getSample (0, i));

            // Presses waiting for the audio thread to take the last are tried again on a timer
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
    }

    void silence (int numSamples)   { process (numSamples, [] (int) { return 0.0f; }); }

    // Where each click starts in what came out (see the Metronome's test)
    std::vector<int> clicks() const
    {
        std::vector<int> onsets;
        int lastSounding = -100000;

        for (int i = 0; i < (int) out.size(); ++i)
        {
            if (out[(size_t) i] == 0.0f)
                continue;

            if (i - lastSounding > (int) (0.02 * rate))
                onsets.push_back (i - 1);

            lastSounding = i;
        }

        return onsets;
    }
};

static bool evenlySpaced (const std::vector<int>& onsets, int count, int spacing)
{
    if ((int) onsets.size() != count)
        return false;

    for (int k = 1; k < count; ++k)
        if (std::abs (onsets[(size_t) k] - onsets[0] - k * spacing) > 1)
            return false;

    return true;
}

//==============================================================================
static void testCountIn (const char* what, double bpm, HostTransport::TimeSignature sig, int beats, int beatLength)
{
    Rig rig (bpm, sig);
    rig.looper.setStart (LooperNode::Start::countIn);
    rig.press (rig.looper.getLoopParameter());

    const auto bar = beats * beatLength;
    rig.silence (blockSize);
    const bool countingIn = rig.looper.getState() == State::countIn;
    rig.silence (bar - 2 * blockSize);
    const bool stillCountingIn = rig.looper.getState() == State::countIn;
    rig.silence (2 * blockSize);

    const auto onsets = rig.clicks();
    const auto description = juce::String (what);

    check ((description + ": it counts in").toRawUTF8(), countingIn && stillCountingIn);
    check ((description + ": one click a beat for a bar").toRawUTF8(), evenlySpaced (onsets, beats, beatLength));
    check ((description + ": then it records").toRawUTF8(), rig.looper.getState() == State::recording);
}

static void testCountIns()
{
    testCountIn ("4/4 at 120", 120.0, { 4, 4 }, 4, 24000);
    testCountIn ("3/4 at 120", 120.0, { 3, 4 }, 3, 24000);
    testCountIn ("6/8 at 120", 120.0, { 6, 8 }, 6, 12000);
    testCountIn ("5/4 at 150", 150.0, { 5, 4 }, 5, 19200);
}

//==============================================================================
static void testSyncedToBars()
{
    {
        // 3/4 at 120: a bar is 72000 samples. 1.4 bars recorded rounds down to 1
        Rig rig (120.0, { 3, 4 });
        rig.looper.setSyncedToTempo (true);
        rig.press (rig.looper.getLoopParameter());
        rig.process (100800, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });
        rig.press (rig.looper.getLoopParameter());
        rig.silence (blockSize * 2);

        check ("3/4: a loop of 1.4 bars becomes one bar", rig.looper.getLoopLength() == 72000 && rig.looper.getBars() == 1);
        check ("and plays", rig.looper.getState() == State::playing);
    }

    {
        // 1.6 bars rounds up to 2: it records on to the end of the second, then plays
        Rig rig (120.0, { 3, 4 });
        rig.looper.setSyncedToTempo (true);
        rig.press (rig.looper.getLoopParameter());
        rig.process (115200, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });
        rig.press (rig.looper.getLoopParameter());
        const bool recordsOn = rig.looper.getState() == State::recording;
        rig.process (28800 + 2 * blockSize, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });

        check ("3/4: a loop of 1.6 bars records on to the end of the second bar", recordsOn);
        check ("and is two bars long", rig.looper.getLoopLength() == 144000 && rig.looper.getBars() == 2
                                         && rig.looper.getState() == State::playing);
    }

    {
        // Stopped at 1.6 bars, it doesn't record on: what was recorded is the loop, which isn't
        // whole bars, so it doesn't say it is
        Rig rig (120.0, { 3, 4 });
        rig.looper.setSyncedToTempo (true);
        rig.press (rig.looper.getLoopParameter());
        rig.process (115200, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });
        rig.press (rig.looper.getStopParameter());
        rig.silence (blockSize * 2);

        check ("3/4: stopped at 1.6 bars, the loop is what was recorded",
               rig.looper.getState() == State::stopped && std::abs (rig.looper.getLoopLength() - 115200) <= blockSize);
        check ("and isn't said to be whole bars", rig.looper.getBars() == 0);
    }

    {
        Rig rig (120.0);
        rig.press (rig.looper.getLoopParameter());
        rig.process (50000, [] (int) { return 0.1f; });
        rig.press (rig.looper.getLoopParameter());
        rig.silence (blockSize);

        check ("not synced, a loop is as long as was recorded, to the block", std::abs (rig.looper.getLoopLength() - 50400) <= blockSize
                                                                             && rig.looper.getBars() == 0);
    }
}

//==============================================================================
static void testPlayOverdubUndoClear()
{
    Rig rig (120.0);
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.2f; });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);

    // A while into playing: what comes out with nothing coming in is the loop
    rig.out.clear();
    rig.silence (24000);
    const auto middle = rig.out[12000];
    check ("a loop plays back what was recorded", std::abs (middle - 0.2f) < 0.01f);

    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);
    const bool overdubbing = rig.looper.getState() == State::overdubbing;
    rig.process (48000, [] (int) { return 0.1f; });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);

    rig.out.clear();
    rig.silence (24000);
    check ("pressed again, it overdubs", overdubbing);
    check ("and plays both layers", std::abs (rig.out[12000] - 0.3f) < 0.02f && rig.looper.getLayers() == 2);

    rig.press (rig.looper.getUndoParameter());
    rig.silence (blockSize);
    rig.out.clear();
    rig.silence (24000);
    check ("Undo takes the overdub away", std::abs (rig.out[12000] - 0.2f) < 0.01f && rig.looper.canRedo());

    rig.press (rig.looper.getUndoParameter());
    rig.silence (blockSize);
    rig.out.clear();
    rig.silence (24000);
    check ("Redo puts it back", std::abs (rig.out[12000] - 0.3f) < 0.02f);

    rig.press (rig.looper.getStopParameter());
    rig.silence (blockSize);
    rig.out.clear();
    rig.silence (24000);
    check ("Stop stops it", rig.looper.getState() == State::stopped && std::abs (rig.out[12000]) < 1.0e-6f);

    rig.press (rig.looper.getClearParameter());
    rig.silence (blockSize);
    check ("Clear empties it", rig.looper.getState() == State::empty && rig.looper.getLoopLength() == 0);

    rig.out.clear();
    rig.process (4800, [] (int) { return 0.5f; });
    check ("empty, it passes what comes in straight through", std::abs (rig.out[2400] - 0.5f) < 1.0e-6f);
}

// At half speed each sample of the loop is played twice: overdubbed, what came in over both is
// added once, so none is lost with nothing kept of what was there, and none is heard again
static void testHalfSpeedOverdub()
{
    Rig rig (120.0);
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.2f; });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);

    rig.looper.getHalfSpeedParameter().set (1.0f);
    rig.looper.getFeedbackParameter().set (0.0f);

    // Overdubbed for more than once round, which at half speed is two seconds
    rig.press (rig.looper.getLoopParameter());
    rig.out.clear();
    rig.process (96000 + 9600, [] (int i) { return 0.1f + (i % 2 == 0 ? 0.01f : 0.0f); });
    const auto heard = rig.out;
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);

    // What came out while overdubbing, once round: what came in and the loop it was overdubbed onto,
    // not what had just come in again
    bool noEcho = true;

    for (size_t i = 4800; i < 90000; ++i)
        noEcho = noEcho && std::abs (heard[i] - (0.1f + (i % 2 == 0 ? 0.01f : 0.0f)) - 0.2f) < 0.002f;

    rig.out.clear();
    rig.silence (96000);

    float lowest = 1.0f, highest = 0.0f;

    for (size_t i = 0; i < rig.out.size(); ++i)
    {
        lowest = std::min (lowest, rig.out[i]);
        highest = std::max (highest, rig.out[i]);
    }

    check ("half speed, overdubbing doesn't play back what just came in", noEcho);
    check ("half speed, with nothing kept, the overdub replaces the loop, every sample of it",
           lowest > 0.1f && highest < 0.111f);
}

static void testState()
{
    LooperNode a;
    a.setSyncedToTempo (true);
    a.setStart (LooperNode::Start::countIn);
    a.setFadingOnStop (true);
    a.getLevelParameter().set (0.5f);
    a.getReverseParameter().set (1.0f);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    LooperNode b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    check ("its options are saved and restored",
           b.isSyncedToTempo() && b.getStart() == LooperNode::Start::countIn && b.isFadingOnStop()
               && std::abs (b.getLevelParameter().get() - 0.5f) < 1.0e-6f && b.getReverseParameter().isOn());
}

int main()
{
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    testCountIns();
    testSyncedToBars();
    testPlayOverdubUndoClear();
    testHalfSpeedOverdub();
    testState();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d Looper checks failed\n", failures);
        return 1;
    }

    std::printf ("All Looper tests passed\n");
    return 0;
}
