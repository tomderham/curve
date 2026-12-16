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

#include "LoopCatalog.h"

#include <map>
#include <string>

struct sqlite3;

namespace Loops
{
//==============================================================================
/**
    Reads the analysis a DAW keeps of the user's own loop folders, when the user has the DAW and
    has added the folder to its loop library: instrument labels, tempo, beats, key and a loop flag
    for each file.

    Two SQLite databases, both undocumented and versioned by their names: one lists the files
    (and the folders and volumes they're on), the other holds the analysis, keyed by the same id.
    So this is defensive: it opens them read-only, checks that every table and column it reads is
    there, and if anything differs it reads nothing and says why. Nothing depends on it.

    The DAW may be running and writing them as this reads: they're in WAL mode, which lets readers
    in alongside a writer. Nothing here ever writes to them.

    Not thread-safe: use one from one thread at a time.
*/
class DawLoopDatabase
{
public:
    /** The UUID of the volume a path is on (uppercase, with dashes), or empty. */
    static std::string volumeUuidOf (const std::string& path);

    /** The databases' folder in the user's Library. */
    static std::string defaultFolder();

    explicit DawLoopDatabase (const std::string& folder = defaultFolder());
    ~DawLoopDatabase();

    DawLoopDatabase (const DawLoopDatabase&) = delete;
    DawLoopDatabase& operator= (const DawLoopDatabase&) = delete;

    /** Whether both databases opened and look as expected. */
    bool isAvailable() const { return content != nullptr && analysis != nullptr; }

    /** Why it isn't available, or empty. */
    const std::string& getProblem() const { return problem; }

    /** What the DAW has for every file it registered under a folder (an absolute path), by path
        relative to the folder. Each one's `current` is left false: the caller checks the file's
        size and time against the ones given. Empty if not available or nothing is registered. */
    std::map<std::string, DawFacts> readFolder (const std::string& rootPath);

    /** What the last readFolder found. */
    struct Coverage
    {
        bool inLibrary = false;         // the folder is in, or holds, a folder the DAW indexes
        bool indexingFinished = false;  // and the DAW has finished listing it
        int files = 0;                  // files registered under the folder
        int analyzed = 0;               // of which analyzed
    };

    const Coverage& getCoverage() const { return coverage; }

private:
    sqlite3* content = nullptr;
    sqlite3* analysis = nullptr;
    std::string problem;
    Coverage coverage;

    void close();
    void fail (const std::string& why);
};
} // namespace Loops
