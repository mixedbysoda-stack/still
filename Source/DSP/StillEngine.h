#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "NoiseFloorTracker.h"
#include "ExpanderGain.h"
#include "MultibandSplitter.h"

/*
    Still's engine: 8-band LR4 split → per-band adaptive downward expansion.
    Stereo-linked (one gain per band from the max-of-channels level).
    Delta mode outputs reference − suppressed = exactly the removed material.
    Zero latency, time-domain, no FFT.
*/
class StillEngine
{
public:
    static constexpr int kBands = MultibandSplitter::kNumBands;
    static constexpr float kThresholdCeilingDb = -35.0f;   // expander may never bite above this band level

    void prepare (double sampleRate, int /*maxBlockSize*/, int numChannels)
    {
        channels = juce::jlimit (1, 2, numChannels);
        // Defensive: ALWAYS prepare both channel splitters, whatever the host
        // claimed at prepare time. If a wrapper path ever hands us more buffer
        // channels than it prepared us for (mono prepare → stereo buffers),
        // process() clamps to the buffer's real channel count and both filters
        // are in a valid prepared state — no unprocessed or dead side.
        for (auto& s : splitters) s.prepare (sampleRate);
        static constexpr float ratios[kBands] = { 2.0f, 2.0f, 1.8f, 1.6f, 1.5f, 1.5f, 1.8f, 2.0f };
        for (int b = 0; b < kBands; ++b)
        {
            trackers[(size_t) b].prepare (sampleRate);
            expanders[(size_t) b].prepare (sampleRate);
            expanders[(size_t) b].setRatio (ratios[b]);
            levelEnvCoeff = (float) std::exp (-1.0 / (0.010 * sampleRate));  // 10 ms band level env
            bandLevel[(size_t) b] = 0.0f;
        }
        meterCoeff = (float) std::exp (-1.0 / (0.100 * sampleRate));
        inEnv = removedEnv = 0.0f;
    }

    void setSuppress (float amount01)
    {
        const float a = juce::jlimit (0.0f, 1.0f, amount01);
        thresholdOffsetDb.store (0.0f + 20.0f * a, std::memory_order_relaxed);
        maxAttenDb.store (20.0f * a, std::memory_order_relaxed);
    }

    void setOutputDb (float db)    { outputGain.store (juce::Decibels::decibelsToGain (db), std::memory_order_relaxed); }
    void setDeltaMode (bool on)    { deltaMode.store (on, std::memory_order_relaxed); }

    struct Metrics { float inLevel, removedLevel, grDb; };
    Metrics getMetrics() const
    {
        return { mInLevel.load (std::memory_order_relaxed),
                 mRemovedLevel.load (std::memory_order_relaxed),
                 mGrDb.load (std::memory_order_relaxed) };
    }

    void process (juce::AudioBuffer<float>& buffer)
    {
        const int numSamples = buffer.getNumSamples();
        // Trust the buffer, not the prepare-time channel claim (see prepare()).
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        const float thrOff = thresholdOffsetDb.load (std::memory_order_relaxed);
        const float maxAtt = maxAttenDb.load (std::memory_order_relaxed);
        const float outG   = outputGain.load (std::memory_order_relaxed);
        const bool  delta  = deltaMode.load (std::memory_order_relaxed);

        float grAccum = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float bands[2][kBands] = {};
            for (int c = 0; c < numCh; ++c)
                splitters[(size_t) c].processSample (buffer.getReadPointer (c)[i], bands[c]);

            float grDbSample = 0.0f;
            float wet[2] = {}, ref[2] = {};

            for (int b = 0; b < kBands; ++b)
            {
                // stereo-linked level (10 ms power envelope of max channel)
                float mono = 0.0f;
                for (int c = 0; c < numCh; ++c) mono = juce::jmax (mono, std::abs (bands[c][b]));
                const float p = mono * mono;
                bandLevel[(size_t) b] = p + levelEnvCoeff * (bandLevel[(size_t) b] - p);
                const float levelDb = 10.0f * std::log10 (bandLevel[(size_t) b] + 1.0e-12f);

                // adaptive floor → threshold (tracker fed one sample at a time)
                const float floorDb = trackers[(size_t) b].processBlock (&mono, 1);
                /*  Threshold ceiling: a noise floor worth suppressing lives well
                    below -35 dBFS band power. If (floor + offset) ever lands
                    above the ceiling — tracker contaminated by program, absurd
                    input, whatever — clamp it. Consequence: content louder than
                    -35 dB in a band can NEVER be attenuated, which makes the
                    "plugin ducks the whole mix" failure mode structurally
                    impossible, at worst costing some aggression on very loud
                    noise beds. */
                const float thresholdDb = juce::jmin (floorDb + thrOff, kThresholdCeilingDb);
                const float g = expanders[(size_t) b].processSample (levelDb, thresholdDb, maxAtt);

                grDbSample += -20.0f * std::log10 (g + 1.0e-9f);

                for (int c = 0; c < numCh; ++c)
                {
                    ref[c] += bands[c][b];
                    wet[c] += bands[c][b] * g;
                }
            }

            for (int c = 0; c < numCh; ++c)
            {
                const float outSample = delta ? (ref[c] - wet[c]) : wet[c];
                buffer.getWritePointer (c)[i] = outSample * outG;

                if (c == 0)
                {
                    const float ip = ref[0] * ref[0];
                    const float rp = (ref[0] - wet[0]) * (ref[0] - wet[0]);
                    inEnv      = ip + meterCoeff * (inEnv - ip);
                    removedEnv = rp + meterCoeff * (removedEnv - rp);
                }
            }
            grAccum += grDbSample / (float) kBands;
        }

        mInLevel.store      (std::sqrt (inEnv),      std::memory_order_relaxed);
        mRemovedLevel.store (std::sqrt (removedEnv), std::memory_order_relaxed);
        mGrDb.store         (numSamples > 0 ? grAccum / (float) numSamples : 0.0f, std::memory_order_relaxed);
    }

private:
    int channels = 2;
    std::array<MultibandSplitter, 2> splitters;
    std::array<NoiseFloorTracker, kBands> trackers;
    std::array<ExpanderGain, kBands> expanders;
    std::array<float, kBands> bandLevel {};
    float levelEnvCoeff = 0.0f, meterCoeff = 0.0f;
    float inEnv = 0.0f, removedEnv = 0.0f;

    std::atomic<float> thresholdOffsetDb { 11.0f }, maxAttenDb { 11.0f };
    std::atomic<float> outputGain { 1.0f };
    std::atomic<bool>  deltaMode { false };
    std::atomic<float> mInLevel { 0 }, mRemovedLevel { 0 }, mGrDb { 0 };
};
