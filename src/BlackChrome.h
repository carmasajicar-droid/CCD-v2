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
namespace original {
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
}
inline void steel(Graphics&g,F r,float rad=5){
 if(!chrome::theme)return original::steel(g,r,rad);
 Graphics::ScopedSaveState save(g);Path mask;mask.addRoundedRectangle(r,rad);g.reduceClipRegion(mask);
 auto a=r.getTopLeft(),b=r.getBottomRight();
 if(solar)g.setGradientFill(Metal::ramp(a,b,{{0,0xffebce},{.21,0xe1bb93},{.46,0xf5d9b8},{.75,0xe6c6a5},{1,0xcfa77e}}));
 else g.setGradientFill(Metal::ramp(a,b,{{0,0x35404d},{.24,0x1e252e},{.67,0x12171e},{1,0x202730}}));
 g.fillRect(r);
 Random rng(302);
 for(float y=r.getY();y<r.getBottom();y+=.84f)
  for(float x=r.getX()-120;x<r.getRight();){auto w=45+185*rng.nextFloat();g.setColour((rng.nextBool()?Colours::black:Colours::white).withAlpha(.041f*rng.nextFloat()));g.fillRect(x,y,w,.51f);x+=w;}
 if(!solar){
   Path p;p.startNewSubPath(a);p.lineTo(r.getRight(),r.getY());p.lineTo(r.getRight()-.22f*r.getWidth(),r.getY()+jmin(78.f,.82f*r.getHeight()));p.closeSubPath();
   g.setGradientFill(ColourGradient(Colours::white.withAlpha(.11f),a,Colours::transparentBlack,b,false));g.fillPath(p);
 }
 g.setGradientFill(ColourGradient(chromeColour(solar?0xfff7e7:0x84959e),a,chromeColour(solar?0x825633:0x060b11),b,false));
 g.drawRoundedRectangle(r.reduced(.7f),rad,1.3f);
}
inline void chassis(Graphics&g){
 if(!chrome::theme)return original::chassis(g);
 F r(0,0,1240,780);g.fillAll(chromeColour(solar?0x402218:0x080c10));
 if(solar){
   g.setGradientFill(Metal::ramp({0,0},{63,780},{{0,0x532e18},{.14,0xb27548},{.51,0x6a371d},{.86,0x9c5e36},{1,0x3f210f}}));
   g.fillRoundedRectangle(r,12);
   Random seed(19);
   for(float x:{0.f,1230.f})for(int i=0;i<60;++i){
     auto z=x+seed.nextFloat()*11;Path p;p.startNewSubPath(z,0);p.cubicTo(z-5,200,z+6,480,z-1,780);
     g.setColour(chromeColour(i%2?0x381408:0xffcb88).withAlpha(.14f));g.strokePath(p,PathStrokeType(.49f));}
   F rim(8,0,1224,780);g.setGradientFill(Metal::chrome(rim,true));g.fillRoundedRectangle(rim,11);
   g.setColour(chromeColour(0x51311e));g.fillRoundedRectangle(rim.reduced(3,6),7);
 }else{
   g.setGradientFill(Metal::ramp({0,0},{1240,146},{{0,0x315062},{.05,0xc8f7ff},{.19,0x33404a},{.61,0x101622},{.83,0x7494a5},{1,0x1b4052}}));g.fillRoundedRectangle(r,12);
   for(float x:{0.f,1230.f}){
     g.setGradientFill(Metal::ramp({x,0},{x+12,780},{{0,0xd7fcff},{.12,0x355d6c},{.4,0x7ab5c4},{.405,0x243945},{.8,0x0d1822},{.94,0x9adbe9},{1,0x224257}}));g.fillRect(x,12.f,10.f,756.f);
   }
   g.setColour(chromeColour(0xc8faff));g.drawRoundedRectangle(r.reduced(.7f),12,.9f);
   g.setColour(bg);g.fillRoundedRectangle(r.reduced(8),7);
   g.setColour(amber.withAlpha(.8f));g.fillRect(22,775,1196,1);
 }
 steel(g,{11,7,1218,59});steel(g,{11,744,1218,28});
 if(solar){for(float x:{18.f,1222.f})bolt(g,x,758);bolt(g,18,16);bolt(g,794,16);}
}
inline void keyFace(Graphics&g,F b,bool on,bool down=false,bool over=false,bool pad=false){
 if(!chrome::theme)return original::keyFace(g,b,on,down,over,pad);
 float radius=solar?4.f:2.5f;
 g.setColour(chromeColour(solar?0x361b0b:0x02060b).withAlpha(.86f));g.fillRoundedRectangle(b.translated(0,down?1:2).expanded(1),radius);
 b=b.translated(0,down?1:0);auto l=b.getTopLeft(),d=b.getBottomLeft();
 if(solar){
   if(pad)g.setGradientFill(Metal::ramp(l,d,{{0,0x795948},{.06,0x543a2d},{.75,0x432a20},{1,0x2a1812}}));
   else if(on)g.setGradientFill(Metal::ramp(l,d,{{0,0xffedb5},{.22,0xffc15e},{.78,0xff931e},{1,0xffbe51}}));
   else g.setGradientFill(Metal::ramp(l,d,{{0,0xffedcd},{.14,0xefcca1},{.8,0xe1b88a},{1,0xb38254}}));
 }else{
   if(on)g.setGradientFill(Metal::ramp(l,d,{{0,0x467c8c},{.08,0x234d5e},{.84,0x102937},{1,0x19566a}}));
   else g.setGradientFill(Metal::ramp(l,d,{{0,0x45515e},{.07,0x2e3640},{.9,0x191f27},{1,0x0d1116}}));
 }
 g.fillRoundedRectangle(b,radius);
 g.setGradientFill(ColourGradient(chromeColour(solar?0xffe6bd:on?0xb7fbff:0x808d99),l,chromeColour(solar?0x8d5b32:on?0x47d7f0:0x080d12),d,false));
 g.drawRoundedRectangle(b,radius,1);
 if(on&&!solar){g.setColour(amber);g.fillRect(b.getX()+4,b.getBottom()-1,b.getWidth()-8,1.3f);}
 if(over||down){g.setColour(chromeColour(solar?0xfb8720:0x87f6ff));g.drawRoundedRectangle(b.reduced(1),radius,1);}
}
inline void vu(Graphics&g,float x,float level,int channel){
 F r(x,12,81,47);g.setColour(chromeColour(0x54301a));g.fillRoundedRectangle(r,4);
 g.setGradientFill(Metal::chrome(r,true));g.fillRoundedRectangle(r.reduced(1),3);
 g.setColour(chromeColour(0x2d170c));g.fillRoundedRectangle(r.reduced(2),3);
 auto b=r.reduced(4);
 g.setGradientFill(ColourGradient(chromeColour(0xffdf96),b.getCentre(),chromeColour(0xc47830),b.getTopLeft(),true));g.fillRoundedRectangle(b,2);
 Point<float> p(x+40.5f,53.f);auto pt=[&](float a,float radius){return p.getPointOnCircumference(radius,a);};
 for(int i=0;i<21;++i){float a=-.97f+i*.097f;g.setColour(chromeColour(i<16?0x422009:0xb12b08));g.drawLine({pt(a,28),pt(a,i%5?30:33)},i%5?.7f:1.2f);g.drawLine({pt(a,28),pt(a+.097f,28)},1);}
 g.setFont(Font(FontOptions("Segoe UI",10.f,Font::bold)));g.setColour(chromeColour(0x49240a));g.drawText(channel?"VU   R":"VU   L",b.translated(0,3),Justification::centred);
 float a=-.97f+1.94f*jlimit(0.f,1.f,(Decibels::gainToDecibels(level,-42.f)+42.f)/42.f);
 g.drawLine({p,pt(a,32)},1.4f);g.fillEllipse(x+35,48,11,8);
}

