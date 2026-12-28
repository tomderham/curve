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


#include "LoopDetector.h"
#include "LoopAnalysis.h"
#include "LoopRender.h"
#include "SystemMusicAnalysis.h"

namespace Loops
{
namespace
{
    constexpr double longestSeconds = 120.0, shortestSeconds = 0.5;

    // Where a value came from, if it was given (not found by detection)
    bool given (Source s)
    {
        return s != Source::none && s != Source::systemAnalysis && s != Source::detected;
    }
}

LoopDetector::LoopDetector (const juce::File& folder) : juce::Thread ("Curve Loop Detection"), indexFolder (folder)
{
    formats.registerBasicFormats();

    // Low, not background: background is throttled so hard on macOS (the disk too) that a large
    // library takes hours. A few threads, leaving most cores to audio and the rest of Curve
    const auto threads = juce::jlimit (1, 3, juce::SystemStats::getNumCpus() / 3);
    pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions().withThreadName ("Curve Loop Detection")
                                                                        .withNumberOfThreads (threads)
                                                                        .withDesiredThreadPriority (juce::Thread::Priority::low));
    startThread (juce::Thread::Priority::low);
}

LoopDetector::~LoopDetector()
{
    alive->store (false);
    signalThreadShouldExit();
    {
        const std::lock_guard<std::mutex> l (lock);
    }
    wake.notify_all();

    // The thread first, so it adds no more jobs: it sees it's to stop, as the system's analysis
    // does, without waiting for the jobs running. Those then finish (Curve's own analysis of a file,
    // which is bounded), and any waiting aren't started
    stopThread (15000);
    pool->removeAllJobs (true, 15000);
}

void LoopDetector::setIndex (const juce::File& root, std::shared_ptr<const LoopIndex> index, int generation)
{
    {
        const std::lock_guard<std::mutex> l (lock);
        pending.push_back ({ root, std::move (index), generation });
    }

    wake.notify_all();
}

void LoopDetector::removeRoot (const juce::File& root)
{
    {
        const std::lock_guard<std::mutex> l (lock);
        removed.push_back (root);
    }

    wake.notify_all();
}

void LoopDetector::setTempoFactor (const juce::File& root, const std::string& relativePath, const LoopIndex::Analysis& analysis)
{
    {
        const std::lock_guard<std::mutex> l (lock);
        fixes.push_back ({ root, relativePath, analysis });
    }

    wake.notify_all();
}

void LoopDetector::prioritize (const juce::File& root, std::vector<std::string> relativePaths)
{
    {
        const std::lock_guard<std::mutex> l (lock);
        priorities.push_back ({ root, std::move (relativePaths) });
    }

    wake.notify_all();
}

LoopDetector::RootWork* LoopDetector::workFor (const juce::File& root)
{
    for (auto& r : roots)
        if (r->root == root)
            return r.get();

    return nullptr;
}

bool LoopDetector::wants (const LoopIndex::Entry& e)
{
    const auto& info = e.info;

    if (! e.facts.readable || e.membership == Membership::copy || e.membership == Membership::stem
        || info.role.value == Role::oneShot || info.seconds < shortestSeconds || info.seconds > longestSeconds)
        return false;

    const auto& d = e.detected;
    return ! (d.present && ! d.userOnly && d.size == e.facts.size && d.modifiedNs == e.facts.modifiedNs);
}

bool LoopDetector::wantsSystem (const LoopIndex::Entry& e)
{
    if (wants (e) || ! e.facts.readable || e.membership == Membership::copy || e.membership == Membership::stem
        || e.info.role.value == Role::oneShot || e.info.seconds < shortestSeconds || e.info.seconds > longestSeconds
        || e.detected.systemTried)
        return false;

    // Something it would have a say in
    const auto& info = e.info;
    return ! given (info.tempo.source) || ! given (info.kind.source) || (! given (info.key.source) && ! isDrumKind (info.kind.value));
}

// A large library's index takes tens of megabytes, so it's shared, and copied only to change it
LoopIndex& LoopDetector::RootWork::writable()
{
    if (copy == nullptr)
    {
        copy = std::make_shared<LoopIndex> (*index);
        index = copy;
    }

    return *copy;
}

