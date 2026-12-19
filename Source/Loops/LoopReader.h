/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   SPDX-License-Identifier: MIT

   This file doesn't depend on JUCE, so unlike the rest of Curve (AGPLv3) it
   is licensed under the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE.
==============================================================================
*/

#pragma once

#include <zlib.h>   // macOS's libz, for the beat grid chunk

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/**
    The Loop Player's library reader: what a WAV or AIFF file says about itself, from its chunk
    headers alone, without decoding any audio. Free of JUCE so tests/loop-library can check it on
    its own.

    - The format: sample rate, channels, bits, length.
    - An `acid` chunk: tempo, beats, meter, root note, and whether it's a one-shot.
    - An Apple Loop `basc` chunk: beats, meter, root note and scale, loop or one-shot.
    - A beat grid (`ResU`) that a DAW's tempo analysis appends after the audio: zlib-compressed
      JSON with a tempo, the beats and the meter. Undocumented, so every field is optional and a
      chunk that doesn't parse is ignored.

    Files are only ever opened for reading. Only the chunk headers are read, and the bodies of the
    few chunks above; the audio is skipped over.
*/
namespace Loops
{
//==============================================================================
/** A small JSON reader, enough for the beat grid chunk: values nested at most 32 deep, numbers
    as doubles, strings without their escapes decoded beyond the simple ones. */
class Json
{
public:
    enum class Type { null, boolean, number, string, array, object };

    static std::optional<Json> parse (const char* text, size_t length)
    {
        Parser p { text, text + length };
        Json result;

        if (! p.value (result, 0))
            return std::nullopt;

        p.skipSpace();
        return p.at == p.end ? std::optional<Json> (std::move (result)) : std::nullopt;
    }

    Type type() const                   { return kind; }
    bool isNumber() const               { return kind == Type::number; }
    bool isArray() const                { return kind == Type::array; }
    bool isObject() const               { return kind == Type::object; }
    double number (double fallback = 0) const { return kind == Type::number ? numberValue : (kind == Type::boolean ? numberValue : fallback); }
    bool flag() const                   { const double n = number(); return n < 0 || n > 0; }  // non-zero, or true
    const std::string& string() const   { return stringValue; }
    const std::vector<Json>& items() const { return arrayItems; }

    /** A member of an object, or null if it hasn't one (or isn't an object). */
    const Json& operator[] (const char* name) const
    {
        static const Json none;

        for (const auto& [key, value] : members)
            if (key == name)
                return value;

        return none;
    }

    bool has (const char* name) const
    {
        for (const auto& m : members)
            if (m.first == name)
                return true;

        return false;
    }

private:
    Type kind = Type::null;
    double numberValue = 0;
    std::string stringValue;
    std::vector<Json> arrayItems;
    std::vector<std::pair<std::string, Json>> members;

    struct Parser
    {
        const char* at;
        const char* end;

