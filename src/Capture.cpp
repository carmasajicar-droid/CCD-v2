#include "Capture.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <map>

namespace ccd {
struct Capture::Impl {
    struct Event {
        double beat;
        int note,velocity,channel;
    };
    // Low byte: requested number of bars. Upper bits: monotonically increasing
    // request ID. The audio thread owns all data until it publishes that ID,
    // and may reuse it only once the UI has explicitly advanced the request.
    using Token=uint64_t;
    static_assert(std::atomic<Token>::is_always_lock_free);
    std::atomic<Token> request{0},complete{0};
    Token current=0;
    void command(int bars){
        request.store(((request.load()>>8)+1)*256+bars);
    }
    Event events[65536];
    ClipTempo tempo[4096];
    int count=0,tempoCount=0;
    bool started=false,overflow=false;
    double start=0,end=0,expected=0,bar=4;
    void finish(double beat) noexcept {
        end=std::min(end,beat);
        complete.store(current,std::memory_order_release);
    }
};
Capture::Capture():impl(std::make_unique<Impl>()){}
Capture::~Capture()=default;
void Capture::arm(int bars){impl->command(std::clamp(bars,1,128));}
void Capture::cancel(){impl->command(0);}
bool Capture::ready()const noexcept{
    auto id=impl->request.load();return (id&255)&&impl->complete.load()==id;
}
bool Capture::active()const noexcept{
    auto id=impl->request.load();return (id&255)&&impl->complete.load()!=id;
}
void Capture::process(const juce::MidiBuffer& midi,int samples,double rate,double bpm,
                      double ppq,bool playing,double barLength,double barStart)noexcept{
    auto& p=*impl;
    const auto id=p.request.load();
    if(!(id&255)||id==p.complete.load())return;
    if(id!=p.current){
        p.current=id;p.count=p.tempoCount=0;p.started=p.overflow=false;
    }
    if(!playing||!std::isfinite(rate)||rate<1000||rate>1000000||!std::isfinite(bpm)||
        bpm<.01||bpm>2000||!std::isfinite(ppq)||std::abs(ppq)>1.e10){
        if(p.started)p.finish(p.expected);
        return;
    }
    if(samples<=0)return;
    const double step=bpm/(60.*rate),next=ppq+samples*step;
    if(!p.started){
        p.bar=std::isfinite(barLength)&&barLength>=.125&&barLength<=128?barLength:4;
        if(!std::isfinite(barStart)||std::abs(barStart)>1.e10)barStart=0;
        p.start=barStart+std::ceil((ppq-barStart-.5*step)/p.bar)*p.bar;
        if(next<=p.start+.5*step)return;
        p.started=true;p.end=p.start+(id&255)*p.bar;
    }else if(std::abs(ppq-p.expected)>.5*step){
        p.finish(p.expected);return;
    }
    if(p.tempoCount==0){
        p.tempo[p.tempoCount++]={0,0,bpm};
    }else if(std::abs(p.tempo[p.tempoCount-1].bpm-bpm)>.0001){
        if(p.tempoCount>=(int)std::size(p.tempo)){p.overflow=true;p.finish(ppq);return;}
        auto t=p.tempo[p.tempoCount-1];
        double now=ppq-p.start;
        p.tempo[p.tempoCount++]={now,t.seconds+(now-t.beat)*60./t.bpm,bpm};
    }
    for(auto m:midi){
        if(m.numBytes<3||m.samplePosition<0||m.samplePosition>=samples)continue;
        int type=m.data[0]&240;
        if(type!=144&&type!=128)continue;
        auto beat=ppq+m.samplePosition*step;
        if(beat<p.start-.5*step||beat>=p.end-.5*step)continue;
        if(p.count>=(int)std::size(p.events)){p.overflow=true;p.finish(beat);return;}
        p.events[p.count++]={std::max(0.,beat-p.start),m.data[1]&127,
                             type==144?(m.data[2]&127):0,(m.data[0]&15)+1};
    }
    p.expected=next;
    if(next>=p.end-.5*step)p.finish(p.end);
}
Result Capture::take(MidiClip& dest){
    auto error=[](const char* text){return Result::fail(String::fromUTF8(text));};
    if(!ready())return error("Запись ещё не завершена");
    auto& p=*impl;
    if(p.overflow){cancel();return error("Слишком много MIDI-событий в записи");}
    if(!p.count){cancel();return error("За время записи не поступило ни одной ноты");}
    MidiClip clip;
    clip.name=String::fromUTF8("Запись MIDI");clip.tracks.push_back(clip.name);
    clip.endBeat=p.end-p.start;
    int d=4;
    while(d<128&&std::abs(p.bar*d*.25-std::round(p.bar*d*.25))>1.e-6)d*=2;
    clip.meters.front()={0,std::clamp((int)std::lround(p.bar*d*.25),1,255),d};
    clip.tempos.assign(p.tempo,p.tempo+p.tempoCount);
    clip.ppq=9600;
    std::map<int,std::deque<size_t>> pending;
    for(int i=0;i<p.count;i++){
        auto& e=p.events[i];
        auto& q=pending[e.note+128*(e.channel-1)];
        if(e.velocity){
            q.push_back(clip.hits.size());
            clip.hits.push_back({e.beat,clip.endBeat-e.beat,e.note,e.velocity,e.channel,0});
        }else if(!q.empty()){
            auto& hit=clip.hits[q.front()];q.pop_front();
            hit.length=std::min(hit.length,std::max(1./clip.ppq,e.beat-hit.beat));
        }
    }
    cancel();
    if(clip.hits.empty())return error("За время записи не поступило ни одной ноты");
    dest=std::move(clip);return Result::ok();
}
}
