// Board member controls for the unquantised note editor.
// Mouse edits publish on release. Drawing a preview never rewrites the clip.
 bool noteEditor=false;
 int editIndex=-1,editRow=0;
 double editStart=0,editSpan=4.;
 void focusHit(int index){
   auto* clip=p.currentClip();
   if(!clip||!isPositiveAndBelow(index,(int)clip->hits.size())){editIndex=-1;return;}
   editIndex=index;
   auto& hit=clip->hits[index];
   if(hit.beat<editStart||hit.beat>=editStart+editSpan)
     editStart=std::floor(hit.beat/editSpan)*editSpan;
 }
 void publishHit(int index,const ClipHit* value){
   int result=p.editClipHit(index,value);
   if(result>=0)focusHit(value?result:-1);
   refresh();
 }
 void clipRoll(const MidiClip& c){
   constexpr int lanes=8, width=960, rowHeight=26;
   std::array<bool,128> used{};
   int before=-1,after=-1,first=-1;
   for(int i=0;i<(int)c.hits.size();++i)if(c.accepts(c.hits[i])){
     used[c.hits[i].note]=true;
     if(first<0)first=i;
     if(i<editIndex)before=i;
     if(i>editIndex&&after<0)after=i;
   }
   if(!isPositiveAndBelow(editIndex,(int)c.hits.size())||!c.accepts(c.hits[editIndex]))
     editIndex=-1;
   bool selected=editIndex>=0;
   ClipHit chosen=selected?c.hits[editIndex]:ClipHit{editStart,.25,36,100,c.channel?c.channel:10,jmax(0,c.track)};
   if(!selected&&first>=0)chosen.note=c.hits[first].note;
   used[chosen.note]=true;
   std::vector<int> rows;
   for(int n=0;n<128;++n)if(used[n])rows.push_back(n);
   editRow=jlimit(0,jmax(0,(int)rows.size()-lanes),editRow);
   if(selected){
     int current=int(std::find(rows.begin(),rows.end(),chosen.note)-rows.begin());
     editRow=jlimit(jmax(0,current-lanes+1),current,editRow);
   }
   const double start=editStart,span=editSpan;
   const int count=jmin(lanes,(int)rows.size()-editRow);
   std::vector<int> visible(rows.begin()+editRow,rows.begin()+editRow+count);
   btn({25,219,38,31},tr("‹"),[this,span]{editStart=jmax(0.,editStart-span);editIndex=-1;refresh();}).setEnabled(start>0);
   text({66,219,137,31},String(start,2)+" – "+String(start+span,2),15,ink,true,Justification::centred);
   btn({207,219,38,31},tr("›"),[this,span]{editStart+=span;editIndex=-1;refresh();}).setEnabled(start+span<c.endBeat);
   btn({253,219,38,31},"+",[this]{editSpan*=.5;focusHit(editIndex);refresh();}).setEnabled(span>.25);
   btn({295,219,38,31},tr("−"),[this]{editSpan*=2;focusHit(editIndex);refresh();}).setEnabled(span<64);
   btn({342,219,65,31},tr("Выше"),[this]{editRow-=8;editIndex=-1;refresh();}).setEnabled(editRow>0);
   btn({411,219,65,31},tr("Ниже"),[this]{editRow+=8;editIndex=-1;refresh();}).setEnabled(editRow+lanes<(int)rows.size());
   text({490,219,721,31},tr("Щелчок по пустому месту — добавить   /   Тяните ноту или её край   /   ПКМ — удалить"),14,muted);
   for(int r=0;r<count;++r){
     int key=visible[r];auto name=roleName(clipRole(key));
     text({29,257+r*rowHeight,209,rowHeight},String(key)+"   "+(name.isEmpty()?tr("Нота"):name),15,key==chosen.note?amber:muted,true);
   }
   auto& grid=make<Surface>({252,257,width,rowHeight*lanes});
   grid.setTitle(tr("Редактор нот MIDI"));
   struct NoteBox {R rect;int index;};
   struct PreviewHit {std::vector<NoteBox> boxes;ClipHit draft,initial;int index=-1;bool active=false,trim=false;};
   auto mouse=std::make_shared<PreviewHit>();
   auto drawRect=[start,span,visible](const ClipHit& h)->R{
     auto it=std::find(visible.begin(),visible.end(),h.note);
     if(it==visible.end()||h.beat>=start+span||h.beat+h.length<=start)return {};
     auto x=[&](double beat){return roundToInt(jlimit(0.,1.,(beat-start)/span)*960.);};
     int left=x(h.beat);
     return {left,2+26*int(it-visible.begin()),jmax(5,x(h.beat+h.length)-left-1),22};
   };
   for(int i=0;i<(int)c.hits.size();++i){
     auto& h=c.hits[i];if(h.beat>=start+span)break;
     if(c.accepts(h)){auto r=drawRect(h);if(!r.isEmpty())mouse->boxes.push_back({r,i});}
   }
   const int revision=p.clipRevision;
   grid.draw=[this,mouse,drawRect,revision](Graphics& g){
     auto* clip=p.currentClip();if(!clip||p.clipRevision!=revision)return;
     g.fillAll(bg);
     for(int i=0;i<8;i+=2){g.setColour(panel.brighter(.045f));g.fillRect(0,i*26,960,26);}
     for(int i=0;i<16;++i){g.setColour(i%4==0?faint:edge);g.drawVerticalLine(i*60,0,208);}
     for(auto& note:mouse->boxes){
       if(mouse->active&&mouse->index==note.index)continue;
       auto& h=clip->hits[note.index];
       box(g,note.rect,note.index==editIndex?amber:mint.withAlpha(.36f+.64f*h.velocity/127.f),3);
       if(note.rect.getWidth()>36)label(g,note.rect.reduced(5,0),String(h.velocity),13,bg,true);
     }
     if(mouse->active){auto r=drawRect(mouse->draft);if(!r.isEmpty())box(g,r,amber,3);}
   };
   grid.down=[this,mouse,visible,start,span,chosen,revision,&grid](const MouseEvent& e){
     if(p.clipRevision!=revision||!p.currentClip())return;
     int row=e.y/26;if(!isPositiveAndBelow(row,(int)visible.size()))return;
     mouse->index=-1;mouse->trim=false;
     for(auto it=mouse->boxes.rbegin();it!=mouse->boxes.rend();++it)if(it->rect.contains(e.getPosition())){
       mouse->index=it->index;
       mouse->trim=it->rect.getWidth()>8&&it->rect.getRight()-e.x<=6;
       break;
     }
     if(e.mods.isPopupMenu()){if(mouse->index>=0)publishHit(mouse->index,nullptr);return;}
     mouse->draft=chosen;
     if(mouse->index>=0)mouse->draft=p.currentClip()->hits[mouse->index];
     else{
       mouse->draft.beat=start+e.x*span/960.;mouse->draft.note=visible[row];
       mouse->draft.length=jmin(.25,span/16.);mouse->trim=true;
     }
     mouse->initial=mouse->draft;mouse->active=true;grid.repaint();
   };
   grid.move=[this,mouse,visible,span,revision,&grid](const MouseEvent& e){
     if(!mouse->active||p.clipRevision!=revision||!p.currentClip()||e.getDistanceFromDragStart()<2)return;
     double delta=e.getDistanceFromDragStartX()*span/960.;
     if(mouse->trim)mouse->draft.length=jmax(1./p.currentClip()->ppq,(mouse->index<0?0.:mouse->initial.length)+delta);
     else{
       mouse->draft.beat=jmax(0.,mouse->initial.beat+delta);
       mouse->draft.note=visible[jlimit(0,(int)visible.size()-1,e.y/26)];
     }
     grid.repaint();
   };
   grid.up=[this,mouse,revision](const MouseEvent& e){
     if(!mouse->active||p.clipRevision!=revision)return;
     mouse->active=false;
     if(mouse->index>=0&&e.getDistanceFromDragStart()<2){focusHit(mouse->index);refresh();return;}
     publishHit(mouse->index,&mouse->draft);
   };
   auto field=[this,chosen,selected,revision](int x,int width,String title,double current,double lo,double hi,int kind){
     caption(x,471,width,title);
     auto& s=make<Slider>({x,497,width,34});s.setTitle(title);
     s.setSliderStyle(Slider::IncDecButtons);s.setTextBoxStyle(Slider::TextBoxLeft,false,width-60,34);
     s.setRange(lo,hi,kind==1||kind==2?.000001:1);
     s.setValue(current,dontSendNotification);s.setEnabled(selected);s.setScrollWheelEnabled(false);
     s.onValueChange=[this,&s,chosen,kind,revision]()mutable{
       if(p.clipRevision!=revision||editIndex<0)return;
       const auto v=s.getValue();
       if(kind==0)chosen.note=roundToInt(v);
       if(kind==1)chosen.beat=v;
       if(kind==2)chosen.length=v;
       if(kind==3)chosen.velocity=roundToInt(v);
       publishHit(editIndex,&chosen);
     };
   };
   field(25,118,tr("Нота"),chosen.note,0,127,0);
   field(152,209,tr("Начало, четв."),chosen.beat,0,1000000,1);
   field(370,209,tr("Длина, четв."),chosen.length,.000001,1000000,2);
   field(588,128,tr("Сила удара"),chosen.velocity,1,127,3);
   btn({727,497,52,34},tr("‹"),[this,before]{focusHit(before);refresh();}).setEnabled(before>=0);
   btn({784,497,52,34},tr("›"),[this,after]{focusHit(after);refresh();}).setEnabled(after>=0);
   btn({847,497,181,34},tr("+ Добавить ноту"),[this,chosen,start]()mutable{
     chosen.beat=editIndex<0?start:chosen.beat+chosen.length;
     publishHit(-1,&chosen);
   });
   btn({1035,497,177,34},tr("Удалить ноту"),[this]{publishHit(editIndex,nullptr);}).setEnabled(selected);
   text({26,545,1152,33},selected?
     tr("Дорожка ")+String(chosen.track+1)+tr("    /    Канал ")+String(chosen.channel)+tr("    /    Нота ")+String(chosen.note)+tr("   ·   Введите число и нажмите Enter. Исходный файл не изменится."):
     tr("Выберите ноту для правки. Для новой высоты добавьте ноту и измените её номер."),15,muted);
 }
