/*  Harmony Ideas without its window: its data reads, its ideas are sound for any loop, genre and setting,
    loops are found in chords as they'd be heard, chords are read as they're typed, and its player keeps
    time, stays within bounds and makes no clicks.
*/

#include "../../Source/Plugins/HarmonyEngine.h"
#include "../../Source/Plugins/HarmonyLoop.h"
#include "../../Source/Plugins/HarmonyExplain.h"
#include "../../Source/Plugins/HarmonyFingering.h"
#include "../../Source/Plugins/HarmonyMidi.h"
#include "../../Source/Plugins/HarmonyPlayer.h"
#include "../../Source/Plugins/HarmonyText.h"

#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

using namespace Harmony;

static int failures = 0;

static void check (const std::string& what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what.c_str());
    failures += ok ? 0 : 1;
}

static bool isOneOf (const std::string& x, std::initializer_list<const char*> of)    { return std::any_of (of.begin(), of.end(), [&x] (const char* o) { return x == o; }); }

static void checkIs (const std::string& what, const std::string& actual, const std::string& expected)
{
    check (what + ": " + actual + (actual == expected ? "" : ", expected " + expected), actual == expected);
}

static Progression typed (const std::string& text, double bar = 4.0)
{
    std::string error;
    return readChords (text, bar, error);
}

static std::string keyName (const Home& h)    { return spell (h.tonic, h) + " " + nameOf (h.mode); }

//==============================================================================
/** Keys, chords over other basses, ways to other keys, and sections. */
static void testSections (const Data& data)
{
    std::printf ("Keys and sections\n");
    const auto keyOf = [] (const char* chords) { return keyName (LoopFinding::keyOf (typed (chords), true)); };
    checkIs ("a blues in ninths", keyOf ("C9 % F9 G9"), keyOf ("C7 % F7 G7"));
    checkIs ("a thirteenth leads home as a seventh does", keyOf ("G13 % Cmaj9 %"), keyOf ("G7 % Cmaj7 %"));
    check ("which is C major", LoopFinding::keyOf (typed ("G13 % Cmaj9 %"), true) == homeAt (0));

    // A chord over another bass has its root above it
    {
        Voicer voicer;
        int rootless = 0, off = 0;
        for (int q = 0; q < numQualities; ++q) for (int root = 0; root < 12; ++root) for (int bass = 0; bass < 12; ++bass)
        {
            const auto c = Chord { root, q }.over (bass);
            for (const auto& s : voicer.shapesFor (c))
            {
                rootless += bass != root && std::none_of (s.begin(), s.end(), [root] (int n) { return wrap (n) == root; });
                off += std::any_of (s.begin(), s.end(), [&c] (int n) { return ! within (bit (n), c.notes()); });
            }
            off += voicer.shapesFor (c).empty();
        }
        check ("every chord over any bass has its root, and only its own notes", rootless == 0 && off == 0);
    }

    Engine engine (data);
    const auto ask = [&] (const std::string& genre, const char* chords, Section section, const Home* home = nullptr)
    {
        Request r;
        r.loop = Engine::normal (typed (chords), 4.0);
        r.home = home != nullptr ? *home : LoopFinding::keyOf (r.loop, true);
        r.genre = genre;
        for (const auto& g : data.genres) if (g.name == genre) r.richness = g.richness;
        if (genre == "any") r.richness = Engine::richnessOf (r.loop);
        r.section = section;
        r.wanted = { 1, 1, 18 };
        auto all = engine.ideas (r);
        all.erase (std::remove_if (all.begin(), all.end(), [] (const Idea& i) { return i.kind != Kind::go; }), all.end());
        return all;
    };

    // Harmonic minor is a minor key
    const Home a { 9, Mode::harmonicMinor };
    int asMajor = 0;
    for (const auto& i : ask ("any", "Am Dm E7 Am", Section::any, &a)) asMajor += i.family == "climb" && i.prog[0].root == 11;
    check ("harmonic minor counts as minor", a.isMinor() && a.relative() == 0 && asMajor == 0);

    const char* const loops[] { "C Am F G", "Am F C G", "Dm7 G7 Cmaj7 A7", "C7 F7 C7 G7", "Em % C D", "G F C G" };
    int few = 0, wrong = 0, twoFives = 0, jazzWithout = 0, keys = 0, straight = 0, lifts = 0, lists = 0;
    for (const auto& genre : data.genres) for (const auto* chords : loops)
    {
        const auto home = LoopFinding::keyOf (typed (chords), true);
        for (auto section : { Section::any, Section::preChorus, Section::chorus, Section::bridge, Section::ending })
        {
            const auto ideas = ask (genre.name, chords, section);
            ++lists;
            if (ideas.size() < 6) { ++few; std::printf ("       %s, %s, section %d: %d\n", genre.name.c_str(), chords, (int) section, (int) ideas.size()); }
            for (const auto& i : ideas)
            {
                if (section == Section::ending)    wrong += i.prog.back().root != home.tonic;
                if (section == Section::preChorus) wrong += i.prog.back().root == home.tonic || i.home.tonic == wrap (home.tonic + 1);
                if (section == Section::bridge)    wrong += i.prog.front().root == home.tonic && i.prog.front().root == typed (chords)[0].root;
                wrong += i.goesStraight && ! i.lead.empty();
                lifts += startsWith (i.family, "lift");
                if (! startsWith (i.family, "key") && ! startsWith (i.family, "half:key")) continue;
                ++keys;
                straight += i.goesStraight;
                if (isOneOf (genre.name, { "pop", "rock", "metal", "house", "classical", "film score" })) twoFives += i.lead.size() == 2;
                if (genre.name == "jazz") jazzWithout += i.lead.size() != 2;
            }
        }
    }
    std::printf ("       %d lists, %d changes of key, %d straight there, %d lifts\n", lists, keys, straight, lifts);
    check ("six or more for every section", few == 0);
    check ("each does what its section should", wrong == 0);
    check ("no two-fives where they'd sound like jazz, and always in jazz", twoFives == 0 && jazzWithout == 0 && straight > 0 && lifts > 0);
}

