/*  The Tuner's audio: it passes the input through unchanged, mutes it, and plays its reference
    tone at about the level of the playing, never louder than -20 dBFS RMS, and only while
    something shows the tuner. The tone isn't saved with a preset.

    Built against Curve's own TunerNode.cpp (see run.sh). The pitch detection itself is tested in
    tests/tuner-dsp.
*/

#include "../../Source/Plugins/TunerNode.h"
#include <cmath>
#include <cstdio>
#include <vector>

juce::AudioProcessorEditor* TunerNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkRange (const char* what, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%s %-58s %9.2f (expected %.2f to %.2f)\n", ok ? "  ok  " : "FAILED", what, actual, low, high);
    failures += ok ? 0 : 1;
}

static constexpr double rate = 48000.0;
static constexpr int blockSize = 480;

static double toDb (double linear) { return 20.0 * std::log10 (linear + 1.0e-12); }

//==============================================================================
struct Rig
{
    TunerNode tuner;
    juce::AudioBuffer<float> buffer { 1, blockSize };
    juce::MidiBuffer midi;
    double phase = 0.0;

    Rig() { tuner.prepareToPlay (rate, blockSize); }

    struct Result { double rmsDb = -240.0, peakDb = -240.0; bool unchanged = true; };

    /** Seconds of an E2 sine at the given RMS through it; the output's RMS and peak over the last
        second, and whether it came out exactly as it went in. */
    Result play (double seconds, double inputRmsDb)
    {
        const double amplitude = std::pow (10.0, inputRmsDb / 20.0) * std::sqrt (2.0);
        const double step = 2.0 * juce::MathConstants<double>::pi * 82.4069 / rate;
        const int blocks = (int) (seconds * rate / blockSize);
        const int measured = (int) (rate / blockSize);

        Result result;
        double sum = 0.0, peak = 0.0;
        long count = 0;

        for (int b = 0; b < blocks; ++b)
        {
            std::vector<float> in ((size_t) blockSize);
            for (int i = 0; i < blockSize; ++i)
            {
                in[(size_t) i] = (float) (amplitude * std::sin (phase));
                phase += step;
            }
            buffer.copyFrom (0, 0, in.data(), blockSize);
            tuner.processBlock (buffer, midi);

            const auto* out = buffer.getReadPointer (0);
            for (int i = 0; i < blockSize; ++i)
            {
                result.unchanged = result.unchanged && out[i] == in[(size_t) i];
                if (b >= blocks - measured)
                {
                    sum += (double) out[i] * out[i];
                    peak = std::max (peak, (double) std::abs (out[i]));
                    ++count;
                }
            }

            // Parameter changes reach the node through the message thread, as in Curve
            if (b % 50 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }

        result.rmsDb = count > 0 ? 10.0 * std::log10 (sum / (double) count + 1.0e-24) : -240.0;
        result.peakDb = toDb (peak);
        return result;
    }

    void set (InternalParameter& p, bool on)
    {
        p.setValueNotifyingHost (on ? 1.0f : 0.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
};

//==============================================================================
static void testPassThroughAndMute()
{
    Rig rig;
    check ("Live, no tone: the input comes out unchanged", rig.play (1.0, -20.0).unchanged);

    rig.set (rig.tuner.getMuteParameter(), true);
    checkRange ("Muted: the output (dBFS RMS)", rig.play (2.0, -20.0).rmsDb, -240.0, -120.0);
}

static void testToneLevel()
{
    // The tone alone, muted, while something shows the tuner
    const auto toneFor = [] (double inputDb, double seconds, double playedBefore = 3.0)
    {
        Rig rig;
        rig.tuner.addMeasurer();
        rig.set (rig.tuner.getMuteParameter(), true);
        if (playedBefore > 0.0)
            rig.play (playedBefore, inputDb);      // played first, as you would before asking for it
        else
            rig.play (0.1, -240.0);                // silence, while the mute fades in
        rig.set (rig.tuner.getToneParameter(), true);
        const auto r = rig.play (seconds, inputDb);
        rig.tuner.removeMeasurer();
        return r;
    };

    // Played quietly: the tone comes down to about a sustained note's level, 2 dB under its loudest moment
    checkRange ("Tone, playing at -40 dBFS: its level (dBFS RMS)", toneFor (-40.0, 6.0).rmsDb, -43.0, -41.0);

    // Played very quietly, or not at all: no quieter than -46, no louder than it started
    checkRange ("Tone, playing at -75 dBFS, as silence: its level (dBFS RMS)", toneFor (-75.0, 2.0).rmsDb, -37.0, -35.0);
    checkRange ("Tone, playing at -60 dBFS: its level (dBFS RMS)", toneFor (-60.0, 8.0).rmsDb, -47.0, -45.0);

    // Played loud: never over -20 dBFS RMS, -17 peak, however long
    const auto loud = toneFor (-3.0, 15.0);
    checkRange ("Tone, playing at -3 dBFS: its level (dBFS RMS)", loud.rmsDb, -21.0, -19.5);
    checkRange ("Tone, playing at -3 dBFS: its peak (dBFS)", loud.peakDb, -240.0, -16.9);

    // Asked for before anything's played, it starts at -36 and rises toward the playing gently,
    // 2 dB a second
    checkRange ("Tone, from the start at -3 dBFS: the first second (dBFS RMS)", toneFor (-3.0, 1.0, 0.0).rmsDb, -38.0, -33.0);
    checkRange ("Tone, from the start at -3 dBFS: the third second (dBFS RMS)", toneFor (-3.0, 3.0, 0.0).rmsDb, -33.0, -29.0);
}

static void testToneOnlyWhileShown()
{
    Rig rig;
    rig.set (rig.tuner.getMuteParameter(), true);
    rig.set (rig.tuner.getToneParameter(), true);
    checkRange ("Tone on, nothing showing the tuner: the output (dBFS RMS)", rig.play (2.0, -20.0).rmsDb, -240.0, -120.0);

    rig.tuner.addMeasurer();
    rig.set (rig.tuner.getToneParameter(), true);
    checkRange ("Tone on, shown: the output (dBFS RMS)", rig.play (1.0, -20.0).rmsDb, -60.0, -20.0);

    rig.tuner.removeMeasurer();
    check ("No longer shown: Tone turns off", ! rig.tuner.getToneParameter().isOn());
    checkRange ("No longer shown: the output (dBFS RMS)", rig.play (2.0, -20.0).rmsDb, -240.0, -120.0);
}

static void testToneNotSaved()
{
    Rig rig;
    rig.tuner.addMeasurer();
    rig.set (rig.tuner.getToneParameter(), true);

    juce::MemoryBlock state;
    rig.tuner.getStateInformation (state);

    Rig other;
    other.tuner.setStateInformation (state.getData(), (int) state.getSize());
    check ("A preset saved with Tone on loads with it off", ! other.tuner.getToneParameter().isOn());
    rig.tuner.removeMeasurer();
}

static void testHiddenPausesReading()
{
    const auto snapshotAfter = [] (TunerNode& tuner, int ms)
    {
        juce::Thread::sleep (ms);   // the tuner's thread reads what's been played
        TunerNode::Snapshot snapshot;
        tuner.getSnapshot (snapshot);
        return snapshot;
    };

    Rig rig;
    rig.tuner.addMeasurer();
    rig.play (1.0, -20.0);
    auto shown = snapshotAfter (rig.tuner, 300);
    check ("Shown: it reads", shown.measuring && shown.reading.isShown());
    checkRange ("Shown: the E2 it reads (Hz)", shown.reading.hz, 81.9, 82.9);

    // Its window covered: no reading, but the tone goes on, still rising 2 dB a second from -36
    // toward the playing's level
    rig.tuner.hideMeasurer();
    const auto hidden = snapshotAfter (rig.tuner, 50);
    check ("Can't be seen: it reads nothing", ! hidden.measuring);

    rig.set (rig.tuner.getMuteParameter(), true);
    rig.set (rig.tuner.getToneParameter(), true);
    checkRange ("Can't be seen, tone on: the tone (dBFS RMS)", rig.play (3.0, -20.0).rmsDb, -31.0, -26.0);
    check ("Can't be seen: Tone stays on", rig.tuner.getToneParameter().isOn());

    // Seen again: it reads afresh
    rig.set (rig.tuner.getToneParameter(), false);
    rig.set (rig.tuner.getMuteParameter(), false);
    rig.tuner.showMeasurer();
    rig.play (1.0, -20.0);
    shown = snapshotAfter (rig.tuner, 300);
    check ("Seen again: it reads", shown.measuring && shown.reading.isShown());
    checkRange ("Seen again: the E2 it reads (Hz)", shown.reading.hz, 81.9, 82.9);

    // Two showing it, one covered: it still reads
    rig.tuner.addMeasurer();
    rig.tuner.hideMeasurer();
    rig.play (0.5, -20.0);
    check ("One of two can't be seen: it still reads", snapshotAfter (rig.tuner, 100).measuring);

    rig.tuner.showMeasurer();
    rig.tuner.removeMeasurer();
    rig.tuner.removeMeasurer();
}

int main()
{
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    testPassThroughAndMute();
    testToneLevel();
    testToneOnlyWhileShown();
    testToneNotSaved();
    testHiddenPausesReading();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d Tuner node checks failed\n", failures);
        return 1;
    }

    std::printf ("All Tuner node tests passed\n");
    return 0;
}
