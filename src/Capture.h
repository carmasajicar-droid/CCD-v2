#pragma once
#include "MidiClip.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>

namespace ccd {
class Capture {
public:
    Capture();
    ~Capture();
    // Single message-thread consumer. arm starts a fresh request and
    // discards any pending result. Call take once ready() reports true.
    void arm(int bars);
    void cancel();
    bool active() const noexcept;
    bool ready() const noexcept;
    Result take(MidiClip&);
    // Single audio-thread producer. Input is the original host MIDI buffer.
    void process(const juce::MidiBuffer&,int samples,double rate,double bpm,
                 double ppq,bool playing,double barLength=4,double barStart=0) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
