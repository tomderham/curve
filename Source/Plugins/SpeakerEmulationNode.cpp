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

#include "SpeakerEmulationNode.h"
#include "../AudioConstants.h"

//==============================================================================
/** Makes the responses again when the settings change, off the audio thread, and deletes the ones the
    player has finished with. Looks every 30 ms. */
class SpeakerEmulationNode::Builder final : public juce::Thread
{
public:
    explicit Builder (SpeakerEmulationNode& o) : juce::Thread ("Speaker Emulation"), owner (o) {}

    ~Builder() override
    {
        // Without a time limit, as killing it would leave what it holds: it gives up on a room soon
        // after it's asked to
        stopThread (-1);
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            owner.player.takeRetired();   // deleted here

            const double rate = owner.preparedRate.load();
            if (rate > 0.0)
            {
                busy = true;
                owner.build (rate, owner.currentSettings(), [this, rate]
                {
                    return threadShouldExit() || std::abs (rate - owner.preparedRate.load()) >= 0.01;
                });
                busy = false;
            }

            wait (30);
        }
    }

    std::atomic<bool> busy { false };

private:
    SpeakerEmulationNode& owner;
};

//==============================================================================
// The factory presets, after Default, which is Classic. Controls not named are at their default. Each
// one's Distance and Angle fit its room, and Ambience keeps the livelier rooms about as loud as the rest.
std::vector<Curve::EffectPresets::Preset> SpeakerEmulationNode::makeFactoryPresets()
{
    return {
        { "Small Room",     { { "size", 70.0 }, { "ambience", -4.0 } } },
        { "Mastering Room", { { "model", "Natural" }, { "monitors", "Mains" }, { "width", 6.5 }, { "length", 8.5 }, { "height", 3.2 },
                              { "distance", 2.8 }, { "treatment", 75.0 }, { "roomEq", 50.0 } } },
        { "Mixing Console", { { "model", "Natural" }, { "monitors", "Midfield" }, { "width", 5.3 }, { "length", 7.0 }, { "height", 2.8 },
                              { "distance", 2.0 }, { "treatment", 70.0 }, { "console", true }, { "roomEq", 50.0 } } },
        { "Nearfields",     { { "model", "Natural" }, { "monitors", "Nearfield" }, { "width", 4.0 }, { "length", 5.0 }, { "height", 2.6 },
                              { "distance", 1.2 }, { "treatment", 65.0 }, { "roomEq", 50.0 } } },
        { "Wood Studio",    { { "model", "Natural" }, { "monitors", "Coaxial" }, { "width", 6.0 }, { "length", 8.0 }, { "height", 3.2 },
                              { "distance", 2.0 }, { "treatment", 60.0 }, { "reflections", 10.0 }, { "finish", "Wood" }, { "roomEq", 30.0 } } },
        { "Large Studio",   { { "model", "Natural" }, { "monitors", "Mains" }, { "width", 10.0 }, { "length", 13.0 }, { "height", 5.0 },
                              { "distance", 4.0 }, { "treatment", 75.0 }, { "finish", "Wood" }, { "roomEq", 30.0 } } },
        { "Home Studio",    { { "model", "Natural" }, { "monitors", "Nearfield" }, { "width", 3.2 }, { "length", 4.2 }, { "height", 2.4 },
                              { "distance", 1.1 }, { "treatment", 45.0 }, { "reflections", 15.0 }, { "ambience", -2.0 } } },
        { "Living Room",    { { "model", "Natural" }, { "monitors", "Coaxial" }, { "width", 4.5 }, { "length", 6.0 }, { "height", 2.5 },
                              { "distance", 2.5 }, { "angle", 25.0 }, { "treatment", 35.0 }, { "reflections", 20.0 }, { "ambience", -6.0 },
                              { "roomEq", 50.0 } } },   // or its 57 Hz mode, along the length, booms on a kick
        { "Far Speakers",   { { "model", "Natural" }, { "monitors", "Mains" }, { "width", 12.0 }, { "length", 15.0 }, { "height", 6.0 },
                              { "distance", 7.0 }, { "angle", 22.0 }, { "treatment", 100.0 }, { "roomEq", 30.0 } } },
    };
}

