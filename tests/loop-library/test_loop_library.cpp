// Checks the Loop Player's library layer on small files made here: the header reader (WAV and
// AIFF, acid, Apple Loop and beat grid chunks, odd and broken files); tempo, key, kind and
// loop-or-one-shot from names; the length check; how sources are ordered and kept; grouping of
// format copies and multitrack stems; reading a DAW's analysis databases read-only, and refusing
// ones that aren't as expected; and the index: scanning, saving, loading, rescanning only what
// changed, and never writing into the loop folder; detection after the scan (tempo, key, the kick's
// note), kept in the analysis file, and the user's tempo fix.
// Build and run: tests/loop-library/run.sh

#include <JuceHeader.h>
#include "../../Source/Loops/LoopIndex.h"
#include "../../Source/Loops/LoopLibrary.h"

#include <sqlite3.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace Loops;

namespace
{
int failures = 0;

void check (const std::string& name, bool ok)
{
    std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name.c_str());
    failures += ok ? 0 : 1;
}

void checkNear (const std::string& name, double actual, double expected, double tolerance)
{
    const bool ok = std::abs (actual - expected) <= tolerance;
    std::printf ("%-4s %-70s %10.4f (expected %.4f)\n", ok ? "ok" : "FAIL", name.c_str(), actual, expected);
    failures += ok ? 0 : 1;
}

//==============================================================================
// Making files

using Bytes = std::vector<uint8_t>;
const char dataId[] = "data";

void putLe (Bytes& b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b.push_back ((uint8_t) (v >> (8 * i))); }
void putBe (Bytes& b, uint64_t v, int n) { for (int i = n - 1; i >= 0; --i) b.push_back ((uint8_t) (v >> (8 * i))); }
void putId (Bytes& b, const char* id)    { b.insert (b.end(), id, id + 4); }

void putFloatLe (Bytes& b, float f)
{
    uint32_t bits;
    std::memcpy (&bits, &f, 4);
    putLe (b, bits, 4);
}

struct Chunk
{
    std::string id;
    Bytes body;
};

Bytes acidBody (uint32_t flags, int root, int beats, int numerator, int denominator, float tempo)
{
    Bytes b;
    putLe (b, flags, 4);
    putLe (b, (uint64_t) root, 2);
    putLe (b, 0x8000, 2);
    putFloatLe (b, 0);
    putLe (b, (uint64_t) beats, 4);
    putLe (b, (uint64_t) denominator, 2);
    putLe (b, (uint64_t) numerator, 2);
    putFloatLe (b, tempo);
    return b;
}

Bytes bascBody (int beats, int root, int scale, int numerator, int denominator, int type)
{
    Bytes b;
    putBe (b, 1, 4);
    putBe (b, (uint64_t) beats, 4);
    putBe (b, (uint64_t) root, 2);
    putBe (b, (uint64_t) scale, 2);
    putBe (b, (uint64_t) numerator, 2);
    putBe (b, (uint64_t) denominator, 2);
    putBe (b, (uint64_t) type, 2);
    b.resize (84, 0);
    return b;
}

Bytes compressed (const std::string& text)
{
    uLongf length = compressBound ((uLong) text.size());
    Bytes out (length);
    compress (out.data(), &length, (const Bytef*) text.data(), (uLong) text.size());
    out.resize (length);
    return out;
}

/** A beat grid chunk's JSON, as a DAW writes it: the latest analysis at the top, and the first
    under "initial". */
std::string gridJson (double tempo, int beats, double duration, int loopMode, const char* signature = "4/4")
{
    std::string beatList;

    for (int i = 0; i < beats; ++i)
        beatList += (i > 0 ? "," : "") + std::string ("{\"t\":") + std::to_string (i * 60.0 / tempo) + ",\"conf\":-1,\"onset\":1}";

    const std::string body = "\"duration\":" + std::to_string (duration) + ",\"UserEdited\":0,\"LoopMode\":" + std::to_string (loopMode)
                           + ",\"beats\":[" + beatList + "],\"Tempo\":[{\"t\":0,\"conf\":-1,\"tempo\":" + std::to_string (tempo)
                           + "}],\"time_signatures\":[{\"t\":0,\"conf\":-1,\"signature\":\"" + signature + "\"}]";
    return "{\"version\":2,\"initial\":{\"version\":2," + body + "}," + body + "}";
}

void writeFile (const std::string& path, const Bytes& bytes)
{
    juce::File (path).getParentDirectory().createDirectory();
    std::ofstream out (path, std::ios::binary);
    out.write ((const char*) bytes.data(), (std::streamsize) bytes.size());
}

/** A WAV file: chunks before the audio, silent audio, chunks after it. `padOdd` false leaves
    out the pad byte after an odd chunk, as some writers do. */
Bytes makeWav (double rate, int channels, int bits, uint64_t frames, const std::vector<Chunk>& before = {},
               const std::vector<Chunk>& after = {}, bool isFloat = false, bool extensible = false, bool padOdd = true)
{
    Bytes b;
    putId (b, "RIFF");
    putLe (b, 0, 4);
    putId (b, "WAVE");

    auto addChunk = [&] (const char* id, const Bytes& body)
    {
        putId (b, id);
        putLe (b, body.size(), 4);
        b.insert (b.end(), body.begin(), body.end());
        if ((body.size() & 1) != 0 && padOdd)
            b.push_back (0);
    };

    Bytes fmt;
    const int blockAlign = channels * bits / 8;
    putLe (fmt, extensible ? 0xFFFE : (isFloat ? 3 : 1), 2);
    putLe (fmt, (uint64_t) channels, 2);
    putLe (fmt, (uint64_t) rate, 4);
    putLe (fmt, (uint64_t) (rate * blockAlign), 4);
    putLe (fmt, (uint64_t) blockAlign, 2);
    putLe (fmt, (uint64_t) bits, 2);

    if (extensible)
    {
        putLe (fmt, 22, 2);
        putLe (fmt, (uint64_t) bits, 2);
        putLe (fmt, 3, 4);
        putLe (fmt, isFloat ? 3 : 1, 2);
        fmt.resize (fmt.size() + 14, 0);
    }

    addChunk ("fmt ", fmt);

    for (const auto& c : before)
        addChunk (c.id.c_str(), c.body);

    addChunk ("data", Bytes ((size_t) (frames * (uint64_t) blockAlign), 0));

    for (const auto& c : after)
        addChunk (c.id.c_str(), c.body);

    const uint64_t riffSize = b.size() - 8;
    for (int i = 0; i < 4; ++i)
        b[4 + (size_t) i] = (uint8_t) (riffSize >> (8 * i));

    return b;
}

/** An AIFF (or AIFC, with a compression type) file. */
Bytes makeAiff (double rate, int channels, int bits, uint32_t frames, const std::vector<Chunk>& chunks = {}, const char* aifcType = nullptr)
{
    Bytes b;
    putId (b, "FORM");
    putBe (b, 0, 4);
    putId (b, aifcType != nullptr ? "AIFC" : "AIFF");

    Bytes comm;
    putBe (comm, (uint64_t) channels, 2);
    putBe (comm, frames, 4);
    putBe (comm, (uint64_t) bits, 2);

    // The rate as an 80-bit extended
    int exponent = 0;
    const double mantissa = std::frexp (rate, &exponent);
    putBe (comm, (uint64_t) (exponent - 1 + 16383), 2);
    putBe (comm, (uint64_t) std::ldexp (mantissa, 64), 8);

    if (aifcType != nullptr)
    {
        putId (comm, aifcType);
        comm.push_back (0);
        comm.push_back (0);
    }

    auto addChunk = [&] (const char* id, const Bytes& body)
    {
        putId (b, id);
        putBe (b, body.size(), 4);
        b.insert (b.end(), body.begin(), body.end());
        if ((body.size() & 1) != 0)
            b.push_back (0);
    };

    addChunk ("COMM", comm);

    for (const auto& c : chunks)
        addChunk (c.id.c_str(), c.body);

    Bytes ssnd (8 + (size_t) frames * (size_t) (channels * bits / 8), 0);
    addChunk ("SSND", ssnd);

    const uint64_t formSize = b.size() - 8;
    for (int i = 0; i < 4; ++i)
        b[4 + (size_t) i] = (uint8_t) (formSize >> (8 * (3 - i)));

    return b;
}

juce::File tempFolder (const char* name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory)
                 .getChildFile ("curve-loop-library-test")
                 .getChildFile (juce::String (name) + "-" + juce::String (getpid()));
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

std::string path (const juce::File& f) { return f.getFullPathName().toStdString(); }

