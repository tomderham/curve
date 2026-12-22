/*  The Loop Player node: outputs only; auditioning a loop with no tempo plays it at its own speed,
    round and round; stopping; files missing or not audio; its level. With the Transport: a slot
    starts on the next bar, plays in time, follows a tempo change (rendered again, by slices), stops
    with the Transport and starts again with it from bar 1; free-running when the Transport is
    stopped; launching on the beat or at once; next and previous; a loop moved within its folder is
    found again, one whose folder is gone is missing; pitch, a slot's own and to a target (the
    kick's note for drums, the song's key for pitched loops), and the pitch parameter; not synced,
    at its own tempo times a speed, starting at once and playing on through the Transport, with no
    tempo known too, and the speed and sync parameters; and its saved state (slots, levels, launch,
    selected slot, browser), without starting to play.

    Built against Curve's own LoopPlayerNode.cpp (see run.sh). The library it browses is tested in
    tests/loop-library, its renderers in tests/loop-render.
*/

#include "../../Source/Plugins/LoopPlayerNode.h"
#include "../../Source/Loops/LoopNames.h"
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* LoopPlayerNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void checkNear (const char* what, double actual, double expected, double tolerance)
{
    const bool ok = std::abs (actual - expected) <= tolerance;
    std::printf ("%s %s: %.2f (expected %.2f)\n", ok ? "  ok  " : "FAILED", what, actual, expected);
    failures += ok ? 0 : 1;
}

constexpr double rate = 48000.0;
constexpr int blockSize = 256;

/** Writes a stereo WAV file of `length` samples: a steady value, or clicks (a short decaying burst)
    at the given places. */
static void writeWav (const juce::File& f, int length, float value, std::vector<int> clicks = {}, double fileRate = rate)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::AudioBuffer<float> buffer (2, length);
    buffer.clear();

    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < length; ++i)
            buffer.setSample (c, i, clicks.empty() ? value : 0.0f);

    for (auto at : clicks)
        for (int i = 0; i < 480 && at + i < length; ++i)
            for (int c = 0; c < 2; ++c)
                buffer.setSample (c, at + i, value * std::exp (-i / 60.0f) * (i % 2 == 0 ? 1.0f : -1.0f));

    std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (fileRate)
                                                         .withNumChannels (2)
                                                         .withBitsPerSample (32)
                                                         .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    if (auto writer = juce::WavAudioFormat().createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/** A Transport, as the graph gives one: its position advances while it plays, from bar 1. */
struct TestTransport final : public juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setIsPlaying (playing);
        info.setPpqPosition (ppq);
        return info;
    }

    void start()        { playing = true; ppq = 0.0; }
    void advance (int n) { if (playing) ppq += n / rate * bpm / 60.0; }
};

/** Runs `blocks` blocks, and returns everything played (the left channel). */
static std::vector<float> play (LoopPlayerNode& node, TestTransport* transport, int blocks)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, blockSize);
    std::vector<float> out;

    for (int i = 0; i < blocks; ++i)
    {
        node.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);

        if (transport != nullptr)
            transport->advance (blockSize);
    }

    node.update();
    return out;
}

static float peakOf (const std::vector<float>& x, size_t from = 0)
{
    float peak = 0;
    for (size_t i = from; i < x.size(); ++i)
        peak = std::max (peak, std::abs (x[i]));
    return peak;
}

/** Where each click is: the first sample over the threshold, at least 2000 after the last. */
static std::vector<size_t> clicksIn (const std::vector<float>& x, float threshold)
{
    std::vector<size_t> found;
    size_t last = 0;

    for (size_t i = 0; i < x.size(); ++i)
    {
        if (std::abs (x[i]) < threshold)
            continue;

        if (found.empty() || i - last > 2000)
            found.push_back (i);

        last = i;
    }

    return found;
}

/** The message thread's timer, often enough for a missing loop to be looked for again twice. */
static void waitForMissingChecks (LoopPlayerNode& node)
{
    for (int i = 0; i < 250; ++i)
        node.update();

    node.waitUntilRendered (5000);
    node.update();
}

