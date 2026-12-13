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

#include "ApplicationsFolder.h"

#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <sys/xattr.h>
#include <fts.h>

namespace ApplicationsFolder
{
    namespace
    {
        // Where macOS really keeps an app it runs from a temporary copy (App Translocation), or
        // nil if it runs the app where it is. Looked up at run time: these are in Security, but
        // not in every SDK's headers
        NSURL* findTranslocatedOriginal (NSURL* bundle)
        {
            using IsTranslocated = Boolean (*) (CFURLRef, bool*, CFErrorRef*);
            using CreateOriginal = CFURLRef (*) (CFURLRef, CFErrorRef*);

            static const auto isTranslocated = (IsTranslocated) dlsym (RTLD_DEFAULT, "SecTranslocateIsTranslocatedURL");
            static const auto createOriginal = (CreateOriginal) dlsym (RTLD_DEFAULT, "SecTranslocateCreateOriginalPathForURL");

            if (isTranslocated == nullptr || createOriginal == nullptr)
                return nil;

            bool translocated = false;

            if (! isTranslocated ((CFURLRef) bundle, &translocated, nullptr) || ! translocated)
                return nil;

            return [(NSURL*) createOriginal ((CFURLRef) bundle, nullptr) autorelease];
        }

        bool isInAnApplicationsFolder (NSURL* bundle)
        {
            NSString* parent = bundle.URLByDeletingLastPathComponent.URLByStandardizingPath.path;

            for (NSURL* folder in [NSFileManager.defaultManager URLsForDirectory: NSApplicationDirectory
                                                                       inDomains: NSAllDomainsMask])
                if ([folder.URLByStandardizingPath.path isEqualToString: parent])
                    return true;

            return false;
        }

        // A disk image Curve comes on is mounted read-only under /Volumes. A writable volume, such
        // as an external drive, is somewhere Curve can stay
        NSString* findDiskImageVolume (NSURL* bundle)
        {
            if (! [bundle.path hasPrefix: @"/Volumes/"])
                return nil;

            NSNumber* readOnly = nil;
            NSURL* volume = nil;

            if (! [bundle getResourceValue: &readOnly forKey: NSURLVolumeIsReadOnlyKey error: nil] || ! readOnly.boolValue)
                return nil;

            if (! [bundle getResourceValue: &volume forKey: NSURLVolumeURLKey error: nil] || volume == nil)
                return nil;

            return volume.path;
        }

        void removeQuarantine (NSString* path)
        {
            char* paths[] = { const_cast<char*> (path.fileSystemRepresentation), nullptr };

            if (auto* tree = fts_open (paths, FTS_PHYSICAL | FTS_NOCHDIR, nullptr))
            {
                while (auto* entry = fts_read (tree))
                    if (entry->fts_info != FTS_DP)
                        removexattr (entry->fts_accpath, "com.apple.quarantine", XATTR_NOFOLLOW);

                fts_close (tree);
            }
        }

        NSString* _Nonnull toNSString (const std::string& text)
        {
            NSString* converted = [NSString stringWithUTF8String: text.c_str()];
            return converted != nil ? converted : @"";
        }

        NSString* _Nonnull pathOf (NSURL* url)
        {
            NSString* path = url.path;
            return path != nil ? path : @"";
        }

        std::string toString (NSString* text)
        {
            const char* utf8 = text.UTF8String;
            return utf8 != nullptr ? std::string (utf8) : std::string();
        }

        std::string describe (NSError* error)
        {
            return error != nil ? toString (error.localizedDescription) : std::string();
        }
    }

    std::string getRunningBundlePath()
    {
        return toString (NSBundle.mainBundle.bundleURL.path);
    }

    std::optional<Misplaced> findMisplaced (const std::string& runningBundlePath)
    {
        @autoreleasepool
        {
            NSURL* running = [NSURL fileURLWithPath: toNSString (runningBundlePath)];
            NSURL* original = findTranslocatedOriginal (running);
            NSURL* bundle = original != nil ? original : running;

            if (isInAnApplicationsFolder (bundle))
                return std::nullopt;

            Misplaced misplaced;
            misplaced.bundlePath = toString (bundle.path);

            if (NSString* volume = findDiskImageVolume (bundle))
            {
                misplaced.diskImageVolume = toString (volume);
                return misplaced;
            }

            // Run from a temporary copy, e.g. opened in the Downloads folder: moved, it runs as it is
            if (original != nil)
                return misplaced;

            return std::nullopt;
        }
    }

    std::string install (const Misplaced& misplaced, const std::string& destinationFolder, std::string& errorMessage)
    {
        @autoreleasepool
        {
            auto* files = NSFileManager.defaultManager;
            NSURL* source = [NSURL fileURLWithPath: toNSString (misplaced.bundlePath)];
            NSURL* folder = [NSURL fileURLWithPath: toNSString (destinationFolder) isDirectory: YES];
            NSURL* destination = [folder URLByAppendingPathComponent: pathOf (source).lastPathComponent];
            NSError* error = nil;
            NSURL* trashed = nil;

            if ([files fileExistsAtPath: pathOf (destination)]
                && ! [files trashItemAtURL: destination resultingItemURL: &trashed error: &error])
            {
                errorMessage = "The copy of Curve already in " + destinationFolder + " couldn't be moved to the Trash. " + describe (error);
                return {};
            }

            const bool copied = misplaced.diskImageVolume.empty()
                                    ? [files moveItemAtURL: source toURL: destination error: &error]
                                    : [files copyItemAtURL: source toURL: destination error: &error];

            if (! copied)
            {
                errorMessage = describe (error);

                // The copy that was there put back, so a failed install doesn't leave none: what
                // a failed copy left behind goes first
                if (trashed != nil)
                {
                    if ([files fileExistsAtPath: pathOf (destination)])
                        [files removeItemAtURL: destination error: nil];

                    if (! [files moveItemAtURL: trashed toURL: destination error: nil])
                        errorMessage += " The copy of Curve that was in " + destinationFolder + " is in the Trash.";
                }

                return {};
            }

            removeQuarantine (pathOf (destination));
            return toString (destination.path);
        }
    }

    bool openOnceQuit (int waitForPid, const std::string& appPath, const std::string& volumeToEject)
    {
        @autoreleasepool
        {
            // From / rather than Curve's own folder, or the disk image would be kept busy
            NSString* script = @"while /bin/kill -0 \"$0\" 2>/dev/null; do /bin/sleep 0.2; done; "
                               @"/usr/bin/open \"$1\"; "
                               @"if [ -n \"$2\" ]; then /usr/sbin/diskutil eject \"$2\" >/dev/null 2>&1; fi";

            auto* task = [[[NSTask alloc] init] autorelease];
            task.executableURL = [NSURL fileURLWithPath: @"/bin/sh"];
            task.arguments = @[ @"-c", script,
                                [NSString stringWithFormat: @"%d", waitForPid],
                                toNSString (appPath),
                                toNSString (volumeToEject) ];
            task.currentDirectoryURL = [NSURL fileURLWithPath: @"/"];
            task.standardInput = NSFileHandle.fileHandleWithNullDevice;
            task.standardOutput = NSFileHandle.fileHandleWithNullDevice;
            task.standardError = NSFileHandle.fileHandleWithNullDevice;
            return [task launchAndReturnError: nil];
        }
    }
}
