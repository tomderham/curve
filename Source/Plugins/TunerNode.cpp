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

// The node's processing, its thread and its state. Its window is in TunerEditor.cpp.

#include "TunerNode.h"

//==============================================================================
TunerNode::TunerNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::mono(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::mono(), true)),
      juce::Thread ("Tuner")
{
    auto mute = InternalParameter::makeBool ("mute", "Mute", false);
    muteParam = mute.get();
    addHostedParameter (std::move (mute));

    {
        InternalParameter::Options options;
        options.label = "Hz";
        options.valueToText = [] (float v) { return "A4 = " + juce::String (v, 1) + " Hz"; };
        options.textToValue = [] (const juce::String& text)
        {
            return juce::jlimit (minReference, maxReference, text.fromLastOccurrenceOf ("=", false, false).trim().getFloatValue());
        };
        auto reference = std::make_unique<InternalParameter> ("reference", "Reference",
                                                              juce::NormalisableRange<float> (minReference, maxReference, 0.1f), 440.0f, options);
        referenceParam = reference.get();
        addHostedParameter (std::move (reference));
    }

    auto tone = InternalParameter::makeBool ("tone", "Tone", false);
    toneParam = tone.get();
    addHostedParameter (std::move (tone));

    muteParam->addListener (this);
    referenceParam->addListener (this);
    targetsChanged();
}

TunerNode::~TunerNode()
{
    muteParam->removeListener (this);
    referenceParam->removeListener (this);
    cancelPendingUpdate();
    signalThreadShouldExit();
    wake.signal();
    stopThread (2000);
}

//==============================================================================
void TunerNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    mono.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    muteGain = muteParam->isOn() ? 0.0f : 1.0f;
    toneGain = 0.0f;
    preparedRate.store (currentRate);
    restart.store (true);
}

void TunerNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (isSuspended())
        return;

    const int numInputs = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOutputs = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || numInputs == 0)
        return;

    // The input to the tuner's thread, only while something shows what it reads. If that thread
    // has fallen behind and the FIFO is full, the rest is dropped and it starts afresh
    if (measuring.load (std::memory_order_relaxed) && ! mono.empty())
    {
        const int pick = channel.load (std::memory_order_relaxed);
        for (int start = 0; start < numSamples; start += (int) mono.size())
        {
            const int length = juce::jmin ((int) mono.size(), numSamples - start);
            if (pick >= 1 && pick <= numInputs)
            {
                juce::FloatVectorOperations::copy (mono.data(), buffer.getReadPointer (pick - 1, start), length);
            }
            else
            {
                juce::FloatVectorOperations::copy (mono.data(), buffer.getReadPointer (0, start), length);
                for (int ch = 1; ch < numInputs; ++ch)
                    juce::FloatVectorOperations::add (mono.data(), buffer.getReadPointer (ch, start), length);
                if (numInputs > 1)
                    juce::FloatVectorOperations::multiply (mono.data(), 1.0f / (float) numInputs, length);
            }

            if (fifo.getFreeSpace() < length)
            {
                restart.store (true);
                break;
            }

            const auto scope = fifo.write (length);
            if (scope.blockSize1 > 0)
                std::copy (mono.data(), mono.data() + scope.blockSize1, fifoSamples.data() + scope.startIndex1);
            if (scope.blockSize2 > 0)
                std::copy (mono.data() + scope.blockSize1, mono.data() + length, fifoSamples.data() + scope.startIndex2);
        }
    }

    if (numOutputs == 0)
        return;

    // Mute, faded over 15 ms; the tone, faded over 20 ms, alone while muted
    const float muteTarget = muteParam->isOn() ? 0.0f : 1.0f;
    const float toneTarget = toneParam->isOn() ? 1.0f : 0.0f;
    if (muteGain == 1.0f && muteTarget == 1.0f && toneGain == 0.0f && toneTarget == 0.0f)
        return;

    const float muteStep = (float) (1.0 / (0.015 * currentRate));
    const float toneStep = (float) (1.0 / (0.02 * currentRate));
    const double phaseStep = 2.0 * juce::MathConstants<double>::pi * toneHz.load (std::memory_order_relaxed) / currentRate;
    constexpr float toneLevel = 0.1f;   // -20 dBFS

    for (int n = 0; n < numSamples; ++n)
    {
        muteGain = muteTarget > muteGain ? juce::jmin (muteTarget, muteGain + muteStep) : juce::jmax (muteTarget, muteGain - muteStep);
        toneGain = toneTarget > toneGain ? juce::jmin (toneTarget, toneGain + toneStep) : juce::jmax (toneTarget, toneGain - toneStep);

        float tone = 0.0f;
        if (toneGain > 0.0f)
        {
            tone = toneLevel * toneGain * (float) std::sin (tonePhase);
            tonePhase += phaseStep;
            if (tonePhase > 2.0 * juce::MathConstants<double>::pi)
                tonePhase -= 2.0 * juce::MathConstants<double>::pi;
        }

        for (int ch = 0; ch < numOutputs; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            data[n] = data[n] * muteGain + tone;
        }
    }
}

