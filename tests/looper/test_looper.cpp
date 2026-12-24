/*  The Looper, pressed as a footswitch would press it: its count-in clicks a bar of the preset's
    time signature at its tempo and then records; synced to the tempo, a loop is rounded to whole
    bars of the time signature; and a loop plays back what was recorded, overdubs onto it, and
    undoes and clears.

    Built against Curve's own LooperNode.cpp (see run.sh). Presses reach the audio thread through
    the message thread, as in Curve, so the test runs a message loop between blocks.
*/

#include "../../Source/Plugins/HostTransport.h"
#include "../../Source/Plugins/LooperNode.h"
#include <cmath>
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
        // Stop at 1.6 bars closes the loop as the main button does: it records on to the end of the
        // second bar and plays
        Rig rig (120.0, { 3, 4 });
        rig.looper.setSyncedToTempo (true);
        rig.press (rig.looper.getLoopParameter());
        rig.process (115200, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });
        rig.press (rig.looper.getStopParameter());
        const bool recordsOn = rig.looper.getState() == State::recording;
        rig.process (28800 + 2 * blockSize, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });

        check ("3/4: Stop at 1.6 bars records on to the end of the second bar", recordsOn);
        check ("and plays the two bars", rig.looper.getLoopLength() == 144000 && rig.looper.getBars() == 2
                                            && rig.looper.getState() == State::playing);
    }

    {
        // Play Once at 1.6 bars closes it as Stop used to: what was recorded, not whole bars
        Rig rig (120.0, { 3, 4 });
        rig.looper.setSyncedToTempo (true);
        rig.press (rig.looper.getLoopParameter());
        rig.process (115200, [] (int i) { return 0.25f * std::sin ((float) i * 0.01f); });
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (blockSize * 2);

        check ("3/4: Play Once at 1.6 bars, the loop is what was recorded",
               rig.looper.getState() == State::playing && rig.looper.isPlayingOnce()
                   && std::abs (rig.looper.getLoopLength() - 115200) <= blockSize);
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

//==============================================================================
// A loop of a rising ramp, a second long, so where it plays from can be read off what comes out
static float ramp (int i)   { return 0.1f + 0.8f * (float) (i % 48000) / 48000.0f; }

static void recordRamp (Rig& rig)
{
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int i) { return ramp (i); });
    rig.press (rig.looper.getStopParameter());
    rig.silence (blockSize);
}

static int lastSounding (const std::vector<float>& x)
{
    for (int i = (int) x.size() - 1; i >= 0; --i)
        if (std::abs (x[(size_t) i]) > 1.0e-6f)
            return i;

    return -1;
}

static void testStopWhileRecording()
{
    Rig rig (120.0);
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.2f; });
    rig.press (rig.looper.getStopParameter());
    rig.out.clear();
    rig.silence (24000);

    check ("Stop while recording closes the loop and plays it",
           rig.looper.getState() == State::playing && std::abs (rig.out[12000] - 0.2f) < 0.01f
               && std::abs (rig.looper.getLoopLength() - 48000) <= blockSize);

    rig.press (rig.looper.getStopParameter());
    rig.silence (blockSize * 2);
    check ("and pressed again, it stops", rig.looper.getState() == State::stopped);
}