//==============================================================================
void testReader()
{
    std::printf ("\n-- Reader\n");
    const auto folder = tempFolder ("reader");

    {
        const auto p = path (folder.getChildFile ("plain.wav"));
        writeFile (p, makeWav (44100, 2, 24, 88200));
        const auto h = readAudioHeader (p);
        check ("WAV 24-bit stereo read", h.has_value() && h->format == AudioFileType::wav);
        check ("WAV rate, channels, bits", h && h->sampleRate == 44100 && h->channels == 2 && h->bitsPerSample == 24 && ! h->isFloat);
        check ("WAV length in frames", h && h->frames == 88200);
        checkNear ("WAV length in seconds", h ? h->seconds() : 0, 2.0, 1e-9);
        check ("WAV with no loop chunks has none", h && ! h->acid.present && ! h->appleLoop.present && ! h->beatGrid.present);
    }

    {
        const auto p = path (folder.getChildFile ("float.wav"));
        writeFile (p, makeWav (48000, 1, 32, 4800, {}, {}, true, true));
        const auto h = readAudioHeader (p);
        check ("WAV extensible float read as float", h && h->isFloat && h->bitsPerSample == 32 && h->frames == 4800 && ! h->compressed);
    }

    {
        const auto p = path (folder.getChildFile ("acid.wav"));
        writeFile (p, makeWav (44100, 2, 16, 44100 * 4, { { "acid", acidBody (0x02, 57, 8, 4, 4, 120.0f) } }));
        const auto h = readAudioHeader (p);
        check ("acid chunk found", h && h->acid.present);
        check ("acid chunk tempo, beats, meter", h && std::abs (h->acid.tempo - 120.0) < 1e-4 && h->acid.beats == 8
                                                   && h->acid.meterNumerator == 4 && h->acid.meterDenominator == 4);
        check ("acid chunk root note when set, and not a one-shot", h && h->acid.rootNote == 57 && h->acid.rootSet() && ! h->acid.oneShot());
    }

    {
        const auto p = path (folder.getChildFile ("oneshot.wav"));
        writeFile (p, makeWav (44100, 2, 16, 20000, { { "acid", acidBody (0x01, 60, 0, 4, 4, 0.0f) } }));
        const auto h = readAudioHeader (p);
        check ("acid one-shot flag, root note not set", h && h->acid.oneShot() && h->acid.rootNote == -1);
    }

    {
        const auto p = path (folder.getChildFile ("loop.aif"));
        writeFile (p, makeAiff (44100, 2, 16, 44100 * 2, { { "basc", bascBody (4, 69, 1, 4, 4, 1) } }));
        const auto h = readAudioHeader (p);
        check ("AIFF read", h && h->format == AudioFileType::aiff && h->channels == 2 && h->bitsPerSample == 16);
        checkNear ("AIFF rate (80-bit extended)", h ? h->sampleRate : 0, 44100.0, 1e-9);
        check ("AIFF length", h && h->frames == 88200);
        check ("Apple Loop chunk: beats, root, minor, 4/4, a loop", h && h->appleLoop.present && h->appleLoop.beats == 4 && h->appleLoop.rootNote == 69
                                                                    && h->appleLoop.scale == AppleLoopChunk::minor && h->appleLoop.meterNumerator == 4
                                                                    && h->appleLoop.loop());
    }

    {
        const auto p = path (folder.getChildFile ("unset.aif"));
        writeFile (p, makeAiff (48000, 1, 24, 1000, { { "basc", bascBody (16, 65535, 3, 4, 4, 2) } }));
        const auto h = readAudioHeader (p);
        check ("Apple Loop chunk: unset root note, one-shot", h && h->appleLoop.rootNote == -1 && h->appleLoop.oneShot());
    }

    {
        const auto p = path (folder.getChildFile ("sowt.aifc"));
        writeFile (p, makeAiff (44100, 2, 16, 1000, {}, "sowt"));
        const auto h = readAudioHeader (p);
        check ("AIFC little-endian PCM isn't compressed", h && ! h->compressed && ! h->isFloat);

        const auto q = path (folder.getChildFile ("fl32.aifc"));
        writeFile (q, makeAiff (44100, 2, 32, 1000, {}, "fl32"));
        const auto g = readAudioHeader (q);
        check ("AIFC float", g && g->isFloat && ! g->compressed);
    }

    {
        const auto p = path (folder.getChildFile ("grid.wav"));
        const auto json = gridJson (140.0, 8, 8 * 60.0 / 140.0, 1);
        writeFile (p, makeWav (44100, 2, 24, (uint64_t) (44100 * 8 * 60.0 / 140.0),
                               { { "bext", Bytes (602, 0) } },
                               { { "DGDA", Bytes (33, 1) }, { "ResU", compressed (json) } }));
        const auto h = readAudioHeader (p);
        check ("beat grid after the audio found", h && h->beatGrid.present);
        checkNear ("beat grid tempo", h ? h->beatGrid.tempo : 0, 140.0, 1e-6);
        check ("beat grid beats, meter, loop mode", h && h->beatGrid.beats.size() == 8 && h->beatGrid.meterNumerator == 4
                                                      && h->beatGrid.meterDenominator == 4 && h->beatGrid.loopMode == 1);
        checkNear ("beat grid's third beat", h && h->beatGrid.beats.size() > 2 ? h->beatGrid.beats[2] : 0, 2 * 60.0 / 140.0, 1e-5);
    }

    {
        // Only the first analysis, and a 3/4 one
        const std::string json = "{\"initial\":{\"LoopMode\":0,\"Tempo\":[{\"t\":0,\"tempo\":96.5}],"
                                 "\"time_signatures\":[{\"signature\":\"3/4\"}],\"beats\":[]}}";
        const auto p = path (folder.getChildFile ("initial.wav"));
        writeFile (p, makeWav (44100, 2, 16, 44100, {}, { { "ResU", compressed (json) } }));
        const auto h = readAudioHeader (p);
        check ("beat grid with only a first analysis", h && h->beatGrid.present && std::abs (h->beatGrid.tempo - 96.5) < 1e-9
                                                       && h->beatGrid.meterNumerator == 3 && h->beatGrid.loopMode == 0);
    }

    {
        const auto p = path (folder.getChildFile ("badgrid.wav"));
        writeFile (p, makeWav (44100, 2, 16, 44100, {}, { { "ResU", Bytes (100, 0x55) } }));
        const auto h = readAudioHeader (p);
        check ("a beat grid that isn't zlib is ignored, the file still read", h && ! h->beatGrid.present && h->frames == 44100);

        const auto q = path (folder.getChildFile ("badjson.wav"));
        writeFile (q, makeWav (44100, 2, 16, 44100, {}, { { "ResU", compressed ("{\"Tempo\":[{\"tempo\":12") } }));
        const auto g = readAudioHeader (q);
        check ("a beat grid that isn't JSON is ignored", g && ! g->beatGrid.present);

        const auto r = path (folder.getChildFile ("deepjson.wav"));
        writeFile (r, makeWav (44100, 2, 16, 44100, {}, { { "ResU", compressed (std::string (5000, '[') + std::string (5000, ']')) } }));
        const auto k = readAudioHeader (r);
        check ("a beat grid nested too deep is ignored", k && ! k->beatGrid.present);
    }

    {
        // An odd-sized chunk without its pad byte, before the acid chunk
        const auto p = path (folder.getChildFile ("nopad.wav"));
        writeFile (p, makeWav (44100, 2, 16, 1000, { { "junk", Bytes (7, 0) }, { "acid", acidBody (0, 0, 4, 4, 4, 100.0f) } }, {}, false, false, false));
        const auto h = readAudioHeader (p);
        check ("an odd chunk without its pad byte is stepped over", h && h->acid.present && h->acid.beats == 4);
    }

    {
        // Cut short inside the audio: the length is what's there
        auto bytes = makeWav (44100, 2, 16, 10000);
        bytes.resize (bytes.size() - 4000);
        const auto p = path (folder.getChildFile ("truncated.wav"));
        writeFile (p, bytes);
        const auto h = readAudioHeader (p);
        check ("a truncated file's length is what's there", h && h->frames == 9000);
    }

    {
        // A streaming writer's data size of zero: the audio runs to the end
        auto bytes = makeWav (44100, 1, 16, 500);
        const auto at = std::search (bytes.begin(), bytes.end(), dataId, dataId + 4) - bytes.begin();
        std::memset (bytes.data() + at + 4, 0, 4);
        const auto p = path (folder.getChildFile ("streamed.wav"));
        writeFile (p, bytes);
        const auto h = readAudioHeader (p);
        check ("a zero data size reads to the end", h && h->frames == 500);
    }

    {
        const auto p = path (folder.getChildFile ("text.wav"));
        writeFile (p, Bytes ({ 'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd', '!', '!' }));
        std::string why;
        check ("not audio: nothing, with a reason", ! readAudioHeader (p, &why).has_value() && ! why.empty());
        check ("a missing file: nothing", ! readAudioHeader (path (folder.getChildFile ("missing.wav"))).has_value());

        const auto q = path (folder.getChildFile ("empty.wav"));
        writeFile (q, {});
        check ("an empty file: nothing", ! readAudioHeader (q).has_value());

        // A header with no format chunk
        Bytes noFormat;
        putId (noFormat, "RIFF");
        putLe (noFormat, 12, 4);
        putId (noFormat, "WAVE");
        putId (noFormat, "data");
        putLe (noFormat, 0, 4);
        const auto r = path (folder.getChildFile ("noformat.wav"));
        writeFile (r, noFormat);
        check ("no format chunk: nothing", ! readAudioHeader (r).has_value());
    }

    {
        // A large file (sparse, so it takes no space): only the headers are read, so it's quick
        const auto p = path (folder.getChildFile ("large.wav"));
        const uint64_t frames = 1500000000ull / 6;
        auto head = makeWav (44100, 2, 24, 0);
        const auto at = (size_t) (std::search (head.begin(), head.end(), dataId, dataId + 4) - head.begin());
        const uint64_t dataBytes = frames * 6;
        for (int i = 0; i < 4; ++i)
            head[at + 4 + (size_t) i] = (uint8_t) (dataBytes >> (8 * i));

        Bytes tail;
        putId (tail, "ResU");
        const auto grid = compressed (gridJson (90.0, 4, 4 * 60.0 / 90.0, 1));
        putLe (tail, grid.size(), 4);
        tail.insert (tail.end(), grid.begin(), grid.end());

        {
            std::ofstream out (p, std::ios::binary);
            out.write ((const char*) head.data(), (std::streamsize) head.size());
            out.seekp ((std::streamoff) (head.size() + dataBytes));
            out.write ((const char*) tail.data(), (std::streamsize) tail.size());
        }

        const auto started = std::chrono::steady_clock::now();
        const auto h = readAudioHeader (p);
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - started).count();
        check ("a 1.5 GB file: length, and the beat grid after its audio", h && h->frames == frames && h->beatGrid.present
                                                                           && std::abs (h->beatGrid.tempo - 90.0) < 1e-6);
        check ("a 1.5 GB file is read in under 50 ms (" + std::to_string ((int) ms) + " ms)", ms < 50.0);
        std::remove (p.c_str());
    }

    folder.deleteRecursively();
}

//==============================================================================
void testNameTempo()
{
    std::printf ("\n-- Tempo from names\n");
    using S = TempoCandidate::Strength;

    struct Case { const char* name; double bpm; S strength; bool folded; };
    const Case cases[] {
        { "Drum Loop 123 BPM",                         123, S::strong, false },
        { "Kit_CrashRide03_145bpm",                145, S::strong, false },
        { "Groove_104bpm_v2",                          104, S::strong, false },
        { "85 BPM Funk Break",                          85, S::strong, false },
        { "BPM 120 Groove",                            120, S::strong, false },
        { "bpm_96_shuffle",                             96, S::strong, false },
        { "92.5bpm Shuffle",                          92.5, S::strong, false },
        { "Combo[90] F# Nova",                       90, S::strong, false },
        { "Soft Light - 165 BPM C Min",               165, S::strong, false },
        { "ABCD_76_JAZZ_LP_22_FULL MIX_LOOP_05",        76, S::code,   false },
        { "XYZ_93_FUNK_LP_02_KICK_01",                  93, S::code,   false },
        { "ukgx_130_drum_loop_basics_percussion",      130, S::code,   false },
        { "ABCD_280_JAZZ_LP_19_FULL MIX_LOOP_05",      140, S::code,   true  },
        { "Fast Swing 240 BPM",                        120, S::strong, true  },
        { "Slow Groove 45 BPM",                         90, S::strong, true  },
        { "Loop29 var04 Tom Loop 94",                   94, S::weak,   false },
        { "110 Hand Drums 04",                         110, S::weak,   false },
    };

    for (const auto& c : cases)
    {
        const auto found = tempoCandidatesFromName (c.name);
        const bool ok = ! found.empty() && std::abs (found.front().bpm - c.bpm) < 1e-9
                     && found.front().strength == c.strength && found.front().folded == c.folded;
        check (std::string ("tempo of \"") + c.name + "\": " + std::to_string (c.bpm).substr (0, 5), ok);
    }

    for (const char* none : { "Snare 05", "Kick 250", "Kick Deep 2 V4", "Loop 8 bars", "Crash 24 bit", "XY_kYk (58x)", "Sample_007",
                              "Pad 300", "Vol.2 Hits" })
    {
        const auto found = tempoCandidatesFromName (none);
        check (std::string ("no tempo in \"") + none + "\"", found.empty());
    }

    struct FolderCase { const char* name; double bpm; };
    for (const auto& c : { FolderCase { "110", 110 }, FolderCase { "85 BPM", 85 }, FolderCase { "101 BPM Bass Dry", 101 },
                           FolderCase { "ABCD_76_JAZZ_LP_22", 76 }, FolderCase { "_104bpm", 104 }, FolderCase { "[156]", 156 } })
    {
        const auto found = tempoCandidatesFromFolder (c.name);
        check (std::string ("tempo of folder \"") + c.name + "\"", ! found.empty() && std::abs (found.front().bpm - c.bpm) < 1e-9);
    }

    for (const char* none : { "Tambos 120", "Drums Vol 2", "APPLE LOOPS 16 BIT", "44.1kHz 24bit", "Loops", "07" })
        check (std::string ("no tempo in folder \"") + none + "\"", tempoCandidatesFromFolder (none).empty());
}

