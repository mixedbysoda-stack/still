#pragma once

#include <cmath>
#include <array>
#include <algorithm>

/*
    Windowed-mean minimum-statistics noise-floor estimator (per band, mono).

    Design: accumulate MEAN power over each 150 ms sub-window; keep the last 10
    sub-window means (1.5 s memory) in a ring; the floor target is the minimum
    over those filled means PLUS the current window's running mean once it has
    seen at least half a window (75 ms) of samples. Pauses between words keep
    re-exposing the true noise floor, and the min-of-windows locks onto it.

    Why windowed MEAN (not an instantaneous/one-pole envelope minimum): Still
    feeds this tracker the per-band signal AFTER an 8-way LR4 split, i.e. a very
    narrowband signal. A narrow band (e.g. 120 Hz wide) has a long correlation
    time and few degrees of freedom, so the minimum of an instantaneous envelope
    rides the signal's deep amplitude fades all the way toward zero and latches
    the estimator near the -120 dB epsilon floor — the expander then never
    triggers. The MEAN of a 150 ms window, by contrast, has small variance even
    for a narrow band (DOF ~ 2*B*T ~ 36 -> ~+/-0.7 dB spread; the min-of-10 bias
    is only ~1-2 dB conservative), so the floor estimate stays honest on
    narrowband input. This is the "no learn step" adaptivity — no seeding, no
    envelope, just windowed means.

    Priming: before the first honest value exists (before the running mean has
    accumulated half a window and before any sub-window has completed), floorDb
    follows the running mean directly with no rate limit. At the moment the first
    honest value appears, floorDb snaps to it. After that: fall fast (target
    below floor -> snap down), rise limited to +6 dB/s so speech onsets and
    rising noise can't yank the estimate upward.
*/
struct NoiseFloorTracker
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        subWindowLen = (int) (0.150 * sr);                           // 150 ms
        halfWindow   = subWindowLen / 2;                             // 75 ms guard
        maxRisePerSample = 6.0f / (float) sr;                        // +6 dB/s
        reset();
    }

    void reset()
    {
        subSum = 0.0;
        subCount = 0;
        ring.fill (1.0e30f);
        ringIdx = 0;
        ringFilled = false;
        floorDb = -80.0f;
        primed = false;
    }

    // Feed one block of band samples; returns current floor estimate (dBFS power).
    // Sample-wise and allocation-free; n == 1 (per-sample) calls are supported.
    float processBlock (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            subSum += (double) x[i] * (double) x[i];
            ++subCount;

            if (subCount >= subWindowLen)
            {
                ring[(size_t) ringIdx] = (float) (subSum / (double) subWindowLen);
                ringIdx = (ringIdx + 1) % (int) ring.size();
                ringFilled = true;
                subSum = 0.0;
                subCount = 0;
            }

            // Do we have at least one value we trust?
            const bool runningAdmitted = (subCount >= halfWindow);
            const bool haveHonest = ringFilled || runningAdmitted;

            float targetPow;
            if (haveHonest)
            {
                targetPow = *std::min_element (ring.begin(), ring.end());
                if (runningAdmitted && subCount > 0)
                    targetPow = std::min (targetPow, (float) (subSum / (double) subCount));
            }
            else
            {
                // Priming: follow the running mean directly (may be noisy).
                targetPow = (subCount > 0) ? (float) (subSum / (double) subCount) : 0.0f;
            }

            const float targetDb = 10.0f * std::log10 (targetPow + 1.0e-12f);

            if (! primed)
            {
                floorDb = targetDb;                 // follow / snap directly
                if (haveHonest) primed = true;      // first honest value: now locked
            }
            else if (targetDb < floorDb)
            {
                floorDb = targetDb;                 // fall fast
            }
            else
            {
                floorDb = std::min (targetDb, floorDb + maxRisePerSample); // rise slow
            }
        }
        return floorDb;
    }

    float getFloorDb() const { return floorDb; }

private:
    double sr = 48000.0;
    double subSum = 0.0;
    int subWindowLen = 7200, halfWindow = 3600, subCount = 0;
    std::array<float, 10> ring {};
    int ringIdx = 0;
    bool ringFilled = false;
    float floorDb = -80.0f, maxRisePerSample = 0.000125f;
    bool primed = false;
};
