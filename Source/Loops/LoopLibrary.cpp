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


#include "LoopLibrary.h"
#include "SystemMusicAnalysis.h"

namespace Loops
{
// Without commas, which part the names where they're saved
static juce::String asGenreName (const juce::String& s)     { return s.replaceCharacter (',', ' ').trim().substring (0, 40).trim(); }

LoopLibrary::LoopLibrary() : LoopLibrary (LoopIndex::getDefaultFolder(), true, true) {}

LoopLibrary::LoopLibrary (const juce::File& f, bool scanOnOpening, bool detect) : folder (f)
{
    loadSettings();

    if (detect)
    {
        detector = std::make_unique<LoopDetector> (folder);
        detector->setUseSystemAnalysis (useSystemAnalysis);

        // What detection found: taken if it's from the root's latest index
        detector->onUpdated = [this] (const juce::File& rootFolder, std::shared_ptr<const LoopIndex> index, int generation)
        {
            if (auto* r = findRoot (rootFolder); r != nullptr && r->generation == generation)
            {
                r->index = withFixes (*r, std::move (index));
                sendChangeMessage();
            }
        };
    }

    if (scanOnOpening)
        rescanAll();
}

LoopLibrary::~LoopLibrary()
{
    detector = nullptr;

    // Each stops between files; what they'd post back is dropped, this being gone
    for (auto& s : scanners)
        if (s != nullptr)
            s->cancel();
}

void LoopLibrary::loadSettings()
{
    const auto xml = juce::XmlDocument::parse (getSettingsFile());

    if (xml == nullptr || ! xml->hasTagName ("LOOPLIBRARY"))
        return;

    useDawAnalysis = xml->getBoolAttribute ("useDawAnalysis", true);
    useSystemAnalysis = xml->getBoolAttribute ("useSystemAnalysis", true);

    // Before the packs, which name them
    for (auto* e : xml->getChildWithTagNameIterator ("GENRE"))
        if (const auto name = asGenreName (e->getStringAttribute ("name")); name.isNotEmpty() && findGenre (name) < 0 && getNumGenres() < maxGenres)
            ownGenres.push_back (name.toStdString());

    for (auto* e : xml->getChildWithTagNameIterator ("ROOT"))
    {
        const auto path = e->getStringAttribute ("path");

        if (juce::File::isAbsolutePath (path) && findRoot (juce::File (path)) == nullptr)
        {
            auto root = std::make_unique<Root>();
            root->folder = juce::File (path);

            for (auto* f : e->getChildWithTagNameIterator ("FAVORITE"))
                root->favorites.insert (f->getStringAttribute ("path").toStdString());

            for (auto* p : e->getChildWithTagNameIterator ("PACK"))
                root->packGenres[p->getStringAttribute ("name").toStdString()] = { genresFromNames (p->getStringAttribute ("inGenres").toStdString(), ownGenres),
                                                                                   genresFromNames (p->getStringAttribute ("notInGenres").toStdString(), ownGenres) };

            roots.push_back (std::move (root));
            scanners.emplace_back();
        }
    }
}

void LoopLibrary::saveSettings() const
{
    juce::XmlElement xml ("LOOPLIBRARY");
    xml.setAttribute ("useDawAnalysis", useDawAnalysis);
    xml.setAttribute ("useSystemAnalysis", useSystemAnalysis);

    for (const auto& name : ownGenres)
        if (! name.empty())
            xml.createNewChildElement ("GENRE")->setAttribute ("name", juce::String::fromUTF8 (name.c_str()));

    for (const auto& r : roots)
    {
        auto* e = xml.createNewChildElement ("ROOT");
        e->setAttribute ("path", r->folder.getFullPathName());

        for (const auto& path : r->favorites)
            e->createNewChildElement ("FAVORITE")->setAttribute ("path", juce::String::fromUTF8 (path.c_str()));

        for (const auto& [pack, genres] : r->packGenres)
        {
            auto* p = e->createNewChildElement ("PACK");
            p->setAttribute ("name", juce::String::fromUTF8 (pack.c_str()));
            p->setAttribute ("inGenres", getGenreNames (genres.added));
            p->setAttribute ("notInGenres", getGenreNames (genres.removed));
        }
    }

    folder.createDirectory();
    xml.writeTo (getSettingsFile());
}

LoopLibrary::Root* LoopLibrary::findRoot (const juce::File& f)
{
    for (auto& r : roots)
        if (r->folder == f)
            return r.get();

    return nullptr;
}

// An index with the user's fixes on it: it may have been read, or copied, before they were made
std::shared_ptr<const LoopIndex> LoopLibrary::withFixes (const Root& r, std::shared_ptr<const LoopIndex> index)
{
    if (index == nullptr || r.fixes.empty())
        return index;

    // Copied only if it lacks one: a large library's takes tens of megabytes, and detection shares it
    std::shared_ptr<LoopIndex> copy;

    for (const auto& [path, fixed] : r.fixes)
    {
        const auto& known = index->getAnalysis();
        auto analysis = known.count (path) > 0 ? known.at (path) : LoopIndex::Analysis {};
        analysis.tempoFactor = fixed.tempoFactor;

        if (fixed.detected.tempoSource == Source::user)
        {
            auto& d = analysis.detected;

            // With what's been found of it since
            if (d.present && d.size == fixed.detected.size && d.modifiedNs == fixed.detected.modifiedNs)
            {
                d.tempo = fixed.detected.tempo;
                d.tempoSource = Source::user;
            }
            else
            {
                d = fixed.detected;
            }
        }

        if (index->hasAnalysis (path, analysis))
            continue;

        if (copy == nullptr)
        {
            copy = std::make_shared<LoopIndex> (*index);
            index = copy;
        }

        copy->setAnalysis (path, analysis);
    }

    return index;
}

bool LoopLibrary::addRoot (const juce::File& f)
{
    if (! f.isDirectory() || f == folder || folder.isAChildOf (f))
        return false;

    // One index a file: a folder inside another root, or holding one, would list files twice
    for (const auto& r : roots)
        if (r->folder == f || f.isAChildOf (r->folder) || r->folder.isAChildOf (f))
            return false;

    auto root = std::make_unique<Root>();
    root->folder = f;
    roots.push_back (std::move (root));
    scanners.emplace_back();
    saveSettings();
    startScan (roots.size() - 1);
    sendChangeMessage();
    return true;
}

void LoopLibrary::removeRoot (const juce::File& f)
{
    for (size_t i = 0; i < roots.size(); ++i)
    {
        if (roots[i]->folder != f)
            continue;

        if (scanners[i] != nullptr)
            scanners[i]->cancel();

        if (detector != nullptr)
            detector->removeRoot (f);

        // Curve's own files for it: the index, and detection's (whose writer may still be closing:
        // a leftover is read as another version's next time, or used if the folder comes back)
        LoopIndex (f).getIndexFile (folder).deleteFile();

        for (const auto& name : { juce::String(), juce::String ("-wal"), juce::String ("-shm") })
            juce::File (LoopIndex (f).getAnalysisFile (folder).getFullPathName() + name).deleteFile();
        roots.erase (roots.begin() + (long) i);
        scanners.erase (scanners.begin() + (long) i);
        saveSettings();
        sendChangeMessage();
        return;
    }
}

void LoopLibrary::rescan (const juce::File& f)
{
    for (size_t i = 0; i < roots.size(); ++i)
        if (roots[i]->folder == f)
            startScan (i);
}

void LoopLibrary::rescanAll()
{
    for (size_t i = 0; i < roots.size(); ++i)
        startScan (i);
}

bool LoopLibrary::isScanning() const
{
    return std::any_of (roots.begin(), roots.end(), [] (const auto& r) { return r->scanning; });
}

void LoopLibrary::setUseDawAnalysis (bool shouldUse)
{
    if (shouldUse == useDawAnalysis)
        return;

    useDawAnalysis = shouldUse;
    saveSettings();
    rescanAll();
    sendChangeMessage();
}

void LoopLibrary::setUseSystemAnalysis (bool shouldUse)
{
    if (shouldUse == useSystemAnalysis)
        return;

    useSystemAnalysis = shouldUse;

    if (detector != nullptr)
        detector->setUseSystemAnalysis (shouldUse);

    saveSettings();
    sendChangeMessage();
}

bool LoopLibrary::isSystemAnalysisAvailable()
{
    return SystemMusicAnalysis::isAvailable();
}

void LoopLibrary::setTempoFactor (const juce::File& rootFolder, const std::string& relativePath, double factor)
{
    auto* r = findRoot (rootFolder);

    if (r == nullptr || r->index == nullptr)
        return;

    const auto& known = r->index->getAnalysis();
    auto analysis = known.count (relativePath) > 0 ? known.at (relativePath) : LoopIndex::Analysis {};
    analysis.tempoFactor = factor;
    fix (*r, relativePath, analysis);
}

void LoopLibrary::setBars (const juce::File& rootFolder, const std::string& relativePath, int bars)
{
    auto* r = findRoot (rootFolder);
    const auto* entry = r != nullptr && r->index != nullptr ? r->index->find (relativePath) : nullptr;

    if (entry == nullptr || bars <= 0 || entry->info.seconds <= 0)
        return;

    // With what detection found of its key, kick and kind, if it has been analyzed
    LoopIndex::Analysis analysis;
    analysis.detected = entry->detected;
    auto& d = analysis.detected;
    d.userOnly = d.userOnly || ! d.present || d.size != entry->facts.size || d.modifiedNs != entry->facts.modifiedNs;
    d.present = true;
    d.size = entry->facts.size;
    d.modifiedNs = entry->facts.modifiedNs;
    d.tempo = bars * juce::jmax (1, entry->info.beatsPerBar) * 60.0 / entry->info.seconds;
    d.tempoSource = Source::user;
    fix (*r, relativePath, analysis);
}

bool LoopLibrary::isFavorite (const juce::File& rootFolder, const std::string& relativePath) const
{
    for (const auto& r : roots)
        if (r->folder == rootFolder)
            return r->favorites.count (relativePath) > 0;

    return false;
}

void LoopLibrary::setFavorite (const juce::File& rootFolder, const std::string& relativePath, bool favorite)
{
    auto* r = findRoot (rootFolder);

    if (r == nullptr || (r->favorites.count (relativePath) > 0) == favorite)
        return;

    if (favorite)
        r->favorites.insert (relativePath);
    else
        r->favorites.erase (relativePath);

    saveSettings();
    sendChangeMessage();
}

juce::String LoopLibrary::getGenreName (int genre) const
{
    if (genre < numGenres)
        return genre >= 0 ? juce::String (genreName ((Genre) genre)) : juce::String();

    return genre < getNumGenres() ? juce::String::fromUTF8 (ownGenres[(size_t) (genre - numGenres)].c_str()) : juce::String();
}

int LoopLibrary::findGenre (const juce::String& name) const
{
    for (int i = 0; i < getNumGenres(); ++i)
        if (const auto there = getGenreName (i); there.isNotEmpty() && there.equalsIgnoreCase (name.trim()))
            return i;

    return -1;
}

int LoopLibrary::addGenre (const juce::String& name)
{
    const auto wanted = asGenreName (name);

    if (const auto there = findGenre (wanted); there >= 0 || wanted.isEmpty())
        return there;

    // Where one was deleted, if any was
    auto place = std::find (ownGenres.begin(), ownGenres.end(), std::string());

    if (place == ownGenres.end())
    {
        if (getNumGenres() >= maxGenres)
            return -1;

        place = ownGenres.insert (place, std::string());
    }

    *place = wanted.toStdString();
    const auto added = numGenres + (int) (place - ownGenres.begin());
    saveSettings();
    sendChangeMessage();
    return added;
}

bool LoopLibrary::renameGenre (int genre, const juce::String& name)
{
    const auto wanted = asGenreName (name);
    const auto there = findGenre (wanted);

    if (! isOwnGenre (genre) || getGenreName (genre).isEmpty() || wanted.isEmpty() || (there >= 0 && there != genre))
        return false;

    ownGenres[(size_t) (genre - numGenres)] = wanted.toStdString();
    saveSettings();
    sendChangeMessage();
    return true;
}

void LoopLibrary::removeGenre (int genre)
{
    if (! isOwnGenre (genre) || getGenreName (genre).isEmpty())
        return;

    ownGenres[(size_t) (genre - numGenres)].clear();

    for (auto& r : roots)
    {
        for (auto it = r->packGenres.begin(); it != r->packGenres.end();)
        {
            it->second.added &= ~genreBit ((Genre) genre);
            it->second.removed &= ~genreBit ((Genre) genre);
            it = it->second.added == 0 && it->second.removed == 0 ? r->packGenres.erase (it) : std::next (it);
        }
    }

    saveSettings();
    sendChangeMessage();
}

Genres LoopLibrary::getGenres (const Root& r, const LoopInfo& info)
{
    if (! r.packGenres.empty())
        if (const auto p = r.packGenres.find (info.pack); p != r.packGenres.end())
            return (info.genres | p->second.added) & ~p->second.removed;

    return info.genres;
}

void LoopLibrary::setPackGenre (const juce::File& rootFolder, const std::string& pack, Genre genre, bool isIn)
{
    if (auto* r = findRoot (rootFolder))
    {
        auto& p = r->packGenres[pack];
        (isIn ? p.added : p.removed) |= genreBit (genre);
        (isIn ? p.removed : p.added) &= ~genreBit (genre);
        saveSettings();
        sendChangeMessage();
    }
}

bool LoopLibrary::hasPackGenres (const juce::File& rootFolder, const std::string& pack) const
{
    for (const auto& r : roots)
        if (r->folder == rootFolder)
            return r->packGenres.count (pack) > 0;

    return false;
}

void LoopLibrary::clearPackGenres (const juce::File& rootFolder, const std::string& pack)
{
    if (auto* r = findRoot (rootFolder); r != nullptr && r->packGenres.erase (pack) > 0)
    {
        saveSettings();
        sendChangeMessage();
    }
}

// A fix of the user's: at once in what's shown; saved by detection's thread, or here without one
void LoopLibrary::fix (Root& r, const std::string& relativePath, const LoopIndex::Analysis& analysis)
{
    auto copy = std::make_shared<LoopIndex> (*r.index);
    copy->setAnalysis (relativePath, analysis);
    r.index = copy;
    r.fixes[relativePath] = analysis;

    if (detector != nullptr)
    {
        detector->setTempoFactor (r.folder, relativePath, analysis);
    }
    else
    {
        AnalysisWriter writer (copy->getAnalysisFile (folder));
        writer.write (relativePath, analysis);
    }

    sendChangeMessage();
}

void LoopLibrary::startScan (size_t i)
{
    auto& root = *roots[i];

    // One scan of a root at a time: a rescan asked for during one waits for the next ask
    if (scanners[i] != nullptr && scanners[i]->isScanning())
        return;

    ScanOptions options;
    options.indexFolder = folder;
    options.useDawAnalysis = useDawAnalysis;

    auto scanner = std::make_unique<LoopScanner> (root.folder, options);
    const juce::WeakReference<LoopLibrary> weak (this);
    const auto rootFolder = root.folder;

    // Called on the scanner's thread: the index is copied, and handed over on the message thread
    auto post = [weak, rootFolder] (const LoopIndex& index, const ScanSummary* summary)
    {
        auto copy = std::make_shared<const LoopIndex> (index);
        std::shared_ptr<ScanSummary> result = summary != nullptr ? std::make_shared<ScanSummary> (*summary) : nullptr;

        juce::MessageManager::callAsync ([weak, rootFolder, copy, result]
        {
            auto* library = weak.get();
            if (library == nullptr)
                return;

            auto* r = library->findRoot (rootFolder);
            if (r == nullptr)
                return;

            // An offline root's scan, or one that failed part way, has nothing new: the index loaded stays
            const bool nothingNew = result != nullptr && (result->offline || result->failed);
            if (! nothingNew || r->index == nullptr)
                r->index = withFixes (*r, copy);

            if (result != nullptr)
            {
                r->summary = *result;
                r->scanning = false;
                r->scanned = true;

                // Scanned: detection takes it from here
                if (! nothingNew && r->index != nullptr && library->detector != nullptr)
                    library->detector->setIndex (rootFolder, r->index, ++r->generation);
            }

            library->sendChangeMessage();
        });
    };

    scanner->onLoaded = [post] (const LoopIndex& index) { post (index, nullptr); };
    scanner->onFinished = [post] (const LoopIndex& index, const ScanSummary& summary) { post (index, &summary); };

    root.scanning = true;
    root.filesSeen = 0;
    scanners[i] = std::move (scanner);
    scanners[i]->start();
}

bool LoopLibrary::updateProgress()
{
    bool changed = false;

    if (const auto detected = (getDetectionDone() + getSystemDone()) * (isDetecting() ? 1 : -1); detected != shownDetected)
    {
        shownDetected = detected;
        changed = true;
    }

    for (size_t i = 0; i < roots.size(); ++i)
    {
        auto& r = *roots[i];

        if (r.scanning && scanners[i] != nullptr)
        {
            const auto seen = scanners[i]->getFilesSeen();

            if (seen != r.filesSeen)
            {
                r.filesSeen = seen;
                changed = true;
            }
        }
    }

    return changed;
}
} // namespace Loops