void testLengthFit()
{
    std::printf ("\n-- Length against tempo\n");

    const auto exact = fitLength (8 * 60.0 / 140.0, 140.0);
    check ("8 beats at 140: whole, whole bars", exact.whole && exact.wholeBars && exact.wholeBeats == 8 && ! exact.trimmed);

    const auto trimmed = fitLength (7.9 * 60.0 / 100.0, 100.0);
    check ("7.9 beats: nearly whole, trimmed, not whole", trimmed.nearlyWhole && trimmed.trimmed && ! trimmed.whole && trimmed.wholeBeats == 8);

    const auto tail = fitLength (16.1 * 60.0 / 100.0, 100.0);
    check ("16.1 beats: nearly whole with a tail, not trimmed", tail.nearlyWhole && ! tail.trimmed && ! tail.whole);

    const auto odd = fitLength (7.0 * 60.0 / 100.0, 100.0);
    check ("7 beats: whole, not whole bars of 4/4", odd.whole && ! odd.wholeBars);
    check ("6 beats: whole bars of 3/4", fitLength (6.0 * 60.0 / 100.0, 100.0, 3).wholeBars);
    check ("2 beats: half a bar counts", fitLength (2.0 * 60.0 / 100.0, 100.0).wholeBars);

    check ("a weak tempo fits 4 bars", weakTempoFits (16 * 60.0 / 94.0, 94.0));
    check ("a weak tempo that gives 7.3 beats doesn't", ! weakTempoFits (7.3 * 60.0 / 94.0, 94.0));
    check ("a weak tempo on a half-second hit doesn't", ! weakTempoFits (0.5, 59.0));
}

void testNameKey()
{
    std::printf ("\n-- Key from names\n");
    using M = Key::Mode;

    struct Case { const char* name; bool bare; int root; M mode; };
    const Case cases[] {
        { "Night - Gone - 144 BPM C# Min Bass", true,  1, M::minor },
        { "Loop F# Min 90",                        false, 6, M::minor },
        { "Keys_Amin_120",                         false, 9, M::minor },
        { "Pad Gbmin",                             false, 6, M::minor },
        { "melodic_synth_bloom_D#maj",            false, 3, M::major },
        { "Guitar_Ab",                             false, 8, M::unknown },
        { "Combo[90] F# Nova",                  false, 6, M::unknown },
        { "Bass Loop 120 C",                       true,  0, M::unknown },
        { "Bass Loop - Ebm",                       false, 3, M::minor },
        { "Chords E Major 100",                    false, 4, M::major },
        { "EPiano_Bb_minor",                       false, 10, M::minor },
        { "arp_fmaj_128",                          false, 5, M::major },
        { "Lead Am 120",                           false, 9, M::minor },
        { "140_C_Wall_XY",                    true,  0, M::unknown },
    };

    for (const auto& c : cases)
    {
        const auto k = keyFromName (c.name, c.bare);
        check (std::string ("key of \"") + c.name + "\": " + Key { c.root, c.mode }.name(), k.root == c.root && k.mode == c.mode);
    }

    struct None { const char* name; bool bare; };
    for (const auto& c : { None { "Groove A", true }, None { "Kick E", false }, None { "Bass Groove 2", true },
                           None { "Electric Piano V2 C4", true }, None { "I am here", true }, None { "AB_A_101_Loop10", true },
                           None { "Snare -6db", true }, None { "Fill B", true }, None { "Drum Loop D", false }, None { "Fm7 Stab", true }, None { "140_C_Wall", false } })
        check (std::string ("no key in \"") + c.name + "\"", ! keyFromName (c.name, c.bare).known());
}

void testNameKind()
{
    std::printf ("\n-- Kind and role from names\n");

    struct Case { const char* name; Kind kind; bool generic; };
    const Case cases[] {
        { "HiHat Loop 120",                  Kind::hats,         false },
        { "ClosedHH Vinyl 2",            Kind::hats,         false },
        { "Kick & Snare 90 BPM",             Kind::kickAndSnare, false },
        { "Kick Snare Hats 100",             Kind::fullKit,      false },
        { "Full Kit Groove 03",              Kind::fullKit,      true },
        { "Drum Loop 123 BPM",               Kind::fullKit,      true },
        { "Shaker Even 120",                 Kind::percussion,   false },
        { "Top Loop 02",                     Kind::top,          false },
        { "Hats and Shaker 95",              Kind::top,          false },
        { "ABCD_76_JAZZ_LP_22_FULL MIX_FILL 01", Kind::fill,     false },
        { "Bass Loop 120 C",                 Kind::pitched,      false },
        { "Drum & Bass Beat 174",            Kind::fullKit,      true },
        { "DnB Break 170",                   Kind::fullKit,      true },
        { "Kick Deep 250",                   Kind::kick,         false },
        { "Bass Drum Thump",                 Kind::kick,         false },
        { "Kit_CrashRide03_145bpm",      Kind::cymbals,      false },
        { "Riser 01",                        Kind::effects,      false },
        { "808 Slide 140 F#m",               Kind::pitched,      false },
        { "Kick 808 Long",                   Kind::kick,         false },
        { "Vocal Chop 90 Amin",              Kind::pitched,      false },
        { "Something 01",                    Kind::unknown,      false },
    };

    for (const auto& c : cases)
    {
        bool generic = false;
        const auto k = kindFromName (c.name, &generic);
        check (std::string ("kind of \"") + c.name + "\": " + kindName (c.kind), k == c.kind && generic == c.generic);
    }

    check ("role: one-shot", roleFromName ("Kick One Shot 4") == Role::oneShot);
    check ("role: one_shot", roleFromName ("snare_one_shot_02") == Role::oneShot);
    check ("role: OneShots folder", roleFromName ("OneShots") == Role::oneShot);
    check ("role: hits", roleFromName ("Perc Hits") == Role::oneShot);
    check ("role: loop", roleFromName ("Drum Loop 123 BPM") == Role::loop);
    check ("role: grooves", roleFromName ("Grooves") == Role::loop);
    check ("role: nothing said", roleFromName ("Snare 05") == Role::unknown);

    check ("format folder: APPLE LOOPS", isFormatFolder ("APPLE LOOPS"));
    check ("format folder: APPLE LOOPS 16 BIT", isFormatFolder ("APPLE LOOPS 16 BIT"));
    check ("format folder: WAVS", isFormatFolder ("WAVS"));
    check ("format folder: AIFF 24bit", isFormatFolder ("AIFF 24bit"));
    check ("not a format folder: Loops", ! isFormatFolder ("Loops"));
    check ("not a format folder: Grooves", ! isFormatFolder ("Grooves"));
    check ("normalized name: separators and full mix", normalizedName ("ABCD_76_JAZZ_LP_22_FULL MIX_LOOP 14") == "abcd 76 jazz lp 22 fullmix loop 14");
}

//==============================================================================
FileFacts facts (const std::string& relativePath, double seconds, double rate = 44100.0)
{
    FileFacts f;
    f.relativePath = relativePath;
    f.readable = true;
    f.header.format = AudioFileType::wav;
    f.header.sampleRate = rate;
    f.header.channels = 2;
    f.header.bitsPerSample = 24;
    f.header.frames = (uint64_t) std::llround (seconds * rate);
    return f;
}

void testGenres()
{
    using namespace Loops;

    // Folders, from the pack down
    const struct { std::vector<std::string> folders; const char* genres; } cases[]
    {
        { { "Its A Jazz Thing (Drumdrops)", "DDJT_158_JAZZ_LP_32" },       "Jazz" },
        { { "Premium Hip Hop Samples", "R&B" },        "Hip-Hop, R&B" },
        { { "UK Garage Nation", "loops" },       "Garage" },
        { { "Garage Rock Drums" },       "Rock" },
        { { "Minimal DnB" },       "Drum & Bass" },
        { { "Drum & Bass Tools" },       "Drum & Bass" },
        { { "Trapstep Ultra Pack" },       "Trap, Electronic" },
        { { "Future RnB Soul" },        "R&B" },
        { { "K-Pop Sample Pack" },       "Pop" },
        { { "Dancehall Riddims" },       "World" },
        { { "Drum Tools", "Disco Snares" },        "" },
        { { "Disco Drums" },         "Dance" },
        { { "Drums", "Funky Loops" },                                    "Funk" },
        { { "Rocket Trapeze", "Popcorn" },         "" },
    };

    for (const auto& c : cases)
    {
        const auto found = genreNames (genresFromFolders (c.folders));
        check ("genre of \"" + c.folders.front() + "\": " + (*c.genres != 0 ? c.genres : "none") + (found == c.genres ? "" : ", not " + found), found == c.genres);
    }

    for (int i = 0; i < numGenres; ++i)
        check (std::string ("genre: \"") + genreName ((Genre) i) + "\" there and back", genresFromNames (genreName ((Genre) i)) == genreBit ((Genre) i));
}

