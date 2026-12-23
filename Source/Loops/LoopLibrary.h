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
#include "LoopDetector.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace Loops
{
//==============================================================================
/**
    The Loop Player's library: the loop folders the user has added (its roots), each one's index,
    and scanning them. One for the app, shared by every Loop Player's window: its settings and
    indexes are Curve's own, in Application Support, not in any preset.

    Opening it loads each root's saved index and then rescans the root, both on a thread of the
    root's own (see LoopScanner), so what was known shows at once and changes come in after. Each
    scanned root then goes to detection (see LoopDetector), which fills in, in the background, what
    the names and the DAW's analysis don't give.
    Everything here is on the message thread; it says when anything changes as a ChangeBroadcaster.
*/
class LoopLibrary final : public juce::ChangeBroadcaster
{
public:
    /** Its settings and indexes in Curve's own folder (see LoopIndex::getDefaultFolder()). */
    LoopLibrary();

    /** Its settings and indexes in a folder given, for tests; detection only if asked for. */
    explicit LoopLibrary (const juce::File& folder, bool scanOnOpening = true, bool detect = false);

    ~LoopLibrary() override;

    struct Root
    {
        juce::File folder;
        std::shared_ptr<const LoopIndex> index;     // what's known, or none yet
        bool scanning = false;
        bool scanned = false;                        // since opening
        int filesSeen = 0;                           // by the scan going on
        ScanSummary summary;                         // the last scan's
        int generation = 0;                          // of its index, from scans
        std::map<std::string, LoopIndex::Analysis> fixes;   // the user's to tempos since opening, which an index read before them lacks
        std::set<std::string> favorites;             // by path from the folder

        struct PackGenres { Genres added = 0, removed = 0; };
        std::map<std::string, PackGenres> packGenres;   // the user's changes to what a pack's names give

        bool isOnline() const { return folder.isDirectory(); }
    };

    const std::vector<std::unique_ptr<Root>>& getRoots() const     { return roots; }

    /** Adds a folder, and scans it. False if it's already in, or inside or holding one that is. */
    bool addRoot (const juce::File& folder);

    /** Takes a folder out, and deletes its index (Curve's own file, never anything in the folder). */
    void removeRoot (const juce::File& folder);

    void rescan (const juce::File& folder);
    void rescanAll();
    bool isScanning() const;

    /** Whether to use a DAW's analysis of the folders, where it has one. On unless turned off. */
    bool getUseDawAnalysis() const                  { return useDawAnalysis; }
    void setUseDawAnalysis (bool shouldUse);

    /** Whether to use the system's music analysis (macOS 27 and later) in detection. On unless
        turned off. */
    bool getUseSystemAnalysis() const               { return useSystemAnalysis; }
    void setUseSystemAnalysis (bool shouldUse);
    static bool isSystemAnalysisAvailable();

    /** The user's fix to a loop's tempo: 2 (doubled), 0.5 (halved) or 1 (as found). Saved in the
        root's analysis file, never in the loop's. */
    void setTempoFactor (const juce::File& root, const std::string& relativePath, double factor);

    /** A loop's tempo as the user gives it, by its length: that many bars of its beats. It's used
        before any other, exactly. Saved as setTempoFactor()'s is. */
    void setBars (const juce::File& root, const std::string& relativePath, int bars);

    /** The user's favorites, kept with the library's settings. */
    bool isFavorite (const juce::File& root, const std::string& relativePath) const;
    void setFavorite (const juce::File& root, const std::string& relativePath, bool favorite);

    /** The genres there are, numbered: Loops::Genre's, then the user's own. A number whose name is
        empty isn't in use: its genre was deleted. */
    int getNumGenres() const                        { return numGenres + (int) ownGenres.size(); }
    juce::String getGenreName (int genre) const;
    juce::String getGenreNames (Genres genres) const    { return juce::String::fromUTF8 (genreNames (genres, ownGenres).c_str()); }
    static bool isOwnGenre (int genre)              { return genre >= numGenres; }

    /** The number of the genre with this name, whatever its case, or -1. */
    int findGenre (const juce::String& name) const;

    /** Adds a genre of the user's own, and gives its number; or that of the one there with that name.
        -1 if the name's empty, or there are too many. Kept with the library's settings. */
    int addGenre (const juce::String& name);

    /** Renames one of the user's own (false if the name's empty or taken), or deletes it, from every pack. */
    bool renameGenre (int genre, const juce::String& name);
    void removeGenre (int genre);

    /** A loop's genres: its names', with the user's changes to its pack's. */
    static Genres getGenres (const Root&, const LoopInfo&);

    /** Puts every loop of a pack in a genre, or takes them out, whatever their names say. Kept
        with the library's settings. */
    void setPackGenre (const juce::File& root, const std::string& pack, Genre, bool isIn);

    /** Whether the user has changed a pack's genres, and back to what its names give. */
    bool hasPackGenres (const juce::File& root, const std::string& pack) const;
    void clearPackGenres (const juce::File& root, const std::string& pack);

    /** Detection's progress: loops analyzed of those it has to, and whether it's at work. */
    int getDetectionDone() const                    { return detector != nullptr ? detector->getDone() : 0; }
    int getDetectionTotal() const                   { return detector != nullptr ? detector->getTotal() : 0; }
    bool isDetecting() const                        { return detector != nullptr && detector->isWorking(); }
    int getSystemDone() const                       { return detector != nullptr ? detector->getSystemDone() : 0; }
    int getSystemTotal() const                      { return detector != nullptr ? detector->getSystemTotal() : 0; }
    bool isDetectingBySystem() const                { return detector != nullptr && detector->isWorkingOnSystemPass(); }

    /** These loops of a root analyzed first: those the browser shows, in its order. */
    void prioritize (const juce::File& root, std::vector<std::string> relativePaths)
    {
        if (detector != nullptr)
            detector->prioritize (root, std::move (relativePaths));
    }

    /** Polls the scans' progress, for a window to call on a timer: true if anything moved. */
    bool updateProgress();

    const juce::File& getFolder() const             { return folder; }

private:
    juce::File folder;
    std::vector<std::unique_ptr<Root>> roots;
    std::vector<std::unique_ptr<LoopScanner>> scanners;     // one a root, in step with roots
    bool useDawAnalysis = true, useSystemAnalysis = true;
    std::vector<std::string> ownGenres;                     // the user's, by name; empty for one deleted
    std::unique_ptr<LoopDetector> detector;
    int shownDetected = -1;

    juce::File getSettingsFile() const  { return folder.getChildFile ("Library.xml"); }
    void loadSettings();
    void saveSettings() const;
    void startScan (size_t index);
    Root* findRoot (const juce::File&);
    void fix (Root&, const std::string& relativePath, const LoopIndex::Analysis&);
    static std::shared_ptr<const LoopIndex> withFixes (const Root&, std::shared_ptr<const LoopIndex>);

    JUCE_DECLARE_WEAK_REFERENCEABLE (LoopLibrary)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopLibrary)
};
} // namespace Loops
