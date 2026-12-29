/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/


#include "LoopPlayerNode.h"
#include "SavedPath.h"
#include "FileResampler.h"
#include "AudioWake.h"
#include "../Loops/LoopNames.h"
#include "../Loops/LoopRender.h"

namespace
{
    constexpr double crossfadeSeconds = 0.01;       // between loops, and to a new render
    constexpr double fadeInSeconds = 0.0005;        // a loop started part way through: short, as it's
                                                    // usually on a beat, where a hit is
    constexpr double snapSeconds = 0.02;            // drift put right where a cycle comes round

    constexpr float times[] { 0.5f, 1.0f, 2.0f };   // the Time parameter's choices
    int timeIndex (float time)                      { return time < 0.75f ? 0 : time > 1.5f ? 2 : 1; }

    juce::String slotName (int index)               { return "Slot " + juce::String (index + 1); }
}

juce::File LoopPlayerNode::Loop::getFile() const
{
    return juce::File::isAbsolutePath (root) && path.isNotEmpty() ? juce::File (root).getChildFile (path) : juce::File();
}

/** A loop's tempo, or none if no loop could have it: a damaged preset's or file's could ask for more
    memory than there is. */
static double saneTempo (double bpm)
{
    return bpm >= 1.0 && bpm <= 1000.0 ? bpm : 0.0;
}

//==============================================================================
/** Reads slots' loops and renders them, one at a time, the one playing or waiting first. Keeps each
    slot's loop as read (resampled to the session's rate) and its onsets, so a new tempo only
    renders again. */
class LoopPlayerNode::Worker final : public juce::Thread
{
public:
    explicit Worker (LoopPlayerNode& n) : juce::Thread ("Curve Loop Player"), node (n)
    {
        formats.registerBasicFormats();
    }

    void stop()
    {
        signalThreadShouldExit();
        {
            const std::lock_guard<std::mutex> lock (node.jobsLock);
        }
        node.jobsChanged.notify_all();
        stopThread (10000);
    }

    /** Whether every job asked for is done. Call with jobsLock held. */
    bool idle() const
    {
        if (busy)
            return false;

        for (size_t i = 0; i < done.size(); ++i)
            if (done[i] != node.jobs[i].generation)
                return false;

        return true;
    }

private:
    struct Source
    {
        juce::String key;                       // the file, its size, time and the rate
        juce::int64 id = 0;
        LoopRender::Channels audio;
        double seconds = 0;
        std::vector<size_t> onsets;
        double beats = 0;                       // the cycle the method was chosen for, and the kind
        int kind = 0;
        LoopRender::Method method = LoopRender::Method::slices;
        std::shared_ptr<const Overview> overview;

        // The part of it that plays, if not the whole: which samples, and its own onsets
        size_t cutStart = 0, cutEnd = 0;
        LoopRender::Channels cut;
        std::vector<size_t> cutOnsets;
    };

    /** Its loudest sample in each of many steps through `length` samples: silence past its end. */
    static std::shared_ptr<const Overview> draw (const Source& source, double length, double beats)
    {
        constexpr int steps = 1200;
        auto o = std::make_shared<Overview>();
        o->seconds = source.seconds;
        o->beats = beats;
        o->peaks.assign ((size_t) steps, 0.0f);
        const auto have = LoopRender::lengthOf (source.audio);

        for (int s = 0; s < steps; ++s)
        {
            const auto from = (size_t) (length * s / steps);
            const auto to = juce::jmin (have, juce::jmax (from + 1, (size_t) (length * (s + 1) / steps)));

            for (const auto& channel : source.audio)
                for (auto i = from; i < to; ++i)
                    o->peaks[(size_t) s] = juce::jmax (o->peaks[(size_t) s], std::abs (channel[i]));
        }

        return o;
    }

    /** Takes a part of a loop, `start` to `end` samples, to be played round and round: a moment of
        what follows it, fading, goes on past its end, for the renderers to lay over its start. */
    static void takePart (Source& source, size_t start, size_t end, double rate)
    {
        if (source.cutStart == start && source.cutEnd == end && ! source.cut.empty())
            return;

        const auto length = LoopRender::lengthOf (source.audio);
        const auto fade = (size_t) juce::jmax (1.0, 0.003 * rate), in = (size_t) juce::jmax (1.0, 0.0005 * rate);
        source.cutStart = start;
        source.cutEnd = end;
        source.cut.assign (source.audio.size(), std::vector<float> (end - start, 0.0f));

        for (size_t c = 0; c < source.audio.size(); ++c)
        {
            auto& part = source.cut[c];
            const auto& whole = source.audio[c];

            for (size_t i = start; i < end && i < length; ++i)
                part[i - start] = whole[i];

            for (size_t i = 0; i < in && i < part.size() && start > 0; ++i)
                part[i] *= (float) (i + 1) / (float) (in + 1);

            for (size_t i = 0; i < fade && end + i < length; ++i)
                part.push_back (whole[end + i] * (1.0f - (float) (i + 1) / (float) (fade + 1)));
        }

        source.cutOnsets = LoopRender::detectOnsets (source.cut, rate);
    }

    LoopPlayerNode& node;
    juce::AudioFormatManager formats;
    std::array<Source, (size_t) numSlots + 1> sources;
    std::array<juce::uint64, (size_t) numSlots + 1> done {};
    bool busy = false;
    juce::int64 nextSourceId = 1;

