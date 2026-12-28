// Checks when the interface and the loopback tap get a full check (HealthCheckPacing).
// Build and run: tests/health-check-pacing/run.sh

#include "../../Source/UI/HealthCheckPacing.h"
#include <cstdio>
#include <initializer_list>

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", what);
    failures += ok ? 0 : 1;
}

// Looks every 2.5 s for this long, and counts the checks made
static int look (HealthCheckPacing& pacing, std::uint32_t& now, int seconds, bool looksWrong = false)
{
    int checks = 0;
    for (int i = 0; i < seconds * 2 / 5; ++i)
    {
        now += 2500;
        if (pacing.isDue (now, looksWrong))
        {
            ++checks;
            pacing.checked (now);
        }
    }
    return checks;
}

int main()
{
    // Near the counter's wrap, which it should pass without noticing
    for (std::uint32_t start : { 5000u, 0xffffffffu - 45000u })
    {
        HealthCheckPacing pacing;
        auto now = start;
        check ("the first look checks", pacing.isDue (now, false));
        pacing.checked (now);

        check ("with nothing wrong, twice a minute", look (pacing, now, 60) == 2);
        check ("something looks wrong: at every look", look (pacing, now, 60, true) == 24);

        pacing.request();
        check ("asked for: at the next look", look (pacing, now, 5) == 1);

        pacing.request();
        check ("put off, it's still due", pacing.isDue (now + 2500, false) && pacing.isDue (now + 5000, false));
        pacing.checked (now);

        pacing.unsettle (now);
        const int first = look (pacing, now, 25), later = look (pacing, now, 60);
        check ("after waking: at every look for half a minute", first == 10 && later <= 3);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
