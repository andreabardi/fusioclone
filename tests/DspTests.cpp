#include "PluginProcessor.h"
#include "HoldButton.h"
#include <iostream>
#include <complex>
#include <cstdlib>
#include <new>
#include <chrono>
using namespace fusioclone;
namespace
{
thread_local bool audio = false;
int checks{};
void check(bool ok, const char* message)
{
    ++checks;
    if (!ok) throw std::runtime_error(message);
}
void set(PluginProcessor& p, const char* id, float value)
{
    auto* param = p.parameters.getParameter(id);
    check(param != nullptr, id);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}
using Signal = std::vector<Pair>;
Signal tone(double hz, float level = .8f, int n = 9600, double rate = 48000)
{
    Signal x(n);
    for (int i = 0; i < n; ++i)
    {
        float v = level * float(std::sin(juce::MathConstants<double>::twoPi * i * hz / rate));
        x[i] = {v, -.25f*v};
    }
    return x;
}
Signal run(PluginProcessor& p, Signal x, int size = 257)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, size);
    for (int pos = 0; pos < int(x.size()); pos += size)
    {
        const int n = std::min(size, int(x.size())-pos);
        buffer.setSize(2, n, false, false, true);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) buffer.setSample(c, i, x[pos+i][c]);
        audio = true;
        p.processBlock(buffer, midi);
        audio = false;
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                x[pos+i][c] = buffer.getSample(c, i);
                if (!std::isfinite(x[pos+i][c])) throw std::runtime_error("nonfinite audio");
            }
    }
    return x;
}
double bin(const Signal& x, double hz)
{
    std::complex<double> sum{};
    for (int i = 0; i < 4800; ++i)
        sum += double(x[x.size()-4800+i][0]) * std::polar(1., -juce::MathConstants<double>::twoPi*i*hz/48000);
    return std::abs(sum)/2400;
}
float error(const Signal& x, const Signal& y, int latency = 0, float g = 1)
{
    float result{};
    for (int i = 0; i < int(x.size()); ++i)
        for (int c = 0; c < 2; ++c)
            result = std::max(result, std::abs(x[i][c] - (i < latency ? 0.f : g*y[i-latency][c])));
    return result;
}
void driveTests()
{
    PluginProcessor p;
    check(p.getNumPrograms() == 1 && p.getProgramName(0).isNotEmpty(), "VST3 default program name");
    set(p, "drive_enabled", 1); set(p, "drive_amount", 11);
    double aliases[3]{};
    for (int q = 0; q < 3; ++q)
    {
        set(p, "oversampling_mode", float(q));
        set(p, "drive_density", 1);
        p.prepareToPlay(48000, 128);
        const auto y = run(p, tone(11000));
        // Odd harmonics 3, 5, 7 and 9 fold to 15, 7, 19 and 3 kHz.
        for (int hz : {15000, 7000, 19000, 3000}) aliases[q] += std::pow(bin(y,hz), 2);
        aliases[q] = std::sqrt(aliases[q])/bin(y,11000);
        std::cout << (2<<q) << "x latency=" << p.getLatencySamples()
                  << " selected aliases dBc=" << 20*std::log10(aliases[q]) << '\n';
        check(aliases[q] < .05, "excessive aliasing");
        p.reset();
        check(error(y, run(p, tone(11000), 37)) < 2e-6f, "block dependence");
    }
    check(aliases[1] < aliases[0] && aliases[2] < aliases[0], "oversampling regression");
    for (float d : {0.f, .5f, 1.f})
    {
        set(p, "drive_density", d);
        p.reset();
        const auto y = run(p, tone(1000));
        const double f = bin(y,1000), even = bin(y,2000), odd = bin(y,3000);
        std::cout << "Density=" << d << " gain dB=" << 20*std::log10(f/.8)
                  << " H2=" << even/f << " H3=" << odd/f << '\n';
        check(f > .2 && f < 1.1, "drive gain");
        if (d == 0) check(even > odd, "even harmonics");
        if (d == 1) check(odd > even && odd > .01, "odd harmonics");
    }
    p.reset();
    check(error(run(p, Signal(1024)), Signal(1024)) == 0, "noise default");
    const auto baseline = bin(run(p, tone(1000)), 1000);
    set(p, "drive_makeup_db", 3.3f);
    const auto boosted = bin(run(p, tone(1000)), 1000);
    check(std::abs(20*std::log10(boosted/baseline)-3.3)<.03, "Drive makeup in dB");
    set(p, "drive_makeup_db", -6);
    run(p, tone(1000));
    const auto quiet = run(p, tone(1000));
    set(p, "drive_makeup_db", 6);
    const auto sweep = run(p, tone(1000), 64);
    const auto energy = [](const Signal& signal, int centre) {
        double sum = 0;
        for (int i=centre-24; i<centre+24; ++i) sum += signal[i][0]*signal[i][0];
        return sum;
    };
    // Makeup follows Drive upsampling: only downsampling and the second
    // colour stage remain between the ramp and the output.
    const int mid = 480 + 3*p.getLatencySamples()/4;
    check(std::abs(10*std::log10(energy(sweep,mid)/energy(quiet,mid))-6)<.25,
          "Drive makeup halfway after 10 ms");
    set(p, "drive_makeup_db", 0);
    set(p, "analog_noise_enabled", 1);
    check(error(run(p, Signal(2048)), Signal(2048)) > 0, "noise enabled");
}
void bypassTests()
{
    PluginProcessor p;
    const auto x = tone(1000);
    for (int q = 0; q < 3; ++q)
    {
        set(p, "oversampling_mode", float(q));
        p.prepareToPlay(48000, 128);
        const int latency = p.getLatencySamples();
        if (!q) check(error(run(p,x), x, latency) == 0, "flat path");
        set(p, "drive_enabled", 1); set(p, "transformer_enabled", 1);
        set(p, "output_trim_db", -6); set(p, "input_trim_db", 6);
        for (int by : {1,2})
        {
            set(p, "bypass_mode", float(by)); p.reset();
            check(error(run(p,x), x, latency, by == 1 ? 1.f : std::pow(10.f,.3f)) < 1e-6f, "bypass null");
            check(std::abs(p.engine.heldPeak[0].load() - .8f*(by==1 ? 1.f : std::pow(10.f,.3f))) < 1e-5, "auto bypass meter");
        }
        set(p, "oversampling_mode", float((q+1)%3));
        run(p,x);
        check(p.getLatencySamples() == latency, "dynamic latency");
    }
    set(p, "input_trim_db", 12);
    set(p, "meter_source_mode", 1);
    p.reset();
    run(p, {{1, .2f}});
    check(p.engine.overload[0] == 1 && p.engine.overload[1] == 0, "overload calibration");
    run(p, Signal(143999), 512);
    check(p.engine.heldPeak[0] == 1, "peak hold early");
    run(p, Signal(1));
    check(p.engine.heldPeak[0] == 0, "peak hold late");
    set(p,"drive_enabled",0);
    set(p,"transformer_enabled",0);
    set(p,"bypass_mode",0);
    set(p,"output_trim_db",-6);
    p.reset();
    run(p,Signal(2048,{.2f,.1f}));
    set(p,"meter_source_mode",2);
    run(p,Signal(2048,{.2f,.1f}));
    check(std::abs(p.engine.heldPeak[0]-.2f*std::pow(10.f,.3f))<1e-5f,"meter after output trim");
    set(p,"meter_source_mode",1);
    run(p,Signal(2048,{.2f,.1f}));
    check(p.engine.heldPeak[0]==.2f && p.engine.heldPeak[1]==.1f,"clear output hold on input selection");
    run(p,Signal(2048)); // Flush the delayed active path while still metering input.
    set(p,"meter_source_mode",0);
    run(p,Signal(2048));
    check(p.engine.heldPeak[0]<.01f,"clear input hold on auto selection");
}
void linearTests()
{
    PluginProcessor p;
    p.prepareToPlay(48000, 512);
    set(p,"hpf_freq_hz",2);
    auto response = [&](int hz) { p.reset(); return bin(run(p,tone(hz, .8f, 24000)),hz)/.8; };
    check(std::abs(response(40)-.7071) < .01, "HPF corner");
    check(std::abs(response(20)/response(10)-8) < .2, "HPF slope");
    set(p,"hpf_freq_hz",0);
    set(p,"violet_eq_enabled",1); set(p,"violet_lf_gain_db",9);
    check(response(10) > 2.6 && response(1000) < 1.06, "LF shelf");
    set(p,"violet_hf_gain_db",-9);
    check(response(21000) < .5, "HF shelf");
    set(p,"violet_eq_enabled",0); set(p,"stereo_img_enabled",1);
    set(p,"stereo_width",-6);
    check(std::abs(response(1000)-(.375+.625*std::pow(10.,-.3))) < 1e-5, "minimum width");
    set(p,"stereo_width",0); set(p,"stereo_space_db",6);
    check(response(20) > 1.5 && response(5000) < 1.01, "side shelf");
    set(p,"stereo_img_enabled",0); set(p,"transformer_enabled",1);
    check(response(30) < response(1000), "transformer LF");
    check(bin(run(p,tone(100)),300) > .001, "transformer harmonics");
}
void compressorTests()
{
    PluginProcessor p;
    p.prepareToPlay(48000,128);
    set(p,"hf_comp_enabled",1); set(p,"hf_comp_threshold_db",-10);
    set(p,"hf_comp_xover_khz",3);
    check(bin(run(p,tone(10000)),10000) < .4, "HF reduction");
    p.reset();
    check(bin(run(p,tone(100)),100) > .79, "LF preservation");
    p.reset();
    run(p,tone(500));
    check(p.engine.reduction.load()==0,"low mids should not trigger HF compression");
    set(p,"hf_comp_listen",1);
    p.reset();
    check(bin(run(p,tone(100)),100) < .05, "live listen");
    for (int listen : {1,0})
    {
        set(p,"hf_comp_listen",float(listen));
        set(p,"hf_comp_xover_khz",8);
        set(p,"hf_comp_threshold_db",10);
        p.reset();
        const auto probe = tone(12000,.1f,48000);
        const double open = bin(run(p,probe),12000);
        set(p,"hf_comp_threshold_db",-10);
        const double compressed = bin(run(p,probe),12000);
        std::cout << "HF listen=" << listen << " threshold sweep dB="
                  << 20*std::log10(compressed/open) << '\n';
        check(open>.08 && compressed<.8*open,"HF threshold sweep");
    }
    set(p,"hf_comp_listen",1);
    p.setNonRealtime(true);
    p.reset();
    check(bin(run(p,tone(100)),100) > .79, "offline listen suppression");
    p.setNonRealtime(false);
    set(p,"hf_comp_listen",0);
    set(p,"hf_comp_mode",1);
    const auto x = tone(1000);
    auto render = [&](float mix) { set(p,"lmc_wet_dry_pct",mix); p.reset(); return run(p,x); };
    auto dry = render(0), wet = render(100), half = render(50);
    check(error(dry,x,p.getLatencySamples()) == 0, "LMC dry");
    check(bin(wet,1000) < .3, "LMC wet");
    for (size_t i = 0; i < x.size(); ++i)
        for (int c = 0; c < 2; ++c) dry[i][c] = .5f*(dry[i][c]+wet[i][c]);
    check(error(dry,half) < 1e-6f, "LMC parallel");
    juce::MemoryBlock state;
    p.getStateInformation(state);
    PluginProcessor restored;
    restored.setStateInformation(state.getData(), int(state.getSize()));
    restored.prepareToPlay(48000,128);
    check(error(run(restored,x),half) < 1e-6f, "mode recall");
}
void automationTests()
{
    for (double rate : {44100., 48000., 88200., 96000., 192000.})
    {
        PluginProcessor p;
        p.prepareToPlay(rate, 64);
        const Signal dc(317, {.5f, -.25f});
        run(p, dc);
        for (int by : {1,2,0,2,1,0})
        {
            set(p,"bypass_mode",float(by));
            check(error(run(p,dc),dc) < .0001f, "interrupted bypass gain");
        }
        run(p, Signal(2048));
        for (auto id : {"drive_enabled","transformer_enabled","violet_eq_enabled",
                        "hf_comp_enabled","stereo_img_enabled"}) set(p,id,1);
        set(p,"drive_amount",11);
        set(p,"violet_hf_gain_db",9);
        for (int j : {3,1,0,2,3})
        {
            set(p,"hpf_freq_hz",float(j));
            set(p,"violet_hf_freq_khz",float(j));
            set(p,"hf_comp_mode",float(j%2));
            run(p, tone(5000,.5f,317,rate));
        }
        const auto x = tone(1000,.5f,4096,rate);
        p.reset();
        const auto y = run(p,x,1);
        p.reset();
        check(error(y,run(p,x,513)) < 1e-5f, "full chain block independence");
        p.prepareToPlay(rate,8192);
        check(error(y,run(p,x,4096)) == 0, "offline chunking changes audio");
        p.reset();
        check(p.engine.driveLevel==0 && p.engine.reduction==0,"reset clears activity");
    }
}
void stereoLoop()
{
    PluginProcessor p;
    auto layout=p.getBusesLayout();
    layout.inputBuses.set(1,juce::AudioChannelSet::stereo());
    layout.outputBuses.set(1,juce::AudioChannelSet::stereo());
    check(p.setBusesLayout(layout),"stereo loop buses");
    juce::MidiBuffer midi;
    for(int q : {0,1,2})
    for(int size : {32,128,512})
    {
        set(p,"oversampling_mode",float(q));
        p.prepareToPlay(48000,size);
        const int half=p.getLatencySamples()/2;
        juce::AudioBuffer<float> b(4,size);
        for(int route : {0,1})
        for(int side : {0,1})
        {
            set(p,"insert_routing",float(route));
            set(p,"bypass_mode",0);
            set(p,"violet_eq_enabled",0);
            p.engine.insertIn=true;
            p.reset();
            // Simulated external -6.02 dB effect with exactly one block of delay.
            b.clear();
            int send=-1, out=-1;
            for(int start=0;start<2*size+2*half;start+=size)
            {
                b.clear(0,0,size); b.clear(1,0,size);
                if(!start) b.setSample(side,0,.25f);
                b.applyGain(.5f);
                p.processBlock(b,midi);
                bool exact=true;
                for(int i=0;i<size;++i)
                {
                    if(b.getSample(side+2,i)!=0) send=start+i;
                    if(b.getSample(side,i)!=0) out=start+i;
                    exact &= b.getSample(side+2,i)==(start+i==half ? .125f : 0.f)
                          && b.getSample(side,i)==(start+i==size+2*half ? .0625f : 0.f)
                          && b.getSample(1-side,i)==0 && b.getSample(3-side,i)==0;
                }
                check(exact,"loop impulse, gain or stereo isolation");
            }
            if(!side && !route)
                std::cout<<"loop block="<<size<<" send="<<send<<" return="<<out-send-size<<" total="<<out<<'\n';
        }
        set(p,"violet_eq_enabled",1);
        set(p,"violet_lf_gain_db",6);
        for(int route : {0,1})
        {
            set(p,"insert_routing",float(route));
            p.engine.insertIn=false;
            p.reset();
            const float g=std::pow(10.f,.3f);
            for(int state : {0,1,2,3,1,0})
            {
                p.engine.insertIn=state!=0;
                set(p,"bypass_mode",float(state>1 ? state-1 : 0));
                for(int start=0;start<8192;start+=size)
                {
                    for(int c=0;c<4;++c)
                        std::fill_n(b.getWritePointer(c),size,.25f/(1<<c));
                    p.processBlock(b,midi);
                    if(state==0 && start<4096) continue;
                    for(int c=0;c<2;++c)
                    {
                        const float tap=.25f/(1<<c)*(route ? 1.f : g);
                        check(std::all_of(b.getReadPointer(c+2),b.getReadPointer(c+2)+size,
                              [&](float s){return std::abs(s-tap)<.001f;}),"send discontinuity");
                        const float expected=.25f/(1<<c)*(state==0 ? g : state==1 ? (route ? g : 1.f)*.25f : 1.f);
                        if(start>=4096) check(std::abs(b.getSample(c,size-1)-expected)<.001f,"insert or bypass");
                    }
                }
            }
        }
    }
}
void insertTests()
{
    stereoLoop();
    for (int mask=0;mask<4;++mask)
    {
        PluginProcessor host;
        auto buses=host.getBusesLayout();
        buses.inputBuses.set(1,juce::AudioChannelSet::mono());
        check(!host.setBusesLayout(buses),"reject mono return");
        const auto stereo=juce::AudioChannelSet::stereo();
        buses.inputBuses.set(1,mask&1 ? stereo : juce::AudioChannelSet::disabled());
        buses.outputBuses.set(1,mask&2 ? stereo : juce::AudioChannelSet::disabled());
        check(host.setBusesLayout(buses),"auxiliary layout");
        host.prepareToPlay(48000,64);
        juce::AudioBuffer<float> block(mask ? 4 : 2,513);
        juce::MidiBuffer midi;
        for (int route=0;route<4;++route)
        for (bool enabled : {false,true})
        {
            host.engine.insertIn=enabled;
            set(host,"insert_routing",float(route));
            host.reset();
            for (int ch=0;ch<block.getNumChannels();++ch)
                std::fill_n(block.getWritePointer(ch),513,.5f/(1<<ch));
            audio=true;
            host.processBlock(block,midi);
            audio=false;
            const bool ms=route>=2;
            const Pair expected=enabled && (mask&1) ? (ms ? Pair{.1875f,.0625f} : Pair{.125f,.0625f}) : Pair{.5f,.25f};
            const Pair aux=mask&2 ? (ms ? Pair{.375f,.125f} : Pair{.5f,.25f}) : Pair{.125f,.0625f};
            for(int c=0;c<2;++c)
            {
                check(block.getSample(c,512)==expected[c],"main after aux return");
                if(mask) check(block.getSample(2+c,512)==aux[c],"send tap or read-only input");
            }
        }
    }
    PluginProcessor p;
    p.prepareToPlay(48000,128);
    p.engine.slot = [](Pair x) noexcept -> Pair { return {x[1]*x[1], 0}; };
    set(p,"stereo_img_enabled",1); set(p,"stereo_width",6);
    set(p,"violet_eq_enabled",1); set(p,"violet_lf_gain_db",6);
    const Signal x(9600, {.5f,.25f});
    const float g = std::pow(10.f,.3f);
    check(std::abs(run(p,x).back()[0] - (.375f+.125f*g)*g) < .001, "insert off");
    p.engine.insertIn = true;
    const float expected[]{.5f*(1+g)*.0625f*g*g, .5f*(1+g)*.0625f*g, .015625f*g*g*g*g, .015625f*g*g};
    for (int j = 0; j < 4; ++j)
    {
        set(p,"insert_routing",float(j));
        check(std::abs(run(p,x).back()[0] - expected[j]) < .001, "insert position");
    }
    set(p,"stereo_img_enabled",0);
    set(p,"violet_eq_enabled",0);
    p.engine.slot = [](Pair v) noexcept -> Pair { return {v[0],-v[1]}; };
    for (int j : {2,3})
    {
        set(p,"insert_routing",float(j));
        const auto swapped = run(p,x).back();
        check(swapped[0]==.25f && swapped[1]==.5f,"M/S Side inversion with Image out");
    }
    p.engine.slot = [](Pair) noexcept -> Pair { return {}; };
    set(p,"hf_comp_enabled",1);
    set(p,"hf_comp_threshold_db",-10);
    set(p,"hf_comp_xover_khz",3);
    for (int j : {0,1,2,3})
    {
        set(p,"insert_routing",float(j));
        p.reset();
        check(bin(run(p,tone(12000)),12000)==0,"silent insert return");
        check((p.engine.reduction.load()>0)==(j!=1),"only stereo PRE precedes HF detector");
    }
    set(p,"input_trim_db",6);
    set(p,"output_trim_db",-12);
    for (int by : {1,2})
    {
        set(p,"bypass_mode",float(by));
        p.reset();
        check(error(run(p,x),x,p.getLatencySamples(),by==1 ? 1.f : g)<1e-6f,"bypass skips silent return");
    }
}
}