// On the thread: what's been asked for, taken
void LoopDetector::take()
{
    std::vector<Pending> newIndexes;
    std::vector<Fix> newFixes;
    std::vector<Priority> newPriorities;
    std::vector<juce::File> gone;

    {
        const std::lock_guard<std::mutex> l (lock);
        newIndexes.swap (pending);
        newFixes.swap (fixes);
        newPriorities.swap (priorities);
        gone.swap (removed);
    }

    for (const auto& root : gone)
        roots.erase (std::remove_if (roots.begin(), roots.end(), [&root] (const auto& r) { return r->root == root; }), roots.end());

    for (auto& p : newIndexes)
    {
        auto* work = workFor (p.root);

        if (work == nullptr)
        {
            roots.push_back (std::make_unique<RootWork>());
            work = roots.back().get();
            work->root = p.root;
            work->writer = std::make_unique<AnalysisWriter> (LoopIndex (p.root).getAnalysisFile (indexFolder));
        }

        // The newer index, with what this session found that it may not have read
        work->index = p.index;
        work->copy = nullptr;
        work->generation = p.generation;

        for (const auto& [path, analysis] : work->found)
            if (! work->index->hasAnalysis (path, analysis))
                work->writable().setAnalysis (path, analysis);

        plan (*work);
    }

    for (const auto& f : newFixes)
    {
        auto* work = workFor (f.root);

        // No index of it yet: only saved. The library puts the fix on the index the scan gives
        if (work == nullptr)
        {
            if (std::find (gone.begin(), gone.end(), f.root) == gone.end())
                AnalysisWriter (LoopIndex (f.root).getAnalysisFile (indexFolder)).write (f.path, f.analysis);

            continue;
        }

        auto analysis = work->index->getAnalysis().count (f.path) > 0 ? work->index->getAnalysis().at (f.path) : LoopIndex::Analysis {};
        analysis.tempoFactor = f.analysis.tempoFactor;

        // Or the tempo the user gave, or took back
        if (f.analysis.detected.tempoSource == Source::user || analysis.detected.tempoSource == Source::user)
            analysis.detected = f.analysis.detected;

        work->found[f.path] = analysis;

        if (! work->index->hasAnalysis (f.path, analysis))
            work->writable().setAnalysis (f.path, analysis);

        work->writer->write (f.path, analysis);
        work->writer->flush();
    }

    for (auto& p : newPriorities)
    {
        if (auto* work = workFor (p.root))
        {
            work->priority = std::move (p.paths);
            work->nextPriority = 0;
        }
    }

    int all = 0, finished = 0, systemAll = 0, systemFinished = 0;

    for (const auto& r : roots)
    {
        all += (int) r->todo.size();
        finished += (int) r->next;
        systemAll += (int) r->systemTodo.size();
        systemFinished += (int) r->systemNext;
    }

    total.store (all);
    done.store (finished);
    systemTotal.store (systemAll);
    systemDone.store (systemFinished);
}

// What a root's index still needs: loops with no tempo first, then the rest, in path order
void LoopDetector::plan (RootWork& work)
{
    work.todo.clear();
    work.next = 0;
    work.systemTodo.clear();
    work.systemNext = 0;
    std::vector<std::string> later;

    for (const auto& e : work.index->getEntries())
    {
        if (wants (e))
        {
            (given (e.info.tempo.source) ? later : work.todo).push_back (e.facts.relativePath);
            work.systemTodo.push_back (e.facts.relativePath);   // perhaps: once it's been analyzed
        }
        else if (wantsSystem (e))
        {
            work.systemTodo.push_back (e.facts.relativePath);
        }
    }

    work.todo.insert (work.todo.end(), later.begin(), later.end());
}

// The library is given the index itself: from here on it's only read, here too
void LoopDetector::post (RootWork& work)
{
    work.copy = nullptr;
    work.writer->flush();

    if (onUpdated == nullptr)
        return;

    const auto root = work.root;
    const auto generation = work.generation;

    juce::MessageManager::callAsync ([this, flag = alive, root, index = work.index, generation]
    {
        if (flag->load() && onUpdated != nullptr)
            onUpdated (root, index, generation);
    });
}

void LoopDetector::store (RootWork& work, const std::string& path, LoopIndex::Analysis analysis)
{
    // It couldn't be read: nothing's known, so it's still to be analyzed
    if (! analysis.detected.present)
        return;

    if (const auto* entry = work.index->find (path))
    {
        analysis.tempoFactor = entry->tempoFactor;

        // The tempo the user gave stands, whatever's found
        if (entry->detected.tempoSource == Source::user)
        {
            analysis.detected.tempo = entry->detected.tempo;
            analysis.detected.tempoSource = Source::user;
        }
    }

    work.found[path] = analysis;
    work.writable().setAnalysis (path, analysis);
    work.writer->write (path, analysis);

    // To the library every few seconds
    if (const auto now = juce::Time::getMillisecondCounter(); now - lastPost > 4000)
    {
        lastPost = now;

        for (auto& r : roots)
            if (r->copy != nullptr)
                post (*r);
    }
}

