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
#include <vector>
#include "InternalParameter.h"

namespace Curve
{

//==============================================================================
/**
    The presets of one of Curve's effects: its factory presets, and the user's own, saved as
    files in ~/Library/Audio/Presets/Curve/<effect>/.

    The factory presets are the effect's programs, so another host lists them too when the
    effect runs there as a Curve FX plug-in; the first is Default, every control at its default
    (an effect with models may have a default for each instead). Loading a preset leaves some controls as they are, e.g. Bypass.

    It remembers which preset was loaded last, and whether a control has changed since, so the
    effect's window can show it. The effect saves both in its state (see getStateName() and
    restoreFromState()), so a host that reads the current program after restoring the state, as
    a VST3 host does, doesn't load the preset again over the user's changes.

    It's a ChangeBroadcaster: it tells listeners, on the message thread, when the preset loaded,
    its modified state or the list of user presets changes. A control moved on another thread, by
    MIDI, changes only the modified state, which a window asks for now and then.
*/
class EffectPresets final : public juce::ChangeBroadcaster,
                            private juce::AudioProcessorParameter::Listener
{
public:
    /** One control's setting: its parameter ID, and its value in the control's own units, or its
        text as the control shows it, e.g. "Plate" or "Off". Controls not listed are set to their
        default. */
    struct Setting
    {
        const char* id;
        juce::var value;
    };

    struct Preset
    {
        juce::String name;
        std::vector<Setting> settings;
    };

    /** effectName names the user presets' folder. Untouched are the parameter IDs a preset never
        changes. Without addDefault, the factory presets given start with the effect's own defaults.
        Call attach() once the effect has added its parameters. */
    EffectPresets (juce::String effectName, std::vector<Preset> factoryPresets,
                   juce::StringArray untouchedIDs = { "bypass" }, bool addDefault = true)
        : effect (std::move (effectName)), untouched (std::move (untouchedIDs))
    {
        if (addDefault)
            factory.push_back ({ "Default", {} });
        for (auto& p : factoryPresets)
            factory.push_back (std::move (p));
    }

    ~EffectPresets() override
    {
        if (processor != nullptr)
            for (auto* p : processor->getParameters())
                p->removeListener (this);
    }

    /** Called once a factory preset's controls are set, for settings that aren't controls. */
    std::function<void()> onFactoryLoaded;

    /** Call at the end of the effect's constructor. */
    void attach (juce::AudioProcessor& owner)
    {
        processor = &owner;

        for (auto* p : owner.getParameters())
        {
            auto* identified = dynamic_cast<juce::HostedAudioProcessorParameter*> (p);
            isUntouched.push_back (identified != nullptr && untouched.contains (identified->getParameterID()));
        }

        for (auto* p : owner.getParameters())
        {
            p->addListener (this);

           #if JUCE_DEBUG
            // Every preset names only controls the effect has
            if (auto* withID = dynamic_cast<juce::HostedAudioProcessorParameter*> (p))
                knownIDs.add (withID->getParameterID());
           #endif
        }

       #if JUCE_DEBUG
        for (const auto& preset : factory)
            for (const auto& s : preset.settings)
                jassert (knownIDs.contains (s.id));
       #endif
    }

    /** Whether a preset is being loaded, for an effect where changing one control moves another: a
        preset sets both itself. */
    bool isLoading() const noexcept     { return applying.load(); }

    /** Call when something the effect saves that isn't a control changes, e.g. the file it plays. The
        user's presets have it, so one loaded is now modified; the factory presets leave it alone.
        Message thread. */
    void savedSettingChanged()
    {
        if (applying || modified.load() || ! isCurrentUserPreset())
            return;

        modified = true;
        sendChangeMessage();
    }

    /** For tests: what's wrong with the factory presets, if anything: a control the effect doesn't
        have, a number outside a control's range, or text a control doesn't read back the same. */
    juce::StringArray findProblems() const
    {
        juce::StringArray problems;
        if (processor == nullptr)
            return { "not attached" };

        for (const auto& preset : factory)
        {
            for (const auto& s : preset.settings)
            {
                juce::AudioProcessorParameter* parameter = nullptr;
                for (auto* p : processor->getParameters())
                    if (auto* withID = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); withID != nullptr && withID->getParameterID() == s.id)
                        parameter = p;

                const auto where = preset.name + ": " + s.id;
                if (parameter == nullptr)
                {
                    problems.add (where + " isn't a control");
                }
                else if (s.value.isString())
                {
                    const auto text = parameter->getText (parameter->getValueForText (s.value.toString()), 64);
                    if (! text.equalsIgnoreCase (s.value.toString()))
                        problems.add (where + " reads \"" + s.value.toString() + "\" as \"" + text + "\"");
                }
                else if (auto* internal = dynamic_cast<InternalParameter*> (parameter))
                {
                    const auto& range = internal->getRange();
                    const auto v = (float) s.value;
                    if (v < range.start - 1.0e-4f || v > range.end + 1.0e-4f)
                        problems.add (where + " is " + juce::String (v) + ", outside " + juce::String (range.start) + " to " + juce::String (range.end));
                }
            }
        }
        return problems;
    }