        void skipSpace()
        {
            while (at < end && (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r'))
                ++at;
        }

        bool literal (const char* word)
        {
            const size_t n = std::strlen (word);
            if ((size_t) (end - at) < n || std::memcmp (at, word, n) != 0)
                return false;
            at += n;
            return true;
        }

        bool string (std::string& out)
        {
            if (at >= end || *at != '"')
                return false;

            ++at;

            while (at < end && *at != '"')
            {
                if (*at == '\\')
                {
                    if (++at >= end)
                        return false;

                    switch (*at)
                    {
                        case 'n': out += '\n'; break;
                        case 't': out += '\t'; break;
                        case 'u': out += '?'; at += std::min<ptrdiff_t> (4, end - at - 1); break;   // not needed here
                        default:  out += *at; break;
                    }
                }
                else
                {
                    out += *at;
                }

                ++at;
            }

            if (at >= end)
                return false;

            ++at;
            return true;
        }

        bool value (Json& out, int depth)
        {
            if (depth > 32)
                return false;

            skipSpace();

            if (at >= end)
                return false;

            const char c = *at;

            if (c == '{')
            {
                out.kind = Type::object;
                ++at;
                skipSpace();

                if (at < end && *at == '}')
                    return ++at, true;

                for (;;)
                {
                    skipSpace();
                    std::string key;
                    if (! string (key))
                        return false;

                    skipSpace();
                    if (at >= end || *at != ':')
                        return false;
                    ++at;

                    Json member;
                    if (! value (member, depth + 1))
                        return false;

                    out.members.emplace_back (std::move (key), std::move (member));
                    skipSpace();

                    if (at < end && *at == ',') { ++at; continue; }
                    if (at < end && *at == '}') { ++at; return true; }
                    return false;
                }
            }

            if (c == '[')
            {
                out.kind = Type::array;
                ++at;
                skipSpace();

                if (at < end && *at == ']')
                    return ++at, true;

                for (;;)
                {
                    Json item;
                    if (! value (item, depth + 1))
                        return false;

                    out.arrayItems.push_back (std::move (item));
                    skipSpace();

                    if (at < end && *at == ',') { ++at; continue; }
                    if (at < end && *at == ']') { ++at; return true; }
                    return false;
                }
            }

            if (c == '"')
            {
                out.kind = Type::string;
                return string (out.stringValue);
            }

            if (literal ("true"))  { out.kind = Type::boolean; out.numberValue = 1; return true; }
            if (literal ("false")) { out.kind = Type::boolean; out.numberValue = 0; return true; }
            if (literal ("null"))  { out.kind = Type::null; return true; }

            // A number: copied out, as strtod needs a terminated string
            char buffer[64];
            size_t n = 0;

            while (at < end && n < sizeof (buffer) - 1
                   && (std::strchr ("+-.eE", *at) != nullptr || (*at >= '0' && *at <= '9')))
                buffer[n++] = *at++;

            if (n == 0)
                return false;

            buffer[n] = 0;
            char* parsedEnd = nullptr;
            out.numberValue = std::strtod (buffer, &parsedEnd);
            out.kind = Type::number;
            return parsedEnd == buffer + n && std::isfinite (out.numberValue);
        }
    };
};

//==============================================================================
enum class AudioFileType { unknown, wav, aiff };

/** An `acid` chunk: written by loop editors into WAV files. */
struct AcidChunk
{
    bool present = false;
    uint32_t flags = 0;
    int rootNote = -1;              // a MIDI note, when rootSet()
    int beats = 0;
    int meterNumerator = 0, meterDenominator = 0;
    double tempo = 0;

    bool oneShot() const { return (flags & 0x01) != 0; }
    bool rootSet() const { return (flags & 0x02) != 0; }
};

/** An Apple Loop `basc` chunk: mostly in AIFF files, always big-endian. Its tempo is its beats
    over its length. */
struct AppleLoopChunk
{
    enum Scale { scaleUnknown = 0, minor = 1, major = 2, neither = 3, both = 4 };

    bool present = false;
    int beats = 0;
    int rootNote = -1;              // a MIDI note, or -1 if unset
    int scale = scaleUnknown;
    int meterNumerator = 0, meterDenominator = 0;
    int loopType = 0;               // 1: a loop, 2: a one-shot

    bool oneShot() const { return loopType == 2; }
    bool loop() const    { return loopType == 1; }
};

/** A beat grid chunk (`ResU`), as a DAW's tempo analysis leaves it after the audio. */
struct BeatGridChunk
{
    bool present = false;
    double tempo = 0;
    std::vector<double> beats;      // in seconds from the start
    int meterNumerator = 0, meterDenominator = 0;
    int loopMode = -1;              // 1 when the DAW treats it as a loop, 0 when not, -1 unknown
    bool userEdited = false;
    double duration = 0;
};

struct AudioHeader
{
    AudioFileType format = AudioFileType::unknown;
    double sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
    bool isFloat = false;
    bool compressed = false;        // AIFC other than plain PCM or float
    uint64_t frames = 0;

