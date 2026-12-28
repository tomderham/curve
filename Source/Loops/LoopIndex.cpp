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


#include "LoopIndex.h"
#include "LoopSqlite.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace Loops
{
namespace
{
// The index's schema, kept as the database's user_version: an index of another version is read
// as no index, so the next scan reads every file again and replaces it
constexpr int indexVersion = 1;

// One row a file. Chunks it hasn't have their columns null; a beat grid's beats are a blob of
// doubles, and the DAW's tags one text, a line each.
constexpr const char* createFiles = R"(
CREATE TABLE files (
    path TEXT PRIMARY KEY, size INTEGER, modified INTEGER, readable INTEGER,
    format INTEGER, rate REAL, channels INTEGER, bits INTEGER, float INTEGER, compressed INTEGER, frames INTEGER,
    acid_flags INTEGER, acid_root INTEGER, acid_beats INTEGER, acid_num INTEGER, acid_den INTEGER, acid_tempo REAL,
    basc_beats INTEGER, basc_root INTEGER, basc_scale INTEGER, basc_num INTEGER, basc_den INTEGER, basc_type INTEGER,
    grid_tempo REAL, grid_beats BLOB, grid_num INTEGER, grid_den INTEGER, grid_loop_mode INTEGER, grid_edited INTEGER, grid_duration REAL,
    daw_id TEXT, daw_size INTEGER, daw_modified REAL, daw_current INTEGER, daw_analyzed INTEGER, daw_loop INTEGER,
    daw_tempo REAL, daw_beats INTEGER, daw_num INTEGER, daw_den INTEGER, daw_key_root INTEGER, daw_key_mode INTEGER,
    daw_length REAL, daw_tags TEXT
) WITHOUT ROWID;
CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT) WITHOUT ROWID;
)";

constexpr int columnCount = 44;

struct Database
{
    sqlite3* db = nullptr;
    ~Database() { sqlite3_close (db); }
};

std::string joinLines (const std::vector<std::string>& lines)
{
    std::string out;
    for (const auto& l : lines)
        out += (out.empty() ? "" : "\n") + l;
    return out;
}

std::vector<std::string> splitLines (const std::string& text)
{
    std::vector<std::string> out;
    size_t start = 0;

    while (start < text.size())
    {
        const auto end = std::min (text.find ('\n', start), text.size());
        out.push_back (text.substr (start, end - start));
        start = end + 1;
    }

    return out;
}

void bindEntry (SqlStatement& s, const LoopIndex::Entry& e)
{
    const auto& f = e.facts;
    const auto& h = f.header;
    int c = 1;

    s.bind (c++, f.relativePath);
    s.bind (c++, (int64_t) f.size);
    s.bind (c++, (int64_t) f.modifiedNs);
    s.bind (c++, f.readable ? 1 : 0);
    s.bind (c++, (int) h.format);
    s.bind (c++, h.sampleRate);
    s.bind (c++, h.channels);
    s.bind (c++, h.bitsPerSample);
    s.bind (c++, h.isFloat ? 1 : 0);
    s.bind (c++, h.compressed ? 1 : 0);
    s.bind (c++, (int64_t) h.frames);

    if (h.acid.present)
    {
        s.bind (c++, (int64_t) h.acid.flags);
        s.bind (c++, h.acid.rootNote);
        s.bind (c++, h.acid.beats);
        s.bind (c++, h.acid.meterNumerator);
        s.bind (c++, h.acid.meterDenominator);
        s.bind (c++, h.acid.tempo);
    }
    else
    {
        c += 6;
    }

    if (h.appleLoop.present)
    {
        s.bind (c++, h.appleLoop.beats);
        s.bind (c++, h.appleLoop.rootNote);
        s.bind (c++, h.appleLoop.scale);
        s.bind (c++, h.appleLoop.meterNumerator);
        s.bind (c++, h.appleLoop.meterDenominator);
        s.bind (c++, h.appleLoop.loopType);
    }
    else
    {
        c += 6;
    }

    if (const auto& g = h.beatGrid; g.present)
    {
        s.bind (c++, g.tempo);
        s.bindBlob (c++, g.beats.data(), (int) (g.beats.size() * sizeof (double)));
        s.bind (c++, g.meterNumerator);
        s.bind (c++, g.meterDenominator);
        s.bind (c++, g.loopMode);
        s.bind (c++, g.userEdited ? 1 : 0);
        s.bind (c++, g.duration);
    }
    else
    {
        c += 7;
    }

    if (const auto& w = e.daw; ! w.id.empty())
    {
        s.bind (c++, w.id);
        s.bind (c++, (int64_t) w.fileSize);
        s.bind (c++, w.modified);
        s.bind (c++, w.current ? 1 : 0);
        s.bind (c++, w.analyzed ? 1 : 0);
        s.bind (c++, w.isLoop);
        s.bind (c++, w.tempo);
        s.bind (c++, w.beats);
        s.bind (c++, w.meterNumerator);
        s.bind (c++, w.meterDenominator);
        s.bind (c++, w.key.root);
        s.bind (c++, (int) w.key.mode);
        s.bind (c++, w.lengthSeconds);
        s.bind (c++, joinLines (w.tags));
    }
}