    //==============================================================================
    // The factory presets, as the effect's programs

    int getNumFactory() const noexcept                  { return (int) factory.size(); }
    juce::String getFactoryName (int index) const       { return juce::isPositiveAndBelow (index, getNumFactory()) ? factory[(size_t) index].name : juce::String(); }

    /** The factory preset loaded last, or 0 (the first default) if it was a user preset or none. */
    int getCurrentFactory() const
    {
        const juce::ScopedLock sl (lock);
        return isUser ? 0 : juce::jmax (0, factoryIndexOf (currentName));
    }

    void loadFactory (int index)
    {
        if (processor == nullptr || ! juce::isPositiveAndBelow (index, getNumFactory()))
            return;

        applying = true;
        for (auto* p : processor->getParameters())
        {
            auto* withID = dynamic_cast<juce::HostedAudioProcessorParameter*> (p);
            if (withID == nullptr || untouched.contains (withID->getParameterID()))
                continue;

            float normalised = p->getDefaultValue();
            for (const auto& s : factory[(size_t) index].settings)
                if (withID->getParameterID() == s.id)
                    normalised = toNormalised (*p, s.value);

            p->setValueNotifyingHost (normalised);
        }
        if (onFactoryLoaded != nullptr)
            onFactoryLoaded();
        applying = false;

        setCurrent (factory[(size_t) index].name, false, false);
        processor->updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
    }

    //==============================================================================
    // The user's presets

    juce::File getUserFolder() const
    {
        if (userFolderOverride != juce::File())
            return userFolderOverride;

        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                   .getChildFile ("Library/Audio/Presets/Curve")
                   .getChildFile (juce::File::createLegalFileName (effect));
    }

    /** For tests: keeps the user presets somewhere else. */
    void setUserFolder (const juce::File& folder)       { userFolderOverride = folder; }

    /** The user presets' names, sorted. */
    juce::StringArray getUserNames() const
    {
        juce::StringArray names;
        for (const auto& f : getUserFolder().findChildFiles (juce::File::findFiles, false, "*" + juce::String (fileSuffix)))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }

    juce::File getUserFile (const juce::String& name) const
    {
        // As listed, for one named in the Finder with characters Curve wouldn't use
        if (name.isNotEmpty() && ! name.containsAnyOf ("/\\"))
            if (const auto listed = getUserFolder().getChildFile (name + fileSuffix); listed.existsAsFile())
                return listed;

        return getUserFolder().getChildFile (fileNameFor (name) + fileSuffix);
    }

    /** A name a preset can be saved under: one that leaves a file name once the characters a file
        can't have are taken out, and not one starting with a dot, which would hide the file (and
        the preset, from the list). */
    static bool isUsableName (const juce::String& name)
    {
        return fileNameFor (name).isNotEmpty();
    }

    static juce::String fileNameFor (const juce::String& name)
    {
        return juce::File::createLegalFileName (name.trim()).trimCharactersAtStart (".").trim();
    }

    bool loadUser (const juce::String& name)
    {
        if (processor == nullptr)
            return false;

        auto xml = juce::XmlDocument::parse (getUserFile (name));
        if (xml == nullptr || ! xml->hasTagName (fileTag) || xml->getFirstChildElement() == nullptr)
            return false;

        // Another effect's, put in this one's folder
        if (xml->getStringAttribute ("effect", effect) != effect)
            return false;

        // The effect's own state, as it saved it, keeping the untouched controls as they are
        std::vector<std::pair<juce::AudioProcessorParameter*, float>> kept;
        for (auto* p : processor->getParameters())
            if (auto* withID = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); withID != nullptr && untouched.contains (withID->getParameterID()))
                kept.emplace_back (p, p->getValue());

        juce::MemoryBlock state;
        juce::AudioProcessor::copyXmlToBinary (*xml->getFirstChildElement(), state);

        applying = true;
        processor->setStateInformation (state.getData(), (int) state.getSize());
        for (auto& [p, value] : kept)
            if (! juce::exactlyEqual (p->getValue(), value))
                p->setValueNotifyingHost (value);
        applying = false;

