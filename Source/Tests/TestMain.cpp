#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <string_view>
#include <juce_dsp/juce_dsp.h>
#include "DSP/NoiseFloorTracker.h"
#include "DSP/ExpanderGain.h"
#include "DSP/MultibandSplitter.h"
#include "DSP/StillEngine.h"

namespace battery { int run(); }

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS  %s\n", name); \
    else { std::printf("FAIL  %s\n", name); ++failures; } } while (0)

[[maybe_unused]] static float rmsDb (const std::vector<float>& v)
{
    double acc = 0; for (float s : v) acc += (double) s * s;
    return (float) (10.0 * std::log10 (acc / (double) v.size() + 1e-12));
}

// White noise at gainDb, seeded for determinism
static std::vector<float> makeNoise (int n, float gainDb, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    const float g = std::pow (10.0f, gainDb / 20.0f) * 1.732f; // uniform → ~unity RMS correction
    std::vector<float> v ((size_t) n);
    for (auto& s : v) s = d (rng) * g;
    return v;
}

// 220 Hz saw bursts, 200 ms on / 300 ms off — crude voice stand-in
static std::vector<float> makeBursts (int n, double sr, float gainDb)
{
    const float g = std::pow (10.0f, gainDb / 20.0f);
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const bool on = std::fmod (t, 0.5) < 0.2;
        const double ph = std::fmod (t * 220.0, 1.0);
        v[(size_t) i] = on ? g * (float) (2.0 * ph - 1.0) : 0.0f;
    }
    return v;
}

static void runNoiseFloorTrackerTests()
{
    const double sr = 48000.0;
    const int block = 512;

    { // converges to stationary noise level
        NoiseFloorTracker t; t.prepare (sr);
        auto noise = makeNoise ((int) (sr * 4), -40.0f);
        float est = 0;
        for (size_t i = 0; i + block <= noise.size(); i += block)
            est = t.processBlock (noise.data() + i, block);
        CHECK (std::abs (est - (-40.0f)) < 4.0f, "tracker converges to -40dB noise (±4dB)");
    }

    { // voice bursts don't drag the floor estimate up
        NoiseFloorTracker t; t.prepare (sr);
        const int n = (int) (sr * 4);
        auto noise = makeNoise (n, -45.0f);
        auto voice = makeBursts (n, sr, -12.0f);
        std::vector<float> mix ((size_t) n);
        for (int i = 0; i < n; ++i) mix[(size_t) i] = noise[(size_t) i] + voice[(size_t) i];
        float est = 0;
        for (size_t i = 0; i + block <= mix.size(); i += block)
            est = t.processBlock (mix.data() + i, block);
        CHECK (est < -38.0f, "bursty voice does not pull floor above -38dB");
    }

    { // rise-rate limit: sudden louder noise tracked upward slowly, not instantly
        NoiseFloorTracker t; t.prepare (sr);
        auto quiet = makeNoise ((int) (sr * 3), -50.0f);
        for (size_t i = 0; i + block <= quiet.size(); i += block)
            t.processBlock (quiet.data() + i, block);
        auto loud = makeNoise ((int) (sr * 0.5), -30.0f, 11);
        float est = 0;
        for (size_t i = 0; i + block <= loud.size(); i += block)
            est = t.processBlock (loud.data() + i, block);
        CHECK (est < -44.0f, "floor rises no faster than ~6dB/s");
    }

    { // silence gap must not collapse the floor: suppression resumes fast after transport stop
        NoiseFloorTracker t; t.prepare (sr);
        auto noise = makeNoise ((int) (sr * 4), -45.0f);
        for (size_t i = 0; i + block <= noise.size(); i += block)
            t.processBlock (noise.data() + i, block);
        std::vector<float> zeros ((size_t) sr, 0.0f);          // 1 s digital silence
        for (size_t i = 0; i + block <= zeros.size(); i += block)
            t.processBlock (zeros.data() + i, block);
        auto noise2 = makeNoise ((int) (sr / 2), -45.0f, 21);  // 0.5 s resumed noise
        float est = 0;
        for (size_t i = 0; i + block <= noise2.size(); i += block)
            est = t.processBlock (noise2.data() + i, block);
        CHECK (est > -55.0f && est < -40.0f, "floor holds through 1s silence, valid within 0.5s of resume");
    }

    { // leading-silence phase sweep: prime must not fire on a silence-diluted window mean.
      // Offsets chosen so silence ends at different points inside a 150 ms sub-window.
        const int offMs[] = { 30, 75, 120 };
        for (int off : offMs)
        {
            NoiseFloorTracker t; t.prepare (sr);
            std::vector<float> zeros ((size_t) sr + (size_t) (sr * off / 1000.0), 0.0f);
            t.processBlock (zeros.data(), (int) zeros.size());
            auto noise = makeNoise ((int) (sr * 0.3), -45.0f, 33);   // 0.3 s of first signal
            const float est = t.processBlock (noise.data(), (int) noise.size());
            char name[112];
            std::snprintf (name, sizeof (name),
                           "leading silence +%dms phase: floor within 5dB of -45 at 0.3s (got %.1f)",
                           off, est);
            CHECK (std::abs (est - (-45.0f)) < 5.0f, name);
        }
    }
}

