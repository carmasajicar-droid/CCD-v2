// Included inside Board. The two persistent Rows retain scroll positions across rebuilds.
 Rows libraryClips,projectClips;
 TextEditor libraryQuery;
 File libraryChoice;
 int captureLength=2,clipExportMap=1;
 bool clipDeletePending=false;
 bool validClipFile(int i)const{return isPositiveAndBelow(i,(int)p.clipFiles.size());}
 bool validProjectClip(int i)const{return isPositiveAndBelow(i,(int)p.clips.size());}
 void hideClipExtras(){
   if(tab==8&&clipScreen&&extrasOpen)return;
   libraryClips.list.setVisible(false);projectClips.list.setVisible(false);libraryQuery.setVisible(false);
   clipDeletePending=false;
   if(p.previewing)p.stopPreviewMidi();
 }
 void visibleClipFiles(){
   auto q=libraryQuery.getText().trim();
   auto& rows=libraryClips.ids;rows.clear();
   int selected=-1;
   for(int i=0;i<(int)p.clipFiles.size();++i){
     auto& f=p.clipFiles[i];
     if(q.isNotEmpty()&&!f.getRelativePathFrom(p.clipFolder).containsIgnoreCase(q))continue;
     rows.push_back(i);if(libraryChoice==f)selected=i;
   }
   if(selected<0)libraryChoice=File();
   libraryClips.refresh(selected);repaint(24,240,450,405);
 }
 void importLibraryClip(File f){
   if(f==File()||!f.existsAsFile()){p.status=tr("Select a MIDI file first");return;}
   if(p.previewing)p.stopPreviewMidi();
   auto count=p.clips.size();p.importMidi(f);if(p.clips.size()>count)openGrid();else refresh();
 }
 void wireClipExtras(){
   libraryQuery.setFont(font(16));libraryQuery.setIndents(10,6);
   libraryQuery.setTextToShowWhenEmpty(tr("Search by name or folder"),muted);
   libraryQuery.onTextChange=[this]{visibleClipFiles();};
   libraryClips.list.setRowHeight(49);projectClips.list.setRowHeight(52);
   libraryClips.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validClipFile(i))return;
     auto& f=p.clipFiles[i];int w=r.getWidth();
     if(selected){g.fillAll(face);g.setColour(mint);g.fillRect(0,0,3,r.getHeight());}
     label(g,{12,1,w-62,25},f.getFileNameWithoutExtension(),16,selected?mint:ink,true);
     label(g,{w-51,3,44,21},f.getFileExtension().substring(1).toUpperCase(),12,muted,true,Justification::centredRight);
     auto dir=f.getParentDirectory();
     label(g,{12,24,w-18,22},dir==p.clipFolder?dir.getFileName():dir.getRelativePathFrom(p.clipFolder),13,muted);
     g.setColour(edge);g.drawHorizontalLine(48,9.f,float(w-9));
   };
   libraryClips.clicked=[this](int i){
     if(!validClipFile(i))return;
     libraryChoice=p.clipFiles[i];clipDeletePending=false;
     p.previewMidi(libraryChoice);refresh();
   };
   libraryClips.loaded=[this](int i){if(validClipFile(i))importLibraryClip(p.clipFiles[i]);};
   projectClips.paint=[this](Graphics&g,int i,R r,bool){
     if(!validProjectClip(i))return;
     auto& c=p.clips[i];bool active=p.clipIndex==i;int w=r.getWidth();
     if(active){g.fillAll(face);g.setColour(amber);g.fillRect(0,0,3,r.getHeight());}
     label(g,{10,1,33,26},String(i+1),14,active?amber:muted,true);
     label(g,{43,1,w-50,26},c.name,16,active?amber:ink,true);
     label(g,{43,26,w-50,21},tr("Notes  ")+String((int)c.hits.size())+tr("     /     ")+String(c.endBeat,2)+tr(" beats"),13,muted);
     g.setColour(edge);g.drawHorizontalLine(51,9.f,float(w-9));
   };
   projectClips.clicked=[this](int i){
     if(!validProjectClip(i))return;
     if(p.previewing)p.stopPreviewMidi();
     clipDeletePending=false;
     if(p.clipIndex!=i||!p.clipActive)p.selectClip(i);
     refresh();
   };
   projectClips.loaded=[this](int i){
     if(!validProjectClip(i))return;
     if(p.clipIndex!=i||!p.clipActive)p.selectClip(i);
     if(!p.clipActive&&p.currentClip())p.selectClip(p.clipIndex);openGrid();
   };
 }
 void chooseClipDirectory(){
   chooser=std::make_unique<FileChooser>(tr("MIDI Clip Folder"),p.clipFolder);
   chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectDirectories,
     [safe=Component::SafePointer<Board>(this)](const FileChooser& fc){
       auto dir=fc.getResult();if(!safe||!dir.isDirectory())return;
       auto& b=*safe.getComponent();
       if(b.p.previewing)b.p.stopPreviewMidi();
       b.libraryChoice=File();b.libraryQuery.clear();b.p.setClipFolder(dir);b.refresh();
     });
 }
 void saveClipToMidi(){
   auto* clip=p.currentClip();if(!clip||p.previewing)return;
   auto name=File::createLegalFileName(clip->name).trim();
   auto base=File::getSpecialLocation(File::userDocumentsDirectory);
   auto f=base.getNonexistentChildFile((name.isEmpty()?"CCD v2":name)+" - CCD v2",".mid",true);
   chooser=std::make_unique<FileChooser>(tr("Save MIDI Clip"),f,"*.mid");
   chooser->launchAsync(FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting,
     [safe=Component::SafePointer<Board>(this),index=p.clipIndex,mapId=clipExportMap,name=clip->name](const FileChooser& fc){
       auto dest=fc.getResult();if(!safe||dest==File())return;
       auto& proc=safe->p;
       if(proc.previewing||proc.clipIndex!=index||!proc.currentClip()||proc.currentClip()->name!=name){
          proc.status=tr("Clip changed. Export again.");return;
       }
       auto result=proc.exportClip(dest.withFileExtension("mid"),mapId);
       proc.status=result.wasOk()?tr("MIDI saved"):result.getErrorMessage();
     });
 }
 void clipExtras(){
   auto* active=p.currentClip();bool selected=active!=nullptr&&!p.previewing;
   bool recording=p.recording();
   area({12,76,1216,64});
   btn({25,90,142,36},tr("‹  Sequencer"),[this]{openGrid();});
   text({187,87,372,42},tr("MIDI Library"),21,ink,true);
   text({552,87,655,42},tr("Drop a .mid or .midi file into CCD v2"),15,muted,false,Justification::centredRight);
   area({12,149,470,589});area({491,149,365,589});area({865,149,363,236});area({865,394,363,344});
   caption(28,162,200,tr("Files on Disk"));
   btn({289,161,177,34},tr("Choose Folder…"),[this]{chooseClipDirectory();});
   text({28,196,436,25},p.clipFolder==File()?tr("No folder selected"):p.clipFolder.getFullPathName(),14,muted);
   place(libraryQuery,{28,229,438,34});visibleClipFiles();
   place(libraryClips.list,{28,273,438,343});
   shapes.push_back([this](Graphics&g){
     if(!libraryClips.ids.empty())return;
     const bool noFolder=p.clipFolder==File();
     const bool emptyFolder=p.clipFiles.empty();
     auto msg=p.scanningClips?tr("Scanning for MIDI files…"):noFolder?tr("Choose a MIDI folder"):
       emptyFolder?tr("No MIDI files found"):tr("No matches");
     label(g,{28,402,438,36},msg,17,ink,true,Justification::centred);
     if(!p.scanningClips){
       auto help=noFolder?tr("Or drop a .mid file into the window"):
          emptyFolder?tr("Choose another folder containing .mid or .midi files"):tr("Change or clear the search");
       label(g,{28,438,438,29},help,14,muted,false,Justification::centred);
     }
   });
   libraryClips.list.setColour(ListBox::backgroundColourId,Colours::transparentBlack);
   text({28,624,438,28},tr("Click to preview, double-click to add"),14,muted);
   btn({28,668,142,45},p.previewing?tr("Stop"):tr("Preview"),[this]{
     if(p.previewing)p.stopPreviewMidi();
     else if(libraryChoice.existsAsFile())p.previewMidi(libraryChoice);
     else p.status=tr("Select a MIDI file from the list");
     refresh();
   },p.previewing);
   btn({177,668,289,45},tr("Add to Project"),[this]{importLibraryClip(libraryChoice);});
   caption(507,162,310,tr("Project Clips   /   ")+String((int)p.clips.size()));
   projectClips.ids.resize(p.clips.size());std::iota(projectClips.ids.begin(),projectClips.ids.end(),0);
   projectClips.refresh(p.clipIndex);
   if(p.clips.empty()){
     text({508,355,331,28},tr("No clips in this project"),16,muted,true,Justification::centred);
     text({508,385,331,28},tr("Import a file or record MIDI"),14,muted,false,Justification::centred);
     projectClips.list.setVisible(false);
   }else place(projectClips.list,{507,200,333,416});
   text({507,624,333,28},clipDeletePending?tr("Remove selected clip from project?"):tr("The original file will stay on disk."),14,clipDeletePending?amber:muted);
   btn({507,668,160,45},clipDeletePending?tr("Cancel"):tr("Open in Grid"),[this]{
     if(clipDeletePending){clipDeletePending=false;refresh();return;}
     if(!p.clipActive&&p.currentClip())p.selectClip(p.clipIndex);openGrid();
   }).setEnabled(selected||clipDeletePending);
   btn({674,668,166,45},clipDeletePending?tr("Confirm"):tr("Remove"),[this]{
     if(clipDeletePending){p.removeClip(p.clipIndex);clipDeletePending=false;}
     else clipDeletePending=true;
     refresh();
   },clipDeletePending).setEnabled(selected);
   const bool local=p.localCapture();
   caption(882,162,320,local?tr("Record MIDI · Standalone"):tr("Record MIDI from FL Studio"));
   text({882,200,326,25},tr("Record Length"),15,muted);
   combo({882,230,142,38},{tr("1 Bar"),tr("2 Bars"),tr("4 Bars"),tr("8 Bars"),tr("16 Bars")},captureLength,
         [this](int i){captureLength=i;}).setEnabled(!recording);
   btn({1031,230,180,38},recording?(local?tr("Stop & Save Clip"):tr("Cancel Take")):tr("Record"),[this]{
     if(p.recording()){if(p.localCapture())toggleTransport();else p.cancelCapture();}
     else{if(p.previewing)p.stopPreviewMidi();p.armCapture(1<<captureLength);}
     refresh();
   },recording);
   if(local){
     const bool backing=p.clipPlay||p.presets().demo;
     auto bpm=backing?p.transportTempo.load():(double)p.presets().pattern.getProperty("bpm",108.);
     text({1040,198,168,26},String(bpm,1)+" BPM",15,mint,true,Justification::centredRight);
     text({882,274,329,24},backing?tr("Next bar · MIDI and pads"):tr("Start on Record · MIDI and pads"),14,recording?amber:ink,true);
     const StringArray names{tr("Kick"),tr("Snare"),tr("Hi-Hat"),tr("Open Hat")};
     const int keys[]{36,38,42,46};
     for(int i=0;i<4;i++){
       auto& b=btn({882+83*i,301,78,38},names[i],[]{});
       b.onStateChange=[this,&b,n=keys[i],down=false]()mutable{
         if(down==b.isDown())return;
         down=b.isDown();
         if(p.roles.enabled&&!p.keyboard)p.hitRole(n,down?.85f:0.f);
         else p.hit(n,down?.85f:0.f);
       };
     }
     if(recording)btn({882,344,329,30},tr("Cancel Take"),[this]{p.cancelCapture();refresh();});
     else text({882,344,329,26},tr("Select Open in Grid after recording"),14,muted);
   }else{
     text({882,290,329,25},recording?tr("Recording starts on the downbeat"):tr("Route MIDI to the CCD v2 channel"),15,recording?amber:ink,true);
     text({882,319,329,25},recording?tr("Start playback in FL Studio"):tr("Arm Record, then press Play"),14,muted);
     text({882,344,329,25},tr("A new clip will appear after recording."),14,muted);
   }
   caption(882,411,312,tr("Export MIDI"));
   text({882,447,329,31},selected?active->name:p.previewing?tr("Stop preview"):tr("Select a project clip"),16,selected?mint:muted,true);
   text({882,492,329,22},tr("Output Note Map"),14,muted);
   combo({882,519,329,38},{"General MIDI",tr("Current Map"),tr("Custom")},clipExportMap,
      [this](int i){clipExportMap=i;}).setEnabled(selected);
   btn({882,575,329,43},tr("Save as .mid…"),[this]{saveClipToMidi();}).setEnabled(selected);
   auto& drag=make<Surface>({882,633,329,80});
   drag.draw=[selected](Graphics&g){
     metal(g,{0,0,329,80},face,4);
     label(g,{2,7,325,35},tr("⠿  Drag MIDI"),17,selected?mint:muted,true,Justification::centred);
     label(g,{2,40,325,25},tr("to Piano Roll or Playlist"),14,muted,false,Justification::centred);
   };
   drag.move=[this,&drag](const MouseEvent&e){
     if(!p.currentClip()||p.previewing||midiDragging||e.getDistanceFromDragStart()<4)return;
     auto file=File::getSpecialLocation(File::tempDirectory).getChildFile("CCD-v2-"+Uuid().toString()+".mid");
     auto result=p.exportClip(file,clipExportMap);
     if(result.failed()){p.status=result.getErrorMessage();return;}
     midiDragging=true;
     if(!DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,&drag,
       [safe=Component::SafePointer<Board>(this)]{if(safe)safe->midiDragging=false;})){
         midiDragging=false;p.status=tr("Drag failed. Use Save as .mid instead.");
     }
   };
   drag.setEnabled(selected);
 }
