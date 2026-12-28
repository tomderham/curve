/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   SPDX-License-Identifier: MIT

   This file doesn't depend on JUCE, so unlike the rest of Curve (AGPLv3) it
   is licensed under the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE.
==============================================================================
*/

#pragma once

#include "LoopGenres.h"
#include "LoopNames.h"
#include "LoopReader.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

/**
    What the Loop Player's library knows about each file, and where each value came from, put
    together from the file's names, its chunks and a DAW's analysis of it. Free of JUCE so
    tests/loop-library can check it on its own.

    Sources, in order: each fills only what the ones before didn't give.

    1. The file name, then its folders (nearest first).
    2. The file's `acid` or Apple Loop `basc` chunk.
    3. A DAW's analysis: its beat grid chunk in the file, then its database.
    4. Detection (see LoopDetector): the system's music analysis, its tempo checked against the
       length, then Curve's own.

    The user's fixes (a tempo halved or doubled) apply on top of whichever gave the value.

    Names win because packs name tempos far more reliably than any analysis finds them; a DAW's
    tempo can be half or double, so it's brought into 50 to 200 BPM, as are names' tempos.
*/
namespace Loops
{
enum class Source : uint8_t
{
    none,
    fileName,
    folderName,
    acidChunk,
    appleLoopChunk,
    length,         // worked out from the length and a tempo from another source
    dawFile,        // the beat grid a DAW wrote into the file
    dawDatabase,    // a DAW's database of its own analysis
    systemAnalysis, // the system's music analysis, checked
    detected,       // Curve's own detection, from the audio
    user            // the user said (kept in the analysis file, so added last)
};

inline const char* sourceName (Source s)
{
    switch (s)
    {
        case Source::fileName:       return "file name";
        case Source::folderName:     return "folder name";
        case Source::acidChunk:      return "acid chunk";
        case Source::appleLoopChunk: return "Apple Loop chunk";
        case Source::length:         return "length";
        case Source::dawFile:        return "Logic beat grid";
        case Source::dawDatabase:    return "Logic analysis";
        case Source::systemAnalysis: return "system analysis";
        case Source::detected:       return "detected";
        case Source::user:           return "you";
        case Source::none:           break;
    }

    return "none";
}

/** A value and where it came from. */
template <typename Type>
struct Sourced
{
    Type value {};
    Source source = Source::none;

    bool known() const { return source != Source::none; }

    void set (Type newValue, Source from)
    {
        value = newValue;
        source = from;
    }
};

//==============================================================================
/** What a DAW's analysis database says about a file, when it has it. */
struct DawFacts
{
    std::string id;                 // the DAW's own id for the file
    int64_t fileSize = 0;           // the size and modification time it analyzed
    double modified = 0;            // seconds since 1970
    bool current = false;           // whether the file is still that size and time
    bool analyzed = false;          // whether the analysis has reached it
    int isLoop = -1;                // 1, 0, or -1 if not given
    double tempo = 0;
    int beats = 0;
    int meterNumerator = 0, meterDenominator = 0;
    Key key;
    double lengthSeconds = 0;
    std::vector<std::string> tags;  // instrument labels: "Drums", "Kick", "Hi-Hat", "Bass"...
};

/** What detection found in a file's audio, kept in the library's own analysis file, never in the
    file. Used only while the file is the size and time it was analyzed at. */
struct DetectedFacts
{
    bool present = false;
    int64_t size = 0;
    int64_t modifiedNs = 0;
    double tempo = 0;                   // 0: none found
    Source tempoSource = Source::none;
    Key key;
    Source keySource = Source::none;
    double kickNote = 0;                // MIDI note, with cents as a fraction; 0: no kick
    Kind kind = Kind::unknown;
    Source kindSource = Source::none;
    double swing = -1;                  // the off-beat eighths' place in the beat; -1 unknown
    double hitsPerBeat = 0;
    bool userOnly = false;              // only the user's tempo so far: still to be analyzed
    bool systemTried = false;           // the system's music analysis has had its say

