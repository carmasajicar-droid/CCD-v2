#pragma once
#include "RackParams.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace ccd {
// Independent of the selected UI channel and of the insert order.
// The fixed six buses, two returns and master retain their 2.0.7 VST3 IDs.
// Per-pad Wet stays in Strip (kit/project state), not the DAW parameter list.
class WetAutomation {
    static constexpr int first=128, strips=137-first, count=11;
    juce::AudioParameterFloat* params[strips][count]{};
    float mirrored[strips][count]{}; // message thread only
    template<class Rack> static auto& channel(Rack& r,int k){
        if(k<134)return r.bus[k-128];
        if(k<136)return r.returns[k-134];
        return r.master;
    }
public:
    static constexpr int parameterCount=strips*count;
    static juce::String title(int k,int i){
        using namespace juce;
        static constexpr const char* names[]={"EQ","Comp","Transient","Saturation","Crusher",
            "Reverb","Delay","Filter A","Filter B","Sweep","Width"};
        const auto channelName=k<128?"Pad "+String(k):k<134?"Bus "+String(k-127):
            String(k==134?"Return A":k==135?"Return B":"Master");
        return channelName+" "+names[i]+" Wet";
    }
    void install(juce::AudioProcessor& p){
        using namespace juce;
        for(int k=0;k<strips;++k){
            for(int i=0;i<count;++i){
                auto id="wet_"+String(k+first)+"_"+String(i);
                auto attr=AudioParameterFloatAttributes().withLabel("%")
                    .withStringFromValueFunction([](float v,int){return String(v*100,1);})
                    .withValueFromStringFunction([](const String& s){return jlimit(0.f,1.f,s.getFloatValue()/100.f);});
                params[k][i]=new AudioParameterFloat(ParameterID(id,2),title(k+first,i),
                    NormalisableRange<float>(0.f,1.f),1.f,attr);
                p.addParameter(params[k][i]);
                mirrored[k][i]=1;
            }
        }
    }
    juce::AudioProcessorParameter* parameter(int k,int i)const{
        return juce::isPositiveAndBelow(k-first,strips)&&juce::isPositiveAndBelow(i,count)?params[k-first][i]:nullptr;
    }
    void read(RackParams& rack,const RackParams* committed=nullptr)const noexcept{
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k+first).wet;
            for(int i=0;i<count;++i){
                auto value=params[k][i]->get();
                if(!committed||value!=channel(*committed,k+first).wet[i])wet[i]=value;
            }
        }
    }
    bool sync(RackParams& rack){
        bool changed=false;
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k+first).wet;
            for(int i=0;i<count;++i){
                auto v=params[k][i]->get();
                if(v!=mirrored[k][i]){wet[i]=mirrored[k][i]=v;changed=true;}
            }
        }
        return changed;
    }
    // A preset or a project restore is not a recorded gesture. Only the
    // individual editor control sends host notifications during user edits.
    void commit(RackParams& rack){
        for(int k=0;k<strips;++k){
            auto& wet=channel(rack,k+first).wet;
            for(int i=0;i<count;++i)if(wet[i]!=mirrored[k][i]){
                mirrored[k][i]=wet[i];
                if(params[k][i]->get()!=wet[i])parameter(k+first,i)->setValue(wet[i]);
            }
        }
    }
};
}
