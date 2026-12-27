/*  The Headphone Speaker Emulation node: its parameters' text; what it plays, against the responses
    SpeakerEmulationDsp makes; a preset from before it had settings; its saved state; a change of
    setting rebuilding the responses and crossfading to them without a click; the tail length; another
    sample rate; and bypass.

    Built against Curve's own SpeakerEmulationNode.cpp (see run.sh). The responses themselves are
    tested in tests/speaker-emulation-dsp, the convolution in tests/convolution-dsp.
*/

#include "../../Source/Plugins/SpeakerEmulationNode.h"
#include <cmath>
#include <cstdio>
#include <thread>

juce::AudioProcessorEditor* SpeakerEmulationNode::createEditor() { return nullptr; }
juce::PropertiesFile* getUserSettings() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static void run (SpeakerEmulationNode& node, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;
    node.processBlock (buffer, midi);
}

/** Silence for `seconds` (letting new responses fade in), then an impulse on the left; what comes out. */
static juce::AudioBuffer<float> impulseResponse (SpeakerEmulationNode& node, double rate, int length, double seconds = 0.2)
{
    juce::AudioBuffer<float> buffer (2, 64);
    for (int i = 0; i < (int) (seconds * rate / 64.0); ++i)
    {
        buffer.clear();
        run (node, buffer);
    }

    juce::AudioBuffer<float> result (2, length);
    result.clear();
    for (int start = 0; start < length; start += 64)
    {
        buffer.clear();
        if (start == 0)
            buffer.setSample (0, 0, 1.0f);
        run (node, buffer);
        for (int ch = 0; ch < 2; ++ch)
            result.copyFrom (ch, start, buffer, ch, 0, juce::jmin (64, length - start));
    }
    return result;
}

