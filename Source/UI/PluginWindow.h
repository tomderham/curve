/*
  ==============================================================================

   This file is part of the JUCE framework.
   Copyright (c) Raw Material Software Limited

   JUCE is an open source framework subject to commercial or open source
   licensing.

   By downloading, installing, or using the JUCE framework, or combining the
   JUCE framework with any other source code, object code, content or any other
   copyrightable work, you agree to the terms of the JUCE End User Licence
   Agreement, and all incorporated terms including the JUCE Privacy Policy and
   the JUCE Website Terms of Service, as applicable, which will bind you. If you
   do not agree to the terms of these agreements, we will not license the JUCE
   framework to you, and you must discontinue the installation or download
   process and cease use of the JUCE framework.

   JUCE End User Licence Agreement: https://juce.com/legal/juce-8-licence/
   JUCE Privacy Policy: https://juce.com/juce-privacy-policy
   JUCE Website Terms of Service: https://juce.com/juce-website-terms-of-service/

   Or:

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   THE JUCE FRAMEWORK IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================

    Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the 
   AGPLv3 license terms as described above.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

#pragma once

#include "../Plugins/IOConfigurationWindow.h"
#include "../Plugins/ARAPlugin.h"
#include "WindowArrangement.h"
#include "WindowLock.h"
#include "ZoomableEditor.h"
#include "CompactPluginView.h"
#include "BandEqGraphView.h"
#include "../AudioConstants.h"

class PluginGraph;

ApplicationProperties& getAppProperties();

/**
    A window that shows a log of parameter change messages sent by the plugin.
*/
class PluginDebugWindow final : public AudioProcessorEditor,
                                public AudioProcessorParameter::Listener,
                                public ListBoxModel,
                                public AsyncUpdater
{
public:
    PluginDebugWindow (AudioProcessor& proc)
        : AudioProcessorEditor (proc), audioProc (proc)
    {
        setSize (500, 200);
        addAndMakeVisible (list);

        for (auto* p : audioProc.getParameters())
            p->addListener (this);

        log.add ("Parameter debug log started");
    }

    ~PluginDebugWindow() override
    {
        for (auto* p : audioProc.getParameters())
            p->removeListener (this);
    }

    void parameterValueChanged (int parameterIndex, float newValue) override
    {
        auto* param = audioProc.getParameters()[parameterIndex];
        auto value = param->getCurrentValueAsText().quoted() + " (" + String (newValue, 4) + ")";

        appendToLog ("parameter change", *param, value);
    }

    void parameterGestureChanged (int parameterIndex, bool gestureIsStarting) override
    {
        auto* param = audioProc.getParameters()[parameterIndex];
        appendToLog ("gesture", *param, gestureIsStarting ? "start" : "end");
    }

private:
    void appendToLog (StringRef action, AudioProcessorParameter& param, StringRef value)
    {
        String entry (action + " " + param.getName (30).quoted() + " [" + String (param.getParameterIndex()) + "]: " + value);

        {
            ScopedLock lock (pendingLogLock);
            pendingLogEntries.add (entry);
        }

        triggerAsyncUpdate();
    }

    void resized() override
    {
        list.setBounds (getLocalBounds());
    }

    int getNumRows() override
    {
        return log.size();
    }

    void paintListBoxItem (int rowNumber, Graphics& g, int width, int height, bool) override
    {
        g.setColour (getLookAndFeel().findColour (TextEditor::textColourId));

        if (isPositiveAndBelow (rowNumber, log.size()))
            g.drawText (log[rowNumber], Rectangle<int> { 0, 0, width, height }, Justification::left, true);
    }

    void handleAsyncUpdate() override
    {
        if (log.size() > logSizeTrimThreshold)
            log.removeRange (0, log.size() - maxLogSize);

        {
            ScopedLock lock (pendingLogLock);
            log.addArray (pendingLogEntries);
            pendingLogEntries.clear();
        }

        list.updateContent();
        list.scrollToEnsureRowIsOnscreen (log.size() - 1);
    }

    constexpr static const int maxLogSize = 300;
    constexpr static const int logSizeTrimThreshold = 400;

    ListBox list { "Log", this };

    StringArray log;
    StringArray pendingLogEntries;
    CriticalSection pendingLogLock;

    AudioProcessor& audioProc;
};