static void testIdeas (const Data& data)
{
    std::printf ("Ideas\n");
    check ("28 genres and their moves", data.genres.size() == 28 && data.moves.size() > 40);

    Engine engine (data);
    std::mt19937 random (1);
    const auto pick = [&random] (int n) { return (int) (random() % (unsigned) n); };

    // Loops people play, and ones nobody would
    const std::vector<std::string> usual { "Am F C G", "C G Am F", "Dm7 G7 Cmaj7 A7", "A7 D7 A7 E7", "Em", "Em D", "C C7 F Fm", "Bbm Gb Db Ab", "Cm7 F7 | Bbmaj7 Ebmaj7", "Am Am/G F E7" };
    int requests = 0, none = 0, wrong = 0, few = 0, oneSided = 0, changedEarly = 0;
    for (int i = 0; i < 280; ++i)
    {
        Request r;
        r.beatsPerBar = i % 5 == 0 ? 3 : i % 11 == 0 ? 7 : i % 13 == 0 ? 5 : 4;
        Progression loop;
        const bool isUsual = i % 2 == 0;
        if (isUsual) loop = typed (usual[(size_t) (i / 2) % usual.size()], r.beatsPerBar);
        else for (int n = 1 + pick (12); n > 0; --n) loop.push_back ({ pick (12), pick (numQualities), (double) (1 + pick (8)), pick (4) == 0 ? pick (12) : -1 });
        r.loop = Engine::normal (loop, r.beatsPerBar);
        r.home = isUsual ? LoopFinding::keyOf (loop, true) : Home { pick (12), (Mode) pick (8) };
        const auto& genre = data.genres[(size_t) i % data.genres.size()];
        r.genre = genre.name;
        r.richness = genre.richness;
        r.near = (Near) (i % 3);
        r.wanted = { 6, 10, 18 };
        const auto ideas = engine.ideas (r);
        ++requests;
        const auto turning = std::count_if (ideas.begin(), ideas.end(), [] (const Idea& x) { return x.from == Idea::From::middle; }), going = std::count_if (ideas.begin(), ideas.end(), [] (const Idea& x) { return x.kind == Kind::go; });
        if (isUsual) { few += going < 10; oneSided += turning < 3 || going - turning < 6; }
        for (const auto& x : ideas)
            if (x.from == Idea::From::middle && x.lead.empty()) for (size_t c = 0; c < x.prog.size() && beatsIn ({ x.prog.begin(), x.prog.begin() + (int) c }) < 0.5 * beatsIn (r.loop) - 0.01 && std::abs (beatsIn (r.loop) - 4 * r.beatsPerBar) < 0.01; ++c) changedEarly += c >= r.loop.size() || x.prog[c].root != r.loop[c].root;
        for (auto kind : { Kind::color, Kind::swap, Kind::go })
            if (isUsual && std::none_of (ideas.begin(), ideas.end(), [kind] (const Idea& x) { return x.kind == kind; })) ++none;
        for (const auto& x : ideas)
        {
            bool ok = ! x.title.empty() && ! x.why.empty() && ! x.prog.empty() && x.shapes.size() == x.prog.size() && std::isfinite (x.score);
            for (const auto& c : x.prog) ok = ok && c.beats >= 0.5 && ! (std::fmod (c.beats, 0.5) > 0.0) && ! nameOf (c, x.home).empty();
            for (const auto& s : x.shapes) ok = ok && s[0] > 40 && s[0] < s[1] && s[1] < s[2] && s[2] < s[3] && s[3] < 90;
            wrong += ok ? 0 : 1;
            if (! ok) { std::printf ("       %s, %s %s: %s, %s | %s |", genre.name.c_str(), isUsual ? "usual" : "odd", keyName (r.home).c_str(), writeChords (r.loop, r.home, r.beatsPerBar).c_str(), x.title.c_str(), x.why.c_str()); for (size_t k = 0; k < x.prog.size(); ++k) std::printf (" %s(%g) %d %d %d %d", nameOf (x.prog[k], x.home).c_str(), x.prog[k].beats, x.shapes[k][0], x.shapes[k][1], x.shapes[k][2], x.shapes[k][3]); std::puts (""); }
        }
    }
    check (std::to_string (requests) + " loops: every idea complete and playable", wrong == 0);
    check ("something of each kind for every usual loop", none == 0);
    check ("ten new sections or more for each: " + std::to_string (few) + " have fewer", few == 0);
    check ("both from the middle and from the end: " + std::to_string (oneSided) + " don't", oneSided == 0);
    check ("those from the middle keep the first half", changedEarly == 0);

    // Songs that go on with their own chords, from another start, or late
    for (const auto& c : { std::array<const char*, 3> { "G | D | Am7 | C D", "Em | D | Am7 | C D", "any" }, { "G | D | Am7 | C D", "Em | D | Am7 | C D", "rock" }, { "Em % % % | % % % % | C | %", "Em | % | A | C | Bm | %", "any" }, { "A | A/G# | Bm | Esus4 E", "F#m | C#m | D | E", "any" }, { "A | A/G# | Bm | Esus4 E", "F#m | C#m | D | E", "pop" }, { "A | A/G# | Bm | Esus4 E", "F#m | C#m | D | E", "rock" }, { "C G Am F", "F C G Am", "pop" }, { "C G Am F", "F G Am C", "pop" } })
    {
        Request q;
        const auto loop = typed (c[0]), next = typed (c[1]);
        q.loop = loop;
        q.home = LoopFinding::keyOf (loop, true);
        q.genre = c[2];
        q.richness = q.genre == "any" ? Engine::richnessOf (loop) : 0.0;
        q.wanted = { 6, 10, 18 };
        int place = 0;
        for (const auto& x : engine.ideas (q))
            if (x.kind == Kind::go && x.lead.empty() && x.prog.size() == next.size() && std::equal (next.begin(), next.end(), x.prog.begin(), [] (const Chord& a, const Chord& b) { return a.root == b.root && a.family() == b.family() && std::abs (a.beats - b.beats) < 0.01; })) place = x.order;
        std::printf ("       %s, %s: %s is number %d\n", c[0], c[2], c[1], place);
        if (loop[0].root == 7) check ("the same way round from the relative minor, among the first few", place > 0 && place <= 6);
        if (loop[0].root == 9) check ("the plainest pre-chorus, in the first half of the list", place > 0 && place <= 8);
        if (loop[0].root == 4) check ("one from outside, and the next a bar late", place > 0);
    }

    // Always the same answer
    Request r;
    r.loop = typed ("Am F C G");
    r.home = homeAt (9, true);
    const auto once = engine.ideas (r), again = Engine (data).ideas (r);
    bool same = once.size() == again.size() && ! once.empty();
    for (size_t i = 0; same && i < once.size(); ++i) same = once[i].title == again[i].title && once[i].prog == again[i].prog && once[i].shapes == again[i].shapes;
    check ("the same ideas each time", same);

    engine.shouldStop = [] { return true; };
    check ("gives up when it's told to", engine.ideas (r).empty());
    r.loop.clear();
    engine.shouldStop = nullptr;
    check ("none for no loop", engine.ideas (r).empty());

    Data bad;
    check ("data that isn't its own is refused", ! bad.read ("") && ! bad.read ("move\tx\ty\tGo\t\t\t0,nonsense,4\twhy\ngenre\tany\t\t1\t0\n"));
}

//==============================================================================
/** A loop as the detector would hear it: chords a little early or late, now and then a wrong one. */
static std::vector<Heard> play (const Progression& loop, double bpm, double seconds, double wrongShare, unsigned seed, double from = 0.0)
{
    std::mt19937 random (seed);
    std::uniform_real_distribution<double> chance (0.0, 1.0);
    std::vector<Heard> heard;
    double t = from;
    for (size_t i = 0; t < from + seconds; ++i)
    {
        const auto& c = loop[i % loop.size()];
        const double end = t + c.beats * 60.0 / bpm, late = heard.empty() ? 0.0 : (chance (random) - .5) * .12;
        Heard h { t + late, end, c.root, c.quality };
        if (chance (random) < wrongShare) h.root = wrap (h.root + 3 + (int) (random() % 6));
        if (! heard.empty()) heard.back().end = h.start;
        heard.push_back (h);
        t = end;
    }
    return heard;
}

