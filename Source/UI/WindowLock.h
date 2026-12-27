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

/** A window that can be locked in place, for what's in it to ask, e.g. the Score Viewer, which hides
    its toolbar while it is. The preset's windows and the master's each have a lock of their own (see
    PluginGraph::setPluginWindowPositionsLocked()). */
struct LockableWindow
{
    virtual ~LockableWindow() = default;
    virtual bool isLocked() const = 0;
};
