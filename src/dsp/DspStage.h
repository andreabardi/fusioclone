#pragma once
#include <juce_dsp/juce_dsp.h>

namespace fusioclone
{
struct DspStage
{
    virtual ~DspStage() = default;
    virtual void prepare(const juce::dsp::ProcessSpec&) = 0;
    virtual void process(juce::dsp::AudioBlock<float>) noexcept = 0;
    virtual void reset() noexcept = 0;
    [[nodiscard]] virtual int getLatencySamples() const noexcept = 0;
};
}
