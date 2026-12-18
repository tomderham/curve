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

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include <JuceHeader.h>
#include "HelpBookManager.h"

#import <AppKit/AppKit.h>

namespace HelpBookManager
{
    void showHelp()
    {
        juce::Process::makeForegroundProcess();
        [NSApp showHelp: nil];
    }

    void showHelp (const juce::String& anchor)
    {
        NSString* book = [[NSBundle mainBundle] objectForInfoDictionaryKey: @"CFBundleHelpBookName"];
        NSString* name = [NSString stringWithUTF8String: anchor.toRawUTF8()];

        if (book == nil || name == nil || anchor.isEmpty())
        {
            showHelp();
            return;
        }

        juce::Process::makeForegroundProcess();
        [[NSHelpManager sharedHelpManager] openHelpAnchor: name inBook: book];
    }
}
