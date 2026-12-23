#include "PluginProcessor.h"
#include "HoldButton.h"
#include "FactoryPresets.h"

namespace fusioclone
{
namespace
{
using namespace juce;
const Colour amber(0xffffbf63), blue(0xff79c9ff), red(0xffff6858), ink(0xff19191d);

struct ThresholdSlider final : Slider
{
    double proportionOfLengthToValue(double p) override { return Slider::proportionOfLengthToValue(1-p); }
    double valueToProportionOfLength(double v) override { return 1-Slider::valueToProportionOfLength(v); }
};

struct RackStyle final : LookAndFeel_V4
{
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float v,
                          float start, float end, Slider& s) override
    {
        const float r = std::min(w,h)*.40f;
        g.addTransform(AffineTransform::translation(x+w*.5f,y+h*.5f));
        g.setColour(Colours::white);
        for (int i=0; i<=10; ++i)
        {
            const auto a = std::lerp(start,end,i*.1f);
            float t = r + (i%5 ? 5 : 8);
            g.drawLine((r+2)*std::sin(a),-(r+2)*std::cos(a),t*std::sin(a),-t*std::cos(a),1.4f);
        }
        g.setColour(Colours::black.withAlpha(.46f));
        g.fillEllipse(-r-3,-r+2,2*r+4,2*r+4);
        g.setGradientFill(ColourGradient(Colours::whitesmoke,-r,-r,Colours::darkgrey,r,r,false));
        g.fillEllipse(-r,-r,r*2,r*2);
        const auto cap = s.findColour(Slider::rotarySliderFillColourId);
        g.setGradientFill(ColourGradient(cap.brighter(.45f),-r,-r,cap.darker(.5f),r,r,false));
        g.fillEllipse(-r+3,-r+3,2*r-6,2*r-6);
        g.setColour(Colours::white);
        if (s.isMouseOverOrDragging() || s.hasKeyboardFocus(true))
            g.drawEllipse(-r,-r,2*r,2*r,2);
        g.addTransform(AffineTransform::rotation(std::lerp(start,end,v)));
        g.fillRoundedRectangle(-1.6f,-r,3.2f,r*.87f,1);
    }

    void drawButtonBackground(Graphics& g, Button& b, const Colour& c, bool over, bool down) override
    {
        auto box = b.getLocalBounds().toFloat();
        g.setColour(Colour(0xff101013));
        g.fillRoundedRectangle(box,3);
        auto face = down ? c.darker() : over ? c.brighter(.2f) : c;
        g.setGradientFill(ColourGradient(face.brighter(.15f),0,2,face.darker(.19f),0,box.getHeight(),false));
        g.fillRoundedRectangle(box.reduced(2),2);
        if (b.hasKeyboardFocus(true))
        {
            g.setColour(Colours::white);
            g.drawRoundedRectangle(box.reduced(1),2,2);
        }
    }
};

struct Panel final : Component, private Timer
{
    PluginProcessor& p;
    RackStyle style;
    TooltipWindow tips{this,600};
    using State = AudioProcessorValueTreeState;
    OwnedArray<Slider> knobs;
    OwnedArray<ComboBox> choices;
    OwnedArray<HoldButton> switches;
    OwnedArray<State::SliderAttachment> sliders;
    OwnedArray<State::ComboBoxAttachment> menus;
    std::unique_ptr<FileChooser> chooser;
    Slider *cross{}, *wet{};
    HoldButton *learn{}, *rear{}, *listen{};
    bool back{}, white{};
    bool picking{};
    int waiting=-1;
    String confirmation;
    uint32 confirmedAt{};
    struct Picker : Component
    {
        Component* control{};
        std::function<void(bool)> select;
        void mouseDown(const MouseEvent& e) override { select(e.mods.isPopupMenu()); }
    };
    OwnedArray<Picker> targets;
    ComboBox factory;
    float levels[2]{}, hot[2]{}, drive{}, compression{};
    float input{}, output{};

