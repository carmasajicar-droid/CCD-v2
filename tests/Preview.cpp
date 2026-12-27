#include "Processor.h"
#include "EditorStyle.h"
#include "PresetIntegration.h"
#include <windows.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <cstring>
using namespace juce;
struct TestClock final : AudioPlayHead {
 PositionInfo state;
 Optional<PositionInfo> getPosition() const override{return state;}
};
void drain(){
 MSG m;
 for(int pass=0;pass<6;pass++){
   while(PeekMessage(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessage(&m);}
   Thread::sleep(12);
 }
}
bool audition(File file){
 constexpr int step=6300,half=step*32;
 AudioBuffer<float> demo(2,2*half);
 for(int pass=0;pass<2;++pass){
   auto player=std::make_unique<ccd::Processor>();
   auto& p=*player;
   p.prepareToPlay(44100,128);
   if(pass)for(auto& pad:p.settings.pads){
     auto& f=pad.feel;f.curve=1;f.lowpass=.6f;f.tilt=.2f;f.transient=.25f;
     f.human=f.hardware=true;f.bits=10;f.rateHz=15500;f.dacHz=7200;f.drive=.2f;f.wet=.75f;
   }
   p.commit();drain();drain();
   AudioBuffer<float> audio(p.getTotalNumOutputChannels(),128);
   MidiBuffer midi;
   for(int pos=0;pos<half;pos+=128){
     int i=(pos+step-1)/step,offset=i*step-pos;
     if(offset<128){
       auto hit=[&](int note,int v){midi.addEvent(MidiMessage::noteOn(1,note,(uint8)v),offset);};
       int s=i%16;
       if(s==0||s==7||s==10)hit(36,s?87:116);
       if(s==4||s==12||s==15)hit(38,s==15?31:105);
       if(s==14)hit(46,68);else if(s%2==0||s==3||s==11)hit(42,s%2?25:s%4?54:91);
     }
     p.processBlock(audio,midi);midi.clear();
     for(int ch=0;ch<2;ch++)demo.copyFrom(ch,pass*half+pos,audio,ch,0,jmin(128,half-pos));
   }
   if(demo.getMagnitude(pass*half,half)<.01f)return false;
 }
 demo.applyGain(.9f/jmax(1.f,demo.getMagnitude(0,half*2)));
 auto stream=file.createOutputStream();if(!stream)return false;
 stream->setPosition(0);stream->truncate();
 std::unique_ptr<AudioFormatWriter> writer(WavAudioFormat().createWriterFor(stream.get(),44100,2,24,{},0));
 if(!writer)return false;
 stream.release();return writer->writeFromAudioSampleBuffer(demo,0,half*2);
}
// Keep calling the audio callback on its own thread while the UI reads profiles,
// rebuilds the role table and swaps kits. Allow for the leading silence in a hit.
int checkSwitches(int bk){
 auto processor=std::make_unique<ccd::Processor>();
 auto& p=*processor;
 p.prepareToPlay(44100,128);p.memory(64,true);
 auto waitReady=[&]{
   const auto start=Time::getMillisecondCounterHiRes();
   while(p.status!=String::fromUTF8("Ready")){
     MSG msg;
     while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
     if(Time::getMillisecondCounterHiRes()-start>3000)return false;
     Thread::sleep(2);
   }
   return true;
 };
 if(!waitReady())return 74;
 const int initial=p.loaded;
 AudioBuffer<float> block(p.getTotalNumOutputChannels(),128);
 int maxSilent=0;
 std::atomic<int> blocks{0};
 std::jthread audio([&](std::stop_token stop){
   MidiBuffer input;
   int silent=0;
   auto next=std::chrono::steady_clock::now();
   while(!stop.stop_requested()){
     input.clear();
     if(blocks.load()%12==0)input.addEvent(MidiMessage::noteOn(10,36,(uint8)112),0);
     p.processBlock(block,input);
     auto peak=block.getMagnitude(0,128);
     if(!std::isfinite(peak)){maxSilent=9999;return;}
     silent=peak>1.e-7f?0:silent+1;
     maxSilent=jmax(maxSilent,silent);++blocks;
     next+=std::chrono::microseconds(2902);
     std::this_thread::sleep_until(next);
   }
 });
 Thread::sleep(100);
 double worst=0;
 for(int device:{bk,initial,bk,initial,bk,initial}){
   const double start=Time::getMillisecondCounterHiRes();
   p.loadDevice(device);
   if(!waitReady()||!p.usingAutoKit()||p.roleTable.notes[36].pad<0){
     std::cerr<<"Switch failed: "<<p.status.toStdString()<<std::endl;return 75;
   }
   const auto bytes=p.cacheUsedBytes.load();
   if(bytes<=0||bytes>64LL*1024*1024)return 80;
   if(device==bk){
     worst=jmax(worst,Time::getMillisecondCounterHiRes()-start);
     int slots=0;
     for(auto& pad:p.pads)if(pad.id.isNotEmpty())++slots;
     std::cout<<"BK-5: "<<p.loadedSamples.load()<<" loaded / "<<p.sounds.size()
              <<" samples, "<<bytes/1048576.<<" MiB cache"<<std::endl;
     if(p.sounds.size()<1000||slots<1||slots>64||p.loadedSamples.load()!=slots||worst>3000)return 76;
   }
   Thread::sleep(120);
 }
 audio.request_stop();audio.join();
 std::cout<<"6 kit switches, BK-5 worst "<<worst<<" ms, "<<blocks.load()
          <<" blocks, longest silent run "<<maxSilent<<" blocks"<<std::endl;
 return maxSilent>=24||blocks.load()<180?77:0;
}
int checkRender(File midiFile){
 constexpr int frames=128,blocks=350;
 AudioBuffer<float> reference(2,frames*blocks);
 for(bool offline:{false,true}){
   TestClock host;host.state.setBpm(120.);host.state.setIsPlaying(true);
   auto p=std::make_unique<ccd::Processor>();
   p->setPlayHead(&host);p->setNonRealtime(offline);
   p->prepareToPlay(44100,frames);drain();drain();
   p->importMidi(midiFile);drain();
   AudioBuffer<float> block(p->getTotalNumOutputChannels(),frames);
   MidiBuffer input;
   auto next=std::chrono::steady_clock::now();
   for(int i=0;i<blocks;++i){
     host.state.setPpqPosition(i*frames/22050.);
     p->processBlock(block,input);
     for(int ch=0;ch<2;ch++){
       if(!offline)reference.copyFrom(ch,i*frames,block,ch,0,frames);
       else if(std::memcmp(reference.getReadPointer(ch,i*frames),block.getReadPointer(ch),frames*sizeof(float))){
         std::cerr<<"Clip render mismatch at block "<<i<<std::endl;return 78;
       }
     }
     if(!offline){
       next+=std::chrono::microseconds(2902);
       std::this_thread::sleep_until(next);
     }
   }
   p->setPlayHead(nullptr);
 }
 if(!(reference.getMagnitude(0,frames*blocks)>.001f))return 79;
 std::cout<<"Offline vs paced MIDI clip: "<<frames*blocks<<" identical stereo frames"<<std::endl;
 return 0;
}
int checkMonitor(){
 std::vector<float> reference;
 for(int pass=0;pass<2;++pass){
   auto proc=std::make_unique<ccd::Processor>();auto& p=*proc;
   p.prepareToPlay(44100,128);drain();
   if(p.sounds.empty())return 193;
   p.assign(60,0);
   if(pass){
      p.settings.pads[60].mute=true;p.settings.pads[36].solo=true;
      p.settings.rack.pad[60].fx[3]=1;p.settings.rack.pad[60].trim=.02f;
      p.settings.master=0;
   }
   p.commit();drain();drain();
   AudioBuffer<float> out(p.getTotalNumOutputChannels(),128);MidiBuffer midi;
   p.processBlock(out,midi);
   p.audition(0);drain();drain();
   std::vector<float> signal;
   for(int i=0;i<32;++i){
      p.processBlock(out,midi);
      for(int c=2;c<out.getNumChannels();++c)if(out.getMagnitude(c,0,128)>0)return 194;
      signal.insert(signal.end(),out.getReadPointer(0),out.getReadPointer(0)+128);
   }
   if(!pass)reference=signal;
   else if(reference!=signal||!p.settings.pads[60].mute||!p.settings.pads[36].solo)return 195;
   if(*std::max_element(signal.begin(),signal.end())<.001f)return 196;
   p.previewLevel=0;
   for(int i=0;i<8;i++)p.processBlock(out,midi);
   p.hit(60);float peak=0;
   for(int i=0;i<32;i++){p.processBlock(out,midi);peak=jmax(peak,out.getMagnitude(0,128));}
   if((peak>.001f)==bool(pass))return 197;
 }
 std::cout<<"Monitor unchanged under pad 60 mute, solo 36, FX, silent master. Normal hit follows mixer."<<std::endl;
 return 0;
}
int check207(File folder){
 auto session=std::make_unique<ccd::Processor>();auto& p=*session;
 p.prepareToPlay(44100,128);
 int device=-1;
 for(int i=0;i<p.devices.size();++i)if(p.devices[i].name.containsIgnoreCase("DM-PRO"))device=i;
 if(device<0)return 81;
 p.loadDevice(device);drain();
 int idx=-1;
 for(int j=0;j<p.sounds.size();j++)if(p.sounds[j].name.containsIgnoreCase("Sn_Region_035"))idx=j;
 if(idx<0)return 82;
 {
   auto w=std::unique_ptr<AudioProcessorEditor>(p.createEditor());w->setVisible(true);drain();
   auto click=[&](int x,int y){auto* b=dynamic_cast<TextButton*>(w->getComponentAt(x,y));if(!b||!b->onClick)return false;b->onClick();drain();return true;};
   if(!click(704,705))return 106;
   auto previous=p.currentVariant(38);
   auto* tile=dynamic_cast<ccd::ui::Surface*>(w->getComponentAt(95,285));
   if(!tile||!tile->drop)return 107;
   tile->itemDropped({var("ccd:sound:"+String(idx)),nullptr,Point<int>(3,3)});drain();
   if(p.currentVariant(37)!=idx||p.currentVariant(38)!=previous)return 108;
   auto findList=[&]()->ListBox*{for(auto* child:w->getChildComponent(0)->getChildren())if(auto* list=dynamic_cast<ListBox*>(child);list&&list->isVisible()&&list->getX()==328)return list;return nullptr;};
   auto* l=findList();if(!l||l->getModel()->getNumRows()!=254)return 109;
   auto& source=Desktop::getInstance();
   auto event=MouseEvent(source.getMainMouseSource(),{},ModifierKeys(),0,0,0,0,0,l,l,Time::getCurrentTime(),{},Time::getCurrentTime(),2,false);
   l->getModel()->listBoxItemDoubleClicked(1,event);drain();
   if(p.currentVariant(37)==idx||p.currentVariant(38)!=previous)return 110;
   if(!click(541,512)||!click(656,512))return 111;
   if(!findList()||findList()->getModel()->getNumRows()!=254||p.currentVariant(38)!=previous)return 112;
   std::cout<<"Drag onto 37, double click, random + apply: 254/254, pad 38 unchanged"<<std::endl;
 }
 for(int r:{37,38,39,88,36}){
   auto pool=p.variantsFor(r);if(pool.empty())return 83;
   auto previous=p.currentVariant(r);
   for(int j:{r==37?idx:pool.back(),pool.front(),pool[pool.size()/2]}){
     auto pads=p.pads;
     p.selectVariant(r,j);
     auto list=p.variantsFor(r);
     if(p.currentVariant(r)!=j||pool.size()!=list.size()||p.roleTable.roles[r].pad!=r)return 84;
     for(int k=0;k<128;k++)if(k!=r&&pads[k].id!=p.pads[k].id)return 85;
     if(previous>=0&&std::find(pool.begin(),pool.end(),previous)!=pool.end()&&std::find(list.begin(),list.end(),previous)==list.end())return 86;
   }
   std::cout<<"Alesis "<<r<<" used "<<p.roleTable.roles[r].used<<", candidates "<<pool.size()<<" -> "<<p.variantsFor(r).size()<<std::endl;
 }
 auto file=folder.getChildFile("two-tracks.mid");
 MidiFile smf;smf.setTicksPerQuarterNote(960);
 for(int ch:{10,2}){
   MidiMessageSequence seq;
   auto add=[&](int n,int start,int len){
     seq.addEvent(MidiMessage::noteOn(ch,n,(uint8)106),start);
     seq.addEvent(MidiMessage::noteOff(ch,n),start+len);
   };
   if(ch==10){add(37,13,65);add(38,440,59);}else add(51,233,27);
   seq.addEvent(MidiMessage::endOfTrack(),3840);smf.addTrack(seq);
 }
 MemoryBlock raw;
 {MemoryOutputStream out(raw,false);if(!smf.writeTo(out,1))return 87;}
 if(!file.replaceWithData(raw.getData(),raw.getSize()))return 88;
 auto window=std::unique_ptr<AudioProcessorEditor>(p.createEditor());window->setVisible(true);
 auto* drop=dynamic_cast<FileDragAndDropTarget*>(window->getChildComponent(0));if(!drop)return 89;
 drop->filesDropped({file.getFullPathName()},500,500);drain();
 if(!p.currentClip()||p.currentClip()->hits.size()!=3)return 90;
 auto hit=p.currentClip()->hits[0];hit.beat=47./961.;hit.length=11./963.;hit.velocity=73;
 if(p.editClipHit(0,&hit)!=0||p.editClipHit(2,nullptr)<0)return 91;
 auto extra=hit;extra.beat=.7;extra.note=36;
 if(p.editClipHit(-1,&extra)!=2)return 92;
 auto valid=[&]{
   auto* clip=p.currentClip();if(!clip||clip->hits.size()!=3)return false;
   auto& a=clip->hits[0];auto& b=clip->hits[1];
   return a.beat==hit.beat&&a.length==hit.length&&a.velocity==73&&a.note==37&&a.channel==10&&
     b.channel==2&&b.track==1&&std::abs(b.beat-233./960)<1e-10&&clip->hits[2].note==36;
 };
 if(!valid())return 93;
 drain();
 auto click=[&](int x,int y){auto* b=dynamic_cast<TextButton*>(window->getComponentAt(x,y));if(!b||!b->onClick)return false;b->onClick();drain();return true;};
 // A drop must land directly on the same step grid, without an extra navigation click.
 auto grid=[&]{return dynamic_cast<ccd::ui::Surface*>(window->getComponentAt(400,265));};
 if(!grid()||grid()->getTitle()!=String::fromUTF8("MIDI Grid"))return 94;
 auto step=[&](int column){
    auto* g=grid();if(!g)return false;
    Point<float> at{float(232+60*column),48.f};auto now=Time::getCurrentTime();
    auto e=MouseEvent(Desktop::getInstance().getMainMouseSource(),at,ModifierKeys(ModifierKeys::leftButtonModifier),0,0,0,0,0,g,g,now,at,now,1,false);
    g->mouseDown(e);g->mouseUp(e);drain();return true;
 };
 if(!step(7)||p.currentClip()->hits.size()!=4||p.currentClip()->hits.back().beat!=1.75)return 113;
 if(!step(7)||!valid())return 114;
 if(!click(744,112)||!click(72,106)||!grid()||!p.clipActive||!valid())return 115;
 std::cout<<"Drop to main step grid, add/remove and map roundtrip OK"<<std::endl;
 {FileOutputStream stream(folder.getChildFile("CCD-10.png"));PNGImageFormat().writeImageToStream(window->createComponentSnapshot(window->getLocalBounds()),stream);}
 if(!click(1171,37)||!p.clipPlay||!click(1171,37)||p.clipPlay)return 95;
 window.reset();
 p.settings.rack.master.wet[1]=.5f;p.settings.rack.pad[37].wet[2]=0;p.settings.rack.returns[1].wet[6]=.75f;p.commit();
 MemoryBlock saved;p.getStateInformation(saved);
 auto moved=folder.getChildFile("archived.mid");
 if(!file.moveFileTo(moved))return 96;
 MemoryBlock after;if(!moved.loadFileAsData(after)||after!=raw)return 97;
 p.removeClip(0);p.setStateInformation(saved.getData(),(int)saved.getSize());drain();
 if(!valid()||p.settings.rack.master.wet[1]!=.5f||p.settings.rack.pad[37].wet[2]!=0||p.settings.rack.returns[1].wet[6]!=.75f)return 98;
 auto& pr=p.presets();pr.store.root=folder.getChildFile("EditPresets");pr.store.refresh();
 for(auto kind:{"pattern","snapshot"}){
   pr.save("Edited "+String(kind),kind,"MIDI","CCD","Test","Tests");
   int i=pr.activeIndex();if(i<0)return 99;
   pr.init();pr.load(i);if(!valid())return 100;
 }
 std::cout<<"2-track edits, moved SMF, preset and snapshot recall, global transport, wet recall OK"<<std::endl;
 return 0;
}
#include "WavDrop.inc"
#include "FinishTests.inc"
int wmain(int argc,wchar_t**argv){
 bool labelsOnly=argc==3&&String(argv[2])=="--labels";
 bool skins=argc==3&&String(argv[2])=="--skins";
 if(argc!=2&&!labelsOnly&&!skins)return 1;
 ScopedJuceInitialiser_GUI gui;
 if(skins)return checkFinishes(File(argv[1]));
 auto proc=std::make_unique<ccd::Processor>();
 auto& p=*proc;
 p.prepareToPlay(44100,128);
 auto view=std::unique_ptr<AudioProcessorEditor>(p.createEditor());
 view->setVisible(true);
 File folder(argv[1]);folder.createDirectory();
 const char* tabs[]={"Kit","Editor","Mixer","Effects","Modulation","Presets","Sequencer"};
 for(int i=0;i<7;i++){
   auto button=dynamic_cast<TextButton*>(view->getComponentAt(235+i*85,26));
   if(!button)return 2;
   const auto tabName=button->getButtonText(); // change() recreates the tab buttons.
   if(tabName!=tabs[i])return 195;
   button->onClick();drain();
   auto* motion=dynamic_cast<TextButton*>(view->getComponentAt(640,757));
   if(!motion||!dynamic_cast<TextButton*>(view->getComponentAt(1170,32)))return 190;
   if(i==0){
     for(auto* mode:{"Glint · Eco","Glint · Smooth","Glint · Off"}){
       if(motion->getButtonText()!=String::fromUTF8(mode))return 191;
       motion->onClick();
     }
   }
   for(int width:{868,1984}){
     view->setSize(width,width*780/1240);
     auto at=[&](int x,int y){return view->getComponentAt(x*width/1240,y*width/1240);};
     auto* active=dynamic_cast<TextButton*>(at(235+i*85,26));
     if(at(640,757)!=motion||!active||active->getButtonText()!=tabName||!active->getToggleState()||
        !dynamic_cast<TextButton*>(at(1170,32))){
       std::cerr<<"Hit test failed: tab "<<i<<", width "<<width<<std::endl;return 192;
     }
     if(i==1){
       auto* decay=dynamic_cast<Slider*>(at(921,456));
       if(!decay||decay->getMinimum()!=0||decay->getMaximum()!=8000)return 193;
     }
     if(i==0||i==6){
       auto scaled=view->createComponentSnapshot(view->getLocalBounds());
       if(scaled.getWidth()!=width||scaled.getHeight()!=view->getHeight())return 194;
     }
   }
   view->setSize(1240,780);
   auto image=view->createComponentSnapshot(view->getLocalBounds());
   FileOutputStream out(folder.getChildFile("CCD-"+String(i)+".png"));out.setPosition(0);out.truncate();
   PNGImageFormat().writeImageToStream(image,out);
   if(i==1){
     for(int x:{854,702}){
       auto* page=dynamic_cast<TextButton*>(view->getComponentAt(x,114));
       if(!page)return 50;
       page->onClick();drain();
       if(x==854){
         FileOutputStream extra(folder.getChildFile("CCD-7.png"));extra.setPosition(0);extra.truncate();
         PNGImageFormat().writeImageToStream(view->createComponentSnapshot(view->getLocalBounds()),extra);
       }
     }
   }
 }
 std::cout<<"Black Chrome: 7 tabs, reflection modes, transport and Decay hit testing at 70/160% OK"<<std::endl;
 view.reset();
 if(labelsOnly){
   if(ccd::roleName(37)!="Side Stick"||ccd::roleName(38)!="Snare"||ccd::roleName(88)!="Rimshot")return 196;
   int checked=0;
   for(auto item:p.presets().store.items){
     if(!item.factory)continue;
     auto text=item.displayName()+item.displayTags()+item.displayDescription();
     for(auto c:text)if(c>=0x400&&c<=0x4ff)return 197;
     if(item.doc["name"].toString()!=item.name)return 198;
     item.factory=false;item.name=String::fromUTF8("Мой пресет");
     if(item.displayName()!=item.name||item.displayTags()!=item.tags||item.displayDescription()!=item.description)return 199;
     ++checked;
   }
   std::cout<<"English tabs, role names and "<<checked<<" factory labels. Original metadata and user names preserved."<<std::endl;
   p.releaseResources();
   return checked>0?0:200;
 }
 if(!p.roles.enabled||p.roleTable.notes[36].pad!=36)return 54;
 p.roles.map=3;p.roles.custom[24]=38;p.roles.slots[38]=36;p.roles.tomStep=3;p.changeRoles();
 MemoryBlock mapped;p.getStateInformation(mapped);
 p.roles={};p.changeRoles();
 p.setStateInformation(mapped.getData(),(int)mapped.getSize());drain();
 if(p.roleTable.notes[24].pad!=36||p.roles.tomStep!=3)return 55;
 auto old=JSON::parse(String::fromUTF8((const char*)mapped.getData(),(int)mapped.getSize()));
 old.getDynamicObject()->removeProperty("roles");old.getDynamicObject()->setProperty("schema",1);
 auto text=JSON::toString(old);p.setStateInformation(text.toRawUTF8(),(int)text.getNumBytesAsUTF8());drain();
 if(p.roles.enabled)return 56;
 std::cout<<"Role mapping and legacy Direct migration OK"<<std::endl;
 ccd::Expression check;check.curve=2;check.human=check.hardware=true;check.bits=9;check.tilt=-.75f;
 p.settings.pads[36].feel=check;
 p.settings.rack.macros[2]=0.5f;p.settings.pads[36].tune=-5;p.commit();
 MemoryBlock data;p.getStateInformation(data);p.clearPad(36);p.settings.pads[36].feel={};
 p.setStateInformation(data.getData(),(int)data.getSize());drain();
 if(p.settings.pads[36].feel!=check||p.keyboard||p.pads[36].category!="Kick"||p.pads[38].category!="Snare"||
    p.pads[42].category!="ClosedHat"||p.pads[46].category!="OpenHat"||
    p.settings.pads[36].tune!=-5||p.settings.rack.macros[2]!=0.5f)return 3;
 std::cout<<"Devices "<<p.devices.size()<<" restored "<<p.pads[36].name<<std::endl;
 int bk=-1;
 for(int i=0;i<p.devices.size();++i)if(p.devices[i].name=="Roland BK-5")bk=i;
 if(bk<0)return 4;
 p.browse(bk);p.assign(41,0);p.settings.pads[41].output=3;
 p.settings.rack.bus[0].fx[1]=0.7f;p.commit();p.getStateInformation(data);
 p.loadDevice(bk);p.presets().resetMachine();if(p.banks!=18)return 5;
 AudioBuffer<float> out(p.getTotalNumOutputChannels(),128);
 MidiBuffer midi;midi.addEvent(MidiMessage::programChange(1,2),0);
 p.processBlock(out,midi);drain();
 if(p.bank!=2)return 6;
 midi.addEvent(MidiMessage::controllerEvent(1,32,1),2);p.processBlock(out,midi);drain();
 if(p.bank!=1)return 7;
 p.setStateInformation(data.getData(),(int)data.getSize());drain();
 if(p.pads[41].folder!="Roland BK-5"||p.pads[36].category!="Kick"||
    p.settings.pads[41].output!=3||p.settings.rack.bus[0].fx[1]!=0.7f)return 8;
 std::cout<<"Mixed kit, FX, bank CC and program change OK"<<std::endl;
 int result=checkPresets(p,File::getSpecialLocation(File::tempDirectory).getChildFile("ccd-session-"+Uuid().toString()));
 if(result)return result;
 auto& pr=p.presets();
 pr.init();
 if(pr.exportMidi(folder.getChildFile("CCD-108.mid"),4).failed())return 40;
 p.importMidi(folder.getChildFile("CCD-108.mid"));
 if(!p.currentClip()||!p.clipActive||p.currentClip()->hits.empty())return 57;
 p.clipPlay=true;p.updateClip();float clipPeak=0;
 for(int k=0;k<200;k++){p.processBlock(out,midi);clipPeak=jmax(clipPeak,out.getMagnitude(0,128));}
 if(!(clipPeak>0))return 58;
 p.clipActive=p.clipPlay=false;p.updateClip();p.processBlock(out,midi);
 std::cout<<"Clip playback peak "<<clipPeak<<std::endl;
 {
   auto session=std::make_unique<ccd::Processor>();auto& q=*session;
   q.prepareToPlay(44100,128);drain();
   auto window=std::unique_ptr<AudioProcessorEditor>(q.createEditor());window->setVisible(true);
   auto* drop=dynamic_cast<FileDragAndDropTarget*>(window->getChildComponent(0));if(!drop)return 59;
   auto f=folder.getChildFile("moved.mid");
   if(!folder.getChildFile("CCD-108.mid").copyFileTo(f))return 60;
   StringArray files{f.getFullPathName()};
   if(!drop->isInterestedInFileDrag(files))return 61;
   drop->filesDropped(files,500,500);drain();
   if(!q.currentClip())return 62;
   q.clipOptions.quantize=.25;q.updateClip();
   q.importMidi(folder.getChildFile("CCD-108.mid"));q.selectClip(0);drain();
   if(q.clips.size()!=2||q.clipOptions.quantize!=.25)return 63;
   auto snap=[&](String name){
     FileOutputStream s(folder.getChildFile(name+".png"));s.setPosition(0);s.truncate();
     PNGImageFormat().writeImageToStream(window->createComponentSnapshot(window->getLocalBounds()),s);
   };
   snap("CCD-11");
   auto* later=dynamic_cast<TextButton*>(window->getComponentAt(640,181));
   if(!later||!later->isEnabled())return 117;
   later->onClick();drain();
   auto* surface=dynamic_cast<ccd::ui::Surface*>(window->getComponentAt(400,265));
   if(!surface)return 118;
   auto prior=q.currentClip()->hits;
   Point<float> at{232+60*13,48};auto now=Time::getCurrentTime();
   auto event=MouseEvent(Desktop::getInstance().getMainMouseSource(),at,ModifierKeys(ModifierKeys::leftButtonModifier),0,0,0,0,0,surface,surface,now,at,now,1,false);
   surface->mouseDown(event);surface->mouseUp(event);drain();
   auto& hits=q.currentClip()->hits;
   if(hits.size()==prior.size())return 119;
   auto outside=[](const auto& events){
     std::vector<std::tuple<double,int,int>> r;
     for(auto& h:events)if(h.beat<4||h.beat>=8)r.emplace_back(h.beat,h.note,h.velocity);
     return r;
   };
   if(outside(prior)!=outside(hits))return 120;
   auto comboAt=[&](int x,int y)->ComboBox*{
     for(auto* c=window->getComponentAt(x,y);c;c=c->getParentComponent())
       if(auto* box=dynamic_cast<ComboBox*>(c))return box;
     return nullptr;
   };
   auto* selector=comboAt(366,106);
   if(!selector)return 121;
   selector->setSelectedItemIndex(0,sendNotificationSync);drain();
   if(q.clipActive||!q.currentClip())return 122;
   auto* length=comboAt(93,709);if(!length)return 201;
   length->setSelectedItemIndex(3,sendNotificationSync);drain();
   auto buttonAt=[&](int x){
     auto* b=dynamic_cast<TextButton*>(window->getComponentAt(x,665));
     if(!b||!b->isEnabled()||!b->onClick)return false;
     b->onClick();drain();return true;
   };
   if(!buttonAt(286))return 202;
   length=comboAt(93,709);if(!length)return 203;
   length->setSelectedItemIndex(1,sendNotificationSync);drain();
   if(!buttonAt(195))return 204;
   auto pattern=q.presets().pattern;
   if(int(pattern["steps"])!=32||int(pattern["chain"][0]["steps"])!=64)return 205;
   MemoryBlock sequence;q.getStateInformation(sequence);
   if(!buttonAt(332)||q.presets().pattern["chain"].size()!=0)return 206;
   q.setStateInformation(sequence.getData(),int(sequence.getSize()));drain();
   if(JSON::toString(q.presets().pattern)!=JSON::toString(pattern))return 207;
   std::cout<<"Step grid 64, duplicate, 32, reorder, remove and restore OK"<<std::endl;
   selector=comboAt(766,185);
   if(!selector)return 123;
   selector->setSelectedItemIndex(1,sendNotificationSync);drain();
   if(!q.clipActive||q.clipIndex!=0||q.currentClip()->hits.size()==prior.size())return 124;
   std::cout<<"Editing steps 17-32 and switching back to MIDI retained independent patterns"<<std::endl;
   auto* mapBtn=dynamic_cast<TextButton*>(window->getComponentAt(741,106));
   if(!mapBtn)return 116;mapBtn->onClick();drain();
   snap("CCD-8");
   auto* extras=dynamic_cast<TextButton*>(window->getComponentAt(1034,105));
   if(!extras)return 64;extras->onClick();drain();snap("CCD-9");
   window.reset();
   MemoryBlock stored;q.getStateInformation(stored);
   if(!f.deleteFile())return 65;
   q.removeClip(1);q.removeClip(0);q.setStateInformation(stored.getData(),(int)stored.getSize());drain();
   if(q.clips.size()!=2||!q.currentClip()||q.clipOptions.quantize!=.25)return 66;
   for(int map=0;map<3;map++){
     auto dest=folder.getChildFile("remap-"+String(map)+".mid");
     if(q.exportClip(dest,map).failed())return 67;
     MemoryBlock raw;ccd::MidiClip parsed;
     if(!dest.loadFileAsData(raw)||ccd::parseClip(raw,parsed).failed()||parsed.hits.empty())return 68;
   }
   q.presets().store.root=folder.getChildFile("Presets");q.presets().store.refresh();
   for(auto kind:{"pattern","snapshot"}){
     q.presets().save("MIDI "+String(kind),kind,"MIDI","CCD","Test","Tests");
     int i=q.presets().activeIndex();if(i<0)return 69;
     q.presets().init();if(!q.clips.empty())return 70;
     q.presets().load(i);if(q.clips.size()!=2||!q.clipActive)return 71;
   }
   TestClock host;
   host.state.setIsPlaying(true);host.state.setBpm(120.);
   q.setPlayHead(&host);q.armCapture(1);
   MidiBuffer input;
   for(int pos=0;pos<88200;pos+=128){
     input.clear();
     if(!pos)input.addEvent(MidiMessage::noteOn(10,38,(uint8)112),0);
     if(pos==11008)input.addEvent(MidiMessage::noteOff(10,38),17);
     host.state.setPpqPosition(pos/22050.);q.processBlock(out,input);
   }
   q.setPlayHead(nullptr);drain();
   if(q.clips.size()!=3||!q.currentClip()||q.currentClip()->hits.size()!=1)return 72;
   MemoryBlock captured;q.getStateInformation(captured);
   q.removeClip(2);q.setStateInformation(captured.getData(),(int)captured.getSize());drain();
   auto* recording=q.currentClip();
   if(!recording||recording->hits.size()!=1||recording->hits[0].note!=38||
      recording->hits[0].velocity!=112||std::abs(recording->hits[0].length-.5)>.002||
      std::abs(recording->endBeat-4.)>.002)return 73;
   std::cout<<"One bar host capture and session recall OK"<<std::endl;
   std::cout<<"Drag-in, analysis, 2 embedded clips without source, presets and 3 MIDI exports OK"<<std::endl;
 }
 TestClock clock;p.setPlayHead(&clock);
 pr.setFollow(true);clock.state.setBpm(120.);clock.state.setIsPlaying(true);
 for(int i=0;i<32;++i){
   auto q=0.25*i;clock.state.setPpqPosition(q);p.processBlock(out,midi);
   if(p.currentStep.load()!=i%16)return 41;
 }
 clock.state.setIsPlaying(false);p.processBlock(out,midi);p.setPlayHead(nullptr);
 if(p.currentStep!=-1)return 42;
 pr.setFollow(false);
 std::cout<<"Followed 120 BPM host through 2 bars and stopped. Exported 4 bars."<<std::endl;
 float maxPeak=0;
 for(int k=0;k<(int)pr.store.items.size();k++){
   const auto& item=pr.store.items[k];
   if(!item.factory)continue;
   pr.init();pr.load(k);
   if(item.type=="pattern"&&pr.exportMidi(folder.getChildFile(item.id+".mid"),4).failed())return 43;
   p.prepareToPlay(44100,128);
   pr.toggleDemo();
   float high=0.f;
   const int blocks=(int)std::ceil(44100.*240./(double)pr.pattern["bpm"]/128);
   for(int j=0;j<blocks;j++){
     p.processBlock(out,midi);
     auto value=out.getMagnitude(0,128);
     if(!std::isfinite(value))return 44;
     high=jmax(high,value);
   }
   pr.toggleDemo();p.processBlock(out,midi);maxPeak=jmax(maxPeak,high);
   if(high>1||high==0)std::cout<<"Check "<<item.id<<" peak "<<high<<std::endl;
 }
 std::cout<<"Reference peak "<<maxPeak<<std::endl;
 if(maxPeak>1)return 45;
 if(int error=checkMonitor())return error;
 if(int error=checkWavDrop(folder))return error;
 if(int error=check207(folder))return error;
 if(int error=checkSwitches(bk))return error;
 if(int error=checkRender(folder.getChildFile("CCD-108.mid")))return error;
 return audition(folder.getChildFile("CCD-AB.wav"))?0:51;
}