void testDescribe()
{
    std::printf ("\n-- Sources, in order\n");

    {
        auto f = facts ("Pack/Loops/Funk Groove 100 BPM.wav", 4 * 60.0 * 4 / 100.0);
        f.header.acid = { true, 0, -1, 19, 4, 4, 120.0 };
        const auto info = describe (f, nullptr);
        check ("the file name's tempo wins over the acid chunk's", info.tempo.value == 100 && info.tempo.source == Source::fileName);
        check ("beats from the length when the chunk's disagree", info.beats.value == 16 && info.beats.source == Source::length);
        check ("pack from the first folder", info.pack == "Pack");
        check ("a loop, by name", info.role.value == Role::loop && info.role.source == Source::fileName);
        check ("full kit, by a general word", info.kind.value == Kind::fullKit && info.kind.source == Source::fileName);
    }

    {
        const auto info = describe (facts ("Pack/Grooves 85 BPM/Take 01.wav", 8 * 60.0 / 85.0), nullptr);
        check ("a folder's tempo when the name has none", info.tempo.value == 85 && info.tempo.source == Source::folderName);
        check ("the folder's word makes it a loop", info.role.value == Role::loop && info.role.source == Source::folderName);
    }

    {
        const auto info = describe (facts ("Jazz/ABCD_76_JAZZ_LP_22/Grooves/WAVS/Groove Take 05.wav", 8 * 60.0 / 76.0), nullptr);
        check ("a pack code in a folder", info.tempo.value == 76 && info.tempo.source == Source::folderName);
    }

    {
        const auto info = describe (facts ("Pack/Shakers/110/Smooth/Even 8s Smooth.wav", 16 * 60.0 / 110.0), nullptr);
        check ("a folder named by a number alone", info.tempo.value == 110 && info.tempo.source == Source::folderName);
        check ("kind from a folder (shakers)", info.kind.value == Kind::percussion && info.kind.source == Source::folderName);
        check ("a loop, as the folder's tempo makes it whole bars", info.role.value == Role::loop && info.role.source == Source::folderName);
    }

    {
        const auto info = describe (facts ("Pack/101 BPM/Loops/101 BPM Bass Dry/AB_A_101_Loop10_groove.wav", 8 * 60.0 / 101.0), nullptr);
        check ("a folder's particular kind (bass) wins over the name's general word (groove)", info.kind.value == Kind::pitched
                                                                                              && info.kind.source == Source::folderName);
    }

    {
        const auto fits = describe (facts ("Pack/Loops/Loop29 var04 Tom Loop 94.wav", 16 * 60.0 / 94.0), nullptr);
        check ("a weak tempo taken when it makes whole bars", fits.tempo.value == 94 && fits.tempo.source == Source::fileName);

        const auto doesnt = describe (facts ("Pack/Loops/Loop29 var04 Tom Loop 94.wav", 5.3), nullptr);
        check ("and not when it doesn't", ! doesnt.tempo.known());

        const auto hit = describe (facts ("Pack/One-Shots/Snares/Big Snare 59.wav", 0.45), nullptr);
        check ("a hit's number isn't a tempo", ! hit.tempo.known());
        check ("a one-shot by its folder", hit.role.value == Role::oneShot && hit.role.source == Source::folderName);
        check ("snare, by name", hit.kind.value == Kind::snare);
    }

    {
        // A maker's name isn't what's in the pack; a groove's name on a hit doesn't make it a loop
        const auto hit = describe (facts ("Dry Drums Vol.4 (Loop Loft)/Samples/Kit/Kit_HiHatFoot.wav", 0.48), nullptr);
        check ("a pack's maker doesn't make it a loop: a hit", hit.role.value == Role::oneShot);
        const auto ride = describe (facts ("Dry Drums Vol.4 (Loop Loft)/Samples/Kit/Kit_Ride.wav", 4.8), nullptr);
        check ("nor a long ring", ride.role.value == Role::unknown);
        const auto loop = describe (facts ("Dry Drums Vol.4 (Loop Loft)/Loops (Dry)/Take 1.wav", 4.8), nullptr);
        check ("a folder's word still does", loop.role.value == Role::loop && loop.role.source == Source::folderName);
        const auto pack = describe (facts ("Cymbal Loops (Somebody)/Take 1.wav", 4.8), nullptr);
        check ("and a pack's own", pack.role.value == Role::loop);
        const auto snare = describe (facts ("Pack/Snare/Snare Crushed Groove 1.wav", 0.51), nullptr);
        check ("too short to be a loop, whatever its name", snare.role.value == Role::oneShot && snare.role.source == Source::length);
        const auto fast = describe (facts ("Pack/Loops/Stutter Loop 160 BPM.wav", 0.75), nullptr);
        check ("unless it's given a tempo", fast.role.value == Role::loop && fast.tempo.value == 160);
    }

    {
        auto f = facts ("Pack/Misc/Thing 01.wav", 4.0);
        f.header.acid = { true, 0x02, 62, 8, 4, 4, 120.0 };
        const auto info = describe (f, nullptr);
        check ("the acid chunk's tempo when names give none", info.tempo.value == 120 && info.tempo.source == Source::acidChunk);
        check ("and its beats, which agree", info.beats.value == 8 && info.beats.source == Source::acidChunk);
        check ("a loop by the acid chunk", info.role.value == Role::loop && info.role.source == Source::acidChunk);
        check ("its root note as the key, for what isn't drums", info.key.value.root == 2 && info.key.source == Source::acidChunk);
    }

    {
        auto f = facts ("Pack/Misc/Kick Thing 01.wav", 4.0);
        f.header.acid = { true, 0x03, 60, 0, 4, 4, 0.0 };
        const auto info = describe (f, nullptr);
        check ("acid one-shot", info.role.value == Role::oneShot && info.role.source == Source::acidChunk);
        check ("no key from an acid root note on drums", ! info.key.known());
        check ("no tempo from a one-shot's acid chunk", ! info.tempo.known());
    }

    {
        auto f = facts ("Pack/APPLE LOOPS/Thing 02.aif", 2.0);
        f.header.format = AudioFileType::aiff;
        f.header.appleLoop.present = true;
        f.header.appleLoop.beats = 4;
        f.header.appleLoop.rootNote = 57;
        f.header.appleLoop.scale = AppleLoopChunk::minor;
        f.header.appleLoop.meterNumerator = 4;
        f.header.appleLoop.meterDenominator = 4;
        f.header.appleLoop.loopType = 1;
        const auto info = describe (f, nullptr);
        check ("the Apple Loop chunk's tempo, from its beats and length", info.tempo.value == 120 && info.tempo.source == Source::appleLoopChunk);
        check ("its beats", info.beats.value == 4 && info.beats.source == Source::appleLoopChunk);
        check ("its key, with its scale", info.key.value.root == 9 && info.key.value.mode == Key::Mode::minor
                                           && info.key.source == Source::appleLoopChunk);
        check ("a loop by it", info.role.value == Role::loop && info.role.source == Source::appleLoopChunk);
    }

    DawFacts daw;
    daw.id = "x";
    daw.analyzed = true;
    daw.current = true;
    daw.tempo = 42.5;
    daw.isLoop = 1;
    daw.key = { 7, Key::Mode::major };
    daw.tags = { "Drums", "Hi-Hat" };

    {
        auto f = facts ("Pack/Misc/Thing 03.wav", 8 * 60.0 / 85.0);
        f.header.beatGrid.present = true;
        f.header.beatGrid.tempo = 85;
        f.header.beatGrid.loopMode = 1;
        const auto info = describe (f, &daw);
        check ("the beat grid in the file before the DAW's database", info.tempo.value == 85 && info.tempo.source == Source::dawFile);
        check ("kind from the DAW's labels when names give none", info.kind.value == Kind::hats && info.kind.source == Source::dawDatabase);
        check ("key from the DAW when names give none", info.key.value.root == 7 && info.key.source == Source::dawDatabase);
        check ("the DAW's labels kept", info.tags.size() == 2);
    }

    {
        const auto info = describe (facts ("Pack/Misc/Thing 04.wav", 16 * 60.0 / 85.0), &daw);
        check ("the DAW's tempo, doubled into range (42.5 is 85)", info.tempo.value == 85 && info.tempo.source == Source::dawDatabase
                                                                 && info.tempoFolded);
        check ("beats from the length at that tempo", info.beats.value == 16);
        check ("a loop by the DAW, last", info.role.value == Role::loop && info.role.source == Source::dawDatabase);

        auto stale = daw;
        stale.current = false;
        const auto ignored = describe (facts ("Pack/Misc/Thing 04.wav", 16 * 60.0 / 85.0), &stale);
        check ("a DAW's analysis of the file as it was isn't used", ! ignored.tempo.known() && ! ignored.kind.known() && ignored.tags.empty());
    }

    {
        const auto info = describe (facts ("Pack/Loops 100 BPM/Hat Loop F# Min.wav", 16 * 60.0 / 100.0), &daw);
        check ("names before the DAW: kind", info.kind.value == Kind::hats && info.kind.source == Source::fileName);
        check ("names before the DAW: key", info.key.value.root == 6 && info.key.source == Source::fileName);
        check ("names before the DAW: tempo", info.tempo.value == 100 && info.tempo.source == Source::folderName);
    }

    {
        const auto info = describe (facts ("Pack/Stems/Song - 125 BPM E Min/Song Guitar.wav", 16 * 60.0 / 125.0), nullptr);
        check ("key from a folder", info.key.value.root == 4 && info.key.value.mode == Key::Mode::minor && info.key.source == Source::folderName);
    }

    {
        const auto info = describe (facts ("Pack/Kicks/Kick Deep 3.wav", 0.6), nullptr);
        check ("a short file with nothing saying it loops is a one-shot", info.role.value == Role::oneShot && info.role.source == Source::length);
    }

    {
        const auto info = describe (facts ("Pack/Ambient/Long Thing.wav", 9.3), nullptr);
        check ("a long file with nothing known: unknown", ! info.role.known() && ! info.tempo.known());
    }

    {
        const auto info = describe (facts ("Pack/Loops/Funk Groove 100 BPM.wav", 7.9 * 60.0 / 100.0), nullptr);
        check ("a trimmed loop: tempo kept, the length rounds up to 8 beats", info.tempo.value == 100 && info.fit.trimmed
                                                                              && info.beats.value == 8);
    }
}

void testGrouping()
{
    std::printf ("\n-- Grouping\n");

    const std::vector<std::string> paths {
        "Pack/G1/WAV/XYZ_84_FUNK_LP_01_FULLMIX_02.wav",            // 0: leads
        "Pack/G1/APPLE LOOPS/XYZ_84_FUNK_LP_01_FULLMIX_02.aif",    // 1: copy
        "Pack/G1/WAV/XYZ_84_FUNK_LP_01_KICK_02.wav",               // 2: stem
        "Pack/G1/APPLE LOOPS/XYZ_84_FUNK_LP_01_KICK_02.aif",       // 3: the stem's copy
        "Pack/G1/WAV/XYZ_84_FUNK_LP_01_SNARE_02.wav",              // 4: stem
        "Pack/G1/WAV/XYZ_84_FUNK_LP_01_KIT_02.wav",                // 5: stem
        "Pack/G1/WAV/XYZ_84_FUNK_LP_01_FULLMIX_03.wav",            // 6: alone
        "Jazz/G2/Grooves/WAVS/ABCD_76_JAZZ_LP_22_FULL MIX_LOOP_14.wav",           // 7: leads
        "Jazz/G2/Grooves/APPLE LOOPS/ABCD_76_JAZZ_LP_22_FULL MIX_LOOP 14.aiff",   // 8: copy, spaced differently
        "Jazz/G2/Grooves/APPLE LOOPS 16 BIT/ABCD_76_JAZZ_LP_22_FULL MIX_LOOP 14.aiff", // 9: copy
        "Other/Song Bass.wav",                                     // 10: stems with no full mix stay apart
        "Other/Song Keys.wav",                                     // 11
        "Other/Two/Song Bass.wav",                                 // 12: another folder, not a copy
        "Pop/drum_loops/AB_70_drum_full_night.wav",                // 13: part loops beside a full loop,
        "Pop/drum_loops/AB_70_drum_kick_night.wav",                // 14: shipped to be played on their own
        "Pop/drum_loops/AB_70_drum_hats_night.wav",                // 15
        "Beats/120 BPM/120 - Name - _MIXED.wav",                   // 16: the same, with a mix
        "Beats/120 BPM/120 - Name - SNARE.wav",                    // 17
        "Multi/Song 1 Full Mix.wav",                               // 18: a recording's mics: grouped
        "Multi/Song 1 OH.wav",                                     // 19
        "Multi/Song 1 Room.wav",                                   // 20
        "Multi/Song 1 Kick.wav",                                   // 21
    };

    const auto g = groupFiles (paths);

    // Names in other scripts: not copies of each other, but of the same name in another format
    const auto other = groupFiles ({ "Kit/\u30c9\u30e9\u30e0.wav", "Kit/\u30d9\u30fc\u30b9.wav",
                                     "Kit/\u0411\u0430\u0441 01.wav", "Kit/\u0411\u0430\u0440\u0430\u0431\u0430\u043d 01.wav",
                                     "Kit/\u30c9\u30e9\u30e0.aif" });
    check ("Japanese names stay apart", other.leader[0] == 0 && other.leader[1] == 1 && other.membership[1] == Membership::alone);
    check ("Cyrillic names with the same number stay apart", other.leader[2] == 2 && other.leader[3] == 3);
    check ("a copy of a Japanese name is still one", other.leader[4] == 0 && other.membership[4] == Membership::copy);

    check ("the WAV full mix leads", g.leader[0] == 0 && g.membership[0] == Membership::leader);
    check ("its Apple Loop copy joins it", g.leader[1] == 0 && g.membership[1] == Membership::copy);
    check ("the kick stem joins the full mix", g.leader[2] == 0 && g.membership[2] == Membership::stem);
    check ("the kick stem's copy follows it", g.leader[3] == 0 && g.membership[3] == Membership::copy);
    check ("snare and kit stems join", g.leader[4] == 0 && g.leader[5] == 0 && g.membership[5] == Membership::stem);
    check ("another groove's full mix stays apart", g.leader[6] == 6 && g.membership[6] == Membership::alone);
    check ("copies in format folders, spaced differently: the WAV leads", g.leader[7] == 7 && g.leader[8] == 7 && g.leader[9] == 7
                                                                          && g.membership[7] == Membership::leader);
    check ("parts with no full mix stay apart", g.leader[10] == 10 && g.leader[11] == 11 && g.membership[10] == Membership::alone);
    check ("the same name in another folder isn't a copy", g.leader[12] == 12);
    check ("part loops beside a full loop stay loops of their own", g.membership[13] == Membership::alone && g.leader[14] == 14
                                                                    && g.leader[15] == 15 && g.membership[15] == Membership::alone);
    check ("part loops beside a mix stay loops of their own", g.leader[16] == 16 && g.leader[17] == 17);
    check ("a recording's mics (OH, room, kick) join its full mix", g.membership[18] == Membership::leader && g.leader[19] == 18
                                                                    && g.leader[20] == 18 && g.leader[21] == 18
                                                                    && g.membership[21] == Membership::stem);
}

