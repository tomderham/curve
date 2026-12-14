// Checks the Graphic EQ's processing. Flat with every slider centered, bit for bit near enough; each
// band's center, its full boost and cut against the analog circuit solved here on its own (in the
// frequency domain), at several sample rates; a cut mirrors its boost; a band narrows as it goes
// further; what's processed matches the drawn response; sliders, the level and the voicing glide
// without clicks; random settings stay stable; silence stays silent; and the cost.
// Build and run: tests/graphic-eq-dsp/run.sh

#include "../../Source/Plugins/GraphicEqDsp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace GraphicEqDsp;
using Complex = std::complex<double>;

namespace
{
int failures = 0;

void checkRange (const char* name, double actual, double low, double high)
{
    const bool ok = actual >= low && actual <= high;
    std::printf ("%-4s %-72s %10.4f (expected %.4f to %.4f)\n", ok ? "ok" : "FAIL", name, actual, low, high);
    failures += ok ? 0 : 1;
}

void checkCost (const char* name, double actual, double low, double high)
{
    if (std::getenv ("CI") != nullptr)
        std::printf ("     %-72s %10.4f (not checked on CI)\n", name, actual);
    else
        checkRange (name, actual, low, high);
}

double db (double gain) { return 20.0 * std::log10 (std::max (gain, 1e-30)); }

const char* voicingName (Voicing v) { return v == Voicing::bass ? "bass" : "guitar"; }

//==============================================================================
/** The analog circuit, solved directly at a frequency: the nodes' admittances with the op-amp
    ideal, written out independently of the processor's state-space build. */
Complex analog (Voicing voicing, const std::array<double, numBands>& sliderDb, double hz)
{
    const auto wipers = wipersFor (voicing, sliderDb);
    const Complex s (0.0, 2.0 * Circuit::pi * hz);
    const auto& parts = bandParts (voicing);
    // Unknowns: P, N, O, then each band's wiper; the input is 1 V
    constexpr int n = 3 + numBands;
    std::array<Complex, n * n> y {};
    std::array<Complex, n> i {};
    const auto add = [&] (int a, int b, Complex g)
    {
        if (a >= 0) y[(size_t) (a * n + a)] += g;
        if (b >= 0) y[(size_t) (b * n + b)] += g;
        if (a >= 0 && b >= 0)
        {
            y[(size_t) (a * n + b)] -= g;
            y[(size_t) (b * n + a)] -= g;
        }
    };
    constexpr int p = 0, nIn = 1, o = 2;
    add (p, -1, 1.0 / inputOhms);
    i[p] += 1.0 / inputOhms;
    y[(size_t) (nIn * n + nIn)] += 1.0 / inputOhms;    // Rf: N's side; O's row is the op-amp's
    y[(size_t) (nIn * n + o)] -= 1.0 / inputOhms;
    for (int k = 0; k < numBands; ++k)
    {
        const auto& part = parts[(size_t) k];
        const int w = 3 + k;
        const double x = wipers[(size_t) k];
        add (p, w, 1.0 / std::max (potEndOhms, x * potOhms));
        add (w, nIn, 1.0 / std::max (potEndOhms, (1.0 - x) * potOhms));
        Complex z;
        if (part.r1 > 0.0)
        {
            const Complex gyrator = 1.0 / (1.0 / part.r1 + 1.0 / (part.r2 + s * part.r1 * part.r2 * part.c2));
            z = 1.0 / (s * part.seriesC) + gyrator;
        }
        else
        {
            z = part.r2 + 1.0 / (s * part.seriesC);
        }
        add (w, -1, 1.0 / z);
    }
    // O's row: the op-amp holds P and N equal
    for (int c = 0; c < n; ++c)
        y[(size_t) (o * n + c)] = 0.0;
    y[(size_t) (o * n + p)] = 1.0;
    y[(size_t) (o * n + nIn)] = -1.0;
    i[o] = 0.0;
    detail::solve (y.data(), i.data(), n, 1);
    return i[o];
}

std::array<double, numBands> flat() { return {}; }

std::array<double, numBands> oneBand (int k, double sliderDb)
{
    auto s = flat();
    s[(size_t) k] = sliderDb;
    return s;
}

/** The peak (or dip) of a response over a band's octave, and where it is. */
template <typename Response>
std::pair<double, double> extreme (Response response, double centerHz, bool peak)
{
    double bestHz = centerHz, bestDb = peak ? -1e9 : 1e9;
    for (double hz = centerHz / 2.0; hz <= centerHz * 2.0; hz *= 1.0005)
    {
        const double d = db (std::abs (response (hz)));
        if (peak ? d > bestDb : d < bestDb)
        {
            bestDb = d;
            bestHz = hz;
        }
    }
    return { bestHz, bestDb };
}

/** The width in octaves where a peak is above half its height in dB. */
template <typename Response>
double widthOctaves (Response response, double centerHz, double peakDb)
{
    double low = centerHz, high = centerHz;
    while (low > 10.0 && db (std::abs (response (low))) > 0.5 * peakDb) low /= 1.001;
    while (high < 40000.0 && db (std::abs (response (high))) > 0.5 * peakDb) high *= 1.001;
    return std::log2 (high / low);
}

/** Runs the equalizer on a buffer, in blocks of a given size. */
void run (Equalizer& eq, std::vector<float>& buffer, int blockSize)
{
    for (size_t start = 0; start < buffer.size(); start += (size_t) blockSize)
    {
        float* data[] { buffer.data() + start };
        eq.process (data, 1, (int) std::min ((size_t) blockSize, buffer.size() - start));
    }
}

std::vector<float> sine (double hz, double rate, double seconds, double amplitude = 0.1)
{
    std::vector<float> v ((size_t) (seconds * rate));
    for (size_t n = 0; n < v.size(); ++n)
        v[n] = (float) (amplitude * std::sin (2.0 * Circuit::pi * hz * (double) n / rate));
    return v;
}

double rms (const std::vector<float>& v, size_t from)
{
    double sum = 0.0;
    for (size_t n = from; n < v.size(); ++n)
        sum += (double) v[n] * v[n];
    return std::sqrt (sum / (double) (v.size() - from));
}

/** The largest jump of the second difference: a click shows as a spike above the signal's own. */
double largestSecondDifference (const std::vector<float>& v, size_t from)
{
    double worst = 0.0;
    for (size_t n = std::max<size_t> (from, 2); n < v.size(); ++n)
        worst = std::max (worst, std::abs ((double) v[n] - 2.0 * v[n - 1] + v[n - 2]));
    return worst;
}

//==============================================================================
void testFlat()
{
    std::printf ("\nCentered: flat\n");
    for (auto voicing : { Voicing::guitar, Voicing::bass })
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            Circuit c;
            std::array<double, numBands> wipers;
            wipers.fill (0.5);
            c.design (voicing, wipers, rate);
            double worst = 0.0;
            for (double hz = 20.0; hz < 0.45 * rate; hz *= 1.02)
                worst = std::max (worst, std::abs (db (std::abs (c.response (hz, rate)))));
            char name[120];
            std::snprintf (name, sizeof name, "%s at %.0f Hz: furthest from 0 dB, 20 Hz to 0.45 fs (dB)", voicingName (voicing), rate);
            checkRange (name, worst, 0.0, 1e-6);
        }

