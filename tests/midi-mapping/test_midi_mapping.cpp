/*  MIDI mappings: which messages a trigger responds to, how a control's value scales into a
    target's range, the mode a new mapping starts in, a target found again by its parameter's ID or
    index, and mappings saved with a preset and read back, as presets keep them.

    Built against Curve's own MidiMapping.cpp, with the Metronome as a node with parameters (see
    run.sh).
*/

#include "../../Source/Midi/HeldMidi.h"
#include "../../Source/Midi/MidiMapping.h"
#include "../../Source/Plugins/MetronomeNode.h"
#include <cstdio>

juce::AudioProcessorEditor* MetronomeNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

using Kind = MidiMappingTarget::Kind;
using Type = MidiTrigger::Type;
using NodeID = juce::AudioProcessorGraph::NodeID;

//==============================================================================
static void testTriggers()
{
    const auto cc = MidiTrigger::fromMessage (juce::MidiMessage::controllerEvent (2, 21, 64));
    check ("a CC is a controller trigger on its channel and number",
           cc.has_value() && cc->type == Type::controller && cc->channel == 2 && cc->number == 21);

    const auto noteOff = MidiTrigger::fromMessage (juce::MidiMessage::noteOff (1, 60));
    check ("a note off is a note trigger, as the note on is", noteOff.has_value() && noteOff->type == Type::note && noteOff->number == 60);

    const auto pc = MidiTrigger::fromMessage (juce::MidiMessage::programChange (16, 5));
    check ("a program change is one too", pc.has_value() && pc->type == Type::programChange && pc->channel == 16 && pc->number == 5);

    check ("pitch bend isn't a trigger", ! MidiTrigger::fromMessage (juce::MidiMessage::pitchWheel (1, 9000)).has_value());

    const MidiTrigger cc21 { Type::controller, 1, 21 };
    check ("it matches its own CC", cc21.matches (juce::MidiMessage::controllerEvent (1, 21, 0)));
    check ("not another CC", ! cc21.matches (juce::MidiMessage::controllerEvent (1, 22, 0)));
    check ("not its CC on another channel", ! cc21.matches (juce::MidiMessage::controllerEvent (3, 21, 0)));
    check ("not a note of the same number", ! cc21.matches (juce::MidiMessage::noteOn (1, 21, 1.0f)));

    const MidiTrigger anyChannel { Type::note, 0, 60 };
    check ("channel 0 matches any channel", anyChannel.matches (juce::MidiMessage::noteOn (9, 60, 1.0f)));
    check ("a note trigger matches its note off too", anyChannel.matches (juce::MidiMessage::noteOff (9, 60)));

    check ("it's described as the mappings window shows it",
           cc21.describe() == juce::String::fromUTF8 ("CC 21 \xc2\xb7 Ch 1")
               && anyChannel.describe() == juce::String::fromUTF8 ("Note C3 \xc2\xb7 Any Ch"));
}

//==============================================================================
static void testValuesAndModes()
{
    check ("a CC's value is its value", MidiMapping::getControlValue (juce::MidiMessage::controllerEvent (1, 7, 33)) == 33);
    check ("a note on is full", MidiMapping::getControlValue (juce::MidiMessage::noteOn (1, 60, 0.1f)) == 127);
    check ("a note off is none", MidiMapping::getControlValue (juce::MidiMessage::noteOff (1, 60)) == 0);
    check ("a program change is full", MidiMapping::getControlValue (juce::MidiMessage::programChange (1, 3)) == 127);

    MidiMapping m;
    check ("0 is the bottom of the range", juce::approximatelyEqual (m.scale (0), 0.0f));
    check ("127 is the top", juce::approximatelyEqual (m.scale (127), 1.0f));

    m.minValue = 0.25f;
    m.maxValue = 0.75f;
    check ("a narrowed range scales into it", std::abs (m.scale (127) - 0.75f) < 1.0e-6f && std::abs (m.scale (0) - 0.25f) < 1.0e-6f);

    m.invert = true;
    check ("inverted, the top of the control is the bottom of the range", std::abs (m.scale (127) - 0.25f) < 1.0e-6f);

    MidiMapping pedal;
    pedal.inputLow = 10;
    pedal.inputHigh = 110;
    check ("a pedal's lowest value is the bottom of the range", juce::approximatelyEqual (pedal.scale (10), 0.0f));
    check ("and its highest the top", juce::approximatelyEqual (pedal.scale (110), 1.0f));
    check ("halfway along its travel is halfway", std::abs (pedal.scale (60) - 0.5f) < 1.0e-6f);
    check ("values past either end are held at it", juce::approximatelyEqual (pedal.scale (0), 0.0f) && juce::approximatelyEqual (pedal.scale (127), 1.0f));
    pedal.invert = true;
    check ("inverted, a pedal's highest value is the bottom", juce::approximatelyEqual (pedal.scale (110), 0.0f));

    const MidiTrigger cc { Type::controller, 1, 1 }, note { Type::note, 1, 60 };
    const MidiMappingTarget parameter = [] { MidiMappingTarget t; t.kind = Kind::parameter; return t; }();

    check ("a knob on a parameter is absolute", MidiMapping::getDefaultMode (cc, parameter) == MidiMapping::Mode::absolute);
    check ("a knob on the tempo is absolute", MidiMapping::getDefaultMode (cc, MidiMappingTarget::forHost (Kind::tempo)) == MidiMapping::Mode::absolute);
    check ("a CC button on bypass follows it", MidiMapping::getDefaultMode (cc, MidiMappingTarget::forBypass (NodeID (3))) == MidiMapping::Mode::follow);
    check ("a CC on Start/Stop follows it", MidiMapping::getDefaultMode (cc, MidiMappingTarget::forHost (Kind::transport)) == MidiMapping::Mode::follow);
    check ("a note on bypass toggles it", MidiMapping::getDefaultMode (note, MidiMappingTarget::forBypass (NodeID (3))) == MidiMapping::Mode::toggle);
    check ("a CC on Mute Output toggles it", MidiMapping::getDefaultMode (cc, MidiMappingTarget::forGlobal (Kind::outputMute)) == MidiMapping::Mode::toggle);
}