//==============================================================================
void TunerNode::addMeasurer()
{
    if (measurers++ == 0)
    {
        restart.store (true);
        measuring.store (true);

        if (! isThreadRunning())
            startThread (juce::Thread::Priority::low);

        wake.signal();
    }
}

void TunerNode::removeMeasurer()
{
    if (measurers > 0 && --measurers == 0)
        measuring.store (false);
}

void TunerNode::run()
{
    while (! threadShouldExit())
    {
        // Asleep while nothing shows it; otherwise a look at the FIFO every 5 ms
        if (! measuring.load())
        {
            {
                std::lock_guard<std::mutex> l (lock);
                published.measuring = false;
            }
            wake.wait (-1);
            continue;
        }

        const double rate = preparedRate.load();
        if (rate <= 0.0)
        {
            wake.wait (20);
            continue;
        }

        bool targetsUpdated = false;
        {
            std::lock_guard<std::mutex> l (lock);
            if (targetsPending)
            {
                tuner.setTargets (pendingTargets);
                targetsPending = false;
                targetsUpdated = true;
            }
        }

        if (restart.exchange (false) || ! juce::exactlyEqual (rate, tunerRate))
        {
            if (! juce::exactlyEqual (rate, tunerRate))
            {
                tuner.prepare (rate);
                tunerRate = rate;
            }
            else
            {
                tuner.restart();
            }

            // What was left in the FIFO is from before: gone
            fifo.read (fifo.getNumReady());
        }

        bool read = false;
        while (fifo.getNumReady() > 0 && ! threadShouldExit())
        {
            const auto scope = fifo.read (juce::jmin (fifo.getNumReady(), (int) chunk.size()));
            if (scope.blockSize1 > 0)
                tuner.process (fifoSamples.data() + scope.startIndex1, scope.blockSize1);
            if (scope.blockSize2 > 0)
                tuner.process (fifoSamples.data() + scope.startIndex2, scope.blockSize2);
            read = true;
        }

        if (read || targetsUpdated)
        {
            const auto& r = tuner.getReading();
            const auto& targets = tuner.getTargets();

            std::lock_guard<std::mutex> l (lock);
            published.reading = r;
            published.measuring = true;

            // Each string's mark, from its last steady reading. The tuner's own strings are the
            // instrument's, unless it's reading chromatically for now
            if (r.state == TunerDsp::Reading::State::steady && r.sigmaCents < 0.5
                && targets.strings.size() == published.stringCents.size()
                && r.string >= 0 && r.string < (int) published.stringCents.size())
            {
                published.stringCents[(size_t) r.string] = r.cents;
                stringMarkTimes[(size_t) r.string] = juce::Time::getMillisecondCounterHiRes();
            }

            // The tone: the pinned string, else the note it last read, else A4
            if (targets.pinnedString >= 0 && targets.pinnedString < (int) targets.strings.size())
                toneHz.store (targets.stringHz (targets.pinnedString));
            else if (r.isShown() && r.targetHz > 0.0)
                toneHz.store (r.targetHz);
        }

        wake.wait (5);
    }
}

void TunerNode::getSnapshot (Snapshot& out) const
{
    std::lock_guard<std::mutex> l (lock);
    out = published;

    // A mark gone stale, the string not played for a while, is dropped: it may have drifted
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (size_t i = 0; i < out.stringCents.size() && i < stringMarkTimes.size(); ++i)
        if (now - stringMarkTimes[i] > stringMarkSeconds * 1000.0)
            out.stringCents[i] = std::numeric_limits<double>::quiet_NaN();
}

void TunerNode::clearStringMarks()
{
    std::lock_guard<std::mutex> l (lock);
    std::fill (published.stringCents.begin(), published.stringCents.end(), std::numeric_limits<double>::quiet_NaN());
}

