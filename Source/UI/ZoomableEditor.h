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

namespace Curve
{

/**
    An editor of one of Curve's plug-ins that knows the size at which all of its controls show at
    their normal size. Zooming its window (the green title-bar button) takes it to that size, and
    zooming it again takes it back to the size it was.
*/
class ZoomableEditor
{
public:
    virtual ~ZoomableEditor() = default;

    /** The editor's size with all of its controls showing, at their normal size. */
    virtual juce::Point<int> getZoomSize() const = 0;
};

}
