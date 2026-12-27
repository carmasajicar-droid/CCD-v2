#pragma once
#include "V2Paths.h"
#include <set>

namespace ccd {
// Offline diagnostic for the staged executable and CCDHost. Never run on a
// normal editor open or against an existing profile. No sample bank required.
inline bool resourceCheckRequested(){
    auto dir=paths::profileRoot();
    return dir!=juce::File() && dir.getFileName().startsWith("CCD-verify-")
        && dir.getParentDirectory()==juce::File::getSpecialLocation(juce::File::tempDirectory)
        && !dir.isSymbolicLink()
        && juce::JUCEApplicationBase::getCommandLineParameterArray().contains("--check-ccd-resources");
}

template<class Board>
void checkResources(Board& board){
    using namespace juce;
    auto dir=paths::profileRoot();
    auto report=dir.getChildFile("result.txt");
    auto& p=board.p;
    auto& bank=p.presets();
    auto& store=bank.store;
    if(report.exists()||store.root!=paths::roaming().getChildFile("Presets")
       ||!paths::userFolder(store.root)||store.root.getNumberOfChildFiles(File::findFilesAndDirectories)!=0
       ||p.devices.size()!=1||p.devices.front().name!="CCD Probe")return;
    auto log=[&](String line){report.appendText(line+"\n");};
    log("Isolated profile, no user presets");
    std::set<String> ids;
    int index=-1;
    for(auto& item:store.items){
        if(!item.factory||item.file!=File()||item.id!=item.doc["id"].toString())return;
        if(item.id=="ccd-desk")index=int(ids.size());
        if(!ids.insert(item.id).second||item.displayName().isEmpty())return;
        auto text=item.displayName()+item.displayDescription()+item.displayTags();
        for(auto c:text)if(c>=0x400&&c<=0x4ff)return;
    }
    if(index<0||ids.size()!=155||store.remove(index).wasOk()||store.rename(index,"Test").wasOk())return;
    log("155 distinct read-only factory IDs and English labels");
    bank.load(index);
    if(bank.activeId!="ccd-desk"||std::abs(p.settings.rack.master.fx[1]-.34f)>.0001f)return;
    log("Velvet Desk loaded, compressor amount 0.34");
    if(store.duplicate(index).failed())return;
    auto copy=std::find_if(store.items.begin(),store.items.end(),[](auto& item){return !item.factory;});
    if(copy==store.items.end()||copy->id=="ccd-desk"||!copy->file.isAChildOf(store.root))return;
    auto file=copy->file;
    if(store.rename(int(copy-store.items.begin()),"Portable Copy").failed()
       ||JSON::parse(file)["name"].toString()!="Portable Copy")return;
    auto exported=dir.getChildFile("roundtrip.json");
    if(exported.exists()||store.exportFile(index,exported).failed()||store.importFile(exported).failed()
       ||store.items.size()!=157||store.items[index].id!="ccd-desk")return;
    log("User copy saved, reloaded and reimported with a new ID");
    auto snapshot=[&]{return board.createComponentSnapshot({724,84,165,108});};
    auto placeholder=snapshot();
    if(board.photo.image.isValid()||!placeholder.isValid())return;
    auto local=paths::local().getChildFile("Photos/CCD Probe.png");
    auto roaming=paths::roaming().getChildFile("Photos/CCD Probe.png");
    auto makeImage=[](File f,Colour colour){
        if(f.exists()||f.getParentDirectory().createDirectory().failed())return false;
        Image tile(Image::RGB,16,16,true);tile.clear(tile.getBounds(),colour);
        FileOutputStream out(f);
        return out.openedOk()&&PNGImageFormat().writeImageToStream(tile,out);
    };
    if(!makeImage(local,Colours::lime))return;
    board.rebuild();
    if(board.photo.source!=local||snapshot().getPixelAt(82,54)!=Colours::lime
       ||placeholder.getPixelAt(82,54)==Colours::lime)return;
    if(!makeImage(roaming,Colours::blue))return;
    board.rebuild();
    if(board.photo.source!=roaming||snapshot().getPixelAt(82,54)!=Colours::blue)return;
    p.devices.front().photo=local.getFullPathName();
    board.rebuild();
    if(board.photo.source!=local)return;
    p.devices.front().photo=exported.getFullPathName(); // existing, invalid image
    board.rebuild();
    if(board.photo.source!=roaming)return;
    log("Placeholder, local, roaming, explicit path and invalid photo fallback OK");
    log("PASS");
}
}
