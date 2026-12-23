#pragma once
#include "DspStage.h"
#include "../Parameters.h"
#include <array>

namespace fusioclone
{
using Pair = std::array<float, 2>;
inline constexpr float calibration = 22.f; // dBu for a sine with unit peak

struct Engine final : DspStage
{
    explicit Engine(juce::AudioProcessorValueTreeState&);
    ~Engine() override;
    void prepare(const juce::dsp::ProcessSpec&) override;
    void process(juce::dsp::AudioBlock<float>) noexcept override;
    void process(juce::dsp::AudioBlock<float>, bool hasReturn, bool hasSend) noexcept;
    void reset() noexcept override;
    int getLatencySamples() const noexcept override;

    // Install a zero-latency, real-time safe slot while stopped. Null means empty.
    using Slot = Pair (*)(Pair) noexcept;
    Slot slot = nullptr;
    bool offline{};
    static_assert(std::atomic<bool>::is_always_lock_free);
    std::atomic<bool> insertIn{ false };
    std::atomic<float> heldPeak[2]{}, overload[2]{};
    std::atomic<float> level[2]{}, driveLevel{}, reduction{};
    std::atomic<float> inputPeak{}, outputPeak{};
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
