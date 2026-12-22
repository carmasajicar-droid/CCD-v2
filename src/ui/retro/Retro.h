#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <stdexcept>
namespace ccd::retro {
using namespace juce;
using Box = Rectangle<float>;
inline double contrast(Colour a, Colour b) {
    auto lin=[](double x){return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);};
    auto lum=[&](Colour c){return .05+.2126*lin(c.getFloatRed())+.7152*lin(c.getFloatGreen())+.0722*lin(c.getFloatBlue());};
    return jmax(lum(a),lum(b))/jmin(lum(a),lum(b));
}
struct Theme {
    var root, spec;
    float pitch,strength,dim,legend,small,radius,gap;
    bool flat;
    Colour c(const String& key) const {
        auto id=spec.hasProperty(key)?spec[Identifier(key)].toString():key;
        auto hex=root["palette"][Identifier(id)].toString().trimCharactersAtStart("#");
        if(hex.length()!=6 || !hex.containsOnly("0123456789ABCDEFabcdef"))
            throw std::runtime_error(("Invalid colour: "+key).toStdString());
        return Colour::fromString("ff"+hex);
    }
    Theme(var data,int n):root(data),spec(data["themes"][n]){
        auto read=[&](String key,float lo,float hi){
            float v=root[Identifier(key)];
            if(!(v>=lo && v<=hi)) throw std::runtime_error(key.toStdString());
            return v;
        };
        pitch=read("pitch",3,16); strength=read("strength",0,1); dim=read("dim",0,1);
        legend=read("legend",13,18); small=read("small",12,16);
        radius=read("radius",1,9); gap=read("gap",4,12);
        flat=spec["flat"];
        for(auto id:{"body","ink","plate","engrave","trace","secondary","black","bone","steel-light","steel-dark","steel-grey","crimson-lacquer","crimson-deep","signal-red","crimson-bright","pure-white","chassis","ice","amber","signal-green","pale-gold","violet","pad","crt"}) c(id);
        auto check=[&](String x,String y,double limit=4.5){
            if(contrast(c(x),c(y))<limit) throw std::runtime_error((x+" / "+y).toStdString());
        };
        check("ink","body"); check("engrave","plate"); check("trace","crt"); check("secondary","crt");
        check("bone","crimson-lacquer"); check("pure-white","pad");
        for(auto id:{"crimson-bright","pure-white","ice","amber","pale-gold","steel-light","violet"}) check(id,"pad");
        check("crimson-bright","black",3);
    }
};
inline void label(Graphics& g,Box b,String s,Colour ink,float size,bool mono=false,int align=Justification::centred){
    g.setColour(ink);
    g.setFont(FontOptions(mono?"Consolas":"Segoe UI",size,Font::bold));
    g.drawText(s,b,Justification(align),false);
}
inline void digits(Graphics& g,const Theme& t,String number,float x,float y){
    constexpr int masks[]={63,6,91,79,102,109,125,7,127,111};
    for(auto ch:number){
        if(ch<'0'||ch>'9') continue;
        const Box segments[]={{x+2,y,10,2},{x+12,y+2,2,10},{x+12,y+14,2,10},
            {x+2,y+24,10,2},{x,y+14,2,10},{x,y+2,2,10},{x+2,y+12,10,2}};
        for(int i=0;i<7;i++){
            g.setColour(t.c("secondary").withAlpha((masks[ch-'0']&(1<<i))?1.f:.12f));
            g.fillRoundedRectangle(segments[i],.8f);
        }
        x+=18;
    }
}
struct Style final: LookAndFeel_V4 {
    Theme t;
    explicit Style(Theme theme):t(theme){}
    Colour c(String k)const{return t.c(k);}
    void material(Graphics& g,Box b,String id,float radius=4)const{
        auto base=c(id);
        if(t.flat) g.setColour(base);
        else {
            ColourGradient grad(base,b.getTopLeft(),base.darker(.34f),b.getBottomLeft(),false);
            if(id=="plate"){
                grad=ColourGradient(base.darker(.14f),b.getTopLeft(),base.darker(.14f),b.getTopRight(),false);
                grad.addColour(.22,base.brighter(.22f));grad.addColour(.46,base.darker(.1f));
                grad.addColour(.76,base.brighter(.19f));
            }else{
                grad.addColour(.14,base);grad.addColour(.78,base.darker(.06f));
            }
            g.setGradientFill(grad);
        }
        g.fillRoundedRectangle(b,radius);
        if(t.flat)return;
        Graphics::ScopedSaveState save(g);
        Path clip;clip.addRoundedRectangle(b,radius);g.reduceClipRegion(clip);
        if(id=="plate" || id=="steel-light"){
            Random rng(1979);
            for(float y=b.getY();y<b.getBottom();y+=.7f){
                for(float x=b.getX()-rng.nextFloat()*110;x<b.getRight();){
                    auto width=30+130*rng.nextFloat();
                    g.setColour((rng.nextBool()?Colours::black:Colours::white).withAlpha(.085f*rng.nextFloat()));
                    g.fillRect(x,y,width,.5f);x+=width;
                }
            }
        }
        if(id=="black"){
            g.setColour(Colours::white.withAlpha(.019f));
            g.drawLine(b.getCentreX(),b.getY(),b.getCentreX()-100,b.getBottom(),60);
        }
        g.setColour(Colours::white.withAlpha(.34f));g.fillRect(b.getX(),b.getY(),b.getWidth(),1.f);
        g.setColour(Colours::black.withAlpha(.6f));g.fillRect(b.getX(),b.getBottom()-2,b.getWidth(),2.f);
    }
    void dots(Graphics& g,Box b)const{
        if(t.flat)return;
        g.setColour(c("engrave").withAlpha(t.strength));
        int row=0;
        for(float y=3;y<b.getHeight()-2;y+=t.pitch*.7071f,++row)
            for(float x=3+(row%2)*t.pitch*.7071f;x<b.getWidth()-2;x+=t.pitch*1.4142f){
                float r=1.6f*std::sin(MathConstants<float>::pi*x/b.getWidth());
                g.fillEllipse(b.getX()+x-r,b.getY()+y-r,2*r,2*r);
            }
    }
    void shadow(Graphics& g,Box face,float radius,float depth)const{
        if(t.flat)return;
        for(int i=6;i>=0;--i){
            float spread=i*.15f*depth;
            g.setColour(Colours::black.withAlpha(.06f+.024f*(6-i)));
            g.fillRoundedRectangle(face.translated(depth*.23f,depth+spread*.55f).expanded(spread),radius+spread);
        }
    }
    void drawButtonBackground(Graphics& g,Button& b,const Colour&,bool over,bool down)override{
        auto box=b.getLocalBounds().toFloat().reduced(2);
        bool active=b.getToggleState();
        auto socket=box;
        box=box.reduced(2).withTrimmedBottom(down?2.f:7.f).withTrimmedTop(down?5.f:0.f);
        shadow(g,box,t.radius,down?1.f:4.f);
        g.setColour(c("black"));g.fillRoundedRectangle(socket,t.radius);
        if(!t.flat){
            g.setColour(c(active?"crimson-deep":"steel-dark").darker(.85f));
            g.fillRoundedRectangle(box.translated(0,down?1.f:5.f),t.radius);
        }
        material(g,box,down?"crimson-deep":active?"crimson-lacquer":"pad",t.radius);
        if(!t.flat){
            Graphics::ScopedSaveState save(g);
            Path clip;clip.addRoundedRectangle(box,t.radius);g.reduceClipRegion(clip);
            ColourGradient light(Colours::white.withAlpha(down?.05f:.24f),box.getTopLeft(),
                                 Colours::black.withAlpha(.35f),box.getBottomLeft(),false);
            light.addColour(.07,Colours::white.withAlpha(.08f));
            light.addColour(.44,Colours::transparentWhite);
            light.addColour(.91,Colours::transparentBlack);
            g.setGradientFill(light);g.fillRect(box);
            g.setColour(Colours::white.withAlpha(down?.1f:.42f));
            g.fillRect(box.getX()+4,box.getY()+1,box.getWidth()-8,1.f);
        }
        auto border=c(b.hasKeyboardFocus(false)?"ice":over||t.flat?"pure-white":active?"crimson-bright":"steel-grey");
        g.setColour(border.withAlpha(t.flat||active||over||b.hasKeyboardFocus(false)?1.f:.46f));
        g.drawRoundedRectangle(box,t.radius,b.hasKeyboardFocus(false)?2.f:1.f);
        if(active&&b.getButtonText().startsWith("F")&&!b.getButtonText().contains("|")){
            g.setColour(c("bone"));g.fillRect(box.getCentreX()-9,box.getBottom()-5,18.f,1.6f);
        }
    }
    void drawButtonText(Graphics& g,TextButton& b,bool,bool down)override{
        auto box=b.getLocalBounds().toFloat().reduced(8).translated(0,down?2.f:-2.f);
        auto name=b.getButtonText();
        if(b.getComponentID().startsWith("arrow")){
            auto pt=box.getCentre();
            float dx=b.getComponentID()=="arrowLeft"?3.f:-3.f;
            Path arrow;arrow.startNewSubPath(pt.x+dx,pt.y-6);arrow.lineTo(pt.x-dx,pt.y);arrow.lineTo(pt.x+dx,pt.y+6);
            g.setColour(c("bone"));g.strokePath(arrow,PathStrokeType(2,PathStrokeType::curved,PathStrokeType::rounded));
            return;
        }
        if(b.getComponentID().startsWith("page")){
            auto x=box.getX()+7,y=box.getCentreY()-8;
            g.setColour(c("bone"));
            if(b.getComponentID()=="pagePads"){
                for(int j=0;j<4;++j)g.fillRoundedRectangle(x+9*(j%2),y+9*(j/2),7,7,1);
            }else{
                for(int j=0;j<3;++j){
                    g.fillRect(x+2+j*7,y,1.f,16.f);
                    g.fillRect(x+j*7,y+(j==1?3:9),5.f,4.f);
                }
            }
            box.removeFromLeft(25);
        }
        if(name.contains("|")){
            auto role=name.upToFirstOccurrenceOf("|",false,false);
            int i=String("KSHTCPN").indexOf(role);
            const char* cols[]={"crimson-bright","pure-white","ice","amber","pale-gold","steel-light","violet"};
            if(i>=0 && i<7){
                box=box.reduced(7,2);auto top=box.removeFromTop(21);
                auto ink=c(down||b.getToggleState()?"bone":cols[i]);
                g.setColour(ink);
                auto x=top.getX()+5,y=top.getCentreY();
                Box mark(x-5,y-5,10,10);
                if(i==1)g.fillRect(mark);
                else if(i==2||i==4)g.drawEllipse(mark,2);
                else if(i>=5){Path path;path.addPolygon({x,y},i==5?4:3,7);g.fillPath(path);}
                else g.fillEllipse(mark);
                label(g,top.withTrimmedLeft(16),role,ink,t.small,true,Justification::centredLeft);
                label(g,top,b.getComponentID(),c(b.getToggleState()||down?"bone":"steel-light"),t.small,true,Justification::centredRight);
            }
            name=name.fromFirstOccurrenceOf("|",false,false);
            label(g,box,name,c(b.getToggleState()?"bone":"pure-white"),t.legend+2,false,Justification::centredLeft);
            float x=box.getRight()-14,y=box.getCentreY();
            g.setColour(c("black"));g.fillRoundedRectangle(x-1,y-2,16,5,2);
            g.setColour(c(b.getToggleState()?"bone":"steel-dark"));g.fillRoundedRectangle(x,y-1,14,2,1);
            return;
        }
        label(g,box,b.isEnabled()?name:name+String::fromUTF8(" ×"),c(b.getToggleState()?"bone":"pure-white"),t.legend);
    }
    void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float start,float end,Slider& slider)override{
        const auto centre=Point<float>(x+w*.5f,y+h*.5f);
        const float r=jmin(w,h)*.454f, a=start+pos*(end-start);
        auto disc=[&](float size,float dy=0.f){return Box(2*size,2*size).withCentre(centre.translated(0,dy));};
        auto point=[&](float distance,float angle){return centre.getPointOnCircumference(distance,angle);};
        auto black=c("black"),white=c("pure-white");
        bool primary=slider.getComponentID()=="primary";
        auto cap=primary?c("crimson-lacquer"):c("steel-light");
        if(!t.flat){
            g.setColour(white.withAlpha(.6f));g.fillEllipse(disc(r+1,1));
            g.setColour(black.withAlpha(.6f));g.fillEllipse(disc(r+1));
        }
        g.setColour(black);g.fillEllipse(disc(r));
        for(int i=0;i<=28;i++){
            float angle=start+(end-start)*i/28;
            bool lit=i<=pos*28;
            auto col=c(lit?"crimson-bright":"steel-dark");
            if(lit&&!t.flat){
                g.setColour(col.withAlpha(.17f));
                g.fillEllipse(Box(6,6).withCentre(point(r-4,angle)));
            }
            g.setColour(col);
            g.drawLine(Line<float>(point(r-5.3f,angle),point(r-(i%7==0?1.5f:3.f),angle)),2);
        }
        float mod=slider.getProperties().getWithDefault("modulation",0.f);
        if(mod!=0){
            Path arc;
            auto b=start+jlimit(0.f,1.f,pos+mod)*(end-start);
            arc.addCentredArc(centre.x,centre.y,r+2,r+2,0,jmin(a,b),jmax(a,b),true);
            g.setColour(black);g.strokePath(arc,PathStrokeType(4));
            g.setColour(c("ice"));g.strokePath(arc,PathStrokeType(2));
        }
        float radius=r*.71f;
        auto face=disc(radius);
        if(!t.flat){
            g.setColour(Colours::black);g.fillEllipse(disc(radius+2,4));
            ColourGradient edge(cap.darker(.7f),face.getTopLeft(),cap.darker(.8f),face.getTopRight(),false);
            edge.addColour(.28,cap);edge.addColour(.74,cap.darker(.45f));
            g.setGradientFill(edge);g.fillEllipse(disc(radius+1,3));
            for(int i=0;i<36;i++){
                auto angle=MathConstants<float>::twoPi*i/36;
                g.setColour(black.withAlpha(.48f));
                g.drawLine(Line<float>(point(radius,angle).translated(0,3),point(radius+1,angle)),.8f);
            }
            ColourGradient rim(cap.brighter(.7f),face.getTopLeft(),cap.darker(.9f),face.getBottomRight(),false);
            rim.addColour(.4,cap);rim.addColour(.7,cap.darker(.23f));
            g.setGradientFill(rim);g.fillEllipse(face);
            ColourGradient satin(cap.brighter(primary?.21f:.36f),centre.translated(-radius*.38f,-radius*.76f),
                                cap.darker(.45f),centre.translated(radius*.65f,radius*.85f),true);
            satin.addColour(.52,cap);satin.addColour(.86,cap.darker(.21f));
            g.setGradientFill(satin);g.fillEllipse(face.reduced(2));
            for(float q=3;q<radius-1;q+=1.55f){
                g.setColour(black.withAlpha(.085f));g.drawEllipse(disc(q),.55f);
            }
        }else{g.setColour(cap);g.fillEllipse(face);}
        auto tick=Line<float>(point(.43f*radius,a),point(radius-1,a));
        g.setColour(black.withAlpha(.5f));g.drawLine(tick,4);
        g.setColour(primary?white:black);g.drawLine(tick,2.7f);
        if(slider.hasKeyboardFocus(false)||slider.isMouseOverOrDragging()){
            g.setColour(c("ice"));g.drawEllipse(disc(r-7),1.6f);
        }
    }
    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float,float,Slider::SliderStyle,Slider& slider)override{
        float mid=x+w*.5f;
        material(g,{mid-6,float(y),12,float(h)},"black");
        g.setColour(c("crimson-bright"));g.fillRect(mid-2,pos,4.f,y+h-pos);
        Box face(mid-21,pos-13,42,26);
        if(!t.flat){
            shadow(g,face,3,6);
            g.setColour(c("black"));g.fillRoundedRectangle(face.expanded(1).withTrimmedTop(1).translated(0,4),3);
            g.setColour(c("steel-dark"));g.fillRoundedRectangle(face.translated(0,3),3);
            ColourGradient metal(c("pure-white"),face.getTopLeft(),c("steel-dark"),face.getBottomLeft(),false);
            metal.addColour(.14,c("steel-light"));metal.addColour(.38,c("steel-grey"));
            metal.addColour(.65,c("steel-light"));metal.addColour(.86,c("pure-white"));
            g.setGradientFill(metal);g.fillRoundedRectangle(face,3);
            g.setColour(c("black").withAlpha(.68f));g.drawRoundedRectangle(face,3,1);
            for(float offset:{-8.f,-5.f,5.f,8.f}){
                g.setColour(c("black").withAlpha(.42f));g.fillRect(mid-16,pos+offset,32.f,1.f);
                g.setColour(c("pure-white").withAlpha(.9f));g.fillRect(mid-16,pos+offset+1,32.f,1.f);
            }
        }else material(g,face,"steel-light",2);
        g.setColour(c("black"));g.fillRect(mid-21,pos-2,42.f,4.f);
        g.setColour(c("crimson-bright"));g.fillRect(mid-18,pos-1,36.f,2.f);
        if(slider.hasKeyboardFocus(false)){g.setColour(c("ice"));g.drawRect(face,2);}
    }
    int getSliderThumbRadius(Slider& s)override{
        return s.isVertical()?23:LookAndFeel_V4::getSliderThumbRadius(s);
    }
};
}