    // The playing or waiting slot first, then the audition, then the rest in order
    int pick() const
    {
        const int first[] { node.playingSlot.load(), node.queuedSlot.load(), auditionSlot };

        for (auto s : first)
            if (s >= 0 && done[(size_t) s] != node.jobs[(size_t) s].generation)
                return s;

        for (int s = 0; s <= numSlots; ++s)
            if (done[(size_t) s] != node.jobs[(size_t) s].generation)
                return s;

        return -1;
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            int slot = -1;
            Job job;

            {
                std::unique_lock<std::mutex> lock (node.jobsLock);
                node.jobsChanged.wait (lock, [this] { return threadShouldExit() || pick() >= 0; });

                if (threadShouldExit())
                    return;

                slot = pick();
                job = node.jobs[(size_t) slot];
                busy = true;
            }

            auto result = make (slot, job);

            {
                const std::lock_guard<std::mutex> lock (node.jobsLock);
                done[(size_t) slot] = job.generation;
                busy = false;
                node.results.push_back (std::move (result));
            }

            node.triggerAsyncUpdate();
        }
    }

    // A file with the same name and size elsewhere in the root, where it may have moved
    juce::File findMoved (const juce::File& root, const juce::String& name, juce::int64 size)
    {
        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit())
                break;

            if (entry.getFile().getFileName() == name && (size <= 0 || entry.getFileSize() == size))
                return entry.getFile();
        }

        return {};
    }

    bool read (Source& source, const juce::File& file, double rate)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        // A rate no real file has (a damaged header) would ask for more memory than there is
        if (reader == nullptr || reader->lengthInSamples <= 0 || ! (reader->sampleRate > 0.0)
            || reader->sampleRate > maxFileRate || reader->numChannels == 0)
            return false;

        // Too long to play as a loop: known from the header, before reading any of it
        const auto fileRate = reader->sampleRate;

        if ((double) reader->lengthInSamples / fileRate > longestSeconds)
        {
            source.seconds = (double) reader->lengthInSamples / fileRate;
            return true;
        }

        const auto length = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> buffer (2, length);
        buffer.clear();

        if (! reader->read (&buffer, 0, length, 0, true, reader->numChannels > 1))
            return false;

        if (reader->numChannels == 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, length);

        source.seconds = length / fileRate;
        source.audio.assign (2, {});

        if (std::abs (fileRate - rate) < 0.5)
        {
            for (int c = 0; c < 2; ++c)
                source.audio[(size_t) c].assign (buffer.getReadPointer (c), buffer.getReadPointer (c) + length);
        }
        else
        {
            // To the session's rate, so it keeps its own pitch
            const auto ratio = fileRate / rate;
            const auto outLength = (size_t) std::ceil (length / ratio);

            for (int c = 0; c < 2; ++c)
            {
                auto& out = source.audio[(size_t) c];
                out.assign (outLength, 0.0f);
                FileResampler::resample (buffer.getReadPointer (c), length, ratio, out.data(), (int) outLength);
            }
        }

        return true;
    }

    Result make (int slot, const Job& job)
    {
        Result result;
        result.slot = slot;
        result.generation = job.generation;

        if (job.loop.isEmpty())
            return result;

        auto file = job.loop.getFile();

        if (! file.existsAsFile())
        {
            const juce::File root (job.loop.root);

            if (! juce::File::isAbsolutePath (job.loop.root) || ! root.isDirectory())
            {
                result.status.state = SlotState::missing;
                result.status.problem = "Its folder isn't connected";
                return result;
            }

            const auto found = findMoved (root, file.getFileName(), job.loop.size);
            result.searched = true;

            if (found == juce::File())
            {
                result.status.state = SlotState::missing;
                result.status.problem = "Not found in its folder";
                return result;
            }

            file = found;
            result.movedTo = found.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        }

        auto& source = sources[(size_t) slot];
        const auto key = file.getFullPathName() + "|" + juce::String (file.getSize()) + "|"
                       + juce::String (file.getLastModificationTime().toMilliseconds()) + "|" + juce::String (job.rate);

        if (source.key != key)
        {
            source = {};

            if (! read (source, file, job.rate))
            {
                result.status.state = SlotState::failed;
                result.status.problem = "It can't be read";
                return result;
            }

            if (source.seconds > longestSeconds)
            {
                source = {};
                result.status.state = SlotState::failed;
                result.status.problem = "Too long to play as a loop";
                return result;
            }

            source.key = key;
            source.id = nextSourceId++;
            source.beats = -1;
        }

        auto render = std::make_unique<Render>();
        render->source = source.id;
        render->tempo = job.tempo;
        render->semitones = job.semitones;
        render->loop = job.loopId;
        result.status.semitones = job.semitones;
        LoopRender::Channels out;

        const auto loopTempo = saneTempo (job.loop.tempo);
        const auto beats = LoopRender::cycleBeats (source.seconds, loopTempo, job.loop.beatsPerBar);
        const auto ratio = LoopRender::ratioOf (job.semitones);
        const bool retuned = std::abs (job.semitones) > 1.0e-4;

        const auto speed = juce::jlimit ((double) slowest, (double) fastest, job.speed);
        const bool synced = job.sync && beats > 0 && job.tempo > 0;
        const auto time = synced ? job.time : 1.0;
        result.status.synced = synced;
        result.status.speed = synced ? job.tempo * time / loopTempo : speed;

        // The whole loop, in samples: its beats at its own tempo, or its length
        const bool hasTempo = beats > 0 && loopTempo > 0;
        const auto whole = hasTempo ? beats * 60.0 / loopTempo * job.rate : (double) LoopRender::lengthOf (source.audio);

        if (source.overview == nullptr || ! juce::approximatelyEqual (source.overview->beats, hasTempo ? beats : 0.0))
            source.overview = draw (source, whole, hasTempo ? beats : 0.0);

        result.overview = source.overview;

        // The part of it that plays
        const auto least = juce::jmin (1.0, shortestPart * job.rate / juce::jmax (1.0, whole));
        const auto partStart = juce::jlimit (0.0, 1.0 - least, job.rangeStart);
        const auto partEnd = juce::jlimit (partStart + least, 1.0, job.rangeEnd);
        const bool part = partStart > 0.0 || partEnd < 1.0;
        const auto share = partEnd - partStart;
        const auto cycle = whole * share;
        render->partStart = partStart;
        render->partEnd = partEnd;

        if (part)
            takePart (source, (size_t) std::llround (whole * partStart), (size_t) std::llround (whole * partEnd), job.rate);

        const auto& audio = part ? source.cut : source.audio;

        if (! hasTempo)
        {
            // No tempo: at its own speed, or faster or slower, and retuned, by Stretch
            const auto outLength = (size_t) juce::jmax ((juce::int64) 1, (juce::int64) std::llround (cycle / speed));
            out = part || retuned || std::abs (speed - 1.0) > 1.0e-4 ? LoopRender::renderStretch (audio, cycle, outLength, job.rate, ratio)
                                                                     : audio;
            render->tempo = 0;
            result.status.rendering = Rendering::ownSpeed;
        }
        else
        {
            if (! juce::approximatelyEqual (source.beats, beats) || source.kind != job.loop.kind)
            {
                const auto kind = (Loops::Kind) job.loop.kind;

                if (source.onsets.empty())
                    source.onsets = LoopRender::detectOnsets (source.audio, job.rate);

                const auto stats = LoopRender::measureSlices (source.audio, source.onsets, beats);
                source.method = LoopRender::chooseMethod (kind == Loops::Kind::pitched, Loops::isDrumKind (kind), stats);
                source.beats = beats;
                source.kind = job.loop.kind;
            }

            // Synced, at the Transport's tempo (or half or twice it); otherwise at its own, times the speed
            const auto tempo = synced ? job.tempo * time : loopTempo * speed;
            auto playedBeats = beats * share;

            // Whole beats exactly, so they keep to the bars
            if (const auto rounded = std::round (playedBeats); std::abs (playedBeats - rounded) < 1.0e-6)
                playedBeats = rounded;

            // Its tempo's wrong, most likely: slowed down this much, it would take more memory than there is
            if (playedBeats * 60.0 / tempo > longestRender)
            {
                result.status.state = SlotState::failed;
                result.status.problem = "Too long to play at this tempo";
                return result;
            }

            const auto outLength = (size_t) juce::jmax ((juce::int64) 1, (juce::int64) std::llround (playedBeats * 60.0 / tempo * job.rate));
            out = LoopRender::render (source.method, audio, cycle, part ? source.cutOnsets : source.onsets, outLength, job.rate, ratio);
            render->beats = synced ? playedBeats / time : 0.0;
            render->tempo = synced ? job.tempo : 0.0;
            result.status.rendering = source.method == LoopRender::Method::slices ? Rendering::slices : Rendering::stretch;
            result.status.beats = playedBeats / time;
        }

        const auto length = (int) LoopRender::lengthOf (out);

        if (length <= 0)
        {
            result.status.state = SlotState::failed;
            result.status.problem = "It's empty";
            return result;
        }

        render->audio.setSize (2, length);

        for (int c = 0; c < 2; ++c)
            render->audio.copyFrom (c, 0, out[(size_t) juce::jmin (c, (int) out.size() - 1)].data(), length);

        result.render = std::move (render);
        result.status.state = SlotState::ready;
        return result;
    }
};

//==============================================================================
LoopPlayerNode::LoopPlayerNode()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    InternalParameter::Options levelOptions;
    levelOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    levelOptions.textToValue = [] (const juce::String& t) { return t.getFloatValue() / 100.0f; };
    auto levelP = std::make_unique<InternalParameter> ("level", "Level", juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, levelOptions);
    levelParam = levelP.get();
    addHostedParameter (std::move (levelP));

    juce::StringArray slotNames;
    for (int i = 0; i < numSlots; ++i)
        slotNames.add (slotName (i));

    auto slotP = InternalParameter::makeChoice ("slot", "Slot", slotNames, 0);
    slotParam = slotP.get();
    addHostedParameter (std::move (slotP));

    // Each acts when set on, then goes back off, so a footswitch's toggles and presses both work
    const auto addTrigger = [this] (const char* id, const char* name, InternalParameter*& p)
    {
        auto param = InternalParameter::makeBool (id, name, false, false);
        p = param.get();
        addHostedParameter (std::move (param));
    };

    addTrigger ("next", "Next Slot", nextParam);
    addTrigger ("previous", "Previous Slot", previousParam);
    addTrigger ("stop", "Stop/Play", stopParam);

    auto launchP = InternalParameter::makeChoice ("launch", "Launch", { "Bar", "Beat", "Immediately" }, 2);
    launchParam = launchP.get();
    addHostedParameter (std::move (launchP));

    InternalParameter::Options pitchOptions;
    pitchOptions.label = "st";
    pitchOptions.valueToText = [] (float v) { const auto n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n) + " st"; };
    pitchOptions.textToValue = [] (const juce::String& t) { return (float) t.getIntValue(); };
    auto pitchP = std::make_unique<InternalParameter> ("pitch", "Pitch", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, pitchOptions);
    pitchParam = pitchP.get();
    addHostedParameter (std::move (pitchP));

    InternalParameter::Options speedOptions;
    speedOptions.label = "%";
    speedOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    speedOptions.textToValue = [] (const juce::String& t) { return t.getFloatValue() / 100.0f; };
    auto speedP = std::make_unique<InternalParameter> ("speed", "Speed", juce::NormalisableRange<float> (slowest, fastest, 0.01f), 1.0f, speedOptions);
    speedParam = speedP.get();
    addHostedParameter (std::move (speedP));

    auto syncP = InternalParameter::makeBool ("sync", "Sync", true);
    syncParam = syncP.get();
    addHostedParameter (std::move (syncP));

    // One for each slot, so a pad can play it
    for (int i = 0; i < numSlots; ++i)
    {
        const auto number = juce::String (i + 1);
        addTrigger (("playSlot" + number).toRawUTF8(), ("Play Slot " + number).toRawUTF8(), playSlotParams[(size_t) i]);
        playSlotParams[(size_t) i]->addListener (this);
    }

    auto timeP = InternalParameter::makeChoice ("time", "Time", { "Half-Time", "Normal", "Double-Time" }, 1);
    timeParam = timeP.get();
    addHostedParameter (std::move (timeP));

    addTrigger ("playPause", "Play/Pause", playPauseParam);

    for (auto* p : { slotParam, nextParam, previousParam, stopParam, playPauseParam, pitchParam, speedParam, syncParam, timeParam })
        p->addListener (this);

    for (auto& l : levels)
        l.store (1.0f);

    worker = std::make_unique<Worker> (*this);
    worker->startThread (juce::Thread::Priority::low);
    startTimerHz (20);
}

