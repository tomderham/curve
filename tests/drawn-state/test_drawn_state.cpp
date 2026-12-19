// Checks DrawnState, which displays use to repaint only when what they show has changed.
// Build and run: tests/drawn-state/run.sh

#include "../../Source/Plugins/DrawnState.h"

#include <cstdio>

namespace
{
int failures = 0;

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}
}

int main()
{
    {
        DrawnState d;
        d.add (-100.0, 0.05);
        check ("first frame: changed", d.changed());
        d.add (-100.0, 0.05);
        check ("same value: not changed", ! d.changed());
        d.add (-100.01, 0.05);
        check ("a change finer than the step: not changed", ! d.changed());
        d.add (-99.9, 0.05);
        check ("a change of a step: changed", d.changed());
    }

    {
        // A value easing towards a target forever, as a meter's ballistics do, settles
        DrawnState d;
        double v = 0.0;
        int repaints = 0;

        for (int frame = 0; frame < 2000; ++frame)
        {
            v += 0.22 * (-100.0 - v);
            d.add (v, 0.05);
            repaints += d.changed() ? 1 : 0;
        }

        check ("easing towards a value: stops changing", repaints < 60);
    }

    {
        DrawnState d;
        d.add (std::numeric_limits<double>::quiet_NaN(), 0.01);
        d.changed();
        d.add (std::numeric_limits<double>::quiet_NaN(), 0.01);
        check ("NaN, for no reading: the same as itself", ! d.changed());
        d.add (0.0, 0.01);
        check ("a reading after none: changed", d.changed());
    }

    {
        DrawnState d;
        d.add (1); d.add (2);
        d.changed();
        d.add (1);
        check ("fewer values: changed", d.changed());
        d.add (false);
        check ("the same count, another value: changed", d.changed());
        d.add (false);
        check ("then the same again: not changed", ! d.changed());
        d.add ((long long) 1234567890123LL);
        check ("a hash: changed", d.changed());
    }

    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "passed" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
