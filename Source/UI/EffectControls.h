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

#pragma once

// What Custom Controls needs to know about Curve's own effects (see CompactPluginView.h), without
// JUCE: which parameters an effect uses with its model and mode as they are, as its own window shows
// only those; which to show before any are chosen; and its colour. By the effect's name and its
// parameters' IDs, so it's known without the effect's window. One that's added, or whose window
// shows its controls in other cases, is changed here too.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

namespace Curve
{
namespace EffectControls
{
    /** Which of its steps a parameter is at, from 0; for one without steps, 1 unless it's at its lowest. */
    using Step = std::function<int (const char*)>;

    namespace detail
    {
        inline bool isOneOf (const std::string& id, std::initializer_list<const char*> options)
        {
            return std::any_of (options.begin(), options.end(), [&] (const char* o) { return id == o; });
        }

        inline bool startsWith (const std::string& id, const char* prefix) { return id.rfind (prefix, 0) == 0; }
    }

    /** Whether the effect uses the parameter as it's now set. One that's not known of is. */
    inline bool isInUse (const std::string& effect, const std::string& id, const Step& step)
    {
        using namespace detail;
        const auto is = [&] (std::initializer_list<const char*> options) { return isOneOf (id, options); };

        if (effect == "Drive")
        {
            const int model = step ("model");
            const bool overdrive = model == 0, distortion = model == 1, boost = model == 3;
            const int over = overdrive ? step ("overdriveCircuit") : -1, dist = distortion ? step ("distortionCircuit") : -1,
                      boosted = boost ? step ("boostCircuit") : -1;

            if (id == "tone")               return over == 0 || over == 1 || over == 3 || dist == 1;
            if (id == "filter")             return dist == 0;
            if (id == "bass")               return over == 2 || dist >= 2;
            if (id == "mid")                return dist == 2;
            if (id == "treble")             return over == 2 || over == 4 || dist >= 2;
            if (id == "contour")            return dist == 3;
            if (id == "clip")               return over == 2;
            if (id == "turbo")              return over == 3;
            if (id == "range")              return boosted == 0;
            if (is ({ "bright", "extraBoost" })) return boosted == 2;
            if (id == "overdriveCircuit")   return overdrive;
            if (id == "distortionCircuit")  return distortion;
            if (id == "fuzzCircuit")        return model == 2;
            if (id == "boostCircuit")       return boost;
        }
        else if (effect == "Saturation")
        {
            const int model = step ("model");
            if (is ({ "bias", "speed" })) return model == 0;
            if (id == "coreSize")         return model == 1;
            if (id == "character")        return model == 2;
        }
        else if (effect == "BBD Modulation")
        {
            const int model = step ("model");
            if (is ({ "manual", "depth", "rate", "resonance" }))            return model == 0;
            if (startsWith (id, "chorus"))                                  return model == 1;
            if (is ({ "repeatRate", "echo", "intensity", "smooth" }))       return model == 2;
            if (startsWith (id, "vibrato") || id == "riseTime")             return model == 3;
            if (startsWith (id, "bass") || id == "lowFilter")               return model == 4;
        }
        else if (effect == "Compressor")
        {
            const int model = step ("model");
            if (is ({ "sensitivity", "output" }))               return model == 0;
            if (is ({ "sustain", "attack", "tone", "level" }))  return model == 1;
            if (id == "drive")                                  return model <= 1;
            if (is ({ "peakReduction", "gain", "limit" }))      return model == 2;
            if (is ({ "input", "ceiling", "release" }))         return model == 3;
            if (is ({ "fetInput", "fetOutput", "fetAttack", "fetRelease", "ratio" })) return model == 4;
            if (startsWith (id, "mu"))                           return model == 5;
            if (is ({ "optoAttack", "optoRelease" }))           return model == 6 && step ("optoTiming") != 0;
            if (startsWith (id, "opto"))                         return model == 6;
        }
        else if (effect == "Phaser")
        {
            const int model = step ("model");
            if (is ({ "jfetSpeed", "feedback" }))       return model == 0;
            if (is ({ "opticalSpeed", "intensity" }))   return model == 1;
            if (is ({ "otaRate", "color" }))            return model == 2;
        }
        else if (effect == "Tremolo")
        {
            const int model = step ("model");
            const bool sync = step ("sync") != 0;
            if (id == "division")                                   return sync;
            if (id == "vcaRate")                                    return model == 0 && ! sync;
            if (id == "opticalSpeed")                               return model == 1 && ! sync;
            if (id == "harmonicSpeed")                              return model == 2 && ! sync;
            if (startsWith (id, "vca"))                             return model == 0;
            if (startsWith (id, "optical"))                         return model == 1;
            if (startsWith (id, "harmonic"))                        return model == 2;
        }
        else if (effect == "Envelope Filter")
        {
            const int model = step ("model"), source = step ("source");
            if (id == "position")                   return source == 1;
            if (is ({ "lfoRate", "lfoWave" }))      return model == 1 || source == 2;
            if (id == "lfoDepth")                   return model != 1 && source == 2;
            if (startsWith (id, "lfo"))             return model == 1;
            if (startsWith (id, "optical"))         return model == 0;
            if (startsWith (id, "synth"))           return model == 1;
            if (startsWith (id, "trigger"))         return model == 2;
            if (startsWith (id, "wah"))             return model == 3 && source == 0;
        }
        else if (effect == "Noise Gate")
        {
            const bool guitar = step ("model") == 0;
            if (id == "decay")      return guitar;
            if (is ({ "hysteresis", "ratio", "range", "knee", "attack", "hold", "release", "keyHighPass", "keyLowPass",
                      "keyListen", "lookaheadAmount", "link" })) return ! guitar;
        }
        else if (effect == "Pitch")
        {
            const int model = step ("model");
            const bool momentary = step ("momentary") != 0;
            if (is ({ "semitones", "cents", "quality" }))       return model == 0;
            if (id == "delay")                                  return model == 1 || (model == 0 && step ("quality") == 0);
            if (id == "blend")                                  return model <= 1;
            if (is ({ "setting", "engine", "momentary" }))      return model == 1;
            if (id == "treadle")                                return model == 1 && ! momentary;
            if (is ({ "rise", "fall", "engage" }))              return model == 1 && momentary;
            if (is ({ "direct", "oct1", "oct2", "range" }))     return model == 2;
        }
        else if (effect == "Headphone Speaker Emulation")
        {
            const bool natural = step ("model") == 1;
            if (is ({ "size", "damping" }))                 return ! natural;
            if (! is ({ "ambience", "model", "bypass" }))   return natural;
        }
        else if (effect == "Headphone Crossfeed")
        {
            if (id == "angle") return step ("model") == 1;
        }
        else if (effect == "Tape Echo")
        {
            const bool sync = step ("sync") != 0, sliding = step ("model") == 1;
            if (id == "division")                   return sync;
            if (is ({ "repeatRate", "long" }))      return ! sync && ! sliding;
            if (id == "slideDelay")                 return ! sync && sliding;
            if (is ({ "sustain", "echoVolume", "recordLevel", "bright" }))                            return sliding;
            if (is ({ "input", "mode", "intensity", "echo", "bass", "treble", "darkening", "mix" }))  return ! sliding;
        }
        else if (effect == "Digital Delay")
        {
            const bool sync = step ("sync") != 0;
            const int mode = step ("mode");
            if (id == "division")   return sync;
            if (id == "time")       return ! sync;
            if (id == "right")      return mode == 1;
            if (id == "taps")       return mode == 3;
            if (id == "reverse")    return mode != 3;
        }
        else if (effect == "Granular")
        {
            const bool sync = step ("sync") != 0;
            if (id == "division")   return sync;
            if (id == "time")       return ! sync;
            if (id == "slide")      return step ("mode") == 0;
            if (id == "perNote" || id == "order") return step ("mode") == 2;
            if (id == "muteDry")    return step ("mode") == 5;
        }
        else if (effect == "Reverb")
        {
            if (is ({ "size", "modulation" }))                                      return step ("character") != 3 && step ("character") != 5;
            if (id == "dwell")                                                      return step ("character") == 5;
            if (is ({ "shimmerAmount", "shimmerInterval", "shimmerInterval2" }))    return step ("shimmer") != 0;
            if (id == "bloomFeedback")                                              return step ("bloom") != 0;
        }
        else if (effect == "Rotary")
        {
            const bool drumOnly = step ("model") == 1;
            if (id == "balance") return ! drumOnly;
            if (id == "speaker") return drumOnly;
            if (id == "drive")   return ! drumOnly || step ("speaker") != 0;
        }
        else if (effect == "Volume")
        {
            if (id == "minVolume")                      return step ("mode") == 0;
            if (is ({ "rise", "sensitivity", "restart" })) return step ("mode") == 1;
        }
        else if (effect == "Widener")
        {
            const int model = step ("model");
            if (is ({ "source", "layout", "quality", "tightness", "level", "monoFold", "doubleBassMono" })) return model == 0;
            if (is ({ "detune", "delayLeft", "delayRight", "microMix", "microBassMono" }))                  return model == 1;
            if (is ({ "amount", "spreadBassMono" }))                                                        return model == 2;
            if (is ({ "width", "guard", "widthBassMono" }))                                                 return model == 3;
        }
        else if (effect == "Guitar Amp")
        {
            const int model = step ("model");   // British 100, British 30, American 85, American 100, British 80
            const int channel = step (model == 0 ? "jacks" : model == 1 ? "channel30" : model == 2 ? "channel85" : model == 3 ? "mode100" : "circuit80");
            const bool vibTrem = model == 1 && channel == 3, british = model < 2, bridged = british && channel == 2, ownTone = model != 1 || channel == 0 || bridged;
            if (is ({ "jacks", "circuit", "attenuator" }))                                 return model == 0;
            if (id == "presence")                                               return model == 0 || model == 3;
            if (id == "sensitivity")                                            return model == 0 && channel < 2;
            if (id == "plugInto")                                               return bridged;
            if (id == "bypassCap")                                              return model == 1 && channel != 1 && ! vibTrem;
            if (id == "volume1")                                                return british && channel != 1 && ! vibTrem;
            if (id == "volume2")                                                return british && channel != 0 && ! vibTrem;
            if (is ({ "treble", "bass" }))                                      return ownTone;
            if (id == "middle")                                                 return model != 1 && model != 4;
            if (is ({ "channel30", "cut" }))                                    return model == 1;
            if (is ({ "vibTremVolume", "vibTrem", "vibTremSpeed", "vibTremDepth" }))            return vibTrem;
            if (is ({ "channel85", "bright" }))                                 return model == 2;
            if (id == "volume")                                                 return model == 2 || model == 4;
            if (is ({ "reverb", "tremolo" }))                                   return (model == 2 && channel == 0) || model == 3;
            if (is ({ "speed", "intensity" }))                                  return (model == 2 && channel == 0) || (model == 3 && step ("tremolo") != 0);
            if (is ({ "mode100", "gain", "master", "rectifier" }))              return model == 3;
            if (is ({ "circuit80", "lowCut", "boost", "master80" }))            return model == 4;
        }
        else if (effect == "Bass Amp")
        {
            const int model = step ("model");   // Tube 300, Solid-State 400
            if (is ({ "jack", "gain", "middle", "frequency", "master", "ultraLow", "ultraHigh", "clamp" }))                                          return model == 0;
            if (is ({ "pad", "volume", "highMid", "lowMid", "boost", "boostOn", "lowCut", "contour", "highBoost", "biAmp", "lowMaster" }))          return model == 1;
            if (is ({ "crossover", "highMaster" }))                                                                                          return model == 1 && step ("biAmp") == 1;
        }
        else if (effect == "Graphic EQ")
        {
            if (startsWith (id, "guitar"))  return step ("model") == 0;
            if (startsWith (id, "bass"))    return step ("model") == 1;
        }

        return true;
    }

