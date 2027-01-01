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
#include "../UI/CurveColours.h"
#include "../UI/ZoomableEditor.h"
#include "EffectPresetBar.h"
#include "Faceplate.h"
#include "WindowViews.h"

namespace Curve
{

//==============================================================================
/**
    An effect's own Bypass, drawn as a pedal's footswitch: a domed metal switch on a hex nut,
    with an LED above it lit in the effect's colour while the effect is on. Toggled on is
    bypassed, so it binds to a bypass parameter as a plain toggle button would.

    For a tool that isn't switched as you play, it can be a power button instead, as its node has.
*/
class BypassSwitch final : public juce::Button
{
public:
    BypassSwitch() : juce::Button ("Bypass")
    {
        setTooltip ("Turn the effect on or off");
        setClickingTogglesState (true);
    }

    void setLedColour (juce::Colour c)
    {
        if (c != led)
        {
            led = c;
            repaint();
        }
    }

    /** Draws it as a power button. */
    void setPowerButton()
    {
        powerButton = true;
        repaint();
    }

    /** Whether a power button has its state beside it, as in a title row, or below it. */
    void setCaptionBeside (bool shouldBeBeside)
    {
        if (std::exchange (captionBeside, shouldBeBeside) != shouldBeBeside)
            repaint();
    }

    /** For a switch that turns something on when toggled on, e.g. a tuner's mute: the LED lights
        while it's toggled on, and the captions say what each state is. */
    void setLitWhenToggled (bool shouldLight, const juce::String& litCaption, const juce::String& unlitCaption)
    {
        litWhenToggled = shouldLight;
        captionLit = litCaption;
        captionUnlit = unlitCaption;
        repaint();
    }

    /** For a momentary switch, e.g. a looper's, whose LED shows a state rather than whether it's on:
        it acts as it's pressed, never stays down, and its caption, which may change, stays as
        readable with the LED out. The LED lights while it's toggled on, set with setToggleState(). */
    void setMomentary (const juce::String& caption)
    {
        if (! momentary || caption != captionLit)
        {
            momentary = true;
            litWhenToggled = true;
            captionLit = captionUnlit = caption;
            setClickingTogglesState (false);
            setTriggeredOnMouseDown (true);
            repaint();
        }
    }

    /** Called for a right-click, which then doesn't press it. */
    std::function<void()> onMenu;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (isForMenu (e))
            onMenu();
        else
            juce::Button::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override    { if (! isForMenu (e)) juce::Button::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override      { if (! isForMenu (e)) juce::Button::mouseUp (e); }

    void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
    {
        const bool on = litWhenToggled ? getToggleState() : ! getToggleState();
        auto area = getLocalBounds().toFloat().reduced (2.0f);

        if (powerButton)
        {
            drawPowerButton (g, area, on, isHighlighted, isDown);
            return;
        }

        // The state below, where there's room for it, as large as the switch is, and close to it in a
        // tall space
        const bool showsCaption = area.getHeight() >= 60.0f;
        area = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 1.85f * area.getWidth()));
        const float captionHeight = showsCaption ? juce::jmax (11.0f, juce::jmin (area.getHeight() * 0.15f, area.getWidth() * 0.24f)) : 0.0f;
        const auto caption = area.removeFromBottom (captionHeight);

        // Room for the LED's glow, the LED, a gap, then the switch, centred in what's left
        const float unit = juce::jmin (area.getWidth(), area.getHeight() / 1.6f);
        const float ledSize = unit * 0.24f;
        auto column = area.withSizeKeepingCentre (unit, unit * 1.6f);
        column.removeFromTop (unit * 0.17f);
        const auto ledArea = column.removeFromTop (ledSize).withSizeKeepingCentre (ledSize, ledSize);
        column.removeFromTop (unit * 0.19f);
        const auto switchArea = column.withSizeKeepingCentre (unit, unit);

        drawLed (g, ledArea, on);
        drawSwitch (g, switchArea, isHighlighted, isDown);

        if (captionHeight > 0.0f)
        {
            g.setColour (on || momentary ? Colours::text : Colours::dimText);
            g.setFont (juce::FontOptions (captionHeight * 0.78f));
            g.drawFittedText (on ? captionLit : captionUnlit, caption.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
    }

private:
    bool isForMenu (const juce::MouseEvent& e) const { return onMenu != nullptr && e.mods.isPopupMenu(); }

    void drawPowerButton (juce::Graphics& g, juce::Rectangle<float> area, bool on, bool isHighlighted, bool isDown) const
    {
        auto caption = area;
        auto circle = area;
        float textHeight = 0.55f * area.getHeight();    // 11 in a title row at its own size
        if (! captionBeside)
        {
            const float size = juce::jmin (area.getWidth(), area.getHeight() / 1.3f) * 0.8f;
            textHeight = juce::jlimit (11.0f, 28.0f, size * 0.17f);
            auto column = area.withSizeKeepingCentre (area.getWidth(), size + 1.9f * textHeight);
            circle = column.removeFromTop (size).withSizeKeepingCentre (size, size);
            caption = column;
        }
        else
        {
            circle = caption.removeFromLeft (area.getHeight());
            caption.removeFromLeft (0.25f * area.getHeight());
        }

        g.setColour (Colours::control.brighter (isDown ? 0.3f : isHighlighted ? 0.18f : 0.0f));
        g.fillEllipse (circle);
        g.setColour (on ? led.withAlpha (0.7f) : Colours::edge);
        g.drawEllipse (circle, juce::jmax (1.0f, circle.getWidth() * 0.02f));

        const auto centre = circle.getCentre();
        const float radius = circle.getWidth() * 0.24f, gap = juce::MathConstants<float>::pi * 0.2f;
        juce::Path glyph;
        glyph.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, gap, juce::MathConstants<float>::twoPi - gap, true);
        glyph.startNewSubPath (centre.x, centre.y - radius * 1.1f);
        glyph.lineTo (centre.x, centre.y - radius * 0.1f);
        g.setColour (on ? led : Colours::dimText);
        g.strokePath (glyph, juce::PathStrokeType (circle.getWidth() * 0.08f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (on ? Colours::text : Colours::dimText);
        g.setFont (juce::FontOptions (textHeight));
        g.drawText (on ? captionLit : captionUnlit, caption, captionBeside ? juce::Justification::centredLeft : juce::Justification::centredBottom, false);
    }

    void drawLed (juce::Graphics& g, juce::Rectangle<float> r, bool lit) const
    {
        const auto centre = r.getCentre();

        if (lit)
        {
            const float glow = r.getWidth() * 1.2f;    // within the room paintButton() leaves
            juce::ColourGradient halo (led.withAlpha (0.55f), centre, led.withAlpha (0.0f), centre.translated (glow, 0.0f), true);
            g.setGradientFill (halo);
            g.fillEllipse (r.withSizeKeepingCentre (2.0f * glow, 2.0f * glow));

            juce::ColourGradient body (led.brighter (0.6f), centre.translated (-0.15f * r.getWidth(), -0.15f * r.getHeight()),
                                       led, r.getBottomRight(), true);
            g.setGradientFill (body);
        }
        else
        {
            g.setColour (juce::Colour (0xff17181b).interpolatedWith (led, 0.22f));
        }
        g.fillEllipse (r);

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawEllipse (r, juce::jmax (1.0f, r.getWidth() * 0.08f));

        // The lens's reflection
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.6f : 0.18f));
        g.fillEllipse (r.getX() + 0.24f * r.getWidth(), r.getY() + 0.18f * r.getHeight(), 0.26f * r.getWidth(), 0.2f * r.getHeight());
    }

