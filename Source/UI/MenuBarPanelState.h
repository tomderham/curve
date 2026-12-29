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
#include "LatencyText.h"

//==============================================================================
/** What the menu bar panel shows, and what it can ask for, without the rest of Curve, so the
    AppKit side (MenuBarPanel.mm) needn't include the graph. MenuBarPanelModel provides both. */
namespace MenuBarPanelState
{
    struct Preset
    {
        juce::String name;
        juce::File file;
        bool isCurrent = false;
        std::optional<juce::Colour> groupColour; // Scenes of a group share a colour
        juce::String group;                       // The group's name, for a scene with others
        juce::String shortcut;                    // e.g. "1", "⌥3"
        int keySlot = -1;                         // Which key selects it (see PresetSlots), -1 if none
        bool isKeyAssigned = false;               // Its own, rather than from its place in the order
    };

    struct Plugin
    {
        juce::uint32 id = 0; // The node's ID
        juce::String label;
        bool canBypass = false, isBypassed = false, isMuted = false;
        bool canTurnOff = false; // Passes nothing on, e.g. a Meter, so it's on or off (muted) instead
        bool hasEditor = false, isWindowOpen = false, isWindowKeptOnTop = false;
        bool isMeter = false; // One of Curve's Meter plug-ins, whose level the panel can show
        int meterMode = 0;    // What its window shows (see MeterReading::Mode)
        bool isTuner = false;      // One of Curve's Tuner plug-ins, whose reading the panel can show
        bool isTunerMuted = false; // Its footswitch, which mutes what it passes on while tuning
        bool tunerHasStrings = false; // An instrument picked, whose strings it shows
        bool tunerHasOutput = true;   // Inline, so its footswitch has something to mute; not as a branch
        juce::String toolName; // For one of Curve's tools, which it is, whatever it's been renamed
        bool isInMaster = false; // The master's, listed after the preset's under a Master heading
    };

    struct State
    {
        juce::Array<Preset> presets;
        bool isPresetModified = false;

        // The master's presets (see MasterChain.h): a column beside the presets, only while the
        // loaded preset has a Master node, which sends to the master
        bool showsMaster = false;
        juce::Array<Preset> masterPresets;
        bool isMasterModified = false;

        std::vector<Plugin> plugins;
        std::vector<Plugin> tools; // Curve's tools, with no audio, e.g. the Transport: shown apart, in their order

        juce::String deviceName; // Empty if there's no audio device
        juce::String releasedDeviceName; // The interface Curve let go of while idle, if it has

        // What keeps Curve from hearing what it should, e.g. macOS not allowing it the microphone,
        // with a button that fixes it (see AudioProblems). Empty if there's nothing
        juce::String audioProblem, audioProblemDetail, audioProblemFix;
        int audioProblemFixID = 0; // which fix that is, for fixAudioProblem
        double sampleRate = 0.0;
        int bufferSize = 0;
        Curve::LatencyText::Latency latency; // the plug-ins', in the preset and the master

        // What the volume slider sets (see VolumeKeyManager::getVolumeControl()): Curve's own volume,
        // in steps, or the interface's, 0 to 1
        enum class VolumeKind { none, curve, interface };
        VolumeKind volumeKind = VolumeKind::none;
        int volumeSteps = 0, maxVolumeSteps = 64;
        bool isVolumeMuted = false;
        float interfaceVolume = 0.0f;
        juce::String volumeDescription; // e.g. "-11.9 dB", "60%"

        bool isEditorShowing = false;
        bool isEditorInView = false; // Showing, and not on another Space or mostly behind other windows

        // The preset's tempo and transport (see HostTransport)
        double tempo = 120.0;
        juce::String timeSignature = "4/4";
        bool isTransportPlaying = false;

        int numPluginWindows = 0;          // Open, shown or hidden
        bool arePluginWindowsHidden = false;
        bool arePluginWindowPositionsLocked = false;
        bool arePluginWindowsLeftFree = false; // New ones, while the rest are locked
        bool hasWindowLayout = false; // A saved preset, whose window layout its windows can be put back to

        // The output switches (see OutputMonitor), and Bypass All (see PluginGraph::setBypassingAll())
        bool isBypassingAll = false, isMuted = false, isDimmed = false, isMono = false;
    };