void TunerNode::setChromaticOverride (bool shouldOverride)
{
    if (shouldOverride == chromaticOverride)
        return;
    chromaticOverride = shouldOverride;
    targetsChanged();
}

//==============================================================================
TunerDsp::Targets TunerNode::makeTargets() const
{
    TunerDsp::Targets t;
    t.a4 = referenceParam->get();
    t.setTemperament (temperament, root);

    if (instrument >= 0 && instrument < customInstrument())
    {
        for (const int m : TunerDsp::instruments()[(size_t) instrument].strings)
            t.strings.push_back ({ m + transpose, 0.0 });
    }
    else if (instrument == customInstrument())
    {
        for (const auto& token : juce::StringArray::fromTokens (customStrings, " ,", ""))
        {
            int midi = 0;
            double cents = 0.0;
            if (TunerDsp::parseNote (token.toStdString(), midi, cents))
                t.strings.push_back ({ midi + transpose, cents });
        }
    }

    t.pinnedString = pinnedString < (int) t.strings.size() ? pinnedString : -1;
    return t;
}

void TunerNode::targetsChanged()
{
    auto targets = makeTargets();

    std::vector<int> notes;
    for (const auto& string : targets.strings)
        notes.push_back (string.midi);

    // Reading chromatically for now: no strings, but the instrument's marks are kept
    if (chromaticOverride)
    {
        targets.strings.clear();
        targets.pinnedString = -1;
    }

    const auto same = [] (const TunerDsp::Targets& a, const TunerDsp::Targets& b)
    {
        return juce::exactlyEqual (a.a4, b.a4) && a.pitchClassCents == b.pitchClassCents && a.pinnedString == b.pinnedString
            && std::equal (a.strings.begin(), a.strings.end(), b.strings.begin(), b.strings.end(), [] (const auto& x, const auto& y)
               {
                   return x.midi == y.midi && juce::exactlyEqual (x.cents, y.cents);
               });
    };

    // Called for every parameter change, mute and tone included, which change nothing here
    if (same (targets, sentTargets) && notes == published.stringNotes && ! targetsPending)
        return;

    // A new pitch for any string, or new strings: the marks start afresh. Pinning a string, or
    // reading chromatically for now, keeps them
    const bool pitchesChanged = ! juce::exactlyEqual (targets.a4, sentTargets.a4) || targets.pitchClassCents != sentTargets.pitchClassCents
                             || notes != published.stringNotes;
    sentTargets = targets;

    std::lock_guard<std::mutex> l (lock);
    pendingTargets = targets;
    targetsPending = true;

    if (pitchesChanged)
    {
        published.stringNotes = notes;
        published.stringCents.assign (notes.size(), std::numeric_limits<double>::quiet_NaN());
        stringMarkTimes.assign (notes.size(), 0.0);
    }
    published.pinnedString = targets.pinnedString;

    if (! measuring.load())
        toneHz.store (targets.pinnedString >= 0 ? targets.stringHz (targets.pinnedString) : targets.noteHz (69));
}

void TunerNode::setInstrument (int index)
{
    instrument = juce::jlimit (chromatic, customInstrument(), index);
    pinnedString = -1;
    targetsChanged();
}

bool TunerNode::setCustomStrings (const juce::String& text)
{
    const auto tokens = juce::StringArray::fromTokens (text, " ,", "");
    int valid = 0;
    for (const auto& token : tokens)
    {
        int midi = 0;
        double cents = 0.0;
        if (! TunerDsp::parseNote (token.toStdString(), midi, cents))
            return false;
        ++valid;
    }
    if (valid == 0 || valid > 12)
        return false;

    customStrings = tokens.joinIntoString (" ");
    pinnedString = -1;
    targetsChanged();
    return true;
}

juce::String TunerNode::getInstrumentName() const
{
    if (instrument == customInstrument())
        return "Custom";
    if (instrument < 0 || instrument >= customInstrument())
        return "Chromatic";
    const auto& i = TunerDsp::instruments()[(size_t) instrument];
    return juce::String (i.group) + ", " + i.name;
}

void TunerNode::setTranspose (int semitones)
{
    transpose = juce::jlimit (-12, 12, semitones);
    targetsChanged();
}

void TunerNode::setTemperament (int index)
{
    temperament = juce::jlimit (0, (int) TunerDsp::temperaments().size() - 1, index);
    targetsChanged();
}

