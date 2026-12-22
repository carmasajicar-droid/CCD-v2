#include <gtest/gtest.h>
#include "Engine.h"
#include "Rack.h"
#include <chrono>
#include <iostream>

namespace {
using namespace ccd;
using Clock = std::chrono::steady_clock;
constexpr int block = 128;

File sampleRoot(){
    auto path = SystemStats::getEnvironmentVariable("CCD_SAMPLES",{});
    return path.isNotEmpty() ? File(path) :
        File::getSpecialLocation(File::userHomeDirectory)
            .getChildFile("Documents/Codex/2026-12-19/new-chat-2/work/PR80-VST/Samples");
}
double elapsed(Clock::time_point start){
    return std::chrono::duration<double>(Clock::now()-start).count();
}

struct Session {
    Engine engine;
    Rack rack;
    AudioBuffer<float> pads{256,block},output{2,block};
    Settings settings;
    Kit kit;

    explicit Session(int rate){
        engine.prepare(rate,block);
        rack.prepare(rate,block);
    }
    void start(int note,float v=1.f){
        engine.trigger(note,v,kit,settings);
        rack.trigger(note,v);
    }
    void render(int n=block){
        pads.clear();
        output.clear();
        std::bitset<128> active;
        engine.render(pads,0,n,settings,&active);
        rack.process(pads,output,0,n,settings,&active);
    }
};

TEST(RealLibrary,LegacyFormats){
    auto root=sampleRoot();
    for(auto folder:{"Roland SPD-8","Tama TS-305","Korg MS-10"})
        if(!root.getChildFile(folder).isDirectory()) GTEST_SKIP()<<"Set CCD_SAMPLES to the full collection";
    Session session(44100);
    int aiff=0,adpcmCount=0,legacy=0;
    for(auto folder:{"Roland SPD-8","Tama TS-305","Korg MS-10"}){
        for(auto f:root.getChildFile(folder).findChildFiles(File::findFiles,true,"*.wav")){
            SCOPED_TRACE(f.getFullPathName().toStdString());
            unsigned char header[36]{};
            FileInputStream stream(f);
            ASSERT_EQ(stream.read(header,36),36);
            if(!memcmp(header,"FORM",4)) ++aiff;
            else if(!memcmp(header,"RIFF",4) && ByteOrder::littleEndianShort(header+20)==2) ++adpcmCount;
            else if(!memcmp(header,"RIFF",4) && ByteOrder::littleEndianShort(header+20)==3 &&
                    ByteOrder::littleEndianShort(header+34)==16) ++legacy;
            else continue;
            Sound sound;
            sound.file=f;
            session.engine.prepare(44100,block);
            auto sample=session.engine.load(sound,128,false);
            ASSERT_TRUE(sample);
            session.kit.pads[36]={sample};
            session.start(36);
            float peak=0.f;
            for(int j=0;j<128;++j){
                session.render();
                for(int c=0;c<2;++c)
                    for(int i=0;i<block;++i){
                        auto x=session.output.getSample(c,i);
                        if(!std::isfinite(x)) FAIL()<<"Non-finite audio at "<<j*block+i;
                        peak=std::max(peak,std::abs(x));
                    }
            }
            EXPECT_GT(peak,0.f);
        }
    }
    EXPECT_EQ(aiff,22);
    EXPECT_EQ(adpcmCount,13);
    EXPECT_EQ(legacy,1);
}

TEST(RealLibrary,FR6FullNativeNullThroughRack){
    auto dir=sampleRoot().getChildFile("Acetone Rhythm-Ace-FR6");
    if(!dir.isDirectory()) GTEST_SKIP()<<"FR6 missing";
    Session session(44100);
    auto files=dir.findChildFiles(File::findFiles,true,"*.wav");
    ASSERT_EQ(files.size(),10);
    int64 frames=0;
    for(auto f:files){
        SCOPED_TRACE(f.getFileName().toStdString());
        Sound sound;
        sound.file=f;
        WavAudioFormat format;
        std::unique_ptr<AudioFormatReader> reference(format.createReaderFor(f.createInputStream().release(),true));
        ASSERT_TRUE(reference);
        ASSERT_EQ(reference->sampleRate,44100);
        auto sample=session.engine.load(sound,128,false);
        ASSERT_TRUE(sample);
        session.kit.pads[36]={sample};
        session.start(36);
        AudioBuffer<float> expected(2,block);
        for(int64 pos=0;pos<reference->lengthInSamples;pos+=block){
            auto n=int(std::min<int64>(block,reference->lengthInSamples-pos));
            ASSERT_TRUE(reference->read(&expected,0,n,pos,true,true));
            session.render(n);
            for(int c=0;c<2;++c){
                auto ref=expected.getReadPointer(reference->numChannels==1?0:c);
                ASSERT_EQ(memcmp(session.output.getReadPointer(c),ref,n*sizeof(float)),0)
                    <<"Channel "<<c<<", frame "<<pos;
            }
            frames+=n;
        }
        session.render();
        EXPECT_EQ(session.output.getMagnitude(0,block),0.f);
    }
    std::cout<<"FR6 native null: "<<frames<<" frames x 2 channels\n";
}

TEST(RealLibrary,RolandBK5LoadFirstBank){
    auto dir=sampleRoot().getChildFile("Roland BK-5");
    if(!dir.isDirectory()) GTEST_SKIP()<<"BK-5 missing";
    std::vector<Sound> sounds;
    for(auto f:dir.findChildFiles(File::findFiles,true,"*.wav")){
        Sound s;
        s.name=f.getFileNameWithoutExtension();
        s.category=classify(s.name);
        s.file=f;
        s.path=f.getRelativePathFrom(dir);
        sounds.push_back(s);
    }
    ASSERT_GE(sounds.size(),128u);
    auto banks=mapSounds(sounds,0);
    ASSERT_EQ(banks.size(),(sounds.size()+127)/128);
    Session session(44100);
    const auto start=Clock::now();
    for(int note=0;note<128;++note){
        const auto& pad=banks.front()[note];
        ASSERT_EQ(pad.size(),1u);
        auto& sound=sounds.at(pad.front());
        auto sample=session.engine.load(sound,512,false);
        ASSERT_TRUE(sample)<<sound.path.toStdString();
        session.kit.pads[note]={sample};
    }
    auto ms=1000*elapsed(start);
    std::cout<<"Roland BK-5 "<<sounds.size()<<" files, "<<banks.size()<<" banks; 128 loaded in "<<ms<<" ms\n";
    RecordProperty("load_ms",std::to_string(ms));
}

void voiceBenchmark(bool expressive){
    auto dir=sampleRoot().getChildFile("Acetone Rhythm-Ace-FR6");
    if(!dir.isDirectory()) GTEST_SKIP()<<"FR6 missing";
    for(int rate:{44100,48000}){
        Session session(rate);
        std::vector<SamplePtr> samples;
        for(auto f:dir.findChildFiles(File::findFiles,true,"*.wav")){
            Sound s;
            s.file=f;
            samples.push_back(session.engine.load(s,128,false));
            ASSERT_TRUE(samples.back());
        }
        ASSERT_EQ(samples.size(),10u);
        for(int note=0;note<32;++note){
            if(expressive){
                auto& f=session.settings.pads[note].feel;
                f.human=f.hardware=true;f.tilt=.25f;f.lowpass=.5f;f.transient=.35f;f.curve=1;
            }
            session.settings.pads[note].mode=2;
            session.kit.pads[note]={samples[note%samples.size()]};
            session.start(note,1.f/32.f);
        }
        for(int i=0;i<32;++i) session.render();
        auto start=Clock::now();
        constexpr int blocks=2048;
        float peak=0;
        for(int i=0;i<blocks;++i){
            session.render();
            peak=std::max(peak,session.output.getMagnitude(0,block));
        }
        double percent=100*elapsed(start)*rate/(blocks*block);
        EXPECT_TRUE(std::isfinite(peak));
        EXPECT_GT(peak,0.f);
        std::cout<<rate<<" Hz, 128 frames, 32 looped voices + Rack: "<<percent<<"% of realtime wall budget\n";
        ::testing::Test::RecordProperty("realtime_percent_"+std::to_string(rate),std::to_string(percent));
    }
}
TEST(RealLibrary,ThirtyTwoVoicesThroughRack){voiceBenchmark(false);}
TEST(RealLibrary,ThirtyTwoExpressiveVoices){voiceBenchmark(true);}
}

