// Board member controls for the active machine's variant browser.
 Rows candidates;
 bool showVariants=false;
 int rolePage=0,candidate=-1,variantLength=0,variantTone=0,variantLevel=0;
 int candidateDevice=-1,candidateRole=-1,applied=-1;

 bool variantView()const{
   return tab==0&&showVariants&&p.roles.enabled&&p.autoKit&&!p.keyboard&&validDevice(p.loaded)&&p.browsing==p.loaded;
 }
 std::vector<int> orderedRoles()const{
   std::vector<int> all;
   auto add=[&](int role){
     if(role>=0&&!roleName(role).isEmpty()&&std::find(all.begin(),all.end(),role)==all.end())all.push_back(role);
   };
   for(int n=0;n<128;++n)add(mappedRole(p.roles,n));
   for(int r=0;r<128;++r)add(r);
   return all;
 }
 void variantsOpen(){
   if(!validDevice(p.loaded))return;
   if(p.browsing!=p.loaded)p.browse(p.loaded);
   showVariants=true;candidateDevice=-1;
   auto all=orderedRoles();
   rolePage=int(std::find(all.begin(),all.end(),chosenRole)-all.begin())/10;
   refresh();
 }
 void resetFilters(){variantLength=variantTone=variantLevel=0;}
 void variantRole(int id){
   chosenRole=id;candidate=-1;resetFilters();refresh();
 }
 void applyVariant(int index,bool pin=false){
   if(!variantView()||!validSound(index))return;
   if(index!=p.currentVariant(chosenRole)||p.roleTable.roles[chosenRole].used!=chosenRole)p.selectVariant(chosenRole,index);
   if(pin&&p.currentVariant(chosenRole)==index)p.pinVariant(chosenRole);
   candidate=index;refresh();
 }
 void hearVariant(int n){
   if(!variantView()||!validSound(n))return;
   candidate=n;p.audition(n);
   candidates.refresh(n);
   auto& ids=candidates.ids;
   auto it=std::find(ids.begin(),ids.end(),n);
   if(it!=ids.end())candidates.list.scrollToEnsureRowIsOnscreen(int(it-ids.begin()));
   refresh();
 }
 void navigateVariant(int direction){
   auto& ids=candidates.ids;
   auto count=int(ids.size());if(!count)return;
   int pos=int(std::find(ids.begin(),ids.end(),candidate)-ids.begin());
   if(!direction){
     auto next=Random::getSystemRandom().nextInt(count);
     if(next==pos&&count>1)next=(pos+1)%count;
     pos=next;
   }else if(pos==count)pos=direction>0?0:count-1;
   else pos=(pos+direction+count)%count;
   hearVariant(ids[pos]);
 }
 void wireVariants(){
   candidates.list.setRowHeight(46);
   candidates.list.setTitle(tr("Варианты роли по сходству"));
   candidates.clicked=[this](int i){hearVariant(i);};
   candidates.loaded=[this](int i){applyVariant(i);};
   candidates.drag=[this]{return var("ccd:sound:"+String(candidate));};
   candidates.paint=[this](Graphics&g,int i,R r,bool selected){
     if(!validSound(i))return;
     const auto& s=p.sounds[i];
     if(selected){g.fillAll(face);g.setColour(amber);g.fillRect(0,0,3,r.getHeight());}
     if(i==applied)label(g,{r.getWidth()-99,1,87,43},tr("В наборе"),14,mint,true,Justification::centredRight);
     label(g,{12,1,r.getWidth()-111,23},s.name,16,selected?amber:ink,true);
     String meta=String(s.seconds,2)+tr(" с     /     ")+String(roundToInt(s.centroid))+tr(" Гц     /     ")+String(s.loudness,1)+" LU";
     if(s.variant.isNotEmpty())meta+="     /     "+s.variant;
     label(g,{12,23,r.getWidth()-111,20},meta,13,muted);
     g.setColour(edge);g.drawHorizontalLine(45,5.f,r.getWidth()-5.f);
   };
 }
 void variantRoster(){
   auto ids=orderedRoles();
   int pages=jmax(1,(int(ids.size())+9)/10);
   rolePage=jlimit(0,pages-1,rolePage);
   btn({24,89,266,35},tr("‹   Назад к набору"),[this]{
     showVariants=false;showRoles=true;roleScroll=true;refresh();
   });
   caption(26,133,266,tr("Роли   /   перетащите звук"));
   for(int i=0;i<10&&rolePage*10+i<int(ids.size());++i){
     int id=ids[rolePage*10+i];
     auto& tile=make<Surface>({24,161+52*i,266,48});
     tile.setTitle(roleName(id));
     tile.draw=[this,id,&tile](Graphics&g){
       auto& route=p.roleTable.roles[id];
       bool active=chosenRole==id,over=tile.hovered.x>=0;
       box(g,tile.getLocalBounds(),over?amber.darker(.5f):active?face:bg,4);
       if(active||over){g.setColour(amber);g.fillRect(0,4,3,40);}
       label(g,{12,1,238,23},roleName(id),15,active?amber:ink,true);
       auto name=route.pad<0?tr("Нет звука"):p.pads[route.pad].name;
       if(route.pad>=0&&route.used!=id)name=roleName(route.used)+tr("  →  ")+name;
       label(g,{12,23,243,21},name,13,route.used!=id?amber:muted);
     };
     tile.down=[this,id](const MouseEvent&){variantRole(id);};
     tile.drop=[this,id](String s,Point<int>){
       if(!s.startsWith("ccd:sound:"))return;
       int index=s.fromLastOccurrenceOf(":",false,false).getIntValue();
       if(validSound(index)){variantRole(id);applyVariant(index);}
     };
   }
   btn({24,691,68,35},tr("‹"),[this]{--rolePage;refresh();}).setEnabled(rolePage>0);
   text({95,691,124,35},String(rolePage+1)+"  /  "+String(pages),15,muted,true,Justification::centred);
   btn({222,691,68,35},tr("›"),[this]{++rolePage;refresh();}).setEnabled(rolePage+1<pages);
 }
 void poolPanel(){
   caption(926,85,290,tr("Все звуки   /   ")+String(int(p.sounds.size())));
   place(soundQuery,{926,116,290,34});
   soundQuery.setTextToShowWhenEmpty(tr("Поиск по названию или группе"),muted);
   StringArray opts{tr("Все категории")};
   for(auto& k:categories)opts.add(category(k));
   combo({926,157,153,31},opts,categories.indexOf(cat)+1,[this](int i){cat=i?categories[i-1]:String();filterSounds();});
   combo({1085,157,131,31},{tr("По группе"),tr("По длине"),tr("По пику"),tr("По громкости")},sortBy.getIntValue(),[this](int i){sortBy=String(i);filterSounds();});
   place(sounds.list,{926,197,290,395});filterSounds();
   sounds.list.setColour(ListBox::backgroundColourId,Colours::transparentBlack);
   shapes.push_back([this](Graphics&g){
     if(!sounds.ids.empty())return;
     label(g,{926,336,290,30},tr("Звуки не найдены"),17,ink,true,Justification::centred);
     label(g,{926,366,290,30},tr("Измените запрос или категорию"),14,muted,false,Justification::centred);
   });
   text({927,598,289,26},tr("Перетащите звук на роль или клавиши"),14,muted);
   auto& keyboard=make<Surface>({926,630,290,57});
   keyboard.setTitle(tr("Перетащите звук для игры на клавишах"));
   keyboard.draw=[&keyboard](Graphics&g){
     for(int i=0;i<14;++i){
       box(g,{6+20*i,1,19,55},keyboard.hovered.x>=0?amber:muted,2);
       if(i%7!=2&&i%7!=6)box(g,{20+20*i,1,11,33},bg,1);
     }
   };
   auto keys=[this](int index){
     if(variantView()&&validSound(index)){showVariants=false;p.setKeyboard(true,index);refresh();}
   };
   keyboard.drop=[keys](String s,Point<int>){
     if(s.startsWith("ccd:sound:"))keys(s.fromLastOccurrenceOf(":",false,false).getIntValue());
   };
   btn({926,693,290,34},tr("Выбранный звук на клавиши"),[this,keys]{keys(sound);}).setEnabled(validSound(sound));
 }
 void variantPanel(){
   machines.list.setVisible(false);deviceQuery.setVisible(false);
   area({12,76,290,664});area({312,76,592,664});area({914,76,314,664});
   variantRoster();poolPanel();
   auto ids=p.variantsFor(chosenRole);
   applied=p.currentVariant(chosenRole);
   if(candidateDevice!=p.loaded||candidateRole!=chosenRole){
     candidateDevice=p.loaded;candidateRole=chosenRole;candidate=applied;resetFilters();
   }
   candidates.ids.clear();
   for(int i:ids)if(validSound(i)){
     auto& s=p.sounds[i];
     if(variantLength&&(s.seconds<.35f?1:s.seconds<1.f?2:3)!=variantLength)continue;
     if(variantTone&&(s.centroid<1000?1:s.centroid<4000?2:3)!=variantTone)continue;
     if(variantLevel&&(s.loudness< -30.f?1:s.loudness< -18.f?2:3)!=variantLevel)continue;
     candidates.ids.push_back(i);
   }
   auto& matches=candidates.ids;
   if(std::find(matches.begin(),matches.end(),candidate)==matches.end())candidate=matches.empty()?-1:matches.front();
   text({330,87,557,25},p.devices[p.loaded].name,16,muted,true);
   text({330,117,322,37},roleName(chosenRole),24,ink,true);
   text({645,117,238,37},tr("По сходству   ")+String(int(matches.size()))+" / "+String(int(ids.size())),15,mint,true,Justification::centredRight);
   combo({327,167,155,32},{tr("Длина"),tr("Короче 0,35 с"),tr("0,35–1 с"),tr("От 1 с")},variantLength,[this](int i){variantLength=i;refresh();});
   combo({488,167,150,32},{tr("Яркость"),tr("Тёмные"),tr("Средние"),tr("Яркие")},variantTone,[this](int i){variantTone=i;refresh();});
   combo({644,167,146,32},{tr("Громкость"),tr("Тихие"),tr("Средние"),tr("Громкие")},variantLevel,[this](int i){variantLevel=i;refresh();});
   btn({796,167,92,32},tr("Сброс"),[this]{resetFilters();refresh();});
   place(candidates.list,{328,210,560,273});candidates.refresh(candidate);
   if(matches.empty()){
     candidates.list.setVisible(false);
     text({332,268,545,36},ids.empty()?tr("Вариантов для этой роли нет"):tr("Нет совпадений"),19,ink,true,Justification::centred);
     text({332,311,545,32},ids.empty()?tr("Перетащите звук из правого списка на роль слева"):tr("Нажмите «Сброс», чтобы убрать фильтры"),15,muted,false,Justification::centred);
   }
   bool can=validSound(candidate);
   btn({328,496,75,35},tr("‹"),[this]{navigateVariant(-1);}).setEnabled(can);
   btn({408,496,75,35},tr("›"),[this]{navigateVariant(1);}).setEnabled(can);
   btn({489,496,115,35},tr("Случайный"),[this]{navigateVariant(0);}).setEnabled(can);
   btn({610,496,103,35},tr("В набор"),[this]{applyVariant(candidate);}).setEnabled(can);
   btn({719,496,169,35},tr("Закрепить"),[this]{applyVariant(candidate,true);}).setEnabled(can);
   text({330,540,558,24},tr("Один щелчок — слушать. Двойной — назначить в набор."),14,muted);
   area({328,576,560,1},edge);
   caption(330,588,400,tr("Чередование звуков этой роли"));
   int mode=p.variationMode[chosenRole];
   combo({328,619,285,34},{tr("Выкл."),tr("По очереди"),tr("Случайно"),tr("По силе удара")},mode,[this](int i){
     p.setVariation(chosenRole,i,i==3?3:jmax(2,p.variationCount[chosenRole]));refresh();
   }).setEnabled(ids.size()>=2);
   text({628,619,140,34},tr("Вариантов"),14,muted,true);
   StringArray counts;
   int maxCount=jlimit(2,16,int(ids.size()));
   for(int i=2;i<=maxCount;++i)counts.add(String(i));
   combo({773,619,115,34},counts,jlimit(2,maxCount,p.variationCount[chosenRole])-2,[this,mode](int i){
     p.setVariation(chosenRole,mode,i+2);refresh();
   }).setEnabled(mode==1||mode==2);
   text({330,663,560,29},mode==3?tr("Три слоя по громкости для слабых, средних и сильных ударов."):
     mode?tr("Используются ближайшие по звучанию варианты."):tr("Каждый удар воспроизводит назначенный звук."),14,muted);
   text({330,695,560,25},tr("«Закрепить» сохраняет звук для этой роли в профиле аппарата."),14,mint);
 }