    /** The parameters to show before any are chosen: those played live, of the ones in use, as the
        effect's Live Controls has them, or for one without those, the main ones. */
    inline std::vector<std::string> getLive (const std::string& effect, const Step& step)
    {
        const auto candidates = [&]() -> std::vector<const char*>
        {
            if (effect == "Drive")              return { "gain", "tone", "filter", "bass", "mid", "treble", "contour", "level" };
            if (effect == "Saturation")         return { "bias", "coreSize", "character", "drive", "blend" };
            if (effect == "BBD Modulation")     return { "manual", "depth", "rate", "resonance", "chorusRate", "chorusDepth", "repeatRate", "echo", "intensity",
                                                         "vibratoRate", "vibratoDepth", "riseTime", "bassRate", "bassDepth", "bassLevel", "lowFilter" };
            if (effect == "Compressor")         return { "sensitivity", "output", "sustain", "attack", "tone", "level", "peakReduction", "gain", "input", "ceiling",
                                                         "fetInput", "fetAttack", "fetRelease", "fetOutput",
                                                         "muInput", "muOutput", "optoThreshold", "optoRatio", "optoGain" };
            if (effect == "Phaser")             return { "jfetSpeed", "opticalSpeed", "intensity", "otaRate", "color" };
            if (effect == "Tremolo")            return { "division", "vcaRate", "vcaWave", "vcaDepth", "opticalSpeed", "opticalIntensity", "harmonicSpeed", "harmonicIntensity" };
            if (effect == "Rotary")             return { "speed", "brake", "drive" };
            if (effect == "De-Esser")           return { "frequency", "sensitivity", "reduction" };
            if (effect == "Noise Gate")         return { "threshold", "decay", "range", "release" };
            if (effect == "Pitch")              return { "semitones", "cents", "treadle", "engage", "direct", "oct1", "oct2" };
            if (effect == "Tape Echo")          return { "division", "repeatRate", "slideDelay", "intensity", "sustain", "echo", "echoVolume" };
            if (effect == "Digital Delay")      return { "division", "time", "feedback", "mix", "hold" };
            if (effect == "Granular")           return { "division", "time", "density", "mix", "hold" };
            if (effect == "Reverb")             return { "decay", "mix", "freeze" };
            if (effect == "Resonator")          return { "transpose", "decay", "mix" };
            if (effect == "Widener")            return { "tightness", "level", "detune", "delayLeft", "delayRight", "microMix", "amount", "width" };
            if (effect == "NAM Loader")         return { "input", "bass", "middle", "treble", "output" };
            if (effect == "IR Loader")          return { "previousIr", "nextIr", "mix", "level" };
            if (effect == "Exciter")            return { "tune", "drive", "harmonics", "mix" };
            if (effect == "Guitar Amp")         return { "volume1", "volume2", "volume", "gain", "vibTremVolume", "vibTremDepth", "lowCut", "treble", "middle", "bass", "presence", "cut", "boost", "master", "master80", "reverb", "intensity", "attenuator", "output" };
            if (effect == "Bass Amp")           return { "gain", "volume", "bass", "lowMid", "highMid", "middle", "treble", "boost", "boostOn", "master", "lowMaster", "highMaster", "output" };
            if (effect == "Clipper")            return { "ceiling" };
            if (effect == "Headphone Crossfeed") return { "amount", "angle" };

            if (effect == "Volume")
                return step ("mode") == 0 ? std::vector<const char*> { "position" } : std::vector<const char*> { "rise", "sensitivity" };

            if (effect == "Headphone Speaker Emulation")
                return step ("model") == 0 ? std::vector<const char*> { "ambience", "size", "damping" }
                                           : std::vector<const char*> { "ambience", "distance", "angle", "roomEq" };

            if (effect == "Graphic EQ")
                return { "guitar100", "guitar200", "guitar400", "guitar800", "guitar1k6", "guitar3k2", "guitar6k4", "guitarLevel",
                         "bass62", "bass125", "bass250", "bass500", "bass1k", "bass2k", "bass4k", "bassLevel" };

            if (effect == "Envelope Filter")
            {
                if (step ("source") == 1) return { "position" };
                if (step ("source") == 2) return { "lfoRate", step ("model") == 1 ? "synthLfoDepth" : "lfoDepth" };
                return { "opticalLevel", "opticalRange", "synthSensitivity", "synthCutoff", "synthResonance", "triggerSensitivity",
                         "triggerDecay", "triggerIntensity", "triggerColor", "wahSensitivity" };
            }
            return {};
        }();

        std::vector<std::string> result;

        for (const auto* id : candidates)
            if (isInUse (effect, id, step))
                result.push_back (id);

        return result;
    }