    static void drawSwitch (juce::Graphics& g, juce::Rectangle<float> r, bool isHighlighted, bool isDown)
    {
        const auto centre = r.getCentre();
        const float radius = 0.5f * r.getWidth();

        // Shadow, then the hex nut
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (r.translated (0.0f, radius * 0.08f).reduced (radius * 0.04f));

        juce::Path nut;
        nut.addPolygon (centre, 6, radius * 0.98f, juce::MathConstants<float>::pi / 6.0f);
        juce::ColourGradient steel (juce::Colour (0xffa9abb2), r.getTopLeft(), juce::Colour (0xff45474d), r.getBottomRight(), false);
        g.setGradientFill (steel);
        g.fillPath (nut);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (nut, juce::PathStrokeType (juce::jmax (1.0f, radius * 0.04f)));

        // The cap: domed, pressed in a little while held
        const float press = isDown ? radius * 0.04f : 0.0f;
        const auto cap = r.withSizeKeepingCentre (r.getWidth() * 0.66f, r.getHeight() * 0.66f).translated (0.0f, press);
        auto light = juce::Colour (0xffe9eaee), dark = juce::Colour (0xff62646b);
        if (isDown)
        {
            light = light.darker (0.25f);
            dark = dark.darker (0.25f);
        }
        else if (isHighlighted)
        {
            light = light.brighter (0.1f);
            dark = dark.brighter (0.15f);
        }
        juce::ColourGradient dome (light, cap.getX() + cap.getWidth() * 0.3f, cap.getY() + cap.getHeight() * 0.25f,
                                   dark, cap.getRight(), cap.getBottom(), true);
        g.setGradientFill (dome);
        g.fillEllipse (cap);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawEllipse (cap, juce::jmax (1.0f, radius * 0.035f));

        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (cap.getX() + 0.22f * cap.getWidth(), cap.getY() + 0.14f * cap.getHeight(), 0.32f * cap.getWidth(), 0.2f * cap.getHeight());
    }

    juce::Colour led { Colours::accent };
    bool litWhenToggled = false, momentary = false, powerButton = false, captionBeside = false;
    juce::String captionLit { "On" }, captionUnlit { "Bypassed" };
};

//==============================================================================
/**
    The window of one of Curve's plug-ins whose controls keep their layout at any size. They're
    laid out at the base size, in `content`, which is scaled to fit the window and centred.

    A subclass may change its base size, e.g. for a mode with fewer controls, and offer a narrow
    layout at a second base size, both with setBaseSizes(): the window then uses whichever of the
    two lets the controls be larger, and lays them out again when that changes. layoutContent()
    asks isNarrow() which it's doing.

    It may also offer a reduced layout, with only the controls played live, e.g. a knob or two
    beside the bypass switch, again wide and optionally narrow: once the window is too small for
    the full layout to be usable, it uses the reduced one. layoutContent() asks isReduced(), and
    shows only those controls; layoutLiveControls() lays them out as most effects do, a row of
    knobs and the footswitches, at the sizes liveWideSize() and liveNarrowSize() give.

    With a bypass switch, too small for the controls to be usable, it shows only the switch,
    under the name set with setCompactName(), unless its window's title bar has that (see
    setNamedByWindow()). Without one, it can be made as small as the controls stay usable.

    Where it changes from one to the next is the same whatever the effect's set to: an effect whose
    sizes differ, e.g. by its model, says where with setSwitchingSizes(), for the largest of them.

    An effect that's a HasWindowViews can be set to show only its live controls or only its switch,
    at any size (see setView()), from a menu on its window, or its node's.

    One whose controls can use more room one way, e.g. a list or a long slider, says how much with
    setStretch(): its window can then be dragged longer or taller by its edges, and is laid out
    again to fill it.

    A subclass adds its controls to `content`, and lays them out in layoutContent(), in base
    coordinates. With a bypass switch, it says where the switch goes in getBypassArea() and binds
    `bypassSwitch` to its bypass parameter. It calls openAtBaseSize() at the end of its constructor.
*/
class ScalingEditor : public juce::AudioProcessorEditor,
                      public ZoomableEditor
{
public:
    /** none: no bypass switch. withSwitch: one the window shows alone when it's small.
        inTitleRow: a power button at the left of the title row, for a utility that's nearly always
        on, whose window shows every control at any size. */
    enum class Bypass { none, withSwitch, inTitleRow };

    ScalingEditor (juce::AudioProcessor& owner, int baseWidth, int baseHeight, Bypass bypass, bool offersViews = true)
        : AudioProcessorEditor (owner),
          wideSize (baseWidth, baseHeight),
          baseSize (baseWidth, baseHeight),
          hasBypassSwitch (bypass == Bypass::withSwitch),
          hasTitleRowSwitch (bypass == Bypass::inTitleRow),
          hasPresets (dynamic_cast<HasEffectPresets*> (&owner) != nullptr)
    {
        content.setSize (baseWidth, baseHeight);
        content.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (content);

        if (hasBypassSwitch || hasTitleRowSwitch)
            addAndMakeVisible (bypassSwitch);
        if (hasTitleRowSwitch)
            bypassSwitch.setPowerButton();

        viewsOwner = offersViews ? dynamic_cast<HasWindowViews*> (&owner) : nullptr;
        jassert (viewsOwner == nullptr || hasBypassSwitch || ! viewsOwner->hasSwitchAndCustomViews());

        if (viewsOwner != nullptr)
        {
            bypassSwitch.onMenu = [this] { showViewMenu(); };
            if (! viewsOwner->hasFootswitch())
                bypassSwitch.setPowerButton();
            content.addMouseListener (&labelClicks, true);
        }

        compactName = owner.getName();

        // Presets and help, either side of the title
        auto* withPresets = dynamic_cast<HasEffectPresets*> (&owner);
        topBar = std::make_unique<EffectPresetBar> (withPresets != nullptr ? &withPresets->getEffectPresets() : nullptr, owner.getName());
        content.addAndMakeVisible (*topBar);
    }

    ~ScalingEditor() override
    {
        content.removeMouseListener (&labelClicks);
        setConstrainer (nullptr);     // `limits`, which goes before the editor's base does
    }

    /** Whether the window can be set to show less (see HasWindowViews). */
    bool hasViews() const noexcept { return viewsOwner != nullptr; }

    /** From now on the window always shows every control, in the full layout, only larger or smaller:
        it has no views, and none of the layouts for narrow and small windows. For another host's
        window, which there's only one of. */
    void setAlwaysFull()
    {
        alwaysFull = true;
        viewsOwner = nullptr;
        bypassSwitch.onMenu = nullptr;
        content.removeMouseListener (&labelClicks);
        setBaseSizes (wideSize);
    }

    /** What the window's set to show. */
    WindowView getView() const noexcept { return view; }

    /** Sets what the window shows; the window keeps its size. */
    void setView (WindowView newView)
    {
        view = getSupportedView (newView);
        showingAll = false;
        resized();
    }

    /** Shows every control for now, e.g. while the window's zoomed, whatever it's set to show. */
    void setShowingAll (bool shouldShowAll)
    {
        showingAll = shouldShowAll;
        resized();
    }

    bool isShowingAll() const noexcept { return showingAll; }

    /** The view, if this window has it, else every control. */
    WindowView getSupportedView (WindowView v) const
    {
        return viewsOwner != nullptr ? viewsOwner->getSupportedView ((int) v) : WindowView::all;
    }

    /** What it shows at the size it is. */
    WindowView getShownView() const noexcept
    {
        return compact ? WindowView::footswitch : reduced ? WindowView::live : WindowView::all;
    }

    /** The size that suits a view. */
    juce::Point<int> getViewSize (WindowView v) const
    {
        switch (v)
        {
            case WindowView::live:        return reducedWideSize.isOrigin() ? wideSize : reducedWideSize;
            case WindowView::footswitch:  return { 130, 170 };
            case WindowView::custom:
            case WindowView::all:         break;
        }
        return wideSize;
    }

    /** Whether the window can be dragged out of its layout's shape (see setStretch()). */
    bool canStretch() const noexcept
    {
        return wideStretch.x > 1.0f || wideStretch.y > 1.0f || narrowStretch.x > 1.0f || narrowStretch.y > 1.0f;
    }

    /** Called when a view's chosen from the window's menu, for its window to set and save. Without
        it, e.g. in another host, the editor sets it and resizes itself, and has no custom one. */
    std::function<void (WindowView)> onViewChosen;

    /** The view its window's set to, for the menu, if that can be one this editor isn't showing. */
    std::function<WindowView()> getChosenView;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (viewsOwner != nullptr && e.mods.isPopupMenu())
            showViewMenu();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::canvas);