    Equalizer eq;
    eq.prepare (48000.0, 1);
    std::mt19937 rng (3);
    std::normal_distribution<float> noise (0.0f, 0.1f);
    std::vector<float> in (48000);
    for (auto& v : in) v = noise (rng);
    auto out = in;
    run (eq, out, 512);
    double worst = 0.0;
    for (size_t n = 0; n < in.size(); ++n)
        worst = std::max (worst, (double) std::abs (out[n] - in[n]));
    checkRange ("noise through the centered circuit: largest difference", worst, 0.0, 1e-6);
}

void testBands()
{
    for (auto voicing : { Voicing::guitar, Voicing::bass })
    {
        std::printf ("\nEach band, %s voicing: against the analog circuit\n", voicingName (voicing));
        for (int k = 0; k < numBands; ++k)
        {
            const auto& part = bandParts (voicing)[(size_t) k];
            const auto& name = bandNames (voicing)[(size_t) k];
            const bool gyrator = part.r1 > 0.0;
            const double centerHz = gyrator ? 1.0 / (2.0 * Circuit::pi * std::sqrt (part.r1 * part.r2 * part.c2 * part.seriesC)) : name.hz;
            char label[140];

            // The analog band's center against the panel's
            const auto boost = oneBand (k, sliderRangeDb);
            const auto cut = oneBand (k, -sliderRangeDb);
            const auto analogBoost = [&] (double hz) { return analog (voicing, boost, hz); };
            const auto analogCut = [&] (double hz) { return analog (voicing, cut, hz); };

            if (gyrator)
            {
                const auto [peakHz, peakDb] = extreme (analogBoost, name.hz, true);
                std::snprintf (label, sizeof label, "%s Hz: analog peak, from the panel's frequency (%%)", name.label);
                checkRange (label, 100.0 * (peakHz / name.hz - 1.0), -10.0, 10.0);
                std::snprintf (label, sizeof label, "%s Hz: analog full boost (dB)", name.label);
                checkRange (label, peakDb, 13.0, 17.5);
                const auto [dipHz, dipDb] = extreme (analogCut, name.hz, false);
                std::snprintf (label, sizeof label, "%s Hz: full cut mirrors full boost (dB)", name.label);
                checkRange (label, peakDb + dipDb, -0.05, 0.05);
                (void) dipHz;
            }
            else
            {
                const double top = db (std::abs (analogBoost (2.0 * name.hz)));
                std::snprintf (label, sizeof label, "%s Hz: the shelf's boost an octave above (dB)", name.label);
                checkRange (label, top, 10.0, 16.0);
            }

            // The digital circuit at several rates: its center where the analog one is
            for (double rate : { 44100.0, 48000.0, 96000.0 })
            {
                Circuit c;
                c.design (voicing, wipersFor (voicing, boost), rate);
                const double digitalDb = db (std::abs (c.response (centerHz, rate)));
                const double analogDb = db (std::abs (analog (voicing, boost, centerHz)));
                std::snprintf (label, sizeof label, "%s Hz at %.0f: digital against analog, at the band's center (dB)", name.label, rate);
                // A shelf near the top of the band warps a little more: 0.5 dB
                const double tolerance = gyrator ? 0.25 : 0.5;
                checkRange (label, digitalDb - analogDb, -tolerance, tolerance);

                if (gyrator)
                {
                    const auto digital = [&] (double hz) { return c.response (hz, rate); };
                    const auto [peakHz, peakDb] = extreme (digital, centerHz, true);
                    const auto [analogHz, analogPeakDb] = extreme (analogBoost, centerHz, true);
                    std::snprintf (label, sizeof label, "%s Hz at %.0f: digital peak from the analog peak (cents)", name.label, rate);
                    checkRange (label, 1200.0 * std::log2 (peakHz / analogHz), -10.0, 10.0);
                    (void) peakDb;
                    (void) analogPeakDb;
                }
            }
        }
    }
}