//==============================================================================
static void testTargets()
{
    MetronomeNode metronome;
    const auto levelIndex = metronome.getLevelParameter().getParameterIndex();
    const auto target = MidiMappingTarget::forParameter (NodeID (7), metronome, levelIndex);

    check ("a parameter target names the parameter's ID", target.paramID == "level" && target.paramIndex == levelIndex);
    check ("and finds it again by it", target.findParameter (metronome) == &metronome.getLevelParameter());

    auto byIndex = target;
    byIndex.paramID = {};
    check ("without an ID, by its index", byIndex.findParameter (metronome) == &metronome.getLevelParameter());

    auto gone = target;
    gone.paramID = "noSuchParameter";
    // As documented: by ID, then by index, e.g. for a plug-in whose IDs changed in an update
    check ("an ID the node no longer has falls back to the parameter at its index", gone.findParameter (metronome) == &metronome.getLevelParameter());

    auto nowhere = gone;
    nowhere.paramIndex = 99;
    check ("and with neither, nothing", nowhere.findParameter (metronome) == nullptr);

    check ("bypass and mute are node targets and switches",
           MidiMappingTarget::forBypass (NodeID (7)).isNodeTarget() && MidiMappingTarget::forMute (NodeID (7)).isSwitch());
    check ("the tempo is the preset's, not a node's",
           MidiMappingTarget::forHost (Kind::tempo).isHostTarget() && ! MidiMappingTarget::forHost (Kind::tempo).isNodeTarget());
    check ("Mono, Dim and Mute are output switches",
           MidiMappingTarget::forGlobal (Kind::outputMono).isOutputSwitch() && MidiMappingTarget::forGlobal (Kind::outputDim).isOutputSwitch()
               && ! MidiMappingTarget::forPluginWindows().isOutputSwitch());
    check ("bypassing one node isn't bypassing another", MidiMappingTarget::forBypass (NodeID (7)) != MidiMappingTarget::forBypass (NodeID (8)));
}

//==============================================================================
static MidiMapping make (MidiTrigger trigger, MidiMappingTarget target)
{
    MidiMapping m;
    m.trigger = trigger;
    m.target = target;
    m.mode = MidiMapping::getDefaultMode (trigger, target);
    return m;
}

static void testSets()
{
    const MidiTrigger knob { Type::controller, 1, 21 }, pedal { Type::controller, 1, 64 };

    MidiMappingSet set;
    set.assign (make (knob, MidiMappingTarget::forBypass (NodeID (2))));
    set.assign (make (pedal, MidiMappingTarget::forBypass (NodeID (2))));
    check ("a target has one mapping: learning it again replaces it",
           set.getMappings().size() == 1 && set.findFor (MidiMappingTarget::forBypass (NodeID (2)))->trigger == pedal);

    set.assign (make (pedal, MidiMappingTarget::forMute (NodeID (3))));
    check ("one control can drive several targets", set.getMappings().size() == 2);

    set.assign (make (pedal, MidiMappingTarget::forMute (NodeID (4))), true);
    check ("unless it's asked to replace what the control drove", set.getMappings().size() == 1);

    set.assign (make (knob, MidiMappingTarget::forBypass (NodeID (5))));
    set.assign (make (knob, MidiMappingTarget::forHost (Kind::tempo)));
    check ("a node's mappings are found", set.hasMappingsForNode (NodeID (5)) && ! set.hasMappingsForNode (NodeID (9)));
    check ("and removed with it, leaving the preset's own", set.removeForNode (NodeID (5)) && ! set.hasMappingsForNode (NodeID (5))
                                                            && set.findFor (MidiMappingTarget::forHost (Kind::tempo)) != nullptr);
    check ("removing a target that has none says so", ! set.removeFor (MidiMappingTarget::forBypass (NodeID (5))));
}

