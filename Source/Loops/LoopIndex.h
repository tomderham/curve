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
#include "DawLoopDatabase.h"
#include "LoopCatalog.h"

#include <atomic>
#include <functional>
#include <unordered_map>
#include <vector>

struct sqlite3;

namespace Loops
{
//==============================================================================
/**
    The Loop Player's index of one root folder: every WAV and AIFF file under it, with what its
    header, chunks and names say (see LoopCatalog), and a DAW's analysis where there is one.

    Kept as an SQLite database in Curve's Application Support folder, never in the root, which may be
    read-only or shared: Curve never writes into a loop folder or a loop file. Each file is kept
    by its path from the root, its size and its modification time, so a rescan only reads the
    files that changed.

    What's kept is what was read; what it means (tempo, kind, key, groups) is worked out again
    on loading, which is quick, so better rules apply to an index without reading the files again.
*/
class LoopIndex
{
public:
    struct Entry
    {
        FileFacts facts;
        DawFacts daw;                   // id empty if the DAW has nothing for it
        LoopInfo info;
        int leader = -1;                // the entry that leads its group (its own index if alone)
        Membership membership = Membership::alone;
        DetectedFacts detected;         // from the analysis file, if it has it
        double tempoFactor = 1.0;       // the user's fix to its tempo
    };

    /** What detection found in a file, and the user's fixes to it, as kept in the analysis file:
        a file of its own beside the index (see getAnalysisFile()), written a file at a time by
        detection, so a rescan, which writes the index whole, never loses it. */
    struct Analysis
    {
        DetectedFacts detected;
        double tempoFactor = 1.0;
    };

    explicit LoopIndex (const juce::File& root);

    const juce::File& getRoot() const { return root; }

    /** Curve's folder for indexes, in its Application Support folder. */
    static juce::File getDefaultFolder();

    /** The root's index file in a folder, named by the root's name and its path's hash. */
    juce::File getIndexFile (const juce::File& folder) const;

    /** Reads an index file, and the analysis file beside it. False, leaving this as it was, if it
        isn't there, isn't one this reads, or is another root's. */
    bool load (const juce::File& indexFile);

    /** The root's analysis file in a folder (see Analysis). */
    juce::File getAnalysisFile (const juce::File& folder) const;
    static juce::File analysisFileFor (const juce::File& indexFile);

    /** Reads an analysis file, and works out again what the entries it has mean. */
    bool loadAnalysis (const juce::File& analysisFile);

    /** Sets one file's analysis, and works out again what it means. */
    void setAnalysis (const std::string& relativePath, const Analysis&);

    /** Whether a file's analysis is already just this, so there's nothing to set. */
    bool hasAnalysis (const std::string& relativePath, const Analysis&) const;

    const std::unordered_map<std::string, Analysis>& getAnalysis() const    { return analysis; }

    /** Writes the index file. Refuses a file inside the root. */
    bool save (const juce::File& indexFile) const;

    const std::vector<Entry>& getEntries() const { return entries; }
    const Entry* find (const std::string& relativePath) const;

    /** Replaces the entries, and works out what they mean. */
    void setEntries (std::vector<Entry>);

    /** Works out each entry's info and group from what was read. */
    void describeAll();

private:
    juce::File root;
    std::vector<Entry> entries;
    std::unordered_map<std::string, size_t> byPath;
    std::unordered_map<std::string, Analysis> analysis;

    void applyAnalysis (Entry&) const;
};

//==============================================================================
/** Writes a root's analysis file (see LoopIndex::Analysis), a file at a time, in transactions of
    many; for detection's thread. */
class AnalysisWriter
{
public:
    explicit AnalysisWriter (const juce::File& analysisFile);
    ~AnalysisWriter();

    bool isOpen() const     { return db != nullptr; }
    bool write (const std::string& relativePath, const LoopIndex::Analysis&);

    /** Commits what's been written. */
    void flush();

private:
    ::sqlite3* db = nullptr;
    int pending = 0;

    JUCE_DECLARE_NON_COPYABLE (AnalysisWriter)
};

//==============================================================================
struct ScanOptions
{
    juce::File indexFolder;                     // where the index is saved; none to not save it
    bool useDawAnalysis = true;
    std::string dawFolder = DawLoopDatabase::defaultFolder();
};

struct ScanSummary
{
    bool offline = false;           // the root isn't there (a drive not mounted): the index is kept
    bool cancelled = false;         // stopped part way: the index is as it was
    bool failed = false;            // couldn't be read through (a drive gone mid-scan): the index is as it was
    bool saved = false;
    int files = 0;                  // audio files found
    int read = 0;                   // read, being new or changed
    int reused = 0;                 // unchanged since the last scan
    int unreadable = 0;
    int removed = 0;                // in the last index, gone now
    std::string dawProblem;         // why the DAW's analysis wasn't used, if it wasn't
    DawLoopDatabase::Coverage dawCoverage;
    int dawCurrent = 0;             // files with the DAW's analysis, still current
    int dawStale = 0;               // with it, but changed since
    double seconds = 0;
};

/** Scans a root into its index: walks it, reads the files that are new or changed (headers and
    chunks only), adds the DAW's analysis where it's current, works out what each file is, and
    saves. Blocking: call it on a worker thread. `shouldStop` is polled between files. */
ScanSummary scanRoot (LoopIndex& index, const ScanOptions& options,
                      const std::function<bool()>& shouldStop = {}, std::atomic<int>* filesSeen = nullptr);

//==============================================================================
/** Scans a root on a thread of its own, at low priority, starting from its saved index. */
class LoopScanner : private juce::Thread
{
public:
    LoopScanner (const juce::File& root, ScanOptions options);
    ~LoopScanner() override;

    /** Called on the scanner's thread when it's done, with the index (the scan's own, gone after
        this: copy what's needed) and what the scan did. */
    std::function<void (const LoopIndex&, const ScanSummary&)> onFinished;

    /** Called on the scanner's thread once the saved index is loaded, before the scan, so what was
        known can be shown while the folder's read again. Not called if there's no saved index. */
    std::function<void (const LoopIndex&)> onLoaded;

    void start();
    void cancel();
    bool waitUntilDone (int timeoutMs) { return waitForThreadToExit (timeoutMs); }
    bool isScanning() const            { return isThreadRunning(); }
    int getFilesSeen() const           { return filesSeen.load(); }

private:
    const juce::File root;
    ScanOptions options;
    std::atomic<int> filesSeen { 0 };

    void run() override;
};
} // namespace Loops