        if (! accent.isTransparent())
        {
            g.setColour (accent);
            g.fillRect (getLocalBounds().removeFromTop (3));
        }

        if (! nameArea.isEmpty())
        {
            g.setColour (Colours::text);
            g.setFont (juce::FontOptions ((float) nameArea.getHeight() * (compact ? 0.75f : 0.7f)).withStyle ("Bold"));
            g.drawFittedText (shownName.isNotEmpty() ? shownName : compactName, nameArea, juce::Justification::centred, 1, 0.8f);
        }

        g.setColour (Colours::edge);
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

    void resized() override
    {
        if (! isOpen)
            return;

        const auto scaleFor = [this] (juce::Point<int> size) { return juce::jmin ((float) getWidth() / (float) size.x, (float) getHeight() / (float) size.y); };
        const auto prefersNarrow = [&] (juce::Point<int> wide, juce::Point<int> narrowBase) { return ! narrowBase.isOrigin() && scaleFor (narrowBase) > scaleFor (wide); };

        const auto isUsable = [&] (juce::Point<int> wide, juce::Point<int> narrowBase)
        {
            return scaleFor (wide) >= smallestScale || (! narrowBase.isOrigin() && scaleFor (narrowBase) >= smallestScale);
        };

        // The full layout while it's usable, then the reduced one, if there is one; or the one it's set to
        const auto wanted = showingAll ? WindowView::all : view;
        const bool fullIsUsable = switchingSizes.has_value() ? isUsable (switchingSizes->full, {}) : isUsable (wideSize, narrowSize);
        const bool useReduced = ! reducedWideSize.isOrigin()
                                && (wanted == WindowView::live || (wanted == WindowView::all && ! fullIsUsable));
        bool useNarrow = useReduced ? prefersNarrow (reducedWideSize, reducedNarrowSize) : prefersNarrow (wideSize, narrowSize);
        auto layoutSize = useReduced ? (useNarrow ? reducedNarrowSize : reducedWideSize)
                                     : (useNarrow ? narrowSize : wideSize);

        // Scaled by its corner, a window that stretches keeps the layout it has, but for rounding to
        // whole pixels; otherwise it's laid out to fill the window, as far as it stretches
        const bool isStretchable = canStretch() && ! useReduced;
        const bool keepsLayout = isStretchable && ! reduced && ! layoutPending && limits.isScaling()
                                 && std::abs ((float) getWidth() / (float) baseSize.x - (float) getHeight() / (float) baseSize.y)
                                        * (float) juce::jmin (baseSize.x, baseSize.y) <= 2.0f;
        const float stretchedScale = scaleFor (layoutSize);

        if (keepsLayout)
        {
            useNarrow = narrow;
            layoutSize = baseSize;
        }
        else if (isStretchable)
        {
            const auto most = useNarrow ? narrowStretch : wideStretch;
            const auto filled = [stretchedScale] (int window, int base, float furthest)
            {
                return juce::jlimit (base, juce::roundToInt (furthest * (float) base), (int) std::floor ((float) window / stretchedScale + 0.001f));
            };
            layoutSize = { filled (getWidth(), layoutSize.x, most.x), filled (getHeight(), layoutSize.y, most.y) };
        }

        if (useNarrow != narrow || useReduced != reduced || layoutPending || layoutSize != baseSize)
        {
            narrow = useNarrow;
            reduced = useReduced;
            layoutPending = false;
            baseSize = layoutSize;
            content.setTransform ({});
            content.setSize (baseSize.x, baseSize.y);
            liveSpareTop = 0;
            liveBypassArea = {};
            if (! reduced)
                restoreKnobLooks();
            layoutContent();
            placeTopBar();
        }

        compact = canBeCompact() && wanted != WindowView::live;

        if (compact && wanted == WindowView::all)
            compact = ! (! useReduced ? fullIsUsable
                                      : switchingSizes.has_value() ? isUsable (switchingSizes->liveWide, switchingSizes->liveNarrow)
                                                                   : isUsable (reducedWideSize, reducedNarrowSize));
        content.setVisible (! compact);
        bypassSwitch.setCaptionBeside (! compact && ! reduced && getBypassArea() == getTitleRowBypassArea());

        if (compact)
        {
            // The switch alone, as large as fits, under the name if there's room for it
            auto area = getLocalBounds().reduced (6).withTrimmedTop (3);
            nameArea = ! namedByWindow && area.getHeight() >= 110 ? area.removeFromTop (juce::jmax (16, juce::jmin (area.getHeight() / 8, area.getWidth() / 5))) : juce::Rectangle<int>();
            bypassSwitch.setBounds (area);
        }
        else
        {
            // The live controls, or those chosen, under the name, unless the window's title bar has it
            auto area = getLocalBounds();
            nameArea = ! namedByWindow && (reduced || namedAboveControls)
                           ? area.removeFromTop (nameStripFor (area.getHeight())).withTrimmedTop (3).reduced (6, 0)
                           : juce::Rectangle<int>();

            // The name takes the room above the live controls first, so they shrink less for it
            if (reduced && liveSpareTop > 0 && ! nameArea.isEmpty())
            {
                const float scale = juce::jmin ((float) area.getWidth() / (float) baseSize.x, (float) area.getHeight() / (float) (baseSize.y - liveSpareTop));
                area = area.withTop (juce::jmax (0, area.getY() - (int) (scale * (float) liveSpareTop)));
            }

            const auto across = (float) area.getWidth() / (float) baseSize.x, down = (float) area.getHeight() / (float) baseSize.y;
            float fitted = juce::jmin (across, down);

            // In the layout's shape but for rounding to whole pixels: from the longer side alone, whose
            // steps are finer, so the controls move evenly as the window's dragged
            if (isStretchable && ! keepsLayout)
            {
                fitted = stretchedScale;    // the same as an edge is dragged, so the controls hold still
            }
            else if (keepsLayout || std::abs (across - down) * (float) juce::jmin (baseSize.x, baseSize.y) <= 1.0f)
            {
                fitted = baseSize.x >= baseSize.y ? across : down;
                area.setSize (juce::roundToInt (fitted * (float) baseSize.x), juce::roundToInt (fitted * (float) baseSize.y));
            }
            const auto transform = juce::AffineTransform::scale (fitted)
                                       .translated ((float) area.getX() + 0.5f * ((float) area.getWidth() - fitted * (float) baseSize.x),
                                                    (float) area.getY() + 0.5f * ((float) area.getHeight() - fitted * (float) baseSize.y));
            content.setTransform (transform);

            if (hasBypassSwitch || hasTitleRowSwitch)
                bypassSwitch.setBounds ((reduced && ! liveBypassArea.isEmpty() ? liveBypassArea : getBypassArea()).toFloat().transformedBy (transform).getSmallestIntegerContainer());
        }

        repaint();
    }