        setCurrent (name, true, false);
        processor->updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
        return true;
    }

    /** Saves the effect's settings as a user preset, replacing any of that name. */
    bool saveUser (const juce::String& name)
    {
        if (processor == nullptr || ! isUsableName (name))
            return false;

        juce::MemoryBlock state;
        processor->getStateInformation (state);
        auto settings = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        if (settings == nullptr)
            return false;

        juce::XmlElement xml (fileTag);
        xml.setAttribute ("effect", effect);
        xml.setAttribute ("version", 1);
        xml.addChildElement (settings.release());

        const auto file = getUserFile (name.trim());
        if (! file.getParentDirectory().createDirectory() || ! xml.writeTo (file))
            return false;

        setCurrent (file.getFileNameWithoutExtension(), true, false);
        sendChangeMessage();
        return true;
    }

    bool renameUser (const juce::String& from, const juce::String& to)
    {
        const auto source = getUserFile (from);
        const auto target = getUserFile (to.trim());
        if (! isUsableName (to) || ! source.existsAsFile() || (target.exists() && target != source) || ! source.moveFileTo (target))
            return false;

        if (isCurrentUser (from))
            setCurrent (target.getFileNameWithoutExtension(), true, isModified());
        sendChangeMessage();
        return true;
    }

    bool deleteUser (const juce::String& name)
    {
        if (! getUserFile (name).moveToTrash())
            return false;

        if (isCurrentUser (name))
            setCurrent ({}, false, false);
        sendChangeMessage();
        return true;
    }

    //==============================================================================
    // The preset loaded last

    /** Its name, or empty if none has been loaded since the effect was added. */
    juce::String getCurrentName() const     { const juce::ScopedLock sl (lock); return currentName; }
    bool isCurrentUserPreset() const        { const juce::ScopedLock sl (lock); return isUser; }
    bool isModified() const noexcept        { return modified.load(); }

    bool isCurrentUser (const juce::String& name) const
    {
        const juce::ScopedLock sl (lock);
        return isUser && currentName == name;
    }

    /** For the effect's state: the preset loaded last, as "Factory:<name>" or "User:<name>",
        and whether a control has changed since. */
    juce::String getStateName() const
    {
        const juce::ScopedLock sl (lock);
        return currentName.isEmpty() ? juce::String() : (isUser ? "User:" : "Factory:") + currentName;
    }

    /** Call at the end of the effect's setStateInformation(), after its controls are set. */
    void restoreFromState (const juce::String& stateName, bool wasModified)
    {
        if (stateName.startsWith ("User:"))
            setCurrent (stateName.fromFirstOccurrenceOf (":", false, false), true, wasModified);
        else if (stateName.startsWith ("Factory:"))
            setCurrent (stateName.fromFirstOccurrenceOf (":", false, false), false, wasModified);
        else
            setCurrent ({}, false, false);
    }

    static constexpr const char* fileSuffix = ".curvepreset";

private:
    static constexpr const char* fileTag = "CURVE_EFFECT_PRESET";

    int factoryIndexOf (const juce::String& name) const
    {
        for (size_t i = 0; i < factory.size(); ++i)
            if (factory[i].name == name)
                return (int) i;
        return -1;
    }

    static float toNormalised (juce::AudioProcessorParameter& p, const juce::var& value)
    {
        if (value.isString())
            return p.getValueForText (value.toString());

        if (auto* internal = dynamic_cast<InternalParameter*> (&p))
            return internal->getRange().convertTo0to1 (internal->getRange().snapToLegalValue ((float) value));

        return juce::jlimit (0.0f, 1.0f, (float) value);
    }

    void setCurrent (const juce::String& name, bool user, bool isNowModified)
    {
        {
            const juce::ScopedLock sl (lock);
            currentName = name;
            isUser = user;
        }
        modified = isNowModified;
        sendChangeMessage();
    }

    // May be the audio thread, moved by MIDI or a host's automation, where telling the listeners
    // could allocate: they look at isModified() themselves as well
    void parameterValueChanged (int index, float) override
    {
        if (applying || modified.load() || (juce::isPositiveAndBelow (index, (int) isUntouched.size()) && isUntouched[(size_t) index]))
            return;

        modified = true;

        if (juce::MessageManager::existsAndIsCurrentThread())
            sendChangeMessage();
    }

    void parameterGestureChanged (int, bool) override {}

    const juce::String effect;
    const juce::StringArray untouched;
    std::vector<Preset> factory;
    std::vector<bool> isUntouched;      // by parameter index; set once, in attach()
    juce::AudioProcessor* processor = nullptr;
    juce::File userFolderOverride;

    juce::CriticalSection lock;
    juce::String currentName;
    bool isUser = false;
    std::atomic<bool> modified { false }, applying { false };

   #if JUCE_DEBUG
    juce::StringArray knownIDs;
   #endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectPresets)
};

//==============================================================================
/** An effect with presets, so its window can offer them (see ScalingEditor). */
struct HasEffectPresets
{
    virtual ~HasEffectPresets() = default;
    virtual EffectPresets& getEffectPresets() = 0;
};

}
