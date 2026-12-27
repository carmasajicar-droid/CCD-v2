#include "ClipPlayer.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace ccd {
namespace {
struct ClipEvent {
    double time;
    int note,velocity,channel;
    bool operator==(const ClipEvent&) const=default;
};
struct ClipSchedule {
    std::vector<ClipEvent> events;
    double duration=0,bar=4;
    bool fileTempo=false,barSync=false;
    bool operator==(const ClipSchedule&) const=default;
};
double jitter(unsigned int index){
    // Stable across real-time playback, seeks, offline bounce, block sizes.
    unsigned int x=index+0x9e3779b9u;
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
    return double(x)/2147483648.-1.;
}
}
struct ClipPlayer::Impl {
    // One writer, one reader. A published schedule stays alive until the
    // audio thread releases it; vector storage is reclaimed by the writer.
    std::array<ClipSchedule,3> slots;
    ClipSchedule latest;
    int front=0,back=1;
    std::atomic<int> middle{2};
    void publish(ClipSchedule next){
        if(latest==next)return;
        latest=next;
        slots[back]=std::move(next);
        back=middle.exchange(back|4)&3;
    }
    bool acquire()noexcept{
        if(!(middle.load()&4))return false;
        front=middle.exchange(front)&3;
        return true;
    }
    double position=-1.;
    bool running=false,waiting=false;
    double expected=0,clock=0,anchor=0;
    std::array<int,128> held{};
    void silence(MidiBuffer& midi,int offset=0)noexcept{
        for(int i=0;i<128;i++)if(held[i]){
            midi.addEvent(MidiMessage::noteOff(held[i],i),offset);held[i]=0;
        }
    }
};
ClipPlayer::ClipPlayer():impl(std::make_unique<Impl>()){}
ClipPlayer::~ClipPlayer()=default;
double ClipPlayer::loopPosition() const noexcept{return impl->position;}
MidiClip processedClip(const MidiClip& clip,const ClipOptions& opts,const RoleConfig& config){
    MidiClip out;
    if(clip.hits.empty()||!std::isfinite(clip.endBeat)||clip.endBeat<=0){
        return out;
    }
    double start=std::isfinite(opts.start)?std::clamp(opts.start,0.,clip.endBeat):0.;
    double end=std::isfinite(opts.end)&&opts.end>0?std::min(opts.end,clip.endBeat):clip.endBeat;
    if(end<=start)return out;
    out.ppq=clip.ppq;out.tracks=clip.tracks;out.name=clip.name;
    out.endBeat=end-start;out.pitched=clip.pitched;
    out.tempos.front().bpm=clip.bpmAt(start);
    auto seconds=clip.secondsAt(start);
    for(auto t:clip.tempos)if(t.beat>start&&t.beat<end)
        out.tempos.push_back({t.beat-start,t.seconds-seconds,t.bpm});
    for(auto m:clip.meters){
        if(m.beat<=start)out.meters.front()={0,m.numerator,m.denominator};
        else if(m.beat<end)out.meters.push_back({m.beat-start,m.numerator,m.denominator});
    }
    bool solo=std::any_of(opts.solo.begin(),opts.solo.end(),[](bool b){return b;});
    auto human=std::isfinite(opts.humanize)?std::clamp(opts.humanize,0.,.1):0.;
    out.hits.reserve(clip.hits.size());
    for(size_t i=0;i<clip.hits.size();i++){
        const auto& hit=clip.hits[i];
        if(!clip.accepts(hit)||!isPositiveAndBelow(hit.note,128)||hit.velocity<=0||
           !(hit.beat>=start&&hit.beat<end)||!(hit.length>0))continue;
        int role=config.enabled?mappedRole(config,hit.note):hit.note;
        if(!isPositiveAndBelow(role,128)||opts.mute[role]||(solo&&!opts.solo[role]))continue;
        auto beat=hit.beat;
        if(std::isfinite(opts.quantize)&&opts.quantize>=.000001)
            beat=start+std::round((beat-start)/opts.quantize)*opts.quantize;
        beat+=human*jitter((unsigned int)i);
        // Keep the last upstroke in the selected region after rounding.
        if(beat>=end)beat=end-std::min({hit.length,end-start,1./960.});
        beat=std::max(start,beat);
        out.hits.push_back({beat-start,std::min(hit.length,end-beat),hit.note,
                            hit.velocity,hit.channel,hit.track});
    }
    return out;
}
void ClipPlayer::compile(const MidiClip& clip,const ClipOptions& opts,const RoleConfig& config){
    auto region=processedClip(clip,opts,config);
    if(region.hits.empty()){impl->publish({});return;}
    ClipSchedule score;
    score.fileTempo=opts.fileTempo;score.barSync=opts.barSync;
    score.bar=region.barAt(0);
    auto time=[&](double beat){return opts.fileTempo?region.secondsAt(beat):beat;};
    score.duration=time(region.endBeat);
    if(!std::isfinite(score.duration)||score.duration<=0){impl->publish({});return;}
    score.events.reserve(region.hits.size()*2);
    for(const auto& hit:region.hits){
        auto begin=time(hit.beat),finish=time(std::min(region.endBeat,hit.beat+hit.length));
        if(!std::isfinite(begin)||!std::isfinite(finish)||finish<=begin)continue;
        int channel=std::clamp(hit.channel,1,16);
        score.events.push_back({begin,hit.note,std::min(hit.velocity,127),channel});
        score.events.push_back({finish,hit.note,0,channel});
    }
    std::stable_sort(score.events.begin(),score.events.end(),[](const auto& a,const auto& b){
        return a.time!=b.time?a.time<b.time:bool(a.velocity)<bool(b.velocity);
    });
    impl->publish(std::move(score));
}
void ClipPlayer::render(MidiBuffer& midi,int samples,double rate,double bpm,double ppq,
                        bool playing,double hostBarLength,double hostBarStart)noexcept{
    if(samples<=0)return;
    auto& e=*impl;
    e.position=-1.;
    const bool changed=e.acquire();
    const auto& score=e.slots[e.front];
    if(!playing||score.events.empty()||!std::isfinite(rate)||rate<1000||rate>1000000||
       !std::isfinite(bpm)||bpm<.01||bpm>2000||!std::isfinite(ppq)||std::abs(ppq)>1.e10){
        if(e.running)e.silence(midi);
        e.running=false;return;
    }
    const double db=bpm/(60.*rate),step=score.fileTempo?1./rate:db;
    const bool reset=changed||!e.running||std::abs(ppq-e.expected)>.5*db;
    if(reset){
        e.silence(midi);e.waiting=score.barSync;
        if(score.barSync){
            bool host=std::isfinite(hostBarLength)&&hostBarLength>.001&&std::isfinite(hostBarStart);
            double bar=host?hostBarLength:score.bar;
            if(!std::isfinite(bar)||bar<.001)bar=4;
            double first=host?hostBarStart:0.;
            e.anchor=first+std::ceil((ppq-first-.5*db)/bar)*bar;
        }else e.anchor=0;
        e.clock=(ppq-e.anchor)*(score.fileTempo?60./bpm:1.);
    }
    e.running=true;e.expected=ppq+samples*db;
    if(!score.fileTempo||e.waiting)e.clock=(ppq-e.anchor)*(score.fileTempo?60./bpm:1.);
    const double now=e.clock;
    e.clock+=samples*step;
    const double lo=now-.5*step,hi=e.clock-.5*step;
    const double duration=score.duration;
    if(e.waiting&&hi<=0)return;
    e.position=now-duration*std::floor(now/duration);
    // At a loop seam emit the preceding note-offs before beat zero.
    double cycle=std::floor(lo/duration)-1;
    if(e.waiting)cycle=std::max(0.,cycle);
    e.waiting=false;
    // Bound even adversarially tiny loops and huge simultaneous chords.
    int budget=8192;
    for(int loops=0;loops<8192;++loops,cycle+=1.){
        double base=cycle*duration;
        if(base>=hi)return;
        if(base+duration<lo)continue;
        auto it=std::lower_bound(score.events.begin(),score.events.end(),lo-base,
                                  [](auto& v,double t){return v.time<t;});
        for(;it!=score.events.end()&&it->time<hi-base;++it){
            if(--budget<=0){e.silence(midi,samples-1);return;}
            if(!it->velocity&&!e.held[it->note])continue;
            int pos=std::clamp((int)std::floor((base+it->time-now)/step+.5),0,samples-1);
            if(it->velocity){
                midi.addEvent(MidiMessage::noteOn(it->channel,it->note,(uint8)it->velocity),pos);
                e.held[it->note]=it->channel;
            }else{
                midi.addEvent(MidiMessage::noteOff(it->channel,it->note),pos);
                e.held[it->note]=0;
            }
        }
    }
    e.silence(midi,samples-1);
}
}
