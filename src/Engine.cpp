#include "Engine.h"
#include "Adpcm.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <list>
#include <map>
#include <numeric>
#include <thread>
#include <tuple>
#include <span>
#if JUCE_INTEL
#include <emmintrin.h>
#endif

namespace ccd {
using namespace juce;
namespace {
constexpr int half = 32, pageSize = 8192;
constexpr double pi = MathConstants<double>::pi;

// Fractional delay FIR. Widen the low-pass transition for up-pitch/downsampling.
// The exact unity step takes no filter path.
struct Sinc {
    static constexpr int scale = 4096;
    std::array<float, half * scale + 1> kernel{};
    Sinc(){
        for (size_t i = 0; i < kernel.size(); ++i){
            double x = pi * double(i) / scale;
            kernel[i] = float(i ? std::sin(x)/x : 1.0);
        }
    }
    template<class Read>
    float interpolate(double pos, double step, Read read) const noexcept {
        const auto centre = (int64)pos;
        if (step <= 1.0 && pos == double(centre)) return read(centre);
        const double inv = 1.0 / std::max(1.0, step);
        double value = 0, norm = 0;
        for(int k = 1-half; k <= half; ++k){
            const auto idx = centre + k;
            const auto distance = std::abs(double(idx)-pos);
            const auto d = distance / half;
            // Fourth-power polynomial window with smooth endpoints.
            const auto w = 1.0 - d*d;
            const auto u = distance * inv * scale;
            const auto a = std::min(int(u), half*scale-1);
            const auto coefficient = (kernel[(size_t)a] + (u-a)*(kernel[(size_t)a+1]-kernel[(size_t)a])) * w*w*w*w;
            value += read(idx) * coefficient;
            norm += coefficient;
        }
        return float(value/norm);
    }
};
// Same normalised 64-tap kernel as Sinc, evaluated off the audio thread.
// Two adjacent phase rows avoid rounding the playback clock to table indices.
template<int phases> struct PhaseTable {
    alignas(16) float taps[phases+1][half*2];
    double cutoffStep;
    explicit PhaseTable(const Sinc& sinc,double step):cutoffStep(step){
        for(int p=0;p<=phases;++p){
            double sum=0;
            for(int j=0;j<2*half;++j){
                const double x=std::abs(j+1-half-double(p)/phases);
                const double u=x*Sinc::scale/step;
                const auto k=std::min(int(u),half*Sinc::scale-1);
                const double w=1.-x*x/(half*half);
                const double a=(sinc.kernel[k]+(u-k)*(sinc.kernel[k+1]-sinc.kernel[k]))*w*w*w*w;
                taps[p][j]=float(a);sum+=a;
            }
            for(auto& t:taps[p])t=float(t/sum);
        }
    }
    float read(const float* data,double frac)const noexcept{
        const double phase=frac*phases;
        const int row=int(phase);
        const float blend=float(phase-row);
        auto a=taps[row],b=taps[row+1];
       #if JUCE_INTEL
        __m128 s=_mm_setzero_ps(),t=s;
        for(int j=0;j<half*2;j+=4){
            auto v=_mm_loadu_ps(data+j);
            s=_mm_add_ps(s,_mm_mul_ps(v,_mm_load_ps(a+j)));
            t=_mm_add_ps(t,_mm_mul_ps(v,_mm_load_ps(b+j)));
        }
        auto x=_mm_add_ps(s,_mm_mul_ps(_mm_sub_ps(t,s),_mm_set1_ps(blend)));
        x=_mm_add_ps(x,_mm_movehl_ps(x,x));
        return _mm_cvtss_f32(_mm_add_ss(x,_mm_shuffle_ps(x,x,1)));
       #else
        float s=0,t=0;
        for(int j=0;j<half*2;++j){s+=data[j]*a[j];t+=data[j]*b[j];}
        return s+blend*(t-s);
       #endif
    }
};
using Polyphase=PhaseTable<1024>;
// Uniform spacing in normalised cutoff. Even keyboard pitches between
// semitones use a continuous cutoff, with the original 64-tap window.
struct PitchBank {
    static constexpr int bands=256;
    std::vector<PhaseTable<128>> tables;
    explicit PitchBank(const Sinc& sinc){
        tables.reserve(bands+1);
        for(int i=0;i<=bands;++i)tables.emplace_back(sinc,double(bands)/std::max(1,i));
    }
    static const PitchBank& shared(const Sinc& sinc){
        static const PitchBank bank(sinc);
        return bank;
    }
};
}

struct Sample {
    std::shared_ptr<const Polyphase> down;
    uint64 serial = 0;
    int64 frames = 0, loopBegin = 0, loopEnd = 0;
    double rate = 0;
    int channels = 0;
    AudioBuffer<float> head, tail;
    std::unique_ptr<AudioFormatReader> reader;
    int64 bytes() const { return (int64(head.getNumSamples()) + tail.getNumSamples()) * channels * 4; }
};

namespace {
// Fixed page pool shared by all streaming voices. Only the disk thread writes audio
// and only while holding a negative pin count. Real-time playback never waits.
constexpr int pageCount=128;
constexpr int64 poolBytes=int64(pageCount)*2*(pageSize+2*half)*sizeof(float);
struct Pages {
    struct Page {
        std::atomic<int> pins{0};
        std::atomic<uint64> serial{0};
        std::atomic<int64> base{-1};
        uint64 age = 0;
        AudioBuffer<float> data{2,pageSize+2*half};
    };
    struct Request { SamplePtr sound; int64 base = -1; };
    std::array<Page, pageCount> pool;
    std::array<Request, 512> queue;
    std::atomic<unsigned> in{0}, out{0};
    uint64 clock = 0;
    std::jthread worker{[this](std::stop_token token){
        while(!token.stop_requested()){
            const auto i = out.load(std::memory_order_relaxed);
            if(i == in.load(std::memory_order_acquire)){
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            auto q = std::move(queue[i]);
            out.store((i+1)%queue.size(),std::memory_order_release);
            fill(*q.sound,q.base);
        }
    }};
    ~Pages(){
        // The audio producer has stopped. Join before releasing queued readers.
        worker.request_stop();
        worker.join();
        for(auto& pending:queue) pending.sound.reset();
    }
    void fill(Sample& s, int64 base){
        Page* p = nullptr;
        for(auto& page:pool){
            if(page.serial == s.serial && page.base == base){
                page.age = ++clock;
                return;
            }
            if(page.pins == 0 && (!p || page.age < p->age)) p=&page;
        }
        int expected = 0;
        if(!p || !p->pins.compare_exchange_strong(expected,-1)) return;
        p->serial = 0;
        p->data.clear();
        const int64 first = std::max<int64>(0,base-half);
        const int pad = base==0 ? half : 0;
        const int n = int(std::min<int64>(s.frames-first,pageSize+2*half-pad));
        if(n > 0 && s.reader->read(&p->data,pad,n,first,true,true)){
            p->base = base;
            p->age = ++clock;
            p->serial = s.serial;
        }
        p->pins = 0;
    }
    Page* pin(const Sample& s, int64 base) noexcept {
        for(auto& p:pool){
            if(p.serial != s.serial || p.base != base) continue;
            int n=p.pins.load();
            if(n >= 0 && p.pins.compare_exchange_strong(n,n+1)){
                if(p.serial == s.serial && p.base == base) return &p;
                --p.pins;
            }
        }
        return nullptr;
    }
    void request(const SamplePtr& s, int64 base) noexcept {
        if(base < 0 || base >= s->frames) return;
        const auto i = in.load(std::memory_order_relaxed);
        const auto next = unsigned((i+1)%queue.size());
        if(next == out.load(std::memory_order_acquire)) return;
        queue[i] = {s,base};
        in.store(next,std::memory_order_release);
    }
};

struct Rule { int priority; int gm; };
Rule rule(const String& c){
    if(c=="Kick") return {0,36};
    if(c=="Snare") return {1,38};
    if(c=="Rim") return {2,37};
    if(c=="Clap") return {3,39};
    if(c=="OpenHat") return {4,46};
    if(c=="ClosedHat" || c=="Hat") return {4,42};
    if(c=="LowTom") return {5,45};
    if(c=="HighTom") return {5,48};
    if(c=="Tom") return {5,47};
    if(c=="Cymbal") return {6,49};
    if(c=="Cowbell") return {7,56};
    if(c=="Clave") return {7,75};
    if(c=="Conga") return {7,62};
    if(c=="Bongo") return {7,60};
    if(c=="Tambourine") return {7,54};
    if(c=="Maracas") return {7,70};
    if(c=="Shaker") return {7,82};
    if(c=="Synth"||c=="Pad"||c=="Bass"||c=="Lead"||c=="Pitched") return {8,-1};
    if(c=="FX") return {9,-1};
    if(c=="Other"||c.isEmpty()) return {10,-1};
    return {7,-1};
}
}

std::vector<Mapping> mapSounds(const std::vector<Sound>& sounds,int mode){
    std::vector<int> order(sounds.size());
    std::iota(order.begin(),order.end(),0);
    std::stable_sort(order.begin(),order.end(),[&](int a,int b){
        auto& x=sounds[a]; auto& y=sounds[b];
        int delta=rule(x.category).priority-rule(y.category).priority;
        if(!delta) delta=x.name.compareNatural(y.name);
        if(!delta) delta=x.path.compare(y.path);
        return delta<0;
    });
    std::vector<std::vector<int>> groups;
    std::map<String,size_t> variants;
    for(int idx:order){
        const auto& s=sounds[idx];
        if(mode && s.note<0){
            auto label=s.variant.isEmpty()?s.name.trimCharactersAtEnd("0123456789 _-[]()"):s.variant;
            if(label.isNotEmpty()){
                auto key=(s.category+"/"+s.group+"/"+label).toLowerCase();
                auto [it,inserted]=variants.emplace(key,groups.size());
                if(!inserted){groups[it->second].push_back(idx);continue;}
            }
        }
        groups.push_back({idx});
    }
    if(mode==3) for(auto& g:groups)
        std::stable_sort(g.begin(),g.end(),[&](int a,int b){
            const auto& x=sounds[a]; const auto& y=sounds[b];
            return x.loudness!=y.loudness ? x.loudness<y.loudness : x.centroid<y.centroid;
        });
    std::vector<Mapping> banks(std::max<size_t>(1,(groups.size()+127)/128));
    for(size_t offset=0;offset<groups.size();offset+=128){
        auto& bank=banks[offset/128];
        // Reserve overrides and GM anchors before placing neighbouring variants.
        for(int pass=0;pass<4;++pass){
            for(size_t i=offset;i<std::min(offset+128,groups.size());++i){
                auto& g=groups[i];
                if(g.empty()) continue;
                const auto& s=sounds[g.front()];
                const int gm=rule(s.category).gm;
                int n=pass==0?s.note:gm;
                if(pass==1 && gm==49 && s.name.containsIgnoreCase("ride")) n=51;
                if(pass==2){
                    n=gm==36?35:gm==49?51:gm==38?40:gm==62?(bank[63].empty()?63:64):-1;
                }
                if(pass==3){
                    n=gm<0?36:gm;
                    for(int d=0;d<128;++d){
                        int right=gm<0?(36+d)%128:gm+d;
                        if(right<128 && bank[right].empty()){n=right;break;}
                        if(gm>=d && bank[gm-d].empty()){n=gm-d;break;}
                    }
                }
                if(n>=0 && n<128 && bank[n].empty()) bank[n].swap(g);
            }
        }
    }
    return banks;
}

namespace {
// Voice-local filters are reset at note-on. All coefficients are computed once.
struct ColourState {
    float lp1=0,lp2=0,low=0,held=0,dac1=0,dac2=0;
};
struct ExpressionVoice {
    ColourState state[2]{};
    float lp=0,lpMix=0,tilt=0,crossover=0,attack=0,decay=0;
    float quant=0,dac=0,drive=0,wet=0;
    float bitWet=1,holdWet=1,dacWet=1,driveWet=1;
    static float blend(float dry,float processed,float amount) noexcept {
        return amount==1.f?processed:dry+amount*(processed-dry);
    }
    double clock=1,increment=1;
    bool active=false;
    void start(const Expression& f,float velocity,double rate) noexcept {
        auto pole=[rate](double hz){return float(-std::expm1(-2.*pi*hz/rate));};
        const float damping=jlimit(0.f,1.f,f.lowpass)*(1.f-velocity);
        if(damping>0){
            lp=pole(std::min(20000.,.45*rate)*std::exp2(-5.5*damping));
            lpMix=std::min(1.f,4*damping)*f.stageWet[0];
        }
        tilt=.55f*jlimit(-1.f,1.f,f.tilt)*(2*velocity-1)*f.stageWet[1];
        if(tilt!=0)crossover=pole(1100.);
        attack=.8f*jlimit(-1.f,1.f,f.transient)*velocity*f.stageWet[2];
        if(attack!=0)decay=float(std::exp(-1./(.009*rate)));
        if(f.hardware && f.wet>0){
            bitWet=f.stageWet[3];holdWet=f.stageWet[4];dacWet=f.stageWet[5];driveWet=f.stageWet[6];
            const auto bits=jlimit(4,24,roundToInt(jlimit(4.f,24.f,f.bits)));
            if(bits<24&&bitWet>0)quant=float(1u<<(bits-1));
            increment=holdWet>0?std::min(1.,jlimit(2000.f,96000.f,f.rateHz)/rate):1.;
            if(f.dacHz<24000&&dacWet>0)dac=pole(jlimit(500.f,24000.f,f.dacHz));
            drive=driveWet>0?4.f*jlimit(0.f,1.f,f.drive):0.f;
            if(quant||increment<1||dac||drive)wet=jlimit(0.f,1.f,f.wet);
        }
        active=lpMix||tilt||attack||wet;
    }
    float channel(float x,ColourState& c,bool latch) noexcept {
        if(lpMix){
            c.lp1+=lp*(x-c.lp1);c.lp2+=lp*(c.lp1-c.lp2);
            x+=lpMix*(c.lp2-x);
        }
        if(tilt){
            c.low+=crossover*(x-c.low);
            x+=tilt*(x-2.f*c.low);
        }
        x*=1.f+attack;
        if(!wet)return x;
        float y=x;
        if(quant)y=blend(x,std::round(jlimit(-quant,quant-1.f,x*quant))/quant,bitWet);
        if(latch)c.held=y;
        y=blend(y,c.held,holdWet);
        if(dac){
            c.dac1+=dac*(y-c.dac1);c.dac2+=dac*(c.dac1-c.dac2);
            y=blend(y,c.dac2,dacWet);
        }
        // Odd-symmetric soft saturation, unity at full scale.
        if(drive)y=blend(y,y*(1.f+drive)/(1.f+drive*std::abs(y)),driveWet);
        return x+wet*(y-x);
    }
    void process(float& left,float& right,bool mono) noexcept {
        const bool latch=clock>=1.;
        if(latch)clock-=1.;
        clock+=increment;
        left=channel(left,state[0],latch);
        right=mono?left:channel(right,state[1],latch);
        if(attack!=0){
            attack*=decay;
            if(std::abs(attack)<1.e-8f)attack=0;
        }
    }
};
struct Voice {
    ExpressionVoice colour;
    SamplePtr sample;
    int note=0,source=0,group=0,mode=0,direction=1;
    int64 begin=0,end=0,loopBegin=0,loopEnd=0,lastPage=-1;
    uint64 age=0;
    double position=0,step=1,fadeIn=0,fadeOut=0;
    float level=1;
    double envelope=1.,decayStep=1.;float decayTime=0;
    int release=0;
    int attackLeft=0;
};

// Absolute path, mtime, length, host rate, storage mode and loop metadata.
using CacheKey=std::tuple<std::string,int64,int64,double,bool,int,int>;
struct CacheEntry {
    CacheKey key;
    SamplePtr sample;
};
}

struct Engine::Impl {
    std::atomic<double> rate{44100};
    std::list<CacheEntry> cache;
    std::map<CacheKey,std::list<CacheEntry>::iterator> lookup;
    int64 budget=0,used=0;
    bool offline=false;
    uint64 serial=0,tick=0;
    Sinc sinc;
    Polyphase up{sinc,1.};
    const PitchBank& pitchBank=PitchBank::shared(sinc);
    std::array<std::weak_ptr<const Polyphase>,4> downTables;
    Pages pages;
    std::array<Voice,256> voices{};
    std::array<Voice,2> preview{};
    AudioBuffer<float> previewMix;
    SmoothedValue<float> previewLevel;
    std::array<unsigned,128> counters{};
    uint32 random=0x5b17334e;
    uint32 humanSeed=0xa693fc25;
    double uniform() noexcept {
        humanSeed^=humanSeed<<13;humanSeed^=humanSeed>>17;humanSeed^=humanSeed<<5;
        return double(humanSeed)/4294967296.;
    }
    int fade=200;
};
Engine::Engine():impl(std::make_unique<Impl>()){}
Engine::~Engine()=default;
#if CCD_ENGINE_TEST
bool Engine::isStream(const SamplePtr& s){return s&&s->reader!=nullptr;}
#endif
void Engine::prepare(double rate,int block){
    auto& e=*impl;
    e.rate=rate>0?rate:44100.0;
    e.fade=std::max(2,int(e.rate.load()*0.004));
    for(auto& v:e.voices) v={};
    for(auto& v:e.preview)v={};
    e.previewMix.setSize(2,jmax(1,block));
    e.previewLevel.reset(e.rate.load(),.01);
    e.previewLevel.setCurrentAndTargetValue(.65f);
    e.counters.fill(0);
}
int64 Engine::cacheBytes() const noexcept{return poolBytes+impl->used;}
int64 Engine::cacheLimitBytes() const noexcept{return poolBytes+impl->budget;}
void Engine::setOffline(bool value) noexcept{impl->offline=value;}
void Engine::collect(){reserve(0);}
bool Engine::reserve(int64 bytes){
    auto& e=*impl;
    if(bytes>e.budget)return false;
    auto i=e.cache.end();
    while(i!=e.cache.begin() && e.used>e.budget-bytes){
        --i;
        if(i->sample.use_count()==1){
            e.used-=i->sample->bytes();
            e.lookup.erase(i->key);
            i=e.cache.erase(i);
        }
    }
    return e.used<=e.budget-bytes;
}
SamplePtr Engine::load(const Sound& sound,int budgetMB,bool stream){
    auto& e=*impl;
    const auto host=e.rate.load();
    const auto stamp=sound.file.getLastModificationTime().toMilliseconds();
    const auto size=sound.file.getSize();
    if(size<=0) return {};
    e.budget=std::max<int64>(0,int64(budgetMB)*1024*1024-poolBytes);
    CacheKey key{sound.file.getFullPathName().toStdString(),stamp,size,host,stream,
                 sound.loopStart,sound.loopEnd};
    if(auto hit=e.lookup.find(key);hit!=e.lookup.end()){
        // Splice keeps the iterator stored in the ordered index valid.
        e.cache.splice(e.cache.begin(),e.cache,hit->second);
        auto pinned=e.cache.front().sample;
        collect();
        return pinned;
    }
    AudioFormatManager formats;
    formats.registerBasicFormats();
    auto input=sound.file.createInputStream();
    if(!input) return {};
    std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(std::move(input)));
    if(!reader) reader=adpcm(sound.file);
    if(reader && reader->usesFloatingPointData && reader->bitsPerSample==16){
        MemoryBlock raw;
        if(size>=67108864 || !sound.file.loadFileAsData(raw) || raw.getSize()<44 ||
           memcmp(raw.getData(),"RIFF",4) || memcmp(raw.begin()+8,"WAVEfmt ",8) ||
           raw[20]!=3 || raw[21]!=0 || raw[32]!=2*reader->numChannels || raw[33]!=0)
            return {};
        raw[20]=1;
        WavAudioFormat format;
        reader.reset(format.createReaderFor(new MemoryInputStream(raw,true),true));
    }
    if(!reader || reader->lengthInSamples<=0 || reader->sampleRate<=0 || reader->sampleRate>1000000 ||
       reader->numChannels<1 || reader->numChannels>2) return {};
    auto s=std::make_shared<Sample>();
    s->serial=++e.serial;
    s->channels=int(reader->numChannels);
    auto n=reader->lengthInSamples;
    auto sourceRate=reader->sampleRate;
    double ratio=host/sourceRate;
    // Evict only idle samples before allocating. A kit still playing during
    // a switch can pin most of the budget, even for a small requested bank.
    collect();
    const bool shortHit=n<=sourceRate && n*ratio*s->channels*4<=e.budget/128;
    // Match the old streaming clock exactly, including its final fractional
    // sample. Rounding frames or using i*step changes some one-shot tails.
    const bool bake=stream&&shortHit&&host!=sourceRate;
    int64 resident=0;
    if(bake){
        const auto step=sourceRate/host;
        for(double pos=0;pos<n;pos+=step)++resident;
    }else if(n*ratio<=INT_MAX)resident=std::max<int64>(1,std::llround(n*ratio));
    const bool disk=(stream && !shortHit) || n>INT_MAX || n*ratio>INT_MAX ||
        !reserve(resident*s->channels*4);
    s->rate=disk?sourceRate:host;
    s->frames=disk?n:resident;
    if(sound.loopEnd>sound.loopStart && sound.loopStart>=0 && sound.loopEnd<n){
        s->loopBegin=std::llround(sound.loopStart*(s->rate/sourceRate));
        s->loopEnd=std::llround((double(sound.loopEnd)+1)*(s->rate/sourceRate));
    }
    if(disk){
        // Cache at most four additional low-pass tables for mixed-rate banks.
        if(sourceRate>host){
            std::weak_ptr<const Polyphase>* empty=nullptr;
            for(auto& slot:e.downTables){
                if(auto t=slot.lock()){
                    if(t->cutoffStep==sourceRate/host){s->down=t;break;}
                }else empty=&slot;
            }
            if(!s->down && empty){
                s->down=std::make_shared<Polyphase>(e.sinc,sourceRate/host);
                *empty=s->down;
            }
        }
        // Keep short one-shots resident at native rate within a per-pad allowance.
        const auto first=n<=sourceRate && n*s->channels*4<=e.budget/128 &&
            reserve(n*s->channels*4)?int(n):int(std::min<int64>(n,int(sourceRate*0.2)+half));
        const auto last=int(std::min<int64>(n-first,int(sourceRate*0.05)+half));
        if(!reserve(int64(first+last)*s->channels*4))return {};
        s->head.setSize(s->channels,first);
        if(!reader->read(&s->head,0,first,0,true,true)) return {};
        if(last){
            s->tail.setSize(s->channels,last);
            if(!reader->read(&s->tail,0,last,n-last,true,true)) return {};
        }
        if(first+last<n) s->reader=std::move(reader);
    }else{
        s->head.setSize(s->channels,int(s->frames));
        if(host==sourceRate){
            if(!reader->read(&s->head,0,int(n),0,true,true)) return {};
        }else{
            // Decode overlapping windows, avoiding a second full-size source buffer.
            const double step=sourceRate/host;
            const int chunk=std::max(1,int(8192/std::max(1.0,step)));
            AudioBuffer<float> data(s->channels,8192+2*half+2);
            double clock[2]{};
            for(int64 pos=0;pos<s->frames;pos+=chunk){
                auto end=std::min(s->frames,pos+chunk);
                auto first=std::max<int64>(0,int64(pos*step)-half);
                auto count=int(std::min<int64>(n-first,data.getNumSamples()));
                if(!reader->read(&data,0,count,first,true,true)) return {};
                for(int c=0;c<s->channels;++c){
                    auto src=data.getReadPointer(c);
                    auto dst=s->head.getWritePointer(c);
                    for(auto i=pos;i<end;++i,clock[c]+=step)
                        dst[i]=e.sinc.interpolate(bake?clock[c]:i*step,step,[&](int64 k){
                            return k>=first && k<first+count?src[k-first]:0.f;
                        });
                }
            }
        }
    }
    e.cache.push_front({std::move(key),s});
    e.lookup.emplace(e.cache.front().key,e.cache.begin());
    e.used+=s->bytes();
    collect();
    return s;
}

void Engine::trigger(int note,float velocity,const Kit& kit,const Settings& settings,int source,float semitones,int choke){
    if(note<0 || note>=128) return;
    if(!(velocity>0)){release(note);return;}
    auto& e=*impl;
    const auto& pad=settings.pads[note];
    const auto& variants=kit.pads[note];
    if(variants.empty()) return;
    size_t index=0;
    const int mode=kit.perPad[note]?kit.perPad[note]:kit.variantMode;
    if(mode==1) index=e.counters[note]++%variants.size();
    if(mode==2){
        e.random^=e.random<<13;
        e.random^=e.random>>17;
        e.random^=e.random<<5;
        index=e.random%variants.size();
    }
    if(mode==3)
        index=std::min(variants.size()-1,size_t(std::min(velocity,1.f)*variants.size()));
    const auto& s=variants[index];
    if(!s) return;
    int group=kit.keyboard?0:(choke?choke:pad.choke);
    int count=0;
    Voice *slot=nullptr,*oldest=nullptr,*dying=nullptr;
    for(auto& v:e.voices){
        if(!v.sample){if(!slot)slot=&v;continue;}
        if(group>0 && group==v.group && !v.release) v.release=e.fade;
        if(v.release){
            if(!dying || v.release<dying->release) dying=&v;
        }else{
            ++count;
            if(!oldest || v.age<oldest->age) oldest=&v;
        }
    }
    if(count>=jlimit(1,128,settings.voices) && oldest) oldest->release=e.fade;
    // 128 additional slots let stolen/choked voices finish their ramps.
    if(!slot) slot=dying;
    if(!slot) return;
    auto& v=*slot;
    v={};
    v.sample=s;
    v.age=++e.tick;
    v.note=note;v.source=source<0?note:source;
    v.group=group;
    v.mode=pad.mode;
    v.begin=jlimit<int64>(0,s->frames-1,std::llround(s->frames*double(pad.start)));
    v.end=jlimit<int64>(v.begin+1,s->frames,std::llround(s->frames*double(pad.end)));
    v.loopBegin=std::max(v.begin,s->loopBegin);
    v.loopEnd=std::min(v.end,s->loopEnd);
    if(v.loopEnd<=v.loopBegin){v.loopBegin=v.begin;v.loopEnd=v.end;}
    v.direction=pad.reverse?-1:1;
    v.position=double(pad.reverse?v.end-1:v.begin);
    const auto host=e.rate.load();
    const auto& feel=pad.feel;
    const float strength=jlimit(0.f,1.f,velocity);
    v.level=velocityGain(strength,feel.curve);
    if(feel.outputDb!=0)v.level*=Decibels::decibelsToGain(jlimit(-18.f,0.f,feel.outputDb));
    double deviation=0;
    if(feel.human){
        deviation=(2*e.uniform()-1)*jlimit(0.f,30.f,feel.cents)*.01;
        const double db=(2*e.uniform()-1)*jlimit(0.f,3.f,feel.levelDb);
        v.level*=float(std::pow(10.,db/20.));
        // Skip in playback direction. When playback begins inside the loop,
        // vary its initial phase without shortening subsequent iterations.
        auto available=v.end-v.begin-1;
        if(v.mode==2)available=pad.reverse?v.end-v.loopEnd:v.loopBegin-v.begin;
        const bool startInLoop=v.mode==2&&available==0;
        if(startInLoop)available=v.loopEnd-v.loopBegin-1;
        const int64 cap=std::min<int64>(available,std::llround(s->rate*.001*jlimit(0.f,10.f,feel.offsetMs)));
        const int64 skip=int64(e.uniform()*double(cap+1));
        if(!startInLoop){
            if(pad.reverse)v.end-=skip;
            else v.begin+=skip;
        }
        v.position+=v.direction*skip;
    }
    const auto pitch=jlimit(-144.,144.,double(pad.tune)+semitones+(kit.keyboard?note-pad.root:0)+deviation);
    v.step=s->rate/host*std::exp2(pitch/12.);
    v.fadeIn=pad.fadeIn*0.001*host*v.step;
    v.attackLeft=int(std::ceil(v.fadeIn/v.step));
    v.fadeOut=pad.fadeOut*0.001*host*v.step;
    v.colour.start(feel,strength,host);
    if(s->reader){
        const auto page=int64(v.position)/pageSize*pageSize;
        e.pages.request(s,page);
        e.pages.request(s,page+v.direction*pageSize);
        if(v.mode==2) e.pages.request(s,(pad.reverse?v.loopEnd-1:v.loopBegin)/pageSize*pageSize);
    }
}
void Engine::release(int note){
    for(auto& v:impl->voices)
        if(v.sample && v.source==note && v.mode!=0 && !v.release) v.release=impl->fade;
}
void Engine::releaseHeld(){
    for(auto& v:impl->voices)
        if(v.sample && v.mode!=0 && !v.release) v.release=impl->fade;
}
void Engine::stop(){
    for(auto& v:impl->voices)
        if(v.sample && !v.release) v.release=impl->fade;
}

void Engine::render(AudioBuffer<float>& pads,int start,int length,const Settings& settings,std::bitset<128>* active){
    renderVoices(pads,start,length,active,&settings);
}
void Engine::audition(const SamplePtr& sample){
    auto& e=*impl;
    auto& current=e.preview[0];
    e.preview[1]=std::move(current);
    e.preview[1].release=e.fade;
    current={};
    if(!sample)return;
    current.sample=sample;
    current.end=sample->frames;
    current.step=sample->rate/e.rate.load();
    if(sample->reader)e.pages.request(sample,0);
}
void Engine::mixPreview(AudioBuffer<float>& output,int length,float target){
    auto& e=*impl;
    if(output.getNumChannels()<2||length>e.previewMix.getNumSamples()||length>output.getNumSamples())return;
    if(!e.preview[0].sample&&!e.preview[1].sample){
        e.previewLevel.setCurrentAndTargetValue(target);
        return;
    }
    e.previewMix.clear(0,length);
    renderVoices(e.previewMix,0,length,nullptr,nullptr);
    e.previewLevel.setTargetValue(target);
    for(int i=0;i<length;++i){
        auto gain=e.previewLevel.getNextValue();
        for(int ch=0;ch<2;ch++)output.addSample(ch,i,e.previewMix.getSample(ch,i)*gain);
    }
}
void Engine::renderVoices(AudioBuffer<float>& pads,int start,int length,std::bitset<128>* active,const Settings* settings){
    const bool monitor=!settings;
    auto& e=*impl;
    if(start<0 || length<=0 || start>pads.getNumSamples()-length) return;
    auto voices=monitor?std::span<Voice>(e.preview):std::span<Voice>(e.voices);
    for(auto& v:voices){
        if(!v.sample || 2*v.note+1>=pads.getNumChannels()) continue;
        if(active)active->set((size_t)v.note);
        auto& s=*v.sample;
        // Decay is time to -60 dB after attack. Change the slope, never reset
        // a running envelope when an Amount ramp or a knob moves.
        const float ms=monitor?0.f:settings->pads[v.note].decayMs;
        if(ms!=v.decayTime){
            v.decayTime=ms;
            v.decayStep=ms>0?std::exp(-6907.755278982137/(std::max(5.f,ms)*e.rate.load())):1.;
        }
        auto left=pads.getWritePointer(v.note*2,start);
        auto right=pads.getWritePointer(v.note*2+1,start);
        const auto* filter=v.step<=1.?&e.up:
            s.down && s.down->cutoffStep==v.step?s.down.get():nullptr;
        const double cutoff=PitchBank::bands/std::max(1.,v.step);
        const int lo=jlimit(1,PitchBank::bands-1,int(cutoff));
        const auto weight=float(cutoff-lo);
        bool table=filter||cutoff>=1.;
       #if CCD_ENGINE_TEST
        if(referenceFilter)table=false;
       #endif
        const auto tailStart=s.frames-s.tail.getNumSamples();
        const int head=s.head.getNumSamples();
        Pages::Page* page=nullptr;
        int64 requested=-1;
        for(int i=0;i<length;++i){
            const auto idx=int64(v.position);
            const auto base=idx/pageSize*pageSize;
            if(s.reader && base!=requested){
                if(page) --page->pins;
                page=nullptr;
                requested=base;
                if(v.lastPage!=base){
                    v.lastPage=base;
                    e.pages.request(v.sample,base+v.direction*pageSize);
                    e.pages.request(v.sample,base+v.direction*pageSize*2);
                }
                if(base+pageSize+half>head && base-half<tailStart){
                    page=e.pages.pin(s,base);
                    if(!page){
                        e.pages.request(v.sample,base);
                        if(e.offline){
                            // Accelerated export may outrun disk prefetch. Bound
                            // the wait in case the source drive disappears.
                            auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(250);
                            while(!page && std::chrono::steady_clock::now()<until){
                                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                page=e.pages.pin(s,base);
                                if(!page)e.pages.request(v.sample,base);
                            }
                        }
                    }
                }
            }
            auto at=[&](int c,int64 k)->float{
                if(k<v.begin || k>=v.end) return 0;
                if(k<head) return s.head.getReadPointer(c)[k];
                if(k>=tailStart) return s.tail.getReadPointer(c)[k-tailStart];
                return page?page->data.getReadPointer(c)[k-base+half]:0.f;
            };
            auto audio=[&](int c){
                if(v.step==1.) return at(c,idx);
                if(table && idx>=v.begin+half-1 && idx+half<v.end){
                    const float* src=nullptr;
                    const auto first=idx+1-half;
                    if(idx+half<head)src=s.head.getReadPointer(c)+first;
                    else if(first>=tailStart)src=s.tail.getReadPointer(c)+(first-tailStart);
                    else if(page)src=page->data.getReadPointer(c)+(first-base+half);
                    if(src){
                        const auto f=v.position-idx;
                        if(filter)return filter->read(src,f);
                        const auto a=e.pitchBank.tables[lo].read(src,f);
                        const auto b=e.pitchBank.tables[lo+1].read(src,f);
                        return a+weight*(b-a);
                    }
                }
                // Trim edges, missing pages or extreme ratios above 256 need exact bounds/cutoff.
                return e.sinc.interpolate(v.position,v.step,[&](int64 k){return at(c,k);});
            };
            auto gain=v.level*float(v.envelope);
            if(v.attackLeft>0)--v.attackLeft;
            else if(ms>0 && v.envelope>0.){
                v.envelope*=v.decayStep;
                if(v.envelope<1.e-10)v.envelope=0.;
            }
            if(v.release) gain*=float(v.release)/e.fade;
            if(v.fadeIn>0 || v.fadeOut>0){
                auto a=v.position-v.begin,b=std::max(0.,v.end-1-v.position);
                if(v.direction<0) std::swap(a,b);
                if(v.fadeIn>0) gain*=float(std::min(1.,a/v.fadeIn));
                if(v.fadeOut>0) gain*=float(std::min(1.,b/v.fadeOut));
            }
            auto l=audio(0);
            auto r=s.channels==1?l:audio(1);
            if(v.colour.active)v.colour.process(l,r,s.channels==1);
            left[i]+=l*gain;
            right[i]+=r*gain;
            v.position+=v.direction*v.step;
            if(v.mode==2){
                const double span=double(v.loopEnd-v.loopBegin);
                if(v.direction>0 && v.position>=v.loopEnd)
                    v.position=v.loopBegin+std::fmod(v.position-v.loopBegin,span);
                if(v.direction<0 && v.position<v.loopBegin){
                    v.position=v.loopEnd-std::fmod(v.loopBegin-v.position,span);
                    if(v.position>=v.loopEnd) v.position=double(v.loopBegin);
                }
            }
            if((v.release && --v.release==0) || v.position<v.begin || v.position>=v.end){
                v.sample.reset();
                break;
            }
        }
        if(page) --page->pins;
    }
}
}

