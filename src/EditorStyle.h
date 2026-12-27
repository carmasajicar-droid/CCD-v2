#pragma once
#include "MetalParts.h"
#include "V2Paths.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include <map>
#include <vector>

namespace ccd::ui {
using namespace juce;
using R = Rectangle<int>;
inline String tr(const char* x) { return String::fromUTF8(x); }
using chrome::solar;
inline Colour bg,panel,face,edge,ink,muted,faint,amber,mint,dynamicsPanel,channelMark;
inline void palette(int index){
 chrome::theme=index;solar=index==2;
 dynamicsPanel=Colour(chrome::tone(0xff292d33,0xff242f3c,0xffdeb992));
 channelMark=Colour(chrome::tone(0xffff304f,0xff6af6ff,0xffff9b14));
bg=Colour(ccd::chrome::tone(0xff0a0a0c,0xff090f15,0xffedd3b3)),panel=Colour(ccd::chrome::tone(0xff141416,0xff171e28,0xffe8c9a7)),face=Colour(ccd::chrome::tone(0xff242426,0xff283440,0xffd2aa7e)),edge=Colour(ccd::chrome::tone(0xff48484a,0xff485866,0xff926843)),
 ink=Colour(ccd::chrome::tone(0xfff7f7f8,0xfff1fbff,0xff29190d)),muted=Colour(ccd::chrome::tone(0xffd6d6d9,0xffc2dce7,0xff49301f)),faint=Colour(ccd::chrome::tone(0xffb7b7be,0xff9cb5c3,0xff624631)),amber=Colour(ccd::chrome::tone(0xffff6c79,0xff78efff,0xff8e3405)),mint=Colour(ccd::chrome::tone(0xffdedee2,0xffcbf7ff,0xff503523));
}
#include "VTheme.inc"
#include "BlackChrome.h"
inline Font font(float n,bool bold=false) {return Font(FontOptions("Segoe UI",n*1.04f,bold?Font::bold:Font::plain));}
inline void box(Graphics& g,R r,Colour c,float radius=5){
 g.setColour(c);g.fillRoundedRectangle(r.toFloat(),radius);
}
inline void label(Graphics&g,R r,String text,float size=15,Colour c=ink,bool bold=false,int align=Justification::centredLeft){
 g.setFont(font(size,bold));g.setColour(c);g.drawText(text,r,align,true);
}
inline void metal(Graphics&g,R r,Colour c,float radius=6){
 auto b=r.toFloat();
 g.setGradientFill(ColourGradient(c.brighter(.06f),0,b.getY(),c.darker(.08f),0,b.getBottom(),false));
 g.fillRoundedRectangle(b,radius);g.setColour(Colours::white.withAlpha(.06f));g.drawRoundedRectangle(b.reduced(.5f),radius,1);
}
inline String category(String x){
 static const std::map<String,String> words={
 {"Kick",tr("Kick")},{"Snare",tr("Snare")},{"Rim",tr("Rimshot")},{"Clap",tr("Clap")},{"Snap",tr("Snap")},
 {"Hat",tr("Hi-Hat")},{"OpenHat",tr("Open Hi-Hat")},{"ClosedHat",tr("Closed Hi-Hat")},{"Tom",tr("Tom")},{"LowTom",tr("Low Tom")},{"HighTom",tr("High Tom")},
 {"Cymbal",tr("Cymbal")},{"Cowbell",tr("Cowbell")},{"Clave",tr("Claves")},{"Conga",tr("Conga")},{"Bongo",tr("Bongo")},
 {"Tambourine",tr("Tambourine")},{"Shaker",tr("Shaker")},{"Maracas",tr("Maracas")},{"Perc",tr("Percussion")},{"FX",tr("Effects")},
 {"Bass",tr("Bass")},{"Lead",tr("Lead")},{"Pad",tr("Pad")},{"Synth",tr("Synth")},{"Other",tr("Other")}};
 auto found=words.find(x);return found==words.end()?x:found->second;
}
inline Colour hue(String){return amber;}
struct Style final:LookAndFeel_V4{
 SharedResourcePointer<FinishState> finish;
 Metal parts;
 Image base;float scale=0;
 void background(Graphics&g){
   auto next=g.getInternalContext().getPhysicalPixelScaleFactor();
   if(base.isNull()||next!=scale){
     scale=next;base=Image(Image::RGB,roundToInt(1240*scale),roundToInt(780*scale),true);
     Graphics layer(base);layer.addTransform(AffineTransform::scale(scale));chassis(layer);
   }
   g.drawImage(base,F(0,0,1240,780),RectanglePlacement::stretchToFit);
 }
 Style(){recolour();}
 void recolour(){
   parts.tiles.clear();base=Image();
   setColour(Slider::textBoxTextColourId,ink);setColour(ComboBox::textColourId,ink);
   setColour(ComboBox::arrowColourId,ink);setColour(ComboBox::focusedOutlineColourId,amber);
   setColour(Label::textColourId,ink);setColour(PopupMenu::textColourId,ink);
   setColour(ListBox::backgroundColourId,bg);
   setColour(TextEditor::backgroundColourId,bg);setColour(TextEditor::outlineColourId,edge);
   setColour(TextEditor::focusedOutlineColourId,amber);setColour(TextEditor::textColourId,ink);
   setColour(ComboBox::backgroundColourId,face);setColour(ComboBox::outlineColourId,edge);
   setColour(PopupMenu::backgroundColourId,panel);setColour(PopupMenu::highlightedBackgroundColourId,edge);
   setColour(PopupMenu::highlightedTextColourId,solar?bg:ink);setColour(ScrollBar::thumbColourId,faint);
   setColour(TextEditor::highlightColourId,amber);
   setColour(TextEditor::highlightedTextColourId,bg);
   setColour(CaretComponent::caretColourId,ink);
   setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
 }
 Font getComboBoxFont(ComboBox&)override{return font(14);}
 Font getPopupMenuFont()override{return font(15);}
 void drawButtonBackground(Graphics&g,Button&b,const Colour&,bool over,bool pressed)override{
   auto f=b.getLocalBounds().toFloat().reduced(2);
   parts.shadow(g,f,3.5f,pressed);
   keyFace(g,f,b.getToggleState(),pressed,over||b.hasKeyboardFocus(false));
   if(!b.isEnabled()){g.setColour(bg.withAlpha(.48f));g.fillRoundedRectangle(f,3.5f);}
 }
 void drawButtonText(Graphics&g,TextButton&b,bool,bool down)override{
   g.setColour(b.isEnabled()?ink:faint);g.setFont(font(14.5,true));
   g.drawFittedText(b.getButtonText(),b.getLocalBounds().reduced(4,0).translated(0,down?1:0),Justification::centred,1,.74f);
 }
 void drawComboBox(Graphics&g,int w,int h,bool down,int,int,int,int,ComboBox& b)override{
   keyFace(g,F(1,1,w-2,h-2),false,down,b.hasKeyboardFocus(true));
   Path arrow;float x=w-15.f,y=h*.5f;arrow.startNewSubPath(x-6,y-2);arrow.lineTo(x,y+3);arrow.lineTo(x+6,y-2);
   g.setColour(b.isEnabled()?ink:faint);g.strokePath(arrow,PathStrokeType(2));
 }
 void positionComboBoxText(ComboBox&b,Label&l)override{
   l.setBounds(7,0,b.getWidth()-31,b.getHeight());l.setFont(font(14));
 }
 void drawRotarySlider(Graphics&g,int x,int y,int w,int h,float v,float lo,float hi,Slider&s)override{
   parts.drawRotarySlider(g,x,y,w,h,v,lo,hi,s);
 }
 void drawLinearSlider(Graphics&g,int x,int y,int w,int h,float v,float lo,float hi,Slider::SliderStyle st,Slider&s)override{
   if(st==Slider::LinearVertical&&w>=42)parts.drawLinearSlider(g,x,y,w,h,v,lo,hi,st,s);
   else if(st==Slider::LinearHorizontal&&w>24&&h>=12){
     float cy=y+h*.5f;
     parts.inset(g,{float(x),cy-3.5f,float(w),7.f},3);
     g.setColour(s.isEnabled()?chromeColour(chrome::tone(0xec1735,0x6aefff,0xad4f0e)):edge);g.fillRect(float(x),cy-1.3f,jmax(0.f,v-x),2.6f);
     F grip(v-5,cy-7,10,14);g.setGradientFill(Metal::chrome(grip,true));g.fillRoundedRectangle(grip,2);
     g.setColour(bg);g.fillRect(v-4,cy-1,8.f,2.f);
     if(s.isMouseOverOrDragging()&&s.isEnabled()){g.setColour(ink);g.drawRoundedRectangle(grip.expanded(1),2,1);}
   }
   else LookAndFeel_V4::drawLinearSlider(g,x,y,w,h,v,lo,hi,st,s);
 }
 int getSliderThumbRadius(Slider&s)override{return s.isVertical()?19:LookAndFeel_V4::getSliderThumbRadius(s);}
};
struct Rows final:ListBoxModel{
 ListBox list;
 std::vector<int> ids;
 std::function<void(Graphics&,int,R,bool)> paint;
 std::function<void(int)> clicked,loaded;
 std::function<var()> drag;
 Rows(){list.setModel(this);list.setRowHeight(43);list.setOutlineThickness(0);list.getViewport()->setScrollBarThickness(7);}
 ~Rows()override{list.setModel(nullptr);}
 int getNumRows()override{return (int)ids.size();}
 void paintListBoxItem(int i,Graphics&g,int w,int h,bool selected)override{
   if(isPositiveAndBelow(i,getNumRows())&&paint)paint(g,ids[(size_t)i],{0,0,w,h},selected);
 }
 void selectedRowsChanged(int row)override{if(isPositiveAndBelow(row,getNumRows())&&clicked)clicked(ids[(size_t)row]);}
 void listBoxItemClicked(int row,const MouseEvent&)override{
   if(isPositiveAndBelow(row,getNumRows())&&repeat==row&&clicked)clicked(ids[(size_t)row]);
   repeat=row;
 }
 int repeat=-1;
 void listBoxItemDoubleClicked(int row,const MouseEvent&)override{
   if(isPositiveAndBelow(row,getNumRows())&&loaded)loaded(ids[(size_t)row]);
 }
 void returnKeyPressed(int i)override{if(isPositiveAndBelow(i,getNumRows())&&loaded)loaded(ids[(size_t)i]);}
 var getDragSourceDescription(const SparseSet<int>&)override{return drag?drag():var();}
 void refresh(int focus){
   repeat=-1;list.updateContent();auto it=std::find(ids.begin(),ids.end(),focus);
   SparseSet<int> selected;
   if(it!=ids.end())selected.addRange(Range<int>((int)(it-ids.begin()),(int)(it-ids.begin())+1));
   list.setSelectedRows(selected,dontSendNotification);
   list.repaint();
 }
};
struct Surface final:Component,DragAndDropTarget {
 std::function<void(Graphics&)> draw;
 std::function<void(const MouseEvent&)> down,up,move;
 std::function<void(String,Point<int>)> drop;
 Point<int> hovered{-1,-1};
 void paint(Graphics&g)override{if(draw)draw(g);}
 void mouseDown(const MouseEvent&e)override{if(down)down(e);}
 void mouseUp(const MouseEvent&e)override{if(up)up(e);}
 void mouseMove(const MouseEvent&e)override{hovered=e.getPosition();repaint();}
 void mouseExit(const MouseEvent&)override{hovered={-1,-1};repaint();}
 void mouseDrag(const MouseEvent&e)override{if(move)move(e);}
 bool isInterestedInDragSource(const SourceDetails&d)override{return drop&&d.description.toString().startsWith("ccd:");}
 void itemDragMove(const SourceDetails&d)override{hovered=d.localPosition;repaint();}
 void itemDragExit(const SourceDetails&)override{hovered={-1,-1};repaint();}
 void itemDropped(const SourceDetails&d)override{hovered={-1,-1};if(drop)drop(d.description.toString(),d.localPosition);repaint();}
};
}