//==============================================================================
/**
    A desktop window containing a plugin's GUI.
*/
class PluginWindow final : public DocumentWindow,
                           public LockableWindow,
                           private Timer
{
public:
    enum class Type
    {
        normal = 0,
        generic,
        programs,
        audioIO,
        debug,
        araHost,
        numTypes
    };

    /** Of the display with this usable area, the part reserved for windows of another graph, which
        new windows open beside and dropped ones line up with; empty if none is. */
    using GetReservedArea = std::function<Curve::WindowPlacement::Rect (const Curve::WindowPlacement::Rect&)>;

    /** The lock is its graph's (see PluginGraph::setPluginWindowPositionsLocked()). */
    PluginWindow (AudioProcessorGraph::Node* n, Type t, OwnedArray<PluginWindow>& windowList, KeyListener* keyListener,
                  const bool& graphsLock, GetReservedArea reservedArea)
        : DocumentWindow (n->getProcessor()->getName(),
                          LookAndFeel::getDefaultLookAndFeel().findColour (ResizableWindow::backgroundColourId),
                          DocumentWindow::minimiseButton | DocumentWindow::closeButton),
          activeWindowList (windowList),
          node (n), type (t), windowsLocked (graphsLock), getReservedArea (std::move (reservedArea))
    {
        // As Curve's other windows. A title bar JUCE draws, over the plug-in's own view, could be
        // left partly drawn when a plug-in sized itself as its window opened
        setUsingNativeTitleBar (true);

        setSize (400, 300);
        givenName = getName();

        // A plug-in with a compact view opens in it (see switchView())
        hasTwoViews = type == Type::normal && hasCompactView (*node);
        showingCompact = hasTwoViews;
        controlsWhenShown = node->properties[getCompactControlsProp (type)].toString();
        programsWhenShown = node->properties[getCompactProgramsProp (type)].toString();

        // Before the window's sized to fit the editor, which allows for it
        if (isLockable() && ! showingCompact)
            crop = readCrop();

        if (auto* ui = makeEditor())
        {
            // Against the size it'll be: a resizable editor's saved size is the cropped window's,
            // and it opens at its default size, which may be smaller than the crop allows
            const auto savedWidth  = (int) node->properties.getWithDefault (getWidthProp(), 0);
            const auto savedHeight = (int) node->properties.getWithDefault (getHeightProp(), 0);

            clampCrop (ui->isResizable() && savedWidth > 0 && savedHeight > 0
                         ? Rectangle<int> (savedWidth + crop.getLeftAndRight(), savedHeight + crop.getTopAndBottom())
                         : ui->getLocalBounds());
            setContentOwned (ui, true);
            editorIsResizable = ui->isResizable();
            connectEditorName();

            // With two views, resizable whichever it shows, as JUCE makes the window again to change
            // that (see isPinned())
            setResizable (editorIsResizable || hasTwoViews, false);
        }
        else
        {
            crop = {};
        }

        setConstrainer (&constrainer);

        // A plug-in that can be resized reopens at the size it was
        if (getContentComponent() != nullptr && editorIsResizable)
        {
            const auto savedWidth  = (int) node->properties.getWithDefault (getWidthProp(), 0);
            const auto savedHeight = (int) node->properties.getWithDefault (getHeightProp(), 0);

            if (savedWidth > 0 && savedHeight > 0)
                setBoundsConstrained (getBounds().withSize (savedWidth, savedHeight));
        }

        applyPin();

        placeAsSaved();

        node->properties.set (getOpenProp (type), true);

        // Locked before it's shown: shown with a title bar it was placed without, near the top of
        // a display macOS would move it down to fit the title bar, and that place was remembered
        if (isLocked())
            applyLock();

        setVisible (true);

        // A cropped plug-in's own view is placed partly outside the window
        WindowArrangement::setClipsContent (*this);

        if (isShownOnAllSpaces())
            WindowArrangement::setOnAllSpaces (*this, true);

        isPlacing = false;
        lastBounds = getBounds();

        // The size it opens at, unless a zoomed one, is where zooming back returns to. Not written to
        // the node, which would make the preset's windows differ from its layout as they open
        if (isResizable())
            rememberZoomReturnSize (false);

        // Where it opened, if nothing was saved, or where a preset saved before displays were
        // remembered has it. A displaced one keeps the display it was saved on
        if (! isDisplaced)
            rememberBounds();

        addKeyListener (keyListener);
        addMouseListener (&useListener, true);
    }

    ~PluginWindow() override
    {
        removeMouseListener (&useListener);
        WindowArrangement::detachFromBackdrop (*this);

        if (node != nullptr)
            node->properties.set (getOpenProp (type), false);
        clearContentComponent();
    }

    void moved() override
    {
        // Moved, not resized: a crop being edited is of the plug-in where it now is
        if (getWidth() == lastBounds.getWidth() && getHeight() == lastBounds.getHeight())
            lastBounds = getBounds();

        if (onBoundsChanged != nullptr)
            onBoundsChanged();

        if (node == nullptr || isPlacing || isSnapping)
            return;

        // A move without a mouse button down isn't a drag. If the window's display has gone, it's
        // macOS moving it onto another, which mustn't replace the display it was saved on
        if (! WindowArrangement::isMouseButtonDown())
        {
            if (isDisplaced)
                return;

            const auto savedDisplay = node->properties[getDisplayProp (type)].toString().toStdString();

            if (! savedDisplay.empty()
                && Curve::WindowPlacement::findDisplay (WindowArrangement::getDisplays(), savedDisplay) == nullptr)
            {
                isDisplaced = true;
                return;
            }

            // macOS moving it out of the way of a screen's change, e.g. the Dock moving onto this
            // display: not where it was put, so put back where it was
            if (Time::getMillisecondCounter() - lastScreenChangeMs < screenChangeMs)
            {
                stopTimer();
                MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
                {
                    if (safeThis != nullptr)
                        safeThis->returnToSavedPlace();
                });
                return;
            }

            // Otherwise, e.g. moved by a window manager app, remembered once it's settled, unless a
            // screen change turns out to have caused it (see screenParametersChanged())
            startTimer (screenChangeMs);
            return;
        }

        // Locked, it can't be dragged: it's the backdrop being resized, which puts it back
        if (isLocked())
            return;

        stopTimer();
        isDisplaced = false;
        rememberBounds();

        // Dragged, or resized from its left or top edge: lined up with the others once it's
        // dropped (see dropped()). Before the move, if it's resized, as that changed its size
        watchForDrop (getWidth() == lastBounds.getWidth() && getHeight() == lastBounds.getHeight() ? getBounds() : lastBounds);
    }

    /** macOS's screens changed, e.g. the Dock moved onto one, a display's resolution changed, or
        one was connected: windows macOS moves meanwhile, to fit, aren't remembered there, and are
        put back where they were, as are those it's already moved. */
    static void screenParametersChanged()   { lastScreenChangeMs = Time::getMillisecondCounter(); }

    /** Puts the window back where it was saved, on its display, if that's connected and it isn't
        there already, e.g. after macOS moved it to make room for the Dock. Its size is kept. */
    void returnToSavedPlace()
    {
        stopTimer();

        if (node == nullptr || isDisplaced)
            return;

        const auto result = Curve::WindowPlacement::place (getSaved(), getWidth(), getHeight(), WindowArrangement::getDisplays(),
                                                           hasTitleBar() ? titleBarHeight : 0);

        if (result.outcome == Curve::WindowPlacement::Outcome::onSavedDisplay && getPosition() != Point<int> (result.x, result.y))
        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            setTopLeftPosition (result.x, result.y);
        }
    }

    // JUCE's windows take the keys as they're shown (TopLevelWindow::visibilityChanged()), which
    // closed the menu bar panel when a window opened from it, and took them from the graph editor
    // as a preset's windows opened. A plug-in window comes to the front, and takes the keys only
    // when none of Curve's other windows has them; one opened from its node is given them anyway
    void visibilityChanged() override
    {
        if (isShowing())
            WindowArrangement::bringToFront ({ this });
    }

    void resized() override
    {
        // Editing the crop, the plug-in stays where it is, and the window's edges are where it's cut
        // off: an edge dragged in crops more of it, dragged out less
        if (editingCrop && ! isFitting && ! isPlacing
            && (getWidth() != lastBounds.getWidth() || getHeight() != lastBounds.getHeight()))
        {
            const auto editor = crop.addedTo (getInnerBounds (lastBounds));
            const auto inner = getInnerBounds (getBounds());

            crop = { jmax (0, inner.getY() - editor.getY()), jmax (0, inner.getX() - editor.getX()),
                     jmax (0, editor.getBottom() - inner.getBottom()), jmax (0, editor.getRight() - inner.getRight()) };
            saveCrop();
        }

        // Resized by its edges, or by the plug-in's own corner: lined up once the mouse is up
        if (node != nullptr && ! isPlacing && ! isFitting && ! isSnapping && WindowArrangement::isMouseButtonDown())
            watchForDrop (lastBounds);

        lastBounds = getBounds();

        DocumentWindow::resized();

        if (onBoundsChanged != nullptr)
            onBoundsChanged();

        // Not while it's zoomed from a view with fewer controls, which is for now: it reopens as it was
        if (node != nullptr && ! isPlacing && isResizable() && ! isZoomedFromView())
        {
            node->properties.set (getWidthProp(), getWidth());
            node->properties.set (getHeightProp(), getHeight());

            // Dragged to this size: where zooming back returns to
            if (! isFitting && ! isSnapping && WindowArrangement::isMouseButtonDown())
                rememberZoomReturnSize (true);
        }
    }

    // Clicked, or brought to the front otherwise: now in front of the others
    void broughtToFront() override
    {
        if (node != nullptr && ! isPlacing)
            node->properties.set (getStackProp (type), nextStackValue());

        if (onBroughtToFront != nullptr)
            onBroughtToFront();
    }

    /** Called when it's brought in front, e.g. clicked, which takes the backdrop behind it along */
    std::function<void()> onBroughtToFront;

    /** Moves a window that was put on the main display because its own was away back to its own,
        if that's connected again. */
    void returnToSavedDisplay()
    {
        if (! isDisplaced || node == nullptr)
            return;

        const auto result = Curve::WindowPlacement::place (getSaved(), getWidth(), getHeight(), WindowArrangement::getDisplays(),
                                                           hasTitleBar() ? titleBarHeight : 0);

        if (result.outcome == Curve::WindowPlacement::Outcome::onSavedDisplay)
        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            setTopLeftPosition (result.x, result.y);
            isDisplaced = false;
        }
    }

    /** Moves the window's content to here, as a drag to it would, so it's remembered there. */
    void moveContentTo (int x, int y)
    {
        isDisplaced = false;

        {
            // Curve's own move, not a drag or macOS's, which it remembers itself below
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            setTopLeftPosition (x, y);
        }

        rememberBounds();
    }

    bool hasTitleBar() const    { return ! (isLocked() && areTitleBarsHiddenWhenLocked()); }

    /** Its title bar's height as macOS draws it, which differs between versions of macOS; the
        standard one while it has none. */
    int getTitleBarHeightNow() const
    {
        if (auto* peer = getPeer())
            if (const auto frame = peer->getFrameSizeIfPresent(); frame && frame->getTop() > 0)
                return frame->getTop();

        return titleBarHeight;
    }

    /** A plug-in's own window, or its generic one: what's laid out for a scene, and locked with it.
        Its other windows, e.g. Configure I/O, are tools, opened for a moment, so they're neither
        locked in place nor without a title bar. */
    bool isLockable() const     { return isLaidOut (type); }

    /** Whether it's locked in place, so a layout can't be knocked out of place on stage. */
    bool isLocked() const override  { return isLockable() && windowsLocked && ! isLeftFree(); }

    /** Opened for the first time while the others were locked, so it's free to be put in place, until
        the windows are next locked (see PluginGraph::setPluginWindowPositionsLocked()). Kept with the
        node, so it still is if it's closed and opened again, but not saved. */
    bool isLeftFree() const         { return node != nullptr && node->properties[getLeftFreeProp (type)]; }

    static Identifier getLeftFreeProp (Type type)   { return "leftFreeOfLock_" + getTypeName (type); }

    /** Whether a window of this type has a place to open at: it's been open before, or a layout has one. */
    static bool hasPlace (const NamedValueSet& properties, Type type)
    {
        return properties.contains (getLastXProp (type)) || properties.contains (getDisplayProp (type));
    }

    /** The window types a preset's window layout has: a plug-in's own window and its generic one. */
    static bool isLaidOut (Type t)  { return t == Type::normal || t == Type::generic; }

    /** Moves an open window to where its node's properties now have it, e.g. as a restored window
        layout has it. False, leaving it as it is, if they give it another crop or size, which it's
        opened again for. */
    bool moveToSavedPlace()
    {
        if (node == nullptr || (isLockable() && (showingCompact ? BorderSize<int>() : readCrop()) != crop))
            return false;

        // Another view, or other controls in the compact view, which it's opened again for. Switched
        // to its full view, it's opened again too: a window with two opens in its compact one
        if (hasTwoViews != (type == Type::normal && hasCompactView (*node))
            || (hasTwoViews && ! showingCompact)
            || (showingCompact && (node->properties[getCompactControlsProp (type)].toString() != controlsWhenShown
                                   || node->properties[getCompactProgramsProp (type)].toString() != programsWhenShown)))
            return false;

        // Set to show something else, or zoomed to show everything for now
        if (auto* editor = getEditorWithViews())
            if (editor->isShowingAll() || editor->getView() != getSavedView())
                return false;

        if (editorIsResizable)
        {
            const auto savedWidth  = (int) node->properties.getWithDefault (getWidthProp(), 0);
            const auto savedHeight = (int) node->properties.getWithDefault (getHeightProp(), 0);

            if (savedWidth > 0 && savedHeight > 0 && (savedWidth != getWidth() || savedHeight != getHeight()))
                return false;
        }

        if (auto* graphView = dynamic_cast<Curve::BandEqGraphView*> (getContentComponent()))
            graphView->setSpectrum (getSavedSpectrum());

        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            placeAsSaved();
        }

        lastBounds = getBounds();

        // A displaced one keeps the display it was saved on, as when it opens
        if (! isDisplaced)
            rememberBounds();

        return true;
    }

    //==============================================================================
    /** A crop shows only part of the plug-in's window, e.g. to leave out a preset browser on stage.
        Nothing about the plug-in changes: its view is the size it always is, placed so the part
        that's kept is in the window, which cuts off the rest. Saved with the preset, as the
        window's place is, so each scene can have its own. A plug-in that can be resized still is,
        and keeps the same amount cropped from each side.

        While the crop is edited, the window can be resized from any edge, whether the plug-in can
        be resized or not, and the plug-in stays where it is: dragging an edge in crops it there. */
    bool isCropped() const          { return ! crop.isEmpty(); }
    bool isEditingCrop() const      { return editingCrop; }

    void setEditingCrop (bool shouldEdit)
    {
        // Not the compact view, which is Curve's own
        if (! isLockable() || getContentComponent() == nullptr || shouldEdit == editingCrop || (shouldEdit && showingCompact))
            return;

        editingCrop = shouldEdit;
        WindowArrangement::setResizableByEdges (*this, editingCrop || editorIsResizable || isPinned());
        WindowArrangement::setContentSizeFixed (*this, isPinned() && ! editingCrop);

        if (editingCrop)
            uncroppedName = getName();

        setName (editingCrop ? uncroppedName + croppingSuffix() : uncroppedName);
    }

    /** Names the window, as its node is named, keeping the cropping hint while it's cropped. One
        of Curve's own effects that isn't renamed says which of its models it is, e.g. its circuit. */
    void setBaseName (const String& name)
    {
        givenName = name;
        updateName();
    }

    /** As setBaseName() last named it, or its effect's model now. */
    void updateName()
    {
        auto name = givenName;

        if (node != nullptr && node->properties["customNodeName"].toString().isEmpty())
            if (auto* own = dynamic_cast<Curve::ScalingEditor*> (getContentComponent()); own != nullptr && own->getShortName().isNotEmpty())
                name = own->getShortName();

        if (editingCrop)
            uncroppedName = name;

        if (auto* own = dynamic_cast<Curve::ScalingEditor*> (getContentComponent()))
            own->setShownName (name);

        if (const auto title = editingCrop ? name + croppingSuffix() : name; getName() != title)
        {
            setName (title);

            // A locked one's name, which Curve draws
            keepTitleBarAsLocked();
        }
    }

    /** Shows the whole plug-in again, where it is on the screen. */
    void removeCrop()
    {
        // The compact view shows none: only the plug-in's own view will be whole
        if (showingCompact && node != nullptr)
        {
            clearCropProps (node->properties, type);
            return;
        }

        if (! isCropped())
            return;

        const auto editor = crop.addedTo (getInnerBounds (getBounds()));
        crop = {};
        saveCrop();

        {
            const ScopedValueSetter<bool> fitting (isFitting, true);
            setBounds (DocumentWindow::getContentComponentBorder().addedTo (editor));
        }

        // Where the whole plug-in is now, at once, as moves that aren't drags are remembered later
        stopTimer();
        rememberBounds();
    }

    /** Sets the node's properties to this window's crop, place and size, e.g. after a scene's
        replaced them: an open window stays as it is, so the scene, saved, has it that way. */
    void rememberArrangement()
    {
        if (node == nullptr)
            return;

        if (isLockable())
            saveCrop();

        rememberBounds();
        saveView();
        saveSpectrum();

        if (isResizable())
        {
            const auto size = isZoomedFromView() ? boundsBeforeZoom : getBounds();
            node->properties.set (getWidthProp(), size.getWidth());
            node->properties.set (getHeightProp(), size.getHeight());
        }
    }

    /** As a node's properties have its crop, e.g. one that's never had its window open. */
    static bool hasCrop (const NamedValueSet& properties, Type type)
    {
        for (const auto& prop : getCropProps (type))
            if ((int) properties[prop] > 0)
                return true;

        return false;
    }

    /** For a window that isn't open: the whole plug-in where it was on the screen, as removing it
        from an open window leaves it, so it doesn't reopen squeezed into the cropped size. */
    static void removeCrop (NamedValueSet& properties, Type type)
    {
        const auto props = getCropProps (type);
        const auto get = [&] (int i) { return jmax (0, (int) properties[Identifier (props[i])]); };
        const auto left = get (0), top = get (1), right = get (2), bottom = get (3);

        const auto adjust = [&] (const String& prop, int by)
        {
            if (properties.contains (prop))
                properties.set (prop, (int) properties[Identifier (prop)] + by);
        };

        adjust (getLastWidthProp (type), left + right);
        adjust (getLastHeightProp (type), top + bottom);
        adjust (getLastXProp (type), -left);
        adjust (getLastYProp (type), -top);
        adjust (getDisplayXProp (type), -left);
        adjust (getDisplayYProp (type), -top);

        clearCropProps (properties, type);
    }

    static void clearCropProps (NamedValueSet& properties, Type type)
    {
        for (const auto& prop : getCropProps (type))
            properties.remove (prop);
    }

    // Cropped, the editor is placed partly outside the window: a negative border on the sides cropped
    BorderSize<int> getContentComponentBorder() const override
    {
        const auto border = DocumentWindow::getContentComponentBorder();
        return { border.getTop() - crop.getTop(), border.getLeft() - crop.getLeft(),
                 border.getBottom() - crop.getBottom(), border.getRight() - crop.getRight() };
    }

    /** How far forward the window was last brought, to order a preset's windows as they were. */
    int getStackPosition() const
    {
        return node != nullptr ? (int) node->properties[getStackProp (type)] : 0;
    }

    void closeButtonPressed() override
    {
        // Not locked, e.g. from Command-W, as there's no button to close it by then
        if (isLocked())
            return;

        // Before this is deleted with the window
        const auto notify = onClosed;
        activeWindowList.removeObject (this);

        if (notify != nullptr)
            notify();
    }

    /** Called after the window's own close button closes it, e.g. for the menu bar panel to follow */
    std::function<void()> onClosed;

    /** Called when the crop stops being edited from the window itself, e.g. with Esc */
    std::function<void()> onCropEditingFinished;

    // Esc or Return finishes editing a crop, when the window has the keys rather than the plug-in
    bool keyPressed (const KeyPress& key) override
    {
        if (editingCrop && (key == KeyPress::escapeKey || key == KeyPress::returnKey))
        {
            setEditingCrop (false);

            if (onCropEditingFinished != nullptr)
                onCropEditingFinished();

            return true;
        }

        return DocumentWindow::keyPressed (key);
    }

    /** Called when it moves, changes size, or is minimised or restored, e.g. for the backdrop behind it to follow */
    std::function<void()> onBoundsChanged;

    void minimisationStateChanged (bool isNowMinimised) override
    {
        DocumentWindow::minimisationStateChanged (isNowMinimised);

        if (onBoundsChanged != nullptr)
            onBoundsChanged();
    }

    /** Zooming (the green title-bar button) takes one of Curve's own plug-ins to the size that shows
        all its controls, and back to the size it was given (see rememberZoomReturnSize()), which is
        kept with the node so it's there when the window's opened again. Others, and a cropped
        window, zoom as JUCE does.

        Only a question: macOS asks it whenever it checks whether the window's zoomed, many times
        over as it animates a zoom, so it changes nothing and gives the same answer for a size. */
    std::optional<Rectangle<int>> getZoomTarget() override
    {
        // Switching views decides its own size (see zoomRequested()). macOS needs only somewhere
        // other than where the window is, which it would take as zoomed already
        if (hasTwoViews || zoomsFromView())
            return getBounds().withSize (getWidth() + 1, getHeight() + 1);

        const auto full = getZoomedSize();

        if (! full.has_value())
            return {};

        Rectangle<int> target;

        if (getWidth() == full->x && getHeight() == full->y)
        {
            // Zoomed: back to the size it was, if there's one to go back to
            const auto saved = Point<int> ((int) node->properties[getZoomWidthProp (type)], (int) node->properties[getZoomHeightProp (type)]);
            const auto [width, height] = zoomReturnSize.has_value() ? std::pair (zoomReturnSize->x, zoomReturnSize->y)
                                                                    : std::pair (saved.x, saved.y);

            if (width <= 0 || height <= 0 || (width == full->x && height == full->y))
                return getBounds();

            target = getBounds().withSize (width, height);
        }
        else
        {
            target = getBounds().withSize (full->x, full->y);
        }

        return keptOnDisplay (target);
    }

    /** Moved to be on the display the window's on, below the menu bar. */
    Rectangle<int> keptOnDisplay (Rectangle<int> target) const
    {
        if (const auto* display = Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
            return target.constrainedWithin (display->userBounds.toNearestInt().withTrimmedTop (hasTitleBar() ? titleBarHeight : 0));

        return target;
    }

    /** The window's size with its editor's controls all showing, for one of Curve's own plug-ins that
        isn't cropped; nothing for others. */
    std::optional<Point<int>> getZoomedSize() const
    {
        auto* editor = dynamic_cast<Curve::ZoomableEditor*> (getContentComponent());

        if (editor == nullptr || node == nullptr || isCropped() || editingCrop || hasTwoViews)
            return {};

        const auto size = editor->getZoomSize();
        const auto full = DocumentWindow::getContentComponentBorder().addedTo (Rectangle<int> (size.x, size.y));
        return Point<int> { full.getWidth(), full.getHeight() };
    }

    /** The size zooming back takes it to: the size it opened at, or was dragged to, unless that's
        the zoomed size itself. Not a size macOS gives it as it animates a zoom. With save, kept
        with the node too, for when the window's next opened zoomed. */
    void rememberZoomReturnSize (bool save)
    {
        if (zoomsFromView())
            return;

        if (const auto full = getZoomedSize(); full.has_value() && (getWidth() != full->x || getHeight() != full->y))
        {
            zoomReturnSize = Point<int> (getWidth(), getHeight());

            if (save)
            {
                node->properties.set (getZoomWidthProp (type), getWidth());
                node->properties.set (getZoomHeightProp (type), getHeight());
            }
        }
    }

    std::optional<Point<int>> zoomReturnSize;    // Since it opened

    //==============================================================================
    /** The window of one of Curve's own effects can be set to show only its live controls, or only its
        footswitch, at any size (see Curve::ScalingEditor::setView()). Saved with the window's size.
        Zooming one shows every control, and zooming it again returns it to how it was. */
    void setView (Curve::WindowView newView)
    {
        auto* editor = getEditorWithViews();

        if (editor == nullptr || node == nullptr)
            return;

        if (editingCrop)
        {
            setEditingCrop (false);

            if (onCropEditingFinished != nullptr)
                onCropEditingFinished();
        }

        newView = editor->getSupportedView (newView);

        // Back to how it was, if that's the view it was zoomed from
        if (isZoomedFromView() && newView == editor->getView())
        {
            toggleZoomFromView();
            return;
        }

        // It keeps its size if it's showing just that already, or the windows are locked in place. A
        // crop was of what it showed
        const bool keepsSize = isLocked() || (! isCropped() && editor->getShownView() == newView);
        const auto size = editor->getViewSize (newView);

        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            const ScopedValueSetter<bool> fitting (isFitting, true);

            if (isCropped())
            {
                crop = {};
                saveCrop();
                resized();
            }

            editor->setView (newView);

            if (! keepsSize)
                setBounds (keptOnDisplay (getBounds().withSize (size.x, size.y)));
        }

        lastBounds = getBounds();
        zoomReturnSize.reset();
        rememberArrangement();

        if (onArrangementChanged != nullptr)
            onArrangementChanged();
    }

    static String getViewProp (Type type)   { return "uiView_" + getTypeName (type); }

    // The spectrum Curve's view of Apple's Parametric EQ shows: absent for the default, the input
    static String getSpectrumProp (Type type)   { return "uiSpectrum_" + getTypeName (type); }

    //==============================================================================
    /** Called when a view's chosen from the window's own menu: the graph sets it, as one of them is
        a window made again (see PluginGraph::setWindowView()). */
    std::function<void (Curve::WindowView)> onViewChosen;

    //==============================================================================
    /** A hosted plug-in's window, or one of Curve's own effects', can have two views: Curve's compact one, of the parameters played
        live (see Curve::CompactPluginView), and the plug-in's own. The green title-bar button
        switches between them, as do the compact view's menu and its node's. It opens in the
        compact view, whichever it showed last: the plug-in's own is for a change now and then. */
    static bool canBeCompact (AudioProcessor& processor)
    {
        if (auto* own = dynamic_cast<Curve::HasWindowViews*> (&processor))
            return own->hasSwitchAndCustomViews();

        auto* plugin = dynamic_cast<AudioPluginInstance*> (&processor);
        return plugin != nullptr && plugin->getPluginDescription().pluginFormatName != Curve::AudioConstants::internalPluginFormat;
    }

    /** Whether a plug-in's window shows Curve's view until it's set not to: Apple's Parametric EQ,
        whose graph (see Curve::BandEqGraphView) is more use than Apple's own view. Presets saved
        before then have it too, as only a choice that isn't the plug-in's default is saved. */
    static bool isCompactByDefault (AudioProcessor& processor)
    {
        return AUNBandEQConverter::isAUNBandEQ (&processor);
    }

    /** Whether the node's set to have a compact view (Plug-in Window Shows in its menu). */
    static bool hasCompactView (const AudioProcessorGraph::Node& n)
    {
        if (n.getProcessor() == nullptr || ! canBeCompact (*n.getProcessor()))
            return false;

        const Identifier prop (getCompactProp (Type::normal));
        return n.properties.contains (prop) ? (bool) n.properties[prop] : isCompactByDefault (*n.getProcessor());
    }

    bool isShowingCompactView() const   { return showingCompact; }

    /** The node's bypass changed: its compact view's footswitch follows, as nothing's polled. */
    void nodeBypassChanged()
    {
        if (auto* view = dynamic_cast<Curve::CompactPluginView*> (getContentComponent()))
            view->bypassChanged();
    }

    /** Macos asks only once for each zoom (unlike getZoomTarget()): the views switch after it's
        returned, as switching deletes the editor that's showing. */
    bool zoomRequested() override
    {
        // Not from a double-click on a locked window's name
        if (isLocked())
            return true;

        if (zoomsFromView())
        {
            MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
            {
                if (safeThis != nullptr && safeThis->zoomsFromView())
                    safeThis->toggleZoomFromView();
            });

            return true;
        }

        if (! hasTwoViews)
            return false;

        MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
        {
            if (safeThis != nullptr)
                safeThis->switchView();
        });

        return true;
    }

    /** Shows the other view, where the window is. The plug-in's editor is deleted and made again,
        not hidden: some plug-ins don't survive their view being taken out of a window and put back,
        and all of them are used to being closed and opened. */
    void switchView()
    {
        if (! hasTwoViews || node == nullptr)
            return;

        if (editingCrop)
        {
            setEditingCrop (false);

            if (onCropEditingFinished != nullptr)
                onCropEditingFinished();
        }

        const auto topLeft = getPosition();

        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            const ScopedValueSetter<bool> fitting (isFitting, true);

            // The one showing goes first: a plug-in has one editor at a time
            clearContentComponent();
            showingCompact = ! showingCompact;
            crop = showingCompact ? BorderSize<int>() : readCrop();

            auto* ui = makeEditor();

            if (ui == nullptr)
            {
                // The plug-in made none: back to the compact view, which is always there
                showingCompact = true;
                crop = {};
                ui = makeEditor();
            }

            const auto savedWidth  = (int) node->properties.getWithDefault (getWidthProp(), 0);
            const auto savedHeight = (int) node->properties.getWithDefault (getHeightProp(), 0);

            // One of Curve's own effects shows every control, at the size it opens at, as zooming it does
            const auto* own = showingCompact ? nullptr : dynamic_cast<Curve::ScalingEditor*> (ui);
            const bool resizesToSaved = ui->isResizable() && savedWidth > 0 && savedHeight > 0 && (own == nullptr || ! own->hasViews());

            clampCrop (resizesToSaved ? Rectangle<int> (savedWidth + crop.getLeftAndRight(), savedHeight + crop.getTopAndBottom())
                                      : ui->getLocalBounds());
            setContentOwned (ui, true);
            editorIsResizable = ui->isResizable();
            connectEditorName();

            if (resizesToSaved)
                setBoundsConstrained (getBounds().withSize (savedWidth, savedHeight));

            setTopLeftPosition (topLeft);
        }

        applyPin();
        lastBounds = getBounds();

        if (onBoundsChanged != nullptr)
            onBoundsChanged();

        if (onViewSwitched != nullptr)
            onViewSwitched();
    }

    /** Called after the window switches views, e.g. for menus that depend on it. */
    std::function<void()> onViewSwitched;

    /** Called as the window's used: clicked, or the pointer comes back to it, e.g. from a menu or a
        file dialog, or another window's chosen. A setting may have been changed since the last. */
    std::function<void()> onUsed;

    /** Called when one of the plug-in's programs is chosen from Curve's own list of them. */
    std::function<void()> onProgramChosen;

    /** Called when its compact view's footswitch is pressed: the node's bypass, which the graph sets. */
    std::function<void (bool)> onSetBypassed;

    /** Called when an EQ file's dropped on the Parametric EQ's graph. */
    std::function<void (const File&)> onEqFileDropped;

    /** Called when its compact view's choice of controls changes, which is part of the window layout. */
    std::function<void()> onArrangementChanged;

    /** Whether plug-in windows show on every Space, rather than only the one each is on. Off by
        default: windows stay on the Space they're put on (see PluginGraph::openPresetPluginWindows()). */
    static bool isShownOnAllSpaces()
    {
        if (auto* settings = getAppProperties().getUserSettings())
            return settings->getBoolValue (onAllSpacesSetting, false);

        return false;
    }

    static void setShownOnAllSpaces (bool shouldBeOnAll)
    {
        if (auto* settings = getAppProperties().getUserSettings())
        {
            settings->setValue (onAllSpacesSetting, shouldBeOnAll);
            settings->saveIfNeeded();
        }
    }

    static constexpr const char* onAllSpacesSetting = "pluginWindowsOnAllSpaces";

    /** What a locked window's title bar shows: only the window's name, so a layout looks as it
        did while it was arranged, and each window says what it is; or nothing, only the plug-ins. */
    enum class LockedTitle { name = 0, nothing = 1 };

    static LockedTitle getLockedTitle()
    {
        if (auto* settings = getAppProperties().getUserSettings())
            return settings->getIntValue (lockedTitleSetting, 0) == (int) LockedTitle::nothing ? LockedTitle::nothing : LockedTitle::name;

        return LockedTitle::name;
    }

    static void setLockedTitle (LockedTitle title)
    {
        if (auto* settings = getAppProperties().getUserSettings())
        {
            settings->setValue (lockedTitleSetting, (int) title);
            settings->saveIfNeeded();
        }
    }

    static bool areTitleBarsHiddenWhenLocked()  { return getLockedTitle() == LockedTitle::nothing; }

    static constexpr const char* lockedTitleSetting = "pluginWindowLockedTitle";

    /** Whether locked windows have a backdrop behind them (see PluginGraph::updateBackdrop()) */
    static bool isBackdropShownWhenLocked()
    {
        if (auto* settings = getAppProperties().getUserSettings())
            return settings->getBoolValue (backdropSetting, true);

        return true;
    }

    static void setBackdropShownWhenLocked (bool shouldShow)
    {
        if (auto* settings = getAppProperties().getUserSettings())
        {
            settings->setValue (backdropSetting, shouldShow);
            settings->saveIfNeeded();
        }
    }

    static constexpr const char* backdropSetting = "pluginWindowBackdropWhenLocked";

    /** Locked, the window can't be dragged or resized from its edges, and its title bar shows only
        its name, or nothing, as that's set. A plug-in can still resize itself, e.g. from its own
        size menu. Called after the lock changes, or whether this window's left free of it. */
    void applyLock()
    {
        if (! isLockable())
            return;

        const bool shouldLock = isLocked();

        if (shouldLock)
            setEditingCrop (false);

        // Its own placing: the frame moves by the title bar's height, but the content doesn't
        const ScopedValueSetter<bool> placingNow (isPlacing, true);
        WindowArrangement::setMovable (*this, ! shouldLock);
        WindowArrangement::setResizableByEdges (*this, ! shouldLock && (editorIsResizable || editingCrop || isPinned()));
        WindowArrangement::setContentSizeFixed (*this, isPinned() && ! editingCrop);
        WindowArrangement::setTitleBar (*this, getTitleBarStyle (shouldLock));
        showNameInEditor();

        // AppKit can make the title bar's views again once the style's changed, e.g. of the key
        // window, which the one last dragged is: hidden again then, too
        if (shouldLock)
            MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
            {
                if (safeThis != nullptr)
                    safeThis->keepTitleBarAsLocked();
            });
    }

    // As above, as it becomes or stops being the key window
    void activeWindowStatusChanged() override
    {
        DocumentWindow::activeWindowStatusChanged();
        keepTitleBarAsLocked();

        if (onUsed != nullptr)
            onUsed();
    }

    void keepTitleBarAsLocked()
    {
        if (isLocked())
            WindowArrangement::setTitleBar (*this, getTitleBarStyle (true));
    }

    static WindowArrangement::TitleBar getTitleBarStyle (bool locked)
    {
        using TitleBar = WindowArrangement::TitleBar;
        return ! locked ? TitleBar::full : areTitleBarsHiddenWhenLocked() ? TitleBar::hidden : TitleBar::nameOnly;
    }

    /** Named, as its editor's model changes, and named in its editor if the title bar doesn't. */
    void connectEditorName()
    {
        if (auto* own = dynamic_cast<Curve::ScalingEditor*> (getContentComponent()))
            own->onNameChanged = [this] { updateName(); };

        showNameInEditor();
        updateName();
    }

    /** One of Curve's own effects names itself over its footswitch, when it shows only that, unless
        the title bar says what it is. */
    void showNameInEditor()
    {
        if (auto* own = dynamic_cast<Curve::ScalingEditor*> (getContentComponent()))
            own->setNamedByWindow (hasTitleBar());
    }

    /** The node properties, saved in presets as node attributes, that say how its window of this
        type was arranged. Each window type's own, so a node's generic editor has its own place. */
    static String getOpenProp        (Type type)    { return "uiopen_"     + getTypeName (type); }
    static String getLastXProp       (Type type)    { return "uiLastX_"    + getTypeName (type); }
    static String getLastYProp       (Type type)    { return "uiLastY_"    + getTypeName (type); }
    static String getLastWidthProp   (Type type)    { return "uiLastW_"    + getTypeName (type); }
    static String getLastHeightProp  (Type type)    { return "uiLastH_"    + getTypeName (type); }
    static String getDisplayProp     (Type type)    { return "uiDisplay_"  + getTypeName (type); }
    static String getDisplayXProp    (Type type)    { return "uiDisplayX_" + getTypeName (type); }
    static String getDisplayYProp    (Type type)    { return "uiDisplayY_" + getTypeName (type); }
    static String getStackProp       (Type type)    { return "uiStack_"    + getTypeName (type); }
    static String getOnTopProp       (Type type)    { return "uiOnTop_"    + getTypeName (type); }
    static String getZoomWidthProp   (Type type)    { return "uiZoomW_"    + getTypeName (type); }   // The size before it was zoomed
    static String getZoomHeightProp  (Type type)    { return "uiZoomH_"    + getTypeName (type); }

    // The compact view (see hasCompactView()): whether it has one, its size, and its controls
    static String getCompactProp         (Type type)    { return "uiCompact_"    + getTypeName (type); }
    static String getCompactWidthProp    (Type type)    { return "uiCompactW_"   + getTypeName (type); }
    static String getCompactHeightProp   (Type type)    { return "uiCompactH_"   + getTypeName (type); }
    static String getCompactControlsProp (Type type)    { return "uiCompactCtl_" + getTypeName (type); }
    static String getCompactProgramsProp (Type type)    { return "uiCompactPrg_" + getTypeName (type); }

    // How much of the plug-in is cropped from each side: left, top, right, bottom
    static StringArray getCropProps (Type type)
    {
        return { "uiCropL_" + getTypeName (type), "uiCropT_" + getTypeName (type),
                 "uiCropR_" + getTypeName (type), "uiCropB_" + getTypeName (type) };
    }

    /** Kept above other apps' windows, e.g. a score or a meter on a stage */
    bool isKeptOnTop() const        { return node != nullptr && (bool) node->properties[getOnTopProp (type)]; }

    static StringArray getArrangementProps (Type type)
    {
        StringArray props { getOpenProp (type), getLastXProp (type), getLastYProp (type),
                            getLastWidthProp (type), getLastHeightProp (type),
                            getDisplayProp (type), getDisplayXProp (type), getDisplayYProp (type),
                            getStackProp (type), getOnTopProp (type),
                            getZoomWidthProp (type), getZoomHeightProp (type),
                            getCompactProp (type), getCompactWidthProp (type), getCompactHeightProp (type),
                            getCompactControlsProp (type), getCompactProgramsProp (type),
                            getViewProp (type), getSpectrumProp (type) };
        props.addArray (getCropProps (type));
        return props;
    }

    /** Sets a node's window properties from its saved attributes, removing any it doesn't have
        if removeMissing, so a scene's windows are as that scene has them. */
    static void restoreArrangement (const XmlElement& xml, NamedValueSet& properties, Type type, bool removeMissing)
    {
        for (const auto& prop : getArrangementProps (type))
        {
            const Identifier id (prop);

            if (! xml.hasAttribute (prop))
            {
                if (removeMissing)
                    properties.remove (id);

                continue;
            }

            if (prop == getDisplayProp (type) || prop == getCompactControlsProp (type))
            {
                properties.set (id, xml.getStringAttribute (prop));
            }
            else
            {
                const auto value = xml.getIntAttribute (prop);
                properties.set (id, value);

                // Windows brought forward from now on go in front of those of the loaded preset
                if (prop == getStackProp (type))
                    stackCounter = jmax (stackCounter, value);
            }
        }
    }

    static void saveArrangement (const NamedValueSet& properties, XmlElement& xml, Type type)
    {
        for (const auto& prop : getArrangementProps (type))
            if (properties.contains (prop))
                xml.setAttribute (prop, properties[prop].toString());
    }

    OwnedArray<PluginWindow>& activeWindowList;
    const AudioProcessorGraph::Node::Ptr node;
    const Type type;
    const bool& windowsLocked;  // its graph's

    // The plug-in's own view, if it isn't JUCE's, keeps these to itself
    struct UseListener final : public MouseListener
    {
        explicit UseListener (PluginWindow& w) : window (w) {}
        void mouseEnter (const MouseEvent&) override   { used(); }
        void mouseExit (const MouseEvent&) override    { used(); }
        void mouseUp (const MouseEvent&) override      { used(); }
        void used()   { if (window.onUsed != nullptr) window.onUsed(); }
        PluginWindow& window;
    };
    UseListener useListener { *this };
    const GetReservedArea getReservedArea;

    BorderSize<int> getBorderThickness() const override
    {
        return DocumentWindow::getBorderThickness();
    }

    // A resize the plug-in's editor makes itself is taken as it is (see DecoratorConstrainer).
    // From JUCE's AudioPluginHost, upstream commit 5922150778
    // Cropped, the window follows the editor with the same amount cropped from each side, less if
    // the editor's now too small for that
    void childBoundsChanged (Component* child) override
    {
        std::optional<ScopedValueSetter<Rectangle<int>>> scope;
        const ScopedValueSetter<bool> fitting (isFitting, true);

        if (child == getContentComponent())
        {
            // Not as it's opened, e.g. a resizable editor added at its default size before it's
            // given its saved one, which would cut the crop down to fit the default
            if (isCropped() && ! isPlacing)
            {
                const auto before = crop;
                clampCrop (child->getLocalBounds());

                if (crop != before)
                    saveCrop();
            }

            scope.emplace (constrainer.pendingBoundsFromChild, child->getLocalBounds());
        }

        DocumentWindow::childBoundsChanged (child);

        // Held at the size the editor's given itself
        if (child == getContentComponent() && isPinned() && ! editingCrop)
            WindowArrangement::setContentSizeFixed (*this, true);
    }

