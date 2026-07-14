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

    Digital silence is "no information": transport stop, strip-silence gaps, and
    bounce pre-roll all feed near-zero windows. Because the fall path is
    unlimited, an admitted silent window would snap the floor to the -120 dB
    epsilon instantly, and the +6 dB/s rise limit would then need ~13 s to climb
    back after playback resumes -- suppression silently dead the whole time. So
    any window (completed OR the half-window running-mean guard) whose MEAN power
    is below kSilencePower (~-90 dBFS) is discarded: it is not pushed into the
    ring and it is not allowed to pull the target down; the previous floor holds.
    Window accumulators still reset normally. If the FIRST windows are silent the
    tracker stays unprimed (floor holds its -80 dB init) until the first
    non-silent window arrives, then snaps on prime. When noise resumes -- even
    much quieter noise than before -- the unlimited fall path plus the min-of-10
    ring bring the floor down promptly (a single quieter window wins the min).

    Silence->signal boundary (leading-silence prime): a window-level guard alone
    is not enough. If LEADING silence (session load, transport zeros, bounce
    pre-roll) ends PAST the half-window point, the running-mean prime fires at
    the guard-crossing instant on a silence-DILUTED mean (zeros averaged with the
    first signal samples in the same sub-window) -- the floor primes at
    ~-90..-75 dB and the +6 dB/s rise leaves ~3-6 s of dead suppression on ~50%
    of first plays. Fix: samples are accumulated in 256-sample mini-chunks; when
    a mini-chunk completes, if its mean power is below kSilencePower the whole
    sub-window accumulator restarts (subSum = 0, subCount = 0), otherwise the
    chunk is folded in. So neither the prime nor a straddling window ever
    includes silence dilution -- the first admitted running mean after silence is
    built from (near-)pure signal, off by at most one 256-sample straddling
    chunk (~5 ms, < 0.5 dB).