static void testPlayOnce()
{
    {
        Rig rig (120.0);
        recordRamp (rig);
        rig.press (rig.looper.getStopParameter());
        rig.silence (blockSize * 2);

        rig.out.clear();
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (48000 + 9600);
        const auto end = lastSounding (rig.out);
        const auto length = rig.looper.getLoopLength();

        check ("Play Once from stopped plays from the start", std::abs (rig.out[2400] - ramp (2400)) < 0.01f);
        check ("once round, then stops", rig.looper.getState() == State::stopped && ! rig.looper.isPlayingOnce()
                                             && std::abs (end - length) <= blockSize);

        // Its last few milliseconds fade out, so it doesn't stop on a click
        float tail = 0.0f;

        for (int i = end - 20; i <= end; ++i)
            tail = std::max (tail, std::abs (rig.out[(size_t) i]));

        check ("and ends without a click", tail < 0.05f);
    }

    {
        // Pressed again as it plays: from the start again
        Rig rig (120.0);
        recordRamp (rig);
        rig.press (rig.looper.getStopParameter());
        rig.silence (blockSize * 2);
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (30000);
        rig.out.clear();
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (4800);

        check ("Play Once as it plays once starts it over", std::abs (rig.out[2400] - ramp (2400 - (int) (0.003 * rate))) < 0.03f);

        // A jump from three quarters of the ramp to its start, faded down and up: nothing as big
        float biggestStep = 0.0f;

        for (size_t i = 1; i < 2400; ++i)
            biggestStep = std::max (biggestStep, std::abs (rig.out[i] - rig.out[i - 1]));

        check ("without a click", biggestStep < 0.01f);
    }

    {
        // Looping, it plays once from the start too
        Rig rig (120.0);
        rig.press (rig.looper.getLoopParameter());
        rig.process (48000, [] (int i) { return ramp (i); });
        rig.press (rig.looper.getLoopParameter());
        rig.silence (20000);
        rig.out.clear();
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (48000 + 9600);

        check ("Play Once as it loops: once from the start, then stops",
               rig.looper.getState() == State::stopped && std::abs (lastSounding (rig.out) - 48000) <= 2 * blockSize);
    }

    {
        // Reversed, once from the end back to the start
        Rig rig (120.0);
        recordRamp (rig);
        rig.press (rig.looper.getStopParameter());
        rig.silence (blockSize * 2);
        rig.looper.getReverseParameter().set (1.0f);
        rig.out.clear();
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (48000 + 9600);

        check ("reversed, Play Once plays from the end back", rig.out[2400] > 0.85f && rig.out[40000] < rig.out[2400]
                                                                 && rig.looper.getState() == State::stopped);
    }

    {
        // Overdubbing ends it: an overdub loops
        Rig rig (120.0);
        recordRamp (rig);
        rig.press (rig.looper.getPlayOnceParameter());
        rig.silence (blockSize * 2);
        rig.press (rig.looper.getLoopParameter());
        rig.silence (48000 * 2);

        check ("overdubbing as it plays once, it loops", rig.looper.getState() == State::overdubbing && ! rig.looper.isPlayingOnce());
    }
}

// Half Speed on as the first loop is recorded: it records at half speed, as a slowed-down tape
// looper, so it plays as played at half speed, and an octave up at full
static void testHalfSpeedRecording()
{
    const auto tone = [] (int i) { return 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * 200.0f * (float) i / (float) rate); };

    // Zero crossings going up, a second's worth
    const auto pitch = [] (const std::vector<float>& x, size_t from)
    {
        int ups = 0;

        for (size_t i = from + 1; i < from + 48000; ++i)
            ups += x[i - 1] < 0.0f && x[i] >= 0.0f ? 1 : 0;

        return ups;
    };

    Rig rig (120.0);
    rig.looper.getHalfSpeedParameter().set (1.0f);
    rig.press (rig.looper.getLoopParameter());
    rig.process (96000, tone);
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);

    check ("recorded at half speed, two seconds are a loop of one second's samples",
           rig.looper.isRecordedAtHalfSpeed() && std::abs (rig.looper.getLoopLength() - 48000) <= blockSize);

    rig.out.clear();
    rig.silence (96000);
    const auto halfPlayed = pitch (rig.out, 24000);

    rig.looper.getHalfSpeedParameter().set (0.0f);
    rig.out.clear();
    rig.silence (96000);
    const auto fullPlayed = pitch (rig.out, 24000);

    check ("played at half speed, it's at the pitch it was played", std::abs (halfPlayed - 200) <= 2);
    check ("at full speed, an octave up", std::abs (fullPlayed - 400) <= 3);

    // Synced, a bar is half as many of the loop's samples: 1.4 bars of 4/4 at 120 make one bar
    Rig synced (120.0);
    synced.looper.setSyncedToTempo (true);
    synced.looper.getHalfSpeedParameter().set (1.0f);
    synced.press (synced.looper.getLoopParameter());
    synced.process (134400, tone);
    synced.press (synced.looper.getLoopParameter());
    synced.silence (blockSize);

    check ("synced at half speed, it's a bar at the tempo when played at half speed",
           synced.looper.getLoopLength() == 48000 && synced.looper.getBars() == 1);

    // Off as it records, it records at full speed, whatever it's turned to later
    Rig full (120.0);
    full.press (full.looper.getLoopParameter());
    full.process (48000, tone);
    full.looper.getHalfSpeedParameter().set (1.0f);
    full.process (48000, tone);
    full.press (full.looper.getLoopParameter());
    full.silence (blockSize);

    check ("turned on during the take, it records at the speed the take began at",
           ! full.looper.isRecordedAtHalfSpeed() && std::abs (full.looper.getLoopLength() - 96000) <= blockSize);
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