static void testLoops()
{
    std::printf ("Loops\n");
    struct Case { const char* chords; double bpm; const char* key; };
    for (const auto& c : { Case { "Am F C G", 97, "A minor" }, { "Dm7 G7 C A7", 120, "C major" }, { "C A7 D7 G7", 132, "C major" }, { "D % C G", 110, "D Mixolydian" }, { "A7 D7 A7 E7", 100, "A blues" },
                           { "Em F", 90, "E Phrygian" }, { "Dm7 G7", 104, "D Dorian" }, { "Dm | G C |", 88, "C major" }, { "Bbm Gb Db Ab", 124, "Bb minor" }, { "G | D | Am7 | C D", 90, "G major" }, { "Em % | C % |", 100, "E minor" } })
    {
        const auto loop = typed (c.chords);
        const auto heard = play (loop, c.bpm, 60.0, 0.0, 1);
        const auto found = findLoop (heard, 4.0);
        bool same = found.chords.size() == loop.size();
        if (same)
        {
            same = false;
            for (size_t turn = 0; turn < loop.size(); ++turn)
            {
                bool all = true;
                for (size_t i = 0; i < loop.size(); ++i) all = all && found.chords[(i + turn) % loop.size()] == loop[i];
                same = same || all;
            }
        }
        check (std::string (c.chords) + ": its chords and their lengths", same);
        checkIs ("    its key", keyName (found.home), c.key);
        check ("    its tempo", std::abs (found.bpm - c.bpm) < 1.0);
    }

    // As it goes along
    const auto loop = typed ("Am F C G");
    const auto settledAt = [&] (double wrongShare)
    {
        LoopSettler settler;
        const auto all = play (loop, 100.0, 90.0, wrongShare, 5);
        for (double now = 0.25; now < 90.0; now += .25)
        {
            std::vector<Heard> soFar;
            for (auto h : all) if (h.start < now) { h.end = std::min (h.end, now); soFar.push_back (h); }
            if (settler.update (soFar, now, 4.0) && settler.loop.chords.size() == 4) return now;
        }
        return 999.0;
    };
    const double clean = settledAt (0.0), messy = settledAt (.1);
    check ("settles within two and a half times round: " + std::to_string (clean) + " s", clean > 9.6 && clean < 24.0);
    check ("and with one chord in ten wrong, within 60 s: " + std::to_string (messy) + " s", messy < 60.0);

    // The verse, then a chorus it should move on to
    auto song = play (loop, 100.0, 38.0, 0.0, 1);
    const auto chorus = play (typed ("F G Em Am"), 100.0, 60.0, 0.0, 2, song.back().end);
    song.insert (song.end(), chorus.begin(), chorus.end());
    LoopSettler settler;
    settler.update (song, song.back().end, 4.0);
    std::printf ("       %s, match %.2f\n", writeChords (settler.loop.chords, settler.loop.home, 4.0).c_str(), settler.loop.match);
    check ("goes by the section that's playing now", settler.loop.chords.size() == 4 && std::any_of (settler.loop.chords.begin(), settler.loop.chords.end(), [] (const Chord& c) { return c.root == 4; }));

    check ("nothing from nothing", ! findLoop ({}, 4.0).isValid() && ! lastOf ({}, 4, 4.0).isValid());
    check ("nothing from silence", ! findLoop ({ { 0, 60, -1, triad } }, 4.0).isValid());
    const auto last = lastOf (play (typed ("Am F C G Dm E"), 100.0, 14.0, 0.0, 1), 4, 4.0);
    checkIs ("the last few chords", writeChords (last.chords, last.home, 4.0), "C G Dm E");
    check ("one chord held", lastOf ({ { 0, 200, 9, minorTriad } }, 4, 4.0).chords.size() == 1);
}

//==============================================================================
/** The last few chords, when it's stopped before there's a loop. */
static void testLast()
{
    std::printf ("The last few chords\n");
    const auto cut = lastOf ({ { 0.0, 2.4, 0, triad }, { 2.4, 4.0, 5, major7 } }, 4, 4.0);
    check ("one that's cut off is as long as the other", cut.chords.size() == 2 && ! (cut.chords[0].beats < 4.0) && ! (cut.chords[1].beats < 4.0) && std::abs (cut.bpm - 100.0) < .1);
    const auto fast = lastOf ({ { 0.0, 1.0, 9, minorTriad }, { 1.0, 2.0, 5, triad }, { 2.0, 2.6, 0, triad } }, 4, 4.0);
    check ("two to a bar if they're quick", fast.chords.size() == 3 && std::abs (fast.chords[2].beats - 2.0) < .01 && std::abs (fast.bpm - 120.0) < .1);
    const auto slow = lastOf ({ { 0.0, 30.0, 9, minorTriad }, { 30.0, 33.0, 5, triad } }, 4, 4.0);
    check ("within a tempo people play, however long", slow.bpm >= 40.0 && slow.bpm <= 240.0);
}

static void testText()
{
    std::printf ("Typed chords\n");
    const Home a = homeAt (9, true);
    const auto roundTrip = [&] (const char* text, const char* expected, const Home& home = homeAt (0), double bar = 4.0) { checkIs (text, writeChords (typed (text, bar), home, bar), expected); };
    roundTrip ("Am F C G", "Am F C G", a);
    roundTrip ("am, f, c, g", "Am F C G", a);
    roundTrip ("| Am F | C G/B |", "Am F | C G/B", a);
    roundTrip ("Am % F", "Am % F", a);
    roundTrip ("Am % F G | C", "Am F G | C", a);
    roundTrip ("Am % % F | C", "Am % % F | C", a);
    roundTrip ("Am | F C G", "Am | F C G", a);
    roundTrip ("Am F |", "Am F |", a);
    roundTrip ("Am F G | C", "Am F G | C", a, 3.0);
    roundTrip ("Cmaj7 Dmin7 G13 C6/9", "Cmaj7 Dm7 G13 C6/9");
    roundTrip ("Bm7b5 E7#5#9 Am9 D/F#", "Bm7b5 E7#5#9 Am9 D/F#");
    roundTrip ("Csus C2 Faug Gdim", "Csus4 Csus2 Faug Gdim");

    // Every chord it can name, it can read back
    bool all = true;
    for (int root = 0; root < 12; ++root) for (int q = 0; q < numQualities; ++q) for (int tonic = 0; tonic < 12; ++tonic)
    {
        Chord read, chord { root, q };
        const bool ok = readChord (nameOf (chord, homeAt (tonic)), read);
        all = all && ok && read.root == root && infoFor (read.quality).suffix == std::string (infoFor (q).suffix);
    }
    check ("reads every name it writes", all);

    for (const char* bad : { "", "   ", "H", "Am Fzz", "C/H", "C D E F G |", "|||" })
    {
        std::string error;
        check (std::string ("refuses \"") + bad + "\"", readChords (bad, 4.0, error).empty() && ! error.empty());
    }
    std::string tooLong, error;
    for (int i = 0; i < 100; ++i) tooLong += "C G ";
    check ("refuses a hundred bars", readChords (tooLong, 4.0, error).empty() && ! error.empty());
}

