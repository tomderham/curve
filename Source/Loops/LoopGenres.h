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

#include "LoopNames.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/**
    The genres of loops, as packs name them: "Its A Jazz Thing", "UK Garage Nation", or a folder
    of a pack ("Premium Hip Hop Samples/R&B"). A loop can have several. What the names don't say
    is for the user to, a pack at a time (see LoopLibrary::setPackGenre()), in genres of their own
    too, which follow these (see LoopLibrary::addGenre()).
*/
namespace Loops
{
/** Saved by name (see genreName()), so these can be put in another order. */
enum class Genre { hipHop, trap, drill, rnb, funk, breaks, jazz, rock, pop, dance, garage, club, drumAndBass, electronic,
                   cinematic, world, country };

constexpr int numGenres = 17;

/** Several genres, a bit each: these, then the user's own. */
using Genres = uint64_t;

constexpr int maxGenres = 64;

inline Genres genreBit (Genre g)                { return Genres (1) << (int) g; }
inline bool hasGenre (Genres all, Genre g)      { return (all & genreBit (g)) != 0; }

inline const char* genreName (Genre g)
{
    switch (g)
    {
        case Genre::hipHop:         return "Hip-Hop";
        case Genre::trap:           return "Trap";
        case Genre::drill:          return "Drill";
        case Genre::rnb:            return "R&B";
        case Genre::funk:           return "Funk";
        case Genre::breaks:         return "Breaks";
        case Genre::jazz:           return "Jazz";
        case Genre::rock:           return "Rock";
        case Genre::pop:            return "Pop";
        case Genre::dance:          return "Dance";
        case Genre::garage:         return "Garage";
        case Genre::club:           return "Club";
        case Genre::drumAndBass:    return "Drum & Bass";
        case Genre::electronic:     return "Electronic";
        case Genre::cinematic:      return "Cinematic";
        case Genre::world:          return "World";
        case Genre::country:        return "Country";
    }

    return "";
}

/** The names of these genres, separated by commas; and back, passing over any not known. With the
    user's own, if they're given: their names, in order, empty for one deleted. */
inline std::string genreNames (Genres genres, const std::vector<std::string>& own = {})
{
    std::string out;

    const auto add = [&] (int i, const std::string& name)
    {
        if (hasGenre (genres, (Genre) i) && ! name.empty())
            out += (out.empty() ? "" : ", ") + name;
    };

    for (int i = 0; i < numGenres; ++i)
        add (i, genreName ((Genre) i));

    for (size_t i = 0; i < own.size(); ++i)
        add (numGenres + (int) i, own[i]);

    return out;
}

inline Genres genresFromNames (std::string_view names, const std::vector<std::string>& own = {})
{
    Genres out = 0;

    while (! names.empty())
    {
        const auto comma = names.find (',');
        auto name = names.substr (0, comma);
        names = comma == std::string_view::npos ? std::string_view() : names.substr (comma + 1);

        while (! name.empty() && name.front() == ' ')
            name.remove_prefix (1);

        for (int i = 0; i < numGenres; ++i)
            if (name == genreName ((Genre) i))
                out |= genreBit ((Genre) i);

        for (size_t i = 0; i < own.size(); ++i)
            if (! name.empty() && name == own[i])
                out |= genreBit ((Genre) (numGenres + (int) i));
    }

    return out;
}

/** The genres a name gives. Some words are a genre in a pack's name, but a sound in a
    folder's ("Electronic", "Disco Snare"), so they only count with `isPack`. */
inline Genres genresFromName (std::string_view name, bool isPack)
{
    // The words with a space either side of each, to look for whole words and phrases in
    std::string text (" ");

    for (const auto& w : NameDetail::words (name))
        text += w + " ";

    // Two genres whose names have another's in them
    for (auto [two, one] : { std::pair { " garage rock ", " rock " }, std::pair { " dance hall ", " dancehall " } })
        if (const auto at = text.find (two); at != std::string::npos)
            text.replace (at, std::string_view (two).size(), one);

    struct Words { Genre genre; bool packOnly; std::vector<const char*> any; };

    static const std::vector<Words> table
    {
        { Genre::hipHop,      false, { "hip hop", "hiphop", "boom bap", "boombap", "rap", "lofi", "lo fi" } },
        { Genre::hipHop,      true,  { "urban" } },
        { Genre::trap,        false, { "trap", "trapstep", "phonk" } },
        { Genre::drill,       false, { "drill" } },
        { Genre::rnb,         false, { "r b", "rnb", "rn b", "r n b", "soul", "soulful", "gospel" } },
        { Genre::funk,        false, { "funk", "funky" } },
        { Genre::breaks,      false, { "breaks", "breakbeat", "breakbeats", "break beat", "break beats" } },
        { Genre::jazz,        false, { "jazz", "jazzy", "bebop" } },
        { Genre::rock,        false, { "rock", "indie", "punk", "grunge", "blues", "heavy metal" } },
        { Genre::pop,         false, { "pop", "kpop", "hyperpop", "synthpop", "electropop" } },
        { Genre::dance,       false, { "house", "techno", "trance", "edm", "dance" } },
        { Genre::dance,       true,  { "disco" } },
        { Genre::garage,      false, { "garage", "ukg" } },
        { Genre::club,        false, { "jersey", "baltimore club" } },
        { Genre::drumAndBass, false, { "dnb", "dn b", "drum n bass", "drum and bass", "drum bass", "jungle" } },
        { Genre::electronic,  false, { "electronica", "dubstep", "trapstep", "synthwave", "trip hop", "downtempo", "idm" } },
        { Genre::electronic,  true,  { "electronic", "electro", "ambient", "glitch" } },
        { Genre::cinematic,   false, { "cinematic", "orchestral", "trailer", "soundtrack" } },
        { Genre::world,       false, { "world", "latin", "reggae", "reggaeton", "dancehall", "afro", "afrobeat", "afrobeats",
                                       "bossa", "samba", "salsa", "cumbia" } },
        { Genre::country,     false, { "country", "folk", "bluegrass", "americana" } }
    };

    Genres out = 0;

    for (const auto& row : table)
        if (isPack || ! row.packOnly)
            for (const char* words : row.any)
                if (text.find (" " + std::string (words) + " ") != std::string::npos)
                    out |= genreBit (row.genre);

    return out;
}

/** The genres a loop's folders give, all together; the first is its pack. Not its file's name,
    which is often a title ("Jungle", "Country Road"). */
inline Genres genresFromFolders (const std::vector<std::string>& folders)
{
    Genres out = 0;

    for (size_t i = 0; i < folders.size(); ++i)
        out |= genresFromName (folders[i], i == 0);

    return out;
}
} // namespace Loops
