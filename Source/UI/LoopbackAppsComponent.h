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
#include "MacApps.h"
#include "../Plugins/LoopbackLeftOutApps.h"
#include "../Plugins/OutputInterfaceLoopbackNode.h"

//==============================================================================
/** The Apps Excluded from Loopback window, opened from Audio Settings and from the node's menu.
    Changes apply as they're made. */
class LoopbackAppsComponent final : public juce::Component
{
public:
    static constexpr const char* menuText = "Apps Excluded from Loopback...";

    static void show (juce::Component* centreAround)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new LoopbackAppsComponent());
        o.dialogTitle = "Apps Excluded from Loopback";
        o.componentToCentreAround = centreAround;
        o.dialogBackgroundColour = juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    LoopbackAppsComponent()
    {
        intro.setText ("Interface Loopback (In) doesn't capture these apps. They play straight to the output interface, "
                       "without Curve's processing or volume, so check their level first.",
                       juce::dontSendNotification);
        intro.setJustificationType (juce::Justification::topLeft);
        intro.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (intro);

        none.setText ("No apps are excluded", juce::dontSendNotification);
        none.setJustificationType (juce::Justification::centred);
        none.setColour (juce::Label::textColourId, findColour (juce::Label::textColourId).withAlpha (0.6f));
        addChildComponent (none);

        viewport.setViewedComponent (&rowsHolder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        addButton.setButtonText ("Add App...");
        addButton.setTooltip ("Choose an app to exclude");
        addButton.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (addButton);

        setSize (460, 340);
        buildRows();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        intro.setBounds (r.removeFromTop (58));
        r.removeFromTop (8);
        addButton.setBounds (r.removeFromBottom (26).removeFromLeft (110));
        r.removeFromBottom (10);
        viewport.setBounds (r);
        none.setBounds (r);

        // The viewport itself only makes room for its scroll bar once the rows have their size
        const int height = (int) rows.size() * rowHeight;
        const int width = viewport.getWidth() - (height > viewport.getHeight() ? viewport.getScrollBarThickness() : 0);
        rowsHolder.setSize (width, height);

        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto row = juce::Rectangle<int> (0, (int) i * rowHeight, width, rowHeight).reduced (0, 4);
            rows[i]->icon.setBounds (row.removeFromLeft (20).withSizeKeepingCentre (20, 20));
            row.removeFromLeft (6);
            rows[i]->remove.setBounds (row.removeFromRight (76));
            row.removeFromRight (8);
            rows[i]->name.setBounds (row);
        }
    }

private:
    static constexpr int rowHeight = 34;

    struct Row
    {
        juce::ImageComponent icon;
        juce::Label name;
        juce::TextButton remove { "Remove" };
    };

    juce::Label intro, none;
    juce::Viewport viewport;
    juce::Component rowsHolder;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton addButton;
    std::unique_ptr<juce::FileChooser> chooser;

    void buildRows()
    {
        rows.clear();

        for (const auto& app : LoopbackLeftOutApps::get())
        {
            const auto found = MacApps::find (app.bundleID);
            auto row = std::make_unique<Row>();

            row->name.setText (found.has_value() ? found->name : app.name + " (not found)", juce::dontSendNotification);
            row->remove.setTooltip ("Send this app's sound through Curve again");
            row->remove.setTitle ("Remove " + app.name);

            if (found.has_value())
                row->icon.setImage (found->icon);

            // Later, as this deletes the button
            row->remove.onClick = [safeThis = SafePointer<LoopbackAppsComponent> (this), id = app.bundleID]
            {
                juce::MessageManager::callAsync ([safeThis, id] { if (safeThis != nullptr) safeThis->remove (id); });
            };

            rowsHolder.addAndMakeVisible (row->icon);
            rowsHolder.addAndMakeVisible (row->name);
            rowsHolder.addAndMakeVisible (row->remove);
            rows.push_back (std::move (row));
        }

        none.setVisible (rows.empty());
        resized();
    }

    void apply (const std::vector<LoopbackLeftOutApps::App>& apps)
    {
        LoopbackLeftOutApps::set (apps);
        OutputInterfaceLoopbackNode::updateLeftOutApps();
        buildRows();
    }

    void add (const MacApps::App& app)
    {
        auto apps = LoopbackLeftOutApps::get();

        if (std::none_of (apps.begin(), apps.end(), [&app] (const auto& a) { return a.bundleID == app.bundleID; }))
            apps.push_back ({ app.bundleID, app.name });

        apply (apps);
    }

    void remove (const juce::String& bundleID)
    {
        auto apps = LoopbackLeftOutApps::get();
        apps.erase (std::remove_if (apps.begin(), apps.end(), [&bundleID] (const auto& a) { return a.bundleID == bundleID; }), apps.end());
        apply (apps);
    }

    void showAddMenu()
    {
        const auto listed = LoopbackLeftOutApps::getBundleIDs();
        const auto playing = OutputInterfaceLoopbackNode::findAppsPlaying();
        juce::PopupMenu menu;

        const auto addSection = [&] (const juce::String& title, const std::vector<MacApps::App>& apps, bool wantPlaying)
        {
            bool isFirst = true;

            for (const auto& app : apps)
            {
                if (listed.contains (app.bundleID) || playing.contains (app.bundleID) != wantPlaying)
                    continue;

                if (std::exchange (isFirst, false))
                    menu.addSectionHeader (title);

                juce::PopupMenu::Item item (app.name);
                item.image = std::make_unique<juce::DrawableImage> (app.icon);
                item.action = [safeThis = SafePointer<LoopbackAppsComponent> (this), app] { if (safeThis != nullptr) safeThis->add (app); };
                menu.addItem (std::move (item));
            }
        };

        const auto apps = MacApps::getOpen (playing);
        addSection ("Playing", apps, true);
        addSection ("Open", apps, false);
        menu.addSeparator();
        menu.addItem ("Choose from Applications...", [safeThis = SafePointer<LoopbackAppsComponent> (this)] { if (safeThis != nullptr) safeThis->chooseFile(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addButton).withDeletionCheck (*this));
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose an App", juce::File ("/Applications"), "*.app");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<LoopbackAppsComponent> (this)] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();

            if (safeThis == nullptr || file == juce::File())
                return;

            const auto app = MacApps::read (file);

            if (! app.has_value())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "This App Can't Be Excluded",
                                                        file.getFileNameWithoutExtension() + " has no bundle ID, which Curve needs to recognize it.");
            else if (app->bundleID != "com.thomasderham.curve") // always left out
                safeThis->add (*app);
        });
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopbackAppsComponent)
};
