#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/StillEngine.h"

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

    StillEngine engine;
    std::atomic<float>* pSuppress = nullptr;
    std::atomic<float>* pOutput   = nullptr;
    std::atomic<float>* pDelta    = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StillProcessor)
};
