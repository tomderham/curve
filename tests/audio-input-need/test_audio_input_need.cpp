// When the audio input is opened and closed: see Source/UI/AudioInputNeed.h
#include "../../Source/UI/AudioInputNeed.h"
#include <cstdio>

static int failures = 0;

static void check (bool ok, const char* what)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

int main()
{
    using State = AudioInputNeed::State;
    State used, unused;
    used.isUsed = true;

    {
        AudioInputNeed n (false);
        check (n.update (used, 0, false) && n.isOpen(), "opens at once when connected");
        check (! n.update (used, 1, false), "and stays open");
    }
    {
        AudioInputNeed n (true);
        check (! n.update (unused, 1000, false) && ! n.update (unused, 5999, false) && n.isOpen(), "stays open just after disconnecting");
        check (n.update (unused, 6000, false) && ! n.isOpen(), "closes after the delay");
        check (! n.update (unused, 20000, false), "and stays closed");
    }
    {
        AudioInputNeed n (true);
        n.update (unused, 1000, false);
        n.update (used, 4000, false);
        check (! n.update (unused, 7000, false) && n.isOpen(), "rewiring starts the delay again");
        check (n.update (unused, 12000, false), "which then runs out");
    }
    {
        AudioInputNeed n (true);
        check (n.update (unused, 0, true) && ! n.isOpen(), "closes at once as a preset loads");
    }
    {
        AudioInputNeed n (true);
        auto playing = unused;
        playing.isPlaying = true;
        check (! n.update (playing, 0, true) && ! n.update (playing, 60000, false) && n.isOpen(), "never closes under a loop");
        check (! n.update (unused, 61000, false) && n.update (unused, 66000, false), "closes some seconds after it stops");
    }
    {
        AudioInputNeed n (false);
        auto recording = used;
        recording.isRecording = true;
        check (! n.update (recording, 0, false) && ! n.isOpen(), "doesn't open during a recording, which would end it");
        check (n.update (used, 1, false), "opens once it stops");
        recording.isUsed = false;
        check (! n.update (recording, 60000, true) && n.isOpen(), "doesn't close during one either");
    }
    {
        AudioInputNeed n (false);
        auto missing = used;
        missing.isAvailable = false;
        check (! n.update (missing, 0, false) && ! n.isOpen(), "doesn't open an input that isn't there");
        check (n.update (used, 1, false), "opens it once it is");
    }
    {
        AudioInputNeed n (true);
        check (! n.update (unused, 0xfffffff0u, false) && ! n.update (unused, 100, false) && n.update (unused, 5000, false),
               "the millisecond counter wrapping around");
    }
    {
        AudioInputNeed n (false);
        n.keepOpen();
        check (n.isOpen() && n.update (unused, 0, true), "one opened for Audio Settings closes after it");
    }

    std::printf (failures == 0 ? "All passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
