#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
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
 double energy=0;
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
     if(std::memcmp(x.getReadPointer(c),y.getReadPointer(c),sizeof(float)*128)!=0){
       std::cerr<<"Direct mismatch block "<<i<<" channel "<<c<<std::endl;return false;
     }
     for(int k=0;k<128;++k){
       const float v=x.getSample(c,k);
       if(!std::isfinite(v))return false;
       energy+=v*v;
     }
   }
 }
 std::cout<<rate<<" Hz: 102400 identical stereo frames, energy "<<energy<<std::endl;
 return energy>0;
}
int checkPair(VST3PluginFormat& vst,const File& one,const File& two){
 OwnedArray<PluginDescription> x,y;
 vst.findAllTypesForFile(x,one.getFullPathName());
 vst.findAllTypesForFile(y,two.getFullPathName());
 if(x.size()!=1||y.size()!=1)return 10;
 std::cout<<x[0]->name<<" ID "<<x[0]->uniqueId<<" / "<<y[0]->name<<" ID "<<y[0]->uniqueId<<std::endl;
 if(x[0]->uniqueId==y[0]->uniqueId||x[0]->name!="CCD"||y[0]->name!="CCD v2")return 11;
 String error;
 auto first=vst.createInstanceFromDescription(*x[0],44100,128,error);
 if(!first){std::cerr<<error;return 12;}
 auto second=vst.createInstanceFromDescription(*y[0],44100,128,error);
 if(!second){std::cerr<<error;return 13;}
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
 if(String(argv[1])=="--pair")return argc==4?checkPair(vst,File(argv[2]),File(argv[3])):1;
 OwnedArray<PluginDescription> list;
 vst.findAllTypesForFile(list,File(argv[1]).getFullPathName());
 if(list.isEmpty()){std::cerr<<"No VST3";return 2;}
 String error;
 auto instance=vst.createInstanceFromDescription(*list[0],44100,128,error);
 if(!instance){std::cerr<<error;return 3;}
 auto& p=*instance;
 std::cout<<p.getName()<<" out buses "<<p.getBusCount(false)<<" params "<<p.getParameters().size()<<std::endl;
 if(p.getBusCount(false)!=16||!p.acceptsMidi()||p.getLatencySamples()!=0)return 4;
 p.setRateAndBufferSizeDetails(44100,128);
 p.prepareToPlay(44100,128);
 auto pump=[](int ms){MessageManager::getInstance()->runDispatchLoopUntil(ms);};
 pump(400);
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
