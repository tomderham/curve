// Plays a list of MIDI events through macOS's own General MIDI synth into a 16-bit stereo WAV file, faster
// than real time, for make_band.py. Reads lines of "seconds status data1 data2" in order from stdin.
//
// Usage: render_events OUTPUT.wav SECONDS < events

#include <AudioToolbox/AudioToolbox.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 3)
        return 2;

    AudioComponentDescription wanted { kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple, 0, 0 };
    AudioComponent component = AudioComponentFindNext (nullptr, &wanted);
    AudioUnit synth = nullptr;
    if (component == nullptr || AudioComponentInstanceNew (component, &synth) != noErr)
        return 1;

    const double rate = 48000.0;
    AudioStreamBasicDescription format { rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0 };
    UInt32 maximum = 512;
    AudioUnitSetProperty (synth, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &format, sizeof (format));
    AudioUnitSetProperty (synth, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maximum, sizeof (maximum));
    if (AudioUnitInitialize (synth) != noErr)
        return 1;

    struct Event { double at; unsigned status, a, b; };
    std::vector<Event> events;
    for (Event e; std::scanf ("%lf %u %u %u", &e.at, &e.status, &e.a, &e.b) == 4;)
        events.push_back (e);

    const long total = std::lround (std::atof (argv[2]) * rate);
    std::vector<float> left (512), right (512), all;
    AudioTimeStamp time {};
    time.mFlags = kAudioTimeStampSampleTimeValid;
    size_t next = 0;
    float peak = 0.0f;

    for (long at = 0; at < total; at += 512)
    {
        for (; next < events.size() && events[next].at * rate < (double) (at + 512); ++next)
        {
            const auto& e = events[next];
            MusicDeviceMIDIEvent (synth, e.status, e.a, e.b, (UInt32) std::max (0L, std::lround (e.at * rate) - at));
        }

        struct { UInt32 count; AudioBuffer buffers[2]; } list { 2, { { 1, 2048, left.data() }, { 1, 2048, right.data() } } };
        AudioUnitRenderActionFlags flags = 0;
        time.mSampleTime = (double) at;
        if (AudioUnitRender (synth, &flags, &time, 0, 512, reinterpret_cast<AudioBufferList*> (&list)) != noErr)
            return 1;
        for (int i = 0; i < 512; ++i)
            for (float v : { left[(size_t) i], right[(size_t) i] })
            {
                all.push_back (v);
                peak = std::max (peak, std::abs (v));
            }
    }

    std::vector<int16_t> samples;
    for (float v : all) samples.push_back ((int16_t) std::lround (v * 29000.0f / std::max (peak, 1.0e-6f)));

    std::FILE* out = std::fopen (argv[1], "wb");
    if (out == nullptr) return 1;
    const uint32_t bytes = (uint32_t) samples.size() * 2, riff = bytes + 36, sixteen = 16, r = 48000, perSecond = 192000;
    const uint16_t pcm = 1, channels = 2, align = 4, bits = 16;
    std::fwrite ("RIFF", 1, 4, out); std::fwrite (&riff, 4, 1, out); std::fwrite ("WAVEfmt ", 1, 8, out);
    std::fwrite (&sixteen, 4, 1, out); std::fwrite (&pcm, 2, 1, out); std::fwrite (&channels, 2, 1, out);
    std::fwrite (&r, 4, 1, out); std::fwrite (&perSecond, 4, 1, out); std::fwrite (&align, 2, 1, out); std::fwrite (&bits, 2, 1, out);
    std::fwrite ("data", 1, 4, out); std::fwrite (&bytes, 4, 1, out); std::fwrite (samples.data(), 2, samples.size(), out);
    std::fclose (out);
    return peak > 0.0f ? 0 : 1;
}
