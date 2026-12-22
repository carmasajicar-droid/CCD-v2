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
