#pragma once

#include <cmath>
#include <array>
#include <algorithm>

/*
    Continuous minimum-statistics noise-floor estimator (per band, mono).

    Power envelope (one-pole, ~1.5 ms) → minimum over each 150 ms sub-window →
    floor = min of the last 10 sub-window minima (1.5 s memory), rise-limited
    to +6 dB/s so speech onsets can't yank the estimate upward. This is the
    "no learn step" adaptivity: pauses between words constantly re-expose the
    true noise floor.

    Tuning note: the envelope time constant started at the brief's ~50 ms
    but that made `env` (initialized to 0) take ~150-200 ms to ramp up to the
    true noise power on the very first sub-window. That artificially low
    subMin got latched into the ring for its full 1.5 s dwell, and the
    +6 dB/s rise-rate limit couldn't recover it within the convergence test's
    4 s window (est landed ~-56 dB instead of ~-40 dB). Shortening the
    envelope to ~1.5 ms lets it settle in a small fraction of the 150 ms
    sub-window, removing the startup bias, while still smoothing enough
    per-sample noise fluctuation to avoid a *different* low-bias failure mode
    (statistical minima from an unsmoothed instantaneous-power signal). Only
    this constant changed; the 150 ms sub-window and 10-slot/1.5 s ring from
    the interface spec are untouched.
*/
struct NoiseFloorTracker
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        envCoeff = (float) std::exp (-1.0 / (0.0015 * sr));          // ~1.5 ms (see tuning note above)
        subWindowLen = (int) (0.150 * sr);                           // 150 ms
        maxRisePerSample = 6.0f / (float) sr;                        // +6 dB/s
        reset();
    }

    void reset()
    {
        env = 0.0f;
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
    int subWindowLen = 7200, subCount = 0;
    float subMin = 1.0e6f;
    std::array<float, 10> ring {};
    int ringIdx = 0;
    float floorDb = -80.0f, maxRisePerSample = 0.000125f;
    bool primed = false;
};
