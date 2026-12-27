#pragma once
#include "Processor.h"
#include "Presets.h"
#include <iostream>
#include <cmath>

inline int checkPresets(ccd::Processor& p,juce::File temp){
    using namespace juce;
    auto& bank=p.presets();
    auto fail=[&](int code,String text){
        std::cerr<<"Preset integration "<<code<<" "<<text<<" / "<<p.status<<std::endl;
        return code;
    };
    auto machine=[&](String name){
        for(int i=0;i<(int)p.devices.size();++i)if(p.devices[i].name==name)return i;
        return -1;
    };
    const int fr=machine("Acetone Rhythm-Ace-FR6"),bk=machine("Roland BK-5");
    if(fr<0||bk<0)return fail(11,"test machines absent");
    p.loadDevice(fr);
    if(temp==File()||temp.createDirectory().failed()||temp.isSymbolicLink())return fail(12,"temp");
    bank.store.root=temp;bank.store.refresh();
    bank.scope=31;bank.locks=0;bank.init();
    if(p.pads[36].category!="Kick")return fail(13,"FR6 mapping");
    auto save=[&](String type,String label){
        const String name=label+" "+Uuid().toString().substring(0,8);
        bank.save(name,type,"Clean, Dry","CCD","Round trip","Tests");
        bank.store.refresh();
        int i=bank.activeIndex();
        if(i<0)return -1;
        auto& item=bank.store.items[i];
        if(item.name!=name||item.type!=type||item.factory||!item.file.isAChildOf(temp)||
           !item.file.existsAsFile()||(int)item.doc["schema"]!=2)return -1;
        return i;
    };
    for(auto kind:{"machine","kit","sound","fx","mod","pattern","snapshot"}){
        std::cout<<"Preset "<<kind<<std::endl;
        String type(kind);
        p.loadDevice(fr);bank.init();
        p.settings.pads[36].gain=.625f;
        p.settings.pads[36].tune=-4;
        p.settings.pads[36].feel.curve=4;
        p.settings.rack.master.fx[3]=.25f;
        p.settings.rack.macros[2]=.75f;
        bank.renameMacro(2,"Warmth");
        bank.pattern=bank.pattern.clone();
        bank.pattern.getDynamicObject()->setProperty("bpm",123);
        int i=save(type,type);
        if(i<0)return fail(14,"save "+type);
        bank.init();
        if(p.settings.pads[36].feel!=ccd::Expression{}||p.settings.pads[36].gain!=1||p.settings.pads[36].tune!=0||
           p.settings.rack!=ccd::RackParams{}||bank.activeName!="Original")
            return fail(15,"Original");
        const bool map=type=="kit"||type=="snapshot"||type=="machine";
        if(map)p.clearPad(36);
        bank.load(i);
        if(bank.activeIndex()!=i)return fail(16,"load "+type);
        if(map&&(p.pads[36].category!="Kick"||p.settings.pads[36].gain!=.625f))
            return fail(17,"mapping "+type);
        bool full=type=="kit"||type=="snapshot";
        if((full||type=="sound")&&(p.settings.pads[36].tune!=-4||p.settings.pads[36].feel.curve!=4))return fail(18,"tune "+type);
        if((full||type=="fx")&&p.settings.rack.master.fx[3]!=.25f)return fail(19,"fx "+type);
        if((full||type=="mod")&&(p.settings.rack.macros[2]!=.75f||bank.macroNames[2]!="Warmth"))
            return fail(20,"mod "+type);
        if((type=="snapshot"||type=="pattern")&&(int)bank.pattern["bpm"]!=123)
            return fail(21,"pattern "+type);
    }
    const int snapshot=bank.activeIndex();
    bank.init();bank.locks=2|4;bank.load(snapshot);
    if(p.settings.pads[36].tune!=0||p.settings.rack.master.fx[3]!=0||p.settings.pads[36].gain!=.625f)
        return fail(22,"scope locks");
    bank.locks=0;bank.init();
    auto& entry=bank.store.items[snapshot];
    auto original=entry.doc;
    entry.doc=original.clone();
    bool tested=false;
    for(auto& note:*entry.doc["data"]["project"]["pads"].getArray()){
        if((int)note["note"]!=36)continue;
        auto ref=note["samples"][0];
        ref.getDynamicObject()->setProperty("id","unknown-id");
        bank.load(snapshot);
        if(p.pads[36].name!="Kick1")return fail(23,"name fallback");
        ref.getDynamicObject()->setProperty("name","absent-file");
        bank.load(snapshot);
        if(p.pads[36].name.isNotEmpty()||p.pads[38].category!="Snare")return fail(24,"missing reference");
        tested=true;
    }
    entry.doc=original;
    if(!tested)return fail(25,"missing fixture");
    p.loadDevice(fr);bank.init();
    p.settings.pads[36].tune=-6;
    if(save("sound","A")<0)return fail(26,"A");
    const auto idA=bank.activeId;
    p.settings.pads[36].tune=2;
    if(save("sound","B")<0)return fail(27,"B");
    const int bi=bank.activeIndex();
    int ai=-1;
    for(int i=0;i<(int)bank.store.items.size();++i)if(bank.store.items[i].id==idA)ai=i;
    if(ai<0)return fail(28,"A ID");
    bank.load(ai);bank.capture(false);
    bank.load(bi);bank.capture(true);
    bank.undo();if(p.settings.pads[36].tune!=-6)return fail(29,"undo");
    bank.redo();if(p.settings.pads[36].tune!=2)return fail(30,"redo");
    bank.setAmount(0.f);if(p.settings.pads[36].tune!=-6)return fail(101,"amount zero");
    bank.setAmount(.5f);if(std::abs(p.settings.pads[36].tune+2)>1e-5f)return fail(102,"amount half");
    MemoryBlock mixState;p.getStateInformation(mixState);
    bank.setAmount(1.f);if(p.settings.pads[36].tune!=2)return fail(103,"amount full");
    p.setStateInformation(mixState.getData(),(int)mixState.getSize());
    if(bank.amount()!=.5f||std::abs(p.settings.pads[36].tune+2)>1e-5f)return fail(104,"amount recall");
    bank.setAmount(1.f);if(p.settings.pads[36].tune!=2)return fail(105,"amount target recall");
    // A user override fixes only that parameter, including after reload.
    p.settings.pads[36].decayMs=415;
    p.settings.pads[36].pan=.25f;
    p.settings.pads[36].reverse=true;
    p.commit();
    for(float a:{0.f,.5f,1.f}){
        bank.setAmount(a);const auto& pad=p.settings.pads[36];
        if(pad.decayMs!=415||pad.pan!=.25f||!pad.reverse||pad.tune!=-6.f+8.f*a)return fail(146,"override");
    }
    p.settings.pads[36].tune=7;p.commit();
    MemoryBlock pinned;p.getStateInformation(pinned);
    p.setStateInformation(pinned.getData(),int(pinned.getSize()));
    bank.setAmount(0);
    if(p.settings.pads[36].tune!=7||p.settings.pads[36].decayMs!=415)return fail(147,"persistent override");
    p.setStateInformation(mixState.getData(),(int)mixState.getSize());
    bank.recall(false);if(p.settings.pads[36].tune!=-6)return fail(31,"A recall");
    bank.recall(true);if(p.settings.pads[36].tune!=2)return fail(32,"B recall");
    bank.morph(.5f);
    if(std::abs(p.settings.pads[36].tune+2)>1e-5f)return fail(33,"morph");
    bank.init();p.loadDevice(bk);bank.load(ai);
    bool kick=false;
    for(int i=0;i<128;++i)if(p.pads[i].category=="Kick"){
        if(p.pads[i].folder!="Roland BK-5"||p.settings.pads[i].tune!=-6)return fail(34,"cross-machine");
        kick=true;
    }
    if(!kick)return fail(35,"BK-5 mapping");
    p.loadDevice(fr);bank.init();
    int factories=0;
    for(int i=0;i<(int)bank.store.items.size();++i)if(bank.store.items[i].factory){
        if(bank.store.items[i].id=="ccd-f8-sub-2"){
            bank.init();bank.locks=2;
            p.settings.rack.bus[0].filters[0].hz=4321;
            bank.load(i);
            if(p.settings.rack.bus[0].filters[0].hz!=4321)return fail(52,"sound lock");
            bank.locks=0;bank.load(i);
            if(!p.settings.rack.bus[0].parallel||p.settings.rack.bus[0].filters[0].hz==4321)return fail(53,"sub filters");
        }
        bank.load(i);++factories;
        if(bank.activeIndex()!=i)return fail(36,"factory "+bank.store.items[i].name);
    }
    p.loadDevice(fr);bank.init();
    for(int n=0;n<200&&p.progress.load()<1.f;++n)Thread::sleep(5);
    Thread::sleep(30);
    AudioBuffer<float> output(p.getTotalNumOutputChannels(),128);
    MidiBuffer midi;
    if(!bank.demo)bank.toggleDemo();
    float peak=0;
    for(int block=0;block<40;block++){
        if(block==10)bank.morph(.5f);
        if(block==20)bank.load(bi);
        if(block==30)bank.load(ai);
        p.processBlock(output,midi);
        for(int c=0;c<output.getNumChannels();c++)for(int k=0;k<128;k++){
            float v=output.getSample(c,k);
            if(!std::isfinite(v))return fail(37,"non-finite demo output");
            peak=std::max(peak,std::abs(v));
        }
    }
    bank.toggleDemo();
    if(!(peak>0))return fail(38,"silent demo");
    std::cout<<"Preset checks OK: 7 types, Original, locks, fallback, missing sample, undo, redo, A/B, morph, category transfer, "
             <<factories<<" factory items, 40 demo blocks, peak "<<peak<<std::endl;
    return 0;
}
