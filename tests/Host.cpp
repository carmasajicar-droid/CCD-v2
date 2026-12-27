#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include <map>
#include <windows.h>
#include <psapi.h>
using namespace juce;
namespace {
MemoryBlock saveState(AudioProcessor& p){
 MemoryBlock state;p.getStateInformation(state);return state;
}
var readProject(const MemoryBlock& state){
 if(auto xml=AudioProcessor::getXmlFromBinary(state.getData(),(int)state.getSize()))
   if(auto* component=xml->getChildByName("IComponent")){
     MemoryBlock raw;
     if(raw.fromBase64Encoding(component->getAllSubText()))
       return JSON::parse(String::fromUTF8((const char*)raw.getData(),(int)raw.getSize()));
   }
 return {};
}
bool compareDirect(AudioProcessor& a,AudioProcessor& b,int rate){
 if(a.getTotalNumOutputChannels()!=2||b.getTotalNumOutputChannels()!=2)return false;
 AudioBuffer<float> x(2,128),y(2,128);
 double energy=0,maxDelta=0,squared=0;int firstMismatch=-1;
 // Include a full velocity kick, snare, toms and a hat choke at nonzero offsets.
 constexpr int notes[]={36,38,46,42,41,50,36,38};
 for(int i=0;i<800;++i){
   x.clear();y.clear();
   MidiBuffer left,right;
   if(i%80==0&&i/80<8){
     auto m=MidiMessage::noteOn(10,notes[i/80],(uint8)(127-7*(i/80)));
     left.addEvent(m,27);right.addEvent(m,27);
   }
   a.processBlock(x,left);b.processBlock(y,right);
   // Both VST3s stream in real time. Give their disk readers the block duration.
   if(i%4==0)Thread::sleep(1000*512/rate);
   for(int c=0;c<2;++c){
     for(int k=0;k<128;++k){
       const double diff=std::abs(double(x.getSample(c,k))-y.getSample(c,k));
       if(diff&&firstMismatch<0)firstMismatch=i*128+k;
       if(!std::isfinite(diff))return false;
       maxDelta=std::max(maxDelta,diff);squared+=diff*diff;
     }
     for(int k=0;k<128;++k){
       const float v=x.getSample(c,k);
       if(!std::isfinite(v))return false;
       energy+=v*v;
     }
   }
 }
 std::cout<<rate<<" Hz: 102400 stereo frames; first delta "<<firstMismatch
          <<" peak "<<maxDelta<<" rms "<<std::sqrt(squared/204800.)<<" energy "<<energy<<std::endl;
 return energy>0&&maxDelta==0;
}
int wetMigration(VST3PluginFormat& vst,const File& oldPath,const File& newPath){
 MemoryBlock state;
 std::map<String,String> ids;
 for(bool legacy:{true,false}){
   OwnedArray<PluginDescription> desc;
   vst.findAllTypesForFile(desc,(legacy?oldPath:newPath).getFullPathName());
   if(desc.size()!=1||desc[0]->name!="CCD v2")return 60;
   String error;auto p=vst.createInstanceFromDescription(*desc[0],48000,128,error);
   if(!p){std::cerr<<error;return 61;}
   p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
   if(!legacy)p->setStateInformation(state.getData(),(int)state.getSize());
   auto pump=[](){MessageManager::getInstance()->runDispatchLoopUntil(200);};
   auto flush=[&]{
     AudioBuffer<float> data(2,128);data.clear();MidiBuffer events;
     p->processBlock(data,events);pump();
   };
   pump();
   int wet=0,common=0;
   for(int i=0;i<p->getParameters().size();++i){
     auto* param=p->getHostedParameter(i);if(!param)return 62;
     const auto name=param->getName(80),id=param->getParameterID();
     if(name.endsWith(" Wet"))++wet;
     else if(!name.startsWith("Macro ")&&name!="Preset Amount")continue;
     if(legacy){
       if(!ids.emplace(name,id).second)return 63;
       if(name=="Pad 36 Comp Wet")param->setValueNotifyingHost(.25f);
       if(name=="Bus 1 EQ Wet")param->setValueNotifyingHost(.375f);
       if(name=="Return B Delay Wet")param->setValueNotifyingHost(.5f);
       if(name=="Master Width Wet")param->setValueNotifyingHost(.625f);
       if(name=="Preset Amount")param->setValueNotifyingHost(.75f);
     }else{
       if(!ids.count(name)||ids.at(name)!=id||name.startsWith("Pad ")){
         std::cerr<<"Changed parameter ID "<<name<<" "<<id<<std::endl;return 64;
       }
       ++common;
     }
   }
   std::cout<<desc[0]->version<<" total "<<p->getParameters().size()<<" Wet "<<wet<<" matching IDs "<<common<<std::endl;
   if(wet!=(legacy?1507:99)||(!legacy&&common!=108))return 65;
   flush();state=saveState(*p);
   auto doc=readProject(state);auto rack=doc["rack"];
   auto slot=[&](String key,int index,int effect){
     if(auto* rows=rack[Identifier(key)].getArray())for(auto& row:*rows)
       if((int)row["slot"]==index)return (float)row["wet"][effect];
     return -1.f;
   };
   if(slot("pad",36,1)!=.25f||slot("bus",0,0)!=.375f||slot("returns",1,6)!=.5f||
      (float)rack["master"]["wet"][10]!=.625f||(float)doc["presets"]["range"]["host"]!=.75f){
     std::cerr<<"Wet/Amount restore mismatch "<<slot("pad",36,1)<<" "<<slot("bus",0,0)<<" "
       <<slot("returns",1,6)<<" "<<(float)rack["master"]["wet"][10]<<" "<<(float)doc["presets"]["range"]["host"]<<std::endl;
     return 66;
   }
   if(!legacy){
     for(auto* param:p->getParameters())if(param->getName(80)=="Master Width Wet")param->setValueNotifyingHost(.125f);
     flush();auto updated=readProject(saveState(*p));
     if((float)updated["rack"]["master"]["wet"][10]!=.125f)return 67;
   }
   p->releaseResources();
 }
 std::cout<<"Wet IDs, legacy pad values, retained automation and Amount OK"<<std::endl;
 return 0;
}
int checkPair(VST3PluginFormat& vst,const File& one,const File& two,bool sameProduct=false){
 OwnedArray<PluginDescription> x,y;
 vst.findAllTypesForFile(x,one.getFullPathName());
 vst.findAllTypesForFile(y,two.getFullPathName());
 if(x.size()!=1||y.size()!=1)return 10;
 std::cout<<x[0]->name<<" ID "<<x[0]->uniqueId<<" / "<<y[0]->name<<" ID "<<y[0]->uniqueId<<std::endl;
 if((x[0]->uniqueId==y[0]->uniqueId)!=sameProduct||
    x[0]->name!=(sameProduct?"CCD v2":"CCD")||y[0]->name!="CCD v2")return 11;
 String error;
 auto first=vst.createInstanceFromDescription(*x[0],44100,128,error);
 if(!first){std::cerr<<error;return 12;}
 auto second=vst.createInstanceFromDescription(*y[0],44100,128,error);
 if(!second){std::cerr<<error;return 13;}
 if(sameProduct){
   if(x[0]->version==y[0]->version||first->getParameters().size()!=second->getParameters().size())return 20;
   for(int i=0;i<first->getParameters().size();++i){
     auto *a=first->getHostedParameter(i),*b=second->getHostedParameter(i);
     if(!a||!b||a->getParameterID()!=b->getParameterID()||a->getName(128)!=b->getName(128)
        ||a->getNumSteps()!=b->getNumSteps()||a->getDefaultValue()!=b->getDefaultValue()
        ||a->isAutomatable()!=b->isAutomatable()){
       std::cerr<<"Parameter mismatch at "<<i<<std::endl;return 21;
     }
   }
   std::cout<<x[0]->version<<" -> "<<y[0]->version<<": "<<first->getParameters().size()
            <<" ordered parameter IDs, names, steps, defaults and automation flags match"<<std::endl;
 }
 auto macro=[](AudioProcessor& p)->AudioProcessorParameter*{
   for(auto* param:p.getParameters())if(param->getName(64)=="Macro 1")return param;
   return nullptr;
 };
 auto* ma=macro(*first);auto* mb=macro(*second);
 if(!ma||!mb)return 14;
 auto pump=[](){MessageManager::getInstance()->runDispatchLoopUntil(650);};
 for(int rate:{44100,48000}){
   for(auto* plugin:{first.get(),second.get()}){
     plugin->setRateAndBufferSizeDetails(rate,128);
     plugin->prepareToPlay(rate,128);
   }
   pump();
   ma->setValueNotifyingHost(.25f);mb->setValueNotifyingHost(.75f);
   auto flush=[](AudioProcessor& p){
     AudioBuffer<float> silence(2,128);silence.clear();MidiBuffer events;p.processBlock(silence,events);
   };
   flush(*first);flush(*second);pump();
   auto legacy=saveState(*first),independent=saveState(*second);
   if(readProject(legacy)["machine"].toString()!="Acetone Rhythm-Ace-FR6")return 15;
   if(ma->getValue()!=.25f||mb->getValue()!=.75f)return 16;
   second->setStateInformation(legacy.getData(),(int)legacy.getSize());pump();
   if(mb->getValue()!=.25f||readProject(saveState(*second))["machine"].toString()!="Acetone Rhythm-Ace-FR6")return 17;
   if(!compareDirect(*first,*second,rate))return 18;
   second->setStateInformation(independent.getData(),(int)independent.getSize());pump();
   if(ma->getValue()!=.25f||mb->getValue()!=.75f)return 19;
   first->releaseResources();second->releaseResources();
 }
 std::cout<<"Side-by-side state isolation and Direct comparison passed"<<std::endl;
 return 0;
}
}
int wmain(int argc,wchar_t**argv){
 if(argc<2)return 1;
 ScopedJuceInitialiser_GUI gui;
 VST3PluginFormat vst;
 if(String(argv[1])=="--wet-migration")return argc==4?wetMigration(vst,File(String(argv[2])),File(String(argv[3]))):1;
 if(String(argv[1])=="--pair")return argc==4?checkPair(vst,File(argv[2]),File(argv[3])):1;
 if(String(argv[1])=="--same-product")return argc==4?checkPair(vst,File(argv[2]),File(argv[3]),true):1;
 OwnedArray<PluginDescription> list;
 vst.findAllTypesForFile(list,File(argv[1]).getFullPathName());
 if(list.isEmpty()){std::cerr<<"No VST3";return 2;}
 String error;
 if(argc==3&&String(argv[2])=="--memory"){
   auto privateBytes=[](){
     PROCESS_MEMORY_COUNTERS_EX m{};
     GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m));
     return double(m.PrivateUsage)/1048576.;
   };
   std::vector<std::unique_ptr<AudioPluginInstance>> voices;
   const auto before=privateBytes();
   for(int k=0;k<3;++k){
     auto next=vst.createInstanceFromDescription(*list[0],48000,128,error);if(!next)return 90;
     next->setRateAndBufferSizeDetails(48000,128);next->prepareToPlay(48000,128);
     MessageManager::getInstance()->runDispatchLoopUntil(650);
     AudioBuffer<float> data(2,128);MidiBuffer midi;data.clear();next->processBlock(data,midi);
     voices.push_back(std::move(next));
     std::cout<<list[0]->version<<" instances "<<(k+1)<<" private delta MiB "<<privateBytes()-before<<std::endl;
   }
   for(auto& plugin:voices)plugin->releaseResources();
   return 0;
 }
 auto instance=vst.createInstanceFromDescription(*list[0],44100,128,error);
 if(!instance){std::cerr<<error;return 3;}
 auto& p=*instance;
 std::cout<<p.getName()<<" out buses "<<p.getBusCount(false)<<" params "<<p.getParameters().size()<<std::endl;
 if(p.getBusCount(false)!=16||!p.acceptsMidi()||p.getLatencySamples()!=0)return 4;
 p.setRateAndBufferSizeDetails(44100,128);
 p.prepareToPlay(44100,128);
 auto pump=[](int ms){MessageManager::getInstance()->runDispatchLoopUntil(ms);};
 pump(400);
 if(argc==3&&String(argv[2])=="--check-ccd-resources"){
   std::unique_ptr<AudioProcessorEditor> editor(p.createEditorIfNeeded());
   if(!editor)return 91;
   editor->setVisible(true);pump(200);editor.reset();
   auto root=SystemStats::getEnvironmentVariable("CCD_V2_PROFILE_ROOT",{});
   p.releaseResources();
   return File::isAbsolutePath(root)&&File(root).getChildFile("result.txt")
       .loadFileAsString().trimEnd().endsWith("PASS")?0:92;
 }
 // Read only the embedded CCD component state in known FLP fixtures.
 // Does not instantiate Fruity Wrapper or try to remap its automation.
 if(argc>3&&String(argv[2])=="--fixture-state"){
   for(int f=3;f<argc;f++){
     File file(argv[f]);MemoryBlock bytes;
     if(!file.hasFileExtension("flp")||file.getSize()>1024*1024||!file.loadFileAsData(bytes))return 80;
     std::string_view view(static_cast<const char*>(bytes.getData()),bytes.getSize());
     auto start=view.find("{\"schema\": 4, \"midi\":");
     if(start==view.npos)return 81;
     auto end=view.find('\0',start);if(end==view.npos)return 82;
     MemoryBlock raw(view.data()+start,end-start);
     auto original=JSON::parse(String::fromUTF8(view.data()+start,int(end-start)));
     auto overlay=original["midi"]["clips"][0]["noteData"].toString();
     if(overlay.isEmpty())return 83;
     auto state=saveState(p);
     auto xml=AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
     if(!xml||!xml->getChildByName("IComponent"))return 84;
     xml->getChildByName("IComponent")->deleteAllChildElements();
     xml->getChildByName("IComponent")->addTextElement(raw.toBase64Encoding());
     AudioProcessor::copyXmlToBinary(*xml,state);
     // Exercise both host orders: open the editor before or after restoring state.
     std::unique_ptr<AudioProcessorEditor> editor;
     auto open=[&]{
       editor.reset(p.createEditorIfNeeded());
       if(!editor)return false;
       editor->setVisible(true);pump(200);
       return editor->getWidth()>0&&editor->getHeight()>0;
     };
     if(f%2&&!open())return 86;
     p.setStateInformation(state.getData(),int(state.getSize()));pump(650);
     if(!(f%2)&&!open())return 87;
     editor->setVisible(false);editor.reset();
     AudioBuffer<float> data(2,128);data.clear();MidiBuffer midi;p.processBlock(data,midi);
     auto saved=readProject(saveState(p));
     auto clip=saved["midi"]["clips"][0],old=original["midi"]["clips"][0];
     if(clip["noteData"].toString()!=overlay||clip["smf"]!=old["smf"]||
        clip["map"]!=old["map"]||clip["channel"]!=old["channel"]||clip["track"]!=old["track"]||
        saved["machine"]!=original["machine"])return 85;
     std::cout<<file.getFileName()<<": embedded MIDI, edits, track, channel, map and kit restored"<<std::endl;
   }
   p.releaseResources();return 0;
 }
 auto check=[&](){
   AudioBuffer<float> data(p.getTotalNumOutputChannels(),128);
   MidiBuffer midi;float peak=0;int first=-1;
   for(int i=0;i<80;i++){
     data.clear();midi.clear();
     if(!i)midi.addEvent(MidiMessage::noteOn(1,36,(uint8)127),27);
     p.processBlock(data,midi);
     for(int k=0;k<128;k++){
       auto v=data.getSample(0,k);
       if(!std::isfinite(v))return false;
       if(first<0&&v!=0)first=i*128+k;
       peak=jmax(peak,std::abs(v));
     }
   }
   std::cout<<"First nonzero "<<first<<" peak "<<peak<<std::endl;
   return first>=27&&peak>0;
 };
 if(!check())return 5;
 MemoryBlock state;p.getStateInformation(state);std::cout<<"State bytes "<<state.getSize()<<std::endl;
 if(!state.getSize())return 6;
 {
   std::unique_ptr<AudioProcessorEditor> editor(p.createEditorIfNeeded());
   if(!editor)return 7;
   editor->setVisible(true);pump(300);
   if(argc>2){
     auto image=editor->createComponentSnapshot(editor->getLocalBounds());
     FileOutputStream output{File(String(argv[2]))};output.setPosition(0);output.truncate();
     PNGImageFormat().writeImageToStream(image,output);
   }
   std::cout<<"Editor "<<editor->getWidth()<<"x"<<editor->getHeight()<<std::endl;
   editor->setVisible(false);
 }
 p.releaseResources();p.setStateInformation(state.getData(),(int)state.getSize());
 auto layout=p.getBusesLayout();
 for(auto& set:layout.outputBuses)set=AudioChannelSet::stereo();
 if(!p.setBusesLayout(layout))return 8;
 p.setRateAndBufferSizeDetails(48000,128);p.prepareToPlay(48000,128);pump(500);
 std::cout<<"Active channels "<<p.getTotalNumOutputChannels()<<std::endl;
 bool ok=check();p.releaseResources();
 return ok?0:9;
}