static void runExpanderGainTests()
{
    const double sr = 48000.0;

    auto settle = [&] (ExpanderGain& g, float levelDb, float thrDb, float maxAtt, int samples)
    {
        float out = 1.0f;
        for (int i = 0; i < samples; ++i) out = g.processSample (levelDb, thrDb, maxAtt);
        return 20.0f * std::log10 (out + 1.0e-9f);
    };

    { // unity at/above threshold
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        CHECK (std::abs (settle (g, -20.0f, -40.0f, 20.0f, 48000)) < 0.1f,
               "no attenuation above threshold");
    }
    { // 2:1 below threshold: 10 dB under → 10 dB attenuation
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        const float db = settle (g, -50.0f, -40.0f, 20.0f, 48000);
        CHECK (std::abs (db - (-10.0f)) < 0.5f, "2:1 expansion 10dB below threshold = -10dB");
    }
    { // hard cap
        ExpanderGain g; g.prepare (sr); g.setRatio (3.0f);
        const float db = settle (g, -90.0f, -40.0f, 20.0f, 48000);
        CHECK (std::abs (db - (-20.0f)) < 0.5f, "attenuation capped at 20dB");
    }
    { // fast recovery: from full attenuation back to unity in < 15 ms
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        settle (g, -90.0f, -40.0f, 20.0f, 48000);
        const float db = settle (g, -10.0f, -40.0f, 20.0f, (int) (0.015 * sr));
        CHECK (db > -1.0f, "gain recovers within 15ms of signal onset");
    }
    { // slow close: after 25ms below threshold, attenuation must NOT be complete
      // (τ=80ms → 25ms ≈ 0.31τ → gain has covered only ~27% of the way to target)
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        const float db = settle (g, -90.0f, -40.0f, 20.0f, (int) (0.025 * sr));
        CHECK (db > -8.0f && db < -1.5f, "closing is slow: partial attenuation at 25ms (~-5dB)");
    }
}

static void runSplitterTests()
{
    const double sr = 48000.0;

    { // flat reconstruction: band sum has same magnitude response as input (white noise RMS, octave bins)
        MultibandSplitter split; split.prepare (sr);
        const int n = (int) sr * 2;
        auto in = makeNoise (n, -20.0f, 3);
        std::vector<float> sum ((size_t) n);
        float bands[MultibandSplitter::kNumBands];
        for (int i = 0; i < n; ++i)
        {
            split.processSample (in[(size_t) i], bands);
            float s = 0; for (float b : bands) s += b;
            sum[(size_t) i] = s;
        }
        // skip first 0.25s of filter settling
        std::vector<float> a (in.begin() + (int) (sr / 4), in.end());
        std::vector<float> b (sum.begin() + (int) (sr / 4), sum.end());
        CHECK (std::abs (rmsDb (a) - rmsDb (b)) < 0.5f, "band sum RMS matches input (±0.5dB)");
    }

    { // band selectivity: 1 kHz sine lands overwhelmingly in band 3 (700–1500)
        MultibandSplitter split; split.prepare (sr);
        const int n = (int) sr;
        std::array<double, MultibandSplitter::kNumBands> energy {};
        float bands[MultibandSplitter::kNumBands];
        for (int i = 0; i < n; ++i)
        {
            const float x = std::sin (2.0f * 3.14159265f * 1000.0f * (float) i / (float) sr);
            split.processSample (x, bands);
            if (i > (int) sr / 4)
                for (int k = 0; k < MultibandSplitter::kNumBands; ++k)
                    energy[(size_t) k] += (double) bands[k] * bands[k];
        }
        int best = 0;
        for (int k = 1; k < MultibandSplitter::kNumBands; ++k)
            if (energy[(size_t) k] > energy[(size_t) best]) best = k;
        CHECK (best == 3, "1kHz sine dominates band 3 (700-1500Hz)");
    }
}

