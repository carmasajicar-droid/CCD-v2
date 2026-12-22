// Board member controls. The view and the MIDI input mode are independent.
 String substitutionText(const RoleRoute& route)const{
   String msg=tr("Замена — ")+roleName(route.used);
   if(route.gain<1)msg+=tr(" (тише)");
   if(route.semitones!=0)msg+=(route.semitones>0?" (+":" (")+String(route.semitones,1)+tr(" пт.)");
   return msg;
 }
 Rows roleRows;
 bool showRoles=false,roleScroll=true;
 int chosenRole=36,sourceKey=36,rolePreview=-1;
 uint32 roleEnd=0;
 std::array<String,128> roleNotes{};
 void stopRolePreview(){
   if(rolePreview>=0)p.hitRole(rolePreview,0);
   rolePreview=-1;
 }
 void previewRole(){
   stopRolePreview();
   if(p.roleTable.roles[chosenRole].pad<0)return;
   rolePreview=chosenRole;roleEnd=Time::getMillisecondCounter()+320;
   p.hitRole(rolePreview,previewVelocity/127.f);
 }
 void changeRoleSettings(bool machine=false){
   stopRolePreview();
   p.changeRoles(machine);refresh();
 }
 void roleSwitch(){
   if(p.keyboard){
     text({928,82,284,32},tr("Клавиши   /   роли отключены"),14,mint,true);
     return;
   }
   for(int i=0;i<2;++i){
     btn({926+i*146,82,144,33},i?tr("По ролям"):tr("Прямой"),[this,i]{
       p.roles.enabled=showRoles=i!=0;
       map=false;roleScroll=true;changeRoleSettings();
     },p.roles.enabled==(i!=0)).setTitle(i?tr("MIDI по карте ролей"):tr("Нота MIDI напрямую запускает пэд"));
   }
 }
 void wireRoles(){
   showRoles=p.roles.enabled;
   roleRows.list.setRowHeight(48);
   roleRows.list.setTitle(tr("Роли и назначенные звуки"));
   roleRows.clicked=[this](int role){
     chosenRole=role;
     if(mappedRole(p.roles,sourceKey)!=role)
       for(int n=0;n<128;++n)if(mappedRole(p.roles,n)==role){sourceKey=n;break;}
     auto pad=p.roleTable.roles[role].pad;
     if(pad>=0)note=pad;
     refresh();
   };
   roleRows.loaded=[this](int role){roleRows.clicked(role);previewRole();};
   roleRows.paint=[this](Graphics&g,int role,R r,bool selected){
     const auto& route=p.roleTable.roles[role];
     auto pad=route.pad;
     bool empty=pad<0,sub=!empty&&role!=route.used;
     auto c=empty?faint:sub?amber:mint;
     if(selected){g.fillAll(face);g.setColour(amber);g.fillRect(0,0,3,r.getHeight());}
     g.setColour(edge);g.drawHorizontalLine(47,7.f,(float)r.getWidth()-6);
     label(g,{11,1,65,46},roleNotes[role].isEmpty()?tr("—"):roleNotes[role],15,selected?amber:muted,true);
     label(g,{80,2,188,23},roleName(role),16,ink,true);
     label(g,{80,23,182,21},empty?tr("Нет звука"):sub?tr("Замена"):p.roles.slots[role]>=0?tr("Назначено"):tr("Авто"),13,c);
     label(g,{271,2,r.getWidth()-277,23},empty?tr("—"):String(pad)+"   "+p.pads[pad].name,15,empty?faint:ink,true);
     auto hint=empty?tr("Назначьте пэд или выберите замену"):sub?substitutionText(route):String();
     if(hint.isEmpty()&&route.choke)hint=tr("Группа глушения ")+String(route.choke);
     if(hint.isEmpty()&&pad>=0)hint=category(p.pads[pad].category);
     label(g,{271,23,r.getWidth()-277,21},hint,13,empty||sub?amber:muted);
   };
 }
 void rolePanel(){
   sounds.list.setVisible(false);soundQuery.setVisible(false);
   auto& cfg=p.roles;
   StringArray names;
   std::vector<int> ids;
   for(int role=0;role<128;++role)if(auto name=roleName(role);name.isNotEmpty()){
     names.add(name);ids.push_back(role);
   }
   roleRows.ids.clear();
   roleNotes.fill(String());
   for(int n=0;n<128;++n){
     int role=mappedRole(cfg,n);
     if(!isPositiveAndBelow(role,128))continue;
     auto& display=roleNotes[role];
     if(display.isEmpty())roleRows.ids.push_back(role);else display+=", ";
     display+=String(n);
   }
   int ready=0,total=(int)roleRows.ids.size();
   for(int id:roleRows.ids)if(p.roleTable.roles[id].pad>=0)++ready;
   for(int id:ids)if(roleNotes[id].isEmpty())roleRows.ids.push_back(id);
   text({331,244,550,25},!cfg.enabled?tr("Прямой режим. Карта не влияет на вход MIDI."):
     tr("Ролей со звуком   ")+String(ready)+" / "+String(total)+tr("      •      Двойной щелчок для прослушивания"),14,cfg.enabled?muted:amber,true);
   caption(337,273,66,"MIDI");caption(406,273,180,tr("Роль"));caption(597,273,290,tr("Пэд и звук"));
   place(roleRows.list,{326,299,564,382});roleRows.refresh(chosenRole);
   if(roleScroll){
     roleScroll=false;
     auto& rows=roleRows.ids;
     auto it=std::find(rows.begin(),rows.end(),chosenRole);
     if(it!=rows.end())roleRows.list.scrollToEnsureRowIsOnscreen(int(it-rows.begin()));
   }
   const auto& route=p.roleTable.roles[chosenRole];
   int linked=route.pad;
   btn({326,691,153,37},tr("Слушать"),[this]{previewRole();}).setEnabled(linked>=0);
   btn({485,691,160,37},tr("Редактор пэда"),[this,linked]{note=linked;change(1);}).setEnabled(linked>=0);
   if(p.usingAutoKit())btn({651,691,110,37},tr("Варианты"),[this]{variantsOpen();},true).setEnabled(validDevice(p.loaded));
   else btn({651,691,110,37},tr("К пэду"),[this,linked]{note=linked;page=linked/16;showRoles=false;map=false;refresh();}).setEnabled(linked>=0);
   btn({767,691,123,37},tr("Настройки"),[this]{change(5);});

   caption(928,127,284,tr("Карта входа MIDI"));
   combo({926,153,290,32},{"General MIDI","General MIDI 2",tr("Сетка C1   /   36–51"),tr("Своя карта")},cfg.map,[this](int i){
     p.roles.map=i;roleScroll=true;
     int role=mappedRole(p.roles,sourceKey);
     if(role>=0)chosenRole=role;
     changeRoleSettings();
   });
   StringArray keys;
   for(int i=0;i<128;++i)keys.add(String(i));
   auto index=[&ids](int id){auto it=std::find(ids.begin(),ids.end(),id);return it==ids.end()?0:1+int(it-ids.begin());};
   int inputRole=mappedRole(cfg,sourceKey);
   auto customNames=names;customNames.insert(0,tr("Без роли"));
   combo({926,194,71,32},keys,sourceKey,[this](int n){
     sourceKey=n;int role=mappedRole(p.roles,n);
     if(role>=0){chosenRole=role;roleScroll=true;}refresh();
   }).setTitle(tr("Входная нота MIDI"));
   combo({1002,194,214,32},customNames,index(inputRole),[this,ids](int i){
     p.roles.custom[sourceKey]=i?ids[i-1]:-1;
     if(i)chosenRole=ids[i-1];
     roleScroll=true;changeRoleSettings();
   }).setEnabled(cfg.map==3);
   if(cfg.map==3)
     text({928,230,285,26},inputRole<0?tr("Выберите роль для этой ноты."):tr("Выберите ноту и назначьте ей роль."),13,inputRole<0?amber:muted);
   else btn({926,231,290,29},tr("Скопировать в свою карту"),[this]{
     for(int i=0;i<128;++i)p.roles.custom[i]=mappedRole(p.roles,i);
     p.roles.map=3;changeRoleSettings();
   });
   area({926,273,290,1},edge);
   text({928,284,284,28},roleName(chosenRole),19,ink,true);
   auto warning=linked<0?tr("Нет звука. Назначьте пэд или замену."):route.used!=chosenRole?substitutionText(route):String();
   text({928,314,285,23},warning.isEmpty()?tr("Назначено напрямую"):warning,13,warning.isEmpty()?mint:amber);
   caption(928,349,280,tr("Пэд для роли"));
   StringArray choices{tr("Автоматически")};
   std::vector<int> assigned{-1};
   for(int n=0;n<128;++n)if(p.pads[n].name.isNotEmpty()||cfg.slots[chosenRole]==n){
     assigned.push_back(n);
     choices.add(String(n)+"   "+(p.pads[n].name.isEmpty()?tr("Пустой пэд"):p.pads[n].name));
   }
   int current=int(std::find(assigned.begin(),assigned.end(),cfg.slots[chosenRole])-assigned.begin());
   combo({926,373,290,32},choices,current,[this,assigned](int i){
     p.roles.slots[chosenRole]=assigned[i];changeRoleSettings();
   });
   caption(928,418,280,tr("Если звука нет"));
   auto fallback=names;fallback.insert(0,tr("Не заменять"));
   auto& choice=combo({926,443,290,32},fallback,index(cfg.fallback[chosenRole]),[this,ids](int i){
     p.roles.fallback[chosenRole]=i?ids[i-1]:-1;changeRoleSettings(true);
   });
   for(int i=0;i<(int)ids.size();++i){
     int next=ids[i];
     for(int j=0;j<128&&isPositiveAndBelow(next,128);++j){
       if(next==chosenRole){choice.setItemEnabled(i+2,false);break;}
       next=cfg.fallback[next];
     }
   }
   text({928,480,286,23},tr("Цепочка замен для этого аппарата"),13,muted);
   area({926,515,290,1},edge);
   caption(928,529,284,tr("Недостающие томы"));
   btn({926,556,290,33},cfg.pitchToms?tr("Менять высоту ближайшего тома"):tr("Подстройка выключена"),[this]{
     p.roles.pitchToms=!p.roles.pitchToms;changeRoleSettings(true);
   },cfg.pitchToms);
   StringArray steps;
   for(int i=1;i<=12;++i)steps.add(String(i)+tr(" пт."));
   text({928,597,140,32},tr("Шаг в полутонах"),14,muted,true);
   combo({1070,597,146,32},steps,roundToInt(cfg.tomStep)-1,[this](int i){p.roles.tomStep=float(i+1);changeRoleSettings(true);}).setEnabled(cfg.pitchToms);
   text({928,643,282,22},tr("Замены и шаг томов сохраняются"),13,muted);
   text({928,663,282,22},tr("в профиле загруженного аппарата."),13,muted);
   btn({926,696,290,33},tr("Сбросить замену этой роли"),[this]{
     p.roles.fallback[chosenRole]=RoleConfig{}.fallback[chosenRole];changeRoleSettings(true);
   });
 }
