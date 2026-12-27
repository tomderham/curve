// When the editor warns that plug-ins make the audio drop out: after a few dropouts under a high load, not
// one, nor with little to process, nor for another interface's count; and until they stop or it's fixed.
// Build and run: tests/overload-watch/run.sh

#include "../../Source/UI/OverloadWatch.h"

#include <cstdio>

namespace
{
int failures = 0;

void check (const char* what, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", what);
    failures += ok ? 0 : 1;
}

struct Player
{
    OverloadWatch watch;
    std::uint32_t now;
    int dropouts;

    explicit Player (std::uint32_t start = 1000, int count = 40) : now (start), dropouts (count) { play (0, 0.2f); }

    /** Half a second more. */
    void play (int more, float load, std::uint64_t heaviest = 7)
    {
        now += 500;
        dropouts += more;
        watch.update (now, { dropouts, load, heaviest, load * 0.8f });
    }
};
}

int main()
{
    {
        Player p;
        check ("Dropouts from before it began: no warning", ! p.watch.isWarning());
        p.play (1, 0.9f);
        p.play (1, 0.9f);
        check ("Two dropouts: no warning", ! p.watch.isWarning());
        p.play (1, 0.9f);
        check ("Three within seconds: a warning, naming the heaviest", p.watch.isWarning() && p.watch.getHeaviest() == 7 && p.watch.getHeaviestLoad() > 0.7f);
        p.play (5, 0.8f, 9);
        check ("... which doesn't change while it lasts", p.watch.getHeaviest() == 7);
        for (int i = 0; i < 19; ++i)
            p.play (0, 0.3f);
        check ("Still there 9.5 s after the last", p.watch.isWarning());
        p.play (0, 0.3f);
        p.play (0, 0.3f);
        check ("Gone after 10 s without one", ! p.watch.isWarning());
        p.play (30, 0.9f, 9);
        check ("Many at once: a warning, naming the one that's heaviest now", p.watch.isWarning() && p.watch.getHeaviest() == 9);
        p.watch.reset();
        p.play (0, 0.9f);
        check ("Fixed: gone at once", ! p.watch.isWarning());
    }
    {
        Player p;
        for (int i = 0; i < 20; ++i)
            p.play (2, 0.3f);
        check ("Dropouts with little to process: no warning", ! p.watch.isWarning());
        p.play (0, 0.9f);
        p.play (3, 0.4f);
        check ("Just after a peak in the load: a warning", p.watch.isWarning());
    }
    {
        Player p;
        for (int i = 0; i < 5; ++i)
        {
            p.play (1, 0.9f);
            for (int k = 0; k < 15; ++k)
                p.play (0, 0.9f);
        }
        check ("One every 8 s: no warning", ! p.watch.isWarning());
    }
    {
        Player p;
        p.dropouts = 0;
        p.play (0, 0.9f);
        p.dropouts = 500;
        p.now += 20000;
        p.play (0, 0.9f);
        check ("Not read for a while, or another interface: counted from there", ! p.watch.isWarning());
        p.dropouts = -1;
        p.play (0, 0.9f);
        p.dropouts = 12;
        p.play (0, 0.9f);
        check ("An interface that doesn't count, then one that does: no warning", ! p.watch.isWarning());
    }
    {
        Player p (0xffffffffu - 1200u);
        for (int i = 0; i < 6; ++i)
            p.play (1, 0.9f);
        check ("Across the clock's wrap: a warning", p.watch.isWarning());
    }
    std::printf (failures == 0 ? "All overload watch tests passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
