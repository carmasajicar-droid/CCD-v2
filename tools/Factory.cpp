#include "Processor.h"
#include "Presets.h"
#include "Sounds8.h"
#include "Effects8.h"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace juce;
using namespace ccd;
namespace {
void require(bool ok,String what){if(!ok)throw std::runtime_error(what.toStdString());}
var obj(){return new DynamicObject;}
void put(var& v,Identifier key,const var& value){v.getDynamicObject()->setProperty(key,value);}
constexpr int rate=44100,block=128,bar=98000,frames=rate*6;
struct Stats {
 float peak=0,tail=0;double rms=0;
};
Stats render(Processor& p,AudioBuffer<float>& result){
 auto& bank=p.presets();
 p.prepareToPlay(rate,block);
 AudioBuffer<float> out(p.getTotalNumOutputChannels(),block);
 MidiBuffer midi;
 bank.toggleDemo();
 int hit=0;
 for(int pos=0;pos<frames;pos+=block){
   if(pos>=bar-block && bank.demo)bank.toggleDemo();
   // Second half: expose toms, hand percussion and snaps, then leave room for tails.
   if(hit<6 && pos>=bar+hit*7350){
     const char* names[]={"Tom Hi","Tom Lo","Clave","Snap","Clave","Snare"};
     int note=-1;
     for(int i=0;i<128;i++)if(p.pads[i].name==names[hit])note=i;
     require(note>=0,String("Missing ")+names[hit]);
     midi.addEvent(MidiMessage::noteOn(1,note,(uint8)(hit%2?88:75)),0);
     ++hit;
   }
   p.processBlock(out,midi);
   for(int c=0;c<2;++c)result.copyFrom(c,pos,out,c,0,jmin(block,frames-pos));
 }
 Stats stats;
 for(int c=0;c<2;c++)for(int i=0;i<frames;i++){
   float x=result.getSample(c,i);
   if(!std::isfinite(x))throw std::runtime_error("Non-finite audio");
   stats.peak=jmax(stats.peak,std::abs(x));
   stats.rms+=double(x)*x;
   if(i>=frames-rate/4)stats.tail=jmax(stats.tail,std::abs(x));
 }
 stats.rms=std::sqrt(stats.rms/(2*frames));
 return stats;
}
void wav(File file,AudioBuffer<float>& data){
 auto stream=file.createOutputStream();require(bool(stream),"WAV output");
 stream->setPosition(0);stream->truncate();
 std::unique_ptr<AudioFormatWriter> w(WavAudioFormat().createWriterFor(stream.get(),rate,2,24,{},0));
 require(bool(w),"WAV header");stream.release();
 require(w->writeFromAudioSampleBuffer(data,0,frames),"WAV data");
}
String html(String s){
 return s.replace("&","&amp;").replace("<","&lt;").replace(">","&gt;").replace("\"","&quot;");
}
}
int wmain(int argc,wchar_t**argv)try{
 if(argc!=2){std::cerr<<"CCDFactory <output-directory>\n";return 2;}
 ScopedJuceInitialiser_GUI gui;
 auto proc=std::make_unique<Processor>();auto& p=*proc;
 File root=File::getCurrentWorkingDirectory().getChildFile(String(argv[1]));
 require(!root.exists()||(root.isDirectory()&&!root.containsSubDirectories()&&root.getNumberOfChildFiles(File::findFiles)==0),"Select a new empty output directory");
 auto presets=root.getChildFile("Factory"),audio=root.getChildFile("Audio");
 require(presets.createDirectory().wasOk()&&audio.createDirectory().wasOk(),"Output folder");
 p.prepareToPlay(rate,block);
 for(int i=0;i<500&&p.progress.load()<1;++i)Thread::sleep(10);
 Thread::sleep(50);
 require(p.loaded>=0&&p.devices[p.loaded].name=="Acetone Rhythm-Ace-FR6"&&p.progress.load()>=1,"FR6 required");
 auto& bank=p.presets();
 bank.store.items.clear();
 std::set<String> ids,names;
 AudioBuffer<float> data(2,frames);
 String rows;
 int bad=0,total=0;
 auto series=[&](String type){
  return [&,type](String slug,String name,String tags,String description,var shape){
   const String id=(type=="sound"?"ccd-s8-":"ccd-f8-")+slug;
   require(ids.insert(id).second&&names.insert(name).second&&name.contains(" - ")&&tags.isNotEmpty(),"Duplicate or invalid "+name);
   var doc=obj(),payload=obj();put(payload,"shape",shape);
   put(doc,"id",id);put(doc,"type",type);put(doc,"schema",2);put(doc,"name",name);
   put(doc,"tags",tags);put(doc,"description",description);put(doc,"author","Codex Cora");
   put(doc,"date",Time::getCurrentTime().toISO8601(true));put(doc,"data",payload);
   put(doc,"folder",type=="sound"?"CCD Sounds":"CCD FX");
   auto json=presets.getChildFile(id+".json");
   require(json.replaceWithText(JSON::toString(doc,false,8)),"JSON output");
   auto test=JSON::parse(json);require(PresetStore::migrate(test).wasOk(),"Schema "+id);
   PresetInfo item;item.name=name;item.type=type;item.id=id;item.factory=true;item.doc=test;
   bank.store.items.assign(1,item);bank.init();bank.load(0);
   require(bank.activeId==id,"Load "+id);
   auto s=render(p,data);
   if(s.peak>=1.f||s.rms<.001||s.rms>.36||s.tail>.075f){
     ++bad;std::cout<<"FAIL "<<id<<" peak "<<s.peak<<" rms "<<s.rms<<" tail "<<s.tail<<std::endl;
   }else wav(audio.getChildFile(id+".wav"),data);
   auto db=[](double x){return String(Decibels::gainToDecibels(x),1);};
   rows<<"<tr data-type='"<<type<<"'><td><button data-audio='"<<id<<"' aria-label='"<<html(name)<<"'>▶</button></td><td><small>"<<(type=="sound"?String::fromUTF8("Звук"):String::fromUTF8("Эффекты"))<<"</small><b>"<<html(name)<<"</b><small>"<<html(description)<<"</small></td><td>"<<html(tags)<<"</td><td>"<<db(s.peak)<<"</td><td>"<<db(s.rms)<<"</td></tr>\n";
   if(++total%20==0)std::cout<<total<<std::endl;
  };
 };
 sounds8(series("sound"));int soundCount=total;
 effects8(series("fx"));
 require(soundCount>=60&&total-soundCount>=60&&bad==0,String(bad)+" failed");
 auto report=String::fromUTF8(R"HTML(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>CCD · Заводская библиотека</title>
<style>body{background:#121519;color:#f2f2ef;font:15px/1.5 Segoe UI,sans-serif;max-width:1120px;margin:auto;padding:3vw}h1{font-size:clamp(24px,4vw,47px);line-height:1.15;margin:12px 0}strong{color:#ffb258;letter-spacing:2px}small{display:block;color:#bbc4cd;margin-top:5px;font-size:14px}nav{background:#121519;position:sticky;top:0;padding:16px 0;display:flex;align-items:center;gap:12px;flex-wrap:wrap}input,select,button{background:#262c32;border:1px solid #48505a;border-radius:7px;color:white;font:inherit;padding:10px}input{flex:1;min-width:120px}button{color:#ffb258;cursor:pointer;width:44px}button:hover,tr.on button{background:#ffb258;color:#14171a}table{border-collapse:collapse;width:100%}td,th{padding:14px 9px;border-bottom:1px solid #34393f;text-align:left}th,td:nth-child(3){color:#7ee1ce;font-size:13px}tr.on{background:#242b30}audio{height:42px;width:min(100%,320px)}@media(max-width:670px){td:nth-child(n+4),th:nth-child(n+4){display:none}td{padding:10px 4px}td:nth-child(3){max-width:95px;overflow-wrap:anywhere}}</style>
<strong>CCD &nbsp; / &nbsp; CODEX CORA DRUMS</strong><h1>Заводская библиотека</h1>
<p>@S звуковых пресетов · @F цепочек эффектов · Acetone Rhythm-Ace-FR6</p>
<small>Одинаковый ритм при 108 BPM, затем томы, перкуссия и малый барабан. Стерео 44,1 кГц, 24 бита, 6 секунд. Без нормализации. Пик и среднеквадратичный уровень указаны в дБ относительно полной шкалы. Все примеры прошли проверку на перегрузку и затухание.</small>
<nav><input placeholder="Поиск по названию или тегу" type="search"><select><option value="">Все пресеты</option><option value="sound">Звук</option><option value="fx">Эффекты</option></select><span></span><audio controls></audio></nav>
<table><thead><tr><th></th><th>Название и характер</th><th>Теги</th><th>Пик</th><th>RMS</th></tr></thead><tbody>@ROWS</tbody></table>
<script>const q=document.querySelector('input'),s=document.querySelector('select'),a=document.querySelector('audio'),rows=[...document.querySelectorAll('tbody tr')];let current;
function filter(){let n=0;for(let r of rows){r.hidden=(s.value&&r.dataset.type!==s.value)||!r.textContent.toLowerCase().includes(q.value.toLowerCase().trim());if(!r.hidden)n++}document.querySelector('span').textContent=n+' / '+rows.length}q.oninput=s.onchange=filter;filter();
for(const r of rows){let b=r.querySelector('button');b.onclick=()=>{if(current===r&&!a.paused){a.pause();return}if(current!==r){current=r;a.src='Audio/'+b.dataset.audio+'.wav'}a.play()}}
a.onplay=a.onpause=a.onended=()=>{for(const r of rows){let on=current===r&&!a.paused;r.classList.toggle('on',on);r.querySelector('button').textContent=on?'Ⅱ':'▶'}}</script></html>)HTML");
 report=report.replace("@S",String(soundCount)).replace("@F",String(total-soundCount)).replace("@ROWS",rows);
 require(root.getChildFile("Factory.html").replaceWithText(report),"Report");
 std::cout<<"PASS "<<soundCount<<" sound + "<<total-soundCount<<" FX\n";return 0;
}catch(std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
