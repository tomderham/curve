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

#include <optional>
#include <string>

/** Moving Curve to the Applications folder when it's opened from somewhere it can't stay.

    Opened from its disk image, Curve stops working once the disk image is ejected, can't open at
    login and can't show Curve Help. A downloaded app opened from where it was saved, e.g. the
    Downloads folder, is run by macOS from a temporary read-only copy (App Translocation), with the
    same trouble. Curve offers to move itself before anything else starts. */
namespace ApplicationsFolder
{
    struct Misplaced
    {
        std::string bundlePath;      // the app to move: on the disk image, or where it was downloaded to
        std::string diskImageVolume; // the disk image's volume, to eject once moved; empty if not on one
    };

    /** The running app's bundle. */
    std::string getRunningBundlePath();

    /** Where Curve runs from, if it shouldn't stay there. Nothing when it's in an Applications
        folder, or anywhere else it can stay, e.g. a writable external drive or a build folder. */
    std::optional<Misplaced> findMisplaced (const std::string& runningBundlePath);

    /** Puts the app into destinationFolder, replacing (to the Trash) an app of the same name
        there: copied from a disk image, moved from anywhere else. It no longer needs the "opened
        from the internet" check, as it's the copy that was already opened. Returns the installed
        app's path, or an empty path with errorMessage set. */
    std::string install (const Misplaced&, const std::string& destinationFolder, std::string& errorMessage);

    /** Once the process waitForPid has quit, opens the app at appPath, then ejects the volume, if
        one is given. Runs in a separate process, so it carries on after Curve quits. False if
        that process couldn't be started. */
    bool openOnceQuit (int waitForPid, const std::string& appPath, const std::string& volumeToEject);
}
