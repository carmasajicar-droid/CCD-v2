#include <gtest/gtest.h>
#include "Engine.h"
#include <set>
#include <map>
#include <chrono>
#include <thread>

namespace {
using namespace ccd;

Sound makeSound(String label,String type){
    Sound s;
    s.name=label;
    s.category=type;
    return s;
}

TEST(EngineMapping, NaturalAndGM){
    std::vector<Sound> sounds{makeSound("Kick_10","Kick"),makeSound("Kick_2","Kick"),
        makeSound("SD","Snare"),makeSound("OH","OpenHat"),makeSound("CH","ClosedHat"),
        makeSound("Rim","Rim"),makeSound("Clap","Clap"),makeSound("Other","Other")};
    const auto banks=mapSounds(sounds,0);
    ASSERT_EQ(banks.size(),1u);
    for(auto [note,idx]:std::map<int,int>{{35,0},{36,1},{38,2},{46,3},{42,4},{37,5},{39,6},{40,7}})
        EXPECT_EQ(banks[0][note],std::vector<int>{idx});
    sounds[7].note=36;
    EXPECT_EQ(mapSounds(sounds,0).front()[36],std::vector<int>{7});
}

TEST(EngineMapping, LargeMachineAndLayers){
    std::vector<Sound> sounds;
    for(int n=0;n<500;++n){
        auto s=makeSound("Kick_"+String(n),"Kick");
        s.loudness=float(-n);
        sounds.push_back(s);
    }
    const auto banks=mapSounds(sounds,0);
    ASSERT_EQ(banks.size(),4u);
    std::set<int> unique;
    for(auto& bank:banks)
        for(auto& pad:bank){
            ASSERT_LE(pad.size(),1u);
            if(!pad.empty()) EXPECT_TRUE(unique.insert(pad.front()).second);
        }
    EXPECT_EQ(unique.size(),500u);
    EXPECT_EQ(mapSounds(sounds,0),banks);
    auto layers=mapSounds(sounds,3);
    ASSERT_EQ(layers.size(),1u);
    ASSERT_EQ(layers[0][36].size(),500u);
    EXPECT_EQ(layers[0][36].front(),499);
    EXPECT_EQ(layers[0][36].back(),0);
}

class Playback : public ::testing::Test {
protected:
    Engine engine;
    Kit kit;
    Settings settings;
    Sound sound;
    AudioBuffer<float> pads{256,512};
    TemporaryFile wav{".wav"};
    static float value(int i){return (1+(i%32))/64.f;}
    void SetUp() override {
        constexpr int n=24000;
        MemoryOutputStream data;
        data.write("RIFF",4); data.writeInt(36+4*n);
        data.write("WAVEfmt ",8); data.writeInt(16);
        data.writeShort(1); data.writeShort(2);
        data.writeInt(48000); data.writeInt(192000);
        data.writeShort(4); data.writeShort(16);
        data.write("data",4); data.writeInt(n*4);
        for(int i=0;i<n;++i){
            data.writeShort(short(value(i)*32768));
            data.writeShort(short(-value(i)*32768));
        }
        sound.file=wav.getFile();
        ASSERT_TRUE(sound.file.replaceWithData(data.getData(),data.getDataSize()));
        sound.loopStart=2;sound.loopEnd=4;
        engine.prepare(48000,512);
        pads.clear();
    }
    void TearDown() override {engine.prepare(48000,512);kit={};}
};

TEST_F(Playback, PinnedBudgetFallsBackAndRecovers){
    const auto fixed=engine.cacheBytes();
    std::vector<SamplePtr> pinned;
    for(int i=0;i<11;++i){
        sound.loopEnd=4+i;
        pinned.push_back(engine.load(sound,10,false));
        ASSERT_TRUE(pinned.back());
        ASSERT_EQ(engine.cacheLimitBytes(),10*1024*1024);
        ASSERT_LE(engine.cacheBytes(),engine.cacheLimitBytes());
    }
    // Ten full buffers fit. The eleventh fits only with streamed sustain.
    EXPECT_LT(engine.cacheBytes()-fixed,11*24000*2*4);
    sound.loopEnd=15;
    EXPECT_FALSE(engine.load(sound,10,false));
    pinned.clear();
    ASSERT_TRUE(engine.load(sound,10,false));
    EXPECT_LE(engine.cacheBytes(),engine.cacheLimitBytes());
    sound.loopEnd=16;
    EXPECT_FALSE(engine.load(sound,8,false));
    EXPECT_EQ(engine.cacheBytes(),fixed);
}

TEST_F(Playback, DecaySlopeRetriggerAndAutomation){
    settings.pads[36].decayMs=10;
    kit.pads[36]={engine.load(sound,64,false)};
    engine.trigger(36,1,kit,settings);
    engine.render(pads,0,481,settings);
    EXPECT_FLOAT_EQ(pads.getSample(72,0),value(0));
    EXPECT_NEAR(pads.getSample(72,480)/value(480),.001,1e-6);
    settings.pads[36].decayMs=0;
    engine.render(pads,481,31,settings);
    EXPECT_NEAR(pads.getSample(72,481)/value(481),pads.getSample(72,480)/value(480),.00002);
    pads.clear();
    engine.trigger(36,1,kit,settings);
    engine.render(pads,0,128,settings);
    EXPECT_NEAR(pads.getSample(72,0)/value(0),1.001,.00002);
}

TEST_F(Playback, KitSwitchLeavesOneShotsPlaying){
    auto sample=engine.load(sound,64,false);
    ASSERT_TRUE(sample);
    kit.pads[36]=kit.pads[38]={sample};
    settings.pads[38].mode=2;
    engine.trigger(36,1,kit,settings);
    engine.trigger(38,1,kit,settings);
    engine.releaseHeld();
    engine.render(pads,0,512,settings);
    EXPECT_EQ(pads.getSample(72,511),value(511));
    EXPECT_EQ(pads.getSample(76,511),0.f);
}

TEST_F(Playback, OfflineStreamMatchesNativeWithoutPacing){
    auto sample=engine.load(sound,10,true);
    ASSERT_TRUE(sample);
    engine.setOffline(true);
    kit.pads[36]={sample};
    engine.trigger(36,1,kit,settings);
    for(int pos=0;pos<24000;pos+=512){
        pads.clear();
        int n=std::min(512,24000-pos);
        engine.render(pads,0,n,settings);
        for(int i=0;i<n;++i){
            ASSERT_EQ(pads.getSample(72,i),value(pos+i));
            ASSERT_EQ(pads.getSample(73,i),-value(pos+i));
        }
    }
    engine.setOffline(false);
}

TEST_F(Playback, NativeNullAndOffset){
    for(bool stream:{false,true}){
        engine.prepare(48000,512);
        pads.clear();
        auto sample=engine.load(sound,64,stream);
        ASSERT_TRUE(sample);
        EXPECT_EQ(sample,engine.load(sound,64,stream));
        kit.pads[36]={sample};
        engine.trigger(36,1,kit,settings);
        engine.render(pads,13,499,settings);
        EXPECT_EQ(pads.getSample(72,12),0);
        for(int i=13;i<512;++i){
            ASSERT_EQ(pads.getSample(72,i),value(i-13));
            ASSERT_EQ(pads.getSample(73,i),-value(i-13));
        }
    }
}

TEST_F(Playback, GateLoopChokeAndReverse){
    auto sample=engine.load(sound,64,false);
    ASSERT_TRUE(sample);
    kit.pads[42]=kit.pads[46]={sample};
    settings.pads[46].mode=2;
    settings.pads[42].reverse=true;
    settings.pads[42].mode=1;
    settings.pads[42].choke=settings.pads[46].choke=1;
    engine.trigger(46,1,kit,settings);
    engine.render(pads,0,10,settings);
    EXPECT_EQ(pads.getSample(92,5),value(2));
    EXPECT_EQ(pads.getSample(92,9),value(3));
    engine.trigger(42,0.5f,kit,settings);
    engine.render(pads,10,230,settings);
    EXPECT_EQ(pads.getSample(84,10),value(23999)*0.5f);
    EXPECT_GT(pads.getSample(92,10),0);
    EXPECT_EQ(pads.getSample(92,239),0);
    engine.release(42);
    engine.render(pads,240,272,settings);
    EXPECT_EQ(pads.getSample(84,511),0);
}

TEST_F(Playback, HostRateAndKeyboard){
    engine.prepare(44100,512);
    auto sample=engine.load(sound,64,false);
    ASSERT_TRUE(sample);
    kit.keyboard=true;
    kit.pads[72]={sample};
    engine.trigger(72,1,kit,settings);
    engine.render(pads,0,512,settings);
    EXPECT_GT(pads.getMagnitude(144,0,512),0.1f);
    for(int i=0;i<512;++i){
        EXPECT_TRUE(std::isfinite(pads.getSample(144,i)));
        EXPECT_EQ(pads.getSample(144,i),-pads.getSample(145,i));
    }
}

TEST_F(Playback, LegacyPCM16StreamPastPreload){
    MemoryBlock original;
    ASSERT_TRUE(sound.file.loadFileAsData(original));
    original[20]=3;
    ASSERT_TRUE(sound.file.replaceWithData(original.getData(),original.getSize()));
    auto sample=engine.load(sound,64,true);
    ASSERT_TRUE(sample);
    kit.pads[36]={sample};
    engine.trigger(36,1,kit,settings);
    // Let the disk thread read ahead while the first block is playing.
    engine.render(pads,0,512,settings);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for(int pos=512;pos<24000;pos+=512){
        pads.clear();
        int n=std::min(512,24000-pos);
        engine.render(pads,0,n,settings);
        for(int i=0;i<n;++i){
            ASSERT_EQ(pads.getSample(72,i),value(pos+i)) << pos+i;
            ASSERT_EQ(pads.getSample(73,i),-value(pos+i)) << pos+i;
        }
    }
    MemoryBlock after;
    ASSERT_TRUE(sound.file.loadFileAsData(after));
    EXPECT_EQ(after,original);
}
}


#include <numeric>
namespace {
#include "Perf.inc"
}
