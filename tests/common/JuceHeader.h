/*  Stands in for the JuceHeader.h the app's build generates, for tests that build Curve's own
    sources against JUCE's audio modules without its UI (see juce_modules.sh). The bindings in
    InternalParameter.h, which need the UI, are left out, as JUCE_MODULE_AVAILABLE_juce_gui_basics
    isn't defined.
*/
#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

using namespace juce;
