// Checks the compact view's choices for hosted plug-ins: the words of a name, the parameters it
// shows before any are chosen, how the chosen ones are saved and found again, and the picker's
// groups. The parameter lists are those of real plug-ins, as they report them.
// Build and run: tests/compact-plugin-view/run.sh

#include "../../Source/UI/EffectControls.h"
#include "../../Source/UI/CompactPluginViewCore.h"

#include <cstdio>

namespace
{
using namespace Curve::CompactView;

int failures = 0;

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

std::string joined (const std::vector<std::string>& parts, const char* separator = " ")
{
    std::string s;

    for (const auto& p : parts)
        s += (s.empty() ? "" : separator) + p;

    return s;
}

bool wordsAre (const std::string& name, const std::string& expected)
{
    const auto actual = joined (words (name));

    if (actual != expected)
        std::printf ("     \"%s\": got \"%s\"\n", name.c_str(), actual.c_str());

    return actual == expected;
}

// Parameters from names, as knobs unless marked: "?" a toggle, "#" a stepped list
std::vector<Param> params (const std::vector<std::string>& names)
{
    std::vector<Param> result;
    int id = 100;

    for (auto n : names)
    {
        Param p;
        p.kind = Kind::knob;

        if (! n.empty() && n.back() == '?')  { p.kind = Kind::toggle;  n.pop_back(); }
        if (! n.empty() && n.back() == '#')  { p.kind = Kind::stepped; n.pop_back(); }

        p.name = n;
        p.id = std::to_string (id++);
        result.push_back (p);
    }

    return result;
}

bool choiceIs (const std::vector<Param>& list, bool instrument, const std::string& expected)
{
    std::vector<std::string> names;

    for (const auto i : chooseDefaults (list, instrument))
        names.push_back (list[i].name);

    const auto actual = joined (names, ", ");

    if (actual != expected)
        std::printf ("     got: %s\n", actual.c_str());

    return actual == expected;
}

// A NAM player with its own tone stack and gate
const std::vector<std::string> namPlayerA {
    "Input", "Threshold", "Bass", "Middle", "Treble", "Output",
    "NoiseGateActive?", "ToneStack?", "IRToggle?", "CalibrateInput?", "InputCalibrationLevel",
    "OutputMode#", "Slim"
};

// A NAM player with stereo, pitch and gate sections, named in camel case
const std::vector<std::string> namPlayerB {
    "inputLevel", "toneBass", "toneMid", "toneTreble", "outputLevel", "gateThreshold", "targetLoudness",
    "calibrateInput?", "inputCalibrationLevel", "gateEnabled?", "toneEqEnabled?", "outputBalance",
    "spreadEnabled?", "spreadOffset", "spreadWobble", "spreadWobbleEnabled?", "spreadCrossover",
    "spreadCrossoverEnabled?", "spreadDiffuseEnabled?", "alignEnabled?", "alignOffset", "alignWobble",
    "alignWobbleEnabled?", "alignCrossover", "alignCrossoverEnabled?", "alignDiffuseEnabled?",
    "chainPanLeft", "chainPanRight", "chainPanLinked?", "chainSoloLeft?", "chainSoloRight?",
    "chainInvertLeft?", "chainInvertRight?", "osEnabled?", "osFactor#", "gateRelease", "gateHold",
    "gateRange", "pitchEnabled?", "pitchSemitones", "pitchStep?", "pitchTonality", "pitchWindow#", "pitchMix"
};

// An amp modeling host, in the order it reports them, with its name for itself replaced
const std::vector<std::string> ampHost {
    "Transpose - A440 Freq", "Lane A - Level", "Transpose - Fine Tune Mode", "Lane A - Invert Phase",
    "HOST IN Gain", "Scene Change", "Input Gate - Bypass", "HOST OUT Level", "Lane B - Invert Phase",
    "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9", "A10",
    "Input Gate - Type", "Transpose - Semitones", "Input Gate - Threshold", "Lane A - Pan", "Lane B - Pan",
    "Transpose - Bypass", "Transpose - Cents", "Lane A - Mute", "Lane B - Mute", "Lane B - Level",
    "Scene Edit/Play Mode"
};

// The start of a modeled piano's list, with some from further on
const std::vector<std::string> piano {
    "Condition", "Dynamics", "Volume", "Velocity Offset", "Post Effect Gain", "Morphing",
    "Equalizer Switch?", "Aftertouch", "Diapason", "Sustain Pedal", "Soft Pedal", "Sostenuto Pedal",
    "Mic 1 Mic Switch?", "Mic 1 X position", "Mic 1 Y position", "Mic 1 Bus 1 Volume",
    "Mic 2 Mic Switch?", "Mic 2 X position", "Mic 2 Y position", "Mic 2 Bus 1 Volume",
    "Eff 1 Switch?", "Eff 1 DelMix", "Eff 1 DelTime", "Eff 1 Param 7", "Eff 1 Param 8",
    "Eff 2 Switch?", "Eff 2 PEQ1F", "Eff 2 PEQ1G",
    "Reverb Switch?", "Reverb Duration", "Reverb Mix", "Room Dimensions",
    "Limiter Switch?", "Limiter Threshold", "Bus 1 Volume", "Bus 1 Pan"
};
}

