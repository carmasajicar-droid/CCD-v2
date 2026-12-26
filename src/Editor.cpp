#include "Processor.h"
#include "Presets.h"
#include "EditorStyle.h"
#include <algorithm>
#include <numeric>
namespace ccd::ui {
constexpr int W=1240,H=780;
const StringArray buses={tr("Бочка"),tr("Малый"),tr("Хэты"),tr("Томы"),tr("Перкуссия"),tr("Прочее")};
const StringArray categories={"Kick","Snare","Rim","Clap","Snap","Hat","ClosedHat","OpenHat","LowTom","Tom","HighTom","Cymbal","Cowbell","Clave","Conga","Bongo","Tambourine","Shaker","Maracas","Perc","Synth","Bass","Lead","Pad","FX","Other"};
const StringArray effects={tr("Эквалайзер"),tr("Компрессор"),tr("Транзиенты"),tr("Сатурация"),tr("Биткрашер"),tr("Реверберация"),tr("Задержка")};
const StringArray sources={tr("Выкл."),"LFO",tr("Огибающая"),tr("Сила удара"),tr("Случайно"),"M1","M2","M3","M4","M5","M6","M7","M8"};
String noteName(int n){return MidiMessage::getMidiNoteName(n,true,true,4);}
const StringArray typeIds{"Drums","Sampler","Synth","Percussion"};
const StringArray typeNames{tr("Ударные"),tr("Сэмплер"),tr("Синтезатор"),tr("Перкуссия")};
String typeLabel(String v){int i=typeIds.indexOf(v);return i>=0?typeNames[i]:v;}
String photoPath(const Device& d){
 if(d.photo.isNotEmpty()&&File::isAbsolutePath(d.photo)&&File(d.photo).existsAsFile())return d.photo;
#ifdef CCD_HOME
 auto directory=File(String::fromUTF8(CCD_HOME)).getChildFile("Photos");
 for(auto ext:{".jpg",".png",".jpeg"}){
   auto f=directory.getChildFile(d.name+ext);if(f.existsAsFile())return f.getFullPathName();
 }
#endif
 return {};
}
struct Board final:Component,DragAndDropContainer,FileDragAndDropTarget,Timer,AsyncUpdater{
 Processor& p;
 Style style;
 std::vector<std::unique_ptr<Component>> items;
 std::vector<std::function<void(Graphics&)>> shapes;
 std::unique_ptr<FileChooser> chooser;
 Rows machines,sounds;
 TextEditor deviceQuery,soundQuery;
 Image photo;
 String photoFile,kind,sizeFilter,decade,sortBy,cat;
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
   for(auto& s:names)if(File(s).hasFileExtension("mid;midi"))return true;
   return false;
 }
 void filesDropped(const StringArray& names,int,int)override{
   for(auto& s:names)if(File(s).hasFileExtension("mid;midi"))p.importMidi(File(s));
   clipDraft.clear();clipPage=0;tab=8;enterClips();
 }
 Board(Processor& processor):p(processor){
   setLookAndFeel(&style);setSize(W,H);
   for(auto* q:{&deviceQuery,&soundQuery}){
     q->setFont(font(16));q->setIndents(10,6);q->setTextToShowWhenEmpty(q==&deviceQuery?tr("Поиск по названию и тегам"):tr("Поиск звука или группы"),muted);
     q->onTextChange=[this,q]{if(q==&deviceQuery)filterMachines();else filterSounds();};
   }
   wireRows();wireRoles();wireVariants();wireClips();wireClipExtras();wirePresets();rebuild();startTimerHz(30);
 }
 ~Board()override{stopTimer();cancelPendingUpdate();release();stopRolePreview();if(beatAudition>=0)p.hit(beatAudition,0);setLookAndFeel(nullptr);}
 bool validDevice(int i)const{return isPositiveAndBelow(i,(int)p.devices.size());}
 bool validSound(int i)const{return isPositiveAndBelow(i,(int)p.sounds.size());}
 void release(){if(held>=0){p.hit(held,0);held=-1;}}
 void refresh(){triggerAsyncUpdate();}
 void handleAsyncUpdate()override{rebuild();}
 TextButton* transportBtn=nullptr;
 bool transportRunning()const{
   return p.previewing||(p.clipActive?p.clipPlay:p.presets().demo)||p.currentStep.load()>=0;
 }
 void updateTransport(){
   if(!transportBtn)return;
   bool on=transportRunning();
   transportBtn->setButtonText(on?tr("■  СТОП"):tr("▶  ИГРАТЬ"));
   transportBtn->setToggleState(!on,dontSendNotification);
 }
 void toggleTransport(){
   auto& pr=p.presets();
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
   if(auto now=p.currentStep.load();beatGrid&&beatCursor!=now){beatCursor=now;beatGrid->repaint();}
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
   for(int i=0;i<128;++i)lights[i]=jmax(lights[i]*.80f,p.activity[i].load());
   for(int i=0;i<2;++i)meter[i]=jmax(meter[i]*.87f,p.levels[i].load());
   if(pads)pads->repaint();
   repaint(792,0,448,68);repaint(0,H-34,W,34);
 }
 template<class T> T& place(T& c,R r){
   addAndMakeVisible(c);c.setBounds(r);return c;
 }
 template<class T> T& make(R r){
   auto t=std::make_unique<T>();auto& c=place(*t,r);items.push_back(std::move(t));return c;
 }
 void area(R r,Colour c=panel){shapes.push_back([=](Graphics&g){box(g,r,c);});}
 void text(R r,String str,float size=15,Colour c=ink,bool bold=false,int align=Justification::centredLeft){
   shapes.push_back([=](Graphics&g){label(g,r,str,size,c,bold,align);});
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
        m.fadeIn||m.fadeOut||m.mode||expressionActive(m.feel)||settings.rack.pad[i]!=clean)return true;
   }
   return false;
 }
 void paint(Graphics&g)override{
   g.fillAll(bg);metal(g,{0,0,W,65},panel,0);
   for(int i=0;i<7;++i){int h=std::array<int,7>{12,22,32,20,27,15,8}[i];box(g,{18+i*5,32-h/2,3,h},amber,1);}
   label(g,{62,3,119,37},"CCD v2",29,ink,true);
   label(g,{63,34,128,21},p.keyboard?tr("КЛАВИШИ"):p.roles.enabled?tr("ПО РОЛЯМ"):tr("ПРЯМОЙ РЕЖИМ"),12,p.roles.enabled&&!p.keyboard?mint:muted,true);
   auto changed=hasProcessing();
   label(g,{804,7,202,18},changed?tr("ОБРАБОТКА"):tr("ОРИГИНАЛ"),12,changed?amber:mint,true);
   label(g,{804,23,204,32},validDevice(p.loaded)?p.devices[p.loaded].name:tr("Набор не выбран"),17,ink,true);
   for(int c=0;c<2;++c)for(int i=0;i<13;++i){
     auto active=Decibels::gainToDecibels(meter[c],-60.f)>-60.f+5.f*i;
     box(g,{1014+i*7,14+c*10,5,8},active?(i>11?Colour(0xffff6d5f):i>9?amber:mint):face,1);
   }
   label(g,{1005,34,104,23},String(p.transportTempo.load(),1)+" BPM",15,mint,true,Justification::centred);
   for(auto& draw:shapes)draw(g);
   auto progress=p.progress.load();
   if(progress>0&&progress<1)box(g,{12,H-33,(int)((W-24)*progress),2},amber,1);
   label(g,{16,H-31,756,28},p.status,14,muted);
   const auto used=p.cacheUsedBytes.load();
   const auto summary=tr("Кэш ")+String(used/1048576.,1)+" / "+String(p.budgetMB)+tr(" МиБ   ·   ")+(p.stream?tr("Поток"):tr("ОЗУ"))+"   ·   2.0.7";
   label(g,{780,H-31,442,28},summary,14,used>int64(p.budgetMB)*1048576?amber:mint,true,Justification::centredRight);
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
   StringArray tabs{tr("Набор"),tr("Редактор"),tr("Микшер"),tr("Эффекты"),tr("Модуляция"),tr("Пресеты"),tr("Ритмы")};
   for(int i=0;i<tabs.size();++i){int t=i>=5?i+2:i;btn({194+i*85,14,83,37},tabs[i],[this,t]{change(t);},tab==t);}
   transportBtn=&btn({1111,9,119,47},{},[this]{toggleTransport();});
   transportBtn->setTitle(tr("Воспроизведение ритма CCD"));
   updateTransport();
   if(tab==0)kit();else if(tab==1)edit();else if(tab==2)mixer();else if(tab==5||tab==6)properties();else if(tab==7)presetsPage();else if(tab==8){if(clipScreen&&extrasOpen)clipExtras();else if(clipScreen||p.clipActive)clipPanel();else beatsPage();}else rack();
   repaint();
 }
 void wireRows(){
   machines.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validDevice(i))return;
     auto& d=p.devices[i];
     if(selected){g.fillAll(face);g.setColour(amber);g.fillRect(0,0,3,r.getHeight());}
     label(g,r.withTrimmedLeft(10).withTrimmedRight(44).withHeight(23),d.alias.isEmpty()?d.name:d.alias,15,selected?amber:ink,true);
     label(g,r.withTrimmedLeft(10).withTrimmedTop(21),d.make+"   /   "+d.family,12,muted);
     label(g,r.removeFromRight(43).reduced(4,0),String(d.count),14,d.favourite?amber:muted,true,Justification::centredRight);
   };
   machines.clicked=[this](int i){if(validDevice(i)&&i!=p.browsing){if(link)p.loadDevice(i);else p.browse(i);refresh();}};
   machines.loaded=[this](int i){if(validDevice(i))p.loadDevice(i);};
   sounds.list.setRowHeight(58);sounds.list.setMultipleSelectionEnabled(true);
   sounds.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validSound(i))return;
     auto& s=p.sounds[i];
     if(selected)g.fillAll(face);
     g.setColour(hue(s.category));g.fillRect(1,6,3,r.getHeight()-12);
     label(g,{10,1,r.getWidth()-88,21},s.name,15,ink,true);
     for(int k=0;k<64;++k){int h=jlimit(1,18,(int)(s.wave[k]*18));g.setColour(hue(s.category));g.fillRect(r.getWidth()-71+k,12-h/2,1,h);}
     label(g,{10,20,r.getWidth()-15,18},category(s.category)+"   "+String(s.seconds,2)+tr(" с   ")+String(s.peakDb,1)+" dB   "+String(s.loudness,1)+" LU   "+noteName(s.root),12,muted);
     label(g,{10,37,r.getWidth()-15,18},(s.warning.isNotEmpty()?s.warning+"   ":String())+(s.group.isEmpty()?s.folder:s.group),12,s.warning.isEmpty()?faint:amber);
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
   chooser=std::make_unique<FileChooser>(image?tr("Фотография аппарата"):tr("Корневая папка библиотеки"),image?File():p.rootFolder(),image?"*.jpg;*.jpeg;*.png":"*");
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
   caption(24,85,162,tr("Аппараты   /   ")+String(p.devices.size()));
   btn({184,82,106,32},tr("Папка…"),[this]{fileDialog(false);});
   place(deviceQuery,{24,122,266,34});
   StringArray types{tr("Все типы")},decades{tr("Годы")};
   for(auto& d:p.devices){
     if(d.type.isNotEmpty())types.addIfNotAlreadyThere(d.type);
     if(d.decade)decades.addIfNotAlreadyThere(String(d.decade));
   }
   StringArray displayed;for(auto& t:types)displayed.add(typeLabel(t));
   combo({24,163,105,30},displayed,jmax(0,types.indexOf(kind)),[this,types](int i){kind=i?types[i]:String();filterMachines();});
   combo({134,163,77,30},decades,jmax(0,decades.indexOf(decade)),[this,decades](int i){decade=i?decades[i]:String();filterMachines();});
   StringArray sizes{tr("Звуки"),"1",tr("2–16"),tr("17–128"),"129+"};
   combo({216,163,74,30},sizes,jmax(0,sizes.indexOf(sizeFilter)),[this,sizes](int i){sizeFilter=i?sizes[i]:String();filterMachines();});
   btn({24,198,98,29},tr("Избранное"),[this]{favourites=!favourites;refresh();},favourites);
   btn({126,198,88,29},tr("Недавние"),[this]{recent=!recent;refresh();},recent);
   combo({218,198,72,29},{tr("★"),tr("★ 1+"),tr("★ 2+"),tr("★ 3+"),tr("★ 4+"),tr("★ 5")},stars,[this](int i){stars=i;filterMachines();});
   place(machines.list,{24,234,266,456});filterMachines();
   btn({24,698,160,32},tr("Сразу в набор"),[this]{link=!link;refresh();},link);
   btn({188,698,102,32},tr("Обновить"),[this]{p.rescan();});
   auto name=validDevice(p.browsing)?p.devices[p.browsing].name:tr("Выбери аппарат");
   text({331,87,395,36},name,23,ink,true);
   text({331,121,380,23},tr("Просмотр библиотеки   /   ")+String((int)p.sounds.size())+tr(" зв."),14,muted);
   btn({331,153,129,34},tr("Загрузить"),[this]{if(validDevice(p.browsing))p.loadDevice(p.browsing);},true);
   btn({466,153,55,34},"A/B",[this]{p.compare();});
   if(validDevice(p.browsing)){
     auto& d=p.devices[p.browsing];
     btn({526,153,42,34},tr("★"),[this]{auto& m=p.devices[p.browsing];m.favourite=!m.favourite;p.updateDevice(p.browsing);refresh();},d.favourite);
     combo({573,153,70,34},{tr("—"),tr("1 ★"),tr("2 ★"),tr("3 ★"),tr("4 ★"),tr("5 ★")},d.rating,[this](int v){p.devices[p.browsing].rating=v;p.updateDevice(p.browsing);refresh();});
     const auto path=photoPath(d);
     if(photoFile!=path){photoFile=path;photo=photoFile.isEmpty()?Image():ImageFileFormat::loadFrom(File(photoFile));}
     if(photo.isValid())shapes.push_back([this](Graphics&g){g.drawImageWithin(photo,724,84,165,108,RectanglePlacement::centred);});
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
   btn({648,153,68,34},tr("Фото"),[this]{fileDialog(true);});
   roleSwitch();
   const bool rolesVisible=showRoles&&!p.keyboard;
   btn({326,204,58,31},tr("Пэды"),[this]{map=false;showRoles=false;refresh();},!map&&!rolesVisible);
   btn({387,204,62,31},tr("Карта"),[this]{map=true;showRoles=false;refresh();},map&&!rolesVisible);
   btn({452,204,62,31},tr("Роли"),[this]{showRoles=true;refresh();},rolesVisible).setEnabled(!p.keyboard);
   if(p.roles.enabled&&!p.keyboard&&rolesVisible){
     btn({518,204,103,31},tr("Автонабор"),[this]{if(!p.autoKit)p.useAutoKit(true);refresh();},p.autoKit);
     btn({624,204,143,31},tr("Старая раскладка"),[this]{if(p.autoKit)p.useAutoKit(false);refresh();},!p.autoKit);
   }else if(p.usingAutoKit()){
     btn({518,204,249,31},tr("Автонабор   /   К списку ролей"),[this]{showRoles=true;refresh();},true);
   }else{
     StringArray banks;
     for(int i=0;i<jmax(1,p.banks);++i)banks.add(tr("Банк ")+String(i+1));
     combo({518,204,99,31},banks,p.bank,[this](int i){p.setBank(i);});
     combo({622,204,145,31},{tr("Все варианты"),tr("По очереди"),tr("Случайно"),tr("По силе удара")},p.variantMode,[this](int i){p.setVariants(i);});
   }
   btn({772,204,118,31},tr("Клавиши"),[this]{if(validSound(sound))p.setKeyboard(!(p.keyboard&&p.loaded==p.browsing&&p.keyboardSound==sound),sound);},p.keyboard);
   if(rolesVisible){rolePanel();return;}
   pads=&make<Surface>({326,246,564,396});
   pads->draw=[this](Graphics&g){
     for(int i=0;i<(map?128:16);++i){
       int n=map?i:page*16+i;
       auto r=cell(i).reduced(map?1:4);
       auto& s=p.pads[n];bool full=s.name.isNotEmpty();
       auto c=full?hue(s.category):faint;
       auto color=(full?face:bg).interpolatedWith(c,jlimit(0.f,1.f,lights[n]*.7f));
       metal(g,r,color,map?2:6);
       if(n==note||r.contains(pads->hovered)){g.setColour(amber);g.drawRoundedRectangle(r.toFloat(),map?2.f:6.f,1.8f);}
       if(map){
         label(g,r.reduced(3,0).withWidth(22),String(n),11,c,true);
         label(g,r.withTrimmedLeft(25),s.name,11,ink);
       }else{
         box(g,{r.getX()+11,r.getY()+12,24,4},c,2);
         label(g,r.reduced(10,4).removeFromTop(20),noteName(n)+"   "+String(n),13,muted,true,Justification::centredRight);
         label(g,r.reduced(10,0),full?s.name:"+",17,full?ink:faint,true);
         label(g,r.reduced(10,8).removeFromBottom(19),full?category(s.category):tr("Свободно"),13,c);
       }
     }
   };
   pads->down=[this](const MouseEvent&e){
     int n=at(e.getPosition());if(n<0)return;note=n;
     if(e.getNumberOfClicks()>1){change(1);return;}
     held=n;p.hit(n);pads->repaint();
   };
   pads->up=[this](const MouseEvent&){release();};
   pads->move=[this](const MouseEvent&e){if(!isDragAndDropActive()&&e.getDistanceFromDragStart()>5)startDragging("ccd:pad:"+String(note),pads);};
   pads->drop=[this](String what,Point<int> xy){
     int n=at(xy);if(n<0)return;
     if(what.startsWith("ccd:pad:"))p.swapPads(what.fromLastOccurrenceOf(":",false,false).getIntValue(),n);
     else if(what.startsWith("ccd:sound:"))assignSelected(n);
     note=n;refresh();
   };
   for(int i=0;i<8;++i)btn({326+i*71,649,66,29},String(i*16)+tr("–")+String(i*16+15),[this,i]{map=false;page=i;refresh();},!map&&i==page);
   btn({326,691,153,37},tr("Редактор пэда"),[this]{change(1);});
   btn({485,691,108,37},tr("Очистить"),[this]{p.clearPad(note);});
   btn({599,691,125,37},tr("Звук на пэд"),[this]{assignSelected(note);});
   btn({730,691,159,37},tr("Настройки"),[this]{change(5);});
   soundQuery.setTextToShowWhenEmpty(tr("Поиск звука   /   перетащи на пэд"),muted);
   place(soundQuery,{926,122,290,34});
   StringArray cats{tr("Все категории")};
   for(auto& k:categories)cats.add(category(k));
   combo({926,163,158,30},cats,categories.indexOf(cat)+1,[this](int i){cat=i?categories[i-1]:String();filterSounds();});
   combo({1089,163,127,30},{tr("По группе"),tr("По длине"),tr("По пику"),tr("По громкости")},sortBy.getIntValue(),[this](int i){sortBy=String(i);filterSounds();});
   place(sounds.list,{926,200,290,486});filterSounds();
   btn({926,697,290,32},tr("Категория и свойства звука"),[this]{if(validSound(sound))change(6);});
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
   area({14,80,1212,656});btn({39,99,150,34},tr("Назад к набору"),[this]{change(0);});
   bool isSound=tab==6;
   text({226,91,760,49},isSound?tr("Свойства звука"):tr("Настройки и профиль аппарата"),26,ink,true);
   if(!isSound){
     caption(40,166,300,tr("Бюджет памяти"));
     StringArray limits{"256","512","1024","2048","4096","8192","12288","16384","24576"};
     combo({40,197,158,35},limits,limits.indexOf(String(p.budgetMB)),[this,limits](int i){p.memory(limits[i].getIntValue(),p.stream);});
     text({206,197,55,35},tr("МБ"));
     btn({270,197,184,35},tr("Потоковое чтение"),[this]{p.memory(p.budgetMB,!p.stream);refresh();},p.stream);
     caption(500,166,200,tr("Полифония"));
     StringArray v{"8","16","32","48","64","96","128"};
     combo({500,197,136,35},v,v.indexOf(String(p.settings.voices)),[this,v](int i){p.settings.voices=v[i].getIntValue();p.commit();});
     toggle({678,197,218,35},tr("Сохранять хвосты FX"),p.settings.rack.keepTails);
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
     auto* alias=editField(40,355,tr("Название в браузере"),d.alias);
     auto* maker=editField(414,355,tr("Производитель"),d.make);
     auto* family=editField(785,355,tr("Семейство"),d.family);
     auto* tags=editField(40,449,tr("Теги"),d.tags);
     caption(414,449,333,tr("Тип аппарата"));
     auto* type=&combo({414,476,332,36},typeNames,jmax(0,typeIds.indexOf(d.type)),[](int){});
     auto* year=editField(785,449,tr("Десятилетие"),d.decade?String(d.decade):String());
     btn({40,558,232,42},tr("Сохранить профиль"),[=,this]{
       if(!validDevice(device))return;
       auto& model=p.devices[device];
       model.alias=alias->getText();model.make=maker->getText();model.family=family->getText();model.tags=tags->getText();
       model.type=typeIds[type->getSelectedItemIndex()];model.decade=year->getText().getIntValue()/10*10;
       p.updateDevice(device);change(0);
     },true);
     btn({282,558,230,42},tr("Сбросить профиль"),[this]{
       if(device==p.loaded){p.presets().resetMachine();change(0);}
     }).setEnabled(device==p.loaded);
     if(device!=p.loaded)text({524,558,620,42},tr("Для сброса профиля загрузи аппарат в набор"),15,muted);
   }else{
     auto& s=p.sounds[sound];
     text({40,158,1120,35},s.path,18,muted);
     auto* name=editField(40,216,tr("Название"),s.name);
     auto* root=editField(414,216,tr("Корневая нота MIDI"),String(s.root));
     auto* mute=editField(785,216,tr("Группа глушения"),String(s.choke));
     auto* gain=editField(40,307,tr("Уровень, дБ"),String(Decibels::gainToDecibels(s.gain),3));
     auto* midi=editField(414,307,tr("Нота MIDI   /   –1 для авто"),String(s.note));
     StringArray names;for(auto& c:categories)names.add(category(c));
     caption(785,307,330,tr("Категория"));
     auto* type=&combo({785,334,332,36},names,categories.indexOf(s.category),[](int){});
     text({40,407,1120,36},s.warning,17,amber);
     auto selected=sounds.list.getSelectedRows();
     bool multi=selected.size()>1;
     btn({40,502,306,42},multi?tr("Изменить категорию выбранных"):tr("Сохранить свойства"),[=,this]{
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
   StringArray a{pad?tr("По шине"):tr("Основной")};for(int i=1;i<16;++i)a.add(tr("Выход ")+String(i+1));return a;
 }
 StringArray padNames(){
   StringArray names;
   for(int i=0;i<128;++i)names.add(String(i)+"   "+noteName(i)+"   "+p.pads[i].name);
   return names;
 }
 void edit(){
   area({12,76,1216,662});
   caption(36,101,110,tr("Пэд"));
   combo({104,96,358,37},padNames(),note,[this](int i){note=i;page=i/16;refresh();}).setTitle(tr("Выбранный пэд MIDI"));
   auto& m=p.settings.pads[note];auto& s=p.pads[note];
   auto& hit=btn({477,96,139,37},tr("Слушать"),[]{});
   hit.onStateChange=[this,&hit]{if(hit.isDown()){held=note;p.hit(note,dynamics?previewVelocity/127.f:1.f);}else release();};
   hit.setEnabled(s.name.isNotEmpty());hit.setTitle(tr("Прослушать выбранный пэд"));
   hit.setTooltip(tr("Удерживай для прослушивания. Силу удара можно настроить в разделе «Динамика»."));
   btn({633,96,142,37},tr("Сэмпл"),[this]{dynamics=false;refresh();},!dynamics);
   btn({780,96,147,37},tr("Динамика"),[this]{dynamics=true;refresh();},dynamics);
   btn({952,96,117,37},tr("Эффекты"),[this]{target=note;change(3);});
   btn({1080,96,123,37},tr("Сброс пэда"),[this]{
     auto& m=p.settings.pads[note];int bus=m.bus;
     m=Pad();m.bus=bus;m.root=p.pads[note].root;m.choke=p.pads[note].choke;
     p.settings.rack.pad[note]=Strip();p.commit();refresh();
   });
   if(dynamics){expressionPanel();return;}
   auto& wave=make<Surface>({36,153,1167,183});
   wave.draw=[this](Graphics&g){
     auto& snd=p.pads[note];auto& v=p.settings.pads[note];
     box(g,{0,0,1167,183},bg);
     for(int i=0;i<64;++i){
       auto a=(int)(snd.wave[v.reverse?63-i:i]*64);
       box(g,{8+18*i,90-a,16,2*a+1},i/64.f<v.start||i/64.f>v.end?edge:hue(snd.category),1);
     }
     g.setColour(ink);g.drawVerticalLine(8+int(1152*v.start),10,172);g.drawVerticalLine(8+int(1152*v.end),10,172);
     label(g,{20,5,1110,25},snd.folder+"   /   "+snd.name,15,ink,true);
   };
   text({36,344,1120,32},s.name.isEmpty()?tr("Пэд свободен. Перетащи звук на него на странице набора."):category(s.category)+"    /    "+String(s.seconds,3)+tr(" с    /    Пик ")+String(s.peakDb,2)+tr(" дБ    /    ")+s.warning,15,muted);
   control({39,394,118,144},tr("Уровень"),m.gain,0,2,.001,1);
   control({173,394,118,144},tr("Панорама"),m.pan,-1,1,.01,0);
   control({307,394,118,144},tr("Строй"),m.tune,-36,36,.01,0,tr(" пт"));
   auto& begin=control({441,394,118,144},tr("Начало"),m.start,0,.999,.001,0);
   auto& end=control({575,394,118,144},tr("Конец"),m.end,.001,1,.001,1);
   begin.onValueChange=[this,&m,&wave,&begin]{m.start=jmin(m.end-.001f,(float)begin.getValue());begin.setValue(m.start,dontSendNotification);p.commit();wave.repaint();};
   end.onValueChange=[this,&m,&wave,&end]{m.end=jmax(m.start+.001f,(float)end.getValue());end.setValue(m.end,dontSendNotification);p.commit();wave.repaint();};
   control({709,394,118,144},tr("Атака"),m.fadeIn,0,1000,.1,0,tr(" мс"));
   control({843,394,118,144},tr("Затухание"),m.fadeOut,0,3000,.1,0,tr(" мс"));
   toggle({993,406,196,36},tr("Реверс"),m.reverse);toggle({993,450,110,36},tr("Заглушить"),m.mute);toggle({1108,450,81,36},tr("Соло"),m.solo);
   StringArray groups{tr("Нет")},roots;for(int i=0;i<128;++i){if(i)groups.add(String(i));roots.add(noteName(i)+"   "+String(i));}
   auto option=[this](int x,String name,const StringArray& entries,int& field){
     caption(x,581,200,name);combo({x,612,205,36},entries,field,[this,&field](int i){field=i;p.commit();}).setTitle(name);
   };
   option(40,tr("Воспроизведение"),{tr("Один удар"),tr("По удержанию"),tr("Цикл")},m.mode);
   option(275,tr("Группа глушения"),groups,m.choke);option(508,tr("Корневая нота"),roots,m.root);
   option(741,tr("Шина"),buses,m.bus);option(974,tr("Выход"),outputs(true),m.output);
   text({40,675,1090,32},tr("В разделе «Динамика» можно изменить отклик на силу удара и добавить окраску звука."),15,muted);
 }
 int mixPage=0;
 void mixer(){
   area({12,76,1216,662});
   std::vector<int> channels;
   if(!busOnly)for(int i=0;i<128;++i)if(p.pads[i].name.isNotEmpty())channels.push_back(i);
   for(int i=128;i<134;++i)channels.push_back(i);
   int last=((int)channels.size()-1)/10;mixPage=jlimit(0,last,mixPage);
   btn({25,93,136,34},tr("Только шины"),[this]{busOnly=!busOnly;mixPage=0;refresh();},busOnly);
   text({187,93,680,34},tr("Пэды  →  Шины  →  Мастер     /     Посылы A и B  →  Возвраты  →  Мастер"),16,muted,true);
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
     area({x+5,151,91,3},tint);
     text({x+5,161,91,22},pad?noteName(i):tr("ШИНА"),12,tint,true,Justification::centred);
     text({x+4,181,93,25},pad?p.pads[i].name:buses[i-128],14,ink,true,Justification::centred);
     control({x+4,214,92,93},tr("Панорама"),b.pan,-1,1,.01,0);
     control({x+5,314,91,172},tr("Уровень"),b.gain,0,2,.001,1,{},0,true);
     toggle({x+6,492,42,29},"M",b.mute);toggle({x+52,492,42,29},"S",b.solo);
     control({x+3,531,46,87},"A",b.send,0,1,.01,0);
     control({x+51,531,46,87},"B",strip.send2,0,1,.01,0);
     combo({x+3,630,95,31},outputs(pad),b.output,[this,&b](int v){b.output=v;p.commit();});
     btn({x+4,672,93,32},"FX",[this,i]{target=i;change(3);});
   }
   area({1093,146,121,575},face);
   text({1095,165,117,34},tr("МАСТЕР"),14,amber,true,Justification::centred);
   control({1102,216,103,265},tr("Уровень"),p.settings.master,0,2,.001,1,{},0,true);
   for(int i=0;i<3;++i)btn({1101,526+i*60,105,39},i==2?tr("Мастер FX"):tr("Возврат ")+(i?"B":"A"),[this,i]{target=134+i;change(3);});
 }
 Strip& current(){
   auto& rack=p.settings.rack;
   if(target<128)return rack.pad[target];
   if(target<134)return rack.bus[target-128];
   if(target<136)return rack.returns[target-134];
   return rack.master;
 }
 void wetControl(R r,Strip& strip,int id){
   auto& param=p.wetAutomation.parameter(target,id);
   const bool send=(target==134&&id==5)||(target==135&&id==6);
   auto& knob=control(r,send?tr("Возврат"):"Dry/Wet",strip.wet[id],0,100,.1,100," %");
   wetKnobs[id]=&knob;
   knob.setTitle(param.getName(64));
   knob.setValue(strip.wet[id]*100.,dontSendNotification);
   knob.onDragStart=[&param]{param.beginChangeGesture();};
   knob.onDragEnd=[&param]{param.endChangeGesture();};
   knob.onValueChange=[this,&knob,&strip,id,&param]{
     const bool single=!knob.isMouseButtonDown();
     if(single)param.beginChangeGesture();
     strip.wet[id]=(float)(knob.getValue()*.01);
     param.setValueNotifyingHost(strip.wet[id]);
     if(single)param.endChangeGesture();
     p.commit();
   };
 }
 void rack(){
   auto& strip=current();auto& engine=p.settings.rack;
   area({12,76,1216,662});
   caption(36,96,110,tr("Канал"));
   auto values=padNames();
   for(auto& b:buses)values.add(tr("Шина   /   ")+b);
   values.add(tr("Возврат A"));values.add(tr("Возврат B"));values.add(tr("Мастер"));
   combo({129,93,364,35},values,target,[this](int i){target=i;refresh();});
   btn({515,93,164,35},tr("Выбранный пэд"),[this]{target=note;refresh();});
   btn({689,93,125,35},tr("Мастер"),[this]{target=136;refresh();},target==136);
   btn({1016,93,183,35},tab==3?tr("Сбросить FX"):tr("Очистить связи"),[this,&strip]{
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
       caption(x+14,175,148,tr("Фильтр ")+(i?"B":"A"));
       combo({x+10,218,108,35},{tr("Выкл."),tr("Низкие"),tr("Высокие"),tr("Полосовой"),tr("Режектор")},f.type,[this,&f](int n){f.type=n;p.commit();});
       control({x+121,167,96,125},tr("Частота"),f.hz,20,20000,1,1000,tr(" Гц"),depth(2+i)).setSkewFactorFromMidPoint(1000);
       control({x+222,167,73,125},"Q",f.q,.3,12,.01,.707);
       wetControl({x+301,167,78,125},strip,7+i);
     }
     caption(856,161,274,tr("Соединение фильтров"));
     combo({856,199,296,36},{tr("Последовательно A → B"),tr("Параллельно A + B")},strip.parallel?1:0,[this,&strip](int i){strip.parallel=i==1;p.commit();});
     btn({856,248,296,38},tr("Настроить модуляцию"),[this]{change(4);});
     caption(36,330,1100,tr("Цепочка обработки    /    перетаскивай названия для смены порядка"));
     if(target==134||target==135)
       text({731,327,464,29},tr("Возврат регулирует только обработанный сигнал"),14,mint,true,Justification::centredRight);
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
       control({x+4,425,72,125},tr("Глубина"),strip.fx[fx],0,1,.01,0,{},depth(4+fx));
       wetControl({x+81,425,72,125},strip,fx);
     }
     toggle({822,93,186,35},tr("Сохранять хвосты"),engine.keepTails);
     control({36,587,110,127},tr("Комната"),strip.roomSize,0,1,.01,.55);
     control({152,587,110,127},tr("Задержка"),strip.delayMs,5,1000,1,250,tr(" мс"));
     control({268,587,110,127},tr("Повторы"),strip.feedback,0,.95,.01,.36);
     control({384,587,110,127},tr("Пинг-понг"),strip.ping,0,1,.01,0);
     control({500,587,112,127},tr("Гейт реверба"),strip.gateMs,0,2000,1,0,tr(" мс"));
     control({622,587,106,127},tr("Ход фильтра"),strip.sweep,0,1,.01,0);
     wetControl({733,587,103,127},strip,9);
     wetControl({968,587,103,127},strip,10);
     control({857,587,106,127},tr("Ширина"),strip.width,0,2,.01,1);
     control({1088,587,110,127},tr("Выход"),strip.trim,0,2,.01,1);return;
   }
   auto modNames=sources;
   for(int i=0;i<8;++i){
     auto title=p.presets().macroNames[i].trim();
     if(title.isEmpty())title=tr("Макро ")+String(i+1);
     modNames.set(5+i,title);
     macroKnobs[i]=&control({32+i*100,149,92,111},{},engine.macros[i],0,1,.01,0);
     auto& name=make<Label>({32+i*100,143,92,24});
     name.setText(title,dontSendNotification);name.setFont(font(14,true));
     name.setJustificationType(Justification::centred);name.setEditable(false,true,false);
     name.setColour(Label::textColourId,muted);name.setColour(Label::backgroundColourId,bg);
     name.onTextChange=[this,i,&name]{p.presets().renameMacro(i,name.getText().trim().substring(0,30));};
   }
   control({846,149,100,111},"LFO",engine.lfoHz,.01,20,.01,1,tr(" Гц"));
   control({962,149,100,111},tr("Атака"),engine.attackMs,0,2000,1,0,tr(" мс"));
   control({1075,149,120,111},tr("Спад"),engine.decayMs,5,5000,1,350,tr(" мс"));
   caption(34,276,1170,tr("Перетащи источник на строку ниже. Двойной щелчок по имени макроса меняет название"));
   for(int i=1;i<=12;++i){
     auto& tile=make<Surface>({34+(i-1)*98,309,94,34});
     tile.draw=[title=modNames[i]](Graphics&g){metal(g,{0,0,94,34},face,4);label(g,{5,0,84,34},title,14,mint,true,Justification::centred);};
     tile.move=[this,i,&tile](const MouseEvent&e){if(e.getDistanceFromDragStart()>3&&!isDragAndDropActive())startDragging("ccd:mod:"+String(i),&tile);};
   }
   StringArray dest{tr("Уровень"),tr("Панорама"),tr("Частота A"),tr("Частота B")};dest.addArray(effects);
   caption(92,361,240,tr("Источник"));caption(334,361,220,tr("Параметр"));
   caption(588,361,250,tr("Глубина"));caption(890,361,256,tr("Кривая"));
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
   btn({35,685,120,33},tr("Связи 1–6"),[this]{modPage=0;refresh();},modPage==0);
   btn({166,685,120,33},tr("Связи 7–12"),[this]{modPage=1;refresh();},modPage==1);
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
juce::AudioProcessorEditor* makeEditor(Processor& p){return new ui::Editor(p);}
}
