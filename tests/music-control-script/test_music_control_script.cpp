/*  The scripts Music Remote controls Music and Spotify with: which app each goes to, and that the
    volume's, which a pedal can send at any time, never tells an app that isn't open, as telling one
    opens it. Only their text: nothing's run, so no app is opened or changed.
*/

#include "../../Source/Plugins/MusicControlScript.h"
#include <cstdio>

using namespace MusicControlScript;

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

// Whether every block that tells an app something is inside a check that the app is running
static bool tellsOnlyRunningApps (const juce::String& script)
{
    juce::StringArray running; // the app each open "if" has checked, or nothing

    for (auto line : juce::StringArray::fromLines (script))
    {
        line = line.trim();

        if (line.startsWith ("if ") && line.endsWith ("then"))
            running.add (line.startsWith ("if application ") && line.contains (" is running then")
                           ? line.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false) : juce::String());
        else if (line == "else")
            running.set (running.size() - 1, {});
        else if (line == "end if")
            running.remove (running.size() - 1);
        else if (line.startsWith ("tell application ")
                 && ! running.contains (line.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false)))
            return false;
    }

    return running.isEmpty();
}

int main()
{
    for (const auto app : { App::none, App::music, App::spotify })
        for (const bool installed : { false, true })
            check ("volume: only to an app that's open", tellsOnlyRunningApps (make (app, installed, "set volume", "set volume", true)));

    check ("volume: says when it isn't", make (App::music, false, "a", "b", true).contains (juce::String ("return \"") + notRunning() + "\""));
    check ("play: opens Music, as before", ! tellsOnlyRunningApps (make (App::none, false, "playpause", "playpause", false)));

    const auto spotify = make (App::spotify, true, "for music", "for spotify", true);
    check ("Spotify playing: to it", spotify.contains ("for spotify") && ! spotify.contains ("for music"));
    const auto music = make (App::music, true, "for music", "for spotify", true);
    check ("Music playing: to it", music.contains ("for music") && ! music.contains ("for spotify"));
    const auto either = make (App::none, true, "for music", "for spotify", true);
    check ("not known: whichever's open", either.contains ("for music") && either.contains ("for spotify"));

    if (failures == 0)
        std::printf ("All music control script tests passed\n");

    return failures == 0 ? 0 : 1;
}
