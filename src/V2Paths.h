#pragma once
#include <juce_core/juce_core.h>
namespace ccd::paths {
using juce::File;
// Optional process-local profile, e.g. for an isolated host or a portable setup.
// Neither side of the override falls back to the real profile once selected.
inline File profileRoot(){
    auto path=juce::SystemStats::getEnvironmentVariable("CCD_V2_PROFILE_ROOT",{}).trim();
    return File::isAbsolutePath(path)?File(path):File();
}
inline File roaming(){
    if(auto root=profileRoot();root!=File())return root.getChildFile("Roaming/CCD_v2");
    return File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("CCD_v2");
}
inline File local(){
    if(auto root=profileRoot();root!=File())return root.getChildFile("Local/CCD_v2");
    auto path=juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA",{});
    return File::isAbsolutePath(path) ? File(path).getChildFile("CCD_v2") : roaming().getChildFile("Cache");
}
inline const File& defaultLibrary(){
    // Older local builds used a fixed root for the unkeyed Database. Preserve
    // that association when explicitly migrated, even while the drive is offline.
    static const File folder=[]{
        auto base=local();
        auto path=base.getChildFile("sample-root.txt").loadFileAsString().trim();
        return File::isAbsolutePath(path)?File(path):base.getChildFile("Samples");
    }();
    return folder;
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
