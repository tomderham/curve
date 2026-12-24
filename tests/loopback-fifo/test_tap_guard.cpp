// Tests what the Interface Loopback (In) node lets through from its tap (TapGuard).

#include "../../Source/Plugins/TapGuard.h"
#include <cstdio>
#include <vector>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", what);
    failures += ok ? 0 : 1;
}

static int first (const std::vector<int>& buffers, int inputStreams, int tapChannels)
{
    return TapGuard::firstTapBuffer ((int) buffers.size(), inputStreams, tapChannels, [&] (int i) { return buffers[(size_t) i]; });
}

int main()
{
    check ("tap after an interface's one input stream", first ({ 14, 14 }, 1, 14) == 1);
    check ("tap alone, on an output-only interface", first ({ 2 }, 0, 2) == 0);
    check ("tap as one buffer for each channel", first ({ 1, 1, 1, 1 }, 2, 2) == 2);
    check ("tap missing: the interface's inputs aren't taken for it", first ({ 14 }, 1, 14) == -1);
    check ("tap missing, with several input streams", first ({ 1, 1 }, 2, 2) == -1);
    check ("another input stream turned up", first ({ 8, 8, 2 }, 1, 2) == -1);
    check ("channels unknown: still never the inputs", first ({ 14, 2 }, 1, 0) == 1 && first ({ 14 }, 1, 0) == -1);
    check ("input streams unknown: nothing's let through", first ({ 14, 14 }, -1, 14) == -1);
    check ("nothing there", first ({}, 0, 2) == -1);

    {
        TapGuard::RestartGuard guard;
        std::uint32_t now = 1000000;
        bool all = guard.allows (now);
        for (int i = 0; i < 1000; ++i)
            all = guard.allows (now += 3) && all;
        check ("steady callbacks are let through", all);
        check ("so is one that's late, as under load", guard.allows (now += 100));
        check ("the first callback after a restart isn't", ! guard.allows (now += 470) && guard.getGapMs() == 470);

        bool any = false;
        for (int i = 0; i < 1000; ++i)
            any = guard.allows (now += 3) || any;
        check ("nor any after it", ! any && guard.isBlocked());
        guard.reset();
        check ("until the tap's made again, however slowly it starts", guard.allows (now += 5000) && ! guard.isBlocked());
        guard.allows (0xffffffffu - 1);
        guard.reset();
        guard.allows (0xffffffffu - 1);
        check ("the clock wrapping round isn't a gap", guard.allows (1));
    }

    {
        TapGuard::RebuildPacing pacing;
        check ("made again at once", pacing.shouldRebuild (5000));
        int rebuilds = 0;
        for (std::uint32_t t = 6000; t < 305000; t += 1000)
            rebuilds += pacing.shouldRebuild (t) ? 1 : 0;
        std::printf ("     %d more in 5 minutes of restarts without end\n", rebuilds);
        check ("less and less often if it keeps restarting", rebuilds >= 5 && rebuilds <= 14);
        check ("at once again after it has settled", pacing.shouldRebuild (500000) && ! pacing.shouldRebuild (501000));
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
