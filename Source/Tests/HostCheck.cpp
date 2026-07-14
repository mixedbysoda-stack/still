/*
    HostCheck — loads the ACTUAL built (signed) Still plugin as a host would,
    runs stereo + mono signals through it, and reports per-channel levels.
    Proves: audio passes (not muted), true L/R stereo works, mono works.
*/
#include <cstdio>
#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

static float rmsDb (const juce::AudioBuffer<float>& b, int ch, int start, int n)
{
    double acc = 0;
    for (int i = start; i < start + n; ++i) { const float s = b.getSample (ch, i); acc += (double) s * s; }
    return (float) (10.0 * std::log10 (acc / n + 1e-12));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;   // message manager for plugin loading

    const juce::String pluginPath = argc > 1 ? argv[1]
        : "/Users/soda/Desktop/Still/build/Still_artefacts/Release/VST3/Still.vst3";

    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
   #if JUCE_MAC
    fm.addFormat (new juce::AudioUnitPluginFormat());
   #endif

    juce::OwnedArray<juce::PluginDescription> descs;
    juce::KnownPluginList list;
    for (auto* f : fm.getFormats())
        list.scanAndAddFile (pluginPath, true, descs, *f);
    if (descs.isEmpty()) { std::printf ("FAIL: could not scan %s\n", pluginPath.toRawUTF8()); return 1; }

    const double sr = 48000.0; const int block = 512;

    auto runConfig = [&] (int numCh, float suppressPct) -> bool
    {
        juce::String err;
        auto plugin = fm.createPluginInstance (*descs[0], sr, block, err);
        if (!plugin) { std::printf ("FAIL: instantiate: %s\n", err.toRawUTF8()); return false; }

        auto layout = numCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        juce::AudioProcessor::BusesLayout bl;
        bl.inputBuses.add (layout); bl.outputBuses.add (layout);
        if (! plugin->setBusesLayout (bl)) { std::printf ("FAIL: %dch layout rejected\n", numCh); return false; }

        // dump the hosted parameter list once
        static bool dumped = false;
        if (! dumped)
        {
            dumped = true;
            for (auto* p : plugin->getParameters())
                std::printf ("  param[%d] '%s' = %.3f\n", p->getParameterIndex(),
                             p->getName (32).toRawUTF8(), p->getValue());
        }

        // set SUPPRESS parameter (0..100 range → normalised)
        if (suppressPct >= 0.0f)
            for (auto* p : plugin->getParameters())
                if (p->getName (32).containsIgnoreCase ("suppress"))
                    p->setValue (suppressPct / 100.0f);

        plugin->prepareToPlay (sr, block);

        // 12 s program: distinct tones per channel (L=440Hz, R=3kHz) + shared -55dB hiss.
        // First 2 s: hiss only (noise learn + suppression proof), then tones enter.
        const int total = (int) (sr * 12);
        juce::AudioBuffer<float> in (numCh, total);
        juce::Random rng (42);
        for (int i = 0; i < total; ++i)
        {
            const double t = i / sr;
            const float hiss = (rng.nextFloat() * 2.0f - 1.0f) * 0.0018f;   // ~-55dB
            const bool tonesOn = t > 2.0;
            for (int c = 0; c < numCh; ++c)
            {
                const double freq = (c == 0) ? 440.0 : 3000.0;
                const float tone = tonesOn ? 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * t) : 0.0f;
                in.setSample (c, i, tone + hiss);
            }
        }

        juce::AudioBuffer<float> out (numCh, total);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> work (numCh, block);
        for (int pos = 0; pos + block <= total; pos += block)
        {
            for (int c = 0; c < numCh; ++c) work.copyFrom (c, 0, in, c, pos, block);
            plugin->processBlock (work, midi);
            for (int c = 0; c < numCh; ++c) out.copyFrom (c, pos, work, c, 0, block);
            if (pos % ((int) sr / block * block) < block)   // ~once per second
                std::printf ("    [dbg t=%4.1fs] in-peak %.5f out-peak %.5f\n", pos / sr,
                             in.getMagnitude (0, pos, block), work.getMagnitude (0, 0, block));
        }
        plugin->releaseResources();

        // Measure: noise-only region (1-2s, after learn) and program region (6-11s).
        const int nzS = (int) sr, nzN = (int) sr;
        const int pgS = (int) (sr * 6), pgN = (int) (sr * 5);
        std::printf ("  %dch @ %3.0f%% suppress:\n", numCh, suppressPct);
        bool ok = true;
        for (int c = 0; c < numCh; ++c)
        {
            const float inNz = rmsDb (in, c, nzS, nzN),  outNz = rmsDb (out, c, nzS, nzN);
            const float inPg = rmsDb (in, c, pgS, pgN),  outPg = rmsDb (out, c, pgS, pgN);
            const float duck = inPg - outPg, cut = inNz - outNz;
            std::printf ("    ch%d (%s): program in %6.1f -> out %6.1f dB (duck %4.1f)   noise cut %4.1f dB\n",
                         c, numCh == 1 ? "mono" : (c == 0 ? "L 440Hz" : "R 3kHz"), inPg, outPg, duck, cut);
            if (duck > 1.5f) { std::printf ("    ^^ FAIL: program ducked >1.5dB\n"); ok = false; }
            if (outPg < -30.0f) { std::printf ("    ^^ FAIL: channel effectively MUTE\n"); ok = false; }
            if (suppressPct > 50.0f && cut < 4.0f) { std::printf ("    ^^ FAIL: noise not suppressed\n"); ok = false; }
        }
        if (numCh == 2)
        {
            // L must still be the 440Hz side and R the 3kHz side (no channel swap/sum)
            double c01 = 0, e0 = 0, e1 = 0;
            for (int i = pgS; i < pgS + pgN; ++i)
            { const float a = out.getSample (0, i), b = out.getSample (1, i); c01 += a*b; e0 += a*a; e1 += b*b; }
            const double corr = c01 / std::sqrt (e0 * e1 + 1e-12);
            std::printf ("    L/R correlation %.3f (distinct channels expected: |corr| << 1)\n", corr);
            if (std::abs (corr) > 0.5) { std::printf ("    ^^ FAIL: channels collapsed/summed\n"); ok = false; }
        }

        // Write render for human listening
        juce::File dir ("/Users/soda/Desktop/still-verify"); dir.createDirectory();
        juce::File wav (dir.getChildFile (juce::String ("still-") + (numCh == 1 ? "mono" : "stereo")
                        + "-s" + juce::String ((int) suppressPct) + ".wav"));
        wav.deleteFile();
        juce::WavAudioFormat fmt;
        if (auto os = wav.createOutputStream())
            if (auto* w = fmt.createWriterFor (os.release(), sr, (unsigned) numCh, 24, {}, 0))
            { std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (out, 0, total); }
        return ok;
    };

    bool all = true;
    runConfig (2, -1.0f);    // untouched defaults (what a fresh insert does)
    runConfig (2, 0.0f);     // suppress fully OFF (pure passthrough)
    all &= runConfig (2, 55.0f);
    all &= runConfig (2, 100.0f);
    all &= runConfig (1, 55.0f);
    all &= runConfig (1, 100.0f);
    std::printf (all ? "\nHOSTCHECK: ALL PASS\n" : "\nHOSTCHECK: FAILURES\n");
    return all ? 0 : 1;
}
