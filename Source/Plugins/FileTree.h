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
#include <functional>
#include <vector>

//==============================================================================
/**
    The files a loader opens in a folder and its subfolders, for the IR Loader's and NAM Loader's
    menus: each folder's files, as its loader lists them, and its subfolders that have some
    somewhere, by name, numbers in order. Hidden folders are left out, and it goes no deeper than
    maxDepth, so a link back up can't loop.
*/
struct FileTree
{
    using Lister = std::function<juce::Array<juce::File> (const juce::File& folder)>;

    juce::File folder;
    juce::Array<juce::File> files;
    std::vector<FileTree> folders;

    static constexpr int maxDepth = 8;

    static FileTree scan (const juce::File& folder, const Lister& list, int depth = maxDepth)
    {
        FileTree tree;
        tree.folder = folder;
        if (! folder.isDirectory())
            return tree;

        tree.files = list (folder);
        if (depth <= 0)
            return tree;

        auto subfolders = folder.findChildFiles (juce::File::findDirectories, false);
        std::sort (subfolders.begin(), subfolders.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName()) < 0;
        });

        for (const auto& sub : subfolders)
        {
            if (sub.getFileName().startsWith ("."))
                continue;
            auto child = scan (sub, list, depth - 1);
            if (! child.isEmpty())
                tree.folders.push_back (std::move (child));
        }
        return tree;
    }

    bool isEmpty() const noexcept  { return files.isEmpty() && folders.empty(); }

    /** The first or last file, in the menu's order: a folder's subfolders, then its own files. */
    juce::File first() const
    {
        for (const auto& sub : folders)
            if (auto f = sub.first(); f != juce::File())
                return f;
        return files.isEmpty() ? juce::File() : files.getFirst();
    }

    juce::File last() const
    {
        if (! files.isEmpty())
            return files.getLast();
        for (auto it = folders.rbegin(); it != folders.rend(); ++it)
            if (auto f = it->last(); f != juce::File())
                return f;
        return {};
    }

    /** Where a loader's menu starts: the folder chosen in Preferences if the file is in it, so its
        whole tree is there, otherwise the file's own folder. With no file, the chosen folder. */
    static juce::File menuRoot (const juce::File& file, const juce::File& chosen)
    {
        if (file == juce::File() || ! file.getParentDirectory().isDirectory())
            return chosen;
        if (chosen.isDirectory() && file.isAChildOf (chosen))
            return chosen;
        return file.getParentDirectory();
    }

   #if JUCE_MODULE_AVAILABLE_juce_gui_basics
    /** A menu of the tree: a submenu for each subfolder, then the folder's own files, the current
        one ticked, and each submenu on its way. Item IDs index `chosen`, from 1. */
    void addToMenu (juce::PopupMenu& menu, const juce::File& current, juce::Array<juce::File>& chosen) const
    {
        for (const auto& sub : folders)
        {
            juce::PopupMenu subMenu;
            sub.addToMenu (subMenu, current, chosen);
            menu.addSubMenu (sub.folder.getFileName(), subMenu, true, nullptr, current.isAChildOf (sub.folder));
        }

        if (! folders.empty() && ! files.isEmpty())
            menu.addSeparator();

        constexpr int maxItems = 500;   // in one folder: more than a menu can usefully show
        for (int i = 0; i < juce::jmin (files.size(), maxItems); ++i)
        {
            chosen.add (files[i]);
            menu.addItem (chosen.size(), files[i].getFileNameWithoutExtension(), true, files[i] == current);
        }
        if (files.size() > maxItems)
            menu.addItem (-1, juce::String (files.size() - maxItems) + " more: use Open...", false);
    }
   #endif
};
