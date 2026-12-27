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

#include <JuceHeader.h>
#include <algorithm>
#include <optional>
#include <vector>

//==============================================================================
/**
    Reads the Matrix Convolver's file: jconvolver's configuration format, a text file with a command
    on each line. It says which IR goes from which input to which output:

        # comment
        /convolver/new <inputs> <outputs> <partition> <max length> [density]
        /cd <folder>
        /impulse/read <input> <output> <gain> <delay> <offset> <length> <channel> <file>
        /impulse/dirac <input> <output> <gain> <delay>
        /impulse/copy <input> <output> <from input> <from output>

    Numbers count from 1, gain is linear, and delay, offset and length are in samples of the file
    (length 0: all of it). IRs with the same input and output add up. Folders are relative to the
    file's own, as mcfx_convolver has them.

    Our additions: /convolver/new can be left out, and the channels are then the highest numbers
    used. Its partition and lengths are ignored, as the engine has its own. So are the /jack and
    port name commands, which don't change the sound. Any other command, or a mistake, refuses the
    whole file, with its line: a set that's missing a part could be worse than none.
*/
struct MatrixConfig
{
    static constexpr int maxChannels = 16;
    static constexpr int maxImpulses = 4096;
    static constexpr juce::int64 maxSamples = 1 << 26;
    static constexpr double maxGain = 1.0e6;         // 120 dB: no set means it, and far more would overflow

    struct Impulse
    {
        int line = 0;
        int in = 0, out = 0;             // from 0
        double gain = 1.0;
        juce::int64 delay = 0, offset = 0, length = 0;
        int channel = 0;                 // from 0
        juce::File file;                 // none: a single sample of 1
    };

    int numInputs = 0, numOutputs = 0;
    std::vector<Impulse> impulses;
    juce::String error;                  // empty: it's good

    static MatrixConfig parse (const juce::String& text, const juce::File& folder)
    {
        MatrixConfig config;
        config.error = config.read (text, folder);
        if (config.error.isNotEmpty())
            config.impulses.clear();
        return config;
    }

private:
    struct Copy { int line, in, out, fromIn, fromOut; };

    /** Takes the next word off the line. */
    static juce::String next (juce::String& rest)
    {
        rest = rest.trimStart();
        const auto word = rest.initialSectionNotContaining (" \t");
        rest = rest.substring (word.length()).trimStart();
        return word;
    }

    static std::optional<juce::int64> integer (const juce::String& word)
    {
        if (word.isEmpty() || word.length() > 12 || ! word.containsOnly ("0123456789"))
            return {};
        return word.getLargeIntValue();
    }

    static std::optional<double> number (const juce::String& word)
    {
        if (! word.containsAnyOf ("0123456789") || ! word.containsOnly ("0123456789.eE+-"))
            return {};
        auto t = word.getCharPointer();
        const double value = juce::CharacterFunctions::readDoubleValue (t);
        return t.isEmpty() && std::isfinite (value) ? std::optional<double> (value) : std::nullopt;
    }