SpeakerEmulationNode::SpeakerEmulationNode()
    : AudioPluginInstance (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    {
        InternalParameter::Options options;
        options.label = "dB";
        options.valueToText = [] (float v)
        {
            if (v <= (float) SpeakerEmulationDsp::ambienceOffDb)
                return juce::String ("Off");
            return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
        };
        options.textToValue = [] (const juce::String& t)
        {
            return t.trim().equalsIgnoreCase ("off") ? (float) SpeakerEmulationDsp::ambienceOffDb : t.getFloatValue();
        };
        auto p = std::make_unique<InternalParameter> ("ambience", "Ambience",
                                                      juce::NormalisableRange<float> ((float) SpeakerEmulationDsp::ambienceOffDb, 10.0f, 0.1f),
                                                      0.0f, options);
        ambienceParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        juce::NormalisableRange<float> range (100.0f * (float) SpeakerEmulationDsp::minSize, 100.0f * (float) SpeakerEmulationDsp::maxSize, 1.0f);
        range.setSkewForCentre (100.0f);
        auto p = std::make_unique<InternalParameter> ("size", "Size", range, 100.0f, options);
        sizeParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        auto p = std::make_unique<InternalParameter> ("damping", "Damping", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, options);
        dampingParam = p.get();
        addHostedParameter (std::move (p));
    }

    auto bypass = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypass.get();
    addHostedParameter (std::move (bypass));

    // Natural's
    {
        auto p = InternalParameter::makeChoice ("model", "Model", { "Classic", "Natural" }, 0);
        modelParam = p.get();
        addHostedParameter (std::move (p));
    }
    const auto meters = [this] (const char* id, const char* name, double low, double high, float step, float initial)
    {
        InternalParameter::Options options;
        options.label = "m";
        options.valueToText = [step] (float v) { return juce::String (v, step < 0.1f ? 2 : 1) + " m"; };
        auto p = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> ((float) low, (float) high, step), initial, options);
        auto* raw = p.get();
        addHostedParameter (std::move (p));
        return raw;
    };
    {
        using namespace SpeakerEmulationDsp::Natural;
        const SpeakerEmulationDsp::Settings defaults;
        widthParam = meters ("width", "Width", minWidth, maxWidth, 0.1f, (float) defaults.widthMeters);
        lengthParam = meters ("length", "Length", minLength, maxLength, 0.1f, (float) defaults.lengthMeters);
        heightParam = meters ("height", "Height", minHeight, maxHeight, 0.1f, (float) defaults.heightMeters);
        distanceParam = meters ("distance", "Distance", minDistance, maxDistance, 0.05f, (float) defaults.distanceMeters);
    }
    {
        InternalParameter::Options options;
        options.label = juce::String::fromUTF8 ("\xc2\xb0");
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); };
        auto p = std::make_unique<InternalParameter> ("angle", "Angle",
                                                      juce::NormalisableRange<float> ((float) CrossfeedDsp::minAngleDegrees,
                                                                                      (float) CrossfeedDsp::maxAngleDegrees, 1.0f),
                                                      30.0f, options);
        angleParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        const SpeakerEmulationDsp::Settings defaults;
        auto p = std::make_unique<InternalParameter> ("treatment", "Treatment", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f),
                                                      (float) (100.0 * defaults.treatment), options);
        treatmentParam = p.get();
        addHostedParameter (std::move (p));

        // Most of the knob's travel for the low end, where the default (a well-diffused room) is
        juce::NormalisableRange<float> range (0.0f, 100.0f, 1.0f);
        range.setSkewForCentre (20.0f);
        auto r = std::make_unique<InternalParameter> ("reflections", "Reflections", range, (float) (100.0 * defaults.reflections), options);
        reflectionsParam = r.get();
        addHostedParameter (std::move (r));
    }
    {
        auto p = InternalParameter::makeChoice ("monitors", "Monitors", { "Mains", "Midfield", "Coaxial", "Nearfield" },
                                                (int) SpeakerEmulationDsp::Settings().monitors);
        monitorsParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        InternalParameter::Options options;
        options.label = "%";
        options.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        const auto percent = [&options, this] (const char* id, const char* name)
        {
            using SpeakerEmulationDsp::Natural::Head::minSize, SpeakerEmulationDsp::Natural::Head::maxSize;
            auto p = std::make_unique<InternalParameter> (id, name, juce::NormalisableRange<float> ((float) (100.0 * minSize), (float) (100.0 * maxSize), 1.0f),
                                                          100.0f, options);
            auto* raw = p.get();
            addHostedParameter (std::move (p));
            return raw;
        };
        headParam = percent ("head", "Head");
        pinnaParam = percent ("pinna", "Pinna");

        auto r = std::make_unique<InternalParameter> ("roomEq", "Room EQ", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, options);
        roomEqParam = r.get();
        addHostedParameter (std::move (r));
    }
    {
        auto p = InternalParameter::makeBool ("console", "Console", false);
        consoleParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        auto p = InternalParameter::makeChoice ("finish", "Finish", { "Panels", "Wood" }, (int) SpeakerEmulationDsp::Settings().finish);
        finishParam = p.get();
        addHostedParameter (std::move (p));
    }
    {
        auto p = InternalParameter::makeBool ("holdLevel", "Hold Level", SpeakerEmulationDsp::Settings().holdLevel);
        holdLevelParam = p.get();
        addHostedParameter (std::move (p));
    }

    lastMonitors = monitorsParam->getIndex();
    monitorsParam->addListener (this);

    builder = std::make_unique<Builder> (*this);

    // Nor does Distance follow a change of Monitors from just before the preset
    presets.onFactoryLoaded = [this] { monitorsToFollowFrom = noMonitors; };
    presets.attach (*this);
}

