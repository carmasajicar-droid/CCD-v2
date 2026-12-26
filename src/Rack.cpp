#include "Rack.h"
#include <algorithm>
#include <cmath>

namespace ccd {
namespace {
using juce::var;
var obj(){return new juce::DynamicObject;}
void put(var& v,const char* key,var x){v.getDynamicObject()->setProperty(key,x);}
float number(const var& v,float fallback,float low,float high){
    if(!(v.isDouble()||v.isInt64()||v.isInt()))return fallback;
    float f=static_cast<float>(v);
    return std::isfinite(f)?std::clamp(f,low,high):fallback;
}
template<class Range> var values(const Range& items){
    juce::Array<var> a;
    for(auto x:items)a.add(x);
    return a;
}
template<class Fn> void read(const var& list,int maxCount,Fn fn){
    if(auto* a=list.getArray())
        for(int i=0;i<std::min(maxCount,a->size());++i)fn(i,a->getReference(i));
}
}
var stripToVar(const Strip& s){
    auto v=obj();
    put(v,"parallel",s.parallel);
    put(v,"fx",values(s.fx));
    if(s.wet!=Strip{}.wet)put(v,"wet",values(s.wet));
    put(v,"order",values(s.order));
    put(v,"send2",s.send2);
    put(v,"feedback",s.feedback);
    put(v,"delayMs",s.delayMs);
    put(v,"roomSize",s.roomSize);
    if(s.width!=1)put(v,"width",s.width);
    if(s.trim!=1)put(v,"trim",s.trim);
    if(s.ping)put(v,"ping",s.ping);
    if(s.gateMs)put(v,"gateMs",s.gateMs);
    if(s.sweep)put(v,"sweep",s.sweep);
    juce::Array<var> filters,mods;
    for(const auto& f:s.filters){
        auto x=obj();put(x,"type",f.type);put(x,"hz",f.hz);put(x,"q",f.q);filters.add(x);
    }
    for(int i=0;i<12;++i){
        auto m=s.mods[i];
        if(m==ModRoute{})continue;
        auto x=obj();put(x,"slot",i);put(x,"source",m.source);put(x,"target",m.target);
        put(x,"amount",m.amount);put(x,"curve",m.curve);mods.add(x);
    }
    put(v,"filters",filters);put(v,"mods",mods);
    return v;
}
Strip stripFromVar(const var& v){
    Strip s;
    s.parallel=(bool)v["parallel"];
    s.send2=number(v["send2"],0,0,1);
    s.feedback=number(v["feedback"],s.feedback,0,.95f);
    s.delayMs=number(v["delayMs"],s.delayMs,5,1000);
    s.roomSize=number(v["roomSize"],s.roomSize,0,1);
    s.width=number(v["width"],1,0,2);
    s.trim=number(v["trim"],1,0,2);
    s.ping=number(v["ping"],0,0,1);
    s.gateMs=number(v["gateMs"],0,0,2000);
    s.sweep=number(v["sweep"],0,0,1);
    read(v["fx"],7,[&](int i,const var& x){s.fx[i]=number(x,0,0,1);});
    read(v["wet"],11,[&](int i,const var& x){s.wet[i]=number(x,1,0,1);});
    int mask=0; auto order=s.order;
    read(v["order"],7,[&](int i,const var& x){
        int n=(int)number(x,-1,-1,6);
        if(n>=0){mask|=1<<n;order[i]=n;}
    });
    if(mask==127)s.order=order;
    read(v["filters"],2,[&](int i,const var& x){
        auto& f=s.filters[i];f.type=(int)number(x["type"],0,0,4);
        f.hz=number(x["hz"],f.hz,20,20000);f.q=number(x["q"],f.q,.3f,12);
    });
    read(v["mods"],12,[&](int i,const var& x){
        auto& m=s.mods[(int)number(x["slot"],(float)i,0,11)];
        m.source=(int)number(x["source"],0,0,12);m.target=(int)number(x["target"],0,0,10);
        m.amount=number(x["amount"],0,-1,1);m.curve=number(x["curve"],1,.2f,5);
    });
    return s;
}
var rackToVar(const RackParams& r){
    auto v=obj();
    auto strips=[](const auto& range){
        juce::Array<var> list;
        int i=0;
        for(const auto& s:range){
            if(s!=Strip{}){
                auto x=stripToVar(s);put(x,"slot",i);list.add(x);
            }
            ++i;
        }
        return var(list);
    };
    put(v,"pad",strips(r.pad));put(v,"bus",strips(r.bus));put(v,"returns",strips(r.returns));
    put(v,"master",stripToVar(r.master));put(v,"macros",values(r.macros));
    put(v,"lfoHz",r.lfoHz);put(v,"attackMs",r.attackMs);put(v,"decayMs",r.decayMs);
    put(v,"keepTails",r.keepTails);return v;
}
RackParams rackFromVar(const var& v){
    RackParams r;
    auto strips=[](auto& range,const var& list){
        read(list,(int)range.size(),[&](int i,const var& x){
            int slot=(int)number(x["slot"],(float)i,0,(float)range.size()-1);
            range[slot]=stripFromVar(x);
        });
    };
    strips(r.pad,v["pad"]);strips(r.bus,v["bus"]);strips(r.returns,v["returns"]);
    r.master=stripFromVar(v["master"]);
    read(v["macros"],8,[&](int i,const var& x){r.macros[i]=number(x,0,0,1);});
    r.lfoHz=number(v["lfoHz"],1,.01f,20);
    r.attackMs=number(v["attackMs"],0,0,2000);
    r.decayMs=number(v["decayMs"],350,5,5000);
    r.keepTails=(bool)v.getProperty("keepTails",true);
    return r;
}

namespace {
constexpr int busBase=128, auxBase=134, mainIndex=136;
struct Stereo {
    float l=0,r=0;
    Stereo operator*(float g)const{return {l*g,r*g};}
    Stereo operator+(Stereo b)const{return {l+b.l,r+b.r};}
    Stereo operator-(Stereo b)const{return {l-b.l,r-b.r};}
};
float unit(float x){return std::clamp(x,0.f,1.f);}
Stereo blendWet(Stereo x,Stereo y,float amount){
    // Exact endpoints preserve the legacy signal and the original dry samples.
    if(amount==1)return y;
    if(amount==0)return x;
    return x+(y-x)*amount;
}
struct Ring {
    std::vector<Stereo> samples;
    int pos=0,available=0;
    void prepare(int n){samples.resize(n);pos=available=0;}
    Stereo tap(int delay) const {
        if(delay>available)return {};
        int i=pos-delay;
        return samples[(size_t)(i<0?i+(int)samples.size():i)];
    }
    void push(Stereo x){
        samples[(size_t)pos]=x;
        if(++pos==(int)samples.size())pos=0;
        if(available<(int)samples.size())++available;
    }
};
struct Svf {
    Stereo s1,s2;
    float a=0,b=0,c=0,k=0;
    int type=0;
    void update(FilterParams f,float rate,float octaves){
        if(type!=f.type){s1=s2={};type=f.type;}
        if(!type)return;
        float g=std::tan(juce::MathConstants<float>::pi*std::clamp(f.hz*std::exp2(octaves)/rate,.00001f,.47f));
        k=1.f/std::clamp(f.q,.3f,12.f);
        a=1.f/(1.f+g*(g+k));b=g*a;c=g*b;
    }
    Stereo run(Stereo x){
        if(type==0)return x;
        auto h=x-s2,band=s1*a+h*b,low=s2+s1*b+h*c;
        s1=band*2-s1;s2=low*2-s2;
        if(type==1)return low;
        if(type==2)return x-band*k-low;
        if(type==3)return band*k;
        return x-band*k;
    }
};
struct PathState {
    Svf filter[2];
    Svf sweepFilter;
    float ping=0,gateMs=0;
    Stereo tone{},damp[4]{};
    float fast=0,slow=0,compressor=1;
    float mix[7]{},target[7]{};
    std::array<float,11> wet{1,1,1,1,1,1,1,1,1,1,1};
    bool parallel=false;
    std::array<int,7> order{0,1,2,3,4,5,6};
    float delayMs=250,feedback=.36f,roomSize=.55f;
    Stereo filtered(Stereo x){
        if(sweepFilter.type)x=blendWet(x,sweepFilter.run(x),wet[9]);
        auto stage=[&](int i,Stereo in){
            return blendWet(in,filter[i].run(in),wet[7+i]);
        };
        if(parallel&&filter[0].type&&filter[1].type)
            return (stage(0,x)+stage(1,x))*.5f;
        return stage(1,stage(0,x));
    }
};
struct Channel : PathState {
    Ring delay,room;
    PathState previous;
    int transition=0;
    float velocity=1,random=0;
    double hit=-1.e9;
    int remaining=0,tap[4]{};
    float gainL=1,gainR=1,destL=1,destR=1;
    float width=1,trim=1;
    bool initial=true;
    void prepare(float rate){
        delay.prepare((int)std::ceil(rate)+2);room.prepare((int)std::ceil(rate*.05f)+2);
        int i=0;for(float t:{.0297f,.0331f,.0371f,.0411f})tap[i++]=(int)(rate*t);
    }
    void clearTails(){
        delay.available=room.available=0;
        for(auto& d:damp)d={};
    }
    // Both paths read the same delay lines. Only the new path commits
    // feedback, avoiding a long memory copy on the audio thread.
    void switchPath(const Strip& s,int fadeLength,int aux){
        bool newDelay=s.fx[6]>0||aux==1||!delay.available;
        bool changed=parallel!=s.parallel||order!=s.order||
            filter[0].type!=s.filters[0].type||filter[1].type!=s.filters[1].type||
            (sweepFilter.type!=0)!=(s.sweep>0)||
            (newDelay&&delay.available&&std::abs(s.delayMs-delayMs)>.1f);
        if(!initial&&changed){
            previous=static_cast<const PathState&>(*this);
            transition=fadeLength;
        }
        order=s.order;parallel=s.parallel;
        if(newDelay){delayMs=s.delayMs;feedback=s.feedback;ping=unit(s.ping);}
        if(s.fx[5]>0||aux==0||!room.available){roomSize=s.roomSize;gateMs=s.gateMs;}
    }
    void control(const Strip& s,const RackParams& p,float rate,double now,float phase,
                 float gain,float pan,int aux){
        float delta[11]{};
        for(auto& m:s.mods){
            if(!m.source||!m.amount||m.target<0||m.target>10)continue;
            float x=0;
            if(m.source==1)x=std::sin(phase*juce::MathConstants<float>::twoPi);
            else if(m.source==2){
                float age=(float)(now-hit)*1000.f/rate;
                x=age<p.attackMs?age/std::max(.001f,p.attackMs):unit(1-(age-p.attackMs)/std::max(5.f,p.decayMs));
            } else if(m.source==3)x=velocity;
            else if(m.source==4)x=random;
            else if(m.source>=5&&m.source<=12)x=unit(p.macros[m.source-5]);
            delta[m.target]+=m.amount*std::copysign(std::pow(std::abs(x),std::clamp(m.curve,.2f,5.f)),x);
        }
        gain*=std::clamp(1+delta[0],0.f,2.f);pan+=delta[1];
        destL=gain*(1-unit(pan));destR=gain*(1-unit(-pan));
        for(int i=0;i<2;++i)filter[i].update(s.filters[i],rate,std::clamp(5*delta[i+2],-9.f,9.f));
        if(s.sweep>0){
            float lfo=.5f+.5f*std::sin(phase*juce::MathConstants<float>::twoPi);
            sweepFilter.update({1,std::min(.45f*rate,18000.f),.707f},rate,-6.f*lfo*unit(s.sweep));
        }else if(sweepFilter.type)sweepFilter={};
        for(int i=0;i<7;++i)target[i]=unit(s.fx[i]+delta[4+i]);
        if(aux>=0 && target[aux+5]==0)target[aux+5]=1;
        if(initial){
            trim=s.trim;width=s.width;wet=s.wet;
            gainL=destL;gainR=destR;
            std::copy_n(target,7,mix);initial=false;
        }
    }
};
}

struct Rack::Impl {
    Channel channels[137];
    juce::AudioBuffer<float> scratch;
    float rate=44100,smooth=0,eq=0,fastCoeff=0,slowCoeff=0,release=0;
    double clock=0,phase=0;
    unsigned seed=1234567;
    bool pending[128]{};
    int fadeLength=1;
    void prepare(double hz,int block){
        rate=(float)std::clamp(hz,8000.,768000.);
        fadeLength=(int)(rate*.005f);
        auto coeff=[&](float t){return 1.f-std::exp(-1.f/(t*rate));};
        smooth=coeff(.002f);eq=coeff(1.f/6283.f);fastCoeff=coeff(.001f);
        slowCoeff=coeff(.030f);release=coeff(.080f);
        scratch.setSize(16,std::max(1,block));
        for(auto& c:channels)c.prepare(rate);
    }
    void trigger(int note,float v){
        seed=1664525u*seed+1013904223u;
        auto& c=channels[note];c.velocity=unit(v);c.random=(float)(seed>>8)/8388608.f-1.f;
        c.hit=clock;pending[note]=true;
    }
    float smoothTo(float current,float target) const {
        float next=current+(target-current)*smooth;
        return (next==current||std::abs(next-target)<.000001f)?target:next;
    }
    Stereo effects(PathState& c,Channel& memory,Stereo x,bool tails,int aux,bool commit,int offset){
        for(int i:c.order){
            if(i<0||i>6)continue;
            float& m=c.mix[i];
            m=smoothTo(m,c.target[i]);
            if(i<5&&m==0)continue;
            // A's room and B's delay are wet-only returns. Their zero is
            // silence because the dry path already reaches the mix bus.
            const Stereo dry=aux>=0&&i==5+aux?Stereo{}:x;
            if(i==0){
                c.tone=c.tone+(x-c.tone)*eq;
                x=x+(x-c.tone*1.5f)*(.75f*m);
            }else if(i==1){
                float peak=std::max(std::abs(x.l),std::abs(x.r));
                float desired=std::min(1.f,.25f/std::max(.00001f,peak));
                c.compressor+=(desired-c.compressor)*(desired<c.compressor?fastCoeff:release);
                x=x*(1+(c.compressor-1)*m);
            }else if(i==2){
                float peak=std::max(std::abs(x.l),std::abs(x.r));
                c.fast+=(peak-c.fast)*fastCoeff;c.slow+=(peak-c.slow)*slowCoeff;
                x=x*(1+m*unit((c.fast-c.slow)/(c.fast+.0001f)));
            }else if(i==3){
                float drive=1+6*m;
                Stereo shaped{std::tanh(drive*x.l),std::tanh(drive*x.r)};
                x=x+(shaped-x)*m;
            }else if(i==4){
                float steps=(float)(1<<std::clamp(15-(int)(m*12),3,15));
                Stereo q{std::round(x.l*steps)/steps,std::round(x.r*steps)/steps};
                x=x+(q-x)*m;
            }else if(i==5){
                if(!m&&!memory.room.available)continue;
                if(!tails&&!m){if(commit)memory.room.available=0;for(auto& d:c.damp)d={};continue;}
                // Four damped, decorrelated taps with bounded feedback.
                Stereo sum;
                for(int j=0;j<4;++j){
                    auto a=memory.room.tap(memory.tap[j]),b=memory.room.tap(memory.tap[j]+19+13*j);
                    Stereo t{a.l,b.r};
                    c.damp[j]=c.damp[j]+(t-c.damp[j])*.42f;
                    sum=sum+c.damp[j]*.25f;
                }
                if(c.gateMs>0){
                    float ageMs=(float)(clock+offset-memory.hit)*1000.f/rate;
                    float gate=unit((c.gateMs-ageMs)/8.f);
                    if(gate==0){
                        if(commit)memory.room.available=0;
                        for(auto& d:c.damp)d={};
                        x=blendWet(dry,x*(aux==0?0.f:1.f-.5f*m),c.wet[i]);
                        continue;
                    }
                    sum=sum*gate;
                }
                if(commit)memory.room.push(x*m+sum*(.45f+.49f*unit(c.roomSize)));
                x=x*(aux==0?0.f:1.f-.5f*m)+sum;
            }else{
                if(!m&&!memory.delay.available)continue;
                if(!tails&&!m){if(commit)memory.delay.available=0;continue;}
                auto y=memory.delay.tap((int)(rate*.001f*std::clamp(c.delayMs,5.f,1000.f)));
                if(commit){
                    Stereo input=x;
                    if(c.ping>0)input=x*(1.f-c.ping)+Stereo{.5f*(x.l+x.r)*c.ping,0};
                    memory.delay.push(input*m+Stereo{y.r,y.l}*std::clamp(c.feedback,0.f,.95f));
                }
                x=x*(aux==1?0.f:1.f-.45f*m)+y;
            }
            x=blendWet(dry,x,c.wet[i]);
        }
        return x;
    }
    void run(int index,float* left,float* right,int n,const Strip& s,const RackParams& p,
             float gain,float pan,int aux=-1){
        auto& c=channels[index];
        // Completely bypass untouched channels, including after sustained
        // dry playback, without leaving a stale fader when automation starts.
        if(aux<0 && gain==1.f && pan==0.f && !c.remaining &&
           s.width==1 && s.trim==1 && s.sweep==0 &&
           !s.filters[0].type && !s.filters[1].type &&
           std::none_of(s.fx.begin(),s.fx.end(),[](float f){return f!=0;}) &&
           std::none_of(s.mods.begin(),s.mods.end(),[](auto& m){return m.source&&m.amount;})){
            c.gainL=c.gainR=c.width=c.trim=1.f;c.initial=false;
            std::fill_n(c.mix,7,0.f);c.wet=s.wet;
            return;
        }
        bool active=false;
        for(int i=0;i<n;++i)if(left[i]!=0||right[i]!=0){active=true;break;}
        if(!active&&c.remaining==0)return;
        c.switchPath(s,fadeLength,aux);
        if(active){
            bool wet=aux>=0||s.fx[5]>0||s.fx[6]>0||c.room.available||c.delay.available;
            for(auto& m:s.mods)wet|=m.source&&m.target>=9;
            c.remaining=(int)(rate*(wet?30.f:.4f));
        }
        for(int j=0;j<n;++j){
            if(j%16==0)c.control(s,p,rate,clock+j,(float)phase+j*p.lfoHz/rate,gain,pan,aux);
            for(int i=0;i<11;++i)
                if(c.wet[i]!=s.wet[i])c.wet[i]=smoothTo(c.wet[i],unit(s.wet[i]));
            Stereo x{left[j],right[j]};
            if(c.transition>0){
                auto old=effects(c.previous,c,c.previous.filtered(x),p.keepTails,aux,false,j);
                auto next=effects(c,c,c.filtered(x),p.keepTails,aux,true,j);
                float t=1.f-(float)c.transition/(float)fadeLength;
                x=old+(next-old)*(t*t*(3-2*t));
                --c.transition;
            }else x=effects(c,c,c.filtered(x),p.keepTails,aux,true,j);
            if(c.width!=1||s.width!=1){
                c.width=smoothTo(c.width,s.width);
                float mid=(x.l+x.r)*.5f,side=(x.l-x.r)*.5f*c.width;
                x=blendWet(x,{mid+side,mid-side},c.wet[10]);
            }
            if(c.trim!=1||s.trim!=1){
                c.trim=smoothTo(c.trim,s.trim);
                x=x*c.trim;
            }
            c.gainL=smoothTo(c.gainL,c.destL);c.gainR=smoothTo(c.gainR,c.destR);
            left[j]=x.l*c.gainL;right[j]=x.r*c.gainR;
        }
        if(!active&&(c.remaining=std::max(0,c.remaining-n))==0){
            c.clearTails();static_cast<PathState&>(c)=PathState{};c.initial=true;c.transition=0;
        }
    }
    void render(AudioBuffer<float>& pads,AudioBuffer<float>& out,int first,int n,const Settings& settings,const std::bitset<128>* active){
        auto& rack=settings.rack;
        scratch.clear(0,n);
        auto add=[&](AudioBuffer<float>& dest,int slot,int pos,float* l,float* r,float gain=1.f){
            if(gain==0)return;
            if(slot<0||slot>=dest.getNumChannels()/2)slot=0;
            dest.addFrom(2*slot,pos,l,n,gain);dest.addFrom(2*slot+1,pos,r,n,gain);
        };
        bool padSolo=false,busSolo=false;
        for(auto& p:settings.pads)padSolo|=p.solo;
        for(auto& b:settings.buses)busSolo|=b.solo;
        for(int i=0;i<std::min(128,pads.getNumChannels()/2);++i){
            auto& p=settings.pads[i];
            int bus=std::clamp(p.bus,0,5);
            if(pending[i]){
                for(int k:{busBase+bus,auxBase,auxBase+1,mainIndex}){
                    auto& dst=channels[k];
                    dst.hit=clock;dst.velocity=channels[i].velocity;dst.random=channels[i].random;
                }
                pending[i]=false;
            }
            if(active && !active->test(i) && !channels[i].remaining)continue;
            auto* l=pads.getWritePointer(i*2,first);auto* r=pads.getWritePointer(i*2+1,first);
            run(i,l,r,n,rack.pad[i],rack,p.gain,p.pan);
            if(p.mute||(padSolo&&!p.solo))continue;
            if(p.output)add(out,p.output,first,l,r);
            else{
                auto& b=settings.buses[bus];
                if(b.mute||(busSolo&&!b.solo))continue;
                add(scratch,bus,0,l,r);
            }
            add(scratch,6,0,l,r,unit(p.send));add(scratch,7,0,l,r,unit(rack.pad[i].send2));
        }
        for(int i=0;i<6;++i){
            auto& b=settings.buses[i];
            auto* l=scratch.getWritePointer(i*2);auto* r=scratch.getWritePointer(i*2+1);
            run(busBase+i,l,r,n,rack.bus[i],rack,b.gain,b.pan);
            if(b.mute||(busSolo&&!b.solo))continue;
            add(out,b.output,first,l,r);
            add(scratch,6,0,l,r,unit(b.send));add(scratch,7,0,l,r,unit(rack.bus[i].send2));
        }
        for(int i=0;i<2;++i){
            auto* l=scratch.getWritePointer(12+i*2);auto* r=scratch.getWritePointer(13+i*2);
            run(auxBase+i,l,r,n,rack.returns[i],rack,1,0,i);
            add(out,0,first,l,r);
        }
        run(mainIndex,out.getWritePointer(0,first),out.getWritePointer(1,first),n,rack.master,rack,settings.master,0);
        clock+=n;phase=std::fmod(phase+n*rack.lfoHz/rate,1.);
    }
};
Rack::Rack():impl(std::make_unique<Impl>()){}
Rack::~Rack()=default;
void Rack::prepare(double rate,int block){
    impl=std::make_unique<Impl>();impl->prepare(rate,block);
}
void Rack::trigger(int note,float velocity) noexcept {
    if(note>=0&&note<128)impl->trigger(note,velocity);
}
void Rack::process(AudioBuffer<float>& pads,AudioBuffer<float>& outputs,int start,int length,const Settings& settings,const std::bitset<128>* active) noexcept {
    juce::ScopedNoDenormals noDenormals;
    int block=impl->scratch.getNumSamples();
    if(block==0||outputs.getNumChannels()<2||start<0)return;
    length=std::min({length,pads.getNumSamples()-start,outputs.getNumSamples()-start});
    while(length>0){
        int n=std::min(block,length);impl->render(pads,outputs,start,n,settings,active);
        start+=n;length-=n;
    }
}
}