inline void halo(Graphics&g,F b,Colour tint){
 for(int i=20;i>0;--i){g.setColour(tint.withAlpha(.052f));g.fillRoundedRectangle(b.expanded(i*1.35f,i*.72f),float(i+2));}
}
inline void hitLight(Graphics&g,F b,float a){
 if(a<.018f)return;
 float y=b.getBottom()-1,mid=b.getCentreX(),w=b.getWidth();
 for(int i=8;i>=1;--i){
  auto grad=ColourGradient(Colours::transparentBlack,b.getX(),y,Colours::transparentBlack,b.getRight(),y,false);
  grad.addColour(.5,chromeColour(ccd::chrome::tone(0xff0022,0x39d5ff,0xff8400)).withAlpha(a*.15f));g.setGradientFill(grad);g.fillRect(b.getX(),y-i,w,2.f*i);
 }
 g.setGradientFill(Metal::ramp({b.getX(),y},{b.getRight(),y},{{0,ccd::chrome::tone(0x49000b,0x0a4356,0x642a09)},{.18,ccd::chrome::tone(0xed001c,0x2ab8ce,0xf08705)},{.45,ccd::chrome::tone(0xff293a,0x5beeff,0xffb52e)},{.5,ccd::chrome::tone(0xffdad6,0xefffff,0xfffada)},{.56,ccd::chrome::tone(0xff293a,0x5beeff,0xffb52e)},{.82,ccd::chrome::tone(0xed001c,0x2ab8ce,0xf08705)},{1,ccd::chrome::tone(0x49000b,0x0a4356,0x642a09)}}));
 g.setOpacity(a);g.fillRect(b.getX()+2,y-1,w-4,2.4f);g.setOpacity(1);
}
inline void smoke(Graphics&g,R r){
 auto b=r.toFloat();g.setColour(chromeColour(ccd::chrome::tone(0x181315,0x102534,0xffe1a3)));g.fillRect(r);
 Graphics::ScopedSaveState save(g);g.reduceClipRegion(r);
 g.addTransform(AffineTransform::scale(1.f,.37f,b.getCentreX(),b.getBottom()));
 g.setGradientFill(ColourGradient(chromeColour(ccd::chrome::tone(0x990c24,0x227792,0xec9f3b)),b.getBottomLeft().translated(b.getWidth()*.48f,3),Colours::transparentBlack,b.getBottomLeft(),true));
 g.fillRect(b.withTrimmedTop(0).expanded(0,160));
}
