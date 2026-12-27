// The audio engine owns a compiled pattern. Edits replace the JSON snapshot
// so undo points never share mutable arrays with a live editing gesture.
 int beatPage=0,beatNote=36,beatColumn=0,midiBars=4,beatCursor=-1;
 String beatFilter;
 std::vector<int> beatNotes;
 Surface* beatGrid=nullptr;
 std::array<Slider*,3> stepKnobs{};
 bool midiDragging=false;
 int dragStart=0,beatAudition=-1;
 uint32 auditionEnd=0;
 static var beatObject(){return var(new DynamicObject);}
 static void beatSet(var& v,const char* key,var value){v.getDynamicObject()->setProperty(key,value);}
 bool beatOccupied(int n)const{return isPositiveAndBelow(n,128)&&p.pads[n].name.isNotEmpty();}
 int beatTarget(const var& lane)const{
   int n=(int)lane.getProperty("note",-1);
   if(beatOccupied(n))return n;
   auto key=lane["category"].toString();
   if(key.isEmpty())return -1;
   for(int first:{36,38,42,46})if(beatOccupied(first)&&p.pads[first].category.equalsIgnoreCase(key))return first;
   for(int i=0;i<128;++i)if(beatOccupied(i)&&p.pads[i].category.equalsIgnoreCase(key))return i;
   return -1;
 }
 int findLane(const var& pattern,int note)const{
   if(auto* rows=pattern["lanes"].getArray()){
     for(int j=0;j<rows->size();++j)if((int)rows->getReference(j).getProperty("note",-1)==note)return j;
     for(int j=0;j<rows->size();++j)if(beatTarget(rows->getReference(j))==note)return j;
   }
   return -1;
 }
 var currentLane(int note)const{
   auto pat=p.presets().pattern;
   auto j=findLane(pat,note);
   if(j<0)return {};
   return pat["lanes"][j];
 }
 void patternField(const char* key,var value){
   auto& pr=p.presets();auto pattern=pr.pattern.clone();if(!pattern.isObject())pattern=beatObject();
   beatSet(pattern,key,value);pr.pattern=pattern;pr.patternChanged();
 }
 static float stepValue(const var& lane,const char* key,int col,float def){
   if(auto* values=lane[key].getArray())if(isPositiveAndBelow(col,values->size()))return (float)values->getReference(col);
   return def;
 }
 void writeStep(const char* key,var value){
   if(!beatOccupied(beatNote))return;
   auto& pr=p.presets();auto pat=pr.pattern.clone();if(!pat.isObject())pat=beatObject();
   var rows=pat["lanes"];if(!rows.isArray())rows=var(Array<var>{});
   auto index=findLane(pat,beatNote);
   auto lane=index>=0?rows[index]:beatObject();if(!lane.isObject())lane=beatObject();
   beatSet(lane,"category",p.pads[beatNote].category);beatSet(lane,"note",beatNote);
   if(!lane["velocity"].isArray())beatSet(lane,"velocity",var(Array<var>{}));
   if(String(key)=="mute")beatSet(lane,key,value);
   else if(String(key)=="clear"){
     beatSet(lane,"velocity",var(Array<var>{}));beatSet(lane,"probability",var(Array<var>{}));beatSet(lane,"ratchet",var(Array<var>{}));
   }else{
     Array<var> values;
     for(int i=0;i<16;++i){
       auto old=stepValue(lane,key,i,String(key)=="velocity"?0.f:1.f);
       values.add(i==beatColumn?value:(String(key)=="probability"?var(old):var(roundToInt(old))));
     }
     beatSet(lane,key,values);
   }
   if(index>=0)rows.getArray()->set(index,lane);else rows.append(lane);
   beatSet(pat,"lanes",rows);pr.pattern=pat;pr.patternChanged();
   showStep();
 }
 void showStep(){
   if(beatGrid)beatGrid->repaint();
   auto lane=currentLane(beatNote);
   double values[]={stepValue(lane,"velocity",beatColumn,0),100*stepValue(lane,"probability",beatColumn,1),stepValue(lane,"ratchet",beatColumn,1)};
   for(int i=0;i<3;i++)if(auto* s=stepKnobs[i])s->setValue(values[i],dontSendNotification);
   repaint(20,568,1200,164);
 }
 void auditionBeat(float velocity){
   if(beatAudition>=0)p.hit(beatAudition,0);
   beatAudition=beatNote;p.hit(beatNote,velocity);auditionEnd=Time::getMillisecondCounter()+120;
 }
 void paintBeats(Graphics& g){
   const bool imported=gridMidi();
   if(imported&&gridSerial!=p.clipRevision)return;
   int cursor=gridCursor();
   if(imported)cursor=cursor>=0&&cursor/16==gridBlock?cursor%16:-1;
   label(g,{8,0,193,35},tr("ПЭД     /     MIDI"),13,muted,true);
   for(int k=0;k<16;k++){
     int x=218+60*k;if(cursor==k)box(g,{x,1,57,351},amber.withAlpha(.11f),3);
     label(g,{x,0,56,35},String((imported?16*gridBlock:0)+k+1),15,cursor==k?amber:(k%4==0?ink:muted),true,Justification::centred);
   }
   if(beatNotes.empty())label(g,{0,111,1188,85},tr("Загрузи набор, чтобы добавить ритм"),19,muted,true,Justification::centred);
   for(int row=0;row<8;row++){
     int ix=beatPage*8+row;if(ix>=(int)beatNotes.size())break;
     int n=beatNotes[ix],y=35+40*row;int pad=gridPad(n);int role=imported?clipRole(n):n;
     auto& sample=p.pads[beatOccupied(pad)?pad:n];
     auto lane=imported?var():currentLane(n);bool mute=imported?(role>=0&&p.clipOptions.mute[role]):(bool)lane["mute"];
     auto tint=hue(sample.category);
     box(g,{2,y+2,170,34},beatNote==n?face:bg,3);
     box(g,{2,y+4,3,30},tint,1);
     label(g,{11,y+2,30,34},String(n),14,muted,true);
     label(g,{43,y+2,125,34},beatOccupied(pad)?sample.name:tr("Без звука"),15,n==beatNote?amber:ink,true);
     box(g,{177,y+2,32,34},mute?amber:face,3);
     label(g,{177,y+2,32,34},"M",14,mute?bg:muted,true,Justification::centred);
     for(int k=0;k<16;k++){
       int x=218+60*k;
       int v=roundToInt(stepValue(lane,"velocity",k,0)),rat=roundToInt(stepValue(lane,"ratchet",k,1));
       float chance=stepValue(lane,"probability",k,1);
       const auto& ids=cellHits[n*16+k];
       if(imported&&!ids.empty()){
         int i=(n==beatNote&&k==beatColumn&&gridEvent>=0)?gridEvent:ids.front();
         v=p.currentClip()->hits[i].velocity;rat=int(ids.size());
       }
       R cell{x,y+2,56,34};
       auto colour=v>0?tint.withMultipliedBrightness(.37f+.62f*v/127.f):((k/4)%2?face:edge);
       auto fill=mute?colour.darker(.5f):colour;
       box(g,cell,fill,4);
       if(v>0){
         auto textColour=fill.getPerceivedBrightness()<.52f?ink:bg;
         label(g,rat>1?cell.withTrimmedLeft(6):cell,String(v),14,textColour,true,rat>1?Justification::centredLeft:Justification::centred);
         if(rat>1)label(g,cell.withTrimmedRight(5),tr("×")+String(rat),12,textColour,true,Justification::centredRight);
         if(chance<.999f){box(g,{x+4,y+29,48,3},bg.withAlpha(.5f),1);box(g,{x+4,y+29,roundToInt(48*jlimit(0.f,1.f,chance)),3},ink,1);}
       }
       if(imported&&v>0){
         for(int j=0;j<jmin(16,int(ids.size()));++j){
           auto& hit=p.currentClip()->hits[ids[j]];
           int dx=jlimit(0,51,int((hit.beat*4.-gridBlock*16-k)*52));
           box(g,{x+2+dx,y+29,jlimit(2,52-dx,roundToInt(jmin(1.,hit.length*4.)*52)),3},ink.withAlpha(.82f),1);
         }
       }
       if((n==beatNote&&k==beatColumn)||k==cursor){
         g.setColour(n==beatNote&&k==beatColumn?ink:amber);g.drawRoundedRectangle(cell.toFloat().reduced(1),4,2);
       }
     }
   }
 }
 void beatClick(const MouseEvent& e){
    int row=(e.y-35)/40,ix=beatPage*8+row;
    if(e.y<35||!isPositiveAndBelow(row,8)||ix>=(int)beatNotes.size())return;
    beatNote=beatNotes[ix];auto lane=currentLane(beatNote);dragStart=-1;
    if(e.x<174){auditionBeat(.85f);showStep();return;}
    if(e.x<212){writeStep("mute",!(bool)lane["mute"]);return;}
    if(e.x<218)return;
    beatColumn=jlimit(0,15,(e.x-218)/60);
    int v=roundToInt(stepValue(lane,"velocity",beatColumn,0));
    if(e.mods.isRightButtonDown()||e.mods.isShiftDown()){showStep();return;}
    dragStart=v>0?v:100;
    writeStep("velocity",v>0?0:100);
    if(!v&&!p.presets().demo)auditionBeat(100.f/127);
 }
 void beatExport(){
   auto f=File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("CCD v2.mid");
   chooser=std::make_unique<FileChooser>(tr("Экспорт MIDI"),f,"*.mid");
   chooser->launchAsync(FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting,
     [safe=Component::SafePointer<Board>(this)](const FileChooser& fc){
       auto dest=fc.getResult();if(!safe||dest==File())return;
       auto& pr=safe->p.presets();pr.result(pr.exportMidi(dest.withFileExtension("mid"),safe->midiBars));
     });
 }
 void beatsPage(){
   auto& pr=p.presets();
   area({12,76,1216,77});area({12,162,1216,401});area({12,572,1216,166});
   bool imported=gridMidi();
   if(imported){prepareGrid(*p.currentClip());gridTools(*p.currentClip());}else{
   btn({25,94,105,42},pr.demo?tr("Стоп"):tr("Играть"),[this]{p.presets().toggleDemo();refresh();},pr.demo);
   btn({137,94,96,42},tr("Синхр. FL"),[this]{auto& m=p.presets();m.setFollow(!m.followHost);refresh();},pr.followHost);
   auto& bpm=make<Slider>({242,99,81,33});
   bpm.setSliderStyle(Slider::IncDecButtons);bpm.setRange(40,220,1);bpm.setTextBoxStyle(Slider::TextBoxLeft,false,42,30);
   bpm.setValue((double)pr.pattern.getProperty("bpm",108),dontSendNotification);bpm.setEnabled(!pr.followHost);
   bpm.onValueChange=[this,&bpm]{patternField("bpm",roundToInt(bpm.getValue()));};
   text({331,95,52,40},"BPM",14,muted,true);
   const StringArray ids{"straight","shuffle","funk","laidback"};
   combo({386,96,130,38},{tr("Ровно"),tr("Шаффл"),tr("Фанк"),tr("Оттяжка")},jmax(0,ids.indexOf(pr.pattern["groove"].toString())),[this,ids](int i){patternField("groove",ids[i]);});
   text({537,96,54,38},tr("Свинг"),14,muted,true);
   auto& swing=make<Slider>({590,96,163,38});swing.setRange(0,75,1);swing.setTextBoxStyle(Slider::TextBoxRight,false,50,27);
   swing.setTextValueSuffix(" %");swing.setValue(100.*(double)pr.pattern["swing"],dontSendNotification);
   swing.setColour(Slider::thumbColourId,mint);swing.setColour(Slider::trackColourId,mint.darker());
   swing.onValueChange=[this,&swing]{patternField("swing",swing.getValue()*.01);};
   int index=midiBars==1?0:midiBars==2?1:midiBars==4?2:midiBars==8?3:4;
   combo({774,96,119,38},{tr("1 такт"),tr("2 такта"),tr("4 такта"),tr("8 тактов"),tr("16 тактов")},index,[this](int i){midiBars=1<<i;});
   auto& drag=make<Surface>({902,96,183,38});
   drag.draw=[](Graphics&g){metal(g,{0,0,183,38},face,4);label(g,{1,0,181,38},tr("⠿  Перетащить MIDI"),15,mint,true,Justification::centred);};
   drag.move=[this,&drag](const MouseEvent&e){
     if(midiDragging||e.getDistanceFromDragStart()<4)return;
     auto dest=File::getSpecialLocation(File::tempDirectory).getChildFile("CCD-v2-"+Uuid().toString()+".mid");
     auto result=p.presets().exportMidi(dest,midiBars);
     if(result.failed()){p.status=result.getErrorMessage();return;}
     midiDragging=true;
     if(!DragAndDropContainer::performExternalDragDropOfFiles({dest.getFullPathName()},false,&drag,
         [safe=Component::SafePointer<Board>(this)]{if(safe)safe->midiDragging=false;})){
       midiDragging=false;p.status=tr("Не удалось начать перенос MIDI. Используй экспорт.");
     }
   };
   btn({1092,96,123,38},tr("Экспорт MIDI"),[this]{beatExport();});
   StringArray keys;beatNotes.clear();
   for(int i=0;i<128;++i)if(beatOccupied(i))keys.addIfNotAlreadyThere(p.pads[i].category);
   if(!keys.contains(beatFilter))beatFilter.clear();
   for(int i=0;i<128;++i)if(beatOccupied(i)&&(beatFilter.isEmpty()||beatFilter==p.pads[i].category))beatNotes.push_back(i);
   }
   int pages=jmax(1,((int)beatNotes.size()+7)/8);beatPage=jlimit(0,pages-1,beatPage);
   if(!beatNotes.empty()){
     auto begin=beatNotes.begin()+beatPage*8;
     auto end=beatNotes.begin()+jmin((int)beatNotes.size(),beatPage*8+8);
     if(std::find(begin,end,beatNote)==end)beatNote=*begin;
   }
   if(!imported){
   StringArray keys,cats{tr("Все категории")};
   for(int i=0;i<128;++i)if(beatOccupied(i))keys.addIfNotAlreadyThere(p.pads[i].category);
   for(auto& k:keys)cats.add(category(k));
   combo({25,171,210,29},cats,keys.indexOf(beatFilter)+1,[this,keys](int i){beatFilter=i?keys[i-1]:String();beatPage=0;refresh();});
   text({254,170,130,31},tr("Дорожки   /   ")+String((int)beatNotes.size()),14,muted,true);
   btn({388,171,147,29},tr("Открыть MIDI…"),[this]{openMidiFile();},true);
   btn({542,171,176,29},tr("Библиотека / Запись"),[this]{clipScreen=extrasOpen=true;refresh();});
   if(p.clips.empty())text({730,170,239,31},tr("Перетащите MIDI в сетку"),14,mint);
   else gridSources({726,171,236,29});
   }
   btn({975,171,61,29},tr("‹"),[this]{--beatPage;refresh();}).setEnabled(beatPage>0);
   text({1038,170,109,31},String(beatPage+1)+"  /  "+String(pages),15,ink,true,Justification::centred);
   btn({1153,171,61,29},tr("›"),[this]{++beatPage;refresh();}).setEnabled(beatPage+1<pages);
   beatGrid=&make<Surface>({24,203,1194,357});
   beatGrid->draw=[this](Graphics&g){paintBeats(g);};
   if(imported){
     beatGrid->setTitle(tr("Шаги MIDI"));
     beatGrid->down=[this](const MouseEvent&e){gridDown(e);};
     beatGrid->up=[this](const MouseEvent&e){gridUp(e);};
     gridInspector(*p.currentClip());
   }else{
   beatGrid->down=[this](const MouseEvent&e){beatClick(e);};
   beatGrid->move=[this](const MouseEvent&e){
      if(dragStart<=0||std::abs(e.getDistanceFromDragStartY())<3)return;
      writeStep("velocity",jlimit(1,127,dragStart-e.getDistanceFromDragStartY()));
   };
   shapes.push_back([this](Graphics&g){
     if(beatNotes.empty())return;
     label(g,{32,597,320,27},tr("ШАГ  ")+String(beatColumn+1)+tr("    /    НОТА  ")+String(beatNote),14,muted,true);
     label(g,{32,623,328,44},p.pads[beatNote].name,22,hue(p.pads[beatNote].category),true);
     label(g,{32,667,320,30},p.pads[beatNote].folder,15,muted);
   });
   StringArray stepLabels{tr("Сила удара"),tr("Вероятность"),tr("Повторы")};
   for(int k=0;k<3;++k){
     int x=375+170*k;
     text({x,583,145,24},stepLabels[k],15,muted,true,Justification::centred);
     auto& s=make<Slider>({x,607,145,119});stepKnobs[k]=&s;
     s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(Slider::TextBoxBelow,false,78,22);
     s.setRange(k==2?1:0,k==0?127:k==1?100:8,1);s.setEnabled(!beatNotes.empty());
     if(k==1)s.setTextValueSuffix(" %");
     s.onValueChange=[this,&s,k]{double v=s.getValue();if(k==1)writeStep("probability",v*.01);else writeStep(k==0?"velocity":"ratchet",roundToInt(v));};
   }
   showStep();
   btn({912,591,143,36},tr("Отменить"),[this]{p.presets().undo();refresh();});
   btn({1060,591,143,36},tr("Повторить"),[this]{p.presets().redo();refresh();});
   btn({912,634,291,36},tr("Очистить дорожку"),[this]{writeStep("clear",0);}).setEnabled(!beatNotes.empty());
   }
   btn({912,677,291,39},tr("Сохранить рисунок…"),[this]{
     if(loadedDraft!=p.presets().activeId+"!"){
       loadedDraft=p.presets().activeId+"!";saveName.clear();saveTags.clear();saveDescription.clear();saveFolder.clear();saveAuthor.clear();
     }
     editingTags=false;saveType="pattern";singleCategory=false;change(7);
   });
 }