static void runEngineTests()
{
    const double sr = 48000.0;
    const int block = 512;

    auto runEngine = [&] (StillEngine& e, const std::vector<float>& in)
    {
        std::vector<float> out;
        out.reserve (in.size());
        juce::AudioBuffer<float> buf (1, block);
        for (size_t i = 0; i + (size_t) block <= in.size(); i += (size_t) block)
        {
            std::copy (in.begin() + (long) i, in.begin() + (long) i + block, buf.getWritePointer (0));
            e.process (buf);
            out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
        }
        return out;
    };

    const int n = (int) sr * 6;
    auto noise = makeNoise (n, -45.0f);
    auto voice = makeBursts (n, sr, -12.0f);
    std::vector<float> mix ((size_t) n);
    for (int i = 0; i < n; ++i) mix[(size_t) i] = noise[(size_t) i] + voice[(size_t) i];

    { // stationary noise alone: strong reduction at full suppress, capped at 20 dB
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        auto out = runEngine (e, noise);
        std::vector<float> tail (out.begin() + (int) (sr * 3), out.end());
        std::vector<float> ref  (noise.begin() + (int) (sr * 3), noise.end());
        const float reduction = rmsDb (ref) - rmsDb (tail);
        CHECK (reduction > 12.0f, "full suppress removes >12dB of stationary noise");
        CHECK (reduction < 21.0f, "reduction respects the 20dB cap");
    }

    { // voice survives: burst peaks keep their level while inter-burst noise drops
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (0.7f);
        auto out = runEngine (e, mix);
        // measure one burst window (on: 4.0-4.2s) and one gap window (off: 4.25-4.45s)
        auto seg = [&] (const std::vector<float>& v, double t0, double t1)
        { return std::vector<float> (v.begin() + (int) (t0 * sr), v.begin() + (int) (t1 * sr)); };
        const float burstDelta = rmsDb (seg (mix, 4.0, 4.2))  - rmsDb (seg (out, 4.0, 4.2));
        const float gapDelta   = rmsDb (seg (mix, 4.25, 4.45)) - rmsDb (seg (out, 4.25, 4.45));
        CHECK (burstDelta < 2.0f, "voice bursts attenuated <2dB");
        CHECK (gapDelta > 6.0f,   "noise between words attenuated >6dB");
    }

    { // delta null: wet + delta == unity reference, exactly (same gain trajectory both runs)
        StillEngine eWet;   eWet.prepare (sr, block, 1);   eWet.setSuppress (0.8f);
        StillEngine eDelta; eDelta.prepare (sr, block, 1); eDelta.setSuppress (0.8f); eDelta.setDeltaMode (true);
        StillEngine eRef;   eRef.prepare (sr, block, 1);   eRef.setSuppress (0.0f);
        auto wet = runEngine (eWet, mix);
        auto del = runEngine (eDelta, mix);
        auto ref = runEngine (eRef, mix);
        float maxErr = 0;
        for (size_t i = 0; i < wet.size(); ++i)
            maxErr = std::max (maxErr, std::abs (wet[i] + del[i] - ref[i]));
        CHECK (maxErr < 1.0e-3f, "wet + delta reconstructs unity reference");
    }

    { // output trim: +6dB raises RMS by 6dB
        StillEngine a; a.prepare (sr, block, 1); a.setSuppress (0.5f);
        StillEngine b; b.prepare (sr, block, 1); b.setSuppress (0.5f); b.setOutputDb (6.0f);
        auto oa = runEngine (a, mix); auto ob = runEngine (b, mix);
        CHECK (std::abs ((rmsDb (ob) - rmsDb (oa)) - 6.0f) < 0.2f, "output trim applies +6dB");
    }

    { // metrics move
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (0.9f);
        runEngine (e, noise);
        const auto m = e.getMetrics();
        CHECK (m.grDb > 3.0f && m.removedLevel > 0.0f, "metrics report active reduction");
    }
}