SpeakerEmulationNode::~SpeakerEmulationNode()
{
    monitorsParam->removeListener (this);
    cancelPendingUpdate();
    builder.reset();   // before the player it hands responses to
}

SpeakerEmulationDsp::Settings SpeakerEmulationNode::currentSettings() const
{
    SpeakerEmulationDsp::Settings s;
    s.model = modelParam->getIndex() == 1 ? SpeakerEmulationDsp::Model::natural : SpeakerEmulationDsp::Model::classic;
    s.ambienceDb = ambienceParam->get();
    s.size = sizeParam->get() / 100.0;
    s.damping = dampingParam->get() / 100.0;
    s.widthMeters = widthParam->get();
    s.lengthMeters = lengthParam->get();
    s.heightMeters = heightParam->get();
    s.distanceMeters = distanceParam->get();
    s.angleDegrees = angleParam->get();
    s.treatment = treatmentParam->get() / 100.0;
    s.reflections = reflectionsParam->get() / 100.0;
    s.finish = (SpeakerEmulationDsp::Finish) juce::jlimit (0, SpeakerEmulationDsp::numFinishes - 1, finishParam->getIndex());
    s.monitors = (SpeakerEmulationDsp::Monitors) juce::jlimit (0, SpeakerEmulationDsp::numMonitors - 1, monitorsParam->getIndex());
    s.headSize = headParam->get() / 100.0;
    s.pinnaSize = pinnaParam->get() / 100.0;
    s.console = consoleParam->isOn();
    s.roomEq = roomEqParam->get() / 100.0;
    s.holdLevel = holdLevelParam->isOn();
    return s;
}

juce::String SpeakerEmulationNode::getDistanceText (double set) const
{
    auto s = currentSettings();
    s.distanceMeters = set;
    return juce::String (SpeakerEmulationDsp::Natural::layout (s).distance, 2) + " m";
}

