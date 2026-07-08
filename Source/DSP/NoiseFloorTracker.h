#pragma once

#include <cmath>
#include <array>
#include <algorithm>

/*
    Continuous minimum-statistics noise-floor estimator (per band, mono).

    Power envelope (one-pole, ~50 ms) → minimum over each 150 ms sub-window →
    floor = min of the last 10 sub-window minima (1.5 s memory), rise-limited
    to +6 dB/s so speech onsets can't yank the estimate upward. This is the
    "no learn step" adaptivity: pauses between words constantly re-expose the
    true noise floor.

    Startup seeding: `env` used to be zero-initialized, so with a 50 ms time
    constant it took ~150-200 ms to ramp up to the true noise power. That
    ramp-up consumed the *entire first* 150 ms sub-window, latching an
    artificially low `subMin` into ring[0] for its full 1.5 s dwell and
    dominating the floor estimate long after the envelope itself had settled
    (the un-rate-limited `!primed` startup path then fed that biased value
    straight into `floorDb`). Fixed at the source: `env` is seeded from the
    mean power of the very first incoming block (not zero, not a single noisy
    sample) before the per-sample one-pole filter runs, so the envelope
    starts near the true level instead of climbing from silence.
*/
struct NoiseFloorTracker
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        envCoeff = (float) std::exp (-1.0 / (0.050 * sr));           // 50 ms
        subWindowLen = (int) (0.150 * sr);                           // 150 ms
        maxRisePerSample = 6.0f / (float) sr;                        // +6 dB/s
        reset();
    }

    void reset()
    {
        env = 0.0f;
        envSeeded = false;
        subMin = 1.0e6f;
        subCount = 0;
        ring.fill (1.0e6f);
        ringIdx = 0;
        floorDb = -80.0f;
        primed = false;
    }

    // Feed one block of band samples; returns current floor estimate (dBFS power).
    float processBlock (const float* x, int n)
    {
        // Seed the envelope from this (the first) block's mean power instead
        // of ramping up from zero, so the very first sub-window isn't biased
        // low by the filter's own startup transient.
        if (! envSeeded && n > 0)
        {
            double acc = 0.0;
            for (int i = 0; i < n; ++i)
                acc += (double) x[i] * x[i];
            env = (float) (acc / (double) n);
            envSeeded = true;
        }

        for (int i = 0; i < n; ++i)
        {
            const float p = x[i] * x[i];
            env = p + envCoeff * (env - p);

            subMin = std::min (subMin, env);
            if (++subCount >= subWindowLen)
            {
                ring[(size_t) ringIdx] = subMin;
                ringIdx = (ringIdx + 1) % (int) ring.size();
                subMin = 1.0e6f;
                subCount = 0;
                primed = true;
            }

            const float target = currentMinDb();
            if (! primed)                       floorDb = target;
            else if (target < floorDb)          floorDb = target;                       // fall fast
            else                                floorDb = std::min (target, floorDb + maxRisePerSample); // rise slow
        }
        return floorDb;
    }

    float getFloorDb() const { return floorDb; }

private:
    float currentMinDb() const
    {
        float m = std::min (subMin, *std::min_element (ring.begin(), ring.end()));
        return 10.0f * std::log10 (m + 1.0e-12f);
    }

    double sr = 48000.0;
    float envCoeff = 0.0f, env = 0.0f;
    bool envSeeded = false;
    int subWindowLen = 7200, subCount = 0;
    float subMin = 1.0e6f;
    std::array<float, 10> ring {};
    int ringIdx = 0;
    float floorDb = -80.0f, maxRisePerSample = 0.000125f;
    bool primed = false;
};