void testSliderLaw()
{
    std::printf ("\nThe sliders' law: a mark is the band's own boost or cut at its center\n");
    const auto& law = SliderLaw::get();
    for (auto voicing : { Voicing::guitar, Voicing::bass })
    {
        double worst = 0.0, lowestFull = 100.0, highestFull = 0.0;
        bool rising = true, ends = true;
        for (int k = 0; k < numBands; ++k)
        {
            const double full = law.fullBoostDb (voicing, k);
            lowestFull = std::min (lowestFull, full);
            highestFull = std::max (highestFull, full);
            ends = ends && std::abs (law.wiper (voicing, k, sliderRangeDb) - 1.0) < 1e-9
                        && std::abs (law.wiper (voicing, k, -sliderRangeDb)) < 1e-9
                        && std::abs (law.wiper (voicing, k, 0.0) - 0.5) < 1e-9;
            double last = -1.0;
            for (double mark = -15.0; mark <= 15.0; mark += 0.1)
            {
                const double w = law.wiper (voicing, k, mark);
                rising = rising && w > last;
                last = w;
            }
            for (double mark : { -12.0, -6.0, -1.5, 1.5, 3.0, 6.0, 9.0, 12.0 })
            {
                const double at = 20.0 * std::log10 (std::abs (analog (voicing, oneBand (k, mark), lawHz (voicing, k))));
                worst = std::max (worst, std::abs (at - mark / sliderRangeDb * full));
            }
        }
        char label[120];
        std::snprintf (label, sizeof label, "%s: furthest a band's center is from its mark, scaled to its full boost (dB)", voicingName (voicing));
        checkRange (label, worst, 0.0, 0.05);
        std::snprintf (label, sizeof label, "%s: the least a band reaches at the end (dB)", voicingName (voicing));
        checkRange (label, lowestFull, 10.0, 15.0);
        std::snprintf (label, sizeof label, "%s: the most (dB)", voicingName (voicing));
        checkRange (label, highestFull, 14.0, 17.5);
        std::snprintf (label, sizeof label, "%s: the ends at the ends, 0 at the center, rising between (1 yes)", voicingName (voicing));
        checkRange (label, rising && ends ? 1.0 : 0.0, 1.0, 1.0);
    }
}

