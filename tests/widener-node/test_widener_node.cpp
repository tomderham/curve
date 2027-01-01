/*  The Widener node: its saved state, Bass Mono's Off, the layouts it accepts, a mono input reaching both
    sides, each model's mono sum, the crossfade when the model changes, and bypass (and its fade).

    Built against Curve's own WidenerNode.cpp (see run.sh). The processing itself is tested in
    tests/widener-dsp.
*/

#include "../../Source/Plugins/WidenerNode.h"
#include <limits>
#include <cmath>
#include <cstdio>

juce::AudioProcessorEditor* WidenerNode::createEditor() { return nullptr; }

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static bool near (float a, float b) { return std::abs (a - b) < 0.01f; }

static double rms (const juce::AudioBuffer<float>& b, int ch, int from, int to)
{
    double sum = 0.0;
    for (int n = from; n < to; ++n)
        sum += (double) b.getSample (ch, n) * b.getSample (ch, n);
    return std::sqrt (sum / juce::jmax (1, to - from));
}

/** A plucked tone, as a guitar note, starting every 0.25 s, at sample 'at' of the run. */
static float pluck (long long at, double sr)
{
    const double t = std::fmod ((double) at / sr, 0.25);
    const auto k = (unsigned) (at * 2654435761ull >> 7);
    const double noise = ((double) (k & 0xffff) / 32768.0 - 1.0);
    return (float) (0.3 * std::exp (-t / 0.2) * std::sin (2.0 * juce::MathConstants<double>::pi * 196.0 * t)
                    + 0.1 * std::exp (-t / 0.004) * noise);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    juce::MidiBuffer midi;

    std::printf ("The window's picture\n");
    {
        // Averages of the levels in the center and at the sides, from 300 Hz up
        const auto average = [] (const std::vector<float>& v)
        {
            float sum = 0.0f;
            for (size_t i = 30; i < 90; ++i)
                sum += v[i];
            return sum / 60.0f;
        };
        WidenerNode node;
        node.getModelParameter().set ((float) WidenerNode::spreadModel);
        node.getAmountParameter().set (0.0f);
        auto p = node.previewLevels (96);
        check ("Spread at 0: the center at 0 dB, nothing at the sides", std::abs (average (p.center)) < 0.5f && average (p.sides) < -40.0f);
        node.getAmountParameter().set (100.0f);
        p = node.previewLevels (96);
        check ("Spread at 100: the center unchanged, the sides up", std::abs (average (p.center)) < 0.5f && average (p.sides) > -12.0f);

        node.getModelParameter().set ((float) WidenerNode::widthModel);
        node.getGuardParameter().set (0.0f);
        node.getWidthParameter().set (100.0f);
        const float unchanged = average (node.previewLevels (96).sides);
        node.getWidthParameter().set (200.0f);
        const float wide = average (node.previewLevels (96).sides);
        check ("Width at 200%: the sides 6 dB up", node.hasMonoInput() || std::abs (wide - unchanged - 6.0f) < 1.0f);
        node.getGuardParameter().set (1.0f);
        const auto guarded = node.previewLevels (96);
        check ("Guard shows: the sides kept to the center's level", average (guarded.sides) < wide - 1.5f && guarded.sides[80] < guarded.center[80] + 1.0f);
    }

    std::printf ("Double's and Micro-Pitch's picture\n");
    {
        using Kind = WidenerNode::Copy::Kind;
        WidenerNode node;
        const auto spreadOf = [&] (auto value)
        {
            double low = 1.0e9, high = -1.0e9;
            for (const auto& c : node.previewCopies())
                if (c.kind != Kind::dry)
                {
                    low = std::min (low, value (c));
                    high = std::max (high, value (c));
                }
            return std::array<double, 2> { low, high };
        };
        const auto ms = [] (const WidenerNode::Copy& c) { return c.ms; };
        const auto cents = [] (const WidenerNode::Copy& c) { return c.cents; };
        const auto length = [] (std::array<double, 2> r) { return r[1] - r[0]; };

        node.getTightnessParameter().set (0.0f);
        const auto looseMs = spreadOf (ms), looseCents = spreadOf (cents);
        node.getTightnessParameter().set (100.0f);
        const auto tightMs = spreadOf (ms), tightCents = spreadOf (cents);
        check ("Tightness draws the notes together in time", length (tightMs) < 0.5 * length (looseMs));
        check ("and in tuning", length (tightCents) < 0.5 * length (looseCents));
        check ("Live: every note late", looseMs[0] >= 9.0 && looseMs[1] <= 32.0);
        node.getQualityParameter().set (1.0f);
        node.getTightnessParameter().set (0.0f);
        const auto studio = spreadOf (ms);
        check ("Studio: some early, some late, none within 4 ms", studio[0] < -4.0 && studio[1] > 4.0 && studio[0] >= -18.0 && studio[1] <= 18.0
                                                                      && [&] { for (const auto& c : node.previewCopies()) if (c.kind != Kind::dry && std::abs (c.ms) < 3.99) return false; return true; }());
        const auto once = node.previewCopies(), again = node.previewCopies();
        check ("the same notes every time", once.size() == again.size() && juce::exactlyEqual (once.back().ms, again.back().ms));

        node.getLayoutParameter().set (1.0f);
        int left = 0, right = 0;
        for (const auto& c : node.previewCopies()) { left += c.kind == Kind::left; right += c.kind == Kind::right; }
        check ("Center: a double each side", left > 0 && left == right);

        node.getModelParameter().set ((float) WidenerNode::microPitchModel);
        node.getDetuneParameter().set (12.0f);
        node.getLeftDelayParameter().set (10.0f);
        node.getRightDelayParameter().set (20.0f);
        node.getMicroMixParameter().set (100.0f);
        const auto m = node.previewCopies();
        check ("Micro-Pitch: the copies at their delays and tunings, and at Mix 100% no dry sound",
               m.size() == 3 && near ((float) m[1].ms, 10.0f) && near ((float) m[1].cents, 12.0f) && near ((float) m[2].ms, 20.0f)
                   && near ((float) m[2].cents, -12.0f) && std::abs (m[0].gain) < 1.0e-6 && near ((float) m[1].gain, 1.0f));
    }

    std::printf ("Saved state\n");
    {
        WidenerNode a;
        a.getModelParameter().set ((float) WidenerNode::spreadModel);
        a.getQualityParameter().set (1.0f);
        a.getDetuneParameter().set (14.5f);
        a.getLeftDelayParameter().set (8.0f);
        a.getRightDelayParameter().set (23.0f);
        a.getMicroMixParameter().set (35.0f);
        a.getMicroBassMonoParameter().set (150.0f);
        a.getSourceParameter().set (1.0f);
        a.getLayoutParameter().set (1.0f);
        a.getTightnessParameter().set (20.0f);
        a.getLevelParameter().set (-7.5f);
        a.getMonoFoldParameter().set (40.0f);
        a.getDoubleBassMonoParameter().set (90.0f);
        a.getAmountParameter().set (55.0f);
        a.getSpreadBassMonoParameter().set (200.0f);
        a.getWidthParameter().set (160.0f);
        a.getGuardParameter().set (0.0f);
        a.getWidthBassMonoParameter().set (120.0f);
        a.getBypassParam().set (1.0f);
        juce::MemoryBlock state;
        a.getStateInformation (state);

        WidenerNode b;
        b.setStateInformation (state.getData(), (int) state.getSize());
        check ("the choices come back", b.getModelParameter().getIndex() == WidenerNode::spreadModel && b.getSourceParameter().getIndex() == 1
                                            && b.getLayoutParameter().getIndex() == 1 && b.getQualityParameter().getIndex() == 1);
        check ("Micro-Pitch's knobs come back",
               near (b.getDetuneParameter().get(), 14.5f) && near (b.getLeftDelayParameter().get(), 8.0f)
                   && near (b.getRightDelayParameter().get(), 23.0f) && near (b.getMicroMixParameter().get(), 35.0f)
                   && near (b.getMicroBassMonoParameter().get(), 150.0f));
        check ("the knobs come back",
               near (b.getTightnessParameter().get(), 20.0f) && near (b.getLevelParameter().get(), -7.5f)
                   && near (b.getMonoFoldParameter().get(), 40.0f) && near (b.getDoubleBassMonoParameter().get(), 90.0f)
                   && near (b.getAmountParameter().get(), 55.0f) && near (b.getSpreadBassMonoParameter().get(), 200.0f)
                   && near (b.getWidthParameter().get(), 160.0f) && near (b.getWidthBassMonoParameter().get(), 120.0f));
        check ("the switches come back", ! b.getGuardParameter().isOn() && b.getBypassParam().isOn());

        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        check ("choices are saved by name", xml != nullptr && xml->getStringAttribute ("model") == "Spread"
                                                && xml->getStringAttribute ("source") == "Vocal"
                                                && xml->getStringAttribute ("quality") == "Studio");

        juce::XmlElement partial ("WIDENER_SETTINGS");
        partial.setAttribute ("model", "Width");
        juce::MemoryBlock partialState;
        juce::AudioProcessor::copyXmlToBinary (partial, partialState);
        WidenerNode c;
        c.getAmountParameter().set (10.0f);
        c.getGuardParameter().set (0.0f);
        c.setStateInformation (partialState.getData(), (int) partialState.getSize());
        check ("missing attributes take defaults", c.getModelParameter().getIndex() == WidenerNode::widthModel && near (c.getAmountParameter().get(), 70.0f)
                                                       && c.getGuardParameter().isOn() && near (c.getSpreadBassMonoParameter().get(), 150.0f));
    }

    std::printf ("A mono sound on a stereo input\n");
    {
        WidenerNode node;
        node.getModelParameter().set ((float) WidenerNode::widthModel);
        node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } });
        node.prepareToPlay (sr, block);
        // Half a second of plucks, the right side at 'rightGain'
        const auto play = [&] (float leftGain, float rightGain)
        {
            juce::AudioBuffer<float> buffer (2, block);
            for (int b = 0; b < 100; ++b)
            {
                for (int n = 0; n < block; ++n)
                {
                    const float x = pluck ((long long) b * block + n, sr);
                    buffer.setSample (0, n, leftGain * x);
                    buffer.setSample (1, n, rightGain * x);
                }
                node.processBlock (buffer, midi);
            }
        };
        check ("before any sound: not called mono", ! node.isSoundMono());
        play (1.0f, 1.0f);
        check ("the same on both sides: mono", node.isSoundMono());
        play (0.0f, 0.0f);
        check ("silence keeps the answer", node.isSoundMono());
        play (1.0f, 0.9f);
        check ("the sides 0.9 dB apart: not mono", ! node.isSoundMono());
        play (1.0f, 0.0f);
        check ("one side only: not mono", ! node.isSoundMono());
    }

    std::printf ("Bass Mono\n");
    {
        WidenerNode node;
        auto& p = node.getDoubleBassMonoParameter();
        check ("Double's starts Off", p.getText (p.getValue(), 16) == "Off");
        check ("typing Off sets the bottom", p.getRange().convertFrom0to1 (p.getValueForText ("off")) == WidenerNode::bassMonoOffHz);
        check ("a frequency shows in Hz", p.getText (p.getRange().convertTo0to1 (120.0f), 16) == "120 Hz");
    }

    std::printf ("Processing\n");
    {
        WidenerNode node;
        check ("stereo and mono inputs are allowed, mono output is not",
               node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } })
                   && node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } })
                   && ! node.checkBusesLayoutSupported ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::mono() } }));

        node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } });
        node.getMonoFoldParameter().set (100.0f);   // Complementary: the mono sum is the dry sound
        node.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buffer (2, block);
        long long at = 0;

        // Runs 'blocks' blocks of plucks; returns the worst error of the mono sum against the input, and the
        // right side's level
        const auto runBlocks = [&] (int blocks, double& worstMono, double& rightLevel)
        {
            worstMono = 0.0;
            rightLevel = 0.0;
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                for (int n = 0; n < block; ++n)
                    buffer.setSample (0, n, pluck (at + n, sr));
                juce::AudioBuffer<float> in (buffer);
                node.processBlock (buffer, midi);
                for (int n = 0; n < block; ++n)
                    worstMono = juce::jmax (worstMono, (double) std::abs (0.5f * (buffer.getSample (0, n) + buffer.getSample (1, n)) - in.getSample (0, n)));
                rightLevel += rms (buffer, 1, 0, block) / blocks;
                at += block;
            }
        };

        double worst = 0.0, right = 0.0;
        runBlocks (200, worst, right);
        check ("Double at Mono Fold 100%, from a mono input: the mono sum is the input", worst < 1e-6);
        check ("Double from a mono input: the right side has sound", right > 0.01);

        // Switching to Spread: a crossfade, and the mono sum stays the input throughout
        node.getModelParameter().set ((float) WidenerNode::spreadModel);
        runBlocks (40, worst, right);
        check ("switching Double to Spread: the mono sum stays the input", worst < 1e-6);

        // Micro-Pitch: both sides have the voices, and Mix 0% is the dry sound
        node.getModelParameter().set ((float) WidenerNode::microPitchModel);
        runBlocks (40, worst, right);
        check ("Micro-Pitch from a mono input: the right side has sound", right > 0.01);

        // Width, from a mono input, has nothing to widen: both sides are the input
        node.getModelParameter().set ((float) WidenerNode::widthModel);
        runBlocks (20, worst, right);
        buffer.clear();
        for (int n = 0; n < block; ++n)
            buffer.setSample (0, n, pluck (at + n, sr));
        juce::AudioBuffer<float> in (buffer);
        node.processBlock (buffer, midi);
        bool same = true;
        for (int n = 0; n < block; ++n)
            same = same && buffer.getSample (0, n) == in.getSample (0, n) && buffer.getSample (1, n) == in.getSample (0, n);
        check ("Width from a mono input: both sides are the input", same);

        // Bypassed: after the fade, the input passes straight through
        node.getModelParameter().set (0.0f);
        node.getBypassParam().set (1.0f);
        runBlocks (6, worst, right);
        buffer.clear();
        for (int n = 0; n < block; ++n)
            buffer.setSample (0, n, std::sin (n * 0.1f) * 0.5f);
        juce::AudioBuffer<float> sine (buffer);
        node.processBlock (buffer, midi);
        bool through = true;
        for (int n = 0; n < block; ++n)
            through = through && buffer.getSample (0, n) == sine.getSample (0, n) && buffer.getSample (1, n) == sine.getSample (0, n);
        check ("bypassed, the mono input passes through to both sides", through);

        // Back on: from clean state, so silence in gives silence out
        node.getBypassParam().set (0.0f);
        buffer.clear();
        node.processBlock (buffer, midi);
        check ("switched back on, it starts silent", rms (buffer, 0, 0, block) == 0.0 && rms (buffer, 1, 0, block) == 0.0);
    }

    std::printf ("Stereo input\n");
    {
        WidenerNode node;
        node.setBusesLayout ({ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } });
        node.getModelParameter().set ((float) WidenerNode::widthModel);
        node.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buffer (2, block);
        bool same = true;
        for (int b = 0; b < 20; ++b)
        {
            for (int n = 0; n < block; ++n)
            {
                buffer.setSample (0, n, pluck (b * block + n, sr));
                buffer.setSample (1, n, 0.5f * pluck (b * block + n + 100, sr));
            }
            juce::AudioBuffer<float> in (buffer);
            node.processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < block; ++n)
                    same = same && buffer.getSample (ch, n) == in.getSample (ch, n);
        }
        check ("Width at 100%: a stereo input passes bit for bit", same);
    }

    std::printf ("Studio\n");
    {
        WidenerNode node;
        node.setBusesLayout ({ { juce::AudioChannelSet::mono() }, { juce::AudioChannelSet::stereo() } });
        node.prepareToPlay (sr, block);
        check ("Live: no latency", node.getLatencySamples() == 0);

        juce::AudioBuffer<float> buffer (2, block);
        long long at = 0;
        const auto run = [&] (int blocks)
        {
            double loudestStep = 0.0;
            float previous = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                for (int n = 0; n < block; ++n)
                    buffer.setSample (0, n, pluck (at + n, sr));
                node.processBlock (buffer, midi);
                for (int n = 0; n < block; ++n)
                {
                    loudestStep = juce::jmax (loudestStep, (double) std::abs (buffer.getSample (0, n) - previous));
                    previous = buffer.getSample (0, n);
                }
                at += block;
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // the latency is reported asynchronously
            return loudestStep;
        };
        const double liveStep = run (100);

        // Studio's sides are both up by their share of the lift that Live gives the double
        const auto both = (float) std::sqrt (0.5 * (1.0 + std::pow (10.0, WidenerDsp::feelOf (WidenerDsp::Source::guitar).sideBalanceDb / 10.0)));

        node.getQualityParameter().set (1.0f);
        const double switchStep = run (100);
        check ("Studio: 30 ms of latency", node.getLatencySamples() == (int) std::lround (0.03 * sr));
        check ("switching to Studio dips rather than clicks", switchStep <= both * liveStep * 1.05);

        // The left (dry) side is the input, 30 ms late, and up by that
        bool late = true;
        for (int b = 0; b < 4; ++b)
        {
            buffer.clear();
            for (int n = 0; n < block; ++n)
                buffer.setSample (0, n, pluck (at + n, sr));
            node.processBlock (buffer, midi);
            for (int n = 0; n < block; ++n)
                late = late && std::abs (buffer.getSample (0, n) - both * pluck (at + n - 1440, sr)) < 1e-6f;
            at += block;
        }
        check ("Studio: the left is the input 30 ms late", late);

        node.getBypassParam().set (1.0f);
        run (20);
        check ("Studio, bypassed: no latency", node.getLatencySamples() == 0);
        node.getBypassParam().set (0.0f);
        run (20);
        check ("Studio, on again: its latency again", node.getLatencySamples() == 1440);
        node.getModelParameter().set ((float) WidenerNode::spreadModel);
        run (20);
        check ("Spread, with Quality at Studio: no latency", node.getLatencySamples() == 0);
    }

    std::printf ("Studio, keeping its latency while bypassed\n");
    for (const bool monoInput : { true, false })
    {
        WidenerNode node;
        node.setKeepsLatencyWhenBypassed (true);
        node.setBusesLayout ({ { monoInput ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } });
        node.getQualityParameter().set (1.0f);
        node.prepareToPlay (sr, block);

        juce::AudioBuffer<float> buffer (2, block);
        long long at = 0;
        const auto inputAt = [&] (int ch, long long n) { return n < 0 ? 0.0f : pluck (n, sr) * (ch == 1 && ! monoInput ? 0.5f : 1.0f); };
        // The largest difference from the input 30 ms earlier, over that many blocks
        const auto run = [&] (int blocks)
        {
            float differs = 0.0f;
            for (int b = 0; b < blocks; ++b, at += block)
            {
                for (int n = 0; n < block; ++n)
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.setSample (ch, n, monoInput && ch == 1 ? 0.0f : inputAt (ch, at + n));
                node.processBlock (buffer, midi);
                for (int n = 0; n < block; ++n)
                    for (int ch = 0; ch < 2; ++ch)
                        differs = juce::jmax (differs, std::abs (buffer.getSample (ch, n) - inputAt (ch, at + n - 1440)));
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            return differs;
        };
        run (50);
        node.getBypassParam().set (1.0f);
        run (20);
        check ("bypassed: the same latency", node.getLatencySamples() == 1440);
        check ("bypassed: exactly the input, 30 ms late", run (100) == 0.0f);
        node.getBypassParam().set (0.0f);
        run (20);
        check ("on again: the same latency, and it widens", node.getLatencySamples() == 1440 && run (100) > 0.001f);
    }

    std::printf ("Samples that aren't numbers\n");
    for (int model = 0; model < 4; ++model)
    {
        WidenerNode node;
        node.getModelParameter().set ((float) model);
        node.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buffer (2, block);
        bool finite = true;
        double level = 0.0;
        for (int b = 0; b < 200; ++b)
        {
            for (int n = 0; n < block; ++n)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, n, pluck ((long long) b * block + n, sr));
            if (b == 5)
            {
                buffer.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
                buffer.setSample (1, 20, std::numeric_limits<float>::infinity());
            }
            node.processBlock (buffer, midi);
            if (b >= 100)
            {
                const double r = rms (buffer, 0, 0, block);
                finite = finite && std::isfinite (r);
                level = juce::jmax (level, r);
            }
        }
        check ("plays on after a NaN and an infinity", finite && level > 0.01);
    }

    std::printf ("One wire to a stereo input\n");
    {
        // The right side alone, as the graph would have it, against the same on both
        WidenerNode one, both;
        one.setSingleInput (1);
        for (auto* node : { &one, &both })
            node->getModelParameter().set ((float) WidenerNode::spreadModel);   // Double strays differently in each node
        double different = 0.0, left = 0.0;
        juce::MidiBuffer midi;
        for (auto* node : { &one, &both })
            node->prepareToPlay (48000.0, 256);
        for (int b = 0; b < 100; ++b)
        {
            juce::AudioBuffer<float> x (2, 256), y (2, 256);
            for (int n = 0; n < 256; ++n)
            {
                const float v = 0.3f * std::sin ((float) (b * 256 + n) * 0.05f);
                x.setSample (0, n, 0.0f);
                x.setSample (1, n, v);
                y.setSample (0, n, v);
                y.setSample (1, n, v);
            }
            one.processBlock (x, midi);
            both.processBlock (y, midi);
            for (int n = 0; n < 256; ++n)
            {
                left = juce::jmax (left, (double) std::abs (x.getSample (0, n)));
                for (int ch = 0; ch < 2; ++ch)
                    different = juce::jmax (different, (double) std::abs (x.getSample (ch, n) - y.getSample (ch, n)));
            }
        }
        check ("sounds as it would on both sides", left > 1e-3 && different == 0.0);
    }

    std::printf (failures == 0 ? "\nAll Widener node tests passed.\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
