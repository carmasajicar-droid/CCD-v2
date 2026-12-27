#include "Processor.h"
#include "V2Paths.h"
#include "RoleState.h"
#include "AutoKit.h"
#include "Capture.h"
#include "Engine.h"
#include "Rack.h"
#include "PresetShape.h"
#include "Beats.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <map>
#include <deque>
namespace ccd {
namespace {
String ru(const char* x){return String::fromUTF8(x);}
var obj(){return new DynamicObject;}
void put(var& v,Identifier key,var value){v.getDynamicObject()->setProperty(key,value);}
File initial(){return paths::local().getChildFile("Samples");}
File database(const File& root){
 return paths::local().getChildFile(root==initial()?"Database":"Libraries/"+String::toHexString(root.getFullPathName().hashCode64()));
}
File indexFile(File root,String key,bool profile=false){
 if(key.isEmpty()||!key.containsOnly("0123456789abcdefABCDEF"))return {};
 return database(root).getChildFile(profile?"profiles":"index").getChildFile(key+".json");
}
int busFor(String c){
 if(c=="Kick")return 0;
 if(c=="Snare"||c=="Rim"||c=="Clap"||c=="Snap")return 1;
 if(c.endsWith("Hat")||c=="Cymbal")return 2;
 if(c.endsWith("Tom"))return 3;
 if(c=="Other"||c=="FX"||c=="Synth"||c=="Lead"||c=="Bass"||c=="Pad")return 5;
 return 4;
}
String types[]={"Drums","Sampler","Synth","Percussion"};
String modes[]={"separate","rr","random","velocity"};
int variant(const var& v){for(int i=1;i<4;i++)if(v.toString()==modes[i])return i;return 0;}
std::vector<Sound> readSounds(File root,const Device& d,var local={}){
 std::vector<Sound> result;
 auto all=JSON::parse(indexFile(root,d.key)),prefs=local.isObject()?local:JSON::parse(indexFile(root,d.key,true));
 if(auto values=all["sounds"].getArray())for(auto& x:*values){
   Sound s;s.id=x["id"].toString();s.folder=d.name;s.path=x["path"].toString();
   auto over=prefs["sounds"].getProperty(s.id,var());
   s.file=root.getChildFile(d.name).getChildFile(s.path);
   if(!s.file.isAChildOf(root))continue;
   s.group=x["group"].toString();s.variant=x["variant"].toString();
   s.name=over.getProperty("name",x["name"]).toString();s.category=over.getProperty("category",x["category"]).toString();
   s.root=jlimit(0,127,(int)over.getProperty("root",x["root"]));s.choke=(int)over.getProperty("choke",x["choke"]);
   s.note=(int)over.getProperty("note",-1);s.gain=(float)over.getProperty("gain",1.0);
   s.loopStart=(int)x["Loop0Start"];s.loopEnd=(int)x["Loop0End"];
   s.lowEnergy=x.getProperty("lowEnergy",-1.);s.highEnergy=x.getProperty("highEnergy",-1.);
   s.tonality=x["tonality"];s.noisiness=x.getProperty("noisiness",-1.);
   s.decay=(float)((double)x["endFrame"]/jmax(1.,(double)x["rate"]));
   s.peakDb=x["peakDb"];s.loudness=x["loudnessEstimateDb"];s.centroid=x["centroidHz"];s.seconds=x["seconds"];
   if((bool)x["clipped"])s.warning+="PEAK ";
   if(std::abs((double)x["dc"])>=.005)s.warning+="DC ";
   if((bool)x["longTail"])s.warning+=ru("Long tail ");
   if((bool)x["pcm16Fallback"])s.warning+="PCM16?";
   if(auto wave=x["wave"].getArray())for(int i=0;i<jmin(wave->size(),64);++i)s.wave[i]=(float)wave->getReference(i)/255;
   result.push_back(s);
 }
 return result;
}
// Single producer and single consumer own disjoint slots. Object destruction
// happens when the writer reuses a retired slot, never during audio processing.
template<class T> struct Exchange {
 std::array<T,3> slots{};
 int read=0,write=1;
 std::atomic<int> middle{2};
 T& front(){return slots[read];}
 void send(T x){slots[write]=std::move(x);write=middle.exchange(write|4)&3;}
 bool receive(){
   if(!(middle.load()&4))return false;
   read=middle.exchange(read)&3;return true;
 }
};
using Plan=std::array<std::vector<Sound>,128>;
struct Job {
 std::array<int,128> perPad{};
 Plan plan;
 int variant=0,budget=2048;
 bool keyboard=false,stream=true,compact=false;
 int ticket=0;
 std::vector<Device> warm,all;File root;
};
struct Published { Kit kit;bool compact=false;int ticket=0; };
struct Preview {SamplePtr sample;};
struct Event {int note;float velocity;bool role=false;};
struct Params {Settings data;int ticket=0;RoleTable routes;bool byRole=false;};
struct Crossfade {Settings a,b;float mix=0;bool enabled=false;};
struct DirectoryJob {std::vector<File> files;std::atomic<bool> done{false};};
struct ClipTransport {
 bool active=false,play=false,follow=true;
 double bpm=120;
 std::array<int,128> transpose{};
};
struct Transport {bool enabled=false,follow=false;double bpm=110;};
void assignPad(Pad& p,const Sound& s){
 p={};p.bus=busFor(s.category);p.root=s.root;p.choke=s.choke;p.gain=s.gain;
}
}
struct Processor::Impl : Timer {
 void timerCallback() override{
   owner.pollClips();
   rack.collect();alternate.collect();
   if(int key=warning.exchange(-1);key>=0 && owner.roles.enabled){
     auto r=owner.roleTable.notes[key];
     owner.status=ru("MIDI ")+String(key)+"   "+(r.role<0?ru("No role for this note"):roleWarning(r));
   }
   auto n=requested.exchange(-1);if(n>=0)owner.setBank(n);
   if(republish.exchange(false))owner.publish();
   bool hostEdit=owner.wetAutomation.sync(owner.settings.rack);
   for(int i=0;i<8;i++){float v=macros[i]->get();if(owner.settings.rack.macros[i]!=v){owner.settings.rack.macros[i]=v;hostEdit=true;}}
   if(owner.bankManager)owner.presets().tick(hostEdit);
 }
 std::atomic<int> warning{-1};
 RoleTable routes;
 bool byRole=false;
 std::atomic<bool> republish{false};
 Processor& owner;
 File root=initial();
 Engine engine;
 Rack rack,alternate;
 Exchange<Crossfade> fade;
 Exchange<Transport> transport;
 Beats beats;
 Capture capture;
 MidiBuffer capturePads;
 std::atomic<double> localTempo{108.};
 std::shared_ptr<DirectoryJob> directory;
 ThreadPool folders{1};
 ClipPlayer player;
 Exchange<ClipTransport> clipTransport;
 MidiBuffer clipMidi;
 MidiBuffer steps;
 double nextPPQ=0;
 bool playing=false;
 float wet=0;
 AudioBuffer<float> otherMix,otherPads;
 std::map<String,String> ids;
 var localProfile;
 AudioBuffer<float> scratch,mix;
 std::vector<Mapping> maps;
 std::vector<Sound> source;
 AutoKit pool;
 bool compact=false,poolReady=false;
 Plan plan;
 Exchange<Published> kits;
 Exchange<Params> params;
 Exchange<Preview> auditions;
 Settings running;
 int paramVersion=0,activeTicket=0;int maxBlock=0;
 AbstractFifo events{256};std::array<Event,256> queue;
 std::array<AudioParameterFloat*,8> macros{};
 std::atomic<int> ticket{0},requested{-1},finished{-1},failures{0};
 std::atomic<bool> ready{false},quit{false},scanning{false},scanned{false};
 std::thread worker;
 std::mutex lock,preparing,stateLock;
 std::condition_variable cv;
 std::unique_ptr<Job> job;
 std::optional<Sound> preview;
 File scanRoot;
 String scanStatus;
 var other,restored;
 MemoryBlock saved;
 int lost=0;
 int64 libraryBytes=0;
 std::atomic<double> rate{44100};
 File cachedLibrary;
 double cachedRate=0;
 int cachedBudget=0;
 explicit Impl(Processor& p):owner(p){
   for(int i=0;i<8;i++){
     auto name="Macro "+String(i+1);
     macros[i]=new AudioParameterFloat(ParameterID("macro"+String(i+1),1),name,0.f,1.f,0.f);
     owner.addParameter(macros[i]);
   }
   for(auto& d:owner.activity)d=0;
   for(auto& d:owner.levels)d=0;
   worker=std::thread([this]{run();});
 }
 ~Impl(){stopTimer();quit=true;cv.notify_one();if(worker.joinable())worker.join();}
 void run(){
   while(!quit){
     std::unique_ptr<Job> task;
     std::optional<Sound> sound;
     File scanFolder;
     {
       std::unique_lock l(lock);
       cv.wait_for(l,std::chrono::milliseconds(80),[&]{return quit||scanRoot!=File()||(ready&&(job||preview));});
       if(quit)return;
       if(scanRoot!=File()){scanFolder=scanRoot;scanRoot=File();}
       else if(ready){
         if(preview){sound=std::move(preview);preview.reset();}
         else task=std::move(job);
       }
     }
     if(scanFolder!=File()){
       cachedLibrary=File();
       try{
         auto stats=scan(fs::path(scanFolder.getFullPathName().toWideCharPointer()),
             fs::path(database(scanFolder).getFullPathName().toWideCharPointer()),
             [this](int i,int n){if(quit)throw std::runtime_error("cancelled");owner.progress=(float)i/n;});
         scanStatus=String(stats.sounds)+ru(" sounds · Errors: ")+String(stats.errors);
       }catch(...){scanStatus=ru("Library scan failed");}
       scanned=true;owner.triggerAsyncUpdate();continue;
     }
     try{
       {std::lock_guard l(preparing);engine.collect();owner.cacheUsedBytes=engine.cacheBytes();}
       if(sound){
         Preview v;
         std::lock_guard l(preparing);
         if(auto sample=engine.load(*sound,cacheMB.load(),true)){
           v.sample=sample;auditions.send(std::move(v));owner.cacheUsedBytes=engine.cacheBytes();
         }
         continue;
       }
       if(!task)continue;
       auto valid=[&]{return !quit&&ticket==task->ticket;};
       Published next;next.ticket=task->ticket;next.kit.perPad=task->perPad;next.kit.variantMode=task->variant;next.kit.keyboard=task->keyboard;
       next.compact=task->compact;
       int missing=0,loadedCount=0;
       for(int i=0;i<128&&valid();++i){
         for(auto& s:task->plan[i]){
           if(!valid())break;
           std::lock_guard l(preparing);
           if(auto sample=engine.load(s,task->budget,task->stream)){next.kit.pads[i].push_back(sample);++loadedCount;}
           else ++missing;
         }
         if(!scanning)owner.progress=(i+1)/128.f;
       }
       if(!valid())continue;
       owner.loadedSamples=loadedCount;owner.cacheUsedBytes=engine.cacheBytes();
       kits.send(std::move(next));failures=missing;finished=task->ticket;
       owner.triggerAsyncUpdate();
       for(auto& adjacent:task->warm){
         if(!valid())break;
         auto nearby=readSounds(task->root,adjacent);
         auto nearbyMaps=mapSounds(nearby,0);
         if(nearbyMaps.empty())continue;
         for(auto& cells:nearbyMaps.front()){
           if(!valid())break;
           if(cells.empty())continue;
           {std::lock_guard l(lock);if(preview)break;}
           std::lock_guard l(preparing);
           engine.load(nearby[cells.front()],task->budget,task->stream);
         }
       }
       if(task->all.empty())cachedLibrary=File();
       else if(cachedLibrary!=task->root||cachedRate!=rate.load()||cachedBudget!=task->budget){
         const double host=rate.load();
         bool completed=true;
         for(auto& d:task->all){
           if(!valid()||!completed||host!=rate.load())break;
           for(auto& s:readSounds(task->root,d)){
             if(!valid()||host!=rate.load())break;
             {std::lock_guard l(lock);if(preview||scanRoot!=File()){completed=false;break;}}
             std::lock_guard l(preparing);
             engine.load(s,task->budget,false);
           }
         }
         if(completed&&valid()&&host==rate.load()){
           cachedLibrary=task->root;cachedRate=host;cachedBudget=task->budget;
         }
       }
     }catch(...){failures=1;finished=ticket.load();owner.triggerAsyncUpdate();}
   }
 }
 std::atomic<int> cacheMB{2048};
 std::atomic<bool> useStream{true};
};

Processor::Processor():AudioProcessor([]{
  BusesProperties b;
  for(int i=0;i<16;++i)b.addBus(false,i==0?"Main":"Out "+String(i+1),AudioChannelSet::stereo(),i==0);
  return b;
}()),impl(std::make_unique<Impl>(*this)){
 wetAutomation.install(*this);
 openCatalog();
 int initialIndex=0;
 for(int i=0;i<(int)devices.size();i++)if(devices[i].name=="Acetone Rhythm-Ace-FR6")initialIndex=i;
 if(!devices.empty())loadDevice(initialIndex);
 bankManager=std::make_unique<Presets>(*this);
 auto last=paths::roaming().getChildFile("midi-folder.txt").loadFileAsString().trim();
 if(File::isAbsolutePath(last))setClipFolder(File(last));
 impl->startTimerHz(30);
}
Processor::~Processor(){impl.reset();cancelPendingUpdate();}
AudioProcessorEditor* Processor::createEditor(){return makeEditor(*this);}
File Processor::rootFolder()const{return impl->root;}
void Processor::openCatalog(){
 impl->ids.clear();devices.clear();sounds.clear();recent.clear();browsing=loaded=-1;
 auto doc=JSON::parse(database(impl->root).getChildFile("catalog.json"));
 impl->libraryBytes=(int64)doc["floatBytes"];
 if(auto list=doc["machines"].getArray())for(auto& x:*list){
   Device d;d.name=x["folder"].toString();d.make=x["manufacturer"].toString();d.alias=x["alias"].toString();
   impl->ids[d.name]=x["id"].toString();
   d.family=x["family"].toString();d.count=x["count"];d.key=x["key"].toString();
   if(auto a=x["tags"].getArray())for(auto& t:*a)d.tags+=t.toString()+" ";
   auto counts=x["categories"];
   int drumHits=0;
   for(auto key:{"Kick","Snare","OpenHat","ClosedHat","Hat","Rim","Clap","Tom","LowTom","HighTom","Cymbal","Perc"})
     drumHits+=(int)counts[key];
   // Resonant drum hits can score highly on pitch correlation.
   d.keyboard=d.count==1||((bool)x["keyboardSuggested"]&&drumHits*5<d.count);
   d.type=d.name.containsIgnoreCase("MPC")||d.name.containsIgnoreCase("sampler")?types[1]:
      (d.name.containsIgnoreCase("percussion")?types[3]:(d.keyboard&&d.count>1?types[2]:types[0]));
   devices.push_back(d);
 }
 auto user=JSON::parse(database(impl->root).getChildFile("devices.json"));
 for(auto& d:devices){
    auto v=user.getProperty(d.key,var());if(!v.isObject())continue;
    d.rating=v["rating"];d.favourite=v["favourite"];d.decade=v["decade"];d.photo=v["photo"].toString();
    d.type=v["type"].toString();d.tags=v["tags"].toString();d.alias=v["alias"].toString();
    d.make=v["make"].toString();d.family=v["family"].toString();
 }
 std::stable_sort(devices.begin(),devices.end(),[](auto& a,auto& b){
   if(auto n=a.make.compareNatural(b.make))return n<0;
   if(auto n=a.family.compareNatural(b.family))return n<0;
   return a.name.compareNatural(b.name)<0;
 });
 status=devices.empty()?ru("Select the Samples folder"):String(devices.size())+ru(" devices");
 ++revision;
}
void Processor::browse(int i){
 if(!isPositiveAndBelow(i,(int)devices.size()))return;
 browsing=i;sounds=readSounds(impl->root,devices[i]);++revision;
}
void Processor::loadDevice(int i,int page){
 if(!isPositiveAndBelow(i,(int)devices.size()))return;
 if(loaded>=0&&loaded!=i)impl->other=snapshot();
 if(browsing!=i||impl->localProfile.isObject())browse(i);
 impl->localProfile=var();
 loaded=i;
 auto prefs=JSON::parse(indexFile(impl->root,devices[i].key,true));
 auto config=readRoles(prefs["roleRules"]);
 roles.fallback=config.fallback;roles.pitchToms=config.pitchToms;roles.tomStep=config.tomStep;
 variantMode=variant(prefs["variants"]);keyboardSound=jlimit(0,jmax(0,(int)sounds.size()-1),(int)prefs["keyboardSound"]);
 keyboard=prefs["keyboard"].toString()=="auto"?devices[i].keyboard:(bool)prefs["keyboard"];
 recent.erase(std::remove(recent.begin(),recent.end(),i),recent.end());recent.insert(recent.begin(),i);
 if(recent.size()>30)recent.pop_back();
 impl->source=sounds;
 impl->maps.clear();impl->poolReady=false;
 applyBank(page);
}
void Processor::applyBank(int n){
 auto& e=*impl;e.lost=0;
 roles.slots.fill(-1);
 variationMode.fill(0);variationCount.fill(0);e.compact=usingAutoKit();
 if(e.compact){rebuildAuto();return;}
 if(!keyboard&&e.maps.empty())e.maps=mapSounds(e.source,variantMode);
 banks=keyboard?1:jmax(1,(int)e.maps.size());bank=jlimit(0,banks-1,n);
 for(int i=0;i<128;i++){
   auto& set=e.plan[i];set.clear();
   if(keyboard&&isPositiveAndBelow(keyboardSound,(int)e.source.size()))set.push_back(e.source[keyboardSound]);
   else if(!e.maps.empty())for(auto j:e.maps[bank][i])set.push_back(e.source[j]);
   pads[i]=set.empty()?Sound{}:set.front();
   assignPad(settings.pads[i],pads[i]);
 }
 publish();
}
void Processor::useAutoKit(bool on){
 autoKit=on;
 if(!keyboard&&loaded>=0)applyBank(0);else changeRoles();
}
void Processor::rebuildAuto(){
 auto& e=*impl;bank=0;banks=1;
 if(!e.poolReady){e.pool=buildAutoKit(e.source);e.poolReady=true;}
 auto file=indexFile(e.root,devices[loaded].key,true);
 auto prefs=JSON::parse(file);
 auto pins=prefs["rolePins"];auto choices=obj();
 for(int r=0;r<128;++r){
   e.plan[r].clear();pads[r]={};settings.pads[r]={};
   if(r<27||r>90)continue;
   auto& candidates=e.pool.candidates[r];
   int selected=candidates.empty()?-1:candidates.front();
   auto key="r"+String(r);
   auto pin=pins.getProperty(key,var()).toString();
   if(pin.isNotEmpty())for(int i=0;i<(int)e.source.size();++i)if(e.source[i].id==pin){selected=i;break;}
   if(selected<0)continue;
   auto& s=e.source[selected];e.plan[r]={s};pads[r]=s;assignPad(settings.pads[r],s);
   roles.slots[r]=r;
   put(choices,key,s.id);
 }
 if(prefs.isObject()&&JSON::toString(prefs["representatives"])!=JSON::toString(choices)){
   put(prefs,"representatives",choices);prefs.getDynamicObject()->setProperty("schema",2);
   if(!file.replaceWithText(JSON::toString(prefs)))status=ru("Could not save Auto Kit");
 }
 publish();
}
int Processor::currentVariant(int r)const{
 if(!isPositiveAndBelow(r,128)||browsing!=loaded)return -1;
 int slot=roleTable.roles[r].pad;if(slot<0)return -1;
 for(int i=0;i<(int)sounds.size();++i)if(sounds[i].id==pads[slot].id&&sounds[i].folder==pads[slot].folder)return i;
 return -1;
}
std::vector<int> Processor::variantsFor(int r)const{
 if(!isPositiveAndBelow(r,128)||loaded<0||browsing!=loaded)return {};
 if(!impl->poolReady){impl->pool=buildAutoKit(impl->source);impl->poolReady=true;}
 int via=candidateRole(impl->pool,roles,r);
 if(via<0)return {};
 return similarSounds(sounds,impl->pool.candidates[via],currentVariant(r));
}
void Processor::selectVariant(int r,int i){
 if(!isPositiveAndBelow(r,128)||!isPositiveAndBelow(i,(int)sounds.size())||browsing!=loaded)return;
 int slot=r;
 if(!usingAutoKit()){
   int found=roleTable.roles[r].pad;
   if(found>=0&&roleTable.roles[r].used==r)slot=found;
 }
 roles.slots[r]=slot;variationMode[slot]=0;variationCount[slot]=1;
 bool empty=pads[slot].name.isEmpty();
 pads[slot]=sounds[i];impl->plan[slot]={sounds[i]};
 if(empty)assignPad(settings.pads[slot],sounds[i]);
 publish();
}
void Processor::pinVariant(int r){
 auto index=currentVariant(r);
 if(index<0||loaded<0)return;
 auto f=indexFile(impl->root,devices[loaded].key,true);auto prefs=JSON::parse(f);
 if(!prefs.isObject())return;
 auto pins=prefs["rolePins"].clone();if(!pins.isObject())pins=obj();
 put(pins,"r"+String(r),sounds[index].id);put(prefs,"rolePins",pins);put(prefs,"schema",2);
 status=f.replaceWithText(JSON::toString(prefs))?ru("Sound pinned"):ru("Could not save profile");++revision;
}
void Processor::setVariation(int r,int mode,int count){
 int current=currentVariant(r);
 if(!usingAutoKit()||current<0)return;
 auto ids=variantsFor(r);
 auto layer=soundLayers(sounds,ids,current);
 if(layer.mode==mode&&layer.members.size()>1)ids=layer.members;
 int n=mode==0?1:mode==3?3:jlimit(2,16,count);
 if(mode==0)ids={current};
 if((int)ids.size()<n){status=ru("Not enough variations for this role");++revision;return;}
 ids.resize(n);
 if(mode==3)std::stable_sort(ids.begin(),ids.end(),[&](int a,int b){return sounds[a].loudness<sounds[b].loudness;});
 auto& plan=impl->plan[r];plan.clear();for(int i:ids)plan.push_back(sounds[i]);
 pads[r]=plan.front();roles.slots[r]=r;variationMode[r]=mode;variationCount[r]=n;publish();
}
void Processor::setBank(int n){if(loaded>=0&&!keyboard&&n>=0&&n<banks&&bank!=n)applyBank(n);}
void Processor::setVariants(int mode){
 if(loaded<0)return;
 variantMode=jlimit(0,3,mode);
 auto file=indexFile(impl->root,devices[loaded].key,true);
 auto v=JSON::parse(file);
 if(v.isObject()){put(v,"variants",modes[variantMode]);file.replaceWithText(JSON::toString(v));}
 impl->maps.clear();applyBank(0);
}
void Processor::setKeyboard(bool enable,int index){
 if(browsing<0||sounds.empty())return;
 if(loaded!=browsing)loadDevice(browsing);
 keyboard=enable;keyboardSound=jlimit(0,(int)sounds.size()-1,index);
 auto file=indexFile(impl->root,devices[loaded].key,true);auto prefs=JSON::parse(file);
 if(prefs.isObject()){put(prefs,"keyboard",enable);put(prefs,"keyboardSound",keyboardSound);file.replaceWithText(JSON::toString(prefs));}
 applyBank(0);
}
void Processor::updateDevice(int n){
 if(!isPositiveAndBelow(n,(int)devices.size()))return;
 auto& d=devices[n];
 auto f=database(impl->root).getChildFile("devices.json");auto all=JSON::parse(f);
 if(!all.isObject())all=obj();auto v=obj();
 put(v,"tags",d.tags);put(v,"make",d.make);put(v,"family",d.family);put(v,"alias",d.alias);
 put(v,"photo",d.photo);put(v,"decade",d.decade);put(v,"type",d.type);
 put(v,"rating",d.rating);put(v,"favourite",d.favourite);
 put(all,d.key,v);f.replaceWithText(JSON::toString(all));
 auto profile=indexFile(impl->root,d.key,true);auto x=JSON::parse(profile);
 if(x.isObject()){
   put(x,"manufacturer",d.make);put(x,"family",d.family);put(x,"alias",d.alias);put(x,"photo",d.photo);
   Array<var> tags;for(auto& tag:StringArray::fromTokens(d.tags,", ",""))if(tag.isNotEmpty())tags.add(tag);
   put(x,"tags",tags);profile.replaceWithText(JSON::toString(x));
 }
 ++revision;
}
void Processor::updateSound(int i){
 if(!isPositiveAndBelow(i,(int)sounds.size())||browsing<0)return;
 auto& s=sounds[i];auto f=indexFile(impl->root,devices[browsing].key,true);
 auto prefs=JSON::parse(f);if(!prefs.isObject())return;
 auto overrides=prefs["sounds"];if(!overrides.isObject())overrides=obj();
 auto v=obj();put(v,"name",s.name);put(v,"category",s.category);put(v,"gain",s.gain);
 put(v,"choke",s.choke);put(v,"note",s.note);put(v,"root",s.root);put(overrides,s.id,v);
 put(prefs,"sounds",overrides);f.replaceWithText(JSON::toString(prefs));
 if(browsing==loaded){
   const bool remap=isPositiveAndBelow(i,(int)impl->source.size())&&impl->source[i].note!=s.note;
   impl->source=sounds;impl->poolReady=false;impl->maps.clear();
   if(remap&&!keyboard&&s.note>=0){
     int old=-1;
     for(int n=0;n<128;n++)if(pads[n].file==s.file){old=n;break;}
     if(old>=0&&old!=s.note)swapPads(old,s.note);
     else if(old<0)assign(s.note,i);
   }
 }
 for(int n=0;n<128;++n)if(pads[n].file==s.file){
   pads[n]=s;impl->plan[n].front()=s;
   auto& p=settings.pads[n];p.root=s.root;p.gain=s.gain;p.choke=s.choke;p.bus=busFor(s.category);
 }
 roleTable=buildRoles(roles,pads);++revision;commit();
}
namespace {
// Absolute local reference, never indexed or resolved by a name search in the library.
bool inspectWav(const String& path,Sound& s){
 if(!path.endsWithIgnoreCase(".wav")||!File::isAbsolutePath(path)||path.length()>32767)return false;
 #if JUCE_WINDOWS
 if(path.length()<7||!String("ABCDEFGHIJKLMNOPQRSTUVWXYZ").containsChar(CharacterFunctions::toUpperCase(path[0]))||
    path[1]!=':'||(path[2]!='\\'&&path[2]!='/')||path.substring(2).containsChar(':'))return false;
 #endif
 const File f(path);
 if(!f.existsAsFile()||f.getSize()<44||f.getSize()>0x7fffffff)return false;
 auto input=f.createInputStream();if(!input)return false;
 if(input->readInt()!=0x46464952)return false;
 const auto limit=int64(input->readInt())+8;
 if(limit>input->getTotalLength()||limit<44||input->readInt()!=0x45564157)return false;
 int64 payload=0;
 for(int k=0;k<1024&&input->getPosition()+8<=limit;k++){
   auto tag=input->readInt(),bytes=input->readInt();
   auto next=input->getPosition()+int64(bytes);
   if(bytes<0||next>limit)return false;
   if(tag==0x61746164){
     if(payload||!bytes)return false;
     payload=bytes;
   }else if(bytes>8*1024*1024)return false;
   if(next>=limit)break;
   if(!input->setPosition(next+(bytes&1)))return false;
 }
 if(!payload||!input->setPosition(0))return false;
 WavAudioFormat format;
 std::unique_ptr<AudioFormatReader> r(format.createReaderFor(input.release(),true));
 if(!r||r->numChannels<1||r->numChannels>2||!(r->sampleRate>=1000&&r->sampleRate<=384000)||
    r->lengthInSamples<1||r->bitsPerSample<8||r->bitsPerSample>32||
    r->lengthInSamples*r->numChannels*r->bitsPerSample/8>payload)return false;
 AudioBuffer<float> data(int(r->numChannels),256);
 for(int j=0;j<64;j++){
   auto start=r->lengthInSamples*j/64;
   auto n=int(jmin<int64>(256,r->lengthInSamples-start));
   if(!r->read(&data,0,n,start,true,true))return false;
   auto amp=data.getMagnitude(0,n);if(!std::isfinite(amp))return false;
   s.wave[j]=jmin(1.f,amp);
 }
 s.file=f;s.path=f.getFullPathName();s.name=f.getFileNameWithoutExtension();s.seconds=float(r->lengthInSamples/r->sampleRate);
 return s.name.isNotEmpty();
}
}
int Processor::assignWav(int target,const String& path,bool role){
 if(!isPositiveAndBelow(target,128))return -1;
 if(keyboard){status=ru("Switch from Keys to Pads to assign a WAV");return -1;}
 int slot=target;
 if(role){
   auto route=roleTable.roles[target];
   if(route.used==target&&route.pad>=0)slot=route.pad;
   else if(!impl->plan[slot].empty()){
     slot=-1;
     for(int i=127;i>=0;--i)if(impl->plan[i].empty()){slot=i;break;}
     if(slot<0){status=ru("No free pad for this role");return -1;}
   }
 }
 Sound s;
 if(!inspectWav(path,s)){status=ru("Check the WAV path and format (mono or stereo, up to 2 GB)");return -1;}
 s.category=pads[slot].category.isNotEmpty()?pads[slot].category:String("Other");
 s.id="wav:"+String::toHexString(s.path.hashCode64());s.root=slot;
 if(impl->plan[slot].empty())assignPad(settings.pads[slot],s);
 pads[slot]=s;impl->plan[slot]={s};
 variationMode[slot]=0;variationCount[slot]=1;
 if(role||(roles.enabled&&roles.slots[target]<0&&roleName(target).isNotEmpty()))roles.slots[target]=slot;
 publish();return slot;
}
void Processor::assign(int n,int i){
 if(!isPositiveAndBelow(n,128)||!isPositiveAndBelow(i,(int)sounds.size()))return;
 if(keyboard){keyboard=false;applyBank(0);}
 impl->plan[n]={sounds[i]};pads[n]=sounds[i];assignPad(settings.pads[n],pads[n]);publish();
}
void Processor::clearPad(int n){
 if(!isPositiveAndBelow(n,128))return;
 impl->plan[n].clear();pads[n]={};settings.pads[n]={};settings.rack.pad[n]={};publish();
}
void Processor::swapPads(int a,int b){
 if(!isPositiveAndBelow(a,128)||!isPositiveAndBelow(b,128))return;
 std::swap(impl->plan[a],impl->plan[b]);std::swap(pads[a],pads[b]);std::swap(settings.pads[a],settings.pads[b]);
 std::swap(settings.rack.pad[a],settings.rack.pad[b]);
 for(auto& slot:roles.slots)if(slot==a)slot=b;else if(slot==b)slot=a;
 publish();
}
void Processor::memory(int mb,bool streaming){budgetMB=jlimit(64,24576,mb);stream=streaming;publish();}
void Processor::changeRoles(bool saveMachine){
 if(impl->compact!=usingAutoKit()&&loaded>=0&&!keyboard){applyBank(0);return;}
 if(saveMachine&&isPositiveAndBelow(loaded,(int)devices.size())){
   auto file=indexFile(impl->root,devices[loaded].key,true);
   auto prefs=JSON::parse(file);
   if(prefs.isObject()){
     auto rules=saveRoles(roles,true);
     put(prefs,"roleRules",rules);
     if(impl->localProfile.isObject())put(impl->localProfile,"roleRules",rules);
     if(!file.replaceWithText(JSON::toString(prefs)))status=ru("Could not write profile");
   }else status=ru("Device profile not found");
 }
 roleTable=buildRoles(roles,pads);++revision;if(clipActive)updateClip();else commit();
}
void Processor::hitRole(int role,float velocity){
 if(!isPositiveAndBelow(role,128))return;
 auto w=impl->events.write(1);if(w.blockSize1)impl->queue[w.startIndex1]={role,velocity,true};
}
void Processor::publish(){
 roleTable=buildRoles(roles,pads);
 auto& e=*impl;
 if(clipActive&&!previewing)syncClip();
 auto task=std::make_unique<Job>();
 task->root=e.root;
 if(!usingAutoKit()&&!stream&&e.libraryBytes>0&&e.libraryBytes*std::max(1.,e.rate.load()/44100.)<double(budgetMB-64)*1048576.)
   task->all=devices;
 task->ticket=++e.ticket;task->plan=e.plan;task->variant=usingAutoKit()?0:variantMode;task->perPad=variationMode;task->budget=budgetMB;
 task->compact=usingAutoKit();task->keyboard=keyboard;task->stream=stream;e.cacheMB=budgetMB;e.useStream=stream;
 progress=0;status=ru("Loading…");++revision;
 if(!usingAutoKit())for(int n:{loaded-1,loaded+1})if(loaded>=0&&isPositiveAndBelow(n,(int)devices.size())){
   task->root=e.root;task->warm.push_back(devices[n]);
 }
 commit();
 {std::lock_guard l(e.lock);e.job=std::move(task);}
 e.cv.notify_one();
}
void Processor::audition(int i){
 if(!isPositiveAndBelow(i,(int)sounds.size()))return;
 {std::lock_guard l(impl->lock);impl->preview=sounds[i];}impl->cv.notify_one();
}
void Processor::hit(int n,float velocity){
 if(!isPositiveAndBelow(n,128))return;
 auto w=impl->events.write(1);if(w.blockSize1)impl->queue[w.startIndex1]={n,velocity};
}
void Processor::chooseLibrary(File f){
 if(!f.isDirectory()||impl->scanning)return;
 impl->root=f;
 if(database(f).getChildFile("catalog.json").existsAsFile()){
   openCatalog();if(!devices.empty())loadDevice(0);
 }else rescan();
}
void Processor::rescan(){
 if(impl->scanning.exchange(true))return;
 status=ru("Indexing…");progress=0;
 {std::lock_guard l(impl->lock);impl->scanRoot=impl->root;}
 impl->cv.notify_one();++revision;
}

void Processor::prepareToPlay(double rate,int block){
 auto& e=*impl;
 std::lock_guard l(e.preparing);
 e.maxBlock=jmax(2048,block);e.scratch.setSize(256,e.maxBlock);e.mix.setSize(getTotalNumOutputChannels(),e.maxBlock);
 e.capturePads.ensureSize(4096);
 e.steps.ensureSize(512*1024);e.clipMidi.ensureSize(512*1024);e.playing=false;e.rate=rate;e.engine.prepare(rate,e.maxBlock);e.rack.prepare(rate,e.maxBlock);
 e.alternate.prepare(rate,e.maxBlock);e.otherPads.setSize(256,e.maxBlock);
 e.otherMix.setSize(e.mix.getNumChannels(),e.maxBlock);
 if(e.ready.exchange(true))e.republish=true;
 e.cv.notify_one();
}
void Processor::releaseResources(){}
void Processor::reserveAmount(const RackParams* a,const RackParams* b){
 impl->rack.reserve(a,Rack::Layer::amount,b);
}
void Processor::sendMorph(const Settings* a,const Settings* b,float value){
 impl->rack.reserve(a?&a->rack:nullptr,Rack::Layer::morph);
 impl->alternate.reserve(b?&b->rack:nullptr,Rack::Layer::morph);
 auto& f=impl->fade;
 if(a&&b){
   auto state=std::make_unique<Crossfade>();state->a=*a;state->b=*b;
   state->mix=value;state->enabled=true;f.send(std::move(*state));
 }else f.send({});
}
#include "ClipSession.inc"
void Processor::importMidi(File f){
 MemoryBlock bytes;MidiClip c;c.name=f.getFileNameWithoutExtension();
 if(!f.hasFileExtension("mid;midi")||f.getSize()>8388608||!f.loadFileAsData(bytes)){status=ru("Cannot open MIDI file (8 MB max)");++revision;return;}
 auto result=parseClip(bytes,c);
 if(result.failed()){status=result.getErrorMessage();++revision;return;}
 auto relative=clipFolder!=File()&&f.isAChildOf(clipFolder)?f.getRelativePathFrom(clipFolder):f.getFileName();
 appendClip(std::move(c),bytes,relative,true);
}
void Processor::updateClip(){
 if(currentClip()){clipRecords[clipIndex].options=clipOptions;clipRecords[clipIndex].map=roles.map;}
 syncClip();commit();
}
void Processor::syncClip(){
 auto config=roles;config.enabled=roles.enabled&&!keyboard;
 auto* c=currentClip();
 if(c&&clipActive)impl->player.compile(*c,clipOptions,config);
 else impl->player.compile({},clipOptions,config);
 impl->clipTransport.send({clipActive&&c!=nullptr,clipPlay,clipFollow,c?c->bpmAt(0):120.,clipOptions.transpose});
}
void Processor::setDemo(bool on){
 if(on&&clipActive){clipActive=clipPlay=false;updateClip();}
 auto& bank=presets();
 if(!impl->beats.compile(bank.pattern,pads)){
   status=ru("Unsupported pattern");on=false;
 }
 impl->transport.send({on,bank.followHost,jlimit(40.,220.,(double)bank.pattern.getProperty("bpm",110.))});
}
Result Processor::exportPattern(File file,int bars){
 if(!impl->beats.compile(presets().pattern,pads))return Result::fail(ru("Check the pattern tracks"));
 return impl->beats.exportMidi(file,bars);
}
void Processor::resetLocalProfile(){
 if(loaded<0)return;
 impl->localProfile=obj();put(impl->localProfile,"sounds",obj());
 put(impl->localProfile,"keyboard","auto");put(impl->localProfile,"variants","separate");
 browsing=loaded;impl->source=sounds=readSounds(impl->root,devices[loaded],impl->localProfile);
 keyboard=devices[loaded].keyboard;keyboardSound=variantMode=0;
 impl->maps.clear();impl->poolReady=false;applyBank(0);
}
var Processor::profile()const{
 if(loaded<0)return {};
 if(impl->localProfile.isObject())return impl->localProfile;
 return JSON::parse(indexFile(impl->root,devices[loaded].key,true));
}
bool Processor::isBusesLayoutSupported(const BusesLayout& layout)const{
 if(!layout.inputBuses.isEmpty()||layout.getMainOutputChannelSet()!=AudioChannelSet::stereo())return false;
 bool disabled=false;
 for(auto& set:layout.outputBuses){
   if(set.isDisabled())disabled=true;
   else if(disabled||set!=AudioChannelSet::stereo())return false;
 }
 return true;
}
void Processor::processBlock(AudioBuffer<float>& out,MidiBuffer& midi){
 ScopedNoDenormals denormals;
 auto& e=*impl;out.clear();
 if(!e.ready||out.getNumChannels()<2||out.getNumChannels()!=e.mix.getNumChannels()){midi.clear();return;}
 e.engine.setOffline(isNonRealtime());
 const bool previousCompact=e.kits.front().compact;
 bool switched=e.kits.receive();
 if(switched){
   if(previousCompact&&e.kits.front().compact)e.engine.releaseHeld();
   else e.engine.stop();
   e.activeTicket=e.kits.front().ticket;
 }
 bool changed=e.params.receive();
 if((switched||changed)&&e.params.front().ticket==e.activeTicket){
   auto& state=e.params.front();e.running=state.data;e.routes=state.routes;e.byRole=state.byRole;
 }
 const bool morphing=bankManager&&bankManager->renderAmount(e.running);
 const auto& committed=e.params.front().data.rack;
 for(int i=0;i<8;i++){
   const auto v=e.macros[i]->get();
   if(!morphing||v!=committed.macros[i])e.running.rack.macros[i]=v;
 }
 wetAutomation.read(e.running.rack,morphing?&committed:nullptr);
 e.transport.receive();
 auto transport=e.transport.front();
 e.clipTransport.receive();
 const auto& ct=e.clipTransport.front();
 bool playing=ct.active?ct.play:transport.enabled;
 double ppq=e.playing?e.nextPPQ:0.0,bpm=transport.bpm;
 double barLength=0,barStart=0,hostPpq=0,hostTempo=120;
 bool hostPlaying=false;
 if(auto* head=getPlayHead())if(auto position=head->getPosition()){
   hostPlaying=position->getIsPlaying();
   if(auto tempo=position->getBpm())hostTempo=*tempo;
   if(auto time=position->getPpqPosition())hostPpq=*time;
   if(auto meter=position->getTimeSignature())barLength=4.*meter->numerator/jmax(1,meter->denominator);
   if(auto bar=position->getPpqPositionOfLastBarStart())barStart=*bar;
   else if(barLength>0)barStart=std::floor(hostPpq/barLength)*barLength;
 }
 if(!localCapture())e.capture.process(midi,out.getNumSamples(),e.rate.load(),hostTempo,hostPpq,hostPlaying,barLength,barStart);
 if(ct.active)bpm=ct.play?ct.bpm:hostTempo;
 if(ct.active?(ct.follow&&!ct.play):(transport.follow&&!transport.enabled)){
    playing=hostPlaying;ppq=hostPpq;bpm=hostTempo;
 }
 if(ct.play){barLength=barStart=0;}
 if(!std::isfinite(ppq)||!std::isfinite(bpm)||bpm<=0||bpm>2000||std::abs(ppq)>1.e10){
   playing=false;ppq=0;bpm=110;
 }
 auto padInput=e.events.read(e.events.getNumReady());
 if(localCapture()&&e.capture.active()){
   e.capturePads.clear();
   padInput.forEach([&](int index){
     auto m=e.queue[index];
     auto v=uint8(jlimit(0,127,roundToInt(m.velocity*127.f)));
     e.capturePads.addEvent(v?MidiMessage::noteOn(10,m.note,v):MidiMessage::noteOff(10,m.note),0);
   });
   if(!playing)bpm=e.localTempo.load();
   e.capture.processLocal(midi,e.capturePads,out.getNumSamples(),e.rate.load(),bpm,ppq,playing);
 }
 const double fxTempo=localCapture()?bpm:hostTempo;
 e.rack.setTempo(fxTempo);e.alternate.setTempo(fxTempo);
 e.steps.clear();
 e.beats.render(e.steps,out.getNumSamples(),e.rate.load(),bpm,ppq,playing&&!ct.active);
 e.clipMidi.clear();
 e.player.render(e.clipMidi,out.getNumSamples(),e.rate.load(),bpm,ppq,playing&&ct.active,barLength,barStart);
 e.nextPPQ=ppq+out.getNumSamples()*bpm/(60.*e.rate.load());e.playing=playing;
 loopPosition.store(e.player.loopPosition(),std::memory_order_relaxed);
 transportTempo.store(bpm);
 currentStep=playing?(ct.active?int(std::floor(4*std::fmod(ppq+4.*(1+std::floor(std::abs(ppq)/4)),4.)))%16:e.beats.cursor(ppq)):-1;
 bool fading=e.fade.front().enabled;
 if(e.fade.receive()&&!fading)e.wet=e.fade.front().mix;
 auto& cross=e.fade.front();
 if(fading&&!cross.enabled)e.alternate.stopMorph();
 if(e.auditions.receive())e.engine.audition(e.auditions.front().sample);
 auto play=[&](int n,float velocity,int origin=0){
   const int source=n+128*origin;
   if(velocity<=0){e.engine.release(source);return;}
   float semitones=origin==3&&!e.byRole?(float)ct.transpose[n]:0;int choke=0;
   if(origin==2||((origin==1||origin==3)&&e.byRole)){
     const auto& route=origin==2?e.routes.roles[n]:e.routes.notes[n];
     if(origin==1&&(route.pad<0||route.used!=route.role))e.warning.store(n);
     if(!isPositiveAndBelow(route.pad,128))return;
     n=route.pad;velocity*=route.gain;semitones=route.semitones+(origin==3?ct.transpose[route.role]:0);choke=route.choke;
   }
   e.engine.trigger(n,velocity,e.kits.front().kit,e.running,source,semitones,choke);e.rack.trigger(n,velocity);if(cross.enabled)e.alternate.trigger(n,velocity);
   activity[n].store(velocity);
 };
 for(auto& value:activity)value.store(value.load()*.87f);
 padInput.forEach([&](int index){auto m=e.queue[index];play(m.note,m.velocity,m.role?2:0);});
 int position=0;
 auto render=[&](int end){
   while(position<end){
     int n=jmin(end-position,e.maxBlock);
     e.scratch.clear(0,n);
     std::bitset<128> activePads;
     e.engine.render(e.scratch,0,n,e.running,&activePads);
     float* ptr[32];
     for(int i=0;i<out.getNumChannels();i++)ptr[i]=out.getWritePointer(i,position);
     // JUCE's pointer-based view allocates a pointer table for 32 channels.
     // Use the preallocated output scratch for all routings.
     e.mix.clear(0,n);
     if(cross.enabled){
       for(int i=0;i<256;i++)e.otherPads.copyFrom(i,0,e.scratch,i,0,n);
       e.otherMix.clear(0,n);
       e.rack.process(e.scratch,e.mix,0,n,cross.a,&activePads);
       e.alternate.process(e.otherPads,e.otherMix,0,n,cross.b,&activePads);
       float step=1.f/(float)(e.rate.load()*.01);
       for(int k=0;k<n;k++){
         e.wet+=jlimit(-step,step,cross.mix-e.wet);
         for(int i=0;i<out.getNumChannels();i++){
           float x=e.mix.getSample(i,k),y=e.otherMix.getSample(i,k);
           e.mix.setSample(i,k,e.wet==1.f?y:x+(y-x)*e.wet);
         }
       }
     }else e.rack.process(e.scratch,e.mix,0,n,e.running,&activePads);
     e.engine.mixPreview(e.mix,n,previewLevel.load(std::memory_order_relaxed));
     for(int i=0;i<out.getNumChannels();i++)FloatVectorOperations::copy(ptr[i],e.mix.getReadPointer(i),n);
     position+=n;
   }
 };
 auto host=midi.begin(),seq=e.steps.begin(),clip=e.clipMidi.begin();
 while(host!=midi.end()||seq!=e.steps.end()||clip!=e.clipMidi.end()){
   const int a=host==midi.end()?INT_MAX:(*host).samplePosition;
   const int b=seq==e.steps.end()?INT_MAX:(*seq).samplePosition;
   const int c=clip==e.clipMidi.end()?INT_MAX:(*clip).samplePosition;
   int origin=a<=b&&a<=c?1:b<=c?0:3;
   auto m=origin==1?*host:origin==0?*seq:*clip;
   if(origin==1)++host;else if(origin==0)++seq;else ++clip;
   if(m.numBytes<2)continue;
   render(jlimit(position,out.getNumSamples(),m.samplePosition));
   int type=m.data[0]&0xf0,key=m.data[1]&127;
   if(type==0xc0)e.requested=key;
   else if(m.numBytes>=3){
     int v=m.data[2]&127;
     if(type==0x90)play(key,v/127.f,origin);
     if(type==0x80)play(key,0,origin);
     if(type==0xb0){
       if(key==0||key==32)e.requested=v;
       if(key==120||key==123)e.engine.stop();
     }
   }
 }
 render(out.getNumSamples());midi.clear();
 for(int i=0;i<2;++i)levels[i]=jmax(levels[i].load()*.9f,out.getMagnitude(i,0,out.getNumSamples()));
}
namespace {
var channel(const Bus& b){
 auto v=obj();put(v,"gain",b.gain);put(v,"pan",b.pan);put(v,"send",b.send);put(v,"out",b.output);
 put(v,"mute",b.mute);put(v,"solo",b.solo);return v;
}
void unpack(Bus& b,const var& v){
 b.gain=jlimit(0.f,8.f,(float)v.getProperty("gain",1.0));b.pan=jlimit(-1.f,1.f,(float)v["pan"]);
 b.send=jlimit(0.f,1.f,(float)v["send"]);b.output=jlimit(0,15,(int)v["out"]);
 b.mute=v["mute"];b.solo=v["solo"];
}
}
var Processor::snapshot() const{
 var doc=obj();
 put(doc,"schema",4);if(!clips.empty())put(doc,"midi",clipState());put(doc,"autoKit",autoKit);put(doc,"roles",saveRoles(roles));put(doc,"bank",bank);put(doc,"keyboard",keyboard);put(doc,"keyboardSound",keyboardSound);
 put(doc,"variant",variantMode);put(doc,"master",settings.master);put(doc,"voices",settings.voices);
 put(doc,"stream",stream);put(doc,"budget",budgetMB);
 if(loaded>=0){put(doc,"machine",devices[loaded].name);put(doc,"machineId",impl->ids[devices[loaded].name]);}
 if(impl->localProfile.isObject())put(doc,"profile",impl->localProfile);
 if(impl->root!=initial())put(doc,"library",impl->root.getFullPathName());
 Array<var> list,buses;
 for(auto& b:settings.buses)buses.add(channel(b));
 for(int i=0;i<128;i++){
   if(impl->plan[i].empty())continue;
   auto& p=settings.pads[i];auto v=channel(p);
   put(v,"variation",variationMode[i]);put(v,"note",i);put(v,"bus",p.bus);put(v,"choke",p.choke);put(v,"root",p.root);put(v,"mode",p.mode);
   put(v,"tune",p.tune);put(v,"start",p.start);put(v,"end",p.end);put(v,"reverse",p.reverse);
   if(p.feel!=Expression{})put(v,"feel",feelToVar(p.feel));
   put(v,"fadeIn",p.fadeIn);put(v,"fadeOut",p.fadeOut);put(v,"decayMs",p.decayMs);
   Array<var> refs;
   for(auto& s:impl->plan[i]){
     auto ref=obj();
     if(s.folder.isEmpty()&&s.id.startsWith("wav:"))put(ref,"externalWav",s.path);
     else{put(ref,"folder",s.folder);put(ref,"machineId",impl->ids[s.folder]);put(ref,"path",s.path);}
     put(ref,"id",s.id);
     put(ref,"name",s.name);put(ref,"category",s.category);refs.add(ref);
   }
   put(v,"samples",refs);list.add(v);
 }
 put(doc,"pads",list);put(doc,"buses",buses);put(doc,"rack",rackToVar(settings.rack));
 return doc;
}
void Processor::commit(){
 auto& e=*impl;
 e.rack.reserve(&settings.rack);
 for(int i=0;i<8;++i)if(e.macros[i]->get()!=settings.rack.macros[i])
   e.macros[i]->setValueNotifyingHost(settings.rack.macros[i]);
 wetAutomation.commit(settings.rack);
 e.params.send({settings,e.ticket.load(),roleTable,roles.enabled&&!keyboard});
 auto state=snapshot();
 if(bankManager){bankManager->edited(state);put(state,"presets",bankManager->state());}
 auto text=JSON::toString(state,true,10);
 std::lock_guard l(e.stateLock);e.saved.replaceAll(text.toRawUTF8(),text.getNumBytesAsUTF8());
}
void Processor::getStateInformation(MemoryBlock& bytes){
 {std::lock_guard l(impl->stateLock);bytes=impl->saved;}
 if(bytes.getSize()){
   auto doc=JSON::parse(String::fromUTF8((const char*)bytes.getData(),(int)bytes.getSize()));
   auto rack=doc["rack"];
   if(rack.isObject()){
     Array<var> values;for(auto* p:impl->macros)values.add(p->get());
     put(rack,"macros",values);
     auto params=rackFromVar(rack);wetAutomation.read(params);put(doc,"rack",rackToVar(params));
       put(doc,"monitorGain",previewLevel.load());
       if(bankManager)bankManager->writeAmount(doc);
     auto text=JSON::toString(doc,true,10);bytes.replaceAll(text.toRawUTF8(),text.getNumBytesAsUTF8());
   }
 }
}
void Processor::setStateInformation(const void* data,int size){
 if(!data||size<=0)return;
 auto v=JSON::parse(String::fromUTF8(static_cast<const char*>(data),size));
 if((int)v["schema"]<1||(int)v["schema"]>4)return;
 {std::lock_guard l(impl->stateLock);impl->restored=v;}
 if(MessageManager::getInstance()->isThisTheMessageThread())handleAsyncUpdate();else triggerAsyncUpdate();
}
void Processor::handleAsyncUpdate(){
 auto& e=*impl;
 var pending;
 {std::lock_guard l(e.stateLock);std::swap(pending,e.restored);}
 if(pending.isObject()){
   previewLevel=jlimit(0.f,1.f,(float)pending.getProperty("monitorGain",.65));
   restore(pending);
 }
 if(e.scanned.exchange(false)){
   e.scanning=false;openCatalog();if(!devices.empty())loadDevice(0);status=e.scanStatus;
 }
 if(e.finished.exchange(-1)==e.ticket.load()){
   int missing=e.lost+e.failures.load();
   status=missing?ru("Skipped sounds: ")+String(missing):ru("Ready");
 }
}
void Processor::restore(var doc,bool useState){
 autoKit=doc.getProperty("autoKit",true);variationMode.fill(0);variationCount.fill(0);
 roles=readRoles(doc["roles"]);
 if((int)doc["schema"]<2||!doc["roles"].isObject())roles.enabled=false;
 
 auto folder=doc["library"].toString();
 auto root=folder.isEmpty()?initial():File(folder);
 if(root!=impl->root){impl->root=root;openCatalog();}
 auto find=[&](String s,String id){
   int byName=-1,byHash=-1;
   auto hash=id.fromLastOccurrenceOf("-",false,false);
   for(int i=0;i<(int)devices.size();i++){
     auto& d=devices[i];if(d.name==s)byName=i;
     const auto& known=impl->ids[d.name];
     if(id.isNotEmpty()&&known==id)return i;
     if(hash.length()>=8&&known.endsWith("-"+hash))byHash=byHash==-1?i:-2;
   }
   return byName>=0?byName:byHash;
 };
 loaded=jmax(-1,find(doc["machine"].toString(),doc["machineId"].toString()));browsing=loaded;
 impl->localProfile=doc["profile"];
 sounds=loaded>=0?readSounds(root,devices[loaded],impl->localProfile):std::vector<Sound>{};
 impl->source=sounds;
 variantMode=jlimit(0,3,(int)doc["variant"]);keyboard=doc["keyboard"];keyboardSound=(int)doc["keyboardSound"];
 impl->compact=usingAutoKit();
 impl->poolReady=false;impl->maps.clear();
 if(!keyboard&&!usingAutoKit())impl->maps=mapSounds(sounds,variantMode);
 banks=keyboard||usingAutoKit()?1:jmax(1,(int)impl->maps.size());bank=jlimit(0,banks-1,(int)doc["bank"]);
 settings={};settings.master=jlimit(0.f,4.f,(float)doc.getProperty("master",1.));settings.voices=jlimit(1,128,(int)doc["voices"]);
 settings.rack=rackFromVar(doc["rack"]);stream=doc["stream"];budgetMB=jlimit(64,24576,(int)doc["budget"]);
 for(int i=0;i<6;i++)unpack(settings.buses[i],doc["buses"][i]);
 for(auto& p:impl->plan)p.clear();
 for(auto& p:pads)p={};
 std::map<int,std::vector<Sound>> sources;
 // The current device already owns its metadata.
 int missing=0;
 if(auto list=doc["pads"].getArray())for(auto& v:*list){
   int i=(int)v["note"];if(!isPositiveAndBelow(i,128))continue;
   auto& p=settings.pads[i];unpack(p,v);p.bus=jlimit(0,5,(int)v["bus"]);p.choke=v["choke"];
   p.root=jlimit(0,127,(int)v["root"]);p.mode=jlimit(0,2,(int)v["mode"]);p.reverse=v["reverse"];
   p.tune=jlimit(-96.f,96.f,(float)v["tune"]);p.start=jlimit(0.f,1.f,(float)v["start"]);
   p.end=jlimit(0.f,1.f,(float)v["end"]);p.feel=feelFromVar(v["feel"]);p.fadeIn=v["fadeIn"];p.fadeOut=v["fadeOut"];p.decayMs=jlimit(0.f,8000.f,(float)v["decayMs"]);
   if(auto refs=v["samples"].getArray())for(auto& ref:*refs){
       if(ref.hasProperty("externalWav")){
         Sound s;s.path=ref["externalWav"].toString();s.root=p.root;s.category=ref["category"].toString();
         s.id="wav:"+String::toHexString(s.path.hashCode64());
         if(!inspectWav(s.path,s)){
           s.file=File();s.warning=ru("WAV unavailable. Drop the file onto the pad again.");
           s.name=ru("[Missing WAV] ")+File::createLegalFileName(s.path.fromLastOccurrenceOf("\\",false,false));
         }
         impl->plan[i].push_back(s);continue;
       }
       int j=find(ref["folder"].toString(),ref["machineId"].toString());if(j<0){++missing;continue;}
     if(j!=loaded&&!sources.count(j))sources.emplace(j,readSounds(root,devices[j]));
     const auto& options=j==loaded?sounds:sources.at(j);const Sound* choice=nullptr;
     for(auto& s:options){
       if(s.id==ref["id"].toString()){choice=&s;break;}
       if(s.category==ref["category"].toString()&&s.name==ref["name"].toString())choice=&s;
     }
     if(choice)impl->plan[i].push_back(*choice);else ++missing;
   }
   if(!impl->plan[i].empty())pads[i]=impl->plan[i].front();
   variationMode[i]=jlimit(0,3,(int)v["variation"]);variationCount[i]=(int)impl->plan[i].size();
 }
 if(useState){
   restoreClips(doc["midi"]);
   if(bankManager)bankManager->readState(doc["presets"]);
   publish();
 }
 impl->lost=missing;if(missing)status=ru("Missing sounds: ")+String(missing);
}
void Processor::compare(){
 auto next=impl->other;impl->other=snapshot();if(next.isObject())restore(next);
 else status=ru("Snapshot A saved");
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ccd::Processor();}