    /** Every field: whether there's anything new in it. */
    bool operator== (const DetectedFacts& o) const
    {
        const std::equal_to<double> same;
        return present == o.present && size == o.size && modifiedNs == o.modifiedNs
            && same (tempo, o.tempo) && tempoSource == o.tempoSource && key == o.key && keySource == o.keySource
            && same (kickNote, o.kickNote) && kind == o.kind && kindSource == o.kindSource
            && same (swing, o.swing) && same (hitsPerBeat, o.hitsPerBeat) && userOnly == o.userOnly && systemTried == o.systemTried;
    }
};

/** What reading a file gave, as kept in the index. */
struct FileFacts
{
    std::string relativePath;       // from the library's root, with '/'
    int64_t size = 0;
    int64_t modifiedNs = 0;         // nanoseconds since 1970
    bool readable = false;          // whether its header could be read
    AudioHeader header;
};

/** What the library makes of a file. */
struct LoopInfo
{
    std::string pack;               // the root's folder it's in
    double seconds = 0;
    Sourced<double> tempo;
    bool tempoFolded = false;       // halved or doubled into 50 to 200 BPM
    Sourced<int> beats;
    int beatsPerBar = 4;
    LengthFit fit;                  // how the tempo fits the length
    Sourced<Key> key;
    Sourced<Kind> kind;
    Sourced<Role> role;
    Genres genres = 0;              // from its names; the user can change its pack's
    std::vector<std::string> tags;  // a DAW's instrument labels, when current
    Sourced<double> kickNote;       // the kick's note (MIDI), for drum loops
    double swing = -1;              // detected feel: see DetectedFacts
    double hitsPerBeat = 0;
    double tempoFactor = 1;         // the user's fix to the tempo found: 2 or 0.5
};

//==============================================================================
namespace CatalogDetail
{
    inline void splitPath (const std::string& relativePath, std::vector<std::string>& folders, std::string& stem, std::string& extension)
    {
        folders.clear();
        size_t start = 0;

        for (size_t slash = relativePath.find ('/'); slash != std::string::npos; slash = relativePath.find ('/', start))
        {
            if (slash > start)
                folders.push_back (relativePath.substr (start, slash - start));
            start = slash + 1;
        }

        const auto file = relativePath.substr (start);
        const auto dot = file.rfind ('.');
        stem = dot == std::string::npos || dot == 0 ? file : file.substr (0, dot);
        extension = dot == std::string::npos || dot == 0 ? std::string() : NameDetail::toLower (file.substr (dot + 1));
    }

