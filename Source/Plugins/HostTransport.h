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
#include <atomic>
#include <cstdint>
#include <vector>

//==============================================================================
/**
    The tempo and transport Curve gives plug-ins, as a host's play head: tempo-synced effects
    follow its tempo, and plug-ins with their own sequencer or loops (e.g. a drum machine) start
    and stop with its transport, in its time signature (4/4 unless the preset has another). The
    position only advances while playing, from the start of bar 1 each time it starts.

    Tempo, time signature, playing and tapping are set on the message thread. The graph takes them once at the start
    of each block, so every plug-in in a block sees the same position, and advances the position
    after it (see TransportGraph).
*/
class HostTransport final : public juce::AudioPlayHead
{
public:
    static constexpr double defaultTempo = 120.0, minTempo = 20.0, maxTempo = 300.0;

    // Message thread
    void setTempo (double bpm)          { tempo.store (juce::jlimit (minTempo, maxTempo, bpm)); }
    double getTempo() const             { return tempo.load(); }

    //==============================================================================
    struct TimeSignature
    {
        int numerator = 4, denominator = 4;

        bool operator== (const TimeSignature& other) const  { return numerator == other.numerator && denominator == other.denominator; }
        bool operator!= (const TimeSignature& other) const  { return ! operator== (other); }

        // A bar's length in quarter notes, as a play head's positions are
        double getQuarterNotesPerBar() const    { return numerator * 4.0 / denominator; }

        juce::String describe() const           { return juce::String (numerator) + "/" + juce::String (denominator); }

        // From describe()'s form, e.g. "6/8"; 4/4 if it isn't one
        static TimeSignature parse (const juce::String& text)
        {
            const auto n = text.upToFirstOccurrenceOf ("/", false, false).trim().getIntValue();
            const auto d = text.fromFirstOccurrenceOf ("/", false, false).trim().getIntValue();
            TimeSignature result { n, d };
            return result.isValid() ? result : TimeSignature {};
        }

        bool isValid() const
        {
            return numerator >= 1 && numerator <= 32 && (denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16);
        }
    };

    /** The ones offered to choose from, grouped by the beat's note value, as the menus show them */
    static const std::vector<TimeSignature>& getCommonTimeSignatures()
    {
        static const std::vector<TimeSignature> common { { 2, 2 }, { 3, 2 },
                                                         { 2, 4 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 6, 4 }, { 7, 4 },
                                                         { 3, 8 }, { 5, 8 }, { 6, 8 }, { 7, 8 }, { 9, 8 }, { 12, 8 }, { 15, 8 } };
        return common;
    }

    void setTimeSignature (TimeSignature sig)
    {
        if (! sig.isValid())
            sig = {};

        signature.store (pack (sig));
    }

    TimeSignature getTimeSignature() const  { return unpack (signature.load()); }

    void setPlaying (bool shouldPlay)
    {
        // Each start is from the start of bar 1
        if (shouldPlay && ! playing.load())
            restartRequested.store (true);

        playing.store (shouldPlay);
    }

    bool isPlaying() const              { return playing.load(); }

    /** One tap of tap tempo. From the second tap of a run, sets the tempo from the average of the
        last few, and returns true. A pause of over two seconds starts a new run. */
    bool tap()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();

        // A bouncing button, or two taps handled together: 300 BPM is 200 ms a beat
        if (! taps.empty() && now - taps.back() < 100.0)
            return false;

        if (! taps.empty() && now - taps.back() > 2000.0)
            taps.clear();

        taps.push_back (now);

        if (taps.size() > 5)
            taps.erase (taps.begin());

        if (taps.size() < 2)
            return false;

