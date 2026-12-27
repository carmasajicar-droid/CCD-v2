#pragma once
#include "Library.h"
#include "RackParams.h"
#include <array>
#include <vector>
#include <memory>
namespace ccd {
struct Sound {
 String name,category,id,group,variant,folder,path,warning;
 File file;
 int root=60,choke=0,loopStart=0,loopEnd=0,note=-1;
 float lowEnergy=-1,highEnergy=-1,tonality=0,decay=0,noisiness=-1;
 float gain=1,peakDb=0,loudness=0,centroid=0,seconds=0;
 std::array<float,64> wave{};
};
struct Sample;
using SamplePtr=std::shared_ptr<Sample>;
using Mapping=std::array<std::vector<int>,128>;
struct Kit {
 std::array<std::vector<SamplePtr>,128> pads;
 std::array<int,128> perPad{};
 int variantMode=0;
 bool keyboard=false;
};
struct Bus {
 float gain=1,pan=0,send=0;
 int output=0;
 bool mute=false,solo=false;
};
struct Expression {
 int curve=0; // linear, soft (sqrt), hard (square), fixed, S
 float outputDb=0; // -18..0, per-voice headroom
 float lowpass=0, tilt=0, transient=0; // 0..1, -1..1, -1..1
 bool human=false, hardware=false;
 float cents=4,levelDb=.6f,offsetMs=.65f; // 0..30, 0..3, 0..10
 float bits=12,rateHz=26000,dacHz=12000,drive=.12f,wet=1;
 // Per-trigger blends: lowpass, tilt, attack, bit depth, rate, DAC, saturation.
 std::array<float,7> stageWet{1,1,1,1,1,1,1};
 // bits 4..24 (24 = bypass), rateHz 2000..96000, dacHz 500..24000 (24000 bypass), drive/wet 0..1
 bool operator==(const Expression&) const = default;
};
inline float velocityGain(float v,int curve) noexcept {
 v=juce::jlimit(0.f,1.f,v);
 switch(curve){case 1:return std::sqrt(v);case 2:return v*v;case 3:return v>0?1.f:0.f;
 case 4:return v*v*(3.f-2.f*v);default:return v;}
}
struct Pad:Bus {
 Expression feel;
 float tune=0,start=0,end=1,fadeIn=0,fadeOut=0,decayMs=0;
 bool reverse=false;
 int choke=0,mode=0,bus=5,root=60;
};
struct Settings {
 std::array<Pad,128> pads;
 std::array<Bus,6> buses;
 float master=1;
 int voices=64;
 RackParams rack;
};
struct Device {
 String name,make,family,alias,tags,key,type,photo;
 int count=0,rating=0,decade=0;
 bool favourite=false,keyboard=false;
};
}