LoopPlayerNode::~LoopPlayerNode()
{
    stopTimer();
    cancelPendingUpdate();

    for (auto* p : { slotParam, nextParam, previousParam, stopParam, playPauseParam, pitchParam, speedParam, syncParam, timeParam })
        p->removeListener (this);

    for (auto* p : playSlotParams)
        p->removeListener (this);

    worker->stop();
    worker = nullptr;
    results.clear();

    for (auto& p : published)
        delete p.exchange (nullptr);

    freeRetired (true);
}

//==============================================================================
const LoopPlayerNode::Slot& LoopPlayerNode::getSlot (int index) const
{
    return slots[(size_t) juce::jlimit (0, numSlots, index)];
}

LoopPlayerNode::SlotStatus LoopPlayerNode::getSlotStatus (int index) const
{
    return statuses[(size_t) juce::jlimit (0, numSlots, index)];
}

std::shared_ptr<const LoopPlayerNode::Overview> LoopPlayerNode::getOverview (int index) const
{
    return overviews[(size_t) juce::jlimit (0, numSlots, index)];
}

void LoopPlayerNode::setSlot (int index, const Loop& loop)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots))
        return;

    if (auto& slot = slots[(size_t) index]; slot.loop != loop)
    {
        slot.rangeStart = 0.0;
        slot.rangeEnd = 1.0;
    }

    assign (index, loop);
}

void LoopPlayerNode::keepInSlot (int index, const Loop& loop)
{
    if (! juce::isPositiveAndBelow (index, numSlots) || loop.isEmpty())
        return;

    const auto& list = slots[(size_t) auditionSlot];
    auto& slot = slots[(size_t) index];
    const auto ownLevel = slot.level;
    const auto ownLoop = slot.loop;
    const bool same = list.loop == loop;
    slot = list;
    slot.level = ownLevel;
    slot.loop = ownLoop;        // assign() replaces it, and clears what was drawn of it

    if (! same)
    {
        slot.rangeStart = 0.0;
        slot.rangeEnd = 1.0;
    }

    assign (index, loop);

    if (index == getControlSlot())
        showControlsOf (index);
}

void LoopPlayerNode::cue (const Loop& loop)
{
    if (loop.isEmpty() || isActive())
        return;

    // Another loop than the one paused: that one's let go of
    if (const auto paused = getPausedSlot(); paused >= 0 && (paused != auditionSlot || slots[(size_t) auditionSlot].loop != loop))
        stop();

    editedSlot = -1;
    lastLaunched = auditionSlot;

    if (slots[(size_t) auditionSlot].loop != loop)
        setSlot (auditionSlot, loop);
    else
        refreshSlot (auditionSlot, loop);

    showControlsOf (auditionSlot);
    sendChangeMessage();
}

void LoopPlayerNode::emptySlots()
{
    for (int i = 0; i < numSlots; ++i)
        if (! slots[(size_t) i].loop.isEmpty())
            setSlot (i, {});
}

void LoopPlayerNode::editSlot (int index)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || slots[(size_t) index].loop.isEmpty())
        return;

    editedSlot = index;
    showControlsOf (index);
    sendChangeMessage();
}

// Its loop, replaced: read and rendered, with the slot's settings as they are
void LoopPlayerNode::assign (int index, const Loop& loop)
{
    auto& slot = slots[(size_t) index];

    if (slot.loop != loop)
        overviews[(size_t) index] = nullptr;

    slot.loop = loop;
    statuses[(size_t) index] = {};
    ++wantedLoops[(size_t) index];

    if (loop.isEmpty() && editedSlot == index)
        editedSlot = -1;

    if (loop.isEmpty())
    {
        // Emptied: it stops, if it's playing, or was just asked to
        send ({ Command::stop, index });

        retire (published[(size_t) index].exchange (nullptr));
    }
    else
    {
        statuses[(size_t) index].state = SlotState::loading;
    }

    requestRender (index);
    sendChangeMessage();
}

void LoopPlayerNode::refreshSlot (int index, const Loop& loop)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots))
        return;

    auto& current = slots[(size_t) index].loop;

    if (current != loop || loop.isEmpty())
        return;

    if (std::abs (current.tempo - loop.tempo) < 1.0e-6 && current.beatsPerBar == loop.beatsPerBar && current.kind == loop.kind
        && current.keyRoot == loop.keyRoot && current.keyMinor == loop.keyMinor && std::abs (current.kickNote - loop.kickNote) < 1.0e-6)
        return;

    // Kept where it was found (a moved file's new place); what's known of it taken
    const auto path = current.path;
    current = loop;
    current.path = path;
    requestRender (index);
    sendChangeMessage();
}

void LoopPlayerNode::setSlotPitch (int index, int semitones, float cents)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots))
        return;

    auto& slot = slots[(size_t) index];
    semitones = juce::jlimit (-12, 12, semitones);
    cents = juce::jlimit (-50.0f, 50.0f, cents);

    if (slot.semitones == semitones && std::abs (slot.cents - cents) < 0.01f)
        return;

    slot.semitones = semitones;
    slot.cents = cents;

    if (! slot.loop.isEmpty())
        requestRender (index);

    if (index == getControlSlot())
        showControlsOf (index);

    sendChangeMessage();
}

void LoopPlayerNode::setSlotFollow (int index, bool follow)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || slots[(size_t) index].follow == follow)
        return;

    slots[(size_t) index].follow = follow;

    if (! slots[(size_t) index].loop.isEmpty())
        requestRender (index);

    sendChangeMessage();
}

double LoopPlayerNode::getEffectiveSemitones (int index) const
{
    const auto& slot = slots[(size_t) juce::jlimit (0, numSlots, index)];
    double shift = slot.semitones + slot.cents / 100.0;

    if (! slot.follow || slot.loop.isEmpty())
        return shift;

    const auto kind = (Loops::Kind) slot.loop.kind;

    // The nearest way, up to six semitones either side
    auto nearest = [] (double d)
    {
        d = std::fmod (d, 12.0);
        if (d < -6.0) d += 12.0;
        if (d >= 6.0) d -= 12.0;
        return d;
    };

    if (Loops::isDrumKind (kind))
    {
        if (kickTarget >= 0 && slot.loop.kickNote > 0)
            shift += nearest (kickTarget - slot.loop.kickNote);
    }
    else if (songKeyRoot >= 0 && slot.loop.keyRoot >= 0)
    {
        // A minor loop in a major song (or the other way) goes to the song's relative key
        auto from = slot.loop.keyRoot;

        if (slot.loop.keyMinor && ! songKeyMinor)
            from = (from + 3) % 12;
        else if (! slot.loop.keyMinor && songKeyMinor)
            from = (from + 9) % 12;

        shift += nearest (songKeyRoot - from);
    }

    return shift;
}

void LoopPlayerNode::setSongKey (int root, bool minor)
{
    root = root < 0 ? -1 : root % 12;

    if (root == songKeyRoot && minor == songKeyMinor)
        return;

    songKeyRoot = root;
    songKeyMinor = minor;

    for (int s = 0; s <= numSlots; ++s)
        if (! slots[(size_t) s].loop.isEmpty() && ! Loops::isDrumKind ((Loops::Kind) slots[(size_t) s].loop.kind))
            requestRender (s);

    sendChangeMessage();
}

void LoopPlayerNode::setKickTarget (int pitchClass)
{
    pitchClass = pitchClass < 0 ? -1 : pitchClass % 12;

    if (pitchClass == kickTarget)
        return;

    kickTarget = pitchClass;

    for (int s = 0; s <= numSlots; ++s)
        if (! slots[(size_t) s].loop.isEmpty() && Loops::isDrumKind ((Loops::Kind) slots[(size_t) s].loop.kind))
            requestRender (s);

    sendChangeMessage();
}

int LoopPlayerNode::getControlSlot() const
{
    if (editedSlot >= 0)
        return editedSlot;

    if (const auto playing = getPlayingSlot(); playing >= 0)
        return playing;

    if (const auto queued = getQueuedSlot(); queued >= 0)
        return queued;

    return lastLaunched;
}