    float raw(const char* id) const { return p.parameters.getRawParameterValue(id)->load(); }
    void set(const char* id, float value)
    {
        auto* param = p.parameters.getParameter(id);
        if (raw(id)==value) return;
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(float(value)));
        param->endChangeGesture();
    }
    HoldButton* button(String text, int x, int y, int w, std::function<void()> fn)
    {
        auto* b = switches.add(new HoldButton);
        b->setButtonText(text);
        b->setBounds(x,y,w,y==8 || y==324 ? 32 : 40);
        b->onClick = [b,fn] { if (!b->fired) fn(); };
        addAndMakeVisible(b);
        return b;
    }
    void choice(const char* id, int x, int w)
    {
        auto* c = choices.add(new ComboBox);
        c->setComponentID(id);
        auto* param = p.parameters.getParameter(id);
        c->addItemList(param->getAllValueStrings(),1);
        c->setBounds(x,324,w,32);
        c->setTitle(param->name);
        c->setTooltip(param->name);
        addAndMakeVisible(c);
        menus.add(new State::ComboBoxAttachment(p.parameters,id,*c));
    }
    Slider* knob(const char* id, int x, int y, int size, uint32 colour)
    {
        auto* s = knobs.add(String(id)=="hf_comp_threshold_db" ? new ThresholdSlider : new Slider);
        s->setComponentID(id);
        auto* param = p.parameters.getParameter(id);
        s->setTitle(param->name);
        s->setTooltip(param->name + " / Double-click to reset");
        s->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle(Slider::TextBoxBelow,false,78,19);
        s->setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
        s->setColour(Slider::rotarySliderFillColourId,Colour(colour));
        s->setBounds(x-42,y-size/2,84,size+19);
        addAndMakeVisible(s);
        sliders.add(new State::SliderAttachment(p.parameters,id,*s));
        if (dynamic_cast<AudioParameterFloat*>(param))
        {
            s->textFromValueFunction = [id](double v)
            {
                String key(id);
                return String(v,key=="drive_density" || key=="ui_panel_brightness" ? 2 : 1)
                    + (key.endsWith("_db") || key=="stereo_width" ? " dB" : key.endsWith("_pct") ? "%" : key.endsWith("_khz") ? " kHz" : "");
            };
            s->updateText();
        }
        return s;
    }
    void recall(const FactoryPreset& f)
    {
        set("hpf_freq_hz",f.hpf50 ? 3 : 0);
        set("drive_amount",f.drive ? f.drive : 1);
        set("drive_density",f.density);
        set("drive_makeup_db",f.makeup);
        set("drive_enabled",f.drive>0);
        set("analog_noise_enabled",0);
        set("violet_lf_freq_hz",float(f.low));
        set("violet_hf_freq_khz",float(f.high));
        set("violet_lf_gain_db",f.bass);
        set("violet_hf_gain_db",f.treble);
        set("violet_eq_enabled",f.bass!=0 || f.treble!=0);
        set("hf_comp_listen",0);
        set("hf_comp_mode",0);
        set("hf_comp_xover_khz",f.crossover ? f.crossover : 15);
        set("hf_comp_threshold_db",f.threshold);
        set("hf_comp_enabled",f.crossover>0);
        set("stereo_width",f.width);
        set("stereo_space_db",f.space);
        set("stereo_img_enabled",f.width!=0 || f.space!=0);
        set("transformer_enabled",f.iron);
        factory.setSelectedId(0,dontSendNotification);
        factory.setTextWhenNothingSelected(f.name);
    }

