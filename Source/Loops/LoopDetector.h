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


#pragma once

#include <JuceHeader.h>
#include "LoopIndex.h"

#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>

namespace Loops
{
//==============================================================================
/**
    Detection, after the scan: for each loop in the library's roots, once, a tempo where nothing
    else gave one, a key for pitched loops, the kick's note for drum loops, drums or pitched where
    the name didn't say, and its feel: by Curve's own detection (see LoopAnalysis), then checked with
    the system's music analysis where this Mac has it (its tempo kept only if it gives whole bars).

    In two passes. First Curve's own detection, on a few threads at low priority (leaving the rest of
    the cores to audio): the loops the browser shows first (see prioritize()), then loops without a
    tempo, then the rest. Then, where this Mac has it, the system's music analysis, a file at a
    time, for what the first pass had to detect: it's slower, so every loop is syncable before it
    starts, and it may then change what was detected. What it finds goes into each root's analysis
    file (never into the loop folder) as it goes, so it carries on where it left off next time; and
    to the library, a root's index at a time, every few seconds.

    It also writes the user's fixes (a tempo halved or doubled) to the analysis file.
*/
class LoopDetector final : private juce::Thread
{
public:
    explicit LoopDetector (const juce::File& indexFolder);
    ~LoopDetector() override;

    /** A root's index, newly scanned or loaded: what it hasn't analyzed is queued. `generation`
        comes back with its updates, so the library can tell them from an older index's. */
    void setIndex (const juce::File& root, std::shared_ptr<const LoopIndex>, int generation);

    void removeRoot (const juce::File& root);

    /** Saves the user's fix to a loop's tempo: its analysis, with a tempoFactor of 2, 0.5, or 1 for
        none. Also for a root it has no index of yet, e.g. one still being scanned, or offline. */
    void setTempoFactor (const juce::File& root, const std::string& relativePath, const LoopIndex::Analysis&);

    /** Called on the message thread with a root's index with what's been found since. */
    std::function<void (const juce::File& root, std::shared_ptr<const LoopIndex>, int generation)> onUpdated;

    /** Whether to use the system's music analysis where it's available. */
    void setUseSystemAnalysis (bool shouldUse)  { useSystem.store (shouldUse); }

    /** These loops first, of a root's (those the browser shows, in its order). Replaces the last. */
    void prioritize (const juce::File& root, std::vector<std::string> relativePaths);

    /** Progress, for the browser: loops analyzed by Curve's own detection, and in all; then those
        looked at by the system's analysis. */
    int getDone() const                         { return done.load(); }
    int getTotal() const                        { return total.load(); }
    int getSystemDone() const                   { return systemDone.load(); }
    int getSystemTotal() const                  { return systemTotal.load(); }
    bool isWorking() const                      { return working.load(); }
    bool isWorkingOnSystemPass() const          { return working.load() && systemPass.load(); }

    /** What it found in one file, from the file and what the index already knows of it (for tests).
        The system's analysis is given up on if `keepGoing` turns false. */
    static LoopIndex::Analysis analyze (const juce::File& file, const LoopIndex::Entry&, bool useSystemAnalysis,
                                        juce::AudioFormatManager&, const std::atomic<bool>* keepGoing = nullptr);

    /** Whether an entry is one detection looks at, and still has to. */
    static bool wants (const LoopIndex::Entry&);

    /** Whether an entry, analyzed by Curve's own detection, is still to have the system's say. */
    static bool wantsSystem (const LoopIndex::Entry&);

private:
    // The highest sample rate a file is read at: one no real file has (a damaged header) would ask
    // for more memory than there is
    static constexpr double maxFileRate = 768000.0;

    struct RootWork
    {
        juce::File root;
        std::shared_ptr<const LoopIndex> index;         // the library's too, unless there's a copy
        std::shared_ptr<LoopIndex> copy;                // the same, with what the library hasn't been given yet; or none

        /** The index to write to: a copy, made if there's none, as the library's is never changed. */
        LoopIndex& writable();
        int generation = 0;
        std::vector<std::string> todo;                  // paths, in order
        size_t next = 0;
        std::vector<std::string> priority;              // the browser's, first
        size_t nextPriority = 0;
        std::vector<std::string> systemTodo;            // the second pass's
        size_t systemNext = 0;
        std::map<std::string, LoopIndex::Analysis> found;   // this session's, put on a newer index too
        std::unique_ptr<AnalysisWriter> writer;
    };

    struct Pending
    {
        juce::File root;
        std::shared_ptr<const LoopIndex> index;
        int generation = 0;
    };

    struct Priority
    {
        juce::File root;
        std::vector<std::string> paths;
    };

    struct Fix
    {
        juce::File root;
        std::string path;
        LoopIndex::Analysis analysis;   // as the library knows it
    };

    void run() override;
    bool runFirstPass();
    bool runSystemPass();
    void store (RootWork&, const std::string& path, LoopIndex::Analysis);
    void take();
    void plan (RootWork&);
    void post (RootWork&);
    RootWork* workFor (const juce::File&);

    const juce::File indexFolder;
    std::mutex lock;
    std::condition_variable wake;
    std::vector<Pending> pending;
    std::vector<Fix> fixes;
    std::vector<Priority> priorities;
    std::vector<juce::File> removed;
    std::vector<std::unique_ptr<RootWork>> roots;       // the thread's
    juce::AudioFormatManager formats;
    std::atomic<bool> useSystem { true }, working { false }, systemPass { false };
    std::atomic<int> done { 0 }, total { 0 }, systemDone { 0 }, systemTotal { 0 };
    std::unique_ptr<juce::ThreadPool> pool;
    juce::uint32 lastPost = 0;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE (LoopDetector)
};
} // namespace Loops
