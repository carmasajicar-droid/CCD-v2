#pragma once
#include <bitset>
#include "Model.h"
namespace ccd {
class Rack {
public:
    Rack();
    ~Rack();
    void prepare(double rate,int block);
    // Called before publishing settings on the control thread. Different
    // endpoints may feed the same path through Amount or A/B morphing.
    enum class Layer { current, amount, morph };
    void reserve(const RackParams*,Layer=Layer::current,const RackParams* other=nullptr);
    void collect();
    size_t delayBytes() const;
    void stopMorph() noexcept; // audio thread, when the alternate path stops
    void setTempo(double bpm) noexcept;
    static float beatLength(int sync) noexcept;
    // Audio thread only, before processing the segment starting at note-on.
    void trigger(int note,float velocity) noexcept;
    void process(juce::AudioBuffer<float>& pads,juce::AudioBuffer<float>& outputs,
                 int start,int length,const Settings& settings,const std::bitset<128>* active=nullptr) noexcept;
private:
    struct Buffers;
    std::unique_ptr<Buffers> buffers;
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