void LoopPlayerNode::setSlotSync (int index, bool sync)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || slots[(size_t) index].sync == sync)
        return;

    slots[(size_t) index].sync = sync;

    if (! slots[(size_t) index].loop.isEmpty())
        requestRender (index);

    if (index == getControlSlot())
        showControlsOf (index);

    sendChangeMessage();
}

void LoopPlayerNode::setSlotSpeed (int index, float speed)
{
    speed = juce::jlimit (slowest, fastest, speed);

    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || std::abs (slots[(size_t) index].speed - speed) < 1.0e-4f)
        return;

    slots[(size_t) index].speed = speed;

    // Synced, the speed waits until it isn't
    if (! slots[(size_t) index].loop.isEmpty() && ! (slots[(size_t) index].sync && slots[(size_t) index].loop.tempo > 0.0))
        requestRender (index);

    if (index == getControlSlot())
        showControlsOf (index);

    sendChangeMessage();
}

void LoopPlayerNode::setSlotTime (int index, float time)
{
    time = times[timeIndex (time)];

    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || juce::approximatelyEqual (slots[(size_t) index].time, time))
        return;

    slots[(size_t) index].time = time;

    if (! slots[(size_t) index].loop.isEmpty() && slots[(size_t) index].sync && slots[(size_t) index].loop.tempo > 0.0)
        requestRender (index);

    if (index == getControlSlot())
        showControlsOf (index);

    sendChangeMessage();
}

void LoopPlayerNode::setSlotRange (int index, double start, double end)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots))
        return;

    auto& slot = slots[(size_t) index];
    start = juce::jlimit (0.0, 1.0, start);
    end = juce::jlimit (start, 1.0, end);

    // No shorter than plays, so what's saved and shown is what's heard
    if (const auto& overview = overviews[(size_t) index]; overview != nullptr && overview->seconds > 0.0)
    {
        const auto least = juce::jmin (1.0, shortestPart / overview->seconds);
        start = juce::jmin (start, 1.0 - least);
        end = juce::jmax (end, start + least);
    }

    if (std::abs (slot.rangeStart - start) < 1.0e-9 && std::abs (slot.rangeEnd - end) < 1.0e-9)
        return;

    slot.rangeStart = start;
    slot.rangeEnd = end;

    if (! slot.loop.isEmpty())
        requestRender (index);

    sendChangeMessage();
}

// The parameters show the slot they act on, without acting
void LoopPlayerNode::showControlsOf (int slot)
{
    const auto& shown = slots[(size_t) juce::jlimit (0, numSlots, slot)];
    const std::pair<InternalParameter*, float> values[] {
        { pitchParam, pitchParam->getRange().convertTo0to1 ((float) shown.semitones) },
        { speedParam, speedParam->getRange().convertTo0to1 (shown.speed) },
        { syncParam, shown.sync ? 1.0f : 0.0f },
        { timeParam, timeParam->getRange().convertTo0to1 ((float) timeIndex (shown.time)) } };

    settingControlsQuietly = true;

    for (const auto& [param, value] : values)
        if (std::abs (param->getValue() - value) > 1.0e-6f)
            param->setValueNotifyingHost (value);

    settingControlsQuietly = false;
}

void LoopPlayerNode::setSlotLevel (int index, float newLevel)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots))
        return;

    slots[(size_t) index].level = juce::jlimit (0.0f, 1.0f, newLevel);
    levels[(size_t) index].store (slots[(size_t) index].level);
}

void LoopPlayerNode::launch (int index)
{
    if (! juce::isPositiveAndNotGreaterThan (index, numSlots) || slots[(size_t) index].loop.isEmpty())
        return;

    if (index < numSlots)
        slotParam->setValue (slotParam->getRange().convertTo0to1 ((float) index));

    editedSlot = -1;
    lastLaunched = index;
    showControlsOf (index);
    Curve::AudioWake::request();
    send ({ Command::launch, index });
    sendChangeMessage();
}

void LoopPlayerNode::stop()
{
    pausedSlot.store (-1);
    send ({ Command::stop, -1 });
    sendChangeMessage();
}

void LoopPlayerNode::playOrStopSlot (int index)
{
    if (getPlayingSlot() == index || getQueuedSlot() == index)
        stop();
    else if (getPausedSlot() == index)
        resume();
    else
        launch (index);
}

void LoopPlayerNode::pause()
{
    const auto playing = getPlayingSlot();

    if (playing < 0)
        return;

    lastLaunched = playing;     // not one that was waiting to take over from it
    send ({ Command::pause, playing });
    sendChangeMessage();
}

void LoopPlayerNode::resume()
{
    const auto paused = getPausedSlot();

    if (paused < 0)
        return;

    lastLaunched = paused;
    Curve::AudioWake::request();
    send ({ Command::resume, paused });
    sendChangeMessage();
}

void LoopPlayerNode::playOrPause()
{
    if (getPlayingSlot() >= 0)
        pause();
    else if (! isActive() && getPausedSlot() >= 0)
        resume();
    else
        playOrStop();
}

void LoopPlayerNode::playOrStop()
{
    if (isActive())
        stop();
    else if (const auto slot = getControlSlot(); slot < numSlots && ! slots[(size_t) slot].loop.isEmpty())
        launch (slot);
    else if (! audition (chosenLoop))
        launch (getSelectedSlot());
}

void LoopPlayerNode::step (int delta)
{
    // From the last one chosen, even if it's still waiting for the bar: pressed twice, it moves two on
    const auto from = getSelectedSlot();

    for (int i = 1; i <= numSlots; ++i)
    {
        const auto s = ((from + delta * i) % numSlots + numSlots) % numSlots;

        if (! slots[(size_t) s].loop.isEmpty())
        {
            launch (s);
            return;
        }
    }
}

bool LoopPlayerNode::audition (const Loop& loop)
{
    if (loop.isEmpty() || ! loop.getFile().existsAsFile())
        return false;

    // The same loop again: its render is kept, unless what's known of it changed
    if (slots[(size_t) auditionSlot].loop != loop || statuses[(size_t) auditionSlot].state != SlotState::ready)
        setSlot (auditionSlot, loop);
    else
        refreshSlot (auditionSlot, loop);

    editedSlot = -1;
    lastLaunched = auditionSlot;
    showControlsOf (auditionSlot);
    Curve::AudioWake::request();
    send ({ Command::launch, auditionSlot });
    sendChangeMessage();
    return true;
}

void LoopPlayerNode::stopAudition()
{
    if (isAuditioning())
        stop();
}

void LoopPlayerNode::setLaunch (Launch l)
{
    // With a gesture, so MIDI Learn picks it up
    launchParam->beginChangeGesture();
    launchParam->setValueNotifyingHost (launchParam->getRange().convertTo0to1 ((float) l));
    launchParam->endChangeGesture();
}

void LoopPlayerNode::send (Command command)
{
    const auto scope = commandFifo.write (1);

    if (scope.blockSize1 > 0)
        commands[(size_t) scope.startIndex1] = command;
    else if (scope.blockSize2 > 0)
        commands[(size_t) scope.startIndex2] = command;
}

//==============================================================================
void LoopPlayerNode::requestRender (int slot)
{
    {
        const std::lock_guard<std::mutex> lock (jobsLock);
        auto& job = jobs[(size_t) slot];
        job.loop = slots[(size_t) slot].loop;
        job.tempo = renderedTempo;
        job.rate = renderedRate > 0.0 ? renderedRate : currentSampleRate;
        job.semitones = getEffectiveSemitones (slot);
        job.sync = slots[(size_t) slot].sync;
        job.speed = slots[(size_t) slot].speed;
        job.time = slots[(size_t) slot].time;
        job.rangeStart = slots[(size_t) slot].rangeStart;
        job.rangeEnd = slots[(size_t) slot].rangeEnd;
        job.loopId = wantedLoops[(size_t) slot].load();
        job.generation = ++generations[(size_t) slot];
    }

    jobsChanged.notify_all();
}

void LoopPlayerNode::requestAll()
{
    for (int s = 0; s <= numSlots; ++s)
    {
        if (! slots[(size_t) s].loop.isEmpty())
        {
            statuses[(size_t) s].state = SlotState::loading;
            requestRender (s);
        }
    }
}

void LoopPlayerNode::retire (Render* render)
{
    if (render != nullptr)
        retired.push_back ({ render, blocksDone.load() });
}