*/
struct NoiseFloorTracker
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        subWindowLen = (int) (0.150 * sr);                           // 150 ms
        halfWindow   = subWindowLen / 2;                             // 75 ms guard
        maxRisePerSample = 6.0f / (float) sr;                        // +6 dB/s
        gateEnvCoeff = (float) std::exp (-1.0 / (0.010 * sr));       // 10 ms presence env
        gateTimeoutSamples = (int) (4.0 * sr);                       // 4 s forced re-admit
        reset();
    }

    void reset()
    {
        subSum = 0.0;
        subCount = 0;
        chunkSum = 0.0;
        chunkCount = 0;
        ring.fill (1.0e30f);
        ringIdx = 0;
        ringFilled = false;
        floorDb = -80.0f;
        primed = false;
        gateEnv = 0.0f;
        gatedRun = 0;
    }

    // Feed one block of band samples; returns current floor estimate (dBFS power).
    // Sample-wise and allocation-free; n == 1 (per-sample) calls are supported.
    float processBlock (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            /*  Signal-presence gate (the continuous-program fix): min-statistics
                assumes pauses re-expose the noise floor. Music has none — every
                window is program, the min-of-ring rides up onto the signal, and
                the expander then ducks the whole track. So once primed, samples
                whose 10 ms power envelope sits clearly above the current floor
                (> +kGateDb) are PROGRAM, not noise: they are excluded from the
                window statistics entirely (the floor holds). Genuinely rising
                noise still gets in two ways: (a) noise within kGateDb of the
                floor feeds normally and the +6 dB/s rise path follows it;
                (b) if the gate has been closed continuously for
                gateTimeoutSamples (~4 s, i.e. "the noise itself jumped"), we
                re-admit samples — the min-of-ring and the rise limit still
                bound how fast the estimate can climb. */
            const float xin = x[i];
            const float p0  = xin * xin;
            gateEnv = p0 + gateEnvCoeff * (gateEnv - p0);

            if (primed)
            {
                const float gateDb = 10.0f * std::log10 (gateEnv + 1.0e-12f);
                if (gateDb > floorDb + kGateDb)
                {
                    if (gatedRun < gateTimeoutSamples)
                    {
                        ++gatedRun;
                        // Program sample: contribute nothing to the statistics.
                        // Chunk/window accumulators simply pause (they count
                        // admitted samples, not wall-clock time).
                        continue;
                    }
                    // Timed out: the "signal" has been continuously above the
                    // floor for 4 s — treat it as noise that jumped and admit
                    // samples (gatedRun holds at the timeout so admission is
                    // continuous). The rise limit + min-of-ring still bound the
                    // climb, and the moment the envelope falls back within
                    // kGateDb of the floor the gate re-arms below.
                }
                else
                {
                    gatedRun = 0;   // envelope near floor again: re-arm the gate
                }
            }

            // Accumulate into a 256-sample mini-chunk first (works for n == 1 calls).
            chunkSum += (double) xin * (double) xin;
            ++chunkCount;

            if (chunkCount >= kChunkLen)
            {
                if (chunkSum / (double) chunkCount < (double) kSilencePower)
                {
                    // Silent chunk: restart the sub-window at the silence->signal
                    // boundary so no window mean is ever silence-diluted.
                    subSum = 0.0;
                    subCount = 0;
                }
                else
                {
                    subSum += chunkSum;             // fold the clean chunk in
                    subCount += chunkCount;
                }
                chunkSum = 0.0;
                chunkCount = 0;

                if (subCount >= subWindowLen)
                {
                    const float windowMean = (float) (subSum / (double) subCount);
                    if (windowMean >= kSilencePower) // silent windows carry no info: don't push
                    {
                        ring[(size_t) ringIdx] = windowMean;
                        ringIdx = (ringIdx + 1) % (int) ring.size();
                        ringFilled = true;
                    }
                    subSum = 0.0;                    // accumulators reset regardless
                    subCount = 0;
                }
            }

            // Partial (running) window mean, and whether it carries information.
            const float runningMean   = (subCount > 0) ? (float) (subSum / (double) subCount) : 0.0f;
            const bool  runningUsable = (subCount >= halfWindow) && (runningMean >= kSilencePower);

            // Do we have at least one value we trust?
            const bool haveHonest = ringFilled || runningUsable;

            if (haveHonest)
            {
                float targetPow = ringFilled ? *std::min_element (ring.begin(), ring.end())
                                             : runningMean;
                if (ringFilled && runningUsable)
                    targetPow = std::min (targetPow, runningMean);

                const float targetDb = 10.0f * std::log10 (targetPow + 1.0e-12f);

                if (! primed)
                {
                    floorDb = targetDb;             // first honest value: snap and lock
                    primed = true;
                }
                else if (targetDb < floorDb)
                {
                    floorDb = targetDb;             // fall fast
                }
                else
                {
                    floorDb = std::min (targetDb, floorDb + maxRisePerSample); // rise slow
                }
            }
            else if (! primed && runningMean >= kSilencePower)
            {
                // Priming, pre-honest, non-silent: follow the running mean directly.
                floorDb = 10.0f * std::log10 (runningMean + 1.0e-12f);
            }
            // else: silent and/or still unprimed -> hold floorDb (init or last known good).
        }
        return floorDb;
    }

    float getFloorDb() const { return floorDb; }

private:
    static constexpr float kSilencePower = 1.0e-9f;   // ~-90 dBFS mean power: treat as silence
    static constexpr int   kChunkLen = 256;           // silence-boundary detection granularity
    static constexpr float kGateDb = 15.0f;           // envelope this far above floor = program, not noise
    double sr = 48000.0;
    double subSum = 0.0, chunkSum = 0.0;
    int subWindowLen = 7200, halfWindow = 3600, subCount = 0, chunkCount = 0;
    std::array<float, 10> ring {};
    int ringIdx = 0;
    bool ringFilled = false;
    float floorDb = -80.0f, maxRisePerSample = 0.000125f;
    bool primed = false;
    float gateEnv = 0.0f, gateEnvCoeff = 0.0f;         // 10 ms presence envelope
    int gatedRun = 0, gateTimeoutSamples = 192000;     // continuous-gate counter / 4 s re-admit
};
