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
    struct State { float band{}, low{}; } filters[4][2];
    float k[4]{}, damping[4]{};
    float cachedA{}, slope[4]{}, scale[4]{};
    Ramp weight[4], level;
    void prepare(double rate, std::array<float, 4> frequencies, std::array<float,4> inverseQ)
    {
        for (int j = 0; j < 4; ++j)
        {
            k[j] = float(std::tan(juce::MathConstants<double>::pi * frequencies[j]/rate));
            damping[j] = inverseQ[j];
        }
    }
    void process(Pair& x, bool high) noexcept
    {
        // TPT state-variable shelves. A is the midpoint amplitude gain.
        const float A = level.getNextValue();
        if (cachedA != A)
        {
            cachedA = A;
            const float root = std::sqrt(A);
            for (int j = 0; j < 4; ++j)
            {
                const float g = high ? k[j]*root : k[j]/root;
                slope[j] = g;
                scale[j] = 1/(1+g*(damping[j]+g));
            }
        }
        Pair sum{};
        for (int j = 0; j < 4; ++j)
        {
            const float w = weight[j].getNextValue();
            const float g = slope[j], d = damping[j], norm = scale[j];
            for (int c = 0; c < 2; ++c)
            {
                auto& s = filters[j][c];
                const float hp = (x[c]-s.low-(d+g)*s.band)*norm;
                const float bp = s.band+g*hp, lp = s.low+g*bp;
                s.band = 2*bp-s.band;
                s.low = 2*lp-s.low;
                sum[c] += w * (d*bp+(A+1)*(high ? hp : lp));
            }
        }
        for (int c = 0; c < 2; ++c) x[c] += (A-1)*sum[c];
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
    float reduction(float level, float threshold, float slope, bool active) noexcept
    {
        env = std::lerp(level, env, level > env ? attack : release);
        return active && env > threshold ? std::pow(threshold / env, slope) : 1.f;
    }
};

