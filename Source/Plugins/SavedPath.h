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

#include <juce_core/juce_core.h>

/** A file's path as a preset has it: from ~ if it's in the home folder, so a preset that's shared
    doesn't give the user's name, and finds the file in the same place on another Mac. juce::File
    and File::isAbsolutePath() read ~ as they are, so earlier versions of Curve open it too. */
namespace Curve::SavedPath
{
    inline juce::String fromPath (const juce::String& path)
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();

        // Only at a separator: /Users/tom isn't the home of /Users/tommy
        return path == home || path.startsWith (home + "/") ? "~" + path.substring (home.length()) : path;
    }

    inline juce::String fromFile (const juce::File& file)   { return fromPath (file.getFullPathName()); }

    /** The path in full, for what's compared or shown as text. */
    inline juce::String toFullPath (const juce::String& saved)
    {
        return saved.startsWithChar ('~') ? juce::File (saved).getFullPathName() : saved;
    }
}
