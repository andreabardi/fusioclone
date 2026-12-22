#pragma once
#include "Engine.h"

namespace fusioclone
{
using Block = juce::dsp::AudioBlock<float>;
using Ramp = juce::SmoothedValue<float>;
inline float gain(float db) noexcept { return juce::Decibels::decibelsToGain(db); }

struct Delay
{
    std::vector<Pair> ring;
    size_t cursor{};
    void reset() { std::fill(ring.begin(), ring.end(), Pair{}); cursor = 0; }
    Pair tick(Pair x) noexcept
    {
        if (ring.empty()) return x;
        std::swap(x, ring[cursor]);
        if (++cursor == ring.size()) cursor = 0;
        return x;
    }
};

struct Pole
{
    float state{};
    static float coefficient(double rate, float hz) noexcept
    {
        const auto g = std::tan(juce::MathConstants<float>::pi * std::min(0.48f, float(hz / rate)));
        return g / (1 + g);
    }
    float low(float x, float k) noexcept
    {
        const float delta = (x - state) * k;
        const float y = state + delta;
        state = y + delta;
        return y;
    }
};

// Each nonlinear stage owns its resampler and matching dry delay.
struct Colour : DspStage
{
    int quality{};
    Ramp enabled;
    using OS = juce::dsp::Oversampling<float>;
    std::unique_ptr<OS> os;
    juce::AudioBuffer<float> dry;
    Delay delay;
    Pole dc[2];
    float dcK{};
    virtual void shape(Block) noexcept = 0;
    void prepare(const juce::dsp::ProcessSpec& spec) override
    {
        os = std::make_unique<OS>(2, quality + 1, OS::filterHalfBandFIREquiripple, true, true);
        os->initProcessing(spec.maximumBlockSize);
        delay.ring.resize(juce::roundToInt(os->getLatencyInSamples()));
        dry.setSize(2, int(spec.maximumBlockSize));
        dcK = Pole::coefficient(spec.sampleRate, 2);
        enabled.reset(spec.sampleRate, 0.01);
    }
    int getLatencySamples() const noexcept override { return int(delay.ring.size()); }
    void reset() noexcept override
    {
        if (os) os->reset();
        delay.reset();
        dc[0] = dc[1] = {};
    }
    void process(Block b) noexcept override
    {
        auto* l = b.getChannelPointer(0);
        auto* r = b.getChannelPointer(1);
        for (size_t i = 0; i < b.getNumSamples(); ++i)
        {
            const auto x = delay.tick({l[i], r[i]});
            for (int c = 0; c < 2; ++c) dry.setSample(c, int(i), x[c]);
        }
        shape(os->processSamplesUp(b));
        os->processSamplesDown(b);
        for (size_t i = 0; i < b.getNumSamples(); ++i)
        {
            const float mix = enabled.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                x = std::lerp(dry.getSample(c, int(i)), x - dc[c].low(x, dcK), mix);
            }
        }
    }
};

struct VintageDrive final : Colour
{
    Ramp drive, density, noise;
    float activity{};
    uint32_t seed{};
    void prepare(const juce::dsp::ProcessSpec& spec) override
    {
        Colour::prepare(spec);
        for (auto* p : {&drive, &density, &noise}) p->reset(spec.sampleRate * os->getOversamplingFactor(), .02);
    }
    void reset() noexcept override { Colour::reset(); seed = 42; }
    void shape(Block b) noexcept override
    {
        for (size_t i = 0; i < b.getNumSamples(); ++i)
        {
            const float a = (drive.getNextValue() - 1) * .1f;
            const float d = density.getNextValue();
            const float k = .2f + 4 * a;
            const float hiss = noise.getNextValue() * .00012f / (1 + a + d);
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                activity = std::max(activity, std::abs(k * x));
                const float t = std::tanh(k * x);
                // Low density: asymmetric expansion. High density: odd soft limiting.
                const float expanded = x * (1 + .12f * t * t) + .16f * t * t / k;
                const float limited = t * (1 + .02f * k * k) / k;
                seed = 1664525u * seed + 1013904223u;
                x = std::lerp(expanded, limited, d) + hiss * (float(seed) / 2147483648.f - 1);
            }
        }
    }
};

struct Transformer final : Colour
{
    Pole bass[2], phase[2], roll[2];
    float bassK{}, phaseK{}, decay{}, envelope{};
    double rate{};
    void prepare(const juce::dsp::ProcessSpec& spec) override
    {
        Colour::prepare(spec);
        rate = spec.sampleRate * os->getOversamplingFactor();
        bassK = Pole::coefficient(rate, 180);
        phaseK = Pole::coefficient(rate, 40000);
        decay = float(std::exp(-1 / (.08 * rate)));
    }
    void reset() noexcept override
    {
        Colour::reset();
        envelope = 0;
        for (int c = 0; c < 2; ++c) bass[c] = phase[c] = roll[c] = {};
    }
    void shape(Block b) noexcept override
    {
        for (size_t i = 0; i < b.getNumSamples(); ++i)
        {
            Pair low;
            envelope *= decay;
            for (int c = 0; c < 2; ++c)
            {
                low[c] = bass[c].low(b.getChannelPointer(c)[i], bassK);
                envelope = std::max(envelope, std::abs(low[c]));
            }
            const float cutoff = Pole::coefficient(rate, 2 + 13 * std::min(1.f, envelope));
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                x += std::tanh(.45f * low[c]) / .45f - low[c];
                x -= roll[c].low(x, cutoff);
                x = 2 * phase[c].low(x, phaseK) - x;
            }
        }
    }
};
}
