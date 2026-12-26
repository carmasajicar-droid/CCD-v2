#include <gtest/gtest.h>
#include "Engine.h"
#include <cmath>

namespace {
using namespace ccd;

class FeelTest:public ::testing::Test {
protected:
    Engine engine;
    Kit kit;
    Settings settings;
    TemporaryFile file{".wav"};
    AudioBuffer<float> buffer{4,512};
    ccd::Expression& feel=settings.pads[1].feel;
    static float value(int i){return (i%2?1.f:-1.f)*(65+i%64)/256.f;}
    void SetUp() override {
        constexpr int n=2048;
        MemoryOutputStream data;
        data.write("RIFF",4);data.writeInt(36+4*n);
        data.write("WAVEfmt ",8);data.writeInt(16);
        data.writeShort(1);data.writeShort(2);
        data.writeInt(48000);data.writeInt(192000);
        data.writeShort(4);data.writeShort(16);
        data.write("data",4);data.writeInt(4*n);
        for(int i=0;i<n;++i){
            data.writeShort(short(value(i)*32768));data.writeShort(short(-value(i)*32768));
        }
        Sound s;s.file=file.getFile();s.loopStart=512;s.loopEnd=1023;
        ASSERT_TRUE(s.file.replaceWithData(data.getData(),data.getDataSize()));
        engine.prepare(48000,512);
        auto loaded=engine.load(s,128,false);ASSERT_TRUE(loaded);
        kit.pads[1].push_back(loaded);
    }
    void hit(float velocity=1){
        engine.prepare(48000,512);engine.trigger(1,velocity,kit,settings);
        buffer.clear();engine.render(buffer,0,512,settings);
    }
    float left(int i=0){return buffer.getSample(2,i);}
};
TEST_F(FeelTest,RoleChokeAndSourceRelease){
    settings.pads[1].mode=2;
    engine.trigger(1,1,kit,settings,181,0,128);
    engine.trigger(1,.5f,kit,settings,182,0,128);
    engine.release(181);
    buffer.clear();engine.render(buffer,0,512,settings);
    EXPECT_FLOAT_EQ(left(400),value(400)*.5f);
    engine.release(182);buffer.clear();engine.render(buffer,0,512,settings);
    EXPECT_FLOAT_EQ(left(400),0.f);
}
TEST_F(FeelTest,GainCurvesAndTransparentBypasses){
    for(int curve=0;curve<5;++curve){
        feel.curve=curve;hit(.25f);
        const float levels[]={.25f,.5f,.0625f,1.f,.15625f};
        for(int i=0;i<512;++i)EXPECT_EQ(left(i),value(i)*levels[curve]);
    }
    feel={};feel.hardware=true;feel.wet=0;hit();
    for(int i=0;i<512;++i)EXPECT_EQ(left(i),value(i));
    feel.wet=1;feel.drive=0;feel.bits=24;feel.rateHz=96000;feel.dacHz=24000;hit();
    for(int i=0;i<512;++i)EXPECT_EQ(left(i),value(i));
}
TEST_F(FeelTest,VelocityToneAndTransient){
    feel.lowpass=1;hit(.25f);EXPECT_LT(std::abs(left(200)),.02f);
    hit();EXPECT_EQ(left(200),value(200));
    feel={};feel.tilt=1;hit();EXPECT_GT(std::abs(left(200)),std::abs(value(200)));
    feel={};feel.transient=1;hit();
    EXPECT_GT(left(0)/value(0),left(400)/value(400));
    for(int i=0;i<512;++i)EXPECT_EQ(left(i),-buffer.getSample(3,i));
}
TEST_F(FeelTest,HoldBitsDacAndSaturation){
    feel.hardware=true;feel.bits=4;feel.drive=0;feel.rateHz=12000;feel.dacHz=24000;
    hit();EXPECT_EQ(left(),-.25f);
    for(int i=0;i<512;++i){
        EXPECT_EQ(left(i),left(i-i%4));
        EXPECT_EQ(left(i),-buffer.getSample(3,i));
    }
    feel.dacHz=500;hit();EXPECT_LT(std::abs(left()),.01f);
    feel.dacHz=24000;feel.drive=1;hit();EXPECT_GT(std::abs(left()),.25f);
    feel.wet=.5f;float target=(left()+value(0))*.5f;hit();EXPECT_NEAR(left(),target,1.e-6f);
}
TEST_F(FeelTest,IndependentDryWetAtEveryStage){
    for(int stage=0;stage<7;++stage){
        SCOPED_TRACE(stage);
        feel={};feel.lowpass=1;feel.tilt=1;feel.transient=1;
        feel.hardware=true;feel.bits=4;feel.drive=1;feel.rateHz=12000;feel.dacHz=1200;
        feel.stageWet.fill(0);
        hit(.25f);
        for(int i=0;i<512;++i)ASSERT_EQ(left(i),value(i)*.25f);
        feel.stageWet[stage]=1;hit(.25f);
        std::array<float,512> processed{};
        bool differs=false;
        for(int i=0;i<512;++i){
            processed[i]=left(i);
            differs|=std::abs(left(i)-value(i)*.25f)>.0001f;
        }
        EXPECT_TRUE(differs);
        feel.stageWet[stage]=.5f;hit(.25f);
        for(int i=0;i<512;++i)ASSERT_NEAR(left(i),(processed[i]+value(i)*.25f)*.5f,1.e-6f);
    }
}
TEST_F(FeelTest,HumanizeTriggerSnapshotAndMask){
    feel.human=true;feel.offsetMs=10;feel.levelDb=0;feel.cents=0;
    settings.pads[1].reverse=true;
    settings.pads[1].mode=2;
    float first=0;bool changed=false;
    for(int n=0;n<8;++n){
        hit();if(!n)first=left();else changed|=left()!=first;
    }
    EXPECT_TRUE(changed);
    feel.cents=30;feel.levelDb=3;feel.hardware=true;
    hit(.5f);
    std::bitset<128> seen;seen.set(9);
    for(int n=0;n<10;++n){
        buffer.clear();engine.render(buffer,0,512,settings,&seen);
        for(int i=0;i<512;++i)ASSERT_TRUE(std::isfinite(left(i)));
    }
    EXPECT_TRUE(seen.test(1)&&seen.test(9));EXPECT_EQ(seen.count(),2u);
    engine.prepare(48000,512);feel={};settings.pads[1].reverse=false;
    engine.trigger(1,1,kit,settings);feel.hardware=true;feel.bits=4;feel.transient=1;
    buffer.clear();engine.render(buffer,0,512,settings);
    for(int i=0;i<512;++i)EXPECT_EQ(left(i),value(i));
}
}
