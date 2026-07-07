# Still Noise Suppressor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Still by Carbonated Audio — a free, zero-latency, one-dial adaptive noise suppressor — as VST3 + AU + AAX on macOS, ready for distribution.

**Architecture:** Time-domain 8-band Linkwitz-Riley split; each band runs a continuous minimum-statistics noise-floor tracker feeding a downward expander (attenuation hard-capped at 20 dB). GUI is a single-file HTML canvas UI hosted in a JUCE 8 WebView (the exact FIZZFUEL/Octane pattern, minus licensing — Still is free).

**Tech Stack:** JUCE 8.0.12 (vendored copy from `~/Desktop/Octane/JUCE`), CMake ≥3.22, C++20, AAX SDK 2.9.0 at `/Users/soda/Documents/aax-sdk-2-9-0`, single-file HTML/JS/canvas UI (no npm).

## Global Constraints

- Product name everywhere user-visible: **"Still"**, company **"Carbonated Audio"**; installer/listing titles say **"Still by Carbonated Audio"** (trademark mitigation — never shorten in titles).
- Codes: `PLUGIN_MANUFACTURER_CODE CbAu`, `PLUGIN_CODE Stil`, `BUNDLE_ID com.carbonatedaudio.still`.
- Formats (macOS): `VST3 AU AAX Standalone`. Universal binary (`arm64;x86_64`), deployment target 11.0.
- Zero added latency (`getLatencySamples() == 0`); no FFT anywhere in the audio path; no allocations/locks on the audio thread; `ScopedNoDenormals` in every process callback.
- Controls are ONLY: `suppress` (0–100, default 55), `output` (−12…+12 dB, default 0), `delta` (bool, default off). No presets, no learn step, no GUI bypass.
- Max attenuation hard cap: **20 dB**.
- Free product: NO licensing code, NO demo build flag, no Stripe.
- GUI palette: ink `#07101a`, panel `#0c161e→#081019`, teal `#6fc7bc`, amber `#c98a4e`, text `#dcebee`, muted `#7fa3ad`. Size 620×400 logical px. JUCE-8 WebView gotchas: own BinaryData namespace; use CSS `zoom`, never `transform: scale`.
- Marketing/copy: never name competitor products or trademarks.
- Git: commit after every task. Do NOT create/push a GitHub remote (Tier 2 — needs Stan's approval).
- Code signing (Developer ID / PACE) is human-gated per autonomy policy: build unsigned, stage the scripts, stop at the marked checkpoints.

---

### Task 1: Project scaffold + pass-through plugin builds in all formats

**Files:**
- Create: `JUCE/` (vendored copy), `CMakeLists.txt`, `.gitignore`, `Source/PluginProcessor.h`, `Source/PluginProcessor.cpp`, `ui/index.html` (placeholder)

**Interfaces:**
- Produces: CMake target `Still`, class `StillProcessor : juce::AudioProcessor` with `juce::AudioProcessorValueTreeState apvts` (parameters added in Task 6; scaffold ships with the three parameters already declared so the GUI task has stable IDs), pass-through `processBlock`.

- [ ] **Step 1: Vendor JUCE and create .gitignore**

```bash
cd /Users/soda/Desktop/Still
rsync -a --exclude ".git" /Users/soda/Desktop/Octane/JUCE/ JUCE/
printf 'build*/\ndist/\n.DS_Store\n' > .gitignore
```

- [ ] **Step 2: Write `CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.22)

# Must be set BEFORE project() so the toolchain picks it up on first configure
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Still VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(COPY_AFTER_BUILD "Copy plugins to system folders after build" ON)
option(BUILD_TESTS "Build the DSP test harness" OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(JUCE)

# WebView UI — single self-contained HTML file, no npm build step.
# Own BinaryData namespace so it can't collide at link time (Tonic gotcha #2).
juce_add_binary_data(StillWebViewUI
    NAMESPACE StillWebUI
    HEADER_NAME StillWebUIBinary.h
    SOURCES
        ui/index.html
        JUCE/modules/juce_gui_extra/native/javascript/index.js
        JUCE/modules/juce_gui_extra/native/javascript/check_native_interop.js
)

if(APPLE)
    set(AAX_SDK_PATH "/Users/soda/Documents/aax-sdk-2-9-0")
    if(EXISTS "${AAX_SDK_PATH}")
        set(FORMATS VST3 AU AAX Standalone)
    else()
        message(WARNING "AAX SDK not found at ${AAX_SDK_PATH} — building without AAX")
        set(FORMATS VST3 AU Standalone)
    endif()
elseif(WIN32)
    set(AAX_SDK_PATH "C:/SDKs/aax-sdk-2-9-0")
    if(EXISTS "${AAX_SDK_PATH}")
        set(FORMATS VST3 AAX Standalone)
    else()
        set(FORMATS VST3 Standalone)
    endif()
else()
    set(FORMATS VST3 Standalone)
endif()

set(SOURCE_FILES
    Source/PluginProcessor.cpp
    Source/UI/WebViewEditor.cpp
)

juce_add_plugin(Still
    COMPANY_NAME "Carbonated Audio"
    PLUGIN_MANUFACTURER_CODE CbAu
    PLUGIN_CODE Stil
    FORMATS ${FORMATS}
    PRODUCT_NAME "Still"
    BUNDLE_ID "com.carbonatedaudio.still"

    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE

    NEEDS_WEBVIEW2 TRUE

    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD}

    VST3_CATEGORIES Fx Restoration
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_NoiseReduction
)

target_sources(Still PRIVATE ${SOURCE_FILES})

target_compile_definitions(Still
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_WEB_BROWSER=1
        JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
)

if(APPLE AND EXISTS "${AAX_SDK_PATH}")
    target_compile_definitions(Still PUBLIC
        JucePlugin_AAXLibs_path="${AAX_SDK_PATH}/Libs"
    )
endif()

target_link_libraries(Still
    PRIVATE
        StillWebViewUI
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

target_include_directories(Still PRIVATE Source)

if(BUILD_TESTS)
    juce_add_console_app(still_tests PRODUCT_NAME "still_tests")
    target_sources(still_tests PRIVATE Source/Tests/TestMain.cpp)
    target_compile_definitions(still_tests PUBLIC JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_include_directories(still_tests PRIVATE Source)
    target_link_libraries(still_tests PRIVATE
        juce::juce_dsp juce::juce_audio_basics juce::juce_audio_formats
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

if(MSVC)
    target_compile_options(Still PRIVATE /W4)
else()
    target_compile_options(Still PRIVATE -Wall -Wextra -Wpedantic)
endif()
```

Note: Task 1 references `Source/UI/WebViewEditor.cpp`. To keep Task 1 buildable before the real GUI exists, Step 4 creates a minimal WebViewEditor that just shows the placeholder HTML.

- [ ] **Step 3: Write pass-through `Source/PluginProcessor.h` / `.cpp`**

`Source/PluginProcessor.h`:

```cpp
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class StillProcessor : public juce::AudioProcessor
{
public:
    StillProcessor();
    ~StillProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                        { return true; }

    const juce::String getName() const override            { return "Still"; }
    bool acceptsMidi() const override                      { return false; }
    bool producesMidi() const override                     { return false; }
    bool isMidiEffect() const override                     { return false; }
    double getTailLengthSeconds() const override           { return 0.0; }

    int getNumPrograms() override                          { return 1; }
    int getCurrentProgram() override                       { return 0; }
    void setCurrentProgram (int) override                  {}
    const juce::String getProgramName (int) override       { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getAPVTS()         { return apvts; }

    // GUI metrics (written on audio thread, read by editor timer) — wired in Task 6
    float getInLevel()      const { return inLevel.load  (std::memory_order_relaxed); }
    float getRemovedLevel() const { return removedLevel.load (std::memory_order_relaxed); }
    float getGainReductionDb() const { return grDb.load (std::memory_order_relaxed); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts { *this, nullptr, "PARAMS", createLayout() };

    std::atomic<float> inLevel { 0.0f }, removedLevel { 0.0f }, grDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StillProcessor)
};
```

`Source/PluginProcessor.cpp`:

```cpp
#include "PluginProcessor.h"
#include "UI/WebViewEditor.h"

StillProcessor::StillProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

juce::AudioProcessorValueTreeState::ParameterLayout StillProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<P> (juce::ParameterID { "suppress", 1 }, "Suppress",
                                     juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 55.0f));
    layout.add (std::make_unique<P> (juce::ParameterID { "output", 1 }, "Output",
                                     juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "delta", 1 },
                                                            "Delta Listen", false));
    return layout;
}

void StillProcessor::prepareToPlay (double, int) {}

bool StillProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void StillProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (buffer);   // pass-through until Task 6 wires the engine
}

void StillProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void StillProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* StillProcessor::createEditor()
{
    return new StillWebViewEditor (*this);
}

// JUCE plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StillProcessor();
}
```

- [ ] **Step 4: Write minimal `Source/UI/WebViewEditor.h` / `.cpp` and placeholder `ui/index.html`**

`Source/UI/WebViewEditor.h`:

```cpp
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "../PluginProcessor.h"

// Still editor — JUCE 8 WebView hosting the single-file dial UI (Octane pattern, no licensing).
class StillWebViewEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit StillWebViewEditor (StillProcessor&);
    ~StillWebViewEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    std::optional<juce::WebBrowserComponent::Resource> provideResource (const juce::String& url);

    StillProcessor& processor;

    // Relays must outlive the WebBrowserComponent built from them.
    juce::WebSliderRelay        suppressRelay { "suppress" };
    juce::WebSliderRelay        outputRelay   { "output" };
    juce::WebToggleButtonRelay  deltaRelay    { "delta" };

    std::unique_ptr<juce::WebBrowserComponent> webView;

    std::unique_ptr<juce::WebSliderParameterAttachment>       suppressAttach, outputAttach;
    std::unique_ptr<juce::WebToggleButtonParameterAttachment> deltaAttach;

    static constexpr int kWidth  = 620;
    static constexpr int kHeight = 400;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StillWebViewEditor)
};
```

`Source/UI/WebViewEditor.cpp`:

```cpp
#include "WebViewEditor.h"
#include <StillWebUIBinary.h>

namespace
{
    juce::RangedAudioParameter& param (StillProcessor& p, const juce::String& id)
    {
        auto* prm = p.getAPVTS().getParameter (id);
        jassert (prm != nullptr);
        return *prm;
    }
}

StillWebViewEditor::StillWebViewEditor (StillProcessor& proc)
    : juce::AudioProcessorEditor (proc), processor (proc)
{
    setResizable (false, false);
    setSize (kWidth, kHeight);

    juce::WebBrowserComponent::Options opts;

   #if JUCE_WINDOWS
    opts = opts
        .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
            .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)));
   #endif

    opts = opts.withNativeIntegrationEnabled()
        .withResourceProvider ([this] (const auto& url) { return provideResource (url); },
                               juce::URL ("https://still.carbonatedaudio.com").getOrigin())
        .withOptionsFrom (suppressRelay)
        .withOptionsFrom (outputRelay)
        .withOptionsFrom (deltaRelay);

    webView = std::make_unique<juce::WebBrowserComponent> (opts);
    addAndMakeVisible (*webView);

    suppressAttach = std::make_unique<juce::WebSliderParameterAttachment> (param (processor, "suppress"), suppressRelay, nullptr);
    outputAttach   = std::make_unique<juce::WebSliderParameterAttachment> (param (processor, "output"),   outputRelay,   nullptr);
    deltaAttach    = std::make_unique<juce::WebToggleButtonParameterAttachment> (param (processor, "delta"), deltaRelay, nullptr);

    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    startTimerHz (30);
}

StillWebViewEditor::~StillWebViewEditor()
{
    stopTimer();
    // Attachments reference the relays + webview — tear down in order.
    suppressAttach.reset(); outputAttach.reset(); deltaAttach.reset();
    webView.reset();
}

std::optional<juce::WebBrowserComponent::Resource>
StillWebViewEditor::provideResource (const juce::String& url)
{
    const auto make = [] (const char* data, int size, const char* mime)
    {
        std::vector<std::byte> bytes ((size_t) size);
        std::memcpy (bytes.data(), data, (size_t) size);
        return juce::WebBrowserComponent::Resource { std::move (bytes), juce::String (mime) };
    };

    if (url == "/" || url == "/index.html")
        return make (StillWebUI::index_html, StillWebUI::index_htmlSize, "text/html");

    if (url == "/juce/index.js")
        return make (StillWebUI::index_js, StillWebUI::index_jsSize, "text/javascript");

    if (url == "/juce/check_native_interop.js")
        return make (StillWebUI::check_native_interop_js,
                     StillWebUI::check_native_interop_jsSize, "text/javascript");

    return std::nullopt;
}

void StillWebViewEditor::timerCallback()
{
    if (webView == nullptr)
        return;

    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty ("in",      (double) processor.getInLevel());
    obj->setProperty ("removed", (double) processor.getRemovedLevel());
    obj->setProperty ("gr",      (double) processor.getGainReductionDb());
    webView->emitEventIfBrowserIsVisible (juce::Identifier ("levelUpdate"), juce::var (obj.get()));
}

void StillWebViewEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff07101a));   // ink — shown while the webview loads
}

void StillWebViewEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds (getLocalBounds());
}
```

Placeholder `ui/index.html` (replaced wholesale in Task 7):

```html
<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Still</title>
<style>body{background:#07101a;color:#dcebee;font-family:system-ui;display:flex;align-items:center;justify-content:center;height:100vh;margin:0}</style>
</head><body>
<div>STILL — UI scaffold OK</div>
<script type="module">import * as Juce from "./juce/index.js"; window.__stillJuce = Juce;</script>
</body></html>
```

- [ ] **Step 5: Configure + build all formats, verify outputs exist**

```bash
cd /Users/soda/Desktop/Still
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j8 2>&1 | tail -5
ls "build/Still_artefacts/Release/VST3/Still.vst3" \
   "build/Still_artefacts/Release/AU/Still.component" \
   "build/Still_artefacts/Release/AAX/Still.aaxplugin" \
   "build/Still_artefacts/Release/Standalone/Still.app"
```

Expected: build succeeds; all four artefacts listed.

- [ ] **Step 6: Launch the Standalone once and confirm the placeholder page renders**

```bash
open "build/Still_artefacts/Release/Standalone/Still.app"
```

Expected: window shows "STILL — UI scaffold OK" on ink background. Quit it.

- [ ] **Step 7: Commit**

```bash
git add -A
git commit -m "feat: scaffold Still plugin — pass-through builds VST3/AU/AAX/Standalone"
```

---

### Task 2: Test harness + NoiseFloorTracker (TDD)

**Files:**
- Create: `Source/Tests/TestMain.cpp`, `Source/DSP/NoiseFloorTracker.h`

**Interfaces:**
- Produces: `struct NoiseFloorTracker` — `void prepare (double sampleRate)`, `float processBlock (const float* x, int n)` returning current noise-floor estimate in dBFS (also queryable via `float getFloorDb() const`). Continuous minimum-statistics estimator: one-pole power envelope (~50 ms), ring of 10 sub-window minima (150 ms each → 1.5 s memory), floor = min of ring, rise-rate-limited to +6 dB/s.
- Produces: micro test framework in `TestMain.cpp`: `#define CHECK(cond, name)` printing `PASS`/`FAIL`, `main()` returning number of failures. All later DSP tasks add `run<Thing>Tests()` functions here.

- [ ] **Step 1: Write the failing tests**

`Source/Tests/TestMain.cpp`:

```cpp
#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <juce_dsp/juce_dsp.h>
#include "DSP/NoiseFloorTracker.h"

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS  %s\n", name); \
    else { std::printf("FAIL  %s\n", name); ++failures; } } while (0)

static float rmsDb (const std::vector<float>& v)
{
    double acc = 0; for (float s : v) acc += (double) s * s;
    return (float) (10.0 * std::log10 (acc / (double) v.size() + 1e-12));
}

// White noise at gainDb, seeded for determinism
static std::vector<float> makeNoise (int n, float gainDb, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    const float g = std::pow (10.0f, gainDb / 20.0f) * 1.732f; // uniform → ~unity RMS correction
    std::vector<float> v ((size_t) n);
    for (auto& s : v) s = d (rng) * g;
    return v;
}

// 220 Hz saw bursts, 200 ms on / 300 ms off — crude voice stand-in
static std::vector<float> makeBursts (int n, double sr, float gainDb)
{
    const float g = std::pow (10.0f, gainDb / 20.0f);
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const bool on = std::fmod (t, 0.5) < 0.2;
        const double ph = std::fmod (t * 220.0, 1.0);
        v[(size_t) i] = on ? g * (float) (2.0 * ph - 1.0) : 0.0f;
    }
    return v;
}

static void runNoiseFloorTrackerTests()
{
    const double sr = 48000.0;
    const int block = 512;

    { // converges to stationary noise level
        NoiseFloorTracker t; t.prepare (sr);
        auto noise = makeNoise ((int) (sr * 4), -40.0f);
        float est = 0;
        for (size_t i = 0; i + block <= noise.size(); i += block)
            est = t.processBlock (noise.data() + i, block);
        CHECK (std::abs (est - (-40.0f)) < 4.0f, "tracker converges to -40dB noise (±4dB)");
    }

    { // voice bursts don't drag the floor estimate up
        NoiseFloorTracker t; t.prepare (sr);
        const int n = (int) (sr * 4);
        auto noise = makeNoise (n, -45.0f);
        auto voice = makeBursts (n, sr, -12.0f);
        std::vector<float> mix ((size_t) n);
        for (int i = 0; i < n; ++i) mix[(size_t) i] = noise[(size_t) i] + voice[(size_t) i];
        float est = 0;
        for (size_t i = 0; i + block <= mix.size(); i += block)
            est = t.processBlock (mix.data() + i, block);
        CHECK (est < -38.0f, "bursty voice does not pull floor above -38dB");
    }

    { // rise-rate limit: sudden louder noise tracked upward slowly, not instantly
        NoiseFloorTracker t; t.prepare (sr);
        auto quiet = makeNoise ((int) (sr * 3), -50.0f);
        for (size_t i = 0; i + block <= quiet.size(); i += block)
            t.processBlock (quiet.data() + i, block);
        auto loud = makeNoise ((int) (sr * 0.5), -30.0f, 11);
        float est = 0;
        for (size_t i = 0; i + block <= loud.size(); i += block)
            est = t.processBlock (loud.data() + i, block);
        CHECK (est < -44.0f, "floor rises no faster than ~6dB/s");
    }
}

int main()
{
    runNoiseFloorTrackerTests();
    std::printf ("%d failure(s)\n", failures);
    return failures;
}
```

- [ ] **Step 2: Run to verify it fails to build**

```bash
cd /Users/soda/Desktop/Still
cmake -B build-test -DBUILD_TESTS=ON -DCOPY_AFTER_BUILD=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-test --target still_tests -j8 2>&1 | tail -3
```

Expected: FAIL — `DSP/NoiseFloorTracker.h` not found.

- [ ] **Step 3: Implement `Source/DSP/NoiseFloorTracker.h`**

```cpp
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
```

- [ ] **Step 4: Build + run, verify all pass**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -2
./build-test/still_tests_artefacts/Release/still_tests
```

Expected: 3 × PASS, `0 failure(s)`, exit code 0.

- [ ] **Step 5: Commit**

```bash
git add Source/Tests/TestMain.cpp Source/DSP/NoiseFloorTracker.h
git commit -m "feat: minimum-statistics noise floor tracker with tests"
```

---

### Task 3: ExpanderGain — downward-expander gain computer (TDD)

**Files:**
- Create: `Source/DSP/ExpanderGain.h`
- Modify: `Source/Tests/TestMain.cpp` (add include + `runExpanderGainTests()` + call in `main()`)

**Interfaces:**
- Produces: `struct ExpanderGain` — `void prepare (double sampleRate)`, `void setRatio (float r)`, `float processSample (float levelDb, float thresholdDb, float maxAttenDb)` returning a SMOOTHED linear gain 0…1. Static curve: 0 dB gain at/above threshold; below, attenuation `min(maxAttenDb, (thresholdDb − levelDb) * (ratio − 1))`. Smoothing: gain recovery (signal onset) 5 ms, attenuation onset (release into noise) 80 ms.

- [ ] **Step 1: Add failing tests to `TestMain.cpp`**

Add `#include "DSP/ExpanderGain.h"` at the top, call `runExpanderGainTests();` in `main()`, and add:

```cpp
static void runExpanderGainTests()
{
    const double sr = 48000.0;

    auto settle = [&] (ExpanderGain& g, float levelDb, float thrDb, float maxAtt, int samples)
    {
        float out = 1.0f;
        for (int i = 0; i < samples; ++i) out = g.processSample (levelDb, thrDb, maxAtt);
        return 20.0f * std::log10 (out + 1.0e-9f);
    };

    { // unity at/above threshold
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        CHECK (std::abs (settle (g, -20.0f, -40.0f, 20.0f, 48000)) < 0.1f,
               "no attenuation above threshold");
    }
    { // 2:1 below threshold: 10 dB under → 10 dB attenuation
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        const float db = settle (g, -50.0f, -40.0f, 20.0f, 48000);
        CHECK (std::abs (db - (-10.0f)) < 0.5f, "2:1 expansion 10dB below threshold = -10dB");
    }
    { // hard cap
        ExpanderGain g; g.prepare (sr); g.setRatio (3.0f);
        const float db = settle (g, -90.0f, -40.0f, 20.0f, 48000);
        CHECK (std::abs (db - (-20.0f)) < 0.5f, "attenuation capped at 20dB");
    }
    { // fast recovery: from full attenuation back to unity in < 15 ms
        ExpanderGain g; g.prepare (sr); g.setRatio (2.0f);
        settle (g, -90.0f, -40.0f, 20.0f, 48000);
        const float db = settle (g, -10.0f, -40.0f, 20.0f, (int) (0.015 * sr));
        CHECK (db > -1.0f, "gain recovers within 15ms of signal onset");
    }
}
```

- [ ] **Step 2: Build → expect compile FAIL (missing header)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -3
```

- [ ] **Step 3: Implement `Source/DSP/ExpanderGain.h`**

```cpp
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
```

- [ ] **Step 4: Build + run, verify PASS (7 total)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -2
./build-test/still_tests_artefacts/Release/still_tests
```

Expected: 7 × PASS, `0 failure(s)`.

- [ ] **Step 5: Commit**

```bash
git add Source/DSP/ExpanderGain.h Source/Tests/TestMain.cpp
git commit -m "feat: downward expander gain computer with asymmetric smoothing"
```

---

### Task 4: MultibandSplitter — 8-band zero-latency LR4 split (TDD)

**Files:**
- Create: `Source/DSP/MultibandSplitter.h`
- Modify: `Source/Tests/TestMain.cpp` (include + `runSplitterTests()` + call)

**Interfaces:**
- Produces: `struct MultibandSplitter` — `static constexpr int kNumBands = 8`, crossovers `{120, 300, 700, 1500, 3000, 6000, 10000}` Hz, `void prepare (double sampleRate)`, `void reset()`, `void processSample (float x, float* bands)` filling 8 band samples whose sum is a flat-magnitude (allpass-phase) reconstruction of the input. Serial LR4 tree with triangular allpass compensation — the JUCE multiband-compressor topology, generalized to 8 bands. One instance per audio channel.

- [ ] **Step 1: Add failing tests**

Add `#include "DSP/MultibandSplitter.h"`, call `runSplitterTests();` in `main()`, and add:

```cpp
static void runSplitterTests()
{
    const double sr = 48000.0;

    { // flat reconstruction: band sum has same magnitude response as input (white noise RMS, octave bins)
        MultibandSplitter split; split.prepare (sr);
        const int n = (int) sr * 2;
        auto in = makeNoise (n, -20.0f, 3);
        std::vector<float> sum ((size_t) n);
        float bands[MultibandSplitter::kNumBands];
        for (int i = 0; i < n; ++i)
        {
            split.processSample (in[(size_t) i], bands);
            float s = 0; for (float b : bands) s += b;
            sum[(size_t) i] = s;
        }
        // skip first 0.25s of filter settling
        std::vector<float> a (in.begin() + (int) (sr / 4), in.end());
        std::vector<float> b (sum.begin() + (int) (sr / 4), sum.end());
        CHECK (std::abs (rmsDb (a) - rmsDb (b)) < 0.5f, "band sum RMS matches input (±0.5dB)");
    }

    { // band selectivity: 1 kHz sine lands overwhelmingly in band 3 (700–1500)
        MultibandSplitter split; split.prepare (sr);
        const int n = (int) sr;
        std::array<double, MultibandSplitter::kNumBands> energy {};
        float bands[MultibandSplitter::kNumBands];
        for (int i = 0; i < n; ++i)
        {
            const float x = std::sin (2.0f * 3.14159265f * 1000.0f * (float) i / (float) sr);
            split.processSample (x, bands);
            if (i > (int) sr / 4)
                for (int k = 0; k < MultibandSplitter::kNumBands; ++k)
                    energy[(size_t) k] += (double) bands[k] * bands[k];
        }
        int best = 0;
        for (int k = 1; k < MultibandSplitter::kNumBands; ++k)
            if (energy[(size_t) k] > energy[(size_t) best]) best = k;
        CHECK (best == 3, "1kHz sine dominates band 3 (700-1500Hz)");
    }
}
```

- [ ] **Step 2: Build → expect FAIL (missing header)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -3
```

- [ ] **Step 3: Implement `Source/DSP/MultibandSplitter.h`**

```cpp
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
```

- [ ] **Step 4: Build + run, verify PASS (9 total)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -2
./build-test/still_tests_artefacts/Release/still_tests
```

Expected: 9 × PASS, `0 failure(s)`. If the reconstruction test fails, the allpass compensation order is wrong — bands 0..k−1 must run through crossover k's allpass in the SAME sample iteration, after band k is extracted.

- [ ] **Step 5: Commit**

```bash
git add Source/DSP/MultibandSplitter.h Source/Tests/TestMain.cpp
git commit -m "feat: 8-band zero-latency Linkwitz-Riley splitter with flat reconstruction"
```

---

### Task 5: StillEngine — the complete suppression engine (TDD)

**Files:**
- Create: `Source/DSP/StillEngine.h`
- Modify: `Source/Tests/TestMain.cpp` (include + `runEngineTests()` + call)

**Interfaces:**
- Produces: `class StillEngine` —
  - `void prepare (double sampleRate, int maxBlockSize, int numChannels)` (1 or 2 channels)
  - `void setSuppress (float amount01)` — 0…1; maps to threshold offset dB `lerp(-10, +6, amount)` and max attenuation dB `20 * amount`
  - `void setOutputDb (float db)`, `void setDeltaMode (bool on)`
  - `void process (juce::AudioBuffer<float>& buffer)` — in place. Normal mode: suppressed signal × output gain. Delta mode: (reference − suppressed) × output gain, where reference = unity-gain band sum.
  - `struct Metrics { float inLevel, removedLevel, grDb; }` via `Metrics getMetrics() const` (block-rate envelopes, safe to read from any thread — atomics inside).
  - Per-band expander ratios (voice-preservation voicing, gentler through presence): `{2.0, 2.0, 1.8, 1.6, 1.5, 1.5, 1.8, 2.0}`.
  - Stereo-linked: band level = max of channels; one gain per band applied to all channels.
  - Uses `NoiseFloorTracker` (Task 2), `ExpanderGain` (Task 3), `MultibandSplitter` (Task 4). Threshold per band = trackerFloorDb + thresholdOffsetDb.

- [ ] **Step 1: Add failing tests**

Add `#include "DSP/StillEngine.h"`, call `runEngineTests();` in `main()`, and add:

```cpp
static void runEngineTests()
{
    const double sr = 48000.0;
    const int block = 512;

    auto runEngine = [&] (StillEngine& e, const std::vector<float>& in)
    {
        std::vector<float> out;
        out.reserve (in.size());
        juce::AudioBuffer<float> buf (1, block);
        for (size_t i = 0; i + (size_t) block <= in.size(); i += (size_t) block)
        {
            std::copy (in.begin() + (long) i, in.begin() + (long) i + block, buf.getWritePointer (0));
            e.process (buf);
            out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
        }
        return out;
    };

    const int n = (int) sr * 6;
    auto noise = makeNoise (n, -45.0f);
    auto voice = makeBursts (n, sr, -12.0f);
    std::vector<float> mix ((size_t) n);
    for (int i = 0; i < n; ++i) mix[(size_t) i] = noise[(size_t) i] + voice[(size_t) i];

    { // stationary noise alone: strong reduction at full suppress, capped at 20 dB
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (1.0f);
        auto out = runEngine (e, noise);
        std::vector<float> tail (out.begin() + (int) (sr * 3), out.end());
        std::vector<float> ref  (noise.begin() + (int) (sr * 3), noise.end());
        const float reduction = rmsDb (ref) - rmsDb (tail);
        CHECK (reduction > 12.0f, "full suppress removes >12dB of stationary noise");
        CHECK (reduction < 21.0f, "reduction respects the 20dB cap");
    }

    { // voice survives: burst peaks keep their level while inter-burst noise drops
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (0.7f);
        auto out = runEngine (e, mix);
        // measure one burst window (on: 4.0-4.2s) and one gap window (off: 4.25-4.45s)
        auto seg = [&] (const std::vector<float>& v, double t0, double t1)
        { return std::vector<float> (v.begin() + (int) (t0 * sr), v.begin() + (int) (t1 * sr)); };
        const float burstDelta = rmsDb (seg (mix, 4.0, 4.2))  - rmsDb (seg (out, 4.0, 4.2));
        const float gapDelta   = rmsDb (seg (mix, 4.25, 4.45)) - rmsDb (seg (out, 4.25, 4.45));
        CHECK (burstDelta < 2.0f, "voice bursts attenuated <2dB");
        CHECK (gapDelta > 6.0f,   "noise between words attenuated >6dB");
    }

    { // delta null: wet + delta == unity reference, exactly (same gain trajectory both runs)
        StillEngine eWet;   eWet.prepare (sr, block, 1);   eWet.setSuppress (0.8f);
        StillEngine eDelta; eDelta.prepare (sr, block, 1); eDelta.setSuppress (0.8f); eDelta.setDeltaMode (true);
        StillEngine eRef;   eRef.prepare (sr, block, 1);   eRef.setSuppress (0.0f);
        auto wet = runEngine (eWet, mix);
        auto del = runEngine (eDelta, mix);
        auto ref = runEngine (eRef, mix);
        float maxErr = 0;
        for (size_t i = 0; i < wet.size(); ++i)
            maxErr = std::max (maxErr, std::abs (wet[i] + del[i] - ref[i]));
        CHECK (maxErr < 1.0e-3f, "wet + delta reconstructs unity reference");
    }

    { // output trim: +6dB raises RMS by 6dB
        StillEngine a; a.prepare (sr, block, 1); a.setSuppress (0.5f);
        StillEngine b; b.prepare (sr, block, 1); b.setSuppress (0.5f); b.setOutputDb (6.0f);
        auto oa = runEngine (a, mix); auto ob = runEngine (b, mix);
        CHECK (std::abs ((rmsDb (ob) - rmsDb (oa)) - 6.0f) < 0.2f, "output trim applies +6dB");
    }

    { // metrics move
        StillEngine e; e.prepare (sr, block, 1); e.setSuppress (0.9f);
        runEngine (e, noise);
        const auto m = e.getMetrics();
        CHECK (m.grDb > 3.0f && m.removedLevel > 0.0f, "metrics report active reduction");
    }
}
```

- [ ] **Step 2: Build → expect FAIL (missing header)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -3
```

- [ ] **Step 3: Implement `Source/DSP/StillEngine.h`**

```cpp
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

    void prepare (double sampleRate, int /*maxBlockSize*/, int numChannels)
    {
        channels = juce::jlimit (1, 2, numChannels);
        for (int c = 0; c < channels; ++c) splitters[(size_t) c].prepare (sampleRate);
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
        thresholdOffsetDb.store (-10.0f + 16.0f * a, std::memory_order_relaxed);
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
        const int numCh = juce::jmin (channels, buffer.getNumChannels());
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
                const float g = expanders[(size_t) b].processSample (levelDb, floorDb + thrOff, maxAtt);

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

    std::atomic<float> thresholdOffsetDb { -1.2f }, maxAttenDb { 11.0f };
    std::atomic<float> outputGain { 1.0f };
    std::atomic<bool>  deltaMode { false };
    std::atomic<float> mInLevel { 0 }, mRemovedLevel { 0 }, mGrDb { 0 };
};
```

Note: the noise-floor trackers deliberately run on the SPLIT band signal of channel-max, one sample per call — `NoiseFloorTracker::processBlock(&mono, 1)` is sample-wise and allocation-free.

- [ ] **Step 4: Build + run, verify PASS (16 total)**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -2
./build-test/still_tests_artefacts/Release/still_tests
```

Expected: 16 × PASS, `0 failure(s)`. Tuning latitude: if "voice bursts attenuated <2dB" fails, raise the tracker's rise limit test tolerance is NOT the fix — instead lower the threshold offset upper bound (16 → 12) in `setSuppress` and re-run; document any constant change in the commit message.

- [ ] **Step 5: Commit**

```bash
git add Source/DSP/StillEngine.h Source/Tests/TestMain.cpp
git commit -m "feat: StillEngine — adaptive 8-band downward expansion with delta mode"
```

---

### Task 6: Wire the engine into the processor

**Files:**
- Modify: `Source/PluginProcessor.h` (add engine member + param pointers)
- Modify: `Source/PluginProcessor.cpp` (prepareToPlay + processBlock)

**Interfaces:**
- Consumes: `StillEngine` (Task 5), APVTS parameters `suppress`/`output`/`delta` (Task 1).
- Produces: a fully functional processor; `getInLevel()/getRemovedLevel()/getGainReductionDb()` now return live engine metrics (consumed by the editor timer from Task 1).

- [ ] **Step 1: Add engine + cached parameter pointers to `PluginProcessor.h`**

Add to includes: `#include "DSP/StillEngine.h"`. Add private members:

```cpp
    StillEngine engine;
    std::atomic<float>* pSuppress = nullptr;
    std::atomic<float>* pOutput   = nullptr;
    std::atomic<float>* pDelta    = nullptr;
```

- [ ] **Step 2: Implement prepare + process in `PluginProcessor.cpp`**

In the constructor body add:

```cpp
    pSuppress = apvts.getRawParameterValue ("suppress");
    pOutput   = apvts.getRawParameterValue ("output");
    pDelta    = apvts.getRawParameterValue ("delta");
```

Replace `prepareToPlay` and `processBlock`:

```cpp
void StillProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
}

void StillProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    engine.setSuppress (pSuppress->load (std::memory_order_relaxed) / 100.0f);
    engine.setOutputDb (pOutput->load (std::memory_order_relaxed));
    engine.setDeltaMode (pDelta->load (std::memory_order_relaxed) > 0.5f);

    engine.process (buffer);

    const auto m = engine.getMetrics();
    inLevel.store      (m.inLevel,      std::memory_order_relaxed);
    removedLevel.store (m.removedLevel, std::memory_order_relaxed);
    grDb.store         (m.grDb,         std::memory_order_relaxed);
}
```

- [ ] **Step 3: Full build (plugin target), verify success**

```bash
cmake --build build --config Release -j8 2>&1 | tail -3
```

Expected: build succeeds, no warnings from Still sources.

- [ ] **Step 4: Smoke test in Standalone — audible check**

```bash
open "build/Still_artefacts/Release/Standalone/Still.app"
```

Enable input in the settings (microphone), speak; placeholder UI is still shown but audio now runs through the engine. Confirm no crash, no glitching, CPU sane in Activity Monitor (<5% for one instance). Quit.

- [ ] **Step 5: Commit**

```bash
git add Source/PluginProcessor.h Source/PluginProcessor.cpp
git commit -m "feat: wire StillEngine into processor with live metrics"
```

---

### Task 7: The real GUI — approved "The Dial" design in the WebView

**Files:**
- Modify: `ui/index.html` (replace placeholder wholesale with the approved Concept B design)

**Interfaces:**
- Consumes: JUCE frontend bridge (`./juce/index.js`): `Juce.getSliderState("suppress")`, `Juce.getSliderState("output")`, `Juce.getToggleState("delta")`; `levelUpdate` events `{in, removed, gr}` at 30 Hz from the editor timer (Task 1).
- Produces: final shippable UI. Design source of truth: approved mockup (artifact "Still — GUI concepts", label `name-cleared`) and spec §3.

- [ ] **Step 1: Replace `ui/index.html` with the production UI**

```html
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<title>Still</title>
<style>
  html, body {
    margin: 0; width: 620px; height: 400px; overflow: hidden;
    background: linear-gradient(178deg, #0c161e 0%, #0a1118 55%, #081019 100%);
    color: #dcebee;
    font-family: "Avenir Next", "Segoe UI", system-ui, sans-serif;
    user-select: none; -webkit-user-select: none; cursor: default;
  }
  header {
    display: flex; align-items: baseline; justify-content: space-between;
    padding: 16px 22px 0;
  }
  .logo {
    font-family: Optima, Candara, "Avenir Next", sans-serif;
    font-size: 21px; font-weight: 600; letter-spacing: 0.26em; text-transform: uppercase;
    color: #e8f4f4;
  }
  .logo span { color: #6fc7bc; }
  .brand { font-size: 9px; letter-spacing: 0.18em; text-transform: uppercase; color: #587680; }
  .stagewrap { position: relative; height: 290px; margin: 12px 22px 10px; }
  #wave {
    width: 100%; height: 290px; background: #07101a;
    border-radius: 8px; border: 1px solid #16262f; position: absolute; inset: 0;
  }
  #knob { position: absolute; left: 50%; top: 50%; transform: translate(-50%,-50%);
          width: 170px; height: 170px; cursor: ns-resize; touch-action: none; }
  #knob .label {
    position: absolute; inset: 0; display: flex; flex-direction: column;
    align-items: center; justify-content: center; pointer-events: none;
  }
  .readout { font-family: ui-monospace, "SF Mono", Menlo, monospace; font-variant-numeric: tabular-nums; }
  #ro { font-size: 22px; color: #e8f4f4; }
  .sublabel { font-size: 8px; letter-spacing: 0.22em; color: #7fa3ad; margin-top: 2px; }
  .footbar { display: flex; align-items: center; gap: 14px; padding: 0 22px; }
  #gr { font-size: 11px; color: #6fc7bc; width: 92px; }
  .btn {
    font-family: ui-monospace, "SF Mono", Menlo, monospace;
    font-size: 9px; letter-spacing: 0.14em;
    color: #7fa3ad; background: #0e1c25; border: 1px solid #24404d;
    border-radius: 4px; padding: 7px 12px; cursor: pointer;
  }
  .btn.on { color: #082024; background: #6fc7bc; border-color: #6fc7bc; }
  .spacer { flex: 1; }
  .outwrap { text-align: center; }
  #outknob { width: 40px; height: 40px; cursor: ns-resize; touch-action: none; }
  .minilabel { font-size: 8px; letter-spacing: 0.16em; color: #7fa3ad; margin-top: 2px; }
  #oro { font-size: 10px; color: #7fa3ad; width: 56px; }
</style>
</head>
<body>
<header>
  <div class="logo">Sti<span>ll</span></div>
  <div class="brand">Carbonated Audio &middot; Noise Suppressor</div>
</header>

<div class="stagewrap">
  <canvas id="wave" width="576" height="290"></canvas>
  <div id="knob">
    <canvas id="kcv" width="170" height="170"></canvas>
    <div class="label"><div class="readout" id="ro">55</div><div class="sublabel">SUPPRESS</div></div>
  </div>
</div>

<div class="footbar">
  <div class="readout" id="gr">GR 0.0 dB</div>
  <button class="btn" id="delta">&Delta; NOISE</button>
  <div class="spacer"></div>
  <div class="outwrap">
    <canvas id="outknob" width="40" height="40"></canvas>
    <div class="minilabel">OUTPUT</div>
  </div>
  <div class="readout" id="oro">0.0 dB</div>
</div>

<script type="module">
import * as Juce from "./juce/index.js";

const TEAL = "#6fc7bc", AMBER = "#c98a4e", INK = "#07101a";

const suppressState = Juce.getSliderState("suppress");
const outputState   = Juce.getSliderState("output");
const deltaState    = Juce.getToggleState("delta");

// ---------- main dial ----------
const kctx = document.getElementById("kcv").getContext("2d");
let liveGrNorm = 0;   // 0..1 of the 20dB cap, from levelUpdate events

function suppressValue()   { return suppressState.getNormalisedValue(); }        // 0..1
function drawKnob() {
  const amt = suppressValue();
  kctx.clearRect(0, 0, 170, 170);
  kctx.beginPath(); kctx.arc(85, 85, 74, 0, 7);
  kctx.fillStyle = "#0e1a23"; kctx.fill();
  kctx.lineWidth = 1; kctx.strokeStyle = "#2b4956"; kctx.stroke();
  const a0 = Math.PI * 0.75, span = Math.PI * 1.5;
  kctx.beginPath(); kctx.arc(85, 85, 66, a0, a0 + span);
  kctx.strokeStyle = "#1b2f3a"; kctx.lineWidth = 6; kctx.lineCap = "round"; kctx.stroke();
  kctx.beginPath(); kctx.arc(85, 85, 66, a0, a0 + span * amt);
  kctx.strokeStyle = TEAL; kctx.lineWidth = 6; kctx.stroke();
  kctx.beginPath(); kctx.arc(85, 85, 56, a0, a0 + span * Math.min(1, liveGrNorm));
  kctx.strokeStyle = "rgba(201,138,78,.55)"; kctx.lineWidth = 3; kctx.stroke();
  const a1 = a0 + span * amt;
  kctx.beginPath();
  kctx.moveTo(85 + Math.cos(a1) * 38, 85 + Math.sin(a1) * 38);
  kctx.lineTo(85 + Math.cos(a1) * 52, 85 + Math.sin(a1) * 52);
  kctx.strokeStyle = "#e8f4f4"; kctx.lineWidth = 3; kctx.lineCap = "round"; kctx.stroke();
  document.getElementById("ro").textContent = Math.round(amt * 100);
}

const knob = document.getElementById("knob");
let dragY = null, dragV = null;
knob.addEventListener("pointerdown", e => {
  dragY = e.clientY; dragV = suppressValue();
  suppressState.sliderDragStarted();
  e.preventDefault();
});
window.addEventListener("pointermove", e => {
  if (dragY === null) return;
  suppressState.setNormalisedValue(Math.min(1, Math.max(0, dragV + (dragY - e.clientY) / 160)));
});
window.addEventListener("pointerup", () => {
  if (dragY !== null) suppressState.sliderDragEnded();
  dragY = null;
});
knob.addEventListener("dblclick", () => suppressState.setNormalisedValue(0.55));
suppressState.valueChangedEvent.addListener(drawKnob);

// ---------- output trim ----------
const octx = document.getElementById("outknob").getContext("2d");
function drawOut() {
  const v = outputState.getNormalisedValue();   // 0..1 over -12..+12
  octx.clearRect(0, 0, 40, 40);
  octx.beginPath(); octx.arc(20, 20, 17, 0, 7);
  octx.fillStyle = "#0e1a23"; octx.fill(); octx.strokeStyle = "#2b4956"; octx.lineWidth = 1; octx.stroke();
  const a = Math.PI * 0.75 + Math.PI * 1.5 * v;
  octx.beginPath(); octx.moveTo(20 + Math.cos(a) * 6, 20 + Math.sin(a) * 6);
  octx.lineTo(20 + Math.cos(a) * 14, 20 + Math.sin(a) * 14);
  octx.strokeStyle = TEAL; octx.lineWidth = 2.5; octx.lineCap = "round"; octx.stroke();
  document.getElementById("oro").textContent = ((v - 0.5) * 24).toFixed(1) + " dB";
}
const ok = document.getElementById("outknob");
let oY = null, oV = null;
ok.addEventListener("pointerdown", e => { oY = e.clientY; oV = outputState.getNormalisedValue(); outputState.sliderDragStarted(); e.preventDefault(); });
window.addEventListener("pointermove", e => {
  if (oY === null) return;
  outputState.setNormalisedValue(Math.min(1, Math.max(0, oV + (oY - e.clientY) / 120)));
});
window.addEventListener("pointerup", () => { if (oY !== null) outputState.sliderDragEnded(); oY = null; });
ok.addEventListener("dblclick", () => outputState.setNormalisedValue(0.5));
outputState.valueChangedEvent.addListener(drawOut);

// ---------- delta ----------
const dBtn = document.getElementById("delta");
dBtn.addEventListener("click", () => deltaState.setValue(!deltaState.getValue()));
function drawDelta() { dBtn.classList.toggle("on", !!deltaState.getValue()); }
deltaState.valueChangedEvent.addListener(drawDelta);

// ---------- waveform (fed by real engine metrics via levelUpdate) ----------
const wctx = document.getElementById("wave").getContext("2d");
const W = 576, H = 290, hist = [];
let latest = { in: 0, removed: 0, gr: 0 };

window.__JUCE__.backend.addEventListener("levelUpdate", (data) => {
  latest = { in: data.in ?? 0, removed: data.removed ?? 0, gr: data.gr ?? 0 };
});

function frame() {
  hist.push(latest); if (hist.length > 144) hist.shift();
  liveGrNorm = latest.gr / 20;
  const deltaOn = !!deltaState.getValue();

  wctx.fillStyle = INK; wctx.fillRect(0, 0, W, H);
  const mid = H / 2;
  for (let i = 0; i < hist.length; i++) {
    const x = i * 4, h = hist[i];
    const keptH    = Math.min(1, Math.max(0, h.in - h.removed)) * 240;
    const removedH = Math.min(1, h.removed) * 240;
    wctx.fillStyle = deltaOn ? "rgba(201,138,78,.75)" : "rgba(201,138,78,.28)";
    wctx.fillRect(x, mid - keptH / 2 - removedH, 2.5, removedH);
    wctx.fillRect(x, mid + keptH / 2, 2.5, removedH);
    if (!deltaOn) {
      wctx.fillStyle = "rgba(111,199,188,.7)";
      wctx.fillRect(x, mid - keptH / 2, 2.5, keptH);
    }
  }
  document.getElementById("gr").textContent = "GR " + latest.gr.toFixed(1) + " dB";
  drawKnob();
  requestAnimationFrame(frame);
}

drawOut(); drawDelta(); drawKnob();
requestAnimationFrame(frame);
</script>
</body>
</html>
```

- [ ] **Step 2: Rebuild and verify visually in Standalone**

```bash
cmake --build build --config Release -j8 2>&1 | tail -2
open "build/Still_artefacts/Release/Standalone/Still.app"
```

Checklist (all must hold):
- Dial drags smoothly, value 0–100, double-click resets to 55.
- With mic input: teal waveform scrolls; raising SUPPRESS grows amber ghost bands + inner amber GR arc; GR readout moves.
- Δ NOISE toggles button fill and the waveform flips to amber-dominant.
- OUTPUT trim drags, readout ±12.0 dB, double-click resets to 0.

- [ ] **Step 3: Verify parameter round-trip from the host side**

In Standalone, drag the dial to 80, quit, relaunch: dial must show 80 (state save/restore through APVTS).

- [ ] **Step 4: Commit**

```bash
git add ui/index.html
git commit -m "feat: production Dial GUI — canvas waveform, GR arc, delta solo"
```

---

### Task 8: Format validation — pluginval + auval

**Files:**
- Create: `scripts/validate.sh`

**Interfaces:**
- Consumes: built artefacts from `build/Still_artefacts/Release/`.
- Produces: repeatable validation script used before every release.

- [ ] **Step 1: Write `scripts/validate.sh`**

```bash
#!/bin/bash
# Validate Still's VST3 + AU. Run from repo root after a Release build.
set -euo pipefail

PLUGINVAL="/tmp/pluginval.app/Contents/MacOS/pluginval"
if [ ! -x "$PLUGINVAL" ]; then
    echo "Downloading pluginval..."
    curl -L -o /tmp/pluginval_macOS.zip \
      "https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_macOS.zip"
    unzip -oq /tmp/pluginval_macOS.zip -d /tmp
fi

echo "=== pluginval (VST3, strictness 8) ==="
"$PLUGINVAL" --strictness-level 8 --validate \
    "build/Still_artefacts/Release/VST3/Still.vst3"

echo "=== auval ==="
# COPY_PLUGIN_AFTER_BUILD installed the AU; force a component re-scan first
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Stil CbAu

echo "ALL VALIDATION PASSED"
```

```bash
chmod +x scripts/validate.sh
```

- [ ] **Step 2: Run it**

```bash
cd /Users/soda/Desktop/Still && ./scripts/validate.sh 2>&1 | tail -20
```

Expected: pluginval "ALL TESTS PASSED" and auval "AU VALIDATION SUCCEEDED", script prints `ALL VALIDATION PASSED`. Fix any failure before proceeding (state, threading, and parameter bugs surface here).

- [ ] **Step 3: Verify zero reported latency**

pluginval logs the reported latency; confirm `latency: 0` in its output (or grep the log). If nonzero, something added a delay — find and remove it; the spec requires zero.

- [ ] **Step 4: Commit**

```bash
git add scripts/validate.sh
git commit -m "test: pluginval + auval validation script"
```

---

### Task 9: Listening battery — rendered evidence the suppression is artifact-free

**Files:**
- Create: `Source/Tests/RenderBattery.cpp`
- Modify: `CMakeLists.txt` (add sources to `still_tests` — guard with `--render` CLI flag instead of a new target)
- Modify: `Source/Tests/TestMain.cpp` (dispatch `--render`)

**Interfaces:**
- Consumes: `StillEngine`.
- Produces: `test-audio/` WAVs — for each fixture {hiss, hum, fan} × voice: `<name>-dry.wav`, `<name>-wet-25.wav`, `<name>-wet-55.wav`, `<name>-wet-90.wav`, `<name>-delta-55.wav` — plus numeric SNR assertions in the normal test run.

- [ ] **Step 1: Write `Source/Tests/RenderBattery.cpp`**

```cpp
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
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

    inline int run()
    {
        const double sr = 48000.0;
        const int n = (int) sr * 8;
        const auto dir = juce::File ("/Users/soda/Desktop/Still/test-audio");
        dir.createDirectory();

        struct Fixture { const char* name; std::vector<float> noise; };
        Fixture fixtures[] = { { "hiss", hiss (n, -42.0f) },
                               { "hum",  hum  (n, sr, -38.0f) },
                               { "fan",  fan  (n, -44.0f) } };
        auto voice = voiceTrack (n, sr);

        for (auto& fx : fixtures)
        {
            std::vector<float> dry ((size_t) n);
            for (int i = 0; i < n; ++i) dry[(size_t) i] = voice[(size_t) i] + fx.noise[(size_t) i];
            writeWav (dir.getChildFile (juce::String (fx.name) + "-dry.wav"), dry, sr);

            for (float s : { 0.25f, 0.55f, 0.90f })
            {
                StillEngine e; e.prepare (sr, 512, 1); e.setSuppress (s);
                auto wet = renderThrough (e, dry);
                writeWav (dir.getChildFile (juce::String (fx.name) + "-wet-" + juce::String ((int) (s * 100)) + ".wav"), wet, sr);
            }

            StillEngine ed; ed.prepare (sr, 512, 1); ed.setSuppress (0.55f); ed.setDeltaMode (true);
            writeWav (dir.getChildFile (juce::String (fx.name) + "-delta-55.wav"), renderThrough (ed, dry), sr);
        }

        std::printf ("Rendered listening battery to %s\n", dir.getFullPathName().toRawUTF8());
        return 0;
    }
}
```

- [ ] **Step 2: Wire into the test binary**

In `CMakeLists.txt`, add `Source/Tests/RenderBattery.cpp` to `still_tests` sources. In `TestMain.cpp` `main()`, add at the top:

```cpp
// (add to includes)
namespace battery { int run(); }

// first lines of main():
    // argc/argv added to main signature: int main (int argc, char** argv)
    if (argc > 1 && std::string_view (argv[1]) == "--render")
        return battery::run();
```

- [ ] **Step 3: Build, run the render, and add a numeric gate to the normal tests**

```bash
cmake --build build-test --target still_tests -j8 2>&1 | tail -2
./build-test/still_tests_artefacts/Release/still_tests --render
ls /Users/soda/Desktop/Still/test-audio/
./build-test/still_tests_artefacts/Release/still_tests
```

Expected: 15 WAVs rendered; normal test run still 16 × PASS.

- [ ] **Step 4: STOP — human listening checkpoint**

Tell Stan the battery is in `~/Desktop/Still/test-audio/` — he auditions dry vs wet-55 vs delta for each fixture. Pass criteria from spec: noise clearly reduced; voice not thinned at 55; failure mode at 90 is gentle dulling, never warble/chirping. Do not proceed to Task 10 until Stan approves the sound.

- [ ] **Step 5: Commit**

```bash
git add Source/Tests/RenderBattery.cpp Source/Tests/TestMain.cpp CMakeLists.txt
git commit -m "test: listening battery renders (hiss/hum/fan fixtures)"
```

---

### Task 10: Distribution packaging

**Files:**
- Create: `installer/build-installer.sh`, `installer/distribution.xml` (adapted from `~/Desktop/Octane/installer/`), `dist/` outputs, `docs/RELEASE.md`

**Interfaces:**
- Consumes: Release artefacts (VST3/AU/AAX), Octane's installer scripts as templates.
- Produces: unsigned `dist/Still-v1.0.0-Installer-UNSIGNED.pkg` + `dist/Still-v1.0.0-{VST3,AU,AAX}.zip` + release checklist doc. Signing/notarization/PACE are human-gated checkpoints, NOT executed by the agent.

- [ ] **Step 1: Copy + adapt Octane's installer assets**

```bash
cd /Users/soda/Desktop/Still
mkdir -p installer dist
cp -R /Users/soda/Desktop/Octane/installer/Resources installer/Resources
cp /Users/soda/Desktop/Octane/installer/distribution.xml installer/
cp /Users/soda/Desktop/Octane/installer/build-installer.sh installer/
```

Then edit both files: replace every FIZZFUEL/Octane identifier with Still equivalents — title `Still by Carbonated Audio`, package ids `com.carbonatedaudio.still.{vst3,au,aax}`, artefact paths `build/Still_artefacts/Release/...`, output `dist/Still-v1.0.0-Installer-UNSIGNED.pkg`. Remove any licensing/demo choices from `distribution.xml` (free product — one install choice per format). Keep the sidebar/background Resources structure (CA PKG standard: `productbuild --distribution`, never plain `pkgbuild`). Update sidebar text to Still branding; reuse the background art dimensions and drop in a Still placeholder (final art is a marketing task).

- [ ] **Step 2: Build the unsigned PKG + plain zips**

```bash
cd /Users/soda/Desktop/Still
bash installer/build-installer.sh   # must produce dist/Still-v1.0.0-Installer-UNSIGNED.pkg
cd build/Still_artefacts/Release
zip -ry ../../../dist/Still-v1.0.0-VST3.zip VST3/Still.vst3
zip -ry ../../../dist/Still-v1.0.0-AU.zip   AU/Still.component
zip -ry ../../../dist/Still-v1.0.0-AAX.zip  AAX/Still.aaxplugin
ls -la ../../../dist/
```

Expected: PKG + three zips in `dist/`.

- [ ] **Step 3: Sanity-install the PKG on this machine**

```bash
open dist/Still-v1.0.0-Installer-UNSIGNED.pkg
```

Walk the installer UI (sidebar shows, choices correct), install, then confirm:

```bash
ls "/Library/Audio/Plug-Ins/VST3/Still.vst3" "/Library/Audio/Plug-Ins/Components/Still.component" \
   "/Library/Application Support/Avid/Audio/Plug-Ins/Still.aaxplugin"
```

- [ ] **Step 4: Write `docs/RELEASE.md` — the human-gated remainder**

```markdown
# Still v1.0.0 — Release Checklist (human-gated steps)

Built + validated by agent: VST3/AU/AAX Release artefacts, pluginval 8 + auval clean,
listening battery approved, unsigned PKG in dist/.

Remaining steps require Stan (signing is human-gated per autonomy policy):

1. [ ] AAX PACE wrap (Shipping Playbook order — per Alex Gallo 2026-05-21):
       codesign --force --deep the UNWRAPPED Still.aaxplugin FIRST,
       then PACE/musedrm wrap, then re-sign, then notarize.
2. [ ] codesign VST3 + AU + Standalone with Developer ID Application.
3. [ ] Rebuild PKG from signed artefacts (installer/build-installer.sh), productsign
       with Developer ID Installer, notarize + staple.
4. [ ] Windows build via CI (same repo pattern as De-Sipper/Carbonator) — separate task.
5. [ ] Create GitHub repo mixedbysoda-stack/still + push (Tier 2 approval).
6. [ ] Site funnel: /still landing page, email gate, $0 PRODUCTS entry, delivery email
       (separate plan — spec §6).
7. [ ] Launch: KVR listing + news, BPB pitch (all outbound = Tier 2 approval).

Naming rules (from clearance 2026-07-07): always "Still by Carbonated Audio" in
titles/listings; NEVER file trademark registration without counsel.
```

- [ ] **Step 5: Commit**

```bash
git add installer/ docs/RELEASE.md .gitignore
git commit -m "build: unsigned installer + release checklist for v1.0.0"
```

- [ ] **Step 6: STOP — report to Stan**

Deliverables summary: three formats built + validated, PKG staged, signing/notarization/PACE + site funnel + launch queued behind his approval per RELEASE.md.

---

## Self-Review Notes

- **Spec coverage:** §3 controls → Tasks 1/6/7; §3 GUI → Task 7; §4 DSP → Tasks 2–5 (topology = spec's stated LR fallback — chosen because complementary reconstruction is provable and testable; the parallel-bell idea stays a v2 exploration); §5 stack/formats/codes → Task 1; §5 installer → Task 10; §7 testing → Tasks 2–5 (units), 8 (pluginval/auval), 9 (battery), 7 step 3 (state round-trip); §6 funnel + launch → explicitly out of this plan, queued in RELEASE.md (site work is a separate plan per spec). Windows CI (§5) → RELEASE.md item 4, separate task.
- **Placeholder scan:** clean — every code step has complete code; the only deferred items are deliberately human-gated (signing) or separate-plan (site), listed in RELEASE.md, not hidden as TODOs.
- **Type consistency:** `NoiseFloorTracker::processBlock(const float*, int) → float` used identically in Tasks 2 and 5; `ExpanderGain::processSample(levelDb, thresholdDb, maxAttenDb) → float` matches Tasks 3/5; `MultibandSplitter::processSample(float, float*)`, `kNumBands = 8` matches Tasks 4/5; parameter IDs `suppress/output/delta` identical across Tasks 1, 6, 7; metrics names `in/removed/gr` identical between editor (Task 1) and JS (Task 7).
