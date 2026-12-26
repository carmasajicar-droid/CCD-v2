#include "Roles.h"
#include <algorithm>
#include <bitset>
#include <cmath>

namespace ccd {
namespace {
constexpr int rim=88,snap=89,perc=90,other=91,pitched=92;
constexpr const char* names[]={
    "Высокий резонанс","Шлепок","Скретч вперёд","Скретч назад","Палочки","Щелчок","Метроном","Звонок метронома",
    "Бочка 2","Бочка 1","Боковой удар","Малый","Хлопок","Электронный малый",
    "Напольный том низ.","Закрытый хэт","Напольный том выс.","Хэт педалью","Том низкий","Открытый хэт",
    "Том средне-низкий","Том средне-высокий","Крэш 1","Том высокий","Райд 1","Чайна","Купол райда",
    "Бубен","Сплэш","Ковбелл","Крэш 2","Вибраслэп","Райд 2","Бонго высокий","Бонго низкий",
    "Конга закрытая","Конга открытая","Конга низкая","Тимбал высокий","Тимбал низкий",
    "Агого высокий","Агого низкий","Кабаса","Маракасы","Свисток короткий","Свисток длинный",
    "Гуиро короткий","Гуиро длинный","Клавес","Коробочка выс.","Коробочка низ.","Куика закрытая",
    "Куика открытая","Треугольник закр.","Треугольник откр.","Шейкер","Бубенцы","Колокольчики",
    "Кастаньеты","Сурдо закрытый","Сурдо открытый","Обод","Щелчок пальцами","Перкуссия","Прочее","Мелодический"
};
static_assert(std::size(names)==pitched-27+1);
constexpr int toms[]={41,43,45,47,48,50};
// Four rows of four pads, ascending from MIDI note 36.
constexpr int rack[]={36,38,42,46,39,37,44,40,41,45,47,50,49,51,54,56};
bool valid(int r){return r>=27&&r<=pitched;}
int tomIndex(int r){
    for(int i=0;i<6;i++)if(toms[i]==r)return i;
    return -1;
}
int chokeFor(int r){
    switch(r){
        case 42:case 44:case 46:return 128;
        case 62:case 63:return 129;
        case 78:case 79:return 130;
        case 80:case 81:return 131;
        case 86:case 87:return 132;
        default:return 0;
    }
}
// Refine broad v1 categories without modifying the sample index.
int infer(const Sound& s){
    auto c=s.category;
    auto n=s.name.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789");
    auto has=[&](const char* x){return n.contains(x);};
    if(c.isEmpty()||c=="Other")c=classify(s.name);
    if(c=="Pitched"||c=="Bass"||c=="Pad"||c=="Lead"||c=="Synth")return pitched;
    bool two=n.getTrailingIntValue()==2;
    bool mute=has("mute")||has("clos")||has("damp");
    bool low=has("low")||n.endsWith("lo")||n.startsWith("lo")||s.name.endsWithIgnoreCase(" L")||has("congl");
    if(c=="Kick")return two?35:36;
    if(c=="Snare")return has("elec")||has("esd")||two?40:38;
    if(c=="Rim")return has("stick")||has("side")?37:rim;
    if(c=="Clap")return 39;
    if(c=="Snap")return snap;
    if(c.endsWith("Hat")||c=="Hats"){
        if(c=="PedalHat"||has("ped")||has("phh"))return 44;
        return c=="OpenHat"||has("open")?46:42;
    }
    if(c.endsWith("Tom")||c=="Toms"){
        if(has("floor"))return has("hi")?43:41;
        if(has("mid"))return has("hi")?48:47;
        return c=="HighTom"||has("hi")?50:c=="LowTom"||low?45:47;
    }
    if(c=="Cymbal"||c=="Crash"||c=="Ride"){
        if(has("china")||has("chinese"))return 52;
        if(has("splash"))return 55;
        if(has("bell"))return 53;
        if(c=="Ride"||has("ride")||n.startsWith("rd"))return two?59:51;
        return two?57:49;
    }
    if(c=="Tambourine")return 54;
    if(c=="Cowbell")return 56;
    if(c=="Bongo")return low?61:60;
    if(c=="Conga")return mute||has("congm")?62:low||has("tumba")?64:63;
    if(c=="Maracas")return 70;
    if(c=="Clave")return 75;
    if(c=="Shaker")return 82;
    if(has("vibraslap"))return 58;
    if(has("timbal"))return low?66:65;
    if(has("agogo"))return low?68:67;
    if(has("cabasa"))return 69;
    if(has("whistle"))return has("long")?72:71;
    if(has("guiro")||has("guira"))return has("long")?74:73;
    if(has("woodblock")||has("wblock"))return low?77:76;
    if(has("cuica"))return mute?78:79;
    if(has("triangle"))return mute?80:81;
    if(has("jingle"))return 83;
    if(has("belltree"))return 84;
    if(has("castanet"))return 85;
    if(has("surdo"))return mute?86:87;
    if(has("highq"))return 27;
    if(has("slap"))return 28;
    if(has("scratch"))return has("pull")?30:29;
    if(has("sticks"))return 31;
    if(has("squareclick"))return 32;
    if(has("metronome"))return has("bell")?34:33;
    return c=="Perc"?perc:other;
}
}
int inferRole(const Sound& sound){return infer(sound);}
RoleConfig::RoleConfig(){
    custom.fill(-1);slots.fill(-1);fallback.fill(-1);
    for(int i=35;i<=81;i++)custom[i]=i;
    fallback[35]=36;fallback[36]=35;
    fallback[40]=38;fallback[37]=rim;fallback[rim]=38;
    fallback[39]=snap;fallback[snap]=38;
    fallback[44]=42;fallback[46]=42;
    fallback[57]=49;fallback[59]=51;fallback[53]=51;fallback[52]=49;fallback[55]=49;
}
String roleName(int role){
    return valid(role)?String::fromUTF8(names[role-27]):String();
}
int mappedRole(const RoleConfig& c,int n){
    if(n<0||n>127)return -1;
    switch(c.map){
        case 0:return n>=35&&n<=81?n:-1;
        case 1:return n>=27&&n<=87?n:-1;
        case 2:return n>=36&&n<=51?rack[n-36]:-1;
        case 3:return valid(c.custom[n])?c.custom[n]:-1;
        default:return -1;
    }
}
int detectRoleMap(const std::array<int,128>& hits){
    // Ambiguous GM / GM2 clips stay GM. Prefer C1 only on clear 4x4 evidence.
    for(int n=27;n<=87;n++)if((n<35||n>81)&&hits[n]>0)return 1;
    for(int n=35;n<=81;n++)if((n<36||n>51)&&hits[n]>0)return 0;
    if(hits[36]>0&&hits[37]>0&&hits[38]>hits[37]&&hits[42]==0&&hits[46]==0)return 2;
    return 0;
}
RoleTable buildRoles(const RoleConfig& c,const std::array<Sound,128>& sounds){
    std::array<int,128> pick;pick.fill(-1);
    auto present=[&](int i){return i>=0&&i<128&&sounds[i].name.isNotEmpty();};
    for(int i=0;i<128;i++)if(present(i)){
        auto r=infer(sounds[i]);
        if(pick[r]<0||i==r)pick[r]=i;
    }
    for(int r=27;r<=pitched;r++)if(present(c.slots[r]))pick[r]=c.slots[r];
    return resolveRoles(c,pick);
}
RoleTable resolveRoles(const RoleConfig& c,const std::array<int,128>& pick){
    RoleTable table;
    for(int r=27;r<=pitched;r++){
        auto& dst=table.roles[r];dst.role=r;
        std::bitset<128> seen;
        for(int k=r;valid(k)&&!seen.test(k);k=c.fallback[k]){
            seen.set(k);
            int use=k;
            int index=tomIndex(k);
            if(pick[k]<0&&index>=0&&c.pitchToms&&c.fallback[k]==-1){
                int distance=6;
                for(int j=0;j<6;j++){
                    int d=std::abs(index-j);
                    if(pick[toms[j]]<0||d>=distance)continue;
                    distance=d;use=toms[j];
                    dst.semitones=(index-j)*std::clamp(std::isfinite(c.tomStep)?c.tomStep:2.f,0.f,12.f);
                }
            }
            if(pick[use]<0)continue;
            dst.used=use;dst.pad=pick[use];
            dst.choke=chokeFor(r)?chokeFor(r):chokeFor(use);
            if((r==37||r==rim)&&use==38)dst.gain=.45f;
            break;
        }
    }
    for(int n=0;n<128;n++){
        const int r=mappedRole(c,n);
        if(valid(r))table.notes[n]=table.roles[r];
    }
    return table;
}
String roleWarning(const RoleRoute& route){
    if(!valid(route.role))return String::fromUTF8("Нота вне карты");
    if(route.used==route.role&&route.pad>=0)return {};
    String msg=String::fromUTF8("Нет «")+roleName(route.role)+String::fromUTF8("»");
    if(route.pad<0)return msg+String::fromUTF8(" · не назначено");
    msg+=String::fromUTF8(" → ")+roleName(route.used);
    if(route.gain<1)msg+=String::fromUTF8(" (тише)");
    if(route.semitones!=0)msg+=(route.semitones>0?" (+":" (")+String(route.semitones,1)+String::fromUTF8(" пт.)");
    return msg;
}
}
