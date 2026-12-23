#pragma once
#include "Parameters.h"
#include "dsp/Engine.h"
#include <atomic>

namespace fusioclone
{
class PluginProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    PluginProcessor();
    ~PluginProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override { reset(); }
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) noexcept override;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int index) override { return index == 0 ? "Default" : ""; }
    void changeProgramName(int, const juce::String&) override {}

    juce::AudioProcessorValueTreeState parameters;
    static_assert(std::atomic<float>::is_always_lock_free);
    Engine engine{parameters};
    std::atomic<float>& inputPeak = engine.inputPeak;
    std::atomic<float>& outputPeak = engine.outputPeak;
    static constexpr int insertTarget = 27;
    static_assert(std::atomic<int>::is_always_lock_free);
    std::atomic<int> learning{-1};
    std::array<std::atomic<int>, insertTarget + 1> bindings{};
    void applyMidi();
    bool savePreset(const juce::File&);
    bool loadPreset(const juce::File&);
private:
    void timerCallback() override { applyMidi(); }
    std::array<std::atomic<int>, insertTarget + 1> pending{};
    juce::ValueTree snapshot();
    void restore(const juce::ValueTree&);
};
}
