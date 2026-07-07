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

    // Size LAST: setSize() fires resized(), which needs webView alive to get bounds.
    // (Calling it before creation leaves the WebView at 0x0 — blank editor.)
    setSize (kWidth, kHeight);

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