static void testBypass()
{
    Rig rig (120.0);
    auto& bypass = rig.looper.getBypassParam();

    // Bypassed while overdubbing: the overdub is kept, the loop stops, what comes in passes through
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.2f; });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.1f; });

    bypass.setValueNotifyingHost (1.0f);
    rig.silence (blockSize);
    check ("bypassed while overdubbing, it keeps the overdub and stops",
           rig.looper.getState() == State::stopped && rig.looper.getLayers() == 2 && rig.looper.getLoopLength() > 0);

    rig.out.clear();
    rig.process (4800, [] (int) { return 0.3f; });
    check ("bypassed, what comes in passes through alone", std::abs (rig.out[2400] - 0.3f) < 1.0e-6f);

    // Presses while bypassed do nothing, then or once it's on again
    rig.press (rig.looper.getLoopParameter());
    rig.press (rig.looper.getClearParameter());
    rig.silence (blockSize);
    bypass.setValueNotifyingHost (0.0f);
    rig.silence (blockSize * 4);
    check ("presses while bypassed are ignored", rig.looper.getState() == State::stopped && rig.looper.getLoopLength() > 0);

    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);
    rig.out.clear();
    rig.silence (24000);
    check ("on again, it plays the loop it kept", rig.looper.getState() == State::playing && std::abs (rig.out[12000] - 0.3f) < 0.02f);

    // Bypassed while recording: the take is closed, stopped
    rig.press (rig.looper.getClearParameter());
    rig.silence (blockSize);
    rig.press (rig.looper.getLoopParameter());
    rig.process (24000, [] (int) { return 0.2f; });
    bypass.setValueNotifyingHost (1.0f);
    rig.silence (blockSize);
    check ("bypassed while recording, the take is kept, stopped",
           rig.looper.getState() == State::stopped && std::abs (rig.looper.getLoopLength() - 24000) <= blockSize);

    juce::MemoryBlock state;
    rig.looper.getStateInformation (state);
    LooperNode other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    check ("bypass is kept with the rest of its settings", other.isLooperBypassed());
}

// A file of a steady level, at a rate, on one channel or two
static juce::File writeTone (const juce::TemporaryFile& temp, double fileRate, int channels, double seconds, float level)
{
    const auto file = temp.getFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fileRate)
                                                                      .withNumChannels (channels).withBitsPerSample (24));
    juce::AudioBuffer<float> tone (channels, (int) (fileRate * seconds));

    for (int ch = 0; ch < channels; ++ch)
        juce::FloatVectorOperations::fill (tone.getWritePointer (ch), level, tone.getNumSamples());

    writer->writeFromAudioSampleBuffer (tone, 0, tone.getNumSamples());
    return file;
}