    inline bool hasTag (const std::vector<std::string>& tags, const char* tag)
    {
        return std::find (tags.begin(), tags.end(), tag) != tags.end();
    }
} // namespace CatalogDetail

/** The kind a DAW's instrument labels give. */
inline Kind kindFromTags (const std::vector<std::string>& tags)
{
    using CatalogDetail::hasTag;

    const bool kick = hasTag (tags, "Kick"), snare = hasTag (tags, "Snare");
    const bool hats = hasTag (tags, "Hi-Hat"), cymbals = hasTag (tags, "Cymbal");
    const bool percussion = hasTag (tags, "Percussion") || hasTag (tags, "Shaker") || hasTag (tags, "Tambourine")
                         || hasTag (tags, "Claps") || hasTag (tags, "Tom");
    const int others = (hats ? 1 : 0) + (cymbals ? 1 : 0) + (percussion ? 1 : 0);

    if (kick && snare)
        return (hats || cymbals) ? Kind::fullKit : Kind::kickAndSnare;
    if (kick && others == 0)
        return Kind::kick;
    if (snare && others == 0)
        return Kind::snare;
    if (kick || snare)
        return Kind::fullKit;
    if (others > 1)
        return Kind::top;
    if (hats)
        return Kind::hats;
    if (cymbals)
        return Kind::cymbals;
    if (percussion)
        return Kind::percussion;
    if (hasTag (tags, "Riser"))
        return Kind::effects;

    for (const char* t : { "Bass", "Synth", "Keyboard", "Piano", "Guitar", "Strings", "Organ", "Brass", "Woodwinds",
                           "Mallets", "Voice", "Pad", "Lead", "Saxophone", "Flute", "Trumpet", "Trombone", "Full Band" })
        if (hasTag (tags, t))
            return Kind::pitched;

    if (hasTag (tags, "Drums"))
        return Kind::fullKit;

    return Kind::unknown;
}

/** Puts together what's known about a file. `daw` and `detected` may be null, and are only used
    if current. `tempoFactor` is the user's fix to its tempo (1, 2 or 0.5). */
inline LoopInfo describe (const FileFacts& facts, const DawFacts* daw, const DetectedFacts* detected = nullptr, double tempoFactor = 1.0)
{
    using namespace CatalogDetail;

    LoopInfo info;
    std::vector<std::string> folders;
    std::string stem, extension;
    splitPath (facts.relativePath, folders, stem, extension);

    if (daw != nullptr && ! daw->current)
        daw = nullptr;

    if (detected != nullptr && (! detected->present || detected->size != facts.size || detected->modifiedNs != facts.modifiedNs))
        detected = nullptr;

    const auto& h = facts.header;
    const auto& acid = h.acid;
    const auto& basc = h.appleLoop;
    info.pack = folders.empty() ? std::string() : folders.front();
    info.seconds = h.seconds();
    info.genres = genresFromFolders (folders);

    if (acid.present && acid.meterNumerator > 0 && acid.meterNumerator <= 16)
        info.beatsPerBar = acid.meterNumerator;
    else if (basc.present && basc.meterNumerator > 0 && basc.meterNumerator <= 16)
        info.beatsPerBar = basc.meterNumerator;

    // Kind: a particular one from the file name, then from a folder, then the general drum words
    bool generic = false;
    const Kind fromFile = kindFromName (stem, &generic);

    if (fromFile != Kind::unknown && ! generic)
        info.kind.set (fromFile, Source::fileName);

    for (auto f = folders.rbegin(); ! info.kind.known() && f != folders.rend(); ++f)
    {
        bool folderGeneric = false;
        const Kind k = kindFromName (*f, &folderGeneric);

        if (k != Kind::unknown && ! folderGeneric)
            info.kind.set (k, Source::folderName);
    }

    if (! info.kind.known() && fromFile != Kind::unknown)
        info.kind.set (fromFile, Source::fileName);

    for (auto f = folders.rbegin(); ! info.kind.known() && f != folders.rend(); ++f)
        if (const Kind k = kindFromName (*f); k != Kind::unknown)
            info.kind.set (k, Source::folderName);

    if (! info.kind.known() && daw != nullptr)
        if (const Kind k = kindFromTags (daw->tags); k != Kind::unknown)
            info.kind.set (k, Source::dawDatabase);

    if (! info.kind.known() && detected != nullptr && detected->kind != Kind::unknown)
        info.kind.set (detected->kind, detected->kindSource);

    // Tempo
    auto setTempo = [&info] (double bpm, Source from)
    {
        bool folded = false;
        const double inRange = NameDetail::foldTempo (bpm, folded);

        if (inRange > 0)
        {
            info.tempo.set (inRange, from);
            info.tempoFolded = folded;
        }
    };

    // The user's own word first, as it is
    const bool tempoFromUser = detected != nullptr && detected->tempoSource == Source::user && detected->tempo > 0;

    if (tempoFromUser)
        info.tempo.set (detected->tempo, Source::user);

    for (const auto& c : tempoCandidatesFromName (stem))
    {
        if (tempoFromUser)
            break;

        if (c.strength != TempoCandidate::Strength::weak || weakTempoFits (info.seconds, c.bpm, info.beatsPerBar))
        {
            info.tempo.set (c.bpm, Source::fileName);
            info.tempoFolded = c.folded;
            break;
        }
    }

    for (auto f = folders.rbegin(); ! info.tempo.known() && f != folders.rend(); ++f)
    {
        const auto candidates = tempoCandidatesFromFolder (*f);

        if (! candidates.empty())
        {
            info.tempo.set (candidates.front().bpm, Source::folderName);
            info.tempoFolded = candidates.front().folded;
        }
    }

    if (! info.tempo.known() && acid.present && ! acid.oneShot() && acid.tempo > 0)
        setTempo (acid.tempo, Source::acidChunk);

    if (! info.tempo.known() && basc.present && ! basc.oneShot() && basc.beats > 0 && info.seconds > 0)
        setTempo (basc.beats * 60.0 / info.seconds, Source::appleLoopChunk);

    if (! info.tempo.known() && h.beatGrid.present && h.beatGrid.tempo > 0)
        setTempo (h.beatGrid.tempo, Source::dawFile);

    if (! info.tempo.known() && daw != nullptr && daw->tempo > 0)
        setTempo (daw->tempo, Source::dawDatabase);

    if (! info.tempo.known() && detected != nullptr && detected->tempo > 0)
        setTempo (detected->tempo, detected->tempoSource);

    // The user's fix: halved or doubled, whatever gave it
    if (info.tempo.known() && (std::abs (tempoFactor - 2.0) < 1.0e-9 || std::abs (tempoFactor - 0.5) < 1.0e-9))
    {
        info.tempo.value *= tempoFactor;
        info.tempoFactor = tempoFactor;
    }

    // Beats: a chunk's count when it agrees with the tempo, otherwise the length's at the tempo
    if (info.tempo.known())
    {
        info.fit = fitLength (info.seconds, info.tempo.value, info.beatsPerBar);

        auto agrees = [&info] (int beats)
        {
            return beats > 0 && info.seconds > 0
                && std::abs (beats * 60.0 / info.seconds / info.tempo.value - 1.0) < 0.02;
        };

        if (acid.present && agrees (acid.beats))
            info.beats.set (acid.beats, Source::acidChunk);
        else if (basc.present && agrees (basc.beats))
            info.beats.set (basc.beats, Source::appleLoopChunk);
        else if (info.fit.nearlyWhole)
            info.beats.set (info.fit.wholeBeats, Source::length);
    }

    // Loop or one-shot
    if (const Role r = roleFromName (stem); r != Role::unknown)
        info.role.set (r, Source::fileName);
    else if (acid.present && (acid.oneShot() || acid.beats > 0))
        info.role.set (acid.oneShot() ? Role::oneShot : Role::loop, Source::acidChunk);
    else if (basc.present && (basc.loop() || basc.oneShot()))
        info.role.set (basc.oneShot() ? Role::oneShot : Role::loop, Source::appleLoopChunk);

    for (auto f = folders.rbegin(); ! info.role.known() && f != folders.rend(); ++f)
        if (const Role r = roleFromName (std::next (f) == folders.rend() ? withoutParentheses (*f) : *f); r != Role::unknown)
            info.role.set (r, Source::folderName);

    const bool namedTempo = info.tempo.source == Source::fileName || info.tempo.source == Source::folderName;

    // A bar of 4 at 300 BPM lasts 0.8 s: anything shorter is a hit named after a groove ("Snare
    // CrushedGroove"), unless it's given a tempo
    if (info.role.value == Role::loop && (info.role.source == Source::fileName || info.role.source == Source::folderName)
        && info.seconds > 0 && info.seconds < 0.8 && ! namedTempo && info.tempo.source != Source::user)
        info.role.set (Role::oneShot, Source::length);

    if (! info.role.known() && namedTempo && info.fit.nearlyWhole && info.fit.wholeBeats >= 2)
        info.role.set (Role::loop, info.tempo.source);

    // Short with nothing saying it loops: a hit
    if (! info.role.known() && info.seconds > 0 && info.seconds < 1.2)
        info.role.set (Role::oneShot, Source::length);

    if (! info.role.known() && h.beatGrid.present && h.beatGrid.loopMode >= 0)
        info.role.set (h.beatGrid.loopMode != 0 ? Role::loop : Role::oneShot, Source::dawFile);

    if (! info.role.known() && daw != nullptr && daw->isLoop >= 0)
        info.role.set (daw->isLoop != 0 ? Role::loop : Role::oneShot, Source::dawDatabase);

    // Key: a lone letter at the end of a name is only taken for what isn't drums
    if (const Key k = keyFromName (stem, ! isDrumKind (info.kind.value)); k.known())
        info.key.set (k, Source::fileName);

    for (auto f = folders.rbegin(); ! info.key.known() && f != folders.rend(); ++f)
        if (const Key k = keyFromName (*f, false); k.known())
            info.key.set (k, Source::folderName);

    if (! info.key.known() && basc.present && basc.rootNote >= 0
        && (basc.scale == AppleLoopChunk::minor || basc.scale == AppleLoopChunk::major))
        info.key.set ({ basc.rootNote % 12, basc.scale == AppleLoopChunk::minor ? Key::Mode::minor : Key::Mode::major },
                      Source::appleLoopChunk);

    // An acid root note is often left at a default on drums, so only taken for other kinds
    if (! info.key.known() && acid.present && acid.rootSet() && acid.rootNote >= 0 && ! isDrumKind (info.kind.value))
        info.key.set ({ acid.rootNote % 12, Key::Mode::unknown }, Source::acidChunk);

    if (! info.key.known() && daw != nullptr && daw->key.known())
        info.key.set (daw->key, Source::dawDatabase);

    if (! info.key.known() && detected != nullptr && detected->key.known() && ! isDrumKind (info.kind.value))
        info.key.set (detected->key, detected->keySource);

    if (detected != nullptr)
    {
        if (detected->kickNote > 0 && isDrumKind (info.kind.value))
            info.kickNote.set (detected->kickNote, Source::detected);

        info.swing = detected->swing;
        info.hitsPerBeat = detected->hitsPerBeat;
    }

    if (daw != nullptr)
        info.tags = daw->tags;

    return info;
}

//==============================================================================
/** How a file stands in its group. */
enum class Membership : uint8_t
{
    alone,          // a group of one
    leader,         // what the group plays: a full mix, in the preferred format
    copy,           // the same loop in another format or folder
    stem            // one mic or part of a multitrack groove
};

inline const char* membershipName (Membership m)
{
    switch (m)
    {
        case Membership::leader: return "leader";
        case Membership::copy:   return "copy";
        case Membership::stem:   return "stem";
        case Membership::alone:  break;
    }

    return "alone";
}

struct Grouping
{
    std::vector<int> leader;                // each file's group leader (itself if alone or leading)
    std::vector<Membership> membership;
};

/** Groups files that are versions of one groove:

    - Copies: the same name, ignoring the extension and folders that only name a format ("APPLE
      LOOPS", "WAV", "AIFF 24 BIT"). The WAV outside such a folder leads.
    - Stems: in one folder, names that differ only by one part word ("kick", "snare", "OH",
      "room") where one of them is the full mix, which leads, and at least one is named by a
      mic ("OH", "room", "kit", "close"). That tells a multitrack recording's mic stems from
      loops of one part ("Groove 3 Kick", "Groove 3 Hats" beside "Groove 3 Full"), which packs
      ship to be played on their own: those stay loops in their own right.
*/
inline Grouping groupFiles (const std::vector<std::string>& relativePaths)
{
    using namespace CatalogDetail;

    const size_t count = relativePaths.size();
    Grouping g;
    g.leader.resize (count);
    g.membership.assign (count, Membership::alone);

    std::vector<std::string> folderKeys (count), names (count);
    std::vector<int> preference (count);
    std::map<std::string, std::vector<int>> copies;

    for (size_t i = 0; i < count; ++i)
    {
        g.leader[i] = (int) i;

        std::vector<std::string> folders;
        std::string stem, extension;
        splitPath (relativePaths[i], folders, stem, extension);

        bool inFormatFolder = false;

        for (const auto& f : folders)
        {
            if (isFormatFolder (f))
                inFormatFolder = inFormatFolder || NameDetail::words (f).front() == "apple";
            else
                folderKeys[i] += normalizedName (f) + "/";
        }

        names[i] = normalizedName (stem);
        preference[i] = (extension == "wav" ? 4 : 0) + (inFormatFolder ? 0 : 2);
        copies[folderKeys[i] + names[i]].push_back ((int) i);
    }

    // The preferred of a set: a WAV, outside an Apple Loops folder, then the shortest path
    auto better = [&] (int a, int b)
    {
        if (preference[(size_t) a] != preference[(size_t) b])
            return preference[(size_t) a] > preference[(size_t) b];
        if (relativePaths[(size_t) a].size() != relativePaths[(size_t) b].size())
            return relativePaths[(size_t) a].size() < relativePaths[(size_t) b].size();
        return relativePaths[(size_t) a] < relativePaths[(size_t) b];
    };

    std::vector<int> leaders;
    std::vector<const std::vector<int>*> copiesOf (count, nullptr);

    for (auto& [key, members] : copies)
    {
        std::sort (members.begin(), members.end(), better);
        leaders.push_back (members.front());
        copiesOf[(size_t) members.front()] = &members;

        for (size_t m = 1; m < members.size(); ++m)
        {
            g.leader[(size_t) members[m]] = members.front();
            g.membership[(size_t) members[m]] = Membership::copy;
        }

        if (members.size() > 1)
            g.membership[(size_t) members.front()] = Membership::leader;
    }

    // Stems: each name with its one part word replaced by a wildcard
    struct Candidate { int file; bool fullMix; bool mic; };
    std::map<std::string, std::vector<Candidate>> stems;

    for (int file : leaders)
    {
        std::vector<std::string> words;
        const auto& name = names[(size_t) file];

        for (size_t start = 0; start <= name.size();)
        {
            const size_t space = std::min (name.find (' ', start), name.size());
            words.push_back (name.substr (start, space - start));
            start = space + 1;
        }

        int partIndex = -1, parts = 0;

        for (size_t w = 0; w < words.size(); ++w)
        {
            if (isStemWord (words[w]) || isFullMixWord (words[w]))
            {
                partIndex = (int) w;
                ++parts;
            }
        }

        if (parts != 1)
            continue;

        const auto part = words[(size_t) partIndex];
        const bool fullMix = isFullMixWord (part);
        words[(size_t) partIndex] = "*";

        std::string pattern = folderKeys[(size_t) file];
        for (const auto& w : words)
            pattern += w + " ";

        stems[pattern].push_back ({ file, fullMix, isMicWord (part) });
    }

    for (auto& [pattern, members] : stems)
    {
        if (members.size() < 2)
            continue;

        int mix = -1;

        for (const auto& m : members)
            if (m.fullMix && (mix < 0 || better (m.file, mix)))
                mix = m.file;

        const bool recorded = std::any_of (members.begin(), members.end(), [] (const Candidate& m) { return m.mic; });

        if (mix < 0 || ! recorded)
            continue;

        g.membership[(size_t) mix] = Membership::leader;

        for (const auto& m : members)
        {
            if (m.file == mix)
                continue;

            g.membership[(size_t) m.file] = Membership::stem;

            // The stem's own copies follow it into the group
            for (int copy : *copiesOf[(size_t) m.file])
                g.leader[(size_t) copy] = mix;
        }
    }

    return g;
}
} // namespace Loops
