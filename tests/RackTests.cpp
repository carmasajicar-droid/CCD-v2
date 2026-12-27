#include "Rack.h"
#include <gtest/gtest.h>
#include <cmath>
#include <chrono>
#include <iostream>
#if JUCE_WINDOWS
#include <windows.h>
#include <psapi.h>
#endif
namespace ccd {
namespace {
double privateMiB(){
#if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX mem{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem)))
        return double(mem.PrivateUsage)/1048576.;
#endif
    return 0;
}
}
TEST(RackProbe,MemoryAndSound){
    // The processor owns a pair of racks (normal and morph path).
    constexpr int hz=48000,block=128;
    {
        std::array<Rack,6> racks;
        auto base=privateMiB();
        for(int instance=1;instance<=3;++instance){
            for(int path=0;path<2;++path)racks[2*(instance-1)+path].prepare(hz,block);
            std::cout<<"RackProbe instances="<<instance<<" private_delta_MiB="<<privateMiB()-base<<std::endl;
        }
    }
    juce::ScopedNoDenormals noDenormals;
    for(int scenario:{-1,1,3,5,11,13,15}){
        int effect=scenario>=10?scenario-10:scenario;
        Settings s;
        Rack rack;rack.prepare(hz,block);
        auto& fx=s.rack.master;
        if(effect>=0)fx.fx[effect]=1;
        fx.matchComp=fx.matchSat=fx.diffuse=scenario>=10;
        AudioBuffer<float> in(2,hz),out(2,hz);in.clear();out.clear();
        // Fixed damped noise burst for the drum tail, steady two-tone for gain.
        unsigned seed=30675249;
        for(int i=0;i<hz;++i){
            seed=seed*1664525u+1013904223u;
            float t=float(i)/hz;
            float x=effect==5?(i<2400?std::exp(-t*105.f)*((seed>>8)/8388608.f-1.f)*.72f:0.f)
                             :.6f*std::sin(1174.956f*t)+.21f*std::sin(2891.42f*t);
            for(int ch=0;ch<2;++ch)in.setSample(ch,i,x);
        }
        rack.trigger(0,1);
        auto start=std::chrono::steady_clock::now();
        rack.process(in,out,0,hz,s);
        auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        auto* x=out.getReadPointer(0);
        auto peak=out.getMagnitude(0,hz);
        EXPECT_GT(peak,0.f);EXPECT_TRUE(std::isfinite(peak));
        float rms=out.getRMSLevel(0,4800,hz-4800);
        if(scenario==11||scenario==13){EXPECT_NEAR(rms,.449484,.045);EXPECT_LT(peak,1.f);}
        std::cout<<"RackProbe effect="<<scenario<<" peak="<<peak<<" RMS="<<rms<<" cpu_ms_per_s="<<ms;
        if(effect==5){
            // Strongest normalized repeat between 20 and 50 ms, after the excitation ends.
            double repeat=0;
            for(int lag=960;lag<=2400;++lag){
                double ab=0,aa=0,bb=0;
                for(int i=3600;i<12000;++i){
                    double a=x[i],b=x[i+lag];ab+=a*b;aa+=a*a;bb+=b*b;
                }
                repeat=std::max(repeat,std::abs(ab)/std::sqrt(1.e-32+aa*bb));
            }
            if(scenario==15)EXPECT_LT(repeat,.85);
            std::cout<<" tail_max_abs_corr_20_50ms="<<repeat;
        }
        std::cout<<std::endl;
    }
}
TEST(RackTest,SyncAndMatchState){
    Settings s;auto& m=s.rack.master;
    EXPECT_FALSE(stripFromVar(juce::JSON::parse(String("{\"delayMs\":80}"))).diffuse);
    EXPECT_FALSE(rackFromVar(JSON::parse(R"({"master":{},"returns":[]})")).returns[0].diffuse);
    m.matchComp=m.matchSat=true;m.delaySync=8;s.rack.lfoSync=15;
    EXPECT_EQ(s.rack,rackFromVar(rackToVar(s.rack)));
    EXPECT_FLOAT_EQ(Rack::beatLength(7),.5f);
    EXPECT_FLOAT_EQ(Rack::beatLength(8),.75f);
    EXPECT_FLOAT_EQ(Rack::beatLength(9),1.f/3);
    for(double tempo:{90.,120.,160.}){
        Rack rack;rack.prepare(48000,64);rack.setTempo(tempo);
        constexpr int size=32000;
        AudioBuffer<float> in(2,size),out(2,size);in.clear();out.clear();
        in.setSample(0,0,.4f);m.fx[6]=1;m.feedback=0;
        rack.process(in,out,0,size,s);
        int hit=int(48000*60*.75/tempo);
        ASSERT_NEAR(out.getMagnitude(0,hit-1,3),.4f,1.e-6f);
        EXPECT_FLOAT_EQ(out.getMagnitude(0,1,hit-2),0);
    }
}
TEST(RackTest,TempoRampKeepsContinuity){
    Settings s;auto& m=s.rack.master;
    m.delaySync=4;m.fx[6]=1;m.feedback=.2f;s.rack.lfoSync=9;
    m.mods[0]={1,0,.25f,1};
    AudioBuffer<float> in(2,128),out(2,128);
    Rack rack;rack.prepare(48000,128);
    float last=0;
    for(int k=0;k<700;++k){
        rack.setTempo(80+double(k)*.17);
        if(k==300)s.rack.lfoSync=13;
        if(k==500)s.rack.lfoSync=0;
        in.clear();out.clear();
        for(int i=0;i<128;++i)in.setSample(0,i,.3f*std::sin((128*k+i)*.037f));
        rack.process(in,out,0,128,s);
        for(int i=0;i<128;++i){
            float next=out.getSample(0,i);
            ASSERT_LT(std::abs(next-last),.08f);last=next;
        }
    }
}
TEST(RackTest,DelayStorageControlThread){
    Rack rack;
    Settings s;
    s.rack.master.fx[6]=1;s.rack.master.delayMs=80;
    rack.reserve(&s.rack);
    rack.prepare(48000,64);
    auto active=rack.delayBytes();
    rack.reserve(nullptr);rack.collect();
    auto idle=rack.delayBytes();
    EXPECT_LT(idle,4*1024*1024u);
    EXPECT_GT(active,idle);
    rack.reserve(nullptr,Rack::Layer::amount,&s.rack);
    EXPECT_EQ(rack.delayBytes(),active);
    AudioBuffer<float> pads(2,64),out(2,64);
    auto render=[&](bool pulse){
        pads.clear();out.clear();if(pulse)pads.setSample(0,0,.5f);
        rack.process(pads,out,0,64,s);
    };
    render(true);
    s.rack.master=Strip{};
    rack.reserve(nullptr,Rack::Layer::amount);rack.collect();
    EXPECT_EQ(rack.delayBytes(),active); // borrowed by an audible tail
    for(int block=1;block<=60;++block)render(false);
    EXPECT_FLOAT_EQ(out.getSample(0,0),.5f);
    s.rack.keepTails=false;render(false);rack.collect();
    EXPECT_EQ(rack.delayBytes(),idle);
    s.rack.pad[0].mods[0]={5,10,1,1};
    s.rack.macros[0]=1;s.rack.pad[0].delayMs=10;
    rack.reserve(&s.rack);
    for(int hz:{96000,48000,16000}){
        rack.prepare(hz,64);
        int n=(int)(hz*.001f*10);
        for(int i=0;i<=n/64;++i)render(i==0);
        EXPECT_FLOAT_EQ(out.getSample(0,n%64),.5f);
        std::cout<<"RackProbe modulatedDelay hz="<<hz<<" bytes="<<rack.delayBytes()<<std::endl;
    }
}
TEST(RackTest,AllPadDelaySlotsAndReclaim){
    Settings s;
    Rack rack;rack.prepare(16000,64);
    auto idle=rack.delayBytes();
    for(auto& d:s.rack.pad){d.fx[6]=1;d.delayMs=8;}
    rack.reserve(&s.rack,Rack::Layer::morph);
    AudioBuffer<float> pads(256,192),out(2,192);
    pads.clear();out.clear();
    for(int i=0;i<128;++i)pads.setSample(i*2,0,1.f/128.f);
    rack.process(pads,out,0,192,s);
    ASSERT_FLOAT_EQ(out.getSample(0,128),1.f);
    rack.reserve(nullptr,Rack::Layer::morph);
    rack.stopMorph();rack.collect();
    EXPECT_EQ(rack.delayBytes(),idle);
}
TEST(RackTest,IndividualWetEndpointsAndMidpoint){
    constexpr int n=1024;
    for(int effect=0;effect<11;++effect){
        SCOPED_TRACE(effect);
        auto render=[&](float wet){
            Rack rack;rack.prepare(16000,64);
            AudioBuffer<float> pads(2,n),out(2,n);
            pads.clear();out.clear();
            pads.setSample(0,0,.8123f);
            for(int j=1;j<160;++j)pads.setSample(0,j,.6201f);
            Settings s;
            auto& strip=s.rack.master;
            if(effect<7)strip.fx[effect]=.93f;
            else if(effect<9)strip.filters[effect-7]={1,300,.707f};
            else if(effect==9)strip.sweep=.95f;
            else strip.width=0;
            strip.delayMs=10;
            strip.wet[effect]=wet;
            rack.process(pads,out,0,n,s);
            return out;
        };
        auto dry=render(0),half=render(.5f),full=render(1);
        float change=0;
        for(int ch=0;ch<2;++ch)for(int j=0;j<n;++j){
            auto a=dry.getSample(ch,j),b=full.getSample(ch,j);
            ASSERT_EQ(a,ch==1||j>=160?0.f:j?.6201f:.8123f);
            ASSERT_NEAR(half.getSample(ch,j),.5f*(a+b),2.e-6f);
            change=std::max(change,std::abs(a-b));
        }
        EXPECT_GT(change,.0001f);
    }
}
TEST(RackTest,WetOnlySendsNeverDoubleDry){
    for(int i:{0,1}){
        float reference=0;
        for(float wet:{1.f,.5f,0.f}){
            Rack rack;rack.prepare(16000,64);
            Settings s;
            if(i==0)s.pads[0].send=1;else s.rack.bus[s.pads[0].bus].send2=1;
            s.rack.returns[i].delayMs=10;
            s.rack.returns[i].wet[5+i]=wet;
            AudioBuffer<float> pads(2,1024),out(2,1024);
            pads.clear();out.clear();pads.setSample(0,0,.5f);
            rack.process(pads,out,0,1024,s);
            EXPECT_FLOAT_EQ(out.getSample(0,0),.5f);
            auto tail=out.getMagnitude(1,1023);
            if(wet==1){reference=tail;EXPECT_GT(reference,0);}
            EXPECT_NEAR(tail,wet*reference,1.e-6f);
        }
    }
}
TEST(RackTest,WetSmoothingAndRoundtrip){
    Rack rack;rack.prepare(16000,64);
    Settings s;
    auto& strip=s.rack.pad[0];
    strip.fx[3]=1;strip.wet[3]=0;
    s.rack.bus[2].wet[7]=.25f;
    s.rack.returns[1].wet[6]=.75f;
    s.rack.master.wet[10]=.625f;
    EXPECT_EQ(rackFromVar(JSON::parse(JSON::toString(rackToVar(s.rack),false,12))),s.rack);
    EXPECT_EQ(stripFromVar(JSON::parse("{}")).wet,Strip{}.wet);
    float last=.25f;
    for(float wet:{0.f,1.f,0.f}){
        strip.wet[3]=wet;
        AudioBuffer<float> pads(2,1024),out(2,1024);
        pads.clear();out.clear();
        for(int i=0;i<1024;++i)pads.setSample(0,i,.25f);
        rack.process(pads,out,0,1024,s);
        for(int i=0;i<1024;++i){
            auto x=out.getSample(0,i);
            ASSERT_LT(std::abs(x-last),.03f);
            last=x;
        }
        EXPECT_NEAR(last,wet?std::tanh(1.75f):.25f,1.e-6f);
    }
}
TEST(RackTest,FactoryStereoAndTrim){
    Rack rack;rack.prepare(16000,64);
    Settings s;
    auto& fx=s.rack.master;fx.width=0;fx.trim=.5f;
    AudioBuffer<float> pads(256,64),out(2,64);
    pads.clear();out.clear();pads.setSample(0,0,.5f);
    rack.process(pads,out,0,64,s);
    for(int i=0;i<2;++i)EXPECT_EQ(out.getSample(i,0),.125f);
    fx.ping=.75f;fx.gateMs=120;fx.sweep=.5f;
    EXPECT_EQ(rackFromVar(juce::JSON::parse(juce::JSON::toString(rackToVar(s.rack),false,12))),s.rack);
    EXPECT_EQ(rackFromVar(juce::JSON::parse("{}")),RackParams{});
}
TEST(RackTest,FactoryPingPong){
    Rack rack;rack.prepare(16000,64);
    Settings s;
    auto& fx=s.rack.master;fx.fx[6]=1;fx.delayMs=10;fx.ping=1;fx.feedback=.5f;
    AudioBuffer<float> pads(256,352),out(2,352);
    pads.clear();out.clear();
    for(int i=0;i<2;++i)pads.setSample(i,0,.5f);
    rack.process(pads,out,0,352,s);
    EXPECT_EQ(out.getSample(0,160),.5f);EXPECT_EQ(out.getSample(1,160),0);
    EXPECT_EQ(out.getSample(0,320),0);EXPECT_EQ(out.getSample(1,320),.25f);
}
TEST(RackTest,FactoryGateAndSweep){
    Rack rack;rack.prepare(16000,64);
    Settings s;
    auto& fx=s.rack.master;fx.fx[5]=1;fx.gateMs=60;fx.sweep=1;
    AudioBuffer<float> pads(256,1600),out(2,1600);
    pads.clear();out.clear();pads.setSample(0,0,1);rack.trigger(0,1);
    rack.process(pads,out,0,1600,s);
    EXPECT_GT(out.getMagnitude(0,32),0);
    EXPECT_LT(out.getMagnitude(0,1),.2f);
    EXPECT_GT(out.getMagnitude(460,300),.001f);
    EXPECT_LT(out.getMagnitude(960,640),1.e-9f);
}
TEST(RackTest,NativeNullAcrossSegments){
    Rack rack; rack.prepare(44100,32);
    Settings s;
    AudioBuffer<float> pads(256,137),out(2,137);
    pads.clear();out.clear();
    for(int i=1;i<136;++i){
        pads.setSample(72,i,(i-70)*.003f);
        pads.setSample(73,i,(i-45)*.006f);
    }
    rack.trigger(36,1.f);
    rack.process(pads,out,1,135,s);
    for(int i=1;i<136;++i){
        EXPECT_EQ(out.getSample(0,i),(i-70)*.003f);
        EXPECT_EQ(out.getSample(1,i),(i-45)*.006f);
    }
    EXPECT_EQ(out.getSample(0,0),0);
    EXPECT_EQ(out.getSample(1,136),0);
}
TEST(RackTest,BusAndDirectOutputs){
    Rack rack; rack.prepare(16000,64);
    Settings s;
    AudioBuffer<float> pads(256,64),out(6,64);
    pads.clear();out.clear();
    for(int note=0;note<5;++note)pads.setSample(note*2,0,1);
    s.pads[0].output=2;
    s.pads[1].bus=0;s.buses[0].output=1;s.buses[0].gain=.5f;
    s.pads[2].output=15;s.pads[2].gain=.25f;
    s.pads[3].mute=true;s.pads[4].pan=1;
    rack.process(pads,out,0,64,s);
    EXPECT_FLOAT_EQ(out.getSample(0,0),.25f);
    EXPECT_FLOAT_EQ(out.getSample(2,0),.5f);
    EXPECT_FLOAT_EQ(out.getSample(4,0),1.f);
}
TEST(RackTest,MacroAndRoundtrip){
    Settings s;
    s.rack.bus[5].mods[8]={5,0,-1.f,1.f};
    s.rack.macros[0]=.5f;
    s.rack.pad[127].filters[1]={3,4700.f,1.5f};
    s.rack.returns[1].delayMs=50;
    std::swap(s.rack.master.order[1],s.rack.master.order[4]);
    auto encoded=juce::JSON::toString(rackToVar(s.rack),false,12);
    EXPECT_TRUE(rackFromVar(juce::JSON::parse(encoded))==s.rack);
    Rack rack;rack.prepare(16000,64);
    AudioBuffer<float> pads(256,64),out(2,64);
    pads.clear();out.clear();pads.setSample(0,0,1.f);
    rack.process(pads,out,0,64,s);
    EXPECT_FLOAT_EQ(out.getSample(0,0),.5f);
}
TEST(RackTest,SwitchTopologyAndReturnToExactDry){
    Rack rack; rack.prepare(16000,64);
    Settings s;
    AudioBuffer<float> pads(256,64),out(2,64);
    auto block=[&]{
        pads.clear();out.clear();
        for(int i=0;i<64;++i)pads.setSample(0,i,.125f);
        rack.process(pads,out,0,64,s);
    };
    auto& strip=s.rack.master;
    block();
    strip.filters[0]={2,1500,.7f};
    block();
    EXPECT_EQ(out.getSample(0,0),.125f);
    for(int repeat=0;repeat<6;++repeat)block();
    EXPECT_NEAR(out.getSample(0,63),0.f,.0001f);
    strip.filters[0].type=1;
    block();
    EXPECT_NEAR(out.getSample(0,0),0.f,.0001f);
    strip.fx[0]=.8f;strip.fx[3]=.9f;
    s.master=.45f;
    for(int repeat=0;repeat<16;++repeat)block();
    float last=out.getSample(0,63);
    std::swap(strip.order[0],strip.order[3]);
    block();
    EXPECT_NEAR(out.getSample(0,0),last,.0001f);
    for(int repeat=0;repeat<12;++repeat)block();
    EXPECT_GT(std::abs(out.getSample(0,63)-last),.001f);
    s.master=1;strip=Strip{};
    for(int repeat=0;repeat<20;++repeat)block();
    for(int i=0;i<64;++i)EXPECT_EQ(out.getSample(0,i),.125f);
}
TEST(RackTest,PreserveOrClearOldDelayOnPresetChange){
    for(bool keep:{true,false}){
        Rack rack; rack.prepare(16000,64);
        Settings s;
        AudioBuffer<float> pads(256,64),out(2,64);
        s.rack.master.fx[6]=1;s.rack.master.delayMs=80;
        s.rack.keepTails=keep;
        for(int i=0;i<=20;++i){
            pads.clear();out.clear();
            if(i==0)pads.setSample(0,0,.5f);
            if(i==1)s.rack.master=Strip{};
            rack.process(pads,out,0,64,s);
        }
        EXPECT_EQ(out.getSample(0,0),keep?.5f:0.f);
    }
}
TEST(RackTest,InactiveVoiceKeepsPadDelay){
    Rack rack; rack.prepare(16000,64);
    Settings s;
    AudioBuffer<float> pads(256,64),out(2,64);
    s.rack.pad[36].fx[6]=1;s.rack.pad[36].delayMs=80;
    for(int i=0;i<=20;++i){
        pads.clear();out.clear();
        std::bitset<128> active;
        if(!i){pads.setSample(72,0,.5f);active.set(36);}
        rack.process(pads,out,0,64,s,&active);
    }
    EXPECT_EQ(out.getSample(0,0),.5f);
}
TEST(RackTest,DelayReturnAndStableEffects){
    Rack rack; rack.prepare(16000,64);
    Settings s;
    AudioBuffer<float> pads(256,64),out(2,64);
    s.rack.pad[0].send2=1;
    s.rack.returns[1].delayMs=10;
    for(int i=0;i<60;++i){
        pads.clear();out.clear();
        if(i==0)pads.setSample(0,0,1);
        if(i==3){
            s.rack.master.fx.fill(.6f);
            s.rack.master.filters={FilterParams{1,1000,.7f},FilterParams{2,200,.5f}};
            s.rack.master.parallel=true;
        }
        rack.process(pads,out,0,64,s);
        if(i==2)EXPECT_GT(out.getSample(0,32),.99f);
        for(int ch=0;ch<2;++ch)for(int j=0;j<64;++j)
            ASSERT_TRUE(std::isfinite(out.getSample(ch,j)));
    }
}
}