//==============================================================================
static void testPlayer()
{
    std::printf ("Player\n");
    const double rate = 48000.0;
    Voicer voicer;
    const auto part = [&voicer] (const Progression& p) { Score::Part out { p, {} }; double cost = 0.0; voicer.voice (p, 0, out.shapes, cost); return out; };
    const auto score = Score::make ({ part (typed ("Am F C G")), part (typed ("Am9 Fmaj9 C6/9 G13")) }, { 0, 1.5, 2.5 }, Groove::forGenre ("pop"), 4.0, 120.0);
    check ("eight bars, eight chords", score.beats > 31.9 && score.beats < 32.1 && score.spans.size() == 8);
    check ("in order", std::is_sorted (score.notes.begin(), score.notes.end(), [] (const auto& x, const auto& y) { return x.at < y.at; }));
    check ("bass low, chords above it", std::all_of (score.spans.begin(), score.spans.end(), [] (const auto& s) { return s.bass >= 33 && s.bass < 50 && s.bass < s.shape[0] && wrap (s.bass - s.chord.low()) == 0; }));

    Player player;
    player.setHeard (false, true);        // drums are all clicks, so they're tried on their own below
    player.prepare (rate);
    const int block = 512;
    std::vector<float> left, right;
    const auto run = [&] (double seconds)
    {
        const auto blocks = (int) (seconds * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            left.resize (left.size() + block);
            right.resize (right.size() + block);
            player.add (left.data() + left.size() - block, right.data() + right.size() - block, block, 1.0f, 1.0f);
        }
    };
    const auto peakOf = [] (const std::vector<float>& x, size_t from = 0) { float p = 0; for (size_t i = from; i < x.size(); ++i) p = std::max (p, std::abs (x[i])); return p; };
    // The largest change in slope: a click stands far above what notes do
    const auto roughest = [] (const std::vector<float>& x) { float p = 0; for (size_t i = 2; i < x.size(); ++i) p = std::max (p, std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return p; };

    run (1.0);
    check ("silent until it's given something", ! (peakOf (left) > 0.0f));
    left.clear(); right.clear();
    player.play (&score);
    run (20.0);         // round once, and on
    const double beat = player.getBeat(), expected = std::fmod ((double) left.size() / rate * 2.0, 32.0);
    check ("keeps time as it comes round", std::abs (beat - expected) < .001);
    const float peak = std::max (peakOf (left), peakOf (right)), usual = roughest (left);
    std::printf ("       peak %.3f, roughest %.4f\n", (double) peak, (double) usual);
    check ("loud enough, and well within full scale", peak > .2f && peak < .85f);
    check ("every sample a number", std::all_of (left.begin(), left.end(), [] (float x) { return std::isfinite (x); }));

    const auto before = left.size();
    const auto other = Score::make ({ part (typed ("F G Em Am")) }, { 0, 1, 2, 3 }, Groove::forGenre ("pop"), 4.0, 90.0);
    player.play (&other);
    run (2.0);
    player.play (nullptr);
    run (4.0);
    check ("no click as it's changed or stopped", roughest (left) < 1.4f * usual);
    check ("silent soon after it's stopped", peakOf (left, before + (size_t) (4.0 * rate)) < .0005f && ! player.isSounding());

    // Played once, it ends without a gap: what's sounding fades from where it was, sample by sample
    {
        auto once = Score::make ({ part (typed ("Am")) }, { 0, 1, 2, 3 }, Groove::forGenre ("pop"), 4.0, 120.0);
        once.isOnce = true;
        Player p;
        p.setHeard (false, true);
        p.prepare (rate);
        p.play (&once);
        std::vector<float> l ((size_t) (3.0 * rate)), r (l.size());
        p.add (l.data(), r.data(), (int) l.size(), 1.0f, 1.0f);
        const auto end = (size_t) (2.0 * rate);
        int silent = 0;
        for (size_t i = end - 4; i < end + 4; ++i) silent += std::equal_to<float>() (l[i], 0.0f) && std::equal_to<float>() (r[i], 0.0f);
        check ("no sample missing as it ends", ! p.isPlaying() && silent == 0);
    }

    // Any tempo and rate, the fullest rhythm
    bool finite = true;
    float loudest = 0.0f;
    for (double r : { 8000.0, 44100.0, 192000.0 }) for (double bpm : { 40.0, 240.0 })
    {
        const auto fast = Score::make ({ part (typed ("Bm11 Bb13 Am9 Ab9#11")) }, { 0, 0.75, 1.5, 2.25, 3, 3.5 }, Groove::forGenre ("pop"), 4.0, bpm);
        Player p;
        p.prepare (r);
        p.play (&fast);
        std::vector<float> l (r > 1.0e5 ? 400000 : 200000), rr (l.size());
        p.add (l.data(), rr.data(), (int) l.size(), 1.0f, 1.0f);
        for (float x : l) finite = finite && std::isfinite (x);
        loudest = std::max (loudest, peakOf (l));
    }
    std::printf ("       loudest %.3f\n", (double) loudest);
    check ("at any rate and tempo", finite && loudest < 1.0f);
}

/** Each way of playing, in three, 6/8 and four. */
static void testPlaying (const Data& data)
{
    std::printf ("Ways of playing\n");
    Voicer voicer;
    const auto part = [&voicer] (Progression p) { Score::Part out { p, {} }; double cost = 0.0; voicer.voice (p, 0, out.shapes, cost); return out; };
    bool inside = true, everyChord = true, sounds = true, apart = true, own = true;
    float loudest = 0.0f;
    for (const auto& genre : data.genres)
    {
        const auto& groove = Groove::forGenre (genre.name);
        for (const auto& [bar, sixEight] : { std::pair (3.0, false), std::pair (3.0, true), std::pair (4.0, false), std::pair (5.0, false) })
        {
            const auto p = part ({ { 9, minorTriad, bar }, { 5, major7, bar - 1.0 }, { 0, triad, 1.0 }, { 7, nineSus, bar } });
            for (auto playing : { Playing::genre, Playing::rhythm, Playing::held, Playing::arpeggio, Playing::offbeat })
            {
                const auto score = Score::make ({ p }, genre.rhythm, groove, bar, 120.0, playing, sixEight);
                for (const auto& h : score.hits) inside = inside && h.at >= 0.0 && h.at < score.beats;
                for (const auto& n : score.notes)
                {
                    inside = inside && n.at >= 0.0 && n.at < score.beats && n.beats > 0.0;
                    own = own && (n.isBass || playing == Playing::genre || n.isHeld == (playing == Playing::held));
                }
                for (const auto& s : score.spans)
                    everyChord = everyChord && std::any_of (score.notes.begin(), score.notes.end(), [&s] (const auto& n) { return ! n.isBass && n.at >= s.from - .01 && n.at < s.to; });
                if (genre.name != "pop" && genre.name != "film score") continue;       // the sound's the same for all
                Player player;
                player.prepare (44100.0);
                player.play (&score);
                std::vector<float> l (44100 * 3), r (l.size());
                player.add (l.data(), r.data(), (int) l.size(), 1.0f, 1.0f);
                float peak = 0.0f;
                for (float x : l) { sounds = sounds && std::isfinite (x); peak = std::max (peak, std::abs (x)); }
                sounds = sounds && peak > .02f;
                loudest = std::max (loudest, peak);
            }
        }
        const auto threes = groove.inThree (false), sixes = groove.inThree (true);
        apart = apart && threes.drums.empty() == groove.drums.empty() && (std::string (threes.bass) != sixes.bass || threes.rhythm != sixes.rhythm || genre.name == "film score");
        for (const auto* g : { &threes, &sixes }) for (const auto& l : g->drums) if (const auto n = std::string (l.hits).size(); n != 9 && n != 12 && n != 24) apart = false;
    }
    std::printf ("       loudest %.3f\n", (double) loudest);
    check ("within the score, and every chord heard", inside && everyChord);
    check ("held on the strings, the rest on the piano", own);
    check ("3/4 isn't 6/8, and both are whole bars", apart);
    check ("each sounds, and none too loud", sounds && loudest < 1.0f);

    // Held notes come and go without clicks
    const auto held = Score::make ({ part (typed ("Am F C G")) }, { 0 }, Groove::forGenre ("classical"), 4.0, 120.0, Playing::held);
    Player player;
    player.setHeard (false, false);
    player.prepare (48000.0);
    player.play (&held);
    std::vector<float> l (48000 * 9), r (l.size());
    player.add (l.data(), r.data(), 48000 * 5, 1.0f, 1.0f);
    player.play (nullptr);
    player.add (l.data() + 48000 * 5, r.data() + 48000 * 5, 48000 * 4, 1.0f, 1.0f);
    float rough = 0.0f, left = 0.0f;
    for (size_t i = 2; i < l.size(); ++i) rough = std::max (rough, std::abs (l[i] - 2 * l[i - 1] + l[i - 2]));
    for (size_t i = l.size() - 4800; i < l.size(); ++i) left = std::max (left, std::abs (l[i]));
    std::printf ("       roughest %.5f, left at the end %.5f\n", (double) rough, (double) left);
    check ("no click as they change or stop, and silent after", rough < .005f && left < .001f);
}

/** Every genre's drums and bass, in every meter. */
static void testGrooves (const Data& data)
{
    std::printf ("Grooves\n");
    Voicer voicer;
    const auto part = [&voicer] (Progression p) { Score::Part out { p, {} }; double cost = 0.0; voicer.voice (p, 0, out.shapes, cost); return out; };
    bool known = true, whole = true, ordered = true, inside = true, inRange = true, everyChord = true, sounds = true;
    float loudest = 0.0f;
    for (const auto& genre : data.genres)
    {
        const auto& groove = Groove::forGenre (genre.name);
        known = known && (genre.name == "any" || &groove != &Groove::forGenre ("any"));
        for (const auto& l : groove.drums) if (const auto n = std::string (l.hits).size(); n != 12 && n != 16 && n != 24 && n != 32) whole = false;
        if (const auto n = std::string (groove.bass).size(); n != 12 && n != 16 && n != 32) whole = false;

        for (double bar : { 3.0, 4.0, 5.0, 7.0 })
        {
            Progression p;
            for (int root : { 9, 5, 0, 7, 11 }) p.push_back ({ root, root == 11 ? (int) halfDiminished7 : root == 9 ? (int) minorTriad : (int) triad, root == 0 ? 1.0 : root == 7 ? bar - 1.0 : bar });
            p.push_back (Chord { 2, minorTriad, bar }.over (5));
            const auto score = Score::make ({ part (p) }, genre.rhythm, groove, bar, 120.0);
            ordered = ordered && std::is_sorted (score.notes.begin(), score.notes.end(), [] (const auto& x, const auto& y) { return x.at < y.at; })
                              && std::is_sorted (score.hits.begin(), score.hits.end(), [] (const auto& x, const auto& y) { return x.at < y.at; });
            for (const auto& h : score.hits) inside = inside && h.at >= 0.0 && h.at < score.beats;
            for (const auto& n : score.notes) { inside = inside && n.at >= 0.0 && n.at < score.beats && n.beats > 0.0; if (n.isBass) inRange = inRange && n.note >= 28 && n.note <= 54; }
            for (const auto& s : score.spans)
                everyChord = everyChord && std::any_of (score.notes.begin(), score.notes.end(), [&s] (const auto& n) { return n.isBass && n.at >= s.from && n.at < s.to; });

            Player player;
            player.prepare (44100.0);
            const auto energyWith = [&] (bool drums, bool bass)
            {
                player.setHeard (drums, bass);
                player.reset();
                player.play (&score);
                std::vector<float> l (44100 * 4), rr (l.size());
                player.add (l.data(), rr.data(), (int) l.size(), 1.0f, 1.0f);
                double sum = 0.0;
                for (float x : l) { loudest = std::max (loudest, std::abs (x)); sum += (double) x * x; sounds = sounds && std::isfinite (x); }
                return sum;
            };
            const double keys = energyWith (false, false), withBass = energyWith (false, true), all = energyWith (true, true);
            sounds = sounds && withBass > 1.02 * keys && (groove.drums.empty() ? all >= withBass * .999 : all > 1.02 * withBass);
        }
    }
    std::printf ("       loudest %.3f\n", (double) loudest);
    check ("every genre has its own", known);
    check ("patterns are whole bars", whole);
    check ("in order, and within the score", ordered && inside);
    check ("the bass stays low, and every chord has it", inRange && everyChord);
    check ("drums and bass can each be heard, and switched off", sounds && loudest < 1.0f);
}

/** Loops as they are on the way to being put in by hand: any length, whole bars or not. */
static void testUnfinished (const Data& data)
{
    std::printf ("Unfinished loops\n");
    Engine engine (data);
    bool whole = true;
    for (const auto& beats : std::vector<std::vector<double>> { { 1 }, { 4 }, { 4, 3 }, { 5 }, { 2, 2, 1 }, { 4, 4, 4, 1 }, { 8, 7 }, { 4, 4, 4, 4, 4 } })
        for (double bar : { 3.0, 4.0, 7.0 })
        {
            Request r;
            for (size_t i = 0; i < beats.size(); ++i) r.loop.push_back ({ (int) (i * 5 + 9) % 12, i % 2 == 0 ? (int) minorTriad : (int) triad, beats[i] });
            r.home = LoopFinding::keyOf (r.loop, true);
            r.loop = Engine::normal (r.loop, bar);
            r.beatsPerBar = bar;
            r.wanted = { 6, 10, 18 };
            for (const auto& idea : engine.ideas (r))
                whole = whole && ! idea.prog.empty() && idea.shapes.size() == idea.prog.size() && std::all_of (idea.prog.begin(), idea.prog.end(), [] (const Chord& c) { return c.beats > 0.0; });
        }
    check ("their ideas are all there", whole);
}

/** What's said about ideas is true of their chords. */
static void testTheory (const Data& data)
{
    std::printf ("Theory\n");
    const auto g = homeAt (7);
    const auto numerals = [] (const char* chords, const Home& home) { std::string out; for (const auto& e : Explainer::explain (typed (chords), home)) out += (out.empty() ? "" : " ") + e.numeral; return out; };
    check ("numerals", numerals ("G D Am7 C", g) == "I V ii7 IV" && numerals ("Am F C G", homeAt (9, true)) == "i ♭VI ♭III ♭VII");
    check ("a five of something else", numerals ("G E7 Am D", g) == "I V7/ii ii V");
    check ("a tritone substitute", numerals ("G Eb7 D7 G", g).find ("sub V7/V") != std::string::npos);
    check ("a minor four", Explainer::explain (typed ("G Cm G D"), g)[1].device == Explained::Device::minorFour);
    check ("in minor, a seventh on the four that falls a fifth is a five", Explainer::explain (typed ("Am D7 G E7"), homeAt (9, true))[1].numeral == "V7/♭VII");

    Engine engine (data);
    int ideas = 0, without = 0;
    bool filled = true, isTrue = true;
    for (const char* loop : { "G D | Am7 | C D | G", "Am F C G", "Em % C %", "Cmaj7 Am7 Dm7 G7", "E7 A7 E7 B7", "A | A/G# | Bm | Esus4 E", "C D C D" })
        for (const char* genre : { "any", "jazz", "film score" })
        {
            Request r;
            r.loop = Engine::normal (typed (loop), 4.0);
            r.home = LoopFinding::keyOf (r.loop, true);
            r.genre = genre;
            r.wanted = { 6, 10, 18 };
            for (const auto& idea : engine.ideas (r))
            {
                ++ideas;
                const auto each = Explainer::explain (idea.prog, idea.home);
                filled = filled && each.size() == idea.prog.size() && std::all_of (each.begin(), each.end(), [] (const auto& e) { return ! e.numeral.empty() && e.role.size() > 5 && e.role.back() == '.'; });
                const auto lessons = Explainer::lessons (idea, r.home);
                without += lessons.empty();
                for (const auto& l : lessons)
                {
                    filled = filled && ! l.text.empty() && ! l.deeper.empty() && l.text.back() == '.' && l.deeper.back() == '.' && l.text.find ("  ") == std::string::npos;
                    if (l.heading == "Other chords of the key" || l.heading == "Staying in the key")
                        for (const auto& c : idea.prog) isTrue = isTrue && within (c.over (-1).notes(), idea.home.scale());
                }
            }
        }
    std::printf ("       %d ideas, %d with nothing to say\n", ideas, without);
    check ("every chord and idea has its explanation", filled && ideas > 200 && without * 20 < ideas);
    check ("what's said to be in the key is", isTrue);
}

static std::string written (const GuitarShape& s)
{
    std::string text;
    for (int f : s.frets) text += f < 0 ? "x" : f < 10 ? std::to_string (f) : "(" + std::to_string (f) + ")";
    return text;
}

static void testGuitar()
{
    std::printf ("Guitar\n");
    GuitarShapes shapes;
    for (const auto& [name, expected] : { std::pair ("C", "x32010"), { "Am", "x02210" }, { "F", "133211" }, { "G7", "320001" }, { "Bm", "x24432" }, { "E5", "022xxx" } })
        checkIs (name, written (shapes.shapesFor (typed (name))[0]), expected);

    int wrong = 0;
    for (int q = 0; q < numQualities; ++q) for (int root = 0; root < 12; ++root) for (int bass = 0; bass < 12; ++bass)
    {
        const Chord c { root, q, 4.0, bass == root ? -1 : bass };
        const auto s = shapes.shapesFor ({ c })[0];
        int note = 0, highest = 0, lowest = 0, fingers = 0;
        bool good = s.isValid();
        for (size_t i = 0; i < 6; ++i)
        {
            const int f = s.frets[i];
            good = good && (f > 0) == (s.fingers[i] > 0) && s.fingers[i] < 5;
            if (f < 0) continue;
            const int n = GuitarShape::open[i] + f;
            good = good && n > note && (bit (n) & c.notes()) != 0;
            note = n;
            highest = std::max (highest, f);
            if (f > 0) lowest = lowest == 0 ? f : std::min (lowest, f);
            // A finger's on one string, but for a barre
            if (f > 0 && ! (s.barreFrom >= 0 && s.fingers[i] == 1)) { good = good && (fingers >> s.fingers[i] & 1) == 0; fingers |= 1 << s.fingers[i]; }
        }
        wrong += ! good || highest - lowest > 3;
    }
    check ("every chord over every bass can be held, and is made of its notes", wrong == 0);

    // The same chord further up the neck, if that's where the hand is
    const auto line = shapes.shapesFor (typed ("Am F C G Dm7 G7 Cmaj9 F#m7b5"));
    int moved = 0;
    for (size_t i = 1; i < line.size(); ++i) moved += std::abs (line[i].position() - line[i - 1].position());
    check ("the hand moves little: " + std::to_string (moved) + " frets over eight chords", line.size() == 8 && moved <= 10);
    check ("nothing for no chords", shapes.shapesFor ({}).empty());
}

static Keys keysOf (std::initializer_list<int> notes)      { Keys k; for (int n : notes) k.set ((size_t) n); return k; }

/** Triads on each beat, or every so many, by someone whose hands aren't quite together and who isn't quite in time. */
static void testHands()
{
    const std::vector<std::vector<int>> loop { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 }, { 50, 53, 57 }, { 59, 62, 65 }, { 52, 55, 59 }, { 48, 52, 55 } };
    const std::vector<std::string> names { "Am", "F", "C", "G", "Dm", "Bdim", "Em", "C" };
    struct Event { double time; int note; bool isDown; };
    for (double bpm : { 60.0, 90.0, 130.0, 170.0 }) for (double heldFor : { 0.15, 0.6, 0.97, 1.25 }) for (int beats : { 1, 4 })
    {
        int right = 0, loops = 0, tempos = 0;
        constexpr int tries = 12;
        for (unsigned seed = 0; seed < tries; ++seed)
        {
            std::mt19937 random (seed);
            std::normal_distribution<double> late (0.0, 0.012), sway (0.0, 0.05);
            std::vector<Event> events;
            const double beat = 60.0 / bpm * beats;
            double t = 1.0;
            for (size_t i = 0; i < 16; ++i)
            {
                const double next = t + beat * (1.0 + sway (random));
                for (int n : loop[i % 8])
                {
                    const double down = t + std::abs (late (random));
                    events.push_back ({ down, n, true });
                    events.push_back ({ std::max (down + 0.04, std::min (t + (next - t) * heldFor, next + 0.18) + late (random)), n, false });
                }
                t = next;
            }
            std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
            PlayedChords p;
            std::array<int, 128> held {};
            for (const auto& e : events)
            {
                held[(size_t) e.note] += e.isDown ? 1 : -1;
                KeysHeld k;
                k.time = e.time;
                for (size_t n = 0; n < 128; ++n) k.down[n] = held[n] > 0;
                k.ringing = k.down;
                p.add (k);
            }
            p.advanceTo (t + 4.0);
            std::vector<std::string> putIn;
            while (const auto c = p.take())
            {
                if (c->correctsLast && ! putIn.empty()) putIn.pop_back();
                putIn.push_back (nameOf (c->chord, homeAt (0)));
            }
            bool all = putIn.size() == 16;
            for (size_t i = 0; all && i < 16; ++i) all = putIn[i] == names[i % 8];
            right += all;
            const auto found = p.findLoop (4.0);
            bool same = found.isSettled && found.chords.chords.size() == 8;
            for (size_t i = 0; same && i < 8; ++i) same = nameOf (found.chords.chords[i], homeAt (0)) == names[i] && std::equal_to<double>() (found.chords.chords[i].beats, found.chords.chords[0].beats);
            loops += same;
            tempos += same && std::abs (found.chords.chords[0].beats * 60.0 / found.chords.bpm - beat) < 0.06 * beat;
        }
        check ("a chord every " + std::to_string (beats) + " at " + std::to_string ((int) bpm) + " BPM, held for " + std::to_string (heldFor).substr (0, 4) + ": every chord " + std::to_string (right)
                   + ", the loop from its first chord " + std::to_string (loops) + ", in time " + std::to_string (tempos) + " of 12", right == tries && loops == tries && tempos == tries);
    }

    // A wrong chord first time round, then right; and what isn't a loop, all of it
    const auto inOrder = [] (const char* chords, double silentFor)
    {
        std::vector<Strike> strikes;
        double t = 1.0;
        for (const auto& c : typed (chords)) { strikes.push_back ({ t, c }); t += 0.6; }
        const auto found = PlayedLoops::find (strikes, t, silentFor, 4.0);
        return writeChords (found.chords.chords, found.chords.home, 4.0) + (found.isSettled ? ", settled" : "");
    };
    checkIs ("put right the second time", inOrder ("Am F D G Am F C G Am F C G", 2.0), "Am F C G |, settled");
    checkIs ("once round isn't enough", inOrder ("Am F C G", 5.0), "Am F C G |");
    checkIs ("nor a pair at its end", inOrder ("Am F C G C G", 5.0), "Am F C G | C G");
    checkIs ("nor going back and forth at its start", inOrder ("Am F Am F C", 0.0), "Am F Am F | C");

    // Other ways of playing
    const auto played = [] (std::initializer_list<Event> events, double until)
    {
        PlayedChords p;
        Keys down;
        for (const auto& e : events) { down.set ((size_t) e.note, e.isDown); p.add ({ e.time, down, down }); }
        p.advanceTo (until);
        std::string text;
        while (const auto c = p.take()) text += (c->correctsLast ? "=" : "") + nameOf (c->chord, homeAt (0)) + " ";
        return text;
    };
    checkIs ("one finger moved, let go late", played ({ { 1.0, 60, true }, { 1.0, 64, true }, { 1.0, 67, true }, { 2.0, 69, true }, { 2.12, 67, false } }, 3.0), "C Am/C ");
    checkIs ("a bass held under changing chords", played ({ { 1.0, 45, true }, { 1.0, 60, true }, { 1.0, 64, true }, { 2.0, 60, false }, { 2.0, 64, false }, { 2.02, 62, true }, { 2.02, 65, true }, { 2.02, 69, true } }, 3.0), "Am Dm/A ");
    checkIs ("rolled slowly", played ({ { 1.0, 48, true }, { 1.15, 55, true }, { 1.3, 64, true }, { 1.45, 72, true } }, 3.0), "C5 =C ");
    checkIs ("a bass, then its chord", played ({ { 1.0, 41, true }, { 1.5, 57, true }, { 1.5, 60, true }, { 1.5, 65, true } }, 3.0), "F ");
    checkIs ("the same one four times", played ({ { 1.0, 60, true }, { 1.0, 64, true }, { 1.0, 67, true }, { 1.2, 60, false }, { 1.2, 64, false }, { 1.2, 67, false }, { 1.5, 60, true }, { 1.5, 64, true }, { 1.5, 67, true } }, 3.0), "C C ");
}