/** A loop deleted while its folder's there: the folder isn't searched over and over, but the loop is
    picked up when it's back, and searched for once the folder's connected again. */
static void testMissing (const juce::File& folder)
{
    using State = LoopPlayerNode::SlotState;
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);

    const auto root = folder.getChildFile ("Library"), away = folder.getChildFile ("Library away");
    root.createDirectory();
    LoopPlayerNode::Loop loop;
    loop.root = root.getFullPathName();
    loop.path = "Pack/gone.wav";
    node.setSlot (0, loop);
    node.waitUntilRendered (5000);
    node.update();
    check ("missing: searched for, not found", node.getSlotStatus (0).state == State::missing);

    // Somewhere else in the folder: only another search would find it
    const auto elsewhere = root.getChildFile ("Other/gone.wav");
    writeWav (elsewhere, 4800, 0.5f);
    waitForMissingChecks (node);
    check ("missing: its folder isn't searched again meanwhile", node.getSlotStatus (0).state == State::missing);

    root.moveFileTo (away);
    waitForMissingChecks (node);
    check ("missing: its folder disconnected", node.getSlotStatus (0).state == State::missing);
    away.moveFileTo (root);
    waitForMissingChecks (node);
    check ("missing: its folder connected again, it's searched, and found",
           node.getSlotStatus (0).state == State::ready && node.getSlot (0).loop.path == "Other/gone.wav");

    // Back where it was, with the folder connected all along
    elsewhere.deleteFile();
    LoopPlayerNode::Loop second = loop;
    second.path = "Pack/second.wav";
    node.setSlot (1, second);
    node.waitUntilRendered (5000);
    node.update();
    writeWav (second.getFile(), 4800, 0.5f);
    waitForMissingChecks (node);
    check ("missing: put back, it's picked up", node.getSlotStatus (1).state == State::ready);
}

/** The Transport started while a loop plays on its own, from a bar other than the first: the loop
    starts again from the Transport's bar 1, and keeps its place there through a new tempo. */
static void testTransportTakesOver (const juce::File& folder)
{
    LoopPlayerNode node;
    TestTransport transport;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    node.setPlayHead (&transport);
    node.setLaunch (LoopPlayerNode::Launch::bar);

    // One bar, then four bars with a click only on the first beat of the last
    LoopPlayerNode::Loop first, longer;
    first.root = longer.root = folder.getFullPathName();
    first.tempo = longer.tempo = 120.0;
    first.kind = longer.kind = 1;
    first.path = "Over/first 120.wav";
    longer.path = "Over/longer 120.wav";
    writeWav (first.getFile(), 96000, 0.8f, { 0 });
    writeWav (longer.getFile(), 4 * 96000, 0.8f, { 0, 3 * 96000 });
    node.setSlot (0, first);
    node.setSlot (1, longer);
    node.waitUntilRendered (5000);
    node.update();

    node.launch (0);
    play (node, &transport, 400);           // into its second bar, on its own
    node.launch (1);
    play (node, &transport, 500);           // the longer one from the third
    check ("Transport takes over: a loop playing on its own", node.getPlayingSlot() == 1);

    transport.start();
    play (node, &transport, 400);           // into bar 2
    transport.bpm = 100.0;
    play (node, &transport, 1);
    node.waitUntilRendered (5000);
    play (node, &transport, 1);

    // To the last bar, which its click starts
    const auto from = transport.ppq;
    const auto out = play (node, &transport, 1500);
    const auto clicks = clicksIn (out, 0.3f);
    check ("Transport takes over: it clicks again", ! clicks.empty());

    if (! clicks.empty())
        checkNear ("Transport takes over: a new tempo keeps its place, the click on beat", from + (double) clicks.front() / rate * 100.0 / 60.0, 12.0, 0.02);

    node.setPlayHead (nullptr);
}