    AcidChunk acid;
    AppleLoopChunk appleLoop;
    BeatGridChunk beatGrid;

    double seconds() const { return sampleRate > 0 ? (double) frames / sampleRate : 0.0; }
};

//==============================================================================
namespace ReaderDetail
{
    inline uint32_t le32 (const uint8_t* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
    inline uint16_t le16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }
    inline uint32_t be32 (const uint8_t* p) { return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3]; }
    inline uint16_t be16 (const uint8_t* p) { return (uint16_t) ((p[0] << 8) | p[1]); }

    inline float leFloat (const uint8_t* p)
    {
        const uint32_t bits = le32 (p);
        float f;
        std::memcpy (&f, &bits, sizeof f);
        return f;
    }

    /** AIFF's 80-bit extended sample rate. */
    inline double extended80 (const uint8_t* p)
    {
        const int exponent = ((p[0] & 0x7f) << 8) | p[1];
        uint64_t mantissa = 0;

        for (int i = 0; i < 8; ++i)
            mantissa = (mantissa << 8) | p[2 + i];

        if (exponent == 0 && mantissa == 0)
            return 0;

        const double value = std::ldexp ((double) mantissa, exponent - 16383 - 63);
        return (p[0] & 0x80) != 0 ? -value : value;
    }

    inline bool plausibleId (const uint8_t* id)
    {
        for (int i = 0; i < 4; ++i)
            if (id[i] < 0x20 || id[i] > 0x7e)
                return false;

        return true;
    }

    struct FileCloser { void operator() (FILE* f) const { if (f != nullptr) std::fclose (f); } };

    inline bool readAt (FILE* f, uint64_t pos, void* dest, size_t n)
    {
        return fseeko (f, (off_t) pos, SEEK_SET) == 0 && std::fread (dest, 1, n, f) == n;
    }

    inline AcidChunk parseAcid (const uint8_t* p, size_t n)
    {
        AcidChunk a;

        if (n < 24)
            return a;

        a.present = true;
        a.flags = le32 (p);
        a.rootNote = (a.flags & 0x02) != 0 && le16 (p + 4) < 128 ? (int) le16 (p + 4) : -1;
        a.beats = (int) std::min<uint32_t> (le32 (p + 12), 100000);
        a.meterDenominator = le16 (p + 16);
        a.meterNumerator = le16 (p + 18);
        const double tempo = leFloat (p + 20);
        a.tempo = std::isfinite (tempo) && tempo > 0 && tempo < 1000 ? tempo : 0;
        return a;
    }

    inline AppleLoopChunk parseAppleLoop (const uint8_t* p, size_t n)
    {
        AppleLoopChunk b;

        if (n < 18)
            return b;

        b.present = true;
        b.beats = (int) std::min<uint32_t> (be32 (p + 4), 100000);
        const int root = be16 (p + 8);
        b.rootNote = root < 128 ? root : -1;
        b.scale = be16 (p + 10);
        b.meterNumerator = be16 (p + 12);
        b.meterDenominator = be16 (p + 14);
        b.loopType = be16 (p + 16);
        return b;
    }

    /** Reads "4/4" into a meter. */
    inline void parseMeter (const std::string& text, int& numerator, int& denominator)
    {
        int a = 0, b = 0;

        if (std::sscanf (text.c_str(), "%d/%d", &a, &b) == 2 && a > 0 && a <= 32 && b > 0 && b <= 64)
        {
            numerator = a;
            denominator = b;
        }
    }

