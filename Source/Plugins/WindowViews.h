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
    footswitch = 2,     // Only the footswitch, at any size
    custom = 3          // The controls chosen for it (see CompactPluginView), which isn't the effect's own editor
};

inline juce::String getWindowViewName (WindowView view)
{
    switch (view)
    {
        case WindowView::live:        return "Live Controls";
        case WindowView::footswitch:  return "Footswitch Only";
        case WindowView::custom:      return "Custom Controls";
        case WindowView::all:         break;
    }
    return "Native UI";
}

/** An effect whose window can be set to show less, e.g. only its bypass switch. On the effect
    rather than its editor, so its node's menu can offer the views while the window's closed. */
struct HasWindowViews
{
    virtual ~HasWindowViews() = default;

    virtual bool hasLiveView() const { return false; }

    /** Whether it can show only its switch, or the controls chosen for it; not a tool whose live view
        is one button already, with no switch of its own beside it. */
    virtual bool hasSwitchAndCustomViews() const { return true; }

    /** Whether its switch is a footswitch; for a tool that isn't switched as you play, such as one
        for headphones, it's a power button. */
    virtual bool hasFootswitch() const { return true; }

    /** A view's name, for the menus. */
    juce::String getViewName (WindowView view) const
    {
        return view == WindowView::footswitch && ! hasFootswitch() ? juce::String ("Power Button Only") : getWindowViewName (view);
    }

    std::vector<WindowView> getWindowViews() const
    {
        if (! hasSwitchAndCustomViews())
            return { WindowView::all, WindowView::live };

        if (hasLiveView())
            return { WindowView::all, WindowView::live, WindowView::custom, WindowView::footswitch };

        return { WindowView::all, WindowView::custom, WindowView::footswitch };
    }

    /** The view, if its editor has it, else every control, e.g. after the node's plug-in was replaced. */
    WindowView getSupportedView (int saved) const
    {
        for (const auto view : getWindowViews())
            if ((int) view == saved && view != WindowView::custom)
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