juce::String SpeakerEmulationNode::getAngleText (double set) const
{
    auto s = currentSettings();
    s.angleDegrees = set;
    return juce::String (juce::roundToInt (SpeakerEmulationDsp::Natural::layout (s).angleDegrees)) + juce::String::fromUTF8 ("\xc2\xb0");
}

double SpeakerEmulationNode::getTailLengthSeconds() const
{
    return SpeakerEmulationDsp::responseSeconds (currentSettings());
}

void SpeakerEmulationNode::build (double rate, const SpeakerEmulationDsp::Settings& settings, const SpeakerEmulationDsp::ShouldStop& shouldStop)
{
    const std::lock_guard<std::mutex> lock (buildLock);

    // Prepared for another rate while this waited: responses for this one wouldn't play
    if (std::abs (rate - preparedRate.load()) >= 0.01)
        return;

    if (std::abs (rate - builtRate) < 0.01 && settings == builtSettings)
        return;

    // Hold Level alone changed: the same room at another level, without the wait for a new one
    auto sameButLevel = builtSettings;
    sameButLevel.holdLevel = settings.holdLevel;
    if (std::abs (rate - builtRate) >= 0.01 || settings != sameButLevel)
    {
        auto made = SpeakerEmulationDsp::makeResponses (rate, settings, shouldStop);
        if (shouldStop())
            return;
        builtResponses = std::move (made);
    }

    auto responses = builtResponses;
    if (const double gain = SpeakerEmulationDsp::outputGain (settings); gain != 1.0)
        SpeakerEmulationDsp::applyGain (responses, gain);
    player.offer (std::make_unique<ConvolutionDsp::Engine> (responses, 2, false, rate, 1.0));
    builtRate = rate;
    builtSettings = settings;
    builtPicture = SpeakerEmulationDsp::previewTail (responses, rate, 160);
    ++buildsMade;
}

bool SpeakerEmulationNode::getNewPicture (int& made, SpeakerEmulationDsp::Tail& picture)
{
    std::unique_lock<std::mutex> lock (buildLock, std::try_to_lock);
    if (! lock.owns_lock() || made == buildsMade)
        return false;
    made = buildsMade;
    picture = builtPicture;
    return true;
}

bool SpeakerEmulationNode::isUpdating()
{
    if (preparedRate.load() <= 0.0)
        return false;
    std::unique_lock<std::mutex> lock (buildLock, std::try_to_lock);
    if (! lock.owns_lock())
        return true;   // building
    return std::abs (preparedRate.load() - builtRate) >= 0.01 || currentSettings() != builtSettings;
}

bool SpeakerEmulationNode::waitUntilBuilt (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (juce::Time::getMillisecondCounter() < end)
    {
        {
            // Held for as long as a room takes to make
            const std::unique_lock<std::mutex> lock (buildLock, std::try_to_lock);
            if (lock.owns_lock() && std::abs (preparedRate.load() - builtRate) < 0.01 && currentSettings() == builtSettings && ! builder->busy)
                return true;
        }
        juce::Thread::sleep (5);
    }
    return false;
}

// Version 2. A preset from before Speaker Emulation had settings has no state: the defaults, which are
// the room as it was. One from before Natural has no model: Classic. Before version 2, Distance's
// default was 1.5 m for every kind of speaker.
void SpeakerEmulationNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("SPEAKER_EMULATION_SETTINGS");
    xml.setAttribute ("model", modelParam->getIndex() == 1 ? "natural" : "classic");
    for (auto* p : { ambienceParam, sizeParam, dampingParam, widthParam, lengthParam, heightParam, distanceParam, angleParam, treatmentParam, reflectionsParam,
                     headParam, pinnaParam, roomEqParam })
        xml.setAttribute (p->getParameterID(), (double) p->get());
    xml.setAttribute ("monitors", monitorsParam->getIndex());
    xml.setAttribute ("finish", finishParam->getIndex() == 1 ? "wood" : "panels");
    xml.setAttribute ("console", consoleParam->isOn());
    xml.setAttribute ("holdLevel", holdLevelParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    xml.setAttribute ("version", 2);
    if (const auto preset = presets.getStateName(); preset.isNotEmpty())
    {
        xml.setAttribute ("preset", preset);
        xml.setAttribute ("presetModified", presets.isModified());
    }
    copyXmlToBinary (xml, destData);
}

