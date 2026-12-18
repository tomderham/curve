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

// The entry point of one Curve FX plug-in. fx/CMakeLists.txt builds this file once per
// effect, naming the effect's class and header.

#include "CurveFxPlugin.h"
#include CURVE_FX_NODE_HEADER

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CurveFxProcessor<CURVE_FX_NODE_CLASS>();
}

//==============================================================================
// Curve's app defines this for its settings. The plug-ins keep their own file, never Curve's:
// Curve may be running and writing its own at the same time. Only a few effects use it, e.g.
// to remember a folder.
juce::PropertiesFile* getUserSettings();

juce::PropertiesFile* getUserSettings()
{
    static juce::PropertiesFile settings ([]
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Curve FX";
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName = "Curve FX";
        return options;
    }());

    return &settings;
}