    /** The name set with setCompactName(), for the window's title. */
    const juce::String& getShortName() const noexcept { return compactName; }

    /** Called when the name set with setCompactName() changes. */
    std::function<void()> onNameChanged;

    /** Whether the window's title bar names the effect, which is otherwise named over the bypass
        switch when that's all that shows, and over the live controls, or those chosen. */
    void setNamedByWindow (bool isNamed)
    {
        if (std::exchange (namedByWindow, isNamed) != isNamed)
            resized();
    }

    /** The name to show for it, e.g. its node's, if that's been renamed; else the one set with
        setCompactName(). */
    void setShownName (const juce::String& name)
    {
        if (std::exchange (shownName, name) != name)
            repaint();
    }

    /** The full layout at its base size: the narrow one if the window's using it, else the wide. */
    juce::Point<int> getZoomSize() const override
    {
        return narrow && ! reduced ? narrowSize : wideSize;
    }

protected:
    /** Lays the controls out in `content`, at the base size: from openAtBaseSize(), and again
        whenever the window switches between the wide and narrow layouts. */
    virtual void layoutContent() = 0;

    /** Changes the base size, and offers a second layout for windows narrower than they are wide
        (none if narrowBase is (0, 0)), and a reduced layout for small windows, at its own wide and
        narrow sizes (none if reducedWide is (0, 0)). Once the window is open, lays the controls out
        again at the size that fits it best; the window keeps its size. */
    void setBaseSizes (juce::Point<int> wideBase, juce::Point<int> narrowBase = {},
                       juce::Point<int> reducedWide = {}, juce::Point<int> reducedNarrow = {})
    {
        if (alwaysFull)
            narrowBase = reducedWide = reducedNarrow = {};

        wideSize = wideBase;
        narrowSize = narrowBase;
        reducedWideSize = reducedWide;
        reducedNarrowSize = reducedWide.isOrigin() ? juce::Point<int>() : reducedNarrow;
        if (! isOpen)
        {
            baseSize = wideSize;
            content.setSize (baseSize.x, baseSize.y);
            return;
        }

        applyResizeLimits();
        layoutPending = true;
        resized();
    }

    /** Lets the window be dragged out of the full layout's shape by its edges, for controls that
        can use the room: how many times the base width and height the layout can be, for the wide
        one and the narrow. layoutContent() then lays out to `content`'s size, not the base size.
        With both layouts, the shapes they reach should meet, so there's one for every shape
        between them. Not for an editor named above its controls. Call before openAtBaseSize(). */
    void setStretch (juce::Point<float> wideMost, juce::Point<float> narrowMost = { 1.0f, 1.0f })
    {
        jassert (wideMost.x >= 1.0f && wideMost.y >= 1.0f && narrowMost.x >= 1.0f && narrowMost.y >= 1.0f);
        wideStretch = wideMost;
        narrowStretch = narrowMost;
    }

    /** For an effect whose sizes differ, e.g. by its model: the sizes by which the window changes
        from the full layout to the reduced one, and from that to the switch alone, so it changes at
        the same size whatever the effect's set to. Each is as large as any the effect gives
        setBaseSizes(), except that a window at the smallest full size must still show the full
        layout (see fullSwitchingSize()). Only a wide full size: a narrow full layout doesn't keep the window from
        changing. Call before openAtBaseSize(). */
    void setSwitchingSizes (juce::Point<int> full, juce::Point<int> liveWide = {}, juce::Point<int> liveNarrow = {})
    {
        switchingSizes = SwitchingSizes { full, liveWide, liveNarrow };
    }

    /** The full size for setSwitchingSizes(), of an effect whose largest layout is much larger than
        its smallest: no more than leaves the smallest one's window, at its own size, showing it. The
        largest can then be a little smaller than usual before the window changes. */
    static juce::Point<int> fullSwitchingSize (juce::Point<int> largestFull, juce::Point<int> smallestFull)
    {
        return { juce::jmin (largestFull.x, (int) ((float) smallestFull.x / smallestScale)),
                 juce::jmin (largestFull.y, (int) ((float) smallestFull.y / smallestScale)) };
    }

    /** Whether layoutContent() is laying out the narrow layout. */
    bool isNarrow() const noexcept { return narrow; }

    /** Whether layoutContent() is laying out the reduced layout. */
    bool isReduced() const noexcept { return reduced; }

    /** A knob played live, with its label. */
    struct LiveKnob
    {
        juce::Slider& slider;
        juce::Label& label;
    };

    /** A place in the row of live knobs: one, or several of which only one shows at a time, e.g.
        a time and its note value. An empty one keeps the place for something else, e.g. a switch,
        which goes in getLiveColumns() once the rest is laid out. */
    using LiveColumn = std::vector<LiveKnob>;

