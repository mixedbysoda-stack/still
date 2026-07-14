#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <juce_dsp/juce_dsp.h>
#include "DSP/StillEngine.h"
static std::vector<float> makeNoise (int n, float gainDb, unsigned seed = 7)
{
    std::mt19937 rng (seed); std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    const float g = std::pow (10.0f, gainDb / 20.0f) * 1.732f;
    std::vector<float> v ((size_t) n); for (auto& s : v) s = d (rng) * g; return v;
}
int main()
{
    const double sr = 48000.0; const int block = 512;
    for (float lvl : { -40.0f, -50.0f, -60.0f })
    {
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        auto noise = makeNoise ((int) (sr * 6), lvl);
        juce::AudioBuffer<float> buf (1, block);
        double ia = 0, oa = 0;
        for (size_t i = 0; i + (size_t) block <= noise.size(); i += (size_t) block)
        {
            std::copy (noise.begin() + (long) i, noise.begin() + (long) i + block, buf.getWritePointer (0));
            double ri = 0; for (int k = 0; k < block; ++k) ri += (double) buf.getSample (0,k)*buf.getSample (0,k);
            e.process (buf);
            double ro = 0; for (int k = 0; k < block; ++k) ro += (double) buf.getSample (0,k)*buf.getSample (0,k);
            if (i > (size_t)(3 * sr)) { ia += ri; oa += ro; }
        }
        std::printf ("noise %5.0f dB: suppression %5.2f dB   GR %4.1f\n", lvl, 10.0*std::log10 (ia/oa), e.getMetrics().grDb);
    }
    return 0;
}