//==============================================================================
// A DAW's databases, made here with the tables and columns read

struct Db
{
    sqlite3* db = nullptr;
    explicit Db (const std::string& p)  { sqlite3_open (p.c_str(), &db); }
    ~Db()                               { sqlite3_close (db); }

    bool exec (const std::string& sql)
    {
        char* error = nullptr;
        const bool ok = sqlite3_exec (db, sql.c_str(), nullptr, nullptr, &error) == SQLITE_OK;
        if (! ok)
            std::printf ("     sql: %s\n", error != nullptr ? error : "?");
        sqlite3_free (error);
        return ok;
    }
};

std::string quoted (const std::string& s)
{
    std::string out = "'";
    for (char c : s)
        out += c == '\'' ? std::string ("''") : std::string (1, c);
    return out + "'";
}

struct DawItem
{
    std::string id, relativePath;
    int64_t size;
    double modified;
    int isLoop;
    double tempo;
    int beats;
    std::string key;            // packed key, as SQL ("NULL" or a number)
    std::vector<std::pair<std::string, int>> tags;
};

/** Writes the two databases: files on a volume with a UUID, last seen mounted at `mount`, the
    root at `rootOnVolume`. Another volume is listed too, to be passed over. */
void makeDawDatabases (const juce::File& folder, const std::string& volumeUuid, const std::string& mount, const std::string& rootOnVolume,
                       const std::vector<DawItem>& items, bool wal, Db** keepOpen = nullptr)
{
    folder.createDirectory();
    auto* content = new Db (path (folder.getChildFile ("UserContentV02.sqlite")));
    content->exec (std::string ("PRAGMA journal_mode=") + (wal ? "WAL" : "DELETE"));
    content->exec ("CREATE TABLE ZUSERITEM (Z_PK INTEGER PRIMARY KEY, ZLOCATION INTEGER, ZUUID VARCHAR, ZPATHONVOLUME VARCHAR, "
                   "ZRELATIVEPATH VARCHAR, ZVOLUMEKEY VARCHAR)");
    content->exec ("CREATE TABLE ZSTORAGEVOLUME (Z_PK INTEGER PRIMARY KEY, ZLASTKNOWNMOUNTPATH VARCHAR, ZVOLUMEKEY VARCHAR, ZVOLUMEUUID VARCHAR)");
    content->exec ("CREATE TABLE ZITEMCONTAINER (Z_PK INTEGER PRIMARY KEY, ZISINDEXINGFINISHED INTEGER, ZROOTPATHONVOLUME VARCHAR, ZVOLUMEKEY VARCHAR)");
    content->exec ("INSERT INTO ZSTORAGEVOLUME VALUES (1, '/Volumes/Decoy', 'vol~decoy', 'A0A0A0A0-0000-0000-0000-000000000000'), (2, "
                   + quoted (mount) + ", 'vol~other', " + quoted (juce::String (volumeUuid).toLowerCase().toStdString()) + ")");
    content->exec ("INSERT INTO ZITEMCONTAINER VALUES (1, 1, " + quoted (rootOnVolume) + ", 'vol~other')");

    Db analysis (path (folder.getChildFile ("AutoTaggingV01.sqlite")));
    analysis.exec ("CREATE TABLE item (item_uuid TEXT PRIMARY KEY, file_size INTEGER NOT NULL, file_mtime REAL NOT NULL, "
                   "analysis_version INTEGER, is_loop INTEGER, file_type INTEGER, sub_file_type INTEGER, tempo REAL, beat_count INTEGER, "
                   "time_signature INTEGER, key_signature INTEGER, has_chords INTEGER, length_seconds REAL) WITHOUT ROWID");
    analysis.exec ("CREATE TABLE tagging (item_uuid TEXT NOT NULL, tag_label TEXT NOT NULL, producer INTEGER NOT NULL, "
                   "weight_level INTEGER, PRIMARY KEY (item_uuid, tag_label, producer)) WITHOUT ROWID");
    analysis.exec ("CREATE TABLE embedding (item_uuid TEXT PRIMARY KEY, model_version INTEGER NOT NULL, vector BLOB NOT NULL)");

    int pk = 1;

    for (const auto& item : items)
    {
        content->exec ("INSERT INTO ZUSERITEM VALUES (" + std::to_string (pk++) + ", 1, " + quoted (item.id) + ", "
                       + quoted (rootOnVolume + "/" + item.relativePath) + ", " + quoted (item.relativePath) + ", 'vol~other')");

        if (item.size < 0)
            continue;   // registered, not analyzed yet

        char sql[1024];
        std::snprintf (sql, sizeof sql, "INSERT INTO item VALUES (%s, %lld, %.9f, 1, %d, 2, 1, %s, %d, 1028, %s, 0, 4.0)",
                       quoted (item.id).c_str(), (long long) item.size, item.modified - 978307200.0, item.isLoop,
                       item.tempo > 0 ? std::to_string (item.tempo).c_str() : "NULL", item.beats, item.key.c_str());
        analysis.exec (sql);

        for (const auto& [label, producer] : item.tags)
            analysis.exec ("INSERT INTO tagging VALUES (" + quoted (item.id) + ", " + quoted (label) + ", " + std::to_string (producer) + ", NULL)");
    }

    // A file elsewhere on the volume, outside the root
    content->exec ("INSERT INTO ZUSERITEM VALUES (999, 1, 'outside', '/Elsewhere/x.wav', 'x.wav', 'vol~other')");

    if (keepOpen != nullptr)
        *keepOpen = content;
    else
        delete content;
}

std::string realPath (const juce::File& f)
{
    char* real = ::realpath (f.getFullPathName().toRawUTF8(), nullptr);
    std::string out = real != nullptr ? real : path (f);
    std::free (real);
    return out;
}

struct Stamp { int64_t size; double modified; };

Stamp stampOf (const juce::File& f)
{
    struct stat info {};
    ::stat (f.getFullPathName().toRawUTF8(), &info);
    return { (int64_t) info.st_size, (double) info.st_mtimespec.tv_sec + info.st_mtimespec.tv_nsec * 1e-9 };
}

void testDawDatabase()
{
    std::printf ("\n-- A DAW's analysis\n");
    const auto base = tempFolder ("daw");
    const auto volume = base.getChildFile ("Volume");
    const auto root = volume.getChildFile ("Samples");
    const auto dbFolder = base.getChildFile ("content");

    writeFile (path (root.getChildFile ("Pack/Hat Loop.wav")), makeWav (44100, 2, 16, 1000));
    const auto stamp = stampOf (root.getChildFile ("Pack/Hat Loop.wav"));

    const std::vector<DawItem> items {
        { "a", "Pack/Hat Loop.wav", stamp.size, stamp.modified, 1, 120, 8, "NULL",
          { { "Drums", 9 }, { "Hi-Hat", 9 }, { "User generated", 3 }, { "FSharp", 10 }, { "Minor KeyType", 10 } } },
        { "b", "Pack/Packed Key.wav", 2000, 1.7e9, 0, 0, 0, "648", { { "Bass", 9 } } },
        { "c", "Pack/Not Yet.wav", -1, 0, 0, 0, 0, "NULL", {} },
    };

    // The volume as the DAW saw it: by its UUID, last mounted under a name it has since changed
    const auto rootOnVolume = realPath (root);
    const auto uuid = DawLoopDatabase::volumeUuidOf (rootOnVolume);
    check ("the temporary folder's volume has a UUID", uuid.size() == 36);

    Db* writer = nullptr;
    makeDawDatabases (dbFolder, uuid, "/Volumes/Old Name", rootOnVolume, items, true, &writer);

    // A row the writer adds while this reads, still in the WAL
    writer->exec ("INSERT INTO ZUSERITEM VALUES (500, 1, 'd', " + quoted (rootOnVolume + "/Pack/Late.wav") + ", 'Pack/Late.wav', 'vol~other')");

    const auto before = stampOf (dbFolder.getChildFile ("UserContentV02.sqlite"));
    const auto beforeAnalysis = stampOf (dbFolder.getChildFile ("AutoTaggingV01.sqlite"));

    {
        DawLoopDatabase daw (path (dbFolder));
        check ("opens read-only alongside a writer", daw.isAvailable() && daw.getProblem().empty());

        const auto facts = daw.readFolder (path (root));
        check ("matched by volume UUID, though mounted elsewhere now: every file under the root, none outside", facts.size() == 4 && facts.count ("x.wav") == 0);
        check ("a row still in the writer's WAL is seen", facts.count ("Pack/Late.wav") == 1);

        const auto& a = facts.at ("Pack/Hat Loop.wav");
        check ("analysis read: loop, tempo, beats, 4/4", a.analyzed && a.isLoop == 1 && a.tempo == 120 && a.beats == 8
                                                         && a.meterNumerator == 4 && a.meterDenominator == 4);
        check ("instrument labels only (producer 9)", a.tags == std::vector<std::string> ({ "Drums", "Hi-Hat" })
                                                      || a.tags == std::vector<std::string> ({ "Hi-Hat", "Drums" }));
        check ("key from its labels (producer 10)", a.key.root == 6 && a.key.mode == Key::Mode::minor);
        checkNear ("modification time from 2001 to 1970", a.modified, stamp.modified, 1e-3);
        check ("size", a.fileSize == stamp.size);

        const auto& b = facts.at ("Pack/Packed Key.wav");
        check ("a packed key with no labels (A flat major)", b.key.root == 8 && b.key.mode == Key::Mode::major && b.isLoop == 0);

        const auto& c = facts.at ("Pack/Not Yet.wav");
        check ("registered but not analyzed", ! c.analyzed && c.id == "c");

        const auto& coverage = daw.getCoverage();
        check ("coverage: in the library, finished, 4 files, 2 analyzed", coverage.inLibrary && coverage.indexingFinished
                                                                          && coverage.files == 4 && coverage.analyzed == 2);

        check ("a folder on no volume it knows: nothing", daw.readFolder ("relative/path").empty());
        check ("a subfolder of the root", daw.readFolder (path (root.getChildFile ("Pack"))).size() == 4);
    }

    const auto after = stampOf (dbFolder.getChildFile ("UserContentV02.sqlite"));
    const auto afterAnalysis = stampOf (dbFolder.getChildFile ("AutoTaggingV01.sqlite"));
    check ("the databases aren't written", before.size == after.size && before.modified == after.modified
                                           && beforeAnalysis.size == afterAnalysis.size && beforeAnalysis.modified == afterAnalysis.modified);
    delete writer;

    {
        // No UUID match: the last mount path the DAW saw is used instead
        const auto fallback = base.getChildFile ("fallback");
        makeDawDatabases (fallback, "B0B0B0B0-0000-0000-0000-000000000000", "/", rootOnVolume, items, false);
        DawLoopDatabase daw (path (fallback));
        check ("no UUID match: found by the last mount path", daw.readFolder (path (root)).size() == 3);

        const auto neither = base.getChildFile ("neither");
        makeDawDatabases (neither, "B0B0B0B0-0000-0000-0000-000000000000", "/Volumes/Gone", rootOnVolume, items, false);
        DawLoopDatabase other (path (neither));
        check ("neither the UUID nor the mount path: nothing", other.isAvailable() && other.readFolder (path (root)).empty());
    }

    {
        DawLoopDatabase daw (path (base.getChildFile ("nowhere")));
        check ("no databases: not available, with a reason", ! daw.isAvailable() && ! daw.getProblem().empty()
                                                             && daw.readFolder (path (root)).empty());
    }

    {
        // A future version without a column read
        const auto other = base.getChildFile ("changed");
        makeDawDatabases (other, uuid, "/Volumes/Old Name", rootOnVolume, items, false);
        {
            Db analysis (path (other.getChildFile ("AutoTaggingV01.sqlite")));
            analysis.exec ("ALTER TABLE item RENAME COLUMN tempo TO bpm");
        }
        DawLoopDatabase daw (path (other));
        check ("a column renamed: not used, with a reason", ! daw.isAvailable() && daw.getProblem().find ("analysis") != std::string::npos);
    }

    {
        const auto other = base.getChildFile ("garbage");
        other.createDirectory();
        other.getChildFile ("UserContentV02.sqlite").replaceWithText ("not a database at all, not even close to one");
        other.getChildFile ("AutoTaggingV01.sqlite").replaceWithText ("not a database either");
        DawLoopDatabase daw (path (other));
        check ("files that aren't databases: not used", ! daw.isAvailable());
    }

    base.deleteRecursively();
}

