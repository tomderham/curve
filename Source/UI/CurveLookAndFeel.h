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
#include "CurveColours.h"

//==============================================================================
// Curve's look: colour on dark, rounded controls, the system font. Curve sets it as the default
// for the whole app; the Curve FX plug-ins set it for their windows, so effects look the same in
// another host.
class CurveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CurveLookAndFeel()
    {
        namespace C = Curve::Colours;

        // The system's font, San Francisco, as AppKit's own controls and Curve's menu bar panel use,
        // rather than JUCE's default on macOS, Lucida Grande
        setDefaultSansSerifTypefaceName (".AppleSystemUIFont");

        setColourScheme ({ C::canvas,   // window background
                           C::control,  // widget background
                           C::menu,     // menu background
                           C::edge,     // outline
                           C::text,     // default text
                           C::accent,   // default fill
                           juce::Colours::white, // highlighted text
                           C::accent,   // highlighted fill
                           C::text });  // menu text

        // Where the scheme's colours don't suit: lists are panels rather than controls, scrollbars
        // and tooltips are quiet rather than in the accent, and a focused field shows the accent
        setColour (juce::ListBox::backgroundColourId, C::surface);
        setColour (juce::ScrollBar::thumbColourId, juce::Colours::white.withAlpha (0.25f));
        setColour (juce::TooltipWindow::backgroundColourId, C::menu);
        setColour (juce::TooltipWindow::textColourId, C::text);
        setColour (juce::TooltipWindow::outlineColourId, C::edge);
        setColour (juce::TextEditor::focusedOutlineColourId, C::accent);
        setColour (juce::ComboBox::focusedOutlineColourId, C::accent);
        setColour (juce::ComboBox::buttonColourId, C::control);
        setColour (juce::HyperlinkButton::textColourId, C::link);
        setColour (juce::AlertWindow::backgroundColourId, C::surface);
        setColour (juce::PopupMenu::headerTextColourId, C::dimText);
    }

    // Tooltips in the regular weight, as the editor's bottom bar has them, rather than JUCE's bold
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        const auto layout = layOutTooltip (text);
        const int w = juce::roundToInt (std::ceil (layout.getWidth())) + 2 * tooltipMarginX;
        const int h = juce::roundToInt (std::ceil (layout.getHeight())) + 2 * tooltipMarginY;

        // Placed about the pointer as JUCE places them
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6)  : screenPos.y + 6,
                                     w, h)
                 .constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        const auto r = juce::Rectangle<float> ((float) width, (float) height);

        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);

        layOutTooltip (text).draw (g, r.reduced ((float) tooltipMarginX, (float) tooltipMarginY));
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                            const bool isSeparator, const bool isActive,
                            const bool isHighlighted, const bool isTicked,
                            const bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* const textColourToUse) override
    {
        if (isSeparator)
        {
            auto r = area.reduced (8, 0);
            g.setColour (Curve::Colours::edge); // Solid, crisp, visible separator line
            g.fillRect (r.getX(), area.getCentreY(), r.getWidth(), 1);
            return;
        }

        // An item's colour marks the scenes of a group (see TrayIconController::addPresetsToMenu()),
        // as a stripe down its left edge like the Save Preset window's, rather than as its text colour
        juce::LookAndFeel_V4::drawPopupMenuItem (g, area, isSeparator, isActive, isHighlighted, isTicked,
                                                hasSubMenu, text, shortcutKeyText, icon, nullptr);

        // After the highlight, which would cover it
        if (textColourToUse != nullptr)
        {
            g.setColour (*textColourToUse);
            g.fillRoundedRectangle ((float) area.getX() + 1.0f, (float) area.getY() + 4.0f, 2.5f, (float) area.getHeight() - 8.0f, 1.25f);
        }
    }

    // A menu's section headings small and quiet, in capitals, as the menu bar panel's are, so a menu
    // of several sections, e.g. Curve Plug-ins, isn't made much taller by them
    void getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int standardMenuItemHeight,
                                                        int& idealWidth, int& idealHeight,
                                                        const juce::PopupMenu::Options& options) override
    {
        getIdealPopupMenuItemSizeWithOptions (text, false, standardMenuItemHeight, idealWidth, idealHeight, options);
        idealHeight = 22; // A little room above, to set each section apart from the one before
    }

    // Room around a menu's items, so the last isn't tight against its bottom edge
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return 5; }

    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                const juce::String& sectionName, const juce::PopupMenu::Options&) override
    {
        g.setColour (findColour (juce::PopupMenu::headerTextColourId));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (sectionName.toUpperCase(), area.withTrimmedLeft (12).withTrimmedRight (8).withTrimmedBottom (2),
                    juce::Justification::bottomLeft, true);
    }

    //==============================================================================
    // A dialog's icon as a small badge beside its title, in Curve's colours, rather than JUCE's
    // large, faded "?" or "!" cut off by the window's corner. AlertWindow keeps an 80 px column
    // on the left for the icon, and starts its text 30 px down.
    // A dialog's buttons all as wide as its widest, rather than each fitted to its own label
    juce::Array<int> getWidthsForTextButtons (juce::AlertWindow& alert, const juce::Array<juce::TextButton*>& buttons) override
    {
        int widest = 80;
        for (auto width : juce::LookAndFeel_V4::getWidthsForTextButtons (alert, buttons))
            widest = juce::jmax (widest, width);

        juce::Array<int> widths;
        widths.insertMultiple (0, widest, buttons.size());
        return widths;
    }

    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert,
                       const juce::Rectangle<int>& textArea, juce::TextLayout& textLayout) override
    {
        juce::ignoreUnused (textArea);
        namespace C = Curve::Colours;

        const auto bounds = alert.getLocalBounds().toFloat();
        g.setColour (alert.findColour (juce::AlertWindow::backgroundColourId));
        g.fillRect (bounds);
        g.setColour (C::edge);
        g.drawRect (bounds, 1.0f);

        const auto type = alert.getAlertType();
        int iconSpace = 0;

        if (type != juce::MessageBoxIconType::NoIcon)
        {
            iconSpace = 80;
            const auto badge = juce::Rectangle<float> (36.0f, 36.0f).withCentre ({ 42.0f, 44.0f });
            const bool warning = type == juce::MessageBoxIconType::WarningIcon;

            if (warning)
            {
                juce::Path triangle;
                triangle.addTriangle (badge.getCentreX(), badge.getY() + 1.0f,
                                      badge.getRight(), badge.getBottom() - 2.0f,
                                      badge.getX(), badge.getBottom() - 2.0f);
                g.setColour (C::warning);
                g.fillPath (triangle.createPathWithRoundedCorners (4.0f));
            }
            else
            {
                g.setColour (C::accent);
                g.fillEllipse (badge);
            }

            g.setColour (warning ? C::canvas : juce::Colours::white);
            g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            g.drawText (warning ? "!" : (type == juce::MessageBoxIconType::InfoIcon ? "i" : "?"),
                        badge.translated (0.0f, warning ? 3.0f : 0.0f), juce::Justification::centred, false);
        }

        g.setColour (alert.findColour (juce::AlertWindow::textColourId));
        textLayout.draw (g, juce::Rectangle<int> (iconSpace + 1, 30, alert.getWidth() - iconSpace - 1,
                                                  alert.getHeight() - getAlertWindowButtonHeight() - 20).toFloat());
    }

    //==============================================================================
    // Controls: flat and rounded, with a quiet edge, and the accent for what's on or focused

    static constexpr float corner = 6.0f;

    // No larger than Curve's other text, however tall the button
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.6f));
    }

    // As switches' text, rather than JUCE's 85% of the box's height, which is larger than the text
    // around it
    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        return juce::FontOptions (juce::jmin (13.5f, (float) box.getHeight() * 0.6f));
    }

    // Narrower margins than JUCE's, so longer values fit
    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* label = LookAndFeel_V4::createSliderTextBox (slider);
        label->setBorderSize ({ 1, 2, 1, 2 });
        return label;
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                               bool isHighlighted, bool isDown) override
    {
        const auto r = button.getLocalBounds().toFloat().reduced (0.5f);
        auto fill = background.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f);

        if (isDown)
            fill = fill.brighter (0.18f);
        else if (isHighlighted)
            fill = fill.brighter (0.09f);

        g.setColour (fill);
        g.fillRoundedRectangle (r, corner);

        // A coloured button, e.g. a dialog's default action, needs no edge
        if (background == findColour (juce::TextButton::buttonColourId))
        {
            g.setColour (Curve::Colours::edge);
            g.drawRoundedRectangle (r, corner, 1.0f);
        }
    }

    // A switch, rather than a tick box
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isHighlighted, bool) override
    {
        const auto bounds = button.getLocalBounds().toFloat();
        const float height = 14.0f, width = 24.0f;
        const auto track = juce::Rectangle<float> (bounds.getX() + 2.0f, bounds.getCentreY() - height * 0.5f, width, height);
        const bool on = button.getToggleState();
        const float alpha = button.isEnabled() ? 1.0f : 0.45f;

        // A switch given its own colour (e.g. a plug-in's) uses it when on
        const auto onColour = button.isColourSpecified (juce::ToggleButton::tickColourId) ? button.findColour (juce::ToggleButton::tickColourId)
                                                                                           : Curve::Colours::accent;
        g.setColour ((on ? onColour : Curve::Colours::control.brighter (isHighlighted ? 0.2f : 0.1f)).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (track, height * 0.5f);

        if (! on)
        {
            g.setColour (Curve::Colours::edge.withMultipliedAlpha (alpha));
            g.drawRoundedRectangle (track.reduced (0.5f), height * 0.5f, 1.0f);
        }

        const float knob = height - 4.0f;
        const auto knobArea = juce::Rectangle<float> (knob, knob).withCentre ({ on ? track.getRight() - height * 0.5f : track.getX() + height * 0.5f,
                                                                                track.getCentreY() });
        g.setColour (juce::Colours::white.withAlpha (alpha * (on ? 1.0f : 0.85f)));
        g.fillEllipse (knobArea);

        g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (alpha));
        g.setFont (juce::FontOptions (13.5f));
        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().withTrimmedLeft (juce::roundToInt (track.getRight()) + 7).withTrimmedRight (2),
                          juce::Justification::centredLeft, 10);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

        g.setColour (box.findColour (juce::ComboBox::backgroundColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (r, corner);
        g.setColour (box.hasKeyboardFocus (false) ? Curve::Colours::accent : Curve::Colours::edge);
        g.drawRoundedRectangle (r, corner, 1.0f);

        // A chevron
        const auto centre = juce::Point<float> ((float) width - 13.0f, (float) height * 0.5f);
        juce::Path chevron;
        chevron.startNewSubPath (centre.translated (-4.0f, -2.0f));
        chevron.lineTo (centre.translated (0.0f, 2.0f));
        chevron.lineTo (centre.translated (4.0f, -2.0f));

        g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.8f : 0.3f));
        g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int width, int height, bool isVertical,
                        int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown) override
    {
        auto thumb = isVertical ? juce::Rectangle<float> ((float) x, (float) thumbStart, (float) width, (float) thumbSize)
                                : juce::Rectangle<float> ((float) thumbStart, (float) y, (float) thumbSize, (float) height);

        // Slim, and wider while in use
        const float across = isMouseOver || isMouseDown ? 7.0f : 5.0f;
        thumb = isVertical ? thumb.withSizeKeepingCentre (across, thumb.getHeight() - 4.0f)
                           : thumb.withSizeKeepingCentre (thumb.getWidth() - 4.0f, across);

        g.setColour (bar.findColour (juce::ScrollBar::thumbColourId).withMultipliedAlpha (isMouseOver || isMouseDown ? 1.6f : 1.0f));
        g.fillRoundedRectangle (thumb, across * 0.5f);
    }

    void fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height), 5.0f);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        if (! editor.isEnabled())
            return;

        const auto focused = editor.hasKeyboardFocus (true) && ! editor.isReadOnly();
        g.setColour (editor.findColour (focused ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), 5.0f, focused ? 1.5f : 1.0f);
    }

    // Tabs as a segmented control: the front one raised, the others plain text
    void drawTabButton (juce::TabBarButton& button, juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto area = button.getActiveArea().toFloat().reduced (2.0f, 3.0f);

        if (button.isFrontTab())
        {
            g.setColour (Curve::Colours::control.brighter (0.08f));
            g.fillRoundedRectangle (area, corner);
            g.setColour (Curve::Colours::edge);
            g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
        }
        else if (isMouseOver)
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (area, corner);
        }

        g.setColour (button.isFrontTab() ? Curve::Colours::text : Curve::Colours::dimText);
        g.setFont (juce::FontOptions (13.0f, button.isFrontTab() ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (button.getButtonText().trim(), area.toNearestInt(), juce::Justification::centred, 1);
    }

    // Table headers, e.g. the Plug-in Manager's: quiet column names, with an edge below
    void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& header) override
    {
        g.fillAll (Curve::Colours::surface);
        g.setColour (Curve::Colours::edge);
        g.fillRect (header.getLocalBounds().removeFromBottom (1));

        // Between the columns
        for (int i = header.getNumColumns (true) - 1; --i >= 0;)
        {
            const auto x = header.getColumnPosition (i).getRight() - 1;
            g.fillRect (x, 6, 1, header.getHeight() - 12);
        }
    }

    void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& columnName, int,
                                int width, int height, bool isMouseOver, bool isMouseDown, int columnFlags) override
    {
        if (isMouseDown || isMouseOver)
        {
            g.setColour (juce::Colours::white.withAlpha (isMouseDown ? 0.08f : 0.04f));
            g.fillRect (0, 0, width, height);
        }

        auto area = juce::Rectangle<int> (width, height).reduced (8, 0);

        if ((columnFlags & (juce::TableHeaderComponent::sortedForwards | juce::TableHeaderComponent::sortedBackwards)) != 0)
        {
            const auto arrowArea = area.removeFromRight (10).toFloat().withSizeKeepingCentre (8.0f, 5.0f);
            const bool forwards = (columnFlags & juce::TableHeaderComponent::sortedForwards) != 0;

            juce::Path arrow;
            arrow.addTriangle (arrowArea.getX(), forwards ? arrowArea.getBottom() : arrowArea.getY(),
                               arrowArea.getRight(), forwards ? arrowArea.getBottom() : arrowArea.getY(),
                               arrowArea.getCentreX(), forwards ? arrowArea.getY() : arrowArea.getBottom());
            g.setColour (Curve::Colours::dimText);
            g.fillPath (arrow);
        }

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawFittedText (columnName, area, juce::Justification::centredLeft, 1);
    }

    void drawTabbedButtonBarBackground (juce::TabbedButtonBar&, juce::Graphics&) override {}
    void drawTabAreaBehindFrontButton (juce::TabbedButtonBar&, juce::Graphics&, int, int) override {}

private:
    static constexpr int tooltipMarginX = 8, tooltipMarginY = 5;

    juce::TextLayout layOutTooltip (const juce::String& text) const
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, juce::FontOptions (12.5f), findColour (juce::TooltipWindow::textColourId));

        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, 360.0f);
        return layout;
    }
};
