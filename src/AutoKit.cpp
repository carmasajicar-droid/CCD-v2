#include "AutoKit.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace ccd {
namespace {
using Sounds=std::vector<Sound>;
using Features=std::array<float,7>;
struct Variant {
    String base;
    int mode=0,rank=0;
};
Variant variant(const String& name){
    auto text=name.trim().toLowerCase();
    auto separators=" _-.[]()";
    auto bare=text.trimCharactersAtEnd(separators);
    auto prefix=bare.trimCharactersAtEnd("0123456789");
    auto digits=bare.substring(prefix.length());
    if(digits.isNotEmpty()&&digits.length()<=3){
        auto tag=prefix.trimCharactersAtEnd(separators);
        for(auto suffix:{"velocity","vel","v","rr"}){
            if(!tag.endsWith(suffix))continue;
            int n=digits.getIntValue();
            bool rr=String(suffix)=="rr";
            if(!rr&&(n<1||n>127))break;
            return {tag.dropLastCharacters((int)std::char_traits<char>::length(suffix)).trimCharactersAtEnd(separators),rr?1:3,n};
        }
    }
    const auto token=bare.fromLastOccurrenceOf("_",false,false);
    if(token.length()==1&&bare.contains("_")&&token[0]>='a'&&token[0]<='z')
        return {bare.dropLastCharacters(2),1,int(token[0])-'a'+1};
    for(auto suffix:{"soft","med","medium","hard"}){
        if(!bare.endsWith(suffix))continue;
        auto base=bare.dropLastCharacters((int)std::char_traits<char>::length(suffix)).trimCharactersAtEnd(separators);
        return {base,3,String(suffix)=="soft"?1:String(suffix)=="hard"?127:64};
    }
    return {text};
}
float unit(float x){return std::isfinite(x)?std::clamp(x,0.f,1.f):0.f;}
Features features(const Sound& s){
    float hz=unit(s.centroid/12000.f);
    auto decay=s.decay>0?s.decay:s.seconds;
    return {std::sqrt(hz),unit(std::log1p(10.f*decay)/3.f),unit((s.loudness+55)/55.f),
        s.lowEnergy>=0?unit(s.lowEnergy):unit(1-10*hz),
        s.highEnergy>=0?unit(s.highEnergy):hz,unit(s.tonality),
        s.noisiness>=0?unit(s.noisiness):unit(1-s.tonality)};
}
float distance(const Features& a,const Features& b){
    float d=0;
    for(size_t i=0;i<a.size();i++){float t=a[i]-b[i];d+=t*t;}
    return std::sqrt(d);
}
int preference(const Sound& s){
    auto n=s.name.toLowerCase();
    for(auto k:{"hard","soft","extreme","distort","dry","wet","crush"})if(n.contains(k))return 2;
    for(auto k:{"default","normal","std","mid","med"})if(n.contains(k))return 0;
    return n.endsWith("01")?0:1;
}
bool before(const Sounds& s,int a,int b){
    auto& x=s[a];auto& y=s[b];
    return std::tie(x.group,x.name,x.path,x.id,a)<std::tie(y.group,y.name,y.path,y.id,b);
}
struct Cluster {
    std::vector<int> members;
    Features mean{};
    void add(int i,const Features& f){
        members.push_back(i);
        for(size_t k=0;k<f.size();k++)mean[k]+=(f[k]-mean[k])/(float)members.size();
    }
};
// Stable ordering makes both ties and the incremental radius clustering repeatable.
// Keep the full set available to the browser, but avoid overweighting long RR sets.
int representative(const Sounds& s,const std::vector<int>& ids,const std::vector<Features>& f){
    std::map<std::tuple<String,String,int>,int> families;
    std::vector<int> voices;
    for(auto i:ids){
        auto v=variant(s[i].name);
        if(!v.mode){voices.push_back(i);continue;}
        auto [it,inserted]=families.emplace(std::make_tuple(s[i].group,v.base,v.mode),(int)voices.size());
        if(inserted){voices.push_back(i);continue;}
        int& prev=voices[it->second];
        auto score=[](int mode,int rank){return mode==1?rank:std::abs(rank-64);};
        if(score(v.mode,v.rank)<score(v.mode,variant(s[prev].name).rank))prev=i;
    }
    std::vector<Cluster> clusters;
    for(int id:voices){
        float min=.48f;int match=-1;
        for(int j=0;j<(int)clusters.size();j++){
            auto d=distance(f[id],clusters[j].mean);
            if(d<min){match=j;min=d;}
        }
        if(match<0){match=(int)clusters.size();clusters.emplace_back();}
        clusters[match].add(id,f[id]);
    }
    auto best=std::max_element(clusters.begin(),clusters.end(),[](auto& a,auto& b){
        return a.members.size()<b.members.size();
    });
    int chosen=-1;double cost=0;
    for(auto i:best->members){
        double d=0;
        for(auto j:best->members)d+=distance(f[i],f[j]);
        if(chosen<0||d<cost||(d==cost&&preference(s[i])<preference(s[chosen]))){chosen=i;cost=d;}
    }
    return chosen;
}
}
int classifyRole(const Sound& s){
    auto v=variant(s.name);
    auto n=(v.base.isEmpty()?s.name:v.base).toLowerCase();
    auto compact=n.retainCharacters("abcdefghijklmnopqrstuvwxyz");
    auto duration=s.decay>0?s.decay:s.seconds;
    auto cat=s.category;
    auto context=(s.folder+" "+s.group).toLowerCase();
    auto path=context+" "+n;
    if(path.contains("loop")||path.contains("ambience")||path.contains("ambient")||path.contains("stem ")||
       n.contains("stem")||n.contains("bpm")||cat=="FX"||classify(n)=="FX")return -1;
    auto named=classify(n);
    if(named=="Kick"&&(compact.contains("bassdrum")||compact.contains("kick")||!compact.contains("bass")))cat="Kick";
    if(cat.isEmpty()||cat=="Other")cat=named;
    if((n.contains("bass")&&named!="Kick"&&(context.contains("synth")||context.contains("key")||named=="Bass"))
        ||cat=="Synth"||cat=="Bass"||cat=="Pitched"||cat=="Lead"||cat=="Pad")return 92;
    if(duration>3.5f||s.seconds>9.f||s.loopEnd>s.loopStart)return -1;
    Sound clean;clean.name=n;clean.category=cat;
    int role=inferRole(clean);
    const bool ambiguous=role==91||(named=="Kick"&&compact.contains("snare"))||
                         (named=="Snare"&&compact.contains("kick"));
    if(!ambiguous)return role;
    // Keep uncertain material in the pool, rather than inventing a drum on silence.
    if(!(s.centroid>0&&duration>0))return 91;
    if(s.tonality>.76f&&(duration>.5f||context.contains("synth")))return 92;
    if(s.lowEnergy>.56f&&s.centroid<1200&&duration<1.6f)return 36;
    if(s.centroid>4500&&s.highEnergy>.4f&&s.tonality<.32f&&s.noisiness>.08f)
        return duration<.24f?42:46;
    if(s.centroid>1000&&s.centroid<4400&&s.noisiness>.12f&&s.tonality<.35f&&duration<.7f)return 38;
    return 91;
}
AutoKit buildAutoKit(const Sounds& s){
    AutoKit kit;
    std::vector<Features> f(s.size());
    for(int i=0;i<(int)s.size();i++){
        auto r=classifyRole(s[i]);
        if(r<0)continue;
        f[i]=features(s[i]);kit.candidates[r].push_back(i);
    }
    for(auto& ids:kit.candidates){
        if(ids.size()<2)continue;
        std::sort(ids.begin(),ids.end(),[&](int a,int b){return before(s,a,b);});
        auto id=representative(s,ids,f);
        auto it=std::find(ids.begin(),ids.end(),id);
        std::rotate(ids.begin(),it,it+1);
    }
    return kit;
}
// Availability for browsing depends on the machine, never the assigned playback slot.
int candidateRole(const AutoKit& pool,const RoleConfig& config,int role){
    if(!isPositiveAndBelow(role,128))return -1;
    std::array<int,128> pick;
    for(int i=0;i<128;++i)pick[i]=pool.candidates[i].empty()?-1:i;
    return resolveRoles(config,pick).roles[role].used;
}
std::vector<int> similarSounds(const Sounds& s,const std::vector<int>& ids,int current){
    std::vector<int> result;
    for(auto id:ids)if(isPositiveAndBelow(id,(int)s.size()))result.push_back(id);
    if(!isPositiveAndBelow(current,(int)s.size()))return result;
    auto pivot=features(s[current]);
    std::vector<float> d(s.size());
    for(auto id:result)d[id]=id==current?-1.f:distance(pivot,features(s[id]));
    std::sort(result.begin(),result.end(),[&](int a,int b){
        return d[a]!=d[b]?d[a]<d[b]:before(s,a,b);
    });
    return result;
}
LayerGroup soundLayers(const Sounds& s,const std::vector<int>& ids,int current){
    LayerGroup result;
    if(!isPositiveAndBelow(current,(int)s.size()))return result;
    auto target=variant(s[current].name);
    result.members={current};
    if(target.mode==0)return result;
    for(auto i:ids){
        if(!isPositiveAndBelow(i,(int)s.size())||i==current||s[i].group!=s[current].group)continue;
        auto x=variant(s[i].name);
        if(x.mode==target.mode&&x.base==target.base)result.members.push_back(i);
    }
    if(result.members.size()>1){
        result.mode=target.mode;
        std::sort(result.members.begin(),result.members.end(),[&](int a,int b){
            int x=variant(s[a].name).rank,y=variant(s[b].name).rank;
            return x!=y?x<y:before(s,a,b);
        });
    }
    return result;
}
}
