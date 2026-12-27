#include "MidiClip.h"
#include <gtest/gtest.h>
#include <numeric>

namespace ccd {
namespace {
using Bytes=std::vector<unsigned char>;
MemoryBlock smf(int division,const std::vector<Bytes>& tracks){
    juce::MemoryOutputStream out;
    out.write("MThd",4);out.writeIntBigEndian(6);
    out.writeShortBigEndian(tracks.size()>1?1:0);
    out.writeShortBigEndian((short)tracks.size());out.writeShortBigEndian((short)division);
    for(auto& t:tracks){
        out.write("MTrk",4);out.writeIntBigEndian((int)t.size());
        out.write(t.data(),t.size());
    }
    return out.getMemoryBlock();
}
std::array<int,128> identity(){
    std::array<int,128> map;std::iota(map.begin(),map.end(),0);return map;
}
TEST(ClipFile,RunningStatusAndRepeatedKeys){
    auto data=smf(96,{{0,0x99,36,90,12,36,101,12,36,0,24,36,0,0,120,88,48,120,0,0,255,47,0}});
    MidiClip c;c.name="input";
    ASSERT_TRUE(parseClip(data,c).wasOk());ASSERT_EQ(c.hits.size(),3u);
    EXPECT_EQ(c.name,"input");EXPECT_DOUBLE_EQ(c.endBeat,1);
    EXPECT_EQ(c.hits[0].channel,10);EXPECT_DOUBLE_EQ(c.hits[0].length,.25);
    EXPECT_DOUBLE_EQ(c.hits[1].beat,.125);EXPECT_DOUBLE_EQ(c.hits[1].length,.375);
    EXPECT_EQ(c.hits[1].velocity,101);EXPECT_EQ(c.hits[2].note,120);
}
TEST(ClipFile,TempoMeterTypeOneChannelSelectionAndRemap){
    auto data=smf(96,{
        {0,255,81,3,7,161,32,96,255,81,3,15,66,64,0,255,88,4,7,3,24,8,96,255,47,0},
        {0,0x90,60,55,96,60,0,0,255,47,0},
        {0,255,3,4,'D','r','u','m',0,0x99,36,127,96,36,0,0,255,47,0}});
    MidiClip c;ASSERT_TRUE(parseClip(data,c).wasOk());
    ASSERT_EQ(c.tracks.size(),3u);EXPECT_EQ(c.tracks[2],"Drum");EXPECT_EQ(c.channel,10);
    EXPECT_DOUBLE_EQ(c.barAt(.5),4);EXPECT_DOUBLE_EQ(c.barAt(1),3.5);
    EXPECT_DOUBLE_EQ(c.secondsAt(2),1.5);EXPECT_DOUBLE_EQ(c.beatAt(.75),1.25);
    auto map=identity();map[36]=45;MemoryBlock output;
    ASSERT_TRUE(writeClip(c,output,map).wasOk());
    MidiClip d;ASSERT_TRUE(parseClip(output,d).wasOk());
    ASSERT_EQ(d.hits.size(),1u);EXPECT_EQ(d.hits[0].note,45);
    EXPECT_EQ(d.hits[0].velocity,127);EXPECT_DOUBLE_EQ(d.endBeat,2);
    EXPECT_DOUBLE_EQ(d.barAt(1),3.5);EXPECT_DOUBLE_EQ(d.bpmAt(1),60);
    c.track=1;c.channel=0;ASSERT_TRUE(writeClip(c,output,map).wasOk());
    ASSERT_TRUE(parseClip(output,d).wasOk());ASSERT_EQ(d.hits.size(),1u);
    EXPECT_EQ(d.hits[0].note,60);EXPECT_TRUE(d.pitched);
    auto backup=output;map[60]=-1;EXPECT_TRUE(writeClip(c,output,map).failed());EXPECT_EQ(output,backup);
}
TEST(ClipFile,NonGridEditKeepsOtherTrackAndSource){
    auto raw=smf(960,{{13,0x99,37,106,65,37,0,9,38,100,26,38,0,0,255,47,0},
                      {63,0x91,51,89,29,51,0,0,255,47,0}});
    auto original=raw;
    MidiClip c;ASSERT_TRUE(parseClip(raw,c).wasOk());ASSERT_EQ(c.hits.size(),3u);
    auto second=c.hits[1];auto moved=c.hits[0];
    moved.beat=47./961.;moved.length=11./963.;moved.velocity=73;
    ASSERT_EQ(c.editHit(0,&moved),0);
    ASSERT_EQ(c.editHit(2,nullptr),0);
    auto extra=moved;extra.note=48;extra.beat=.232;
    ASSERT_EQ(c.editHit(-1,&extra),2);
    MidiClip restored;ASSERT_TRUE(parseClip(raw,restored).wasOk());
    ASSERT_TRUE(restored.restoreHits(c.noteEdits));ASSERT_EQ(restored.hits.size(),3u);
    EXPECT_EQ(restored.hits[0].beat,moved.beat);EXPECT_EQ(restored.hits[0].length,moved.length);
    EXPECT_EQ(restored.hits[0].velocity,73);EXPECT_EQ(restored.hits[0].note,37);
    EXPECT_EQ(restored.hits[1].track,1);EXPECT_EQ(restored.hits[1].channel,2);
    EXPECT_EQ(restored.hits[1].beat,second.beat);EXPECT_EQ(restored.hits[2].note,48);
    EXPECT_FALSE(restored.restoreHits(c.noteEdits.dropLastCharacters(1)));
    EXPECT_EQ(restored.hits.size(),3u);EXPECT_EQ(raw,original);
    while(!c.hits.empty())ASSERT_EQ(c.editHit(0,nullptr),0);
    ASSERT_TRUE(restored.restoreHits(c.noteEdits));EXPECT_TRUE(restored.hits.empty());
}
TEST(ClipFile,AutomaticExtensionReversesAcrossReloadAndHistory){
    // Both tracks end on the same downbeat, with trailing rests after the hits.
    auto raw=smf(96,{{13,0x99,37,106,65,37,0,18,255,47,0},
                     {63,0x91,51,89,29,51,0,4,255,47,0}});
    MidiClip c;ASSERT_TRUE(parseClip(raw,c).wasOk());
    const auto original=c.hits;
    ASSERT_EQ(c.endBeat,1.);
    auto moved=original[0];moved.beat+=4.;moved.length=.4;moved.velocity=50;
    ASSERT_EQ(c.editHit(0,&moved),1);
    EXPECT_EQ(c.endBeat,moved.beat+.4);
    MidiClip restored;ASSERT_TRUE(parseClip(raw,restored).wasOk());
    ASSERT_TRUE(restored.restoreHits(c.noteEdits));
    EXPECT_FALSE(restored.canReplay(false));
    ASSERT_EQ(restored.editHit(1,&original[0]),0);
    EXPECT_EQ(restored.endBeat,1.);EXPECT_EQ(restored.hits,original);
    ASSERT_EQ(restored.replayHit(false),1);
    EXPECT_EQ(restored.hits,c.hits);EXPECT_EQ(restored.endBeat,c.endBeat);
    ASSERT_EQ(restored.replayHit(true),0);
    EXPECT_EQ(restored.endBeat,1.);
    ASSERT_EQ(c.editHit(1,nullptr),0);EXPECT_EQ(c.endBeat,1.);
    ASSERT_EQ(c.replaySize(false),2);ASSERT_EQ(c.replayHit(false),1);
    ASSERT_EQ(c.replayHit(false),0);EXPECT_EQ(c.hits,original);
    auto extra=original[0];extra.note=40;extra.length=3.;
    ASSERT_EQ(c.editHit(-1,&extra),1);
    EXPECT_FALSE(c.canReplay(true));EXPECT_EQ(c.endBeat,extra.beat+3.);
    ASSERT_EQ(c.replayHit(false),2);EXPECT_EQ(c.hits,original);
    ASSERT_EQ(c.replayHit(true),1);
    extra.length=.01;ASSERT_EQ(c.editHit(1,&extra),1);
    EXPECT_EQ(c.endBeat,1.);EXPECT_EQ(c.hits[2],original[1]);
    ASSERT_EQ(c.editHit(0,nullptr),0);ASSERT_EQ(c.replayHit(false),0);
    EXPECT_EQ(c.hits[0],original[0]);EXPECT_EQ(c.hits[1],extra);
}
TEST(ClipFile,SMPTETransitions){
    // 25 frames/s, 40 subframes, tempo switches after 500 ticks.
    auto data=smf(0xe728,{{0,0x99,38,86,0x83,0x74,255,81,3,15,66,64,
                            0x83,0x74,0x89,38,0,0,255,47,0}});
    MidiClip c;ASSERT_TRUE(parseClip(data,c).wasOk());ASSERT_EQ(c.hits.size(),1u);
    EXPECT_DOUBLE_EQ(c.hits[0].length,1.5);EXPECT_DOUBLE_EQ(c.secondsAt(1.5),1.);
    EXPECT_DOUBLE_EQ(c.beatAt(1.),1.5);
    auto drop=smf(0xe364,{{0,0x99,38,99,0x97,0x38,38,0,0,255,47,0}});
    ASSERT_TRUE(parseClip(drop,c).wasOk());EXPECT_NEAR(c.secondsAt(c.endBeat),1.001,1e-10);
}
TEST(ClipFile,DrumTrackWithoutChannelTen){
    auto data=smf(96,{{0,144,61,100,96,61,0,0,255,47,0},
                      {0,146,36,99,12,36,0,12,42,99,12,42,0,0,255,47,0}});
    MidiClip c;ASSERT_TRUE(parseClip(data,c).wasOk());
    EXPECT_EQ(c.track,1);EXPECT_EQ(c.channel,3);EXPECT_FALSE(c.pitched);
}
TEST(ClipFile,BadDataPreservesEarlierClip){
    MidiClip c;c.endBeat=8;c.hits.push_back({});
    for(auto& data:std::vector<MemoryBlock>{
        {},smf(0,{{}}),smf(96,{{0,36,127}}),smf(96,{{0,255,81,3,0,0,0}}),
        smf(96,{{0,0x99,36,127,0,255,3,99}}),smf(96,{{0,0x99,36,127,0,255,47}}),
        smf(96,{{0x80,0x80,0x80,0x80,0}}),smf(0xf020,{{0,0x99,36,127,0,255,47,0}}),
        smf(1,{{0,0x99,36,127,255,255,255,127,36,0,0,255,47,0}}),
        MemoryBlock(8u*1024*1024+1,true)})
        EXPECT_TRUE(parseClip(data,c).failed());
    EXPECT_EQ(c.endBeat,8);EXPECT_EQ(c.hits.size(),1u);
}
TEST(ClipFile,LongGapsAndLargeTrack){
    MidiClip c;c.ppq=960;c.endBeat=500000;
    for(int i=0;i<50000;i++)c.hits.push_back({i*.25,.125,36,100});
    c.hits.push_back({499999,.5,38,120});
    MemoryBlock b;ASSERT_TRUE(writeClip(c,b,identity()).wasOk());
    MidiClip out;ASSERT_TRUE(parseClip(b,out).wasOk());
    ASSERT_EQ(out.hits.size(),50001u);EXPECT_DOUBLE_EQ(out.endBeat,c.endBeat);
    EXPECT_DOUBLE_EQ(out.hits.back().beat,499999);
}
}
}
