/*  The Loop Player node: outputs only; auditioning a loop with no tempo plays it at its own speed,
    round and round; stopping; files missing or not audio; its level. With the Transport: a slot
    starts on the next bar, plays in time, follows a tempo change (rendered again, by slices), stops
    with the Transport and starts again with it from bar 1; free-running when the Transport is
    stopped; launching on the beat or at once; next and previous; a loop moved within its folder is
    found again, one whose folder is gone is missing; pitch, a slot's own and to a target (the
    kick's note for drums, the song's key for pitched loops), and the pitch parameter; not synced,
    at its own tempo times a speed, starting at once and playing on through the Transport, with no
    tempo known too, and the speed and sync parameters; and its saved state (slots, levels, launch,
    selected slot, browser), without starting to play. Also: a loop launched before it's rendered
    never sounds the one its slot held; a loop paused plays on from its place, exactly on its own, and
    in time with the Transport, on each launch setting, and is let go of when something else is chosen;
    a slot emptied or failing doesn't stop another; the part of a
    loop that plays; half-time and double-time; a loop readied without playing; and one kept in a
    slot with the browser's settings.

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

// The browser's slot held another loop: that one mustn't sound while the new one's being rendered
static void testNoStaleLoop (const juce::File& folder)
{
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    LoopPlayerNode::Loop loud, quiet, bad;
    loud.root = quiet.root = bad.root = folder.getFullPathName();
    loud.path = "Pack/loud.wav";
    quiet.path = "Pack/quiet.wav";
    bad.path = "Pack/bad.wav";
    writeWav (loud.getFile(), 48000, 0.8f);
    writeWav (quiet.getFile(), 48000, 0.1f);
    bad.getFile().replaceWithText ("not audio");

    node.audition (loud);
    node.waitUntilRendered (5000);
    play (node, nullptr, 10);
    node.stop();
    play (node, nullptr, 20);

    // Launched and played at once, before the worker's render is taken
    node.audition (quiet);
    const auto early = play (node, nullptr, 2);
    node.waitUntilRendered (5000);
    const auto after = play (node, nullptr, 20);
    check ("a new loop: the one before doesn't sound first", peakOf (early) < 0.2f && peakOf (after) < 0.2f && peakOf (after) > 0.05f);

    // A slot plays; emptying another, waiting or not, or one that can't be played, leaves it
    node.stop();
    play (node, nullptr, 20);
    node.setSlot (0, loud);
    node.setSlot (1, bad);
    node.waitUntilRendered (5000);
    node.launch (0);
    play (node, nullptr, 10);
    node.launch (1);
    play (node, nullptr, 2);
    node.setSlot (1, {});
    play (node, nullptr, 4);
    check ("emptying a slot that waits leaves the one playing", node.getPlayingSlot() == 0 && node.getQueuedSlot() < 0);

    node.setSlot (1, bad);
    node.launch (1);
    node.waitUntilRendered (5000);
    play (node, nullptr, 4);
    check ("a loop that can't be played isn't waited for", node.getPlayingSlot() == 0 && node.getQueuedSlot() < 0);
}

static void testPartAndTime (const juce::File& folder)
{
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    TestTransport transport;
    node.setPlayHead (&transport);

    // Two bars at 120, a click on each beat, louder on bar 2's
    LoopPlayerNode::Loop loop;
    loop.root = folder.getFullPathName();
    loop.path = "Pack/two bars.wav";
    loop.tempo = 120.0;
    loop.kind = (int) Loops::Kind::fullKit;
    writeWav (loop.getFile(), 192000, 0.5f, { 0, 24000, 48000, 72000, 96000, 120000, 144000, 168000 });

    // Readied, not played
    node.cue (loop);
    node.waitUntilRendered (5000);
    check ("readied: known, not playing", node.getSlot (LoopPlayerNode::auditionSlot).loop == loop && ! node.isActive()
                                           && node.getControlSlot() == LoopPlayerNode::auditionSlot && peakOf (play (node, &transport, 20)) == 0.0f);
    const auto overview = node.getOverview (LoopPlayerNode::auditionSlot);
    check ("drawn: its beats and peaks", overview != nullptr && std::abs (overview->beats - 8.0) < 1.0e-9
                                          && overview->peaks.front() > 0.4f && overview->peaks[100] < 0.01f);

    // From anywhere to anywhere
    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.26, 0.61);
    const auto& list = node.getSlot (LoopPlayerNode::auditionSlot);
    check ("a part is where it's put", std::abs (list.rangeStart - 0.26) < 1.0e-9 && std::abs (list.rangeEnd - 0.61) < 1.0e-9);
    node.waitUntilRendered (5000);
    checkNear ("a part off the beat: its beats", node.getSlotStatus (LoopPlayerNode::auditionSlot).beats, 2.8, 1.0e-6);

    // Three beats of it
    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.25, 0.625);
    node.waitUntilRendered (5000);
    checkNear ("a part: its beats", node.getSlotStatus (LoopPlayerNode::auditionSlot).beats, 3.0, 1.0e-6);
    node.audition (loop);
    auto clicks = clicksIn (play (node, &transport, 560), 0.1f);
    check ("a part goes round in time", clicks.size() >= 5 && std::abs ((double) (clicks[4] - clicks[1]) - 72000.0) < 200.0);
    const auto at = node.getPlayPosition();
    check ("says how far through it is", at >= 0.0f && at < 1.0f);

    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.5, 0.5);
    checkNear ("no shorter than the least there is, in ms", (list.rangeEnd - list.rangeStart) * 4000.0, 1000.0 * LoopPlayerNode::shortestPart, 1.0e-6);
    node.waitUntilRendered (5000);
    check ("and that plays", node.getSlotStatus (LoopPlayerNode::auditionSlot).state == LoopPlayerNode::SlotState::ready);
    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.0, 1.0);
    check ("and whole again", list.isWhole());

    // Double-time and half-time
    node.setSlotTime (LoopPlayerNode::auditionSlot, 2.0f);
    node.waitUntilRendered (5000);
    play (node, &transport, 40);
    clicks = clicksIn (play (node, &transport, 560), 0.1f);
    check ("double-time: clicks half as far apart", clicks.size() >= 8 && std::abs ((double) (clicks[5] - clicks[1]) - 48000.0) < 200.0);
    checkNear ("double-time: half as many of the Transport's beats", node.getSlotStatus (LoopPlayerNode::auditionSlot).beats, 4.0, 1.0e-6);

    node.getTimeParameter().setValueNotifyingHost (0.0f);
    node.update();
    check ("the time parameter acts on what plays", std::abs (list.time - 0.5f) < 1.0e-6f);
    node.waitUntilRendered (5000);
    play (node, &transport, 40);
    clicks = clicksIn (play (node, &transport, 800), 0.1f);
    check ("half-time: clicks twice as far apart", clicks.size() >= 3 && std::abs ((double) (clicks[2] - clicks[1]) - 48000.0) < 200.0);

    // Kept in a slot as it plays
    node.setSlotPitch (LoopPlayerNode::auditionSlot, 3, 10.0f);
    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.5, 1.0);
    node.setSlotLevel (2, 0.4f);
    node.setChosenLoop (loop);
    node.keepInSlot (2, loop);
    const auto& kept = node.getSlot (2);
    check ("kept with its settings, at the slot's level", kept.loop == loop && kept.semitones == 3 && std::abs (kept.time - 0.5f) < 1.0e-6f
                                                           && std::abs (kept.rangeStart - 0.5) < 1.0e-9 && std::abs (kept.level - 0.4f) < 1.0e-6f);

    juce::MemoryBlock saved;
    node.getStateInformation (saved);
    LoopPlayerNode restored;
    restored.setStateInformation (saved.getData(), (int) saved.getSize());
    const auto& r = restored.getSlot (2);
    const auto& rl = restored.getSlot (LoopPlayerNode::auditionSlot);
    check ("state: a slot's part and time", std::abs (r.rangeStart - 0.5) < 1.0e-9 && r.rangeEnd >= 1.0 && std::abs (r.time - 0.5f) < 1.0e-6f);
    check ("state: the chosen loop's too", rl.loop == loop && std::abs (rl.rangeStart - 0.5) < 1.0e-9 && std::abs (rl.time - 0.5f) < 1.0e-6f);

    // Another loop plays whole
    auto other = loop;
    other.path = "Pack/loud.wav";
    node.setSlot (2, other);
    check ("another loop plays whole", kept.isWhole() && kept.semitones == 3);

    // The controls on a slot that isn't playing, until something's launched
    node.stop();
    play (node, &transport, 20);
    node.editSlot (2);
    check ("the controls act on a slot asked for", node.getControlSlot() == 2);
    node.audition (loop);
    check ("until another's launched", node.getControlSlot() == LoopPlayerNode::auditionSlot);

    // A damaged preset's tempo, which would ask for more memory than there is: as if it had none
    for (const double tempo : { 1.0e-9, 1.0e12 })
    {
        auto damaged = loop;
        damaged.tempo = tempo;
        node.setSlot (5, damaged);
        node.waitUntilRendered (5000);
        juce::MemoryBlock state;
        node.getStateInformation (state);
        LoopPlayerNode opened;
        opened.setStateInformation (state.getData(), (int) state.getSize());
        check ("an impossible tempo: plays at its own speed", node.getSlotStatus (5).state == LoopPlayerNode::SlotState::ready && ! node.getSlotStatus (5).synced
                                                               && juce::exactlyEqual (opened.getSlot (5).loop.tempo, 0.0));
    }

    // No tempo known: a part of its length
    auto untimed = loop;
    untimed.tempo = 0.0;
    node.setSlot (4, untimed);
    node.waitUntilRendered (5000);
    node.setSlotRange (4, 0.25, 0.5);
    node.waitUntilRendered (5000);
    check ("no tempo: a part still plays", node.getSlotStatus (4).state == LoopPlayerNode::SlotState::ready
                                            && std::abs (node.getSlot (4).rangeStart - 0.25) < 1.0e-9);
    node.setPlayHead (nullptr);
}

/** Paused, and played on: from the same place, or in time with a Transport that's playing. */
static void testPause (const juce::File& folder)
{
    using Launch = LoopPlayerNode::Launch;
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    TestTransport transport;
    node.setPlayHead (&transport);
    constexpr int A = LoopPlayerNode::auditionSlot;

    // Two bars at 120
    LoopPlayerNode::Loop loop, untimed, other;
    loop.root = folder.getFullPathName();
    loop.path = "Pause/two bars.wav";
    loop.tempo = 120.0;
    loop.kind = (int) Loops::Kind::pitched;
    writeWav (loop.getFile(), 192000, 0.5f, { 0, 24000, 48000, 72000, 96000, 120000, 144000, 168000 });
    untimed = loop;
    untimed.tempo = 0.0;
    other = loop;
    other.path = "Pause/other.wav";
    writeWav (other.getFile(), 96000, 0.5f);

    const auto place = [&] { return (double) node.getPlayPosition() * 8.0; };    // in beats

    // On its own, and with no tempo known: exactly
    for (const auto& l : { loop, untimed })
    {
        const juce::String which = l.tempo > 0.0 ? "paused, on its own: " : "paused, no tempo: ";
        node.audition (l);

        if (l.tempo <= 0.0)
            node.setSlotSync (A, false);

        node.waitUntilRendered (5000);
        play (node, &transport, 230);
        const auto before = place();
        node.playOrPause();
        const auto quiet = play (node, &transport, 40);
        check ((which + "silent, and not playing").toRawUTF8(), peakOf (quiet, 4 * blockSize) == 0.0f && ! node.isActive() && node.getPausedSlot() == A);
        checkNear ((which + "where it was").toRawUTF8(), node.getPausedPosition() * 8.0, before, 0.001);
        node.playOrPause();
        play (node, &transport, 1);
        checkNear ((which + "on from there").toRawUTF8(), place(), before + blockSize / 24000.0, 0.001);
        check ((which + "playing").toRawUTF8(), node.getPlayingSlot() == A && node.getPausedSlot() < 0);
        node.stop();
        play (node, &transport, 10);
        node.setSlot (A, {});
        node.setSlotSync (A, true);
    }

    // With the Transport: in time with it
    transport.start();
    node.setLaunch (Launch::now);
    node.setChosenLoop (loop);
    node.audition (loop);
    node.waitUntilRendered (5000);
    play (node, &transport, 300);

    for (const auto launch : { Launch::now, Launch::beat, Launch::bar })
    {
        const juce::String which = launch == Launch::now ? "paused, at once: " : launch == Launch::beat ? "paused, to the beat: " : "paused, to the bar: ";
        node.setLaunch (launch);
        node.pause();
        play (node, &transport, 117);
        const auto paused = node.getPausedPosition() * 8.0, from = transport.ppq;
        node.resume();
        int blocks = 0;

        while (node.getPlayingSlot() != A && blocks < 400)
        {
            play (node, &transport, 1);
            ++blocks;
        }

        const auto grid = launch == Launch::bar ? 4.0 : 1.0;
        checkNear ((which + "in time").toRawUTF8(), std::remainder (place() - transport.ppq, grid), 0.0, 0.002);
        const auto on = place() - paused;
        check ((which + "from its place").toRawUTF8(), launch == Launch::now ? blocks == 1 && std::abs (std::remainder (on, 8.0)) < 0.52
                                                                             : on >= -0.001 && on < 0.02 && transport.ppq - from <= grid + 0.02);
        play (node, &transport, 60);
    }

    // A new tempo meanwhile keeps the place
    node.setLaunch (Launch::now);
    node.pause();
    play (node, &transport, 5);
    const auto place120 = node.getPausedPosition();
    transport.bpm = 90.0;
    play (node, &transport, 5);
    node.waitUntilRendered (5000);
    check ("paused: a new tempo keeps its place", node.getPausedSlot() == A && juce::approximatelyEqual (node.getPausedPosition(), place120));

    // Stopping the Transport, and starting it, leaves it paused
    transport.playing = false;
    play (node, &transport, 5);
    transport.start();
    play (node, &transport, 5);
    check ("paused: stays so when the Transport starts", ! node.isActive() && node.getPausedSlot() == A);

    // Let go of
    node.stop();
    check ("paused, then stopped: let go of at once", node.getPausedSlot() < 0);
    play (node, &transport, 5);
    node.playOrPause();
    play (node, &transport, 40);
    check ("and Play starts it again", node.getPlayingSlot() == A);
    node.pause();
    play (node, &transport, 5);
    node.cue (loop);
    check ("paused: readying the same loop keeps it", node.getPausedSlot() == A);
    node.cue (other);
    play (node, &transport, 5);
    check ("paused: another readied lets go of it", node.getPausedSlot() < 0 && ! node.isActive());

    // A slot's; and by its parameters
    node.setSlot (3, loop);
    node.waitUntilRendered (5000);
    node.launch (3);
    play (node, &transport, 100);
    node.getPlayPauseParameter().setValueNotifyingHost (1.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    play (node, &transport, 5);
    check ("the Play/Pause parameter pauses", node.getPausedSlot() == 3 && node.getPlayPauseParameter().getValue() < 0.5f);
    node.playOrStopSlot (3);
    play (node, &transport, 3);
    check ("a paused slot pressed plays on", node.getPlayingSlot() == 3);
    node.pause();
    play (node, &transport, 5);
    node.setSlot (5, other);
    node.emptySlots();
    play (node, &transport, 5);
    check ("every slot emptied, the paused one with them", node.getPausedSlot() < 0 && node.getSlot (3).loop.isEmpty() && node.getSlot (5).loop.isEmpty());
    node.setPlayHead (nullptr);
}

// The beat kept: after the node wasn't run for a while (bypassed), with one not synced playing on as the
// Transport stops, and for one synced only after the Transport started again. And slots kept and emptied
static void testKeepsTheBeat (const juce::File& folder)
{
    using Launch = LoopPlayerNode::Launch;
    LoopPlayerNode node;
    node.setPlayConfigDetails (0, 2, rate, blockSize);
    node.prepareToPlay (rate, blockSize);
    TestTransport transport;
    node.setPlayHead (&transport);

    // Two bars at 120, clicking on each beat; and one drawn as steady
    LoopPlayerNode::Loop clicks, steady;
    clicks.root = folder.getFullPathName();
    clicks.path = "Beat/clicks.wav";
    clicks.tempo = 120.0;
    clicks.kind = (int) Loops::Kind::fullKit;
    writeWav (clicks.getFile(), 192000, 0.5f, { 0, 24000, 48000, 72000, 96000, 120000, 144000, 168000 });
    steady = clicks;
    steady.path = "Beat/steady.wav";
    writeWav (steady.getFile(), 96000, 0.25f);

    // How far off the beat the worst click is, in samples, from where the Transport is now
    const auto worst = [&] (int blocks)
    {
        const auto start = transport.ppq * 24000.0;
        const auto out = play (node, &transport, blocks);
        const auto found = clicksIn (out, 0.3f);
        double most = found.size() >= 3 ? 0.0 : 1.0e6;

        for (auto c : found)
            most = std::max (most, std::abs (std::remainder (start + (double) c, 24000.0)));

        return most;
    };

    node.setSlot (0, clicks);
    node.setSlot (1, clicks);
    node.setSlotSync (1, false);
    node.waitUntilRendered (5000);
    node.setLaunch (Launch::bar);

    transport.start();
    node.launch (0);
    check ("in time to begin with", worst (400) < 30.0);

    // Not run, as when bypassed, while the Transport goes on
    transport.advance (100000 + 77);
    check ("bypassed for a while, then on: back on the beat", worst (400) < 60.0);
    checkNear ("and where it would have been in its two bars", node.getPlayPosition(), std::fmod (transport.ppq, 8.0) / 8.0, 0.002);

    // Not synced, it plays on past the Transport; one synced, launched then, isn't left waiting
    node.launch (1);
    play (node, &transport, 100);
    transport.playing = false;
    play (node, &transport, 40);
    check ("not synced: plays on", node.getPlayingSlot() == 1);
    node.launch (0);
    play (node, &transport, 400);
    check ("launched over it with the Transport stopped: plays by the next bar", node.getPlayingSlot() == 0 && node.getQueuedSlot() < 0);

    // Not synced, and the Transport started again; then synced
    node.launch (1);
    play (node, &transport, 10);
    transport.start();
    transport.advance (50000);
    play (node, &transport, 60);
    transport.playing = false;
    play (node, &transport, 20);
    transport.start();
    play (node, &transport, 60);
    node.setSlotSync (1, true);
    node.waitUntilRendered (5000);
    play (node, &transport, 10);
    check ("synced after the Transport started again: on the beat", worst (400) < 60.0);
    node.stop();
    play (node, &transport, 40);

    // A slot emptied straight after it's launched isn't left waiting
    node.launch (0);
    node.setSlot (0, {});
    play (node, &transport, 40);
    check ("emptied as it's launched: nothing waits", ! node.isActive());

    // One kept over another: what was drawn of the other goes
    node.setSlot (2, steady);
    node.waitUntilRendered (5000);
    const auto before = node.getOverview (2);
    node.cue (clicks);
    node.waitUntilRendered (5000);
    node.keepInSlot (2, clicks);
    check ("kept in a slot: not drawn as the loop it replaced", before != nullptr && node.getOverview (2) != before);
    node.waitUntilRendered (5000);
    check ("kept in a slot: drawn as itself", node.getOverview (2) != nullptr && node.getSlot (2).loop == clicks);

    // Paused past the end of the part that's then chosen: from the part's start
    node.setSlotSync (LoopPlayerNode::auditionSlot, false);
    node.audition (clicks);
    node.waitUntilRendered (5000);
    play (node, &transport, 600);
    node.pause();
    play (node, &transport, 40);
    const auto paused = node.getPausedPosition();
    node.setSlotRange (LoopPlayerNode::auditionSlot, 0.0, 0.25);
    node.waitUntilRendered (5000);
    node.resume();
    play (node, &transport, 1);
    check ("paused past the part that plays now: from its start", paused > 0.3 && node.getPlayPosition() >= 0.0f && node.getPlayPosition() < 0.05f);
    node.setPlayHead (nullptr);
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
        check ("Stop/Play: plays the slot again", node.getPlayingSlot() == 3);
        pressed (node.getStopPlayParameter());

        // The slot is what the controls are on, so it plays again, until the browser's loop is chosen
        node.setChosenLoop (untimed);
        pressed (node.getStopPlayParameter());
        check ("Stop/Play: the slot the controls are on, over the browser's loop", node.getPlayingSlot() == 3);
        pressed (node.getStopPlayParameter());
        node.cue (untimed);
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
    {
        // A library in the home folder: saved from ~, without the user's name, and in full again once loaded
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        LoopPlayerNode sharer, receiver;
        auto atHome = drums;
        atHome.root = home + "/Curve test, not there";
        sharer.setSlot (0, atHome);
        sharer.getBrowserState().setProperty ("root", atHome.root, nullptr);
        juce::MemoryBlock shared;
        sharer.getStateInformation (shared);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (shared.getData(), (int) shared.getSize());
        check ("state: no home folder in it", xml != nullptr && ! xml->toString().contains (home + "/"));
        receiver.setStateInformation (shared.getData(), (int) shared.getSize());
        check ("state: the folder in full once loaded", receiver.getSlot (0).loop == atHome && receiver.getBrowserState()["root"].toString() == atHome.root);
    }
    check ("state: the loop chosen is ready to play", restored.getSlot (LoopPlayerNode::auditionSlot).loop == untimed);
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
    testNoStaleLoop (folder);
    testPartAndTime (folder);
    testPause (folder);
    testKeepsTheBeat (folder);
    folder.deleteRecursively();

    if (failures == 0)
        std::printf ("All passed\n");
    else
        std::printf ("%d failed\n", failures);

    return failures == 0 ? 0 : 1;
}
