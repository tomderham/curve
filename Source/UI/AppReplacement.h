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
#include <sys/stat.h>

/** Whether Curve's app was replaced on disk while it runs, as by a rebuild or an install over it.

    macOS checks the app on disk when Curve opens an input or the loopback tap: replaced, it no
    longer matches the Curve that's running, so macOS treats that as a new app and asks about the
    microphone again, blocking the thread that opened it (usually the message thread) until it's
    answered, and asks again each time. Once replaced, inputs and the tap aren't reopened, and
    Curve says to reopen it. */
namespace AppReplacement
{
    namespace Detail
    {
        struct Identity
        {
            bool exists = false;
            dev_t device = 0;
            ino_t inode = 0;
            off_t size = 0;
            timespec modified {};
            timespec signatureModified {};

            bool operator== (const Identity& other) const
            {
                return exists == other.exists && device == other.device && inode == other.inode
                    && size == other.size
                    && modified.tv_sec == other.modified.tv_sec && modified.tv_nsec == other.modified.tv_nsec
                    && signatureModified.tv_sec == other.signatureModified.tv_sec
                    && signatureModified.tv_nsec == other.signatureModified.tv_nsec;
            }
        };

        inline Identity read()
        {
            static const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
            static const auto signature = executable.getParentDirectory().getSiblingFile ("_CodeSignature")
                                                    .getChildFile ("CodeResources");
            Identity identity;
            struct stat info {};

            if (::stat (executable.getFullPathName().toRawUTF8(), &info) == 0)
            {
                identity.exists = true;
                identity.device = info.st_dev;
                identity.inode = info.st_ino;
                identity.size = info.st_size;
                identity.modified = info.st_mtimespec;
            }

            if (::stat (signature.getFullPathName().toRawUTF8(), &info) == 0)
                identity.signatureModified = info.st_mtimespec;

            return identity;
        }

        inline const Identity& atLaunch()
        {
            static const Identity identity = read();
            return identity;
        }

        inline std::atomic<bool> replaced { false };
        inline std::atomic<bool> told { false };
    }

    /** Remembers the app as it is at launch: from the start of initialise(). */
    inline void remember() { (void) Detail::atLaunch(); }

    /** True once the app on disk differs from the one Curve launched from; stays true. Any thread. */
    inline bool wasReplaced()
    {
        if (Detail::replaced.load (std::memory_order_relaxed))
            return true;

        if (Detail::read() == Detail::atLaunch())
            return false;

        Detail::replaced.store (true, std::memory_order_relaxed);
        return true;
    }

    /** For anything about to open an input or the tap: true if it shouldn't, as the app was replaced,
        and then, the first time, says to reopen Curve. Any thread. */
    inline bool holdIfReplaced()
    {
        if (! wasReplaced())
            return false;

        if (! Detail::told.exchange (true))
        {
            DBG ("Curve was replaced on disk: inputs and the loopback tap aren't reopened");

            juce::MessageManager::callAsync ([]
            {
                juce::NativeMessageBox::showMessageBoxAsync (
                    juce::MessageBoxIconType::WarningIcon, "Reopen Curve",
                    "Curve was updated while it was running. Quit and reopen it to use audio inputs and "
                    "system audio again.\n\nUntil then, Curve leaves them closed, as macOS would ask for "
                    "permission again each time they're opened.");
            });
        }

        return true;
    }
}
