#pragma once
#include "MidiClip.h"
#include "Roles.h"
#include <memory>

namespace ccd {
struct ClipOptions {
    double start=0,end=0,quantize=0,humanize=0;
    bool fileTempo=false,barSync=false;
    std::array<bool,128> mute{},solo{};
    std::array<int,128> transpose{};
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