void SpeakerEmulationNode::parameterValueChanged (int, float)
{
    const int now = monitorsParam->getIndex(), before = lastMonitors.exchange (now);
    if (now == before || loadingState || presets.isLoading())
        return;

    int none = noMonitors;
    monitorsToFollowFrom.compare_exchange_strong (none, before);   // of several changes, the first

    if (juce::MessageManager::existsAndIsCurrentThread())
        handleAsyncUpdate();
    else
        triggerAsyncUpdate();
}

void SpeakerEmulationNode::handleAsyncUpdate()
{
    const int before = monitorsToFollowFrom.exchange (noMonitors), now = monitorsParam->getIndex();
    if (before == noMonitors || before == now)
        return;
    using SpeakerEmulationDsp::defaultDistanceMeters, SpeakerEmulationDsp::numMonitors;
    if (std::abs (distanceParam->get() - (float) defaultDistanceMeters[juce::jlimit (0, numMonitors - 1, before)]) < 0.01f)
        distanceParam->set ((float) defaultDistanceMeters[juce::jlimit (0, numMonitors - 1, now)]);
}

void SpeakerEmulationNode::setStateInformation (const void* data, int sizeInBytes)
{
    // Last, after the controls, however this returns: the preset loaded last
    const juce::ScopeGuard restorePreset { [this, data, sizeInBytes]
    {
        const auto saved = getXmlFromBinary (data, sizeInBytes);
        presets.restoreFromState (saved != nullptr ? saved->getStringAttribute ("preset") : juce::String(),
                                  saved != nullptr && saved->getBoolAttribute ("presetModified", false));
    } };

    loadingState = true;
    const juce::ScopeGuard loaded { [this]
    {
        monitorsToFollowFrom = noMonitors;
        loadingState = false;
    } };
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName ("SPEAKER_EMULATION_SETTINGS"))
        {
            ambienceParam->set ((float) xml->getDoubleAttribute ("ambience", 0.0));
            sizeParam->set ((float) xml->getDoubleAttribute ("size", 100.0));
            dampingParam->set ((float) xml->getDoubleAttribute ("damping", 0.0));
            modelParam->set (xml->getStringAttribute ("model", "classic") == "natural" ? 1.0f : 0.0f);
            const SpeakerEmulationDsp::Settings defaults;
            widthParam->set ((float) xml->getDoubleAttribute ("width", defaults.widthMeters));
            lengthParam->set ((float) xml->getDoubleAttribute ("length", defaults.lengthMeters));
            heightParam->set ((float) xml->getDoubleAttribute ("height", defaults.heightMeters));
            // Before version 2, Distance's default was 1.5 m whatever the speakers: still at it, it's the default
            const int monitors = juce::jlimit (0, SpeakerEmulationDsp::numMonitors - 1, xml->getIntAttribute ("monitors", (int) defaults.monitors));
            const double kindDefault = SpeakerEmulationDsp::defaultDistanceMeters[monitors];
            double distance = xml->getDoubleAttribute ("distance", kindDefault);
            if (xml->getIntAttribute ("version", 1) < 2 && std::abs (distance - 1.5) < 0.01)
                distance = kindDefault;
            distanceParam->set ((float) distance);
            angleParam->set ((float) xml->getDoubleAttribute ("angle", defaults.angleDegrees));
            treatmentParam->set ((float) xml->getDoubleAttribute ("treatment", 100.0 * defaults.treatment));
            reflectionsParam->set ((float) xml->getDoubleAttribute ("reflections", 100.0 * defaults.reflections));
            finishParam->set (xml->getStringAttribute ("finish", "panels") == "wood" ? 1.0f : 0.0f);
            monitorsParam->set ((float) xml->getIntAttribute ("monitors", (int) defaults.monitors));
            lastMonitors = monitorsParam->getIndex();
            headParam->set ((float) xml->getDoubleAttribute ("head", 100.0 * defaults.headSize));
            pinnaParam->set ((float) xml->getDoubleAttribute ("pinna", 100.0 * defaults.pinnaSize));
            consoleParam->set (xml->getBoolAttribute ("console", defaults.console) ? 1.0f : 0.0f);
            roomEqParam->set ((float) xml->getDoubleAttribute ("roomEq", 100.0 * defaults.roomEq));
            holdLevelParam->set (xml->getBoolAttribute ("holdLevel", defaults.holdLevel) ? 1.0f : 0.0f);
            bypassParam->set (xml->getBoolAttribute ("bypass", false) ? 1.0f : 0.0f);
        }
}