    /** The beat grid from its decompressed JSON: the latest analysis at the top level, or the
        first one (under "initial") if the top level has none. */
    inline BeatGridChunk parseBeatGridJson (const Json& json)
    {
        BeatGridChunk g;

        if (! json.isObject())
            return g;

        const Json& source = json["Tempo"].isArray() || ! json["initial"].isObject() ? json : json["initial"];

        for (const auto& t : source["Tempo"].items())
        {
            const double tempo = t["tempo"].number();

            if (tempo > 0 && tempo < 1000)
            {
                g.tempo = tempo;
                break;
            }
        }

        for (const auto& b : source["beats"].items())
        {
            const double t = b["t"].number (-1);

            if (t >= 0 && std::isfinite (t))
                g.beats.push_back (t);
        }

        for (const auto& s : source["time_signatures"].items())
        {
            parseMeter (s["signature"].string(), g.meterNumerator, g.meterDenominator);

            if (g.meterNumerator > 0)
                break;
        }

        if (source.has ("LoopMode"))
            g.loopMode = source["LoopMode"].flag() ? 1 : 0;

        g.userEdited = source["UserEdited"].flag();
        g.duration = std::max (0.0, source["duration"].number());
        g.present = g.tempo > 0 || ! g.beats.empty();
        return g;
    }