LoopIndex::Entry entryFromRow (const SqlStatement& s)
{
    LoopIndex::Entry e;
    auto& f = e.facts;
    auto& h = f.header;
    int c = 0;

    f.relativePath = s.text (c++);
    f.size = s.integer (c++);
    f.modifiedNs = s.integer (c++);
    f.readable = s.integer (c++) != 0;
    const auto format = s.integer (c++);
    h.format = format == (int) AudioFileType::aiff ? AudioFileType::aiff : (format == (int) AudioFileType::wav ? AudioFileType::wav : AudioFileType::unknown);
    h.sampleRate = s.real (c++);
    h.channels = (int) s.integer (c++);
    h.bitsPerSample = (int) s.integer (c++);
    h.isFloat = s.integer (c++) != 0;
    h.compressed = s.integer (c++) != 0;
    h.frames = (uint64_t) std::max<int64_t> (0, s.integer (c++));

    if (! s.isNull (c))
    {
        auto& a = h.acid;
        a.present = true;
        a.flags = (uint32_t) s.integer (c);
        a.rootNote = (int) s.integer (c + 1);
        a.beats = (int) s.integer (c + 2);
        a.meterNumerator = (int) s.integer (c + 3);
        a.meterDenominator = (int) s.integer (c + 4);
        a.tempo = s.real (c + 5);
    }

    c += 6;

    if (! s.isNull (c))
    {
        auto& b = h.appleLoop;
        b.present = true;
        b.beats = (int) s.integer (c);
        b.rootNote = (int) s.integer (c + 1);
        b.scale = (int) s.integer (c + 2);
        b.meterNumerator = (int) s.integer (c + 3);
        b.meterDenominator = (int) s.integer (c + 4);
        b.loopType = (int) s.integer (c + 5);
    }

    c += 6;

    if (! s.isNull (c))
    {
        auto& g = h.beatGrid;
        g.present = true;
        g.tempo = s.real (c);

        if (const auto bytes = s.bytes (c + 1); bytes > 0 && s.blob (c + 1) != nullptr)
        {
            g.beats.resize ((size_t) bytes / sizeof (double));
            std::memcpy (g.beats.data(), s.blob (c + 1), g.beats.size() * sizeof (double));
        }

        g.meterNumerator = (int) s.integer (c + 2);
        g.meterDenominator = (int) s.integer (c + 3);
        g.loopMode = (int) s.integer (c + 4);
        g.userEdited = s.integer (c + 5) != 0;
        g.duration = s.real (c + 6);
    }

    c += 7;

    if (! s.isNull (c))
    {
        auto& w = e.daw;
        w.id = s.text (c);
        w.fileSize = s.integer (c + 1);
        w.modified = s.real (c + 2);
        w.current = s.integer (c + 3) != 0;
        w.analyzed = s.integer (c + 4) != 0;
        w.isLoop = (int) s.integer (c + 5);
        w.tempo = s.real (c + 6);
        w.beats = (int) s.integer (c + 7);
        w.meterNumerator = (int) s.integer (c + 8);
        w.meterDenominator = (int) s.integer (c + 9);

        const auto root = (int) s.integer (c + 10);
        const auto mode = (int) s.integer (c + 11);
        if (root >= 0 && root < 12 && mode >= 0 && mode <= 2)
            w.key = { root, (Key::Mode) mode };

        w.lengthSeconds = s.real (c + 12);
        w.tags = splitLines (s.text (c + 13));
    }

    return e;
}

