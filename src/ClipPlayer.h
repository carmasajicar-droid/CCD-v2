#pragma once
#include "MidiClip.h"
#include "Roles.h"
#include <cmath>
#include <memory>

namespace ccd {
struct ClipOptions {
    double start=0,end=0,quantize=0,humanize=0;
    bool fileTempo=false,barSync=false;
    std::array<bool,128> mute{},solo{};
    std::array<int,128> transpose{};
    double editSnap=0; // Independent from playback quantisation. Only explicit moves use it.
    double snapBeat(double beat) const {
        return editSnap>0?std::round(beat/editSnap)*editSnap:beat;
    }
    double loopEnd(const MidiClip& c) const {
        return end>start&&end<=1000000.?end:c.endBeat;
    }
    double loopStart(const MidiClip& c) const {
        return start>=0&&start<loopEnd(c)?start:0.;
    }
};
MidiClip processedClip(const MidiClip&,const ClipOptions&,const RoleConfig&);
class ClipPlayer {
public:
    double loopPosition() const noexcept;
    ClipPlayer();
    ~ClipPlayer();
    // Message thread. Source notes are deliberately left in the incoming map.
    void compile(const MidiClip&,const ClipOptions&,const RoleConfig&);
    // Audio thread, preallocated buffer. Supply meter length and last bar start
    // in quarter notes when the host provides them.
    void render(MidiBuffer&,int samples,double rate,double bpm,double ppq,bool playing,
                double hostBarLength=0,double hostBarStart=0) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
