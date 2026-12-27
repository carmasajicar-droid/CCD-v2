#include "Processor.h"
#include "PresetShape.h"
#include "RoleState.h"
namespace ccd {
namespace {
var object(){return new DynamicObject();}
void put(var& v,Identifier key,const var& value){v.getDynamicObject()->setProperty(key,value);}
void removeKey(var& v,const char* key){if(auto* o=v.getDynamicObject())o->removeProperty(key);}
String ru(const char* x){return String::fromUTF8(x);}
var beat(){
 return JSON::parse(R"({"bpm":108,"swing":0,"groove":"straight","lanes":[
 {"category":"Kick","velocity":[108,0,0,0,0,0,73,0,106,0,0,83,0,0,0,0]},
 {"category":"Snare","velocity":[0,0,0,0,105,0,0,34,0,0,0,0,100,0,0,0]},
 {"category":"ClosedHat","velocity":[68,0,46,0,61,0,48,0,68,0,52,0,64,0,0,0]},
 {"category":"OpenHat","velocity":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,65,0]}]})");
}
int allowed(String type){
 if(type=="machine")return 1;
 if(type=="sound")return 2;
 if(type=="fx")return 4;
 if(type=="mod")return 8;
 if(type=="pattern")return 16;
 return type=="kit"?15:31;
}
var getNames(const std::array<String,8>& names){
 Array<var> values;for(auto& n:names)values.add(n);return values;
}
void setNames(std::array<String,8>& names,const var& list){
 for(int i=0;i<8;i++){
   auto s=i<list.size()?list[i].toString().trim().substring(0,30):String();
   names[i]=s.isEmpty()?ru("Макро ")+String(i+1):s;
 }
}
void push(std::deque<var>& stack,var doc){
 if(!doc.isObject())return;
 if(stack.size()>=30)stack.pop_front();
 stack.push_back(doc);
}
// Range documents are shared with Undo, Redo and saved snapshots. Only replace
// the changed child; cloning an embedded MIDI library on every knob is expensive.
var replacing(const var& doc,Identifier key,const var& value){
 auto result=object();
 if(auto* d=doc.getDynamicObject())
   for(auto& item:d->getProperties())put(result,item.name,item.value);
 put(result,key,value);return result;
}
bool sameData(const var& a,const var& b){
 // In JUCE an array also reports isObject(), but it is not a DynamicObject.
 if(a.isArray()||b.isArray()){
   if(!a.isArray()||!b.isArray()||a.size()!=b.size())return false;
   for(int i=0;i<a.size();++i)if(!sameData(a[i],b[i]))return false;
   return true;
 }
 if(auto* left=a.getDynamicObject()){
   auto* right=b.getDynamicObject();
   if(!right)return false;
   auto& props=left->getProperties();
   if(props.size()!=right->getProperties().size())return false;
   for(auto& item:props)if(!b.hasProperty(item.name)||!sameData(item.value,b[item.name]))return false;
   return true;
 }
 return !b.getDynamicObject()&&a==b;
}
bool sameMapping(const var& a,const var& b){
 for(auto key:{"machine","machineId","bank","autoKit","variant","keyboard","keyboardSound","roles","profile"})
   if(!sameData(a[key],b[key]))return false;
 const auto& left=a["pads"];const auto& right=b["pads"];
 if(left.size()!=right.size())return false;
 for(int i=0;i<left.size();++i)for(auto key:{"note","variation","samples"})
   if(!sameData(left[i][key],right[i][key]))return false;
 return true;
}
}
Presets::Presets(Processor& owner):store(File(String::fromUTF8(CCD_HOME)).getChildFile("Factory")),p(owner){
 strength=new AudioParameterFloat(ParameterID("presetAmount",1),"Preset Amount",
   NormalisableRange<float>(0.f,1.f),1.f,AudioParameterFloatAttributes()
     .withLabel("%").withStringFromValueFunction([](float f,int){return String(f*100.,1);})
     .withValueFromStringFunction([](String s){return s.getFloatValue()*.01f;}));
 owner.addParameter(strength);
 pattern=beat();setNames(macroNames,{});baseline=last=full();
}
// The interpolation range belongs to the loaded preset, independently of A/B.
std::unique_ptr<Presets::Point> Presets::endpoint()const{
 auto point=std::make_unique<Point>();
 point->settings=p.settings;
 auto& doc=point->doc;doc=object();
 put(doc,"shape",captureShape(p.settings,p.pads));
 if(amountMask&1){
   auto state=p.snapshot();removeKey(state,"midi");removeKey(state,"library");
   put(doc,"project",state);
 }
 if(amountMask&16){
   put(doc,"pattern",pattern.clone());put(doc,"midi",p.clipState());
   put(doc,"roles",saveRoles(p.roles));
 }
 if(amountMask&8)put(doc,"names",getNames(macroNames));
 return point;
}
var Presets::amountState()const{
 auto v=object();put(v,"amount",amountValue);
 if(source&&target){
   put(v,"mask",amountMask);put(v,"from",source->doc);put(v,"to",target->doc);
   put(v,"pinnedDiscrete",pinnedDiscrete);
 }
 return v;
}
void Presets::writeAmount(var& doc)const{
 auto state=doc["presets"]["range"];
 if(state.isObject())put(state,"host",strength->get());
}
void Presets::readAmount(const var& v,bool restoring){
 amountMask=(int)v["mask"]&31;
 pinnedDiscrete=(int)v["pinnedDiscrete"]&25;
 auto decode=[&](var doc)->std::unique_ptr<Point>{
   if(!doc["shape"].isObject())return {};
   auto item=std::make_unique<Point>();item->doc=doc;
   applyShape(item->settings,p.pads,doc["shape"],15,true);
   return item;
 };
 source=decode(v["from"]);target=decode(v["to"]);
 if(!source||!target)amountMask=0;
 amountValue=jlimit(0.f,1.f,(float)v.getProperty("amount",1.f));
 amountEdited=0;
 auto value=jlimit(0.f,1.f,(float)v.getProperty("host",amountValue));
 static_cast<AudioProcessorParameter*>(strength)->setValue(value);
 if(restoring&&amountMask){
   // 2.0.7/8 stored the current settings separately from the original endpoints.
   // Preserve later edits and host writes made just before the project was saved.
   committed=p.settings;
   morphShape(committed,source->settings,target->settings,amountValue,amountMask&~locks&15);
   pinEdits();
 }
 if(value!=amountValue&&amountMask){
   if((value>=.5f)!=(amountValue>=.5f))switchEndpoint(value>=.5f);
   interpolate(value);
 }
 amountValue=value;
 publishRange();
}
void Presets::clearAmount(){
 source.reset();target.reset();amountMask=pinnedDiscrete=0;amountValue=1;amountEdited=0;
 strength->setValueNotifyingHost(1);publishRange();
}
void Presets::publishRange(){
 committed=p.settings;
 auto& r=ranges[writer];r.mask=amountMask&~locks&15;r.committed=amountValue;
 if(r.mask){r.start=source->settings;r.end=target->settings;}
 p.reserveAmount(r.mask?&r.start.rack:nullptr,r.mask?&r.end.rack:nullptr);
 writer=middle.exchange(writer|4)&3;
}
bool Presets::renderAmount(Settings& out)noexcept{
 // Consume immutable endpoints. Never load a bank, touch JSON or allocate here.
 if(middle.load()&4){reader=middle.exchange(reader)&3;automated=false;}
 const auto& r=ranges[reader];if(!r.mask)return false;
 const auto value=strength->get();
 if(!automated&&value==r.committed)return false;
 automated=value!=r.committed;
 morphShape(out,r.start,r.end,value,r.mask);
 return true;
}
bool Presets::switchEndpoint(bool useTarget){
 auto mask=amountMask&~locks&~pinnedDiscrete;
 const auto& doc=(useTarget?target:source)->doc;
 bool bank=(mask&1)&&doc["project"]["pads"].isArray();
 if(bank){
   auto state=doc["project"].clone();
   put(state,"library",p.rootFolder().getFullPathName());
   put(state,"stream",p.stream);put(state,"budget",p.budgetMB);
   auto original=std::make_unique<Settings>(p.settings);
   p.restore(state,false);p.settings=*original;
 }
 if(mask&8)setNames(macroNames,doc["names"]);
 if(mask&16){
   pattern=doc["pattern"].clone();
   if(!((locks|pinnedDiscrete)&1)&&doc["roles"].isObject()){
     p.roles=readRoles(doc["roles"]);p.roleTable=buildRoles(p.roles,p.pads);
   }
   p.restoreClips(doc["midi"]);
 }
 return bank;
}
void Presets::interpolate(float value){
 morphShape(p.settings,source->settings,target->settings,value,amountMask&~locks&15);
}
void Presets::amountGesture(bool start){
 if(start){amountEdited=0;strength->beginChangeGesture();}
 else{strength->endChangeGesture();amountEdited=0;}
}
void Presets::setAmount(float value){changeAmount(value,true);}
void Presets::changeAmount(float value,bool manual){
 if(!std::isfinite(value))return;
 value=jlimit(0.f,1.f,value);if(value==amountValue)return;
 ScopedValueSetter<bool> guard(internal,true);
 if(manual){
   double now=Time::getMillisecondCounterHiRes();
   if(!amountEdited||now-amountEdited>500)remember();
   amountEdited=now;
   strength->setValueNotifyingHost(value);
 }
 const bool crossed=(value>=.5f)!=(amountValue>=.5f);
 bool bank=false;
 if(amountMask){
   if(crossed)bank=switchEndpoint(value>=.5f);
   interpolate(value);
   dirty=true;
 }
 amountValue=value;
 if(bank)p.publish();
 sync();++p.revision;
}
int Presets::activeIndex() const{
 for(int i=0;i<(int)store.items.size();++i)if(store.items[i].id==activeId)return i;
 return -1;
}
void Presets::report(String s){p.status=s;++p.revision;}
void Presets::result(Result r){
 if(r.wasOk()&&activeIndex()>=0)activeName=store.items[activeIndex()].name;
 report(r.wasOk()?ru("Ready"):r.getErrorMessage());
}
var Presets::state()const{
 var v=object();put(v,"scope",scope);put(v,"locks",locks);put(v,"morphMacro",morphMacro);
 put(v,"id",activeId);put(v,"name",activeName);put(v,"dirty",dirty);
 put(v,"macroNames",getNames(macroNames));put(v,"pattern",pattern);put(v,"mix",mix);
 put(v,"range",amountState());put(v,"blending",blending);put(v,"follow",followHost);
 if(a)put(v,"a",a->doc);
 if(b)put(v,"b",b->doc);
 return v;
}
void Presets::readState(const var& v){
 stopBlend();followHost=(bool)v["follow"];demo=false;scope=(int)v.getProperty("scope",31)&31;locks=(int)v["locks"]&31;
 morphMacro=jlimit(-1,7,(int)v.getProperty("morphMacro",-1));activeId=v["id"].toString();
 activeName=v.getProperty("name","Original").toString();dirty=v["dirty"];
 pattern=v["pattern"].isObject()?v["pattern"]:beat();setNames(macroNames,v["macroNames"]);
 mix=jlimit(0.f,1.f,(float)v["mix"]);lastMacro=-1;
 auto point=[&](var doc)->std::unique_ptr<Point>{
   if(!doc["shape"].isObject())return {};
   auto point=std::make_unique<Point>();point->doc=doc;
   applyShape(point->settings,p.pads,doc["shape"],15,true);return point;
 };
 a=point(v["a"]);b=point(v["b"]);hasA=bool(a);hasB=bool(b);
 readAmount(v["range"],true);
 previous.clear();next.clear();baseline=last=full();ignoreNext=true;
 if(a&&b&&(bool)v["blending"])startBlend();p.setDemo(false);
}
var Presets::full(bool includeRange)const{
 var v=object();put(v,"project",p.snapshot());put(v,"shape",captureShape(p.settings,p.pads));
 put(v,"pattern",pattern);put(v,"macroNames",getNames(macroNames));
 if(includeRange)put(v,"range",amountState());
 put(v,"name",activeName);put(v,"id",activeId);put(v,"dirty",dirty);
 return v;
}
void Presets::remember(){push(previous,full());next.clear();editTime=0;}
void Presets::stopBlend(){
 if(blending)p.sendMorph(nullptr,nullptr,0);
 blending=false;
}
void Presets::sync(){
 ScopedValueSetter<bool> guard(internal,true);
 if(demo||followHost)p.setDemo(demo);
 publishRange();p.commit();last=full();
}
bool Presets::pinEdits(){
 if(!(amountMask&15)||!pinShapeEdits(source->settings,target->settings,committed,p.settings))return false;
 for(auto* point:{source.get(),target.get()}){
   auto shape=captureShape(point->settings,p.pads,-1,point->doc["shape"]);
   point->doc=replacing(point->doc,"shape",shape);
 }
 return true;
}
void Presets::pinDiscreteEdits(const var& project){
 if(!amountMask)return;
 const auto& prior=last["project"];
 if((amountMask&17)&&!sameMapping(prior,project))pinnedDiscrete|=1;
 if((amountMask&16)&&(!sameData(last["pattern"],pattern)||!sameData(prior["midi"],project["midi"])))pinnedDiscrete|=16;
}
void Presets::edited(const var& project){
 if(internal)return;
 if(ignoreNext){ignoreNext=false;return;}
 stopBlend();
 auto now=Time::getMillisecondCounterHiRes();
 if(editTime==0||now-editTime>360)push(previous,last);
 amountEdited=0;
 pinDiscreteEdits(project);
 if(pinEdits())publishRange();
 editTime=now;next.clear();dirty=true;
 if(demo||followHost)p.setDemo(demo);
 last=full();
}
void Presets::save(String name,String type,String tags,String author,String description,String folder,int selected,bool overwrite){
 int i=activeIndex();
 if(overwrite&&(i<0||store.items[i].factory)){report(ru("Create a user copy first"));return;}
 if((type=="sound"||type=="fx")&&selected>=0&&(!isPositiveAndBelow(selected,128)||p.pads[selected].name.isEmpty())){
   report(ru("Select a pad with a sound"));return;
 }
 auto data=object(),doc=object();
 if(type=="kit"||type=="snapshot"||type=="machine"){
   auto project=p.snapshot();removeKey(project,"library");if(type!="snapshot")removeKey(project,"midi");
   if(type!="kit"){
     auto profile=p.profile().clone();removeKey(profile,"photo");put(project,"profile",profile);
   }
   put(data,"project",project);
 }
 if(type!="machine"&&type!="pattern"){
   auto shape=captureShape(p.settings,p.pads,(type=="sound"||type=="fx")?selected:-1);
   if(type=="sound"||type=="fx"||type=="mod")removeKey(shape,"pads");
   put(data,"shape",shape);
 }
 if(type=="snapshot"||type=="mod"||type=="kit")put(data,"macroNames",getNames(macroNames));
 if(type=="snapshot"||type=="pattern")put(data,"pattern",pattern);
 if(type=="pattern"&&!p.clips.empty()){put(data,"midi",p.clipState());put(data,"sourceMap",saveRoles(p.roles));}
 String id=overwrite?store.items[i].id:Uuid().toString();
 put(doc,"schema",2);put(doc,"name",name.trim());put(doc,"type",type);put(doc,"id",id);
 put(doc,"author",author.trim());put(doc,"description",description.trim());put(doc,"tags",tags.trim());
 put(doc,"date",Time::getCurrentTime().toISO8601(true));put(doc,"folder",folder.trim());put(doc,"data",data);
 auto r=store.save(doc,overwrite?store.items[i].file:File());
 if(r.failed()){result(r);return;}
 activeId=id;activeName=name.trim();dirty=false;sync();baseline=last;report(ru("Saved • ")+activeName);
}
void Presets::apply(const var& data,String type,int mask,bool defer){
 ScopedValueSetter<bool> guard(internal,true);
 stopBlend();
 bool recallMap=(mask&1)&&data["project"].isObject();
 if(recallMap){
   auto state=data["project"].clone();
   // Presets only reference the current library. Never follow a supplied root.
   put(state,"library",p.rootFolder().getFullPathName());
   put(state,"stream",p.stream);put(state,"budget",p.budgetMB);
   auto old=std::make_unique<Settings>(p.settings);
   p.restore(state,false);
   auto loaded=std::make_unique<Settings>(p.settings);
   p.settings=*old;
   morphShape(p.settings,*loaded,*loaded,1.f,mask&15);
 }
 if(data["shape"].isObject()){
   auto shape=data["shape"];
   // Filters are part of the sound lock, even in a factory effect recipe.
   if((locks&2)&&(bool)shape["includeFilters"]){
     shape=shape.clone();removeKey(shape,"includeFilters");
   }
   applyShape(p.settings,p.pads,shape,mask,recallMap);
 }
 if((mask&8)&&data["macroNames"].isArray())setNames(macroNames,data["macroNames"]);
 if((mask&16)&&data["pattern"].isObject()){
   pattern=data["pattern"].clone();
   if(data["sourceMap"].isObject()&&!(locks&1)){
     auto cfg=readRoles(data["sourceMap"]);p.roles.map=cfg.map;p.roles.custom=cfg.custom;p.roleTable=buildRoles(p.roles,p.pads);
   }
   p.restoreClips(data.hasProperty("midi")?data["midi"]:data["project"]["midi"]);
 }
 if(defer)return;
 if(recallMap)p.publish();
 sync();++p.revision;
}
void Presets::load(int i){
 if(!isPositiveAndBelow(i,(int)store.items.size()))return;
 const auto& item=store.items[i];
 int sections=allowed(item.type);
 if(item.type=="sound" && (bool)item.doc["data"]["shape"]["includeFx"])sections|=4;
 int mask=sections&scope&~locks;
 if(!mask){report(ru("No unlocked sections selected"));return;}
 const auto& data=item.doc["data"];
 if((item.type=="machine"||item.type=="kit"||item.type=="snapshot")&&!data["project"]["pads"].isArray()){
   report(ru("No pad layout in file"));return;
 }
 if((item.type=="sound"||item.type=="fx"||item.type=="mod")&&!data["shape"].isObject()){
   report(ru("No sound settings in file"));return;
 }
 if(item.type=="pattern"&&!data["pattern"]["lanes"].isArray()){report(ru("No pattern in file"));return;}
 remember();activeName=item.name;activeId=item.id;dirty=false;
 ScopedValueSetter<bool> guard(internal,true);
 amountEdited=0;amountMask=mask;pinnedDiscrete=0;
 if((mask&4)&&(bool)data["shape"]["includeFilters"]&&!(locks&2))amountMask|=2;
 source=endpoint();
 apply(data,item.type,mask,true);
 target=endpoint();
 if(amountValue<.5f)switchEndpoint(false);
 if(amountValue<1.f)interpolate(amountValue);
 if((mask&1)&&data["project"].isObject())p.publish();
 sync();++p.revision;baseline=last;
 if(!((mask&1)&&data["project"].isObject()))report(ru("Loaded • ")+item.displayName());
}
void Presets::restorePoint(const var& v){
 if(!v.isObject())return;
 activeId=v["id"].toString();activeName=v["name"].toString();dirty=(bool)v["dirty"];
 amountEdited=0;readAmount(v["range"]);apply(v,"snapshot",31);
}
void Presets::undo(){
 if(previous.empty()){report(ru("Nothing to undo"));return;}
 push(next,full());auto v=previous.back();previous.pop_back();restorePoint(v);editTime=0;
}
void Presets::redo(){
 if(next.empty()){report(ru("Nothing to redo"));return;}
 push(previous,full());auto v=next.back();next.pop_back();restorePoint(v);editTime=0;
}
void Presets::revert(){
 if(auto i=activeIndex();i>=0){load(i);return;}
 remember();apply(baseline,"snapshot",scope&~locks);dirty=false;sync();
}
void Presets::init(){
 remember();stopBlend();clearAmount();
 int mask=31&~locks;
 auto clean=std::make_unique<Settings>();
 for(int i=0;i<128;i++){
   auto& m=clean->pads[i];m.root=p.pads[i].root;m.choke=p.pads[i].choke;m.bus=p.settings.pads[i].bus;
 }
 morphShape(p.settings,*clean,*clean,0,mask);
 if(mask&8){setNames(macroNames,{});morphMacro=-1;}
 if(mask&16){pattern=beat();p.restoreClips({});}
 activeId.clear();activeName="Original";dirty=locks!=0;
 sync();baseline=last;report(locks?ru("Locked sections preserved"):ru("Original Sound"));
}
void Presets::resetMachine(){
 if(p.loaded<0||(locks&1)){report(ru("No kit selected or kit locked"));return;}
 remember();stopBlend();clearAmount();ScopedValueSetter<bool> guard(internal,true);
 p.resetLocalProfile();dirty=true;sync();report(ru("Reset for this project"));
}
void Presets::randomize(){
 const int parts=scope&~locks;
 if(!parts||intensity<=0)return;
 remember();stopBlend();
 randomShape(p.settings,p.pads,intensity,parts);
 if(parts&16){
   pattern=pattern.clone();
   if(auto lanes=pattern["lanes"].getArray())for(auto& lane:*lanes){
     auto steps=lane["velocity"];
     if(auto hits=steps.getArray()){
       for(auto& hit:*hits)if((int)hit>0)hit=jlimit(1,127,(int)hit+roundToInt((Random::getSystemRandom().nextFloat()-.5f)*intensity*42));
       put(lane,"velocity",steps);
     }
   }
 }
 if(parts&16)pinnedDiscrete|=16;
 pinEdits();dirty=true;sync();report(ru("New variation"));
}
void Presets::capture(bool sideB){
 auto& point=sideB?b:a;
 point=std::make_unique<Point>();point->doc=full(false);point->settings=p.settings;
 hasA=bool(a);hasB=bool(b);stopBlend();sync();report(sideB?ru("Stored B"):ru("Stored A"));
}
void Presets::recall(bool sideB){
 auto& point=sideB?b:a;if(!point)return;
 remember();clearAmount();mix=sideB?1.f:0.f;
 activeId=point->doc["id"].toString();activeName=point->doc["name"].toString();dirty=true;
 apply(point->doc,"snapshot",scope&~locks);
}
void Presets::startBlend(){
 int mask=scope&~locks&15;
 auto left=std::make_unique<Settings>(p.settings),right=std::make_unique<Settings>(p.settings);
 morphShape(*left,a->settings,a->settings,0,mask);morphShape(*right,b->settings,b->settings,1,mask);
 p.sendMorph(left.get(),right.get(),mix);blending=true;
}
void Presets::morph(float value){
 if(!a||!b||!(scope&~locks&15))return;
 if(!blending){remember();clearAmount();}
 mix=jlimit(0.f,1.f,value);
 morphShape(p.settings,a->settings,b->settings,mix,scope&~locks);
 if(isPositiveAndBelow(morphMacro,8))p.settings.rack.macros[morphMacro]=lastMacro=mix;
 dirty=true;startBlend();sync();
}
void Presets::renameMacro(int i,String name){
 if(!isPositiveAndBelow(i,8)||name.trim().isEmpty()||(locks&8))return;
 remember();macroNames[i]=name.trim().substring(0,30);pinnedDiscrete|=8;dirty=true;sync();++p.revision;
}
void Presets::toggleDemo(){
 demo=!demo;
 if(demo&&followHost){followHost=false;sync();}
 p.setDemo(demo);++p.revision;
}
void Presets::patternChanged(){
 p.commit();
}
void Presets::setFollow(bool follow){
 followHost=follow;demo=false;p.setDemo(false);sync();++p.revision;
}
Result Presets::exportMidi(File file,int bars){return p.exportPattern(file,bars);}
void Presets::tick(bool hostEdit){
 if(hostEdit&&pinEdits()){
   // A concurrent direct host lane takes priority over Preset Amount.
   if(strength->get()==amountValue)sync();
 }
 if(strength->get()!=amountValue)changeAmount(strength->get(),false);
 if(isPositiveAndBelow(morphMacro,8)&&a&&b){
   auto v=p.settings.rack.macros[morphMacro];
   if(v!=lastMacro){lastMacro=v;morph(v);}
 }else lastMacro=-1;
}
}
