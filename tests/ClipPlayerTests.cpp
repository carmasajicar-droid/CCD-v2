#include "ClipPlayer.h"
#include <gtest/gtest.h>
#include <thread>
namespace ccd {
namespace {
struct ClipPlayback : ::testing::Test {
    ClipPlayer player;
    MidiClip clip;
    ClipOptions opts;
    RoleConfig roles;
    MidiBuffer midi;
    void SetUp() override {
        midi.ensureSize(512*1024);
        clip.hits={{0,.25,36,110},{.5,.125,42,58},{1,.5,38,127}};
        clip.endBeat=2;
    }
    void compile(){player.compile(clip,opts,roles);}
    std::vector<int> render(int n,double ppq,bool playing=true,double bar=0,double from=0){
        midi.clear();player.render(midi,n,48000,120,ppq,playing,bar,from);
        std::vector<int> ons;
        for(auto event:midi)if(event.getMessage().isNoteOn())ons.push_back(event.samplePosition);
        return ons;
    }
};
TEST_F(ClipPlayback,GridPositionAcrossPagesAndLoop){
    clip.endBeat=12;compile();
    render(128,5.25);EXPECT_DOUBLE_EQ(player.loopPosition(),5.25);
    render(128,13.);EXPECT_DOUBLE_EQ(player.loopPosition(),1.);
    render(128,0,false);EXPECT_LT(player.loopPosition(),0);
    opts.fileTempo=true;compile();
    render(128,5.25);EXPECT_DOUBLE_EQ(player.loopPosition(),2.625);
}
TEST_F(ClipPlayback,ManualLoopAndEditSnapAreIndependentOfPlayback){
    clip.hits[0].beat=13./960.;
    EXPECT_DOUBLE_EQ(opts.snapBeat(clip.hits[0].beat),clip.hits[0].beat);
    opts.editSnap=.25;
    EXPECT_DOUBLE_EQ(opts.snapBeat(clip.hits[0].beat+.5),.5);
    opts.end=4.;
    compile();
    EXPECT_EQ(render(96000,0),(std::vector<int>{325,12000,24000}));
    EXPECT_EQ(render(330,4.),(std::vector<int>{325}));
    opts.end=0;compile();
    EXPECT_EQ(render(96000,0),(std::vector<int>{325,12000,24000,48325,60000,72000}));
    EXPECT_DOUBLE_EQ(clip.hits[0].beat,13./960.);
}
TEST_F(ClipPlayback,BlockSeamAndStops){
    compile();EXPECT_EQ(render(12000,0),std::vector<int>{0});
    EXPECT_EQ(midi.getNumEvents(),2);EXPECT_EQ(midi.getLastEventTime(),6000);
    EXPECT_EQ(render(12000,.5),std::vector<int>{0});
    EXPECT_EQ(render(128,1),std::vector<int>{0});
    EXPECT_TRUE(render(128,1,false).empty());EXPECT_EQ(midi.getNumEvents(),1);
    EXPECT_TRUE(render(128,0,false).empty());EXPECT_EQ(midi.getNumEvents(),0);
}
TEST_F(ClipPlayback,FileTempoAndLoop){
    clip.tempos.push_back({1,.5,60});opts.fileTempo=true;compile();
    EXPECT_EQ(render(72000,0),(std::vector<int>{0,12000,24000}));
    EXPECT_EQ(midi.getLastEventTime(),48000);
    EXPECT_EQ(render(128,3),std::vector<int>{0});
}
TEST_F(ClipPlayback,NextBarUsesHostMeter){
    opts.barSync=true;compile();
    EXPECT_TRUE(render(23999,5,true,3,3).empty());
    EXPECT_EQ(render(100,6-1./24000,true,3,3),std::vector<int>{1});
    EXPECT_EQ(render(24000,9,true,3,9),(std::vector<int>{0,12000}));
}
TEST_F(ClipPlayback,CustomMapMasksAndDirect){
    roles.map=3;roles.custom[42]=38;opts.solo[38]=true;compile();
    EXPECT_EQ(render(48000,0),(std::vector<int>{12000,24000}));
    roles.enabled=false;compile();EXPECT_EQ(render(48000,0),std::vector<int>{24000});
    opts.mute[38]=true;compile();EXPECT_TRUE(render(48000,0).empty());
}
TEST_F(ClipPlayback,RegionAndQuantize){
    opts.start=.25;opts.end=1.25;opts.quantize=.25;
    clip.hits[1].beat=.48;compile();
    EXPECT_EQ(render(48000,0),(std::vector<int>{6000,18000,30000,42000}));
    opts.quantize=0;compile();EXPECT_EQ(render(10000,0),std::vector<int>{5520});
}
TEST_F(ClipPlayback,HumanizedBounceIsDeterministic){
    opts.humanize=.085;compile();auto whole=render(48000,0);
    render(128,0,false);std::vector<int> pieces;
    for(int i=0;i<48000;i+=128){
        for(int p:render(128,i/24000.))pieces.push_back(i+p);
    }
    EXPECT_EQ(whole,pieces);EXPECT_EQ(whole.size(),3u);
}
TEST_F(ClipPlayback,ScheduleReplacements){
    compile();
    std::thread ui([&]{for(int i=0;i<800;++i){opts.mute[38]=i%2;compile();}});
    for(int i=0;i<800;++i)render(128,i/24000.);
    ui.join();
    EXPECT_EQ(render(48000,0),(std::vector<int>{0,12000}));
}
}
}
