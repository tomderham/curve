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
#include "FileTree.h"
#include "../UI/CurveColours.h"

namespace Curve
{

//==============================================================================
/**
    The IR Loader's and NAM Loader's list of files: a folder at a time, in a box of one size however
    many there are and however long their names, with a search of them all. It opens at the file
    that's loaded. The folders are read as it opens, in the background, so what it shows is what's
    there, and a slow disk doesn't hold up the window.

    Type to search, the arrows to move, Return to choose and Escape to close.
*/
class FilePicker final : public juce::Component,
                         private juce::ListBoxModel,
                         private juce::KeyListener
{
public:
    struct Options
    {
        juce::File current;         // the file that's loaded, if there is one
        juce::File root;            // the folder it lists, with those in it
        juce::String wildcard;      // e.g. "*.nam"
        juce::String fileWord;      // what they are, e.g. "models"
        juce::Colour accent;
        std::function<void (const juce::File&)> onChosen;
    };

    /** Shows it by a button. It's the box's: hold it to close it with the button's window. */
    static juce::Component::SafePointer<juce::CallOutBox> show (juce::Component& button, Options options)
    {
        auto picker = std::make_unique<FilePicker> (std::move (options));
        auto* p = picker.get();
        auto& box = juce::CallOutBox::launchAsynchronously (std::move (picker), button.getScreenBounds(), nullptr);
        box.setDismissalMouseClicksAreAlwaysConsumed (true);
        p->search.grabKeyboardFocus();
        return &box;
    }

    explicit FilePicker (Options o)
        : options (std::move (o)), reader (*this)
    {
        search.setTextToShowWhenEmpty ("Search " + options.fileWord + " and folders", Colours::dimText);
        search.setFont (juce::FontOptions (13.0f));
        search.setIndents (8, 5);
        search.onTextChange = [this] { showContents(); };
        search.addKeyListener (this);
        addAndMakeVisible (search);

        upButton.setTooltip ("Back to the folder this one is in");
        upButton.onClick = [this] { goUp(); };
        addChildComponent (upButton);

        placeLabel.setFont (juce::FontOptions (12.0f).withStyle ("Bold"));
        placeLabel.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (placeLabel);

        list.setModel (this);
        list.setColour (juce::ListBox::backgroundColourId, Colours::surface);
        list.setColour (juce::ListBox::outlineColourId, Colours::edge);
        list.setOutlineThickness (1);
        list.setMouseMoveSelectsRows (true);
        list.setWantsKeyboardFocus (false);
        addAndMakeVisible (list);

        setSize (width, height);

        // Nearly always read before it shows; if not, it says it's reading
        reader.startThread();
        if (reader.waitForThreadToExit (250))
            showTree();
        else
            showContents();
    }

    ~FilePicker() override
    {
        reader.signalThreadShouldExit();
        reader.waitForThreadToExit (-1);
        search.removeKeyListener (this);
        list.setModel (nullptr);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (4);
        search.setBounds (area.removeFromTop (26));
        area.removeFromTop (4);
        auto place = area.removeFromTop (24);
        area.removeFromTop (2);
        if (upButton.isVisible())
            upButton.setBounds (place.removeFromLeft (28).reduced (0, 1));
        placeLabel.setBounds (place);
        list.setBounds (area);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (getNumRows() > 0)
            return;

        g.setColour (Colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (! hasRead                 ? juce::String ("Reading the folder...")
                          : isSearching()           ? "No " + options.fileWord + " match"
                                                    : "No " + options.fileWord + " in " + options.root.getFileName(),
                          list.getBounds().reduced (12), juce::Justification::centred, 2);
    }

private:
    //==============================================================================
    /** Reads the folders. */
    struct Reader final : public juce::Thread
    {
        explicit Reader (FilePicker& p) : juce::Thread ("File list"), picker (p) {}

        void run() override
        {
            tree = FileTree::scan (picker.options.root, picker.options.wildcard, [this] { return threadShouldExit(); });
            if (! threadShouldExit())
                juce::MessageManager::callAsync ([safe = safePicker] { if (safe != nullptr) safe->showTree(); });
        }

        FilePicker& picker;
        const juce::Component::SafePointer<FilePicker> safePicker { &picker };    // made here, on the message thread
        FileTree tree;
    };

    /** A row: a folder, or a file in one. */
    struct Row
    {
        const FileTree* folder = nullptr;
        int file = -1;

        bool isFolder() const noexcept { return file < 0; }
        juce::File getFile() const { return isFolder() ? folder->folder : folder->files.getReference (file); }
    };

    bool isSearching() const { return search.getText().trim().isNotEmpty(); }

    /** The folders are read: opens the one with the file that's loaded. */
    void showTree()
    {
        if (std::exchange (hasRead, true))
            return;

        path = { &reader.tree };
        for (bool deeper = options.current != juce::File(); deeper;)
        {
            deeper = false;
            for (const auto& sub : path.back()->folders)
            {
                if (options.current.isAChildOf (sub.folder))
                {
                    path.push_back (&sub);
                    deeper = true;
                    break;
                }
            }
        }
        showContents (options.current);
    }

    /** Fills the list with the folder it's in, or what the search finds. */
    void showContents (const juce::File& toSelect = {})
    {
        const bool searching = isSearching();
        rows.clear();
        if (hasRead)
        {
            if (searching)
                find (reader.tree, juce::StringArray::fromTokens (search.getText(), true));
            else
            {
                for (const auto& sub : path.back()->folders)
                    rows.push_back ({ &sub, -1 });
                for (int i = 0; i < path.back()->files.size(); ++i)
                    rows.push_back ({ path.back(), i });
            }
        }

        upButton.setVisible (! searching && path.size() > 1);
        placeLabel.setText (searching ? (hasRead ? juce::String (rows.size()) + " found" : juce::String())
                                      : (path.empty() ? options.root : path.back()->folder).getFileName(),
                            juce::dontSendNotification);
        placeLabel.setTooltip (searching || path.empty() ? juce::String() : path.back()->folder.getFullPathName());
        resized();

        list.setRowHeight (searching ? 38 : 24);
        list.updateContent();
        list.deselectAllRows();
        list.getViewport()->setViewPosition (0, 0);
        for (size_t i = 0; toSelect != juce::File() && i < rows.size(); ++i)
        {
            if (rows[i].getFile() == toSelect)
            {
                list.selectRow ((int) i, true);
                list.scrollToEnsureRowIsOnscreen (juce::jmin ((int) i + 4, (int) rows.size() - 1));
                list.scrollToEnsureRowIsOnscreen ((int) i);
                break;
            }
        }
        if (searching && ! rows.empty())
            list.selectRow (0);     // for Return
        repaint();
    }

    /** Every file with all the words in its name or its folders'. */
    void find (const FileTree& tree, const juce::StringArray& words)
    {
        for (const auto& sub : tree.folders)
        {
            auto left = words;
            const auto name = sub.folder.getFileName();
            for (int i = left.size(); --i >= 0;)
                if (name.containsIgnoreCase (left[i]))
                    left.remove (i);
            find (sub, left);
        }

        for (int i = 0; i < tree.files.size(); ++i)
        {
            bool matches = true;
            if (! words.isEmpty())
            {
                const auto name = tree.files.getReference (i).getFileName();
                for (const auto& w : words)
                    matches = matches && name.containsIgnoreCase (w);
            }
            if (matches)
                rows.push_back ({ &tree, i });
        }
    }

    void goUp()
    {
        if (path.size() > 1)
        {
            const auto from = path.back()->folder;
            path.pop_back();
            showContents (from);
            search.grabKeyboardFocus();
        }
    }

    void choose (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) rows.size()))
            return;

