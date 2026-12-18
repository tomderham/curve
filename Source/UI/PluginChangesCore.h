/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <map>
#include <sstream>
#include <string>
#include <vector>

/*  What's installed, as Curve last acknowledged it, against what's installed now: the plug-ins
    added, updated or removed since. Kept apart from the plug-in list, so removing a plug-in from
    the list isn't taken for a new one appearing.

    A snapshot maps each plug-in's key (its format and identifier) to a stamp that changes when the
    plug-in is updated: an AU's version, a bundle's modification time. JUCE-free, for the tests.
*/
namespace PluginChangesCore
{
    using Snapshot = std::map<std::string, std::string>;

    struct Changes
    {
        std::vector<std::string> added, updated, removed;

        bool isEmpty() const    { return added.empty() && updated.empty() && removed.empty(); }
        size_t size() const     { return added.size() + updated.size() + removed.size(); }
    };

    inline Changes compare (const Snapshot& acknowledged, const Snapshot& now)
    {
        Changes changes;

        for (const auto& [key, stamp] : now)
        {
            const auto old = acknowledged.find (key);

            if (old == acknowledged.end())
                changes.added.push_back (key);
            else if (old->second != stamp)
                changes.updated.push_back (key);
        }

        for (const auto& entry : acknowledged)
            if (now.find (entry.first) == now.end())
                changes.removed.push_back (entry.first);

        return changes;
    }

    // Only the entries whose key starts with one of the prefixes, e.g. the formats being checked
    inline Snapshot onlyWithPrefixes (const Snapshot& snapshot, const std::vector<std::string>& prefixes)
    {
        Snapshot result;

        for (const auto& entry : snapshot)
            for (const auto& prefix : prefixes)
                if (entry.first.compare (0, prefix.size(), prefix) == 0)
                {
                    result.insert (entry);
                    break;
                }

        return result;
    }

    // One "key<tab>stamp" a line, for the settings file. Keys and stamps have neither in them
    inline std::string encode (const Snapshot& snapshot)
    {
        std::string text;

        for (const auto& [key, stamp] : snapshot)
            text += key + '\t' + stamp + '\n';

        return text;
    }

    inline Snapshot decode (const std::string& text)
    {
        Snapshot snapshot;
        std::istringstream lines (text);
        std::string line;

        while (std::getline (lines, line))
        {
            if (! line.empty() && line.back() == '\r')
                line.pop_back();

            const auto tab = line.find ('\t');

            if (tab != std::string::npos && tab > 0)
                snapshot[line.substr (0, tab)] = line.substr (tab + 1);
        }

        return snapshot;
    }
}