// ---------------------------------------------------------------------------
// Field regressions from v1.0.0 (2026-07-14): continuous program material must
// not be ducked (tracker signal-presence gate + threshold ceiling), stereo
// buffers must be fully processed regardless of prepare-time channel count.
static void runFieldRegressionTests()
{
    const double sr = 48000.0;
    const int block = 512;

    // Continuous "music": multi-partial tones + hiss bed, no gaps — the exact
    // shape of the field failure ("put it on a track, it ducks all the audio").
    auto makeMusic = [&] (int n, float noiseDb) {
        std::mt19937 rng (3); std::uniform_real_distribution<float> d (-1.f, 1.f);
        const float ng = std::pow (10.0f, noiseDb / 20.0f) * 1.732f;
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            double s = 0.25 * std::sin (2*M_PI*110*t) + 0.18 * std::sin (2*M_PI*220*t*1.003)
                     + 0.12 * std::sin (2*M_PI*880*t) + 0.10 * std::sin (2*M_PI*3300*t)
                     + 0.06 * std::sin (2*M_PI*7000*t);
            s *= (0.8 + 0.2 * std::sin (2*M_PI*2.0*t));
            v[(size_t) i] = (float) (s * 0.35) + ng * d (rng);
        }
        return v;
    };

    { // continuous music at default knob: steady-state duck must stay tiny
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (0.55f);
        auto music = makeMusic ((int) (sr * 10), -200.0f);   // clean program, no noise bed
        juce::AudioBuffer<float> buf (1, block);
        double inAcc = 0, outAcc = 0; int counted = 0;
        for (size_t i = 0; i + (size_t) block <= music.size(); i += (size_t) block)
        {
            std::copy (music.begin() + (long) i, music.begin() + (long) i + block, buf.getWritePointer (0));
            double ri = 0; for (int k = 0; k < block; ++k) ri += (double) buf.getSample (0, k) * buf.getSample (0, k);
            e.process (buf);
            double ro = 0; for (int k = 0; k < block; ++k) ro += (double) buf.getSample (0, k) * buf.getSample (0, k);
            if (i > (size_t) (2 * sr)) { inAcc += ri; outAcc += ro; ++counted; }   // skip 2s warmup
        }
        const float duckDb = (float) (10.0 * std::log10 (inAcc / std::max (1.0e-12, outAcc)));
        CHECK (duckDb < 1.5f, "continuous music: steady-state duck < 1.5dB at default knob");
    }

    { // ...and at FULL suppress the program must still survive (the field report was 100%-kill)
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        auto music = makeMusic ((int) (sr * 10), -200.0f);
        juce::AudioBuffer<float> buf (1, block);
        double inAcc = 0, outAcc = 0;
        for (size_t i = 0; i + (size_t) block <= music.size(); i += (size_t) block)
        {
            std::copy (music.begin() + (long) i, music.begin() + (long) i + block, buf.getWritePointer (0));
            double ri = 0; for (int k = 0; k < block; ++k) ri += (double) buf.getSample (0, k) * buf.getSample (0, k);
            e.process (buf);
            double ro = 0; for (int k = 0; k < block; ++k) ro += (double) buf.getSample (0, k) * buf.getSample (0, k);
            if (i > (size_t) (2 * sr)) { inAcc += ri; outAcc += ro; }
        }
        const float duckDb = (float) (10.0 * std::log10 (inAcc / std::max (1.0e-12, outAcc)));
        CHECK (duckDb < 3.0f, "continuous music at 100% suppress: duck < 3dB (was ~20dB in v1.0.0)");
    }

    { // noise-only input must STILL be suppressed hard (fix must not lobotomize the product)
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        auto noise = makeNoise ((int) (sr * 6), -50.0f);
        juce::AudioBuffer<float> buf (1, block);
        double inAcc = 0, outAcc = 0;
        for (size_t i = 0; i + (size_t) block <= noise.size(); i += (size_t) block)
        {
            std::copy (noise.begin() + (long) i, noise.begin() + (long) i + block, buf.getWritePointer (0));
            double ri = 0; for (int k = 0; k < block; ++k) ri += (double) buf.getSample (0, k) * buf.getSample (0, k);
            e.process (buf);
            double ro = 0; for (int k = 0; k < block; ++k) ro += (double) buf.getSample (0, k) * buf.getSample (0, k);
            if (i > (size_t) (3 * sr)) { inAcc += ri; outAcc += ro; }
        }
        const float supDb = (float) (10.0 * std::log10 (inAcc / std::max (1.0e-12, outAcc)));
        CHECK (supDb > 10.0f, "stationary -50dB noise still suppressed >10dB after gate fix");
    }

    { // rising noise: floor recovers after the 4s gate timeout instead of freezing forever
        NoiseFloorTracker t; t.prepare (sr);
        auto quiet = makeNoise ((int) (sr * 4), -60.0f, 11);
        auto loud  = makeNoise ((int) (sr * 9), -40.0f, 12);
        for (size_t i = 0; i + 256 <= quiet.size(); i += 256) t.processBlock (quiet.data() + i, 256);
        const float before = t.getFloorDb();
        for (size_t i = 0; i + 256 <= loud.size(); i += 256) t.processBlock (loud.data() + i, 256);
        const float after = t.getFloorDb();
        CHECK (before < -52.0f && after > -46.0f, "noise jump -60->-40: floor recovers via gate timeout");
    }

    { // threshold ceiling: even a maximally contaminated tracker cannot duck loud program
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        // adversarial: feed -30dB noise (which the tracker will happily call floor,
        // ceiling caps threshold at -35) then check -18dB program passes untouched
        auto loudNoise = makeNoise ((int) (sr * 6), -30.0f, 21);
        juce::AudioBuffer<float> buf (1, block);
        for (size_t i = 0; i + (size_t) block <= loudNoise.size(); i += (size_t) block)
        { std::copy (loudNoise.begin() + (long) i, loudNoise.begin() + (long) i + block, buf.getWritePointer (0)); e.process (buf); }
        auto tone = makeMusic ((int) (sr * 3), -200.0f);
        double inAcc = 0, outAcc = 0;
        for (size_t i = 0; i + (size_t) block <= tone.size(); i += (size_t) block)
        {
            std::copy (tone.begin() + (long) i, tone.begin() + (long) i + block, buf.getWritePointer (0));
            double ri = 0; for (int k = 0; k < block; ++k) ri += (double) buf.getSample (0, k) * buf.getSample (0, k);
            e.process (buf);
            double ro = 0; for (int k = 0; k < block; ++k) ro += (double) buf.getSample (0, k) * buf.getSample (0, k);
            if (i > (size_t) sr) { inAcc += ri; outAcc += ro; }
        }
        const float duckDb = (float) (10.0 * std::log10 (inAcc / std::max (1.0e-12, outAcc)));
        CHECK (duckDb < 2.0f, "threshold ceiling: loud program safe even after adversarial tracker priming");
    }

    { // stereo: prepared mono but handed stereo buffers -> BOTH channels processed and alive
        StillEngine e; e.prepare (sr, block, 1);            // hostile prepare
        e.setSuppress (0.0f);
        juce::AudioBuffer<float> buf (2, block);
        double phL = 0, phR = 0; float outL = 0, outR = 0;
        for (int blk = 0; blk < 60; ++blk)
        {
            for (int i = 0; i < block; ++i)
            {
                buf.setSample (0, i, 0.5f * (float) std::sin (phL)); phL += 2.0 * M_PI * 440.0 / sr;
                buf.setSample (1, i, 0.5f * (float) std::sin (phR)); phR += 2.0 * M_PI * 554.0 / sr;
            }
            e.process (buf);
            if (blk > 10) { outL = std::max (outL, buf.getMagnitude (0, 0, block));
                            outR = std::max (outR, buf.getMagnitude (1, 0, block)); }
        }
        CHECK (outL > 0.4f && outR > 0.4f, "mono-prepared engine processes BOTH stereo channels");
    }
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::string_view (argv[1]) == "--render")
        return battery::run();

    runNoiseFloorTrackerTests();
    runExpanderGainTests();
    runSplitterTests();
    runEngineTests();
    runFieldRegressionTests();
    std::printf ("%d failure(s)\n", failures);
    return failures;
}