void LoopPlayerNode::freeRetired (bool all)
{
    const auto blocks = blocksDone.load();

    // The two as one: a render moving from one to the other between the reads would be in
    // neither. Changing as they're read, nothing's freed until next time
    const auto version = usedVersion.load();
    const auto* a = usedMain.load();
    const auto* b = usedOld.load();

    if (! all && ((version & 1) != 0 || usedVersion.load() != version))
        return;

    for (auto it = retired.begin(); it != retired.end();)
    {
        // Once the audio thread has finished the block it might have taken it in, and the one
        // after, it holds it only if it says so
        if (all || (blocks >= it->block + 2 && it->render != a && it->render != b))
        {
            delete it->render;
            it = retired.erase (it);
        }
        else
        {
            ++it;
        }
    }
}

bool LoopPlayerNode::waitUntilRendered (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

    for (;;)
    {
        {
            const std::lock_guard<std::mutex> lock (jobsLock);

            if (worker->idle())
                break;
        }

        if (juce::Time::getMillisecondCounter() > end)
            return false;

        juce::Thread::sleep (2);
    }

    update();
    return true;
}

void LoopPlayerNode::update()
{
    // Before it's shown again, so a move not yet taken isn't put back
    takeControlParameters();

    std::vector<Result> taken;

    {
        const std::lock_guard<std::mutex> lock (jobsLock);
        taken.swap (results);
    }

    bool changed = false;

    for (auto& r : taken)
    {
        const auto s = (size_t) r.slot;

        // Asked for again since: this one's out of date
        if (r.generation != generations[s])
            continue;

        if (r.movedTo.isNotEmpty())
            slots[s].loop.path = r.movedTo;

        statuses[s] = r.status;
        searchedFor[s] = r.searched;

        if (r.overview != nullptr)
            overviews[s] = r.overview;

        // It can't be played: nothing to wait for, and what the slot held before stops
        if (r.status.state == SlotState::failed)
            send ({ Command::stop, r.slot });

        if (r.render != nullptr)
            retire (published[s].exchange (r.render.release()));
        else if (r.status.state != SlotState::empty)
            retire (published[s].exchange (nullptr));

        changed = true;
    }

    // A new tempo: the synced loops rendered again
    if (const auto tempo = transportTempo.load(); std::abs (tempo - renderedTempo) > 1.0e-3)
    {
        renderedTempo = tempo;

        for (int s = 0; s <= numSlots; ++s)
            if (! slots[(size_t) s].loop.isEmpty() && slots[(size_t) s].loop.tempo > 0.0 && slots[(size_t) s].sync)
                requestRender (s);
    }

    // Every few seconds, whether a missing loop is back, or its folder is. The whole folder, which can
    // be large, or on a network, is searched only once each time it's connected
    if (--missingCheckCountdown <= 0)
    {
        missingCheckCountdown = 100;

        for (int s = 0; s <= numSlots; ++s)
        {
            const auto& loop = slots[(size_t) s].loop;
            auto& searched = searchedFor[(size_t) s];

            if (statuses[(size_t) s].state != SlotState::missing || ! juce::File::isAbsolutePath (loop.root))
                continue;

            if (! juce::File (loop.root).isDirectory())
            {
                searched = false;
            }
            else if (! searched || loop.getFile().existsAsFile())
            {
                searched = true;    // asked for, so a long search isn't started over before it's done
                requestRender (s);
            }
        }
    }

    freeRetired (false);

    // What's playing, for the window
    static_assert (numSlots < 100);
    const auto now = (getPlayingSlot() * 100 + getQueuedSlot()) * 100 + getPausedSlot();

    if (changed || now != lastShown)
    {
        lastShown = now;
        showControlsOf (getControlSlot());
        sendChangeMessage();
    }
}

//==============================================================================
void LoopPlayerNode::parameterValueChanged (int index, float newValue)
{
    if (index == pitchParam->getParameterIndex() || index == speedParam->getParameterIndex() || index == syncParam->getParameterIndex()
        || index == timeParam->getParameterIndex())
    {
        // Only the message thread's own setting of them: a move by MIDI meanwhile still counts
        if (settingControlsQuietly.load() && juce::MessageManager::existsAndIsCurrentThread())
            return;

        (index == pitchParam->getParameterIndex() ? pitchMoved : index == speedParam->getParameterIndex() ? speedMoved
            : index == timeParam->getParameterIndex() ? timeMoved : syncMoved).store (true);
    }
    else if (index == slotParam->getParameterIndex())
    {
        chosenSlot.store (juce::roundToInt (slotParam->getRange().convertFrom0to1 (newValue)));
    }
    else
    {
        if (newValue < 0.5f)
            return;

        if (index == nextParam->getParameterIndex())          ++pressedNext;
        else if (index == previousParam->getParameterIndex()) ++pressedPrevious;
        else if (index == stopParam->getParameterIndex())     ++pressedStop;
        else if (index == playPauseParam->getParameterIndex()) ++pressedPlayPause;
        else
        {
            const auto slot = index - playSlotParams[0]->getParameterIndex();   // added one after another

            if (! juce::isPositiveAndBelow (slot, numSlots))
                return;

            ++pressedSlots[(size_t) slot];
        }
    }

    // The audio thread takes what it asks, so it needs the interface back if it was released:
    // asked for on the message thread, as this may be MIDI's or the audio thread
    wakeWanted.store (true);
    triggerAsyncUpdate();
}

// The pitch parameter moved (by MIDI, or the host): the slot it acts on takes its value
void LoopPlayerNode::takeControlParameters()
{
    const auto slot = getControlSlot();

    if (pitchMoved.exchange (false))
        setSlotPitch (slot, juce::roundToInt (pitchParam->get()), slots[(size_t) slot].cents);

    if (speedMoved.exchange (false))
        setSlotSpeed (slot, speedParam->get());

    if (syncMoved.exchange (false))
        setSlotSync (slot, syncParam->get() >= 0.5f);

    if (timeMoved.exchange (false))
        setSlotTime (slot, times[juce::jlimit (0, 2, timeParam->getIndex())]);
}

void LoopPlayerNode::handleAsyncUpdate()
{
    if (wakeWanted.exchange (false))
        Curve::AudioWake::request();

    // Back off, without telling anyone, so the next press sets them on again
    for (auto* p : { nextParam, previousParam, stopParam, playPauseParam })
        p->setValue (0.0f);

    for (auto* p : playSlotParams)
        p->setValue (0.0f);

    if (const auto chosen = chosenSlot.exchange (-1); chosen >= 0)
        launch (chosen);

    takeControlParameters();

    for (int n = pressedNext.exchange (0); n > 0; --n)          next();
    for (int n = pressedPrevious.exchange (0); n > 0; --n)      previous();

    for (int i = 0; i < numSlots; ++i)
        for (int n = pressedSlots[(size_t) i].exchange (0); n > 0; --n)
            playOrStopSlot (i);

    for (int n = pressedStop.exchange (0); n > 0; --n)
        playOrStop();

    for (int n = pressedPlayPause.exchange (0); n > 0; --n)
        playOrPause();

    update();
}

//==============================================================================
void LoopPlayerNode::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    level.reset (currentSampleRate, 0.05);
    level.setCurrentAndTargetValue (levelParam->get());

    // Renders are at the session's rate: a new rate renders them all again
    if (! juce::approximatelyEqual (currentSampleRate, renderedRate))
    {
        main = {};
        old = {};
        publishUsed();
        renderedRate = currentSampleRate;

        for (auto& p : published)
            retire (p.exchange (nullptr));

        requestAll();
    }
}

void LoopPlayerNode::releaseResources() {}

void LoopPlayerNode::publishUsed()
{
    const auto version = usedVersion.load();
    usedVersion.store (version + 1);
    usedMain.store (main.render);
    usedOld.store (old.render);
    usedVersion.store (version + 2);
}

void LoopPlayerNode::fadeOut (Voice& v)
{
    if (v.active())
        v.step = -1.0f / (float) juce::jmax (1.0, crossfadeSeconds * currentSampleRate);
}

void LoopPlayerNode::startVoice (int slot, Render* render, double phaseBeats)
{
    // What was playing fades out under it
    if (main.active())
    {
        old = main;
        fadeOut (old);
    }

    main = {};
    main.render = render;
    main.slot = slot;
    main.level = levels[(size_t) slot].load();

    const auto length = render->audio.getNumSamples();

    if (render->beats > 0.0 && phaseBeats > 0.0)
        main.position = juce::jlimit ((juce::int64) 0, (juce::int64) length - 1,
                                      (juce::int64) std::llround (phaseBeats / render->beats * length) % length);

    // From its start, at once (its first hit intact); part way through, a short fade in
    if (main.position == 0)
    {
        main.gain = 1.0f;
        main.step = 0.0f;
    }
    else
    {
        main.gain = 0.0f;
        main.step = 1.0f / (float) juce::jmax (1.0, fadeInSeconds * currentSampleRate);
    }
}

