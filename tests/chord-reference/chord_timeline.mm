// Runs the chord detection over an audio file as it would run live, in blocks, and prints the chords as
// a .lab file: start, end and chord on each line. Its findings on the run go to stderr.
// Built and run by evaluate.sh.
//
// Usage: chord_timeline MODEL_FOLDER AUDIO [--lookahead S] [--change-cost C] [--seventh-in-bass B] [--no-tuning] [--cpu] [--names]

#include "../../Source/Plugins/ChordDsp.h"
#include "../../Source/Plugins/ChordModel.h"

#import <AVFoundation/AVFoundation.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        if (argc < 3)
            return 2;

        ChordDsp::Detector::Settings settings;
        auto use = ChordModel::Use::best;
        bool names = false;
        for (int i = 3; i < argc; ++i)
        {
            if (std::strcmp (argv[i], "--lookahead") == 0 && i + 1 < argc)          settings.lookahead = std::atof (argv[++i]);
            else if (std::strcmp (argv[i], "--change-cost") == 0 && i + 1 < argc)   settings.changeCost = std::atof (argv[++i]);
            else if (std::strcmp (argv[i], "--seventh-in-bass") == 0 && i + 1 < argc)   settings.seventhInBass = std::atof (argv[++i]);
            else if (std::strcmp (argv[i], "--no-tuning") == 0)                     settings.followTuning = false;
            else if (std::strcmp (argv[i], "--cpu") == 0)                           use = ChordModel::Use::cpu;
            else if (std::strcmp (argv[i], "--names") == 0)                         names = true;
            else return 2;
        }

        ChordModel model;
        if (! model.load (argv[1], use))
        {
            std::fprintf (stderr, "%s\n", model.getError().c_str());
            return 1;
        }

        NSError* problem = nil;
        AVAudioFile* file = [[[AVAudioFile alloc] initForReading: [NSURL fileURLWithPath: [NSString stringWithUTF8String: argv[2]]]
                                                           error: &problem] autorelease];
        if (file == nil)
        {
            std::fprintf (stderr, "%s: %s\n", argv[2], problem.localizedDescription.UTF8String);
            return 1;
        }

        double inNetwork = 0.0;
        int passes = 0;
        ChordDsp::Detector detector;
        const double rate = file.processingFormat.sampleRate;
        detector.prepare (rate, [&] (const float* in, float* out)
        {
            const auto start = std::chrono::steady_clock::now();
            const bool ok = model.run (in, out);
            inNetwork += std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
            ++passes;
            return ok;
        }, settings);

        const auto start = std::chrono::steady_clock::now();
        AVAudioPCMBuffer* buffer = [[[AVAudioPCMBuffer alloc] initWithPCMFormat: file.processingFormat frameCapacity: 512] autorelease];
        std::vector<float> mono;
        const double seconds = (double) file.length / rate;

        while (file.framePosition < file.length && [file readIntoBuffer: buffer error: &problem] && buffer.frameLength > 0)
        {
            const int channels = (int) file.processingFormat.channelCount;
            mono.assign (buffer.frameLength, 0.0f);
            for (int c = 0; c < channels; ++c)
                for (size_t i = 0; i < mono.size(); ++i)
                    mono[i] += buffer.floatChannelData[c][i] / (float) channels;
            detector.push (mono.data(), (int) mono.size());
        }

        const double tuning = detector.getTuning();

        // Silence after it, so the last chords settle
        mono.assign ((size_t) ((settings.lookahead + 0.5) * rate), 0.0f);
        detector.push (mono.data(), (int) mono.size());
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();

        const auto& changes = detector.getChanges();
        for (size_t i = 0; i < changes.size(); ++i)
        {
            const double end = std::min (seconds, i + 1 < changes.size() ? changes[i + 1].start : detector.getSettledSeconds());
            if (end > changes[i].start)
                std::printf ("%.3f %.3f %s\n", changes[i].start, end,
                             (names ? ChordDsp::chordName (changes[i].chord, changes[i].bass, ChordDsp::keyOfSharps, ChordDsp::Accidentals::fromKey, changes[i].noThird)
                                    : ChordDsp::chordLabel (changes[i].chord, changes[i].bass, changes[i].noThird)).c_str());
        }

        std::fprintf (stderr, "%s, %.0f s at %.0f Hz: tuning %+.0f cents, network %.2f ms a pass, %.1f%% of real time in all\n",
                      model.isOnNeuralEngine() ? "Neural Engine" : "CPU", seconds, rate, tuning, 1000.0 * inNetwork / std::max (1, passes), 100.0 * took / seconds);
        return 0;
    }
}
