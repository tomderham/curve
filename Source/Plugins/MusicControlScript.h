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

/** The AppleScripts Music Remote controls Music and Spotify with, apart from the node so they can be
    tested without running them. */
namespace MusicControlScript
{
    enum class App { none, music, spotify };

    /** What a script for only an open app answers when it isn't. */
    inline const char* notRunning()     { return "not running"; }

    /** A command to whichever app is playing, or was last, or Music. Telling an app opens it, which
        Play is for; with onlyIfRunning, one that isn't open is left alone, e.g. for the volume, which
        a pedal can move at any time. */
    inline juce::String make (App app, bool isSpotifyInstalled, const juce::String& musicCommand,
                              const juce::String& spotifyCommand, bool onlyIfRunning)
    {
        // As blocks, so a command can be more than one line, e.g. the volume's, which reads it back
        const auto tell = [onlyIfRunning] (const juce::String& name, const juce::String& command)
        {
            const auto block = "tell application \"" + name + "\"\n" + command + "\nend tell";

            return onlyIfRunning ? "if application \"" + name + "\" is running then\n" + block
                                     + "\nelse\nreturn \"" + notRunning() + "\"\nend if"
                                 : block;
        };

        if (app == App::spotify)
            return tell ("Spotify", spotifyCommand);

        // Not known, as the window, which watches what's playing, hasn't been open, e.g. a footswitch
        // mapped to it: the app that's playing, or else that's open, rather than always Music
        if (app == App::none && isSpotifyInstalled)
            return R"(
set target to "Music"
if application "Spotify" is running then
    tell application "Spotify" to set spotifyPlaying to (player state is playing)
    if spotifyPlaying or application "Music" is not running then set target to "Spotify"
end if
if target is "Spotify" then
)" + tell ("Spotify", spotifyCommand) + R"(
else
)" + tell ("Music", musicCommand) + R"(
end if
)";

        return tell ("Music", musicCommand);
    }
}
