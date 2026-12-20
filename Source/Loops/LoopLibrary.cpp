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
                r->index = withTempoFactors (*r, std::move (index));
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

    for (auto* e : xml->getChildWithTagNameIterator ("ROOT"))
    {
        const auto path = e->getStringAttribute ("path");

        if (juce::File::isAbsolutePath (path) && findRoot (juce::File (path)) == nullptr)
        {
            auto root = std::make_unique<Root>();
            root->folder = juce::File (path);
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

    for (const auto& r : roots)
        xml.createNewChildElement ("ROOT")->setAttribute ("path", r->folder.getFullPathName());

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
std::shared_ptr<const LoopIndex> LoopLibrary::withTempoFactors (const Root& r, std::shared_ptr<const LoopIndex> index)
{
    if (index == nullptr || r.tempoFactors.empty())
        return index;

    auto copy = std::make_shared<LoopIndex> (*index);

    for (const auto& [path, factor] : r.tempoFactors)
    {
        const auto& known = copy->getAnalysis();
        auto analysis = known.count (path) > 0 ? known.at (path) : LoopIndex::Analysis {};
        analysis.tempoFactor = factor;
        copy->setAnalysis (path, analysis);
    }

    return copy;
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

    // At once in what's shown; saved by detection's thread, or here without one
    auto copy = std::make_shared<LoopIndex> (*r->index);
    const auto& known = copy->getAnalysis();
    auto analysis = known.count (relativePath) > 0 ? known.at (relativePath) : LoopIndex::Analysis {};
    analysis.tempoFactor = factor;
    copy->setAnalysis (relativePath, analysis);
    r->index = copy;
    r->tempoFactors[relativePath] = factor;

    if (detector != nullptr)
    {
        detector->setTempoFactor (rootFolder, relativePath, analysis);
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
                r->index = withTempoFactors (*r, copy);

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
