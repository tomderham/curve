// Checks Curve::EffectPresets: factory presets as programs, the controls they leave alone, the
// modified state, saving it in the effect's state, and user presets as files.
// Build and run: tests/effect-presets/run.sh

#include <JuceHeader.h>
#include "../../Source/Plugins/EffectPresets.h"

#include <cstdio>
#include <thread>

namespace
{
int failures = 0;

void check (const char* name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name);
    failures += ok ? 0 : 1;
}

bool near (float a, float b) { return std::abs (a - b) < 0.01f; }

//==============================================================================
// An effect as Curve's are built: InternalParameters, saved as XML, with the preset in its state
class FakeEffect final : public juce::AudioProcessor,
                         public Curve::HasEffectPresets
{
public:
    explicit FakeEffect (const juce::File& userFolder)
        : presets ("Fake", { { "Big Plate", { { "mix", 60.0 }, { "character", "Plate" } } },
                             { "Quiet",     { { "mix", 10.0 } } } },
                   { "bypass", "freeze" })
    {
        InternalParameter::Options percent;
        percent.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        mix = add (std::make_unique<InternalParameter> ("mix", "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, percent));
        character = add (InternalParameter::makeChoice ("character", "Character", { "Modern", "Plate" }, 0));
        bypass = add (InternalParameter::makeBool ("bypass", "Bypass", false));
        freeze = add (InternalParameter::makeBool ("freeze", "Freeze", false));

        presets.setUserFolder (userFolder);
        presets.attach (*this);
    }

    const juce::String getName() const override             { return "Fake"; }
    void prepareToPlay (double, int) override               {}
    void releaseResources() override                        {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override            { return 0.0; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    juce::AudioProcessorEditor* createEditor() override     { return nullptr; }
    bool hasEditor() const override                         { return false; }
    int getNumPrograms() override                           { return presets.getNumFactory(); }
    int getCurrentProgram() override                        { return presets.getCurrentFactory(); }
    void setCurrentProgram (int index) override             { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override  { return presets.getFactoryName (index); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::XmlElement xml ("FAKE_SETTINGS");
        for (auto* p : { mix, character, bypass, freeze })
            xml.setAttribute (p->getParameterID(), (double) p->get());
        if (const auto preset = presets.getStateName(); preset.isNotEmpty())
        {
            xml.setAttribute ("preset", preset);
            xml.setAttribute ("presetModified", presets.isModified());
        }
        copyXmlToBinary (xml, dest);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            for (auto* p : { mix, character, bypass, freeze })
                p->set ((float) xml->getDoubleAttribute (p->getParameterID()));
            presets.restoreFromState (xml->getStringAttribute ("preset"), xml->getBoolAttribute ("presetModified"));
        }
    }

    Curve::EffectPresets& getEffectPresets() override       { return presets; }

    InternalParameter *mix = nullptr, *character = nullptr, *bypass = nullptr, *freeze = nullptr;

private:
    InternalParameter* add (std::unique_ptr<InternalParameter> p)
    {
        auto* raw = p.get();
        addParameter (p.release());
        return raw;
    }

    Curve::EffectPresets presets;
};
}

int main()
{
    // Change messages only queue: nothing here runs the message loop
    juce::MessageManager::getInstance();

    const auto folder = juce::File::createTempFile ("curve-effect-presets");
    folder.createDirectory();

    {
        FakeEffect fx (folder);
        auto& presets = fx.getEffectPresets();

        // Factory presets, as programs
        check ("Default comes first",                     fx.getNumPrograms() == 3 && fx.getProgramName (0) == "Default");
        check ("factory names in order",                  fx.getProgramName (1) == "Big Plate" && fx.getProgramName (2) == "Quiet");
        check ("no preset loaded at first",               presets.getCurrentName().isEmpty() && ! presets.isModified());

        fx.bypass->set (1.0f);
        fx.freeze->set (1.0f);
        fx.setCurrentProgram (1);
        check ("a number sets the control",               near (fx.mix->get(), 60.0f));
        check ("text sets a choice",                      fx.character->getIndex() == 1);
        check ("Bypass left as it was",                   fx.bypass->isOn());
        check ("Freeze left as it was",                   fx.freeze->isOn());
        check ("loaded, not modified",                    presets.getCurrentName() == "Big Plate" && ! presets.isModified());
        check ("current program follows",                 fx.getCurrentProgram() == 1);

        fx.setCurrentProgram (2);
        check ("a control not named goes to its default", fx.character->getIndex() == 0 && near (fx.mix->get(), 10.0f));

        fx.bypass->set (0.0f);
        check ("Bypass doesn't count as a change",        ! presets.isModified());
        fx.mix->set (25.0f);
        check ("a control changed marks it modified",     presets.isModified());
        check ("still the same program",                  fx.getCurrentProgram() == 2);

        fx.setCurrentProgram (0);
        check ("Default puts every control back",         near (fx.mix->get(), 30.0f) && fx.character->getIndex() == 0 && ! presets.isModified());

        // In the effect's state, so a host restoring it doesn't load the preset again
        fx.setCurrentProgram (1);
        fx.mix->set (70.0f);
        juce::MemoryBlock state;
        fx.getStateInformation (state);

        FakeEffect restored (folder);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        auto& restoredPresets = restored.getEffectPresets();
        check ("restored: the preset's name",             restoredPresets.getCurrentName() == "Big Plate" && ! restoredPresets.isCurrentUserPreset());
        check ("restored: still modified",                restoredPresets.isModified());
        check ("restored: the user's settings, not the preset's", near (restored.mix->get(), 70.0f));
        check ("restored: the current program",           restored.getCurrentProgram() == 1);

        // User presets
        check ("no user presets at first",                presets.getUserNames().isEmpty());
        check ("saved",                                   presets.saveUser ("My Verb"));
        check ("listed",                                  presets.getUserNames() == juce::StringArray { "My Verb" });
        check ("the saved one is current, not modified",  presets.isCurrentUser ("My Verb") && ! presets.isModified());
        check ("as a file in the folder",                 folder.getChildFile ("My Verb.curvepreset").existsAsFile());
        check ("a user preset isn't a program",           fx.getCurrentProgram() == 0);

        fx.setCurrentProgram (2);
        fx.bypass->set (1.0f);
        check ("loaded",                                  presets.loadUser ("My Verb"));
        check ("loaded: its settings",                    near (fx.mix->get(), 70.0f) && fx.character->getIndex() == 1);
        check ("loaded: Bypass left as it was",           fx.bypass->isOn());
        check ("loaded: current, not modified",           presets.isCurrentUser ("My Verb") && ! presets.isModified());
        check ("a missing one isn't loaded",              ! presets.loadUser ("Nothing"));

        check ("renamed",                                 presets.renameUser ("My Verb", "Hall 2"));
        check ("renamed: listed under its new name",      presets.getUserNames() == juce::StringArray { "Hall 2" });
        check ("renamed: still current",                  presets.isCurrentUser ("Hall 2"));

        presets.saveUser ("Another");
        check ("not renamed over another",                ! presets.renameUser ("Hall 2", "Another"));
        check ("no name that's only symbols or dots",     ! presets.saveUser ("///") && ! presets.saveUser (".") && ! presets.renameUser ("Hall 2", ".."));
        check ("a leading dot doesn't hide it",           presets.saveUser (".Dotted") && presets.getUserNames().contains ("Dotted"));
        presets.deleteUser ("Dotted");
        presets.saveUser ("Another");
        check ("sorted",                                  presets.getUserNames() == juce::StringArray { "Another", "Hall 2" });

        check ("deleted",                                 presets.deleteUser ("Another"));
        check ("deleted: no longer current",              presets.getCurrentName().isEmpty());
        check ("deleted: not listed",                     presets.getUserNames() == juce::StringArray { "Hall 2" });

        check ("renamed in case only",                    presets.renameUser ("Hall 2", "hall 2") && presets.getUserNames() == juce::StringArray { "hall 2" });

        // Named in the Finder, with characters Curve leaves out; one that isn't a preset; and another effect's
        presets.saveUser ("Lead 2");
        presets.getUserFile ("Lead 2").moveFileTo (folder.getChildFile ("Lead #2.curvepreset"));
        check ("one named in the Finder is found",        presets.getUserNames().contains ("Lead #2") && presets.loadUser ("Lead #2") && presets.isCurrentUser ("Lead #2"));
        check ("and renamed",                             presets.renameUser ("Lead #2", "Lead 3") && ! presets.getUserNames().contains ("Lead #2"));
        folder.getChildFile ("Broken.curvepreset").replaceWithText ("<nothing");
        check ("a damaged one isn't loaded",              ! presets.loadUser ("Broken") && presets.isCurrentUser ("Lead 3"));
        const auto other = folder.getChildFile ("Other.curvepreset");
        other.replaceWithText (presets.getUserFile ("Lead 3").loadFileAsString().replace ("effect=\"Fake\"", "effect=\"Another\""));
        check ("nor another effect's",                    ! presets.loadUser ("Other"));

        // Moved on another thread, as by MIDI on the audio thread: modified, without a message
        presets.loadUser ("Lead 3");
        presets.dispatchPendingMessages();
        struct Counter final : public juce::ChangeListener
        {
            int count = 0;
            void changeListenerCallback (juce::ChangeBroadcaster*) override { ++count; }
        } counter;
        presets.addChangeListener (&counter);
        std::thread ([&fx] { fx.mix->setValueNotifyingHost (0.9f); }).join();
        presets.dispatchPendingMessages();
        check ("moved on another thread: modified, no message sent", presets.isModified() && counter.count == 0);
        presets.removeChangeListener (&counter);
    }

    folder.deleteRecursively();
    juce::MessageManager::deleteInstance();
    juce::DeletedAtShutdown::deleteAll();

    std::printf ("%s\n", failures == 0 ? "All effect preset tests passed" : "Some effect preset tests FAILED");
    return failures == 0 ? 0 : 1;
}
