#pragma once
#include <bitset>
#include "Model.h"
namespace ccd {
class Rack {
public:
    Rack();
    ~Rack();
    void prepare(double rate,int block);
    // Audio thread only, before processing the segment starting at note-on.
    void trigger(int note,float velocity) noexcept;
    void process(juce::AudioBuffer<float>& pads,juce::AudioBuffer<float>& outputs,
                 int start,int length,const Settings& settings,const std::bitset<128>* active=nullptr) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