// Curve's own detection: the next few files (the browser's first), a thread each. False if none
bool LoopDetector::runFirstPass()
{
    struct Job
    {
        RootWork* work;
        std::string path;
        juce::File file;
        LoopIndex::Entry entry;
        LoopIndex::Analysis result;
    };

    const auto threads = (size_t) pool->getNumThreads();
    std::vector<Job> batch;

    auto add = [&] (RootWork& work, const std::string& path)
    {
        const auto* entry = work.index->find (path);

        if (entry == nullptr || ! wants (*entry))
            return;

        for (const auto& j : batch)
            if (j.work == &work && j.path == path)
                return;

        batch.push_back ({ &work, path, work.root.getChildFile (juce::String::fromUTF8 (path.c_str())), *entry, {} });
    };

    for (auto& r : roots)
    {
        if (! r->root.isDirectory())
            continue;

        while (batch.size() < threads && r->nextPriority < r->priority.size())
            add (*r, r->priority[r->nextPriority++]);
    }

    for (auto& r : roots)
    {
        if (! r->root.isDirectory())
        {
            r->next = r->todo.size();
            continue;
        }

        while (batch.size() < threads && r->next < r->todo.size())
        {
            add (*r, r->todo[r->next++]);
            done.fetch_add (1);
        }
    }

    if (batch.empty())
    {
        // Done, unless what was taken was all analyzed already
        for (auto& r : roots)
            if (r->next < r->todo.size())
                return true;

        return false;
    }

    working.store (true);
    systemPass.store (false);

    // Shared with the jobs, which may outlast this call if the detector's stopping: they never
    // reach into this thread's stack
    struct Batch
    {
        std::vector<Job> jobs;
        std::atomic<int> left { 0 };
        juce::WaitableEvent finished;
    };

    auto shared = std::make_shared<Batch>();
    shared->jobs = std::move (batch);
    shared->left.store ((int) shared->jobs.size());

    for (size_t i = 0; i < shared->jobs.size(); ++i)
    {
        pool->addJob ([this, shared, i]
        {
            auto& job = shared->jobs[i];
            job.result = analyze (job.file, job.entry, false, formats);

            if (--shared->left == 0)
                shared->finished.signal();
        });
    }

    // Stopping: what's done isn't stored, and is analyzed again next time
    while (! shared->finished.wait (100))
        if (threadShouldExit())
            return false;

    for (auto& job : shared->jobs)
        store (*job.work, job.path, std::move (job.result));

    return true;
}

// The system's analysis, a file at a time, for what Curve's own had to detect. False if none
bool LoopDetector::runSystemPass()
{
    if (! useSystem.load() || ! SystemMusicAnalysis::isAvailable())
        return false;

    for (auto& r : roots)
    {
        while (r->systemNext < r->systemTodo.size())
        {
            const auto path = r->systemTodo[r->systemNext++];
            systemDone.fetch_add (1);
            const auto* entry = r->index->find (path);

            if (entry == nullptr || ! wantsSystem (*entry) || ! r->root.isDirectory())
                continue;

            working.store (true);
            systemPass.store (true);
            auto result = analyze (r->root.getChildFile (juce::String::fromUTF8 (path.c_str())), *entry, true, formats, alive.get());

            // Given up on as Curve quits: not stored as tried, so it's tried again next time
            if (threadShouldExit())
                return false;

            store (*r, path, std::move (result));
            return true;
        }
    }

    return false;
}

void LoopDetector::run()
{
    lastPost = juce::Time::getMillisecondCounter();

    while (! threadShouldExit())
    {
        take();

        if (runFirstPass() || runSystemPass())
        {
            // A moment between, so the disk and the rest of Curve come first
            wait (1);
            continue;
        }

        for (auto& r : roots)
            if (r->copy != nullptr)
                post (*r);

        working.store (false);
        systemPass.store (false);
        std::unique_lock<std::mutex> l (lock);
        wake.wait_for (l, std::chrono::seconds (2), [this]
        {
            return threadShouldExit() || ! pending.empty() || ! fixes.empty() || ! removed.empty() || ! priorities.empty();
        });
    }

    for (auto& r : roots)
        r->writer->flush();
}

