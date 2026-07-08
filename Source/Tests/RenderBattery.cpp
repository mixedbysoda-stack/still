#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <random>
#include <vector>
#include "DSP/StillEngine.h"

// Synthesized fixtures: voice stand-in (filtered saw bursts w/ vibrato) over three noise types.
namespace battery
{
    inline std::vector<float> voiceTrack (int n, double sr)
    {
        std::vector<float> v ((size_t) n);
        float lp = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const bool on = std::fmod (t, 0.9) < 0.45;
            const double f0 = 180.0 * (1.0 + 0.03 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * t));
            const double ph = std::fmod (t * f0, 1.0);
            const float raw = on ? 0.35f * (float) (2.0 * ph - 1.0) : 0.0f;
            lp = raw + 0.92f * (lp - raw);   // ~600Hz one-pole LP, voice-ish spectrum
            v[(size_t) i] = lp;
        }
        return v;
    }

    inline std::vector<float> hiss (int n, float gainDb)
    {
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> d (-1.0f, 1.0f);
        const float g = std::pow (10.0f, gainDb / 20.0f) * 1.732f;
        std::vector<float> v ((size_t) n);
        for (auto& s : v) s = d (rng) * g;
        return v;
    }

    inline std::vector<float> hum (int n, double sr, float gainDb)
    {
        const float g = std::pow (10.0f, gainDb / 20.0f);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            v[(size_t) i] = g * (float) (0.6 * std::sin (2 * juce::MathConstants<double>::pi * 60 * t)
                                       + 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 180 * t)
                                       + 0.1 * std::sin (2 * juce::MathConstants<double>::pi * 300 * t));
        }
        return v;
    }

    inline std::vector<float> fan (int n, float gainDb)   // pink-ish: LP-filtered white
    {
        auto w = hiss (n, gainDb + 6.0f);
        float lp = 0;
        for (auto& s : w) { lp = s + 0.95f * (lp - s); s = lp * 3.0f; }
        return w;
    }

    inline void writeWav (const juce::File& f, const std::vector<float>& data, double sr)
    {
        f.deleteFile();
        juce::WavAudioFormat fmt;
        auto stream = f.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> w (
            fmt.createWriterFor (stream.release(), sr, 1, 24, {}, 0));
        juce::AudioBuffer<float> buf (1, (int) data.size());
        std::copy (data.begin(), data.end(), buf.getWritePointer (0));
        w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    }

    inline std::vector<float> renderThrough (StillEngine& e, const std::vector<float>& in)
    {
        std::vector<float> out; out.reserve (in.size());
        juce::AudioBuffer<float> buf (1, 512);
        for (size_t i = 0; i + 512 <= in.size(); i += 512)
        {
            std::copy (in.begin() + (long) i, in.begin() + (long) i + 512, buf.getWritePointer (0));
            e.process (buf);
            out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
        }
        return out;
    }

    // RMS in dBFS of a segment.
    inline double rmsDb (const std::vector<float>& v, size_t i0, size_t i1)
    {
        double acc = 0;
        for (size_t i = i0; i < i1 && i < v.size(); ++i) acc += (double) v[i] * (double) v[i];
        const double n = (double) (i1 - i0);
        return 10.0 * std::log10 (acc / n + 1e-12);
    }

    int run(); // forward-declared here too, so this TU emits it even though nothing local calls it

    int run()
    {
        const double sr = 48000.0;
        const int n = (int) sr * 8;
        const auto dir = juce::File ("/Users/soda/Desktop/Still/test-audio");
        dir.createDirectory();

        // Voice-free evidence window: bursts are 450ms on / 450ms off, period 0.9s
        // (fmod(t,0.9) < 0.45 == on). Cycle k=4 gap runs t in [4.05, 4.50); we take
        // the LAST 0.4s of that gap, [4.10, 4.50), giving a 50ms margin past the
        // on->off transition so no burst decay tail leaks into the measurement
        // (voiceTrack's one-pole 'lp' state settles in a fraction of a millisecond
        // at coefficient 0.92 per-sample, so 50ms is enormous headroom).
        const size_t evidenceStart = (size_t) (4.10 * sr);
        const size_t evidenceEnd   = (size_t) (4.50 * sr);

        struct Fixture { const char* name; std::vector<float> noise; };
        Fixture fixtures[] = { { "hiss", hiss (n, -42.0f) },
                               { "hum",  hum  (n, sr, -38.0f) },
                               { "fan",  fan  (n, -44.0f) } };
        auto voice = voiceTrack (n, sr);

        std::printf ("\n== Listening battery: noise-only RMS (dB) evidence ==\n");
        std::printf ("Window: t=[4.10s, 4.50s) — verified voice-free (burst gap, 50ms margin)\n\n");

        for (auto& fx : fixtures)
        {
            std::vector<float> dry ((size_t) n);
            for (int i = 0; i < n; ++i) dry[(size_t) i] = voice[(size_t) i] + fx.noise[(size_t) i];
            writeWav (dir.getChildFile (juce::String (fx.name) + "-dry.wav"), dry, sr);

            const double dryDb = rmsDb (dry, evidenceStart, evidenceEnd);
            std::printf ("[%s] dry noise-floor RMS: %.2f dBFS\n", fx.name, dryDb);

            for (float s : { 0.25f, 0.55f, 0.90f })
            {
                StillEngine e; e.prepare (sr, 512, 1); e.setSuppress (s);
                auto wet = renderThrough (e, dry);
                writeWav (dir.getChildFile (juce::String (fx.name) + "-wet-" + juce::String ((int) (s * 100)) + ".wav"), wet, sr);

                const double wetDb = rmsDb (wet, evidenceStart, evidenceEnd);
                std::printf ("[%s]   wet-%d noise-floor RMS: %.2f dBFS  (reduction: %.2f dB)\n",
                             fx.name, (int) (s * 100), wetDb, dryDb - wetDb);
            }

            StillEngine ed; ed.prepare (sr, 512, 1); ed.setSuppress (0.55f); ed.setDeltaMode (true);
            writeWav (dir.getChildFile (juce::String (fx.name) + "-delta-55.wav"), renderThrough (ed, dry), sr);
        }

        std::printf ("\nRendered listening battery to %s\n", dir.getFullPathName().toRawUTF8());
        return 0;
    }
}
