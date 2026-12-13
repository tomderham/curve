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

/** What Music and Spotify announce, so Music Remote asks them what's playing when it changes,
    rather than starting a script every second to find out. */
namespace MusicAppNotifications
{
    /** Calls onChange on the message thread whenever Music or Spotify says what's playing has
        changed (a track starting, playing, pausing or stopping), and when either opens or quits.
        Until the returned token is destroyed. */
    std::shared_ptr<void> observe (std::function<void()> onChange);
}