        const auto row = rows[(size_t) index];
        if (row.isFolder())
        {
            path.push_back (row.folder);
            showContents();
            return;
        }

        if (options.onChosen != nullptr)
            options.onChosen (row.getFile());
        close();
    }

    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    //==============================================================================
    using juce::Component::keyPressed;
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override
    {
        const auto move = [this] (int by)
        {
            if (! rows.empty())
                list.selectRow (juce::jlimit (0, (int) rows.size() - 1, list.getSelectedRow() < 0 ? 0 : list.getSelectedRow() + by));
            return true;
        };

        if (key == juce::KeyPress::downKey)      return move (1);
        if (key == juce::KeyPress::upKey)        return move (-1);
        if (key == juce::KeyPress::pageDownKey)  return move (10);
        if (key == juce::KeyPress::pageUpKey)    return move (-10);

        // In and out of folders, while there's no text for them to move through
        if (search.isEmpty() && key == juce::KeyPress::leftKey)
        {
            goUp();
            return true;
        }
        if (search.isEmpty() && key == juce::KeyPress::rightKey)
        {
            if (const int row = list.getSelectedRow(); juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].isFolder())
                choose (row);
            return true;
        }

        if (key == juce::KeyPress::returnKey)
        {
            choose (list.getSelectedRow());
            return true;
        }
        if (key == juce::KeyPress::escapeKey)
        {
            close();
            return true;
        }
        return false;
    }

    //==============================================================================
    int getNumRows() override { return (int) rows.size(); }

    void listBoxItemClicked (int row, const juce::MouseEvent&) override { choose (row); }

    juce::String getTooltipForRow (int row) override
    {
        return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row].getFile().getFileName() : juce::String();
    }

    void paintListBoxItem (int index, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (index, (int) rows.size()))
            return;

        const auto& row = rows[(size_t) index];
        const auto file = row.getFile();
        auto area = juce::Rectangle<int> (w, h);
        if (selected)
        {
            g.setColour (juce::Colours::white.withAlpha (0.09f));
            g.fillRect (area);
        }

        // What's loaded, or the folder it's in
        if (row.isFolder() ? options.current.isAChildOf (file) : file == options.current)
        {
            g.setColour (options.accent);
            g.fillRoundedRectangle (area.toFloat().removeFromLeft (6.0f).withTrimmedLeft (3.0f).reduced (0.0f, 5.0f), 1.5f);
        }
        area.reduce (12, 0);

        if (row.isFolder())
        {
            auto arrow = area.removeFromRight (8).toFloat().withSizeKeepingCentre (4.0f, 8.0f);
            juce::Path chevron;
            chevron.startNewSubPath (arrow.getTopLeft());
            chevron.lineTo (arrow.getRight(), arrow.getCentreY());
            chevron.lineTo (arrow.getBottomLeft());
            g.setColour (Colours::dimText);
            g.strokePath (chevron, juce::PathStrokeType (1.4f));

            auto icon = area.removeFromLeft (20).toFloat().removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 11.0f);
            g.fillRoundedRectangle (icon.withTrimmedTop (2.0f), 1.5f);
            g.fillRoundedRectangle (icon.withWidth (6.5f).withHeight (4.0f), 1.0f);
            area.removeFromRight (6);
        }

        if (isSearching())
        {
            area.reduce (0, 3);
            const juce::FontOptions small (11.0f);
            const auto place = row.folder == &reader.tree ? options.root.getFileName() : row.folder->folder.getRelativePathFrom (options.root);
            g.setColour (Colours::dimText);
            drawShortened (g, place, small, area.removeFromBottom (area.getHeight() / 2 - 1));
        }
        g.setColour (Colours::text);
        drawShortened (g, row.isFolder() ? file.getFileName() : file.getFileNameWithoutExtension(), juce::FontOptions (13.0f), area);
    }

    /** Text cut short in its middle if it's too long: names in a pack often differ at their ends. */
    static void drawShortened (juce::Graphics& g, const juce::String& text, const juce::FontOptions& options, juce::Rectangle<int> area)
    {
        const juce::Font font (options);
        const auto fits = [&] (const juce::String& t) { return juce::GlyphArrangement::getStringWidth (font, t) <= (float) area.getWidth(); };
        auto shown = text;
        if (! fits (shown))
        {
            const auto cutTo = [&] (int kept)
            {
                return text.substring (0, kept - kept / 2).trimEnd() + juce::String::fromUTF8 ("\xe2\x80\xa6") + text.getLastCharacters (kept / 2).trimStart();
            };
            int least = 0, most = text.length();
            while (most - least > 1)
            {
                const int middle = (least + most) / 2;
                (fits (cutTo (middle)) ? least : most) = middle;
            }
            shown = cutTo (least);
        }
        g.setFont (font);
        g.drawText (shown, area, juce::Justification::centredLeft, false);
    }

    //==============================================================================
    static constexpr int width = 380, height = 400;

    const Options options;
    Reader reader;                          // its tree is what the rest point into
    bool hasRead = false;
    std::vector<const FileTree*> path;      // from the root to the folder that shows
    std::vector<Row> rows;

    juce::TextEditor search;
    juce::TextButton upButton { juce::String::fromUTF8 ("\xe2\x80\xb9") };
    juce::Label placeLabel;
    juce::ListBox list;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FilePicker)
};

}
