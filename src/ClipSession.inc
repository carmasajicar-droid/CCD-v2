// Included from Processor.cpp after the processor implementation is defined.
// Clip data is owned by the UI. Only precompiled schedules reach the audio thread.
namespace {
std::array<int,128> identityNotes(){
 std::array<int,128> out{};for(int i=0;i<128;i++)out[i]=i;return out;
}
var writeOptions(const ClipOptions& x){
 auto v=obj();put(v,"start",x.start);put(v,"end",x.end);put(v,"grid",x.quantize);put(v,"human",x.humanize);
 put(v,"fileTempo",x.fileTempo);put(v,"bar",x.barSync);
 Array<var> values;
 for(int i=0;i<128;i++)if(x.mute[i]||x.solo[i]||x.transpose[i]){
   auto item=obj();put(item,"role",i);put(item,"mute",x.mute[i]);put(item,"solo",x.solo[i]);put(item,"shift",x.transpose[i]);values.add(item);
 }
 put(v,"edits",values);return v;
}
ClipOptions readOptions(const var& v){
 ClipOptions x;
 x.start=jmax(0.,(double)v["start"]);x.end=jmax(0.,(double)v["end"]);
 x.quantize=jlimit(0.,1.,(double)v["grid"]);x.humanize=jlimit(0.,.1,(double)v["human"]);
 x.fileTempo=v["fileTempo"];x.barSync=v["bar"];
 if(auto* edits=v["edits"].getArray())for(auto& it:*edits){
   int r=it["role"];if(!isPositiveAndBelow(r,128))continue;
   x.mute[r]=it["mute"];x.solo[r]=it["solo"];x.transpose[r]=jlimit(-24,24,(int)it["shift"]);
 }
 return x;
}
}
void Processor::setClipFolder(File dir){
 if(!dir.isDirectory())return;
 clipFolder=dir;scanningClips=true;clipFiles.clear();++clipRevision;
 auto prefs=paths::roaming().getChildFile("midi-folder.txt");
 if(prefs.loadFileAsString()!=dir.getFullPathName())prefs.replaceWithText(dir.getFullPathName());
 auto job=std::make_shared<DirectoryJob>();
 impl->directory=job;
 impl->folders.addJob([job,dir]{
   for(const auto& item:RangedDirectoryIterator(dir,true,"*",File::findFiles,File::FollowSymlinks::no)){
     if(auto* t=ThreadPoolJob::getCurrentThreadPoolJob();t&&t->shouldExit())break;
     auto file=item.getFile();
     if(file.hasFileExtension("mid;midi")&&!file.isSymbolicLink())job->files.push_back(file);
     if(job->files.size()>=20000)break;
   }
   std::sort(job->files.begin(),job->files.end(),[](auto& a,auto& b){return a.getFullPathName().compareNatural(b.getFullPathName())<0;});
   job->done.store(true);
 });
}
void Processor::previewMidi(File file){
 MidiClip preview;MemoryBlock bytes;
 if(file.getSize()>8388608||!file.loadFileAsData(bytes)||parseClip(bytes,preview).failed()){
   stopPreviewMidi();status=ru("Не удалось прочитать MIDI");return;
 }
 previewing=true;auto config=roles;config.enabled&=!keyboard;
 impl->player.compile(preview,{},config);
 impl->clipTransport.send({true,true,false,preview.bpmAt(0),{}});
 status=ru("Прослушивание · ")+file.getFileName();
}
void Processor::stopPreviewMidi(){
 if(!previewing)return;
 previewing=false;syncClip();status=ru("Прослушивание остановлено");
}
void Processor::armCapture(int bars){
 impl->capture.arm(bars);status=ru("Запись со следующего такта FL Studio");++clipRevision;
}
void Processor::cancelCapture(){impl->capture.cancel();status=ru("Запись отменена");++clipRevision;}
bool Processor::recording()const{return impl->capture.active();}
void Processor::pollClips(){
 auto& e=*impl;
 if(e.directory&&e.directory->done){
   clipFiles=std::move(e.directory->files);e.directory.reset();scanningClips=false;++clipRevision;
 }
 if(!e.capture.ready())return;
 MidiClip clip;auto result=e.capture.take(clip);++clipRevision;
 if(result.failed()){status=result.getErrorMessage();return;}
 MemoryBlock raw;
 auto saved=writeClip(clip,raw,identityNotes());
 if(saved.failed()){status=saved.getErrorMessage();return;}
 clip.name+=String(" ")+String((int)clips.size()+1);
 appendClip(std::move(clip),raw,{},false);
}
void Processor::appendClip(MidiClip clip,const MemoryBlock& raw,String relative,bool detect){
 size_t total=raw.getSize();for(auto& e:clipRecords)total+=e.encoded.getIntValue();
 for(auto& c:clips)total+=c.noteEdits.getIntValue();
 if(total>16*1024*1024||clips.size()>=128){status=ru("Предел проекта — 128 клипов или 16 МБ MIDI");return;}
 stopPreviewMidi();
 if(detect&&roles.map!=3&&!clip.pitched){
   std::array<int,128> counts{};for(auto& h:clip.hits)if(clip.accepts(h))++counts[h.note];
   roles.map=detectRoleMap(counts);
 }
 ClipRecord record;record.relative=relative;record.encoded=raw.toBase64Encoding();record.map=roles.map;
 clipRecords.push_back(std::move(record));clips.push_back(std::move(clip));clipIndex=(int)clips.size()-1;
 clipOptions={};clipPlay=false;clipFollow=true;clipActive=true;
 if(presets().demo)presets().toggleDemo();
 roleTable=buildRoles(roles,pads);updateClip();
 status=currentClip()->pitched?ru("Возможно, это мелодия. Выберите звук для клавиш."):ru("Загружен MIDI · ")+currentClip()->name;
 ++revision;++clipRevision;
}
int Processor::editClipHit(int index,const ClipHit* value){
 auto* c=currentClip();if(!c)return -1;
 size_t total=16+21*(c->hits.size()+(index<0?1:0));
 for(auto& rec:clipRecords)total+=rec.encoded.getIntValue();
 for(auto& other:clips)if(&other!=c)total+=other.noteEdits.getIntValue();
 if(total>16*1024*1024){
   status=ru("Предел проекта — 16 МБ MIDI вместе с правками");return -1;
 }
 int selected=c->editHit(index,value);
 if(selected<0){status=ru("Нота вне диапазона или достигнут лимит клипа");return -1;}
 previewing=false;clipActive=true;
 if(presets().demo)presets().toggleDemo();
 updateClip();++clipRevision;
 status=ru("Клип изменён · исходный файл сохранён без изменений");
 updateHostDisplay(AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
 return selected;
}
void Processor::selectClip(int i){
 if(!isPositiveAndBelow(i,(int)clips.size()))return;
 previewing=false;clipIndex=i;clipOptions=clipRecords[i].options;
 roles.map=clipRecords[i].map;roleTable=buildRoles(roles,pads);
 clipActive=true;clipPlay=false;updateClip();++clipRevision;
}
void Processor::removeClip(int i){
 if(!isPositiveAndBelow(i,(int)clips.size()))return;
 clips.erase(clips.begin()+i);clipRecords.erase(clipRecords.begin()+i);
 if(!clips.empty())selectClip(jmin(i,(int)clips.size()-1));
 else{clipIndex=-1;clipActive=clipPlay=previewing=false;clipOptions={};updateClip();++clipRevision;}
}
var Processor::clipState()const{
 auto doc=obj();put(doc,"schema",1);put(doc,"active",clipActive);put(doc,"follow",clipFollow);put(doc,"selected",clipIndex);
 Array<var> list;
 for(int i=0;i<(int)clips.size();++i){
   const auto& c=clips[i];const auto& rec=clipRecords[i];
   auto v=obj();put(v,"name",c.name);put(v,"track",c.track);put(v,"channel",c.channel);
   put(v,"relative",rec.relative);put(v,"smf",rec.encoded);put(v,"options",writeOptions(rec.options));
   if(c.noteEdits.isNotEmpty())put(v,"noteData",c.noteEdits);
   put(v,"map",rec.map);list.add(v);
 }
 put(doc,"clips",list);return doc;
}
void Processor::restoreClips(const var& state){
 clipPlay=clipActive=previewing=false;clipIndex=-1;clipOptions={};
 clipFollow=state.getProperty("follow",true);clips.clear();clipRecords.clear();
 size_t total=0;int rejected=0;
 if(auto* list=state["clips"].getArray())for(auto& v:*list){
   if(clips.size()>=128)break;
   MidiClip c;ClipRecord rec;MemoryBlock raw;
   rec.relative=v["relative"].toString();rec.encoded=v["smf"].toString();
   c.name=v["name"].toString();
   int bytes=rec.encoded.getIntValue();
   auto overlay=v["noteData"].toString();
   if(bytes<1||bytes>8388608||!rec.encoded.startsWith(String(bytes)+".")||
       rec.encoded.length()!=String(bytes).length()+1+(bytes*8+5)/6||
       !raw.fromBase64Encoding(rec.encoded)||parseClip(raw,c).failed()||
       (overlay.isNotEmpty()&&!c.restoreHits(overlay))||
       total+raw.getSize()+c.noteEdits.getIntValue()>16*1024*1024){++rejected;continue;}
   total+=raw.getSize()+c.noteEdits.getIntValue();
   c.track=jlimit(-1,(int)c.tracks.size()-1,(int)v.getProperty("track",-1));
   c.channel=jlimit(0,16,(int)v["channel"]);rec.map=jlimit(0,3,(int)v["map"]);
   rec.options=readOptions(v["options"]);clips.push_back(std::move(c));clipRecords.push_back(std::move(rec));
 }
 if(!clips.empty()){
   clipIndex=jlimit(0,(int)clips.size()-1,(int)state["selected"]);
   clipOptions=clipRecords[clipIndex].options;clipActive=state["active"];
 }
 if(rejected)status=ru("Повреждённых клипов: ")+String(rejected);
 ++clipRevision;syncClip();
}
Result Processor::exportClip(File file,int map){
 auto* c=currentClip();if(!c||!paths::exportAllowed(file)||!file.hasFileExtension("mid;midi"))
   return Result::fail(ru("Выберите клип и новое имя MIDI-файла"));
 auto config=roles;config.enabled&=!keyboard;
 auto region=processedClip(*c,clipOptions,config);auto out=identityNotes();
 if(map!=1&&config.enabled){
   auto dest=config;dest.map=map==0?0:3;
   for(auto& hit:region.hits){
     int r=mappedRole(config,hit.note);
     if(map==0){if(r==88)r=37;if(r==89)r=39;}
     int key=-1;for(int n=0;n<128;++n)if(mappedRole(dest,n)==r){key=n;break;}
     if(key<0)return Result::fail(ru("В выходной карте нет роли: ")+roleName(r));
     out[hit.note]=key;
   }
 }
 MemoryBlock bytes;auto result=writeClip(region,bytes,out);
 if(result.failed())return result;
 return file.replaceWithData(bytes.getData(),bytes.getSize())?Result::ok():Result::fail(ru("Ошибка записи MIDI"));
}