    explicit Panel(PluginProcessor& processor) : p(processor)
    {
        setLookAndFeel(&style);
        setSize(1440,366);
        factory.setComponentID("factory");
        factory.setTitle("Factory presets");
        factory.setTextWhenNothingSelected("Factory presets");
        factory.setBounds(162,8,226,32);
        String group;
        int index=0;
        for (auto& f : factoryPresets)
        {
            if (group!=f.group) factory.addSectionHeading(group=f.group);
            factory.addItem(f.name,++index);
        }
        factory.onChange=[this]{
            const auto i=factory.getSelectedId();
            if (i>0 && i<=int(std::size(factoryPresets))) recall(factoryPresets[i-1]);
        };
        addAndMakeVisible(factory);
        button("LOAD",396,8,76,[this]{ file(false); });
        button("SAVE AS",478,8,86,[this]{ file(true); });
        learn=button("MIDI LEARN",1040,8,104,[this]{
            picking=!picking && p.learning<0;
            waiting=-1;
            p.learning=-1;
            confirmation.clear();
            refresh();
        });
        rear=button("REAR",1330,8,92,[this]{ back=!back; refresh(); });
        knob("input_trim_db",136,177,84,0xff29282c);
        knob("hpf_freq_hz",244,177,66,0xff29282c);
        knob("drive_amount",340,177,74,0xff498237);
        knob("drive_density",428,177,74,0xff498237);
        knob("violet_lf_freq_hz",551,123,62,0xff524aa3);
        knob("violet_hf_freq_khz",647,123,62,0xffa7376e);
        knob("violet_lf_gain_db",531,222,62,0xff524aa3);
        knob("violet_hf_gain_db",667,222,62,0xffa7376e);
        knob("hf_comp_threshold_db",774,177,74,0xffba5936);
        cross=knob("hf_comp_xover_khz",864,177,74,0xffba5936);
        wet=knob("lmc_wet_dry_pct",864,177,74,0xffba5936);
        knob("stereo_space_db",956,177,74,0xff4584bb);
        knob("stereo_width",1044,177,74,0xff4584bb);
        knob("output_trim_db",1144,177,84,0xff29282c);
        auto* brightness=knob("ui_panel_brightness",1242,24,32,0xff585861);
        brightness->setTextBoxStyle(Slider::TextBoxRight,false,46,18);
        brightness->setSize(84,32);
        auto toggle = [this](const char* id, String text, int x, int y, int width)
        {
            auto* b=button(text,x,y,width,[this,id]{ set(id,!raw(id)); });
            b->setComponentID(id);
            b->setTitle(p.parameters.getParameter(id)->name);
            return b;
        };
        toggle("drive_enabled","IN",359,250,50);
        toggle("violet_eq_enabled","IN",574,250,50);
        auto* hf=toggle("hf_comp_enabled","IN",794,250,50);
        hf->duration=5000;
        hf->longPress=[this]{ set("hf_comp_mode",!raw("hf_comp_mode")); };
        hf->setTooltip("Hold 5 seconds for Stereo LMC / HF Comp");
        toggle("stereo_img_enabled","IN",975,250,50);
        toggle("transformer_enabled","XFMR",1058,250,62);
        auto* ins=button("INSERT",1126,250,68,[this]{ p.engine.insertIn=!p.engine.insertIn; });
        ins->setComponentID("slot");
        ins->duration=2000;
        ins->longPress=[this]{ set("insert_routing",int(raw("insert_routing"))^2); };
        ins->setTooltip("Use Insert Return / Hold 2 seconds for Mid-Side");
        button("PRE EQ",1200,250,68,[this]{ set("insert_routing",int(raw("insert_routing"))^1); })->setComponentID("pre");
        auto* by=button("BYPASS",1290,250,82,[this]{ set("bypass_mode",raw("bypass_mode") ? 0 : white ? 2 : 1); });
        by->setComponentID("bypass_mode");
        by->duration=2000;
        by->longPress=[this]{ set("bypass_mode",raw("bypass_mode")==2 ? 1 : 2); };
        by->setTooltip("Hold 2 seconds for post-trim / true bypass");
        choice("bypass_mode",90,178);
        choice("meter_source_mode",342,105);
        choice("hf_comp_mode",462,135);
        listen=toggle("hf_comp_listen","LISTEN",607,324,82);
        toggle("analog_noise_enabled","NOISE",699,324,78);
        choice("insert_routing",854,148);
        choice("oversampling_mode",1090,140);
        // Intercept the selection before sliders, menus or hold buttons receive it.
        const auto controls=getChildren();
        for (auto* control:controls)
        {
            auto id=control->getComponentID();
            if (id.isEmpty()) continue;
            if (id=="pre") id="insert_routing";
            auto* param=p.parameters.getParameter(id);
            if (!param && id!="slot") continue;
            const int index=param ? param->getParameterIndex() : p.insertTarget;
            auto* area=targets.add(new Picker);
            area->control=control;
            area->setComponentID("pick:"+id);
            area->setBounds(control->getBounds());
            area->setMouseCursor(MouseCursor::PointingHandCursor);
            area->select=[this,index](bool remove){
                picking=false;
                if (remove)
                {
                    p.bindings[index]=0;
                    confirmation="Unmapped: "+targetName(index);
                    confirmedAt=Time::getMillisecondCounter();
                }
                else p.learning=waiting=index;
                refresh();
            };
            addChildComponent(area);
        }
        refresh();
        startTimerHz(30);
    }
    ~Panel() override { stopTimer(); p.learning=-1; setLookAndFeel(nullptr); }