bool isAudioFile (const std::filesystem::path& path)
{
    auto extension = path.extension().string();
    std::transform (extension.begin(), extension.end(), extension.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return extension == ".wav" || extension == ".wave" || extension == ".aif" || extension == ".aiff" || extension == ".aifc";
}
} // namespace

//==============================================================================
LoopIndex::LoopIndex (const juce::File& r) : root (r) {}

juce::File LoopIndex::getDefaultFolder()
{
    auto* app = juce::JUCEApplicationBase::getInstance();
    const auto appName = app != nullptr ? app->getApplicationName() : juce::String ("Curve");

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support")
               .getChildFile (appName)
               .getChildFile ("Loop Library");
}

juce::File LoopIndex::getIndexFile (const juce::File& folder) const
{
    const auto name = juce::File::createLegalFileName (root.getFileName()).substring (0, 60);
    const auto hash = juce::String::toHexString (root.getFullPathName().hashCode64());
    return folder.getChildFile ((name.isEmpty() ? juce::String ("Root") : name) + " " + hash + ".sqlite");
}

juce::File LoopIndex::getAnalysisFile (const juce::File& folder) const
{
    return analysisFileFor (getIndexFile (folder));
}

juce::File LoopIndex::analysisFileFor (const juce::File& indexFile)
{
    return indexFile.getSiblingFile (indexFile.getFileNameWithoutExtension() + " analysis.sqlite");
}

namespace
{
// The analysis file's schema, as its user_version: another version is read as none, and detection
// runs again
constexpr int analysisVersion = 2;

constexpr const char* createAnalysis = R"(
CREATE TABLE IF NOT EXISTS analysis (
    path TEXT PRIMARY KEY, size INTEGER, modified INTEGER, present INTEGER,
    tempo REAL, tempo_source INTEGER, key_root INTEGER, key_mode INTEGER, key_source INTEGER,
    kick REAL, kind INTEGER, kind_source INTEGER, swing REAL, hits REAL, tempo_factor REAL, system INTEGER
) WITHOUT ROWID;
)";
}

bool LoopIndex::loadAnalysis (const juce::File& analysisFile)
{
    if (! analysisFile.existsAsFile())
        return false;

    Database d;

    if (sqlite3_open_v2 (readOnlyUri (analysisFile.getFullPathName().toStdString()).c_str(), &d.db,
                         SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) != SQLITE_OK)
        return false;

    // The analysis thread may be committing to it: waited for, rather than read as missing
    sqlite3_busy_timeout (d.db, 2000);

    {
        SqlStatement version (d.db, "PRAGMA user_version");
        if (! version.step() || version.integer (0) != analysisVersion)
            return false;
    }

    SqlStatement rows (d.db, "SELECT path, size, modified, present, tempo, tempo_source, key_root, key_mode, key_source, "
                             "kick, kind, kind_source, swing, hits, tempo_factor, system FROM analysis");

    if (! rows.ok())
        return false;

    std::unordered_map<std::string, Analysis> loaded;

    while (rows.step())
    {
        Analysis a;
        auto& found = a.detected;
        found.size = rows.integer (1);
        found.modifiedNs = rows.integer (2);
        found.present = rows.integer (3) != 0;
        found.userOnly = rows.integer (3) == 2;
        found.tempo = rows.real (4);
        found.tempoSource = (Source) rows.integer (5);
        found.key.root = (int) rows.integer (6);
        found.key.mode = (Key::Mode) rows.integer (7);
        found.keySource = (Source) rows.integer (8);
        found.kickNote = rows.real (9);
        found.kind = (Kind) rows.integer (10);
        found.kindSource = (Source) rows.integer (11);
        found.swing = rows.real (12);
        found.hitsPerBeat = rows.real (13);
        a.tempoFactor = rows.isNull (14) ? 1.0 : rows.real (14);
        found.systemTried = rows.integer (15) != 0;
        loaded[rows.text (0)] = a;
    }

    analysis = std::move (loaded);

    for (auto& e : entries)
        applyAnalysis (e);

    describeAll();
    return true;
}

void LoopIndex::applyAnalysis (Entry& e) const
{
    const auto found = analysis.find (e.facts.relativePath);
    e.detected = found != analysis.end() ? found->second.detected : DetectedFacts {};
    e.tempoFactor = found != analysis.end() ? found->second.tempoFactor : 1.0;
}

bool LoopIndex::hasAnalysis (const std::string& relativePath, const Analysis& a) const
{
    const auto found = analysis.find (relativePath);
    return found != analysis.end() && found->second.detected == a.detected && std::equal_to<double>() (found->second.tempoFactor, a.tempoFactor);
}

