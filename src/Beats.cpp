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
struct Lane {
    int note=0,period=16,shift=0;
    struct Cell {float chance=0;uint8 velocity=0,ratchet=1;bool operator==(const Cell&)const=default;};
    std::array<Cell,64> data{};
    bool operator==(const Lane&)const=default;
};
struct Part {
    int length=16;
    std::vector<Lane> lanes;
    bool operator==(const Part&)const=default;
};
struct Score {
    std::vector<Part> parts;
    int length=0;
    std::array<double,17> pos{};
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
        if(latest.parts==next.parts&&latest.pos==next.pos){latest.bpm=next.bpm;return;}
        latest=next;
        slots[back]=std::move(next);
        back=middle.exchange(back|dirty,std::memory_order_acq_rel)&3;
    }
    bool acquire()noexcept{
        if(!(middle.load(std::memory_order_acquire)&dirty))return false;
        front=middle.exchange(front,std::memory_order_acq_rel)&3;
        return true;
    }
    void silence(MidiBuffer& midi,int offset=0)noexcept{
        for(int i=0;i<128;++i)if(held[i]){
            midi.addEvent(MidiMessage::noteOff(1,i),offset);
            held[i]=false;
        }
    }
};
Beats::Beats():impl(std::make_unique<Impl>()){}
Beats::~Beats()=default;
bool Beats::compile(const var& pattern,const Pads& pads){
    Score score;score.bpm=number(pattern["bpm"],110,10,999);
    score.pos=positions(pattern);
    auto append=[&](const var& item){
    auto lanes=item["lanes"].getArray();
    if(!lanes||lanes->size()>128)return false;
    Part part;
    part.length=16*jlimit(1,4,int(number(item["steps"],16,16,64))/16);
    score.length+=part.length;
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
        Lane line;line.note=note;
        line.period=int(number(lane["period"],0,0,part.length));
        if(!line.period)line.period=part.length;
        line.shift=int(number(lane["shift"],0,-63,63));
        for(int i=0;i<line.period;++i){
            auto& cellData=line.data[i];
            cellData.velocity=uint8(roundToInt(cell(lane["velocity"],i,0,0,127)));
            cellData.chance=float(cell(lane["probability"],i,1,0,1));
            cellData.ratchet=uint8(roundToInt(cell(lane["ratchet"],i,1,1,8)));
        }
        part.lanes.push_back(line);
    }
    score.parts.push_back(std::move(part));
    return true;
    };
    if(!append(pattern))return false;
    if(auto* chain=pattern["chain"].getArray()){
        if(chain->size()>15)return false;
        for(auto& child:*chain)if(!append(child))return false;
    }
    impl->publish(std::move(score));
    return true;
}
// Enumerate only cells whose grooved interval intersects this request.
// A lone pattern lets odd lane periods drift across its loop. Chain entries
// restart their own lanes on entry. PPQ seeking is independent of block size.
template<typename Emit>
static void visitScore(const Score& score,double lo,double hi,Emit emit){
    if(score.length<=0)return;
    for(int64 tick=int64(std::floor(lo*4))-1;tick<=int64(std::floor(hi*4))+1;++tick){
        const auto bar=int64(std::floor(tick/16.));
        int step=int(tick-16*bar);
        double start=bar*barLength+score.pos[step],end=bar*barLength+score.pos[step+1];
        if(start>=hi||end<=lo)continue;
        int local=int((tick%score.length+score.length)%score.length);
        for(const auto& part:score.parts){
            if(local>=part.length){local-=part.length;continue;}
            for(const auto& lane:part.lanes){
                auto phase=(score.parts.size()==1?tick:local)-lane.shift;
                const auto& c=lane.data[(phase%lane.period+lane.period)%lane.period];
                if(!c.velocity||c.chance<=0)continue;
                Event e{0,c.chance,uint8(lane.note),c.velocity,uint8(step)};
                if(!accepted(e,bar))continue;
                const auto width=(end-start)/c.ratchet;
                for(int r=0;r<c.ratchet;++r){
                    e.beat=start+r*width;e.velocity=c.velocity;
                    if(e.beat>=lo&&e.beat<hi&&!emit(e))return;
                    e.beat+=.75*width;e.velocity=0;
                    if(e.beat>=lo&&e.beat<hi&&!emit(e))return;
                }
            }
            break;
        }
    }
}
int Beats::cursor(double ppq)const noexcept{
    int len=impl->slots[impl->front].length;
    if(len<=0)return 0;
    auto tick=int64(std::floor(4*ppq));
    return int((tick%len+len)%len);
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
    // The processor reserves 512 KiB. Bound even oversized offline blocks
    // and pathological tempos, leaving room for all outstanding note-offs.
    int budget=48000;
    visitScore(e.slots[e.front],ppq-delta*.5,e.expected-delta*.5,[&](const Event& ev){
        if(--budget<=0){e.silence(midi,samples-1);return false;}
        auto sample=int(std::floor((ev.beat-ppq)/delta+.5));
        midi.addEvent(message(ev),jlimit(0,samples-1,sample));
        e.held[ev.note]=ev.velocity!=0;
        return true;
    });
}
Result Beats::exportMidi(File destination,int bars)const{
    if(!paths::exportAllowed(destination))return error("Choose a new file name for export");
    if(!destination.hasFileExtension("mid;midi")||destination.isSymbolicLink())
        return error("Select a .mid or .midi file");
    if(bars<1||bars>256)return error("Export length must be 1–256 bars");
    auto& score=impl->latest;
    MidiMessageSequence seq;
    seq.addEvent(MidiMessage::tempoMetaEvent(roundToInt(60000000./score.bpm)));
    seq.addEvent(MidiMessage::timeSignatureMetaEvent(4,4));
    int count=0;
    visitScore(score,0.,bars*barLength,[&](const Event& e){
        if(++count>1048576)return false;
        auto m=message(e);m.setTimeStamp(std::round(e.beat*ticksPerBeat));seq.addEvent(m);
        return true;
    });
    if(!count)return error("This pattern has no active steps");
    if(count>1048576)return error("Reduce the export length for this dense pattern");
    auto end=MidiMessage::endOfTrack();
    end.setTimeStamp(bars*barLength*ticksPerBeat);seq.addEvent(end);
    MidiFile file;file.setTicksPerQuarterNote(ticksPerBeat);file.addTrack(seq);
    MemoryOutputStream stream;
    if(!file.writeTo(stream,0)||!destination.replaceWithData(stream.getData(),stream.getDataSize()))
        return error("Could not write MIDI file");
    return Result::ok();
}
}
