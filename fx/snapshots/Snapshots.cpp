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

// Draws the window of each of Curve's effects to a PNG, in Curve's look, at its usual size and
// narrower, to check their layouts without opening each one.
//
//   build-fx/CurveFX_Snapshots_artefacts/Release/CurveFX_Snapshots <output folder> [effect]
//
// Draws only one effect, if it's named, such as DigitalDelay.
// With --text-fit instead of a folder, draws nothing, and checks that the text in each window fits
// (see TextFit.h), or only one effect's, if it's named after it; --list names them all.
// --window-stretch checks how windows that stretch are dragged (see WindowStretch.h).
// --resize-handle checks the handle the plug-ins' windows have in other hosts (see ResizeHandle.h), of
// one effect, if it's named, and draws it in a folder, if one's given after that.
// tests/editor-text-fit runs them all.

#include <JuceHeader.h>
#include "UI/CurveLookAndFeel.h"
#include "EffectPresetBar.h"
#include "TextFit.h"
#include "WindowStretch.h"
#include "ResizeHandle.h"

#define CURVE_SNAPSHOT_EFFECTS(X) \
    X (ABSwitch) X (Clipper) X (Compressor) X (Crossfeed) X (Delay) X (DigitalDelay) X (Granular) X (EnvelopeFilter) \
    X (Exciter) X (Gain) X (GraphicEq) X (GuitarAmp) X (BassAmp) X (IRLoader) X (IRCapture) X (NamCapture) X (MatrixConvolver) X (Modulation) X (NoiseGate) X (Pan) X (Phaser) \
    X (Pitch) X (Resonator) X (Reverb) X (Rotary) X (DeEsser) X (Saturation) X (Drive) X (SpeakerEmulation) X (StereoUtility) X (TapeEcho) \
    X (Tremolo) X (Volume) X (Widener)

// Those with no picture, but whose text is checked
#define CURVE_TEXT_FIT_EFFECTS(X) X (Looper) X (NamLoader) X (Tuner)

// Those that are plug-ins for other hosts too (see ../CMakeLists.txt)
#define CURVE_FX_PLUG_INS(X) \
    X (GuitarAmp) X (BassAmp) X (IRLoader) X (Drive) X (Saturation) X (Exciter) X (GraphicEq) X (Compressor) X (DeEsser) X (NoiseGate) \
    X (Modulation) X (Phaser) X (Tremolo) X (Rotary) X (EnvelopeFilter) X (DigitalDelay) X (TapeEcho) X (Granular) X (Reverb) X (Pitch) \
    X (Resonator) X (Widener) X (SpeakerEmulation) X (Chords) X (HarmonyIdeas) X (Looper)

#include "ABSwitchNode.h"
#include "ClipperNode.h"
#include "CompressorNode.h"
#include "CrossfeedNode.h"
#include "DelayNode.h"
#include "DigitalDelayNode.h"
#include "GranularNode.h"
#include "EnvelopeFilterNode.h"
#include "ExciterNode.h"
#include "GainNode.h"
#include "GraphicEqNode.h"
#include "GuitarAmpNode.h"
#include "BassAmpNode.h"
#include "IRLoaderNode.h"
#include "MatrixConvolverNode.h"
#include "IRCaptureNode.h"
#include "NamCaptureNode.h"
#include "ModulationNode.h"
#include "NoiseGateNode.h"
#include "PanNode.h"
#include "PhaserNode.h"
#include "PitchNode.h"
#include "ResonatorNode.h"
#include "ReverbNode.h"
#include "RotaryNode.h"
#include "DeEsserNode.h"
#include "SaturationNode.h"
#include "SpeakerEmulationNode.h"
#include "StereoUtilityNode.h"
#include "TapeEchoNode.h"
#include "TremoloNode.h"
#include "VolumeNode.h"
#include "WidenerNode.h"
#include "LooperNode.h"
#include "NamLoaderNode.h"
#include "TunerNode.h"
#include "ChordsNode.h"
#include "HarmonyIdeasNode.h"

juce::PropertiesFile* getUserSettings();
juce::PropertiesFile* getUserSettings() { return nullptr; }

