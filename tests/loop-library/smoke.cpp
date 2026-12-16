// A manual check of the Loop Player's library on a real loop folder: scans it (reading only),
// twice, the second time from the saved index, and prints what it found: counts, where tempos,
// keys and kinds came from, the DAW's analysis and how it agrees with names, and groups.
// The index goes to a temporary folder, not Curve's own, unless one is given.
//
// Not part of run_all: it needs the folder. Run: sh tests/loop-library/smoke.sh "/path/to/loops" [index folder]

#include <JuceHeader.h>
#include "../../Source/Loops/LoopIndex.h"

#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace Loops;

namespace
{
double percent (int part, int whole) { return whole > 0 ? 100.0 * part / whole : 0.0; }

void printCounts (const char* title, const std::map<std::string, int>& counts, int whole)
{
    std::printf ("  %s\n", title);

    std::vector<std::pair<int, std::string>> sorted;
    for (const auto& [name, count] : counts)
        sorted.emplace_back (count, name);
    std::sort (sorted.rbegin(), sorted.rend());

    for (const auto& [count, name] : sorted)
        std::printf ("    %-28s %7d  %5.1f%%\n", name.c_str(), count, percent (count, whole));
}

std::string lower (std::string s)
{
    for (auto& c : s)
        c = (char) std::tolower ((unsigned char) c);
    return s;
}

void printSummary (const char* label, const ScanSummary& s)
{
    std::printf ("%s: %d files, %d read, %d reused, %d unreadable, %d removed, %.1f s%s%s\n", label, s.files, s.read, s.reused,
                 s.unreadable, s.removed, s.seconds, s.offline ? " (offline)" : "", s.saved ? ", saved" : "");
    std::printf ("  DAW: %s; in its library %s, listing finished %s; %d registered, %d analyzed; %d current, %d changed since\n",
                 s.dawProblem.empty() ? "used" : s.dawProblem.c_str(), s.dawCoverage.inLibrary ? "yes" : "no",
                 s.dawCoverage.indexingFinished ? "yes" : "no", s.dawCoverage.files, s.dawCoverage.analyzed, s.dawCurrent, s.dawStale);
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf ("usage: smoke <loop folder> [index folder]\n");
        return 2;
    }

    const juce::File root (juce::String::fromUTF8 (argv[1]));
    const juce::File indexFolder = argc > 2 ? juce::File (juce::String::fromUTF8 (argv[2]))
                                            : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("curve-loop-library-smoke");

    if (indexFolder.isAChildOf (root))
    {
        std::printf ("The index folder can't be inside the loop folder\n");
        return 2;
    }

    std::printf ("Root:  %s\nIndex: %s\n\n", root.getFullPathName().toRawUTF8(), indexFolder.getFullPathName().toRawUTF8());

    ScanOptions options;
    options.indexFolder = indexFolder;

    LoopIndex index (root);
    index.getIndexFile (indexFolder).deleteFile();
    printSummary ("First scan", scanRoot (index, options));

    const auto indexFile = index.getIndexFile (indexFolder);
    std::printf ("  index file %.1f MB (%s)\n", (double) indexFile.getSize() / 1.0e6, indexFile.getFileName().toRawUTF8());

