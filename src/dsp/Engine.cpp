#include "Colour.h"

namespace fusioclone
{
namespace
{
Pair encode(Pair x) noexcept { return { .5f*(x[0]+x[1]), .5f*(x[0]-x[1]) }; }
Pair decode(Pair x) noexcept { return { x[0]+x[1], x[0]-x[1] }; }
float peak(Pair x) noexcept { return std::max(std::abs(x[0]), std::abs(x[1])); }
Pair blend(Pair x, Pair y, float amount) noexcept
{
    return { std::lerp(x[0], y[0], amount), std::lerp(x[1], y[1], amount) };
}

struct HighPass
{
    Pole first;
    float k{}, a1{}, a2{}, a3{}, z1{}, z2{};
    void prepare(double rate, float hz)
    {
        k = Pole::coefficient(rate, hz);
        const float g = k / (1 - k);
        // Third-order Butterworth: real pole and Q=1 pair.
        a1 = 1 / (1 + g * (1 + g));
        a2 = g * a1;
        a3 = g * a2;
    }
    float tick(float x) noexcept
    {
        x -= first.low(x, k);
        const float band = a1 * z1 + a2 * (x - z2);
        const float low = z2 + a2 * z1 + a3 * (x - z2);
        z1 = 2 * band - z1;
        z2 = 2 * low - z2;
        return x - band - low;
    }
};

struct Shelf
{
    Pole filters[4][2];
    float k[4]{};
    Ramp weight[4], level;
    void prepare(double rate, std::array<float, 4> frequencies)
    {
        for (int j = 0; j < 4; ++j) k[j] = Pole::coefficient(rate, frequencies[j]);
    }
    void process(Pair& x, bool high) noexcept
    {
        const float scale = level.getNextValue() - 1;
        Pair sum{};
        for (int j = 0; j < 4; ++j)
        {
            const float w = weight[j].getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                const float low = filters[j][c].low(x[c], k[j]);
                sum[c] += w * (high ? x[c]-low : low);
            }
        }
        for (int c = 0; c < 2; ++c) x[c] += scale * sum[c];
    }
};

struct Detector
{
    float attack{}, release{}, env{};
    void prepare(double rate, double a, double r)
    {
        attack = float(std::exp(-1 / (rate*a)));
        release = float(std::exp(-1 / (rate*r)));
    }
    float reduction(float level, float threshold, float slope) noexcept
    {
        env = std::lerp(level, env, level > env ? attack : release);
        return env > threshold ? std::pow(threshold / env, slope) : 1.f;
    }
};

struct Compressor
{
    Detector hf, lmc;
    Pole split[2];
    Ramp enabled, mode, threshold, crossover, wet, listen;
    float reduction{};
    Pair tick(Pair x, bool offline) noexcept
    {
        const float k = crossover.getNextValue();
        Pair band;
        for (int c = 0; c < 2; ++c) band[c] = x[c] - split[c].low(x[c], k);
        const float limit = threshold.getNextValue();
        const float highGain = hf.reduction(peak(band), limit, .75f);
        const float fullGain = lmc.reduction(peak(x), limit, .95f);
        const float mix = wet.getNextValue();
        const float monitor = listen.getNextValue();
        Pair high, full;
        for (int c = 0; c < 2; ++c)
        {
            high[c] = x[c] + (highGain - 1) * band[c];
            full[c] = x[c] * std::lerp(1.f, fullGain, mix);
        }
        const auto balance = mode.getNextValue();
        reduction = std::max(reduction, 1.f - std::lerp(highGain, fullGain, balance));
        return blend(x, blend(blend(high, band, offline ? 0.f : monitor), full, balance),
                     enabled.getNextValue());
    }
};

struct Image
{
    Pole side;
    Ramp space, width, enabled;
    float k{};
    Pair tick(Pair x) noexcept
    {
        auto ms = encode(x);
        ms[1] += (space.getNextValue() - 1) * side.low(ms[1], k);
        ms[1] *= width.getNextValue();
        return blend(x, decode(ms), enabled.getNextValue());
    }
};
}

