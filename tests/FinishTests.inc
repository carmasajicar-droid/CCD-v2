// Run in a disposable profile only. Drive the actual logo button using JUCE
// hit testing, without access to Board's implementation or its settings.
int checkFinishes(File folder){
 auto pref=ccd::paths::roaming().getChildFile("ui-finish.txt");
 if(ccd::paths::profileRoot()==File()||pref.exists()||folder.createDirectory().failed())return 201;
 auto first=std::make_unique<ccd::Processor>(),second=std::make_unique<ccd::Processor>();
 first->prepareToPlay(44100,128);second->prepareToPlay(44100,128);
 auto open=[](auto& p){
   std::unique_ptr<AudioProcessorEditor> view(p->createEditor());
   view->setVisible(true);drain();drain();
   return view;
 };
 auto a=open(first),b=open(second);
 auto logo=[](Component& view){
   return dynamic_cast<Button*>(view.getComponentAt(view.getWidth()*85/1240,view.getHeight()*26/780));
 };
 auto click=[](Button* button){
   button->triggerClick();drain();drain();
 };
 auto press=[&](Component& board,String name){
   for(auto* item:board.getChildren())
     if(auto* bt=dynamic_cast<TextButton*>(item);bt&&bt->isVisible()&&bt->getButtonText()==name){
       click(bt);return true;
     }
   return false;
 };
 const String names[]={"Black Chrome","Glacier","Solar Tape"};
 auto matches=[&](Component& editor,int i){
   auto* button=logo(editor);
   return button&&button->getName()=="CCD v2"&&button->getTooltip().startsWith(names[i]);
 };
 if(!matches(*a,0)||!matches(*b,0)||pref.exists())return 202;
 auto* board=a->getChildComponent(0);
 const String screens[]={"Kit","Editor","Mixer","Effects","Modulation","Presets","Sequencer","Dynamics","Pads"};
 int total=0;
 for(auto screen:screens){
   if(screen=="Dynamics"&&!press(*board,"Editor"))return 203;
   if(screen=="Pads"&&!press(*board,"Kit"))return 204;
   if(!press(*board,screen))return 205;
   if(screen=="Kit"){
     auto* query=dynamic_cast<TextEditor*>(board->getComponentAt(95,134));
     if(!query)return 206;
     query->setText("Acetone");drain();
   }
   auto controls=board->getChildren();
   // Compare visibility, state, dimensions and hit targets, including sliders
   // whose internal value labels may be replaced by JUCE on a style change.
   auto layout=[&]{
     StringArray result;
     for(auto* item:board->getChildren()){
       if(!item->isVisible())continue;
       auto* at=board->getComponentAt(item->getBounds().getCentre());
       auto reachable=item==at||(at&&item->isParentOf(at));
       String text;
       if(auto* bt=dynamic_cast<Button*>(item))text=bt->getButtonText()+String(int(bt->getToggleState()));
       if(auto* ed=dynamic_cast<TextEditor*>(item))text=ed->getText();
       if(auto* s=dynamic_cast<Slider*>(item))text=String(s->getValue(),6);
       if(auto* cb=dynamic_cast<ComboBox*>(item))text=cb->getText();
       result.add(item->getBounds().toString()+":"+String(int(item->isEnabled()))+
                  ":"+String(int(reachable))+":"+text);
     }
     return result;
   };
   auto baseline=layout();
   MemoryBlock before;first->getStateInformation(before);
   uint32 initial=0,last=0;
   for(int step=0;step<4;++step){
     int k=step%3;
     if(step){
       if(!logo(*a))return 207;
       click(logo(*a));
       if(pref.loadFileAsString().trim()!=names[k])return 208;
     }
     if(!matches(*a,k)||!matches(*b,k))return 209;
     if(controls!=board->getChildren()||layout()!=baseline){
       auto now=layout();
       std::cerr<<screen<<" / "<<names[k]<<" layout changed"<<std::endl;
       for(int n=0;n<baseline.size();++n)if(now[n]!=baseline[n])
         std::cerr<<baseline[n]<<" -> "<<now[n]<<std::endl;
       return 210;
     }
     MemoryBlock after;first->getStateInformation(after);
     if(after!=before)return 211;
     auto snap=a->createComponentSnapshot(a->getLocalBounds());
     auto pixel=snap.getPixelAt(202,60).getARGB();
     auto peer=b->createComponentSnapshot({194,56,20,8});
     if(peer.getPixelAt(8,4).getARGB()!=pixel||pixel==last||(step==3&&pixel!=initial))return 212;
     if(!step)initial=pixel;
     last=pixel;
     if(step==3)break;
     auto save=[&](Image im,String suffix){
       MemoryOutputStream data;
       return PNGImageFormat().writeImageToStream(im,data)&&
         folder.getChildFile(names[k].replaceCharacter(' ','-')+"-"+screen+suffix+".png")
            .replaceWithData(data.getData(),data.getDataSize());
     };
     if(!save(snap,{}))return 213;
     for(int width:{868,1984}){
       a->setSize(width,width*780/1240);
       if(!matches(*a,k)||!dynamic_cast<Button*>(a->getComponentAt(1170*width/1240,32*width/1240)))return 214;
       for(int i=0;i<7;++i)if(!dynamic_cast<TextButton*>(a->getComponentAt((235+i*85)*width/1240,26*width/1240)))return 215;
       if(screen=="Kit"||screen=="Effects"){
         auto hi=a->createComponentSnapshot(a->getLocalBounds());
         if(hi.getWidth()!=width||!save(hi,"-"+String(width)))return 216;
       }
     }
     a->setSize(1240,780);
   }
   total+=baseline.size();
   std::cout<<screen<<" "<<baseline.size()<<" visible components unchanged across three finishes"<<std::endl;
 }
 for(int i:{1,2,0}){
   click(logo(*b));
   a.reset();b.reset();
   a=open(first);b=open(second);
   if(!matches(*a,i)||!matches(*b,i))return 217;
 }
 a.reset();b.reset();first->releaseResources();second->releaseResources();
 std::cout<<"PASS: "<<total<<" component checks, two instances, saved finish, project state and 70/100/160% hit tests"<<std::endl;
 return 0;
}