// The top of every window, stacked, to compare their title rows at a glance
static juce::Array<juce::Image> strips;

static int presetProblems = 0;

/** Checks the effect's factory presets, and that each loads and is reported back as loaded. */
static void checkPresets (juce::AudioProcessor& processor, const juce::String& name)
{
    auto* withPresets = dynamic_cast<Curve::HasEffectPresets*> (&processor);
    if (withPresets == nullptr)
        return;

    auto& presets = withPresets->getEffectPresets();
    auto problems = presets.findProblems();
    for (int i = 0; i < processor.getNumPrograms(); ++i)
    {
        processor.setCurrentProgram (i);
        if (processor.getCurrentProgram() != i || presets.getCurrentName() != processor.getProgramName (i) || presets.isModified())
            problems.add (processor.getProgramName (i) + " doesn't load cleanly");
    }
    processor.setCurrentProgram (0);

    std::printf ("%s: %d presets, %s\n", name.toRawUTF8(), processor.getNumPrograms() - 1,
                 problems.isEmpty() ? "ok" : "PROBLEMS");
    for (const auto& p : problems)
        std::printf ("    %s\n", p.toRawUTF8());
    presetProblems += problems.size();
}

static void snapshot (juce::AudioProcessor& processor, const juce::String& name, const juce::File& folder)
{
    checkPresets (processor, name);

    // With a preset loaded and a control changed since, to show both in the title row
    if (auto* withPresets = dynamic_cast<Curve::HasEffectPresets*> (&processor))
    {
        withPresets->getEffectPresets().loadFactory (juce::jmin (2, withPresets->getEffectPresets().getNumFactory() - 1));
        if (auto* first = processor.getParameters()[0])
            first->setValueNotifyingHost (first->getValue() * 0.9f);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());

    // The change messages the bar waits for
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    if (editor == nullptr)
        return;

    const auto save = [&] (const juce::String& suffix)
    {
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        const auto file = folder.getChildFile (name + suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
        std::printf ("%s  %d x %d\n", file.getFileName().toRawUTF8(), editor->getWidth(), editor->getHeight());

        juce::Image strip (juce::Image::ARGB, 1400, 96, true);
        juce::Graphics g (strip);
        g.fillAll (juce::Colours::black);
        g.drawImageAt (image.getClippedImage ({ 0, 0, juce::jmin (image.getWidth(), 1150), juce::jmin (image.getHeight(), 96) }), 240, 0);
        g.setColour (juce::Colours::white);
        g.setFont (22.0f);
        g.drawText (name + suffix, 8, 0, 228, 96, juce::Justification::centredLeft);
        strips.add (strip);
    };

    save ({});

    // Each model, for effects with a Model choice
    for (auto* p : processor.getParameters())
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); hosted != nullptr && hosted->getParameterID() == "model")
        {
            const auto original = p->getValue();
            const int count = p->getNumSteps();
            for (int i = 0; i < count; ++i)
            {
                p->setValueNotifyingHost ((float) i / (float) juce::jmax (1, count - 1));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
                save ("-model" + juce::String (i + 1));

                // The Guitar Amp's channels, with controls of their own
                if (auto* amp = dynamic_cast<GuitarAmpNode*> (&processor))
                {
                    const char* const channels[] = { "jacks", "channel30", "channel85", "mode100", "circuit80" };
                    auto& channel = amp->getParameterFor (channels[juce::jlimit (0, 4, i)]);
                    const auto chosen = channel.getValue();
                    for (int c = 0; c < channel.getNumSteps(); ++c)
                    {
                        channel.setValueNotifyingHost ((float) c / (float) juce::jmax (1, channel.getNumSteps() - 1));
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
                        save ("-model" + juce::String (i + 1) + "-channel" + juce::String (c + 1));
                    }
                    channel.setValueNotifyingHost (chosen);

                    // American 100 has two knobs more with its tremolo on
                    if (i == GuitarAmpNode::american100)
                    {
                        auto& tremolo = amp->getParameterFor ("tremolo");
                        const auto was = tremolo.getValue();
                        tremolo.setValueNotifyingHost (1.0f);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
                        save ("-model" + juce::String (i + 1) + "-tremolo");
                        tremolo.setValueNotifyingHost (was);
                    }
                }

                // The Bass Amp's Bi-Amp has two knobs more
                if (auto* amp = dynamic_cast<BassAmpNode*> (&processor); amp != nullptr && i == BassAmpNode::solidState400)
                {
                    auto& biAmp = amp->getParameterFor ("biAmp");
                    const auto was = biAmp.getValue();
                    biAmp.setValueNotifyingHost (1.0f);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
                    save ("-model" + juce::String (i + 1) + "-biamp");
                    biAmp.setValueNotifyingHost (was);
                }

                // Drive's circuits, each with knobs of its own
                if (auto* drive = dynamic_cast<DriveNode*> (&processor))
                {
                    InternalParameter* circuits[] = { &drive->getOverdriveCircuitParameter(), &drive->getDistortionCircuitParameter(),
                                                      &drive->getFuzzCircuitParameter(), &drive->getBoostCircuitParameter() };
                    auto& circuit = *circuits[juce::jlimit (0, 3, i)];
                    const auto chosen = circuit.getValue();
                    for (int c = 0; c < circuit.getNumSteps(); ++c)
                    {
                        circuit.setValueNotifyingHost ((float) c / (float) juce::jmax (1, circuit.getNumSteps() - 1));
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
                        save ("-model" + juce::String (i + 1) + "-circuit" + juce::String (c + 1));
                    }
                    circuit.setValueNotifyingHost (chosen);
                }

                // Rotary's Drum without its speaker, which has no amp to drive
                if (auto* rotary = dynamic_cast<RotaryNode*> (&processor); rotary != nullptr && i == 1)
                {
                    rotary->getSpeakerParameter().setValueNotifyingHost (0.0f);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
                    save ("-model2-no-speaker");
                    rotary->getSpeakerParameter().setValueNotifyingHost (1.0f);
                }

                // The Tremolo's note value, in the rate's place
                if (auto* tremolo = dynamic_cast<TremoloNode*> (&processor); tremolo != nullptr)
                {
                    auto& sync = tremolo->getSyncParameter();
                    const auto was = sync.getValue();
                    sync.setValueNotifyingHost (1.0f);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
                    save ("-model" + juce::String (i + 1) + "-sync");
                    sync.setValueNotifyingHost (was);
                }

                // The Digital Delay's modes, which change its picture and a knob
                if (auto* digital = dynamic_cast<DigitalDelayNode*> (&processor); digital != nullptr && i == 0)
                {
                    auto& mode = digital->getModeParameter();
                    const auto chosen = mode.getValue();
                    for (int m = 1; m < mode.getNumSteps(); ++m)
                    {
                        mode.setValueNotifyingHost ((float) m / (float) (mode.getNumSteps() - 1));
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
                        save ("-mode" + juce::String (m + 1));
                    }
                    mode.setValueNotifyingHost (chosen);
                }

                // And narrowed, for a model with a narrow layout of its own
                const auto modelSize = editor->getBounds();
                editor->setSize (juce::jmax (180, modelSize.getWidth() * 6 / 10), modelSize.getHeight() * 14 / 10);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                save ("-model" + juce::String (i + 1) + "-narrow");
                editor->setSize (modelSize.getWidth(), modelSize.getHeight());
            }
            p->setValueNotifyingHost (original);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        }

    // The Reverb's characters, then with Shimmer and Bloom on, which show more controls
    if (auto* reverb = dynamic_cast<ReverbNode*> (&processor))
    {
        auto& character = reverb->getCharacterParameter();
        const auto chosen = character.getValue();
        for (int c = 1; c < character.getNumSteps(); ++c)
        {
            character.setValueNotifyingHost ((float) c / (float) (character.getNumSteps() - 1));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            save ("-character" + juce::String (c + 1));
        }
        character.setValueNotifyingHost (chosen);
        const auto shimmer = reverb->getShimmerParameter().getValue(), bloom = reverb->getBloomParameter().getValue();
        reverb->getShimmerParameter().setValueNotifyingHost (1.0f);
        reverb->getBloomParameter().setValueNotifyingHost (0.7f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        save ("-stages");
        reverb->getShimmerParameter().setValueNotifyingHost (shimmer);
        reverb->getBloomParameter().setValueNotifyingHost (bloom);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    }

    // Granular's modes, each with its own picture and controls
    if (auto* granular = dynamic_cast<GranularNode*> (&processor))
    {
        auto& mode = granular->getControl ("mode");
        const float chosen = mode.get();
        for (int m = 1; m < mode.getNumSteps(); ++m)
        {
            mode.set ((float) m);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            save ("-mode" + juce::String (m + 1));
        }
        mode.set (chosen);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    }

    // Narrower, as a window dragged tall and thin, for an effect's narrow layout
    const auto size = editor->getBounds();
    editor->setSize (juce::jmax (180, size.getWidth() * 6 / 10), size.getHeight() * 14 / 10);
    save ("-narrow");

    processor.editorBeingDeleted (editor.get());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::Font::setDefaultMinimumHorizontalScaleFactor (1.0f);
    CurveLookAndFeel look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    Curve::EffectHelp::handler() = [] (const juce::String&) {};

    if (argc > 1 && juce::String (argv[1]) == "--list")
    {
       #define CURVE_LIST(name) std::printf ("%s\n", #name);
        CURVE_SNAPSHOT_EFFECTS (CURVE_LIST)
        CURVE_TEXT_FIT_EFFECTS (CURVE_LIST)
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    if (argc > 1 && juce::String (argv[1]) == "--window-stretch")
    {
        const int failed = WindowStretchCheck().run();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return failed == 0 ? 0 : 1;
    }

    if (argc > 1 && juce::String (argv[1]) == "--resize-handle")
    {
        const juce::String only (argc > 2 ? argv[2] : "");
        const auto folder = argc > 3 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]) : juce::File();
        int checked = 0, failed = 0;
       #define CURVE_RESIZE_HANDLE(name) \
            if (only.isEmpty() || only == #name) { ++checked; failed += ResizeHandleCheck<name##Node> (#name).run (folder); }
        CURVE_FX_PLUG_INS (CURVE_RESIZE_HANDLE)
        return checked > 0 && failed == 0 ? 0 : 1;
    }

    if (argc > 1 && juce::String (argv[1]) == "--text-fit")
    {
        const juce::String only (argc > 2 ? argv[2] : "");
        int checked = 0, cutShort = 0;
       #define CURVE_TEXT_FIT(name) \
            if (only.isEmpty() || only == #name) { name##Node node; ++checked; cutShort += TextFitCheck (node, #name).run(); }
        CURVE_SNAPSHOT_EFFECTS (CURVE_TEXT_FIT)
        CURVE_TEXT_FIT_EFFECTS (CURVE_TEXT_FIT)

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return checked > 0 && cutShort == 0 ? 0 : 1;
    }

    const juce::File folder (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory());
    folder.createDirectory();

    const juce::String only (argc > 2 ? argv[2] : "");
   #define CURVE_SNAPSHOT(name) if (only.isEmpty() || only == #name) { name##Node node; snapshot (node, #name, folder); }
    CURVE_SNAPSHOT_EFFECTS (CURVE_SNAPSHOT)

    // Those whose text only is checked, if one's named
    if (only.isNotEmpty())
    {
        CURVE_TEXT_FIT_EFFECTS (CURVE_SNAPSHOT)
    }

    // In sheets of a dozen
    for (int sheet = 0; sheet * 12 < strips.size(); ++sheet)
    {
        const int count = juce::jmin (12, strips.size() - sheet * 12);
        juce::Image all (juce::Image::ARGB, 1400, count * 100, true);
        juce::Graphics g (all);
        for (int i = 0; i < count; ++i)
            g.drawImageAt (strips[sheet * 12 + i], 0, i * 100);
        const auto file = folder.getChildFile ("strips-" + juce::String (sheet + 1) + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (all, out);
    }

    strips.clear();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    return presetProblems == 0 ? 0 : 1;
}