static void testLoad()
{
    Rig rig (120.0);

    // A loop saved, cleared, and loaded back is the loop again, stopped, ready to play
    rig.press (rig.looper.getLoopParameter());
    rig.process (48000, [] (int) { return 0.2f; });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);
    const auto length = rig.looper.getLoopLength();

    const juce::TemporaryFile saved (".wav");
    rig.looper.saveLoop (saved.getFile());
    rig.press (rig.looper.getClearParameter());
    rig.silence (blockSize);

    const auto result = rig.looper.loadLoop (saved.getFile());
    rig.silence (blockSize);
    check ("a saved loop loads back, stopped, as long as it was",
           result == LooperNode::LoadResult::loaded && rig.looper.getState() == State::stopped && rig.looper.getLoopLength() == length);

    rig.press (rig.looper.getLoopParameter());
    rig.out.clear();
    rig.silence (24000);
    check ("and plays as it did", std::abs (rig.out[12000] - 0.2f) < 0.01f && rig.looper.getState() == State::playing);

    // Loaded as it plays: in place of the loop, and nothing to undo
    const juce::TemporaryFile other (".wav");
    rig.looper.loadLoop (writeTone (other, 44100.0, 1, 2.0, 0.5f));
    rig.silence (blockSize);
    check ("a file at another rate, mono, is the loop at the Looper's rate",
           rig.looper.getState() == State::stopped && std::abs (rig.looper.getLoopLength() - 96000) <= 2 && ! rig.looper.canUndo());

    rig.press (rig.looper.getLoopParameter());
    rig.out.clear();
    rig.silence (24000);
    check ("on both sides", std::abs (rig.out[12000] - 0.5f) < 0.01f && std::abs (rig.buffer.getSample (1, 100) - 0.5f) < 0.01f);

    const juce::TemporaryFile longer (".wav");
    check ("longer than a loop can be, its start",
           rig.looper.loadLoop (writeTone (longer, 48000.0, 2, LooperNode::maxSeconds + 5.0, 0.1f)) == LooperNode::LoadResult::shortened);
    rig.silence (blockSize);
    check ("as long as a loop can be", rig.looper.getLoopLength() == rig.looper.getMaxLength());

    const juce::TemporaryFile notAudio (".wav");
    notAudio.getFile().replaceWithText ("not audio");
    check ("not audio, it says so and keeps the loop",
           rig.looper.loadLoop (notAudio.getFile()) == LooperNode::LoadResult::unreadable && rig.looper.getLoopLength() == rig.looper.getMaxLength());

    const juce::TemporaryFile slow (".wav");
    check ("nor at a rate no real file has", rig.looper.loadLoop (writeTone (slow, 100.0, 1, 2.0, 0.5f)) == LooperNode::LoadResult::unreadable);

    rig.looper.getBypassParam().setValueNotifyingHost (1.0f);
    check ("not while bypassed", rig.looper.loadLoop (saved.getFile()) == LooperNode::LoadResult::notReady);
}

// Resampled, a click stays where it was, near the start and near the end
static void testLoadInPlace()
{
    for (const auto fileRate : { 44100.0, 96000.0 })
    {
        Rig rig (120.0);
        const juce::TemporaryFile temp (".wav");
        const auto length = (int) fileRate; // a second
        const auto early = (int) (fileRate * 0.1), late = length - (int) (fileRate * 0.0015); // its last 1.5 ms: all lost to the interpolator's delay before

        juce::AudioBuffer<float> clicks (2, length);
        clicks.clear();

        // Round enough to survive resampling, and to find its middle
        for (const auto at : { early, late })
            for (int i = -20; i <= 20; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    clicks.setSample (ch, at + i, 0.4f * (1.0f + std::cos (juce::MathConstants<float>::pi * (float) i / 20.0f)));

        {
            std::unique_ptr<juce::OutputStream> stream (temp.getFile().createOutputStream().release());
            auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fileRate)
                                                                              .withNumChannels (2).withBitsPerSample (24));
            writer->writeFromAudioSampleBuffer (clicks, 0, length);
        }

        rig.looper.loadLoop (temp.getFile());
        rig.silence (blockSize);
        rig.press (rig.looper.getLoopParameter());
        rig.out.clear();
        rig.silence (48000);

        const auto middle = [&] (int from, int to)
        {
            double sum = 0, weighted = 0;

            for (int i = from; i < to; ++i)
            {
                sum += rig.out[(size_t) i];
                weighted += (double) i * rig.out[(size_t) i];
            }

            return sum > 0 ? weighted / sum : -1.0;
        };

        const auto at = middle (4700, 4900);
        std::printf ("        %.0f Hz: a click at 4800 is at %.2f\n", fileRate, at);
        check ("resampled, a click stays where it was", std::abs (at - 4800.0) < 0.5);

        // Under the fade at the loop's end, so quieter, but there
        float peak = 0.0f;
        for (int i = 47880; i < 48000; ++i)
            peak = std::max (peak, std::abs (rig.out[(size_t) i]));
        check ("and one at its very end is still in it", peak > 0.15f);
    }
}