    /** The reduced layout's size, for setBaseSizes(): the knobs, then the footswitches, the bypass
        switch among them, in one row. Wider columns, for values that need them, go to
        layoutLiveControls() too. */
    static juce::Point<int> liveWideSize (int numKnobs, int numSwitches = 1, int knobWidth = liveKnobWidth)
    {
        return { 2 * liveMargin + numKnobs * knobWidth + liveGap + liveSwitchesWidth (numSwitches), 2 * liveMargin + liveSwitchHeight };
    }

    /** As liveWideSize(), with the footswitches below the knobs. */
    static juce::Point<int> liveNarrowSize (int numKnobs, int numSwitches = 1, int knobWidth = liveKnobWidth)
    {
        return { 2 * liveMargin + juce::jmax (numKnobs * knobWidth, liveSwitchesWidth (numSwitches)),
                 2 * liveMargin + liveKnobHeight + liveGap + liveSwitchHeight };
    }

    /** Lays out the reduced layout: these knobs, any footswitches of the effect's own, then the
        bypass switch. Every other control is given no size, rather than hidden, so the editor can
        go on showing and hiding its controls as its settings change. The full layout must place
        them all again.

        The knobs are drawn as a pedal's, whatever they are in the full layout, until it's back. */
    void layoutLiveControls (const std::vector<LiveColumn>& columns, const std::vector<juce::Component*>& footswitches = {},
                             int knobWidth = liveKnobWidth)
    {
        for (auto* child : content.getChildren())
            child->setBounds ({});

        const int numSwitches = (int) footswitches.size() + 1;
        const int knobsWidth = (int) columns.size() * knobWidth;
        int x = narrow ? (content.getWidth() - knobsWidth) / 2 : liveMargin;
        const int knobsTop = narrow ? liveMargin : liveMargin + (liveSwitchHeight - liveKnobHeight) / 2;
        liveKnobsArea = { x, knobsTop, knobsWidth, liveKnobHeight };
        liveSpareTop = knobsTop - 2;

        for (const auto& column : columns)
        {
            for (const auto& knob : column)
            {
                // A label's wider, for its border: its text can be as wide as the column
                knob.label.setBounds (x - 4, knobsTop, knobWidth + 8, 16);
                knob.slider.setBounds (x, knobsTop + 16, knobWidth, liveKnobHeight - 16);
                useLiveLook (knob.slider);
            }
            x += knobWidth;
        }

        x = narrow ? (content.getWidth() - liveSwitchesWidth (numSwitches)) / 2 : x + liveGap;
        const int switchesTop = narrow ? liveMargin + liveKnobHeight + liveGap : liveMargin;

        for (auto* footswitch : footswitches)
        {
            footswitch->setBounds (x, switchesTop, liveSwitchWidth, liveSwitchHeight);
            x += liveSwitchWidth + liveGap;
        }

        liveBypassArea = { x, switchesTop, liveSwitchWidth, liveSwitchHeight };
    }

    /** Where some of the live knobs' columns are, after layoutLiveControls(): a caption's 16 points at
        the top, then a knob's height. */
    juce::Rectangle<int> getLiveColumns (int first, int count) const
    {
        return liveKnobsArea.withX (liveKnobsArea.getX() + first * liveKnobWidth).withWidth (count * liveKnobWidth);
    }

    /** Whether the window has a title row along the top, for the presets and help either side of
        it. One whose controls fill the top says not, and has neither. */
    virtual bool hasTitleRow() const { return true; }

    /** In the title row, a power button's place: at the left or, for an effect with its presets there,
        at the right, before the help. In a narrow window, only the button, whose colour shows its
        state, without its caption: the title's centred beside it. */
    juce::Rectangle<int> getTitleRowBypassArea() const
    {
        return hasPresets ? juce::Rectangle<int> (baseSize.x - 100, 8, 64, 24) : juce::Rectangle<int> (8, 8, baseSize.x < 240 ? 24 : 80, 24);
    }

    /** Where the bypass switch goes, in `content`'s coordinates, if there is one. */
    virtual juce::Rectangle<int> getBypassArea() const { return hasTitleRowSwitch ? getTitleRowBypassArea() : juce::Rectangle<int>(); }

    /** Call at the end of the subclass's constructor, once its controls are set up. */
    void openAtBaseSize()
    {
        layoutContent();
        placeTopBar();
        isOpen = true;
        setResizable (true, false);

        // Not baseSize: setting the limits gives it their smallest size first, which changes the layout
        applyResizeLimits();
        setSize (wideSize.x, wideSize.y);
    }

    /** The colour of the strip along the top and of the bypass switch's LED. Without one, there's no strip. */
    void setAccent (juce::Colour c)
    {
        accent = c;
        bypassSwitch.setLedColour (c);
        repaint();
    }

    /** Named over its controls, as the live ones are, when the window's title bar doesn't name it:
        for a view of controls that, like them, doesn't say what it's of. */
    void nameAboveControls()
    {
        namedAboveControls = true;
    }

    /** The effect's name as it is now, short and saying which model it is, e.g. its circuit: over
        the bypass switch when that's all that shows, and in Curve, its window's title. */
    void setCompactName (const juce::String& name)
    {
        if (name == compactName)
            return;

        compactName = name;
        resized();

        if (onNameChanged != nullptr)
            onNameChanged();
    }

    /** What can be shown in the window, ticked as it's set. */
    void showViewMenu()
    {
        juce::PopupMenu menu;
        const auto chosen = getChosenView != nullptr ? getChosenView() : view;

        for (const auto v : viewsOwner->getWindowViews())
        {
            if (v == WindowView::custom && onViewChosen == nullptr)
                continue;

            menu.addItem (viewsOwner->getViewName (v), true, v == chosen, [this, v]
            {
                if (onViewChosen != nullptr)
                {
                    onViewChosen (v);
                    return;
                }

                const bool isShown = v == getShownView();
                setView (v);

                if (! isShown)
                {
                    const auto size = getViewSize (v);
                    setSize (size.x, size.y);
                }
            });
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    juce::Component content;
    BypassSwitch bypassSwitch;

private:
    /** A right-click on a label, which would otherwise take it from the window. The value under a
        knob is the knob's. */
    struct LabelClicks final : public juce::MouseListener
    {
        explicit LabelClicks (ScalingEditor& e) : editor (e) {}

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && dynamic_cast<juce::Label*> (e.originalComponent) != nullptr
                && e.originalComponent->getParentComponent() == &editor.content)
                editor.showViewMenu();
        }

        ScalingEditor& editor;
    };

    /** Set to show its live controls, it can't be dragged to a size they can't be read at. Any
        other change of size is left alone: if the effect then has more of them, they shrink to fit. */
    struct Limits final : public juce::ComponentBoundsConstrainer
    {
        explicit Limits (ScalingEditor& e) : editor (e) {}

        void resizeStart() override { resizing = true; dragStart.reset(); }
        void resizeEnd() override   { resizing = false; dragStart.reset(); }

        /** Whether it's being dragged by a corner. */
        bool isScaling() const noexcept { return dragStart.has_value() && following == Following::corner; }

