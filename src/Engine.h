#pragma once
#include "Model.h"
#include <memory>
#include <bitset>

namespace ccd {
std::vector<Mapping> mapSounds(const std::vector<Sound>& sounds, int variantMode);

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void prepare(double rate, int block);
    // Single loader thread. Every sample remains pinned while in any kit or voice.
    SamplePtr load(const Sound&, int budgetMB, bool stream);
    void collect();
    // Loader thread only. Decoded PCM and the fixed streaming pool, in bytes.
    juce::int64 cacheBytes() const noexcept;
    juce::int64 cacheLimitBytes() const noexcept;

    // Single audio thread. Render adds to stereo channel pairs already cleared by caller.
    void setOffline(bool) noexcept;
    void trigger(int note, float velocity, const Kit&, const Settings&,int source=-1,float semitones=0,int choke=0);
    void release(int note);
    void releaseHeld();
    void render(juce::AudioBuffer<float>& pads, int start, int length, const Settings&, std::bitset<128>* active = nullptr);
    void stop();
   #if CCD_ENGINE_TEST
    bool referenceFilter=false;
    static bool isStream(const SamplePtr&);
   #endif
    void audition(const SamplePtr&);
    void mixPreview(juce::AudioBuffer<float>&,int length,float target);
private:
    void renderVoices(juce::AudioBuffer<float>&,int,int,std::bitset<128>*,const Settings*);
    bool reserve(juce::int64);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