// From a place in its loop, as a share of the whole; from its start, if that's not in the part that plays now
void LoopPlayerNode::startResumed (int slot, Render* render, double share)
{
    const auto length = render->audio.getNumSamples();
    const auto inPart = (share - render->partStart) / juce::jmax (1.0e-9, render->partEnd - render->partStart);
    const auto through = inPart > 0.0 && inPart < 1.0 ? inPart : 0.0;
    startVoice (slot, render, 0.0);
    main.position = juce::jlimit ((juce::int64) 0, (juce::int64) length - 1, (juce::int64) std::llround (through * length));

    if (main.position > 0)
    {
        main.gain = 0.0f;
        main.step = 1.0f / (float) juce::jmax (1.0, crossfadeSeconds * currentSampleRate);
    }
}

void LoopPlayerNode::renderVoices (juce::AudioBuffer<float>& buffer, int start, int count)
{
    if (count <= 0 || buffer.getNumChannels() <= 0)
        return;

    const bool mono = buffer.getNumChannels() == 1;
    auto* left = buffer.getWritePointer (0);
    auto* right = mono ? nullptr : buffer.getWritePointer (1);

    // Each voice's slot level, eased across the part
    float levelFrom[2], levelStep[2];
    Voice* voices[2] { &main, &old };

    for (int v = 0; v < 2; ++v)
    {
        levelFrom[v] = voices[v]->level;
        levelStep[v] = voices[v]->active() ? (levels[(size_t) juce::jmax (0, voices[v]->slot)].load() - levelFrom[v]) / (float) count : 0.0f;
    }

    for (int i = 0; i < count; ++i)
    {
        const auto gain = level.getNextValue();

        for (int v = 0; v < 2; ++v)
        {
            auto& voice = *voices[v];

            if (! voice.active())
                continue;

            const auto& audio = voice.render->audio;
            const auto length = audio.getNumSamples();
            const auto g = gain * voice.gain * (levelFrom[v] + levelStep[v] * (float) i);
            const auto l = audio.getSample (0, (int) voice.position) * g;
            const auto r = audio.getSample (1, (int) voice.position) * g;

            if (mono)
            {
                left[start + i] += 0.5f * (l + r);
            }
            else
            {
                left[start + i] += l;
                right[start + i] += r;
            }

            if (++voice.position >= length)
                voice.position = 0;

            if (voice.step != 0.0f)
            {
                voice.gain += voice.step;

                if (voice.step > 0.0f && voice.gain >= 1.0f)
                {
                    voice.gain = 1.0f;
                    voice.step = 0.0f;
                }
                else if (voice.step < 0.0f && voice.gain <= 0.0f)
                {
                    voice = {};
                }
            }
        }
    }

    for (int v = 0; v < 2; ++v)
        if (voices[v]->active())
            voices[v]->level = levelFrom[v] + levelStep[v] * (float) count;
}

void LoopPlayerNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();

    // Nothing comes in: what's in the buffer is left from elsewhere in the graph
    buffer.clear();

    // The Transport
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    juce::AudioPlayHead::TimeSignature sig;

    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
        {
            if (const auto b = position->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

            if (const auto t = position->getTimeSignature(); t.hasValue() && t->numerator > 0 && t->denominator > 0)
                sig = *t;

            playing = position->getIsPlaying();
            ppq = position->getPpqPosition().orFallback (0.0);
        }
    }

    transportTempo.store (bpm, std::memory_order_relaxed);
    transportPlaying.store (playing, std::memory_order_relaxed);

    const auto barBeats = sig.numerator * 4.0 / sig.denominator;
    const auto beatBeats = 4.0 / sig.denominator;
    const auto perSample = bpm / 60.0 / currentSampleRate;
    level.setTargetValue (levelParam->get());

    // The Transport starting: what plays (or waits for it) starts again from bar 1 with it. Stopping:
    // what plays stops, and waits for it to start again
    // Loops not synced play on, whatever the Transport does
    const bool mainSynced = main.active() && main.render->beats > 0.0;

    if (playing && ! wasTransportPlaying)
    {
        const auto restart = pendingSlot >= 0 ? pendingSlot : main.active() && main.step >= 0.0f && mainSynced ? main.slot : armedSlot;
        freeRunning = false;
        armedSlot = -1;

        // A loop playing on, not synced, has no place in the bars: synced now, it's from this start
        if (! mainSynced)
            anchor = 0.0;

        if (restart >= 0)
        {
            pendingSlot = restart;
            pendingNow = true;
            pendingBeat = -1.0;
            pendingFrom = -1.0;
        }
    }
    else if (! playing && wasTransportPlaying)
    {
        if (pendingSlot >= 0)
            armedSlot = pendingSlot;
        else if (main.active() && main.step >= 0.0f && ! freeRunning && mainSynced)
            armedSlot = main.slot;

        if (! freeRunning && mainSynced)
            fadeOut (main);

        // One not synced plays on, and the beat with it, for what's launched next to start on
        if (main.active() && main.step >= 0.0f && ! mainSynced)
            freeRunning = true;

        pendingSlot = -1;
        pendingFrom = -1.0;
    }
    else if (playing && std::abs (ppq - expectedPpq) > 0.001 * bpm / 60.0)
    {
        // The Transport went on without this node, which wasn't run meanwhile (bypassed, or muted),
        // or it was moved: what plays goes back to its place in the bars
        if (ppq < expectedPpq)
            anchor = 0.0;

        pendingBeat = -1.0;

        if (main.active() && main.step >= 0.0f && mainSynced)
        {
            const auto slot = main.slot;
            auto* render = main.render;
            main = {};
            startVoice (slot, render, std::fmod (juce::jmax (0.0, ppq - anchor), render->beats));
        }

        old = {};
    }

    wasTransportPlaying = playing;
    expectedPpq = ppq + numSamples * perSample;

    if (playing)
        clock = ppq;

    takeCommands();

    // Another loop put in the slot paused: nothing to go back to
    if (const auto paused = pausedSlot.load(); paused >= 0 && wantedLoops[(size_t) paused].load() != pausedLoop)
        pausedSlot.store (-1);

    // A new render of the playing slot: a new tempo is crossfaded to in place; a new loop put in the
    // slot starts as if chosen
    if (main.active() && main.step >= 0.0f && pendingSlot != main.slot)
    {
        auto* now = published[(size_t) main.slot].load();

        if (now == nullptr)
        {
            fadeOut (main);
            pendingSlot = main.slot;
            pendingNow = false;
            pendingBeat = -1.0;
        }
        else if (now != main.render)
        {
            if (now->source == main.render->source)
            {
                // Synced, its place in the bars; otherwise as far through as it was
                const auto phase = now->beats > 0.0 ? std::fmod (juce::jmax (0.0, clock - anchor), now->beats)
                                                     : (double) main.position * now->audio.getNumSamples() / juce::jmax (1, main.render->audio.getNumSamples());
                const auto slot = main.slot;
                const auto keepAnchor = anchor;
                startVoice (slot, now, now->beats > 0.0 ? phase : 0.0);

                if (now->beats <= 0.0)
                    main.position = juce::jlimit ((juce::int64) 0, (juce::int64) now->audio.getNumSamples() - 1, (juce::int64) phase);

                main.gain = 0.0f;
                main.step = 1.0f / (float) juce::jmax (1.0, crossfadeSeconds * currentSampleRate);
                anchor = keepAnchor;
            }
            else
            {
                pendingSlot = main.slot;
                pendingNow = false;
                pendingBeat = -1.0;
            }
        }
    }

    // A launch: when its render is ready, at the next bar or beat, or at once
    int done = 0;

    if (pendingSlot >= 0)
    {
        // Its own loop's, not one the slot held before it
        if (auto* render = published[(size_t) pendingSlot].load(); render != nullptr && render->loop == wantedLoops[(size_t) pendingSlot].load())
        {
            const bool sounding = main.active() && main.step >= 0.0f;
            int at = -1;

            // Resumed: how far into its part, in beats; from its start, if that's not in the part now
            const bool resumed = pendingFrom >= 0.0;
            const auto inPart = (pendingFrom - render->partStart) / juce::jmax (1.0e-9, render->partEnd - render->partStart);
            auto from = resumed && inPart > 0.0 && inPart < 1.0 ? inPart * render->beats : 0.0;

            if (resumed && ! playing)
            {
                // A clock of its own, from there
                at = 0;
                freeRunning = true;
                clock = from;
            }
            // Not synced: at once
            else if (pendingNow || render->beats <= 0.0 || (! playing && ! freeRunning))
            {
                at = 0;

                // Nothing playing and no Transport: a clock of its own, from here
                if (! playing && (! sounding || ! freeRunning))
                {
                    freeRunning = true;
                    clock = 0.0;
                }
            }
            else
            {
                const auto launchSetting = (Launch) launchParam->getIndex();

                if (launchSetting == Launch::now)
                {
                    at = 0;
                }
                else
                {
                    if (pendingBeat < 0.0)
                    {
                        const auto grid = launchSetting == Launch::bar ? barBeats : beatBeats;
                        pendingBeat = resumed ? juce::jmax (0.0, from + std::ceil ((clock - from - 1.0e-9) / grid) * grid)
                                              : std::ceil ((clock - 1.0e-9) / grid) * grid;
                    }

                    // The first sample at or past the beat, allowing for the clock's rounding
                    const auto ahead = juce::jmax (0.0, std::ceil ((pendingBeat - clock) / perSample - 1.0e-6));

                    if (ahead < (double) numSamples)
                        at = (int) ahead;
                }
            }

            if (at >= 0)
            {
                renderVoices (buffer, 0, at);
                done = at;

                const auto t = clock + at * perSample;
                const auto launchSetting = (Launch) launchParam->getIndex();
                const bool onBar = ! pendingNow && launchSetting == Launch::bar && pendingBeat >= 0.0;

                // A bar launch starts the loop from its top; otherwise it keeps its place in the bars
                // (or the loop it takes over from's, unless it's starting again with the Transport,
                // whose clock isn't the one that loop was playing by)
                if (resumed)
                {
                    // At once, but in time: the nearest place that falls in the beat as it does now
                    if (playing && launchSetting == Launch::now && render->beats > 0.0)
                    {
                        from = std::fmod (from + std::remainder (t - from, beatBeats), render->beats);

                        if (from < 0.0)
                            from += render->beats;
                    }

                    anchor = t - from;
                }
                else if (onBar)
                    anchor = pendingBeat;
                else if (pendingNow || ! (main.active() && main.step >= 0.0f && main.render->beats > 0.0))
                    anchor = std::floor (t / barBeats + 1.0e-9) * barBeats;

                const auto phase = render->beats > 0.0 ? std::fmod (juce::jmax (0.0, t - anchor), render->beats) : 0.0;

                if (resumed)
                    startResumed (pendingSlot, render, render->beats > 0.0 ? render->partStart + from / render->beats * (render->partEnd - render->partStart)
                                                                           : pendingFrom);
                else
                    startVoice (pendingSlot, render, phase);

                pendingFrom = -1.0;
                pendingSlot = -1;
                pendingBeat = -1.0;
                pendingNow = false;
            }
        }
    }

    renderVoices (buffer, done, numSamples - done);

    // Where a cycle has come round, a drift of a sample or two from the clock (the cycle being a
    // whole number of samples) is put right
    if (main.active() && main.render->beats > 0.0 && (playing || freeRunning)
        && std::abs (main.render->tempo - bpm) < 0.01)
    {
        const auto length = (juce::int64) main.render->audio.getNumSamples();
        const auto snap = (juce::int64) (snapSeconds * currentSampleRate);

        if (main.position < numSamples)
        {
            const auto t = clock + (double) numSamples * perSample;
            const auto expected = (juce::int64) std::llround (std::fmod (juce::jmax (0.0, t - anchor), main.render->beats)
                                                              / main.render->beats * (double) length) % length;
            const auto off = expected - main.position;

            if (off != 0 && std::abs (off) < snap && expected >= 0)
                main.position = expected;
        }
    }

    if (! playing && freeRunning)
        clock += numSamples * perSample;

    if (! main.active() && ! old.active() && pendingSlot < 0)
        freeRunning = false;

    const bool sounds = main.active() && main.step >= 0.0f;
    playingSlot.store (sounds ? main.slot : -1);
    playPosition.store (sounds ? (float) ((double) main.position / juce::jmax (1, main.render->audio.getNumSamples())) : -1.0f,
                        std::memory_order_relaxed);
    queuedSlot.store (pendingSlot >= 0 ? pendingSlot : armedSlot);
    publishUsed();
    blocksDone.fetch_add (1);
}

