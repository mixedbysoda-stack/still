#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <juce_dsp/juce_dsp.h>
#include "DSP/NoiseFloorTracker.h"
#include "DSP/ExpanderGain.h"
#include "DSP/MultibandSplitter.h"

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

int main()
{
    runNoiseFloorTrackerTests();
    runExpanderGainTests();
    runSplitterTests();
    std::printf ("%d failure(s)\n", failures);
    return failures;
}
