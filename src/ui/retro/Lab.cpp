#include "Retro.h"
#include <iostream>
using namespace ccd::retro;
namespace {
constexpr int W=1100,H=700;
constexpr auto left=Justification::centredLeft,right=Justification::centredRight;
String ru(const char* s){return String::fromUTF8(s);}
String number(int n){return String(n).paddedLeft('0',2);}
struct FineSlider final:Slider {
    void mouseDrag(const MouseEvent& e) override{
        setMouseDragSensitivity(e.mods.isShiftDown()?1600:180);
        Slider::mouseDrag(e);
    }
};
struct Lab final:Component{
    Style skin;
    Image layer,signal;
    float scale=1;
    TextButton pads[16],keys[6],pages[2],previous,next;
    FineSlider controls[8];
    TooltipWindow tooltips{this,450};
    int themeIndex=0,selected=12,parameter=0;
    bool mixer=false;
    const StringArray names{"Tune","Decay","Filter","Drive","Pan","Level","Main","Send"};
    const StringArray sounds{"C|Crash","C|Ride","P|Shaker","N|Bass",
        "T|Low Tom","T|Mid Tom","T|High Tom","P|Cowbell",
        "S|Rim","S|Clap","H|Closed Hat","H|Open Hat",
        "K|Kick 1","K|Kick 2","S|Snare","S|Snap"};
    const int notes[16]={49,51,70,43,41,47,50,56,37,39,42,46,36,35,38,40};
    double values[16][6]{};
    explicit Lab(var data,int n):skin(Theme(data,n)),themeIndex(n){
        setLookAndFeel(&skin);
        for(int i=0;i<16;++i){
            auto& pad=pads[i];addAndMakeVisible(pad);
            pad.setButtonText(sounds[i]);pad.setComponentID(number(i+1));
            pad.setTooltip(sounds[i].fromFirstOccurrenceOf("|",false,false)+"   /   MIDI "+String(notes[i]));
            pad.setRadioGroupId(1);pad.setClickingTogglesState(true);
            pad.setBounds(504+i%4*141,138+i/4*76,145-int(skin.t.gap),74);
            pad.onClick=[this,i]{selectPad(i);};
            double init[]={2.,40.,82.,24.,50.,78.};
            std::copy_n(init,6,values[i]);
        }
        pads[selected].setToggleState(true,dontSendNotification);
        for(int i=0;i<8;i++){
            auto& s=controls[i];addAndMakeVisible(s);
            s.setSliderStyle(i<6?Slider::RotaryHorizontalVerticalDrag:Slider::LinearVertical);
            s.setTextBoxStyle(Slider::NoTextBox,false,0,0);
            s.setRange(i==0?-12:0,i==0?12:100,.1);
            s.setValue(i<6?values[selected][i]:i==6?68.:31.,dontSendNotification);
            if(i==2)s.getProperties().set("modulation",-.32f);
            s.setDoubleClickReturnValue(true,i==0?0:50);
            s.setWantsKeyboardFocus(true);s.setTooltip(names[i]+ru("  /  Shift — точная настройка"));
            if(i==0||i==5)s.setComponentID("primary");
            if(i<6)s.setBounds(503+i*94,468,90,90);
            else{s.setBounds(539+(i-6)*114,164,76,239);s.setVisible(false);}
            s.onValueChange=[this,i]{
                if(i<6)values[selected][i]=controls[i].getValue();
                if(i==0||i==1)signal={};
                selectParameter(i);
                if(i>=6)repaint(525,399,220,32);
            };
        }
        for(int i=0;i<6;i++){
            auto& k=keys[i];addAndMakeVisible(k);k.setButtonText("F"+String(i+1));k.setTooltip(names[i]);
            k.setBounds(32+i*72,534,70,55);k.onClick=[this,i]{selectParameter(i);};
        }
        for(int i=0;i<2;++i){
            auto& b=pages[i];addAndMakeVisible(b);
            b.setComponentID(i?"pageMixer":"pagePads");
            b.setButtonText(ru(i?"Микшер":"Пэды"));b.setBounds(25+i*119,631,114,52);
            b.setTooltip(ru(i?"Фейдеры и уровень выхода":"Сетка пэдов"));
            b.onClick=[this,i]{setPage(i!=0);};
        }
        pages[0].setToggleState(true,dontSendNotification);
        selectParameter(0);
        addAndMakeVisible(previous);addAndMakeVisible(next);
        previous.setComponentID("arrowLeft");next.setComponentID("arrowRight");
        previous.setButtonText(ru("‹"));next.setButtonText(ru("›"));
        previous.setBounds(768,632,50,50);next.setBounds(1026,632,50,50);
        previous.setTooltip(ru("Предыдущая тема"));next.setTooltip(ru("Следующая тема"));
        previous.onClick=[this]{setTheme((themeIndex+3)%4);};
        next.onClick=[this]{setTheme((themeIndex+1)%4);};
        setSize(W,H);
    }
    ~Lab() override{setLookAndFeel(nullptr);}
    void setTheme(int n){
        skin.t=Theme(skin.t.root,n);
        themeIndex=n;layer={};signal={};repaint();
    }
    void selectParameter(int n){
        parameter=n;
        for(int i=0;i<6;++i)keys[i].setToggleState(n==i,dontSendNotification);
        repaint(24,128,450,396);
    }
    void selectPad(int i){
        selected=i;signal={};
        pads[i].setToggleState(true,dontSendNotification);
        for(int k=0;k<6;k++)controls[k].setValue(values[i][k],dontSendNotification);
        selectParameter(parameter);
    }
    void setPage(bool on){
        mixer=on;
        for(auto& pad:pads)pad.setVisible(!on);
        for(int j=0;j<2;j++){
            controls[6+j].setVisible(on);
            pages[j].setToggleState(on==(j==1),dontSendNotification);
        }
        if(!on&&parameter>=6)selectParameter(0);
        layer={};repaint();
    }
    String reading()const{
        auto value=controls[parameter].getValue();
        if(parameter==0)return String(value>0?"+":"")+String(value,1)+" st";
        if(parameter==4)return value==50?"C":String(value<50?"L ":"R ")+String(std::abs(value-50)*2,1);
        return String(value,1)+" %";
    }
    void screw(Graphics& g,float x,float y,float a){
        if(skin.t.flat)return;
        auto at=Point<float>(x,y);
        g.setColour(Colours::white.withAlpha(.46f));g.fillEllipse(x-5,y-4,10,10);
        g.setColour(skin.c("black"));g.fillEllipse(x-5,y-5,10,10);
        g.setGradientFill(ColourGradient(skin.c("steel-light"),x-2,y-3,skin.c("steel-dark"),x+2,y+3,false));
        g.fillEllipse(x-4,y-4,8,8);
        g.setColour(skin.c("black"));g.drawLine(Line<float>(at.getPointOnCircumference(3,a),at.getPointOnCircumference(-3,a)),1.6f);
    }
    void meter(Graphics& g,float x,float y,int cells,float step,float barWidth,bool vertical){
        for(int ch=0;ch<2;ch++){
            for(int j=0;j<cells;j++){
                auto col=skin.c(j>=cells*.9f?"crimson-bright":j>=cells*.72f?"amber":"signal-green");
                int level=roundToInt(cells*(ch?.60f:.77f));
                g.setColour(j<level||j==level+2?col:col.withMultipliedBrightness(skin.t.dim*.63f));
                if(vertical)g.fillRect(x+ch*(barWidth+6),y-j*step,barWidth,step-2);
                else g.fillRect(x+j*step,y+ch*(barWidth+8),step-2,barWidth);
            }
            label(g,vertical?Box(x+ch*(barWidth+6),y+9,barWidth,22):Box(x-22,y+ch*(barWidth+8)-6,16,20),
                ch?"R":"L",skin.c("pure-white"),15,true);
        }
    }
    void mixerFace(Graphics& g){
        auto ink=skin.c("engrave");
        skin.material(g,{497,131,576,315},"plate",6);
        for(int i=0;i<2;i++){
            float x=577+114*i;
            for(int j=0;j<=20;j++){
                float len=j%5==0?13:6;
                for(int sign:{-1,1}){
                    g.setColour(ink.withAlpha(.68f));
                    g.fillRect(x+sign*29-(sign<0?len:0),187+j*9.65f,len,1.f);
                }
            }
            label(g,{x-45,142,90,30},names[6+i],ink,19);

        }
        skin.material(g,{783,150,263,275},"black");
        meter(g,840,379,28,8,46,true);
        for(int j=0;j<5;j++)label(g,{949.f,155+j*54.f,60,24},String(-j*12),skin.c("pure-white"),16,true);
        label(g,{950,387,60,24},"dB",skin.c("pure-white"),15,true);
    }
    void staticFace(Graphics& g){
        auto c=[&](String id){return skin.c(id);};
        auto body=c("ink"),plate=c("engrave"),black=c("black");
        g.fillAll(c("body"));
        skin.material(g,{6,6,1088,90},"plate",5);
        for(auto x:{18.f,1082.f})for(auto y:{18.f,82.f})screw(g,x,y,x*.03f+y*.02f);
        StringArray bars{"crimson-lacquer","bone","steel-light","black"};
        for(int i=0;i<4;i++){
            g.setColour(c(bars[i]));g.fillRect(35+10*i,24,10,52);g.fillRect(480+3*i,133,3,64);
        }
        g.setColour(plate);g.setFont(Font(FontOptions("Arial",54,Font::bold)).withHorizontalScale(.79f).withExtraKerningFactor(-.035f));
        g.drawText("CCD",84,14,106,55,left);
        label(g,{168,27,45,34},"v2",plate,24,true,left);
        label(g,{87,60,152,19},"RHYTHM SYSTEM",plate,14,true,left);
        skin.dots(g,{227,23,106,54});
        skin.material(g,{351,18,341,64},"black");
        label(g,{369,25,300,17},"KIT   /   01",c("secondary"),14,true,left);
        label(g,{369,45,300,28},"Studio Drums",c("pure-white"),25,false,left);
        skin.material(g,{702,18,138,64},"black");
        digits(g,skin.t,"120",722,36);
        label(g,{783,38,44,23},"BPM",c("secondary"),16,true);
        skin.material(g,{850,18,210,64},"black");
        meter(g,888,37,22,7,9,false);
        label(g,{32,99,235,29},ru("Форма волны"),body,17,false,left);
        label(g,{290,99,173,29},"WAVE   /   DEMO",body,14,true,right);
        label(g,{503,99,270,29},ru(mixer?"Микшер":"Пэды"),body,17,false,left);
        label(g,{828,99,238,29},mixer?"MASTER   /   SEND":ru("BANK A   /   01 — 16"),body,14,true,right);
        if(mixer)mixerFace(g);else skin.material(g,{497,131,576,315},"black",6);
        skin.material(g,{497,460,576,132},"plate",5);
        for(int i=0;i<6;i++)label(g,{503+i*94.f,557,90,25},names[i],plate,17);
        screw(g,508,472,.7f);screw(g,1061,580,2.1f);
        g.setColour(c("black"));g.fillRect(5,607,1090,2);
        g.setColour(Colours::white.withAlpha(.16f));g.fillRect(5,609,1090,1);
        for(float x:{277.f,745.f}){
            g.setColour(body.withAlpha(.22f));g.fillRect(x,635.f,1.f,40.f);
        }
        auto hint=[&](float x,float w,String key,String note){
            g.setColour(body.withAlpha(.46f));g.drawRoundedRectangle(x,642,w,26,4,1);
            label(g,{x,642,w,26},key,body,15,true);
            label(g,{x+w+10,641,145,28},note,body,16,false,left);
        };
        hint(302,64,"Shift",ru("Точная настройка"));
        hint(531,67,ru("2 клика"),ru("Сброс ручки"));
        label(g,{819,633,206,20},ru("Тема  ")+number(themeIndex+1)+" / 04",body,14,true);
        label(g,{819,654,206,24},skin.t.spec["name"].toString(),body,19);
        if(!skin.t.flat){
            g.setColour(Colours::white.withAlpha(.19f));g.fillRoundedRectangle(24,132,448,395,16);
            g.setColour(black);g.fillRoundedRectangle(24,130,448,395,16);
            g.setGradientFill(ColourGradient(c("steel-dark").darker(.45f),30,133,black,30,166,false));
            g.fillRoundedRectangle(28,134,440,386,14);
        }
        g.setColour(black);g.fillRoundedRectangle(33,140,430,374,12);
        g.setColour(c("crt"));g.fillRoundedRectangle(39,146,418,362,10);
        if(!skin.t.flat){
            g.setGradientFill(ColourGradient(c("trace").withAlpha(.08f),235,315,Colours::transparentBlack,482,319,true));
            g.fillRoundedRectangle(39,146,418,362,10);
            g.setColour(Colours::white.withAlpha(.028f));g.fillRoundedRectangle(41,147,414,71,10);
        }
    }
    void drawTrace(Graphics& g,Colour fg,Colour aux){
        // Fixed visual test signals. No audio buffers or processor state are accessed.
        Random noise(731+selected);
        Path wave,env;
        float fall=56+controls[1].getValue()*.94f;
        for(int i=0;i<382;i++){
            float amp=68*std::exp(-i/fall);
            float phase=(.087f*i+2.7f*std::sqrt(float(i+1)))*std::pow(2.f,float(controls[0].getValue()/12.));
            float value=std::sin(phase*(1+selected%4*.13f));
            float grit=selected==12?.12f:selected==13?.2f:.86f;
            float peak=amp*std::abs(value*(1-grit)+grit*(noise.nextFloat()*2-1));
            wave.addRectangle(float(i+57),315-peak,1.05f,2*peak+.8f);
            if(i==0)env.startNewSubPath(57,315-amp);else env.lineTo(57+i,315-amp);
        }
        if(!skin.t.flat){
            g.setColour(fg.withAlpha(.12f));g.strokePath(wave,PathStrokeType(3.2f));
        }
        g.setColour(fg);g.fillPath(wave);
        g.setColour(aux.withAlpha(.74f));g.strokePath(env,PathStrokeType(1.3f));
    }
    void screen(Graphics& g){
        auto fg=skin.c("trace"),aux=skin.c("secondary"),white=skin.c("pure-white");
        auto text=[&](float x,float y,float width,String s,float size,Colour ink,int align=left){
            label(g,{x,y,width,size+6},s,ink,size,true,align);
        };
        text(56,158,186,"PAD  "+number(selected+1)+"  /  A",16,aux);
        text(303,158,137,"MIDI  "+number(notes[selected]),16,aux,right);
        g.setColour(fg.withAlpha(.43f));g.fillRect(56,185,384,1);
        text(55,192,229,sounds[selected].fromFirstOccurrenceOf("|",false,false),32,fg);
        text(288,198,152,"44.1 kHz",16,aux,right);
        for(int i=0;i<=12;i++){
            g.setColour(aux.withAlpha(i%3==0?.23f:.1f));g.fillRect(56+i*32,243,1,145);
        }
        for(int i=0;i<=6;i++){
            g.setColour(aux.withAlpha(i==3?.5f:.15f));g.fillRect(56,243+i*24,384,1);
        }
        if(signal.isNull()){
            signal=Image(Image::ARGB,roundToInt(390*scale),roundToInt(154*scale),true);
            Graphics bg(signal);bg.addTransform(AffineTransform::translation(-53,-238).scaled(scale));
            drawTrace(bg,fg,aux);
        }
        g.setOpacity(1.f);
        g.drawImage(signal,{53,238,390,154},RectanglePlacement::stretchToFit);
        g.setColour(white);g.fillRect(175,242,1,147);g.fillRect(172,242,7,4);
        text(56,390,90,"0 ms",14,aux);text(322,390,118,"428 ms",14,aux,right);
        text(56,414,155,names[parameter],21,fg);
        text(225,411,215,reading(),25,white,right);
        g.setColour(fg.withAlpha(.42f));g.fillRect(56,449,384,1);
        for(int i=0;i<6;i++){
            if(i==parameter){g.setColour(fg);g.fillRoundedRectangle(49+i*67.f,462,63,29,2);}
            text(49+i*67.f,465,63,names[i],16,i==parameter?skin.c("black"):aux,Justification::centred);
        }
    }
    void paint(Graphics& g)override{
        float nextScale=g.getInternalContext().getPhysicalPixelScaleFactor();
        if(layer.isNull()||nextScale!=scale){
            scale=nextScale;signal={};
            layer=Image(Image::RGB,roundToInt(W*scale),roundToInt(H*scale),true);
            Graphics bg(layer);bg.addTransform(AffineTransform::scale(scale));staticFace(bg);
        }
        g.drawImage(layer,getLocalBounds().toFloat(),RectanglePlacement::stretchToFit);
        if(mixer)for(int j=0;j<2;j++)
            label(g,{532+114.f*j,399,90,30},String(controls[6+j].getValue(),1)+" %",skin.c("engrave"),18,true);
        if(g.clipRegionIntersects({24,130,448,395}))screen(g);
    }
    bool keyPressed(const KeyPress& key)override{
        int ch=key.getTextCharacter();
        if(ch=='r'||ch=='R')ch='1';
        if(ch>='1'&&ch<='4'){setTheme(ch-'1');return true;}
        int f=key.getKeyCode()-KeyPress::F1Key;
        if(f>=0&&f<6){selectParameter(f);controls[f].grabKeyboardFocus();return true;}
        return false;
    }
};
struct Window final:DocumentWindow {
    Window(var root):DocumentWindow("CCD  /  Retro Lab",Colours::black,closeButton){
        setUsingNativeTitleBar(true);
        auto* lab=new Lab(root,0);lab->setWantsKeyboardFocus(true);
        setContentOwned(lab,true);centreWithSize(getWidth(),getHeight());setVisible(true);lab->grabKeyboardFocus();
    }
    void closeButtonPressed()override{MessageManager::getInstance()->stopDispatchLoop();}
};
}
int main(int argc,char** argv){
    ScopedJuceInitialiser_GUI gui;
    try{
        auto dir=File::getSpecialLocation(File::currentExecutableFile).getParentDirectory();
        auto data=JSON::parse(dir.getParentDirectory().getChildFile("src/ui/retro/themes.json"));
        if(data["themes"].size()!=4)throw std::runtime_error("Expected four themes");
        if(argc>1){
            auto bad=data.clone();
            bad["themes"][0].getDynamicObject()->setProperty("ink","chassis");
            bool rejected=false;
            try{Theme invalid(bad,0);}catch(const std::runtime_error&){rejected=true;}
            if(!rejected)return 4;
        }
        if(argc>1){
            for(int i=0;i<4;i++){
                Lab lab(data,i);
                lab.controls[0].setValue(4,sendNotificationSync);
                if(!lab.reading().contains("4.0"))return 5;
                lab.controls[0].setValue(2,sendNotificationSync);
                lab.selectPad(4);
                lab.controls[0].setValue(-3,sendNotificationSync);
                lab.selectPad(12);
                if(lab.controls[0].getValue()!=2)return 6;
                lab.setTheme((i+1)%4);
                lab.setTheme(i);
                if(lab.controls[0].getValue()!=2||lab.selected!=12)return 7;
                for(int page=0;page<2;page++){
                    lab.setPage(page!=0);
                    for(float scale:{.75f,1.f,1.5f,2.f}){
                        auto im=lab.createComponentSnapshot(lab.getLocalBounds(),true,scale);
                        if(!im.isValid()||im.getWidth()!=roundToInt(W*scale)||im.getHeight()!=roundToInt(H*scale))return 2;
                        int bright=0;
                        for(int y=roundToInt(246*scale);y<roundToInt(381*scale);y+=2)
                            for(int x=roundToInt(58*scale);x<roundToInt(166*scale);x+=2)
                                if(im.getPixelAt(x,y).getRed()>165)++bright;
                        if(bright<100)return 8;
                        auto file=dir.getChildFile(String(page?"Mixer":"Theme")+String(i+1)+"-"+String(int(100*scale))+".png");
                        MemoryOutputStream out;
                        if(!PNGImageFormat().writeImageToStream(im,out)||!file.replaceWithData(out.getData(),out.getDataSize()))return 3;
                    }
                }
                std::cout<<"Theme "<<i+1<<" OK\n";
            }
        }
        if(argc==1){Window win(data);MessageManager::getInstance()->runDispatchLoop();}
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
    return 0;
}



