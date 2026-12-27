#pragma once
#include "V2Paths.h"
#include <juce_graphics/juce_graphics.h>

namespace ccd {
// Called only by the editor, never from the audio thread. An empty image
// selects the existing Black Chrome drum-machine illustration.
struct DevicePhoto {
    juce::File source;
    juce::Time modified;
    juce::Image image;

    void update(const juce::String& name,const juce::String& selected){
        using namespace juce;
        auto load=[&](const File& f){
            if(!f.existsAsFile())return false;
            auto stamp=f.getLastModificationTime();
            if(f==source&&stamp==modified&&image.isValid())return true;
            auto next=ImageFileFormat::loadFrom(f);
            if(!next.isValid())return false;
            image=next;source=f;modified=stamp;
            return true;
        };
        if(File::isAbsolutePath(selected)&&load(File(selected)))return;
        // A catalog entry is a device folder name, never a relative path.
        if(name.isNotEmpty()&&!name.containsAnyOf("/\\:")&&name!="."&&name!=".."){
            for(auto base:{paths::roaming(),paths::local()}){
                auto photos=base.getChildFile("Photos");
                for(auto ext:{".jpg",".png",".jpeg"})
                    if(load(photos.getChildFile(name+ext)))return;
            }
        }
        image=Image();source=File();modified=Time();
    }
};
}
