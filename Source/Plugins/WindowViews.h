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
#include <vector>

namespace Curve
{

/** What an effect's window shows. The numbers are saved in presets. */
enum class WindowView
{
    all = 0,            // Every control while there's room, then the live ones, then the footswitch
    live = 1,           // The controls played live and the footswitch, at any size
    footswitch = 2      // Only the footswitch, at any size
};

inline juce::String getWindowViewName (WindowView view)
{
    switch (view)
    {
        case WindowView::live:        return "Live Controls";
        case WindowView::footswitch:  return "Footswitch Only";
        case WindowView::all:         break;
    }
    return "All Controls";
}

/** An effect whose window has a footswitch, so it can be set to show only that. On the effect
    rather than its editor, so its node's menu can offer the views while the window's closed. */
struct HasWindowViews
{
    virtual ~HasWindowViews() = default;

    virtual bool hasLiveView() const { return false; }

    std::vector<WindowView> getWindowViews() const
    {
        if (hasLiveView())
            return { WindowView::all, WindowView::live, WindowView::footswitch };

        return { WindowView::all, WindowView::footswitch };
    }

    /** The view, if its window has it, else every control, e.g. after the node's plug-in was replaced. */
    WindowView getSupportedView (int saved) const
    {
        for (const auto view : getWindowViews())
            if ((int) view == saved)
                return view;

        return WindowView::all;
    }
};

/** One whose editor has a reduced layout, of the controls played live (see ScalingEditor). */
struct HasLiveView : public HasWindowViews
{
    bool hasLiveView() const override { return true; }
};

}