//==============================================================================
bool SpeakerEmulationNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SpeakerEmulationNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (sampleRate <= 0.0)
        sampleRate = Curve::AudioConstants::defaultSampleRate;

    const int maxBlock = juce::jmax (1, samplesPerBlock);
    ConvolutionDsp::Settings s;
    s.autoLevel = false;   // the responses' own level
    player.setSettings (s);
    player.prepare (sampleRate, 2, maxBlock);   // keeps what's playing, if it's for this rate

    // Waited for, so there's a room from the start (a few tens of ms), but not for a bare one, which
    // can take seconds: it's heard once it's made. Rendering to a file has the time
    preparedRate = sampleRate;   // the builder gives up on any for the last rate
    if (! builder->isThreadRunning())
        builder->startThread (juce::Thread::Priority::normal);
    builder->notify();
    waitUntilBuilt (isNonRealtime() ? 60000 : 1000);

    dryBuffer.setSize (2, maxBlock, false, true, false);
    currentSampleRate = sampleRate;
    bypassMix = bypassParam->isOn() ? 1.0f : 0.0f;
}

void SpeakerEmulationNode::reset()
{
    player.reset();
}

void SpeakerEmulationNode::releaseResources()
{
    dryBuffer.setSize (0, 0);
}

void SpeakerEmulationNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (isSuspended())
        return;

    const int numSamples = buffer.getNumSamples();
    const int capacity = dryBuffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2 || capacity <= 0)
        return;

    // Bypassed and faded out: the input passes through, and nothing runs
    const bool bypassed = bypassParam->isOn();
    if (bypassed && bypassMix >= 1.0f)
        return;

    // Switched back on: with nothing of what was playing when it was switched off
    if (! bypassed && bypassMix >= 1.0f)
        player.reset();

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    if (! bypassed && bypassMix <= 0.0f)
    {
        player.process (left, right, false, numSamples);
        return;
    }

    // Fading, in pieces no longer than the dry copy prepared
    const float step = (float) (1.0 / (0.015 * currentSampleRate));
    const float target = bypassed ? 1.0f : 0.0f;

    for (int start = 0; start < numSamples; start += capacity)
    {
        const int length = juce::jmin (capacity, numSamples - start);
        for (int ch = 0; ch < 2; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, length);

        player.process (left + start, right + start, false, length);

        float mix = bypassMix;
        for (int n = 0; n < length; ++n)
        {
            mix = target > mix ? juce::jmin (target, mix + step) : juce::jmax (target, mix - step);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* out = buffer.getWritePointer (ch, start);
                out[n] += mix * (dryBuffer.getSample (ch, n) - out[n]);
            }
        }
        bypassMix = mix;
    }
}

void SpeakerEmulationNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.manufacturerName = "Thomas Derham";
    description.version = "1.0";
    description.fileOrIdentifier = "SpeakerEmulation";
    description.uniqueId = 0x53504B52; // "SPKR"
    description.isInstrument = false;
    description.numInputChannels = 2;
    description.numOutputChannels = 2;
}
