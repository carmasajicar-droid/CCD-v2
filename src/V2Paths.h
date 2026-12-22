#pragma once
#include <juce_core/juce_core.h>
namespace ccd::paths {
using juce::File;
inline File roaming(){
    return File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("CCD_v2");
}
inline File local(){
    auto path=juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA",{});
    return File::isAbsolutePath(path) ? File(path).getChildFile("CCD_v2") : roaming().getChildFile("Cache");
}
inline bool inside(File path,File dir){
    return dir!=File() && (path==dir||path.isAChildOf(dir));
}
inline bool userFolder(File path){
    auto base=roaming();
    if(path==base||!inside(path,base))return false;
    for(auto p=path;;p=p.getParentDirectory()){
        if(p.isSymbolicLink())return false;
        if(p==base)return true;
        if(p==p.getParentDirectory())return false;
    }
}
// Explicit exports may create a new file, but cannot replace an existing file
// outside the user's v2 data directories.
inline bool exportAllowed(File file){
    if(file.isSymbolicLink())return false;
    return !file.exists()||userFolder(file)||inside(file,local());
}
}
