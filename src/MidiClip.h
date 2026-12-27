#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace ccd {
using juce::MemoryBlock;
using juce::Result;
using juce::String;

struct ClipHit {
    double beat=0,length=.25;
    int note=60,velocity=100,channel=10,track=0;
    bool operator==(const ClipHit&) const=default;
};
struct ClipTempo { double beat=0,seconds=0,bpm=120; };
struct ClipMeter { double beat=0; int numerator=4,denominator=4; };
struct MidiClip {
    String name;
    std::vector<ClipHit> hits;
    double endBeat=4;
    int track=-1,channel=0;
    bool pitched=false;
    std::vector<String> tracks;
    std::vector<ClipTempo> tempos{{}};
    std::vector<ClipMeter> meters{{}};
    int ppq=960; // SMPTE clips are converted to quarter notes before playback.
    // Project-only note overlay. The original SMF remains the source of track
    // names, meter and tempo maps, even if all its notes have been removed.
    String noteEdits;
    int editHit(int index,const ClipHit* value);
    bool canReplay(bool redo) const {return redo?cursor<history.size():cursor!=0;}
    int replayHit(bool redo);
    int replaySize(bool redo) const;
    bool restoreHits(const String&);
    double secondsAt(double beat) const;
    double beatAt(double seconds) const;
    double bpmAt(double beat) const;
    double barAt(double beat) const;
    bool accepts(const ClipHit& h) const {
        return (track<0||track==h.track)&&(channel==0||channel==h.channel);
    }
private:
    // Keep indices as well as values to restore the exact order of simultaneous hits.
    struct Change {int before=-1,after=-1;ClipHit oldHit,newHit;};
    std::vector<Change> history;
    size_t cursor=0;
    double sourceEnd=0;
    void encodeHits();
};
// Non-realtime only. On failure the destination is unchanged.
Result parseClip(const MemoryBlock&,MidiClip&);
Result writeClip(const MidiClip&,MemoryBlock&,const std::array<int,128>& remap);
}
