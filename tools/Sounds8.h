#pragma once
#include "PresetShape.h"

namespace ccd {
// A portable profile uses one representative per category, never source note
// numbers. The seven positions move from subtle to pronounced within a family.
template<class Emit> void sounds8(Emit emit){
    struct Series {
        const char *id,*category,*tags,*notes;
        const char* names[7];
    };
    static constexpr Series families[]={
        {"clean","Чистый звук","Clean, Original, Dry","",
         {"Оригинал","Тихие штрихи","Мягкая рука","Контраст","Акценты","Живые хэты","Свободная игра"}},
        {"tight","Плотный удар","Tight, Punchy, Dry","Укороченные хвосты, приподнятый строй малого и подчёркнутая атака.",
         {"Крупный план","В упор","Острый край","Сухая кожа","На щелчок","Пружина","Иголка"}},
        {"heavy","Тяжёлый низ","Boomy, Heavy, Bass","Пониженный строй бочки и томов с приглушёнными высокими.",
         {"Фундамент","Дубовый пол","Бетон","Подвал","Глубина","Тектоника","На октаву вниз"}},
        {"crush","Лоу-фай","Lo-Fi, Crushed, Digital","Ступенчатое удержание отсчётов и грубое квантование с подмесом оригинала.",
         {"Карманный плеер","Зерно","Квадраты","Старая консоль","Мозаика","Осколки","Четыре бита"}},
        {"tape","Лента","Vintage, Tape, Warm","Насыщение, мягкий верх и небольшое изменение высоты между ударами.",
         {"Свежая катушка","Перезапись","Тёплый дубль","Репетиция","Старая дека","Затёртая кассета","Последний виток"}},
        {"room","Пространство","Room, Ambience, Acoustic","Стереоотражения на малом и перкуссии, короткий отклик бочки.",
         {"Кабина","Малая студия","За стеклом","Гараж","Клуб","Пустая сцена","Дальний ряд"}},
        {"gate","Гейт","Gated, Short, Envelope","Хвост обрезается по доле длины сэмпла с коротким затуханием.",
         {"За дверью","Обрыв","Заслонка","На полслова","Короткий шаг","Стаккато","Точка"}},
        {"smash","Параллель","Parallel, Smash, Compression","Подмес компрессии к сухому звуку, насыщение и плотная середина.",
         {"Под кожей","Сцепление","Стальные струны","Тиски","Гидравлика","Плита","Пресс"}},
        {"wide","Стерео","Wide, Stereo, Space","Разнесённые во времени отражения на хэтах и малом. Бочка остаётся по центру.",
         {"Рядом","С двух сторон","Стереопара","Панорама","У края сцены","За кулисами","Горизонт"}},
        {"glitch","Эксперимент","Glitch, Creative, Reverse","Смена направления, контрастный строй и цифровое дробление перкуссии.",
         {"Встречный ход","Перемотка","Сбой часов","Низкое напряжение","Обратный отсчёт","Рассыпание","Зазеркалье"}}
    };
    static constexpr const char* cleanNotes[]={
        "Линейный отклик и полная длина сэмпла без окраски.",
        "У тихих ударов немного меньше высоких частот.",
        "Мягкая кривая подчёркивает слабые удары.",
        "S-образная кривая увеличивает разницу между тихими и громкими ударами.",
        "Жёсткая кривая оставляет на первом плане сильные удары.",
        "Лёгкие вариации высоты и уровня на хэтах, тарелках и перкуссии.",
        "Небольшие вариации старта и высоты по всему набору."
    };
    static constexpr const char* roles[]={"Kick","Snare","Rim","Clap","ClosedHat","Cymbal","LowTom","Perc","FX","Pitched","Other"};
    std::array<Sound,128> sounds{};
    for(size_t i=0;i<std::size(roles);++i)sounds[i].category=roles[i];
    auto utf=[](const char* text){return String::fromUTF8(text);};
    for(int group=0;group<10;++group)for(int variant=0;variant<7;++variant){
        const auto& family=families[group];
        const float t=variant/6.f;
        auto range=[t](float lo,float hi){return lo+(hi-lo)*t;};
        const bool includeFx=group==5||group==7||group==8;
        Settings model;
        for(size_t i=0;i<std::size(roles);++i){
            auto& p=model.pads[i];
            auto& f=p.feel;
            auto& strip=model.rack.pad[i];
            if(group!=0||variant!=0)f.outputDb=-2.f;
            const bool kick=i==0,low=kick||i==6,skin=i>=1&&i<=3,metal=i==4||i==5,top=metal||i==7;
            switch(group){
            case 0:
                if(variant==1)f.lowpass=.48f;
                if(variant==2)f.curve=1;
                if(variant==3)f.curve=4;
                if(variant==4)f.curve=2;
                if((variant==5&&top)||variant==6){
                    f.human=true;f.cents=top?11.f:4.f;f.levelDb=1.f;f.offsetMs=variant==5?.35f:1.2f;
                }
                break;
            case 1:
                p.end=range(.72f,.24f)*(metal?.8f:1.f);
                p.fadeOut=range(78,24);
                p.tune=skin?range(.5f,5.f):low?range(0,2):range(.2f,3);
                f.transient=range(.07f,.4f);f.lowpass=.21f;
                break;
            case 2:
                p.tune=low?range(-2,-12):skin?range(-.5f,-5):range(0,-2);
                strip.filters[0]={1,low?range(7600,1400):range(16100,7200),.66f};
                f.tilt=range(-.12f,-.38f);f.lowpass=.3f;
                break;
            case 3:
                f.hardware=true;f.bits=float(10-variant);
                f.rateHz=range(22600,4200);f.dacHz=range(14800,5200);
                f.drive=.04f;f.wet=range(.48f,.94f);
                p.tune=low?range(-.5f,-3):0;
                break;
            case 4:
                f.hardware=true;f.bits=24;f.rateHz=96000;f.dacHz=range(16900,3900);
                f.drive=range(.06f,.39f);f.wet=range(.48f,.95f);
                f.human=true;f.cents=range(2,17);f.offsetMs=.11f;f.levelDb=.36f;
                p.tune=range(-.1f,-2.8f);f.transient=range(-.06f,-.38f);
                break;
            case 5:
                strip.fx[5]=range(.18f,.91f)*(kick?.21f:metal?.67f:1.f);
                strip.roomSize=kick?.13f:range(.04f,.93f);
                f.transient=range(-.02f,-.26f);f.lowpass=.19f;
                break;
            case 6:
                p.end=range(.51f,.065f)*(low?1.25f:1.f);
                p.fadeOut=range(13,3);p.tune=skin?range(-1,-6):0;
                f.transient=.11f;
                break;
            case 7:
                strip.fx[1]=range(.37f,.94f);
                strip.fx[3]=range(.07f,.26f);
                std::swap(strip.order[1],strip.order[3]);
                f.transient=range(.08f,.29f);p.tune=low?range(-.3f,-3):0;
                break;
            case 8:
                if(!low){
                    strip.width=range(1.15f,1.92f);
                    strip.fx[5]=range(.25f,.97f)*(metal?1.f:.76f);
                    strip.roomSize=range(.02f,.36f);
                    strip.fx[6]=range(.06f,.32f);strip.delayMs=range(8,31);
                    strip.feedback=.08f;
                    p.tune=metal?range(.1f,2):range(-.2f,-1);
                }
                break;
            case 9:
                p.reverse=!low&&(variant%2?skin:top);
                p.end=p.reverse?range(.19f,.43f):range(.68f,.27f);
                p.fadeOut=p.reverse?2.f:19.f;
                p.tune=low?range(-2,-10):skin?range(4,-9):range(-7,12);
                f.hardware=!low;f.bits=float(12-variant);f.rateHz=range(18100,3400);
                f.dacHz=11200;f.drive=0;f.wet=.78f;
                break;
            }
        }
        auto shape=captureShape(model,sounds);
        auto* obj=shape.getDynamicObject();
        for(auto key:{"pads","buses","master","voices","rack"})obj->removeProperty(key);
        if(includeFx)obj->setProperty("includeFx",true);
        auto name=utf(family.category)+" - "+utf(family.names[variant]);
        auto description=utf(group?family.notes:cleanNotes[variant]);
        const auto& bass=model.pads[0];
        const auto& snare=model.rack.pad[1];
        switch(group){
        case 1:description+=utf(" Строй малого +")+String(model.pads[1].tune,1)+utf(" пт.");break;
        case 2:description+=utf(" Бочка ")+String(bass.tune,1)+utf(" пт.");break;
        case 3:description+=" "+String((int)bass.feel.bits)+utf(" бит, ")+String((int)bass.feel.rateHz)+utf(" Гц.");break;
        case 4:description+=utf(" Фильтр ЦАП ")+String((int)bass.feel.dacHz)+utf(" Гц.");break;
        case 5:description+=utf(" Подмес на малом ")+String(roundToInt(100*snare.fx[5]))+" %.";break;
        case 6:description+=utf(" Длина малого ")+String(roundToInt(100*model.pads[1].end))+" %.";break;
        case 7:description+=utf(" Компрессия ")+String(roundToInt(100*snare.fx[1]))+" %.";break;
        case 8:description+=utf(" Ширина ")+String(roundToInt(100*snare.width))+" %.";break;
        case 9:description+=utf(" Реверс ")+utf(variant%2?"малого и хлопков.":"хэтов и перкуссии.");break;
        }
        emit(String(family.id)+"-"+String(variant+1),name,utf(family.tags),description,shape);
    }
}
}
