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

//==============================================================================
/** A MIDI message that a mapping responds to: a CC, a note or a program change. */
struct MidiTrigger
{
    enum class Type { controller, note, programChange };

    Type type = Type::controller;
    int channel = 1;    // 1..16, or 0 for any channel
    int number = 0;     // CC number, note number or program number

    /** Builds a trigger from a CC, note on/off or program change; nullopt for anything else. */
    static std::optional<MidiTrigger> fromMessage (const MidiMessage&);

    bool matches (const MidiMessage&) const;

    /** e.g. "CC 21 · Ch 1" */
    String describe() const;

    bool operator== (const MidiTrigger& other) const
    {
        return type == other.type && channel == other.channel && number == other.number;
    }

    bool operator!= (const MidiTrigger& other) const { return ! operator== (other); }
};

//==============================================================================
/** What a mapping controls. */
struct MidiMappingTarget
{
    enum class Kind { parameter, bypass, nextPreset, previousPreset, mute, tempo, tapTempo, transport, pluginWindows,
                      outputMono, outputDim, outputMute, windowLayout, nextMasterPreset, previousMasterPreset };

    Kind kind = Kind::parameter;
    AudioProcessorGraph::NodeID nodeID;
    String paramID;         // preferred: stable across plugin versions
    int paramIndex = -1;    // fallback when the parameter has no ID

    static MidiMappingTarget forParameter (AudioProcessorGraph::NodeID, const AudioProcessor&, int paramIndex);
    static MidiMappingTarget forBypass (AudioProcessorGraph::NodeID);
    static MidiMappingTarget forMute (AudioProcessorGraph::NodeID);
    static MidiMappingTarget forPresetStep (bool next);
    static MidiMappingTarget forPluginWindows();  // shows or hides them, app-wide like the preset steps
    static MidiMappingTarget forGlobal (Kind);    // any app-wide control: preset steps, plug-in windows, window layout, output switches

    // Mono, Dim and Mute for everything Curve plays (see OutputMonitor), app-wide
    bool isOutputSwitch() const { return kind == Kind::outputMono || kind == Kind::outputDim || kind == Kind::outputMute; }
    static MidiMappingTarget forHost (Kind);   // tempo, tapTempo or transport

    bool isNodeTarget() const { return kind == Kind::parameter || kind == Kind::bypass || kind == Kind::mute; }

    // Bypass, mute and the transport: on or off, with no range
    bool isSwitch() const { return kind == Kind::bypass || kind == Kind::mute || kind == Kind::transport; }

    // The preset's tempo and transport rather than a node's, saved with the preset like node targets
    bool isHostTarget() const { return kind == Kind::tempo || kind == Kind::tapTempo || kind == Kind::transport; }

    // A knob or fader on the tempo sweeps this range
    static constexpr double minMappedTempo = 40.0, maxMappedTempo = 240.0;

    /** Finds the target parameter on the given processor, by ID then by index. */
    AudioProcessorParameter* findParameter (AudioProcessor&) const;

    bool operator== (const MidiMappingTarget& other) const;
    bool operator!= (const MidiMappingTarget& other) const { return ! operator== (other); }
};

/** The ID a hosted plugin reports for a parameter, or empty if it has none. */
String getParameterIdentifier (AudioProcessorParameter&);

//==============================================================================
struct MidiMapping
{
    enum class Mode
    {
        absolute,   // CC 0..127 scales into min..max
        toggle,     // each press (any non-zero CC, note on, program change) flips the target
        follow      // the target is on while the control is (non-zero CC or note held)
    };

    MidiTrigger trigger;
    MidiMappingTarget target;
    Mode mode = Mode::absolute;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    bool invert = false;

    /** The CC values that count as the bottom and top of the control's travel, for a pedal or
        fader that can't reach 0 or 127: inputLow and below give From, inputHigh and above give To. */
    int inputLow = 0;
    int inputHigh = 127;

    bool hasFullInputRange() const  { return inputLow == 0 && inputHigh == 127; }

    /** Set when MIDI Learn guessed a CC button latches, until a mode is picked: a button that turns
        out to send only presses switches it to toggle. */
    bool modeGuessed = false;

    /** The default mode for a newly learned trigger/target pair. */
    static Mode getDefaultMode (const MidiTrigger&, const MidiMappingTarget&);

    /** CC value, 127 for note on and program change, 0 for note off. */
    static int getControlValue (const MidiMessage&);
    static bool isPress (int controlValue)  { return controlValue > 0; }

    /** The normalised parameter value for an absolute control value. */
    float scale (int controlValue) const;

    std::unique_ptr<XmlElement> toXml() const;
    static std::optional<MidiMapping> fromXml (const XmlElement&);
};

//==============================================================================
/** Tells the presses of the controls that step something, e.g. to the next preset, from the rest of
    what they send, so a knob or fader steps once per movement rather than on every value.

    A button sends 0 on its release, after which it can be pressed again. One that sends only
    presses sends the same value each time, so that counts as a press too, unless it comes straight
    after the last, or the control has sent other values since it was at 0, as a knob's do. */
class StepPresses
{
public:
    /** Whether this value from the control is a press to step on. */
    bool isPress (const MidiTrigger&, int controlValue, uint32 nowMs);

    /** Whether this value is a press after another with no release between: the control sends only
        presses. Never for one that moves, such as a pedal. In place of isPress(), not as well. */
    bool isRepeatedPress (const MidiTrigger&, int controlValue, uint32 nowMs);

    /** The control's at 0, whatever it's mapped to. */
    void release (const MidiMessage&);
    void clear()    { held.clear(); }

    static constexpr uint32 shortestRepeatMs = 80;

private:
    struct Held
    {
        MidiTrigger trigger;
        int value = 0;
        uint32 lastMs = 0;
        bool moved = false;     // has sent other values since it was at 0
    };

    std::vector<Held> held;
};

//==============================================================================
/** A list of mappings in which each target appears at most once. A trigger can control several
    targets, e.g. one knob for the level of whichever instrument a scene unmutes. */
class MidiMappingSet
{
public:
    /** Adds the mapping, replacing any mapping with the same target, and with the same trigger too
        if replaceSameTrigger is set. */
    void assign (const MidiMapping&, bool replaceSameTrigger = false);

    bool removeFor (const MidiMappingTarget&);
    bool removeForNode (AudioProcessorGraph::NodeID);
    void clear()                                    { mappings.clear(); }

    const MidiMapping* findFor (const MidiMappingTarget&) const;
    bool hasMappingsForNode (AudioProcessorGraph::NodeID) const;

    bool isEmpty() const                            { return mappings.empty(); }
    const std::vector<MidiMapping>& getMappings() const { return mappings; }

    static constexpr const char* xmlTag = "MIDIMAPPINGS";

    std::unique_ptr<XmlElement> toXml() const;
    void restoreFromXml (const XmlElement&);

private:
    std::vector<MidiMapping> mappings;
};
