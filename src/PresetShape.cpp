#include "PresetShape.h"
#include <algorithm>
#include <cmath>

namespace ccd {
namespace {
constexpr int kit=1,sound=2,effects=4,mod=8;
using Sounds=std::array<Sound,128>;

String group(const String& name){
    if(name.endsWith("Hat")||name=="Hats")return "Hat";
    if(name.endsWith("Tom")||name=="Toms")return "Tom";
    if(name=="Snap")return "Clap";
    if(name=="Kick"||name=="Snare"||name=="Rim"||name=="Clap"||name=="Cymbal"||name=="FX")return name;
    if(name=="Bass"||name=="Synth"||name=="Lead"||name=="Pad"||name=="Pitched")return "Pitched";
    if(name=="Cowbell"||name=="Conga"||name=="Clave"||name=="Bongo"||name=="Tambourine"||
       name=="Shaker"||name=="Maracas"||name=="Perc")return "Perc";
    return "Other";
}
bool present(const Sound& s){return s.name.isNotEmpty()||s.id.isNotEmpty()||s.category.isNotEmpty();}
var object(){return new DynamicObject;}
void put(var& v,Identifier key,const var& value){v.getDynamicObject()->setProperty(key,value);}
float number(const var& v,float fallback,float low,float high){
    if(!(v.isDouble()||v.isInt()||v.isInt64()))return fallback;
    float f=(float)v;
    return std::isfinite(f)?std::clamp(f,low,high):fallback;
}
bool flag(const var& v,bool fallback){return v.isBool()?(bool)v:fallback;}
Expression readFeel(const var& v, Expression e){
    if(!v.isObject())return e;
    e.curve=(int)number(v["curve"],(float)e.curve,0,4);
    e.outputDb=number(v["outputDb"],e.outputDb,-18,0);
    e.lowpass=number(v["lowpass"],e.lowpass,0,1);
    e.tilt=number(v["tilt"],e.tilt,-1,1);
    e.transient=number(v["transient"],e.transient,-1,1);
    e.human=flag(v["human"],e.human);
    e.cents=number(v["cents"],e.cents,0,30);
    e.levelDb=number(v["levelDb"],e.levelDb,0,3);
    e.offsetMs=number(v["offsetMs"],e.offsetMs,0,10);
    e.hardware=flag(v["hardware"],e.hardware);
    e.bits=number(v["bits"],e.bits,4,24);
    e.rateHz=number(v["rateHz"],e.rateHz,2000,96000);
    e.dacHz=number(v["dacHz"],e.dacHz,500,24000);
    e.drive=number(v["drive"],e.drive,0,1);
    e.wet=number(v["wet"],e.wet,0,1);
    if(auto* values=v["stageWet"].getArray())
        for(int i=0;i<jmin(values->size(),7);++i)e.stageWet[i]=number(values->getReference(i),1.f,0,1);
    return e;
}
var saveBus(const Bus& b){
    auto v=object();
    put(v,"gain",b.gain);put(v,"pan",b.pan);put(v,"mute",b.mute);put(v,"solo",b.solo);
    put(v,"output",b.output);put(v,"send",b.send);
    return v;
}
var savePad(const Pad& p,const Strip& s){
    auto v=saveBus(p);
    put(v,"feel",feelToVar(p.feel));
    put(v,"tune",p.tune);put(v,"start",p.start);put(v,"end",p.end);
    put(v,"fadeIn",p.fadeIn);put(v,"fadeOut",p.fadeOut);put(v,"decayMs",p.decayMs);
    put(v,"reverse",p.reverse);put(v,"mode",p.mode);
    put(v,"root",p.root);put(v,"choke",p.choke);put(v,"bus",p.bus);
    put(v,"strip",stripToVar(s));
    return v;
}
void loadBus(Bus& b,const var& v,int sections){
    if(!v.isObject())return;
    if(sections&kit){
        b.gain=number(v["gain"],b.gain,0,8);b.pan=number(v["pan"],b.pan,-1,1);
        b.output=(int)number(v["output"],(float)b.output,0,15);
        b.mute=flag(v["mute"],b.mute);b.solo=flag(v["solo"],b.solo);
    }
    if(sections&effects)b.send=number(v["send"],b.send,0,1);
}
void loadStrip(Strip& s,const var& v,int sections){
    if(!v.isObject())return;
    const auto src=stripFromVar(v);
    if(sections&sound){
        if(v["filters"].isArray())s.filters=src.filters;
        s.parallel=flag(v["parallel"],s.parallel);
        for(int i:{7,8})s.wet[i]=src.wet[i];
    }
    if(sections&effects){
        if(v["fx"].isArray())s.fx=src.fx;
        for(int i=0;i<11;++i)if(i!=7&&i!=8)s.wet[i]=src.wet[i];
        if(v["order"].isArray())s.order=src.order;
        s.send2=number(v["send2"],s.send2,0,1);
        s.delayMs=number(v["delayMs"],s.delayMs,5,1000);
        s.delaySync=src.delaySync;s.diffuse=src.diffuse;
        s.matchComp=src.matchComp;s.matchSat=src.matchSat;
        s.feedback=number(v["feedback"],s.feedback,0,.95f);
        s.roomSize=number(v["roomSize"],s.roomSize,0,1);
        s.width=src.width;s.trim=src.trim;
        s.ping=src.ping;s.sweep=src.sweep;s.gateMs=src.gateMs;
    }
    if((sections&mod)&&v["mods"].isArray())s.mods=src.mods;
}
void loadPad(Pad& p,Strip& s,const var& v,int sections){
    if(!v.isObject())return;
    loadBus(p,v,sections);
    if(sections&kit){
        p.bus=(int)number(v["bus"],(float)p.bus,0,5);
        p.choke=(int)number(v["choke"],(float)p.choke,0,127);
        p.root=(int)number(v["root"],(float)p.root,0,127);
    }
    if(sections&sound){
        p.feel=readFeel(v["feel"],p.feel);
        p.tune=number(v["tune"],p.tune,-96,96);
        p.start=number(v["start"],p.start,0,.999f);
        p.end=number(v["end"],p.end,.001f,1);
        p.end=std::clamp(p.end,p.start+.001f,1.f);
        p.fadeIn=number(v["fadeIn"],p.fadeIn,0,1000);
        p.fadeOut=number(v["fadeOut"],p.fadeOut,0,3000);p.decayMs=number(v["decayMs"],0,0,8000);
        p.mode=(int)number(v["mode"],(float)p.mode,0,2);
        p.reverse=flag(v["reverse"],p.reverse);
    }
    loadStrip(s,v["strip"],sections);
}
struct Blend {
    float t;
    int mask;
    float mix(float a,float b)const{return std::lerp(a,b,t);}
    float frequency(float a,float b)const{
        if(t<=0||a==b)return a;
        if(t>=1)return b;
        return std::exp2(mix(std::log2(a),std::log2(b)));
    }
    void channel(Bus& o,const Bus& a,const Bus& b)const{
        if(mask&kit){
            o.gain=mix(a.gain,b.gain);o.pan=mix(a.pan,b.pan);
            auto& pick=t<.5f?a:b;
            o.output=pick.output;o.mute=pick.mute;o.solo=pick.solo;
        }
        if(mask&effects)o.send=mix(a.send,b.send);
    }
    Expression expression(const Expression& a,const Expression& b)const{
        if(t<=0||a==b)return a;
        if(t>=1)return b;
        Expression e;
        for(int i=0;i<7;++i)e.stageWet[i]=mix(a.stageWet[i],b.stageWet[i]);
        e.curve=t<.5f?a.curve:b.curve;
        e.outputDb=mix(a.outputDb,b.outputDb);
        e.lowpass=mix(a.lowpass,b.lowpass);e.tilt=mix(a.tilt,b.tilt);
        e.transient=mix(a.transient,b.transient);
        // A disabled endpoint contributes zero intensity, regardless of latent knob values.
        e.human=a.human||b.human;
        auto intensity=[&](float x,float y){
            return e.human?mix(a.human?x:0.f,b.human?y:0.f):mix(x,y);
        };
        e.cents=intensity(a.cents,b.cents);e.levelDb=intensity(a.levelDb,b.levelDb);
        e.offsetMs=intensity(a.offsetMs,b.offsetMs);
        e.hardware=a.hardware||b.hardware;
        e.wet=e.hardware?mix(a.hardware?a.wet:0.f,b.hardware?b.wet:0.f):mix(a.wet,b.wet);
        const auto& left=!a.hardware&&b.hardware?b:a;
        const auto& right=a.hardware&&!b.hardware?a:b;
        e.bits=mix(left.bits,right.bits);e.drive=mix(left.drive,right.drive);
        e.rateHz=frequency(left.rateHz,right.rateHz);e.dacHz=frequency(left.dacHz,right.dacHz);
        return e;
    }
    void pad(Pad& o,const Pad& a,const Pad& b)const{
        channel(o,a,b);
        auto& pick=t<.5f?a:b;
        if(mask&kit){o.bus=pick.bus;o.root=pick.root;o.choke=pick.choke;}
        if(mask&sound){
            o.feel=expression(a.feel,b.feel);
            o.tune=mix(a.tune,b.tune);o.start=mix(a.start,b.start);o.end=mix(a.end,b.end);
            o.fadeIn=mix(a.fadeIn,b.fadeIn);o.fadeOut=mix(a.fadeOut,b.fadeOut);
            o.decayMs=mix(a.decayMs,b.decayMs);
            o.mode=pick.mode;o.reverse=pick.reverse;
        }
    }
    void strip(Strip& o,const Strip& a,const Strip& b)const{
        auto& pick=t<.5f?a:b;
        for(int i=0;i<11;++i)
            if(mask&((i==7||i==8)?sound:effects))o.wet[i]=mix(a.wet[i],b.wet[i]);
        if(mask&sound){
            o.parallel=pick.parallel;
            for(int i=0;i<2;++i){
                auto& f=o.filters[i];f.type=pick.filters[i].type;
                f.hz=frequency(a.filters[i].hz,b.filters[i].hz);
                f.q=mix(a.filters[i].q,b.filters[i].q);
            }
        }
        if(mask&effects){
            o.order=pick.order;
            o.delaySync=pick.delaySync;o.diffuse=pick.diffuse;
            o.matchComp=pick.matchComp;o.matchSat=pick.matchSat;
            o.width=mix(a.width,b.width);o.trim=mix(a.trim,b.trim);
            o.ping=mix(a.ping,b.ping);o.sweep=mix(a.sweep,b.sweep);
            o.gateMs=mix(a.gateMs,b.gateMs);
            for(int i=0;i<7;++i)o.fx[i]=mix(a.fx[i],b.fx[i]);
            o.feedback=mix(a.feedback,b.feedback);o.delayMs=mix(a.delayMs,b.delayMs);
            o.roomSize=mix(a.roomSize,b.roomSize);o.send2=mix(a.send2,b.send2);
        }
        if(mask&mod)for(int i=0;i<12;++i){
            auto x=a.mods[i],y=b.mods[i];
            auto& r=o.mods[i];r=pick.mods[i];
            if(x.source==y.source&&x.target==y.target){
                r.amount=mix(x.amount,y.amount);r.curve=mix(x.curve,y.curve);
            }else{
                // Bring incompatible routes through zero before changing destination.
                r.amount*=std::abs(2*t-1);
            }
        }
    }
    void rack(RackParams& o,const RackParams& a,const RackParams& b)const{
        strip(o.master,a.master,b.master);
        for(int i=0;i<6;++i)strip(o.bus[i],a.bus[i],b.bus[i]);
        for(int i=0;i<2;++i)strip(o.returns[i],a.returns[i],b.returns[i]);
        if(mask&effects)o.keepTails=t<.5f?a.keepTails:b.keepTails;
        if(mask&mod){
            o.attackMs=mix(a.attackMs,b.attackMs);o.decayMs=mix(a.decayMs,b.decayMs);
            o.lfoHz=frequency(a.lfoHz,b.lfoHz);o.lfoSync=t<.5f?a.lfoSync:b.lfoSync;
            for(int i=0;i<8;i++)o.macros[i]=mix(a.macros[i],b.macros[i]);
        }
    }
};
}

var feelToVar(const Expression& e){
    auto v=object();
    put(v,"outputDb",e.outputDb);put(v,"curve",e.curve);put(v,"lowpass",e.lowpass);
    put(v,"tilt",e.tilt);put(v,"transient",e.transient);
    put(v,"human",e.human);put(v,"cents",e.cents);
    put(v,"levelDb",e.levelDb);put(v,"offsetMs",e.offsetMs);
    put(v,"hardware",e.hardware);put(v,"bits",e.bits);
    put(v,"rateHz",e.rateHz);put(v,"dacHz",e.dacHz);
    put(v,"drive",e.drive);put(v,"wet",e.wet);
    Array<var> values;
    for(auto x:e.stageWet)values.add(x);
    put(v,"stageWet",values);
    return v;
}
Expression feelFromVar(const var& v){return readFeel(v,{});}

var captureShape(const Settings& settings,const Sounds& sounds,int selected,const var& prior){
    var doc=object(),categories=object();
    if(selected>=0){
        if(selected>=128||!present(sounds[selected]))return doc;
        put(categories,group(sounds[selected].category),savePad(settings.pads[selected],settings.rack.pad[selected]));
        put(doc,"categories",categories);
        return doc;
    }
    put(doc,"master",settings.master);put(doc,"voices",settings.voices);
    Array<var> buses,notes;
    for(auto& b:settings.buses)buses.add(saveBus(b));
    put(doc,"buses",buses);
    put(doc,"default",savePad(Pad{},Strip{}));
    StringArray edited;
    // Endpoints may refer to different kits. Retain the inactive endpoint's
    // original note rows when re-encoding a manual override.
    std::array<bool,128> retained{};
    if(auto* pads=prior["pads"].getArray())for(const auto& item:*pads){
        const int n=item["note"];
        if(isPositiveAndBelow(n,128))retained[n]=true;
    }
    for(int i=0;i<128;i++){
        if(!present(sounds[i])&&!retained[i]&&settings.rack.pad[i]==Strip{})continue;
        auto& p=settings.pads[i];
        auto& st=settings.rack.pad[i];
        auto v=savePad(p,st);
        auto category=group(sounds[i].category);
        // Prefer an edited representative to an untouched alternative on another note.
        bool changed=p.tune!=0||p.start!=0||p.end!=1||p.fadeIn!=0||p.fadeOut!=0||p.decayMs!=0||
                     p.reverse||p.mode!=0||p.send!=0||p.feel!=Expression{}||st!=Strip{};
        if(present(sounds[i])&&(!categories.hasProperty(category)||(!edited.contains(category)&&changed))){
            put(categories,category,v);
            if(changed)edited.add(category);
        }
        auto note=object();put(note,"note",i);put(note,"params",v);notes.add(note);
    }
    put(doc,"categories",categories);put(doc,"pads",notes);
    auto rack=rackToVar(settings.rack);
    rack.getDynamicObject()->removeProperty("pad");
    put(doc,"rack",rack);
    return doc;
}

void applyShape(Settings& out,const Sounds& sounds,const var& shape,int sections,bool exact){
    if(!shape.isObject()||!(sections&15))return;
    if(shape.hasProperty("onlyBus")){
        int index=(int)shape["onlyBus"];
        if((sections&effects)&&isPositiveAndBelow(index,6)&&shape["rack"].isObject()){
            const auto src=rackFromVar(shape["rack"]);
            auto& target=out.rack.bus[index];
            Blend{1.f,effects}.strip(target,src.bus[index],src.bus[index]);
            if((bool)shape["includeFilters"]){
                for(int i:{7,8})target.wet[i]=src.bus[index].wet[i];
                target.filters=src.bus[index].filters;target.parallel=src.bus[index].parallel;
            }
        }
        return;
    }
    if(sections&kit){
        out.master=number(shape["master"],out.master,0,4);
        out.voices=(int)number(shape["voices"],(float)out.voices,1,128);
    }
    if(auto* buses=shape["buses"].getArray())
        for(int i=0;i<std::min(6,buses->size());++i)loadBus(out.buses[i],buses->getReference(i),sections);
    if(shape["rack"].isObject()){
        const auto src=rackFromVar(shape["rack"]);
        if((bool)shape["onlyMaster"])Blend{1.f,sections&effects}.strip(out.rack.master,src.master,src.master);
        else Blend{1.f,sections}.rack(out.rack,src,src);
        if((sections&effects)&&(bool)shape["includeFilters"]){
            for(int i:{7,8})out.rack.master.wet[i]=src.master.wet[i];
            out.rack.master.filters=src.master.filters;out.rack.master.parallel=src.master.parallel;
        }
    }
    if(exact&&shape["pads"].isArray()){
        auto& pads=*shape["pads"].getArray();
        for(int i=0;i<std::min(128,pads.size());++i){
            const auto& item=pads.getReference(i);
            if(!item["note"].isInt()&&!item["note"].isInt64())continue;
            auto n=(int64)item["note"];
            if(n<0||n>=128||!item["params"].isObject())continue;
            auto& pad=out.pads[(size_t)n];
            if(sections&sound)pad.feel={};
            loadPad(pad,out.rack.pad[(size_t)n],item["params"],sections);
        }
    }else{
        const auto& categories=shape["categories"];
        for(int i=0;i<128;++i)if(present(sounds[i])){
            auto& p=out.pads[i];auto& s=out.rack.pad[i];
            auto specific=categories.getProperty(group(sounds[i].category),var());
            // Legacy files contain no expression block. Only reset addressed pads.
            if((sections&sound)&&(shape["default"].isObject()||specific.isObject()))p.feel={};
            loadPad(p,s,shape["default"],sections);
            loadPad(p,s,specific,sections);
        }
    }
}
void morphShape(Settings& out,const Settings& a,const Settings& b,float mix,int sections){
    if(!std::isfinite(mix))return;
    Blend blend{std::clamp(mix,0.f,1.f),sections};
    if(sections&kit){
        out.master=blend.mix(a.master,b.master);
        out.voices=mix<.5f?a.voices:b.voices;
    }
    for(int i=0;i<128;++i){
        blend.pad(out.pads[i],a.pads[i],b.pads[i]);
        blend.strip(out.rack.pad[i],a.rack.pad[i],b.rack.pad[i]);
    }
    for(int i=0;i<6;++i)blend.channel(out.buses[i],a.buses[i],b.buses[i]);
    blend.rack(out.rack,a.rack,b.rack);
}
bool pinShapeEdits(Settings& a,Settings& b,const Settings& before,const Settings& now){
    bool changed=false;
    auto pin=[&](auto& l,auto& r,const auto& old,const auto& value){
        if(old!=value){l=r=value;changed=true;}
    };
    auto fields=[&](auto& l,auto& r,const auto& old,const auto& value,auto... member){
        (pin(l.*member,r.*member,old.*member,value.*member),...);
    };
    auto array=[&](auto& l,auto& r,const auto& old,const auto& value){
        for(size_t i=0;i<value.size();++i)pin(l[i],r[i],old[i],value[i]);
    };
    auto channel=[&](Bus& l,Bus& r,const Bus& old,const Bus& value){
        fields(l,r,old,value,&Bus::gain,&Bus::pan,&Bus::send,&Bus::output,&Bus::mute,&Bus::solo);
    };
    auto strip=[&](Strip& l,Strip& r,const Strip& old,const Strip& value){
        if(old==value)return;
        fields(l,r,old,value,&Strip::delaySync,&Strip::diffuse,&Strip::matchComp,&Strip::matchSat);
        fields(l,r,old,value,&Strip::parallel,&Strip::order,&Strip::send2,&Strip::delayMs,
            &Strip::feedback,&Strip::roomSize,&Strip::width,&Strip::ping,&Strip::gateMs,&Strip::sweep,&Strip::trim);
        array(l.fx,r.fx,old.fx,value.fx);
        array(l.wet,r.wet,old.wet,value.wet);
        // A route may change destination through zero, so pin the route as a unit.
        array(l.mods,r.mods,old.mods,value.mods);
        for(int i=0;i<2;++i)fields(l.filters[i],r.filters[i],old.filters[i],value.filters[i],
            &FilterParams::type,&FilterParams::hz,&FilterParams::q);
    };
    fields(a,b,before,now,&Settings::master,&Settings::voices);
    for(size_t i=0;i<now.pads.size();++i){
        auto& l=a.pads[i];auto& r=b.pads[i];
        const auto& old=before.pads[i];const auto& value=now.pads[i];
        channel(l,r,old,value);
        fields(l,r,old,value,&Pad::tune,&Pad::fadeIn,&Pad::fadeOut,&Pad::decayMs,&Pad::reverse,&Pad::choke,&Pad::mode,&Pad::bus,&Pad::root);
        if(old.start!=value.start||old.end!=value.end){
            // A valid source region must remain ordered throughout the sweep.
            l.start=r.start=value.start;l.end=r.end=value.end;changed=true;
        }
        auto& x=l.feel;auto& y=r.feel;const auto& f=old.feel;const auto& g=value.feel;
        if(f!=g){
            fields(x,y,f,g,&Expression::curve,&Expression::outputDb,&Expression::lowpass,&Expression::tilt,
                &Expression::transient,&Expression::bits,&Expression::drive,&Expression::rateHz,&Expression::dacHz);
            array(x.stageWet,y.stageWet,f.stageWet,g.stageWet);
            // The intensity of a disabled endpoint is implicitly zero.
            if(f.human!=g.human||f.cents!=g.cents||f.levelDb!=g.levelDb||f.offsetMs!=g.offsetMs){
                x.human=y.human=g.human;x.cents=y.cents=g.cents;
                x.levelDb=y.levelDb=g.levelDb;x.offsetMs=y.offsetMs=g.offsetMs;changed=true;
            }
            if(f.hardware!=g.hardware||f.wet!=g.wet){
                x.hardware=y.hardware=g.hardware;x.wet=y.wet=g.wet;changed=true;
            }
        }
        strip(a.rack.pad[i],b.rack.pad[i],before.rack.pad[i],now.rack.pad[i]);
    }
    auto& l=a.rack;auto& r=b.rack;const auto& old=before.rack;const auto& value=now.rack;
    for(size_t i=0;i<now.buses.size();++i){
        channel(a.buses[i],b.buses[i],before.buses[i],now.buses[i]);
        strip(l.bus[i],r.bus[i],old.bus[i],value.bus[i]);
    }
    for(size_t i=0;i<value.returns.size();++i)strip(l.returns[i],r.returns[i],old.returns[i],value.returns[i]);
    strip(l.master,r.master,old.master,value.master);
    fields(l,r,old,value,&RackParams::attackMs,&RackParams::decayMs,&RackParams::lfoHz,&RackParams::keepTails,&RackParams::lfoSync);
    array(l.macros,r.macros,old.macros,value.macros);
    return changed;
}
void randomShape(Settings& settings,const Sounds& sounds,float amount,int sections){
    if(!std::isfinite(amount)||amount<=0)return;
    const float strength=std::min(amount,1.f);
    auto& rng=Random::getSystemRandom();
    auto vary=[&](float v,float step,float lo,float hi){
        return std::clamp(v+(2*rng.nextFloat()-1)*step*strength,std::min(v,lo),std::max(v,hi));
    };
    for(int i=0;i<128;i++)if(present(sounds[i])){
        auto& p=settings.pads[i];auto& strip=settings.rack.pad[i];
        bool centred=sounds[i].category=="Kick"||sounds[i].category=="Bass";
        if(sections&kit){
            p.pan=vary(p.pan,centred?.04f:.25f,-.65f,.65f);
            if(p.gain>0)p.gain=vary(p.gain,.1f,.25f,1.f);
        }
        if(sections&sound){
            auto& e=p.feel;
            if(e.human){
                e.cents=vary(e.cents,2,0,12);
                e.levelDb=vary(e.levelDb,.3f,0,2);
                e.offsetMs=vary(e.offsetMs,.5f,0,5);
            }
            if(e.hardware){
                e.bits=vary(e.bits,2,8,24);
                e.rateHz=vary(e.rateHz,3500,8000,96000);
                e.dacHz=vary(e.dacHz,1800,3000,24000);
                e.drive=vary(e.drive,.12f,0,.7f);
                e.wet=vary(e.wet,.12f,0,1);
            }
            p.tune=vary(p.tune,centred?1.5f:3.f,-12,12);
            p.end=vary(p.end,.16f,std::max(.45f,p.start+.001f),1);
            p.fadeOut=vary(p.fadeOut,65,0,250);
            for(auto& f:strip.filters)if(f.type!=0)f.hz*=std::exp2(vary(0,.8f,std::log2(20/f.hz),std::log2(20000/f.hz)));
        }
        if(sections&effects){
            p.send=vary(p.send,.09f,0,.3f);
            for(int j:{1,2,3})strip.fx[j]=vary(strip.fx[j],.18f,0,.55f);
        }
        if(sections&mod){
            for(auto& m:strip.mods)if(m.source)m.amount=vary(m.amount,.15f,-1,1);
        }
    }
    if(sections&mod){
        for(auto& m:settings.rack.macros)m=vary(m,.3f,0,1);
        settings.rack.lfoHz=vary(settings.rack.lfoHz,2,.1f,10);
        settings.rack.decayMs=vary(settings.rack.decayMs,220,20,1600);
    }
}
}
