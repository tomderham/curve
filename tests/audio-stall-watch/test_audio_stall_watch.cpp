// When Curve restarts an interface that macOS has stopped asking for audio: soon if it skips every block as
// an overload, later if nothing's counted, never for a plug-in that hangs or an interface that's closed.
// Build and run: tests/audio-stall-watch/run.sh

#include "../../Source/UI/AudioStallWatch.h"

#include <cstdio>

namespace
{
int failures = 0;

void check (const char* what, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", what);
    failures += ok ? 0 : 1;
}

struct Device
{
    AudioStallWatch watch;
    std::uint32_t now;
    AudioStallWatch::Reading reading;

    explicit Device (std::uint32_t start = 1000) : now (start)
    {
        reading.shouldRun = true;
        reading.dropouts = 40;
        play (3);
    }

    /** Seconds until it's restarted, or -1 if it isn't within these. */
    int run (int seconds, int blocks, int dropouts)
    {
        for (int i = 1; i <= seconds; ++i)
        {
            now += 1000;
            reading.begun += (std::uint32_t) blocks;
            reading.ended = reading.begun;
            reading.dropouts += dropouts;

            if (watch.update (now, reading))
                return i;
        }

        return -1;
    }

    int play (int seconds, int dropouts = 0)   { return run (seconds, 375, dropouts); }
    int skip (int seconds)                     { return run (seconds, 0, 375); }
};
}

int main()
{
    {
        Device d;
        check ("not while it plays", d.play (600) == -1);
        check ("nor while it drops out a lot", d.play (600, 160) == -1);
        check ("every block skipped: after 2 s", d.skip (10) == 2);
        check ("not again as it plays on", d.play (30) == -1);
    }
    {
        Device d;
        check ("a second without blocks is let be", d.skip (1) == -1 && d.play (5) == -1);
    }
    {
        Device d;
        check ("no blocks and no dropouts: after 10 s", d.run (60, 0, 0) == 10);
    }
    {
        Device d;
        d.reading.dropouts = -1;
        d.play (1);
        check ("nor a count of them: after 10 s", d.run (60, 0, 0) == 10);
    }
    {
        Device d;
        bool restarted = false;

        for (int i = 0; i < 120; ++i)
        {
            d.now += 1000;
            d.reading.begun = d.reading.ended + 1;      // begun once, and never ended
            d.reading.dropouts += 375;
            restarted = d.watch.update (d.now, d.reading) || restarted;
        }

        check ("not for a plug-in that hangs", ! restarted);
    }
    {
        Device d;
        d.reading.shouldRun = false;
        check ("not while the interface is closed", d.skip (120) == -1);
        d.reading.shouldRun = true;
        check ("and counted from when it opens", d.skip (10) == 2);
    }
    {
        Device d;
        d.now += 8000;
        check ("not right after the message thread was busy", d.skip (1) == -1);
        check ("but soon after, if it's still so", d.skip (10) == 2);
    }
    {
        Device d;
        d.skip (2);
        d.reading.dropouts = 0;     // it starts again with the interface
        int total = 0, tries = 1, last = 0;
        bool longer = true;

        for (int took; (took = d.skip (600)) > 0; ++tries)
        {
            longer = longer && took > last;
            last = took;
            total += took;
        }

        check ("still stalled: each try after a longer wait", longer);
        check ("five in all, within two minutes", tries == 5 && total <= 120);
        d.play (61);
        check ("and anew once it has played for a minute", d.skip (10) == 2);
    }
    {
        Device d;
        d.skip (2);
        d.play (5);
        check ("a new stall within a minute waits longer", d.skip (20) == 4);
    }
    {
        Device d (0xffffffffu - 4000);
        check ("over the counter's wrap", d.skip (10) == 2);
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
