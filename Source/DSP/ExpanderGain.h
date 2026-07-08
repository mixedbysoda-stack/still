#pragma once

#include <cmath>
#include <algorithm>

/*
    Downward-expander gain computer for one band, stereo-linked (fed a mono level).
    Asymmetric smoothing: opening (gain up toward 1) is fast so speech onsets are
    never clipped; closing (attenuation) is slow so the floor fades, not gates.
*/
struct ExpanderGain
{
    void prepare (double sampleRate)
    {
        openCoeff  = (float) std::exp (-1.0 / (0.005 * sampleRate));  // 5 ms
        closeCoeff = (float) std::exp (-1.0 / (0.080 * sampleRate));  // 80 ms
        gain = 1.0f;
    }

    void setRatio (float r) { ratio = std::max (1.0f, r); }

    float processSample (float levelDb, float thresholdDb, float maxAttenDb)
    {
        float attenDb = 0.0f;
        if (levelDb < thresholdDb)
            attenDb = std::min (maxAttenDb, (thresholdDb - levelDb) * (ratio - 1.0f));

        const float target = std::pow (10.0f, -attenDb / 20.0f);
        const float coeff  = target > gain ? openCoeff : closeCoeff;
        gain = target + coeff * (gain - target);
        return gain;
    }

    float getGain() const { return gain; }

private:
    float ratio = 2.0f, gain = 1.0f;
    float openCoeff = 0.0f, closeCoeff = 0.0f;
};
