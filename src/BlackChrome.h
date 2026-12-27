#pragma once
// Black Chrome drawing helpers, included within ccd::ui.
using F=Rectangle<float>;
using Metal=ccd::chrome::MetalParts;
inline auto chromeColour(uint32 c){return Metal::rgb(c);}
inline void bolt(Graphics&g,float x,float y){
 g.setColour(chromeColour(0x64666a));g.fillEllipse(x-4.8f,y-4,9.6f,9.6f);
 g.setColour(chromeColour(0x010103));g.fillEllipse(x-4.9f,y-5,9.8f,9.8f);
 g.setGradientFill(Metal::chrome({x-4,y-4,8,8},true));g.fillEllipse(x-3.8f,y-3.8f,7.6f,7.6f);
 g.setColour(chromeColour(0x080809));g.drawLine(x-2,y-1,x+2,y+1,1.35f);g.drawLine(x+1,y-2,x-1,y+2,1.35f);
}
inline void steel(Graphics&g,F r,float rad=5){
 g.setColour(chromeColour(0x020203));g.fillRoundedRectangle(r.expanded(1),rad);
 g.setGradientFill(Metal::ramp(r.getTopLeft(),r.getBottomRight(),{{0,0x292a2c},{.16,0x19191b},{.46,0x101012},{.82,0x18181a},{1,0x0b0b0d}}));
 g.fillRoundedRectangle(r,rad);
 Graphics::ScopedSaveState save(g);Path mask;mask.addRoundedRectangle(r,rad);g.reduceClipRegion(mask);
 Random rng(573);
 for(float y=r.getY();y<r.getBottom();y+=.84f)
  for(float x=r.getX()-140;x<r.getRight();){
    auto w=55+160*rng.nextFloat();g.setColour((rng.nextBool()?Colours::black:Colours::white).withAlpha(.041f*rng.nextFloat()));
    g.fillRect(x,y,w,.53f);x+=w;
  }
 g.setGradientFill(ColourGradient(chromeColour(0x656569),r.getTopLeft(),chromeColour(0x010102),r.getBottomRight(),false));
 g.drawRoundedRectangle(r.reduced(.55f),rad,1);
}
inline void chassis(Graphics&g){
 F r(0,0,1240,780);g.fillAll(chromeColour(0x060607));
 auto chrome=Metal::ramp({0,0},{1160,251},{{0,0x07080b},{.017,0xf5f6fa},{.057,0x78797e},{.157,0x101012},{.241,0xffffff},{.256,0x303034},{.292,0xe9ebef},{.36,0x111215},{.45,0x09090b},{.57,0xffffff},{.596,0x55575c},{.72,0x101114},{.88,0xe2e4e6},{.9,0x08090c},{.98,0xffffff},{1,0x44464b}});
 g.setGradientFill(chrome);g.fillRoundedRectangle(r,14);
 for(float x:{0.f,1232.f}){
    g.setGradientFill(Metal::ramp({x,0},{x+12,775},{{0,0x101114},{.06,0xffffff},{.13,0x101012},{.22,0x949598},{.34,0x0c0d0f},{.43,0xfdfdfd},{.46,0x404143},{.68,0x060608},{.82,0xd1d2d6},{.85,0xffffff},{1,0x171719}}));
    g.fillRect(x,14.f,8.f,752.f);
 }
 g.setColour(chromeColour(0xc0c5cc));g.drawRoundedRectangle(r.reduced(.6f),14,.9f);
 g.setColour(bg);g.fillRoundedRectangle(r.reduced(8),9);
 steel(g,{10,9,1220,56});steel(g,{10,745,1220,26});
 for(float x:{18.f,1222.f})bolt(g,x,758.f);bolt(g,18,17);bolt(g,794,17);
}
inline void keyFace(Graphics&g,F b,bool on,bool down=false,bool over=false,bool pad=false){
 float radius=pad?6.f:3.5f;
 g.setColour(Colours::black.withAlpha(.64f));g.fillRoundedRectangle(b.translated(0,down?1:2).expanded(1),radius);
 b=b.translated(0,down?1:0);
 auto l=b.getTopLeft(),d=b.getBottomLeft();
 if(on)g.setGradientFill(Metal::ramp(l,d,{{0,0xd6223e},{.08,0x971124},{.32,0x6a0815},{.76,0x37040b},{1,0x52040e}}));
 else g.setGradientFill(Metal::ramp(l,d,{{0,0x3e3e40},{.09,0x272729},{.48,0x19191b},{.9,0x111113},{1,0x09090b}}));
 g.fillRoundedRectangle(b,radius);
 g.setGradientFill(ColourGradient(on?chromeColour(0xff7381):chromeColour(0x79797c),l,on?chromeColour(0x950b20):chromeColour(0x29292c),d,false));
 g.drawRoundedRectangle(b,radius,1);
 g.setColour((on?chromeColour(0xffbac4):ink).withAlpha(down?.05f:.27f));g.fillRect(b.getX()+3,b.getY()+.4f,b.getWidth()-6,.85f);
 if(over||down){g.setColour(ink.withAlpha(.63f));g.drawRoundedRectangle(b.reduced(1),radius,1);}
}
inline void halo(Graphics&g,F b,Colour tint){
 for(int i=20;i>0;--i){g.setColour(tint.withAlpha(.052f));g.fillRoundedRectangle(b.expanded(i*1.35f,i*.72f),float(i+2));}
}
inline void hitLight(Graphics&g,F b,float a){
 if(a<.018f)return;
 float y=b.getBottom()-1,mid=b.getCentreX(),w=b.getWidth();
 for(int i=8;i>=1;--i){
  auto grad=ColourGradient(Colours::transparentBlack,b.getX(),y,Colours::transparentBlack,b.getRight(),y,false);
  grad.addColour(.5,chromeColour(0xff0022).withAlpha(a*.15f));g.setGradientFill(grad);g.fillRect(b.getX(),y-i,w,2.f*i);
 }
 g.setGradientFill(Metal::ramp({b.getX(),y},{b.getRight(),y},{{0,0x49000b},{.18,0xed001c},{.45,0xff293a},{.5,0xffdad6},{.56,0xff293a},{.82,0xed001c},{1,0x49000b}}));
 g.setOpacity(a);g.fillRect(b.getX()+2,y-1,w-4,2.4f);g.setOpacity(1);
}
inline void smoke(Graphics&g,R r){
 auto b=r.toFloat();g.setColour(chromeColour(0x181315));g.fillRect(r);
 Graphics::ScopedSaveState save(g);g.reduceClipRegion(r);
 g.addTransform(AffineTransform::scale(1.f,.37f,b.getCentreX(),b.getBottom()));
 g.setGradientFill(ColourGradient(chromeColour(0x990c24),b.getBottomLeft().translated(b.getWidth()*.48f,3),Colours::transparentBlack,b.getBottomLeft(),true));
 g.fillRect(b.withTrimmedTop(0).expanded(0,160));
}
