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
#include <vector>

juce::PropertiesFile* getUserSettings();

//==============================================================================
/**
    The apps Interface Loopback (In) leaves out: they play straight to the output interface, as if
    Curve weren't running. One list for all of Curve, as every node reads the same tap.

    Saved by bundle ID, so an app is left out whenever it's opened. Its name is kept too, for when it
    isn't on this Mac any more.
*/
namespace LoopbackLeftOutApps
{
    struct App
    {
        juce::String bundleID, name;
    };

    inline constexpr const char* settingsKey = "loopbackLeftOutApps";

    inline std::vector<App> get()
    {
        std::vector<App> apps;

        if (auto* settings = getUserSettings())
            if (const auto xml = settings->getXmlValue (settingsKey))
                for (const auto* e : xml->getChildWithTagNameIterator ("APP"))
                    if (const auto id = e->getStringAttribute ("id"); id.isNotEmpty())
                        apps.push_back ({ id, e->getStringAttribute ("name", id) });

        return apps;
    }

    inline juce::StringArray getBundleIDs()
    {
        juce::StringArray ids;
        for (const auto& app : get())
            ids.add (app.bundleID);
        return ids;
    }

    /** Only saves it: OutputInterfaceLoopbackNode::updateLeftOutApps() applies it. */
    inline void set (const std::vector<App>& apps)
    {
        auto* settings = getUserSettings();
        if (settings == nullptr)
            return;

        juce::XmlElement xml ("APPS");
        for (const auto& app : apps)
        {
            auto* e = xml.createNewChildElement ("APP");
            e->setAttribute ("id", app.bundleID);
            e->setAttribute ("name", app.name);
        }

        settings->setValue (settingsKey, &xml);
        settings->saveIfNeeded();
    }
}