struct Engine::Impl
{
    explicit Impl(juce::AudioProcessorValueTreeState& state) : params(state) {}
    juce::AudioProcessorValueTreeState& params;
    // Resolve strings once, outside processBlock.
    struct Value
    {
        const std::atomic<float>* raw;
        float operator()() const noexcept { return raw->load(std::memory_order_relaxed); }
    };
    Value bind(const char* id) { return {params.getRawParameterValue(id)}; }
    Value input = bind("input_trim_db"), output = bind("output_trim_db"), bypass = bind("bypass_mode"),
          meter = bind("meter_source_mode"), hpf = bind("hpf_freq_hz"), quality = bind("oversampling_mode"),
          driveIn = bind("drive_enabled"), amount = bind("drive_amount"), density = bind("drive_density"),
          noise = bind("analog_noise_enabled"), eqIn = bind("violet_eq_enabled"),
          lf = bind("violet_lf_freq_hz"), lg = bind("violet_lf_gain_db"),
          hf = bind("violet_hf_freq_khz"), hg = bind("violet_hf_gain_db"),
          compIn = bind("hf_comp_enabled"), mode = bind("hf_comp_mode"), limit = bind("hf_comp_threshold_db"),
          cross = bind("hf_comp_xover_khz"), wet = bind("lmc_wet_dry_pct"), listen = bind("hf_comp_listen"),
          imgIn = bind("stereo_img_enabled"), width = bind("stereo_width"), space = bind("stereo_space_db"),
          ironIn = bind("transformer_enabled"), routing = bind("insert_routing");

    VintageDrive drive;
    Transformer iron;
    HighPass hp[3][2];
    Shelf low, high;
    Compressor comp;
    Image image;
    Ramp trim, out, red, white, processed, eq, weights[4], slotMix;
    float slotTarget{};
    Delay raw, trimmed;
    std::vector<Pair> reference, inputTap;
    double rate{};
    int route{}, hold[2]{};
    Pair peaks{};
    bool initial = true;

    void update(Engine& owner) noexcept
    {
        auto set = [&](Ramp& r, float v, bool colour = false)
        {
            if (initial)
            {
                if (!colour) r.reset(rate, .02);
                r.setCurrentAndTargetValue(v);
            }
            else r.setTargetValue(v);
        };
        set(trim, gain(input())); set(out, gain(output()));
        const int by = int(bypass());
        // Restart all weights together when a third choice interrupts a fade.
        auto restart = [](Ramp& r) { r.setCurrentAndTargetValue(r.getCurrentValue()); };
        if (!initial && (red.getTargetValue() != float(by == 1) || white.getTargetValue() != float(by == 2)))
        {
            restart(red); restart(white); restart(processed);
        }
        set(red, float(by == 1)); set(white, float(by == 2));
        set(processed, float(by == 0));
        set(drive.enabled, driveIn(), true); set(iron.enabled, ironIn(), true);
        set(drive.drive, amount(), true); set(drive.density, density(), true); set(drive.noise, noise(), true);
        set(eq, eqIn()); set(low.level, gain(lg())); set(high.level, gain(hg()));
        const int filter = int(hpf()), bass = int(lf()), treble = int(hf());
        auto retarget = [&](Ramp (&group)[4], int index)
        {
            if (!initial && group[index].getTargetValue() != 1)
                for (auto& ramp : group) restart(ramp);
        };
        retarget(weights, filter); retarget(low.weight, bass); retarget(high.weight, treble);
        for (int j = 0; j < 4; ++j)
        {
            set(weights[j], float(j == filter));
            set(low.weight[j], float(j == bass));
            set(high.weight[j], float(j == treble));
        }
        set(comp.enabled, compIn()); set(comp.mode, mode()); set(comp.threshold, gain(limit()));
        set(comp.crossover, Pole::coefficient(rate, cross()*1000));
        set(comp.wet, wet()*.01f); set(comp.listen, listen());
        set(image.enabled, imgIn()); set(image.space, gain(space())); set(image.width, width());
        if (initial) route = int(routing());
        slotTarget = owner.slot && owner.insertIn.load() ? 1.f : 0.f;
        if (initial)
        {
            slotMix.reset(rate, .01);
            slotMix.setCurrentAndTargetValue(slotTarget);
        }
        initial = false;
    }

    Pair middle(Pair x, Engine& owner, int requested, bool offline) noexcept
    {
        // Change domains only at zero wet contribution.
        if (requested != route && slotMix.getCurrentValue() == 0) route = requested;
        slotMix.setTargetValue(requested == route ? slotTarget : 0.f);
        const float mix = slotMix.getNextValue();
        auto insert = [&](int position)
        {
            if (route != position || mix == 0 || !owner.slot) return;
            const auto y = route >= 2 ? decode(owner.slot(encode(x))) : owner.slot(x);
            x = blend(x, y, mix);
        };
        insert(1);
        auto filtered = x;
        low.process(filtered, false);
        high.process(filtered, true);
        x = blend(x, filtered, eq.getNextValue());
        x = comp.tick(x, offline);
        insert(0); insert(3);
        x = image.tick(x);
        insert(2);
        return x;
    }
};

