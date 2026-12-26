#include <gtest/gtest.h>
#include "AutoKit.h"
#include <algorithm>
#include <chrono>
#include <iostream>

namespace ccd {
namespace {
Sound fixture(String name,String category={}){
    Sound s;
    s.name=name;s.path=name+".wav";s.category=category;
    s.seconds=.75f;s.decay=.2f;s.loudness=-18;s.centroid=150;
    s.tonality=.65f;s.lowEnergy=.8f;s.highEnergy=.02f;s.noisiness=.03f;
    return s;
}
TEST(AutoKit,SideStickBrowserIndependentOfAssignedPlaybackSlot){
    AutoKit pool;RoleConfig cfg;
    pool.candidates[38]={1,2,3};
    std::array<Sound,128> pads;
    pads[38]=fixture("Snare 1","Snare");cfg.slots[38]=38;
    EXPECT_EQ(buildRoles(cfg,pads).roles[37].used,38);
    for(int rim:{-1,88}){
        if(rim==88)pool.candidates[88]={4,5};
        cfg.slots[37]=37;pads[37]=fixture("Snare 2","Snare");
        auto routes=buildRoles(cfg,pads);
        EXPECT_EQ(routes.roles[37].pad,37);
        EXPECT_EQ(routes.roles[38].pad,38);
        EXPECT_EQ(candidateRole(pool,cfg,37),rim==88?88:38);
        EXPECT_EQ(candidateRole(pool,cfg,39),38);
    }
    pool.candidates[88].clear();cfg.fallback[88]=37;
    EXPECT_EQ(candidateRole(pool,cfg,37),-1);
}
TEST(AutoKit,BassAndAudioEvidence){
    EXPECT_EQ(classifyRole(fixture("Bass Drum","Bass")),36);
    EXPECT_EQ(classifyRole(fixture("BD 01")),36);
    EXPECT_EQ(classifyRole(fixture("Attack Kick")),36);
    auto bass=fixture("Bass","Kick");bass.folder="Synth keys";
    EXPECT_EQ(classifyRole(bass),92);
    EXPECT_EQ(classifyRole(fixture("Bass synth")),92);
    for(auto name:{"Drum loop","FX impact","Ambience","Perc stem","Snare 120bpm"})
        EXPECT_EQ(classifyRole(fixture(name)),-1);
    auto longHit=fixture("Snare");longHit.decay=6;EXPECT_EQ(classifyRole(longHit),-1);
    auto s=fixture("0001");
    EXPECT_EQ(classifyRole(s),36);
    s.tonality=0;s.lowEnergy=.05f;s.highEnergy=.7f;s.noisiness=.3f;s.centroid=8200;
    EXPECT_EQ(classifyRole(s),42);s.decay=.45f;EXPECT_EQ(classifyRole(s),46);
    s.centroid=2700;EXPECT_EQ(classifyRole(s),38);
    s.name="Kick Snare";EXPECT_EQ(classifyRole(s),38);
    s.tonality=.92f;s.decay=.95f;s.name="Unknown";EXPECT_EQ(classifyRole(s),92);
}
TEST(AutoKit,VelocityAndRoundRobinFamilies){
    std::vector<Sound> s;
    for(auto name:{"bd_v127","bd_v1","bd_vel64","bd_hard","sd_rr2","sd_rr1","kick_b","kick_a",
                   "snare soft","snare med","snare hard"})s.push_back(fixture(name));
    auto kit=buildAutoKit(s);
    auto a=soundLayers(s,kit.candidates[36],2);
    EXPECT_EQ(a.mode,3);EXPECT_EQ(a.members,(std::vector<int>{1,2,3,0}));
    auto b=soundLayers(s,kit.candidates[38],4);
    EXPECT_EQ(b.mode,1);EXPECT_EQ(b.members,(std::vector<int>{5,4}));
    EXPECT_EQ(soundLayers(s,kit.candidates[36],6).members,(std::vector<int>{7,6}));
    EXPECT_EQ(soundLayers(s,kit.candidates[38],10).members,(std::vector<int>{8,9,10}));
    EXPECT_EQ(soundLayers(s,kit.candidates[38],128).mode,0);
}
TEST(AutoKit,MedoidNeutralAndSimilarity){
    std::vector<Sound> s;
    for(auto n:{"Kick extreme","Kick left","Kick normal","Kick right","Kick wet"})s.push_back(fixture(n));
    s[0].centroid=9500;s[0].lowEnergy=.1f;s[0].highEnergy=.92f;
    s[1].loudness=-20;s[3].loudness=-16;
    auto kit=buildAutoKit(s);
    ASSERT_EQ(kit.candidates[36].size(),5u);EXPECT_EQ(kit.candidates[36].front(),2);
    auto list=similarSounds(s,kit.candidates[36],4);
    EXPECT_EQ(list.front(),4);EXPECT_EQ(list.back(),0);
}
TEST(AutoKit,ThousandFilesGMDeterministic){
    std::vector<Sound> s;
    auto add=[&](int count,String name){
        for(int i=1;i<=count;i++)s.push_back(fixture(name+" "+String(i)));
    };
    add(300,"Kick");add(200,"Snare");
    add(50,"Closed Hat");add(50,"Pedal Hat");add(50,"Open Hat");
    add(50,"Tom Lo");add(50,"Tom Hi");add(100,"Bass Synth");
    for(auto n:{"Clap","Ride","Crash","Tambourine","Cowbell","Triangle"})add(25,n);
    ASSERT_EQ(s.size(),1000u);
    MidiMessageSequence seq;
    for(int n=35;n<=81;n++){
        auto on=MidiMessage::noteOn(10,n,(uint8)112);on.setTimeStamp(120*(n-35));seq.addEvent(on);
    }
    MidiFile gm;gm.setTicksPerQuarterNote(480);gm.addTrack(seq);
    MemoryOutputStream bytes;ASSERT_TRUE(gm.writeTo(bytes,0));
    MemoryInputStream input(bytes.getData(),bytes.getDataSize(),false);
    MidiFile parsed;ASSERT_TRUE(parsed.readFrom(input,false));
    auto time=std::chrono::steady_clock::now();
    auto kit=buildAutoKit(s);
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-time).count();
    RecordProperty("selection_ms",std::to_string(ms));
    ASSERT_EQ(kit.candidates[35].size()+kit.candidates[36].size(),300u);
    EXPECT_EQ(kit.candidates[92].size(),100u);
    EXPECT_EQ(kit.candidates,buildAutoKit(s).candidates);
    std::array<Sound,128> pads{};
    RoleConfig c;
    for(int r=27;r<=90;r++)if(!kit.candidates[r].empty()){
        pads[r]=s[kit.candidates[r].front()];c.slots[r]=r;
    }
    auto table=buildRoles(c,pads);
    StringArray played;
    for(auto event:*parsed.getTrack(0)){
        if(!event->message.isNoteOn())continue;
        int n=event->message.getNoteNumber();auto route=table.notes[n];
        if(route.pad<0)continue;
        if(n!=35&&n!=36)EXPECT_FALSE(pads[route.pad].name.startsWith("Kick"));
        EXPECT_FALSE(pads[route.pad].name.startsWith("Bass"));
        played.addIfNotAlreadyThere(pads[route.pad].name);
    }
    std::cout<<"1000-file GM selection: "<<ms<<" ms, "<<played.size()<<" unique sounds\n";
    EXPECT_GE(played.size(),12);
    std::reverse(s.begin(),s.end());
    auto reversed=buildAutoKit(s);
    for(int r=27;r<=90;r++)if(c.slots[r]>=0){
        ASSERT_FALSE(reversed.candidates[r].empty());
        EXPECT_EQ(pads[r].name,s[reversed.candidates[r].front()].name);
    }
}
}
}
