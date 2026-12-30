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

#include "AudioThreadNotifier.h"
#include <map>
#include <memory>

namespace Curve
{
/** A plug-in's settings, in base64 as a preset has them, without what's saved to carry on from but
    isn't a change to the preset: the track, page or loop it has got to, and its window's size. As
    given if there's none of that. */
inline juce::String withoutPlace (const juce::String& state)
{
    static const std::map<juce::String, juce::StringArray> places
    {
        { "PLAYER",         { "track" } },
        { "SCOREVIEWER",    { "page" } },
        { "LOOPPLAYER",     { "playing", "slot" } },
        { "METER_SETTINGS", { "width", "height" } },
        { "TUNER_SETTINGS", { "width", "height" } }
    };

    // As AudioProcessor::getXmlFromBinary() reads it, which is only for processors to call
    juce::MemoryBlock data;
    constexpr int headerSize = 8;

    if (! data.fromBase64Encoding (state) || data.getSize() <= (size_t) headerSize
        || juce::ByteOrder::littleEndianInt (data.getData()) != 0x21324356)
        return state;

    const auto length = juce::jmin ((int) data.getSize() - headerSize,
                                    (int) juce::ByteOrder::littleEndianInt (juce::addBytesToPointer (data.getData(), 4)));

    if (length <= 0)
        return state;

    auto xml = juce::parseXML (juce::String::fromUTF8 (static_cast<const char*> (data.getData()) + headerSize, length));
    const auto found = xml != nullptr ? places.find (xml->getTagName()) : places.end();

    if (found == places.end())
        return state;

    for (const auto& name : found->second)
        xml->removeAttribute (name);

    return xml->toString (juce::XmlElement::TextFormat().singleLine());
}

//==============================================================================
/**
    Notices when a plug-in's settings are changed, whatever changed them, so the preset can be
    marked as edited:

    - One of Curve's own, or another that's quick to ask: whenever it reports anything, or its
      window's used, its settings are compared with those saved. So what isn't a change, such as
      starting to play, doesn't count, nor does a preset's own settings as they load.
    - Any other isn't asked, as some hold up their audio to answer. It counts when a control is
      moved, by hand or MIDI: a value changed within a gesture. Those it changes itself have none.

    Plug-ins report on whichever thread they like. Everything else is for the message thread.
*/
class EditWatcher final : private juce::Timer
{
public:
    std::function<bool (juce::AudioProcessor&)> canCompare;         // whether it's quick to ask
    std::function<bool (juce::AudioProcessor&)> differsFromSaved;   // only asked of those
    std::function<bool()> isMarked;                                 // already: nothing to look for
    std::function<void()> onEdited;

    // Long enough for what a control sets off to be done, e.g. a file loaded
    static constexpr int delayMs = 200;

    ~EditWatcher() override
    {
        stopTimer();
        jassert (watches.empty());  // they'd be left with a listener that's gone
    }

    /** The plug-ins there are now; those watched already still are. */
    void watch (const juce::Array<juce::AudioProcessor*>& processors)
    {
        for (auto* processor : processors)
        {
            auto& watch = watches[processor];

            if (watch == nullptr)
            {
                watch = std::make_unique<Watch> (*this, canCompare (*processor));
                processor->addListener (watch.get());
            }
        }
    }

    /** Before the plug-in's deleted, or left out of the graph. */
    void forget (juce::AudioProcessor& processor)
    {
        if (const auto found = watches.find (&processor); found != watches.end())
        {
            processor.removeListener (found->second.get());
            watches.erase (found);
        }
    }

    /** Its window's used, which may have changed a setting that it doesn't report. */
    void windowUsed (juce::AudioProcessor& processor)
    {
        if (const auto found = watches.find (&processor); found != watches.end() && found->second->compares)
            found->second->touch();
    }

    /** Changed by Curve itself, e.g. a program chosen in its menu. */
    void changed (juce::AudioProcessor& processor)
    {
        if (const auto found = watches.find (&processor); found != watches.end())
            found->second->touch();
    }

    /** Looks now at what's been changed, rather than soon: before a reset() that isn't for a preset
        loaded or saved, which would lose it. */
    void lookNow()   { timerCallback(); }

    /** The preset's been loaded or saved: what was changed before then doesn't count. */
    void reset()
    {
        stopTimer();

        for (auto& [processor, watch] : watches)
            watch->touched.store (false);
    }

private:
    struct Watch final : public juce::AudioProcessorListener
    {
        Watch (EditWatcher& o, bool canBeCompared) : owner (o), compares (canBeCompared) {}

        void touch()
        {
            if (! touched.exchange (true))
                owner.somethingTouched.notify();
        }

        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override
        {
            if (compares || gestures.load() > 0)
                touch();
        }

        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override
        {
            if (compares)
                touch();
        }

        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override   { ++gestures; }

        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override
        {
            // One that began before it was watched has no beginning here. Another may be beginning
            // on another thread, so it's never below 0, even for a moment
            for (int open = gestures.load(); open > 0 && ! gestures.compare_exchange_weak (open, open - 1);) {}
        }

        EditWatcher& owner;
        const bool compares;
        std::atomic<bool> touched { false };
        std::atomic<int> gestures { 0 };
    };

    void timerCallback() override
    {
        stopTimer();
        const bool wanted = ! isMarked();
        bool edited = false;

        for (auto& [processor, watch] : watches)
            if (watch->touched.exchange (false) && wanted && ! edited)
                edited = ! watch->compares || differsFromSaved (*processor);

        if (edited)
            onEdited();
    }

    std::map<juce::AudioProcessor*, std::unique_ptr<Watch>> watches;

    AudioThreadNotifier somethingTouched { [this]
    {
        if (! isTimerRunning())
            startTimer (delayMs);
    } };
};
}
