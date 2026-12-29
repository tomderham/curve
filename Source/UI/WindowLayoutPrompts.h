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
#include "../Plugins/PluginGraph.h"

/** Offers to save the windows as they are now as the preset's window layout, which saving the preset
    doesn't do by itself, so that arranging them isn't lost. Turned down either way, neither asks again
    until the preset's next loaded.
*/
namespace Curve::WindowLayoutPrompts
{
    inline juce::String quoted (const juce::String& name)
    {
        return juce::String::fromUTF8 ("\xe2\x80\x9c") + name + juce::String::fromUTF8 ("\xe2\x80\x9d");
    }

    inline juce::String describeNotAskingAgain (const juce::String& button)
    {
        return "If you choose " + button + ", Curve won't ask again until you next load this preset. To save the layout "
               "yourself, use the window layout button beside the lock in the editor.";
    }

    /** Before saving over a preset: calls save with whether to save the window layout too, at once if
        there's nothing to ask, and not at all if it's cancelled. */
    inline void askBeforeSaving (PluginGraph& graph, std::function<void (bool withWindowLayout)> save)
    {
        if (! graph.shouldAskToSaveWindowLayout())
        {
            save (false);
            return;
        }

        const auto file = graph.getFile();
        const auto options = juce::MessageBoxOptions()
                                 .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                 .withTitle ("Save the Window Layout Too?")
                                 .withMessage ("The plug-in windows have changed compared to the saved preset "
                                               + quoted (file.getFileNameWithoutExtension())
                                               + ". Do you want to save this window layout with the preset?\n\n"
                                               + describeNotAskingAgain ("Save Preset Only"))
                                 .withButton ("Save Preset and Layout")
                                 .withButton ("Save Preset Only")
                                 .withButton ("Cancel");

        juce::Process::makeForegroundProcess();

        // Buttons are numbered from 0
        juce::NativeMessageBox::showAsync (options, [weakGraph = juce::WeakReference<PluginGraph> (&graph), file,
                                                     generation = graph.getGraphGeneration(), save] (int button)
        {
            auto* g = weakGraph.get();

            // Not if another preset was loaded, e.g. by MIDI, while it was asking
            if (g == nullptr || g->getGraphGeneration() != generation || g->getFile() != file || (button != 0 && button != 1))
                return;

            if (button == 1)
                g->stopAskingToSaveWindowLayout();

            save (button == 0);
        });
    }

    /** Locks or unlocks the plug-in windows, as the user asks to. Locking them usually means they're
        arranged, so if they aren't as in the saved layout, it offers to save them, with the lock but
        nothing else. Locking them while they're locked already locks those left free (see
        PluginGraph::hasPluginWindowsLeftFree()). */
    inline void setLocked (PluginGraph& graph, bool shouldLock)
    {
        const bool wasLocked = graph.arePluginWindowsLocked();

        if (shouldLock == wasLocked && ! (shouldLock && graph.hasPluginWindowsLeftFree()))
            return;

        if (! shouldLock || graph.getNumPluginWindows() == 0 || ! graph.shouldAskToSaveWindowLayout())
        {
            graph.setPluginWindowPositionsLocked (shouldLock);
            return;
        }

        // Only a change to the preset once it isn't saved with the layout
        graph.setPluginWindowPositionsLocked (true, false);

        const auto file = graph.getFile();
        const auto options = juce::MessageBoxOptions()
                                 .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                 .withTitle ("Save the Window Layout?")
                                 .withMessage ("The plug-in windows are locked. Save them as they are now to "
                                               + quoted (file.getFileNameWithoutExtension())
                                               + ", so they open like this next time?\n\n"
                                                 "This saves only the window layout and the lock. It doesn't save other changes, such "
                                                 "as plug-ins you've added or their settings: save the preset for those.\n\n"
                                               + describeNotAskingAgain ("Don't Save"))
                                 .withButton ("Save Layout Only")
                                 .withButton ("Don't Save");

        juce::Process::makeForegroundProcess();

        juce::NativeMessageBox::showAsync (options, [weakGraph = juce::WeakReference<PluginGraph> (&graph), file, wasLocked,
                                                     generation = graph.getGraphGeneration()] (int button)
        {
            auto* g = weakGraph.get();

            if (g == nullptr || g->getGraphGeneration() != generation || g->getFile() != file)
                return;

            if (button == 0)
            {
                const auto result = g->saveWindowLayout (true);

                if (result.wasOk())
                    return;

                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                             "Couldn't Save Window Layout", result.getErrorMessage());
            }
            else
            {
                g->stopAskingToSaveWindowLayout();
            }

            if (! wasLocked)
                g->changed(); // the lock, which isn't saved
        });
    }

    /** What the lock's button and menu items do: locks the windows, or those left free if the rest are
        locked, or unlocks them if they're all locked. */
    inline void toggleLock (PluginGraph& graph)
    {
        setLocked (graph, ! graph.arePluginWindowsLocked() || graph.hasPluginWindowsLeftFree());
    }

    /** The menu items' name: ticked while the windows are all locked. */
    inline const char* getLockItemName (bool someLeftFree)
    {
        return someLeftFree ? "Lock New Plug-in Windows Too" : "Lock Plug-in Windows for This Preset";
    }
}
