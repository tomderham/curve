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

/*  How Curve starts its helper: with its own process ID, the buffer size and the output device's UID
    as arguments, and the shared LoopbackRing open as ringFile.
*/
namespace LoopbackHelper
{
    // The program's file in the app's Helpers folder, so its name in Activity Monitor. As in CMakeLists.txt
    constexpr const char* name = "Curve Loopback Helper";
    constexpr int ringFile = 3;
}