        const auto interval = (taps.back() - taps.front()) / (double) (taps.size() - 1);
        setTempo (60000.0 / interval);
        return true;
    }

    // Audio thread, around each block. A start or a tempo change made during a block takes effect
    // at the next, so a start is always from the start of bar 1
    void beginBlock (double rate)
    {
        if (rate > 0.0)
            sampleRate.store (rate);

        const bool isPlayingNow = playing.load();

        if (isPlayingNow && restartRequested.exchange (false))
        {
            ppqPosition.store (0.0);
            samplePosition.store (0);
        }

        blockStartPpq.store (ppqPosition.load());
        blockStartSamples.store (samplePosition.load());
        blockTempo.store (tempo.load());
        blockSignature.store (signature.load());
        blockPlaying.store (isPlayingNow);
    }

    void endBlock (int numSamples)
    {
        const auto rate = sampleRate.load();

        if (! blockPlaying.load() || rate <= 0.0)
            return;

        ppqPosition.store (ppqPosition.load() + (double) numSamples / rate * blockTempo.load() / 60.0);
        samplePosition.store (samplePosition.load() + numSamples);
    }

    juce::Optional<PositionInfo> getPosition() const override
    {
        return getPositionAt (ppqPosition.load(), samplePosition.load());
    }

    /** The beat of the bar it's on, for a window's lights. */
    struct Beat
    {
        int beat = 0;           // From 1 to the bar's beats, or 0 while there's none to show
        int beatsPerBar = 4;
        juce::int64 bar = 0;    // From 0, since it started
    };

    /** The beat being heard: the position is that of the block about to be played, which is heard this
        much later. None while it's stopped, nor from a start until its first beat is heard. */
    Beat getBeatHeard (double secondsUntilHeard) const
    {
        const auto sig = getTimeSignature();
        Beat result;
        result.beatsPerBar = sig.numerator;

        // Started, but not yet at the start of bar 1: the position is still where it last stopped
        if (! playing.load() || restartRequested.load() || ! blockPlaying.load())
            return result;

        // A little allowance, so a beat that's just begun isn't taken for the one before
        const auto quarters = ppqPosition.load() - secondsUntilHeard * blockTempo.load() / 60.0;
        const auto beats = (juce::int64) std::floor (quarters * sig.denominator / 4.0 + 1.0e-9);

        if (beats < 0)
            return result;

        result.beat = (int) (beats % sig.numerator) + 1;
        result.bar = beats / sig.numerator;
        return result;
    }

    /** For the master, which renders after the preset's graph in the same block, when the position
        has already moved on to the next: the start of the block the preset's graph last rendered. */
    juce::AudioPlayHead& getMasterPlayHead()    { return masterPlayHead; }

private:
    struct MasterPlayHead final : public juce::AudioPlayHead
    {
        explicit MasterPlayHead (const HostTransport& t) : transport (t) {}

        juce::Optional<PositionInfo> getPosition() const override
        {
            return transport.getPositionAt (transport.blockStartPpq.load(), transport.blockStartSamples.load());
        }

        const HostTransport& transport;
    };

    PositionInfo getPositionAt (double ppq, int64_t samples) const
    {
        PositionInfo info;

        // Bars from where it started, in the time signature it has now
        const auto sig = unpack (blockSignature.load());
        const auto barLength = sig.getQuarterNotesPerBar();

        info.setBpm (blockTempo.load());
        info.setTimeSignature (juce::AudioPlayHead::TimeSignature { sig.numerator, sig.denominator });
        info.setIsPlaying (blockPlaying.load());
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / barLength) * barLength);
        info.setBarCount ((int64_t) std::floor (ppq / barLength));
        info.setTimeInSamples (samples);

        if (const auto rate = sampleRate.load(); rate > 0.0)
            info.setTimeInSeconds ((double) samples / rate);

        return info;
    }

    std::atomic<double> tempo { defaultTempo }, blockTempo { defaultTempo };
    // Both parts in one, so a change from 4/4 to 6/8 is never read half made, as 6/4
    static std::uint32_t pack (TimeSignature sig)       { return ((std::uint32_t) sig.numerator << 16) | (std::uint32_t) sig.denominator; }
    static TimeSignature unpack (std::uint32_t packed)  { return { (int) (packed >> 16), (int) (packed & 0xffff) }; }

    std::atomic<std::uint32_t> signature { pack ({}) }, blockSignature { pack ({}) };
    std::atomic<bool> playing { false }, restartRequested { false }, blockPlaying { false };
    std::atomic<double> ppqPosition { 0.0 }, sampleRate { 0.0 };
    std::atomic<int64_t> samplePosition { 0 };
    std::atomic<double> blockStartPpq { 0.0 };
    std::atomic<int64_t> blockStartSamples { 0 };
    MasterPlayHead masterPlayHead { *this };

    std::vector<double> taps;   // message thread
};

//==============================================================================
/** The graph of a preset, giving its plug-ins the host transport as their play head. */
class TransportGraph final : public juce::AudioProcessorGraph
{
public:
    TransportGraph()            { setPlayHead (&transport); }
    ~TransportGraph() override  { setPlayHead (nullptr); }

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        transport.beginBlock (getSampleRate());
        juce::AudioProcessorGraph::processBlock (audio, midi);
        transport.endBlock (audio.getNumSamples());
    }

    void processBlock (juce::AudioBuffer<double>& audio, juce::MidiBuffer& midi) override
    {
        transport.beginBlock (getSampleRate());
        juce::AudioProcessorGraph::processBlock (audio, midi);
        transport.endBlock (audio.getNumSamples());
    }

    HostTransport transport;
};
