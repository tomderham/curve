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

// The decisions behind a hosted plug-in's compact view (see CompactPluginView.h), without JUCE:
// which of its parameters to show before any are chosen, how the chosen ones are saved and found
// again, which control each gets, and how the picker groups a long list.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Curve
{
namespace CompactView
{
    /** The control a parameter gets. */
    enum class Kind
    {
        knob,       // Continuous, or too many steps to list
        toggle,     // On or off
        stepped,    // A few named steps, picked from a menu
        trigger     // An action, e.g. "Next Preset": a button that's held at the top while pressed
    };

    /** Steps up to this many are listed in a menu; more get a knob. */
    constexpr int maxListedSteps = 24;

    /** What a parameter reports about itself: isBoolean(), isDiscrete() and getNumSteps(). */
    inline Kind kindFor (bool isBoolean, bool isDiscrete, int numSteps)
    {
        if (isBoolean || (isDiscrete && numSteps == 2))
            return Kind::toggle;

        if (isDiscrete && numSteps > 2 && numSteps <= maxListedSteps)
            return Kind::stepped;

        return Kind::knob;
    }

    /** A hosted plug-in's parameter, as far as choosing is concerned. */
    struct Param
    {
        std::string id;              // Its stable ID, e.g. the VST3 or AU parameter ID; may be empty
        std::string name;
        Kind kind = Kind::knob;
        bool automatable = true;
        bool isBypass = false;       // The plug-in's own bypass, which the footswitch stands in for
    };

    /** Most controls a compact view shows. */
    constexpr size_t maxControls = 8;

    /** Most it chooses itself, with a tone group; without one, fewer (see chooseDefaults()). */
    constexpr size_t maxDefaults = 6;
    constexpr size_t minDefaults = 4;

    //==============================================================================
    /** A name's words, lower case: split at spaces and punctuation, between a lower-case letter and
        a capital ("inputLevel"), before the last capital of a run followed by lower case
        ("EQGain" is "eq gain"), and between letters and digits ("PEQ1F" is "peq 1 f"). */
    inline std::vector<std::string> words (const std::string& name)
    {
        std::vector<std::string> result;
        std::string current;

        const auto flush = [&]
        {
            if (! current.empty())
                result.push_back (current);

            current.clear();
        };

        const auto isUpper = [] (char c) { return std::isupper ((unsigned char) c) != 0; };
        const auto isLower = [] (char c) { return std::islower ((unsigned char) c) != 0; };
        const auto isDigit = [] (char c) { return std::isdigit ((unsigned char) c) != 0; };
        const auto isAlpha = [] (char c) { return std::isalpha ((unsigned char) c) != 0; };

        for (size_t i = 0; i < name.size(); ++i)
        {
            const char c = name[i];

            // Bytes of UTF-8 characters are kept, as letters of a word
            if (! isAlpha (c) && ! isDigit (c) && (unsigned char) c < 0x80)
            {
                flush();
                continue;
            }

            if (! current.empty() && i > 0)
            {
                const char prev = name[i - 1];
                const bool next = i + 1 < name.size();

                if ((isLower (prev) && isUpper (c))
                    || (isUpper (prev) && isUpper (c) && next && isLower (name[i + 1]))
                    || (isAlpha (prev) && isDigit (c))
                    || (isDigit (prev) && isAlpha (c)))
                    flush();
            }

            current += (char) std::tolower ((unsigned char) c);
        }

        flush();
        return result;
    }

    namespace detail
    {
        inline bool isOneOf (const std::string& word, std::initializer_list<const char*> options)
        {
            return std::any_of (options.begin(), options.end(), [&] (const char* o) { return word == o; });
        }

        inline bool isNumber (const std::string& word)
        {
            return ! word.empty() && std::all_of (word.begin(), word.end(), [] (char c) { return std::isdigit ((unsigned char) c) != 0; });
        }

        inline bool contains (const std::vector<std::string>& w, const char* word)
        {
            return std::find (w.begin(), w.end(), std::string (word)) != w.end();
        }

        /** A name that says nothing: "Param 37", "MIDI CC 12", "Unused", or a group's "Eff 1 Param 7". */
        inline bool isPlaceholder (const std::vector<std::string>& w)
        {
            if (w.empty())
                return true;

            if (w.size() == 1 && isOneOf (w[0], { "unused", "reserved", "none", "dummy" }))
                return true;

            // "... Param 7", "... Parameter 7", "... CC 12"
            if (w.size() >= 2 && isNumber (w.back()) && isOneOf (w[w.size() - 2], { "param", "parameter", "cc", "ctrl", "controller" }))
                return true;

            return w.size() == 1 && isNumber (w[0]);
        }

        enum class Role
        {
            none,
            inputLevel, outputLevel, gain, gateThreshold, scene,
            bass, mid, treble,
            volume, dynamics, reverbMix
        };

        inline bool isLevelWord (const std::string& word)
        {
            return isOneOf (word, { "gain", "level", "volume", "vol", "trim", "drive" });
        }

        /** The role a parameter plays, by its words, for an effect. A keyword counts only in its
            place: "Input Gate - Threshold" is a gate's threshold, not an input level. */
        inline Role effectRole (const std::vector<std::string>& w)
        {
            if (w.empty())
                return Role::none;

            // "Input", "Input Level", "In Gain", "GENOME IN Gain": input, then a level word
            if (w.size() == 1 && isOneOf (w[0], { "input", "inputs" }))
                return Role::inputLevel;

            // "Output", "Output Level", "Out Level", "Volume", "Master", "Master Volume"
            if (w.size() == 1 && isOneOf (w[0], { "output", "outputs", "volume", "master" }))
                return Role::outputLevel;

            for (size_t i = 0; i + 1 < w.size(); ++i)
            {
                // The level words come last, or nearly: "Input Gain dB" still is
                if (i + 3 < w.size())
                    continue;

                if (isOneOf (w[i], { "input", "in" }) && isLevelWord (w[i + 1]))
                    return Role::inputLevel;

                if (isOneOf (w[i], { "output", "out", "master" }) && isLevelWord (w[i + 1]))
                    return Role::outputLevel;
            }

            if (contains (w, "gate") && contains (w, "threshold"))
                return Role::gateThreshold;

            if (w.size() == 1 && w[0] == "threshold")
                return Role::gateThreshold;

            if (w.size() <= 2 && isOneOf (w.back(), { "gain", "drive", "overdrive", "distortion" })
                && (w.size() == 1 || isOneOf (w[0], { "pre", "amp", "preamp" })))
                return Role::gain;

            if (w.size() == 1 && w[0] == "pregain")
                return Role::gain;

            // "Scene Change", "Scene Select", "Scene Number", "Scene"
            if (contains (w, "scene") && (w.size() == 1 || contains (w, "change") || contains (w, "select") || contains (w, "number")))
                return Role::scene;

            // The tone controls: "Bass", "Tone Bass", "toneMid", "EQ Treble"
            {
                auto rest = w;

                if (rest.size() == 2 && isOneOf (rest[0], { "tone", "eq" }))
                    rest.erase (rest.begin());

                if (rest.size() == 1)
                {
                    if (isOneOf (rest[0], { "bass", "low", "lows" }))       return Role::bass;
                    if (isOneOf (rest[0], { "mid", "middle", "mids" }))     return Role::mid;
                    if (isOneOf (rest[0], { "treble", "high", "highs" }))   return Role::treble;
                }
            }

            return Role::none;
        }

        /** The role a parameter plays, by its words, for an instrument. */
        inline Role instrumentRole (const std::vector<std::string>& w)
        {
            if (w.empty())
                return Role::none;

            if ((w.size() == 1 && isOneOf (w[0], { "volume", "master", "level", "output" }))
                || (w.size() == 2 && isOneOf (w[0], { "master", "main", "output" }) && isOneOf (w[1], { "volume", "level", "gain" })))
                return Role::volume;

            if ((w.size() == 1 && isOneOf (w[0], { "dynamics", "velocity" }))
                || (w.size() == 2 && w[0] == "velocity" && isOneOf (w[1], { "sensitivity", "curve" })))
                return Role::dynamics;

            if (w.size() == 2 && w[0] == "reverb" && isOneOf (w[1], { "mix", "level", "amount", "wet" }))
                return Role::reverbMix;

            return Role::none;
        }

        /** Parameters that are a setting rather than something played, left out when filling. */
        inline bool isSetting (const std::vector<std::string>& w)
        {
            for (const auto& word : w)
                if (isOneOf (word, { "calibrate", "calibration", "oversampling", "os", "quality", "latency",
                                     "mode", "midi", "channel", "pedal", "sustain" }))
                    return true;

            return false;
        }
    }

    /** A parameter named as an action rather than a setting: "Next Preset", "Previous Program",
        "Prev Patch", "Preset Up". */
    inline bool isTrigger (const std::string& name)
    {
        const auto w = words (name);

        if (w.size() != 2)
            return false;

        const auto isThing = [] (const std::string& word) { return detail::isOneOf (word, { "preset", "program", "patch", "sound", "snapshot", "ir", "model" }); };
        const auto isStep  = [] (const std::string& word) { return detail::isOneOf (word, { "next", "previous", "prev", "up", "down" }); };

        return (isStep (w[0]) && isThing (w[1])) || (isThing (w[0]) && isStep (w[1]));
    }

    /** Whether a trigger steps backwards, for its arrow: "Previous Preset", "Preset Down". */
    inline bool triggerGoesBack (const std::string& name)
    {
        const auto w = words (name);
        return std::any_of (w.begin(), w.end(), [] (const std::string& word) { return detail::isOneOf (word, { "previous", "prev", "down" }); });
    }

    /** As kindFor(), with the parameter's name: an action named as one is a trigger, unless it has
        steps to list. */
    inline Kind kindFor (const std::string& name, bool isBoolean, bool isDiscrete, int numSteps)
    {
        const auto kind = kindFor (isBoolean, isDiscrete, numSteps);
        return kind != Kind::stepped && isTrigger (name) ? Kind::trigger : kind;
    }

    /** The parameters to show before any are chosen, as indices into params, in the plug-in's order.

        By role, in this order: for an effect, the input level, the output level, a gain or drive,
        the gate's threshold and a scene selector, then the tone controls (bass, mid, treble) as a
        group, only if they fit within maxDefaults. Then, if that's fewer than minDefaults, the
        first other knobs that aren't settings. For an instrument: its volume, its macros ("Macro 1"
        to "Macro 4", all of them or none), its dynamics and reverb mix, with nothing added. Never a parameter that can't be automated, the plug-in's own bypass
        (the footswitch is), or a placeholder name. */
    inline std::vector<size_t> chooseDefaults (const std::vector<Param>& params, bool isInstrument)
    {
        using detail::Role;

        std::vector<std::vector<std::string>> names;
        std::vector<bool> usable;

        for (const auto& p : params)
        {
            names.push_back (words (p.name));
            usable.push_back (p.automatable && ! p.isBypass && ! detail::isPlaceholder (names.back()));
        }

        std::set<size_t> chosen;

        // The first parameter in each role
        std::map<Role, size_t> byRole;

        for (size_t i = 0; i < params.size(); ++i)
        {
            if (! usable[i])
                continue;

            const auto role = isInstrument ? detail::instrumentRole (names[i]) : detail::effectRole (names[i]);

            if (role != Role::none && byRole.find (role) == byRole.end())
                byRole[role] = i;
        }

        const auto take = [&] (Role role)
        {
            if (const auto found = byRole.find (role); found != byRole.end() && chosen.size() < maxDefaults)
                chosen.insert (found->second);
        };

        if (isInstrument)
        {
            take (Role::volume);

            // "Macro 1" to "Macro 4", the controls such an instrument has for playing live
            std::vector<size_t> macros;

            for (size_t i = 0; i < params.size() && macros.size() < 4; ++i)
                if (usable[i] && params[i].kind == Kind::knob && names[i].size() == 2 && names[i][0] == "macro"
                    && names[i][1] == std::to_string (macros.size() + 1))
                    macros.push_back (i);

            if (macros.size() == 4 && chosen.size() + macros.size() <= maxDefaults)
                chosen.insert (macros.begin(), macros.end());

            for (const auto role : { Role::dynamics, Role::reverbMix })
                take (role);
        }
        else
        {
            for (const auto role : { Role::inputLevel, Role::outputLevel, Role::gain, Role::gateThreshold, Role::scene })
                if (chosen.size() < minDefaults)
                    take (role);

            // Bass and treble at least, and all of them or none
            const bool hasTone = byRole.count (Role::bass) != 0 && byRole.count (Role::treble) != 0;
            const size_t toneCount = hasTone ? (byRole.count (Role::mid) != 0 ? 3 : 2) : 0;

            if (hasTone && chosen.size() + toneCount <= maxDefaults)
                for (const auto role : { Role::bass, Role::mid, Role::treble })
                    take (role);

            for (size_t i = 0; i < params.size() && chosen.size() < minDefaults; ++i)
                if (usable[i] && params[i].kind == Kind::knob && ! detail::isSetting (names[i]))
                    chosen.insert (i);
        }

        // Anything at all, rather than an empty view
        if (chosen.empty())
            for (size_t i = 0; i < params.size() && chosen.size() < minDefaults; ++i)
                if (usable[i])
                    chosen.insert (i);

        return { chosen.begin(), chosen.end() };
    }

    //==============================================================================
    namespace detail
    {
        inline std::string trimmedLower (const std::string& s)
        {
            const auto start = s.find_first_not_of (" \t");

            if (start == std::string::npos)
                return {};

            const auto end = s.find_last_not_of (" \t");
            std::string t = s.substr (start, end - start + 1);
            std::transform (t.begin(), t.end(), t.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
            return t;
        }

        /** A slot that holds nothing: "(empty)", "Empty", "<empty>", "-", or no name. */
        inline bool isEmptySlot (const std::string& name)
        {
            const auto t = trimmedLower (name);
            return t.empty() || t == "(empty)" || t == "empty" || t == "<empty>" || t == "[empty]" || t == "-" || t == "--";
        }

        /** A name a plug-in gives a program nobody has named. */
        inline bool isPlaceholderProgram (const std::string& name)
        {
            const auto t = trimmedLower (name);
            return t == "untitled" || t == "init" || t == "initial" || t == "default" || t == "init patch" || t == "default preset";
        }
    }

    /** The programs worth listing, as indices into names, in order: not empty slots, and not a
        placeholder name such as "Untitled" or "Init" that's used more than once, or is the only
        program. */
    inline std::vector<size_t> listedPrograms (const std::vector<std::string>& names)
    {
        std::map<std::string, size_t> uses;

        for (const auto& n : names)
            ++uses[detail::trimmedLower (n)];

        std::vector<size_t> listed;

        for (size_t i = 0; i < names.size(); ++i)
        {
            if (detail::isEmptySlot (names[i]))
                continue;

            if (detail::isPlaceholderProgram (names[i]) && (uses[detail::trimmedLower (names[i])] > 1 || names.size() == 1))
                continue;

            listed.push_back (i);
        }

        return listed;
    }

    /** Whether a plug-in's programs are worth a selector: at least two to choose between. */
    inline bool offersPrograms (const std::vector<std::string>& names)
    {
        return listedPrograms (names).size() >= 2;
    }

    /** Whether the selector shows before it's been switched on or off: for an instrument, whose
        programs are usually its sounds, or for an effect whose listed programs all have names of
        their own, rather than e.g. "Program 1" to "Program 128" repeated. */
    inline bool showsProgramsByDefault (const std::vector<std::string>& names, bool isInstrument)
    {
        const auto listed = listedPrograms (names);

        if (listed.size() < 2)
            return false;

        if (isInstrument)
            return true;

        std::set<std::string> distinct;
        bool allNumbered = true;

        for (const auto i : listed)
        {
            distinct.insert (detail::trimmedLower (names[i]));

            // "Program 12", "Preset 3", "Patch 7": numbered, not named
            const auto w = words (names[i]);
            if (! (w.size() == 2 && detail::isOneOf (w[0], { "program", "preset", "patch", "prog" }) && detail::isNumber (w[1])))
                allNumbered = false;
        }

        return distinct.size() == listed.size() && ! allNumbered;
    }

    /** The listed program before or after the current one, or -1 at either end. */
    inline int steppedProgram (const std::vector<size_t>& listed, int current, int direction)
    {
        if (direction > 0)
        {
            for (const auto i : listed)
                if ((int) i > current)
                    return (int) i;
        }
        else
        {
            for (auto it = listed.rbegin(); it != listed.rend(); ++it)
                if ((int) *it < current)
                    return (int) *it;
        }

        return -1;
    }

    //==============================================================================
    /** A chosen parameter as it's saved: its ID, and its name to find it by if the ID's gone. */
    struct Saved
    {
        std::string id, name;
        std::string label {};  // The name it's shown by, if it's been given one; else its own

        bool operator== (const Saved& other) const    { return id == other.id && name == other.name && label == other.label; }
    };

    namespace detail
    {
        inline std::string escape (const std::string& s)
        {
            static const char* hex = "0123456789ABCDEF";
            std::string out;

            for (const char c : s)
            {
                if (c == '%' || c == '|' || c == ';')
                {
                    out += '%';
                    out += hex[((unsigned char) c) >> 4];
                    out += hex[((unsigned char) c) & 15];
                }
                else
                {
                    out += c;
                }
            }

            return out;
        }

        inline int hexValue (char c)
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        }

        inline std::string unescape (const std::string& s)
        {
            std::string out;

            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] == '%' && i + 2 < s.size())
                {
                    const int hi = hexValue (s[i + 1]);
                    const int lo = hexValue (s[i + 2]);

                    if (hi >= 0 && lo >= 0)
                    {
                        out += (char) (hi * 16 + lo);
                        i += 2;
                        continue;
                    }
                }

                out += s[i];
            }

            return out;
        }
    }

    /** "id|name;id|name|label", with %, | and ; escaped; a label only if it's been given one. */
    inline std::string encode (const std::vector<Saved>& list)
    {
        std::string out;

        for (const auto& s : list)
        {
            if (! out.empty())
                out += ';';

            out += detail::escape (s.id) + '|' + detail::escape (s.name);

            if (! s.label.empty())
                out += '|' + detail::escape (s.label);
        }

        return out;
    }

    inline std::vector<Saved> decode (const std::string& text)
    {
        std::vector<Saved> list;
        size_t start = 0;

        while (start < text.size())
        {
            auto end = text.find (';', start);

            if (end == std::string::npos)
                end = text.size();

            const auto item = text.substr (start, end - start);

            if (! item.empty())
            {
                const auto bar = item.find ('|');
                Saved s;
                s.id = detail::unescape (item.substr (0, bar));
                const auto rest = bar == std::string::npos ? std::string() : item.substr (bar + 1);
                const auto labelBar = rest.find ('|');
                s.name = detail::unescape (rest.substr (0, labelBar));
                s.label = labelBar == std::string::npos ? std::string() : detail::unescape (rest.substr (labelBar + 1));

                if (! s.id.empty() || ! s.name.empty())
                    list.push_back (s);
            }

            start = end + 1;
        }

        return list;
    }

    /** Where each saved parameter now is in params: by ID, or by name if no parameter has its ID,
        or -1 if neither is found, e.g. while another version of the plug-in is loaded. Each
        parameter is found once at most. */
    inline std::vector<int> resolve (const std::vector<Saved>& saved, const std::vector<Param>& params)
    {
        std::vector<int> result;
        std::set<size_t> used;

        for (const auto& s : saved)
        {
            int found = -1;

            if (! s.id.empty())
                for (size_t i = 0; i < params.size() && found < 0; ++i)
                    if (params[i].id == s.id && used.count (i) == 0)
                        found = (int) i;

            if (found < 0 && ! s.name.empty())
                for (size_t i = 0; i < params.size() && found < 0; ++i)
                    if (params[i].name == s.name && used.count (i) == 0)
                        found = (int) i;

            if (found >= 0)
                used.insert ((size_t) found);

            result.push_back (found);
        }

        return result;
    }

    //==============================================================================
    /** A section of the picker's list: the parameters sharing a name's start, e.g. "Mic 3", or,
        with an empty label, those that share it with too few others. */
    struct Group
    {
        std::string label;
        std::vector<size_t> members;
    };

    /** What a name's group would be: the part before " - " or " – ", if it has one ("Lane A - Pan"
        is "Lane A"); else up to and including a number among its first words ("Mic 3 X position" is
        "Mic 3", "Eff 2 PEQ1F" is "Eff 2"); else its first word, of a name with more ("spreadOffset"
        is "spread"). Empty for a one-word name, or a word and a number. */
    inline std::string groupKey (const std::string& name)
    {
        for (const char* dash : { " - ", " \xe2\x80\x93 ", " \xe2\x80\x94 " })
            if (const auto at = name.find (dash); at != std::string::npos && at > 0)
                return name.substr (0, at);

        // A number as the second or third token, as written
        {
            std::vector<std::pair<size_t, size_t>> tokens; // start, length
            size_t i = 0;

            while (i < name.size() && tokens.size() < 4)
            {
                while (i < name.size() && name[i] == ' ')
                    ++i;

                const auto start = i;

                while (i < name.size() && name[i] != ' ')
                    ++i;

                if (i > start)
                    tokens.push_back ({ start, i - start });
            }

            for (size_t t = 1; t < tokens.size() && t <= 2; ++t)
            {
                const auto token = name.substr (tokens[t].first, tokens[t].second);

                if (detail::isNumber (token) && t + 1 < tokens.size())
                    return name.substr (0, tokens[t].first + tokens[t].second);
            }
        }

        // "Bus 1" alone is a name, not a group
        const auto w = words (name);
        return w.size() > 1 && ! detail::isNumber (w[1]) ? w.front() : std::string();
    }

    /** The picker's sections, in the order their first members come: a group for each start that
        at least minGroupSize names share, and the rest in sections without a label between them,
        so the list keeps the plug-in's order. */
    inline std::vector<Group> group (const std::vector<std::string>& names, size_t minGroupSize = 3)
    {
        std::vector<std::string> keys;
        std::map<std::string, size_t> counts;

        for (const auto& n : names)
        {
            keys.push_back (groupKey (n));

            // Case aside, so "spread" from "spreadOffset" and "Spread" share
            auto k = keys.back();
            std::transform (k.begin(), k.end(), k.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
            keys.back() = k;
            ++counts[k];
        }

        std::vector<Group> groups;
        std::map<std::string, size_t> groupIndex;

        for (size_t i = 0; i < names.size(); ++i)
        {
            const auto& key = keys[i];

            if (! key.empty() && counts[key] >= minGroupSize)
            {
                if (const auto found = groupIndex.find (key); found != groupIndex.end())
                {
                    groups[found->second].members.push_back (i);
                    continue;
                }

                // Labelled as its first member writes it
                const auto label = groupKey (names[i]);
                groupIndex[key] = groups.size();
                groups.push_back ({ label, { i } });
                continue;
            }

            if (groups.empty() || ! groups.back().label.empty())
                groups.push_back ({ {}, {} });

            groups.back().members.push_back (i);
        }

        return groups;
    }
}
}