static void testSavedAndRead()
{
    MetronomeNode metronome;

    MidiMappingSet set;
    auto level = make ({ Type::controller, 3, 74 },
                       MidiMappingTarget::forParameter (NodeID (12), metronome, metronome.getLevelParameter().getParameterIndex()));
    level.minValue = 0.2f;
    level.maxValue = 0.9f;
    level.invert = true;
    level.inputLow = 4;
    level.inputHigh = 119;
    set.assign (level);
    set.assign (make ({ Type::note, 0, 36 }, MidiMappingTarget::forBypass (NodeID (12))));
    set.assign (make ({ Type::programChange, 1, 9 }, MidiMappingTarget::forGlobal (Kind::outputDim)));
    set.assign (make ({ Type::controller, 1, 80 }, MidiMappingTarget::forHost (Kind::tempo)));

    // Through the text a preset file has, not just the XML in memory
    const auto text = set.toXml()->toString();
    MidiMappingSet read;
    read.restoreFromXml (*juce::parseXML (text));

    bool same = read.getMappings().size() == set.getMappings().size();

    for (size_t i = 0; same && i < set.getMappings().size(); ++i)
    {
        const auto& a = set.getMappings()[i];
        const auto& b = read.getMappings()[i];
        same = a.trigger == b.trigger && a.target == b.target && a.mode == b.mode && a.invert == b.invert
            && a.inputLow == b.inputLow && a.inputHigh == b.inputHigh
            && std::abs (a.minValue - b.minValue) < 1.0e-6f && std::abs (a.maxValue - b.maxValue) < 1.0e-6f
            && a.target.nodeID == b.target.nodeID;
    }

    check ("every mapping is saved and read back as it was", same);

    const auto junk = juce::parseXML (R"(<MIDIMAPPINGS><MAPPING type="sysex" target="bypass"/><MAPPING type="cc" target="somethingNew"/>
                                         <MAPPING type="cc" channel="99" number="300" target="tempo"/></MIDIMAPPINGS>)");
    MidiMappingSet fromJunk;
    fromJunk.restoreFromXml (*junk);
    check ("mappings of a kind it doesn't know are left out", fromJunk.getMappings().size() == 1);
    check ("and a channel or number out of range is brought into it",
           fromJunk.getMappings().size() == 1 && fromJunk.getMappings()[0].trigger.channel == 16 && fromJunk.getMappings()[0].trigger.number == 127);

    const auto noMode = juce::parseXML (R"(<MAPPING type="cc" channel="1" number="5" target="bypass" node="4"/>)");
    const auto m = MidiMapping::fromXml (*noMode);
    check ("one saved without a mode gets the default for its kind", m.has_value() && m->mode == MidiMapping::Mode::follow);
    check ("and the full input range", m.has_value() && m->hasFullInputRange());
    check ("and its mode counts as picked, so a press-only button won't change it", m.has_value() && ! m->modeGuessed);

    MidiMapping guessed;
    guessed.trigger = { MidiTrigger::Type::controller, 1, 7 };
    guessed.target = MidiMappingTarget::forBypass (NodeID (2));
    guessed.mode = MidiMapping::Mode::follow;
    guessed.modeGuessed = true;
    const auto guessedBack = MidiMapping::fromXml (*guessed.toXml());
    check ("a mode MIDI Learn guessed is saved as guessed", guessedBack.has_value() && guessedBack->modeGuessed);

    auto picked = guessed;
    picked.mode = MidiMapping::Mode::toggle;
    const auto pickedBack = MidiMapping::fromXml (*picked.toXml());
    check ("only a follow mode counts as guessed", pickedBack.has_value() && ! pickedBack->modeGuessed);
}

