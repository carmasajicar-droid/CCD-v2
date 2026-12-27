#include <gtest/gtest.h>
#include "Capture.h"
using namespace juce;
TEST(Capture,BarBoundaryAndRelease){
 ccd::Capture recorder;recorder.arm(1);
 MidiBuffer m;m.addEvent(MidiMessage::noteOn(10,36,(uint8)117),50);
 recorder.process(m,100,1000,60,3.8,true,4,0);
 m.clear();m.addEvent(MidiMessage::noteOn(10,38,(uint8)84),100);
 m.addEvent(MidiMessage::noteOff(10,38),350);
 recorder.process(m,4100,1000,60,3.9,true,4,0);
 ASSERT_TRUE(recorder.ready());ccd::MidiClip c;ASSERT_TRUE(recorder.take(c).wasOk());
 ASSERT_EQ(c.hits.size(),1u);EXPECT_EQ(c.hits[0].note,38);EXPECT_EQ(c.hits[0].velocity,84);
 EXPECT_NEAR(c.hits[0].beat,0.,.0001);EXPECT_NEAR(c.hits[0].length,.25,.0001);
 EXPECT_DOUBLE_EQ(c.endBeat,4);EXPECT_FALSE(recorder.active());
}
TEST(Capture,StopCancelAndEmpty){
 ccd::Capture r;MidiBuffer m;ccd::MidiClip c;
 r.arm(2);r.process(m,64,44100,120,0,false);EXPECT_TRUE(r.active());
 r.cancel();EXPECT_FALSE(r.active());r.arm(1);
 r.process(m,64,44100,120,0,true);r.process(m,64,44100,120,0,false);
 EXPECT_TRUE(r.ready());EXPECT_TRUE(r.take(c).failed());
}
TEST(Capture,LocalTwoBarsTempoChangeAndEdit){
 ccd::Capture recorder;recorder.arm(2);
 MidiBuffer midi,pads;
 pads.addEvent(MidiMessage::noteOn(10,36,(uint8)110),0);
 midi.addEvent(MidiMessage::noteOn(2,38,(uint8)84),47);
 midi.addEvent(MidiMessage::noteOff(2,38),300);
 recorder.processLocal(midi,pads,2000,1000,120,0,false);
 ASSERT_TRUE(recorder.active());
 midi.clear();pads.clear();
 pads.addEvent(MidiMessage::noteOff(10,36),0);
 midi.addEvent(MidiMessage::noteOn(3,42,(uint8)79),1000);
 recorder.processLocal(midi,pads,4000,1000,60,0,false);
 ASSERT_TRUE(recorder.ready());ccd::MidiClip c;ASSERT_TRUE(recorder.take(c).wasOk());
 ASSERT_EQ(c.hits.size(),3u);EXPECT_EQ(c.endBeat,8.);
 EXPECT_EQ(c.hits[0].length,4.);EXPECT_EQ(c.hits[1].channel,2);
 EXPECT_NEAR(c.hits[1].beat,.094,1e-8);EXPECT_EQ(c.hits[2].beat,5.);
 EXPECT_EQ(c.bpmAt(0),120.);EXPECT_EQ(c.bpmAt(5),60.);
 auto hit=c.hits[1];hit.velocity=77;ASSERT_EQ(c.editHit(1,&hit),1);
 ASSERT_EQ(c.replayHit(false),1);EXPECT_EQ(c.hits[1].velocity,84);
}
TEST(Capture,LocalBackingAndEarlyStopThenFreshTake){
 ccd::Capture recorder;recorder.arm(4);
 MidiBuffer midi,pads;
 midi.addEvent(MidiMessage::noteOn(10,38,(uint8)64),100);
 midi.addEvent(MidiMessage::noteOn(10,36,(uint8)100),300);
 recorder.processLocal(midi,pads,1000,1000,60,3.8,true);
 recorder.stop();
 recorder.processLocal(midi,pads,1000,1000,60,4.8,true);
 ccd::MidiClip c;ASSERT_TRUE(recorder.take(c).wasOk());
 ASSERT_EQ(c.hits.size(),1u);EXPECT_EQ(c.hits[0].note,36);
 EXPECT_NEAR(c.endBeat,.8,1.e-8);EXPECT_NEAR(c.hits[0].length,.7,1.e-8);
 recorder.arm(1);
 recorder.processLocal(midi,pads,4000,1000,60,0,false);
 ASSERT_TRUE(recorder.take(c).wasOk());ASSERT_EQ(c.hits.size(),2u);
 EXPECT_EQ(c.endBeat,4.);
}