//==============================================================================
/** Every file under a folder, with its size, time and contents, to check nothing changed. */
std::map<std::string, std::string> snapshot (const juce::File& folder)
{
    std::map<std::string, std::string> out;

    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
    {
        const auto f = entry.getFile();
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        const auto s = stampOf (f);
        out[path (f)] = std::to_string (s.size) + "/" + std::to_string (s.modified) + "/" + juce::String::toHexString (data.getData(), (int) juce::jmin ((size_t) 64, data.getSize())).toStdString()
                      + std::to_string (data.toBase64Encoding().hashCode64());
    }

    return out;
}

void testIndex()
{
    std::printf ("\n-- Index and scanner\n");
    const auto base = tempFolder ("index");
    const auto volume = base.getChildFile ("Volume");
    const auto root = volume.getChildFile ("Loops Root");
    const auto indexFolder = base.getChildFile ("Application Support/Loop Library");
    const auto dbFolder = base.getChildFile ("content");

    auto wav = [&] (const std::string& rel, double seconds, std::vector<Chunk> before = {}, std::vector<Chunk> after = {})
    {
        writeFile (path (root.getChildFile (rel)), makeWav (44100, 2, 16, (uint64_t) std::llround (seconds * 44100), before, after));
    };

    wav ("Funk/G1/WAV/XYZ_84_FUNK_LP_01_FULLMIX_02.wav", 8 * 60.0 / 84.0);
    writeFile (path (root.getChildFile ("Funk/G1/APPLE LOOPS/XYZ_84_FUNK_LP_01_FULLMIX_02.aif")),
               makeAiff (44100, 2, 16, (uint32_t) std::llround (8 * 60.0 / 84.0 * 44100), { { "basc", bascBody (8, 65535, 3, 4, 4, 1) } }));
    wav ("Funk/G1/WAV/XYZ_84_FUNK_LP_01_KICK_02.wav", 8 * 60.0 / 84.0);
    wav ("Funk/G1/WAV/XYZ_84_FUNK_LP_01_KIT_02.wav", 8 * 60.0 / 84.0);
    wav ("Funk/Loops/Hat Loop 120 BPM.wav", 8 * 60.0 / 120.0);
    wav ("Funk/Loops/Groove 7.wav", 16 * 60.0 / 140.0, {}, { { "ResU", compressed (gridJson (280.0, 32, 16 * 60.0 / 140.0, 1)) } });
    wav ("Funk/Loops/Mystery.wav", 16 * 60.0 / 100.0);
    wav ("Funk/One Shots/Kick 01.wav", 0.4, { { "acid", acidBody (0x01, 60, 0, 4, 4, 0) } });
    wav ("Keys/Electric Piano 90 BPM F# Min.wav", 16 * 60.0 / 90.0);
    writeFile (path (root.getChildFile ("Funk/Loops/._Hat Loop 120 BPM.wav")), Bytes (100, 0));   // macOS's metadata file
    writeFile (path (root.getChildFile (".hidden/Secret Loop 100 BPM.wav")), makeWav (44100, 2, 16, 1000));
    writeFile (path (root.getChildFile ("Funk/notes.txt")), Bytes (10, 'x'));
    writeFile (path (root.getChildFile ("Funk/Broken.wav")), Bytes (30, 0));
    root.getChildFile ("Funk/Loops/Mystery.wav").createSymbolicLink (root.getChildFile ("Funk/Loops/Link.wav"), true);

    // The DAW has analyzed "Mystery" as it is, and "Hat Loop" before it changed
    const auto mystery = stampOf (root.getChildFile ("Funk/Loops/Mystery.wav"));
    const auto hat = stampOf (root.getChildFile ("Funk/Loops/Hat Loop 120 BPM.wav"));
    makeDawDatabases (dbFolder, DawLoopDatabase::volumeUuidOf (realPath (root)), "/Volumes/Old Name", realPath (root),
                      { { "m", "Funk/Loops/Mystery.wav", mystery.size, mystery.modified, 1, 100, 16, "NULL", { { "Drums", 9 }, { "Kick", 9 }, { "Snare", 9 }, { "Hi-Hat", 9 } } },
                        { "h", "Funk/Loops/Hat Loop 120 BPM.wav", hat.size + 10, hat.modified, 1, 60, 4, "NULL", { { "Percussion", 9 } } } },
                      false);

    const auto before = snapshot (root);

    ScanOptions options;
    options.indexFolder = indexFolder;
    options.dawFolder = path (dbFolder);

    LoopIndex index (root);
    const auto first = scanRoot (index, options);

    check ("found the audio files (not hidden, '._', text or links)", first.files == 10);
    check ("read them all the first time", first.read == 10 && first.reused == 0);
    check ("one unreadable", first.unreadable == 1);
    check ("saved", first.saved && index.getIndexFile (indexFolder).existsAsFile());
    check ("index saved outside the root", ! index.getIndexFile (indexFolder).isAChildOf (root));
    check ("the DAW's analysis: one current, one stale", first.dawCurrent == 1 && first.dawStale == 1 && first.dawProblem.empty());

    auto info = [&index] (const std::string& rel) -> const LoopIndex::Entry*
    {
        return index.find (rel);
    };

    if (const auto* e = info ("Funk/Loops/Mystery.wav"))
    {
        check ("a current DAW analysis gives tempo and kind", e->info.tempo.value == 100 && e->info.tempo.source == Source::dawDatabase
                                                              && e->info.kind.value == Kind::fullKit && e->info.kind.source == Source::dawDatabase);
    }
    else check ("Mystery indexed", false);

    if (const auto* e = info ("Funk/Loops/Hat Loop 120 BPM.wav"))
        check ("a stale DAW analysis is kept but not used", ! e->daw.id.empty() && ! e->daw.current && e->info.kind.value == Kind::hats
                                                             && e->info.kind.source == Source::fileName && e->info.tags.empty());
    else check ("Hat Loop indexed", false);

    if (const auto* e = info ("Funk/Loops/Groove 7.wav"))
        check ("a beat grid's 280 halved into range", std::abs (e->info.tempo.value - 140) < 1e-9 && e->info.tempo.source == Source::dawFile
                                                      && e->info.tempoFolded && e->info.beats.value == 16);
    else check ("Groove 7 indexed", false);

    if (const auto* e = info ("Funk/One Shots/Kick 01.wav"))
        check ("a one-shot is indexed as one", e->info.role.value == Role::oneShot && e->info.kind.value == Kind::kick);
    else check ("Kick 01 indexed", false);

    if (const auto* e = info ("Funk/G1/APPLE LOOPS/XYZ_84_FUNK_LP_01_FULLMIX_02.aif"))
    {
        const auto& leader = index.getEntries()[(size_t) e->leader];
        check ("the Apple Loop copy is grouped under the WAV", e->membership == Membership::copy
                                                               && leader.facts.relativePath == "Funk/G1/WAV/XYZ_84_FUNK_LP_01_FULLMIX_02.wav");
        check ("the copy's tempo is its name's code, not its chunk's", e->info.tempo.value == 84 && e->info.tempo.source == Source::fileName);
    }
    else check ("Apple Loop copy indexed", false);

    if (const auto* e = info ("Funk/G1/WAV/XYZ_84_FUNK_LP_01_KICK_02.wav"))
        check ("the kick mic is grouped under the full mix, with the kit mics", e->membership == Membership::stem
                                                              && index.getEntries()[(size_t) e->leader].facts.relativePath == "Funk/G1/WAV/XYZ_84_FUNK_LP_01_FULLMIX_02.wav");
    else check ("kick stem indexed", false);

    if (const auto* e = info ("Keys/Electric Piano 90 BPM F# Min.wav"))
        check ("pitched, F# minor, 90", e->info.kind.value == Kind::pitched && e->info.key.value.root == 6 && e->info.tempo.value == 90);
    else check ("Electric Piano indexed", false);

    // Saved and loaded: the same
    {
        LoopIndex loaded (root);
        check ("loads", loaded.load (index.getIndexFile (indexFolder)));
        bool same = loaded.getEntries().size() == index.getEntries().size();

        for (size_t i = 0; same && i < index.getEntries().size(); ++i)
        {
            const auto& a = index.getEntries()[i];
            const auto& b = loaded.getEntries()[i];
            same = a.facts.relativePath == b.facts.relativePath && a.facts.size == b.facts.size && a.facts.modifiedNs == b.facts.modifiedNs
                && a.facts.header.frames == b.facts.header.frames && a.facts.header.beatGrid.beats.size() == b.facts.header.beatGrid.beats.size()
                && a.daw.id == b.daw.id && a.daw.current == b.daw.current && a.daw.tags == b.daw.tags
                && a.info.tempo.value == b.info.tempo.value && a.info.tempo.source == b.info.tempo.source
                && a.info.kind.value == b.info.kind.value && a.info.key.value == b.info.key.value
                && a.leader == b.leader && a.membership == b.membership;
        }

        check ("loaded, every entry the same (nanosecond times too)", same);

        LoopIndex other (base.getChildFile ("Some Other Root"));
        check ("another root's index isn't loaded", ! other.load (index.getIndexFile (indexFolder)));
    }

    // Rescan: nothing read again
    {
        LoopIndex again (root);
        again.load (again.getIndexFile (indexFolder));
        const auto second = scanRoot (again, options);
        check ("rescan: every file reused, but one that could not be read, tried again", second.reused == 9 && second.read == 1 && second.removed == 0);
    }

    check ("two scans wrote nothing into the root: every file's bytes and time the same, none added", snapshot (root) == before);

    // A file changed, one removed, one added (outside this test's own scan, as a user would)
    root.getChildFile ("Funk/Loops/Mystery.wav").deleteFile();
    wav ("Funk/Loops/Hat Loop 120 BPM.wav", 16 * 60.0 / 120.0);
    wav ("Funk/Loops/New 100 BPM.wav", 8 * 60.0 / 100.0);

    {
        LoopIndex again (root);
        again.load (again.getIndexFile (indexFolder));
        const auto third = scanRoot (again, options);
        check ("rescan after changes: the changed, new and unreadable read, the rest reused", third.read == 3 && third.reused == 7 && third.removed == 1);
        check ("the removed file is gone from the index", again.find ("Funk/Loops/Mystery.wav") == nullptr);
    }

    const auto afterChanges = snapshot (root);

    // Scanning again changes nothing in the root
    {
        LoopIndex again (root);
        scanRoot (again, options);
        check ("scanning again writes nothing into the root", snapshot (root) == afterChanges);
    }

    // Saving into the root is refused
    check ("an index file inside the root is refused", ! index.save (root.getChildFile ("index.sqlite")) && ! root.getChildFile ("index.sqlite").exists());

    // Without the DAW
    {
        ScanOptions without = options;
        without.useDawAnalysis = false;
        LoopIndex plain (root);
        const auto s = scanRoot (plain, without);
        const auto* e = plain.find ("Funk/Loops/Hat Loop 120 BPM.wav");
        check ("with the DAW's analysis turned off, none is used", s.dawCurrent == 0 && e != nullptr && e->daw.id.empty());
    }

    // Offline: the index stays as it was
    {
        const auto indexBefore = index.getIndexFile (indexFolder).loadFileAsString();
        const auto moved = base.getChildFile ("Unmounted");
        root.moveFileTo (moved);

        LoopIndex offline (root);
        check ("an offline root's index still loads", offline.load (offline.getIndexFile (indexFolder)) && ! offline.getEntries().empty());
        const auto s = scanRoot (offline, options);
        check ("an offline root: said so, the index kept", s.offline && ! s.saved && ! offline.getEntries().empty()
                                                           && index.getIndexFile (indexFolder).loadFileAsString() == indexBefore);
        moved.moveFileTo (root);
    }

    // On a thread, and cancelled
    {
        LoopScanner scanner (root, options);
        std::atomic<bool> finished { false };
        std::atomic<int> files { 0 };
        scanner.onFinished = [&] (const LoopIndex& i, const ScanSummary& s)
        {
            files = s.files;
            finished = ! i.getEntries().empty();
        };
        scanner.start();
        check ("the scanner thread finishes", scanner.waitUntilDone (20000) && finished && files == 10);

        LoopScanner cancelled (root, options);
        bool called = false;
        cancelled.onFinished = [&] (const LoopIndex&, const ScanSummary&) { called = true; };
        cancelled.start();
        cancelled.cancel();
        check ("a cancelled scan stops", ! cancelled.isScanning());
        juce::ignoreUnused (called);
    }

    check ("the default index folder is in Application Support", LoopIndex::getDefaultFolder().getFullPathName().contains ("Application Support"));

    base.deleteRecursively();
}

