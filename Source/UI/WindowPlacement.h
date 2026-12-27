/*
==============================================================================
   Curve - Plug-in window placement
   Where a plug-in window reopens: on the display it was saved on, at the same
   place relative to it, wherever that display now is in the arrangement. Free
   of JUCE so it can be tested on its own (tests/window-placement).
==============================================================================
*/

#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace Curve
{
namespace WindowPlacement
{
    struct Rect
    {
        int x = 0, y = 0, w = 0, h = 0;

        int right() const  { return x + w; }
        int bottom() const { return y + h; }

        int overlapArea (const Rect& o) const
        {
            const int ow = std::min (right(), o.right()) - std::max (x, o.x);
            const int oh = std::min (bottom(), o.bottom()) - std::max (y, o.y);
            return ow > 0 && oh > 0 ? ow * oh : 0;
        }
    };

    struct Display
    {
        std::string id;  // Stable across restarts and rearrangements (the display's UUID)
        Rect frame;      // The whole display, in desktop coordinates with y down
        Rect usable;     // Without the menu bar and Dock
        bool isMain = false;
    };

    /** Where a window was saved. Positions are of the window's content, below its title bar. */
    struct Saved
    {
        std::string displayId;     // Empty for presets saved before displays were remembered
        int offsetX = 0, offsetY = 0; // From the top left of that display's frame
        bool hasAbsolute = false;  // The older absolute desktop position
        int x = 0, y = 0;
    };

    enum class Outcome
    {
        onSavedDisplay, // Where it was saved
        displaced,      // Its display isn't connected, so on the main one for now
        absolute,       // An older preset's absolute position
        unsaved         // Nothing usable saved: the caller places it
    };

    struct Result
    {
        Outcome outcome = Outcome::unsaved;
        int x = 0, y = 0;
    };

    inline constexpr int titleBarHeight = 28; // macOS's standard; JUCE reports a native one as 0
    inline constexpr int minVisibleWidth = 100;

    inline const Display* findDisplay (const std::vector<Display>& displays, const std::string& id)
    {
        for (const auto& d : displays)
            if (d.id == id)
                return &d;

        return nullptr;
    }

    inline const Display* findMainDisplay (const std::vector<Display>& displays)
    {
        for (const auto& d : displays)
            if (d.isMain)
                return &d;

        return displays.empty() ? nullptr : &displays.front();
    }

    /** The display that most of a window is on, or failing that the nearest one to it. */
    inline const Display* findDisplayFor (const std::vector<Display>& displays, const Rect& window)
    {
        const Display* best = nullptr;
        int bestArea = 0;

        for (const auto& d : displays)
            if (const int area = d.frame.overlapArea (window); area > bestArea)
            {
                best = &d;
                bestArea = area;
            }

        if (best != nullptr)
            return best;

        // Off every display: the one whose centre is nearest the window's
        const auto distance = [&] (const Rect& r)
        {
            const long dx = (long) (r.x + r.w / 2) - (window.x + window.w / 2);
            const long dy = (long) (r.y + r.h / 2) - (window.y + window.h / 2);
            return dx * dx + dy * dy;
        };

        for (const auto& d : displays)
            if (best == nullptr || distance (d.frame) < distance (best->frame))
                best = &d;

        return best;
    }

    /** Whether enough of the title bar of a window whose content is at (x, y) is on a display for it to be dragged. */
    inline bool isTitleBarReachable (const std::vector<Display>& displays, int x, int y, int width, int titleBar_ = titleBarHeight)
    {
        // Without a title bar (a locked window), the top of its content
        const auto height = std::max (titleBar_, 1);
        const Rect titleBar { x, y - titleBar_, width, height };
        const int needed = std::min (minVisibleWidth, width);

        for (const auto& d : displays)
        {
            const int ow = std::min (titleBar.right(), d.usable.right()) - std::max (titleBar.x, d.usable.x);
            const bool fullHeight = titleBar.y >= d.usable.y && titleBar.bottom() <= d.usable.bottom();

            if (fullHeight && ow >= needed)
                return true;
        }

        return false;
    }

    /** Moves a window just enough to be wholly on the display's usable area, or if it's larger, to
        have its title bar and top left there. (x, y) and the size are of its content. */
    inline void keepOn (const Display& display, int width, int height, int& x, int& y, int titleBar = titleBarHeight)
    {
        const auto& u = display.usable;
        const int top = u.y + titleBar;

        x = std::max (u.x, std::min (x, u.right() - width));
        y = std::max (top, std::min (y, u.bottom() - height));
    }

    /** Moves a window as little as its title bar needs to be on the display's usable area: below
        the menu bar, and with enough of it across to drag. A locked window, without a title bar,
        only needs to be on the display at all, as it isn't dragged. Wholly on it, as keepOn()
        does, only if that's not enough. (x, y) and the size are of its content. */
    inline void bringTitleBarOn (const Display& display, int width, int height, int& x, int& y, int titleBar = titleBarHeight)
    {
        const auto& u = display.usable;
        const int needed = std::min (minVisibleWidth, width);

        if (titleBar == 0)
        {
            const auto& f = display.frame;
            const int neededDown = std::min (minVisibleWidth, height); // as much down as across, of a short one

            if (x + width - needed >= f.x && x + needed <= f.right() && y + height - neededDown >= f.y && y + neededDown <= f.bottom())
                return;
        }

        // Down from under the menu bar, or up from below the usable area
        y = std::max (y, u.y + titleBar);
        y = std::min (y, u.bottom() - std::max (titleBar, 1));

        // In from the side only if too little of it is across
        if (std::min (x + width, u.right()) - std::max (x, u.x) < needed)
            x = std::max (u.x, std::min (x, u.right() - width));

        if (! isTitleBarReachable ({ display }, x, y, width, titleBar))
            keepOn (display, width, height, x, y, titleBar);
    }

    struct Offset { int x = 0, y = 0; };

    /** How far to move a window just dropped so it lines up, if it's within distance of lining up:
        an edge of its content flush with, or in line with, an edge of a window beside it, or with
        the display's edges or just below its menu bar. Contents rather than frames, as a layout is
        for its windows locked, with their title bars hidden: one tucked under the window above is
        flush with it then. The nearest edge wins, across and down separately. */
    inline Offset snap (const Rect& content, const std::vector<Rect>& others, const Display& display,
                        int titleBar = titleBarHeight, int distance = 8)
    {
        int bestX = distance + 1, bestY = distance + 1;

        const auto consider = [] (int delta, int& best)
        {
            if (std::abs (delta) < std::abs (best))
                best = delta;
        };

        for (const auto& o : others)
        {
            // Beside it, above or below: the edges across that it can be flush with or in line with
            const bool nearDown = content.y < o.bottom() + distance && o.y < content.bottom() + distance;
            const bool nearAcross = content.x < o.right() + distance && o.x < content.right() + distance;

            if (nearDown)
            {
                consider (o.right() - content.x, bestX);          // its left against their right
                consider (o.x - content.right(), bestX);          // its right against their left
                consider (o.x - content.x, bestX);                // in line on the left
                consider (o.right() - content.right(), bestX);    // in line on the right
            }

            if (nearAcross)
            {
                consider (o.bottom() - content.y, bestY);         // its top against their bottom
                consider (o.y - content.bottom(), bestY);         // its bottom against their top
                consider (o.y - content.y, bestY);                // in line at the top
                consider (o.bottom() - content.bottom(), bestY);  // in line at the bottom
            }
        }

        const auto& f = display.frame;
        const auto& u = display.usable;

        consider (f.x - content.x, bestX);
        consider (f.right() - content.right(), bestX);
        consider (u.x - content.x, bestX);
        consider (u.right() - content.right(), bestX);

        // Just below the menu bar, locked or with its title bar; the bottom of the display, or above the Dock
        consider (u.y - content.y, bestY);
        consider (u.y + titleBar - content.y, bestY);
        consider (f.bottom() - content.bottom(), bestY);
        consider (u.bottom() - content.bottom(), bestY);

        return { std::abs (bestX) <= distance ? bestX : 0, std::abs (bestY) <= distance ? bestY : 0 };
    }

    struct Edges { bool left = false, top = false, right = false, bottom = false; };

    /** Where a window just resized goes so the edges it was resized by line up, if each is within
        distance of lining up: with the edges of the windows beside it, as snap() lines them up, or
        the display's. Edges it wasn't resized by stay where they are. Returns its content. */
    inline Rect snapEdges (const Rect& content, Edges resized, const std::vector<Rect>& others,
                           const Display& display, int titleBar = titleBarHeight, int distance = 8)
    {
        std::vector<int> across, down;

        for (const auto& o : others)
        {
            if (content.y < o.bottom() + distance && o.y < content.bottom() + distance)
                across.insert (across.end(), { o.x, o.right() });

            if (content.x < o.right() + distance && o.x < content.right() + distance)
                down.insert (down.end(), { o.y, o.bottom() });
        }

        const auto& f = display.frame;
        const auto& u = display.usable;
        across.insert (across.end(), { f.x, f.right(), u.x, u.right() });
        down.insert (down.end(), { f.bottom(), u.bottom() });

        const auto nearest = [distance] (int edge, const std::vector<int>& lines)
        {
            int best = edge, bestDistance = distance + 1;

            for (const auto line : lines)
                if (std::abs (line - edge) < bestDistance)
                {
                    best = line;
                    bestDistance = std::abs (line - edge);
                }

            return best;
        };

        auto tops = down;
        tops.insert (tops.end(), { u.y, u.y + titleBar });

        int left = content.x, top = content.y, right = content.right(), bottom = content.bottom();

        if (resized.left)   left   = nearest (left, across);
        if (resized.right)  right  = nearest (right, across);
        if (resized.top)    top    = nearest (top, tops);
        if (resized.bottom) bottom = nearest (bottom, down);

        // Not turned inside out, nor made much smaller, by edges that are close together
        if (right - left < content.w / 2 || bottom - top < content.h / 2)
            return content;

        return { left, top, right - left, bottom - top };
    }

    struct Size { int width = 0, height = 0; };
    struct Position { int x = 0, y = 0; };

    /** Arranges windows, given their content sizes in the order to place them, in rows across the
        area, left to right and top to bottom, with a gap around each. The title bar is above each
        window's content (0 if hidden). Windows that don't fit go on again from the top left,
        offset, so they overlap rather than leave the area. Returns where each one's content goes. */
    inline std::vector<Position> arrange (const std::vector<Size>& sizes, const Rect& area, int titleBar, int gap)
    {
        std::vector<Position> positions;
        int x = area.x + gap, y = area.y + gap, rowHeight = 0, layer = 0;

        for (const auto& size : sizes)
        {
            const int width = size.width, height = size.height + titleBar;

            // Where this layer's rows and its first row start, which a window there is the first of
            const int rowStart = area.x + gap + layer * 30, layerTop = area.y + gap + layer * 30;

            // On to the next row, unless this is the first in its row, which goes in however wide
            if (x > rowStart && x + width > area.right() - gap)
            {
                x = rowStart;
                y += rowHeight + gap;
                rowHeight = 0;
            }

            // Below the area: start again from the top left, a little further in each time, unless
            // this is the first in its layer's first row, which goes in however tall
            if (y > layerTop && y + height > area.bottom() - gap)
            {
                ++layer;
                x = area.x + gap + layer * 30;
                y = area.y + gap + layer * 30;
                rowHeight = 0;
            }

            positions.push_back ({ x, y + titleBar });
            x += width + gap;
            rowHeight = std::max (rowHeight, height);
        }

        return positions;
    }

    /** The smallest area with all of these windows in it. Empty without any. */
    inline Rect boundsOf (const std::vector<Rect>& windows)
    {
        if (windows.empty())
            return {};

        int left = windows.front().x, top = windows.front().y;
        int right = windows.front().right(), bottom = windows.front().bottom();

        for (const auto& w : windows)
        {
            left = std::min (left, w.x);
            top = std::min (top, w.y);
            right = std::max (right, w.right());
            bottom = std::max (bottom, w.bottom());
        }

        return { left, top, right - left, bottom - top };
    }

    /** The area a backdrop behind these windows covers: all of them, with a margin around, kept to
        the display's usable area. Empty without any windows. Frames include title bars. */
    inline Rect backdropArea (const std::vector<Rect>& windows, const Rect& usable, int margin)
    {
        if (windows.empty())
            return {};

        const auto all = boundsOf (windows);
        const int left   = std::max (usable.x, all.x - margin);
        const int top    = std::max (usable.y, all.y - margin);
        const int right  = std::min (usable.right(), all.right() + margin);
        const int bottom = std::min (usable.bottom(), all.bottom() + margin);

        return right > left && bottom > top ? Rect { left, top, right - left, bottom - top } : Rect {};
    }

    /** A backdrop's area without the part of its margin that would go over an area reserved for
        other windows, so the two meet at its edge. As it is if its own windows are in that area. */
    inline Rect trimBackdrop (const Rect& backdrop, const std::vector<Rect>& windows, const Rect& reserved)
    {
        const auto all = boundsOf (windows);

        if (backdrop.overlapArea (reserved) == 0 || all.overlapArea (reserved) > 0)
            return backdrop;

        int left = backdrop.x, top = backdrop.y, right = backdrop.right(), bottom = backdrop.bottom();

        if (all.x >= reserved.right())        left   = std::max (left, reserved.right());
        else if (all.right() <= reserved.x)   right  = std::min (right, reserved.x);
        else if (all.y >= reserved.bottom())  top    = std::max (top, reserved.bottom());
        else                                  bottom = std::min (bottom, reserved.y);

        return { left, top, right - left, bottom - top };
    }

    /** The largest part of a display's usable area beside, above or below an area reserved for other
        windows that has room for a window of this size, its title bar included. All of the usable
        area if nothing's reserved there, or no part has the room. */
    inline Rect freeArea (const Rect& usable, const Rect& reserved, int width, int height)
    {
        if (usable.overlapArea (reserved) == 0)
            return usable;

        const Rect parts[] { { usable.x, usable.y, reserved.x - usable.x, usable.h },
                             { reserved.right(), usable.y, usable.right() - reserved.right(), usable.h },
                             { usable.x, usable.y, usable.w, reserved.y - usable.y },
                             { usable.x, reserved.bottom(), usable.w, usable.bottom() - reserved.bottom() } };
        const Rect* best = nullptr;

        for (const auto& p : parts)
            if (p.w >= std::max (1, width) && p.h >= std::max (1, height) && (best == nullptr || p.w * p.h > best->w * best->h))
                best = &p;

        return best != nullptr ? *best : usable;
    }

    /** Where a window with content of the given size, and a title bar this high (0 if hidden), should reopen. */
    inline Result place (const Saved& saved, int width, int height, const std::vector<Display>& displays,
                         int titleBar = titleBarHeight)
    {
        Result result;

        if (! saved.displayId.empty())
        {
            if (const auto* display = findDisplay (displays, saved.displayId))
            {
                result.outcome = Outcome::onSavedDisplay;
                result.x = display->frame.x + saved.offsetX;
                result.y = display->frame.y + saved.offsetY;

                // The display may be at a lower resolution than it was. Moved only as far as its
                // title bar needs to be reachable, so a window placed a little off an edge, e.g. in
                // a layout filling the screen, stays where it was put
                if (! isTitleBarReachable (displays, result.x, result.y, width, titleBar))
                    bringTitleBarOn (*display, width, height, result.x, result.y, titleBar);

                return result;
            }

            if (const auto* main = findMainDisplay (displays))
            {
                result.outcome = Outcome::displaced;
                result.x = main->frame.x + saved.offsetX;
                result.y = main->frame.y + saved.offsetY;

                // Wholly on it, as it may have been anywhere on a larger display
                keepOn (*main, width, height, result.x, result.y, titleBar);

                return result;
            }
        }

        if (saved.hasAbsolute && isTitleBarReachable (displays, saved.x, saved.y, width, titleBar))
        {
            result.outcome = Outcome::absolute;
            result.x = saved.x;
            result.y = saved.y;
        }

        return result;
    }
}
}