void panelTests()
{
    PluginProcessor p;
    p.setRateAndBufferSizeDetails(48000,64);
    p.prepareToPlay(48000,64);
    juce::AudioBuffer<float> audioBlock(2,64);
    auto cc=[&](int ch,int num,int v)
    {
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(ch,num,v),0);
        audioBlock.clear();
        audio=true;
        p.processBlock(audioBlock,midi);
        audio=false;
        p.applyMidi();
    };
    for (int i=0;i<=p.insertTarget;++i)
    {
        p.learning=i;
        cc(3,i,127);
        check(p.bindings[i]==257+i && p.learning==-1,"learn");
        check(i==p.insertTarget ? p.engine.insertIn.load() : p.getParameters()[i]->getValue()>.999f,"CC maximum");
    }
    juce::TemporaryFile temp(".fusion");
    check(p.savePreset(temp.getFile()),"preset write");
    juce::MemoryBlock state;
    p.getStateInformation(state);
    cc(2,0,0);
    check(p.getParameters()[0]->getValue()==1,"channel isolation");
    cc(3,0,0); cc(3,27,0);
    check(!p.engine.insertIn && p.getParameters()[0]->getValue()==0,"CC minimum");
    p.bindings[0]=0;
    check(p.loadPreset(temp.getFile()) && p.engine.insertIn && p.getParameters()[0]->getValue()==1 && !p.bindings[0],"preset recall");
    auto legacy = p.parameters.copyState();
    legacy.removeChild(legacy.getChildWithProperty("id","drive_makeup_db"),nullptr);
    set(p,"drive_makeup_db",3.3f);
    legacy.removeProperty("model",nullptr);
    legacy.getChildWithProperty("id","stereo_width").setProperty("value",1,nullptr);
    legacy.getChildWithProperty("id","hf_comp_threshold_db").setProperty("value",-24,nullptr);
    temp.getFile().replaceWithText(legacy.toXmlString());
    check(p.loadPreset(temp.getFile()) && p.parameters.getRawParameterValue("stereo_width")->load()==0
          && p.parameters.getRawParameterValue("hf_comp_threshold_db")->load()==-10
          && p.parameters.getRawParameterValue("drive_makeup_db")->load()==0,"legacy preset migration");
    temp.getFile().replaceWithText("<Fusioclone/>");
    check(!p.loadPreset(temp.getFile()) && p.engine.insertIn,"reject incomplete preset");
    p.setStateInformation(state.getData(),int(state.getSize()));
    check(p.bindings[0]==257,"session bindings");
    p.learning=1;
    cc(3,0,0);
    check(!p.bindings[0] && p.bindings[1]==257,"CC reassignment");
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* panel=editor->getChildComponent(0);
    check(panel!=nullptr,"panel");
    auto capture=[&](const char* name)
    {
        auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        check(image.isValid(),"editor render");
        if (std::getenv("FUSIOCLONE_CAPTURE"))
        {
            juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(name));
            stream.setPosition(0); stream.truncate();
            check(juce::PNGImageFormat().writeImageToStream(image,stream),"PNG");
        }
    };
    capture("active.png");
    for (auto* param:p.getParameters()) param->setValueNotifyingHost(param->getDefaultValue());
    p.engine.insertIn=false;
    editor.reset(p.createEditor());
    panel=editor->getChildComponent(0);
    editor->setSize(1440,366);
    capture("front.png");
    auto* menu=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("factory"));
    check(menu && menu->getNumItems()==25,"factory menu");
    auto value=[&](const char* id){return p.parameters.getRawParameterValue(id)->load();};
    set(p,"input_trim_db",-3);
    auto probe=tone(15000,.67f);
    auto bass=tone(60,.22f);
    for(size_t i=0;i<probe.size();++i)
        for(int c=0;c<2;++c) probe[i][c]+=bass[i][c];
    auto neutral=run(p,probe,64);
    for (int i=2;i<=menu->getNumItems();++i)
    {
        menu->setSelectedId(i,juce::sendNotificationSync);
        check(value("input_trim_db")==-3 && value("hf_comp_listen")==0,"factory recall");
        if (i>=23)
            check(std::abs(value("drive_makeup_db")-3.6f)<.01f
                  && std::abs(value("violet_lf_gain_db")-4.3f)<.01f
                  && value("hf_comp_enabled")==float(i>=24)
                  && value("transformer_enabled")==float(i==25),"demo recall");
        auto wet=run(p,probe,64);
        double delta=0;
        for(size_t n=4800;n<wet.size();++n) delta+=std::abs(wet[n][0]-neutral[n][0]);
        check(delta>.01,"factory preset must change audio");
        if(i==10) check(value("hf_comp_threshold_db")==-3 && std::abs(value("hf_comp_xover_khz")-8)<.01,"de-esser");
        if(i==11) check(value("stereo_width")==6 && std::abs(value("stereo_space_db")-9.6f)<.01,"pad");
        if(i==19) check(value("hpf_freq_hz")==3 && value("transformer_enabled")==1,"lo-fi");
    }
    menu->setSelectedId(1,juce::sendNotificationSync);
    check(std::abs(value("drive_makeup_db"))<.01f,"neutral makeup");
    check(std::abs(bin(run(p,probe,64),15000)-bin(neutral,15000))<.001,"neutral restore");
    set(p,"input_trim_db",0);
    auto click=[&](juce::Component* c)
    {
        check(c && c->isVisible(),"visible control");
        auto pos=c->getLocalBounds().getCentre().toFloat();
        auto now=juce::Time::getCurrentTime();
        juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),pos,
            juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,c,c,now,pos,now,1,false);
        c->mouseDown(event);
        c->mouseUp(event);
    };
    auto knob=[&](const char* id,double value)
    {
        auto* s=dynamic_cast<juce::Slider*>(panel->findChildWithID(id));
        check(s!=nullptr,"panel slider");
        s->setValue(value,juce::sendNotificationSync);
    };
    auto input=tone(1000);
    knob("output_trim_db",-12);
    check(std::abs(bin(run(p,input,64),1000)-.8*std::pow(10.,-.6))<.001,"editor output trim");
    knob("output_trim_db",0);
    knob("drive_amount",11);
    knob("drive_density",1);
    auto* drive=panel->findChildWithID("drive_enabled");
    click(drive);
    check(bin(run(p,input,64),3000)>.01,"editor Drive IN harmonics");
    click(drive);
    check(bin(run(p,input,64),3000)<.0001,"editor Drive OUT");
    for (auto* child:panel->getChildren())
        if (auto* b=dynamic_cast<juce::Button*>(child); b && b->getButtonText()=="MIDI LEARN")
        {
            click(b);
            auto* pick=panel->getComponentAt(drive->getBounds().getCentre());
            check(pick && pick->getComponentID()=="pick:drive_enabled","learn interception");
            click(pick);
            check(p.learning==5 && !p.parameters.getRawParameterValue("drive_enabled")->load(),"select without toggle");
            cc(4,74,127);
            check(p.bindings[5]==459 && bin(run(p,input,64),3000)>.01,"learned CC to audio");
            cc(4,74,0);
            break;
        }
    check(p.bindings[5]==459,"MIDI LEARN button");
    knob("drive_amount",1);
    knob("drive_density",.5);
    for (auto* child:panel->getChildren())
        if (auto* b=dynamic_cast<juce::Button*>(child); b && b->getButtonText()=="REAR")
        {
            b->onClick();
            check(b->getButtonText()=="FRONT","rear toggle");
            capture("rear.png");
            b->onClick();
            break;
        }
    editor->setSize(1008,256);
    capture("small.png");
    int holds=0;
    for (auto* child:panel->getChildren())
        if (auto* b=dynamic_cast<HoldButton*>(child); b && b->longPress)
        {
            ++holds;
            const auto id=b->getComponentID();
            const bool hf=id=="hf_comp_enabled";
            auto* mode=p.parameters.getRawParameterValue(hf ? "hf_comp_mode" :
                                                         id=="slot" ? "insert_routing" : "bypass_mode");
            const int duration=hf ? 5000 : 2000;
            b->advance(duration-1);
            check(mode->load()==0,"hold threshold");
            b->advance(duration);
            b->advance(duration+100);
            b->onClick();
            check(mode->load()==(hf ? 1 : 2),"hold fires once");
            check(!p.engine.insertIn && !p.parameters.getRawParameterValue("hf_comp_enabled")->load(),
                  "hold suppresses short press");
        }
    check(holds==3,"all hold buttons");
}

