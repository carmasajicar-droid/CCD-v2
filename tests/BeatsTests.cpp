#include "Beats.h"
#include <gtest/gtest.h>
#include <thread>

namespace ccd {
namespace {
struct BeatsTest:testing::Test{
    Beats beats;
    std::array<Sound,128> pads{};
    MidiBuffer midi;
    void SetUp()override{
        for(auto n:{35,36,38,42,46}){
            pads[n].name="hit";pads[n].category=n<=36?"Kick":n==38?"Snare":n==42?"ClosedHat":"OpenHat";
        }
        midi.ensureSize(512*1024);
    }
    void render(int samples,double ppq,bool play=true){
        midi.clear();beats.render(midi,samples,48000,120,ppq,play);
    }
    std::vector<int> onsets(){
        std::vector<int> result;
        for(auto m:midi)if(m.getMessage().isNoteOn())result.push_back(m.samplePosition);
        return result;
    }
};
TEST_F(BeatsTest,SwingRatchetsMutedAndFallback){
    auto p=JSON::parse(R"({"swing":0.5,"lanes":[
        {"category":"Kick","note":22,"velocity":[120,95,113],"ratchet":[2],"probability":[1,1,0]},
        {"note":42,"velocity":[127],"mute":true},
        {"note":65,"velocity":[100]}]})");
    ASSERT_TRUE(beats.compile(p,pads));render(24000,0);
    EXPECT_EQ(onsets(),(std::vector<int>{0,4500,9000}));
    EXPECT_EQ(midi.getNumEvents(),6);
    for(auto m:midi)EXPECT_EQ(m.getMessage().getNoteNumber(),36);
}
TEST_F(BeatsTest,BlockBoundaryStopSeekAndLoop){
    ASSERT_TRUE(beats.compile(JSON::parse(R"({"lanes":[{"note":35,"velocity":[127,64]}]})"),pads));
    render(6000,0);EXPECT_EQ(onsets(),(std::vector<int>{0}));
    render(100,.25);ASSERT_EQ(midi.getNumEvents(),1);
    EXPECT_EQ((*midi.begin()).getMessage().getNoteNumber(),35);
    render(128,2);ASSERT_EQ(midi.getNumEvents(),1);
    EXPECT_TRUE((*midi.begin()).getMessage().isNoteOff());
    render(24000,3);EXPECT_TRUE(midi.isEmpty());
    render(128,4);EXPECT_EQ(onsets(),(std::vector<int>{0}));
    render(128,0,false);ASSERT_EQ(midi.getNumEvents(),1);
    EXPECT_TRUE((*midi.begin()).getMessage().isNoteOff());
    render(128,0,false);EXPECT_TRUE(midi.isEmpty());
}
TEST_F(BeatsTest,GrooveAndPatternSwap){
    auto pattern=JSON::parse(R"({"groove":"shuffle","lanes":[{"category":"ClosedHat","velocity":[0,100]}]})");
    ASSERT_TRUE(beats.compile(pattern,pads));render(8100,0);
    EXPECT_EQ(onsets(),(std::vector<int>{8000}));
    EXPECT_FALSE(beats.compile(var(),pads));
    ASSERT_TRUE(beats.compile(JSON::parse(R"({"lanes":[]})"),pads));
    render(128,8100./24000);ASSERT_EQ(midi.getNumEvents(),1);
    EXPECT_TRUE((*midi.begin()).getMessage().isNoteOff());
}
TEST_F(BeatsTest,ExportMatchesDeterministicProbability){
    ASSERT_TRUE(beats.compile(JSON::parse(R"({"bpm":120,"groove":"funk","lanes":[
       {"note":38,"velocity":[96,97,98,99],"ratchet":[2,1,3,4],"probability":[1,0.5,0.25,0.75]}]})"),pads));
    auto dest=File::createTempFile(".mid");
    ASSERT_TRUE(beats.exportMidi(dest).wasOk());
    MidiFile file;
    {FileInputStream input(dest);ASSERT_TRUE(file.readFrom(input));}
    dest.deleteFile();
    ASSERT_EQ(file.getNumTracks(),1);
    ASSERT_EQ(file.getTimeFormat(),960);
    EXPECT_EQ(file.getLastTimestamp(),15360);
    render(96000*4,0);auto expected=onsets();
    bool tempo=false;
    size_t count=0;int balance=0;
    for(auto x:*file.getTrack(0)){
        const auto& m=x->message;
        if(m.isTempoMetaEvent()){EXPECT_NEAR(m.getTempoSecondsPerQuarterNote(),.5,1e-6);tempo=true;}
        if(m.isNoteOff())--balance;
        if(m.isNoteOn()){
            ASSERT_LT(count,expected.size());
            EXPECT_NEAR(m.getTimeStamp()*25,expected[count],13);
            ++count;++balance;
        }
    }
    EXPECT_TRUE(tempo);EXPECT_EQ(count,expected.size());EXPECT_EQ(balance,0);
}
TEST_F(BeatsTest,ConcurrentPublication){
    auto a=JSON::parse(R"({"lanes":[{"note":36,"velocity":[100]}]})");
    auto b=JSON::parse(R"({"lanes":[{"note":38,"velocity":[84]}]})");
    ASSERT_TRUE(beats.compile(a,pads));
    std::thread ui([&]{for(int n=0;n<1000;n++)beats.compile(n%2?a:b,pads);});
    for(int n=0;n<1000;n++){
        render(6000,0);
        EXPECT_EQ(midi.getNumEvents(),2);
    }
    ui.join();
}
}
}