static void testMidi()
{
    std::printf ("Chords by MIDI\n");
    const auto name = [] (const Keys& k) { const auto c = chordFrom (k); return c.has_value() ? nameOf (*c, homeAt (0)) : std::string ("none"); };
    for (const auto& [keys, expected] : { std::pair (keysOf ({ 60, 64, 67 }), "C"), { keysOf ({ 64, 67, 72 }), "C/E" }, { keysOf ({ 57, 60, 64, 67 }), "Am7" }, { keysOf ({ 60, 64, 67, 69 }), "C6" },
                                         { keysOf ({ 43, 59, 62, 65 }), "G7" }, { keysOf ({ 48, 58, 62, 64, 69 }), "C13" }, { keysOf ({ 50, 60, 64, 65 }), "Dm9" }, { keysOf ({ 40, 47 }), "E5" }, { keysOf ({ 40, 47, 52 }), "E5" },
                                         { keysOf ({ 60, 65, 67 }), "Csus4" }, { keysOf ({ 59, 62, 65 }), "Bdim" }, { keysOf ({ 50, 59, 65 }), "Bdim/D" }, { keysOf ({ 60, 64, 71 }), "Cmaj7" }, { keysOf ({ 45, 60, 64, 67, 71 }), "Am9" },
                                         { keysOf ({ 60 }), "none" }, { keysOf ({ 60, 72 }), "none" }, { keysOf ({ 60, 61, 62, 63 }), "none" }, { Keys(), "none" } })
        checkIs ("named", name (keys), expected);

    // The usual ones turned round
    int turned = 0;
    for (int q : { (int) triad, (int) minorTriad, (int) major7, (int) seven }) for (int root = 0; root < 12; ++root) for (size_t up = 0; up < infoFor (q).tones.size(); ++up)
    {
        Keys k;
        for (size_t i = 0; i < infoFor (q).tones.size(); ++i) k.set ((size_t) (48 + root + infoFor (q).tones[i] + (i < up ? 12 : 0)));
        const auto c = chordFrom (k);
        turned += ! (c.has_value() && c->root == root && c->quality == q && c->low() == wrap (root + infoFor (q).tones[up]));
    }
    check ("triads and sevenths the other way up: " + std::to_string (turned) + " wrong", turned == 0);

    // Every chord it knows, all its notes from the root up, is itself
    int wrong = 0;
    for (int q = 0; q < numQualities; ++q) for (int root = 0; root < 12; ++root)
    {
        Keys k;
        k.set ((size_t) (48 + root));
        for (int i : infoFor (q).tones) k.set ((size_t) (60 + root + i));
        const auto c = chordFrom (k);
        wrong += ! (c.has_value() && c->root == root && c->bass < 0 && nameOf (*c, homeAt (0)) == nameOf (Chord { root, q }, homeAt (0)));
    }
    check ("every kind of chord by its notes: " + std::to_string (wrong) + " wrong", wrong == 0);

    // Played by hand: rolled, let go unevenly, one chord held into the next, and stopped after twice round
    const auto playInto = [] (PlayedChords& p, const std::vector<std::vector<int>>& chords, int times, double seconds, double heldFor, double from)
    {
        struct Event { double time; int note; bool isDown; };
        std::vector<Event> events;
        std::mt19937 random (3);
        std::uniform_real_distribution<double> late (0.0, 0.04);
        double t = from;
        for (int r = 0; r < times; ++r) for (const auto& c : chords)
        {
            for (int n : c) { events.push_back ({ t + late (random), n, true }); events.push_back ({ t + heldFor + late (random), n, false }); }
            t += seconds;
        }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
        std::array<int, 128> held {};
        for (const auto& e : events)
        {
            held[(size_t) e.note] += e.isDown ? 1 : -1;
            KeysHeld k;
            k.time = e.time;
            for (size_t n = 0; n < 128; ++n) k.down[n] = held[n] > 0;
            k.ringing = k.down;
            p.add (k);
        }
        return t;
    };
    const std::vector<std::vector<int>> loop { { 45, 60, 64, 69 }, { 41, 60, 65, 69 }, { 40, 60, 64, 67 }, { 43, 59, 62, 67 } };
    for (const auto& [what, heldFor] : { std::pair ("held to the next", 1.98), { "held into the next", 2.1 }, { "short", 0.4 } })
    {
        PlayedChords p;
        const double end = playInto (p, loop, 2, 2.0, heldFor, 1.0);
        double settledAt = 0.0;
        PlayedLoop found;
        for (double t = end + 0.2; t < end + 20.0 && settledAt <= 0.0; t += 0.25)
        {
            p.advanceTo (t);
            found = p.findLoop (4.0);
            if (found.isSettled) settledAt = t - end;
        }
        checkIs (std::string ("twice round, then stopped, ") + what, writeChords (found.chords.chords, found.chords.home, 4.0), "Am F C/E G");
        check ("    " + std::to_string (settledAt) + " s after", settledAt > 0.0 && settledAt < 5.0);

        std::string putIn;
        while (const auto c = p.take()) putIn += (c->correctsLast ? "=" : "") + nameOf (c->chord, homeAt (0)) + " ";
        checkIs ("    each put in once", putIn, "Am F C/E G Am F C/E G ");
    }

    testHands();

    PlayedChords p;
    const auto at = [&p] (double time, const Keys& k, const Keys& pedal = {}) { p.add ({ time, k, k | pedal }); };
    at (1.0, keysOf ({ 60, 64, 67 }));
    at (2.0, keysOf ({ 60, 64, 67, 70 }));
    at (3.0, keysOf ({}));
    at (4.0, keysOf ({ 60 }));
    at (4.3, keysOf ({}), keysOf ({ 60 }));
    at (4.6, keysOf ({ 63 }), keysOf ({ 60 }));
    at (4.9, keysOf ({ 67 }), keysOf ({ 60, 63 }));
    at (6.0, keysOf ({}));
    p.advanceTo (7.0);
    std::string putIn;
    while (const auto c = p.take()) putIn += (c->correctsLast ? "=" : "") + nameOf (c->chord, homeAt (0)) + " ";
    checkIs ("a note added corrects it, and one note at a time adds up with the pedal", putIn, "C =C7 Cm ");
    check ("each from its first note", p.getStrikes().size() == 2 && std::abs (p.getStrikes().back().time - 4.0) < 0.001);
    p.forget();
    check ("forgotten", ! p.hasChords() && ! p.findLoop (4.0).chords.isValid());
}