    inline BeatGridChunk parseBeatGrid (const uint8_t* p, size_t n)
    {
        // Small in practice (a few hundred bytes, inflating to a few KB); a chunk that inflates past
        // the cap isn't one we know
        constexpr size_t maxInflated = 1 << 20;
        std::vector<uint8_t> out (16384);

        for (;;)
        {
            uLongf outLength = (uLongf) out.size();
            const int result = uncompress (out.data(), &outLength, p, (uLong) n);

            if (result == Z_OK)
            {
                if (auto json = Json::parse ((const char*) out.data(), outLength))
                    return parseBeatGridJson (*json);

                return {};
            }

            if (result != Z_BUF_ERROR || out.size() >= maxInflated)
                return {};

            out.resize (out.size() * 4);
        }
    }
} // namespace ReaderDetail

//==============================================================================
/** Reads a WAV or AIFF file's header and loop chunks. Returns nothing if it isn't a WAV or AIFF
    file this can read, with the reason in `error` if given. */
inline std::optional<AudioHeader> readAudioHeader (const std::string& path, std::string* error = nullptr)
{
    using namespace ReaderDetail;

    auto fail = [error] (const char* why) -> std::optional<AudioHeader>
    {
        if (error != nullptr)
            *error = why;
        return std::nullopt;
    };

    std::unique_ptr<FILE, FileCloser> file (std::fopen (path.c_str(), "rb"));

    if (file == nullptr)
        return fail ("can't open");

    FILE* f = file.get();

    if (fseeko (f, 0, SEEK_END) != 0)
        return fail ("can't seek");

    const uint64_t fileSize = (uint64_t) ftello (f);
    uint8_t head[12];

    if (fileSize < 12 || ! readAt (f, 0, head, 12))
        return fail ("too short");

    AudioHeader h;
    bool bigEndian = false;

    if (std::memcmp (head, "RIFF", 4) == 0 && std::memcmp (head + 8, "WAVE", 4) == 0)
        h.format = AudioFileType::wav;
    else if (std::memcmp (head, "FORM", 4) == 0 && (std::memcmp (head + 8, "AIFF", 4) == 0 || std::memcmp (head + 8, "AIFC", 4) == 0))
        h.format = AudioFileType::aiff, bigEndian = true;
    else
        return fail ("not WAV or AIFF");

    const bool aifc = std::memcmp (head + 8, "AIFC", 4) == 0;
    bool haveFormat = false;
    uint64_t audioBytes = 0;
    int blockAlign = 0;
    uint64_t pos = 12;

    // The chunk bodies read: all small, so each is read whole up to a cap
    auto readBody = [&] (uint64_t at, uint64_t size, size_t cap)
    {
        std::vector<uint8_t> body ((size_t) std::min<uint64_t> (size, cap));
        if (! body.empty() && ! readAt (f, at, body.data(), body.size()))
            body.clear();
        return body;
    };

    for (int count = 0; count < 4096 && pos + 8 <= fileSize; ++count)
    {
        uint8_t chunk[8];

        if (! readAt (f, pos, chunk, 8))
            break;

        // A chunk of odd size is padded to even, but some writers leave the pad out
        if (! plausibleId (chunk) && (pos & 1) == 0 && pos > 12)
        {
            if (! readAt (f, pos - 1, chunk, 8) || ! plausibleId (chunk))
                break;
            --pos;
        }
        else if (! plausibleId (chunk))
        {
            break;
        }

        const uint64_t declared = bigEndian ? be32 (chunk + 4) : le32 (chunk + 4);
        const uint64_t bodyStart = pos + 8;
        const uint64_t size = std::min<uint64_t> (declared, fileSize - bodyStart);   // a chunk can't run past the end
        const char* id = (const char*) chunk;

        if (! bigEndian && std::memcmp (id, "fmt ", 4) == 0)
        {
            const auto b = readBody (bodyStart, size, 40);

            if (b.size() >= 16)
            {
                int tag = le16 (b.data());

                if (tag == 0xFFFE && b.size() >= 26)   // extensible: the real tag starts the sub-format
                    tag = le16 (b.data() + 24);

                h.channels = le16 (b.data() + 2);
                h.sampleRate = le32 (b.data() + 4);
                blockAlign = le16 (b.data() + 12);
                h.bitsPerSample = le16 (b.data() + 14);
                h.isFloat = tag == 3;
                h.compressed = tag != 1 && tag != 3;
                haveFormat = true;
            }
        }
        else if (bigEndian && std::memcmp (id, "COMM", 4) == 0)
        {
            const auto b = readBody (bodyStart, size, 64);

            if (b.size() >= 18)
            {
                h.channels = be16 (b.data());
                h.frames = be32 (b.data() + 2);
                h.bitsPerSample = be16 (b.data() + 6);
                h.sampleRate = extended80 (b.data() + 8);
                haveFormat = true;

                if (aifc && b.size() >= 22)
                {
                    const char* type = (const char*) b.data() + 18;
                    h.isFloat = std::memcmp (type, "fl32", 4) == 0 || std::memcmp (type, "FL32", 4) == 0
                             || std::memcmp (type, "fl64", 4) == 0 || std::memcmp (type, "FL64", 4) == 0;
                    h.compressed = ! h.isFloat && std::memcmp (type, "NONE", 4) != 0 && std::memcmp (type, "sowt", 4) != 0
                                && std::memcmp (type, "twos", 4) != 0 && std::memcmp (type, "in24", 4) != 0
                                && std::memcmp (type, "in32", 4) != 0;
                }
            }
        }
        else if (std::memcmp (id, "data", 4) == 0 && ! bigEndian)
        {
            // A streaming writer may leave the size at 0 or all ones: then the audio runs to the end
            audioBytes = (declared == 0 || declared == 0xFFFFFFFF) ? fileSize - bodyStart : size;
        }
        else if (std::memcmp (id, "acid", 4) == 0)
        {
            const auto b = readBody (bodyStart, size, 64);
            h.acid = parseAcid (b.data(), b.size());
        }
        else if (std::memcmp (id, "basc", 4) == 0)
        {
            const auto b = readBody (bodyStart, size, 128);
            h.appleLoop = parseAppleLoop (b.data(), b.size());
        }
        else if (std::memcmp (id, "ResU", 4) == 0 && size > 0 && size <= 256 * 1024)
        {
            const auto b = readBody (bodyStart, size, 256 * 1024);

            if (! b.empty())
                h.beatGrid = parseBeatGrid (b.data(), b.size());
        }

        pos = bodyStart + size + (size & 1);
    }

    if (! haveFormat)
        return fail ("no format chunk");

    if (h.format == AudioFileType::wav && blockAlign > 0)
        h.frames = audioBytes / (uint64_t) blockAlign;

    if (h.sampleRate < 1000 || h.sampleRate > 1.0e6 || h.channels <= 0 || h.channels > 64)
        return fail ("implausible format");

    return h;
}
} // namespace Loops
