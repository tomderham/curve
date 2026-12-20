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

/*  A node that starts sound by itself (a Player's Play, a recorder's Record) asks for the interface
    back, in case it was released while idle: until then nothing is processed, so the node would
    seem stuck. The app sets the handler at startup (the idle release's resume); without one, as in
    the nodes' own tests, asking does nothing. Ask from any thread: the handler runs on the message
    thread.
*/
namespace Curve::AudioWake
{
inline std::function<void()>& handler()
{
    static std::function<void()> h;
    return h;
}

inline void request()
{
    // The handler's only looked at on the message thread, which sets it, and clears it as Curve quits
    const auto run = [] { if (handler() != nullptr) handler()(); };

    if (juce::MessageManager::existsAndIsCurrentThread())
        run();
    else
        juce::MessageManager::callAsync (run);
}
}
