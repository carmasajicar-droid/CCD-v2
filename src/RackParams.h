#pragma once
#include <array>
#include <juce_core/juce_core.h>
namespace ccd {
struct FilterParams {
    int type=0; // 0 off, 1 LP, 2 HP, 3 BP, 4 notch
    float hz=1000.f,q=0.70710678f;
    bool operator==(const FilterParams&) const = default;
};
struct ModRoute {
    // Sources: off, LFO, envelope, velocity, random, macros 1..8.
    // Targets: gain, pan, frequency A/B, FX amounts 0..6.
    int source=0,target=0;
    float amount=0,curve=1;
    bool operator==(const ModRoute&) const = default;
};
struct Strip {
    std::array<FilterParams,2> filters{};
    bool parallel=false;
    int delaySync=0;
    bool matchComp=false,matchSat=false,diffuse=true;
    // EQ, compressor, transient, saturation, bit crusher, reverb, delay.
    std::array<float,7> fx{};
    // By processor, independent of order: seven inserts, A/B filters, sweep, stereo width.
    std::array<float,11> wet{1,1,1,1,1,1,1,1,1,1,1};
    std::array<int,7> order{0,1,2,3,4,5,6};
    float send2=0,delayMs=250,feedback=0.36f,roomSize=0.55f;
    float width=1,ping=0,gateMs=0,sweep=0,trim=1;
    std::array<ModRoute,12> mods{};
    bool operator==(const Strip&) const = default;
};
struct RackParams {
    std::array<Strip,128> pad{};
    std::array<Strip,6> bus{};
    Strip master{};
    std::array<Strip,2> returns{};
    std::array<float,8> macros{};
    float lfoHz=1,attackMs=0,decayMs=350;
    bool keepTails=true;
    int lfoSync=0;
    bool operator==(const RackParams&) const = default;
};
juce::var rackToVar(const RackParams&);
RackParams rackFromVar(const juce::var&);
juce::var stripToVar(const Strip&);
Strip stripFromVar(const juce::var&);
}
