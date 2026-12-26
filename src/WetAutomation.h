#pragma once
#include "RackParams.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace ccd {
// Independent of the selected UI channel and of the insert order.
// Installed after the original parameters to preserve existing host automation.
class WetAutomation {
    static constexpr int strips=137, count=11;
    juce::AudioParameterFloat* params[strips][count]{};
    float mirrored[strips][count]{}; // message thread only
    static Strip& channel(RackParams& r,int k){
        if(k<128)return r.pad[k];
        if(k<134)return r.bus[k-128];
        if(k<136)return r.returns[k-134];
        return r.master;
    }
public:
    void install(juce::AudioProcessor& p){
        using namespace juce;
        static constexpr const char* names[]={"EQ","Comp","Transient","Saturation","Crusher",
            "Reverb","Delay","Filter A","Filter B","Sweep","Width"};
        for(int k=0;k<strips;++k){
            const auto title=k<128?"Pad "+String(k):k<134?"Bus "+String(k-127):
                String(k==134?"Return A":k==135?"Return B":"Master");
            for(int i=0;i<count;++i){
                auto id="wet_"+String(k)+"_"+String(i);
                auto attr=AudioParameterFloatAttributes().withLabel("%")
                    .withStringFromValueFunction([](float v,int){return String(v*100,1);})
                    .withValueFromStringFunction([](const String& s){return jlimit(0.f,1.f,s.getFloatValue()/100.f);});
                params[k][i]=new AudioParameterFloat(ParameterID(id,2),title+" "+names[i]+" Wet",
                    NormalisableRange<float>(0.f,1.f),1.f,attr);
                p.addParameter(params[k][i]);
                mirrored[k][i]=1;
            }
        }
    }
    juce::AudioProcessorParameter& parameter(int k,int i){return *params[k][i];}
    void read(RackParams& rack)const noexcept{
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k).wet;
            for(int i=0;i<count;++i)wet[i]=params[k][i]->get();
        }
    }
    void sync(RackParams& rack){
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k).wet;
            for(int i=0;i<count;++i){
                auto v=params[k][i]->get();
                if(v!=mirrored[k][i])wet[i]=mirrored[k][i]=v;
            }
        }
    }
    // A preset or a project restore is not a recorded gesture. Only the
    // individual editor control sends host notifications during user edits.
    void commit(RackParams& rack){
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k).wet;
            for(int i=0;i<count;++i)if(wet[i]!=mirrored[k][i]){
                mirrored[k][i]=wet[i];
                if(params[k][i]->get()!=wet[i])parameter(k,i).setValue(wet[i]);
            }
        }
    }
};
}