    juce::String read (const juce::String& text, const juce::File& folder)
    {
        juce::StringArray lines;
        lines.addLines (text);
        auto directory = folder;
        bool declared = false;
        std::vector<Copy> copies;

        for (int i = 0; i < lines.size(); ++i)
        {
            auto rest = lines[i].trim();
            if (i == 0)
                rest = rest.trimCharactersAtStart (juce::String::charToString ((juce::juce_wchar) 0xfeff));
            if (rest.isEmpty() || rest.startsWithChar ('#'))
                continue;

            const auto at = "Line " + juce::String (i + 1) + ": ";
            const auto command = next (rest);

            // Channel numbers, from 1 in the file and 0 here
            const auto channelPair = [&] (int& in, int& out) -> juce::String
            {
                const auto a = integer (next (rest)), b = integer (next (rest));
                if (! a || ! b)
                    return at + command + " needs an input and an output number";
                if (*a < 1 || *b < 1)
                    return at + "inputs and outputs count from 1";
                const auto maxIn = declared ? numInputs : maxChannels, maxOut = declared ? numOutputs : maxChannels;
                if (*a > maxIn)
                    return at + "input " + juce::String (*a) + " is more than the " + juce::String (maxIn) + " there can be";
                if (*b > maxOut)
                    return at + "output " + juce::String (*b) + " is more than the " + juce::String (maxOut) + " there can be";
                in = (int) *a - 1;
                out = (int) *b - 1;
                return {};
            };

            if (command == "/convolver/new")
            {
                const auto in = integer (next (rest)), out = integer (next (rest));
                if (declared || ! impulses.empty() || ! copies.empty())
                    return at + "/convolver/new can only come once, before the IRs";
                if (! in || ! out)
                    return at + "/convolver/new needs the numbers of inputs and outputs";
                if (*in < 1 || *out < 1 || *in > maxChannels || *out > maxChannels)
                    return at + "1 to " + juce::String (maxChannels) + " inputs and outputs, not " + juce::String (*in) + " and " + juce::String (*out);
                numInputs = (int) *in;
                numOutputs = (int) *out;
                declared = true;
            }
            else if (command == "/cd")
            {
                if (rest.unquoted().isEmpty())
                    return at + "/cd needs a folder";
                directory = folder.getChildFile (rest.unquoted());
            }
            else if (command == "/impulse/read" || command == "/impulse/dirac")
            {
                Impulse impulse;
                impulse.line = i + 1;
                if (const auto problem = channelPair (impulse.in, impulse.out); problem.isNotEmpty())
                    return problem;

                const auto gain = number (next (rest));
                const auto delay = integer (next (rest));
                if (! gain)
                    return at + "the gain isn't a number";
                if (std::abs (*gain) > maxGain)
                    return at + "the gain is too high";
                if (! delay || *delay > maxSamples)
                    return at + "the delay isn't a number of samples";
                impulse.gain = *gain;
                impulse.delay = *delay;

                if (command == "/impulse/read")
                {
                    const auto offset = integer (next (rest)), length = integer (next (rest)), channel = integer (next (rest));
                    if (! offset || ! length || ! channel)
                        return at + "the offset, length and channel aren't all numbers";
                    if (*channel < 1 || *channel > 1024)
                        return at + "the file's channels count from 1";
                    if (rest.unquoted().isEmpty())
                        return at + "there's no file name";
                    impulse.offset = *offset;
                    impulse.length = *length;
                    impulse.channel = (int) *channel - 1;
                    impulse.file = directory.getChildFile (rest.unquoted());
                }

                if ((int) impulses.size() >= maxImpulses)
                    return at + "too many IRs";
                impulses.push_back (impulse);
            }
            else if (command == "/impulse/copy")
            {
                Copy copy { i + 1, 0, 0, 0, 0 };
                if (auto problem = channelPair (copy.in, copy.out); problem.isNotEmpty())
                    return problem;
                if (auto problem = channelPair (copy.fromIn, copy.fromOut); problem.isNotEmpty())
                    return problem;
                copies.push_back (copy);
            }
            else if (! command.startsWith ("/jack/") && command != "/input/name" && command != "/output/name")
            {
                return at + "Curve doesn't have " + command.substring (0, 40);
            }
        }

        // A copy has all of its source, with what's added to it later in the file
        const auto numRead = impulses.size();
        for (const auto& copy : copies)
        {
            bool found = false;
            for (size_t k = 0; k < numRead; ++k)
                if (impulses[k].in == copy.fromIn && impulses[k].out == copy.fromOut)
                {
                    auto impulse = impulses[k];
                    impulse.in = copy.in;
                    impulse.out = copy.out;
                    if ((int) impulses.size() >= maxImpulses)
                        return "Line " + juce::String (copy.line) + ": too many IRs";
                    impulses.push_back (impulse);
                    found = true;
                }
            if (! found)
                return "Line " + juce::String (copy.line) + ": there's no IR from input " + juce::String (copy.fromIn + 1)
                       + " to output " + juce::String (copy.fromOut + 1) + " to copy";
        }

        if (impulses.empty())
            return "There are no IRs in this file";

        if (! declared)
            for (const auto& impulse : impulses)
            {
                numInputs = juce::jmax (numInputs, impulse.in + 1);
                numOutputs = juce::jmax (numOutputs, impulse.out + 1);
            }
        return {};
    }
};