void LoopPlayerNode::takeCommands()
{
    const auto ready = commandFifo.getNumReady();

    if (ready <= 0)
        return;

    const auto scope = commandFifo.read (ready);

    auto take = [this] (const Command& c)
    {
        if (c.type == Command::pause)
        {
            if (main.active() && main.step >= 0.0f)
            {
                const auto& render = *main.render;
                pausedPosition.store (render.partStart + (double) main.position / juce::jmax (1, render.audio.getNumSamples())
                                                             * (render.partEnd - render.partStart));
                pausedLoop = render.loop;
                pausedSlot.store (main.slot);
                fadeOut (main);
                pendingSlot = armedSlot = -1;
                pendingFrom = -1.0;
            }

            return;
        }

        if (c.type == Command::resume)
        {
            // Stopped, or another loop chosen, since
            if (pausedSlot.load() != c.slot)
                return;

            armedSlot = -1;
            pendingSlot = c.slot;
            pendingFrom = pausedPosition.load();
            pendingBeat = -1.0;
            pendingNow = false;
            pausedSlot.store (-1);
            return;
        }

        if (c.type == Command::stop)
        {
            // One slot's (emptied, or it can't be played): not another that's playing or waiting
            const auto stops = [&c] (int slot) { return c.slot < 0 || slot == c.slot; };

            if (stops (pendingSlot))
                pendingSlot = -1;

            if (stops (armedSlot))
                armedSlot = -1;

            if (stops (pausedSlot.load()))
                pausedSlot.store (-1);

            if (stops (main.slot))
                fadeOut (main);

            return;
        }

        pausedSlot.store (-1);
        pendingFrom = -1.0;

        // Armed (a preset loaded while it was playing): it starts with the Transport, or on the bar
        // if the Transport is already running
        if (c.type == Command::arm && ! wasTransportPlaying)
        {
            armedSlot = c.slot;
            return;
        }

        armedSlot = -1;
        pendingSlot = c.slot;
        pendingBeat = -1.0;
        pendingNow = false;
    };

    for (int i = 0; i < scope.blockSize1; ++i)
        take (commands[(size_t) (scope.startIndex1 + i)]);

    for (int i = 0; i < scope.blockSize2; ++i)
        take (commands[(size_t) (scope.startIndex2 + i)]);
}

//==============================================================================
// A loop, as an element's attributes
static void writeLoop (juce::XmlElement& e, const LoopPlayerNode::Loop& loop)
{
    e.setAttribute ("root", Curve::SavedPath::fromPath (loop.root));
    e.setAttribute ("path", loop.path);
    e.setAttribute ("size", juce::String (loop.size));
    e.setAttribute ("tempo", loop.tempo);
    e.setAttribute ("beatsPerBar", loop.beatsPerBar);
    e.setAttribute ("kind", loop.kind);

    if (loop.keyRoot >= 0)
    {
        e.setAttribute ("keyRoot", loop.keyRoot);
        e.setAttribute ("keyMinor", loop.keyMinor);
    }

    if (loop.kickNote > 0)
        e.setAttribute ("kick", loop.kickNote);
}

// The part of a loop that plays: the whole, if what's there makes no sense
static void readRange (const juce::XmlElement& e, const char* start, const char* end, LoopPlayerNode::Slot& slot)
{
    slot.rangeStart = juce::jlimit (0.0, 1.0, e.getDoubleAttribute (start, 0.0));
    slot.rangeEnd = juce::jlimit (0.0, 1.0, e.getDoubleAttribute (end, 1.0));

    if (! (slot.rangeEnd > slot.rangeStart))
    {
        slot.rangeStart = 0.0;
        slot.rangeEnd = 1.0;
    }
}

static LoopPlayerNode::Loop readLoop (const juce::XmlElement& e)
{
    LoopPlayerNode::Loop loop;
    loop.root = Curve::SavedPath::toFullPath (e.getStringAttribute ("root"));
    loop.path = e.getStringAttribute ("path");
    loop.size = e.getStringAttribute ("size").getLargeIntValue();
    loop.tempo = saneTempo (e.getDoubleAttribute ("tempo", 0.0));
    loop.beatsPerBar = e.getIntAttribute ("beatsPerBar", 4);
    loop.kind = e.getIntAttribute ("kind", 0);
    loop.keyRoot = e.getIntAttribute ("keyRoot", -1);
    loop.keyMinor = e.getBoolAttribute ("keyMinor", false);
    loop.kickNote = e.getDoubleAttribute ("kick", 0.0);
    return loop;
}