        void checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous, const juce::Rectangle<int>& screen,
                          bool top, bool left, bool bottom, bool right) override
        {
            const auto asked = bounds;   // where the mouse asks for, before the limits
            juce::ComponentBoundsConstrainer::checkBounds (bounds, previous, screen, top, left, bottom, right);

            // Only while it's being dragged: by the window's edges (macOS doesn't tell JUCE that the
            // mouse is down there, but does say when the resize starts and ends) or by its corner
            if (! resizing && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
            {
                dragStart.reset();
                return;
            }

            if (keepFullLayoutShape (bounds, asked, previous, top, left, bottom, right))
                return;

            if (editor.view != WindowView::live || editor.showingAll)
                return;

            if (hugLiveControls (bounds, asked, previous, top, left, bottom, right))
                return;

            const auto size = editor.getReadableLiveSize ({ bounds.getWidth(), bounds.getHeight() });

            if (left && ! right)
                bounds.setLeft (bounds.getRight() - size.x);
            if (top && ! bottom)
                bounds.setTop (bounds.getBottom() - size.y);

            bounds.setSize (size.x, size.y);
        }

        /** Dragged by a corner while it's set to show the live controls, the window takes their shape,
            so there's no empty space beside them: any it had goes within the first part of the drag,
            rather than at once. Dragged by an edge, its shape is free, so it can be lined up with
            others. Returns whether it set the size. */
        bool hugLiveControls (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& asked, const juce::Rectangle<int>& previous,
                              bool top, bool left, bool bottom, bool right)
        {
            if (! dragStart.has_value() || (previous != lastGiven && previous != lastPrevious))
            {
                dragStart = previous;
                draggedWidth = draggedHeight = false;
                lastBase = editor.baseSize.toFloat();
                startScale = editor.content.getTransform().mat00;
            }
            lastPrevious = previous;
            lastGiven = bounds;

            const auto start = *dragStart;
            draggedWidth = draggedWidth || left || right || asked.getWidth() != start.getWidth();
            draggedHeight = draggedHeight || top || bottom || asked.getHeight() != start.getHeight();
            following = draggedWidth && draggedHeight ? Following::corner : (draggedWidth ? Following::width : Following::height);
            if (! editor.reduced || following != Following::corner)
                return false;

            // The window that fits the controls at a scale, under the name if that's shown
            const auto base = lastBase;
            const auto sizeAt = [&] (float scale)
            {
                float height = scale * base.y;
                if (! editor.namedByWindow)
                {
                    const float controls = scale * (base.y - (float) editor.liveSpareTop);
                    height = controls + 18.0f;
                    for (int i = 0; i < 3; ++i)
                        height = controls + (float) nameStripFor (juce::roundToInt (height));
                }
                return juce::Point<float> (scale * base.x, height);
            };

            const auto moved = juce::Point<int> (asked.getWidth() - start.getWidth(), asked.getHeight() - start.getHeight()).toFloat();
            const auto startSize = juce::Point<int> (start.getWidth(), start.getHeight()).toFloat();
            float scale = startScale + (moved.x * base.x + moved.y * base.y) / (base.x * base.x + base.y * base.y);
            scale = juce::jmin (scale, (float) getMaximumWidth() / base.x, (float) getMaximumHeight() / (base.y + 28.0f));
            scale = juce::jmax (scale, smallestScale);

            constexpr float distance = 60.0f;
            const float remaining = juce::jmax (0.0f, 1.0f - moved.getDistanceFromOrigin() / distance);
            const auto spare = startSize - sizeAt (startScale);
            const auto size = sizeAt (scale) + juce::Point<float> (juce::jmax (0.0f, spare.x), juce::jmax (0.0f, spare.y)) * remaining;
            place (bounds, asked, start, (int) std::ceil (size.x - 0.01f), (int) std::ceil (size.y - 0.01f), top, left, bottom, right);
            return true;
        }

        /** Dragged while it's set to show the full layout, the window keeps the layout's shape,
            so it doesn't fill out with empty space either side or above and below. The size goes
            by where the mouse is alone, not by the window's size at the step before: macOS asks
            for the size the drag started at plus how far the mouse has moved, whatever size the
            window was given since, so going by the window's size would make it flip between
            following the mouse's width and its height.
            Shrunk until the full layout is too small to read, the window changes to the reduced
            layout or the switch alone, whose shapes are free; from there down it moves gradually
            from the full layout's shape to the mouse's size, so that it doesn't jump on the way
            in or out, and the full layout itself always has its shape, so its controls hold still.
            Dragged by one side, only that side's length goes on changing from there. An editor with a narrow full layout, reached by making the window narrower,
            keeps the shape of the layout it's using, and only from its base size up, so the other
            can still be reached. Returns whether it set the size. */
        bool keepFullLayoutShape (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& asked, const juce::Rectangle<int>& previous,
                                  bool top, bool left, bool bottom, bool right)
        {
            const auto wanted = editor.showingAll ? WindowView::all : editor.view;
            // The shape of the full layout in use: the narrow one's, if the window's using that
            const auto base = (editor.narrow && ! editor.reduced && ! editor.narrowSize.isOrigin() ? editor.narrowSize : editor.wideSize).toFloat();
            if (! editor.isOpen || wanted != WindowView::all || base.x <= 0.0f || base.y <= 0.0f)
                return false;

            // The name over the controls, when shown, takes a strip of the height (see resized())
            const bool named = ! editor.namedByWindow && editor.namedAboveControls;
            const auto nameStrip = [named] (int height) { return named ? nameStripFor (height) : 0; };
            const auto controlsSize = [&] (const juce::Rectangle<int>& r)
            {
                return juce::Point<float> ((float) r.getWidth(), (float) (r.getHeight() - nameStrip (r.getHeight())));
            };

            // Where this drag started: a step whose window isn't the size given at the step before
            // (or the size before that, when asked twice in one step) starts a new one
            if (! dragStart.has_value() || (previous != lastGiven && previous != lastPrevious))
            {
                dragStart = previous;
                draggedWidth = draggedHeight = false;
                following = Following::nothing;
                lastAsked = controlsSize (previous);
                lastScale = juce::jmin (lastAsked.x / base.x, lastAsked.y / base.y);
                lastBase = base;
                startScale = lastScale;
            }
            lastPrevious = previous;
            lastGiven = bounds;

            // Changed layout during the drag, e.g. from wide to narrow: on from here, at its own shape
            if (base != lastBase)
            {
                lastBase = base;
                following = Following::nothing;
                lastScale = juce::jmin (lastAsked.x / base.x, lastAsked.y / base.y);
            }

            // Which sizes the mouse has moved. macOS takes a corner's first step along one side for
            // an edge, so a corner is known once the mouse has moved both ways
            const auto start = *dragStart;
            draggedWidth = draggedWidth || left || right || asked.getWidth() != start.getWidth();
            draggedHeight = draggedHeight || top || bottom || asked.getHeight() != start.getHeight();
            if (! draggedWidth && ! draggedHeight)
                return false;

            if (editor.canStretch())
            {
                resizeStretched (bounds, asked, start, top, left, bottom, right);
                return true;
            }

            // From where the mouse was when it started to move the way it does: an edge moves with
            // the mouse; a corner by how far the mouse moves along the layout's shape, so it follows
            // the mouse whichever way it goes, and doesn't flip between its width and its height
            const auto now = draggedWidth && draggedHeight ? Following::corner : (draggedWidth ? Following::width : Following::height);
            if (now != following)
            {
                following = now;
                fromAsked = lastAsked;
                fromScale = lastScale;
            }
            const auto askedSize = controlsSize (asked);
            const auto moved = askedSize - fromAsked;
            float scale = fromScale + (following == Following::width    ? moved.x / base.x
                                       : following == Following::height ? moved.y / base.y
                                                                        : (moved.x * base.x + moved.y * base.y) / (base.x * base.x + base.y * base.y));
            lastAsked = askedSize;
            lastScale = scale;

            // Within the sizes allowed
            const float largestWidth = (float) getMaximumWidth(), largestHeight = (float) getMaximumHeight();
            scale = juce::jmin (scale, largestWidth / base.x, (largestHeight - (float) nameStrip ((int) largestHeight)) / base.y);
            scale = juce::jmax (scale, (float) getMinimumWidth() / base.x, (float) getMinimumHeight() / base.y);

            // The scale the full layout stops being shown at, if it does; under it, the window comes
            // gradually out of shape. With a narrow layout, over it, as its shape chooses the layout
            const bool hasNarrowLayout = ! editor.narrowSize.isOrigin();
            const bool fullAtAnySize = editor.reducedWideSize.isOrigin() && ! editor.canBeCompact() && ! hasNarrowLayout;
            float lowest = 1.0f;
            if (fullAtAnySize)
                lowest = 0.0f;
            else if (! hasNarrowLayout)
            {
                const auto full = (editor.switchingSizes.has_value() ? editor.switchingSizes->full : editor.wideSize).toFloat();
                lowest = smallestScale / juce::jmin (base.x / full.x, base.y / full.y);
            }
            const float free = hasNarrowLayout ? lowest : 0.8f * lowest, shaped = hasNarrowLayout ? 1.25f * lowest : lowest;
            float towardsShape = fullAtAnySize ? 1.0f : juce::jlimit (0.0f, 1.0f, (scale - free) / (shaped - free));

            // Dragged by one side from the full layout, the other side stays as long as it was when that went
            const bool keepsOtherSide = ! fullAtAnySize && ! hasNarrowLayout && startScale >= lowest && following != Following::corner;
            if (towardsShape <= 0.0f && ! keepsOtherSide)
                return false;

            auto freeSize = juce::Point<int> (bounds.getWidth(), bounds.getHeight());
            if (keepsOtherSide && scale < lowest)
            {
                const int smallestWidth = juce::roundToInt (lowest * base.x), smallestHeight = juce::roundToInt (lowest * base.y);
                freeSize = following == Following::width ? juce::Point<int> (bounds.getWidth(), smallestHeight + nameStrip (smallestHeight + nameStrip (smallestHeight)))
                                                         : juce::Point<int> (smallestWidth, bounds.getHeight());
                towardsShape = 0.0f;
            }

            const int shapeWidth = juce::roundToInt (scale * base.x);
            int shapeHeight = juce::roundToInt (scale * base.y);
            shapeHeight += nameStrip (shapeHeight + nameStrip (shapeHeight));

            // The free size is the mouse's, within the limits
            const auto mix = [towardsShape] (int fromMouse, int inShape) { return juce::roundToInt ((float) fromMouse + towardsShape * (float) (inShape - fromMouse)); };
            const int width = juce::jlimit (getMinimumWidth(), getMaximumWidth(), mix (freeSize.x, shapeWidth));
            const int height = juce::jlimit (getMinimumHeight(), getMaximumHeight(), mix (freeSize.y, shapeHeight));

            place (bounds, asked, start, width, height, top, left, bottom, right);
            return true;
        }

        /** Dragged while its layout can stretch: an edge changes only its own length, as far as the
            layout can fill the window and its controls can be read; a corner scales the window in
            the shape it had when the drag started. */
        void resizeStretched (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& asked, const juce::Rectangle<int>& start,
                              bool top, bool left, bool bottom, bool right)
        {
            following = draggedWidth && draggedHeight ? Following::corner : (draggedWidth ? Following::width : Following::height);
            const auto from = start.toFloat();
            const float largestWidth = (float) getMaximumWidth(), largestHeight = (float) getMaximumHeight();
            float width = from.getWidth(), height = from.getHeight();

            if (following == Following::corner)
            {
                const float across = (float) asked.getWidth() - width, down = (float) asked.getHeight() - height;
                const float moved = (across * width + down * height) / (width * width + height * height);
                const float smallest = juce::jmin (1.0f, smallestScale / editor.stretchedScaleAt (width, height));
                const float scale = juce::jmax (smallest, juce::jmin (1.0f + moved, largestWidth / width, largestHeight / height));
                width *= scale;
                height *= scale;
            }
            else if (following == Following::width)
            {
                const auto range = editor.stretchedRange (height, true);
                width = juce::jmax (range.getStart(), juce::jmin ((float) asked.getWidth(), range.getEnd(), largestWidth));
            }
            else
            {
                const auto range = editor.stretchedRange (width, false);
                height = juce::jmax (range.getStart(), juce::jmin ((float) asked.getHeight(), range.getEnd(), largestHeight));
            }

            place (bounds, asked, start, juce::roundToInt (width), juce::roundToInt (height), top, left, bottom, right);
        }

        /** Gives the window its size, from the edges that stay put: those the mouse isn't moving. */
        void place (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& asked, const juce::Rectangle<int>& start,
                    int width, int height, bool top, bool left, bool bottom, bool right)
        {
            const bool fromRight = asked.getX() != start.getX() ? asked.getRight() == start.getRight() : (left && ! right);
            const bool fromBottom = asked.getY() != start.getY() ? asked.getBottom() == start.getBottom() : (top && ! bottom);
            bounds = fromRight ? bounds.withLeft (start.getRight() - width).withRight (start.getRight())
                               : bounds.withX (start.getX()).withWidth (width);
            bounds = fromBottom ? bounds.withTop (start.getBottom() - height).withBottom (start.getBottom())
                                : bounds.withY (start.getY()).withHeight (height);
            lastGiven = bounds;
        }

        ScalingEditor& editor;
        bool resizing = false;
        std::optional<juce::Rectangle<int>> dragStart;
        juce::Rectangle<int> lastGiven, lastPrevious;
        bool draggedWidth = false, draggedHeight = false;
        enum class Following { nothing, width, height, corner };
        Following following = Following::nothing;
        juce::Point<float> lastAsked, fromAsked, lastBase;
        float lastScale = 1.0f, fromScale = 1.0f, startScale = 1.0f;
    };

