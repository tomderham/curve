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

#include <memory>
#include <vector>

namespace Loops
{
//==============================================================================
/**
    The Loop Player's library: the loop folders the user has added (its roots), each one's index,
    and scanning them. One for the app, shared by every Loop Player's window: its settings and
    indexes are Curve's own, in Application Support, not in any preset.

    Opening it loads each root's saved index and then rescans the root, both on a thread of the
    root's own (see LoopScanner), so what was known shows at once and changes come in after.
    Everything here is on the message thread; it says when anything changes as a ChangeBroadcaster.
*/
class LoopLibrary final : public juce::ChangeBroadcaster
{
public:
    /** Its settings and indexes in Curve's own folder (see LoopIndex::getDefaultFolder()). */
    LoopLibrary();

    /** Its settings and indexes in a folder given, for tests. */
    explicit LoopLibrary (const juce::File& folder, bool scanOnOpening = true);

    ~LoopLibrary() override;

    struct Root
    {
        juce::File folder;
        std::shared_ptr<const LoopIndex> index;     // what's known, or none yet
        bool scanning = false;
        bool scanned = false;                        // since opening
        int filesSeen = 0;                           // by the scan going on
        ScanSummary summary;                         // the last scan's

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

    /** Polls the scans' progress, for a window to call on a timer: true if anything moved. */
    bool updateProgress();

    const juce::File& getFolder() const             { return folder; }

private:
    juce::File folder;
    std::vector<std::unique_ptr<Root>> roots;
    std::vector<std::unique_ptr<LoopScanner>> scanners;     // one a root, in step with roots
    bool useDawAnalysis = true;

    juce::File getSettingsFile() const  { return folder.getChildFile ("Library.xml"); }
    void loadSettings();
    void saveSettings() const;
    void startScan (size_t index);
    Root* findRoot (const juce::File&);

    JUCE_DECLARE_WEAK_REFERENCEABLE (LoopLibrary)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopLibrary)
};
} // namespace Loops