/** Runs the message loop until `done`, or `seconds` pass: the library's scans report through it. */
bool waitFor (const std::function<bool()>& done, double seconds = 10.0)
{
    const auto end = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;

    while (! done() && juce::Time::getMillisecondCounterHiRes() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

    return done();
}

void testLibrary()
{
    std::printf ("\n-- Library\n");
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto base = tempFolder ("library");
    const auto root = base.getChildFile ("Loops");
    const auto other = base.getChildFile ("More Loops");
    const auto folder = base.getChildFile ("Application Support/Loop Library");

    writeFile (path (root.getChildFile ("Pack/Groove 100 BPM.wav")), makeWav (44100, 2, 16, (uint64_t) std::llround (8 * 60.0 / 100.0 * 44100)));
    writeFile (path (root.getChildFile ("Pack/Bass 90 BPM C.wav")), makeWav (44100, 2, 16, (uint64_t) std::llround (8 * 60.0 / 90.0 * 44100)));
    writeFile (path (other.getChildFile ("Kick 120 BPM.wav")), makeWav (44100, 2, 16, (uint64_t) std::llround (4 * 60.0 / 120.0 * 44100)));
    const auto before = snapshot (root);

    {
        Loops::LoopLibrary library (folder, false);
        library.setUseDawAnalysis (false);
        check ("library: starts empty", library.getRoots().empty());
        check ("library: adds a folder", library.addRoot (root));
        check ("library: refuses it twice", ! library.addRoot (root));
        check ("library: refuses a folder inside one", ! library.addRoot (root.getChildFile ("Pack")));
        check ("library: refuses a folder holding one", ! library.addRoot (base));
        check ("library: adds another", library.addRoot (other));
        check ("library: scans them", waitFor ([&] { return ! library.isScanning(); })
                                      && library.getRoots().size() == 2 && library.getRoots()[0]->scanned
                                      && library.getRoots()[0]->index != nullptr && library.getRoots()[0]->index->getEntries().size() == 2
                                      && library.getRoots()[1]->index != nullptr && library.getRoots()[1]->index->getEntries().size() == 1);
        check ("library: saves its settings", folder.getChildFile ("Library.xml").existsAsFile());
    }

    {
        // Opened again: the folders and the setting kept, the indexes loaded before any scan's done
        Loops::LoopLibrary library (folder, true);
        check ("library: keeps its folders", library.getRoots().size() == 2 && library.getRoots()[0]->folder == root);
        check ("library: keeps the setting", ! library.getUseDawAnalysis());
        check ("library: loads and rescans", waitFor ([&] { return ! library.isScanning() && library.getRoots()[0]->scanned; })
                                             && library.getRoots()[0]->index != nullptr && library.getRoots()[0]->index->getEntries().size() == 2
                                             && library.getRoots()[0]->summary.reused == 2);

        const auto indexFile = library.getRoots()[1]->index->getIndexFile (folder);
        check ("library: an index file for each folder", indexFile.existsAsFile());
        library.removeRoot (other);
        check ("library: removes a folder, and its index", library.getRoots().size() == 1 && ! indexFile.exists() && other.isDirectory());
    }

    {
        // A folder gone (a drive not connected) keeps its place and what was known of it
        root.moveFileTo (base.getChildFile ("Away"));
        Loops::LoopLibrary library (folder, true);
        check ("library: an offline folder stays", waitFor ([&] { return ! library.isScanning() && library.getRoots()[0]->scanned; })
                                                    && library.getRoots().size() == 1 && ! library.getRoots()[0]->isOnline()
                                                    && library.getRoots()[0]->summary.offline
                                                    && library.getRoots()[0]->index != nullptr && library.getRoots()[0]->index->getEntries().size() == 2);
        base.getChildFile ("Away").moveFileTo (root);
    }

    check ("library: the loop folder is untouched", snapshot (root) == before);
    base.deleteRecursively();
}

//==============================================================================
/** A drum groove: a kick at `kickHz` on beats 1 and 3, a snare on 2 and 4, hats on eighths. */
juce::AudioBuffer<float> grooveAudio (double bpm, int bars, double rate, double kickHz)
{
    const double beat = 60.0 / bpm * rate;
    const auto length = (int) std::llround (beat * 4 * bars);
    juce::AudioBuffer<float> x (2, length);
    x.clear();
    juce::Random random (3);

    for (int b = 0; b < 4 * bars; ++b)
    {
        const auto at = (int) (b * beat);
        double phase = 0;

        for (int i = 0; at + i < length && i < (int) (0.3 * rate); ++i)
        {
            const double t = i / rate;
            float v = 0;

            if (b % 2 == 0)
            {
                phase += 2.0 * M_PI * kickHz * (1.0 + 2.0 * std::exp (-t / 0.012)) / rate;
                v += (float) (0.8 * std::exp (-t / 0.12) * std::sin (phase));
            }
            else
            {
                v += 0.4f * (float) std::exp (-t / 0.05) * (random.nextFloat() * 2.0f - 1.0f);
            }

            v += 0.15f * (float) std::exp (-t / 0.01) * (random.nextFloat() * 2.0f - 1.0f);
            x.addSample (0, at + i, v);
            x.addSample (1, at + i, v);
        }

        const auto off = at + (int) (beat / 2);
        for (int i = 0; off + i < length && i < (int) (0.05 * rate); ++i)
        {
            const auto v = 0.12f * (float) std::exp (-(i / rate) / 0.01) * (random.nextFloat() * 2.0f - 1.0f);
            x.addSample (0, off + i, v);
            x.addSample (1, off + i, v);
        }
    }

    return x;
}

juce::AudioBuffer<float> chordAudio (double seconds, double rate)
{
    // A minor: Am, Dm, Em, Am
    const int chords[4][3] { { 57, 60, 64 }, { 62, 65, 69 }, { 64, 67, 71 }, { 57, 60, 64 } };
    const auto each = (int) (seconds / 4 * rate);
    juce::AudioBuffer<float> x (2, each * 4);
    x.clear();

    for (int c = 0; c < 4; ++c)
        for (auto note : chords[c])
            for (int h = 1; h <= 3; ++h)
                for (int i = 0; i < each; ++i)
                {
                    const auto v = (float) (0.08 / h * std::sin (2.0 * M_PI * 440.0 * std::pow (2.0, (note - 69) / 12.0) * h * i / rate));
                    x.addSample (0, c * each + i, v);
                    x.addSample (1, c * each + i, v);
                }

    return x;
}

void writeAudio (const juce::File& f, const juce::AudioBuffer<float>& audio, double rate)
{
    f.getParentDirectory().createDirectory();
    std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24);
    if (auto writer = juce::WavAudioFormat().createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

void testDetection()
{
    std::printf ("\n-- Detection\n");
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto base = tempFolder ("detection");
    const auto root = base.getChildFile ("Loops");
    const auto folder = base.getChildFile ("Application Support/Loop Library");

    writeAudio (root.getChildFile ("Pack/groove.wav"), grooveAudio (95.0, 2, 44100.0, 55.0), 44100.0);
    writeAudio (root.getChildFile ("Pack/keys loop 100 BPM.wav"), chordAudio (2.4 * 4, 44100.0), 44100.0);
    const auto before = snapshot (root);

    auto infoOf = [] (const Loops::LoopLibrary& library, const std::string& path) -> const LoopInfo*
    {
        if (library.getRoots().empty() || library.getRoots()[0]->index == nullptr)
            return nullptr;

        const auto* e = library.getRoots()[0]->index->find (path);
        return e != nullptr ? &e->info : nullptr;
    };

    {
        Loops::LoopLibrary library (folder, false, true);
        library.setUseDawAnalysis (false);
        library.setUseSystemAnalysis (false);
        library.addRoot (root);

        const bool finished = waitFor ([&]
        {
            const auto* g = infoOf (library, "Pack/groove.wav");
            return ! library.isScanning() && g != nullptr && g->tempo.known() && ! library.isDetecting();
        }, 30.0);

        check ("detection: runs after the scan", finished);
        const auto* groove = infoOf (library, "Pack/groove.wav");
        const auto* keys = infoOf (library, "Pack/keys loop 100 BPM.wav");

        if (groove != nullptr && keys != nullptr)
        {
            checkNear ("detection: a tempo where the name gives none", groove->tempo.value, 95.0, 0.01);
            check ("detection: its source is detection", groove->tempo.source == Source::detected);
            checkNear ("detection: the kick's note (A1)", groove->kickNote.value, 33.0, 0.4);
            check ("detection: a pitched loop's key (A minor)", keys->key.source == Source::detected && keys->key.value.root == 9
                                                                && keys->key.value.mode == Key::Mode::minor);
            check ("detection: a named tempo stands", keys->tempo.source == Source::fileName);
        }

        // One index between the library and detection, not one each: a large library's is large
        auto shared = [&library] { return library.getRoots()[0]->index.use_count() == 2; };
        check ("index: shared once detection's done", waitFor (shared));

        const std::shared_ptr<const LoopIndex> held = library.getRoots()[0]->index;     // as the browser's rows do
        library.setTempoFactor (root, "Pack/groove.wav", 2.0);
        const auto* fixed = infoOf (library, "Pack/groove.wav");
        check ("fix: doubled at once", fixed != nullptr && std::abs (fixed->tempo.value - 190.0) < 0.01 && fixed->tempoFactor == 2.0);
        waitFor ([] { return false; }, 0.5);   // for detection's thread to save it
        check ("index: shared again after a fix, which stays", waitFor (shared)
                                                                   && std::abs (infoOf (library, "Pack/groove.wav")->tempo.value - 190.0) < 0.01);
        const auto* was = held->find ("Pack/groove.wav");
        check ("index: one held from before isn't changed, nor kept by anyone else",
               was != nullptr && was->tempoFactor == 1.0 && std::abs (was->info.tempo.value - 95.0) < 0.01 && held.use_count() == 1);

        library.rescan (root);
        check ("index: shared after a rescan, with the fix", waitFor ([&] { return ! library.isScanning() && shared(); }, 30.0)
                                                                 && std::abs (infoOf (library, "Pack/groove.wav")->tempo.value - 190.0) < 0.01);
    }

    {
        // Opened again: what was found, and the fix, read back; nothing analyzed again
        Loops::LoopLibrary library (folder, true, true);
        library.setUseSystemAnalysis (false);
        const bool loaded = waitFor ([&] { return ! library.isScanning() && ! library.getRoots().empty() && library.getRoots()[0]->scanned; }, 30.0);
        waitFor ([] { return false; }, 0.5);
        const auto* groove = infoOf (library, "Pack/groove.wav");
        check ("detection: kept in the analysis file", loaded && groove != nullptr && groove->tempo.source == Source::detected);
        check ("fix: kept", groove != nullptr && std::abs (groove->tempo.value - 190.0) < 0.01);
        check ("detection: not run again", library.getDetectionTotal() == 0);
        check ("index: shared when there's nothing to analyze", library.getRoots()[0]->index.use_count() == 2);
        check ("detection: the analysis file is Curve's own",
               library.getRoots()[0]->index->getAnalysisFile (folder).existsAsFile());
    }

    {
        // Fixed as soon as it shows, while it's still being scanned: the scan's index was read before
        Loops::LoopLibrary library (folder, true, true);
        library.setUseSystemAnalysis (false);
        waitFor ([&] { return infoOf (library, "Pack/groove.wav") != nullptr; }, 30.0);
        library.setTempoFactor (root, "Pack/groove.wav", 0.5);
        library.rescan (root);
        waitFor ([&] { return ! library.isScanning(); }, 30.0);
        waitFor ([] { return false; }, 0.5);
        const auto* groove = infoOf (library, "Pack/groove.wav");
        check ("fix: during a scan, still shown after it", groove != nullptr && std::abs (groove->tempo.value - 47.5) < 0.01);
    }

    const auto away = base.getChildFile ("Away");

    {
        Loops::LoopLibrary library (folder, false, true);
        library.setUseSystemAnalysis (false);
        check ("fix: the folder goes offline", root.moveFileTo (away));
        library.rescanAll();
        waitFor ([&] { return ! library.isScanning(); }, 30.0);
        const auto* groove = infoOf (library, "Pack/groove.wav");
        check ("fix: during a scan, saved", groove != nullptr && std::abs (groove->tempo.value - 47.5) < 0.01);
        library.setTempoFactor (root, "Pack/groove.wav", 2.0);
        waitFor ([] { return false; }, 0.5);
    }

    {
        Loops::LoopLibrary library (folder, true, true);
        library.setUseSystemAnalysis (false);
        waitFor ([&] { return ! library.isScanning(); }, 30.0);
        const auto* groove = infoOf (library, "Pack/groove.wav");
        check ("fix: of an offline folder's loop, saved", groove != nullptr && std::abs (groove->tempo.value - 190.0) < 0.01
                                                              && groove->tempo.source == Source::detected);
    }

    check ("fix: the folder's back", away.moveFileTo (root));

    {
        // The user's own word on a loop's length, over its name's tempo too; and a favorite
        Loops::LoopLibrary library (folder, true, true);
        library.setUseSystemAnalysis (false);
        waitFor ([&] { return ! library.isScanning(); }, 30.0);
        waitFor ([] { return false; }, 0.5);
        library.setBars (root, "Pack/keys loop 100 BPM.wav", 3);
        const auto* keys = infoOf (library, "Pack/keys loop 100 BPM.wav");
        check ("length: gives its tempo at once", keys != nullptr && keys->tempo.source == Source::user
                                                      && std::abs (keys->tempo.value * keys->seconds / 60.0 - 3.0 * keys->beatsPerBar) < 1.0e-6);
        check ("length: its key stays", keys != nullptr && keys->key.known());
        library.setBars (root, "Pack/groove.wav", 1);
        library.setTempoFactor (root, "Pack/groove.wav", 2.0);
        library.setFavorite (root, "Pack/groove.wav", true);
        check ("favorite: kept", library.isFavorite (root, "Pack/groove.wav") && ! library.isFavorite (root, "Pack/keys loop 100 BPM.wav"));
        library.setPackGenre (root, "Pack", Loops::Genre::drumAndBass, true);
        library.setPackGenre (root, "Pack", Loops::Genre::rnb, true);
        library.setPackGenre (root, "Pack", Loops::Genre::rnb, false);

        // The user's own
        const auto dub = library.addGenre ("Dub"), wrong = library.addGenre ("Wrong"), acid = library.addGenre (" Acid, Deep ");
        library.setPackGenre (root, "Pack", (Loops::Genre) acid, true);
        library.setPackGenre (root, "Pack", (Loops::Genre) wrong, true);
        check ("genre: one's own, tidied", library.getGenreName (acid) == "Acid  Deep" && Loops::LoopLibrary::isOwnGenre (acid));
        check ("genre: one there already is that one", library.addGenre ("dub") == dub && library.addGenre ("jazz") == (int) Loops::Genre::jazz && library.addGenre (" ") < 0);
        check ("genre: renamed, not to one there", library.renameGenre (acid, "Acid") && ! library.renameGenre (acid, "Dub")
                                                       && ! library.renameGenre ((int) Loops::Genre::jazz, "Swing"));
        library.removeGenre (wrong);
        check ("genre: deleted, the rest keep their numbers", library.findGenre ("Wrong") < 0 && library.findGenre ("Acid") == acid);
        waitFor ([] { return false; }, 0.5);
    }

    {
        Loops::LoopLibrary library (folder, true, true);
        library.setUseSystemAnalysis (false);
        waitFor ([&] { return ! library.isScanning(); }, 30.0);
        waitFor ([] { return false; }, 0.5);

        {
            Loops::LoopInfo jazz;
            jazz.pack = "Pack";
            jazz.genres = Loops::genresFromNames ("Jazz, R&B");
            const auto& r = *library.getRoots().front();
            check ("genre: a pack's, saved, with one's own", library.hasPackGenres (root, "Pack")
                                                                 && library.getGenreNames (Loops::LoopLibrary::getGenres (r, jazz)) == "Jazz, Drum & Bass, Acid");
            check ("genre: one deleted isn't saved", library.findGenre ("Dub") >= 0 && library.findGenre ("Wrong") < 0);
            jazz.pack = "Another";
            check ("genre: another pack's as named", Loops::LoopLibrary::getGenres (r, jazz) == jazz.genres);
            library.clearPackGenres (root, "Pack");
            check ("genre: back as named", ! library.hasPackGenres (root, "Pack"));
        }

        const auto* keys = infoOf (library, "Pack/keys loop 100 BPM.wav");
        const auto* groove = infoOf (library, "Pack/groove.wav");
        check ("length: saved", keys != nullptr && keys->tempo.source == Source::user
                                    && std::abs (keys->tempo.value * keys->seconds / 60.0 - 3.0 * keys->beatsPerBar) < 1.0e-6);
        check ("length: doubled after, saved", groove != nullptr && std::abs (groove->tempo.value * groove->seconds / 60.0 - 2.0 * groove->beatsPerBar) < 1.0e-6);
        check ("favorite: saved", library.isFavorite (root, "Pack/groove.wav"));
        library.setFavorite (root, "Pack/groove.wav", false);
    }

    {
        Loops::LoopLibrary library (folder, false, false);
        check ("favorite: taken back", ! library.isFavorite (root, "Pack/groove.wav"));
    }

    check ("detection: the loop folder is untouched", snapshot (root) == before);
    base.deleteRecursively();
}
} // namespace

// What can't be read this time is tried again, and a loop's length given before it's analyzed doesn't
// stand in for analyzing it
static void testTriedAgain()
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto base = juce::File::createTempFile ("");
    const auto root = base.getChildFile ("Loops"), kept = base.getChildFile ("Kept");
    kept.createDirectory();
    writeAudio (root.getChildFile ("Pack/one.wav"), grooveAudio (95.0, 2, 44100.0, 55.0), 44100.0);
    writeAudio (root.getChildFile ("Closed/two.wav"), grooveAudio (95.0, 2, 44100.0, 55.0), 44100.0);

    const auto closed = root.getChildFile ("Closed").getFullPathName();
    const auto one = root.getChildFile ("Pack/one.wav").getFullPathName();
    Loops::ScanOptions options;
    options.useDawAnalysis = false;
    Loops::LoopIndex index (root);

    ::chmod (closed.toRawUTF8(), 0);
    ::chmod (one.toRawUTF8(), 0);
    auto summary = Loops::scanRoot (index, options, nullptr, nullptr);
    check ("a folder that can't be opened: the rest scanned", ! summary.failed && summary.files == 1 && summary.unreadable == 1);

    // Not analyzed either, rather than analyzed with nothing found
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    check ("a file that can't be opened: not taken as analyzed",
           ! Loops::LoopDetector::analyze (juce::File (one), index.getEntries().front(), false, formats).detected.present);

    ::chmod (closed.toRawUTF8(), 0755);
    ::chmod (one.toRawUTF8(), 0644);
    summary = Loops::scanRoot (index, options, nullptr, nullptr);
    check ("opened again: both read", summary.files == 2 && summary.read == 2 && summary.unreadable == 0);
    check ("then analyzed", Loops::LoopDetector::analyze (juce::File (one), index.getEntries().front(), false, formats).detected.present);

    // A length before analysis: kept as only that, so detection still wants it; saved as such
    {
        Loops::LoopLibrary library (kept, false, false);
        library.addRoot (root);
        const auto until = juce::Time::getMillisecondCounter() + 10000;

        while (library.isScanning() && juce::Time::getMillisecondCounter() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

        library.setBars (root, "Pack/one.wav", 1);
        const auto* entry = library.getRoots()[0]->index->find ("Pack/one.wav");
        check ("a length before it's analyzed: its tempo's known, the rest still to come",
               entry != nullptr && entry->detected.tempoSource == Loops::Source::user && entry->detected.userOnly && Loops::LoopDetector::wants (*entry));
        Loops::LoopIndex loaded (root);
        const auto* read = loaded.load (loaded.getIndexFile (kept)) ? loaded.find ("Pack/one.wav") : nullptr;
        check ("and so once saved and read back", read != nullptr && read->detected.userOnly && Loops::LoopDetector::wants (*read));
    }

    base.deleteRecursively();
}

int main()
{
    testReader();
    testNameTempo();
    testLengthFit();
    testNameKey();
    testNameKind();
    testGenres();
    testDescribe();
    testGrouping();
    testDawDatabase();
    testIndex();
    testLibrary();
    testDetection();
    testTriedAgain();

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "All passed" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
