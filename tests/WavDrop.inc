// Call the JUCE target used for native file drops, without touching host projects.
int checkWavDrop(File folder){
 const auto wav=folder.getChildFile("external-hit.wav");
 const auto broken=folder.getChildFile("invalid-hit.wav");
 if(wav.exists()||broken.exists())return 180;
 constexpr int n=4410;
 MemoryOutputStream data;
 data.write("RIFF",4);data.writeInt(36+2*n);
 data.write("WAVEfmt ",8);data.writeInt(16);
 data.writeShort(1);data.writeShort(1);data.writeInt(44100);data.writeInt(88200);
 data.writeShort(2);data.writeShort(16);data.write("data",4);data.writeInt(n*2);
 for(int i=0;i<n;++i)data.writeShort(short(10000*std::sin(.1*i)));
 if(!wav.replaceWithData(data.getData(),data.getDataSize())||!broken.replaceWithData(data.getData(),64))return 181;
 MemoryBlock saved;
 {
   auto proc=std::make_unique<ccd::Processor>();auto& p=*proc;
   p.prepareToPlay(44100,128);drain();
   auto window=std::unique_ptr<AudioProcessorEditor>(p.createEditor());window->setVisible(true);drain();
   auto* board=window->getChildComponent(0);
   auto* drop=dynamic_cast<FileDragAndDropTarget*>(board);
   auto* button=dynamic_cast<TextButton*>(window->getComponentAt(350,216));
   if(!drop||!button||!button->onClick)return 182;
   button->onClick();drain();
   auto old=p.pads;
   for(auto file:{broken,wav}){
     StringArray paths{file.getFullPathName()};
     if(!drop->isInterestedInFileDrag(paths))return 183;
     drop->filesDropped(paths,392,488);drain(); // bank page 32-47, pad 36
     if(file==broken&&p.pads[36].file!=old[36].file)return 184;
   }
   for(int i=0;i<128;++i)if(i!=36&&p.pads[i].file!=old[i].file)return 185;
   if(p.pads[36].file!=wav||p.pads[36].wave[1]<.2f)return 186;
   p.getStateInformation(saved);
 }
 auto proc=std::make_unique<ccd::Processor>();auto& p=*proc;
 p.prepareToPlay(44100,128);
 p.setStateInformation(saved.getData(),int(saved.getSize()));drain();
 if(p.pads[36].file!=wav)return 187;
 AudioBuffer<float> out(p.getTotalNumOutputChannels(),128);MidiBuffer midi;
 bool audible=false;
 for(int k=0;k<15&&!audible;k++){
   p.hit(36);p.processBlock(out,midi);
   audible=out.getMagnitude(0,128)>.001f;
   if(!audible)drain();
 }
 if(!audible)return 188;
 auto json=String::fromUTF8(static_cast<const char*>(saved.getData()),int(saved.getSize()))
           .replace("external-hit.wav","missing-hit.wav");
 p.setStateInformation(json.toRawUTF8(),int(json.getNumBytesAsUTF8()));drain();
 if(p.pads[36].file!=File()||p.pads[36].warning.isEmpty())return 189;
 p.getStateInformation(saved);
 if(!String::fromUTF8(static_cast<const char*>(saved.getData()),int(saved.getSize())).contains("missing-hit.wav"))return 190;
 if(p.assignWav(36,wav.getFullPathName(),false)!=36||p.pads[36].warning.isNotEmpty())return 191;
 MemoryBlock after;if(!wav.loadFileAsData(after)||after!=data.getMemoryBlock())return 192;
 std::cout<<"WAV target: invalid input, pad 36, other pads, state, audio, missing file and relink OK"<<std::endl;
 return 0;
}
