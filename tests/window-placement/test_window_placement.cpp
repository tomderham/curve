// Checks where plug-in windows reopen as displays come, go and move.
// Build and run: tests/window-placement/run.sh

#include "../../Source/UI/WindowPlacement.h"

#include <cstdio>

namespace
{
using namespace Curve::WindowPlacement;

int failures = 0;

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

bool at (const Result& r, Outcome outcome, int x, int y)
{
    if (r.outcome == outcome && r.x == x && r.y == y)
        return true;

    std::printf ("     got outcome %d at (%d, %d)\n", (int) r.outcome, r.x, r.y);
    return false;
}

// A 1512x982 laptop as main, menu bar 33 high
Display laptop()
{
    return { "LAPTOP", { 0, 0, 1512, 982 }, { 0, 33, 1512, 949 }, true };
}

// A 2560x1440 external display, placed to the laptop's right
Display external (int x = 1512, int y = -200)
{
    return { "EXTERNAL", { x, y, 2560, 1440 }, { x, y + 25, 2560, 1415 }, false };
}
}

int main()
{
    const std::vector<Display> both { laptop(), external() };
    const std::vector<Display> laptopOnly { laptop() };

    Saved onExternal;
    onExternal.displayId = "EXTERNAL";
    onExternal.offsetX = 300;
    onExternal.offsetY = 200;

    check ("reopens on its display", at (place (onExternal, 600, 400, both), Outcome::onSavedDisplay, 1812, 0));

    // The external display moved to the left of the laptop, and up
    const std::vector<Display> rearranged { laptop(), external (-2560, -400) };
    check ("follows its display when rearranged", at (place (onExternal, 600, 400, rearranged), Outcome::onSavedDisplay, -2260, -200));

    check ("on the main display while its own is away", at (place (onExternal, 600, 400, laptopOnly), Outcome::displaced, 300, 200));

    // Dropping a window near others: lined up with them, contents to contents
    {
        const Display lg { "LG", { 0, 0, 2560, 1440 }, { 0, 25, 2560, 1415 }, false };
        const Rect transport { 2172, 1080, 388, 104 };
        const Rect musicRemote { 1742, 1080, 429, 360 };

        // The Audio Recorder dropped 2 into the Transport above it, and 2 left of its column
        const auto recorder = snap ({ 2170, 1182, 388, 133 }, { transport }, lg);
        check ("dropped a little into the window above, it goes flush below it", recorder.y == 2);
        check ("and a little out of line, it goes in line", recorder.x == 2);

        // With Music Remote to its left too, ending at 2171: flush against that is nearer, and wins
        const auto besideRemote = snap ({ 2170, 1182, 388, 133 }, { transport, musicRemote }, lg);
        check ("the nearest edge wins: flush against the window to its left", besideRemote.x == 1);

        const auto farAway = snap ({ 1000, 600, 300, 200 }, { transport }, lg);
        check ("too far from anything, it stays where it's dropped", farAway.x == 0 && farAway.y == 0);

        const auto atEdge = snap ({ 2257, 300, 300, 200 }, {}, lg);
        check ("near the display's edge, it goes against it", atEdge.x == 3);

        const auto underMenu = snap ({ 400, 29, 300, 200 }, {}, lg);
        check ("near the menu bar, it goes just below it", underMenu.y == -4);

        // A window beside, but not above or below, isn't lined up with across
        const auto beside = snap ({ 100, 100, 300, 200 }, { Rect { 404, 600, 300, 200 } }, lg);
        check ("a window far below isn't one to go flush against", beside.x == 0);
    }

    // Resizing a window near others: the edges it was resized by line up, the others stay
    {
        const Display lg { "LG", { 0, 0, 2560, 1440 }, { 0, 25, 2560, 1415 }, false };
        const Rect transport { 327, 1323, 240, 117 };

        // The Recorder's right edge dragged to 2 short of the Transport
        const Rect recorder { 0, 1323, 325, 117 };
        const auto right = snapEdges (recorder, { false, false, true, false }, { transport }, lg);
        check ("a resized edge near a window goes flush against it", right.x == 0 && right.right() == 327);
        check ("and its other edges stay", right.y == 1323 && right.h == 117);

        // Its left edge, not resized, isn't moved, though it's near the display's edge
        const auto offEdge = snapEdges ({ 3, 1323, 322, 117 }, { false, false, true, false }, { transport }, lg);
        check ("an edge it wasn't resized by stays where it is", offEdge.x == 3 && offEdge.right() == 327);

        // Its top dragged up to 3 below the window above
        const auto top = snapEdges ({ 0, 1203, 325, 237 }, { false, true, false, false }, { Rect { 0, 1100, 325, 100 } }, lg);
        check ("a resized top goes flush below the window above", top.y == 1200 && top.bottom() == 1440);

        const auto far = snapEdges ({ 0, 600, 300, 200 }, { true, true, true, true }, { transport }, lg);
        check ("edges too far from anything stay", far.x == 0 && far.y == 600 && far.w == 300 && far.h == 200);
    }

    // A layout filling the external display, its windows a little off its edges
    {
        const auto ext = external();

        Saved offRight;
        offRight.displayId = "EXTERNAL";
        offRight.offsetX = 2560 - 600 + 6;     // 6 past the right edge
        offRight.offsetY = 1440 - 400 + 4;     // and 4 past the bottom
        check ("a window a little off the right and bottom edges stays there",
               at (place (offRight, 600, 400, both), Outcome::onSavedDisplay, ext.frame.x + offRight.offsetX, ext.frame.y + offRight.offsetY));

        Saved underMenuBar;
        underMenuBar.displayId = "EXTERNAL";
        underMenuBar.offsetX = 2560 - 600 + 6;
        underMenuBar.offsetY = 25 + 28 - 10;   // its title bar 10 under the menu bar
        check ("a title bar under the menu bar comes down just below it, and the window isn't moved in from the side",
               at (place (underMenuBar, 600, 400, both), Outcome::onSavedDisplay, ext.frame.x + underMenuBar.offsetX, ext.usable.y + 28));

        Saved lockedAtTop;
        lockedAtTop.displayId = "EXTERNAL";
        lockedAtTop.offsetX = -5;               // 5 off the left
        lockedAtTop.offsetY = 10;               // its content under the menu bar
        check ("a locked window under the menu bar, a little off the left, stays where it was put",
               at (place (lockedAtTop, 600, 400, both, 0), Outcome::onSavedDisplay, ext.frame.x - 5, ext.frame.y + 10));

        Saved lockedOff;
        lockedOff.displayId = "EXTERNAL";
        lockedOff.offsetX = 2600;               // wholly off the right, at a lower resolution
        lockedOff.offsetY = 100;
        check ("a locked window off its display altogether is brought back onto it",
               at (place (lockedOff, 600, 400, both, 0), Outcome::onSavedDisplay, ext.frame.right() - 600, ext.frame.y + 100));
    }

    Saved farOnExternal = onExternal;
    farOnExternal.offsetX = 2200;
    farOnExternal.offsetY = 1300;
    check ("displaced window kept wholly on screen", at (place (farOnExternal, 600, 400, laptopOnly), Outcome::displaced, 912, 582));
    check ("displaced window's title bar is reachable",
           isTitleBarReachable (laptopOnly, place (farOnExternal, 600, 400, laptopOnly).x, place (farOnExternal, 600, 400, laptopOnly).y, 600));

    // The external display at a lower resolution than when saved
    const std::vector<Display> smaller { laptop(), { "EXTERNAL", { 1512, 0, 1280, 720 }, { 1512, 25, 1280, 695 }, false } };
    const auto shrunk = place (farOnExternal, 600, 400, smaller);
    check ("kept on its display at a lower resolution", shrunk.outcome == Outcome::onSavedDisplay
                                                         && isTitleBarReachable (smaller, shrunk.x, shrunk.y, 600)
                                                         && shrunk.x >= 1512);

    Saved older;
    older.hasAbsolute = true;
    older.x = 100;
    older.y = 300;
    Saved huge = onExternal;
    check ("window larger than the main display keeps its title bar there",
           at (place (huge, 2000, 1200, laptopOnly), Outcome::displaced, 0, 61));

    check ("older presets keep their absolute position", at (place (older, 400, 300, both), Outcome::absolute, 100, 300));

    older.x = 5000;
    check ("older presets off every display are left to the caller", place (older, 400, 300, both).outcome == Outcome::unsaved);

    check ("nothing saved is left to the caller", place (Saved {}, 400, 300, both).outcome == Outcome::unsaved);

    check ("title bar under the menu bar isn't reachable", ! isTitleBarReachable (laptopOnly, 100, 40, 400));
    check ("title bar just below the menu bar is reachable", isTitleBarReachable (laptopOnly, 100, 61, 400));

    check ("finds the display most of a window is on",
           findDisplayFor (both, { 1400, 100, 800, 600 })->id == "EXTERNAL");
    check ("finds the nearest display for a window off them all",
           findDisplayFor (both, { -3000, 100, 400, 300 })->id == "LAPTOP");

    // Arranging: a 1000x700 area at (0, 30), 28 high title bars, 10 apart
    {
        const Rect area { 0, 30, 1000, 700 };
        const auto p = arrange ({ { 400, 300 }, { 400, 200 }, { 400, 250 }, { 300, 100 } }, area, 28, 10);

        check ("the first is in the top left, below its title bar", p[0].x == 10 && p[0].y == 68);
        check ("the next is beside it", p[1].x == 420 && p[1].y == 68);
        check ("one too wide for the row starts the next, below the tallest", p[2].x == 10 && p[2].y == 30 + 10 + 328 + 10 + 28);
        check ("and the row goes on", p[3].x == 420 && p[3].y == p[2].y);

        const auto hidden = arrange ({ { 400, 300 } }, area, 0, 10);
        check ("without title bars, the content goes at the top", hidden[0].y == 40);

        const auto tooMany = arrange ({ { 900, 500 }, { 900, 500 } }, area, 28, 10);
        check ("those that don't fit start again from the top left, offset", tooMany[1].x == 40 && tooMany[1].y == 30 + 10 + 30 + 28);

        // On a later layer, its first window is the first of its row and of its layer, however
        // wide or tall: not put on a row of its own below, or on yet another layer
        const auto layered = arrange ({ { 900, 500 }, { 980, 650 }, { 980, 650 } }, area, 28, 10);
        check ("a wide window starting a layer stays at that layer's start", layered[1].x == 40 && layered[1].y == 30 + 10 + 30 + 28);
        check ("and so does the next, on the layer after", layered[2].x == 70 && layered[2].y == 30 + 10 + 60 + 28);

        const auto wide = arrange ({ { 1200, 200 } }, area, 28, 10);
        check ("one wider than the area still goes in at the left", wide[0].x == 10);
    }

    // A locked window without its title bar, right at the top of the usable area, stays there
    {
        Saved top;
        top.displayId = "LAPTOP";
        top.offsetX = 10;
        top.offsetY = 33;
        check ("a window without a title bar can sit at the top", at (place (top, 400, 300, laptopOnly, 0), Outcome::onSavedDisplay, 10, 33));
        check ("one with a title bar there is moved down to show it", place (top, 400, 300, laptopOnly).y == 61);
    }

    // The backdrop behind a layout
    {
        const Rect usable { 0, 33, 1512, 949 };
        const auto area = backdropArea ({ { 100, 100, 400, 300 }, { 520, 120, 300, 500 } }, usable, 16);
        check ("the backdrop covers every window, with a margin", area.x == 84 && area.y == 84 && area.right() == 836 && area.bottom() == 636);

        const auto edge = backdropArea ({ { 0, 40, 400, 300 } }, usable, 16);
        check ("the backdrop stays on the display", edge.x == 0 && edge.y == 33);

        check ("no windows, no backdrop", backdropArea ({}, usable, 16).w == 0);
    }

    // The area reserved for the master's windows, down the right
    {
        const Rect usable { 0, 33, 1500, 900 }, reserved { 1100, 33, 400, 900 };
        const auto same = [] (const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };

        check ("the free area is beside the reserved one", same (freeArea (usable, reserved, 600, 400), { 0, 33, 1100, 900 }));
        check ("nothing reserved leaves the whole display", same (freeArea (usable, {}, 600, 400), usable));
        check ("no room beside it leaves the whole display", same (freeArea (usable, reserved, 1200, 400), usable));

        const Rect corner { 1100, 33, 400, 300 };
        check ("with room only below it, that's used", same (freeArea (usable, corner, 1200, 400), { 0, 333, 1500, 600 }));

        const std::vector<Rect> flush { { 600, 100, 500, 300 } };
        const auto trimmed = trimBackdrop (backdropArea (flush, usable, 16), flush, reserved);
        check ("a backdrop stops at the reserved area", same (trimmed, { 584, 84, 516, 332 }));

        const std::vector<Rect> above { { 1150, 400, 300, 200 } };
        const auto below = trimBackdrop (backdropArea (above, usable, 80), above, corner);
        check ("and below it", below.y == 333 && below.bottom() == 680);

        const std::vector<Rect> over { { 900, 100, 400, 300 } };
        const auto whole = backdropArea (over, usable, 16);
        check ("a backdrop whose windows are in the reserved area is whole", same (trimBackdrop (whole, over, reserved), whole));

        const auto offset = snap ({ 595, 100, 500, 300 }, { reserved }, both.front());
        check ("a window dropped near the reserved area goes flush with it", offset.x == 5);
    }

    std::printf ("\n%s\n", failures == 0 ? "All window placement tests passed" : "Some window placement tests FAILED");
    return failures == 0 ? 0 : 1;
}
