// Board member controls for MIDI-file analysis. Pending sound choices are UI-local.
 bool clipScreen=false,extrasOpen=false,problemNotes=false;
 int clipPage=0,clipDevice=-1,clipDraftIndex=-1,clipInstrument=-1;
 std::map<int,int> clipDraft;
 TextEditor clipSearch;
 void wireClips(){
   clipScreen=p.clipActive;
   clipSearch.setFont(font(15));clipSearch.setIndents(8,5);
   clipSearch.setTextToShowWhenEmpty(tr("Поиск по названию звука"),muted);
   clipSearch.onTextChange=[this]{refresh();};
 }
 void enterClips(){
   clipScreen=true;extrasOpen=false;
   if(validDevice(p.loaded)&&p.browsing!=p.loaded)p.browse(p.loaded);
   refresh();
 }
 void clipChanged(){
   p.clipActive=p.currentClip()!=nullptr;
   p.updateClip();refresh();
 }
 void openMidiFile(){
   chooser=std::make_unique<FileChooser>(tr("Открыть файл MIDI"),File(),"*.mid;*.midi");
   chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
     [safe=Component::SafePointer<Board>(this)](const FileChooser& fc){
       auto file=fc.getResult();if(!safe||!file.existsAsFile())return;
       safe->p.importMidi(file);safe->clipDraft.clear();safe->clipPage=0;safe->problemNotes=false;
       safe->enterClips();
     });
 }
 bool clipUsesRoles()const{return p.roles.enabled&&!p.keyboard;}
 int clipRole(int n)const{return clipUsesRoles()?mappedRole(p.roles,n):n;}
 int clipPad(int n)const{return clipUsesRoles()?p.roleTable.notes[n].pad:n;}
 String clipWarning(int n)const{
   if(clipUsesRoles()){
     const auto& route=p.roleTable.notes[n];
     if(route.role<0)return tr("Выберите роль для ноты");
     if(route.pad<0)return tr("Нет звука для роли «")+roleName(route.role)+tr("»");
     return roleWarning(route);
   }
   return beatOccupied(n)?String():tr("Пустой пэд");
 }
 void clipLine(int n,int hits,int y,const String& query){
   const int r=clipRole(n),pad=clipPad(n);
   bool assigned=beatOccupied(pad);
   auto warning=clipWarning(n);
   text({27,y,46,34},String(n),16,assigned?ink:amber,true);
   text({78,y,144,34},n>=35&&n<=81?roleName(n):tr("Вне GM"),14,muted);
   text({225,y,52,34},String(hits),15,mint,true);
   if(clipUsesRoles()){
     StringArray opts{tr("Без роли")};std::vector<int> values{-1};
     for(int i=0;i<128;++i)if(auto name=roleName(i);name.isNotEmpty()){
       opts.add(name);values.push_back(i);
     }
     int sel=int(std::find(values.begin(),values.end(),r)-values.begin());
     combo({279,y,157,34},opts,sel,[this,n,values](int i){
       if(p.roles.map!=3){
         for(int k=0;k<128;++k)p.roles.custom[k]=mappedRole(p.roles,k);
         p.roles.map=3;
       }
       p.roles.custom[n]=values[i];clipDraft.clear();changeRoleSettings();clipChanged();
     }).setTitle(tr("Роль для ноты ")+String(n));
   }else text({279,y,155,34},p.keyboard?tr("Клавиши"):tr("Пэд ")+String(n),15,muted);
   int draft=clipDraft.count(r)?clipDraft.at(r):-1;
   auto current=assigned?p.pads[pad].name:tr("Не назначен");
   if(clipUsesRoles()&&r>=0&&p.usingAutoKit()&&p.browsing==p.loaded){
     auto ids=p.variantsFor(r);
     StringArray choices{current};std::vector<int> values{-1};
     int pos=0;
     for(int i:ids)if(validSound(i)){
       auto& name=p.sounds[i].name;
       if(i!=draft&&query.isNotEmpty()&&!name.containsIgnoreCase(query))continue;
       if(i==draft)pos=choices.size();
       choices.add((i==draft?tr("• "):String())+name);values.push_back(i);
     }
     combo({441,y,209,34},choices,pos,[this,r,values](int i){
       auto index=values[i];
       if(i==0)clipDraft.erase(r);
       else if(validSound(index)){clipDraft[r]=index;p.audition(index);}
       refresh();
     }).setEnabled(values.size()>1);
   }else text({448,y,199,34},current,14,ink,true);
   btn({655,y,66,34},tr("Слушать"),[this,n,r,draft]{
     if(validSound(draft)){p.audition(draft);return;}
     if(clipUsesRoles()){chosenRole=r;previewRole();}
     else{beatNote=n;auditionBeat(.85f);}
   }).setEnabled(assigned||validSound(draft));
   if(validSound(draft)){
     text({728,y,278,34},tr("Замена ещё не применена"),14,amber);
   }else if(clipUsesRoles()&&assigned&&p.roleTable.notes[n].used!=r){
     const auto& route=p.roleTable.notes[n];
     text({728,y-1,278,18},tr("Нет «")+roleName(r)+tr("»"),14,amber,true);
     text({728,y+17,278,18},substitutionText(route),14,amber);
   }else text({728,y,278,34},warning.isEmpty()?tr("—"):warning,14,warning.isEmpty()?faint:amber);
   if(r<0)return;
   btn({1010,y,35,34},"M",[this,r]{p.clipOptions.mute[r]=!p.clipOptions.mute[r];clipChanged();},p.clipOptions.mute[r]);
   btn({1048,y,35,34},"S",[this,r]{p.clipOptions.solo[r]=!p.clipOptions.solo[r];clipChanged();},p.clipOptions.solo[r]);
   auto& shift=make<Slider>({1090,y,124,34});
   shift.setSliderStyle(Slider::IncDecButtons);shift.setRange(-24,24,1);
   shift.setTextBoxStyle(Slider::TextBoxLeft,false,57,30);
   shift.setValue(p.clipOptions.transpose[r],dontSendNotification);
   shift.onValueChange=[this,r,&shift]{p.clipOptions.transpose[r]=roundToInt(shift.getValue());clipChanged();};
 }
 void clipTransport(const MidiClip& c){
   auto& opts=p.clipOptions;
   btn({25,617,103,37},p.clipPlay?tr("Стоп"):tr("Играть"),[this]{p.clipPlay=!p.clipPlay;clipChanged();},p.clipPlay);
   btn({133,617,109,37},tr("Синхр. FL"),[this]{p.clipFollow=!p.clipFollow;clipChanged();},p.clipFollow);
   combo({248,617,153,37},{tr("Темп хоста"),tr("Темп файла")},opts.fileTempo?1:0,[this](int i){p.clipOptions.fileTempo=i!=0;clipChanged();});
   btn({406,617,155,37},tr("С начала такта"),[this]{p.clipOptions.barSync=!p.clipOptions.barSync;clipChanged();},opts.barSync);
   const std::array<double,6> grid{0,1,.5,1./3,.25,.125};
   int quant=0;for(int i=1;i<6;++i)if(std::abs(opts.quantize-grid[i])<.0001)quant=i;
   combo({578,617,175,37},{tr("Сетка выкл."),"1/4","1/8","1/8 T","1/16","1/32"},quant,[this,grid](int i){
     p.clipOptions.quantize=grid[i];clipChanged();
   });
   text({769,617,116,37},tr("Разброс нот"),15,muted,true);
   auto& human=make<Slider>({862,617,346,37});
   human.setRange(0,100,1);human.setTextBoxStyle(Slider::TextBoxRight,false,62,32);
   human.setTextValueSuffix(" %");human.setValue(opts.humanize*1000,dontSendNotification);
   human.setColour(Slider::thumbColourId,mint);
   human.onValueChange=[this,&human]{p.clipOptions.humanize=human.getValue()*.001;p.updateClip();};
   double length=jmax(.001,c.endBeat);
   auto point=[this,length](int x,bool end){
     auto& s=make<Slider>({x,681,182,32});
     s.setSliderStyle(Slider::IncDecButtons);s.setTextBoxStyle(Slider::TextBoxLeft,false,103,30);
     s.setRange(0,length,0);s.setNumDecimalPlacesToDisplay(3);
     s.setValue(end?(p.clipOptions.end>0?p.clipOptions.end:length):p.clipOptions.start,dontSendNotification);
     s.onValueChange=[this,&s,end,length]{
       auto& o=p.clipOptions;double stop=o.end>0?o.end:length;
       if(end)o.end=jmin(length,jmax(o.start+.001,s.getValue()));
       else o.start=jlimit(0.,jmax(0.,stop-.001),s.getValue());
       clipChanged();
     };
   };
   text({25,679,129,36},tr("Цикл, четверти"),15,muted,true);
   point(156,false);text({349,679,25,36},tr("—"),16,muted);point(375,true);
   btn({578,679,175,36},tr("Весь клип"),[this]{p.clipOptions.start=p.clipOptions.end=0;clipChanged();});
   text({772,680,434,34},String(c.bpmAt(0),1)+" BPM    /    "+String(c.endBeat,2)+tr(" четв.    /    ")+String(c.secondsAt(c.endBeat),2)+tr(" с"),16,mint,true);
 }