void TunerNode::setRoot (int pitchClass)
{
    root = ((pitchClass % 12) + 12) % 12;
    targetsChanged();
}

void TunerNode::setPinnedString (int index)
{
    pinnedString = index;
    targetsChanged();
}

void TunerNode::learnReference (double hz)
{
    // The note it's nearest, put in tune by moving A4 the same way
    const auto targets = makeTargets();
    const int note = (int) std::lround (TunerDsp::hzToMidi (hz, targets.a4));
    const double a4 = targets.a4 * hz / targets.noteHz (note);
    referenceParam->set ((float) juce::jlimit ((double) minReference, (double) maxReference, std::round (a4 * 10.0) / 10.0));
}

//==============================================================================
void TunerNode::parameterValueChanged (int index, float)
{
    // From any thread: the work's done on the message thread
    juce::ignoreUnused (index);
    triggerAsyncUpdate();
}

void TunerNode::handleAsyncUpdate()
{
    targetsChanged();

    const bool muted = muteParam->isOn();
    if (muted && showWhenMuted && ! shownForMute)
    {
        shownForMute = true;
        if (onShowRequested != nullptr)
            onShowRequested (*this, true);
    }
    else if (! muted && shownForMute)
    {
        shownForMute = false;
        if (onShowRequested != nullptr)
            onShowRequested (*this, false);
    }
}

//==============================================================================
bool TunerNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    return inSet.size() >= 1 && inSet.size() <= 8 && (outSet.isDisabled() || outSet == inSet);
}

void TunerNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "Tuner";
    description.uniqueId = 0x54554E52; // "TUNR"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void TunerNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("TUNER_SETTINGS");
    xml.setAttribute ("mute", muteParam->isOn());
    xml.setAttribute ("reference", (double) referenceParam->get());
    xml.setAttribute ("tone", toneParam->isOn());

    juce::String instrumentKey = "chromatic";
    if (instrument == customInstrument())
        instrumentKey = "custom";
    else if (instrument >= 0)
        instrumentKey = juce::String (TunerDsp::instruments()[(size_t) instrument].group) + "/" + TunerDsp::instruments()[(size_t) instrument].name;
    xml.setAttribute ("instrument", instrumentKey);
    xml.setAttribute ("customStrings", customStrings);
    xml.setAttribute ("transpose", transpose);
    xml.setAttribute ("temperament", TunerDsp::temperaments()[(size_t) temperament].name);
    xml.setAttribute ("root", root);
    xml.setAttribute ("channel", channel.load());

    xml.setAttribute ("showWhenMuted", showWhenMuted);
    xml.setAttribute ("width", editorSize.x);
    xml.setAttribute ("height", editorSize.y);
    copyXmlToBinary (xml, destData);
}

void TunerNode::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("TUNER_SETTINGS"))
        return;

    muteParam->set (xml->getBoolAttribute ("mute") ? 1.0f : 0.0f);
    referenceParam->set ((float) xml->getDoubleAttribute ("reference", 440.0));
    toneParam->set (xml->getBoolAttribute ("tone") ? 1.0f : 0.0f);

    customStrings = xml->getStringAttribute ("customStrings", customStrings);
    const auto key = xml->getStringAttribute ("instrument", "chromatic");
    instrument = chromatic;
    if (key == "custom")
        instrument = customInstrument();
    for (size_t i = 0; i < TunerDsp::instruments().size(); ++i)
        if (key == juce::String (TunerDsp::instruments()[i].group) + "/" + TunerDsp::instruments()[i].name)
            instrument = (int) i;

    transpose = juce::jlimit (-12, 12, xml->getIntAttribute ("transpose"));
    temperament = 0;
    const auto temperamentName = xml->getStringAttribute ("temperament", "Equal");
    for (size_t i = 0; i < TunerDsp::temperaments().size(); ++i)
        if (temperamentName == TunerDsp::temperaments()[i].name)
            temperament = (int) i;
    root = ((xml->getIntAttribute ("root") % 12) + 12) % 12;
    channel.store (juce::jmax (0, xml->getIntAttribute ("channel")));

    showWhenMuted = xml->getBoolAttribute ("showWhenMuted");
    editorSize = { xml->getIntAttribute ("width", editorSize.x), xml->getIntAttribute ("height", editorSize.y) };
    pinnedString = -1;
    shownForMute = false;
    targetsChanged();
}
