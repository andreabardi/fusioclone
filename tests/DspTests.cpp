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
            check(std::abs(p.engine.heldPeak[0].load() - .8f) < 1e-5, "auto input meter");
        }
        set(p, "oversampling_mode", float((q+1)%3));
        run(p,x);
        check(p.getLatencySamples() == latency, "dynamic latency");
    }
    set(p, "input_trim_db", 12);
    p.reset();
    run(p, {{1, .2f}});
    check(p.engine.overload[0] == 1 && p.engine.overload[1] == 0, "overload calibration");
    run(p, Signal(143999), 512);
    check(p.engine.heldPeak[0] == 1, "peak hold early");
    run(p, Signal(1));
    check(p.engine.heldPeak[0] == 0, "peak hold late");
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
    check(response(10) > 2.6 && response(1000) < 1.02, "LF shelf");
    set(p,"violet_hf_gain_db",-9);
    check(response(21000) < .5, "HF shelf");
    set(p,"violet_eq_enabled",0); set(p,"stereo_img_enabled",1);
    set(p,"stereo_width",0);
    check(std::abs(response(1000)-.375) < 1e-5, "mono matrix");
    set(p,"stereo_width",1); set(p,"stereo_space_db",6);
    check(response(20) > 1.5 && response(5000) < 1.01, "side shelf");
    set(p,"stereo_img_enabled",0); set(p,"transformer_enabled",1);
    check(response(30) < response(1000), "transformer LF");
    check(bin(run(p,tone(100)),300) > .001, "transformer harmonics");
}
void compressorTests()
{
    PluginProcessor p;
    p.prepareToPlay(48000,128);
    set(p,"hf_comp_enabled",1); set(p,"hf_comp_threshold_db",-18);
    set(p,"hf_comp_xover_khz",3);
    check(bin(run(p,tone(10000)),10000) < .4, "HF reduction");
    p.reset();
    check(bin(run(p,tone(100)),100) > .79, "LF preservation");
    set(p,"hf_comp_listen",1);
    p.reset();
    check(bin(run(p,tone(100)),100) < .05, "live listen");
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
    for (double rate : {44100., 48000., 96000.})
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
    }
}
void insertTests()
{
    PluginProcessor p;
    p.prepareToPlay(48000,128);
    p.engine.slot = [](Pair x) noexcept -> Pair { return {x[1]*x[1], 0}; };
    set(p,"stereo_img_enabled",1); set(p,"stereo_width",2);
    set(p,"violet_eq_enabled",1); set(p,"violet_lf_gain_db",6);
    const Signal x(9600, {.5f,.25f});
    check(std::abs(run(p,x).back()[0] - .625f*std::pow(10.f,.3f)) < .001, "insert off");
    p.engine.insertIn = true;
    const float g = std::pow(10.f,.3f);
    const float expected[]{1.5f*.0625f*g*g, 1.5f*.0625f*g, .0625f*g*g, .015625f*g*g};
    for (int j = 0; j < 4; ++j)
    {
        set(p,"insert_routing",float(j));
        check(std::abs(run(p,x).back()[0] - expected[j]) < .001, "insert position");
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
    for (int rate:{44100,48000,96000})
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
            set(p,"hf_comp_threshold_db",-20);
            set(p,"stereo_width",float(i%3));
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