void testNarrowing()
{
    std::printf ("\nA band narrows as it goes further (the pedal's proportional Q)\n");
    const int k = 3;    // 800 Hz
    const auto widthAt = [&] (double sliderDb)
    {
        const auto s = oneBand (k, sliderDb);
        const auto response = [&] (double hz) { return analog (Voicing::guitar, s, hz); };
        const auto [peakHz, peakDb] = extreme (response, 800.0, true);
        return widthOctaves (response, peakHz, peakDb);
    };
    const double half = widthAt (6.0), full = widthAt (15.0);
    checkRange ("800 Hz at +6: width at half its height (octaves)", half, 0.6, 3.0);
    checkRange ("800 Hz at +15: width at half its height (octaves)", full, 0.2, 1.5);
    checkRange ("narrower at +15 than at +6 (ratio)", full / half, 0.1, 0.85);

    // Neighboring bands add as the circuit adds them: 250 and 500 on the bass, both up, more than either
    auto both = flat();
    both[2] = both[3] = sliderRangeDb;
    const double together = db (std::abs (analog (Voicing::bass, both, 370.0)));
    const double alone = db (std::abs (analog (Voicing::bass, oneBand (2, sliderRangeDb), 370.0)));
    checkRange ("bass 250 and 500 both up, at 370 Hz, above 250 alone (dB)", together - alone, 1.0, 15.0);
}

void testProcessingMatchesResponse()
{
    std::printf ("\nWhat's processed is what's drawn\n");
    const double rate = 48000.0;
    Controls controls;
    controls.sliderDb = { 6.0, -4.0, 9.0, 15.0, -15.0, 3.0, 12.0 };
    Circuit c;
    c.design (Voicing::guitar, wipersFor (Voicing::guitar, controls.sliderDb), rate);

    for (double hz : { 90.0, 800.0, 1550.0, 7000.0 })
    {
        Equalizer eq;
        eq.setControls (controls);
        eq.prepare (rate, 1);
        auto v = sine (hz, rate, 1.0);
        const double inRms = rms (v, v.size() / 2);
        run (eq, v, 256);
        char label[100];
        std::snprintf (label, sizeof label, "%.0f Hz: processed gain against the drawn response (dB)", hz);
        checkRange (label, db (rms (v, v.size() / 2) / inRms) - db (std::abs (c.response (hz, rate))), -0.02, 0.02);
    }
}

