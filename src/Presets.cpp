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
}
Presets::Presets(Processor& owner):store(File(String::fromUTF8(CCD_HOME)).getChildFile("Factory")),p(owner){
 pattern=beat();setNames(macroNames,{});baseline=last=full();
}
int Presets::activeIndex() const{
 for(int i=0;i<(int)store.items.size();++i)if(store.items[i].id==activeId)return i;
 return -1;
}
void Presets::report(String s){p.status=s;++p.revision;}
void Presets::result(Result r){
 if(r.wasOk()&&activeIndex()>=0)activeName=store.items[activeIndex()].name;
 report(r.wasOk()?ru("Готово"):r.getErrorMessage());
}
var Presets::state()const{
 var v=object();put(v,"scope",scope);put(v,"locks",locks);put(v,"morphMacro",morphMacro);
 put(v,"id",activeId);put(v,"name",activeName);put(v,"dirty",dirty);
 put(v,"macroNames",getNames(macroNames));put(v,"pattern",pattern);put(v,"mix",mix);
 put(v,"blending",blending);put(v,"follow",followHost);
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
 previous.clear();next.clear();baseline=last=full();ignoreNext=true;
 if(a&&b&&(bool)v["blending"])startBlend();p.setDemo(false);
}
var Presets::full()const{
 var v=object();put(v,"project",p.snapshot());put(v,"shape",captureShape(p.settings,p.pads));
 put(v,"pattern",pattern);put(v,"macroNames",getNames(macroNames));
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
 p.commit();last=full();
}
void Presets::edited(){
 if(internal)return;
 if(ignoreNext){ignoreNext=false;return;}
 stopBlend();
 auto now=Time::getMillisecondCounterHiRes();
 if(editTime==0||now-editTime>360)push(previous,last);
 editTime=now;next.clear();dirty=true;
 if(demo||followHost)p.setDemo(demo);
 last=full();
}
void Presets::save(String name,String type,String tags,String author,String description,String folder,int selected,bool overwrite){
 int i=activeIndex();
 if(overwrite&&(i<0||store.items[i].factory)){report(ru("Создайте пользовательскую копию"));return;}
 if((type=="sound"||type=="fx")&&selected>=0&&(!isPositiveAndBelow(selected,128)||p.pads[selected].name.isEmpty())){
   report(ru("Выберите занятый пэд"));return;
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
 activeId=id;activeName=name.trim();dirty=false;sync();baseline=last;report(ru("Сохранено • ")+activeName);
}
void Presets::apply(const var& data,String type,int mask){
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
 if(recallMap)p.publish();
 sync();++p.revision;
}
void Presets::load(int i){
 if(!isPositiveAndBelow(i,(int)store.items.size()))return;
 const auto& item=store.items[i];
 int sections=allowed(item.type);
 if(item.type=="sound" && (bool)item.doc["data"]["shape"]["includeFx"])sections|=4;
 int mask=sections&scope&~locks;
 if(!mask){report(ru("Нет выбранных незаблокированных разделов"));return;}
 const auto& data=item.doc["data"];
 if((item.type=="machine"||item.type=="kit"||item.type=="snapshot")&&!data["project"]["pads"].isArray()){
   report(ru("В файле нет раскладки"));return;
 }
 if((item.type=="sound"||item.type=="fx"||item.type=="mod")&&!data["shape"].isObject()){
   report(ru("В файле нет параметров звука"));return;
 }
 if(item.type=="pattern"&&!data["pattern"]["lanes"].isArray()){report(ru("В файле нет ритма"));return;}
 remember();activeName=item.name;activeId=item.id;dirty=false;
 apply(data,item.type,mask);baseline=last;
 if(!((mask&1)&&data["project"].isObject()))report(ru("Загружено • ")+item.name);
}
void Presets::restorePoint(const var& v){
 if(!v.isObject())return;
 activeId=v["id"].toString();activeName=v["name"].toString();dirty=(bool)v["dirty"];
 apply(v,"snapshot",31);
}
void Presets::undo(){
 if(previous.empty()){report(ru("История пуста"));return;}
 push(next,full());auto v=previous.back();previous.pop_back();restorePoint(v);editTime=0;
}
void Presets::redo(){
 if(next.empty()){report(ru("Нет отменённых действий"));return;}
 push(previous,full());auto v=next.back();next.pop_back();restorePoint(v);editTime=0;
}
void Presets::revert(){
 if(auto i=activeIndex();i>=0){load(i);return;}
 remember();apply(baseline,"snapshot",scope&~locks);dirty=false;sync();
}
void Presets::init(){
 remember();stopBlend();
 int mask=31&~locks;
 auto clean=std::make_unique<Settings>();
 for(int i=0;i<128;i++){
   auto& m=clean->pads[i];m.root=p.pads[i].root;m.choke=p.pads[i].choke;m.bus=p.settings.pads[i].bus;
 }
 morphShape(p.settings,*clean,*clean,0,mask);
 if(mask&8){setNames(macroNames,{});morphMacro=-1;}
 if(mask&16){pattern=beat();p.restoreClips({});}
 activeId.clear();activeName="Original";dirty=locks!=0;
 sync();baseline=last;report(locks?ru("Защищённые разделы сохранены"):ru("Исходный звук"));
}
void Presets::resetMachine(){
 if(p.loaded<0||(locks&1)){report(ru("Набор не выбран или заблокирован"));return;}
 remember();stopBlend();ScopedValueSetter<bool> guard(internal,true);
 p.resetLocalProfile();dirty=true;sync();report(ru("Сброшено для текущего проекта"));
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
 dirty=true;sync();report(ru("Новый вариант"));
}
void Presets::capture(bool sideB){
 auto& point=sideB?b:a;
 point=std::make_unique<Point>();point->doc=full();point->settings=p.settings;
 hasA=bool(a);hasB=bool(b);stopBlend();sync();report(sideB?ru("Сохранено B"):ru("Сохранено A"));
}
void Presets::recall(bool sideB){
 auto& point=sideB?b:a;if(!point)return;
 remember();mix=sideB?1.f:0.f;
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
 if(!blending)remember();
 mix=jlimit(0.f,1.f,value);
 morphShape(p.settings,a->settings,b->settings,mix,scope&~locks);
 if(isPositiveAndBelow(morphMacro,8))p.settings.rack.macros[morphMacro]=lastMacro=mix;
 dirty=true;startBlend();sync();
}
void Presets::renameMacro(int i,String name){
 if(!isPositiveAndBelow(i,8)||name.trim().isEmpty()||(locks&8))return;
 remember();macroNames[i]=name.trim().substring(0,30);dirty=true;sync();++p.revision;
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
void Presets::tick(){
 if(isPositiveAndBelow(morphMacro,8)&&a&&b){
   auto v=p.settings.rack.macros[morphMacro];
   if(v!=lastMacro){lastMacro=v;morph(v);}
 }else lastMacro=-1;
}
}