#include "NoteEditor.h"
 void clipPanel(){
   clipScreen=true;
   btn({892,89,321,36},tr("Библиотека  /  Запись  /  Экспорт"),[this]{extrasOpen=true;refresh();});
   area({12,76,1216,123});
   btn({25,89,101,36},tr("‹   Шаги"),[this]{
     clipScreen=false;p.clipActive=false;p.clipPlay=false;p.updateClip();refresh();
   });
   btn({132,89,148,36},tr("Открыть MIDI…"),[this]{openMidiFile();},true);
   auto* c=p.currentClip();
   if(!c){
     area({12,209,1216,530});
     text({35,146,1015,30},tr("Перетащите MIDI-файл в окно или откройте библиотеку"),16,muted);
     text({40,295,1160,54},tr("Перетащите MIDI-файл сюда"),26,ink,true,Justification::centred);
     text({40,359,1160,32},tr("Поддерживаются .mid и .midi. После импорта проверьте роли и звуки."),17,muted,false,Justification::centred);
     btn({516,422,208,42},tr("Выбрать файл"),[this]{openMidiFile();},true);
     return;
   }
   if(clipDraftIndex!=p.clipIndex||clipDevice!=p.loaded){
     clipDraftIndex=p.clipIndex;clipDevice=p.loaded;clipPage=0;clipDraft.clear();clipInstrument=-1;
     editIndex=-1;editRow=0;editStart=0;editSpan=4.;
   }
   text({297,90,379,33},c->name,19,ink,true);
   btn({682,89,201,36},noteEditor?tr("‹   Анализ нот"):tr("Редактор нот"),[this]{
     noteEditor=!noteEditor;
     if(noteEditor&&editIndex<0)if(auto* active=p.currentClip()){
       for(int i=0;i<(int)active->hits.size();++i)if(active->accepts(active->hits[i])){focusHit(i);break;}
     }
     refresh();
   },noteEditor);
   StringArray tracks{tr("Все дорожки")};
   for(int i=0;i<(int)c->tracks.size();++i)tracks.add(String(i+1)+"   "+c->tracks[i]);
   combo({25,145,250,35},tracks,c->track+1,[this](int i){
     if(auto* c=p.currentClip()){c->track=i-1;clipPage=0;clipDraft.clear();clipChanged();}
   });
   StringArray channels{tr("Все каналы")};for(int i=1;i<=16;++i)channels.add(tr("Канал ")+String(i));
   combo({280,145,141,35},channels,c->channel,[this](int i){
     if(auto* c=p.currentClip()){c->channel=i;clipPage=0;clipDraft.clear();clipChanged();}
   });
   combo({426,145,178,35},{tr("Прямой"),"General MIDI","General MIDI 2",tr("Сетка C1"),tr("Своя карта")},p.roles.enabled?p.roles.map+1:0,[this](int i){
     p.roles.enabled=i!=0;if(i)p.roles.map=i-1;clipDraft.clear();changeRoleSettings();clipChanged();
   }).setEnabled(!p.keyboard);
   if(c->pitched||p.keyboard){
     text({616,145,203,35},p.keyboard?tr("Игра на клавишах"):tr("Похоже на мелодию"),15,amber,true);
     StringArray labels;std::vector<int> keys;
     for(int i=0;i<int(p.sounds.size());++i){
       auto& s=p.sounds[i];
       if(clipInstrument<0&&StringArray{"Bass","Lead","Pad","Synth","Pitched"}.contains(s.category))clipInstrument=i;
       labels.add(s.name);keys.push_back(i);
     }
     if(!validSound(clipInstrument))clipInstrument=0;
     combo({817,145,245,35},labels,clipInstrument,[this](int i){clipInstrument=i;p.audition(i);});
     btn({1067,145,149,35},p.keyboard?tr("К ударным"):tr("На клавиши"),[this]{
       p.setKeyboard(!p.keyboard,clipInstrument);clipDraft.clear();clipChanged();
     }).setEnabled(validSound(clipInstrument));
   }else if(p.browsing!=p.loaded){
     btn({618,145,366,35},tr("Показать звуки текущего набора"),[this]{enterClips();});
   }else{
     text({622,145,590,35},clipUsesRoles()?tr("При смене роли включится «Своя карта»."):tr("Прямой режим. Номер ноты совпадает с номером пэда."),15,muted);
   }
   area({12,210,1216,384});area({12,605,1216,134});
   if(noteEditor){clipRoll(*c);clipTransport(*c);return;}
   std::array<int,128> count{};
   for(const auto& hit:c->hits)if(c->accepts(hit)&&isPositiveAndBelow(hit.note,128))++count[hit.note];
   std::vector<int> notes;int missing=0,used=0;
   for(int i=0;i<128;++i)if(count[i]){
     bool empty=clipPad(i)<0||!beatOccupied(clipPad(i));missing+=empty;++used;
     if(!problemNotes||empty)notes.push_back(i);
   }
   text({25,220,118,33},tr("Ноты   ")+String(used),16,ink,true);
   btn({146,220,173,33},(problemNotes?tr("Все ноты   "):tr("Без звука   "))+String(problemNotes?used:missing),[this]{problemNotes=!problemNotes;clipPage=0;refresh();},problemNotes);
   place(clipSearch,{331,220,319,33});clipSearch.setEnabled(clipUsesRoles()&&p.usingAutoKit()&&p.browsing==p.loaded);
   btn({664,220,203,33},tr("Оставить мой набор"),[this]{clipDraft.clear();refresh();}).setEnabled(!clipDraft.empty());
   btn({874,220,340,33},clipDraft.empty()?tr("Применить к набору"):tr("Применить к набору   /   ")+String(int(clipDraft.size())),[this]{
     for(auto [r,i]:clipDraft)if(validSound(i))p.selectVariant(r,i);
     clipDraft.clear();clipChanged();
   },!clipDraft.empty()).setEnabled(!clipDraft.empty()&&p.usingAutoKit()&&p.browsing==p.loaded);
   caption(27,260,48,tr("Нота"));caption(78,260,145,tr("Название GM"));caption(225,260,54,tr("Ударов"));
   caption(280,260,157,tr("Роль"));caption(444,260,181,tr("Звук"));caption(730,260,267,tr("Предупреждение"));
   caption(1011,260,76,"M    /    S");caption(1093,260,119,tr("Полутоны"));
   int pages=jmax(1,(int(notes.size())+5)/6);clipPage=jlimit(0,pages-1,clipPage);
   auto query=clipSearch.getText().trim();
   for(int i=0;i<6&&6*clipPage+i<int(notes.size());++i){
     int n=notes[6*clipPage+i];clipLine(n,count[n],289+i*42,query);
   }
   if(notes.empty())text({39,350,1126,94},used==0?tr("Здесь нет нот. Выберите другую дорожку или канал."):tr("Для всех нот есть звук. Нажмите «Все ноты», чтобы вернуться."),19,muted,true,Justification::centred);
   btn({25,548,70,34},tr("‹"),[this]{--clipPage;refresh();}).setEnabled(clipPage>0);
   text({96,548,112,34},String(clipPage+1)+" / "+String(pages),15,ink,true,Justification::centred);
   btn({209,548,70,34},tr("›"),[this]{++clipPage;refresh();}).setEnabled(clipPage+1<pages);
   text({301,548,910,34},tr("M — выключить    /    S — соло    /    • — звук выбран для замены"),14,muted);
   clipTransport(*c);
 }
