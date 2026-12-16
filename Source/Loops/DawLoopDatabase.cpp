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


#include "DawLoopDatabase.h"
#include "LoopSqlite.h"

#include <sys/attr.h>
#include <uuid/uuid.h>
#include <sys/mount.h>
#include <unistd.h>
#include <sys/stat.h>

#include <cstdlib>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Loops
{
namespace
{
// The file names carry the schema's version: a different version is a different schema
constexpr const char* contentFile = "UserContentV02.sqlite";
constexpr const char* analysisFile = "AutoTaggingV01.sqlite";

// The analysis times files from 2001, as the Mac's reference date does
constexpr double referenceDateOffset = 978307200.0;

// Producers of tags in the analysis
constexpr int instrumentProducer = 9;
constexpr int keyProducer = 10;

using Statement = SqlStatement;

bool hasColumns (sqlite3* db, const char* table, std::initializer_list<const char*> columns)
{
    Statement s (db, (std::string ("PRAGMA table_info(\"") + table + "\")").c_str());

    if (! s.ok())
        return false;

    std::set<std::string> found;

    while (s.step())
        found.insert (s.text (1));

    for (const char* c : columns)
        if (found.count (c) == 0)
            return false;

    return true;
}

/** The key from the analysis's key labels: a root ("C", "FSharp") and a mode ("Minor KeyType"). */
bool applyKeyTag (Key& key, const std::string& label)
{
    static const char* roots[] { "C", "CSharp", "D", "DSharp", "E", "F", "FSharp", "G", "GSharp", "A", "ASharp", "B" };

    for (int i = 0; i < 12; ++i)
    {
        if (label == roots[i])
        {
            key.root = i;
            return true;
        }
    }

    if (label == "Major KeyType")
        return key.mode = Key::Mode::major, true;

    if (label == "Minor KeyType")
        return key.mode = Key::Mode::minor, true;

    return false;
}

/** The analysis's packed key, used when it has no key labels: the letter (C to B) times 128,
    16 for a sharp, 8 for a flat, and 1 for minor. */
Key unpackKey (int64_t packed)
{
    static const int letters[] { 0, 2, 4, 5, 7, 9, 11 };
    const int letter = (int) ((packed >> 7) & 7);

    if (packed < 0 || letter > 6)
        return {};

    int root = letters[letter];
    root += (packed & 16) != 0 ? 1 : 0;
    root += (packed & 8) != 0 ? 11 : 0;
    return { root % 12, (packed & 1) != 0 ? Key::Mode::minor : Key::Mode::major };
}
struct Volume
{
    std::string uuid;           // uppercase, with dashes; empty if unknown
    std::string pathOnVolume;   // the path from the volume's own root
};

/** The volume a path is on: its UUID, and the path from where it's mounted. The startup disk's
    data volume is mounted at /System/Volumes/Data but reached through "/" (its folders are
    linked in), so a path not under the mount point is already the path on the volume. */
Volume volumeOf (const std::string& path)
{
    Volume v;
    struct statfs fs {};

    if (::statfs (path.c_str(), &fs) != 0)
        return v;

    const std::string mount = fs.f_mntonname;

    if (mount == "/")
        v.pathOnVolume = path;
    else if (path == mount)
        v.pathOnVolume = "/";
    else if (path.compare (0, mount.size() + 1, mount + "/") == 0)
        v.pathOnVolume = path.substr (mount.size());
    else
        v.pathOnVolume = path;

    struct attrlist request {};
    request.bitmapcount = ATTR_BIT_MAP_COUNT;
    request.volattr = ATTR_VOL_INFO | ATTR_VOL_UUID;

    struct
    {
        uint32_t length;
        uuid_t uuid;
    } __attribute__ ((aligned (4), packed)) reply {};

    if (::getattrlist (fs.f_mntonname, &request, &reply, sizeof reply, 0) == 0 && reply.length >= sizeof reply)
    {
        char text[37];
        uuid_unparse_upper (reply.uuid, text);
        v.uuid = text;
    }

    return v;
}
} // namespace

//==============================================================================
std::string DawLoopDatabase::volumeUuidOf (const std::string& path)
{
    return volumeOf (path).uuid;
}

std::string DawLoopDatabase::defaultFolder()
{
    const char* home = std::getenv ("HOME");
    return std::string (home != nullptr ? home : "") + "/Library/Application Support/com.apple.musicapps.content";
}

DawLoopDatabase::DawLoopDatabase (const std::string& folder)
{
    auto open = [this, &folder] (const char* name) -> sqlite3*
    {
        const auto path = folder + "/" + name;
        struct stat info {};

        if (::stat (path.c_str(), &info) != 0)
        {
            fail (std::string ("no ") + name);
            return nullptr;
        }

        sqlite3* db = nullptr;

        if (sqlite3_open_v2 (readOnlyUri (path).c_str(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) != SQLITE_OK)
        {
            fail (std::string ("can't open ") + name + ": " + (db != nullptr ? sqlite3_errmsg (db) : "?"));
            sqlite3_close (db);
            return nullptr;
        }

        // A writer checkpointing can hold readers off briefly
        sqlite3_busy_timeout (db, 2000);
        return db;
    };

    content = open (contentFile);
    analysis = content != nullptr ? open (analysisFile) : nullptr;

    if (! isAvailable())
    {
        close();
        return;
    }

    if (! hasColumns (content, "ZUSERITEM", { "ZUUID", "ZPATHONVOLUME", "ZVOLUMEKEY" })
        || ! hasColumns (content, "ZSTORAGEVOLUME", { "ZVOLUMEKEY", "ZLASTKNOWNMOUNTPATH" })
        || ! hasColumns (content, "ZITEMCONTAINER", { "ZROOTPATHONVOLUME", "ZVOLUMEKEY" }))
    {
        fail ("the file list isn't as expected");
        return;
    }

    if (! hasColumns (analysis, "item", { "item_uuid", "file_size", "file_mtime", "is_loop", "tempo", "beat_count",
                                          "time_signature", "key_signature", "length_seconds" })
        || ! hasColumns (analysis, "tagging", { "item_uuid", "tag_label", "producer" }))
        fail ("the analysis isn't as expected");
}

DawLoopDatabase::~DawLoopDatabase()
{
    close();
}

void DawLoopDatabase::close()
{
    sqlite3_close (content);
    sqlite3_close (analysis);
    content = analysis = nullptr;
}

void DawLoopDatabase::fail (const std::string& why)
{
    if (problem.empty())
        problem = why;

    close();
}

std::map<std::string, DawFacts> DawLoopDatabase::readFolder (const std::string& rootPath)
{
    std::map<std::string, DawFacts> result;

    if (! isAvailable() || rootPath.empty() || rootPath[0] != '/')
        return result;

    // The folder as the file system has it ("/var" is "/private/var"), as the DAW lists it
    std::string root = rootPath;

    if (char* real = ::realpath (rootPath.c_str(), nullptr))
    {
        root = real;
        std::free (real);
    }

    while (root.size() > 1 && root.back() == '/')
        root.pop_back();

    coverage = {};

    // The volume the folder is on, found by the volume's UUID, so a drive mounted under another
    // name ("Drive 1") still matches. The DAW's list is checked for the column first; without it,
    // or with no match, the last mount path the DAW saw for each volume is used instead.
    std::string volumeKey, pathOnVolume;
    const auto volume = volumeOf (root);

    if (! volume.uuid.empty() && hasColumns (content, "ZSTORAGEVOLUME", { "ZVOLUMEUUID" }))
    {
        Statement s (content, "SELECT ZVOLUMEKEY FROM ZSTORAGEVOLUME WHERE upper(ZVOLUMEUUID) = ?1");
        s.bind (1, volume.uuid);

        if (s.step())
        {
            volumeKey = s.text (0);
            pathOnVolume = volume.pathOnVolume;
        }
    }

    if (volumeKey.empty())
    {
        std::string mountPath;
        Statement s (content, "SELECT ZVOLUMEKEY, ZLASTKNOWNMOUNTPATH FROM ZSTORAGEVOLUME");

        while (s.step())
        {
            auto mount = s.text (1);
            while (mount.size() > 1 && mount.back() == '/')
                mount.pop_back();

            const bool under = mount == "/" || root == mount || root.compare (0, mount.size() + 1, mount + "/") == 0;

            if (under && ! mount.empty() && (mountPath.empty() || mount.size() > mountPath.size()))
            {
                volumeKey = s.text (0);
                mountPath = mount;
            }
        }

        pathOnVolume = mountPath == "/" ? root : root.substr (std::min (mountPath.size(), root.size()));
    }

    if (volumeKey.empty())
        return result;

    if (pathOnVolume.empty())
        pathOnVolume = "/";

    // The DAW's indexed folders on that volume that hold this one, or are in it
    {
        const bool hasFinished = hasColumns (content, "ZITEMCONTAINER", { "ZISINDEXINGFINISHED" });
        Statement s (content, hasFinished ? "SELECT ZROOTPATHONVOLUME, ZISINDEXINGFINISHED FROM ZITEMCONTAINER WHERE ZVOLUMEKEY = ?1"
                                          : "SELECT ZROOTPATHONVOLUME, 1 FROM ZITEMCONTAINER WHERE ZVOLUMEKEY = ?1");
        if (s.ok())
            s.bind (1, volumeKey);

        bool allFinished = true;

        while (s.ok() && s.step())
        {
            auto container = s.text (0);
            while (container.size() > 1 && container.back() == '/')
                container.pop_back();

            auto isUnder = [] (const std::string& path, const std::string& folder)
            {
                return path == folder || folder == "/" || path.compare (0, folder.size() + 1, folder + "/") == 0;
            };

            if (! container.empty() && (isUnder (pathOnVolume, container) || isUnder (container, pathOnVolume)))
            {
                coverage.inLibrary = true;
                allFinished = allFinished && s.integer (1) != 0;
            }
        }

        coverage.indexingFinished = coverage.inLibrary && allFinished;
    }

    // Files are listed by their path on the volume: those under the folder's, in a range so the
    // list's index is used
    const auto prefix = (pathOnVolume == "/" ? std::string() : pathOnVolume) + "/";
    auto upper = prefix;
    upper.back() = '/' + 1;

    std::unordered_map<std::string, std::string> pathById;

    {
        Statement s (content, "SELECT ZUUID, ZPATHONVOLUME FROM ZUSERITEM "
                              "WHERE ZVOLUMEKEY = ?1 AND ZPATHONVOLUME >= ?2 AND ZPATHONVOLUME < ?3");

        if (! s.ok())
            return result;

        s.bind (1, volumeKey);
        s.bind (2, prefix);
        s.bind (3, upper);

        while (s.step())
        {
            const auto id = s.text (0);
            const auto path = s.text (1);

            if (! id.empty() && path.size() > prefix.size())
                pathById[id] = path.substr (prefix.size());
        }
    }

    if (pathById.empty())
        return result;

    std::unordered_map<std::string, DawFacts*> factsById;

    {
        Statement s (analysis, "SELECT item_uuid, file_size, file_mtime, is_loop, tempo, beat_count, time_signature, "
                               "key_signature, length_seconds FROM item");

        while (s.ok() && s.step())
        {
            const auto id = s.text (0);
            const auto found = pathById.find (id);

            if (found == pathById.end())
                continue;

            auto& f = result[found->second];
            f.id = id;
            f.analyzed = true;
            f.fileSize = s.integer (1);
            f.modified = s.real (2) + referenceDateOffset;
            f.isLoop = s.isNull (3) ? -1 : (s.integer (3) != 0 ? 1 : 0);
            f.tempo = s.isNull (4) ? 0.0 : std::max (0.0, s.real (4));
            f.beats = s.isNull (5) ? 0 : (int) std::max<int64_t> (0, s.integer (5));

            if (! s.isNull (6))
            {
                const auto meter = s.integer (6);   // numerator times 256, plus denominator
                f.meterNumerator = (int) ((meter >> 8) & 0xff);
                f.meterDenominator = (int) (meter & 0xff);
            }

            if (! s.isNull (7))
                f.key = unpackKey (s.integer (7));

            f.lengthSeconds = s.isNull (8) ? 0.0 : s.real (8);
            factsById[id] = &f;
        }
    }

    // Registered but not yet analyzed: listed, with nothing known
    for (const auto& [id, path] : pathById)
        if (factsById.count (id) == 0)
            result[path].id = id;

    {
        Statement s (analysis, "SELECT item_uuid, tag_label, producer FROM tagging WHERE producer = ?1 OR producer = ?2");

        if (s.ok())
        {
            s.bind (1, instrumentProducer);
            s.bind (2, keyProducer);
        }

        std::unordered_set<DawFacts*> keyFromLabels;

        while (s.ok() && s.step())
        {
            const auto found = factsById.find (s.text (0));

            if (found == factsById.end())
                continue;

            auto* f = found->second;
            const auto label = s.text (1);

            if (s.integer (2) == instrumentProducer)
            {
                f->tags.push_back (label);
            }
            else
            {
                // The labels replace the packed key, which they agree with when both are there
                if (keyFromLabels.insert (f).second)
                    f->key = {};

                applyKeyTag (f->key, label);
            }
        }
    }

    coverage.files = (int) result.size();

    for (const auto& r : result)
        coverage.analyzed += r.second.analyzed ? 1 : 0;

    return result;
}
} // namespace Loops