    /** Whether it shows only the bypass switch once it's small. */
    bool canBeCompact() const noexcept { return hasBypassSwitch && ! alwaysFull; }

    /** The height the name over the controls takes, in a window this high. */
    static int nameStripFor (int windowHeight) { return juce::jlimit (18, 28, windowHeight / 7); }

    /** The scale of the controls in a window this size, in whichever full layout has them larger. */
    float stretchedScaleAt (float width, float height) const
    {
        const auto scaleOf = [=] (juce::Point<int> size) { return juce::jmin (width / (float) size.x, height / (float) size.y); };
        return narrowSize.isOrigin() ? scaleOf (wideSize) : juce::jmax (scaleOf (wideSize), scaleOf (narrowSize));
    }

    /** How long one side can be, given the other's length: as far as the full layouts fill the
        window, with their controls still large enough to read. */
    juce::Range<float> stretchedRange (float otherSide, bool isWidth) const
    {
        float least = std::numeric_limits<float>::max(), most = 0.0f, readable = least;

        const auto add = [&] (juce::Point<int> size, juce::Point<float> stretch)
        {
            const auto base = size.toFloat();
            const float side = isWidth ? base.x : base.y, other = isWidth ? base.y : base.x;
            const float sideStretch = isWidth ? stretch.x : stretch.y, otherStretch = isWidth ? stretch.y : stretch.x;
            least = juce::jmin (least, otherSide * side / (other * otherStretch));
            most = juce::jmax (most, otherSide * side * sideStretch / other);

            if (otherSide >= smallestScale * other - 1.0f)
                readable = juce::jmin (readable, std::ceil (smallestScale * side));
        };

        add (wideSize, wideStretch);
        if (! narrowSize.isOrigin())
            add (narrowSize, narrowStretch);

        if (readable < std::numeric_limits<float>::max())
            least = juce::jmax (least, readable);
        return { least, juce::jmax (least, most) };
    }