// Loaded twice with the audio stopped, so the second waits, then the device's rate is halved: the
// one waiting is at the old rate, and longer than the loop can now be
static void testLoadThenNewRate()
{
    Rig rig (120.0);
    rig.looper.prepareToPlay (96000.0, blockSize);

    const juce::TemporaryFile temp (".wav");
    writeTone (temp, 96000.0, 2, LooperNode::maxSeconds - 5.0, 0.3f);
    rig.looper.loadLoop (temp.getFile());
    rig.looper.loadLoop (temp.getFile());

    rig.looper.prepareToPlay (rate, blockSize);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    rig.silence (blockSize * 2);
    check ("a loop loaded for the old rate is taken along to the new one, as long in seconds",
           rig.looper.getState() == State::stopped && std::abs (rig.looper.getLoopLength() - (int) (rate * (LooperNode::maxSeconds - 5))) <= 2);

    rig.looper.loadLoop (temp.getFile());
    rig.silence (blockSize);
    check ("loaded again, it's as long as it should be", std::abs (rig.looper.getLoopLength() - (int) (rate * (LooperNode::maxSeconds - 5))) <= 2);
}

// One recorded, then the device's rate changed: it's there, stopped, as long, at its own pitch
static void testRecordThenNewRate()
{
    Rig rig (120.0);
    rig.press (rig.looper.getLoopParameter());
    rig.process (blockSize * 200, [] (int i) { return 0.4f * std::sin (6.2831853f * 480.0f * (float) i / (float) rate); });
    rig.press (rig.looper.getLoopParameter());
    rig.silence (blockSize);
    const auto length = rig.looper.getLoopLength();
    rig.looper.prepareToPlay (2.0 * rate, blockSize);
    check ("a new rate: the loop's kept, stopped", length > 0 && rig.looper.getState() == State::stopped && std::abs (rig.looper.getLoopLength() - 2 * length) <= 2);

    rig.press (rig.looper.getLoopParameter());
    rig.out.clear();
    rig.silence (9600);
    int crossings = 0;

    for (size_t i = 1; i < rig.out.size(); ++i)
        crossings += rig.out[i - 1] < 0.0f && rig.out[i] >= 0.0f ? 1 : 0;

    // 480 Hz, over a tenth of a second at 96 kHz
    check ("and plays at its own pitch", rig.looper.getState() == State::playing && std::abs (crossings - 48) <= 2);

    rig.looper.prepareToPlay (2.0 * rate, blockSize);
    check ("the same rate again: nothing changes", rig.looper.getState() == State::playing);
}

int main()
{
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    testCountIns();
    testSyncedToBars();
    testPlayOverdubUndoClear();
    testHalfSpeedOverdub();
    testStopWhileRecording();
    testPlayOnce();
    testHalfSpeedRecording();
    testState();
    testBypass();
    testLoad();
    testLoadInPlace();
    testLoadThenNewRate();
    testRecordThenNewRate();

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
