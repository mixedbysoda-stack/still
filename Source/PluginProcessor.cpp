#include "PluginProcessor.h"
#include "UI/WebViewEditor.h"

StillProcessor::StillProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    pSuppress = apvts.getRawParameterValue ("suppress");
    pOutput   = apvts.getRawParameterValue ("output");
    pDelta    = apvts.getRawParameterValue ("delta");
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

void StillProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
}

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

    engine.setSuppress (pSuppress->load (std::memory_order_relaxed) / 100.0f);
    engine.setOutputDb (pOutput->load (std::memory_order_relaxed));
    engine.setDeltaMode (pDelta->load (std::memory_order_relaxed) > 0.5f);

    engine.process (buffer);

    const auto m = engine.getMetrics();
    inLevel.store      (m.inLevel,      std::memory_order_relaxed);
    removedLevel.store (m.removedLevel, std::memory_order_relaxed);
    grDb.store         (m.grDb,         std::memory_order_relaxed);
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