    {
        const auto started = juce::Time::getMillisecondCounterHiRes();
        LoopIndex loaded (root);
        loaded.load (indexFile);
        std::printf ("  loading it (reading, then working out every entry and the groups): %.2f s, %d entries\n", (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0,
                     (int) loaded.getEntries().size());

        printSummary ("Rescan", scanRoot (loaded, options));
    }

    // Counts
    int readable = 0, acid = 0, basc = 0, grids = 0, loops = 0, oneShots = 0, unknownRole = 0;
    int drumLoops = 0, drumLoopsNameTempo = 0, folded = 0, appleLoopFolder = 0, appleLoopCopies = 0;
    int groupedLoops = 0, copies = 0, stems = 0, leaders = 0;
    int fitWhole = 0, fitTrimmed = 0, fitOther = 0, withTempo = 0;
    int bothTempos = 0, agree = 0, halfDouble = 0, otherTempo = 0;
    std::map<std::string, int> roleSources, tempoSources, drumTempoSources, keySources, kinds, kindSources, packs;
    std::vector<std::string> noTempo, appleLoopsAlone;

    const auto& entries = index.getEntries();

    for (const auto& e : entries)
    {
        const auto& h = e.facts.header;
        const auto& info = e.info;
        readable += e.facts.readable ? 1 : 0;
        acid += h.acid.present ? 1 : 0;
        basc += h.appleLoop.present ? 1 : 0;
        grids += h.beatGrid.present ? 1 : 0;

        const bool inAppleLoops = lower (e.facts.relativePath).find ("apple loops") != std::string::npos;
        appleLoopFolder += inAppleLoops ? 1 : 0;
        appleLoopCopies += inAppleLoops && e.membership == Membership::copy ? 1 : 0;

        if (inAppleLoops && e.membership != Membership::copy && appleLoopsAlone.size() < 8)
            appleLoopsAlone.push_back (e.facts.relativePath);
        copies += e.membership == Membership::copy ? 1 : 0;
        stems += e.membership == Membership::stem ? 1 : 0;

        roleSources[std::string (roleName (info.role.value)) + " (" + sourceName (info.role.source) + ")"]++;

        if (info.role.value == Role::oneShot)
        {
            ++oneShots;
            continue;
        }

        if (info.role.value != Role::loop)
        {
            ++unknownRole;
            continue;
        }

        ++loops;
        packs[info.pack]++;
        groupedLoops += e.membership == Membership::leader || e.membership == Membership::alone ? 1 : 0;
        leaders += e.membership == Membership::leader ? 1 : 0;
        tempoSources[sourceName (info.tempo.source)]++;
        keySources[sourceName (info.key.source)]++;
        kinds[kindName (info.kind.value)]++;
        kindSources[sourceName (info.kind.source)]++;
        folded += info.tempoFolded ? 1 : 0;

        if (isDrumKind (info.kind.value))
        {
            ++drumLoops;
            drumTempoSources[sourceName (info.tempo.source)]++;
            drumLoopsNameTempo += info.tempo.source == Source::fileName ? 1 : 0;
        }

        if (info.tempo.known())
        {
            ++withTempo;
            fitWhole += info.fit.whole ? 1 : 0;
            fitTrimmed += info.fit.trimmed ? 1 : 0;
            fitOther += ! info.fit.nearlyWhole ? 1 : 0;
        }
        else if (noTempo.size() < 4000)
        {
            noTempo.push_back (e.facts.relativePath);
        }

        // Names against the DAW, as the survey compared them
        const bool named = info.tempo.source == Source::fileName || info.tempo.source == Source::folderName;

        if (named && e.daw.current && e.daw.tempo > 0)
        {
            ++bothTempos;
            const double ratio = e.daw.tempo / info.tempo.value;

            if (std::abs (ratio - 1) < 0.02)
                ++agree;
            else if (std::abs (ratio - 2) < 0.04 || std::abs (ratio - 0.5) < 0.01)
                ++halfDouble;
            else
                ++otherTempo;
        }
    }

    std::printf ("\n%d audio files, %d readable; %d acid chunks, %d Apple Loop chunks, %d DAW beat grids\n",
                 (int) entries.size(), readable, acid, basc, grids);
    std::printf ("%d loops, %d one-shots, %d unknown\n", loops, oneShots, unknownRole);
    printCounts ("Loop or one-shot, and from where:", roleSources, (int) entries.size());

    std::printf ("\nLoops: %d, of which drums %d; %d after grouping (%d lead a group)\n", loops, drumLoops, groupedLoops, leaders);
    std::printf ("Grouped: %d copies, %d stems; %d files in Apple Loops folders, %d of them grouped as copies\n",
                 copies, stems, appleLoopFolder, appleLoopCopies);
    std::printf ("Drum loops with a tempo in the file name: %d (%.1f%%)\n", drumLoopsNameTempo, percent (drumLoopsNameTempo, drumLoops));
    printCounts ("Loops' tempo from:", tempoSources, loops);
    printCounts ("Drum loops' tempo from:", drumTempoSources, drumLoops);
    std::printf ("  halved or doubled into range: %d\n", folded);
    std::printf ("  against the length: %d whole, %d trimmed, %d not whole (of %d with a tempo)\n", fitWhole, fitTrimmed, fitOther, withTempo);
    std::printf ("  named tempo against the DAW's (%d loops with both): %.1f%% agree, %.1f%% half or double, %.1f%% other\n",
                 bothTempos, percent (agree, bothTempos), percent (halfDouble, bothTempos), percent (otherTempo, bothTempos));
    printCounts ("Loops' key from:", keySources, loops);
    printCounts ("Loops' kind:", kinds, loops);
    printCounts ("Loops' kind from:", kindSources, loops);
    std::printf ("  %d packs with loops\n", (int) packs.size());

    std::mt19937 rng (7);
    std::shuffle (noTempo.begin(), noTempo.end(), rng);
    std::printf ("\nSome loops with no tempo:\n");
    for (size_t i = 0; i < std::min<size_t> (12, noTempo.size()); ++i)
        std::printf ("  %s\n", noTempo[i].c_str());

    std::printf ("\nIn Apple Loops folders but not grouped as copies (first %d):\n", (int) appleLoopsAlone.size());
    for (const auto& p : appleLoopsAlone)
        std::printf ("  %s\n", p.c_str());

    // A few multitrack groups: the full mix, then its stems
    {
        std::map<int, std::vector<size_t>> stemsOf;
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].membership == Membership::stem)
                stemsOf[entries[i].leader].push_back (i);

        std::vector<int> leadersWithStems;
        for (const auto& s : stemsOf)
            leadersWithStems.push_back (s.first);
        std::shuffle (leadersWithStems.begin(), leadersWithStems.end(), rng);

        std::printf ("\nSome stem groups (%d in all):\n", (int) leadersWithStems.size());
        for (size_t n = 0; n < std::min<size_t> (3, leadersWithStems.size()); ++n)
        {
            std::printf ("  %s\n", entries[(size_t) leadersWithStems[n]].facts.relativePath.c_str());
            for (auto i : stemsOf[leadersWithStems[n]])
                std::printf ("    + %s\n", entries[i].facts.relativePath.c_str());
        }
    }

    std::printf ("\nSome loops, as described:\n");
    std::vector<size_t> picks;
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].info.role.value == Role::loop)
            picks.push_back (i);
    std::shuffle (picks.begin(), picks.end(), rng);

    for (size_t n = 0; n < std::min<size_t> (15, picks.size()); ++n)
    {
        const auto& e = entries[picks[n]];
        const auto& i = e.info;
        std::printf ("  %s\n    %.2f s, %s%.1f BPM (%s), %d beats, key %s (%s), %s (%s), %s\n", e.facts.relativePath.c_str(), i.seconds,
                     i.tempoFolded ? "folded " : "", i.tempo.value, sourceName (i.tempo.source), i.beats.value,
                     i.key.known() ? i.key.value.name().c_str() : "-", sourceName (i.key.source), kindName (i.kind.value),
                     sourceName (i.kind.source), membershipName (e.membership));
    }

    return 0;
}