Engine::Engine(juce::AudioProcessorValueTreeState& p) : impl(std::make_unique<Impl>(p)) {}
Engine::~Engine() = default;
int Engine::getLatencySamples() const noexcept
{
    return impl->drive.getLatencySamples() + impl->iron.getLatencySamples();
}
void Engine::prepare(const juce::dsp::ProcessSpec& spec)
{
    auto& s = *impl;
    s.rate = spec.sampleRate;
    s.drive.quality = s.iron.quality = int(s.quality());
    s.drive.prepare(spec);
    s.iron.prepare(spec);
    s.raw.ring.resize(getLatencySamples());
    s.trimmed.ring.resize(getLatencySamples());
    s.reference.resize(spec.maximumBlockSize);
    s.inputTap.resize(spec.maximumBlockSize);
    reset();
}
void Engine::reset() noexcept
{
    auto& s = *impl;
    inputPeak = outputPeak = 0;
    s.initial = true;
    s.drive.reset(); s.iron.reset(); s.raw.reset(); s.trimmed.reset();
    s.peaks = {};
    for (int c = 0; c < 2; ++c)
    {
        heldPeak[c] = overload[c] = level[c] = 0;
        s.hold[c] = 0;
    }
    if (!s.rate) return;
    for (int j = 0; j < 3; ++j)
        for (auto& f : s.hp[j]) { f = {}; f.prepare(s.rate, float(30 + j*10)); }
    s.low = {}; s.high = {}; s.comp = {}; s.image = {};
    s.low.prepare(s.rate, {30, 50, 70, 90});
    s.high.prepare(s.rate, {8000, 12000, 16000, 20000});
    s.image.k = Pole::coefficient(s.rate, 180);
    s.comp.hf.prepare(s.rate, .001, .08);
    s.comp.lmc.prepare(s.rate, .0002, .12);
}
void Engine::process(Block block) noexcept
{
    auto& s = *impl;
    float inMax = 0, outMax = 0;
    Pair hot{}, live{};
    s.drive.activity = s.comp.reduction = 0;
    if (s.reference.empty()) return;
    s.update(*this);
    const int source = int(s.meter()), requested = int(s.routing());
    const bool showInput = source == 1 || (source == 0 && s.bypass() != 0);
    for (size_t start = 0; start < block.getNumSamples(); start += s.reference.size())
    {
        const auto n = std::min(s.reference.size(), block.getNumSamples() - start);
        auto b = block.getSubBlock(start, n);
        auto* l = b.getChannelPointer(0);
        auto* r = b.getChannelPointer(1);
        for (size_t i = 0; i < n; ++i)
        {
            const Pair x{l[i], r[i]};
            s.inputTap[i] = x;
            inMax = std::max(inMax, peak(x));
            const float g = s.trim.getNextValue();
            const Pair t{x[0]*g, x[1]*g};
            const auto raw = s.raw.tick(x), post = s.trimmed.tick(t);
            const float red = s.red.getNextValue(), white = s.white.getNextValue();
            Pair y{};
            for (int c = 0; c < 2; ++c)
            {
                hot[c] = std::max(hot[c], std::abs(t[c]));
                s.reference[i][c] = raw[c]*red + post[c]*white;
            }
            for (int j = 0; j < 4; ++j)
            {
                const float weight = s.weights[j].getNextValue();
                for (int c = 0; c < 2; ++c)
                    y[c] += weight * (j ? s.hp[j-1][c].tick(t[c]) : t[c]);
            }
            l[i] = y[0]; r[i] = y[1];
        }
        s.drive.process(b);
        for (size_t i = 0; i < n; ++i)
        {
            const auto y = s.middle({l[i], r[i]}, *this, requested, offline);
            l[i] = y[0]; r[i] = y[1];
        }
        s.iron.process(b);
        for (size_t i = 0; i < n; ++i)
        {
            const float g = s.out.getNextValue() * s.processed.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                x = x*g + s.reference[i][c];
                outMax = std::max(outMax, std::abs(x));
                const float v = std::abs(showInput ? s.inputTap[i][c] : x);
                live[c] = std::max(live[c], v);
                if (v >= s.peaks[c] || s.hold[c] <= 0)
                {
                    s.peaks[c] = v;
                    s.hold[c] = int(3*s.rate);
                }
                --s.hold[c];
            }
        }
    }
    inputPeak.store(inMax, std::memory_order_relaxed);
    driveLevel = s.drive.activity;
    reduction = s.comp.reduction;
    outputPeak.store(outMax, std::memory_order_relaxed);
    for (int c = 0; c < 2; ++c)
    {
        heldPeak[c].store(s.peaks[c], std::memory_order_relaxed);
        level[c] = live[c];
        overload[c].store(float(hot[c] > gain(27-18)), std::memory_order_relaxed);
    }
}
}
