// Included in Board. Preview velocity never changes the incoming MIDI stream.
 bool dynamics=false;
 int previewVelocity=100;
 bool expressionActive(const Expression& f)const{
   const bool converts=f.bits<23.5f||f.rateHz<p.getSampleRate()||f.dacHz<24000||f.drive>0;
   return f.outputDb!=0||f.curve!=0||f.lowpass!=0||f.tilt!=0||f.transient!=0
       ||(f.human&&(f.cents!=0||f.levelDb!=0||f.offsetMs!=0))||(f.hardware&&f.wet!=0&&converts);
 }
 static String familyOf(String x){
   if(x.endsWith("Hat"))return "Hat";
   if(x.endsWith("Tom"))return "Tom";
   if(StringArray{"Bass","Pad","Lead","Synth"}.contains(x))return "Pitched";
   if(StringArray{"Cowbell","Clave","Conga","Bongo","Tambourine","Shaker","Maracas","Perc"}.contains(x))return "Perc";
   return x=="Snap"?"Clap":x;
 }
 void spreadExpression(bool all){
   if(p.pads[note].name.isEmpty())return;
   auto key=familyOf(p.pads[note].category);
   int count=0;
   for(int i=0;i<128;++i){
     if(i==note||p.pads[i].name.isEmpty()||(!all&&familyOf(p.pads[i].category)!=key))continue;
     p.settings.pads[i].feel=p.settings.pads[note].feel;++count;
   }
   if(count)p.commit();
   p.status=tr("Динамика скопирована на другие пэды   /   ")+String(count);refresh();
 }
 void velocityPlot(Graphics&g){
   int curve=p.settings.pads[note].feel.curve;
   float x=previewVelocity/127.f,y=velocityGain(x,curve);
   constexpr float left=47,top=39,w=280,h=135;
   box(g,{0,0,350,214},bg);
   label(g,{13,4,126,24},tr("УРОВЕНЬ"),12,muted,true);
   label(g,{138,4,195,24},String(roundToInt(100*y))+tr(" %    /    ")+String(Decibels::gainToDecibels(y),1)+tr(" дБ"),14,mint,true,Justification::centredRight);
   for(int i=0;i<=4;++i){
     g.setColour(face);
     g.drawVerticalLine(roundToInt(left+i*w*.25f),top,top+h);
     g.drawHorizontalLine(roundToInt(top+i*h*.25f),left,left+w);
   }
   label(g,{4,29,35,20},"100",12,muted,false,Justification::centredRight);
   label(g,{4,96,35,20},"50",12,muted,false,Justification::centredRight);
   label(g,{4,164,35,20},"0",12,muted,false,Justification::centredRight);
   label(g,{44,183,32,20},"1",12,muted);
   label(g,{87,183,200,20},tr("СИЛА УДАРА  /  MIDI"),12,muted,true,Justification::centred);
   label(g,{292,183,40,20},"127",12,muted,false,Justification::centredRight);
   g.setColour(faint);g.drawLine(left,top+h,left+w,top);
   Path plot;plot.startNewSubPath(left,top+h);
   for(int i=1;i<=280;++i)plot.lineTo(left+i,top+h*(1-velocityGain(float(i)/280,curve)));
   g.setColour(mint);g.strokePath(plot,PathStrokeType(2.4f));
   plot.lineTo(left+w,top+h);plot.closeSubPath();
   g.setGradientFill(ColourGradient(mint.withAlpha(.22f),0,top,mint.withAlpha(.02f),0,top+h,false));g.fillPath(plot);
   float px=left+x*w,py=top+h*(1-y);
   g.setColour(amber);g.drawLine(px,py,px,top+h,1.3f);g.fillEllipse(px-4,py-4,8,8);
 }
 void expressionPanel(){
   auto& f=p.settings.pads[note].feel;
   bool occupied=p.pads[note].name.isNotEmpty();
   area({32,152,384,491},Colour(0xff292d33));
   area({426,152,384,240},Colour(0xff292d33));
   area({426,402,384,241},Colour(0xff292d33));
   area({820,152,386,491},Colour(0xff292d33));
   text({49,166,320,30},tr("Отклик на силу удара"),19,ink,true);
   combo({49,207,350,34},{tr("Линейный"),tr("Мягкий"),tr("Жёсткий"),tr("Постоянный уровень"),tr("S-образный")},f.curve,[this,&f](int i){
     f.curve=i;p.commit();refresh();
   }).setTitle(tr("Кривая силы удара"));
   auto& graph=make<Surface>({49,254,350,214});
   graph.draw=[this](Graphics&g){velocityPlot(g);};
   caption(49,477,345,tr("Сила удара при прослушивании"));
   auto& power=make<Slider>({43,504,350,34});
   power.setTitle(tr("Сила пробного удара"));power.setRange(1,127,1);
   power.setSliderStyle(Slider::LinearHorizontal);power.setTextBoxStyle(Slider::TextBoxRight,false,48,30);
   power.setValue(previewVelocity,dontSendNotification);
   power.setColour(Slider::thumbColourId,amber);power.setColour(Slider::trackColourId,amber.darker());
   auto update=[this,&power,&graph](int x){
     previewVelocity=jlimit(1,127,x);power.setValue(previewVelocity,dontSendNotification);graph.repaint();
   };
   power.onValueChange=[&power,update]{update(roundToInt(power.getValue()));};
   graph.down=graph.move=[update](const MouseEvent& e){update(roundToInt((e.x-47)*127.f/280));};
   for(int i=0;i<4;i++){
     int level=jmin(127,(i+1)*32);
     auto& b=btn({49+i*89,551,83,38},String(level),[this,update,level]{
       update(level);ScopedValueSetter<int> temporarilySelect(beatNote,note);auditionBeat(level/127.f);
     });
     b.setTitle(tr("Слушать с силой ")+String(level));b.setEnabled(occupied);
   }
   caption(49,598,114,tr("Выход, дБ"));
   auto& level=make<Slider>({149,595,249,34});
   level.setTitle(tr("Выход, дБ"));level.setRange(-18,0,.1);
   level.setSliderStyle(Slider::LinearHorizontal);level.setTextBoxStyle(Slider::TextBoxRight,false,54,30);
   level.setValue(f.outputDb,dontSendNotification);level.setDoubleClickReturnValue(true,0);
   level.setColour(Slider::thumbColourId,amber);level.setColour(Slider::trackColourId,amber.darker());
   level.onValueChange=[this,&f,&level]{f.outputDb=(float)level.getValue();p.commit();};
   auto knob=[this](int x,int y,String title,float& v,double lo,double hi,double step,double reset,String unit,bool enabled=true){
     auto& slider=control({x,y,111,137},title,v,lo,hi,step,reset,unit);
     slider.setEnabled(enabled);slider.setAlpha(enabled?1.f:.46f);
   };
   text({444,166,344,30},tr("Тембр и атака"),19,ink,true);
   knob(439,212,tr("Срез ВЧ"),f.lowpass,0,1,.01,0,{});
   knob(562,212,tr("Наклон"),f.tilt,-1,1,.01,0,{});
   knob(684,212,tr("Атака"),f.transient,-1,1,.01,0,{});
   text({444,351,352,29},tr("Ноль отключает влияние силы удара."),14,muted);
   text({444,414,230,34},tr("Вариации ударов"),19,ink,true);
   toggle({694,413,97,36},f.human?tr("Вкл."):tr("Выкл."),f.human);
   knob(439,462,tr("Строй"),f.cents,0,30,.1,4,tr(" цент"),f.human);
   knob(562,462,tr("Уровень"),f.levelDb,0,3,.01,.6,tr(" дБ"),f.human);
   knob(684,462,tr("Начало"),f.offsetMs,0,10,.01,.65,tr(" мс"),f.human);
   text({444,603,352,29},tr("Случайные отклонения для каждого удара."),14,muted);
   text({838,165,240,34},tr("Характер аппаратуры"),19,ink,true);
   toggle({1090,164,97,36},f.hardware?tr("Вкл."):tr("Выкл."),f.hardware);
   knob(833,222,tr("Разрядность"),f.bits,4,24,1,12,tr(" бит"),f.hardware);
   knob(956,222,tr("Частота"),f.rateHz,2000,96000,100,26000,tr(" Гц"),f.hardware);
   knob(1079,222,tr("Фильтр ЦАП"),f.dacHz,500,24000,100,12000,tr(" Гц"),f.hardware);
   area({841,383,345,1},edge);
   knob(891,406,tr("Насыщение"),f.drive,0,1,.01,.12,{},f.hardware);
   knob(1027,406,tr("Подмес"),f.wet,0,1,.01,1,{},f.hardware);
   text({842,565,349,25},tr("24 бита отключают снижение разрядности."),14,muted);
   text({842,592,349,25},tr("При 24 000 Гц фильтр ЦАП отключён."),14,muted);
   text({37,663,284,43},tr("Копировать динамику"),16,muted,true);
   btn({254,663,193,43},tr("На категорию"),[this]{spreadExpression(false);}).setEnabled(occupied);
   btn({457,663,193,43},tr("На весь набор"),[this]{spreadExpression(true);}).setEnabled(occupied);
   btn({967,663,233,43},tr("Сбросить динамику"),[this]{p.settings.pads[note].feel=Expression{};p.commit();refresh();});
 }
