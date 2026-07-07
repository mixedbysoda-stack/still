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
