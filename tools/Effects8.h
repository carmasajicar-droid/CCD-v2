#pragma once
#include "PresetShape.h"

namespace ccd {
// Three calibrated positions per recipe. Keep the slug independent of the
// translated display name so a renamed preset retains its favourite status.
template<class Emit> void effects8(Emit emit){
    auto utf=[](const char* text){return String::fromUTF8(text);};
    auto family=[&](const char* slug,int bus,const char* title,const char* tags,
                    const char* description,std::array<const char*,3> names,auto configure){
        for(int i=0;i<3;++i){
            Settings state;
            auto& chain=bus<0?state.rack.master:state.rack.bus[bus];
            configure(chain,float(i)*.5f);
            auto shape=captureShape(state,{});
            auto* doc=shape.getDynamicObject();
            // These recipes have no pad overrides or effects sends.
            for(auto key:{"pads","default","categories","master","voices","buses"})
                doc->removeProperty(key);
            if(bus>=0)doc->setProperty("onlyBus",bus);
            else doc->setProperty("onlyMaster",true);
            if(chain.filters[0].type)doc->setProperty("includeFilters",true);
            auto strength=utf(i==0?"Лёгкая":i==1?"Средняя":"Сильная");
            emit(String(slug)+"-"+String(i+1),utf(title)+" - "+utf(names[i]),
                 utf(tags)+", "+strength,utf(description),shape);
        }
    };
    family("glue",-1,"Общая шина","Drum Bus Glue, Compression, Мастер",
           "Компрессор сближает пики ударов, лёгкое насыщение подчёркивает тихие детали.",
           {"Едва заметно","Общий пульс","Плотный грув"},[](Strip& s,float t){
        s.fx[1]=.19f+.54f*t;s.fx[3]=.05f+.13f*t;s.trim=.94f;
    });
    family("parallel",-1,"Параллельная компрессия","Parallel Compression, Punch, Мастер",
           "Подмешивает сжатый сигнал к исходным ударам после лёгкого усиления атаки.",
           {"Контур","Двойной слой","Под прессом"},[](Strip& s,float t){
        s.order={0,2,1,3,4,5,6};s.fx[2]=.12f+.22f*t;s.fx[1]=.38f+.52f*t;s.trim=.86f;
    });
    family("attack",-1,"Атака","Transient Designer, Tight, Мастер",
           "Выделяет первые миллисекунды удара на фоне его хвоста.",
           {"Щелчок","Острый край","Пробой"},[](Strip& s,float t){
        s.fx[2]=.21f+.63f*t;s.fx[0]=.08f*t;s.trim=.78f-.29f*t;
    });
    family("tape",-1,"Магнитофон","Tape Saturation, Vintage, Мастер",
           "Сглаживает верх и уплотняет середину мягким перегрузом.",
           {"Свежая катушка","Домашняя запись","Старая кассета"},[](Strip& s,float t){
        s.filters[0]={1,15800-9700*t,.64f};s.fx[1]=.28f;s.fx[3]=.16f+.33f*t;s.trim=.89f-.17f*t;
    });
    family("tube",-1,"Лампа","Tube Warmth, Saturation, Мастер",
           "Насыщение перед компрессором подчёркивает гармоники тихих ударов.",
           {"Подогрев","Янтарь","Раскалённый триод"},[](Strip& s,float t){
        s.order={3,0,1,2,4,5,6};s.fx[3]=.23f+.42f*t;s.fx[1]=.24f+.18f*t;s.trim=.87f-.14f*t;
    });
    family("crush",-1,"Биткрашер","Bit-Crusher Lo-Fi, Digital, Мастер",
           "Снижает разрядность и добавляет зернистость в затухание барабанов.",
           {"Восемь бит","Шесть бит","Четыре бита"},[](Strip& s,float t){
        s.fx[4]=.68f+.32f*t;s.fx[1]=.12f;s.trim=.89f;
    });
    family("dust",-1,"Винил","Vinyl/Dust, Lo-Fi, Мастер",
           "Сужает полосу и стереобазу, добавляет лёгкое цифровое зерно.",
           {"Тонкая пыль","Сорок пять","Потёртый сингл"},[](Strip& s,float t){
        s.filters[0]={2,42+123*t,.64f};s.filters[1]={1,11400-7400*t,.69f};
        s.fx[3]=.16f+.09f*t;s.fx[4]=.55f+.26f*t;s.width=.89f-.54f*t;s.trim=.83f;
    });
    family("room",-1,"Комната","Small Room, Reverb, Мастер",
           "Короткие ранние отражения помещают барабаны в небольшое помещение.",
           {"За стеклом","Кирпичные стены","Репетиционная"},[](Strip& s,float t){
        s.roomSize=.05f+.27f*t;s.fx[5]=.14f+.34f*t;s.trim=.9f;
    });
    family("plate",-1,"Пластина","Plate, Reverb, Мастер",
           "Подчёркнутый верх и короткая задержка придают отражениям металлический оттенок.",
           {"Фольга","Стальной лист","Полированная медь"},[](Strip& s,float t){
        s.order={0,1,2,3,4,6,5};s.fx[0]=.18f+.13f*t;s.roomSize=.51f+.27f*t;
        s.fx[5]=.22f+.22f*t;s.fx[6]=.08f+.11f*t;s.delayMs=11+13*t;s.feedback=.09f;s.trim=.77f;
    });
    family("hall",-1,"Зал","Hall, Reverb, Мастер",
           "Длинный рассеянный хвост и широкие отражения отодвигают установку.",
           {"Сцена","Филармония","Пустая арена"},[](Strip& s,float t){
        s.roomSize=.81f+.18f*t;s.fx[5]=.25f+.31f*t;s.width=1.15f+.32f*t;s.trim=.85f-.11f*t;
    });
    family("gate",-1,"Реверберация с гейтом","Gated Reverb, Retro, Мастер",
           "Гейт обрезает отражения после последнего удара, сохраняя исходный сигнал.",
           {"Короткая вспышка","Восьмидесятые","Остановка"},[](Strip& s,float t){
        s.fx[5]=.38f+.34f*t;s.roomSize=.87f;s.gateMs=94+226*t;s.trim=.82f;
    });
    family("slap",-1,"Короткое эхо","Slapback Delay, Vintage, Мастер",
           "Один близкий повтор за основным ударом придаёт партии объём.",
           {"У стены","В переулке","Под мостом"},[](Strip& s,float t){
        s.delayMs=57+86*t;s.fx[6]=.15f+.27f*t;s.feedback=.025f+.07f*t;s.trim=.85f;
    });
    family("ping",-1,"Пинг-понг","Ping-Pong Delay, Stereo, Мастер",
           "Первое эхо слева, последующие повторы по очереди переходят между каналами.",
           {"Короткий пас","Через сцену","Дальний перелёт"},[](Strip& s,float t){
        s.ping=1;s.delayMs=145+202*t;s.feedback=.32f+.27f*t;s.fx[6]=.22f+.14f*t;s.trim=.78f;
    });
    family("sweep",-1,"Движение фильтра","Filter Sweeps, LFO, Мастер",
           "Периодически приглушает верхние частоты в темпе LFO.",
           {"Дыхание","Прибой","Погружение"},[](Strip& s,float t){
        s.sweep=.34f+.64f*t;s.fx[3]=.11f;s.trim=.83f;
    });
    family("dist",-1,"Перегруз","Distortion Bus, Saturation, Мастер",
           "Плотный перегруз с яркой атакой и дополнительным ограничением динамики.",
           {"На грани","Красная зона","Рваный сигнал"},[](Strip& s,float t){
        s.order={0,2,3,4,1,5,6};s.fx[0]=.16f+.23f*t;s.fx[3]=.55f+.44f*t;
        s.fx[1]=.17f+.29f*t;s.fx[4]=.68f*t;s.trim=.78f;
    });
    family("wide",-1,"Стереобаза","Stereo Widener, Wide, Мастер",
           "Разводит отражения по сторонам и усиливает разницу между каналами.",
           {"У пульта","Первый ряд","От стены до стены"},[](Strip& s,float t){
        s.width=1.26f+.71f*t;s.roomSize=.21f;s.fx[5]=.16f+.19f*t;s.trim=.84f;
    });
    family("mono",-1,"Моно","Mono Punch, Tight, Мастер",
           "Сводит левый и правый каналы в центр и подчёркивает начало ударов.",
           {"Фокус","В упор","Один кулак"},[](Strip& s,float t){
        s.width=0;s.fx[2]=.16f+.48f*t;s.fx[1]=.36f+.38f*t;s.trim=.82f-.11f*t;
    });
    family("sub",0,"Бочка","Kick Sub Enhancer, Bass, Kick",
           "Только шина бочки. Резонансный низ смешивается с широкой полосой атаки.",
           {"Опора","Подвал","Глубина"},[](Strip& s,float t){
        s.parallel=true;s.filters[0]={1,96-36*t,1.3f+1.6f*t};s.filters[1]={1,15500,.7f};
        s.fx[1]=.36f;s.fx[3]=.18f;s.trim=.82f-.18f*t;
    });
    family("smooth",2,"Хэты","Hat Smoother, Hats, Soft",
           "Только шина хэтов и тарелок. Сглаживает резкий верх и пики.",
           {"Шёлк","Бархат","За занавесом"},[](Strip& s,float t){
        s.filters[0]={1,14200-8300*t,.65f};s.fx[1]=.18f+.48f*t;s.trim=.93f;
    });
    family("crack",1,"Малый","Snare Crack, Snare, Attack",
           "На шине малого барабана выделяет щелчок палочки и звон пружин.",
           {"Палочка","Обод","Хлыст"},[](Strip& s,float t){
        s.fx[0]=.15f+.26f*t;s.fx[2]=.19f+.55f*t;s.trim=.72f-.27f*t;
    });
    family("clap",1,"Хлопки","Clap Spread, Snare, Stereo",
           "Сдваивает хлопки на общей шине малого барабана и хлопков коротким боковым эхом.",
           {"Две ладони","Вчетвером","Трибуны"},[](Strip& s,float t){
        s.width=1.18f+.36f*t;s.ping=.84f;s.delayMs=9+22*t;
        s.feedback=.18f+.25f*t;s.fx[6]=.25f+.23f*t;s.trim=.78f-.12f*t;
    });
    family("toms",3,"Томы","Toms, Room, Punch",
           "Только шина томов. Плотная атака и короткие объёмные отражения для сбивок.",
           {"Ступени","Раскат","Гром"},[](Strip& s,float t){
        s.fx[2]=.12f+.26f*t;s.fx[5]=.18f+.32f*t;s.roomSize=.36f+.45f*t;
        s.fx[1]=.34f;s.trim=.83f-.08f*t;
    });
    family("perc",4,"Перкуссия","Perc, Stereo, Delay",
           "Только шина перкуссии. Повторы с разной длиной и глубиной расширяют рисунок.",
           {"Искры","Перекличка","Карнавал"},[](Strip& s,float t){
        s.fx[0]=.08f;s.ping=.69f;s.delayMs=86+126*t;s.fx[6]=.18f+.21f*t;
        s.feedback=.13f+.27f*t;s.trim=.8f;
    });
}
}