struct Compressor
{
    Detector hf, lmc;
    Pole split[2], detectorLow[2], detectorReject[2];
    Ramp enabled, mode, threshold, crossover, wet, listen;
    float reduction{};
    Pair tick(Pair x, bool offline) noexcept
    {
        const float k = crossover.getNextValue();
        Pair band;
        for (int c = 0; c < 2; ++c) band[c] = x[c] - split[c].low(x[c], k);
        const float limit = threshold.getNextValue();
        const auto balance = mode.getNextValue();
        const float amount = enabled.getNextValue();
        // Reject low-mid energy in the detector without changing the audio crossover.
        Pair key;
        for (int c=0; c<2; ++c)
        {
            const float hp = band[c]-detectorLow[c].low(band[c],k);
            key[c] = hp-detectorReject[c].low(hp,k);
        }
        // Restore unity sensitivity at X-Over after three high-pass poles.
        const float highGain = hf.reduction(2.828427f*peak(key), limit, .75f, amount>0 && balance<1);
        const float fullGain = lmc.reduction(peak(x), limit, .95f, amount>0 && balance>0);
        const float mix = wet.getNextValue();
        const float monitor = listen.getNextValue();
        if (amount == 0) return x; // Both envelopes and all ramps have advanced.
        Pair high, full;
        for (int c = 0; c < 2; ++c)
        {
            high[c] = x[c] + (highGain - 1) * band[c];
            band[c] *= highGain;
            full[c] = x[c] * std::lerp(1.f, fullGain, mix);
        }
        reduction = std::max(reduction, 1.f - std::lerp(highGain, fullGain, balance));
        if (amount == 1 && balance == 0 && (offline || monitor == 0)) return high;
        if (amount == 1 && balance == 1) return full;
        return blend(x, blend(blend(high, band, offline ? 0.f : monitor), full, balance), amount);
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
        const float mix = enabled.getNextValue();
        return mix == 0 ? x : blend(x, decode(ms), mix);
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
          driveMakeup = bind("drive_makeup_db"),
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
    std::vector<Pair> reference;
    double rate{};
    int route{}, hold[2]{};
    Pair peaks{};
    bool meteringInput{};
    bool initial = true;
    bool pristine{}, ramping{};

    void update(Engine& owner, bool hasReturn) noexcept
    {
        ramping = false;
        auto set = [&](auto& r, float v, bool colour = false)
        {
            if (initial)
            {
                if (!colour) r.reset(rate, .02);
                r.setCurrentAndTargetValue(v);
            }
            else r.setTargetValue(v);
            ramping |= r.isSmoothing();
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
        set(drive.makeupGain, gain(driveMakeup()), true);
        set(eq, eqIn()); set(low.level, gain(.5f*lg())); set(high.level, gain(.5f*hg()));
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
        // Provisional detector reference: dial zero = +4 dBu.
        set(comp.enabled, compIn()); set(comp.mode, mode()); set(comp.threshold, gain(limit()+4-calibration));
        set(comp.crossover, Pole::coefficient(rate, cross()*1000));
        set(comp.wet, wet()*.01f); set(comp.listen, listen());
        set(image.enabled, imgIn()); set(image.space, gain(space())); set(image.width, gain(width()));
        if (initial) route = int(routing());
        slotTarget = (hasReturn || owner.slot) && owner.insertIn.load() ? 1.f : 0.f;
        if (initial)
        {
            slotMix.reset(rate, .01);
            slotMix.setCurrentAndTargetValue(slotTarget);
        }
        initial = false;
    }

    Pair middle(Pair x, Engine& owner, int requested, bool offline, const Pair* returned, Pair* send) noexcept
    {
        // Change domains only at zero wet contribution.
        if (requested != route && slotMix.getCurrentValue() == 0) route = requested;
        slotMix.setTargetValue(requested == route ? slotTarget : 0.f);
        const float mix = slotMix.getNextValue();
        auto insert = [&](int position)
        {
            if (route != position) return;
            const auto tap = route >= 2 ? encode(x) : x;
            if (send) *send = tap;
            if (mix == 0 || (!returned && !owner.slot)) return;
            const auto y = returned ? *returned : owner.slot(tap);
            x = blend(x, route >= 2 ? decode(y) : y, mix);
        };
        insert(1);
        auto filtered = x;
        low.process(filtered, false);
        high.process(filtered, true);
        const float eqMix = eq.getNextValue();
        if (eqMix == 1) x = filtered;
        else if (eqMix != 0) x = blend(x, filtered, eqMix);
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
    // Reuse the existing sub-block loop for large offline host buffers.
    auto chunk = spec;
    chunk.maximumBlockSize = std::min<juce::uint32>(spec.maximumBlockSize, 1024);
    s.drive.prepare(chunk);
    s.iron.prepare(chunk);
    s.raw.ring.resize(getLatencySamples());
    s.trimmed.ring.resize(getLatencySamples());
    s.reference.resize(chunk.maximumBlockSize);
    reset();
}
void Engine::reset() noexcept
{
    auto& s = *impl;
    inputPeak = outputPeak = driveLevel = reduction = 0;
    s.initial = true;
    s.pristine = true;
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
    // Fit to the three supplied graph samples per switch position.
    s.low.prepare(s.rate, {118.17f,188.10f,304.09f,558.58f}, {1.897f,1.913f,1.723f,1.834f});
    s.high.prepare(s.rate, {2654,3917,4875,5754}, {1.868f,1.757f,1.911f,1.926f});
    s.image.k = Pole::coefficient(s.rate, 180);
    s.comp.hf.prepare(s.rate, .001, .08);
    s.comp.lmc.prepare(s.rate, .0002, .12);
}
void Engine::process(Block block) noexcept
{
    process(block,false,false);
}
void Engine::process(Block block, bool hasReturn, bool hasSend) noexcept
{
    auto& s = *impl;
    float inMax = 0, outMax = 0;
    Pair hot{}, live{};
    s.drive.activity = s.comp.reduction = 0;
    if (s.reference.empty()) return;
    s.update(*this,hasReturn);
    const int source = int(s.meter()), requested = int(s.routing());
    // Only skip known-zero state. Never truncate a filter tail or skip a return.
    if (s.pristine && !s.ramping && !hasReturn && !hasSend && !slot
        && requested == s.route && s.drive.noise.getCurrentValue() == 0)
    {
        const auto silent = [&](int c)
        {
            auto* p = block.getChannelPointer(c);
            return std::all_of(p, p + block.getNumSamples(), [](float v){ return v == 0; });
        };
        if (block.getNumSamples() == 0 || (silent(0) && silent(1))) return;
    }
    s.pristine = false;
    const bool showInput = source == 1;
    if (showInput != s.meteringInput)
    {
        s.meteringInput = showInput;
        s.peaks = {};
        s.hold[0] = s.hold[1] = 0;
    }
    const int holdSamples = int(3*s.rate);
    auto meter = [&](int c, float v)
    {
        live[c] = std::max(live[c], v);
        if (v >= s.peaks[c] || s.hold[c] <= 0)
        {
            s.peaks[c] = v;
            s.hold[c] = holdSamples;
        }
        --s.hold[c];
    };
    for (size_t start = 0; start < block.getNumSamples(); start += s.reference.size())
    {
        const auto n = std::min(s.reference.size(), block.getNumSamples() - start);
        auto b = block.getSubBlock(start, n);
        auto* l = b.getChannelPointer(0);
        auto* r = b.getChannelPointer(1);
        for (size_t i = 0; i < n; ++i)
        {
            const Pair x{l[i], r[i]};
            if (showInput)
                for (int c = 0; c < 2; ++c) meter(c, std::abs(x[c]));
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
        auto main = b.getSubsetChannelBlock(0,2);
        s.drive.process(main);
        for (size_t i = 0; i < n; ++i)
        {
            // JUCE overlays auxiliary input and output on the same channels.
            Pair returned{}, send{};
            if (hasReturn) returned = {b.getSample(2,i), b.getSample(3,i)};
            const auto y = s.middle({l[i], r[i]}, *this, requested, offline,
                                    hasReturn ? &returned : nullptr, hasSend ? &send : nullptr);
            if (hasSend)
            {
                b.setSample(2,i,send[0]);
                b.setSample(3,i,send[1]);
            }
            l[i] = y[0]; r[i] = y[1];
        }
        s.iron.process(main);
        for (size_t i = 0; i < n; ++i)
        {
            const float g = s.out.getNextValue() * s.processed.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                auto& x = b.getChannelPointer(c)[i];
                x = x*g + s.reference[i][c];
                outMax = std::max(outMax, std::abs(x));
                if (!showInput) meter(c, std::abs(x));
            }
        }
    }
    inputPeak.store(inMax, std::memory_order_relaxed);
    driveLevel.store(std::sqrt(s.drive.activity), std::memory_order_relaxed);
    reduction.store(s.comp.reduction, std::memory_order_relaxed);
    outputPeak.store(outMax, std::memory_order_relaxed);
    for (int c = 0; c < 2; ++c)
    {
        heldPeak[c].store(s.peaks[c], std::memory_order_relaxed);
        level[c].store(live[c], std::memory_order_relaxed);
        overload[c].store(float(hot[c] > gain(27-calibration)), std::memory_order_relaxed);
    }
}
}
