#include "Processor.h"
#include "DevicePhoto.h"
#include "ResourceCheck.h"
#include "Presets.h"
#include "EditorStyle.h"
#include <algorithm>
#include <numeric>
namespace ccd::ui {
constexpr int W=1240,H=780;
const StringArray buses={tr("Kick"),tr("Snare"),tr("Hi-Hats"),tr("Toms"),tr("Percussion"),tr("Other")};
const StringArray categories={"Kick","Snare","Rim","Clap","Snap","Hat","ClosedHat","OpenHat","LowTom","Tom","HighTom","Cymbal","Cowbell","Clave","Conga","Bongo","Tambourine","Shaker","Maracas","Perc","Synth","Bass","Lead","Pad","FX","Other"};
const StringArray effects={tr("EQ"),tr("Compressor"),tr("Transient Shaper"),tr("Saturation"),tr("Bitcrusher"),tr("Reverb"),tr("Delay")};
const StringArray sources={tr("Off"),"LFO",tr("Envelope"),tr("Velocity"),tr("Random"),"M1","M2","M3","M4","M5","M6","M7","M8"};
String noteName(int n){return MidiMessage::getMidiNoteName(n,true,true,4);}
const StringArray typeIds{"Drums","Sampler","Synth","Percussion"};
const StringArray typeNames{tr("Drums"),tr("Sampler"),tr("Synth"),tr("Percussion")};
String typeLabel(String v){int i=typeIds.indexOf(v);return i>=0?typeNames[i]:v;}
struct Board final:Component,DragAndDropContainer,FileDragAndDropTarget,Timer,AsyncUpdater,private FinishState::Listener{
 Processor& p;
 Style style;
 TextButton motion;
#include "Finish.inc"
 int chromeMode=1,chromeTick=0;
 std::array<bool,128> available{};
 int checkedRevision=-1;
 void chromeFrame(){
   reflection=chromeMode?float(.5+.5*std::sin(Time::getMillisecondCounterHiRes()*.000187)):-1.f;
   repaint(254,1,180,6);repaint(739,773,180,6);
 }
 void setMotion(int mode){
   chromeMode=mode;motion.setButtonText(mode==0?tr("Glint · Off"):mode==1?tr("Glint · Eco"):tr("Glint · Smooth"));
   chromeFrame();
 }
 std::vector<std::unique_ptr<Component>> items;
 std::vector<std::function<void(Graphics&)>> shapes;
 std::unique_ptr<FileChooser> chooser;
 Rows machines,sounds;
 TextEditor deviceQuery,soundQuery;
 DevicePhoto photo;
 String kind,sizeFilter,decade,sortBy,cat;
 int tab=0,page=2,note=36,sound=-1,revision=-1,device=-2,held=-1,stars=0,target=136,modPage=0;
 bool favourites=false,recent=false,map=false,link=false,busOnly=false;
 Surface* pads=nullptr;
 std::array<float,128> lights{};
 std::array<float,2> meter{};
 std::array<Slider*,8> macroKnobs{};
 std::array<Slider*,11> wetKnobs{};
#include "PresetPanel.h"
#include "BeatsPanel.h"
#include "ExpressionPanel.h"
#include "RolePanel.h"
#include "VariantPanel.h"
#include "ClipPanel.h"
#include "ClipExtras.h"
 int seenClips=-1;
 bool isInterestedInFileDrag(const StringArray& names) override{
   if(names.size()==1&&names[0].endsWithIgnoreCase(".wav"))return tab==0||tab==1;
   for(auto& s:names)if(File(s).hasFileExtension("mid;midi"))return true;
   return false;
 }
 void filesDropped(const StringArray& names,int x,int y)override{
   if(names.size()==1&&names[0].endsWithIgnoreCase(".wav")){
     int dest=-1;bool role=false;
     if(tab==0&&pads&&pads->getBounds().contains(x,y))dest=at({x-pads->getX(),y-pads->getY()});
     else if(tab==0&&roleRows.list.isVisible()&&roleRows.list.getBounds().contains(x,y)){
       auto row=roleRows.list.getRowContainingPosition(x-roleRows.list.getX(),y-roleRows.list.getY());
       if(isPositiveAndBelow(row,int(roleRows.ids.size()))){dest=roleRows.ids[row];role=true;}
     }else if(variantView()){
       auto* tile=getComponentAt(x,y);
       if(tile&&tile->getProperties().contains("wavRole")){dest=int(tile->getProperties()["wavRole"]);role=true;}
     }else if(tab==1&&!dynamics&&R(36,153,1167,183).contains(x,y))dest=note;
     if(dest<0){p.status=tr("Drop one WAV onto a pad, role or waveform");repaint();return;}
     auto slot=p.assignWav(dest,names[0],role);
     if(slot>=0){
       note=slot;
       if(role){chosenRole=dest;candidate=-1;}
       refresh();
     }else repaint();
     return;
   }
   for(auto& s:names)if(File(s).hasFileExtension("mid;midi"))p.importMidi(File(s));
   tab=8;openGrid();
 }
 Board(Processor& processor):p(processor){
   setLookAndFeel(&style);setSize(W,H);
   setupLogo();
   addAndMakeVisible(motion);motion.setBounds(586,746,127,24);
   motion.setTitle(tr("Chassis Reflection"));
   motion.onClick=[this]{setMotion((chromeMode+1)%3);};setMotion(1);
   for(auto* q:{&deviceQuery,&soundQuery}){
     if(q==&deviceQuery){q->setColour(TextEditor::outlineColourId,chromeColour(ccd::chrome::tone(0xff3c53,0x4cadbd,0xad550d)));}
     q->setFont(font(16));q->setIndents(10,6);q->setTextToShowWhenEmpty(q==&deviceQuery?tr("Search devices or tags"):tr("Search sounds or groups"),muted);
     q->onTextChange=[this,q]{if(q==&deviceQuery)filterMachines();else filterSounds();};
   }
   wireRows();wireRoles();wireVariants();wireClips();wireClipExtras();wirePresets();rebuild();startTimerHz(30);
 }
 ~Board()override{style.finish->listeners.remove(this);stopTimer();cancelPendingUpdate();release();stopRolePreview();if(beatAudition>=0)p.hit(beatAudition,0);setLookAndFeel(nullptr);}
 bool validDevice(int i)const{return isPositiveAndBelow(i,(int)p.devices.size());}
 bool validSound(int i)const{return isPositiveAndBelow(i,(int)p.sounds.size());}
 void release(){if(held>=0){p.hit(held,0);held=-1;}}
 void refresh(){triggerAsyncUpdate();}
 void handleAsyncUpdate()override{rebuild();}
 TextButton* transportBtn=nullptr;
 bool transportRunning()const{
   return (p.localCapture()&&p.recording())||p.previewing||(p.clipActive?p.clipPlay:p.presets().demo)||p.currentStep.load()>=0;
 }
 void updateTransport(){
   if(!transportBtn)return;
   bool on=transportRunning();
   transportBtn->setButtonText(on?tr("■  STOP"):tr("▶  PLAY"));
   transportBtn->setToggleState(!on,dontSendNotification);
 }
 void toggleTransport(){
   auto& pr=p.presets();
   if(p.localCapture()&&p.recording()){
     p.stopCapture();
     if(pr.demo)pr.toggleDemo();
     if(p.clipPlay){p.clipPlay=false;p.updateClip();}
     refresh();return;
   }
   if(p.previewing)p.stopPreviewMidi();
   else if(p.clipActive&&p.currentClip()){
     if(transportRunning()){
       if(p.currentStep.load()>=0)p.clipFollow=false;
       p.clipPlay=false;
     }else p.clipPlay=true;
     p.updateClip();
   }else if(!pr.demo&&pr.followHost&&p.currentStep.load()>=0)pr.setFollow(false);
   else pr.toggleDemo();
   refresh();
 }
 void timerCallback()override{
   updateTransport();
   if(seenClips!=p.clipRevision){seenClips=p.clipRevision;refresh();}
   if(rolePreview>=0&&int32(Time::getMillisecondCounter()-roleEnd)>=0)stopRolePreview();
   if(beatAudition>=0&&int32(Time::getMillisecondCounter()-auditionEnd)>=0){p.hit(beatAudition,0);beatAudition=-1;}
   if(auto now=cursorPixel();beatGrid&&beatCursor!=now){beatCursor=now;beatGrid->repaint();}
   if(tab==7&&morphSlider&&!morphSlider->isMouseButtonDown())
     morphSlider->setValue(p.presets().mix*100.,dontSendNotification);
   if(tab==3)for(int i=0;i<11;++i)
     if(auto* knob=wetKnobs[i];knob&&!knob->isMouseButtonDown()&&!knob->hasKeyboardFocus(true))
       knob->setValue(current().wet[i]*100.,dontSendNotification);
   if(tab==4)for(int i=0;i<8;i++)
     if(auto* knob=macroKnobs[i];knob&&!knob->isMouseButtonDown()&&!knob->hasKeyboardFocus(true))
       knob->setValue(p.settings.rack.macros[i],dontSendNotification);
   auto* active=Component::getCurrentlyFocusedComponent();
   bool typing=active&&isParentOf(active)&&dynamic_cast<TextEditor*>(active)!=nullptr;
   if(revision!=p.revision&&!typing&&!ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())refresh();
   if(chromeMode&&isShowing()&&++chromeTick>=(chromeMode==1?8:2)){chromeTick=0;chromeFrame();}
   // Existing JUCE message-thread timer. A routed trigger alone is not proof of audio.
   if(checkedRevision!=p.revision){
     checkedRevision=p.revision;
     for(int i=0;i<128;++i)available[i]=p.pads[i].name.isNotEmpty()&&p.pads[i].file.existsAsFile();
   }
   auto& mix=p.settings;
   auto solo=[](const auto& items){return std::any_of(std::begin(items),std::end(items),[](const auto& s){return s.solo;});};
   bool padSolo=solo(mix.pads),busSolo=solo(mix.buses);
   bool dirty=false;
   for(int i=0;i<128;++i){
     auto& pad=mix.pads[i];auto& bus=mix.buses[jlimit(0,5,pad.bus)];
     bool routed=available[i]&&!pad.mute&&(!padSolo||pad.solo)&&pad.gain>0
                    &&(pad.output||(!bus.mute&&(!busSolo||bus.solo)&&bus.gain>0));
     auto next=routed?jmax(lights[i]*.80f,p.activity[i].load(std::memory_order_relaxed)):0.f;if(next<.016f)next=0;
     if(lights[i]!=next&&(map||i/16==page))dirty=true;
     lights[i]=next;
   }
   for(int i=0;i<2;++i)meter[i]=jmax(meter[i]*.87f,p.levels[i].load());
   if(dirty&&pads)pads->repaint();
   repaint(799,8,309,54);if(chrome::theme)repaint(123,34,69,21);repaint(12,H-36,W-24,28);
 }
 template<class T> T& place(T& c,R r){
   addAndMakeVisible(c);c.setBounds(r);return c;
 }
 template<class T> T& make(R r){
   auto t=std::make_unique<T>();auto& c=place(*t,r);items.push_back(std::move(t));return c;
 }
 static const Colour* colourRole(Colour value){
   for(auto* role:{&panel,&face,&bg,&edge,&ink,&muted,&faint,&amber,&mint,&channelMark,&dynamicsPanel})
     if(value==*role)return role;
   return nullptr;
 }
 void area(R r,Colour value=panel){shapes.push_back([this,value,role=colourRole(value),r](Graphics&g){if(!g.clipRegionIntersects(r))return;
     auto c=role?*role:value;
     if(c==panel&&r.getHeight()>50)style.parts.cached(g,r.toFloat(),"panel",[](Graphics&layer,F b){steel(layer,b);});
     else if(tab==2&&r.getHeight()==575){
       style.parts.inset(g,r.toFloat(),5);
       g.setGradientFill(ColourGradient(chromeColour(c==face?ccd::chrome::tone(0x28282a,0x263342,0xf7deb8):ccd::chrome::tone(0x19191b,0x17212c,0xe1bf95)),r.getX(),146.f,bg,r.getX()+65.f,534.f,false));
       g.fillRoundedRectangle(r.toFloat().reduced(1.5f),4);
     }else box(g,r,c);});}
 void text(R r,String str,float size=15,Colour c=ink,bool bold=false,int align=Justification::centredLeft){
   shapes.push_back([=,role=colourRole(c)](Graphics&g){label(g,r,str,size,role?*role:c,bold,align);});
 }
 void caption(int x,int y,int w,String s){text({x,y,w,24},s.toUpperCase(),13,muted,true);}
 TextButton& btn(R r,String s,std::function<void()> cb,bool on=false){
   auto& b=make<TextButton>(r);b.setButtonText(s);b.setToggleState(on,dontSendNotification);b.onClick=std::move(cb);return b;
 }
 ComboBox& combo(R r,StringArray opts,int sel,std::function<void(int)> cb){
   auto& c=make<ComboBox>(r);c.addItemList(opts,1);c.setSelectedItemIndex(sel,dontSendNotification);
   c.onChange=[&c,cb]{if(c.getSelectedItemIndex()>=0)cb(c.getSelectedItemIndex());};return c;
 }
 Slider& control(R r,String title,float& v,double lo,double hi,double step,double reset,String unit={},float mod=0,bool linear=false){
   text(r.removeFromTop(20),title,14,muted,true,Justification::centred);
   auto& s=make<Slider>(r);
   if(title.isNotEmpty())s.setTitle(title);
   s.setSliderStyle(linear?Slider::LinearVertical:Slider::RotaryHorizontalVerticalDrag);
   s.setTextBoxStyle(Slider::TextBoxBelow,false,r.getWidth(),20);
   s.setRange(lo,hi,step);s.setDoubleClickReturnValue(true,reset);
   s.setValue(v,dontSendNotification);s.setTextValueSuffix(unit);s.setScrollWheelEnabled(false);
   s.getProperties().set("mod",mod);
   s.setColour(Slider::trackColourId,amber);s.setColour(Slider::thumbColourId,ink);
   s.onValueChange=[this,&v,&s]{v=(float)s.getValue();p.commit();};return s;
 }
 void toggle(R r,String name,bool& v){
   btn(r,name,[this,&v]{v=!v;p.commit();refresh();},v);
 }
 void change(int t){tab=t;refresh();}
 bool hasProcessing()const{
   const auto& settings=p.settings;
   static const Strip clean;
   if(settings.master!=1||settings.rack.master!=clean)return true;
   for(int i=0;i<6;++i){
     const auto& b=settings.buses[i];
     if(b.gain!=1||b.pan||b.send||b.mute||b.solo||settings.rack.bus[i]!=clean)return true;
   }
   for(int i=0;i<128;++i){
     if(p.pads[i].name.isEmpty())continue;
     const auto& m=settings.pads[i];
     if(m.gain!=1||m.pan||m.send||m.mute||m.solo||m.tune||m.start||m.end!=1||m.reverse||
        m.fadeIn||m.fadeOut||m.decayMs||m.mode||expressionActive(m.feel)||settings.rack.pad[i]!=clean)return true;
   }
   return false;
 }
 float reflection=-1.f;
 void paint(Graphics&g)override{
   style.background(g);
   if(reflection>=0){
     for(float y:{1.f,773.f}){
       float x=(y==1?255.f:740.f)+reflection*65;
       ColourGradient stripe(Colours::transparentBlack,x,y,Colours::transparentBlack,x+112.f,y,false);
       stripe.addColour(.48,ink.withAlpha(.26f));stripe.addColour(.54,ink.withAlpha(.35f));
       g.setGradientFill(stripe);g.fillRect(x,y,112.f,6.f);
     }
   }
   if(!g.clipRegionIntersects({0,8,W,764}))return;
if(!ccd::chrome::theme){
   for(int i=0;i<7;++i){int h=std::array<int,7>{12,22,32,20,27,15,8}[i];box(g,{24+i*5,32-h/2,3,h},ink,1);}
   label(g,{62,3,119,37},"CCD v2",29,ink,true);
   label(g,{63,34,128,21},p.keyboard?tr("KEYS"):p.roles.enabled?tr("ROLE MAP"):tr("DIRECT"),12,p.roles.enabled&&!p.keyboard?mint:muted,true);
   auto changed=hasProcessing();
   label(g,{804,7,202,18},changed?tr("PROCESSED"):tr("ORIGINAL"),12,changed?amber:mint,true);
   label(g,{804,23,204,32},validDevice(p.loaded)?p.devices[p.loaded].name:tr("No kit loaded"),17,ink,true);
   for(int c=0;c<2;++c)for(int i=0;i<13;++i){
     auto active=Decibels::gainToDecibels(meter[c],-60.f)>-60.f+5.f*i;
     auto tone=i<4?chromeColour(0x646467):i<8?ink:i<11?chromeColour(ccd::chrome::tone(0xff203d,0x76efff,0xffaf26)):chromeColour(ccd::chrome::tone(0x990724,0xc5ffff,0xa64609));
     box(g,{1014+i*7,14+c*10,5,8},active?tone:chromeColour(0x353538),2);
     if(active&&i==12){g.setColour(ink);g.fillRect(1101,14+c*10,1,8);}
   }
   label(g,{1005,34,104,23},String(p.transportTempo.load(),1)+" BPM",15,amber,true,Justification::centred);
}else {
   g.setColour(ink);g.setFont(Font(FontOptions(solar?"Georgia":"Segoe UI",solar?26.f:25.f,solar?Font::italic:Font::bold)));
   g.drawText("CCD v2",28,9,115,30,Justification::centredLeft);
   label(g,{29,36,99,19},solar?"S O L A R   T A P E":"G L A C I E R",12,amber,true);
   label(g,{124,11,67,20},p.keyboard?"KEYS":p.roles.enabled?"ROLE MAP":"DIRECT",11,muted,true);
   label(g,{124,35,67,18},hasProcessing()?"PROCESSED":"ORIGINAL",10.5f,muted,true);
   if(solar){
     label(g,{800,10,134,21},validDevice(p.loaded)?p.devices[p.loaded].name:"No kit loaded",14,ink,true);
     box(g,{801,33,125,23},chromeColour(0x2a160c),3);
     label(g,{801,33,125,23},String(p.transportTempo.load(),1)+" BPM",16,chromeColour(0xffb438),true,Justification::centred);
     vu(g,936,meter[0],0);vu(g,1023,meter[1],1);
   }else{
     box(g,{800,12,305,44},chromeColour(0x060e15),3);
     label(g,{809,13,189,19},validDevice(p.loaded)?p.devices[p.loaded].name:"No kit loaded",14,ink,true);
     for(int c=0;c<2;++c)for(int i=0;i<30;++i){
       auto active=Decibels::gainToDecibels(meter[c],-60.f)>-60.f+2.f*i;
       box(g,{810+i*6,35+c*8,4,5},active?(i<26?amber:ink):chromeColour(0x20343e),1);
     }
     label(g,{991,12,113,44},String(p.transportTempo.load(),1)+" BPM",20,amber,true,Justification::centred);
   }
}
   for(auto& draw:shapes)draw(g);
   auto progress=p.progress.load();
   if(progress>0&&progress<1)box(g,{12,H-33,(int)((W-24)*progress),2},amber,1);
   label(g,{32,H-36,540,28},p.status,14,muted);
   const auto used=p.cacheUsedBytes.load();
   const auto summary=tr("Cache ")+String(used/1048576.,1)+" / "+String(p.budgetMB)+tr(" MiB   ·   ")+(p.stream?tr("Stream"):tr("RAM"))+"   ·   "+JucePlugin_VersionString;
   label(g,{780,H-36,427,28},summary,14,used>int64(p.budgetMB)*1048576?amber:mint,true,Justification::centredRight);
 }
 void rebuild(){
   roleRows.list.setVisible(false);clipSearch.setVisible(false);hideClipExtras();
   candidates.list.setVisible(false);
   release();pads=nullptr;morphSlider=nullptr;macroKnobs.fill(nullptr);wetKnobs.fill(nullptr);beatGrid=nullptr;stepKnobs.fill(nullptr);items.clear();shapes.clear();
   if(tab!=7){presetRows.list.setVisible(false);presetSearch.setVisible(false);}
   if(tab!=0){machines.list.setVisible(false);sounds.list.setVisible(false);deviceQuery.setVisible(false);soundQuery.setVisible(false);}
   revision=p.revision;
   if(device!=p.browsing){device=p.browsing;sound=-1;cat=String();soundQuery.clear();}
   if(!validSound(sound))sound=p.sounds.empty()?-1:0;
   StringArray tabs{tr("Kit"),tr("Editor"),tr("Mixer"),tr("Effects"),tr("Modulation"),tr("Presets"),tr("Sequencer")};
   for(int i=0;i<tabs.size();++i){int t=i>=5?i+2:i;btn({194+i*85,14,83,37},tabs[i],[this,t]{change(t);},tab==t);}
   transportBtn=&btn({1111,9,119,47},{},[this]{toggleTransport();});
   transportBtn->setTitle(tr("CCD Playback"));
   updateTransport();
   if(tab==0)kit();else if(tab==1)edit();else if(tab==2)mixer();else if(tab==5||tab==6)properties();else if(tab==7)presetsPage();else if(tab==8){if(clipScreen&&extrasOpen)clipExtras();else if(clipScreen)clipPanel();else beatsPage();}else rack();
   repaint();
 }
 void wireRows(){
   machines.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validDevice(i))return;
     auto& d=p.devices[i];
     if(selected)keyFace(g,r.toFloat().reduced(2),true);
     label(g,r.withTrimmedLeft(10).withTrimmedRight(44).withHeight(23),d.alias.isEmpty()?d.name:d.alias,15,ink,true);
     label(g,r.withTrimmedLeft(10).withTrimmedTop(21),d.make+"   /   "+d.family,12,muted);
     label(g,r.removeFromRight(43).reduced(4,0),String(d.count),14,d.favourite?amber:muted,true,Justification::centredRight);
   };
   machines.clicked=[this](int i){if(validDevice(i)&&i!=p.browsing){if(link)p.loadDevice(i);else p.browse(i);refresh();}};
   machines.loaded=[this](int i){if(validDevice(i))p.loadDevice(i);};
   sounds.list.setRowHeight(58);sounds.list.setMultipleSelectionEnabled(true);
   sounds.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validSound(i))return;
     auto& s=p.sounds[i];
     if(selected)smoke(g,r);
     g.setColour(ink);g.fillRect(1,6,3,r.getHeight()-12);
     label(g,{10,1,r.getWidth()-88,21},s.name,15,ink,true);
     for(int k=0;k<64;++k){int h=jlimit(1,18,(int)(s.wave[k]*18));g.setColour(hue(s.category));g.fillRect(r.getWidth()-71+k,12-h/2,1,h);}
     label(g,{10,20,r.getWidth()-15,18},category(s.category)+"   "+String(s.seconds,2)+tr(" s   ")+String(s.peakDb,1)+" dB   "+String(s.loudness,1)+" LU   "+noteName(s.root),12,muted);
     label(g,{10,37,r.getWidth()-15,18},(s.warning.isNotEmpty()?s.warning+"   ":String())+(s.group.isEmpty()?s.folder:s.group),12,selected?ink:muted);
   };
   sounds.clicked=[this](int i){if(validSound(i)){sound=i;p.audition(i);}};
   sounds.loaded=[this](int i){
     if(!validSound(i))return;
     if(variantView())applyVariant(i);else p.assign(note,i);
   };
   sounds.drag=[this]{return var("ccd:sound:"+String(sound));};
 }
 void filterMachines(){
   machines.ids.clear();
   auto q=deviceQuery.getText().trim();
   auto add=[&](int i){
     if(!validDevice(i))return;
     auto& d=p.devices[i];
     if(favourites&&!d.favourite)return;
     if(stars>d.rating||(!kind.isEmpty()&&kind!=d.type))return;
     if(decade.isNotEmpty()&&d.decade!=decade.getIntValue())return;
     if(sizeFilter=="1"&&d.count!=1)return;
     if(sizeFilter==tr("2–16")&&(d.count<2||d.count>16))return;
     if(sizeFilter==tr("17–128")&&(d.count<17||d.count>128))return;
     if(sizeFilter=="129+"&&d.count<=128)return;
     if((d.name+" "+d.alias+" "+d.make+" "+d.tags+" "+d.family).containsIgnoreCase(q)||q.isEmpty())machines.ids.push_back(i);
   };
   if(recent){for(auto i:p.recent)add(i);}
   else{
     for(int i=0;i<(int)p.devices.size();++i)add(i);
     std::stable_sort(machines.ids.begin(),machines.ids.end(),[this](int a,int b){
       auto& l=p.devices[a];auto& r=p.devices[b];
       if(l.make!=r.make)return l.make<r.make;
       if(l.family!=r.family)return l.family<r.family;
       return l.name.compareNatural(r.name)<0;
     });
   }
   machines.refresh(p.browsing);
 }
 void filterSounds(){
   sounds.ids.clear();auto q=soundQuery.getText().trim();
   for(int i=0;i<(int)p.sounds.size();++i){
     auto& s=p.sounds[i];
     if(cat.isNotEmpty()&&cat!=s.category)continue;
     if(q.isEmpty()||(s.name+" "+s.group+" "+s.category+" "+category(s.category)).containsIgnoreCase(q))sounds.ids.push_back(i);
   }
   std::stable_sort(sounds.ids.begin(),sounds.ids.end(),[this](int a,int b){
     auto& l=p.sounds[a];auto& r=p.sounds[b];
     if(sortBy=="1")return l.seconds<r.seconds;
     if(sortBy=="2")return l.peakDb>r.peakDb;
     if(sortBy=="3")return l.loudness>r.loudness;
     if(l.group!=r.group)return l.group<r.group;
     return l.name.compareNatural(r.name)<0;
   });
   sounds.refresh(sound);
 }
 void fileDialog(bool image){
   if(image&&!validDevice(p.browsing))return;
   auto i=p.browsing;
   chooser=std::make_unique<FileChooser>(image?tr("Device Photo"):tr("Sample Library Root"),image?File():p.rootFolder(),image?"*.jpg;*.jpeg;*.png":"*");
   chooser->launchAsync(FileBrowserComponent::openMode|(image?FileBrowserComponent::canSelectFiles:FileBrowserComponent::canSelectDirectories),
    [safe=Component::SafePointer<Board>(this),i,image](const FileChooser& fc){
      auto f=fc.getResult();if(!safe||!f.exists())return;
      if(image&&safe->validDevice(i)){safe->p.devices[i].photo=f.getFullPathName();safe->p.updateDevice(i);}
      else if(!image)safe->p.chooseLibrary(f);
      safe->refresh();
    });
 }
 void kit(){
   if(variantView()){variantPanel();return;}
   showVariants=false;
   area({12,76,290,664});area({312,76,592,664});area({914,76,314,664});
   text({24,85,162,24},tr("Devices   /   ")+String(p.devices.size()),14,ink,true);
   btn({184,82,106,32},tr("Folder…"),[this]{fileDialog(false);});
   place(deviceQuery,{24,122,266,34});
   StringArray types{tr("All Types")},decades{tr("Decade")};
   for(auto& d:p.devices){
     if(d.type.isNotEmpty())types.addIfNotAlreadyThere(d.type);
     if(d.decade)decades.addIfNotAlreadyThere(String(d.decade));
   }
   StringArray displayed;for(auto& t:types)displayed.add(typeLabel(t));
   combo({24,163,105,30},displayed,jmax(0,types.indexOf(kind)),[this,types](int i){kind=i?types[i]:String();filterMachines();});
   combo({134,163,77,30},decades,jmax(0,decades.indexOf(decade)),[this,decades](int i){decade=i?decades[i]:String();filterMachines();});
   StringArray sizes{tr("Sounds"),"1",tr("2–16"),tr("17–128"),"129+"};
   combo({216,163,74,30},sizes,jmax(0,sizes.indexOf(sizeFilter)),[this,sizes](int i){sizeFilter=i?sizes[i]:String();filterMachines();});
   btn({24,198,98,29},tr("Favorites"),[this]{favourites=!favourites;refresh();},favourites);
   btn({126,198,88,29},tr("Recent"),[this]{recent=!recent;refresh();},recent);
   combo({218,198,72,29},{tr("★"),tr("★ 1+"),tr("★ 2+"),tr("★ 3+"),tr("★ 4+"),tr("★ 5")},stars,[this](int i){stars=i;filterMachines();});
   place(machines.list,{24,234,266,456});filterMachines();
   btn({24,698,160,32},tr("Load on Select"),[this]{link=!link;refresh();},link);
   btn({188,698,102,32},tr("Rescan"),[this]{p.rescan();});
   auto name=validDevice(p.browsing)?p.devices[p.browsing].name:tr("Select a device");
   text({331,87,395,36},name,23,ink,true);
   text({331,121,380,23},tr("Library   /   ")+String((int)p.sounds.size())+(p.sounds.size()==1?" sound":" sounds"),14,muted);
   btn({331,153,129,34},tr("Load"),[this]{if(validDevice(p.browsing))p.loadDevice(p.browsing);},true);
   btn({466,153,55,34},"A/B",[this]{p.compare();});
   if(validDevice(p.browsing)){
     auto& d=p.devices[p.browsing];
     btn({526,153,42,34},tr("★"),[this]{auto& m=p.devices[p.browsing];m.favourite=!m.favourite;p.updateDevice(p.browsing);refresh();},d.favourite);
     combo({573,153,70,34},{tr("—"),tr("1 ★"),tr("2 ★"),tr("3 ★"),tr("4 ★"),tr("5 ★")},d.rating,[this](int v){p.devices[p.browsing].rating=v;p.updateDevice(p.browsing);refresh();});
     photo.update(d.name,d.photo);
     if(photo.image.isValid())shapes.push_back([this](Graphics&g){style.parts.cached(g,F(721,70,170,134),"photoGlow",[](Graphics&gg,F r){halo(gg,r.reduced(31,13),chromeColour(ccd::chrome::tone(0x720416,0x147688,0x874315)));});g.setOpacity(1);g.drawImageWithin(photo.image,724,84,165,108,RectanglePlacement::centred);});
     else{
       area({724,84,165,108},bg);
       shapes.push_back([](Graphics&g){
         metal(g,{739,102,135,72},face,3);
         box(g,{747,110,43,14},mint.darker(.48f),2);
         for(int i=0;i<5;++i){g.setColour(faint);g.fillEllipse(799.f+i*13,112.f,9.f,9.f);}
         for(int i=0;i<16;++i)box(g,{747+i%8*15,133+i/8*17,12,13},i%4==0?amber:muted,2);
       });
     }
   }
   btn({648,153,68,34},tr("Photo"),[this]{fileDialog(true);});
   roleSwitch();
   const bool rolesVisible=showRoles&&!p.keyboard;
   btn({326,204,58,31},tr("Pads"),[this]{map=false;showRoles=false;refresh();},!map&&!rolesVisible);
   btn({387,204,62,31},tr("Map"),[this]{map=true;showRoles=false;refresh();},map&&!rolesVisible);
   btn({452,204,62,31},tr("Roles"),[this]{showRoles=true;refresh();},rolesVisible).setEnabled(!p.keyboard);
   if(p.roles.enabled&&!p.keyboard&&rolesVisible){
     btn({518,204,103,31},tr("Auto Kit"),[this]{if(!p.autoKit)p.useAutoKit(true);refresh();},p.autoKit);
     btn({624,204,143,31},tr("Device Layout"),[this]{if(p.autoKit)p.useAutoKit(false);refresh();},!p.autoKit);
   }else if(p.usingAutoKit()){
     btn({518,204,249,31},tr("Auto Kit   /   Back to Roles"),[this]{showRoles=true;refresh();},true);
   }else{
     StringArray banks;
     for(int i=0;i<jmax(1,p.banks);++i)banks.add(tr("Bank ")+String(i+1));
     combo({518,204,99,31},banks,p.bank,[this](int i){p.setBank(i);});
     combo({622,204,145,31},{tr("All Variations"),tr("Round Robin"),tr("Random"),tr("Velocity Layers")},p.variantMode,[this](int i){p.setVariants(i);});
   }
   btn({772,204,118,31},tr("Keys"),[this]{if(validSound(sound))p.setKeyboard(!(p.keyboard&&p.loaded==p.browsing&&p.keyboardSound==sound),sound);},p.keyboard);
   if(rolesVisible){rolePanel();return;}
   pads=&make<Surface>({326,246,564,396});
   pads->setTitle(tr("Pads — Drop a WAV from Explorer"));
   pads->draw=[this](Graphics&g){
     for(int i=0;i<(map?128:16);++i){
       int n=map?i:page*16+i;
       auto r=cell(i).reduced(map?1:4);
       auto& s=p.pads[n];bool full=s.name.isNotEmpty();
       auto c=chrome::theme?chromeColour(solar?0xffdda9:0xb4d5e0):muted;
       bool selected=n==note;
       if(!g.clipRegionIntersects(r.expanded(7)))continue;
       if(!map)style.parts.shadow(g,r.toFloat(),6,held==n);
       keyFace(g,r.toFloat(),false,held==n,r.contains(pads->hovered),true);
       if(selected&&map){g.setColour(amber);g.drawRoundedRectangle(r.toFloat(),2,1.3f);}
       if(solar&&!map&&full){g.setColour(chromeColour(0xe6770c));g.fillRect(r.getX()+5,r.getBottom(),r.getWidth()-10,1);}
       if(full)hitLight(g,r.toFloat(),jlimit(0.f,1.f,lights[n]));
if(!ccd::chrome::theme){
       if(map){
         label(g,r.reduced(3,0).withWidth(22),String(n),11,c,true);
         label(g,r.withTrimmedLeft(25),s.name,11,ink);
       }else{
         box(g,{r.getX()+11,r.getY()+12,24,4},selected?chromeColour(0xff5058):chromeColour(0x929295),2);
         label(g,r.reduced(10,4).removeFromTop(20),noteName(n)+"   "+String(n),13,muted,true,Justification::centredRight);
         label(g,r.reduced(10,0),full?s.name:"+",17,ink,true);
         label(g,r.reduced(10,8).removeFromBottom(19),full?category(s.category):tr("Empty"),14,ink);
       }
}else {
       if(map){
         label(g,r.reduced(3,0).withWidth(22),String(n),11,c,true);
         label(g,r.withTrimmedLeft(25),s.name,11,c);
       }else{
         auto mark=chromeColour(solar?0xffb142:0x83f8ff);
         auto padInk=chromeColour(solar?0xffedd7:0xe6f8ff);
         int x=r.getX()+11,y=r.getY()+11;
         if(selected){g.setColour(mark.withAlpha(.18f));g.fillRoundedRectangle(float(x-3),float(y-3),13.f,13.f,3);}
         box(g,{x,y,7,7},selected?mark:mark.withAlpha(full?.55f:.15f),solar?3.5f:1.f);
         label(g,r.reduced(10,4).removeFromTop(20),noteName(n)+"   "+String(n),13,c,true,Justification::centredRight);
         label(g,r.reduced(10,0),full?s.name:"+",17,padInk,true);
         label(g,r.reduced(10,8).removeFromBottom(19),full?category(s.category):tr("Empty"),14,padInk);
       }
}
     }
   };
   pads->down=[this](const MouseEvent&e){
     int n=at(e.getPosition());if(n<0)return;note=n;
     if(e.getNumberOfClicks()>1){change(1);return;}
     held=n;p.hit(n);pads->repaint();
   };
   pads->up=[this](const MouseEvent&){release();if(pads)pads->repaint();};
   pads->move=[this](const MouseEvent&e){if(!isDragAndDropActive()&&e.getDistanceFromDragStart()>5)startDragging("ccd:pad:"+String(note),pads);};
   pads->drop=[this](String what,Point<int> xy){
     int n=at(xy);if(n<0)return;
     if(what.startsWith("ccd:pad:"))p.swapPads(what.fromLastOccurrenceOf(":",false,false).getIntValue(),n);
     else if(what.startsWith("ccd:sound:"))assignSelected(n);
     note=n;refresh();
   };
   for(int i=0;i<8;++i)btn({326+i*71,649,66,29},String(i*16)+tr("–")+String(i*16+15),[this,i]{map=false;page=i;refresh();},!map&&i==page);
   btn({326,691,153,37},tr("Pad Editor"),[this]{change(1);});
   btn({485,691,108,37},tr("Clear"),[this]{p.clearPad(note);});
   btn({599,691,125,37},tr("Assign to Pad"),[this]{assignSelected(note);});
   btn({730,691,159,37},tr("Settings"),[this]{change(5);});
   soundQuery.setTextToShowWhenEmpty(tr("Search sounds   /   Drag to pad"),muted);
   place(soundQuery,{926,122,290,34});
   StringArray cats{tr("All Categories")};
   for(auto& k:categories)cats.add(category(k));
   combo({926,163,158,30},cats,categories.indexOf(cat)+1,[this](int i){cat=i?categories[i-1]:String();filterSounds();});
   combo({1089,163,127,30},{tr("Group"),tr("Duration"),tr("Peak"),tr("Loudness")},sortBy.getIntValue(),[this](int i){sortBy=String(i);filterSounds();});
   place(sounds.list,{926,200,290,450});filterSounds();
   text({926,654,96,32},tr("Preview"),14,muted,true);
   auto& monitor=make<Slider>({1018,654,198,32});
   monitor.setTitle(tr("Preview Level"));monitor.setRange(0,100,1);
   monitor.setTextBoxStyle(Slider::TextBoxRight,false,58,24);monitor.setTextValueSuffix(" %");
   monitor.setValue(p.previewLevel.load()*100,dontSendNotification);
   monitor.onValueChange=[this,&monitor]{p.previewLevel=float(monitor.getValue()*.01);};
   btn({926,697,290,32},tr("Sound Category and Properties"),[this]{if(validSound(sound))change(6);});
 }
 void assignSelected(int n){
   auto selected=sounds.list.getSelectedRows();
   if(selected.isEmpty()){if(validSound(sound))p.assign(n,sound);return;}
   std::vector<int> chosen;
   for(int i=0;i<selected.size();++i)if(isPositiveAndBelow(selected[i],sounds.getNumRows()))chosen.push_back(sounds.ids[selected[i]]);
   for(auto i:chosen){if(n>=128)break;p.assign(n++,i);}
 }
 R cell(int i)const{return map?R(i%8*70,i/8*24,70,24):R(i%4*141,(3-i/4)*99,141,99);}
 int at(Point<int>xy)const{for(int i=0;i<(map?128:16);++i)if(cell(i).contains(xy))return map?i:page*16+i;return -1;}
 void properties(){
   area({14,80,1212,656});btn({39,99,150,34},tr("Back to Kit"),[this]{change(0);});
   bool isSound=tab==6;
   text({226,91,760,49},isSound?tr("Sound Properties"):tr("Device Profile and Settings"),26,ink,true);
   if(!isSound){
     caption(40,166,300,tr("Memory Limit"));
     StringArray limits{"256","512","1024","2048","4096","8192","12288","16384","24576"};
     combo({40,197,158,35},limits,limits.indexOf(String(p.budgetMB)),[this,limits](int i){p.memory(limits[i].getIntValue(),p.stream);});
     text({206,197,55,35},tr("MB"));
     btn({270,197,184,35},tr("Disk Streaming"),[this]{p.memory(p.budgetMB,!p.stream);refresh();},p.stream);
     caption(500,166,200,tr("Polyphony"));
     StringArray v{"8","16","32","48","64","96","128"};
     combo({500,197,136,35},v,v.indexOf(String(p.settings.voices)),[this,v](int i){p.settings.voices=v[i].getIntValue();p.commit();});
     toggle({678,197,218,35},tr("Keep FX Tails"),p.settings.rack.keepTails);
     text({40,245,1140,35},p.rootFolder().getFullPathName(),16,muted);
   }
   if(!validDevice(device)||(isSound&&!validSound(sound)))return;
   auto editField=[this](int x,int y,String title,String value){
     caption(x,y,333,title);
     auto& field=make<TextEditor>({x,y+27,332,36});field.setFont(font(17));field.setText(value,false);return &field;
   };
   if(!isSound){
     auto& d=p.devices[device];
     text({40,295,1130,40},d.name,22,amber,true);
     auto* alias=editField(40,355,tr("Display Name"),d.alias);
     auto* maker=editField(414,355,tr("Manufacturer"),d.make);
     auto* family=editField(785,355,tr("Family"),d.family);
     auto* tags=editField(40,449,tr("Tags"),d.tags);
     caption(414,449,333,tr("Device Type"));
     auto* type=&combo({414,476,332,36},typeNames,jmax(0,typeIds.indexOf(d.type)),[](int){});
     auto* year=editField(785,449,tr("Decade"),d.decade?String(d.decade):String());
     btn({40,558,232,42},tr("Save Profile"),[=,this]{
       if(!validDevice(device))return;
       auto& model=p.devices[device];
       model.alias=alias->getText();model.make=maker->getText();model.family=family->getText();model.tags=tags->getText();
       model.type=typeIds[type->getSelectedItemIndex()];model.decade=year->getText().getIntValue()/10*10;
       p.updateDevice(device);change(0);
     },true);
     btn({282,558,230,42},tr("Reset Profile"),[this]{
       if(device==p.loaded){p.presets().resetMachine();change(0);}
     }).setEnabled(device==p.loaded);
     if(device!=p.loaded)text({524,558,620,42},tr("Load the device as a kit to reset its profile"),15,muted);
   }else{
     auto& s=p.sounds[sound];
     text({40,158,1120,35},s.path,18,muted);
     auto* name=editField(40,216,tr("Name"),s.name);
     auto* root=editField(414,216,tr("MIDI Root Note"),String(s.root));
     auto* mute=editField(785,216,tr("Choke Group"),String(s.choke));
     auto* gain=editField(40,307,tr("Gain, dB"),String(Decibels::gainToDecibels(s.gain),3));
     auto* midi=editField(414,307,tr("MIDI Note   /   –1 for Auto"),String(s.note));
     StringArray names;for(auto& c:categories)names.add(category(c));
     caption(785,307,330,tr("Category"));
     auto* type=&combo({785,334,332,36},names,categories.indexOf(s.category),[](int){});
     text({40,407,1120,36},s.warning,17,amber);
     auto selected=sounds.list.getSelectedRows();
     bool multi=selected.size()>1;
     btn({40,502,306,42},multi?tr("Set Category for Selection"):tr("Save Properties"),[=,this]{
       if(!validSound(sound))return;
       if(multi){
         for(int k=0;k<selected.size();++k)if(isPositiveAndBelow(selected[k],sounds.getNumRows())){
           auto ix=sounds.ids[selected[k]];
           if(validSound(ix)){p.sounds[ix].category=categories[type->getSelectedItemIndex()];p.updateSound(ix);}
         }
       }else{
         auto& model=p.sounds[sound];model.name=name->getText();model.root=jlimit(0,127,root->getText().getIntValue());
         model.note=jlimit(-1,127,midi->getText().getIntValue());model.choke=jlimit(0,127,mute->getText().getIntValue());
         model.gain=Decibels::decibelsToGain(jlimit(-80.f,12.f,gain->getText().replaceCharacter(',','.').getFloatValue()));
         model.category=categories[type->getSelectedItemIndex()];p.updateSound(sound);
       }
       change(0);
     },true);
   }
 }
 StringArray outputs(bool pad){
   StringArray a{pad?tr("Via Bus"):tr("Main")};for(int i=1;i<16;++i)a.add(tr("Output ")+String(i+1));return a;
 }
 StringArray padNames(){
   StringArray names;
   for(int i=0;i<128;++i)names.add(String(i)+"   "+noteName(i)+"   "+p.pads[i].name);
   return names;
 }
 void edit(){
   area({12,76,1216,662});
   caption(36,101,110,tr("Pad"));
   combo({104,96,358,37},padNames(),note,[this](int i){note=i;page=i/16;refresh();}).setTitle(tr("Selected MIDI Pad"));
   auto& m=p.settings.pads[note];auto& s=p.pads[note];
   auto& hit=btn({477,96,139,37},tr("Preview"),[]{});
   hit.onStateChange=[this,&hit]{if(hit.isDown()){held=note;p.hit(note,dynamics?previewVelocity/127.f:1.f);}else release();};
   hit.setEnabled(s.name.isNotEmpty());hit.setTitle(tr("Preview Selected Pad"));
   hit.setTooltip(tr("Hold to audition. Set preview velocity under Dynamics."));
   btn({633,96,142,37},tr("Sample"),[this]{dynamics=false;refresh();},!dynamics);
   btn({780,96,147,37},tr("Dynamics"),[this]{dynamics=true;refresh();},dynamics);
   btn({952,96,117,37},tr("Effects"),[this]{target=note;change(3);});
   btn({1080,96,123,37},tr("Reset Pad"),[this]{
     auto& m=p.settings.pads[note];int bus=m.bus;
     m=Pad();m.bus=bus;m.root=p.pads[note].root;m.choke=p.pads[note].choke;
     p.settings.rack.pad[note]=Strip();p.commit();refresh();
   });
   if(dynamics){expressionPanel();return;}
   auto& wave=make<Surface>({36,153,1167,183});
   wave.draw=[this](Graphics&g){
     auto& snd=p.pads[note];auto& v=p.settings.pads[note];
     style.parts.inset(g,F(0,0,1167,183),5);
     g.setColour(chromeColour(ccd::chrome::tone(0x26171b,0x133a4a,0x4b2b13)));for(int x=8;x<1160;x+=72)g.drawVerticalLine(x,28,173);
     for(int y=30;y<=150;y+=30)g.drawHorizontalLine(y,8,1160);
     g.setGradientFill(ColourGradient(chromeColour(0x27272b).withAlpha(.38f),0,0,Colours::transparentBlack,87,120,false));g.fillRoundedRectangle(2,2,1163,179,4);
     for(int i=0;i<64;++i){
       auto a=(int)(snd.wave[v.reverse?63-i:i]*64);
       box(g,{8+18*i,90-a,16,2*a+1},i/64.f<v.start||i/64.f>v.end?edge:chromeColour(ccd::chrome::tone(0xff304f,0x6af6ff,0xff9b14)),1);
     }
     g.setColour(solar?Colours::white:ink);g.drawVerticalLine(8+int(1152*v.start),10,172);g.drawVerticalLine(8+int(1152*v.end),10,172);
     label(g,{20,5,1110,25},snd.folder+"   /   "+snd.name,15,solar?Colours::white:ink,true);
   };
   text({36,344,1120,32},s.name.isEmpty()?tr("Empty pad. Drag a sound onto this pad in Kit."):category(s.category)+"    /    "+String(s.seconds,3)+tr(" s    /    Peak ")+String(s.peakDb,2)+tr(" dB    /    ")+s.warning,15,muted);
   control({39,394,112,144},tr("Level"),m.gain,0,2,.001,1);
   control({157,394,112,144},tr("Pan"),m.pan,-1,1,.01,0);
   control({275,394,112,144},tr("Tune"),m.tune,-36,36,.01,0,tr(" st"));
   auto& begin=control({393,394,112,144},tr("Start"),m.start,0,.999,.001,0);
   auto& end=control({511,394,112,144},tr("End"),m.end,.001,1,.001,1);
   begin.onValueChange=[this,&m,&wave,&begin]{m.start=jmin(m.end-.001f,(float)begin.getValue());begin.setValue(m.start,dontSendNotification);p.commit();wave.repaint();};
   end.onValueChange=[this,&m,&wave,&end]{m.end=jmax(m.start+.001f,(float)end.getValue());end.setValue(m.end,dontSendNotification);p.commit();wave.repaint();};
   control({629,394,112,144},tr("Attack"),m.fadeIn,0,1000,.1,0,tr(" ms"));
   control({747,394,112,144},tr("Release"),m.fadeOut,0,3000,.1,0,tr(" ms"));
   auto& decay=control({865,394,112,144},tr("Decay"),m.decayMs,0,8000,1,0,tr(" ms"));
   decay.setSkewFactorFromMidPoint(450);
   decay.setTooltip(tr("Time to drop 60 dB after attack. Set to 0 to disable. Release controls the fade at the sample end."));
   toggle({993,406,196,36},tr("Reverse"),m.reverse);toggle({993,450,110,36},tr("Mute"),m.mute);toggle({1108,450,81,36},tr("Solo"),m.solo);
   StringArray groups{tr("None")},roots;for(int i=0;i<128;++i){if(i)groups.add(String(i));roots.add(noteName(i)+"   "+String(i));}
   auto option=[this](int x,String name,const StringArray& entries,int& field){
     caption(x,581,200,name);combo({x,612,205,36},entries,field,[this,&field](int i){field=i;p.commit();}).setTitle(name);
   };
   option(40,tr("Playback"),{tr("One Shot"),tr("Gate"),tr("Loop")},m.mode);
   option(275,tr("Choke Group"),groups,m.choke);option(508,tr("Root Note"),roots,m.root);
   option(741,tr("Bus"),buses,m.bus);option(974,tr("Output"),outputs(true),m.output);
   text({40,675,1090,32},tr("Open Dynamics to adjust velocity response and shape the tone."),15,muted);
 }
 int mixPage=0;
 void mixer(){
   area({12,76,1216,662});
   std::vector<int> channels;
   if(!busOnly)for(int i=0;i<128;++i)if(p.pads[i].name.isNotEmpty())channels.push_back(i);
   for(int i=128;i<134;++i)channels.push_back(i);
   int last=((int)channels.size()-1)/10;mixPage=jlimit(0,last,mixPage);
   btn({25,93,136,34},tr("Buses Only"),[this]{busOnly=!busOnly;mixPage=0;refresh();},busOnly);
   text({187,93,680,34},tr("Pads  →  Buses  →  Master     /     Sends A & B  →  Returns  →  Master"),16,muted,true);
   btn({871,93,45,34},tr("‹"),[this]{--mixPage;refresh();});
   text({916,93,102,34},String(mixPage+1)+" / "+String(last+1),16,ink,true,Justification::centred);
   btn({1018,93,45,34},tr("›"),[this]{++mixPage;refresh();});
   for(int j=0;j<10&&mixPage*10+j<(int)channels.size();++j){
     int i=channels[mixPage*10+j],x=26+j*106;
     bool pad=i<128;
     auto& b=pad?static_cast<Bus&>(p.settings.pads[i]):p.settings.buses[i-128];
     auto& strip=pad?p.settings.rack.pad[i]:p.settings.rack.bus[i-128];
     area({x,146,101,575},bg);
     auto tint=pad?hue(p.pads[i].category):mint;
     area({x+5,151,91,2},pad&&i==note?channelMark:edge);
     text({x+5,161,91,22},pad?noteName(i):tr("BUS"),12,pad&&i==note?tint:muted,true,Justification::centred);
     text({x+4,181,93,25},pad?p.pads[i].name:buses[i-128],14,ink,true,Justification::centred);
     control({x+4,214,92,93},tr("Pan"),b.pan,-1,1,.01,0);
     control({x+5,314,91,172},tr("Level"),b.gain,0,2,.001,1,{},0,true);
     toggle({x+6,492,42,29},"M",b.mute);toggle({x+52,492,42,29},"S",b.solo);
     control({x+3,531,46,87},"A",b.send,0,1,.01,0);
     control({x+51,531,46,87},"B",strip.send2,0,1,.01,0);
     combo({x+3,630,95,31},outputs(pad),b.output,[this,&b](int v){b.output=v;p.commit();});
     btn({x+4,672,93,32},"FX",[this,i]{target=i;change(3);});
   }
   area({1093,146,121,575},face);
   text({1095,165,117,34},tr("MASTER"),14,amber,true,Justification::centred);
   control({1102,216,103,265},tr("Level"),p.settings.master,0,2,.001,1,{},0,true);
   for(int i=0;i<3;++i)btn({1101,526+i*60,105,39},i==2?tr("Master FX"):tr("Return ")+(i?"B":"A"),[this,i]{target=134+i;change(3);});
 }
 Strip& current(){
   auto& rack=p.settings.rack;
   if(target<128)return rack.pad[target];
   if(target<134)return rack.bus[target-128];
   if(target<136)return rack.returns[target-134];
   return rack.master;
 }
 void wetControl(R r,Strip& strip,int id){
   auto* param=p.wetAutomation.parameter(target,id);
   const bool send=(target==134&&id==5)||(target==135&&id==6);
   auto& knob=control(r,send?tr("Return"):"Dry/Wet",strip.wet[id],0,100,.1,100," %");
   wetKnobs[id]=&knob;
   knob.setTitle(WetAutomation::title(target,id));
   knob.setValue(strip.wet[id]*100.,dontSendNotification);
   knob.onDragStart=[param]{if(param)param->beginChangeGesture();};
   knob.onDragEnd=[param]{if(param)param->endChangeGesture();};
   knob.onValueChange=[this,&knob,&strip,id,param]{
     const bool single=!knob.isMouseButtonDown();
     if(single&&param)param->beginChangeGesture();
     strip.wet[id]=(float)(knob.getValue()*.01);
     if(param)param->setValueNotifyingHost(strip.wet[id]);
     if(single&&param)param->endChangeGesture();
     p.commit();
   };
 }
 void rack(){
   auto& strip=current();auto& engine=p.settings.rack;
   auto divisions=[](String free,int max){
     StringArray items{free};
     for(int n=32;n>=max;n/=2){
       String name="1/"+String(n);
       items.add(name);items.add(name+tr(" Dotted"));items.add(name+tr(" Triplet"));
     }
     return items;
   };
   area({12,76,1216,662});
   caption(36,96,110,tr("Channel"));
   auto values=padNames();
   for(auto& b:buses)values.add(tr("Bus   /   ")+b);
   values.add(tr("Return A"));values.add(tr("Return B"));values.add(tr("Master"));
   combo({129,93,364,35},values,target,[this](int i){target=i;refresh();});
   btn({515,93,164,35},tr("Selected Pad"),[this]{target=note;refresh();});
   btn({689,93,125,35},tr("Master"),[this]{target=136;refresh();},target==136);
   btn({1016,93,183,35},tab==3?tr("Reset FX"):tr("Clear Routes"),[this,&strip]{
     if(tab==3){auto routes=strip.mods;float send=strip.send2;strip=Strip();strip.mods=routes;strip.send2=send;}
     else strip.mods={};
     p.commit();refresh();
   });
   auto depth=[&strip](int id){
     float d=0;for(auto& route:strip.mods)if(route.source&&route.target==id)d+=route.amount;return jlimit(-1.f,1.f,d);
   };
   if(tab==3){
     for(int i=0;i<2;++i){
       int x=36+i*400;area({x,152,385,162},bg);
       auto& f=strip.filters[i];
       caption(x+14,175,148,tr("Filter ")+(i?"B":"A"));
       combo({x+10,218,108,35},{tr("Off"),tr("Low Pass"),tr("High Pass"),tr("Band Pass"),tr("Notch")},f.type,[this,&f](int n){f.type=n;p.commit();});
       control({x+121,167,96,125},tr("Cutoff"),f.hz,20,20000,1,1000,tr(" Hz"),depth(2+i)).setSkewFactorFromMidPoint(1000);
       control({x+222,167,73,125},"Q",f.q,.3,12,.01,.707);
       wetControl({x+301,167,78,125},strip,7+i);
     }
     caption(856,161,274,tr("Filter Routing"));
     combo({856,199,296,36},{tr("Serial A → B"),tr("Parallel A + B")},strip.parallel?1:0,[this,&strip](int i){strip.parallel=i==1;p.commit();});
     btn({856,248,296,38},tr("Edit Modulation"),[this]{change(4);});
     caption(36,330,1100,tr("FX Chain    /    Drag headers to reorder"));
     if(target==134||target==135)
       text({731,327,464,29},tr("Return controls the wet signal only"),14,mint,true,Justification::centredRight);
     for(int i=0;i<7;++i){
       int fx=strip.order[i],x=36+i*167;
       area({x,368,157,196},bg);
       auto& header=make<Surface>({x+5,374,147,38});
       header.draw=[i,fx,&header](Graphics&g){
         metal(g,{0,0,147,38},header.hovered.x>=0?amber:face);
         label(g,{8,0,134,38},String(i+1)+"   "+effects[fx],14,ink,true);
       };
       header.move=[this,i,&header](const MouseEvent&e){if(e.getDistanceFromDragStart()>4&&!isDragAndDropActive())startDragging("ccd:fx:"+String(i),&header);};
       header.drop=[this,i,&strip](String what,Point<int>){
         if(!what.startsWith("ccd:fx:"))return;
         int from=what.fromLastOccurrenceOf(":",false,false).getIntValue();
         if(!isPositiveAndBelow(from,7))return;
         auto& order=strip.order;
         for(int k=from;k!=i;k+=(from<i?1:-1))std::swap(order[k],order[k+(from<i?1:-1)]);
         p.commit();refresh();
       };
       control({x+4,425,72,125},fx==3?tr("Drive"):tr("Amount"),strip.fx[fx],0,1,.01,0,{},depth(4+fx));
       wetControl({x+81,425,72,125},strip,fx);
     }
     toggle({822,93,186,35},tr("Keep Tails"),engine.keepTails);
     combo({36,564,206,25},divisions(tr("Delay · ms"),4),strip.delaySync,[this,&strip](int i){strip.delaySync=i;p.commit();refresh();})
       .setTitle(tr("Tempo-synced delay, up to 1500 ms"));
     toggle({250,564,228,25},tr("Dense Reverb"),strip.diffuse);
     toggle({486,564,345,25},tr("Compressor Gain Match"),strip.matchComp);
     toggle({839,564,356,25},tr("Saturation Gain Match"),strip.matchSat);
     control({36,591,110,127},tr("Room Size"),strip.roomSize,0,1,.01,.55);
     control({152,591,110,127},tr("Time"),strip.delayMs,5,1000,1,250,tr(" ms")).setEnabled(!strip.delaySync);
     control({268,587,110,127},tr("Feedback"),strip.feedback,0,.95,.01,.36);
     control({384,587,110,127},tr("Ping-Pong"),strip.ping,0,1,.01,0);
     control({500,587,112,127},tr("Reverb Gate"),strip.gateMs,0,2000,1,0,tr(" ms"));
     control({622,587,106,127},tr("Filter Sweep"),strip.sweep,0,1,.01,0);
     wetControl({733,587,103,127},strip,9);
     wetControl({968,587,103,127},strip,10);
     control({857,587,106,127},tr("Width"),strip.width,0,2,.01,1);
     control({1088,587,110,127},tr("Output"),strip.trim,0,2,.01,1);return;
   }
   auto modNames=sources;
   for(int i=0;i<8;++i){
     auto title=macroLabel(i);
     modNames.set(5+i,title);
     macroKnobs[i]=&control({32+i*100,149,92,111},{},engine.macros[i],0,1,.01,0);
     auto& name=make<Label>({32+i*100,143,92,24});
     name.setText(title,dontSendNotification);name.setFont(font(14,true));
     name.setJustificationType(Justification::centred);name.setEditable(false,true,false);
     name.setColour(Label::textColourId,muted);name.setColour(Label::backgroundColourId,bg);
     name.onTextChange=[this,i,&name]{p.presets().renameMacro(i,name.getText().trim().substring(0,30));};
   }
   combo({822,93,186,35},divisions(tr("LFO · Hz"),1),engine.lfoSync,[this,&engine](int i){engine.lfoSync=i;p.commit();refresh();})
     .setTitle(tr("LFO Sync"));
   control({846,149,100,111},"LFO",engine.lfoHz,.01,20,.01,1,tr(" Hz")).setEnabled(!engine.lfoSync);
   control({962,149,100,111},tr("Attack"),engine.attackMs,0,2000,1,0,tr(" ms"));
   control({1075,149,120,111},tr("Decay"),engine.decayMs,5,5000,1,350,tr(" ms"));
   caption(34,276,1170,tr("Drag a source onto a row below. Double-click a macro name to rename it."));
   for(int i=1;i<=12;++i){
     auto& tile=make<Surface>({34+(i-1)*98,309,94,34});
     tile.draw=[title=modNames[i]](Graphics&g){metal(g,{0,0,94,34},face,4);label(g,{5,0,84,34},title,14,mint,true,Justification::centred);};
     tile.move=[this,i,&tile](const MouseEvent&e){if(e.getDistanceFromDragStart()>3&&!isDragAndDropActive())startDragging("ccd:mod:"+String(i),&tile);};
   }
   StringArray dest{tr("Level"),tr("Pan"),tr("Cutoff A"),tr("Cutoff B")};dest.addArray(effects);
   caption(92,361,240,tr("Source"));caption(334,361,220,tr("Destination"));
   caption(588,361,250,tr("Depth"));caption(890,361,256,tr("Curve"));
   for(int j=0;j<6;++j){
     int i=modPage*6+j,y=391+j*46;
     auto& route=strip.mods[i];
     auto& row=make<Surface>({33,y,1167,41});
     row.draw=[i,&row](Graphics&g){
       box(g,{0,0,1167,41},row.hovered.x>=0?face:bg,3);
       label(g,{14,0,35,41},String(i+1),15,muted,true);
     };
     row.drop=[this,&route](String what,Point<int>){
       if(!what.startsWith("ccd:mod:"))return;
       route.source=what.fromLastOccurrenceOf(":",false,false).getIntValue();if(!route.amount)route.amount=.25f;
       p.commit();refresh();
     };
     combo({89,y+5,205,31},modNames,route.source,[this,&route](int v){route.source=v;p.commit();});
     combo({329,y+5,215,31},dest,route.target,[this,&route](int v){route.target=v;p.commit();});
     auto horizontal=[this,y](int x,float& v,double lo,double hi,double reset){
       auto& slider=make<Slider>({x,y+5,262,31});slider.setRange(lo,hi,.01);slider.setTextBoxStyle(Slider::TextBoxRight,false,60,28);
       slider.setValue(v,dontSendNotification);slider.setDoubleClickReturnValue(true,reset);
       slider.setColour(Slider::thumbColourId,mint);slider.setColour(Slider::trackColourId,mint.darker());
       slider.onValueChange=[this,&v,&slider]{v=(float)slider.getValue();p.commit();};
     };
     horizontal(573,route.amount,-1,1,0);horizontal(874,route.curve,.2,5,1);
     btn({1153,y+5,38,31},tr("×"),[this,&route]{route=ModRoute();p.commit();refresh();});
   }
   btn({35,685,120,33},tr("Routes 1–6"),[this]{modPage=0;refresh();},modPage==0);
   btn({166,685,120,33},tr("Routes 7–12"),[this]{modPage=1;refresh();},modPage==1);
 }
};
struct Editor final:AudioProcessorEditor{
 Board board;
 explicit Editor(Processor& p):AudioProcessorEditor(p),board(p){
   addAndMakeVisible(board);setResizable(true,true);setResizeLimits(868,546,1984,1248);
   if(auto* c=getConstrainer())c->setFixedAspectRatio(double(W)/H);
   setSize(W,H);
 }
 void paint(Graphics&g)override{g.fillAll(bg);}
 void resized()override{
   float ratio=jmin(getWidth()/float(W),getHeight()/float(H));
   if(ratio>0)board.setTransform(AffineTransform::scale(ratio).translated((getWidth()-W*ratio)*.5f,(getHeight()-H*ratio)*.5f));
 }
};
}
namespace ccd {
juce::AudioProcessorEditor* makeEditor(Processor& p){
 auto editor=std::make_unique<ui::Editor>(p);
 if(resourceCheckRequested())checkResources(editor->board);
 return editor.release();
}
}