void LoopIndex::setAnalysis (const std::string& relativePath, const Analysis& a)
{
    analysis[relativePath] = a;

    if (const auto found = byPath.find (relativePath); found != byPath.end())
    {
        auto& e = entries[found->second];
        applyAnalysis (e);
        e.info = describe (e.facts, e.daw.id.empty() ? nullptr : &e.daw, &e.detected, e.tempoFactor);
    }
}

//==============================================================================
AnalysisWriter::AnalysisWriter (const juce::File& file)
{
    file.getParentDirectory().createDirectory();

    if (sqlite3_open_v2 (file.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK)
    {
        sqlite3_close (db);
        db = nullptr;
        return;
    }

    sqlite3_busy_timeout (db, 2000);
    int version = -1;
    bool isKnown = false;

    {
        SqlStatement v (db, "PRAGMA user_version");
        isKnown = v.step();

        if (isKnown)
            version = (int) v.integer (0);
    }

    // Couldn't be read, e.g. busy: left alone, as it may hold the user's fixes
    if (! isKnown)
    {
        sqlite3_close (db);
        db = nullptr;
        return;
    }

    // Another version's: started again
    if (version != analysisVersion)
        sqlExec (db, "DROP TABLE IF EXISTS analysis");

    if (! sqlExec (db, "PRAGMA journal_mode = WAL") || ! sqlExec (db, createAnalysis)
        || ! sqlExec (db, ("PRAGMA user_version = " + std::to_string (analysisVersion)).c_str()))
    {
        sqlite3_close (db);
        db = nullptr;
    }
}

AnalysisWriter::~AnalysisWriter()
{
    flush();
    sqlite3_close (db);
}

bool AnalysisWriter::write (const std::string& relativePath, const LoopIndex::Analysis& a)
{
    if (db == nullptr)
        return false;

    // Unless one's still open, from a commit that didn't go through
    if (sqlite3_get_autocommit (db) != 0)
        sqlExec (db, "BEGIN");

    SqlStatement row (db, "INSERT OR REPLACE INTO analysis VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16)");
    const auto& d = a.detected;
    row.bind (1, relativePath);
    row.bind (2, (int64_t) d.size);
    row.bind (3, (int64_t) d.modifiedNs);
    row.bind (4, ! d.present ? 0 : d.userOnly ? 2 : 1);
    row.bind (5, d.tempo);
    row.bind (6, (int) d.tempoSource);
    row.bind (7, d.key.root);
    row.bind (8, (int) d.key.mode);
    row.bind (9, (int) d.keySource);
    row.bind (10, d.kickNote);
    row.bind (11, (int) d.kind);
    row.bind (12, (int) d.kindSource);
    row.bind (13, d.swing);
    row.bind (14, d.hitsPerBeat);
    row.bind (15, a.tempoFactor);
    row.bind (16, d.systemTried ? 1 : 0);
    const bool ok = row.run();

    if (++pending >= 50)
        flush();

    return ok;
}

void AnalysisWriter::flush()
{
    // Not committed, e.g. while a reader held it too long: the rows stay in the transaction, which
    // the next flush commits. One SQLite ended itself has nothing left to commit
    if (db != nullptr && sqlite3_get_autocommit (db) == 0 && ! sqlExec (db, "COMMIT")
        && sqlite3_get_autocommit (db) == 0)
        return;

    pending = 0;
}

//==============================================================================
const LoopIndex::Entry* LoopIndex::find (const std::string& relativePath) const
{
    const auto found = byPath.find (relativePath);
    return found != byPath.end() ? &entries[found->second] : nullptr;
}

bool LoopIndex::load (const juce::File& indexFile)
{
    if (! indexFile.existsAsFile())
        return false;

    Database d;

    if (sqlite3_open_v2 (readOnlyUri (indexFile.getFullPathName().toStdString()).c_str(), &d.db,
                         SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) != SQLITE_OK)
        return false;

    sqlite3_busy_timeout (d.db, 2000);

    {
        SqlStatement version (d.db, "PRAGMA user_version");
        if (! version.step() || version.integer (0) != indexVersion)
            return false;

        SqlStatement meta (d.db, "SELECT value FROM meta WHERE key = 'root'");
        if (! meta.step() || meta.text (0) != root.getFullPathName().toStdString())
            return false;
    }

    SqlStatement rows (d.db, "SELECT * FROM files");

    if (! rows.ok() || sqlite3_column_count (rows.s) != columnCount)
        return false;

    std::vector<Entry> loaded;

    while (rows.step())
        loaded.push_back (entryFromRow (rows));

    // Without describing: setEntries() does, with the analysis
    analysis.clear();
    loadAnalysis (analysisFileFor (indexFile));
    setEntries (std::move (loaded));
    return true;
}

bool LoopIndex::save (const juce::File& indexFile) const
{
    // Never into the loop folder
    if (indexFile.isAChildOf (root) || indexFile == root)
        return false;

    if (! indexFile.getParentDirectory().createDirectory())
        return false;

    // Written whole to a file beside it, then moved over it, so a reader never sees half an index
    juce::TemporaryFile temp (indexFile);

    {
        Database d;

        if (sqlite3_open_v2 (temp.getFile().getFullPathName().toRawUTF8(), &d.db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK)
            return false;

        if (! sqlExec (d.db, "PRAGMA journal_mode = OFF; PRAGMA synchronous = OFF")
            || ! sqlExec (d.db, createFiles)
            || ! sqlExec (d.db, ("PRAGMA user_version = " + std::to_string (indexVersion)).c_str())
            || ! sqlExec (d.db, "BEGIN"))
            return false;

        {
            SqlStatement meta (d.db, "INSERT INTO meta VALUES ('root', ?1)");
            meta.bind (1, root.getFullPathName().toStdString());

            if (! meta.run())
                return false;
        }

        std::string insert = "INSERT INTO files VALUES (?";
        for (int i = 1; i < columnCount; ++i)
            insert += ", ?";
        insert += ")";

        SqlStatement row (d.db, insert.c_str());

        for (const auto& e : entries)
        {
            bindEntry (row, e);

            if (! row.run())
                return false;

            row.reset();
        }

        if (! sqlExec (d.db, "COMMIT"))
            return false;
    }

    return temp.overwriteTargetFileWithTemporary();
}

void LoopIndex::setEntries (std::vector<Entry> newEntries)
{
    entries = std::move (newEntries);
    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b) { return a.facts.relativePath < b.facts.relativePath; });

    byPath.clear();

    for (size_t i = 0; i < entries.size(); ++i)
    {
        byPath[entries[i].facts.relativePath] = i;
        applyAnalysis (entries[i]);
    }

    describeAll();
}