std::unique_ptr<juce::XmlElement> LoopPlayerNode::slotsToXml() const
{
    auto set = std::make_unique<juce::XmlElement> ("LOOPSET");

    for (int i = 0; i < numSlots; ++i)
    {
        const auto& slot = slots[(size_t) i];
        auto* e = set->createNewChildElement ("SLOT");
        e->setAttribute ("index", i);
        e->setAttribute ("level", (double) slot.level);
        e->setAttribute ("semitones", slot.semitones);
        e->setAttribute ("cents", (double) slot.cents);
        e->setAttribute ("follow", slot.follow);
        e->setAttribute ("sync", slot.sync);
        e->setAttribute ("speed", (double) slot.speed);
        e->setAttribute ("time", (double) slot.time);

        if (! slot.isWhole())
        {
            e->setAttribute ("start", slot.rangeStart);
            e->setAttribute ("end", slot.rangeEnd);
        }

        if (slot.loop.isEmpty())
            continue;

        writeLoop (*e, slot.loop);
    }

    return set;
}

void LoopPlayerNode::slotsFromXml (const juce::XmlElement& set)
{
    std::array<Slot, (size_t) numSlots> read;

    for (auto* e : set.getChildWithTagNameIterator ("SLOT"))
    {
        const auto i = e->getIntAttribute ("index", -1);

        if (! juce::isPositiveAndBelow (i, numSlots))
            continue;

        auto& slot = read[(size_t) i];
        slot.level = (float) juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("level", 1.0));
        slot.semitones = juce::jlimit (-12, 12, e->getIntAttribute ("semitones", 0));
        slot.cents = (float) juce::jlimit (-50.0, 50.0, e->getDoubleAttribute ("cents", 0.0));
        slot.follow = e->getBoolAttribute ("follow", true);
        slot.sync = e->getBoolAttribute ("sync", true);
        slot.speed = (float) juce::jlimit ((double) slowest, (double) fastest, e->getDoubleAttribute ("speed", 1.0));
        slot.time = times[timeIndex ((float) e->getDoubleAttribute ("time", 1.0))];
        readRange (*e, "start", "end", slot);
        slot.loop = readLoop (*e);
    }

    for (int i = 0; i < numSlots; ++i)
    {
        const auto& r = read[(size_t) i];
        auto& slot = slots[(size_t) i];
        setSlotLevel (i, r.level);
        const bool settingsChanged = slot.semitones != r.semitones || std::abs (slot.cents - r.cents) > 0.001f || slot.follow != r.follow
                               || slot.sync != r.sync || std::abs (slot.speed - r.speed) > 1.0e-4f
                               || ! juce::approximatelyEqual (slot.time, r.time)
                               || std::abs (slot.rangeStart - r.rangeStart) > 1.0e-9 || std::abs (slot.rangeEnd - r.rangeEnd) > 1.0e-9;
        slot.semitones = r.semitones;
        slot.cents = r.cents;
        slot.follow = r.follow;
        slot.sync = r.sync;
        slot.speed = r.speed;
        slot.time = r.time;
        slot.rangeStart = r.rangeStart;
        slot.rangeEnd = r.rangeEnd;

        // Or it follows the song's key or the kicks' note, which changed
        const bool shiftChanged = [&]
        {
            const std::lock_guard<std::mutex> lock (jobsLock);
            return std::abs (jobs[(size_t) i].semitones - getEffectiveSemitones (i)) > 1.0e-6;
        }();

        if (r.loop != slot.loop || r.loop.isEmpty() != slot.loop.isEmpty())
            assign (i, r.loop);
        else if ((settingsChanged || shiftChanged) && ! slot.loop.isEmpty())
            requestRender (i);
    }
}

void LoopPlayerNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("LOOPPLAYER");
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("launch", launchParam->getIndex());
    xml.setAttribute ("slot", getSelectedSlot());
    xml.setAttribute ("songKey", songKeyRoot);
    xml.setAttribute ("songKeyMinor", songKeyMinor);
    xml.setAttribute ("kickTarget", kickTarget);

    // The browser's playing: its pitch and tempo settings, not its loop
    const auto& list = slots[(size_t) auditionSlot];
    xml.setAttribute ("listSemitones", list.semitones);
    xml.setAttribute ("listCents", (double) list.cents);
    xml.setAttribute ("listFollow", list.follow);
    xml.setAttribute ("listSync", list.sync);
    xml.setAttribute ("listSpeed", (double) list.speed);
    xml.setAttribute ("listTime", (double) list.time);

    // The part of the loop chosen that plays, if it's the one there
    if (! list.isWhole() && list.loop == chosenLoop)
    {
        xml.setAttribute ("listStart", list.rangeStart);
        xml.setAttribute ("listEnd", list.rangeEnd);
    }

    // Whether a slot plays (or waits for the Transport): it plays again with the Transport
    const auto playing = juce::isPositiveAndBelow (getPlayingSlot(), numSlots) || juce::isPositiveAndBelow (getQueuedSlot(), numSlots);
    xml.setAttribute ("playing", playing);

    xml.addChildElement (slotsToXml().release());

    if (! chosenLoop.isEmpty())
        writeLoop (*xml.createNewChildElement ("CHOSEN"), chosenLoop);

    if (auto browser = browserState.createXml())
    {
        if (browser->hasAttribute ("root"))
            browser->setAttribute ("root", Curve::SavedPath::fromPath (browser->getStringAttribute ("root")));

        xml.addChildElement (browser.release());
    }

    copyXmlToBinary (xml, destData);
}

void LoopPlayerNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("LOOPPLAYER"))
    {
        levelParam->setValueNotifyingHost ((float) xml->getDoubleAttribute ("level", 1.0));
        launchParam->setValueNotifyingHost (launchParam->getRange().convertTo0to1 ((float) juce::jlimit (0, 2, xml->getIntAttribute ("launch", (int) Launch::now))));
        slotParam->setValue (slotParam->getRange().convertTo0to1 ((float) juce::jlimit (0, numSlots - 1, xml->getIntAttribute ("slot", 0))));

        // The targets first, so the slots render once, at them
        songKeyRoot = juce::jlimit (-1, 11, xml->getIntAttribute ("songKey", -1));
        songKeyMinor = xml->getBoolAttribute ("songKeyMinor", false);
        kickTarget = juce::jlimit (-1, 11, xml->getIntAttribute ("kickTarget", -1));

        auto& list = slots[(size_t) auditionSlot];
        list.semitones = juce::jlimit (-12, 12, xml->getIntAttribute ("listSemitones", 0));
        list.cents = (float) juce::jlimit (-50.0, 50.0, xml->getDoubleAttribute ("listCents", 0.0));
        list.follow = xml->getBoolAttribute ("listFollow", true);
        list.sync = xml->getBoolAttribute ("listSync", true);
        list.speed = (float) juce::jlimit ((double) slowest, (double) fastest, xml->getDoubleAttribute ("listSpeed", 1.0));
        list.time = times[timeIndex ((float) xml->getDoubleAttribute ("listTime", 1.0))];
        readRange (*xml, "listStart", "listEnd", list);

        if (auto* set = xml->getChildByName ("LOOPSET"))
            slotsFromXml (*set);

        auto* chosen = xml->getChildByName ("CHOSEN");
        chosenLoop = chosen != nullptr ? readLoop (*chosen) : Loop();

        // The loop chosen is made ready, so the window shows it and it plays at once when asked
        if (! chosenLoop.isEmpty() && list.loop != chosenLoop && ! isAuditioning())
            assign (auditionSlot, chosenLoop);
        else if (! list.loop.isEmpty())
            requestRender (auditionSlot);

        const bool wasPlaying = xml->getBoolAttribute ("playing", false) && ! slots[(size_t) getSelectedSlot()].loop.isEmpty();
        editedSlot = -1;
        lastLaunched = wasPlaying ? getSelectedSlot() : auditionSlot;
        showControlsOf (getControlSlot());

        // Copied into the tree the window listens to, rather than replacing it
        if (auto* browser = xml->getChildByName ("BROWSER"))
        {
            // In full, as the window compares it with the library's folders
            if (browser->hasAttribute ("root"))
                browser->setAttribute ("root", Curve::SavedPath::toFullPath (browser->getStringAttribute ("root")));

            browserState.copyPropertiesFrom (juce::ValueTree::fromXml (*browser), nullptr);
        }

        // It was playing: the selected slot plays with the Transport, once it's ready
        if (wasPlaying)
            send ({ Command::arm, getSelectedSlot() });

        ++statesLoaded;
        sendChangeMessage();
    }
}

bool LoopPlayerNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void LoopPlayerNode::describe (juce::PluginDescription& description)
{
    description.name = "Loop Player";
    description.descriptiveName = "Plays loops from your loop folders, in time with the Transport";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "LoopPlayer";
    description.uniqueId = 0x4C504C59; // "LPLY"
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 2;
}