    void file(bool save)
    {
        chooser=std::make_unique<FileChooser>(save ? "Save user preset" : "Load user preset",
            File::getSpecialLocation(File::userDocumentsDirectory),"*.fusion");
        using F = FileBrowserComponent;
        chooser->launchAsync(F::canSelectFiles | (save ? F::saveMode|F::warnAboutOverwriting : F::openMode),
            [self=SafePointer<Panel>(this),save](const FileChooser& fc)
            {
                if (!self || fc.getResult()==File{}) return;
                auto f=fc.getResult();
                if (save && !f.hasFileExtension("fusion"))
                {
                    f=f.withFileExtension("fusion");
                    if (f.exists()) { self->factory.setTextWhenNothingSelected("File already exists"); return; }
                }
                const bool ok=save ? self->p.savePreset(f) : self->p.loadPreset(f);
                self->factory.setTextWhenNothingSelected(ok ? f.getFileNameWithoutExtension() : save ? "Save failed. Check folder." : "Invalid preset. Try another.");
            });
    }
    String targetName(int i) const
    {
        return i==p.insertTarget ? String("Insert In") : p.getParameters()[i]->getName(64);
    }
    void timerCallback() override
    {
        for (auto* b:switches) b->checkHold();
        refresh();
    }
    void refresh()
    {
        auto& e=p.engine;
        const bool lmc=raw("hf_comp_mode")!=0;
        const int route=int(raw("insert_routing")), bypass=int(raw("bypass_mode"));
        if (bypass) white=bypass==2;
        for (auto* s:knobs) s->setVisible(!back || s->getY()<48);
        cross->setVisible(!back && !lmc);
        wet->setVisible(!back && lmc);
        listen->setEnabled(!lmc);
        rear->setButtonText(back ? "FRONT" : "REAR");
        if (waiting>=0 && p.learning<0)
        {
            const int key=p.bindings[waiting]-1;
            if (key>=0)
            {
                confirmation=targetName(waiting)+"  /  Ch "+String(1+key/128)+"  CC "+String(key%128);
                confirmedAt=Time::getMillisecondCounter();
            }
            waiting=-1;
        }
        learn->setButtonText(picking || p.learning>=0 ? "CANCEL" : "MIDI LEARN");
        for (auto* b:switches)
        {
            const auto id=b->getComponentID();
            const bool rack=b->getY()==250;
            b->setVisible(!rack || !back);
            bool on=false;
            Colour light=amber;
            if (id=="slot") { on=e.insertIn; light=route>=2 ? blue : Colours::white; }
            else if (id=="pre") { on=(route&1)!=0; light=route>=2 ? blue : Colours::white; }
            else if (id.isNotEmpty())
            {
                on=b->isEnabled() && raw(id.toRawUTF8())!=0;
                if (id=="bypass_mode") light=white ? Colours::white : red;
                if (id=="hf_comp_enabled" && lmc) light=blue;
            }
            else if (b==learn) on=picking || p.learning>=0;
            const auto face=on ? light : rack ? Colour(0xffacaab1) : Colour(0xff39393e);
            if (b->findColour(TextButton::buttonColourId)!=face)
            {
                b->setColour(TextButton::buttonColourId,face);
                b->setColour(TextButton::textColourOffId,on || rack ? ink : Colours::white);
            }
        }
        for (auto* area:targets)
        {
            area->setVisible(picking && area->control->isVisible());
        }
        for (int i=0;i<2;++i)
        {
            levels[i]=std::max(levels[i]*.86f,e.level[i].load());
            hot[i]=std::max(hot[i]*.85f,e.overload[i].load());
        }
        drive=std::max(drive*.85f,e.driveLevel.load());
        compression=std::max(compression*.85f,e.reduction.load());
        input=std::max(input*.9f,p.inputPeak.load());
        output=std::max(output*.9f,p.outputPeak.load());
        repaint();
    }
    void paint(Graphics& g) override
    {
        g.fillAll(ink);
        auto label=[&](String text,int x,int y,int w=92,float size=13,Colour colour=Colours::white)
        {
            g.setColour(colour);
            g.setFont(FontOptions(size,Font::bold));
            g.drawText(text,x-w/2,y-10,w,20,Justification::centred);
        };
        label("FUSIOCLONE",85,24,150,20);
        const int target=p.learning;
        if (picking) label("Click a control to learn  /  Right-click to unmap",800,24,450,16,amber);
        else if (target>=0) label("Send a MIDI CC: "+targetName(target),800,24,450,16,amber);
        else if (confirmation.isNotEmpty() && Time::getMillisecondCounter()-confirmedAt<3000)
            label(confirmation,800,24,450,16,Colours::lightgreen);
        else if (raw("bypass_mode")) label(raw("bypass_mode")==1 ? "TRUE BYPASS  /  Effects off" : "POST-TRIM BYPASS  /  Effects off",800,24,440,16,amber);
        else if (back) label("REAR  /  Hardware reference",800,24,440,14);
        else
        {
            auto db=[](float peak) { return peak<.00001f ? String("-inf") : String(Decibels::gainToDecibels(peak),1); };
            label("IN   "+db(input)+" dBFS",694,24,185,16);
            label("OUT   "+db(output)+" dBFS",902,24,185,16);
        }
        label("PANEL",1177,24,54);
        label("BYPASS",46,340); label("METER",305,340);
        label("INSERT",815,340); label("QUALITY",1046,340);
        label(String(p.getLatencySamples())+" samples"+(p.getSampleRate()>0 ? "  /  "+String(p.getSampleRate()/1000,1)+" kHz" : String()),1334,340,200,14);
        auto base=Colour(0xff393b41).withMultipliedBrightness(.62f+.44f*raw("ui_panel_brightness"));
        g.setGradientFill(ColourGradient(base.brighter(.06f),0,48,base.darker(.32f),0,315,false));
        g.fillRect(0,48,1440,266);
        for (int x:{22,1418}) for (int y:{68,294})
        {
            g.setColour(ink); g.fillRoundedRectangle(float(x-13),float(y-7),26,14,7);
        }
        if (back)
        {
            const bool ms=raw("insert_routing")>=2;
            for (int i=0;i<4;++i)
            {
                int x=214+410*(i/2), y=106+120*(i%2);
                label(StringArray{"INPUT","OUTPUT","INSERT RETURN","INSERT SEND"}[i],x,y-38,240,15);
                for (int c:{0,1})
                {
                    int cx=x+(c ? 84 : -84);
                    g.setColour(ink); g.fillEllipse(float(cx-33),float(y-26),66,66);
                    g.setColour(Colours::grey); g.drawEllipse(float(cx-32),float(y-25),64,64,3);
                    g.setColour(i%2 ? Colours::silver : Colours::black);
                    for (int j:{-1,0,1}) g.fillEllipse(float(cx+12*j-4),float(y+(j ? -5 : 10)),8,8);
                    label(i>=2 && ms ? (c ? "SIDE" : "MID") : (c ? "RIGHT" : "LEFT"),cx,y+53);
                }
            }
            label("STEREO I/O",1090,111,450,21);
            label("Host input and output  /  2 channels",1090,152,480,17);
            label(String("Send: ")+(p.getTotalNumOutputChannels()==4 ? "enabled" : "off")
                  +"    Return: "+(p.getTotalNumInputChannels()==4 ? "enabled" : "off"),1090,185,470,17);
            label("Rear sockets are for reference only.",1090,226,480,15);
            return;
        }
        auto strip=[&](String text,int x,int y)
        {
            g.setColour(Colours::whitesmoke); g.fillRect(x-74,y-9,148,18);
            label(text,x,y,146,14,ink);
        };
        strip("VINTAGE DRIVE",384,90); strip("VIOLET EQ",599,182);
        strip("HF COMPRESSOR",819,90); strip("STEREO IMAGE",1000,90);
        label("INPUT TRIM",136,119); label("HPF",244,119);
        label("DRIVE",340,119); label("DENSITY",428,119);
        label("LF",551,78); label("HF",647,78);
        label("THRESHOLD",774,119); label(raw("hf_comp_mode") ? "WET/DRY" : "X-OVER",864,119);
        label("SPACE",956,119); label("WIDTH",1044,119); label("OUTPUT TRIM",1144,119,108);
        auto lamp=[&](int x,int y,float value)
        {
            g.setColour(ink); g.fillEllipse(float(x-7),float(y-7),14,14);
            g.setColour(value>=1 ? red : value>.5f ? amber : value>.001f ? Colours::lightgreen : Colours::darkgrey);
            g.fillEllipse(float(x-5),float(y-5),10,10);
        };
        lamp(108,89,hot[0]>.1f); lamp(164,89,hot[1]>.1f); label("O/L",136,89,35);
        lamp(296,90,raw("drive_enabled")*(drive>.02f ? 1.f : drive>=.005f ? .7f : drive>=.002f ? .3f : 0.f));
        lamp(731,90,compression*2*raw("hf_comp_enabled"));
        g.setColour(ink); g.fillRect(1283,65,96,173);
        const int src=int(raw("meter_source_mode"));
        label(src==1 || (!src && raw("bypass_mode")==1) ? "IN  dBu" : "OUT  dBu",1331,77);
        for (int j=0;j<16;++j)
        {
            int db=24-3*j,y=91+9*j;
            if (!(j%2)) label(String(db),1331,y+3,26,10);
            for (int c:{0,1})
            {
                auto dbu=[](float v){ return calibration+Decibels::gainToDecibels(v); };
                const auto colour=db>18 ? red : db>9 ? amber : Colours::lightgreen;
                const float held=dbu(p.engine.heldPeak[c]);
                g.setColour(dbu(levels[c])>=db || (held>=db && (j==0 || held<db+3)) ? colour : colour.withAlpha(.13f));
                g.fillRect(1291+53*c,y,27,6);
            }
        }
    }
};

struct Editor final : AudioProcessorEditor
{
    Panel panel;
    explicit Editor(PluginProcessor& p) : AudioProcessorEditor(p), panel(p)
    {
        addAndMakeVisible(panel);
        setResizable(true,true);
        setResizeLimits(1008,256,2880,732);
        getConstrainer()->setFixedAspectRatio(1440.0/366);
        setSize(1296,329);
    }
    void resized() override { panel.setTransform(AffineTransform::scale(getWidth()/1440.f,getHeight()/366.f)); }
};
}
juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new Editor(*this); }
}
