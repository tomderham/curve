/*  The Volume node's latency as it's reported: Every Note's in Swell, and none otherwise or bypassed.

    Built against Curve's own VolumeNode.cpp (see run.sh). The processing itself, and that the
    delay follows, is tested in tests/volume-dsp.
*/

#include "../../Source/Plugins/VolumeNode.h"
#include <cstdio>

juce::AudioProcessorEditor* VolumeNode::createEditor() { return nullptr; }

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    int failures = 0;
    VolumeNode node;
    node.setPlayConfigDetails (2, 2, 48000.0, 256);
    node.prepareToPlay (48000.0, 256);

    const auto expect = [&] (const char* what, int latency)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        const bool ok = node.getLatencySamples() == latency;
        std::printf ("%s %s: %d samples\n", ok ? "  ok  " : "FAILED", what, node.getLatencySamples());
        failures += ok ? 0 : 1;
    };

    expect ("Pedal", 0);
    node.getModeParameter().set ((float) VolumeDsp::swell);
    expect ("Swell, After Pause", 0);
    node.getRestartParameter().set ((float) VolumeDsp::everyNote);
    expect ("Swell, Every Note", 480);
    node.getBypassParam().set (1.0f);
    expect ("Bypassed", 0);
    node.prepareToPlay (48000.0, 256);
    expect ("Prepared bypassed", 0);
    node.getBypassParam().set (0.0f);
    expect ("On again", 480);

    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