/** A file at another rate: its clicks where they were, and its end not cut off. */
static void testOtherRate (const juce::File& folder)
{
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);

    LoopPlayerNode::Loop loop;
    loop.root = folder.getFullPathName();
    loop.path = "Rate/loop.wav";
    writeWav (loop.getFile(), 44100, 0.8f, { 4410, 22050 }, 44100.0);
    node.setSlot (0, loop);
    node.waitUntilRendered (5000);
    node.update();
    node.launch (0);
    const auto clicks = clicksIn (play (node, nullptr, 180), 0.2f);
    check ("a file at another rate: its clicks", clicks.size() == 2);

    // Within the ringing ahead of so sharp a click: late by the interpolator's delay, it'd be 109 out
    if (clicks.size() == 2)
        checkNear ("a file at another rate: a click stays where it was", (double) clicks[1], 24000.0, 20.0);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile ("loop-player-test");
    folder.createDirectory();

    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);

    juce::PluginDescription d;
    node.fillInPluginDescription (d);
    check ("outputs only, stereo", d.numInputChannels == 0 && d.numOutputChannels == 2 && d.name == "Loop Player");
    check ("silent before anything plays", peakOf (play (node, nullptr, 20)) == 0.0f);

    // Audition, no tempo: at its own speed, round and round, at once (no Transport)
    LoopPlayerNode::Loop steady;
    steady.root = folder.getFullPathName();
    steady.path = "Pack/steady.wav";
    writeWav (steady.getFile(), 4800, 0.5f);

    check ("auditions a loop that's there", node.audition (steady));
    check ("renders it", node.waitUntilRendered (5000));
    check ("at its own speed: no tempo", node.getSlotStatus (LoopPlayerNode::auditionSlot).rendering == LoopPlayerNode::Rendering::ownSpeed);
    const auto heard = play (node, nullptr, 200);   // a second: ten times round
    checkNear ("plays it through the output, still after going round", peakOf (heard, heard.size() / 2), 0.5, 0.02);
    check ("says it's auditioning", node.isAuditioning() && node.getAuditionFile() == steady.getFile());

    node.getLevelParameter().setValueNotifyingHost (0.0f);
    check ("level down: silent", peakOf (play (node, nullptr, 40), 20 * blockSize) < 1.0e-4f);
    node.getLevelParameter().setValueNotifyingHost (node.getLevelParameter().getDefaultValue());

    node.stopAudition();
    check ("stops", peakOf (play (node, nullptr, 40), 10 * blockSize) < 1.0e-4f && ! node.isAuditioning() && ! node.isActive());

    LoopPlayerNode::Loop missing = steady;
    missing.path = "Pack/missing.wav";
    check ("a missing file isn't auditioned", ! node.audition (missing));

    LoopPlayerNode::Loop notAudio = steady;
    notAudio.path = "notes.wav";
    notAudio.getFile().replaceWithText ("not audio");
    node.audition (notAudio);
    node.waitUntilRendered (5000);
    check ("a file that isn't audio fails, and nothing plays",
           node.getSlotStatus (LoopPlayerNode::auditionSlot).state == LoopPlayerNode::SlotState::failed
               && peakOf (play (node, nullptr, 20)) == 0.0f);
    node.stop();
    play (node, nullptr, 4);

    // A one-bar drum loop at 120 BPM: a click on each beat (24000 samples apart)
    LoopPlayerNode::Loop drums;
    drums.root = folder.getFullPathName();
    drums.path = "Pack/Grooves/beat 120.wav";
    drums.tempo = 120.0;
    drums.kind = 1;   // a full kit
    writeWav (drums.getFile(), 96000, 0.8f, { 0, 24000, 48000, 72000 });
    drums.size = drums.getFile().getSize();

    TestTransport transport;
    node.setPlayHead (&transport);
    node.setSlot (0, drums);
    node.waitUntilRendered (5000);
    check ("a slot: ready", node.getSlotStatus (0).state == LoopPlayerNode::SlotState::ready);
    check ("a slot: drums by slices", node.getSlotStatus (0).rendering == LoopPlayerNode::Rendering::slices);
    checkNear ("a slot: one bar", node.getSlotStatus (0).beats, 4.0, 0.0);

    // At once by default; on the bar, as set
    check ("launch: at once by default", node.getLaunch() == LoopPlayerNode::Launch::now);
    node.setLaunch (LoopPlayerNode::Launch::bar);

    // The Transport plays; launched part way through bar 1, it starts on bar 2 (96000 samples in)
    transport.start();
    auto out = play (node, &transport, 100);           // to 25600
    node.launch (0);
    auto rest = play (node, &transport, 1);
    check ("launched: queued for the bar", node.getQueuedSlot() == 0);
    out.insert (out.end(), rest.begin(), rest.end());
    rest = play (node, &transport, 400);               // to 128512
    out.insert (out.end(), rest.begin(), rest.end());
    auto clicks = clicksIn (out, 0.3f);
    check ("starts on the next bar", ! clicks.empty() && clicks.front() == 96000);
    check ("plays in time: a click a beat", clicks.size() >= 2 && clicks[1] == 120000);
    check ("says it's playing", node.getPlayingSlot() == 0 && node.getSelectedSlot() == 0);

    // A new tempo: rendered again, and the clicks come further apart
    transport.bpm = 100.0;
    play (node, &transport, 1);
    node.update();
    node.waitUntilRendered (5000);
    play (node, &transport, 4);
    out = play (node, &transport, 600);
    clicks = clicksIn (out, 0.3f);
    check ("a new tempo: rendered again", clicks.size() >= 3);
    if (clicks.size() >= 3)
        checkNear ("a new tempo: a beat at 100 BPM", (double) (clicks[2] - clicks[1]), 28800.0, 2.0);

    // The Transport stops: so does the loop, waiting for it
    transport.playing = false;
    out = play (node, &transport, 40);
    check ("Transport stops: silent", peakOf (out, 10 * blockSize) < 1.0e-4f);
    check ("Transport stops: it waits to start again", node.getPlayingSlot() < 0 && node.getQueuedSlot() == 0);

    // And starts again with it, from bar 1
    transport.bpm = 120.0;
    play (node, &transport, 1);
    node.waitUntilRendered (5000);
    transport.start();
    out = play (node, &transport, 200);
    clicks = clicksIn (out, 0.3f);
    check ("Transport starts: from bar 1, at once", ! clicks.empty() && clicks.front() == 0);
    check ("Transport starts: a beat at 120", clicks.size() >= 2 && clicks[1] == 24000);

    // Stop
    node.stop();
    out = play (node, &transport, 40);
    check ("stop: silent, nothing waiting", peakOf (out, 10 * blockSize) < 1.0e-4f && ! node.isActive());

    // Launching on the beat
    node.setLaunch (LoopPlayerNode::Launch::beat);
    transport.start();
    play (node, &transport, 10);                       // to 2560: past the first beat's start
    node.launch (0);
    out = play (node, &transport, 200);
    clicks = clicksIn (out, 0.3f);
    check ("on the beat: starts on beat 2, within its short fade in", ! clicks.empty() && clicks.front() + 2560 >= 24000 && clicks.front() + 2560 < 24030);
    node.stop();
    play (node, &transport, 10);

    // At once
    node.setLaunch (LoopPlayerNode::Launch::now);
    node.launch (0);
    out = play (node, &transport, 4);
    check ("at once: sounding in the next block", node.getPlayingSlot() == 0);
    node.stop();
    play (node, &transport, 10);
    node.setLaunch (LoopPlayerNode::Launch::bar);

    // Free-running: with the Transport stopped, a launch plays at once at the Transport's tempo
    transport.playing = false;
    play (node, &transport, 4);
    node.launch (0);
    out = play (node, &transport, 200);
    clicks = clicksIn (out, 0.3f);
    check ("free-running: at once, from its start", ! clicks.empty() && clicks.front() == 0);
    check ("free-running: in time", clicks.size() >= 2 && clicks[1] == 24000);

    // Next and previous, skipping empty slots, round the end
    LoopPlayerNode::Loop other = drums;
    other.path = "Pack/Grooves/other 120.wav";
    writeWav (other.getFile(), 96000, 0.4f, { 0, 48000 });
    node.setSlot (3, other);
    node.waitUntilRendered (5000);
    node.next();
    play (node, &transport, 400);                      // past the next bar
    check ("next: the next slot with a loop", node.getPlayingSlot() == 3 && node.getSelectedSlot() == 3);
    node.next();
    play (node, &transport, 400);
    check ("next: round the end", node.getPlayingSlot() == 0);
    node.previous();
    play (node, &transport, 400);
    check ("previous: round the start", node.getPlayingSlot() == 3);
    node.stop();
    play (node, &transport, 10);

    // A level each
    node.setSlotLevel (0, 0.5f);
    node.launch (0);
    out = play (node, &transport, 200);
    checkNear ("a slot's level", peakOf (out, 2000), 0.4, 0.02);
    node.stop();
    play (node, &transport, 10);

    // Moved within its folder: found again by name and size
    LoopPlayerNode::Loop moved = drums;
    moved.path = "Old Folder/beat 120.wav";
    node.setSlot (5, moved);
    node.waitUntilRendered (10000);
    check ("moved: found again", node.getSlotStatus (5).state == LoopPlayerNode::SlotState::ready
                                  && node.getSlot (5).loop.path == "Pack/Grooves/beat 120.wav");

    // Its folder gone: missing
    LoopPlayerNode::Loop offline = drums;
    offline.root = folder.getChildFile ("not connected").getFullPathName();
    node.setSlot (6, offline);
    node.waitUntilRendered (5000);
    check ("folder gone: missing", node.getSlotStatus (6).state == LoopPlayerNode::SlotState::missing);
    node.setSlot (6, {});
    check ("emptied", node.getSlotStatus (6).state == LoopPlayerNode::SlotState::empty);

    // Pitch: a slot's own, rendered again at it
    node.setSlotPitch (0, 3, 25.0f);
    node.waitUntilRendered (5000);
    checkNear ("pitch: rendered at its shift", node.getSlotStatus (0).semitones, 3.25, 1.0e-6);
    check ("pitch: still by slices", node.getSlotStatus (0).state == LoopPlayerNode::SlotState::ready
                                     && node.getSlotStatus (0).rendering == LoopPlayerNode::Rendering::slices);
    node.launch (0);
    out = play (node, &transport, 200);
    check ("pitch: plays", peakOf (out, 2000) > 0.1f);
    node.stop();
    play (node, &transport, 10);
    node.setSlotPitch (0, 0, 0.0f);

    // To a target: a drum loop's kick (A) to C, the nearest way: up 3
    LoopPlayerNode::Loop tuned = drums;
    tuned.kickNote = 33.0;
    node.setSlot (4, tuned);
    node.setKickTarget (0);
    node.waitUntilRendered (5000);
    checkNear ("kick to C: up 3", node.getEffectiveSemitones (4), 3.0, 1.0e-9);
    checkNear ("kick to C: rendered so", node.getSlotStatus (4).semitones, 3.0, 1.0e-9);
    node.setSlotFollow (4, false);
    checkNear ("not following: its own", node.getEffectiveSemitones (4), 0.0, 1.0e-9);
    node.setSlotFollow (4, true);

    // A pitched loop in A minor: C major is its relative key; D major is 2 up; E minor 5 down
    LoopPlayerNode::Loop chords = steady;
    chords.keyRoot = 9;
    chords.keyMinor = true;
    chords.kind = (int) Loops::Kind::pitched;
    node.setSlot (7, chords);
    node.setSongKey (0, false);
    checkNear ("song in C: A minor stays", node.getEffectiveSemitones (7), 0.0, 1.0e-9);
    node.setSongKey (2, false);
    checkNear ("song in D: up 2", node.getEffectiveSemitones (7), 2.0, 1.0e-9);
    node.setSongKey (4, true);
    checkNear ("song in E minor: down 5", node.getEffectiveSemitones (7), -5.0, 1.0e-9);
    checkNear ("drums don't follow the key", node.getEffectiveSemitones (4), 3.0, 1.0e-9);
    node.waitUntilRendered (5000);

    // The pitch parameter: the selected slot's semitones
    node.launch (4);
    play (node, &transport, 2);
    node.getPitchParameter().setValueNotifyingHost (node.getPitchParameter().getRange().convertTo0to1 (-2.0f));
    play (node, &transport, 2);
    check ("pitch parameter: the playing slot's semitones", node.getSlot (4).semitones == -2);
    node.waitUntilRendered (5000);
    checkNear ("pitch parameter: rendered so (with the kick)", node.getSlotStatus (4).semitones, 1.0, 1.0e-9);
    node.stop();
    play (node, &transport, 10);

    // Not synced: its own tempo times the speed, at once even with Launch on the bar, and it plays
    // on when the Transport stops
    node.setLaunch (LoopPlayerNode::Launch::bar);
    node.setSlotFollow (4, false);
    node.setSlotSync (4, false);
    node.setSlotSpeed (4, 0.5f);
    node.waitUntilRendered (5000);
    check ("not synced: so", ! node.getSlotStatus (4).synced);
    checkNear ("not synced: at half speed", node.getSlotStatus (4).speed, 0.5, 1.0e-9);
    transport.start();
    play (node, &transport, 30);
    node.launch (4);
    out = play (node, &transport, 900);
    auto at = clicksIn (out, 0.3f);
    check ("not synced: starts at once", ! at.empty() && at[0] < 2 * blockSize);
    check ("not synced: half speed, a click every 48000", at.size() >= 4 && std::abs ((long) (at[2] - at[1]) - 48000) < 300
                                                          && std::abs ((long) (at[3] - at[2]) - 48000) < 300);
    transport.playing = false;
    out = play (node, &transport, 400);
    check ("not synced: plays on when the Transport stops", node.getPlayingSlot() == 4 && peakOf (out, 50000) > 0.3f);

    // The speed and sync parameters act on what plays
    node.getSpeedParameter().setValueNotifyingHost (node.getSpeedParameter().getRange().convertTo0to1 (2.0f));
    node.getSyncParameter().setValueNotifyingHost (0.0f);
    play (node, &transport, 2);
    checkNear ("speed parameter: the playing slot's", node.getSlot (4).speed, 2.0, 1.0e-6);
    node.waitUntilRendered (5000);
    out = play (node, &transport, 600);
    at = clicksIn (out, 0.3f);
    check ("double speed: a click every 12000", at.size() >= 4 && std::abs ((long) (at[3] - at[2]) - 12000) < 300);
    node.getSyncParameter().setValueNotifyingHost (1.0f);
    play (node, &transport, 2);
    check ("sync parameter: synced again", node.getSlot (4).sync);
    node.waitUntilRendered (5000);
    play (node, &transport, 2);
    check ("synced again: rendered so", node.getSlotStatus (4).synced);
    node.setSlotSync (4, false);
    node.stop();
    play (node, &transport, 10);
    transport.start();
    transport.playing = true;

    // No tempo known: its speed still changes it
    LoopPlayerNode::Loop untimed = steady;
    untimed.path = "Pack/untimed.wav";
    writeWav (untimed.getFile(), 48000, 0.8f, { 0, 24000 });
    node.setSlot (2, untimed);
    node.setSlotSpeed (2, 2.0f);
    node.waitUntilRendered (5000);
    check ("no tempo: own speed", node.getSlotStatus (2).rendering == LoopPlayerNode::Rendering::ownSpeed && ! node.getSlotStatus (2).synced);
    node.launch (2);
    out = play (node, &transport, 400);
    at = clicksIn (out, 0.3f);
    check ("no tempo, double speed: a click every 12000", at.size() >= 4 && std::abs ((long) (at[3] - at[2]) - 12000) < 400);
    node.stop();
    play (node, &transport, 10);

    // The browser's settings are kept for the next loop played from it
    node.setSlotSpeed (LoopPlayerNode::auditionSlot, 0.75f);
    node.setSlotSync (LoopPlayerNode::auditionSlot, false);

    // From MIDI, or the window's buttons: each slot's own trigger, Next, Previous and Stop/Play
    {
        const auto pressed = [&] (InternalParameter& p)
        {
            p.setValueNotifyingHost (1.0f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // acts on the message thread
            play (node, &transport, 10);
        };

        node.setLaunch (LoopPlayerNode::Launch::now);
        pressed (node.getPlaySlotParameter (2));
        check ("Play Slot 3: plays it", node.getPlayingSlot() == 2 && node.getSelectedSlot() == 2);
        check ("Play Slot 3: goes back off", ! node.getPlaySlotParameter (2).isOn());
        pressed (node.getPlaySlotParameter (3));
        node.waitUntilRendered (5000);
        play (node, &transport, 10);
        check ("Play Slot 4: takes over", node.getPlayingSlot() == 3);
        pressed (node.getPlaySlotParameter (3));
        check ("Play Slot 4 again: stops", ! node.isActive());
        pressed (node.getPlaySlotParameter (1));
        check ("Play Slot 2, empty: nothing", ! node.isActive() && node.getSelectedSlot() == 3);
        pressed (node.getNextParameter());
        check ("Next Slot: the next one filled", node.getPlayingSlot() == 4);
        pressed (node.getPreviousParameter());
        check ("Previous Slot: back", node.getPlayingSlot() == 3);
        pressed (node.getStopPlayParameter());
        check ("Stop/Play: stops", ! node.isActive());
        pressed (node.getStopPlayParameter());
        check ("Stop/Play, none chosen in the browser: the selected slot", node.getPlayingSlot() == 3);
        pressed (node.getStopPlayParameter());

        node.setChosenLoop (untimed);
        pressed (node.getStopPlayParameter());
        node.waitUntilRendered (5000);
        play (node, &transport, 10);
        check ("Stop/Play: the loop chosen in the browser", node.isAuditioning() && node.getAuditionLoop() == untimed);
        pressed (node.getStopPlayParameter());
        check ("Stop/Play: stops it", ! node.isActive());

        node.setChosenLoop (missing);
        pressed (node.getStopPlayParameter());
        check ("Stop/Play, its file gone: the selected slot", node.getPlayingSlot() == 3);
        pressed (node.getStopPlayParameter());
        node.setChosenLoop (untimed);
    }

    // Saved state
    node.getLevelParameter().setValueNotifyingHost (0.25f);
    node.setLaunch (LoopPlayerNode::Launch::beat);
    node.launch (3);
    play (node, &transport, 2);
    node.stop();
    play (node, &transport, 10);
    node.getBrowserState().setProperty ("search", "kick", nullptr);
    juce::MemoryBlock saved;
    node.getStateInformation (saved);

    LoopPlayerNode restored;
    restored.setPlayConfigDetails (0, 2, rate, blockSize);
    restored.prepareToPlay (rate, blockSize);
    restored.setStateInformation (saved.getData(), (int) saved.getSize());
    check ("state: the level", std::abs (restored.getLevelParameter().getValue() - 0.25f) < 1.0e-4f);
    check ("state: the launch setting", restored.getLaunch() == LoopPlayerNode::Launch::beat);
    check ("state: the selected slot", restored.getSelectedSlot() == 3);
    check ("state: the slots", restored.getSlot (0).loop == drums && restored.getSlot (3).loop == other
                               && restored.getSlot (0).loop.tempo == 120.0 && restored.getSlot (0).loop.kind == 1
                               && restored.getSlot (0).loop.size == drums.size && restored.getSlot (1).loop.isEmpty());
    check ("state: a slot's level", std::abs (restored.getSlot (0).level - 0.5f) < 1.0e-4f);
    check ("state: sync and speed", ! restored.getSlot (4).sync && std::abs (restored.getSlot (2).speed - 2.0f) < 1.0e-4f
                                    && restored.getSlot (0).sync);
    check ("state: the browser's sync and speed", ! restored.getSlot (LoopPlayerNode::auditionSlot).sync
                                                  && std::abs (restored.getSlot (LoopPlayerNode::auditionSlot).speed - 0.75f) < 1.0e-4f);
    check ("state: pitch and targets", restored.getSlot (4).semitones == -2 && restored.getSlot (4).loop.kickNote == 33.0
                                       && restored.getSlot (7).loop.keyRoot == 9 && restored.getSlot (7).loop.keyMinor
                                       && restored.getSongKeyRoot() == 4 && restored.isSongKeyMinor() && restored.getKickTarget() == 0);
    check ("state: the loop chosen in the browser", restored.getChosenLoop() == untimed);
    check ("state: the browser's state", restored.getBrowserState()["search"] == "kick");
    check ("state: not the audition", restored.getSlot (LoopPlayerNode::auditionSlot).loop.isEmpty());
    restored.waitUntilRendered (5000);
    check ("state: its slots rendered", restored.getSlotStatus (0).state == LoopPlayerNode::SlotState::ready
                                        && restored.getSlotStatus (3).state == LoopPlayerNode::SlotState::ready);

    // Loaded over the same loops with another song key and kicks' note: those that follow render again
    {
        restored.setSlotFollow (4, true);
        restored.waitUntilRendered (5000);
        juce::MemoryBlock own;
        restored.getStateInformation (own);
        const auto keyed = restored.getSlotStatus (7).semitones, kicks = restored.getSlotStatus (4).semitones;
        restored.setSongKey (10, false);
        restored.setKickTarget (5);
        restored.waitUntilRendered (5000);
        const bool moved = std::abs (restored.getSlotStatus (7).semitones - keyed) > 0.5 && std::abs (restored.getSlotStatus (4).semitones - kicks) > 0.5;
        restored.setStateInformation (own.getData(), (int) own.getSize());
        restored.waitUntilRendered (5000);
        check ("state: the same loops, at its song key and kicks' note", moved && std::abs (restored.getSlotStatus (7).semitones - keyed) < 1.0e-6
                                                                          && std::abs (restored.getSlotStatus (4).semitones - kicks) < 1.0e-6);
    }

    check ("state: doesn't start playing", peakOf (play (restored, nullptr, 20)) == 0.0f && ! restored.isActive());

    // Saved while playing: it plays again with the Transport
    node.launch (0);
    play (node, &transport, 400);
    node.getStateInformation (saved);
    LoopPlayerNode again;
    again.setPlayConfigDetails (0, 2, rate, blockSize);
    again.prepareToPlay (rate, blockSize);
    TestTransport second;
    again.setPlayHead (&second);
    again.setStateInformation (saved.getData(), (int) saved.getSize());
    again.waitUntilRendered (5000);
    play (again, &second, 4);
    check ("saved playing: waits for the Transport", again.getQueuedSlot() == 0 && again.getPlayingSlot() < 0);
    second.start();
    out = play (again, &second, 50);
    check ("saved playing: starts with it", again.getPlayingSlot() == 0 && peakOf (out) > 0.05f);
    again.setPlayHead (nullptr);

    node.setPlayHead (nullptr);
    node.releaseResources();

    testMissing (folder);
    testTransportTakesOver (folder);
    testOtherRate (folder);
    folder.deleteRecursively();

    if (failures == 0)
        std::printf ("All passed\n");
    else
        std::printf ("%d failed\n", failures);

    return failures == 0 ? 0 : 1;
}
