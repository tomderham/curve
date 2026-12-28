#pragma once
#include <juce_core/juce_core.h>
#include <optional>

/** How the plug-ins' latency is described: in the editor's status bar and the menu bar panel for the
    whole preset, and pointing at a node, for a plug-in or for what reaches an output. */
namespace Curve::LatencyText
{
    /** Of what's played live, if anything is, and the longest of any sound. In samples. */
    struct Latency
    {
        int longest = 0;
        std::optional<int> live;

        bool isNone() const { return longest <= 0 && live.value_or (0) <= 0; }
        bool operator== (const Latency& other) const { return longest == other.longest && live == other.live; }

        /** What comes out of something that this goes into live, and that may play later sounds of its
            own: the preset into the master. */
        Latency through (const Latency& next) const
        {
            if (! next.live.has_value())
                return next;

            Latency result;
            result.longest = juce::jmax (longest + *next.live, next.longest);

            if (live.has_value())
                result.live = *live + *next.live;

            return result;
        }
    };

    inline juce::String inMs (int samples, double sampleRate)
    {
        return samples > 0 && sampleRate > 0.0 ? juce::String (1000.0 * samples / sampleRate, 1) + " ms" : juce::String ("0 ms");
    }

    /** "5.3 ms", or "live 5.3 ms, other sounds 289.2 ms" if they differ. */
    inline juce::String describe (const Latency& latency, double sampleRate)
    {
        if (latency.live.has_value() && *latency.live != latency.longest)
            return "live " + inMs (*latency.live, sampleRate) + ", other sounds " + inMs (latency.longest, sampleRate);

        return inMs (latency.longest, sampleRate);
    }
}
