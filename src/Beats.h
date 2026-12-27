#pragma once
#include "Model.h"
#include <memory>

namespace ccd {
class Beats {
public:
    Beats();
    ~Beats();
    Beats(const Beats&)=delete;
    Beats& operator=(const Beats&)=delete;

    // Single UI producer. A malformed pattern does not replace the previous one.
    bool compile(const juce::var& pattern, const std::array<Sound,128>& pads);
    // Single audio consumer. Supply a preallocated empty buffer and quarter-note PPQ.
    // Also call for the first stopped block, to release any held gate/loop notes.
    void render(juce::MidiBuffer& midi,int samples,double sampleRate,double bpm,double ppq,bool playing) noexcept;
    int cursor(double ppq)const noexcept;
    juce::Result exportMidi(juce::File destination,int bars=4) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