    /** The size, or if neither layout of the live controls can be read at it, the nearest larger
        one the layout that's in use can be. */
    juce::Point<int> getReadableLiveSize (juce::Point<int> size) const
    {
        const auto smallest = [] (juce::Point<int> base)
        {
            return juce::Point<int> ((int) std::ceil (smallestScale * (float) base.x), (int) std::ceil (smallestScale * (float) base.y));
        };
        const auto wideLimit = smallest (reducedWideSize), narrowLimit = smallest (reducedNarrowSize);
        const bool hasNarrow = ! reducedNarrowSize.isOrigin();

        if ((size.x >= wideLimit.x && size.y >= wideLimit.y) || (hasNarrow && size.x >= narrowLimit.x && size.y >= narrowLimit.y))
            return size;

        const auto limit = hasNarrow && narrow ? narrowLimit : wideLimit;
        return { juce::jmax (size.x, limit.x), juce::jmax (size.y, limit.y) };
    }

    void useLiveLook (juce::Slider& slider)
    {
        auto& own = slider.getLookAndFeel();
        if (&own == &liveKnobLook)
            return;

        ownKnobLooks.push_back ({ &slider, &own == &content.getLookAndFeel() ? nullptr : &own });
        slider.setLookAndFeel (&liveKnobLook);
    }

    /** The live knobs as they were before useLiveLook(). */
    void restoreKnobLooks()
    {
        for (const auto& [slider, look] : ownKnobLooks)
            slider->setLookAndFeel (look);
        ownKnobLooks.clear();
    }

    /** The presets and help in the title row, over the controls; not in a reduced layout, which
        has only the controls played live. Narrow where there's no room beside the title for the
        preset's name. */
    void placeTopBar()
    {
        topBar->setVisible (! reduced && hasTitleRow());
        topBar->setNarrow (baseSize.x < 340);
        topBar->setBounds (8, 9, baseSize.x - 16, 22);
        topBar->toFront (false);
    }

    /** With a switch to fall back on, as small as the switch can be; without, as small as the
        controls can be. Up to three times the largest base size yet, so that a change of base size
        never shrinks the window. */
    void applyResizeLimits()
    {
        largest.x = juce::jmax (largest.x, wideSize.x, narrowSize.x);
        largest.y = juce::jmax (largest.y, wideSize.y, narrowSize.y);
        if (canBeCompact())
        {
            limits.setSizeLimits (minimumWidth, minimumHeight, 3 * largest.x, 3 * largest.y);
        }
        else
        {
            // From the base sizes just given, not the one in use until the next resized()
            int smallestWidth = wideSize.x, smallestHeight = wideSize.y;
            for (const auto size : { narrowSize, reducedWideSize, reducedNarrowSize })
            {
                if (! size.isOrigin())
                {
                    smallestWidth = juce::jmin (smallestWidth, size.x);
                    smallestHeight = juce::jmin (smallestHeight, size.y);
                }
            }
            limits.setSizeLimits (juce::roundToInt (smallestScale * (float) smallestWidth), juce::roundToInt (smallestScale * (float) smallestHeight),
                                  3 * largest.x, 3 * largest.y);
        }

        // As setResizeLimits() does, which is only for JUCE's own constrainer
        setConstrainer (&limits);
        setBoundsConstrained (getBounds());
    }

    // The live controls, as close together as their text allows: a knob's column is the width of its
    // value box, with a little between them
    static constexpr int liveMargin = 6, liveGap = 4, liveKnobWidth = 76, liveKnobHeight = 96,
                         liveSwitchWidth = 70, liveSwitchHeight = 110;

    static constexpr int liveSwitchesWidth (int numSwitches)
    {
        return numSwitches * liveSwitchWidth + (numSwitches - 1) * liveGap;
    }

    // Below this, the controls' text is too small to read
    static constexpr float smallestScale = 0.65f;
    static constexpr int minimumWidth = 64, minimumHeight = 84;

    juce::Point<int> wideSize;
    juce::Point<int> baseSize, narrowSize, reducedWideSize, reducedNarrowSize, largest;
    juce::Point<float> wideStretch { 1.0f, 1.0f }, narrowStretch { 1.0f, 1.0f };
    const bool hasBypassSwitch, hasTitleRowSwitch, hasPresets;
    bool alwaysFull = false;
    juce::Colour accent { juce::Colours::transparentBlack };
    juce::String compactName;
    bool namedByWindow = false, namedAboveControls = false;
    juce::String shownName;
    juce::Rectangle<int> nameArea, liveBypassArea, liveKnobsArea;
    Faceplate::KnobLook liveKnobLook { Faceplate::KnobLook::Kind::pedal };
    std::vector<std::pair<juce::Slider*, juce::LookAndFeel*>> ownKnobLooks;     // the live knobs', null for Curve's
    int liveSpareTop = 0;       // the empty rows above the live controls
    std::unique_ptr<EffectPresetBar> topBar;

    struct SwitchingSizes { juce::Point<int> full, liveWide, liveNarrow; };
    std::optional<SwitchingSizes> switchingSizes;

    HasWindowViews* viewsOwner = nullptr;
    WindowView view = WindowView::all;
    bool showingAll = false;
    LabelClicks labelClicks { *this };
    Limits limits { *this };
    bool isOpen = false, compact = false, narrow = false, reduced = false, layoutPending = false;
};

}
