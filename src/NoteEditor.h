// MIDI events and step patterns share the same 8 x 16 surface. A cell
// indexes original events, never a quantised copy of their positions.
 int gridClip=-1,gridBlock=0,gridEvent=-1,gridSerial=-1;
 std::vector<int> gridRows;
 std::array<std::vector<int>,128*16> cellHits;
 int heldEvent=-1,heldColumn=0,heldRow=0;
 void openGrid(bool reset=true){
   clipScreen=extrasOpen=false;clipDraft.clear();clipPage=0;problemNotes=false;
   if(reset){gridClip=-1;beatPage=gridBlock=0;gridEvent=-1;}
   refresh();
 }
 void choosePattern(int index){
   if(p.previewing)p.stopPreviewMidi();
   if(index<0){p.clipActive=p.clipPlay=false;p.updateClip();}
   else{
     if(p.presets().demo)p.presets().toggleDemo();
     p.selectClip(index);
   }
   openGrid();
 }
 void gridSources(R r){
   StringArray names{tr("Step Pattern")};
   for(int i=0;i<int(p.clips.size());++i)names.add(String(i+1)+"   "+p.clips[i].name);
   combo(r,names,p.clipActive?p.clipIndex+1:0,[this](int i){choosePattern(i-1);});
 }
 bool gridMidi()const{return p.clipActive&&p.currentClip()!=nullptr;}
 double midiCursorBeat()const{
   if(!gridMidi()||p.previewing)return -1.;
   auto t=p.loopPosition.load(std::memory_order_relaxed);
   if(t<0)return -1.;
   auto& c=*p.currentClip();auto start=p.clipOptions.loopStart(c);
   return p.clipOptions.fileTempo?c.beatAt(c.secondsAt(start)+t):start+t;
 }
 int gridCursor()const{
   if(!gridMidi())return p.currentStep.load();
   auto beat=midiCursorBeat();
   return beat<0?-1:cellNumber(beat);
 }
 int cursorPixel() const {
   if(!gridMidi())return gridCursor();
   double pos=midiCursorBeat()-gridBlock*4.;
   return pos<0||pos>=4.?-1:int(pos*240.);
 }
 void drawClipCursor(Graphics& g)const{
   int pixel=cursorPixel();
   if(pixel<0)return;
   int x=218+pixel;
   g.setColour(amber.withAlpha(.86f));
   g.fillRect(x,32,2,320);
   g.fillRect(x-3,29,8,4);
 }
 int gridPad(int n)const{return gridMidi()?clipPad(n):n;}
 int cellNumber(double beat)const{return int(std::floor(beat*4.));}
 void focusGrid(int index){
   auto* c=p.currentClip();
   if(!c||!isPositiveAndBelow(index,int(c->hits.size()))){gridEvent=-1;return;}
   auto& h=c->hits[index];gridEvent=index;beatNote=h.note;
   int step=cellNumber(h.beat);gridBlock=step/16;beatColumn=step%16;
   auto row=std::find(gridRows.begin(),gridRows.end(),beatNote);
   if(row!=gridRows.end())beatPage=int(row-gridRows.begin())/8;
 }
 void editGrid(int index,const ClipHit* hit){
   if(!gridMidi()||gridSerial!=p.clipRevision)return;
   int pos=p.editClipHit(index,hit);
   if(pos<0)return;
   if(hit)focusGrid(pos);else gridEvent=-1;
   refresh();
 }
 void replayGrid(bool redo){
   if(!gridMidi()||gridSerial!=p.clipRevision)return;
   int pos=p.replayClipHit(redo);
   if(pos<0)return;
   auto& c=*p.currentClip();
   if(pos<int(c.hits.size())&&c.accepts(c.hits[pos]))focusGrid(pos);
   else gridEvent=-1;
   refresh();
 }
 int gridPages(const MidiClip& c)const{
   return jmax(1,int(std::ceil(jmax(c.endBeat,p.clipOptions.loopEnd(c))/4.)));
 }
 void prepareGrid(MidiClip& c){
   gridSerial=p.clipRevision;heldEvent=-1;
   const bool fresh=gridClip!=p.clipIndex;
   if(fresh){gridClip=p.clipIndex;gridRows.clear();gridBlock=beatPage=0;gridEvent=-1;}
   std::array<bool,128> used{};
   int first=-1;
   for(int i=0;i<int(c.hits.size());++i)if(c.accepts(c.hits[i])){
     if(first<0)first=i;
     used[c.hits[i].note]=true;
   }
   if(gridRows.empty()){
     for(int n=0;n<128;++n)if(used[n])gridRows.push_back(n);
   }
   for(int n=0;n<128;++n)if((used[n]||beatOccupied(clipPad(n)))&&std::find(gridRows.begin(),gridRows.end(),n)==gridRows.end())gridRows.push_back(n);
   if(gridRows.empty())gridRows.push_back(36);
   if(fresh&&first>=0)focusGrid(first);
   gridBlock=jlimit(0,gridPages(c)-1,gridBlock);
   beatNotes=gridRows;
   for(auto& col:cellHits)col.clear();
   auto begin=std::lower_bound(c.hits.begin(),c.hits.end(),4.*gridBlock,[](const ClipHit& h,double t){return h.beat<t;});
   for(auto it=begin;it!=c.hits.end()&&it->beat<4.*(gridBlock+1);++it)
     if(c.accepts(*it))cellHits[it->note*16+cellNumber(it->beat)%16].push_back(int(it-c.hits.begin()));
   auto row=std::find(gridRows.begin(),gridRows.end(),beatNote);
   if(row==gridRows.end()||(row-gridRows.begin())/8!=beatPage)beatNote=gridRows[jlimit(0,int(gridRows.size())-1,beatPage*8)];
   auto& selected=cellHits[beatNote*16+beatColumn];
   if(std::find(selected.begin(),selected.end(),gridEvent)==selected.end())gridEvent=selected.empty()?-1:selected.front();
 }
 void gridDown(const MouseEvent& e){
   heldEvent=-1;
   if(gridSerial!=p.clipRevision||e.y<35)return;
   int row=(e.y-35)/40,i=beatPage*8+row;
   if(row>=8||!isPositiveAndBelow(i,int(beatNotes.size())))return;
   beatNote=beatNotes[i];int role=clipRole(beatNote),pad=clipPad(beatNote);
   if(e.x<218){
     if(e.x>=174&&role>=0){p.clipOptions.mute[role]=!p.clipOptions.mute[role];p.updateClip();}
     else if(beatOccupied(pad)){if(beatAudition>=0)p.hit(beatAudition,0);beatAudition=pad;p.hit(pad,.85f);auditionEnd=Time::getMillisecondCounter()+150;}
     gridEvent=-1;refresh();return;
   }
   beatColumn=jlimit(0,15,(e.x-218)/60);
   auto& ids=cellHits[beatNote*16+beatColumn];
   auto iter=std::find(ids.begin(),ids.end(),gridEvent);
   if(iter==ids.end())gridEvent=ids.empty()?-1:ids.front();
   auto& c=*p.currentClip();
   if(e.mods.isRightButtonDown()||e.mods.isShiftDown()){
     if(iter!=ids.end())gridEvent=ids[(iter-ids.begin()+1)%ids.size()];
     refresh();return;
   }
   if(gridEvent<0){
     const double time=p.clipOptions.snapBeat(gridBlock*4.+beatColumn*.25);
     int track=jmax(0,c.track),channel=c.channel?c.channel:10;
     for(auto& h:c.hits)if(c.accepts(h)&&h.note==beatNote){track=h.track;channel=h.channel;break;}
     ClipHit h{time,.125,beatNote,100,channel,track};editGrid(-1,&h);
     if(!transportRunning()&&beatOccupied(pad)){if(beatAudition>=0)p.hit(beatAudition,0);beatAudition=pad;p.hit(pad,.78f);auditionEnd=Time::getMillisecondCounter()+150;}
   }else{heldEvent=gridEvent;heldRow=row;heldColumn=beatColumn;}
 }
 void gridUp(const MouseEvent& e){
   int id=heldEvent;heldEvent=-1;
   if(!gridMidi()||gridSerial!=p.clipRevision||!isPositiveAndBelow(id,int(p.currentClip()->hits.size())))return;
   if(e.getDistanceFromDragStart()<4){editGrid(id,nullptr);return;}
   int row=(e.y-35)/40,ix=beatPage*8+row;
   if(e.x<218||e.x>=1178||e.y<35||row>=8||ix>=int(beatNotes.size()))return;
   ClipHit h=p.currentClip()->hits[id];
   int delta=(e.x-218)/60-heldColumn;
   if(delta||row!=heldRow){
     if(delta)h.beat=p.clipOptions.snapBeat(jmax(0.,h.beat+delta*.25));
     h.note=beatNotes[ix];
   }
   else h.velocity=jlimit(1,127,h.velocity-e.getDistanceFromDragStartY());
   editGrid(id,&h);
 }
 void gridTools(MidiClip& c){
   btn({25,94,105,42},p.clipPlay?tr("Stop"):tr("Play"),[this]{toggleTransport();},p.clipPlay);
   btn({137,94,108,42},tr("Sync to FL"),[this]{p.clipFollow=!p.clipFollow;clipChanged();},p.clipFollow);
   gridSources({254,96,272,38});
   btn({536,96,131,38},tr("Open MIDI…"),[this]{openMidiFile();});
   btn({676,96,152,38},tr("Mapping & Loop"),[this]{enterClips();});
   btn({837,96,215,38},tr("Library / Record"),[this]{clipScreen=extrasOpen=true;refresh();});
   btn({1061,96,154,38},tr("Export MIDI"),[this]{saveClipToMidi();});
   StringArray tracks{tr("All Tracks")};for(int i=0;i<c.tracks.size();++i)tracks.add(String(i+1)+"  "+c.tracks[i]);
   combo({25,171,170,29},tracks,c.track+1,[this](int i){if(auto* c=p.currentClip()){c->track=i-1;clipChanged();openGrid();}});
   StringArray channels{tr("All Channels")};for(int i=1;i<=16;++i)channels.add(tr("Channel ")+String(i));
   combo({202,171,136,29},channels,c.channel,[this](int i){if(auto* c=p.currentClip()){c->channel=i;clipChanged();openGrid();}});
   int blocks=gridPages(c);
   btn({353,171,50,29},tr("‹"),[this]{--gridBlock;gridEvent=-1;refresh();}).setEnabled(gridBlock>0);
   text({406,170,212,31},tr("Steps ")+String(gridBlock*16+1)+"–"+String(gridBlock*16+16)+"    /    "+String(blocks*16),15,ink,true,Justification::centred);
   btn({622,171,50,29},tr("›"),[this]{++gridBlock;gridEvent=-1;refresh();}).setEnabled(gridBlock+1<blocks);
   const std::array<double,6> units{0,.5,.25,1./6,.125,.0625};
   auto snap=int(std::find(units.begin(),units.end(),p.clipOptions.editSnap)-units.begin());
   combo({681,171,181,29},{tr("Snap Off"),tr("Snap 1/8"),tr("Snap 1/16"),tr("Snap 1/16 T"),tr("Snap 1/32"),tr("Snap 1/64")},
     snap,[this,units](int i){p.clipOptions.editSnap=units[i];clipChanged();});
   text({868,171,96,29},tr("Tracks"),14,muted,true,Justification::centredRight);
 }
 void gridInspector(MidiClip& c){
   auto& ids=cellHits[beatNote*16+beatColumn];
   const bool selected=isPositiveAndBelow(gridEvent,int(c.hits.size()));
   int id=gridEvent;
   auto h=selected?c.hits[id]:ClipHit{gridBlock*4.+beatColumn*.25,.125,beatNote,100,c.channel?c.channel:10,jmax(c.track,0)};
   int pad=clipPad(beatNote);
   text({32,591,312,27},tr("STEP  ")+String(gridBlock*16+beatColumn+1)+tr("    /    NOTE  ")+String(beatNote),14,muted,true);
   text({32,620,300,35},beatOccupied(pad)?p.pads[pad].name:tr("Unassigned"),21,beatOccupied(pad)?hue(p.pads[pad].category):amber,true);
   text({32,662,320,26},selected?tr("Track ")+String(h.track+1)+tr("   /   Channel ")+String(h.channel):tr("Click an empty step"),14,muted);
   StringArray titles{tr("Velocity"),tr("Start (beats)"),tr("Length (beats)"),tr("MIDI Note")};
   for(int k=0;k<4;++k){
     int x=335+139*k;
     text({x,583,136,24},titles[k],14,muted,true,Justification::centred);
     auto& s=make<Slider>({x,607,136,88});s.setTitle(titles[k]);
     s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(Slider::TextBoxBelow,false,122,24);
     s.setRange(k==0?1:k==2?.000001:0,k==0||k==3?127:1000000,k==0||k==3?1:.000001);
     if(k==1||k==2){s.setRange(k==1?0:.000001,k==1?jmax(4.,c.endBeat+4.):jmax(4.,h.length+1.),.000001);s.setSkewFactorFromMidPoint(k==1?jlimit(.25,s.getMaximum()-.01,h.beat):jmax(.01,h.length));}
     s.setValue(k==0?h.velocity:k==1?h.beat:k==2?h.length:h.note,dontSendNotification);
     s.setEnabled(selected);
     auto apply=[this,&s,h,k,id]()mutable{
        if(id!=gridEvent)return;
        auto v=s.getValue();if(k==0)h.velocity=roundToInt(v);if(k==1)h.beat=p.clipOptions.snapBeat(v);if(k==2)h.length=v;if(k==3)h.note=roundToInt(v);
        editGrid(id,&h);
     };
     s.onDragEnd=apply;s.onValueChange=[&s,apply]()mutable{if(!s.isMouseButtonDown())apply();};
   }
   text({32,701,855,27},tr("Click to add or remove   ·   Right-click to select a hit   ·   Drag to move"),14,muted);
   btn({912,591,143,36},tr("Undo"),[this]{replayGrid(false);}).setEnabled(c.canReplay(false));
   btn({1060,591,143,36},tr("Redo"),[this]{replayGrid(true);}).setEnabled(c.canReplay(true));
   btn({912,634,143,36},tr("+ Add Hit"),[this,h]()mutable{
      h.beat=p.clipOptions.snapBeat(h.beat)+jmax(.0625,p.clipOptions.editSnap);editGrid(-1,&h);
   }).setEnabled(selected);
   btn({1060,634,143,36},tr("Hit ")+String(int(selected)+int(std::find(ids.begin(),ids.end(),id)-ids.begin()))+" / "+String(int(ids.size())),[this]{
      auto& v=cellHits[beatNote*16+beatColumn];if(v.empty())return;
      auto i=std::find(v.begin(),v.end(),gridEvent);gridEvent=v[(i-v.begin()+1)%v.size()];refresh();
   }).setEnabled(ids.size()>1);
 }