static void testLimits()
{
    std::printf ("Limits\n");
    const auto fits = [] (const Progression& p) { return ! p.empty() && p.size() <= mostChords && beatsIn (p) <= mostBeats; };

    // Changing root by a varying step, so that it never goes round, a beat each
    std::vector<Strike> strikes;
    int root = 0;
    for (int i = 0; i < 256; ++i) { root = wrap (root + 1 + (i * i / 7) % 11); strikes.push_back ({ i * 0.6, Chord { root, triad } }); }
    check ("many chords", fits (PlayedLoops::find (strikes, 160.0, 5.0, 4.0).chords.chords));

    for (double bar : { 3.0, 4.0, 5.0, 6.0, 7.0 })
    {
        const auto held = PlayedLoops::find ({ { 0.0, Chord { 0, triad } }, { 1.0, Chord { 5, triad } } }, 1200.0, 0.0, bar).chords.chords;
        check ("a chord held for 20 minutes", fits (held) && ! (std::fmod (held.back().beats, bar) > 0.0));
    }

    Progression p (100, Chord { 0, triad }.lasting (4.0));
    p.back() = Chord { 7, triad }.lasting (4.0);
    check ("cut to the last of it", keepWithinLimits (p, 4.0) && p.size() == 56 && p.back().root == 7);
    check ("left as it is if it fits", ! keepWithinLimits (p, 4.0) && p.size() == 56);

    const auto one = Engine::normal ({ Chord { 0, triad }.lasting (6.0) }, 4.0);
    check ("one chord of a bar and a half stays that long", std::abs (beatsIn (one) - 6.0) < 1.0e-9 && one.size() == 2);
    check ("one of two bars is a chord for each", Engine::normal ({ Chord { 0, triad }.lasting (8.0) }, 4.0).size() == 4);
}

int main (int argc, char** argv)
{
    std::ifstream in (argc > 1 ? argv[1] : "");
    std::stringstream text;
    text << in.rdbuf();
    Data data;
    if (! data.read (text.str()))
    {
        std::printf ("FAILED can't read the data\n");
        return 1;
    }
    // All of it, or one of the parts run.sh runs side by side
    const int part = argc > 2 ? std::atoi (argv[2]) : 0;
    const auto isIn = [part] (int p) { return part == 0 || part == p; };
    if (isIn (1)) testIdeas (data);
    if (isIn (2)) testSections (data);
    if (isIn (3)) { testPlayer(); testPlaying (data); testUnfinished (data); testGuitar(); }
    if (isIn (4)) testGrooves (data);
    if (isIn (5)) testTheory (data);
    if (isIn (6)) { testLoops(); testLast(); testText(); testMidi(); testLimits(); }
    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
