#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
namespace ccd::chrome {
using namespace juce;
using Box = Rectangle<float>;
// Shared by editors on the JUCE message thread only.
inline int theme=0;
inline bool solar=false;
inline uint32 tone(uint32 black,uint32 ice,uint32 tape){return theme==0?black:solar?tape:ice;}
struct MetalParts {
    // Each entry is an independent lighting layer in device pixels.
    struct Tile {String key; Image pixels;};
    mutable std::vector<Tile> tiles;
    template<class F> void cached(Graphics& g,Box b,String id,F render)const{
        auto scale=g.getInternalContext().getPhysicalPixelScaleFactor();
        int w=roundToInt(b.getWidth()*scale),h=roundToInt(b.getHeight()*scale);
        if(w<=0||h<=0)return;
        id+=String(w)+"x"+String(h);
        auto draw=[&](Image im){g.setOpacity(1);g.drawImage(im,b,RectanglePlacement::stretchToFit);};
        for(auto& tile:tiles)if(tile.key==id){draw(tile.pixels);return;}
        if(tiles.size()>=96)tiles.erase(tiles.begin());
        Image im(Image::ARGB,w,h,true);
        {Graphics bg(im);bg.addTransform(AffineTransform::scale(scale));render(bg,b.withPosition(0,0));}
        tiles.push_back({id,im});draw(im);
    }
    static Colour rgb(uint32 hex){return Colour(0xff000000|hex);}
    using Stops=std::initializer_list<std::pair<double,uint32>>;
    static ColourGradient ramp(Point<float> a,Point<float> b,Stops stops){
        ColourGradient grad(rgb(stops.begin()->second),a,rgb((stops.end()-1)->second),b,false);
        for(auto [at,col]:stops)if(at>0&&at<1)grad.addColour(at,rgb(col));
        return grad;
    }
    static ColourGradient chrome(Box b,bool along=false){
        if(solar)return ramp(b.getTopLeft(),along?b.getBottomRight():b.getBottomLeft(),
            {{0,0x8c572d},{.11,0xfde5b7},{.27,0xd3a06b},{.5,0xa47142},{.55,0xf3d6a5},{.7,0xfce6be},{1,0x714628}});
    return ramp(b.getTopLeft(),along?b.getBottomRight():b.getBottomLeft(),
            {{0,0x939aa4},{.06,0xffffff},{.14,0xc0c5cc},{.35,0x737983},{.43,0x1b1e23},
            {.46,0x090a0d},{.49,0x555960},{.56,0xf6faff},{.63,0xb4bac2},{.81,0x404550},{.95,0x111215},{1,0x828995}});
    }
    void shadow(Graphics& g,Box b,float radius,bool pressed=false)const{
        cached(g,b.expanded(10),String("cast")+String(radius,1)+(pressed?"P":"N"),[&](Graphics& bg,Box area){
            Path shape;shape.addRoundedRectangle(area.reduced(10),radius);
            DropShadow(Colours::black.withAlpha(.65f),pressed?2:5,pressed?Point<int>(1,2):Point<int>(3,5)).drawForPath(bg,shape);
            DropShadow(Colours::black.withAlpha(.96f),2,{1,2}).drawForPath(bg,shape);
        });
    }
    void inset(Graphics& g,Box b,float r)const{
        g.setColour(rgb(ccd::chrome::tone(0x030405,0x041016,0x221208)));g.fillRoundedRectangle(b,r);
        g.setGradientFill(ramp(b.getTopLeft(),b.getBottomRight(),{{0,0x020204},{.44,0x111317},{.77,0x535960},{1,0x757b80}}));
        g.drawRoundedRectangle(b,r,1.3f);
        g.setGradientFill(ColourGradient(Colours::black,b.getTopLeft(),Colours::transparentBlack,b.getTopLeft().translated(1,8),false));
        g.fillRoundedRectangle(b.reduced(1),r);
    }
    void led(Graphics& g,Box b,bool lit)const{
        if(lit){
            for(int i=4;i>0;--i){g.setColour(rgb(ccd::chrome::tone(0xe5092c,0x47e3ff,0xef7101)).withAlpha(.08f));g.fillRoundedRectangle(b.expanded(float(i)),float(i));}
        }
        g.setColour(lit?rgb(ccd::chrome::tone(0xff304f,0x6af6ff,0xff9b14)):rgb(0x4a4e55));g.fillRoundedRectangle(b,1);
        if(lit){g.setColour(rgb(ccd::chrome::tone(0xffcad3,0xe3ffff,0xfff6ac)));g.fillRect(b.withHeight(.8f));}
    }
    void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float start,float end,Slider& slider)const{
 if(theme==0){const auto centre=Point<float>(x+w*.5f,y+h*.5f);
        float r=jmin(w,h)*.445f;
        bool on=slider.isEnabled(),focus=slider.hasKeyboardFocus(false)||slider.isMouseOverOrDragging();
        auto disc=[&](float radius){return Box(2*radius,2*radius).withCentre(centre);};
        auto point=[&](float d,float a){return centre.getPointOnCircumference(d,a);};
        auto base=disc(r);
        inset(g,base,r);
        auto rim=disc(r*.736f);
        shadow(g,rim,r,true);
        for(int i=0;i<32;++i){
            bool lit=on&&(i+.5f)<=pos*32.f;
            float a=start+(end-start)*(i+.5f)/32;
            Line<float> dash(point(r-6,a),point(r-2,a));
            if(lit){g.setColour(rgb(0xe5092c).withAlpha(.25f));g.drawLine(dash,6);}
            g.setColour(lit?rgb(0xff304f):rgb(0x454954));g.drawLine(dash,2.7f);
            if(lit){g.setColour(rgb(0xff9ca8));g.drawLine(dash,.75f);}
        }
        auto mod=float(slider.getProperties().getWithDefault("mod",0.f));
        if(on&&mod!=0){
            float a=start+pos*(end-start),b=start+jlimit(0.f,1.f,pos+mod)*(end-start);
            Path arc;arc.addCentredArc(centre.x,centre.y,r+2,r+2,0,jmin(a,b),jmax(a,b),true);
            g.setColour(rgb(0xc0c5cc));g.strokePath(arc,PathStrokeType(1.7f));
        }
        bool main=slider.getTitle()==String::fromUTF8("Tune")||slider.getTitle()==String::fromUTF8("Level")&&slider.getWidth()>105;
        cached(g,rim.expanded(4),main?"primary":"knob",[&](Graphics& bg,Box bounds){
            auto circle=bounds.reduced(4);
            auto cp=circle.getCentre();
            float rad=circle.getWidth()/2;
            bg.setColour(rgb(0x07080b));bg.fillEllipse(circle.translated(0,3));
            for(int i=0;i<74;++i){
                float a=i*MathConstants<float>::twoPi/74;
                bg.setColour(rgb(0x656971));bg.drawLine({cp.getPointOnCircumference(rad,a).translated(0,3),cp.getPointOnCircumference(rad-1,a)},1);
            }
            bg.setGradientFill(chrome(circle,true));bg.fillEllipse(circle);
            bg.setColour(rgb(0x07090b));bg.fillEllipse(circle.reduced(2.6f));
            auto cap=circle.reduced(3.8f);
            bg.setGradientFill(ramp(cap.getTopLeft(),cap.getBottomRight(),{{0,0x6a707b},{.14,0x404550},{.48,0x191c23},{.7,0x101217},{1,0x242931}}));
            bg.fillEllipse(cap);
            // Turned metal: opposing lobes follow the cut of the disc.
            for(int j=0;j<240;++j){
                float a=j*MathConstants<float>::twoPi/240;
                float light=std::pow(std::abs(std::cos(a+.67f)),5.f);
                auto base=main?rgb(0x670117):rgb(0x4c505a);
                auto bright=main?rgb(0xfe4161):rgb(0xf8fbff);
                auto tone=base.interpolatedWith(bright,.15f+light*.83f);
                Path wedge;wedge.startNewSubPath(cp);wedge.lineTo(cp.getPointOnCircumference(rad-4,a));
                wedge.lineTo(cp.getPointOnCircumference(rad-4,a+.056f));wedge.closeSubPath();
                bg.setColour(tone);bg.fillPath(wedge);
            }
            for(float q=2;q<rad-4;q+=1.3f){
                bg.setColour(Colours::black.withAlpha(.42f));bg.drawEllipse(Box(q*2,q*2).withCentre(cp),.5f);
            }
            if(main){
                bg.setGradientFill(ColourGradient(rgb(0xe5092c),cap.getBottomLeft(),Colours::transparentBlack,cp,false));
                bg.drawEllipse(cap,1.55f);
            }
        });
        auto a=start+pos*(end-start);
        g.setColour(rgb(0x08090b));g.drawLine({point(.32f*r,a),point(.62f*r,a)},4.6f);
        g.setColour(on?rgb(0xf4f4f4):rgb(0x777982));g.drawLine({point(.32f*r,a),point(.62f*r,a)},3.f);
        if(focus&&on){g.setColour(rgb(0xf4f4f4));g.drawEllipse(rim.expanded(1),1.5f);}
    }else if(solar){const auto centre=Point<float>(x+w*.5f,y+h*.5f);
        float r=jmin(w,h)*.445f;
        bool on=slider.isEnabled(),focus=slider.hasKeyboardFocus(false)||slider.isMouseOverOrDragging();
        auto disc=[&](float radius){return Box(2*radius,2*radius).withCentre(centre);};
        auto point=[&](float d,float a){return centre.getPointOnCircumference(d,a);};
        auto base=disc(r);
        auto rim=disc(r*.77f);shadow(g,rim,r,true);
        for(int i=0;i<=16;i++){
          float a=start+(end-start)*i/16.f;auto p=point(r-1,a);
          g.setColour(rgb(0x623817).withAlpha(on&&i<=pos*16?.88f:.26f));
          g.fillEllipse(p.x-1,p.y-1,2.f,2.f);
        }
        auto mod=float(slider.getProperties().getWithDefault("mod",0.f));
        if(on&&mod!=0){
            float a=start+pos*(end-start),b=start+jlimit(0.f,1.f,pos+mod)*(end-start);
            Path arc;arc.addCentredArc(centre.x,centre.y,r+2,r+2,0,jmin(a,b),jmax(a,b),true);
            g.setColour(rgb(0xc0c5cc));g.strokePath(arc,PathStrokeType(1.7f));
        }
        bool main=slider.getTitle()==String::fromUTF8("Tune")||slider.getTitle()==String::fromUTF8("Level")&&slider.getWidth()>105;
        cached(g,rim.expanded(4),main?"primary":"knob",[&](Graphics& bg,Box bounds){
            auto circle=bounds.reduced(4);
            auto cp=circle.getCentre();
            float rad=circle.getWidth()/2;
            bg.setGradientFill(chrome(circle,true));bg.fillEllipse(circle.translated(0,3));
            bg.setColour(rgb(0x5a3219));bg.fillEllipse(circle);
            auto cap=circle.reduced(1.7f);
            bg.setGradientFill(ramp(cap.getTopLeft(),cap.getBottomRight(),{{0,0xffedc9},{.5,0xe5bc87},{1,0x8b552f}}));bg.fillEllipse(cap);
            for(int i=0;i<26;i++){
              float a=i*MathConstants<float>::twoPi/26;
              bg.setColour(rgb(0x77431b).withAlpha(.68f));
              bg.drawLine({cp.getPointOnCircumference(rad-2,a),cp.getPointOnCircumference(rad*.74f,a)},1.25f);
            }
            bg.setGradientFill(ColourGradient(rgb(0xffefd0),cap.getTopLeft(),rgb(0xe2af72),cap.getBottomRight(),false));
            bg.fillEllipse(circle.reduced(rad*.22f));
        });
        auto a=start+pos*(end-start);
        g.setColour(rgb(0x321805));g.drawLine({point(.32f*r,a),point(.62f*r,a)},3.5f);
        g.setColour(on?rgb(0xe55708):rgb(0x777982));g.drawLine({point(.32f*r,a),point(.62f*r,a)},3.f);
        if(focus&&on){g.setColour(rgb(0xf4f4f4));g.drawEllipse(rim.expanded(1),1.5f);}
    }else{const auto centre=Point<float>(x+w*.5f,y+h*.5f);
        float r=jmin(w,h)*.445f;
        bool on=slider.isEnabled(),focus=slider.hasKeyboardFocus(false)||slider.isMouseOverOrDragging();
        auto disc=[&](float radius){return Box(2*radius,2*radius).withCentre(centre);};
        auto point=[&](float d,float a){return centre.getPointOnCircumference(d,a);};
        auto base=disc(r);
        auto rim=disc(r*.77f);shadow(g,rim,r,true);
        for(int i=0;i<=16;i++){
          float a=start+(end-start)*i/16.f;auto p=point(r-1,a);
          g.setColour(rgb(0xa3faff).withAlpha(on&&i<=pos*16?.88f:.26f));
          g.fillEllipse(p.x-1,p.y-1,2.f,2.f);
        }
        auto mod=float(slider.getProperties().getWithDefault("mod",0.f));
        if(on&&mod!=0){
            float a=start+pos*(end-start),b=start+jlimit(0.f,1.f,pos+mod)*(end-start);
            Path arc;arc.addCentredArc(centre.x,centre.y,r+2,r+2,0,jmin(a,b),jmax(a,b),true);
            g.setColour(rgb(0xc0c5cc));g.strokePath(arc,PathStrokeType(1.7f));
        }
        bool main=slider.getTitle()==String::fromUTF8("Tune")||slider.getTitle()==String::fromUTF8("Level")&&slider.getWidth()>105;
        cached(g,rim.expanded(4),main?"primary":"knob",[&](Graphics& bg,Box bounds){
            auto circle=bounds.reduced(4);
            auto cp=circle.getCentre();
            float rad=circle.getWidth()/2;
            bg.setColour(rgb(0x07080b));bg.fillEllipse(circle.translated(0,3));
            for(int i=0;i<74;++i){
                float a=i*MathConstants<float>::twoPi/74;
                bg.setColour(rgb(0x656971));bg.drawLine({cp.getPointOnCircumference(rad,a).translated(0,3),cp.getPointOnCircumference(rad-1,a)},1);
            }
            bg.setGradientFill(chrome(circle,true));bg.fillEllipse(circle);
            bg.setColour(rgb(0x07090b));bg.fillEllipse(circle.reduced(2.6f));
            auto cap=circle.reduced(3.8f);
            bg.setGradientFill(ramp(cap.getTopLeft(),cap.getBottomRight(),{{0,0x6a707b},{.14,0x404550},{.48,0x191c23},{.7,0x101217},{1,0x242931}}));
            bg.fillEllipse(cap);
            // Turned metal: opposing lobes follow the cut of the disc.
            for(int j=0;j<240;++j){
                float a=j*MathConstants<float>::twoPi/240;
                float light=std::pow(std::abs(std::cos(a+.67f)),5.f);
                auto base=main?rgb(0x141d2a):rgb(0x0d1521);
                auto bright=main?rgb(0xc0e2f5):rgb(0x8995a2);
                auto tone=base.interpolatedWith(bright,.15f+light*.83f);
                Path wedge;wedge.startNewSubPath(cp);wedge.lineTo(cp.getPointOnCircumference(rad-4,a));
                wedge.lineTo(cp.getPointOnCircumference(rad-4,a+.056f));wedge.closeSubPath();
                bg.setColour(tone);bg.fillPath(wedge);
            }
            for(float q=2;q<rad-4;q+=1.3f){
                bg.setColour(Colours::black.withAlpha(.42f));bg.drawEllipse(Box(q*2,q*2).withCentre(cp),.5f);
            }
            if(main){
                bg.setGradientFill(ColourGradient(rgb(0x47e3ff),cap.getBottomLeft(),Colours::transparentBlack,cp,false));
                bg.drawEllipse(cap,1.55f);
            }
        });
        auto a=start+pos*(end-start);
        g.setColour(rgb(0x080f16));g.drawLine({point(.32f*r,a),point(.62f*r,a)},4.6f);
        g.setColour(on?rgb(0x96fbff):rgb(0x777982));g.drawLine({point(.32f*r,a),point(.62f*r,a)},3.f);
        if(focus&&on){g.setColour(rgb(0xf4f4f4));g.drawEllipse(rim.expanded(1),1.5f);}
    }
    }
    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float,float,Slider::SliderStyle,Slider& s)const{
        float mid=x+w*.5f;
        for(int i=0;i<=10;i++){
            float yy=y+h*i*.1f, wTick=i%5?5.f:10.f;
            g.setColour(rgb(i%5?ccd::chrome::tone(0x66666b,0x63707d,0x806143):ccd::chrome::tone(0xc2c3c6,0xc0d8e1,0x583312)));
            g.fillRect(mid-34.f,yy,wTick,1.f);g.fillRect(mid+34.f-wTick,yy,wTick,1.f);
          }
          inset(g,{mid-7,float(y)-3,14,float(h)+6},4);
        if(s.isEnabled()&&pos<y+h)led(g,{mid-1.6f,pos,3.2f,y+h-pos},true);
        Box b(mid-22,pos-14,44,28);
        shadow(g,b,3);
        g.setColour(rgb(0x020306));g.fillRoundedRectangle(b.translated(0,4),3);
        g.setGradientFill(chrome(b,true));g.fillRoundedRectangle(b,3);
        g.setGradientFill(chrome(b));g.fillRoundedRectangle(b.reduced(2),2);
        for(float offset:{-9.f,-6.f,6.f,9.f}){
            g.setColour(Colours::black.withAlpha(.64f));g.fillRect(mid-17,pos+offset,34.f,1.f);
            g.setColour(Colours::white.withAlpha(.76f));g.fillRect(mid-17,pos+offset+1,34.f,.8f);
        }
        g.setColour(rgb(ccd::chrome::tone(0x08090b,0x080f16,0x321805)));g.fillRect(mid-22,pos-3,44.f,6.f);
        led(g,{mid-19,pos-1,38,2},s.isEnabled());
        if(s.isEnabled()&&(s.hasKeyboardFocus(false)||s.isMouseOverOrDragging())){
            g.setColour(rgb(0xf4f4f4));g.drawRoundedRectangle(b.expanded(1),3,1.5f);
        }
    }
};
}
