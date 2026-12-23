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
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <functional>
#include <limits>
#include <sys/stat.h>
#include <vector>

//==============================================================================
/**
    The files a loader opens in a folder and its subfolders, for the IR Loader's and NAM Loader's
    lists: each folder's files, and its subfolders that have some somewhere, by name, numbers in
    order. Hidden files and folders are left out, and so is a link back up to a folder it's in.

    Read straight from the folders, which say what each entry is. JUCE's own search asks for each
    file's size and dates as well, which takes seconds for a collection of a hundred thousand IRs;
    this takes a fraction of one, so the list can be read afresh each time it's opened.
*/
struct FileTree
{
    juce::File folder;
    juce::Array<juce::File> files;
    std::vector<FileTree> folders;

    static constexpr int maxDepth = 32;     // IR packs nest deeply: ten folders isn't rare

    /** Asked before each folder: whether to stop there, leaving out the rest. */
    using ShouldStop = std::function<bool()>;

    /** The files that match a wildcard such as "*.wav;*.aif", in a folder and those in it. */
    static FileTree scan (const juce::File& folder, const juce::String& wildcard, const ShouldStop& shouldStop = {})
    {
        std::vector<Identity> above;
        return scan (folder, extensionsOf (wildcard), shouldStop, above);
    }

    /** Those in the folder alone, by name: "Cab 9" before "Cab 10", and a name before the same
        name with more. */
    static juce::Array<juce::File> list (const juce::File& folder, const juce::String& wildcard)
    {
        return read (folder, extensionsOf (wildcard), false).files;
    }

    bool isEmpty() const noexcept  { return files.isEmpty() && folders.empty(); }

    /** The first or last file, in the list's order: a folder's subfolders, then its own files. */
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

    /** Where a loader's list starts: the folder chosen in Preferences if the file is in it, so its
        whole tree is there, otherwise the file's own folder. With no file, the chosen folder. */
    static juce::File root (const juce::File& file, const juce::File& chosen)
    {
        if (file == juce::File() || ! file.getParentDirectory().isDirectory())
            return chosen;
        if (chosen.isDirectory() && file.isAChildOf (chosen))
            return chosen;
        return file.getParentDirectory();
    }

private:
    /** A folder on disk, however it was reached. */
    struct Identity
    {
        dev_t device;
        ino_t number;
        bool operator== (const Identity& other) const noexcept { return device == other.device && number == other.number; }
    };

    struct Contents
    {
        juce::Array<juce::File> files, folders;
        Identity identity {};
    };

    static juce::StringArray extensionsOf (const juce::String& wildcard)
    {
        auto extensions = juce::StringArray::fromTokens (wildcard, ";", "");
        for (auto& e : extensions)
            e = e.fromLastOccurrenceOf (".", false, false).trim();
        return extensions;
    }

    /** What's in one folder, sorted. */
    static Contents read (const juce::File& folder, const juce::StringArray& extensions, bool withFolders)
    {
        Contents contents;
        auto* const directory = opendir (folder.getFullPathName().toRawUTF8());
        if (directory == nullptr)
            return contents;

        struct Entry
        {
            juce::String name, fileName;
        };
        std::vector<Entry> files, folders;

        if (struct stat info; fstat (dirfd (directory), &info) == 0)
            contents.identity = { info.st_dev, info.st_ino };

        while (const auto* entry = readdir (directory))
        {
            if (entry->d_name[0] == '.')    // e.g. the "._" files macOS leaves on other disks
                continue;

            bool isFolder = entry->d_type == DT_DIR, isFile = entry->d_type == DT_REG;
            if (! isFolder && ! isFile)
            {
                // A link, or a disk that doesn't say: what it leads to
                struct stat info;
                if (fstatat (dirfd (directory), entry->d_name, &info, 0) != 0)
                    continue;
                isFolder = S_ISDIR (info.st_mode);
                isFile = S_ISREG (info.st_mode);
            }

            if (isFolder && withFolders)
            {
                const auto name = nameOf (entry->d_name);
                folders.push_back ({ name, name });
            }
            else if (isFile)
            {
                const auto* const dot = std::strrchr (entry->d_name, '.');
                if (dot == nullptr || ! extensions.contains (juce::String::fromUTF8 (dot + 1), true))
                    continue;
                const auto name = nameOf (entry->d_name);
                files.push_back ({ name.upToLastOccurrenceOf (".", false, false), name });
            }
        }
        closedir (directory);

        const auto parent = juce::File::addTrailingSeparator (folder.getFullPathName());
        const auto addSorted = [&parent] (std::vector<Entry>& entries, juce::Array<juce::File>& result)
        {
            std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
            {
                const int byName = a.name.compareNatural (b.name);
                return byName != 0 ? byName < 0 : a.fileName.compareNatural (b.fileName) < 0;
            });
            result.ensureStorageAllocated ((int) entries.size());
            for (const auto& e : entries)
                result.add (juce::File::createFileWithoutCheckingPath (parent + e.fileName));
        };
        addSorted (files, contents.files);
        addSorted (folders, contents.folders);
        return contents;
    }

    /** As JUCE gives file names, so a file here is the one a file chooser gives. */
    static juce::String nameOf (const char* utf8)
    {
        const auto name = juce::String::fromUTF8 (utf8);
        return juce::CharPointer_ASCII::isValidString (utf8, std::numeric_limits<int>::max()) ? name : name.convertToPrecomposedUnicode();
    }

    static FileTree scan (const juce::File& folder, const juce::StringArray& extensions, const ShouldStop& shouldStop, std::vector<Identity>& above)
    {
        FileTree tree;
        tree.folder = folder;
        if (shouldStop != nullptr && shouldStop())
            return tree;

        auto contents = read (folder, extensions, true);
        if (std::find (above.begin(), above.end(), contents.identity) != above.end())
            return tree;

        tree.files = std::move (contents.files);
        if ((int) above.size() >= maxDepth)
            return tree;

        above.push_back (contents.identity);
        for (const auto& sub : contents.folders)
            if (auto child = scan (sub, extensions, shouldStop, above); ! child.isEmpty())
                tree.folders.push_back (std::move (child));
        above.pop_back();
        return tree;
    }
};
