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

#import <AppKit/AppKit.h>

#include "MusicAppNotifications.h"

namespace MusicAppNotifications
{
    namespace
    {
        struct Observers
        {
            std::shared_ptr<std::function<void()>> callback;
            NSMutableArray* distributed = [[NSMutableArray alloc] init];
            NSMutableArray* workspace = [[NSMutableArray alloc] init];

            ~Observers()
            {
                *callback = nullptr; // a notification already queued on the main queue does nothing

                for (id observer in distributed)
                    [[NSDistributedNotificationCenter defaultCenter] removeObserver: observer];

                for (id observer in workspace)
                    [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver: observer];

                [distributed release];
                [workspace release];
            }
        };
    }

    std::shared_ptr<void> observe (std::function<void()> onChange)
    {
        auto observers = std::make_shared<Observers>();
        observers->callback = std::make_shared<std::function<void()>> (std::move (onChange));

        // The block keeps the callback holder, not the observers, which empty it as they go
        auto holder = observers->callback;
        const auto call = ^(NSNotification*) { if (*holder != nullptr) (*holder)(); };

        // What each app posts as a track starts, plays, pauses or stops
        for (NSString* name in @[ @"com.apple.Music.playerInfo", @"com.spotify.client.PlaybackStateChanged" ])
            [observers->distributed addObject: [[NSDistributedNotificationCenter defaultCenter] addObserverForName: name
                                                                                                           object: nil
                                                                                                            queue: [NSOperationQueue mainQueue]
                                                                                                       usingBlock: call]];

        // Opening and quitting, which neither announces itself
        const auto ifMusicApp = ^(NSNotification* notification)
        {
            NSRunningApplication* app = [[notification userInfo] objectForKey: NSWorkspaceApplicationKey];
            NSString* bundleID = [app bundleIdentifier];

            if ([bundleID isEqualToString: @"com.apple.Music"] || [bundleID isEqualToString: @"com.spotify.client"])
                call (notification);
        };

        for (NSString* name in @[ NSWorkspaceDidLaunchApplicationNotification, NSWorkspaceDidTerminateApplicationNotification ])
            [observers->workspace addObject: [[[NSWorkspace sharedWorkspace] notificationCenter] addObserverForName: name
                                                                                                             object: nil
                                                                                                              queue: [NSOperationQueue mainQueue]
                                                                                                         usingBlock: ifMusicApp]];

        return observers;
    }
}
