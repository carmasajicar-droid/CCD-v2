 // Keep legacy default names in the project. Only translate their on-screen labels.
 String macroLabel(int i){
   auto& pr=p.presets();
   auto name=pr.macroNames[i].trim();
   if(name.isEmpty()||name==tr("Макро ")+String(i+1))return "Macro "+String(i+1);
   if(i==0&&pr.activeId=="ccd-drive"&&name==tr("Цвет"))return "Color";
   return name;
 }
// Included inside Board so the preset page shares its component lifetime and style.
 Rows presetRows;
 TextEditor presetSearch;
 Slider* morphSlider=nullptr;
 String filterType,filterFolder,filterTag,loadedDraft,saveName,saveType="snapshot",saveAuthor,saveTags,saveFolder,saveDescription,tagDraft;
 int ratingFilter=0,originFilter=0;
 bool favFilter=false,editingTags=false,singleCategory=false,editingMeta=false;
 const StringArray presetKinds{"machine","kit","sound","fx","mod","pattern","snapshot"};
 const StringArray presetLabels{tr("Device Profile"),tr("Kit"),tr("Sound"),tr("FX Chain"),tr("Modulation"),tr("Pattern"),tr("Snapshot")};
 String kindName(String t)const{return presetLabels[presetKinds.indexOf(t)];}
 void wirePresets(){
   presetSearch.setFont(font(16));presetSearch.setIndents(10,6);
   presetSearch.setTextToShowWhenEmpty(tr("Search name, tag, description or author"),muted);
   presetSearch.onTextChange=[this]{filterPresets();};
   presetRows.list.setRowHeight(51);
   presetRows.paint=[this](Graphics&g,int i,R r,bool selected){
     auto& items=p.presets().store.items;
     if(!isPositiveAndBelow(i,(int)items.size()))return;
     const auto& d=items[i];int w=r.getWidth();
     if(selected){g.fillAll(face);g.setColour(amber);g.fillRect(0,0,3,r.getHeight());}
     label(g,{11,2,w-104,24},d.displayName(),16,selected?amber:ink,true);
     String stars=d.favourite?tr("★  "):String();
     if(d.rating>0)stars+=String(d.rating)+" / 5";
     label(g,{w-94,1,80,24},stars,14,amber,true,Justification::centredRight);
     label(g,{11,25,121,22},kindName(d.type),13,d.factory?mint:muted,true);
     label(g,{134,25,w-144,22},d.tags.isEmpty()?d.folder:d.displayTags(),13,muted);
     g.setColour(edge.withAlpha(.5f));g.drawHorizontalLine(50,9.f,float(w-9));
   };
   presetRows.clicked=[this](int i){
     if(i!=p.presets().activeIndex()){loadedDraft.clear();p.presets().load(i);refresh();}
   };
   presetRows.loaded=[this](int i){loadedDraft.clear();p.presets().load(i);refresh();};
 }
 void filterPresets(){
   auto& pr=p.presets();auto& rows=presetRows.ids;rows.clear();
   auto q=presetSearch.getText().trim();
   for(int i=0;i<(int)pr.store.items.size();++i){
     auto& d=pr.store.items[i];
     if((favFilter&&!d.favourite)||d.rating<ratingFilter||(originFilter==1&&!d.factory)||(originFilter==2&&d.factory))continue;
     if(filterFolder.isNotEmpty()&&d.folder!=filterFolder&&!d.folder.startsWith(filterFolder+"/"))continue;
     if(filterType.isNotEmpty()&&filterType!=d.type)continue;
     if(filterTag.isNotEmpty()){auto names=StringArray::fromTokens(d.displayTags(),",","");names.trim();if(!names.contains(filterTag,true))continue;}
     auto words=d.displayName()+" "+d.displayDescription()+" "+d.displayTags()+" "+d.name+" "+d.author+" "+d.description+" "+d.tags+" "+d.folder+" "+kindName(d.type);
     if(q.isNotEmpty()&&!words.containsIgnoreCase(q))continue;
     rows.push_back(i);
   }
   presetRows.refresh(pr.activeIndex());presetRows.list.setVisible(tab==7&&!rows.empty());repaint(22,200,425,42);
 }
 void presetFiles(int action){
   auto& pr=p.presets();
   StringArray titles{tr("Import JSON or ZIP"),tr("Export Preset"),tr("Export Collection"),tr("User Preset Folder")};
   int i=pr.activeIndex();if(action==1&&i<0)return;
   File path=action==3?pr.store.root:File::getSpecialLocation(File::userDocumentsDirectory);
   if(action==1)path=path.getChildFile(File::createLegalFileName(pr.store.items[i].name)+".json");
   if(action==2)path=path.getChildFile("CCD-Presets.zip");
   StringArray mask{"*.json;*.zip","*.json","*.zip","*"};
   chooser=std::make_unique<FileChooser>(titles[action],path,mask[action]);
   int flags=action==3?(FileBrowserComponent::openMode|FileBrowserComponent::canSelectDirectories):
      action==0?(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles):
      (FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting);
   chooser->launchAsync(flags,[safe=Component::SafePointer<Board>(this),action,id=pr.activeId](const FileChooser& fc){
     auto f=fc.getResult();if(!safe||f==File())return;
     auto& bank=safe->p.presets();auto& store=bank.store;
     if(action==0)bank.result(store.importFile(f));
     if(action==1&&bank.activeId==id)bank.result(store.exportFile(bank.activeIndex(),f.withFileExtension("json")));
     if(action==2)bank.result(store.exportZip(f.withFileExtension("zip")));
     if(action==3)bank.result(store.setRoot(f));
     if(action==0||action==3)safe->clearFilters();
     safe->refresh();
   });
 }
 void clearFilters(){
   favFilter=false;ratingFilter=originFilter=0;
   filterTag.clear();filterType.clear();filterFolder.clear();presetSearch.setText({},false);
 }
 void confirmDelete(int i){
   auto& pr=p.presets();if(i<0||i>=(int)pr.store.items.size()||pr.store.items[i].factory)return;
   auto& d=pr.store.items[i];
   AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon,tr("Delete Preset"),
     tr("Move “")+d.name+tr("” to the Recycle Bin?"),tr("Remove"),tr("Cancel"),this,
     ModalCallbackFunction::create([safe=Component::SafePointer<Board>(this),id=d.id](int answer){
       if(!answer||!safe)return;
       auto& bank=safe->p.presets();int ix=bank.activeIndex();
       if(ix<0||bank.activeId!=id)return;
       auto result=bank.store.remove(ix);
       if(result.wasOk()){bank.activeId.clear();bank.activeName=tr("Без имени");bank.dirty=true;safe->loadedDraft.clear();}
       bank.result(result);safe->refresh();
     }));
 }
 void presetField(R bounds,String& value,String hint,bool multi=false){
   auto& t=make<TextEditor>(bounds);t.setFont(font(15));t.setIndents(9,6);
   if(multi){t.setMultiLine(true,true);t.setReturnKeyStartsNewLine(true);}
   t.setText(value,false);t.setTextToShowWhenEmpty(hint,faint);
   t.onTextChange=[this,&value,&t]{value=t.getText();if(!editingTags)editingMeta=true;repaint(480,84,376,45);};
 }
 void presetsPage(){
   auto& pr=p.presets();auto& store=pr.store;int ix=pr.activeIndex();
   auto* entry=isPositiveAndBelow(ix,(int)store.items.size())?&store.items[ix]:nullptr;
   bool writable=entry&&!entry->factory;
   if(loadedDraft.isEmpty()||loadedDraft!=pr.activeId+"!"){
     loadedDraft=pr.activeId+"!";editingMeta=false;
     saveName=entry?entry->displayName():String();saveAuthor=entry?entry->author:String();
     saveType=entry?entry->type:"snapshot";saveFolder=entry?entry->folder:String();
     saveDescription=entry?entry->displayDescription():String();saveTags=entry?entry->displayTags():String();
   }
   area({12,76,441,662});area({463,76,396,662});area({869,76,359,662});
   place(presetSearch,{25,89,325,35});
   btn({356,89,83,35},tr("Reset"),[this]{clearFilters();refresh();});
   auto types=presetLabels;types.insert(0,tr("All Types"));
   combo({25,132,180,31},types,presetKinds.indexOf(filterType)+1,[this](int v){filterType=v?presetKinds[v-1]:String();filterPresets();});
   combo({212,132,151,31},{tr("All Sources"),tr("Factory"),tr("User")},originFilter,[this](int v){originFilter=v;filterPresets();});
   btn({369,132,70,31},tr("★ Favs"),[this]{favFilter=!favFilter;refresh();},favFilter);
   StringArray folders,tags=store.vocabulary;
   for(auto& d:store.items){
     auto folder=d.folder;
     while(folder.isNotEmpty()){
       folders.addIfNotAlreadyThere(folder);
       if(!folder.containsChar('/'))break;
       folder=folder.upToLastOccurrenceOf("/",false,false);
     }
     for(auto tag:StringArray::fromTokens(d.displayTags(),",",""))if(tag.trim().isNotEmpty())tags.addIfNotAlreadyThere(tag.trim(),true);
   }
   folders.sortNatural();tags.sortNatural();folders.insert(0,tr("All Folders"));tags.insert(0,tr("All Tags"));
   auto folderLabels=folders;
   for(int i=1;i<folders.size();++i){
     auto parts=StringArray::fromTokens(folders[i],"/","");
     if(parts.size()>1)folderLabels.set(i,String::repeatedString("   ",parts.size()-1)+tr("└  ")+parts[parts.size()-1]);
   }
   combo({25,170,176,31},folderLabels,jmax(0,folders.indexOf(filterFolder)),[this,folders](int v){filterFolder=v?folders[v]:String();filterPresets();});
   combo({208,170,138,31},tags,jmax(0,tags.indexOf(filterTag)),[this,tags](int v){filterTag=v?tags[v]:String();filterPresets();});
   combo({353,170,86,31},{tr("Rating"),tr("★ 1+"),tr("★ 2+"),tr("★ 3+"),tr("★ 4+"),tr("★ 5")},ratingFilter,[this](int v){ratingFilter=v;filterPresets();});
   shapes.push_back([this](Graphics&g){
     label(g,{26,207,244,27},tr("PRESETS     ")+String((int)presetRows.ids.size())+" / "+String((int)p.presets().store.items.size()),13,muted,true);
     if(presetRows.ids.empty())label(g,{36,359,392,44},tr("No matching presets"),16,muted,true,Justification::centred);
   });
   text({252,207,185,27},tr("Click to load"),13,muted,false,Justification::centredRight);
   place(presetRows.list,{25,237,414,390});filterPresets();
   presetRows.list.setVisible(!presetRows.ids.empty());
   btn({25,637,133,35},tr("Import"),[this]{presetFiles(0);});
   btn({163,637,133,35},tr("Export JSON"),[this]{presetFiles(1);}).setEnabled(entry!=nullptr);
   btn({301,637,138,35},tr("Export ZIP"),[this]{presetFiles(2);});
   btn({25,679,203,41},tr("Preset Folder…"),[this]{presetFiles(3);});
   btn({233,679,206,41},tr("Manage Tags"),[this]{editingTags=!editingTags;tagDraft=p.presets().store.vocabulary.joinIntoString(", ");refresh();},editingTags);
   presetInspector(entry,writable,ix);
   presetControls();
 }
 void presetInspector(const PresetInfo* entry,bool writable,int ix){
   auto& pr=p.presets();
   if(editingTags){
     text({480,88,356,40},tr("Manage Tags"),22,ink,true);
     text({480,129,356,30},tr("Separate tags with commas or line breaks."),15,muted);
     presetField({480,170,362,396},tagDraft,tr("Tags"),true);
     btn({480,580,172,40},tr("Cancel"),[this]{editingTags=false;refresh();});
     btn({658,580,184,40},tr("Save"),[this]{
       auto list=StringArray::fromTokens(tagDraft,",\n\r","");list.trim();list.removeEmptyStrings();list.removeDuplicates(true);
       auto& bank=p.presets();auto r=bank.store.setVocabulary(list);bank.result(r);
       if(r.wasOk())editingTags=false;refresh();
     },true);return;
   }
   auto title=entry&&entry->factory?entry->displayName():pr.activeName;
   if(!entry&&pr.activeId.isEmpty()&&title==tr("Без имени"))title="Untitled";
   shapes.push_back([this,title](Graphics&g){
     auto& pr=p.presets();
     label(g,{480,86,362,33},title+((pr.dirty||editingMeta)?"  *":""),21,ink,true);
   });
   text({480,122,165,27},entry?(entry->factory?tr("FACTORY"):tr("USER")):tr("CURRENT SOUND"),13,entry&&entry->factory?mint:muted,true);
   if(entry){
     btn({675,119,50,31},tr("★"),[this,ix,rating=entry->rating,fav=entry->favourite]{
        auto& b=p.presets();b.result(b.store.rate(ix,rating,!fav));
     },entry->favourite);
     combo({731,119,111,31},{tr("Rate"),tr("★ 1 / 5"),tr("★ 2 / 5"),tr("★ 3 / 5"),tr("★ 4 / 5"),tr("★ 5 / 5")},entry->rating,[this,ix,fav=entry->favourite](int v){auto& b=p.presets();b.result(b.store.rate(ix,v,fav));});
   }
   caption(480,161,190,tr("Name"));
   presetField({480,187,362,34},saveName,tr("New Preset Name"));
   caption(480,228,175,tr("Type"));caption(667,228,171,tr("Folder"));
   combo({480,253,180,33},presetLabels,presetKinds.indexOf(saveType),[this](int v){saveType=presetKinds[v];editingMeta=true;refresh();});
   presetField({667,253,175,33},saveFolder,tr("User"));
   caption(480,292,130,tr("Author"));caption(621,292,210,tr("Comma-separated tags"));
   presetField({480,318,134,34},saveAuthor,tr("Author"));
   presetField({621,318,179,34},saveTags,tr("Warm, Punchy"));
   btn({804,318,38,34},"+",[this]{
     auto words=p.presets().store.vocabulary;PopupMenu choices;
     auto selected=StringArray::fromTokens(saveTags,",","");selected.trim();selected.removeEmptyStrings();
     for(int i=0;i<words.size();++i)choices.addItem(i+1,words[i],true,selected.contains(words[i],true));
     choices.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(R{804,318,38,34})),
       [safe=Component::SafePointer<Board>(this),words,selected](int choice)mutable{
         if(!safe||!choice)return;
         auto text=words[choice-1];if(selected.contains(text,true))selected.removeString(text,true);else selected.add(text);
         safe->saveTags=selected.joinIntoString(", ");safe->editingMeta=true;safe->refresh();
       });
   });
   caption(480,358,203,tr("Description"));
   presetField({480,384,362,69},saveDescription,tr("Sound character"),true);
   bool byCategory=(saveType=="sound"||saveType=="fx");
   if(byCategory){
     auto name=p.pads[note].name.isEmpty()?tr("Empty Pad"):category(p.pads[note].category);
     combo({480,464,362,34},{tr("Save All Categories"),tr("Pad Category Only ")+String(note)+"   /   "+name},singleCategory?1:0,[this](int i){singleCategory=i!=0;});
   }else text({480,464,362,34},kindName(saveType)+tr("    /    Save Current State"),14,muted);
   auto save=[this,byCategory](bool overwrite){
     if(saveName.trim().isEmpty()){p.status=tr("Enter a preset name");return;}
     if(byCategory&&singleCategory&&p.pads[note].name.isEmpty()){p.status=tr("Select a pad with a sound first");return;}
     p.presets().save(saveName.trim(),saveType,saveTags.trim(),saveAuthor.trim(),saveDescription.trim(),saveFolder.trim(),byCategory&&singleCategory?note:-1,overwrite);
     if(!p.presets().dirty&&p.presets().activeName==saveName.trim())loadedDraft.clear();
     refresh();
   };
   btn({480,514,175,41},tr("Save"),[save]{save(true);}).setEnabled(writable&&entry->type==saveType);
   btn({661,514,181,41},tr("Save As…"),[save]{save(false);},true);
   btn({480,563,175,35},tr("Rename"),[this,ix]{
     auto& b=p.presets();auto r=b.store.rename(ix,saveName.trim());if(r.wasOk()){b.activeName=saveName.trim();editingMeta=false;}b.result(r);
   }).setEnabled(writable);
   btn({661,563,181,35},tr("Duplicate"),[this,ix]{auto& b=p.presets();b.result(b.store.duplicate(ix));}).setEnabled(entry!=nullptr);
   btn({480,605,175,35},tr("Revert"),[this]{loadedDraft.clear();p.presets().revert();refresh();});
   btn({661,605,181,35},tr("Delete…"),[this,ix]{confirmDelete(ix);}).setEnabled(writable);
   caption(480,652,143,tr("Preset Amount"));
   auto& level=make<Slider>({611,646,231,38});
   level.setTitle(tr("Preset Amount"));level.setSliderStyle(Slider::LinearHorizontal);
   level.setRange(0,100,.1);level.setValue(pr.amount()*100.,dontSendNotification);
   level.setTextBoxStyle(Slider::TextBoxRight,false,69,28);level.setTextValueSuffix(" %");
   level.setDoubleClickReturnValue(true,100);
   level.setColour(Slider::thumbColourId,amber);level.setColour(Slider::trackColourId,amber.darker());
   level.onDragStart=[this]{p.presets().amountGesture(true);};
   level.onDragEnd=[this]{p.presets().amountGesture(false);};
   level.onValueChange=[this,&level]{p.presets().setAmount((float)(level.getValue()/100.));repaint();};
   text({480,691,362,26},pr.store.root.getFullPathName(),14,muted);
 }
 void presetControls(){
   auto& pr=p.presets();
   btn({885,90,111,38},tr("Original"),[this]{loadedDraft.clear();p.presets().init();refresh();});
   btn({1001,90,101,38},tr("Undo"),[this]{loadedDraft.clear();p.presets().undo();refresh();});
   btn({1107,90,105,38},tr("Redo"),[this]{loadedDraft.clear();p.presets().redo();refresh();});
   btn({885,136,327,38},pr.demo?tr("Stop Demo"):tr("Play Demo Groove"),[this]{p.presets().toggleDemo();refresh();},pr.demo);
   caption(886,188,180,tr("Apply"));caption(1084,188,130,tr("Lock"));
   StringArray labels{tr("Kit & Mixer"),tr("Sound"),tr("Effects"),tr("Modulation"),tr("Pattern")};
   for(int i=0;i<5;++i){
     int bit=1<<i,y=215+i*37;
     bool locked=(pr.locks&bit)!=0,active=(pr.scope&bit)!=0;
     btn({885,y,189,33},(active?tr("✓   "):String())+labels[i],[this,bit]{p.presets().scope^=bit;p.presets().sync();refresh();},active&&!locked).setEnabled(!locked);
     btn({1080,y,132,33},locked?tr("   Locked"):tr("   Unlocked"),[this,bit]{p.presets().locks^=bit;p.presets().sync();refresh();},locked);
     auto& icon=make<Surface>({1090,y+6,21,21});icon.setInterceptsMouseClicks(false,false);
     icon.draw=[locked](Graphics&g){
       g.setColour(locked?bg:muted);g.fillRoundedRectangle(3.f,9.f,13.f,10.f,2.f);
       Path arch;arch.startNewSubPath(6,10);arch.lineTo(6,6);arch.cubicTo(6,1,13,1,13,6);if(locked)arch.lineTo(13,10);
       g.strokePath(arch,PathStrokeType(1.7f));g.setColour(locked?amber:face);g.fillEllipse(8,12,3,3);
     };
   }
   auto bar=[this](R r,float value){
     auto& s=make<Slider>(r);s.setRange(0,100,1);s.setValue(value*100,dontSendNotification);
     s.setSliderStyle(Slider::LinearHorizontal);s.setTextBoxStyle(Slider::TextBoxRight,false,56,28);s.setTextValueSuffix(" %");
     s.setColour(Slider::thumbColourId,mint);s.setColour(Slider::trackColourId,mint.darker());
     return &s;
   };
   caption(885,412,310,tr("Randomization"));
   auto random=bar({880,441,198,35},pr.intensity);
   random->onValueChange=[this,random]{p.presets().intensity=(float)random->getValue()*.01f;};
   btn({1085,441,127,35},tr("Randomize"),[this]{p.presets().randomize();refresh();});
   caption(885,492,310,tr("A/B Morph"));
   for(int i=0;i<2;++i){
     auto side=i?"B":"A";int x=885+i*166;
     btn({x,520,161,35},tr("Store ")+side,[this,i]{p.presets().capture(i!=0);refresh();});
     btn({x,559,161,34},tr("Audition ")+side,[this,i]{p.presets().recall(i!=0);refresh();},i?pr.hasB:pr.hasA).setEnabled(i?pr.hasB:pr.hasA);
   }
   text({886,601,23,36},"A",16,ink,true);
   auto morph=bar({902,601,289,36},pr.mix);morphSlider=morph;
   morph->onValueChange=[this,morph]{p.presets().morph((float)morph->getValue()*.01f);repaint(480,84,376,45);};
   morph->setEnabled(pr.hasA&&pr.hasB&&pr.morphMacro<0);
   text({1200,601,21,36},"B",16,ink,true);
   StringArray names{tr("Manual")};for(int i=0;i<8;i++)names.add("M"+String(i+1)+"   "+macroLabel(i));
   caption(886,646,310,tr("Morph Control"));
   combo({885,677,327,36},names,pr.morphMacro+1,[this](int i){p.presets().morphMacro=i-1;p.presets().sync();refresh();});
 }
