#include "MidiClip.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <map>
#include <limits>

namespace ccd {
namespace {
constexpr int maxHits=200000, maxEvents=1000000, maxChanges=32768;
constexpr double maxBeat=1000000;
constexpr size_t maxBytes=8*1024*1024;
void check(bool valid,const char* why="Invalid MIDI file"){
    if(!valid)throw why;
}
struct Reader {
    const uint8_t* bytes;
    size_t left;
    Reader take(size_t n){
        check(n<=left,"Truncated MIDI chunk");
        Reader part{bytes,n}; bytes+=n;left-=n;return part;
    }
    int byte(){return *take(1).bytes;}
    int data(){int v=byte();check(v<128);return v;}
    uint32_t integer(int n){
        uint32_t value=0;
        while(n--)value=(value<<8)|byte();
        return value;
    }
    uint32_t vlq(){
        uint32_t value=0;
        for(int i=0;i<4;i++){
            int b=byte();value=(value<<7)|(b&127);
            if(b<128)return value;
        }
        throw "Invalid MIDI variable-length value";
    }
};
template<class T,class F>
T previous(const std::vector<T>& list,double time,F get){
    auto it=std::upper_bound(list.begin(),list.end(),time,
        [&](double v,const T& t){return v<get(t);});
    return it==list.begin()?T{}:*std::prev(it);
}
ClipTempo current(const MidiClip& c,double beat){
    return previous(c.tempos,beat,[](const auto& t){return t.beat;});
}
struct Parser {
    MidiClip clip;
    double fpsTicks=0;
    int eventCount=0,changes=0;
    std::map<int64_t,int> tempo;
    std::map<int64_t,ClipMeter> meter;
    double endTick=0;
    // Hit times remain ticks until tempo changes from all tracks are known.
    void readTrack(Reader r,int track){
        int running=0;
        int64_t tick=0;
        std::array<int,2048> first{},last{};
        std::vector<int> next;
        const int base=(int)clip.hits.size();
        bool ended=false;
        while(r.left){
            check(++eventCount<=maxEvents,"Too many MIDI events");
            tick+=r.vlq();
            int status=r.byte();
            if(status<128){
                check(running!=0,"Missing MIDI status byte");
                --r.bytes;++r.left;status=running;
            }
            running=status<240?status:0;
            if(status==0xff){
                int type=r.data();
                auto body=r.take(r.vlq());
                if(type==0x2f){
                    check(body.left==0);ended=true;break;
                }
                if(type==3&&body.left&&body.left<=255){
                    auto p=(const char*)body.bytes;
                    if(juce::CharPointer_UTF8::isValidString(p,(int)body.left))
                        clip.tracks[track]=String::fromUTF8(p,(int)body.left).trim();
                }
                if(type==0x51||type==0x58)
                    check(++changes<=maxChanges,"Too many tempo or time signature changes");
                if(type==0x51){
                    check(body.left==3);
                    int us=(int)body.integer(3);
                    check(us>0,"Invalid MIDI tempo");tempo[tick]=us;
                }
                if(type==0x58){
                    check(body.left==4);
                    int n=body.byte(),d=body.byte();
                    check(n>0&&d<=10,"Invalid MIDI time signature");
                    meter[tick]={0,n,1<<d};
                }
                continue;
            }
            if(status==0xf0||status==0xf7){r.take(r.vlq());continue;}
            check(status<240,"Unknown MIDI status byte");
            int op=status>>4,ch=status&15;
            int a=r.data(),b=op==12||op==13?0:r.data();
            int key=128*ch+a;
            if(op==9&&b){
                check(clip.hits.size()<maxHits,"Too many MIDI notes");
                clip.hits.push_back({double(tick),0,a,b,ch+1,track});
                next.push_back(0);
                int id=(int)next.size();
                if(first[key])next[last[key]-1]=id;
                else first[key]=id;
                last[key]=id;
            }else if((op==8||op==9)&&first[key]){
                int id=first[key]-1;
                auto& hit=clip.hits[base+id];
                hit.length=std::max(1.,double(tick)-hit.beat);
                first[key]=next[id];
            }
        }
        check(ended,"Missing End of Track event");
        for(size_t i=base;i<clip.hits.size();i++){
            auto& h=clip.hits[i];
            if(h.length==0)h.length=std::max(1.,double(tick)-h.beat);
        }
        endTick=std::max(endTick,double(tick));
    }
    double position(double tick)const{
        return fpsTicks?clip.beatAt(tick/fpsTicks):tick/clip.ppq;
    }
    void timing(){
        for(auto [tick,us]:tempo){
            double beat=position((double)tick);
            ClipTempo t{beat,fpsTicks?tick/fpsTicks:clip.secondsAt(beat),60000000./us};
            if(!tick)clip.tempos.front()=t;
            else clip.tempos.push_back(t);
        }
        for(auto [tick,m]:meter){
            m.beat=position((double)tick);
            if(!tick)clip.meters.front()=m;
            else clip.meters.push_back(m);
        }
        clip.endBeat=position(endTick);
        for(auto& h:clip.hits){
            double end=position(h.beat+h.length);
            h.beat=position(h.beat);h.length=end-h.beat;
            clip.endBeat=std::max(clip.endBeat,end);
        }
        check(clip.endBeat>0&&clip.endBeat<=maxBeat,"MIDI file is too long");
        std::stable_sort(clip.hits.begin(),clip.hits.end(),[](auto& a,auto& b){return a.beat<b.beat;});
    }
    void select(){
        struct Stats {
            int count=0,core=0,inRange=0,shortHits=0;
            std::bitset<128> notes;
        };
        std::map<std::pair<int,int>,Stats> scores;
        for(auto& h:clip.hits){
            if(h.channel==10){clip.channel=10;return;} // keep split drum tracks
            auto& s=scores[{h.track,h.channel}];
            ++s.count;s.notes.set(h.note);
            s.core+=(h.note>=35&&h.note<=40)||h.note==42||h.note==44||h.note==46;
            s.inRange+=h.note>=35&&h.note<=81;
            s.shortHits+=h.length<=.28;
        }
        double best=-1;
        for(auto& [key,s]:scores){
            auto title=clip.tracks[key.first];
            bool named=title.containsIgnoreCase("drum")||title.containsIgnoreCase("perc")
                       ||title.containsIgnoreCase("beat")||title.containsIgnoreCase(String::fromUTF8("удар"));
            double score=(4.*s.core+s.inRange+s.shortHits)/s.count+std::log1p(s.count)*.2+(named?5:0);
            if(score<=best)continue;
            best=score;clip.track=key.first;clip.channel=key.second;
            clip.pitched=!named&&(s.inRange*2<s.count||
                 (s.core*4<s.count&&(s.shortHits*2<s.count||s.notes.count()>4))||
                 (s.shortHits*4<s.count&&s.notes.count()>=5));
        }
    }
    void parse(Reader file){
        check(file.integer(4)==0x4d546864,"Missing MThd header");
        auto header=file.take(file.integer(4));
        int type=header.integer(2),n=header.integer(2),division=header.integer(2);
        check(type==0||type==1,"Only Type 0 and Type 1 MIDI files are supported");
        check(n>0&&n<=512&&(type||n==1),"Invalid track count");
        if(division&0x8000){
            int fps=256-(division>>8),ticks=division&255;
            check((fps==24||fps==25||fps==29||fps==30)&&ticks,"Invalid SMPTE time division");
            fpsTicks=(fps==29?30000./1001:fps)*ticks;
        }else{
            check(division>0,"Invalid PPQ resolution");clip.ppq=division;
        }
        clip.tracks.resize(n);
        for(int i=0;i<n;){
            auto typeId=file.integer(4);auto chunk=file.take(file.integer(4));
            if(typeId==0x4d54726b)readTrack(chunk,i++);
        }
        check(!clip.hits.empty(),"No MIDI notes found");
        timing();select();
    }
};
}
double MidiClip::bpmAt(double beat)const{return current(*this,beat).bpm;}
double MidiClip::barAt(double beat)const{
    auto m=previous(meters,beat,[](auto& v){return v.beat;});
    return 4.*m.numerator/m.denominator;
}
double MidiClip::secondsAt(double beat)const{
    auto t=current(*this,beat);return t.seconds+(beat-t.beat)*60./t.bpm;
}
double MidiClip::beatAt(double sec)const{
    auto t=previous(tempos,sec,[](auto& v){return v.seconds;});
    return t.beat+(sec-t.seconds)*t.bpm/60.;
}
namespace {
bool validHit(const ClipHit& h,int tracks){
    return std::isfinite(h.beat)&&std::isfinite(h.length)&&h.beat>=0&&h.length>0&&
           h.beat+h.length<=maxBeat&&h.note>=0&&h.note<128&&h.velocity>0&&h.velocity<128&&
           h.track>=0&&h.track<tracks&&h.channel>0&&h.channel<=16;
}
}
int MidiClip::editHit(int index,const ClipHit* value){
    if(index< -1||index>=(int)hits.size()||(index==-1&&(!value||hits.size()>=maxHits)))return -1;
    if(value&&!validHit(*value,(int)tracks.size()))return -1;
    ClipHit h=value?*value:ClipHit{};
    if(index>=0&&value&&hits[index]==h)return index;
    if(sourceEnd<=0)sourceEnd=endBeat;
    Change change;
    change.before=index;
    if(index>=0)change.oldHit=hits[index];
    const bool sameTime=index>=0&&value&&hits[index].beat==h.beat;
    if(sameTime)hits[index]=h;
    else{
        if(index>=0)hits.erase(hits.begin()+index);
        if(value){
            auto at=std::upper_bound(hits.begin(),hits.end(),h.beat,[](double beat,const auto& item){return beat<item.beat;});
            index=(int)(at-hits.begin());hits.insert(at,h);
        }else index=0;
    }
    if(value){change.newHit=h;change.after=index;}
    history.resize(cursor);
    if(history.size()==128)history.erase(history.begin());
    history.push_back(change);
    cursor=history.size();
    encodeHits();
    return index;
}
int MidiClip::replaySize(bool redo) const {
    if(!canReplay(redo))return -1;
    const auto& c=history[redo?cursor:cursor-1];
    return int(hits.size())+(redo?1:-1)*(int(c.after>=0)-int(c.before>=0));
}
int MidiClip::replayHit(bool redo){
    if(!canReplay(redo))return -1;
    const auto& c=history[redo?cursor:cursor-1];
    int remove=redo?c.before:c.after,insert=redo?c.after:c.before;
    if(remove>=0)hits.erase(hits.begin()+remove);
    if(insert>=0)hits.insert(hits.begin()+insert,redo?c.newHit:c.oldHit);
    if(redo)++cursor;else --cursor;
    encodeHits();
    return insert<0?int(hits.size()):insert;
}
void MidiClip::encodeHits(){
    // Preserve imported trailing rests. Transient extensions must be reversible.
    endBeat=sourceEnd;
    for(auto& hit:hits)endBeat=std::max(endBeat,hit.beat+hit.length);
    // Store exact doubles, including off-grid timings converted from SMPTE.
    // A type-0 export would merge tracks, lose filtered notes and round times.
    juce::MemoryOutputStream out;
    out.writeInt(1);out.writeInt((int)hits.size());out.writeDouble(endBeat);
    for(auto& hit:hits){
        out.writeDouble(hit.beat);out.writeDouble(hit.length);
        out.writeByte((char)hit.note);out.writeByte((char)hit.velocity);
        out.writeByte((char)hit.channel);out.writeShort((short)hit.track);
    }
    noteEdits=out.getMemoryBlock().toBase64Encoding();
}
bool MidiClip::restoreHits(const String& encoded){
    MemoryBlock data;
    const int size=encoded.getIntValue();
    if(size<16||size>16+21*maxHits||!encoded.startsWith(String(size)+".")||
       encoded.length()!=String(size).length()+1+(size*8+5)/6||!data.fromBase64Encoding(encoded))return false;
    juce::MemoryInputStream in(data,false);
    if(in.readInt()!=1)return false;
    const auto count=in.readInt();
    const auto end=in.readDouble();
    if(count<0||count>maxHits||data.getSize()!=size_t(16+21*count)||
       !std::isfinite(end)||end<=0||end>maxBeat)return false;
    std::vector<ClipHit> notes(count);
    double previous=0;
    for(auto& h:notes){
        h.beat=in.readDouble();h.length=in.readDouble();h.note=in.readByte();
        h.velocity=in.readByte();h.channel=in.readByte();h.track=in.readShort();
        if(!validHit(h,(int)tracks.size())||h.beat<previous||h.beat+h.length>end+1.e-8)return false;
        previous=h.beat;
    }
    // The original SMF has already supplied the floor, including for v2.0.7/8
    // overlays whose saved end may still contain an obsolete extension.
    if(sourceEnd<=0)sourceEnd=endBeat;
    history.clear();cursor=0;
    hits.swap(notes);endBeat=end;noteEdits=encoded;return true;
}
Result parseClip(const MemoryBlock& bytes,MidiClip& dest){
    try{
        check(bytes.getSize()<=maxBytes,"MIDI file exceeds 8 MB");
        Parser p;p.parse({(const uint8_t*)bytes.getData(),bytes.getSize()});
        p.clip.name=dest.name;dest=std::move(p.clip);return Result::ok();
    }catch(const char* msg){return Result::fail(String::fromUTF8(msg));}
}
Result writeClip(const MidiClip& clip,MemoryBlock& dest,const std::array<int,128>& remap){
    try{
        check(clip.ppq>0&&clip.ppq<=32767&&clip.hits.size()<=maxHits
              &&clip.tempos.size()+clip.meters.size()<=maxChanges+2,"Clip is too large");
        const auto ticks=[&](double beat){
            check(std::isfinite(beat)&&beat>=0&&beat<=maxBeat,"Invalid MIDI position");
            return (int64_t)std::llround(beat*clip.ppq);
        };
        struct Event {int64_t time;int order;std::array<int,7> bytes;int count;};
        std::vector<Event> events;
        for(auto& t:clip.tempos){
            check(std::isfinite(t.bpm)&&t.bpm>=60000000./0xffffff&&t.bpm<=60000000.);
            int us=(int)std::llround(60000000./t.bpm);
            events.push_back({ticks(t.beat),0,{255,81,3,us>>16,(us>>8)&255,us&255},6});
        }
        for(auto& m:clip.meters){
            int d=0;while(d<10&&(1<<d)<m.denominator)++d;
            check((1<<d)==m.denominator&&m.numerator>0&&m.numerator<256);
            events.push_back({ticks(m.beat),0,{255,88,4,m.numerator,d,24,8},7});
        }
        size_t initial=events.size();
        for(auto& h:clip.hits){
            if(!clip.accepts(h))continue;
            check(h.note>=0&&h.note<128&&h.channel>0&&h.channel<=16&&h.velocity>0&&h.velocity<128&&h.length>=0);
            int n=remap[h.note];if(n<0)continue;
            check(n<128);
            auto on=ticks(h.beat),off=std::max(on+1,ticks(h.beat+h.length));
            events.push_back({on,2,{143+h.channel,n,h.velocity},3});
            events.push_back({off,1,{127+h.channel,n,0},3});
        }
        check(events.size()>initial,"No mapped notes to export");
        std::stable_sort(events.begin(),events.end(),[](auto& a,auto& b){
            return a.time!=b.time?a.time<b.time:a.order<b.order;
        });
        juce::MemoryOutputStream body;
        int64_t last=0;
        auto delta=[&](int64_t now){
            int64_t distance=now-last;last=now;
            // An empty sequencer-specific meta event splits very long gaps.
            while(distance>0xfffffff){
                body.writeIntBigEndian(-129);
                body.writeByte((char)255);body.writeByte(127);body.writeByte(0);
                distance-=0xfffffff;
            }
            int shift=21;while(shift&&distance<(1LL<<shift))shift-=7;
            for(;shift>=0;shift-=7)
                body.writeByte((char)(((distance>>shift)&127)|(shift?128:0)));
        };
        for(auto& e:events){
            delta(e.time);for(int i=0;i<e.count;++i)body.writeByte((char)e.bytes[i]);
        }
        delta(std::max(last,ticks(clip.endBeat)));
        body.writeByte((char)255);body.writeByte(47);body.writeByte(0);
        juce::MemoryOutputStream output;
        output.write("MThd",4);output.writeIntBigEndian(6);output.writeShortBigEndian(0);
        output.writeShortBigEndian(1);output.writeShortBigEndian((short)clip.ppq);
        output.write("MTrk",4);output.writeIntBigEndian((int)body.getDataSize());
        output.write(body.getData(),body.getDataSize());dest=output.getMemoryBlock();
        return Result::ok();
    }catch(const char* msg){return Result::fail(String::fromUTF8(msg));}
}
}
