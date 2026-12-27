// Included from Processor.cpp after the processor implementation is defined.
// Clip data is owned by the UI. Only precompiled schedules reach the audio thread.
namespace {
std::array<int,128> identityNotes(){
 std::array<int,128> out{};for(int i=0;i<128;i++)out[i]=i;return out;
}
var writeOptions(const ClipOptions& x){
 auto v=obj();put(v,"start",x.start);put(v,"end",x.end);put(v,"grid",x.quantize);put(v,"human",x.humanize);
 put(v,"fileTempo",x.fileTempo);put(v,"bar",x.barSync);
 put(v,"editSnap",x.editSnap);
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
 const double snap=v["editSnap"];
 for(double step:{.5,.25,1./6,.125,.0625})if(std::abs(snap-step)<1.e-8)x.editSnap=step;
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
   stopPreviewMidi();status=ru("Could not read MIDI file");return;
 }
 previewing=true;auto config=roles;config.enabled&=!keyboard;
 impl->player.compile(preview,{},config);
 impl->clipTransport.send({true,true,false,preview.bpmAt(0),{}});
 status=ru("Preview · ")+file.getFileName();
}
void Processor::stopPreviewMidi(){
 if(!previewing)return;
 previewing=false;syncClip();status=ru("Preview stopped");
}
void Processor::armCapture(int bars){
 impl->localTempo=jlimit(40.,220.,(double)presets().pattern.getProperty("bpm",108.));
 impl->capture.arm(bars);
 status=localCapture()?ru("Recording MIDI · up to ")+String(bars)+(bars==1?" bar":" bars"):ru("Recording starts at the next bar in FL Studio");
 ++clipRevision;
}
void Processor::stopCapture(){impl->capture.stop();}
void Processor::cancelCapture(){impl->capture.cancel();status=ru("Recording cancelled");++clipRevision;}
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
 if(total>16*1024*1024||clips.size()>=128){status=ru("Project limit reached (128 clips or 16 MB of MIDI)");return;}
 stopPreviewMidi();
 if(detect&&roles.map!=3&&!clip.pitched){
   std::array<int,128> counts{};for(auto& h:clip.hits)if(clip.accepts(h))++counts[h.note];
   roles.map=detectRoleMap(counts);
 }
 ClipRecord record;record.relative=relative;record.encoded=raw.toBase64Encoding();record.map=roles.map;
 clipRecords.push_back(std::move(record));clips.push_back(std::move(clip));clipIndex=(int)clips.size()-1;
 clipOptions={};clipPlay=false;clipFollow=!localCapture();clipActive=true;
 if(presets().demo)presets().toggleDemo();
 roleTable=buildRoles(roles,pads);updateClip();
 status=currentClip()->pitched?ru("Possible melodic part. Choose a keyboard sound."):ru("MIDI loaded · ")+currentClip()->name;
 ++revision;++clipRevision;
}
bool Processor::clipEditFits(int count){
 auto* c=currentClip();if(!c||count<0)return false;
 size_t total=16+21*size_t(count);
 for(auto& rec:clipRecords)total+=rec.encoded.getIntValue();
 for(auto& other:clips)if(&other!=c)total+=other.noteEdits.getIntValue();
 if(total>16*1024*1024){
   status=ru("Project MIDI exceeds 16 MB including edits");return false;
 }
 return true;
}
int Processor::editClipHit(int index,const ClipHit* value){
 auto* c=currentClip();if(!c||!clipEditFits(int(c->hits.size())+(index<0?1:!value?-1:0)))return -1;
 int selected=c->editHit(index,value);
 if(selected<0){status=ru("Note out of range or clip limit reached");return -1;}
 commitClipEdit();
 return selected;
}
int Processor::replayClipHit(bool redo){
 auto* c=currentClip();if(!c||!clipEditFits(c->replaySize(redo)))return -1;
 int selected=c->replayHit(redo);
 if(selected>=0)commitClipEdit();
 return selected;
}
void Processor::commitClipEdit(){
 previewing=false;clipActive=true;
 if(presets().demo)presets().toggleDemo();
 updateClip();++clipRevision;
 status=ru("Clip edited · Source file unchanged");
 updateHostDisplay(AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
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
 if(rejected)status=ru("Corrupt clips: ")+String(rejected);
 ++clipRevision;syncClip();
}
Result Processor::exportClip(File file,int map){
 auto* c=currentClip();if(!c||!paths::exportAllowed(file)||!file.hasFileExtension("mid;midi"))
   return Result::fail(ru("Choose a clip and a new MIDI file name"));
 auto config=roles;config.enabled&=!keyboard;
 auto region=processedClip(*c,clipOptions,config);auto out=identityNotes();
 if(map!=1&&config.enabled){
   auto dest=config;dest.map=map==0?0:3;
   for(auto& hit:region.hits){
     int r=mappedRole(config,hit.note);
     if(map==0){if(r==88)r=37;if(r==89)r=39;}
     int key=-1;for(int n=0;n<128;++n)if(mappedRole(dest,n)==r){key=n;break;}
     if(key<0)return Result::fail(ru("Role missing from output map: ")+roleName(r));
     out[hit.note]=key;
   }
 }
 MemoryBlock bytes;auto result=writeClip(region,bytes,out);
 if(result.failed())return result;
 return file.replaceWithData(bytes.getData(),bytes.getSize())?Result::ok():Result::fail(ru("Could not write MIDI file"));
}