static void testStepPresses()
{
    const MidiTrigger cc { MidiTrigger::Type::controller, 1, 20 }, other { MidiTrigger::Type::controller, 1, 21 };

    StepPresses momentary;
    check ("steps: a press", momentary.isPress (cc, 127, 1000));
    check ("steps: not its release", ! momentary.isPress (cc, 0, 1200));
    check ("steps: pressed again at once after a release", momentary.isPress (cc, 127, 1210));

    StepPresses pressOnly;
    check ("steps: a button that sends only presses", pressOnly.isPress (cc, 127, 1000));
    check ("steps: pressed again", pressOnly.isPress (cc, 127, 1500));
    check ("steps: and again", pressOnly.isPress (cc, 127, 2000));
    check ("steps: not a repeat straight after", ! pressOnly.isPress (cc, 127, 2020));
    check ("steps: another control has its own", pressOnly.isPress (other, 127, 2030));

    StepPresses knob;
    check ("steps: a knob's first value", knob.isPress (cc, 10, 1000));
    check ("steps: not the rest as it turns", ! knob.isPress (cc, 11, 1200) && ! knob.isPress (cc, 12, 1400));
    check ("steps: nor a value sent twice on the way", ! knob.isPress (cc, 12, 1600) && ! knob.isPress (cc, 127, 1800) && ! knob.isPress (cc, 127, 2000));
    knob.release (MidiMessage::controllerEvent (1, 20, 0));
    check ("steps: once more, from 0", knob.isPress (cc, 5, 2200));
    knob.clear();
    check ("steps: and once cleared", knob.isPress (cc, 6, 2210));

    // Whether a button sends no releases, so a mapping that follows it has to toggle instead
    StepPresses latching;
    check ("repeats: not a first press", ! latching.isRepeatedPress (cc, 127, 1000));
    check ("repeats: nor its release", ! latching.isRepeatedPress (cc, 0, 1500));
    check ("repeats: nor a press after one", ! latching.isRepeatedPress (cc, 127, 2000));

    StepPresses noReleases;
    noReleases.isRepeatedPress (cc, 127, 1000);
    check ("repeats: a press after a press", noReleases.isRepeatedPress (cc, 127, 1500));
    check ("repeats: another control's isn't one", ! noReleases.isRepeatedPress (other, 127, 2000));

    StepPresses pedal;
    bool everRepeated = false;
    uint32 now = 1000;

    for (int sweep = 0; sweep < 2; ++sweep)
    {
        for (int v = 1; v <= 127; ++v)
            everRepeated = pedal.isRepeatedPress (cc, v, now += 10) || everRepeated;

        everRepeated = pedal.isRepeatedPress (cc, 127, now += 500) || everRepeated;    // held at the top

        for (int v = 126; v >= 0; --v)
            everRepeated = pedal.isRepeatedPress (cc, v, now += 10) || everRepeated;
    }

    check ("repeats: never a pedal swept up and down", ! everRepeated);
}

//==============================================================================
static void testHeldMidi()
{
    HeldMidi held;
    juce::StringArray played;
    const auto play = [&played] (const juce::MidiMessage& m) { played.add (m.isNoteOn() ? "on" : m.isNoteOff() ? "off" : m.isController() ? "cc" : "pc"); };

    held.add (juce::MidiMessage::programChange (1, 3), 1000);
    held.add (juce::MidiMessage::noteOn (1, 60, 0.8f), 1100);
    held.add (juce::MidiMessage::controllerEvent (1, 64, 127), 1200);
    held.release (1500, play);
    check ("held: what woke it is played, in order", played.joinIntoString (" ") == "pc on cc");
    check ("held: once", held.isEmpty());

    played.clear();
    held.add (juce::MidiMessage::noteOn (1, 60, 0.8f), 1000);
    held.add (juce::MidiMessage::controllerEvent (1, 64, 0), 1000);
    held.add (juce::MidiMessage::noteOff (1, 60), 1100);
    held.add (juce::MidiMessage::noteOn (1, 62, 0.8f), 9000);
    held.release (10000, play);
    check ("held: a note from long before isn't played late, the rest is", played.joinIntoString (" ") == "cc off on");

    played.clear();
    for (int i = 0; i < 5000; ++i)
        held.add (juce::MidiMessage::controllerEvent (1, 1, i % 128), 1000);
    held.add (juce::MidiMessage::noteOn (1, 62, 0.8f), 1000);
    held.release (1001, play);
    check ("held: no more than there's room for, the last kept", played.size() == (int) HeldMidi::mostMessages && played[played.size() - 1] == "on");
}

int main()
{
    juce::MessageManager::getInstance();

    testTriggers();
    testValuesAndModes();
    testTargets();
    testSets();
    testSavedAndRead();
    testStepPresses();
    testHeldMidi();

    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    if (failures > 0)
    {
        std::printf ("%d MIDI mapping checks failed\n", failures);
        return 1;
    }

    std::printf ("All MIDI mapping tests passed\n");
    return 0;
}