void testGliding()
{
    std::printf ("\nSliders, the level and the voicing glide without clicks\n");
    const double rate = 48000.0;
    const double hz = 800.0;

    // A sine's own second difference, to compare with
    auto reference = sine (hz, rate, 1.0);
    const double own = largestSecondDifference (reference, 0);

    {
        Equalizer eq;
        eq.prepare (rate, 1);
        auto v = sine (hz, rate, 1.0);
        const size_t half = v.size() / 2;
        std::vector<float> first (v.begin(), v.begin() + (long) half), second (v.begin() + (long) half, v.end());
        run (eq, first, 128);
        Controls c;
        c.sliderDb[3] = 15.0;
        eq.setControls (c);
        run (eq, second, 128);
        // The sine comes out up to about 5.6 times bigger: its own second difference scales with it
        checkRange ("800 Hz slider thrown from 0 to +15: worst second difference against the boosted sine's",
                    largestSecondDifference (second, 0) / (own * 5.8), 0.0, 1.0);
        const double settled = db (rms (second, second.size() / 2) / rms (reference, 0));
        checkRange ("and it settles at the full boost (dB)", settled, 13.0, 17.0);
    }

    {
        Equalizer eq;
        Controls c;
        c.sliderDb = { 15.0, -15.0, 15.0, -15.0, 15.0, -15.0, 15.0 };
        eq.setControls (c);
        eq.prepare (rate, 1);
        auto v = sine (hz, rate, 1.0);
        const size_t half = v.size() / 2;
        std::vector<float> first (v.begin(), v.begin() + (long) half), second (v.begin() + (long) half, v.end());
        run (eq, first, 100);
        c.voicing = Voicing::bass;
        eq.setControls (c);
        run (eq, second, 100);
        checkRange ("switched from guitar to bass with every slider at an end: worst second difference against the sine's",
                    largestSecondDifference (second, 0) / (own * 6.0), 0.0, 1.0);
    }

    {
        Equalizer eq;
        eq.prepare (rate, 1);
        auto v = sine (hz, rate, 1.0);
        const size_t half = v.size() / 2;
        std::vector<float> first (v.begin(), v.begin() + (long) half), second (v.begin() + (long) half, v.end());
        run (eq, first, 64);
        Controls c;
        c.levelDb = levelRangeDb;
        eq.setControls (c);
        run (eq, second, 64);
        checkRange ("Level thrown to +15: worst second difference against the louder sine's",
                    largestSecondDifference (second, 0) / (own * 5.7), 0.0, 1.0);
        checkRange ("and it settles at the circuit's +14.9 dB (dB)", db (rms (second, second.size() / 2) / rms (reference, 0)) - levelFullDb(), -0.05, 0.05);
    }
}

void testStability()
{
    std::printf ("\nRandom settings stay stable, silence stays silent\n");
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> slider (-sliderRangeDb, sliderRangeDb);
    double worstTail = 0.0;
    bool finite = true;
    for (int trial = 0; trial < 40; ++trial)
    {
        Equalizer eq;
        Controls c;
        c.voicing = trial % 2 == 0 ? Voicing::guitar : Voicing::bass;
        for (auto& s : c.sliderDb) s = slider (rng);
        eq.setControls (c);
        eq.prepare (trial % 3 == 0 ? 44100.0 : trial % 3 == 1 ? 48000.0 : 192000.0, 1);
        std::vector<float> v (48000, 0.0f);
        v[0] = 1.0f;
        run (eq, v, 512);
        for (float x : v) finite = finite && std::isfinite (x);
        double tail = 0.0;
        for (size_t n = v.size() - 4800; n < v.size(); ++n)
            tail = std::max (tail, (double) std::abs (v[n]));
        worstTail = std::max (worstTail, tail);
    }
    checkRange ("an impulse's response, its largest sample in the last 0.1 s of 1 s", worstTail, 0.0, 1e-7);
    checkRange ("every sample finite (1 yes)", finite ? 1.0 : 0.0, 1.0, 1.0);

    Equalizer eq;
    Controls c;
    c.sliderDb.fill (15.0);
    eq.setControls (c);
    eq.prepare (48000.0, 2);
    std::vector<float> left (48000, 0.0f), right (48000, 0.0f);
    left[0] = 1.0f;
    float* data[] { left.data(), right.data() };
    eq.process (data, 2, (int) left.size());
    std::vector<float> l2 (48000, 0.0f), r2 (48000, 0.0f);
    float* data2[] { l2.data(), r2.data() };
    eq.process (data2, 2, (int) l2.size());
    double largest = 0.0;
    for (size_t n = 0; n < l2.size(); ++n)
        largest = std::max ({ largest, (double) std::abs (l2[n]), (double) std::abs (r2[n]) });
    checkRange ("a second of silence after an impulse's ring: largest sample", largest, 0.0, 0.0);
    double rightLargest = 0.0;
    for (float x : right) rightLargest = std::max (rightLargest, (double) std::abs (x));
    checkRange ("the other channel, given silence, stays silent", rightLargest, 0.0, 0.0);
}

