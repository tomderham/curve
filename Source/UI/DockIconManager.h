/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>

namespace DockIconManager
{
    /** Shows or hides Curve's Dock icon (and Cmd-Tab entry) by switching the app's
        activation policy. Curve is LSUIElement, so it starts without one.

        While the Dock icon is shown, the menu bar icon's menu can close straight
        away when clicked from another app; see TrayIconController::showTrayMenuWhenActive.
    */
    void setShowInDock (bool showInDock, std::function<void()> onceDone = nullptr);

    /** When Curve has a Dock icon: never (menu bar only); while a window's open, the editor or a
        plug-in's, so they can be found with the Dock and Cmd-Tab, and Curve has its own menu bar
        while it's in front; or always. */
    enum class Mode { never = 0, whileWindowsOpen, always };

    /** As set in Preferences. Defaults to while a window's open; before there was a choice,
        Show in Dock on was always. */
    Mode getMode();
    void setMode (Mode);

    /** Told as the editor opens and closes, for whileWindowsOpen. onceDone runs when Curve is ready
        for the editor to be shown: at once, or once a Dock icon's been added, which can move the focus
        and would leave a window shown meanwhile behind other apps'. While changes are held (see
        setChangesDeferred), at once, and the icon follows once they're not. */
    void setEditorOpen (bool isOpen, std::function<void()> onceDone = nullptr);

    /** Told by each graph (the preset's, the master's) whether any of its plug-in windows are open, shown or
        hidden, for whileWindowsOpen: any open in either. The icon follows a moment later, so switching presets,
        which closes windows and opens others, leaves it. */
    void setPluginWindowsOpen (const void* graph, bool areOpen);

    /** While set, e.g. while the menu bar panel's open, the icon isn't added or taken away, as that
        can move the focus; it is once it's cleared, if it should have been. Changes are also held while
        the Mac or its displays sleep, the screensaver runs or the screen's locked, and for a moment after. */
    void setChangesDeferred (bool shouldDefer);

    /** Applies the current setting from user preferences. */
    void applyCurrentSetting();

    /** Calls onReopen when the user clicks the Dock icon while Curve is running.
        JUCE's app delegate doesn't handle this, so it's done via the
        kAEReopenApplication Apple Event.
    */
    void setReopenCallback (std::function<void()> onReopen);

    /** What the Dock icon's menu offers, asked each time it's opened, above macOS's own items. */
    struct MenuItem
    {
        juce::String title;
        std::function<void()> action;
    };

    void setMenuItems (std::function<std::vector<MenuItem>()> getItems);
}