private:
    class DecoratorConstrainer final : public BorderedComponentBoundsConstrainer
    {
    public:
        explicit DecoratorConstrainer (PluginWindow& windowIn)
            : window (windowIn) {}

        ComponentBoundsConstrainer* getWrappedConstrainer() const override
        {
            auto* editor = dynamic_cast<AudioProcessorEditor*> (window.getContentComponent());
            return editor != nullptr ? editor->getConstrainer() : nullptr;
        }

        // Passed on, so the editor's constrainer knows when the window's being dragged to a size
        // (JUCE's bordered constrainer doesn't): macOS doesn't tell it the mouse is down on the frame
        void resizeStart() override
        {
            if (auto* wrapped = getWrappedConstrainer())
                wrapped->resizeStart();
        }

        void resizeEnd() override
        {
            if (auto* wrapped = getWrappedConstrainer())
                wrapped->resizeEnd();
        }

        void checkBounds (Rectangle<int>& bounds,
                          const Rectangle<int>& previousBounds,
                          const Rectangle<int>& limits,
                          bool isStretchingTop,
                          bool isStretchingLeft,
                          bool isStretchingBottom,
                          bool isStretchingRight) override
        {
            // Responding to the editor resizing itself, the only valid size is the editor's: its
            // constrainer could otherwise hold the window at the old size, e.g. a fixed-size one
            if (! pendingBoundsFromChild.isEmpty())
            {
                bounds = getAdditionalBorder().addedTo (pendingBoundsFromChild).withPosition (previousBounds.getPosition());
                return;
            }

            // Editing a crop, from the smallest crop to as far as the plug-in goes on the side being
            // dragged. Only the size is taken: macOS keeps the opposite edge where it is, and doesn't
            // say which edge is dragged, so it's the one nearer the mouse
            if (window.editingCrop)
            {
                const auto frame = getNativeFrame().addedTo (window.DocumentWindow::getContentComponentBorder());
                const auto current = frame.subtractedFrom (previousBounds);
                const auto editor = window.crop.addedTo (current);
                const auto mouse = Desktop::getMousePosition();

                const bool left = std::abs (mouse.x - previousBounds.getX()) < std::abs (mouse.x - previousBounds.getRight());
                const bool top  = std::abs (mouse.y - previousBounds.getY()) < std::abs (mouse.y - previousBounds.getBottom());

                const auto maxWidth  = left ? current.getRight() - editor.getX()  : editor.getRight() - current.getX();
                const auto maxHeight = top  ? current.getBottom() - editor.getY() : editor.getBottom() - current.getY();

                const auto inner = frame.subtractedFrom (bounds);
                const auto width  = jlimit (jmin (minCropSize, maxWidth),  maxWidth,  inner.getWidth());
                const auto height = jlimit (jmin (minCropSize, maxHeight), maxHeight, inner.getHeight());

                bounds = bounds.withSize (width + frame.getLeftAndRight(), height + frame.getTopAndBottom());
                return;
            }

            // A fixed-size editor in a window that's resizable only for its green button
            if (window.isPinned())
            {
                bounds = bounds.withSize (previousBounds.getWidth(), previousBounds.getHeight());
                return;
            }

            BorderedComponentBoundsConstrainer::checkBounds (bounds, previousBounds, limits,
                                                             isStretchingTop, isStretchingLeft,
                                                             isStretchingBottom, isStretchingRight);

            // Cropped, the editor's smallest size less the crop could leave next to nothing showing
            if (window.isCropped())
            {
                const auto frame = getNativeFrame().addedTo (window.DocumentWindow::getContentComponentBorder());
                const auto inner = frame.subtractedFrom (bounds);

                if (inner.getWidth() < minCropSize || inner.getHeight() < minCropSize)
                    bounds = bounds.withSize (jmax (inner.getWidth(), minCropSize) + frame.getLeftAndRight(),
                                              jmax (inner.getHeight(), minCropSize) + frame.getTopAndBottom());
            }
        }

        BorderSize<int> getAdditionalBorder() const override
        {
            return getNativeFrame().addedTo (window.getContentComponentBorder());
        }

        Rectangle<int> pendingBoundsFromChild;

    private:
        PluginWindow& window;

        BorderSize<int> getNativeFrame() const
        {
            if (auto* peer = window.getPeer())
                if (const auto frameSize = peer->getFrameSizeIfPresent())
                    return *frameSize;

            return {};
        }
    };

    DecoratorConstrainer constrainer { *this };

    static Rectangle<int> getOpeningDisplayArea()
    {
        const auto& displays = Desktop::getInstance().getDisplays();
        const auto* display = displays.getDisplayForPoint (Desktop::getInstance().getMainMouseSource().getScreenPosition());

        if (display == nullptr)
            display = displays.getPrimaryDisplay();

        return display != nullptr ? display->userBounds.toNearestInt() : Rectangle<int> { 0, 0, 800, 600 };
    }

    //==============================================================================
    static constexpr int minCropSize = 60;

    BorderSize<int> crop;            // How much of the editor is cut off on each side
    bool editingCrop = false;
    bool editorIsResizable = false;
    bool hasTwoViews = false;        // Set to have a compact view as well as the plug-in's own
    bool showingCompact = false;
    String controlsWhenShown;        // The compact view's controls, as saved, as it last made them
    String programsWhenShown;        // And whether it shows the program selector, as saved

    /** With two views, the window's always resizable, as JUCE makes the window again to change that,
        and macOS disables the green button of a window that isn't. A fixed-size plug-in's own view
        is then held at its size. */
    bool isPinned() const   { return hasTwoViews && ! editorIsResizable; }

    void applyPin()
    {
        if (! hasTwoViews)
            return;

        WindowArrangement::setResizableByEdges (*this, ! isLocked() && (editorIsResizable || editingCrop || isPinned()));
        WindowArrangement::setContentSizeFixed (*this, isPinned() && ! editingCrop);
    }

    //==============================================================================
    // What one of Curve's own effects shows (see setView())
    Rectangle<int> boundsBeforeZoom, boundsWhenZoomed;    // Zoomed from a view with fewer controls

    Curve::ScalingEditor* getEditorWithViews() const
    {
        auto* editor = dynamic_cast<Curve::ScalingEditor*> (getContentComponent());
        return type == Type::normal && editor != nullptr && editor->hasViews() ? editor : nullptr;
    }

    Curve::WindowView getSavedView() const
    {
        if (auto* editor = getEditorWithViews())
            return editor->getSupportedView ((Curve::WindowView) (int) node->properties[getViewProp (type)]);

        return Curve::WindowView::all;
    }

    // Nothing, when it shows every control, so a preset that's never used the views is as it was
    Curve::BandEqGraphView::Spectrum getSavedSpectrum() const
    {
        using Spectrum = Curve::BandEqGraphView::Spectrum;
        const auto saved = (int) node->properties[getSpectrumProp (type)];
        return isPositiveAndNotGreaterThan (saved, (int) Spectrum::both) ? (Spectrum) saved : Spectrum::input;
    }

    void saveSpectrum()
    {
        auto* graphView = dynamic_cast<Curve::BandEqGraphView*> (getContentComponent());

        if (graphView == nullptr)
            return;

        if (graphView->getSpectrum() == Curve::BandEqGraphView::Spectrum::input)
            node->properties.remove (getSpectrumProp (type));
        else
            node->properties.set (getSpectrumProp (type), (int) graphView->getSpectrum());
    }

    void saveView()
    {
        auto* editor = getEditorWithViews();

        if (editor == nullptr)
            return;

        if (editor->getView() == Curve::WindowView::all)
            node->properties.remove (getViewProp (type));
        else
            node->properties.set (getViewProp (type), (int) editor->getView());
    }

    // As it opens, at the size that suits the view until it's given its saved one
    void applySavedView (AudioProcessorEditor& ui)
    {
        auto* editor = dynamic_cast<Curve::ScalingEditor*> (&ui);

        if (type != Type::normal || editor == nullptr || ! editor->hasViews())
            return;

        editor->onViewChosen = [this] (Curve::WindowView v)
        {
            if (onViewChosen != nullptr)
                onViewChosen (v);
        };
        editor->getChosenView = [this, editor] { return hasTwoViews ? Curve::WindowView::custom : editor->getView(); };

        // Zoomed from its custom controls, every control
        if (hasTwoViews)
            return;

        editor->setView ((Curve::WindowView) (int) node->properties[getViewProp (type)]);

        if (editor->getView() != Curve::WindowView::all)
        {
            const auto size = editor->getViewSize (editor->getView());
            editor->setSize (size.x, size.y);
        }
    }

    // Whether its green button shows every control for now, rather than zooming as it usually does
    bool zoomsFromView() const
    {
        auto* editor = getEditorWithViews();
        return editor != nullptr && node != nullptr && editor->getView() != Curve::WindowView::all && ! isCropped() && ! editingCrop;
    }

    bool isZoomedFromView() const
    {
        auto* editor = getEditorWithViews();
        return editor != nullptr && editor->isShowingAll();
    }

    void toggleZoomFromView()
    {
        auto* editor = getEditorWithViews();

        if (editor == nullptr)
            return;

        const bool shouldShowAll = ! editor->isShowingAll();

        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            const ScopedValueSetter<bool> fitting (isFitting, true);
            editor->setShowingAll (shouldShowAll);

            if (shouldShowAll)
            {
                boundsBeforeZoom = getBounds();
                const auto size = editor->getViewSize (Curve::WindowView::all);
                setBounds (keptOnDisplay (getBounds().withSize (size.x, size.y)));
                boundsWhenZoomed = getBounds();
            }
            else
            {
                // Where it was, unless it's been dragged since
                const auto topLeft = getPosition() == boundsWhenZoomed.getPosition() ? boundsBeforeZoom.getPosition() : getPosition();
                setBounds (boundsBeforeZoom.withPosition (topLeft));
            }
        }

        lastBounds = getBounds();
    }

    // The saved size of the view it's showing
    String getWidthProp() const     { return showingCompact ? getCompactWidthProp (type)  : getLastWidthProp (type); }
    String getHeightProp() const    { return showingCompact ? getCompactHeightProp (type) : getLastHeightProp (type); }

    AudioProcessorEditor* makeEditor()
    {
        if (! showingCompact)
        {
            auto* ui = createProcessorEditor (*node->getProcessor(), type);

            if (ui != nullptr)
                applySavedView (*ui);

            return ui;
        }

        // Apple's Parametric EQ: Curve's graph of it, not a row of its controls
        if (AUNBandEQConverter::isAUNBandEQ (node->getProcessor()))
        {
            auto* graphView = new Curve::BandEqGraphView (*node->getProcessor(), node);

            // Its spectrum, as last chosen for this EQ, kept with the window's other settings
            graphView->setSpectrum (getSavedSpectrum());
            graphView->onSpectrumChosen = [this]
            {
                saveSpectrum();

                if (onArrangementChanged != nullptr)
                    onArrangementChanged();
            };

            graphView->onFileDropped = [this] (const File& file)
            {
                if (onEqFileDropped != nullptr)
                    onEqFileDropped (file);
            };

            // From the view's own menu: after it's returned, as switching deletes the view
            graphView->showPluginWindow = [this]
            {
                MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
                {
                    if (safeThis != nullptr)
                        safeThis->switchView();
                });
            };

            return graphView;
        }

        Curve::CompactPluginView::Host host;
        host.isBypassed = [this] { return node != nullptr && node->isBypassed(); };
        host.setBypassed = [this] (bool shouldBypass)
        {
            if (onSetBypassed != nullptr)
                onSetBypassed (shouldBypass);
        };
        host.programChosen = [this]
        {
            if (onProgramChosen != nullptr)
                onProgramChosen();
        };
        host.getChosen = [this]() -> std::optional<String>
        {
            if (node != nullptr && node->properties.contains (getCompactControlsProp (type)))
                return node->properties[getCompactControlsProp (type)].toString();

            return {};
        };
        host.setChosen = [this] (const String& chosen)
        {
            if (node == nullptr)
                return;

            node->properties.set (getCompactControlsProp (type), chosen);
            controlsWhenShown = chosen;

            if (onArrangementChanged != nullptr)
                onArrangementChanged();
        };
        host.getProgramsShown = [this]() -> std::optional<bool>
        {
            if (node != nullptr && node->properties.contains (getCompactProgramsProp (type)))
                return (bool) node->properties[getCompactProgramsProp (type)];

            return {};
        };
        host.setProgramsShown = [this] (bool shouldShow)
        {
            if (node == nullptr)
                return;

            node->properties.set (getCompactProgramsProp (type), shouldShow ? 1 : 0);
            programsWhenShown = node->properties[getCompactProgramsProp (type)].toString();

            if (onArrangementChanged != nullptr)
                onArrangementChanged();
        };
        // From the view's own menu: after it's returned, as switching deletes the view
        host.showPluginWindow = [this]
        {
            MessageManager::callAsync ([safeThis = SafePointer<PluginWindow> (this)]
            {
                if (safeThis != nullptr)
                    safeThis->switchView();
            });
        };

        host.chooseView = [this] (Curve::WindowView v)
        {
            if (onViewChosen != nullptr)
                onViewChosen (v);
        };

        return new Curve::CompactPluginView (*node->getProcessor(), std::move (host));
    }
    bool isFitting = false;          // Resized to follow the editor, or to a crop, not by its edges
    Rectangle<int> lastBounds;       // Before a resize, to keep the plug-in where it was while cropping
    String uncroppedName;
    String givenName;   // From setBaseName(): its node's name

    static String croppingSuffix()  { return String::fromUTF8 (" \u2014 Cropping: drag the window\u2019s edges"); }

    // Where the editor's area would be without a crop
    Rectangle<int> getInnerBounds (Rectangle<int> windowBounds) const
    {
        return DocumentWindow::getContentComponentBorder().subtractedFrom (windowBounds);
    }

    // At least the smallest crop's showing, of an editor that's this size
    void clampCrop (Rectangle<int> editor)
    {
        const auto minWidth = jmin (minCropSize, editor.getWidth()), minHeight = jmin (minCropSize, editor.getHeight());
        crop.setLeft   (jlimit (0, editor.getWidth() - minWidth, crop.getLeft()));
        crop.setRight  (jlimit (0, editor.getWidth() - minWidth - crop.getLeft(), crop.getRight()));
        crop.setTop    (jlimit (0, editor.getHeight() - minHeight, crop.getTop()));
        crop.setBottom (jlimit (0, editor.getHeight() - minHeight - crop.getTop(), crop.getBottom()));
    }

    BorderSize<int> readCrop() const
    {
        const auto props = getCropProps (type);
        const auto get = [&] (int i) { return jmax (0, (int) node->properties[Identifier (props[i])]); };
        return { get (1), get (0), get (3), get (2) };
    }

    // None, when there's no crop, so a preset without one is as it was
    void saveCrop()
    {
        // The compact view has none of its own, and keeps the plug-in's
        if (node == nullptr || showingCompact)
            return;

        const auto props = getCropProps (type);

        // The window's own size and place are remembered as it changes
        if (! isCropped())
        {
            clearCropProps (node->properties, type);
            return;
        }

        node->properties.set (props[0], crop.getLeft());
        node->properties.set (props[1], crop.getTop());
        node->properties.set (props[2], crop.getRight());
        node->properties.set (props[3], crop.getBottom());
    }

    // Opening, and its own placing, isn't a move or resize to remember, nor is opening bringing
    // it to the front: PluginGraph::bringPluginWindowsToFront() orders a preset's windows together
    bool isPlacing = true;
    bool isDisplaced = false; // On the main display while the one it was saved on is away

    static inline int stackCounter = 0;

    //==============================================================================
    // Waits for the mouse to come up after a drag, as macOS moves the window itself while it's dragged
    struct DropWatcher final : public Timer
    {
        explicit DropWatcher (PluginWindow& w) : window (w) {}

        void timerCallback() override
        {
            if (WindowArrangement::isMouseButtonDown())
                return;

            stopTimer();
            window.dropped();
        }

        PluginWindow& window;
    };

    DropWatcher dropWatcher { *this };
    Rectangle<int> boundsWhenDragged;   // Before the drag or resize
    bool isSnapping = false;            // Lining it up once it's dropped: not a drag

    void watchForDrop (Rectangle<int> before)
    {
        if (dropWatcher.isTimerRunning())
            return;

        boundsWhenDragged = before;
        dropWatcher.startTimerHz (30);
    }

    // Dropped after a drag: lined up with the preset's other windows, or the display's edges, if
    // it's within a few points of lining up (see Curve::WindowPlacement::snap()). After a resize,
    // the edges it was resized by are, if the plug-in can be that size (see snapResizedEdges()).
    // With their title bars, as locked windows show their names in them, so a layout locks as it
    // was arranged; without, as locked windows show nothing there
    void dropped()
    {
        if (node == nullptr || isLocked())
            return;

        using Curve::WindowPlacement::Rect;
        const auto titleBar = hasTitleBar() ? titleBarHeight : 0;
        const int bar = getTitleBarHeightNow();
        const int above = areTitleBarsHiddenWhenLocked() ? 0 : bar;
        const Rect content { getX(), getY() - above, getWidth(), getHeight() + above };

        const bool wasResized = getWidth() != boundsWhenDragged.getWidth() || getHeight() != boundsWhenDragged.getHeight();

        // A crop's edited by its edges, and the plug-in stays put if the window's dragged
        if (editingCrop && ! wasResized)
            return;

        std::vector<Rect> others;

        for (auto* w : activeWindowList)
            if (w != this && w->isLockable() && w->isVisible() && ! w->isMinimised())
            {
                const int otherAbove = above > 0 ? w->getTitleBarHeightNow() : 0;
                others.push_back ({ w->getX(), w->getY() - otherAbove, w->getWidth(), w->getHeight() + otherAbove });
            }

        const auto displays = WindowArrangement::getDisplays();
        const auto* display = Curve::WindowPlacement::findDisplayFor (displays, { content.x, content.y + above - titleBar, content.w, content.h - above + titleBar });

        if (display == nullptr)
            return;

        if (const auto reserved = getReservedArea (display->usable); reserved.w > 0)
            others.push_back (reserved);

        if (wasResized)
        {
            snapResizedEdges (content, others, *display, above, bar);
            return;
        }

        const auto offset = Curve::WindowPlacement::snap (content, others, *display, bar - above);

        if (offset.x == 0 && offset.y == 0)
            return;

        {
            const ScopedValueSetter<bool> placingNow (isPlacing, true);
            setTopLeftPosition (getX() + offset.x, getY() + offset.y);
        }

        rememberBounds();
    }

    // Its edges that were resized lined up, as the plug-in allows: its constrainer may hold it to
    // some sizes, e.g. steps, or a fixed shape, and it's left as it was unless they line up exactly
    void snapResizedEdges (const Curve::WindowPlacement::Rect& content,
                           const std::vector<Curve::WindowPlacement::Rect>& others,
                           const Curve::WindowPlacement::Display& display, int above, int bar)
    {
        const auto before = boundsWhenDragged;
        const Curve::WindowPlacement::Edges edges { getX() != before.getX(), getY() != before.getY(),
                                                    getRight() != before.getRight(), getBottom() != before.getBottom() };

        const auto target = Curve::WindowPlacement::snapEdges (content, edges, others, display, bar - above);
        const Rectangle<int> wanted (target.x, target.y + above, target.w, target.h - above);
        const auto current = getBounds();

        if (wanted == current)
            return;

        // Only if the plug-in can be that size, or while cropping, the crop can be: tried first, so
        // the window and its crop aren't changed and changed back
        {
            BorderSize<int> frame;

            if (auto* peer = getPeer())
                if (const auto size = peer->getFrameSizeIfPresent())
                    frame = *size;

            auto tried = frame.addedTo (wanted);
            const auto* screen = Desktop::getInstance().getDisplays().getDisplayForRect (wanted);
            const auto limits = screen != nullptr ? screen->userBounds.toNearestInt() : Rectangle<int> (std::numeric_limits<int>::max(), std::numeric_limits<int>::max());

            constrainer.checkBounds (tried, frame.addedTo (current), limits, edges.top, edges.left, edges.bottom, edges.right);

            if (frame.subtractedFrom (tried) != wanted)
                return;
        }

        {
            const ScopedValueSetter<bool> snapping (isSnapping, true);
            constrainer.setBoundsForComponent (this, wanted, edges.top, edges.left, edges.bottom, edges.right);

            if (getBounds() != wanted && getBounds() != current)
                setBounds (current);
        }

        rememberBounds();
    }

    // A move macOS makes within this long of a screen change is taken as made for it
    static constexpr juce::uint32 screenChangeMs = 1500;
    static inline juce::uint32 lastScreenChangeMs = 0;

    // A move that wasn't a drag, settled: where it is now, as a window manager app put it
    void timerCallback() override
    {
        stopTimer();

        if (node != nullptr && ! isDisplaced && Time::getMillisecondCounter() - lastScreenChangeMs >= screenChangeMs)
            rememberBounds();
        else
            returnToSavedPlace();
    }
    static int nextStackValue()    { return ++stackCounter; }

    Curve::WindowPlacement::Saved getSaved() const
    {
        Curve::WindowPlacement::Saved saved;
        const auto& props = node->properties;

        saved.displayId = props[getDisplayProp (type)].toString().toStdString();
        saved.offsetX = (int) props[getDisplayXProp (type)];
        saved.offsetY = (int) props[getDisplayYProp (type)];
        saved.hasAbsolute = props.contains (getLastXProp (type)) && props.contains (getLastYProp (type));
        saved.x = (int) props[getLastXProp (type)];
        saved.y = (int) props[getLastYProp (type)];
        return saved;
    }

    // Where the window was saved: on the same display if it's connected, wherever that now is.
    // Positions are of the window's content, with the native title bar above
    void placeAsSaved()
    {
        using namespace Curve::WindowPlacement;

        const auto saved = getSaved();
        const auto result = place (saved, getWidth(), getHeight(), WindowArrangement::getDisplays(), hasTitleBar() ? titleBarHeight : 0);

        isDisplaced = result.outcome == Outcome::displaced;

        if (result.outcome != Outcome::unsaved)
        {
            setTopLeftPosition (result.x, result.y);
            return;
        }

        // New windows open on the display the mouse is on, which is normally where the graph
        // editor is: centred if an older preset's position is on no display now, else near the top left.
        // Beside an area reserved there, if there's room
        const auto displayArea = getOpeningDisplayArea();
        const Curve::WindowPlacement::Rect usable { displayArea.getX(), displayArea.getY(), displayArea.getWidth(), displayArea.getHeight() };
        const auto free = freeArea (usable, getReservedArea (usable), getWidth(), getHeight() + titleBarHeight);
        const Rectangle<int> openingArea (free.x, free.y, free.w, free.h);

        if (saved.hasAbsolute)
        {
            setTopLeftPosition (openingArea.getX() + jmax (0, (openingArea.getWidth() - getWidth()) / 2),
                                openingArea.getY() + jmax (titleBarHeight, (openingArea.getHeight() - getHeight()) / 2));
            return;
        }

        auto& random = Random::getSystemRandom();
        setTopLeftPosition (openingArea.getX() + random.nextInt (jmax (1, jmin (500, openingArea.getWidth() - getWidth()))),
                            openingArea.getY() + titleBarHeight
                                + random.nextInt (jmax (1, jmin (500, openingArea.getHeight() - getHeight() - titleBarHeight))));
    }

    // Both where it is on its display, to reopen there, and on the desktop, for older versions
    void rememberBounds()
    {
        auto& props = node->properties;
        props.set (getLastXProp (type), getX());
        props.set (getLastYProp (type), getY());

        const auto displays = WindowArrangement::getDisplays();

        if (const auto* display = Curve::WindowPlacement::findDisplayFor (displays, { getX(), getY(), getWidth(), getHeight() }))
        {
            props.set (getDisplayProp (type), String (display->id));
            props.set (getDisplayXProp (type), getX() - display->frame.x);
            props.set (getDisplayYProp (type), getY() - display->frame.y);
        }
    }

    static constexpr int titleBarHeight = Curve::WindowPlacement::titleBarHeight;

    float getDesktopScaleFactor() const override     { return 1.0f; }

    static AudioProcessorEditor* createProcessorEditor (AudioProcessor& processor,
                                                        PluginWindow::Type type)
    {
        if (type == PluginWindow::Type::normal)
        {
            if (processor.hasEditor())
                if (auto* ui = processor.createEditorAndMakeActive())
                    return ui;

            type = PluginWindow::Type::generic;
        }

        if (type == PluginWindow::Type::araHost)
        {
           #if JUCE_PLUGINHOST_ARA
            if (auto* araPluginInstanceWrapper = dynamic_cast<ARAPluginInstanceWrapper*> (&processor))
                if (auto* ui = araPluginInstanceWrapper->createARAHostEditor())
                    return ui;
           #endif
            return {};
        }

        if (type == PluginWindow::Type::generic)
        {
            auto* result = new GenericAudioProcessorEditor (processor);
            result->setResizeLimits (200, 300, 1'000, 10'000);
            return result;
        }

        if (type == PluginWindow::Type::programs)
            return new ProgramAudioProcessorEditor (processor);

        if (type == PluginWindow::Type::audioIO)
            return new IOConfigurationWindow (processor);

        if (type == PluginWindow::Type::debug)
            return new PluginDebugWindow (processor);

        jassertfalse;
        return {};
    }

    static String getTypeName (Type type)
    {
        switch (type)
        {
            case Type::normal:     return "Normal";
            case Type::generic:    return "Generic";
            case Type::programs:   return "Programs";
            case Type::audioIO:    return "IO";
            case Type::debug:      return "Debug";
            case Type::araHost:    return "ARAHost";
            case Type::numTypes:
            default:               return {};
        }
    }

    //==============================================================================
    struct ProgramAudioProcessorEditor final : public AudioProcessorEditor
    {
        explicit ProgramAudioProcessorEditor (AudioProcessor& p)
            : AudioProcessorEditor (p)
        {
            setOpaque (true);

            addAndMakeVisible (listBox);
            listBox.updateContent();

            const auto rowHeight = listBox.getRowHeight();

            setSize (400, jlimit (rowHeight, 400, p.getNumPrograms() * rowHeight));
        }

        void paint (Graphics& g) override
        {
            g.fillAll (Colours::grey);
        }

        void resized() override
        {
            listBox.setBounds (getLocalBounds());
        }

    private:
        class Model : public ListBoxModel
        {
        public:
            Model (Component& o, AudioProcessor& p)
                : owner (o), proc (p) {}

            int getNumRows() override
            {
                return proc.getNumPrograms();
            }

            void paintListBoxItem (int rowNumber,
                                   Graphics& g,
                                   int width,
                                   int height,
                                   bool rowIsSelected) override
            {
                const auto textColour = owner.findColour (ListBox::textColourId);

                if (rowIsSelected)
                {
                    const auto defaultColour = owner.findColour (ListBox::backgroundColourId);
                    const auto c = rowIsSelected ? defaultColour.interpolatedWith (textColour, 0.5f)
                                                 : defaultColour;

                    g.fillAll (c);
                }

                g.setColour (textColour);
                g.drawText (proc.getProgramName (rowNumber),
                            Rectangle<int> { width, height }.reduced (2),
                            Justification::left,
                            true);
            }

            void selectedRowsChanged (int row) override
            {
                if (0 <= row)
                {
                    proc.setCurrentProgram (row);

                    if (auto* window = owner.findParentComponentOfClass<PluginWindow>(); window != nullptr && window->onProgramChosen != nullptr)
                        window->onProgramChosen();
                }
            }

        private:
            Component& owner;
            AudioProcessor& proc;
        };

        Model model { *this, *getAudioProcessor() };
        ListBox listBox { "Programs", &model };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProgramAudioProcessorEditor)
    };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindow)
};
