// Tests PluginChangesCore: which plug-ins were installed, updated or removed since Curve last looked.

#include "PluginChangesCore.h"
#include <algorithm>
#include <cstdio>

static int failures = 0;

static void expect (bool ok, const char* what)
{
    if (! ok)
    {
        std::printf ("FAILED: %s\n", what);
        ++failures;
    }
    else
    {
        std::printf ("ok  %s\n", what);
    }
}

static bool has (const std::vector<std::string>& keys, const std::string& key)
{
    return std::find (keys.begin(), keys.end(), key) != keys.end();
}

int main()
{
    using namespace PluginChangesCore;

    const Snapshot before {
        { "AudioUnit:aufx,1,2", "10000\tDelay" },
        { "AudioUnit:aufx,3,4", "20000\tReverb" },
        { "VST3:/Library/Audio/Plug-Ins/VST3/A.vst3", "1700000000000\tA" },
        { "LV2:urn:x", "\tX" },
    };

    // Nothing changed
    expect (compare (before, before).isEmpty(), "the same snapshot is no change");

    // One updated, one installed, one removed
    auto after = before;
    after["AudioUnit:aufx,1,2"] = "10001\tDelay";
    after["VST3:/Library/Audio/Plug-Ins/VST3/B.vst3"] = "1700000000001\tB";
    after.erase ("LV2:urn:x");

    const auto changes = compare (before, after);
    expect (changes.size() == 3, "three changes");
    expect (has (changes.updated, "AudioUnit:aufx,1,2"), "a new version is updated");
    expect (has (changes.added, "VST3:/Library/Audio/Plug-Ins/VST3/B.vst3"), "a new bundle is added");
    expect (has (changes.removed, "LV2:urn:x"), "a missing one is removed");
    expect (! has (changes.updated, "AudioUnit:aufx,3,4"), "an unchanged one isn't listed");

    // Formats left out aren't compared: only the AU part of what was acknowledged
    const auto auOnly = onlyWithPrefixes (before, { "AudioUnit:" });
    expect (auOnly.size() == 2, "only the AU entries kept");

    Snapshot auNow { { "AudioUnit:aufx,1,2", "10000\tDelay" }, { "AudioUnit:aufx,3,4", "20000\tReverb" } };
    expect (compare (auOnly, auNow).isEmpty(), "VST3 and LV2 left out don't count as removed");

    // A key that's a prefix of another format's isn't taken for it
    expect (onlyWithPrefixes ({ { "VST3x:a", "" } }, { "VST3:" }).empty(), "prefix includes the colon");

    // Kept in the settings file and read back, including an empty stamp and names with spaces
    const auto decoded = decode (encode (before));
    expect (decoded == before, "encode and decode round trip");
    expect (decode ("").empty(), "empty text is an empty snapshot");
    expect (decode ("no tab here\n\tno key\n").empty(), "lines without a key are skipped");
    expect (decode ("k\tv\r\n").at ("k") == "v", "CRLF lines read");

    // First look: everything is added (the watcher acknowledges silently the first time instead)
    expect (compare ({}, before).added.size() == before.size(), "from nothing, everything is added");

    std::printf ("%s\n", failures == 0 ? "All plug-in change tests passed" : "Plug-in change tests FAILED");
    return failures == 0 ? 0 : 1;
}