    /** The effect's colour, with its model as it is, as its own window has it (ARGB); 0 if it has none. */
    inline std::uint32_t getColour (const std::string& effect, const Step& step)
    {
        const auto pick = [] (int index, std::initializer_list<std::uint32_t> colours) -> std::uint32_t
        {
            return index >= 0 && index < (int) colours.size() ? colours.begin()[index] : 0;
        };

        if (effect == "Drive")
        {
            switch (step ("model"))
            {
                case 0:  return pick (step ("overdriveCircuit"),  { 0xff62a65a, 0xffd8b82c, 0xff9b72c8, 0xffdcab2a, 0xffc9a24a });
                case 1:  return pick (step ("distortionCircuit"), { 0xffe6e6e6, 0xfff08a24, 0xffe0503a, 0xffb8975a });
                case 2:  return pick (step ("fuzzCircuit"),       { 0xffb03a3a, 0xff7c93b5 });
                default: return pick (step ("boostCircuit"),      { 0xffc0c6cc, 0xff8fa3b8, 0xffd07a3a, 0xffd8574a });
            }
        }

        if (effect == "Saturation")         return pick (step ("model"), { 0xffb07a4a, 0xff8a9aac, 0xffe39b2d });
        if (effect == "BBD Modulation")     return pick (step ("model"), { 0xffa24fc4, 0xff3fa3a8, 0xffc4516f, 0xff3d6fd6, 0xff285f98 });
        if (effect == "Compressor")         return pick (step ("model"), { 0xffd8c25a, 0xff4f8fd8, 0xff9ccf8c, 0xffd86a5a, 0xffb59ad6, 0xffc98a4b, 0xff5fb8c4 });
        if (effect == "Phaser")             return pick (step ("model"), { 0xffe8772e, 0xff6f8fa8, 0xffb84a4a });
        if (effect == "Tremolo")            return pick (step ("model"), { 0xff3aa58a, 0xff8fb8c9, 0xffc08a55 });
        if (effect == "Envelope Filter")    return pick (step ("model"), { 0xff5cc35a, 0xff7d9cc4, 0xffc8693e, 0xffd24a4a });
        if (effect == "Noise Gate")         return pick (step ("model"), { 0xff5fb8a8, 0xffb58ad8 });
        if (effect == "Pitch")              return pick (step ("model"), { 0xff4fb3bf, 0xffd8443c, 0xff9a7fd1 });
        if (effect == "Graphic EQ")         return pick (step ("model"), { 0xffe0b25a, 0xff6fa8dc });
        if (effect == "Volume")             return 0xff9fd27a;
        if (effect == "Tape Echo")          return pick (step ("model"), { 0xff9fce8c, 0xffe0705c });
        if (effect == "Digital Delay")      return 0xff6f9fd8;
        if (effect == "Granular")           return 0xffc58ad0;
        if (effect == "Reverb")             return 0xff5f86d9;
        if (effect == "Resonator")          return 0xff63b3a8;
        if (effect == "Widener")            return 0xffc79a5b;
        if (effect == "NAM Loader")         return 0xffc9a227;
        if (effect == "IR Loader")          return 0xffd9825b;
        if (effect == "Exciter")            return 0xff7fcfe0;
        if (effect == "Guitar Amp")         return pick (step ("model"), { 0xffd4af52, 0xffd08a5c, 0xff8fb7d9, 0xffd0564a, 0xfff5862b });
        if (effect == "Bass Amp")           return pick (step ("model"), { 0xff6fa3cf, 0xff7fbf6a });
        if (effect == "Rotary")             return 0xffc98f6a;
        if (effect == "De-Esser")           return 0xffe08fa8;
        return 0;
    }
}
}