    enum class OutputSwitch { bypassAll, mute, dim, mono };

    /** What a Meter plug-in measures, as its window shows it: levels, VU or loudness. */
    struct MeterReading
    {
        enum class Mode { levels, vu, loudness, spectrum, stereo };   // The last two show as levels
        Mode mode = Mode::levels;
        int numChannels = 2;
        float peak[2] {}, truePeak[2] {}, rms[2] {}, vu[2] {}; // Linear: peaks since the last reading
        float correlation = 0.0f;                   // -1 to +1
        bool over[2] {};                            // Gone over full scale, since its window cleared it
        int vuReferenceDb = -18;                    // The dBFS that reads 0 VU
        float momentary = -200.0f, shortTerm = -200.0f, integrated = -200.0f; // LUFS; -200 for none yet
        bool isValid = false;
    };

    /** What a Tuner plug-in reads: the note, and how far off it is. */
    struct TunerReading
    {
        bool isValid = false;
        bool isShown = false;       // A note to show, live or held after it's stopped
        bool isHeld = false;        // The last note, held for a while after it's stopped
        bool isSettling = false;    // Just plucked: roughly, until the reading settles
        bool isInTune = false;
        bool isMuted = false;       // Its footswitch, which may be changed from its window meanwhile
        juce::String note;          // e.g. "E", "F♯"
        int octave = 0;
        double cents = 0.0, hz = 0.0;
        int string = -1;            // Which string it's read as, with an instrument picked
        juce::StringArray strings;  // The strings' notes, low to high, e.g. "E2"
        std::vector<double> stringCents; // Each string's last steady reading, NaN until it has one
    };

    class Source
    {
    public:
        virtual ~Source() = default;

        virtual State getState() const = 0;

        /** As getState(), but only the volume, the output switches, and the tempo and transport,
            which change while the panel's open, e.g. from the volume keys or MIDI */
        virtual State getLiveState() const = 0;

        /** Starts or stops telling onChange about changes, once per batch. */
        virtual void setListening (bool) = 0;
        std::function<void()> onChange;

        virtual void loadPreset (const juce::File&) = 0;
        virtual void loadMasterPreset (const juce::File&) = 0;

        /** Gives a preset a key (see PresetSlots), taking it from any other; -1 for automatic. */
        virtual void assignKey (const juce::File&, int keySlot) = 0;
        virtual void saveAsPreset() = 0;
        virtual void setBypassed (juce::uint32 nodeID, bool) = 0;
        virtual void setMuted (juce::uint32 nodeID, bool) = 0;
        virtual void toggleEditor (juce::uint32 nodeID) = 0; // Opens or closes the plug-in's window
        virtual void hideFromPanel (juce::uint32 nodeID) = 0;
        virtual void setVolume (int steps, bool muted) = 0;
        virtual void setInterfaceVolume (float) = 0;
        virtual void toggleGraphEditor() = 0;
        virtual void togglePluginWindows() = 0;
        virtual void restoreWindowLayout() = 0;
        virtual void setOutputSwitch (OutputSwitch, bool) = 0;

        /** The output's peak levels since the last read, 0 to 1, while metering is on. */
        virtual void setMetering (bool) = 0;

        /** Whether the Meter and Tuner plug-ins in the plug-in list measure for the panel, apart
            from the output meter, which may not be shown. */
        virtual void setPluginMetering (bool) = 0;
        virtual void readOutputPeaks (float& left, float& right) = 0;

        /** A Meter plug-in's measurements, while metering is on. Each call takes the peaks since the last. */
        virtual MeterReading readMeter (juce::uint32 nodeID) = 0;

        /** A Tuner plug-in's reading, while metering is on, and its footswitch. */
        virtual TunerReading readTuner (juce::uint32 nodeID) = 0;
        virtual void setTunerMuted (juce::uint32 nodeID, bool) = 0;

        virtual void setTempo (double bpm) = 0;
        virtual void tapTempo() = 0;
        virtual void setTimeSignature (const juce::String&) = 0; // e.g. "3/4"
        virtual void setTransportPlaying (bool) = 0;
        virtual void setWindowKeptOnTop (juce::uint32 nodeID, bool) = 0;
        virtual void togglePluginWindowLock() = 0;
    };
}
