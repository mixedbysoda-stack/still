#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>

/*
    8-band zero-latency splitter. Serial LR4 tree: at stage k the running
    highpass residual is split at crossover[k] into band k (LP) and the next
    residual (HP). Because LR4 LP+HP sums to an allpass, each already-extracted
    band is then passed through allpass copies of every LATER crossover so all
    bands arrive phase-aligned and the sum reconstructs the input with flat
    magnitude (allpass overall phase). This is the JUCE MultiBandCompressor
    topology generalized to 8 bands. Time-domain, no FFT, no latency.
*/
struct MultibandSplitter
{
    static constexpr int kNumBands = 8;
    static constexpr int kNumXovers = kNumBands - 1;

    void prepare (double sampleRate)
    {
        const juce::dsp::ProcessSpec spec { sampleRate, 512, 1 };
        static constexpr float freqs[kNumXovers] = { 120.0f, 300.0f, 700.0f, 1500.0f, 3000.0f, 6000.0f, 10000.0f };

        for (int k = 0; k < kNumXovers; ++k)
        {
            splitters[(size_t) k].prepare (spec);
            splitters[(size_t) k].setType (juce::dsp::LinkwitzRileyFilterType::lowpass); // dual output used
            splitters[(size_t) k].setCutoffFrequency (freqs[k]);

            for (int j = 0; j < k; ++j)   // allpass copies of crossover k applied to bands 0..k-1
            {
                aps[(size_t) k][(size_t) j].prepare (spec);
                aps[(size_t) k][(size_t) j].setType (juce::dsp::LinkwitzRileyFilterType::allpass);
                aps[(size_t) k][(size_t) j].setCutoffFrequency (freqs[k]);
            }
        }
        reset();
    }

    void reset()
    {
        for (auto& s : splitters) s.reset();
        for (auto& row : aps) for (auto& f : row) f.reset();
    }

    void processSample (float x, float* bands)
    {
        float residual = x;
        for (int k = 0; k < kNumXovers; ++k)
        {
            float lp = 0, hp = 0;
            splitters[(size_t) k].processSample (0, residual, lp, hp);
            bands[k] = lp;
            residual = hp;
            for (int j = 0; j < k; ++j)
                bands[j] = aps[(size_t) k][(size_t) j].processSample (0, bands[j]);
        }
        bands[kNumBands - 1] = residual;
    }

private:
    std::array<juce::dsp::LinkwitzRileyFilter<float>, kNumXovers> splitters;
    std::array<std::array<juce::dsp::LinkwitzRileyFilter<float>, kNumXovers>, kNumXovers> aps;
};
