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

namespace HelpBookManager
{
    /** Opens Curve Help in macOS's help viewer. Curve needs to be in /Applications,
        as the viewer can't read a book from elsewhere.
    */
    void showHelp();

    /** Opens Curve Help at an anchor, e.g. an effect's entry (see Curve::EffectHelp), or at
        its first page if there's no such anchor. */
    void showHelp (const juce::String& anchor);
}
