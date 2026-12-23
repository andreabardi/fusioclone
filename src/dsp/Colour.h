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
        os = std::make_unique<OS>(2);
        os->clearOversamplingStages();
        os->setUsingIntegerLatency(true);
        // Keep the 20 kHz passband; use the wider guard band at higher rates.
        const auto width = float(std::clamp(.5 - 20000/spec.sampleRate, .05, .18));
        for (int j=0; j<=quality; ++j)
            os->addOversamplingStage(OS::filterHalfBandFIREquiripple,
                j ? .18f : width, -96.f, j ? .18f : width, -90.f);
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
    // Positive gain targets: equal dB increments throughout the 20 ms fade.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> makeupGain{1.f};
    float activity{}, noiseScale{};
    uint32_t seed{};
    void prepare(const juce::dsp::ProcessSpec& spec) override
    {
        Colour::prepare(spec);
        // Uniform noise, two-sided bandwidth correction for the 20 kHz measurement.
        noiseScale = gain(-75-calibration)*float(std::sqrt(1.5*spec.sampleRate*os->getOversamplingFactor()/40000));
        const auto rate = spec.sampleRate * os->getOversamplingFactor();
        for (auto* p : {&drive, &density, &noise}) p->reset(rate, .02);
        makeupGain.reset(rate, .02);
    }
    void reset() noexcept override { Colour::reset(); seed = 42; }
    void shape(Block b) noexcept override
    {
        const auto count = b.getNumSamples();
        // Check after upsampling so the FIR tail, DC blocker and both delays still run.
        if (!noise.isSmoothing() && noise.getCurrentValue() == 0
            && !drive.isSmoothing() && !density.isSmoothing() && !makeupGain.isSmoothing())
        {
            const auto silent = [&](int c)
            {
                auto* p = b.getChannelPointer(c);
                return std::all_of(p, p + count, [](float v){ return v == 0; });
            };
            if (silent(0) && silent(1)) return;
        }
        size_t i = 0;
        while (i < count)
        {
            const bool moving = drive.isSmoothing() || density.isSmoothing() || noise.isSmoothing() || makeupGain.isSmoothing();
            const float a = (drive.getNextValue() - 1) * .1f;
            const float d = density.getNextValue();
            // Density adds small-signal gain while the saturated branch rounds peaks.
            const float middle = 4*d*(1-d);
            const float k = .06f + (1.65f + 1.5f*middle)*a*(1+(1-a)*middle)
                            + 1.25f*a*a*middle;
            const float even = .34f*(1-d)*(1-d) + .065f*middle;
            // Emphasise asymmetry at mix levels, taper it on saturated transients.
            const float presence = .13f*a*(1-d*d);
            const float expansion = .10f*(1-d);
            const float makeup = (1+.35f*d)*makeupGain.getNextValue();
            const float inverseK = 1/k;
            const float hiss = noise.getNextValue()*noiseScale*2/(1+a+d);
            const size_t end = moving ? i+1 : count;
            for (; i < end; ++i)
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                const float t = std::tanh(k * x);
                const float expanded = x*(1+expansion*t*t);
                // Estimate generated H2/H3 from the waveshaper, never from input harmonics.
                const float asymmetry = even + presence*(1-t*t);
                const float h2 = .5f*asymmetry*t;
                // Include progressive flattening at high excitation in the LED estimate.
                const float h3 = .25f*(expansion*(1-d)-d/3)*t*t*(1+d*t*t);
                activity = std::max(activity,h2*h2+h3*h3);
                x = makeup*(std::lerp(expanded,t*inverseK,d) + asymmetry*x*t);
                if (hiss > 0)
                {
                    seed = 1664525u * seed + 1013904223u;
                    x += hiss * (float(seed) / 2147483648.f - 1);
                }
            }
        }
    }
};

struct Transformer final : Colour
{
    Pole bass[2], phase[2], roll[2];
    float bassK{}, phaseK{}, decay{}, radians{};
    Pair envelope{};
    double rate{};
    void prepare(const juce::dsp::ProcessSpec& spec) override
    {
        Colour::prepare(spec);
        rate = spec.sampleRate * os->getOversamplingFactor();
        bassK = Pole::coefficient(rate, 180);
        phaseK = Pole::coefficient(rate, 40000);
        decay = float(std::exp(-1 / (.08 * rate)));
        radians = float(juce::MathConstants<double>::pi/rate);
    }
    void reset() noexcept override
    {
        Colour::reset();
        envelope = {};
        for (int c = 0; c < 2; ++c) bass[c] = phase[c] = roll[c] = {};
    }
    void shape(Block b) noexcept override
    {
        for (size_t i = 0; i < b.getNumSamples(); ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                const float low = bass[c].low(x,bassK);
                envelope[c] = std::max(envelope[c]*decay,std::abs(low));
                // Small-angle approximation for the 2–22 Hz pole.
                const float w = radians*(2+20*std::min(1.f,envelope[c]));
                const float cutoff = w/(1+w);
                x += std::tanh(.45f * low) / .45f - low;
                x -= roll[c].low(x, cutoff);
                x = 2 * phase[c].low(x, phaseK) - x;
            }
        }
    }
};
}
