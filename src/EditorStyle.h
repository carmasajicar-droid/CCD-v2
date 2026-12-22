#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include <map>
#include <vector>

namespace ccd::ui {
using namespace juce;
using R = Rectangle<int>;
inline String tr(const char* x) { return String::fromUTF8(x); }
inline const Colour bg(0xff17191d), panel(0xff22252a), face(0xff32363c), edge(0xff42474e),
 ink(0xfff0f0eb), muted(0xffaeb3bc), faint(0xff777e89), amber(0xffffb354), mint(0xff6ed3bd);
inline Font font(float n,bool bold=false) {return Font(FontOptions("Segoe UI",n,bold?Font::bold:Font::plain));}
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
 {"Kick",tr("Бочка")},{"Snare",tr("Малый")},{"Rim",tr("Обод")},{"Clap",tr("Хлопок")},{"Snap",tr("Щелчок")},
 {"Hat",tr("Хэт")},{"OpenHat",tr("Откр. хэт")},{"ClosedHat",tr("Закр. хэт")},{"Tom",tr("Том")},{"LowTom",tr("Низ. том")},{"HighTom",tr("Выс. том")},
 {"Cymbal",tr("Тарелка")},{"Cowbell",tr("Ковбелл")},{"Clave",tr("Клаве")},{"Conga",tr("Конга")},{"Bongo",tr("Бонго")},
 {"Tambourine",tr("Бубен")},{"Shaker",tr("Шейкер")},{"Maracas",tr("Маракасы")},{"Perc",tr("Перкуссия")},{"FX",tr("Эффекты")},
 {"Bass",tr("Бас")},{"Lead",tr("Лид")},{"Pad",tr("Пэд")},{"Synth",tr("Синтезатор")},{"Other",tr("Прочее")}};
 auto found=words.find(x);return found==words.end()?x:found->second;
}
inline Colour hue(String c){
 if(c=="Kick")return amber;
 if(c=="Snare"||c=="Rim"||c=="Clap"||c=="Snap")return Colour(0xfffb8675);
 if(c.contains("Hat")||c=="Cymbal")return mint;
 if(c.contains("Tom"))return Colour(0xff77bcf4);
 if(c=="Synth"||c=="FX"||c=="Lead"||c=="Bass"||c=="Pad")return Colour(0xffbb9af8);
 return c=="Other"?muted:Colour(0xffe6d384);
}
struct Style final:LookAndFeel_V4{
 Style(){
   setColour(ListBox::backgroundColourId,bg);
   setColour(TextEditor::backgroundColourId,bg);setColour(TextEditor::outlineColourId,edge);
   setColour(TextEditor::focusedOutlineColourId,amber);setColour(TextEditor::textColourId,ink);
   setColour(ComboBox::backgroundColourId,face);setColour(ComboBox::outlineColourId,edge);
   setColour(PopupMenu::backgroundColourId,panel);setColour(PopupMenu::highlightedBackgroundColourId,edge);
   setColour(PopupMenu::highlightedTextColourId,amber);setColour(ScrollBar::thumbColourId,faint);
   setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
 }
 Font getComboBoxFont(ComboBox&)override{return font(14);}
 Font getPopupMenuFont()override{return font(15);}
 void drawButtonBackground(Graphics&g,Button&b,const Colour&,bool over,bool pressed)override{
   auto c=b.getToggleState()?amber:face;
   metal(g,b.getLocalBounds().reduced(1),pressed?c.darker(.2f):over?c.brighter(.15f):c,4);
 }
 void drawButtonText(Graphics&g,TextButton&b,bool,bool)override{
   label(g,b.getLocalBounds().reduced(5,0),b.getButtonText(),14,b.getToggleState()?bg:ink,true,Justification::centred);
 }
 void drawRotarySlider(Graphics&g,int x,int y,int w,int h,float pos,float lo,float hi,Slider&s)override{
   float r=.48f*(float)jmin(w,h),cx=x+w*.5f,cy=y+h*.5f;
   auto arc=[&](float start,float end,float radius,Colour c,float thickness){
     Path p;p.addCentredArc(cx,cy,radius,radius,0,start,end,true);g.setColour(c);g.strokePath(p,PathStrokeType(thickness));
   };
   float a=lo+pos*(hi-lo);
   arc(lo,hi,r-3,bg,3);arc(lo,a,r-3,amber,3);
   float depth=(float)s.getProperties().getWithDefault("mod",0.f);
   if(depth!=0)arc(jmin(a,a+depth*(hi-lo)),jmax(a,a+depth*(hi-lo)),r,mint,1.8f);
   float rr=r-7;
   g.setGradientFill(ColourGradient(edge,cx,cy-rr,bg,cx,cy+rr,false));g.fillEllipse(cx-rr,cy-rr,rr*2,rr*2);
   g.setColour(ink);g.drawLine(cx+std::sin(a)*rr*.47f,cy-std::cos(a)*rr*.47f,cx+std::sin(a)*rr*.95f,cy-std::cos(a)*rr*.95f,2);
 }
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
 void mouseDrag(const MouseEvent&e)override{if(move)move(e);}
 bool isInterestedInDragSource(const SourceDetails&d)override{return drop&&d.description.toString().startsWith("ccd:");}
 void itemDragMove(const SourceDetails&d)override{hovered=d.localPosition;repaint();}
 void itemDragExit(const SourceDetails&)override{hovered={-1,-1};repaint();}
 void itemDropped(const SourceDetails&d)override{hovered={-1,-1};if(drop)drop(d.description.toString(),d.localPosition);repaint();}
};
}
