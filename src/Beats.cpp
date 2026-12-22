#include "Beats.h"
#include "V2Paths.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace ccd {
namespace {
constexpr int steps=16,ticksPerBeat=960;
constexpr double barLength=4.0;
struct Event {
    double beat;
    float probability;
    uint8 note,velocity,step;
    bool operator==(const Event&)const=default;
};
struct Score {
    std::vector<Event> events;
    double bpm=110;
};
using Pads=std::array<Sound,128>;

int resolve(const var& lane,const Pads& pads){
    int n=(int)lane.getProperty("note",-1);
    auto used=[&](int i){return isPositiveAndBelow(i,128)&&pads[i].name.isNotEmpty();};
    if(used(n))return n;
    auto cat=lane["category"].toString();
    if(cat.isEmpty())return -1;
    auto same=[&](int i){return used(i)&&pads[i].category.equalsIgnoreCase(cat);};
    for(int i:{36,38,42,46})if(same(i))return i;
    for(int i=0;i<128;i++)if(same(i))return i;
    return -1;
}
double number(const var& v,double fallback,double lo,double hi){
    if(!(v.isDouble()||v.isInt()||v.isInt64())||!std::isfinite((double)v))return fallback;
    return jlimit(lo,hi,(double)v);
}
double cell(const var& list,int i,double fallback,double lo,double hi){
    auto* a=list.getArray();
    if(!a||i>=a->size())return fallback;
    return number(a->getReference(i),fallback,lo,hi);
}
// Offsets are fractions of a sixteenth, shared by live playback and SMF export.
std::array<double,17> positions(const var& pattern){
    auto swing=number(pattern["swing"],0,0,.75);
    auto groove=pattern["groove"].toString();
    std::array<double,17> result{};
    for(int i=0;i<=steps;i++){
        double offset=(i&1)?swing:0;
        if(groove=="shuffle"&&(i&1))offset+=1./3.;
        else if(groove=="funk"){
            constexpr double funk[]{0,.10,-.04,.17,0,.08,-.06,.10};
            offset+=funk[i%8];
        }else if(groove=="laidback"&&i>0&&i<steps)offset+=i%4==0?.14:.06;
        result[i]=.25*(i+std::min(.82,offset));
    }
    return result;
}
// Probability is chosen once per step, including every ratchet and note-off.
// Seeking, looping and exporting from bar zero reproduce exactly the same choices.
bool accepted(const Event& e,int64 bar)noexcept{
    if(e.probability>=1.f)return true;
    uint32 x=uint32(bar)*0x9e3779b9u+uint32(e.note)*16u+e.step+1u;
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; x^=x>>16;
    return double(x)<double(e.probability)*4294967296.;
}
MidiMessage message(const Event& e)noexcept{
    return e.velocity?MidiMessage::noteOn(1,e.note,e.velocity):MidiMessage::noteOff(1,e.note);
}
Result error(const char* x){return Result::fail(String::fromUTF8(x));}
}
struct Beats::Impl {
    // Front is owned by render(), back by compile(). The atomic index exchanges
    // exclusive ownership; vectors are created and released only by the UI.
    std::array<Score,3> slots;
    static constexpr int dirty=4;
    int front=0,back=1;
    std::atomic<int> middle{2};
    Score latest;
    bool running=false;
    double expected=0;
    std::array<bool,128> held{};
    void publish(Score next){
        if(latest.events==next.events){latest.bpm=next.bpm;return;}
        latest=next;
        slots[back]=std::move(next);
        back=middle.exchange(back|dirty,std::memory_order_acq_rel)&3;
    }
    bool acquire()noexcept{
        if(!(middle.load(std::memory_order_acquire)&dirty))return false;
        front=middle.exchange(front,std::memory_order_acq_rel)&3;
        return true;
    }
    void silence(MidiBuffer& midi)noexcept{
        for(int i=0;i<128;++i)if(held[i]){
            midi.addEvent(MidiMessage::noteOff(1,i),0);
            held[i]=false;
        }
    }
};
Beats::Beats():impl(std::make_unique<Impl>()){}
Beats::~Beats()=default;
bool Beats::compile(const var& pattern,const Pads& pads){
    auto lanes=pattern["lanes"].getArray();
    if(!lanes||lanes->size()>128)return false;
    auto pos=positions(pattern);
    Score score;score.bpm=number(pattern["bpm"],110,10,999);
    // Keep at most one lane per note; explicit assignments override category
    // fallbacks that would otherwise trigger the same voice twice.
    std::array<const var*,128> targets{};
    for(auto& lane:*lanes){
        if(!lane.isObject()||!lane["velocity"].isArray())return false;
        if((bool)lane["mute"])continue;
        int n=resolve(lane,pads);
        if(n>=0&&(!targets[n]||(int)lane.getProperty("note",-1)==n))targets[n]=&lane;
    }
    for(int note=0;note<128;++note)if(targets[note]){
        auto& lane=*targets[note];
        for(int step=0;step<steps;++step){
            int velocity=roundToInt(cell(lane["velocity"],step,0,0,127));
            float probability=(float)cell(lane["probability"],step,1,0,1);
            if(!velocity||probability<=0)continue;
            int ratchet=roundToInt(cell(lane["ratchet"],step,1,1,8));
            double width=(pos[step+1]-pos[step])/ratchet;
            for(int r=0;r<ratchet;++r){
                double begin=pos[step]+r*width;
                score.events.push_back({begin,probability,(uint8)note,(uint8)velocity,(uint8)step});
                score.events.push_back({begin+.75*width,probability,(uint8)note,0,(uint8)step});
            }
        }
    }
    std::sort(score.events.begin(),score.events.end(),[](const Event& a,const Event& b){
        if(a.beat!=b.beat)return a.beat<b.beat;
        if(bool(a.velocity)!=bool(b.velocity))return !a.velocity;
        return a.note<b.note;
    });
    impl->publish(std::move(score));
    return true;
}
void Beats::render(MidiBuffer& midi,int samples,double sampleRate,double bpm,double ppq,bool playing)noexcept{
    if(samples<=0)return;
    auto& e=*impl;
    bool changed=e.acquire();
    if(!playing||!std::isfinite(sampleRate)||sampleRate<1000||!std::isfinite(bpm)||bpm<=0||
       bpm>2000||!std::isfinite(ppq)||std::abs(ppq)>1.e10){
        if(e.running)e.silence(midi);
        e.running=false;
        return;
    }
    const double delta=bpm/(60.*sampleRate);
    if(changed||(e.running&&std::abs(ppq-e.expected)>.5*delta))e.silence(midi);
    e.expected=ppq+samples*delta;
    e.running=true;
    const auto& events=e.slots[e.front].events;
    if(events.empty())return;
    // Half-open, nearest-frame window. An event rounded to the next block's
    // first sample must be emitted there exactly once.
    double lo=ppq-delta*.5,hi=e.expected-delta*.5;
    for(int64 bar=(int64)std::floor(lo/barLength);bar*barLength<hi;++bar){
        const auto origin=bar*barLength;
        auto it=std::lower_bound(events.begin(),events.end(),lo-origin,
                                  [](const Event& event,double beat){return event.beat<beat;});
        for(;it!=events.end()&&it->beat<hi-origin;++it){
            if(!accepted(*it,bar))continue;
            auto sample=(int)std::floor((origin+it->beat-ppq)/delta+.5);
            midi.addEvent(message(*it),jlimit(0,samples-1,sample));
            e.held[it->note]=it->velocity!=0;
        }
    }
}
Result Beats::exportMidi(File destination,int bars)const{
    if(!paths::exportAllowed(destination))return error("Для экспорта выберите новое имя файла");
    if(!destination.hasFileExtension("mid;midi")||destination.isSymbolicLink())
        return error("Выберите файл .mid или .midi");
    if(bars<1||bars>256)return error("Длина экспорта от 1 до 256 тактов");
    auto& score=impl->latest;
    if(score.events.empty())return error("В ритме нет активных шагов");
    if(score.events.size()*bars>1048576u)return error("Уменьшите число тактов для плотного ритма");
    MidiMessageSequence seq;
    seq.addEvent(MidiMessage::tempoMetaEvent(roundToInt(60000000./score.bpm)));
    seq.addEvent(MidiMessage::timeSignatureMetaEvent(4,4));
    for(int bar=0;bar<bars;++bar)for(auto& x:score.events)if(accepted(x,bar)){
        auto m=message(x);m.setTimeStamp(std::round((bar*barLength+x.beat)*ticksPerBeat));seq.addEvent(m);
    }
    auto end=MidiMessage::endOfTrack();
    end.setTimeStamp(bars*barLength*ticksPerBeat);seq.addEvent(end);
    MidiFile file;file.setTicksPerQuarterNote(ticksPerBeat);file.addTrack(seq);
    MemoryOutputStream stream;
    if(!file.writeTo(stream,0)||!destination.replaceWithData(stream.getData(),stream.getDataSize()))
        return error("Не удалось записать MIDI");
    return Result::ok();
}
}
