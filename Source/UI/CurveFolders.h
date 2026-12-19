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

#include <JuceHeader.h>

juce::PropertiesFile* getUserSettings();

/** The folders chosen in Preferences > Files: where the recorder saves, and where scores, backing
    tracks, impulse responses and NAM models are opened from first. A folder that's gone falls back to the
    default. */
namespace CurveFolders
{
    enum class Kind { recordings, scores, backingTracks, impulseResponses, namModels };

    inline const char* getSettingKey (Kind kind)
    {
        switch (kind)
        {
            case Kind::scores:          return "scoresFolder";
            case Kind::backingTracks:   return "backingTracksFolder";
            case Kind::impulseResponses: return "impulseResponsesFolder";
            case Kind::namModels:       return "namModelsFolder";
            case Kind::recordings:      break;
        }

        return "recordingsFolder";
    }

    // Scores and backing tracks once shared one folder: until one's chosen for each, that one
    inline constexpr const char* sharedMediaKey = "mediaFolder";

    inline juce::File getDefault (Kind kind)
    {
        switch (kind)
        {
            case Kind::scores:          return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
            case Kind::backingTracks:   return juce::File::getSpecialLocation (juce::File::userMusicDirectory);
            case Kind::impulseResponses: return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
            case Kind::namModels:       return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
            case Kind::recordings:      break;
        }

        return juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    }

    inline juce::File get (Kind kind)
    {
        if (auto* settings = getUserSettings())
        {
            const auto isFolder = [] (const juce::String& path)
            {
                return juce::File::isAbsolutePath (path) && juce::File (path).isDirectory();
            };

            // One chosen that isn't there for now, e.g. on a disk that's unplugged: the default, not
            // the older shared setting it replaced
            const auto chosen = settings->getValue (getSettingKey (kind));

            if (isFolder (chosen))
                return juce::File (chosen);

            if ((kind == Kind::scores || kind == Kind::backingTracks) && chosen.isEmpty())
                if (const auto path = settings->getValue (sharedMediaKey); isFolder (path))
                    return juce::File (path);
        }

        return getDefault (kind);
    }

    inline void set (Kind kind, const juce::File& folder)
    {
        if (auto* settings = getUserSettings())
        {
            settings->setValue (getSettingKey (kind), folder.getFullPathName());
            settings->saveIfNeeded();
        }
    }
}
