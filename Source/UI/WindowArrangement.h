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

#include "WindowPlacement.h"

/** The macOS side of arranging plug-in windows, which JUCE doesn't cover. */
namespace WindowArrangement
{
    /** The connected displays, with the stable IDs that WindowPlacement saves windows against. */
    std::vector<Curve::WindowPlacement::Display> getDisplays();

    /** Brings the windows to the front in this order, so the last ends up frontmost, even while
        Curve isn't the active app, without making it active. If Curve is active and none of its
        other windows has keyboard focus, the frontmost takes it. */
    void bringToFront (const juce::Array<juce::Component*>& backToFront);

    /** Brings those that are shown on this Space in front of the others given, in this order, with
        any backdrop they're in front of, without giving them the keys. Not over any other window of
        Curve's that's in front, e.g. the editor. */
    void bringInFrontOf (const juce::Array<juce::Component*>& backToFront, const juce::Array<juce::Component*>& others);

    /** Whether the window is on the Space being shown, or on every Space. */
    bool isOnActiveSpace (juce::Component&);

    /** Whether the window can be seen: shown, on this Space, not in the Dock, and not mostly behind
        other windows, of any app. */
    bool isInView (juce::Component&);

    /** Moves the window onto the Space being shown, so it isn't left on another while windows
        opened with it appear on this one, which is where macOS opens new windows. */
    void moveToActiveSpace (juce::Component&);

    /** From now on, a panel of Curve's that becomes the key window on a Space that isn't shown,
        e.g. an alert such as About Curve, or an Open or Save panel, comes to the one that is: with
        Curve assigned to a desktop in the Dock's Options, macOS puts its new windows on that
        desktop, where one opened from another seems to have gone. Call once. */
    void keepPanelsOnActiveSpace();

    /** Shows the window on every Space, or only on the one it's on. */
    void setOnAllSpaces (juce::Component&, bool shouldBeOnAll);

    /** The dot macOS shows in a window's close button while its document has unsaved changes. */
    void setDocumentEdited (juce::Component&, bool isEdited);

    /** Whether the window can be dragged by its title bar. It can still be moved from code. */
    void setMovable (juce::Component&, bool canMove);

    /** What a window's title bar shows: all of it; only the window's name, without its buttons,
        so it can't be closed, minimised or zoomed from it; or nothing, the content covering it. */
    enum class TitleBar { full, nameOnly, hidden };

    /** Sets what the window's title bar shows, keeping its content where it is. The name only, or
        nothing, is for a locked layout. Called again with the same, it hides any of the title
        bar's views AppKit has made again. */
    void setTitleBar (juce::Component&, TitleBar);

    /** Whether the window's edges can be dragged to resize it. Unlike JUCE's setResizable(), it
        doesn't make the window again, which takes a plug-in's view out of it and back (some
        plug-ins take that as being closed). */
    void setResizableByEdges (juce::Component&, bool canResize);

    /** Holds the window at its content's present size, or lets it go again: for a window that macOS
        must take as resizable so its green title-bar button works, e.g. one that switches views
        with it, but whose content is one size. Its edges then show no resize cursor. Call again
        after the content changes size. */
    void setContentSizeFixed (juce::Component&, bool shouldFix);

    /** Keeps what's in the window, plug-ins' own views included, inside it, so a view placed partly
        outside, e.g. a cropped plug-in's, is cut off at the window's edge rather than drawn past it. */
    void setClipsContent (juce::Component&);

    /** Detaches the window from a backdrop it's in front of, e.g. as it closes. */
    void detachFromBackdrop (juce::Component&);

    /** A rounded panel in the canvas colour behind a layout of plug-in windows, so their gaps show it
        rather than the desktop. The windows are its child windows, so they stay in front of it, with
        no other app's windows between, and keep to its Space. */
    class Backdrop final
    {
    public:
        Backdrop();
        ~Backdrop();

        /** Shows it over the area, in desktop coordinates, with these windows in front of it: those
            on the Space being shown, as its child windows keep to its Space. Windows only on another
            Space, e.g. moved there in Mission Control, are left there, and if none are on this one
            it isn't shown until theirs is (see onActiveSpaceChanged). */
        void show (const Curve::WindowPlacement::Rect& area, const juce::Array<juce::Component*>& windows,
                   juce::Colour, bool onAllSpaces);
        void hide();

        /** Called when another Space is shown, to show the backdrop there for windows on it. */
        std::function<void()> onActiveSpaceChanged;

        struct Impl;

    private:
        std::unique_ptr<Impl> impl;
        JUCE_DECLARE_NON_COPYABLE (Backdrop)
    };

    /** Whether a mouse button is down anywhere, e.g. dragging a window by its title bar, which
        macOS handles without telling the window's view. */
    bool isMouseButtonDown();
}