int main()
{
    // Words
    check ("camel case splits at capitals", wordsAre ("inputCalibrationLevel", "input calibration level"));
    check ("a run of capitals keeps together", wordsAre ("NoiseGateActive", "noise gate active") && wordsAre ("EQGain", "eq gain"));
    check ("spaces and punctuation split", wordsAre ("Input Gate - Threshold", "input gate threshold"));
    check ("all capitals are one word", wordsAre ("HOST IN Gain", "host in gain"));
    check ("letters and digits split", wordsAre ("Eff 2 PEQ1F", "eff 2 peq 1 f") && wordsAre ("A10", "a 10"));

    // Kinds
    check ("a boolean is a toggle", kindFor (true, true, 2) == Kind::toggle);
    check ("two steps are a toggle", kindFor (false, true, 2) == Kind::toggle);
    check ("a few steps are a list", kindFor (false, true, 3) == Kind::stepped && kindFor (false, true, maxListedSteps) == Kind::stepped);
    check ("many steps, or continuous, are a knob", kindFor (false, true, maxListedSteps + 1) == Kind::knob && kindFor (false, false, 0x7fffffff) == Kind::knob);
    check ("Next Preset and Previous Preset are triggers",
           kindFor ("Next Preset", false, false, 0x7fffffff) == Kind::trigger && kindFor ("Previous Preset", true, true, 2) == Kind::trigger);
    check ("other step names are triggers", isTrigger ("Prev Program") && isTrigger ("Preset Up") && isTrigger ("nextPatch") && isTrigger ("Snapshot Down"));
    check ("names that aren't an action aren't triggers",
           ! isTrigger ("Preset") && ! isTrigger ("Select Preset") && ! isTrigger ("Navigate through presets") && ! isTrigger ("Next")
           && ! isTrigger ("Saves the current preset") && ! isTrigger ("Up"));
    check ("an action with steps to list stays a list", kindFor ("Next Preset", false, true, 5) == Kind::stepped);
    check ("a trigger's arrow points back for previous and down",
           triggerGoesBack ("Previous Preset") && triggerGoesBack ("Preset Down") && ! triggerGoesBack ("Next Preset") && ! triggerGoesBack ("Program Up"));

    // Defaults, on real plug-ins
    check ("NAM player A: input, gate, tone and output, not calibration",
           choiceIs (params (namPlayerA), false, "Input, Threshold, Bass, Middle, Treble, Output"));
    check ("NAM player B: camel-case names are matched",
           choiceIs (params (namPlayerB), false, "inputLevel, toneBass, toneMid, toneTreble, outputLevel, gateThreshold"));
    check ("amp host: \"Input Gate - Threshold\" is the gate, not the input, and Scene Change is chosen",
           choiceIs (params (ampHost), false, "HOST IN Gain, Scene Change, HOST OUT Level, Input Gate - Threshold"));
    check ("piano: volume, dynamics and reverb mix, no pedals",
           choiceIs (params (piano), true, "Dynamics, Volume, Reverb Mix"));
    {
        // A synth collection, in part: macros named only by number, and a part's controls
        auto synth = params ({ "Global Pitch Bend", "Global Sustain", "Master", "P1 FXA Active?", "P1 Volume", "P1 Brightness",
                               "P1 Reverb Mix", "P1 Param9", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Next Preset", "Previous Preset" });
        synth[0].automatable = synth[1].automatable = false;
        synth[12].kind = synth[13].kind = Kind::trigger;
        synth[12].automatable = synth[13].automatable = false;
        check ("synth collection: its master and four macros",
               choiceIs (synth, true, "Master, Macro 1, Macro 2, Macro 3, Macro 4"));
    }
    check ("macros are all or none",
           choiceIs (params ({ "Volume", "Macro 1", "Macro 2", "Macro 3", "Reverb Mix" }), true, "Volume, Reverb Mix"));
    check ("macros come before dynamics and reverb mix when there isn't room for all",
           choiceIs (params ({ "Volume", "Dynamics", "Reverb Mix", "Macro 1", "Macro 2", "Macro 3", "Macro 4" }), true,
                     "Volume, Dynamics, Macro 1, Macro 2, Macro 3, Macro 4"));

    // Defaults, other cases
    check ("an effect with no roles gets its first knobs, not settings or placeholders",
           choiceIs (params ({ "Param 1", "Mode#", "Frequency", "Q", "Oversampling", "Gain dB", "Mix" }), false, "Frequency, Q, Gain dB, Mix"));
    check ("bass alone isn't a tone group, but can fill like any knob",
           choiceIs (params ({ "Input", "Bass", "Output", "Presence", "Depth" }), false, "Input, Bass, Output, Presence"));
    check ("tone controls are left out when they don't fit",
           choiceIs (params ({ "Input", "Gain", "Gate Threshold", "Output", "Bass", "Mid", "Treble" }), false, "Input, Gain, Gate Threshold, Output"));
    check ("bass and treble without a mid are a group",
           choiceIs (params ({ "Drive", "Bass", "Treble", "Level" }), false, "Drive, Bass, Treble, Level"));
    {
        auto list = params ({ "Bypass?", "Input", "Hidden", "Output" });
        list[0].isBypass = true;
        list[2].automatable = false;
        check ("the plug-in's bypass and parameters that can't be automated aren't chosen",
               choiceIs (list, false, "Input, Output"));
    }
    check ("only placeholders still gives nothing", chooseDefaults (params ({ "Param 1", "MIDI CC 12", "Unused" }), false).empty());
    check ("an empty list gives nothing", chooseDefaults ({}, false).empty() && chooseDefaults ({}, true).empty());
    check ("an instrument with no roles still shows something",
           choiceIs (params ({ "Cutoff", "Resonance", "Attack", "Decay", "Sustain Pedal" }), true, "Cutoff, Resonance, Attack, Decay"));

    // Saving
    {
        const std::vector<Saved> list { { "1220066903", "A4" }, { "", "Lane A - Pan" }, { "x|y;z%", "na|me;%" } };
        check ("saved controls come back as they were", decode (encode (list)) == list);
        check ("the separators are escaped", encode ({ { "a|b", "c;d" } }) == "a%7Cb|c%3Bd");

        const std::vector<Saved> labelled { { "12", "Gain", "Drive" }, { "13", "Level" }, { "14", "Mix", "Wet|Dry;%" } };
        check ("a name it's shown by comes back, after its own", decode (encode (labelled)) == labelled
                                                                  && encode ({ { "12", "Gain", "Drive" } }) == "12|Gain|Drive");
        check ("one saved before names could be given has none", decode ("12|Gain")[0].label.empty());
        check ("nothing saved is nothing", decode ("").empty() && encode ({}).empty());
        check ("empty and malformed items are skipped", decode (";;12|Gain;|;%zz|N").size() == 2
                                                         && decode (";;12|Gain;|;%zz|N")[1].id == "%zz");
    }

    // Finding them again
    {
        auto list = params ({ "Input", "Output", "Gain" });
        const std::vector<Saved> saved { { list[1].id, "Output" }, { "gone", "Gain" }, { "gone", "Nothing" }, { "", "Input" } };
        const auto found = resolve (saved, list);
        check ("found by ID, then by name, -1 when neither",
               found.size() == 4 && found[0] == 1 && found[1] == 2 && found[2] == -1 && found[3] == 0);

        // A renamed parameter keeps its ID; another version's IDs differ but names match
        list[1].name = "Output Level";
        check ("a renamed parameter is still found by its ID", resolve ({ { list[1].id, "Output" } }, list)[0] == 1);

        const std::vector<Saved> twice { { list[0].id, "Input" }, { list[0].id, "Input" } };
        const auto both = resolve (twice, list);
        check ("a parameter is found once at most", both[0] == 0 && both[1] == -1);
    }

    // Grouping for the picker
    {
        check ("a group's key: before a dash, through an early number, or the first word",
               groupKey ("Lane A - Pan") == "Lane A" && groupKey ("Mic 3 X position") == "Mic 3"
               && groupKey ("Eff 2 PEQ1F") == "Eff 2" && groupKey ("spreadOffset") == "spread"
               && groupKey ("Volume").empty() && groupKey ("Bus 1").empty());

        const auto groups = group ({ "Volume", "Mic 1 X", "Mic 1 Y", "Mic 1 Z", "Dynamics", "Mic 2 X", "Mic 2 Y", "Lane A - Pan", "Lane A - Level", "Lane A - Mute" });
        std::vector<std::string> shape;

        for (const auto& g : groups)
            shape.push_back ((g.label.empty() ? std::string ("-") : g.label) + ":" + std::to_string (g.members.size()));

        const auto actual = joined (shape, ", ");
        check ("groups of three or more, the rest unlabelled in order", actual == "-:1, Mic 1:3, -:3, Lane A:3");

        if (actual != "-:1, Mic 1:3, -:3, Lane A:3")
            std::printf ("     got: %s\n", actual.c_str());

        const auto camel = group ({ "spreadOffset", "spreadWobble", "spreadCrossover", "outputLevel" });
        check ("camel-case names group by their first word", camel.size() == 2 && camel[0].label == "spread" && camel[0].members.size() == 3);
    }

    // Programs
    {
        // A NAM player's rigs: nine named, the rest empty slots
        std::vector<std::string> rigs { "Bass Drive", "Fullstack", "Orange Merge", "Spread", "Bluesbreaker", "Crunch",
                                        "Pitch Shift", "Stereo Crunch Verb", "Stereo Fuzz" };
        for (int i = 0; i < 119; ++i)
            rigs.push_back ("(empty)");

        const auto listed = listedPrograms (rigs);
        check ("empty slots aren't listed", listed.size() == 9 && listed.front() == 0 && listed.back() == 8);
        check ("named rigs show the selector for an effect", showsProgramsByDefault (rigs, false));

        check ("a single \"Untitled\" program is no selector", ! offersPrograms ({ "Untitled" }) && listedPrograms ({ "Untitled" }).empty());
        check ("no programs is no selector", ! offersPrograms ({}) && ! showsProgramsByDefault ({}, true));
        check ("a repeated placeholder isn't listed, a single one among names is",
               listedPrograms ({ "Init", "Lead", "Init", "Pad" }).size() == 2 && listedPrograms ({ "Init", "Lead", "Pad" }).size() == 3);

        const std::vector<std::string> numbered { "Program 1", "Program 2", "Program 3" };
        check ("numbered programs are offered but not shown by default for an effect",
               offersPrograms (numbered) && ! showsProgramsByDefault (numbered, false));
        check ("an instrument's programs are shown by default", showsProgramsByDefault (numbered, true));
        check ("repeated names aren't shown by default for an effect", ! showsProgramsByDefault ({ "Clean", "Clean", "Lead" }, false));

        const std::vector<size_t> some { 2, 5, 9 };
        check ("stepping goes to the next listed program, and stops at the ends",
               steppedProgram (some, 5, 1) == 9 && steppedProgram (some, 5, -1) == 2 && steppedProgram (some, 9, 1) == -1
               && steppedProgram (some, 2, -1) == -1 && steppedProgram (some, 3, 1) == 5 && steppedProgram (some, 3, -1) == 2);
    }

    {
        bool onlyItsOwn = true;
        for (int model = 0; model < 5; ++model)
            onlyItsOwn = onlyItsOwn && Curve::EffectControls::isInUse ("Guitar Amp", "circuit", [model] (const std::string& id) { return id == "model" ? model : 0; }) == (model == 0);
        check ("Guitar Amp's Circuit is in use on British 100 only", onlyItsOwn);
    }

    std::printf ("\n%s\n", failures == 0 ? "All compact plug-in view tests passed" : "Some compact plug-in view tests FAILED");
    return failures == 0 ? 0 : 1;
}