//==============================================================================
LoopIndex::Analysis LoopDetector::analyze (const juce::File& file, const LoopIndex::Entry& entry, bool useSystemAnalysis,
                                           juce::AudioFormatManager& formats, const std::atomic<bool>* keepGoing)
{
    LoopIndex::Analysis result;
    auto& d = result.detected;
    d.present = true;
    d.size = entry.facts.size;
    d.modifiedNs = entry.facts.modifiedNs;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    // Not even opened (its drive just unplugged, say): not analyzed, so it's tried again another time
    if (reader == nullptr && ! juce::FileInputStream (file).openedOk())
    {
        d.present = false;
        return result;
    }

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || ! (reader->sampleRate > 0)
        || reader->sampleRate > maxFileRate || (double) reader->lengthInSamples / reader->sampleRate > longestSeconds)
        return result;

    const auto rate = reader->sampleRate;
    const auto length = (int) reader->lengthInSamples;
    const auto seconds = length / rate;
    juce::AudioBuffer<float> buffer ((int) juce::jlimit (1u, 2u, reader->numChannels), length);
    buffer.clear();

    if (! reader->read (&buffer, 0, length, 0, true, buffer.getNumChannels() > 1))
    {
        d.present = false;
        return result;
    }

    std::vector<float> mono ((size_t) length, 0.0f);

    for (int c = 0; c < buffer.getNumChannels(); ++c)
        for (int i = 0; i < length; ++i)
            mono[(size_t) i] += buffer.getSample (c, i) / (float) buffer.getNumChannels();

    const auto& info = entry.info;
    const auto bpb = info.beatsPerBar > 0 ? info.beatsPerBar : 4;
    const auto onsets = LoopRender::detectOnsets ({ mono }, rate);

    const bool needTempo = ! given (info.tempo.source);
    const bool needKind = ! given (info.kind.source);
    const bool needKey = ! given (info.key.source) && ! isDrumKind (info.kind.value);

    // The system's analysis, where it's needed and this Mac has it
    SystemMusicAnalysis::Result system;
    const bool haveSystem = useSystemAnalysis && (needTempo || needKind || needKey) && SystemMusicAnalysis::isAvailable()
                         && SystemMusicAnalysis::analyze (file, system, keepGoing);
    d.systemTried = useSystemAnalysis && SystemMusicAnalysis::isAvailable();

    // Tempo: the system's if it gives whole bars, otherwise Curve's own
    double tempo = info.tempo.known() && given (info.tempo.source) ? info.tempo.value : 0.0;

    if (needTempo)
    {
        if (const auto checked = haveSystem ? LoopAnalysis::barCheckedTempo (system.tempo, seconds, bpb) : 0.0; checked > 0)
        {
            d.tempo = checked;
            d.tempoSource = Source::systemAnalysis;
        }
        else if (const auto own = LoopAnalysis::estimateTempo (mono, rate, bpb); own.bpm > 0)
        {
            d.tempo = own.bpm;
            d.tempoSource = Source::detected;
        }

        tempo = d.tempo;
    }

    const auto beats = LoopRender::cycleBeats (seconds, tempo > 0 ? tempo : 120.0, bpb);
    const auto stats = LoopRender::measureSlices ({ mono }, onsets, beats);
    const auto ownKey = LoopAnalysis::estimateKey (mono, rate);

    // Kind
    auto kind = info.kind.value;

    if (needKind)
    {
        const auto content = LoopAnalysis::classify (mono, rate, stats.hitsPerBeat, stats.sustainDb, ownKey);

        if (haveSystem && system.drums >= 0.5 && system.pitched < 0.3)
        {
            d.kind = content == LoopAnalysis::Content::drumsNoLowEnd ? Kind::top : Kind::fullKit;
            d.kindSource = Source::systemAnalysis;
        }
        else if (haveSystem && system.pitched >= 0.5 && system.drums < 0.3)
        {
            d.kind = Kind::pitched;
            d.kindSource = Source::systemAnalysis;
        }
        else if (content != LoopAnalysis::Content::unknown)
        {
            d.kind = content == LoopAnalysis::Content::pitched ? Kind::pitched
                   : content == LoopAnalysis::Content::drums ? Kind::fullKit : Kind::top;
            d.kindSource = Source::detected;
        }

        if (d.kind != Kind::unknown)
            kind = d.kind;
    }

    // Key, for what isn't drums
    if (! given (info.key.source) && ! isDrumKind (kind))
    {
        if (haveSystem && system.keyRoot >= 0)
        {
            d.key = { system.keyRoot % 12, system.minor ? Key::Mode::minor : Key::Mode::major };
            d.keySource = Source::systemAnalysis;
        }
        else if (ownKey.root >= 0)
        {
            d.key = { ownKey.root, ownKey.minor ? Key::Mode::minor : Key::Mode::major };
            d.keySource = Source::detected;
        }
    }

    // The kick's note, for drums
    if (isDrumKind (kind) || kind == Kind::unknown)
        d.kickNote = LoopAnalysis::estimateKickNote (mono, rate, onsets);

    // Feel
    if (tempo > 0)
    {
        const auto feel = LoopAnalysis::measureFeel (onsets, rate, tempo, seconds);
        d.swing = feel.swing;
        d.hitsPerBeat = feel.hitsPerBeat;
    }

    return result;
}
} // namespace Loops