void stressTests()
{
    using Clock=std::chrono::steady_clock;
    for (int q=0;q<3;++q)
    for (int rate:{44100,48000,88200,96000,192000})
    for (int size:{32,128,1024})
    {
        PluginProcessor p;
        set(p,"oversampling_mode",float(q));
        p.prepareToPlay(rate,size);
        double elapsed=0;
        juce::AudioBuffer<float> b(2,size);
        juce::MidiBuffer midi;
        const char* toggles[]{"drive_enabled","violet_eq_enabled","hf_comp_enabled","stereo_img_enabled","transformer_enabled"};
        for (int i=0;i<256;++i)
        {
            int mask=(i*13)%32;
            for (int j=0;j<5;++j) set(p,toggles[j],float((mask>>j)&1));
            set(p,"bypass_mode",float((i/32)%3));
            set(p,"hf_comp_mode",float((i/32)%2));
            set(p,"insert_routing",float((i/8)%4));
            set(p,"hpf_freq_hz",float(i%4));
            set(p,"drive_amount",float(1+i%11));
            set(p,"violet_lf_gain_db",float(i%19-9));
            set(p,"hf_comp_threshold_db",float(i%21-10));
            set(p,"stereo_width",float(i%13-6));
            p.engine.insertIn=i%3!=0;
            for (int j=0;j<size;++j)
            {
                float x=float(std::sin(.125*(i*size+j)))*(i%5)*.4f;
                b.setSample(0,j,x); b.setSample(1,j,-x*.4f);
            }
            auto start=Clock::now();
            audio=true;
            p.processBlock(b,midi);
            audio=false;
            elapsed+=std::chrono::duration<double>(Clock::now()-start).count();
            for (int c=0;c<2;++c) for (int j=0;j<size;++j)
                if (!std::isfinite(b.getSample(c,j))) throw std::runtime_error("stress nonfinite");
        }
        std::cout<<"load "<<(2<<q)<<"x "<<rate<<" Hz "<<size<<" samples: "<<elapsed*rate*100/(256*size)<<"% audio duration\n";
    }
}

// Catch ordinary C++ allocations on the callback thread, including in Release.
void* operator new(std::size_t n)
{
    if (audio) std::abort();
    if (auto* ptr = std::malloc(n ? n : 1)) return ptr;
    throw std::bad_alloc();
}
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
int main(int argc,char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    try
    {
        if (argc>1 && std::string(argv[1])=="panel") panelTests();
        else if (argc>1 && std::string(argv[1])=="stress") stressTests();
        else { driveTests(); bypassTests(); linearTests(); compressorTests(); insertTests(); automationTests(); }
        std::cout << checks << " checks passed\n";
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