void testBlockSizes()
{
    std::printf ("\nBlock sizes don't change the result\n");
    Controls c;
    c.sliderDb = { 3.0, 7.0, -2.0, 11.0, -9.0, 4.0, 15.0 };
    std::mt19937 rng (11);
    std::normal_distribution<float> noise (0.0f, 0.1f);
    std::vector<float> in (20000);
    for (auto& v : in) v = noise (rng);

    std::vector<float> outputs[3];
    const int sizes[] { 1, 32, 500 };
    for (int i = 0; i < 3; ++i)
    {
        Equalizer eq;
        eq.setControls ({});
        eq.prepare (48000.0, 1);
        outputs[i] = in;
        std::vector<float> first (outputs[i].begin(), outputs[i].begin() + 5000);
        std::vector<float> rest (outputs[i].begin() + 5000, outputs[i].end());
        run (eq, first, sizes[i]);
        eq.setControls (c);
        run (eq, rest, sizes[i]);
        std::copy (first.begin(), first.end(), outputs[i].begin());
        std::copy (rest.begin(), rest.end(), outputs[i].begin() + 5000);
    }
    double worst = 0.0;
    for (size_t n = 0; n < in.size(); ++n)
        worst = std::max ({ worst, (double) std::abs (outputs[0][n] - outputs[1][n]), (double) std::abs (outputs[2][n] - outputs[1][n]) });
    checkRange ("blocks of 1, 32 and 500 samples, a slider change between: largest difference", worst, 0.0, 1e-6);
}

void testCost()
{
    // Sanitized, as run.sh builds it: about six times what a release build takes
    std::printf ("\nCost\n");
    const double rate = 48000.0;
    Equalizer eq;
    Controls c;
    c.sliderDb = { 3.0, 7.0, -2.0, 11.0, -9.0, 4.0, 15.0 };
    eq.setControls (c);
    eq.prepare (rate, 2);
    std::vector<float> left (480000, 0.01f), right (480000, 0.01f);
    float* data[] { left.data(), right.data() };
    const auto start = std::chrono::steady_clock::now();
    for (size_t at = 0; at < left.size(); at += 512)
    {
        float* part[] { data[0] + at, data[1] + at };
        eq.process (part, 2, (int) std::min<size_t> (512, left.size() - at));
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    checkCost ("10 s of stereo at 48 kHz, steady: % of real time", 100.0 * seconds / 10.0, 0.0, 2.0);

    // Every slider gliding: the circuit is rebuilt every 32 samples
    Equalizer moving;
    moving.prepare (rate, 2);
    const auto start2 = std::chrono::steady_clock::now();
    for (size_t at = 0; at < left.size(); at += 512)
    {
        Controls m;
        for (int k = 0; k < numBands; ++k)
            m.sliderDb[(size_t) k] = ((at / 512) % 2 == 0) ? 15.0 : -15.0;
        moving.setControls (m);
        float* part[] { data[0] + at, data[1] + at };
        moving.process (part, 2, (int) std::min<size_t> (512, left.size() - at));
    }
    const double seconds2 = std::chrono::duration<double> (std::chrono::steady_clock::now() - start2).count();
    checkCost ("10 s of stereo at 48 kHz, every slider always gliding: % of real time", 100.0 * seconds2 / 10.0, 0.0, 15.0);
}
}

int main()
{
    testFlat();
    testBands();
    testSliderLaw();
    testNarrowing();
    testProcessingMatchesResponse();
    testGliding();
    testStability();
    testBlockSizes();
    testCost();

    std::printf ("\n%s: %d failure%s\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