void LoopIndex::describeAll()
{
    std::vector<std::string> paths;
    paths.reserve (entries.size());

    for (auto& e : entries)
    {
        e.info = describe (e.facts, e.daw.id.empty() ? nullptr : &e.daw, &e.detected, e.tempoFactor);
        paths.push_back (e.facts.relativePath);
    }

    const auto grouping = groupFiles (paths);

    for (size_t i = 0; i < entries.size(); ++i)
    {
        entries[i].leader = grouping.leader[i];
        entries[i].membership = grouping.membership[i];
    }
}

//==============================================================================
ScanSummary scanRoot (LoopIndex& index, const ScanOptions& options,
                      const std::function<bool()>& shouldStop, std::atomic<int>* filesSeen)
{
    namespace fs = std::filesystem;

    ScanSummary summary;
    const auto started = juce::Time::getMillisecondCounterHiRes();
    const auto& rootFile = index.getRoot();

    if (! rootFile.isDirectory())
    {
        summary.offline = true;
        return summary;
    }

    const fs::path rootPath (rootFile.getFullPathName().toStdString());
    const auto rootText = rootPath.string();
    std::vector<LoopIndex::Entry> found;
    std::error_code error;

    // Each folder with its own error, so one that can't be opened (not Curve's to read, or gone since)
    // is skipped, rather than ending the walk
    std::vector<fs::path> folders { rootPath };

    while (! folders.empty() && ! error)
    {
        const auto folder = folders.back();
        folders.pop_back();
        std::error_code folderError;

        for (fs::directory_iterator it (folder, folderError), end; ! folderError && it != end; it.increment (folderError))
        {
            if (shouldStop && shouldStop())
            {
                summary.cancelled = true;
                return summary;
            }

            const auto& path = it->path();
            const auto name = path.filename().string();

            // Asked of each file with its own error: one that can't be looked at is skipped, rather
            // than ending the walk
            std::error_code entryError;

            // Hidden files and folders, and the "._" files macOS leaves on other disks
            if (! name.empty() && name[0] == '.')
                continue;

            if (it->is_symlink (entryError))
                continue;

            if (it->is_directory (entryError))
            {
                folders.push_back (path);
                continue;
            }

            if (! it->is_regular_file (entryError) || ! isAudioFile (path))
                continue;

            struct stat info {};

            if (::lstat (path.c_str(), &info) != 0)
                continue;

            auto relative = path.string().substr (std::min (rootText.size() + 1, path.string().size()));

            LoopIndex::Entry e;
            e.facts.relativePath = relative;
            e.facts.size = (int64_t) info.st_size;
            e.facts.modifiedNs = (int64_t) info.st_mtimespec.tv_sec * 1000000000 + info.st_mtimespec.tv_nsec;

            ++summary.files;

            if (filesSeen != nullptr)
                filesSeen->store (summary.files);

            if (const auto* previous = index.find (relative);
                previous != nullptr && previous->facts.readable && previous->facts.size == e.facts.size && previous->facts.modifiedNs == e.facts.modifiedNs)
            {
                e.facts = previous->facts;
                ++summary.reused;
            }
            else
            {
                const auto header = readAudioHeader (path.string());
                e.facts.readable = header.has_value();

                if (header)
                    e.facts.header = *header;
                else
                    ++summary.unreadable;

                ++summary.read;
            }

            found.push_back (std::move (e));
        }

        const bool canSkip = folderError == std::errc::permission_denied || folderError == std::errc::operation_not_permitted
                          || (folderError == std::errc::no_such_file_or_directory && rootFile.isDirectory());

        if (folderError && (folder == rootPath || ! canSkip))
            error = folderError;
    }

    // The walk itself failed part way (the drive unplugged, say): what was found is only part of
    // it, so the index stays as it was rather than losing the rest
    if (error)
    {
        summary.offline = ! rootFile.isDirectory();
        summary.failed = true;
        return summary;
    }

    // Every file found was either reused from the old index or is new
    const int newFiles = (int) std::count_if (found.begin(), found.end(), [&index] (const LoopIndex::Entry& e)
                                              { return index.find (e.facts.relativePath) == nullptr; });
    summary.removed = (int) index.getEntries().size() - (summary.files - newFiles);

    // The DAW's analysis, where it's of the file as it is now
    if (options.useDawAnalysis)
    {
        DawLoopDatabase daw (options.dawFolder);

        if (daw.isAvailable())
        {
            auto facts = daw.readFolder (rootText);
            summary.dawCoverage = daw.getCoverage();

            for (auto& e : found)
            {
                const auto match = facts.find (e.facts.relativePath);

                if (match == facts.end())
                    continue;

                e.daw = std::move (match->second);

                if (e.daw.analyzed)
                {
                    const double modified = (double) e.facts.modifiedNs * 1.0e-9;
                    e.daw.current = e.daw.fileSize == e.facts.size && std::abs (e.daw.modified - modified) < 0.01;
                    ++(e.daw.current ? summary.dawCurrent : summary.dawStale);
                }
            }
        }
        else
        {
            summary.dawProblem = daw.getProblem();
        }
    }

    index.setEntries (std::move (found));

    if (options.indexFolder != juce::File())
        summary.saved = index.save (index.getIndexFile (options.indexFolder));

    summary.seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
    return summary;
}

//==============================================================================
LoopScanner::LoopScanner (const juce::File& r, ScanOptions o)
    : juce::Thread ("Loop Library Scanner"), root (r), options (std::move (o))
{
}

LoopScanner::~LoopScanner()
{
    cancel();
}

void LoopScanner::start()
{
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void LoopScanner::cancel()
{
    stopThread (10000);
}

void LoopScanner::run()
{
    // Only for as long as the scan: a large library's takes tens of megabytes
    LoopIndex index (root);

    if (options.indexFolder != juce::File())
    {
        if (index.load (index.getIndexFile (options.indexFolder)))
        {
            if (onLoaded != nullptr)
                onLoaded (index);
        }
        else
        {
            // No index (or an old one), but what detection found is kept
            index.loadAnalysis (index.getAnalysisFile (options.indexFolder));
        }
    }

    const auto summary = scanRoot (index, options, [this] { return threadShouldExit(); }, &filesSeen);

    if (onFinished != nullptr && ! summary.cancelled)
        onFinished (index, summary);
}
} // namespace Loops