/** The largest difference from the left speaker's responses (LL on the left, LR on the right). */
static double errorAgainst (const juce::AudioBuffer<float>& out, const ConvolutionDsp::Matrix& m)
{
    double err = 0.0;
    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        const float ll = i < (int) m[0][0].size() ? m[0][0][(size_t) i] : 0.0f;
        const float lr = i < (int) m[0][1].size() ? m[0][1][(size_t) i] : 0.0f;
        err = std::max ({ err, (double) std::abs (out.getSample (0, i) - ll), (double) std::abs (out.getSample (1, i) - lr) });
    }
    return err;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    // Parameters' text
    {
        SpeakerEmulationNode node;
        auto& a = node.getAmbienceParameter();
        check ("Ambience all the way down reads Off", a.getText (0.0f, 20) == "Off");
        a.set (3.0f);
        check ("Ambience +3 reads +3.0 dB", a.getText (a.getValue(), 20) == "+3.0 dB");
        a.set (0.0f);
        check ("Ambience 0 reads 0.0 dB", a.getText (a.getValue(), 20) == "0.0 dB");
        check ("Size's default reads 100%", node.getSizeParameter().getText (node.getSizeParameter().getDefaultValue(), 20) == "100%");
        check ("Size's default is the middle of the knob", std::abs (node.getSizeParameter().getDefaultValue() - 0.5f) < 0.01f);
    }

    const double rate = 48000.0;
    const int length = (int) (0.3 * rate);

    // Plays what SpeakerEmulationDsp makes, with no latency; a preset from before it had settings
    // (no state) gets the room as it was
    {
        SpeakerEmulationNode node;
        node.setStateInformation (nullptr, 0);
        node.prepareToPlay (rate, 64);
        const auto out = impulseResponse (node, rate, length);
        check ("Default: plays Classic's responses (LL left, LR right)", errorAgainst (out, SpeakerEmulationDsp::makeClassic (rate)) < 1.0e-5);
        check ("Default: tail is 256 ms", std::abs (node.getTailLengthSeconds() - 0.256) < 1.0e-9);
    }

    // Saved state round trip
    {
        SpeakerEmulationNode a;
        a.getAmbienceParameter().set (-4.5f);
        a.getSizeParameter().set (150.0f);
        a.getDampingParameter().set (40.0f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        SpeakerEmulationNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("State: Ambience, Size, Damping and bypass come back",
               std::abs (b.getAmbienceParameter().get() + 4.5f) < 0.01f && std::abs (b.getSizeParameter().get() - 150.0f) < 0.01f
               && std::abs (b.getDampingParameter().get() - 40.0f) < 0.01f && b.getBypassParam().isOn());
    }

    // A change rebuilds the responses, off the audio thread, and crossfades to them
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.getAmbienceParameter().set (-6.0f);
        node.getDampingParameter().set (50.0f);
        check ("A change: rebuilt within 2 s", node.waitUntilBuilt (2000));
        {
            int seen = 0;
            SpeakerEmulationDsp::Tail picture;
            const bool first = node.getNewPicture (seen, picture), again = node.getNewPicture (seen, picture);
            check ("Its picture: once per build, starting with the speakers", first && ! again && picture.seconds > 0.0 && picture.left.size() == 160
                                                                                   && *std::max_element (picture.left.begin(), picture.left.end()) > 0.9f
                                                                                   && picture.left.back() < 0.1f);
        }
        SpeakerEmulationDsp::Settings s;
        s.ambienceDb = -6.0;
        s.damping = 0.5;
        const auto out = impulseResponse (node, rate, length);
        check ("A change: then plays the new responses", errorAgainst (out, SpeakerEmulationDsp::makeClassic (rate, s)) < 1.0e-5);
        node.getSizeParameter().set (200.0f);
        node.waitUntilBuilt (2000);
        check ("Size 200%: tail is 512 ms", std::abs (node.getTailLengthSeconds() - 0.512) < 1.0e-9);
        node.getAmbienceParameter().set (-30.0f);
        check ("Ambience off: tail is the crossfeed's", std::abs (node.getTailLengthSeconds() - CrossfeedDsp::tailSeconds) < 1.0e-9);
    }

    // Natural: its settings come back from a preset, and it plays Natural's responses
    {
        SpeakerEmulationNode a;
        a.getModelParameter().set (1.0f);
        a.getWidthParameter().set (6.2f);
        a.getLengthParameter().set (7.4f);
        a.getHeightParameter().set (3.1f);
        a.getDistanceParameter().set (1.8f);
        a.getAngleParameter().set (35.0f);
        a.getTreatmentParameter().set (70.0f);
        a.getReflectionsParameter().set (30.0f);
        a.getMonitorsParameter().set (3.0f);
        a.getHeadParameter().set (108.0f);
        a.getPinnaParameter().set (91.0f);
        a.getConsoleParameter().set (1.0f);
        a.getRoomEqParameter().set (40.0f);
        a.getFinishParameter().set (1.0f);
        a.getHoldLevelParameter().set (0.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);
        SpeakerEmulationNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("State: Natural and its room come back",
               b.getModelParameter().getIndex() == 1 && std::abs (b.getWidthParameter().get() - 6.2f) < 0.01f
               && std::abs (b.getLengthParameter().get() - 7.4f) < 0.01f && std::abs (b.getHeightParameter().get() - 3.1f) < 0.01f
               && std::abs (b.getDistanceParameter().get() - 1.8f) < 0.01f && std::abs (b.getAngleParameter().get() - 35.0f) < 0.01f
               && std::abs (b.getTreatmentParameter().get() - 70.0f) < 0.01f && std::abs (b.getReflectionsParameter().get() - 30.0f) < 0.01f
               && b.getMonitorsParameter().getIndex() == 3 && std::abs (b.getHeadParameter().get() - 108.0f) < 0.01f
               && std::abs (b.getPinnaParameter().get() - 91.0f) < 0.01f && b.getConsoleParameter().isOn()
               && std::abs (b.getRoomEqParameter().get() - 40.0f) < 0.01f && b.getFinishParameter().getIndex() == 1 && ! b.getHoldLevelParameter().isOn());

        // A preset from before Natural: Classic
        juce::XmlElement old ("SPEAKER_EMULATION_SETTINGS");
        old.setAttribute ("ambience", -2.0);
        old.setAttribute ("version", 1);
        juce::MemoryBlock oldState;
        juce::AudioProcessor::copyXmlToBinary (old, oldState);
        b.setStateInformation (oldState.getData(), (int) oldState.getSize());
        check ("State: a preset from before Natural is Classic", b.getModelParameter().getIndex() == 0);
        check ("State: a preset from before Hold Level holds it", b.getHoldLevelParameter().isOn());
        check ("State: a preset from before Finish is Panels", b.getFinishParameter().getIndex() == 0);

        SpeakerEmulationNode node;
        node.getModelParameter().set (1.0f);
        node.getTreatmentParameter().set (70.0f);
        node.getReflectionsParameter().set (20.0f);
        node.getMonitorsParameter().set (1.0f);
        node.getHeadParameter().set (110.0f);
        node.getPinnaParameter().set (95.0f);
        node.getConsoleParameter().set (1.0f);
        node.getRoomEqParameter().set (50.0f);
        node.getFinishParameter().set (1.0f);
        node.prepareToPlay (rate, 64);
        node.waitUntilBuilt (60000);   // prepareToPlay waits a second at most, which a busy machine can take longer than
        SpeakerEmulationDsp::Settings s;
        s.model = SpeakerEmulationDsp::Model::natural;
        s.treatment = 0.7;
        s.reflections = 0.2;
        s.monitors = SpeakerEmulationDsp::Monitors::midfield;
        s.distanceMeters = SpeakerEmulationDsp::defaultDistanceMeters[1];   // Distance followed Monitors
        s.headSize = 1.1;
        s.pinnaSize = 0.95;
        s.console = true;
        s.roomEq = 0.5;
        s.finish = SpeakerEmulationDsp::Finish::wood;
        const auto out = impulseResponse (node, rate, length);
        check ("Natural: plays Natural's responses", errorAgainst (out, SpeakerEmulationDsp::makeNatural (rate, s)) < 1.0e-5);
        check ("Natural: tail is its responses' length", std::abs (node.getTailLengthSeconds() - SpeakerEmulationDsp::responseSeconds (s)) < 1.0e-9);
        check ("Natural: Width reads in meters", node.getWidthParameter().getText (node.getWidthParameter().getValue(), 20) == "5.3 m");
        {
            SpeakerEmulationNode fresh;
            const SpeakerEmulationDsp::Settings defaults;
            check ("Natural: a new node's Treatment, Reflections, Finish, Monitors, Head, Pinna, Console and Room EQ are the defaults",
                   std::abs (fresh.getTreatmentParameter().get() - (float) (100.0 * defaults.treatment)) < 0.01f
                   && std::abs (fresh.getReflectionsParameter().get() - (float) (100.0 * defaults.reflections)) < 0.01f
                   && fresh.getMonitorsParameter().getIndex() == (int) defaults.monitors
                   && fresh.getFinishParameter().getIndex() == (int) defaults.finish
                   && std::abs (fresh.getHeadParameter().get() - (float) (100.0 * defaults.headSize)) < 0.01f
                   && std::abs (fresh.getPinnaParameter().get() - (float) (100.0 * defaults.pinnaSize)) < 0.01f
                   && fresh.getConsoleParameter().isOn() == defaults.console
                   && std::abs (fresh.getRoomEqParameter().get() - (float) (100.0 * defaults.roomEq)) < 0.01f);
        }

        // The window's Distance and Angle: what the room allows; the settings stay, for a larger room
        {
            SpeakerEmulationNode n;
            n.getModelParameter().set (1.0f);
            const auto degrees = [] (int d) { return juce::String (d) + juce::String::fromUTF8 ("\xc2\xb0"); };
            check ("Placement: as set where it fits", n.getDistanceText (2.5) == "2.50 m" && n.getAngleText (30.0) == degrees (30));
            n.getDistanceParameter().set (10.0f);
            check ("Placement: 10 m in a 7.5 m room reads what fits", n.getDistanceText (10.0) == "7.24 m" && n.getAngleText (30.0) == degrees (19));
            n.getWidthParameter().set (12.0f);
            n.getLengthParameter().set (15.0f);
            check ("Placement: in a large room, as set again", n.getDistanceText (n.getDistanceParameter().get()) == "10.00 m"
                                                                    && n.getAngleText (n.getAngleParameter().get()) == degrees (30));
        }

        // Hold Level off: the same responses, quieter further away; and back, exactly as they were
        {
            SpeakerEmulationNode n;
            n.getModelParameter().set (1.0f);
            n.getWidthParameter().set (8.0f);   // wide enough for 5 m
            n.getDistanceParameter().set (5.0f);
            n.prepareToPlay (rate, 64);
            SpeakerEmulationDsp::Settings far;
            far.model = SpeakerEmulationDsp::Model::natural;
            far.widthMeters = 8.0;
            far.distanceMeters = 5.0;
            const auto held = SpeakerEmulationDsp::makeNatural (rate, far);
            auto half = held;
            SpeakerEmulationDsp::applyGain (half, 0.5);
            check ("Hold Level: on at first, the level held", n.getHoldLevelParameter().isOn()
                                                                  && errorAgainst (impulseResponse (n, rate, length), held) < 1.0e-5);
            n.getHoldLevelParameter().set (0.0f);
            check ("Hold Level off, twice the default distance: half the level", n.waitUntilBuilt (2000)
                                                                                     && errorAgainst (impulseResponse (n, rate, length), half) < 1.0e-5);
            n.getHoldLevelParameter().set (1.0f);
            check ("Hold Level on again: as it was", n.waitUntilBuilt (2000) && errorAgainst (impulseResponse (n, rate, length), held) < 1.0e-5);
        }

        // Distance follows Monitors while it's at the kind's default; not once it's set, nor from a preset
        {
            using SpeakerEmulationDsp::defaultDistanceMeters;
            SpeakerEmulationNode n;
            n.getMonitorsParameter().set (3.0f);
            const bool follows = std::abs (n.getDistanceParameter().get() - (float) defaultDistanceMeters[3]) < 0.01f;
            n.getDistanceParameter().set (1.75f);
            n.getMonitorsParameter().set (0.0f);
            const bool stays = std::abs (n.getDistanceParameter().get() - 1.75f) < 0.01f;
            check ("Monitors: Distance follows the kind's default, until it's set", follows && stays);

            // Changed on another thread, e.g. a host's audio thread: it follows on the message thread
            {
                SpeakerEmulationNode other;
                const float was = other.getDistanceParameter().get();
                std::thread ([&other] { other.getMonitorsParameter().set (3.0f); }).join();
                const bool waits = juce::exactlyEqual (other.getDistanceParameter().get(), was);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                check ("Monitors: changed on another thread, Distance follows on the message thread",
                       waits && std::abs (other.getDistanceParameter().get() - (float) defaultDistanceMeters[3]) < 0.01f);
            }

            n.getDistanceParameter().set ((float) defaultDistanceMeters[0]);
            juce::XmlElement preset ("SPEAKER_EMULATION_SETTINGS");
            preset.setAttribute ("model", "natural");
            preset.setAttribute ("distance", (double) defaultDistanceMeters[0]);
            preset.setAttribute ("monitors", 3);
            preset.setAttribute ("version", 1);
            juce::MemoryBlock block;
            juce::AudioProcessor::copyXmlToBinary (preset, block);
            n.setStateInformation (block.getData(), (int) block.getSize());
            juce::XmlElement older ("SPEAKER_EMULATION_SETTINGS");
            older.setAttribute ("model", "natural");
            older.setAttribute ("distance", 1.5);
            older.setAttribute ("version", 1);
            juce::MemoryBlock olderBlock;
            juce::AudioProcessor::copyXmlToBinary (older, olderBlock);
            SpeakerEmulationNode m;
            m.setStateInformation (olderBlock.getData(), (int) olderBlock.getSize());
            const bool migrated = std::abs (m.getDistanceParameter().get() - (float) defaultDistanceMeters[0]) < 0.01f;
            m.getMonitorsParameter().set (3.0f);
            check ("Monitors: a version 1 state at its 1.5 m default has the kind's default, and follows",
                   migrated && std::abs (m.getDistanceParameter().get() - (float) defaultDistanceMeters[3]) < 0.01f);
            check ("Monitors: a preset's own Distance stays", std::abs (n.getDistanceParameter().get() - (float) defaultDistanceMeters[0]) < 0.01f
                   && n.getMonitorsParameter().getIndex() == 3);
        }

        // Factory presets: each gives the same room whichever was loaded before, Distance not following
        // Monitors, and with speakers where it says, as the room allows
        {
            SpeakerEmulationNode n;
            auto& presets = n.getEffectPresets();
            check ("factory presets name only controls there are, in range", presets.findProblems().isEmpty());
            n.getHeadParameter().set (92.0f);
            n.getPinnaParameter().set (108.0f);

            bool same = true, fits = true, clean = true;
            for (int before = 0; before < presets.getNumFactory(); ++before)
                for (int i = 0; i < presets.getNumFactory(); ++i)
                {
                    SpeakerEmulationNode fresh;
                    fresh.getHeadParameter().set (92.0f);
                    fresh.getPinnaParameter().set (108.0f);
                    fresh.setCurrentProgram (i);
                    n.setCurrentProgram (before);
                    n.setCurrentProgram (i);
                    for (int p = 0; p < n.getParameters().size(); ++p)
                        same = same && std::abs (n.getParameters()[p]->getValue() - fresh.getParameters()[p]->getValue()) < 1.0e-5f;
                    clean = clean && ! presets.isModified() && n.getCurrentProgram() == i;

                    auto& distance = n.getDistanceParameter();
                    auto& angle = n.getAngleParameter();
                    fits = fits && std::abs (n.getDistanceText (distance.get()).getFloatValue() - distance.get()) < 0.011f
                                && std::abs (n.getAngleText (angle.get()).getFloatValue() - angle.get()) < 0.51f;
                }
            check ("a factory preset is the same whichever was loaded before", same && clean);
            check ("its speakers fit its room", fits);
            check ("Head and Pinna are left as they are", std::abs (n.getHeadParameter().get() - 92.0f) < 0.01f && std::abs (n.getPinnaParameter().get() - 108.0f) < 0.01f);

            // Living Room's 2.5 m is Mains' default, with Coaxial speakers
            n.setCurrentProgram (0);
            for (int i = 0; i < n.getNumPrograms(); ++i)
                if (n.getProgramName (i) == "Living Room")
                    n.setCurrentProgram (i);
            check ("Living Room keeps its own Distance", std::abs (n.getDistanceParameter().get() - 2.5f) < 0.01f && n.getMonitorsParameter().getIndex() == 2);

            // In the state, with the change since
            n.getAmbienceParameter().set (3.0f);
            juce::MemoryBlock state;
            n.getStateInformation (state);
            SpeakerEmulationNode restored;
            restored.setStateInformation (state.getData(), (int) state.getSize());
            check ("the preset's name and that it's changed are in the state", restored.getEffectPresets().getCurrentName() == "Living Room"
                                                                              && restored.getEffectPresets().isModified());
        }

        // Back to Classic, rebuilt; updating until then
        node.getModelParameter().set (0.0f);
        check ("Back to Classic: updating at first", node.isUpdating());
        check ("Back to Classic: rebuilt within 2 s", node.waitUntilBuilt (2000));
        juce::Thread::sleep (50);
        check ("Back to Classic: no longer updating", ! node.isUpdating());
        const auto classic = impulseResponse (node, rate, length);
        check ("Back to Classic: plays Classic's responses", errorAgainst (classic, SpeakerEmulationDsp::makeClassic (rate)) < 1.0e-5);
    }

    // No click: a steady tone while Size changes; the change crossfades over 50 ms
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        juce::AudioBuffer<float> buffer (2, 64);
        double phase = 0.0, steadyStep = 0.0, changeStep = 0.0, steadyPeak = 0.0, changePeak = 0.0;
        float last = 0.0f;
        const auto block = [&] (double& step, double& peak)
        {
            for (int i = 0; i < 64; ++i)
            {
                const float v = (float) (0.5 * std::sin (phase));
                phase += 2.0 * juce::MathConstants<double>::pi * 440.0 / rate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }
            run (node, buffer);
            for (int i = 0; i < 64; ++i)
            {
                const float y = buffer.getSample (0, i);
                step = std::max (step, (double) std::abs (y - last));
                peak = std::max (peak, (double) std::abs (y));
                last = y;
            }
        };
        for (int b = 0; b < (int) (1.0 * rate / 64); ++b)
            block (b < (int) (0.5 * rate / 64) ? changeStep : steadyStep, b < (int) (0.5 * rate / 64) ? changePeak : steadyPeak);
        changeStep = changePeak = 0.0;
        node.getSizeParameter().set (180.0f);
        node.waitUntilBuilt (2000);
        for (int b = 0; b < (int) (0.5 * rate / 64); ++b)
            block (changeStep, changePeak);
        std::printf ("        steady: step %.4f peak %.4f; while changing: step %.4f peak %.4f\n", steadyStep, steadyPeak, changeStep, changePeak);
        check ("Changing Size: no step larger than the tone's own (+50%)", changeStep < 1.5 * steadyStep);
        check ("Changing Size: no peak above the steady level (+50%)", changePeak < 1.5 * steadyPeak);
    }

    // Another rate: the responses for it
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.prepareToPlay (96000.0, 128);
        const auto out = impulseResponse (node, 96000.0, (int) (0.3 * 96000.0));
        check ("96 kHz after 48 kHz: plays the 96 kHz responses", errorAgainst (out, SpeakerEmulationDsp::makeClassic (96000.0)) < 1.0e-5);
    }

    // Bypass: after its 15 ms fade, the input passes through untouched
    {
        SpeakerEmulationNode node;
        node.prepareToPlay (rate, 64);
        node.getBypassParam().set (1.0f);
        juce::AudioBuffer<float> buffer (2, 64);
        bool same = true;
        juce::Random random (3);
        for (int b = 0; b < 40; ++b)
        {
            juce::AudioBuffer<float> in (2, 64);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 64; ++i)
                    in.setSample (ch, i, random.nextFloat() - 0.5f);
            buffer.makeCopyOf (in);
            run (node, buffer);
            if (b >= 20)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 64; ++i)
                        same = same && buffer.getSample (ch, i) == in.getSample (ch, i);
        }
        check ("Bypassed: the input passes through untouched", same);
    }

    if (failures > 0)
    {
        std::printf ("\n%d check(s) FAILED\n", failures);
        return 1;
    }
    std::printf ("\nAll speaker emulation node checks passed\n");
    return 0;
}
