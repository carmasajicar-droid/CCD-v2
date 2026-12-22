#include "Library.h"
#include <algorithm>
#include <string_view>
#include <vector>

namespace ccd {
Machine parse(String name){
    if (!name.containsChar(' ')) return {name, {}, name};
    auto make=name.upToFirstOccurrenceOf(" ",false,false);
    auto model=name.fromFirstOccurrenceOf(" ",false,false);
    // The full model remains intact, including extra spaces and punctuation.
    auto label=model.trim();
    auto prefix=label.initialSectionContainingOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    auto family=prefix.isEmpty()?label:prefix;
    if (label.startsWithIgnoreCase("Rhythm-Ace")) family="Rhythm-Ace";
    else if (label.startsWithIgnoreCase("HR16")) family="HR16";
    else if (label.startsWithIgnoreCase("DR-Pad")) family="DR-Pad";
    else if (label.startsWithIgnoreCase("ASR-X")) family="ASR-X";
    else if (make=="Sequential" && label.startsWith("Circuits ")) family=label.substring(9);
    else if (label.startsWithIgnoreCase("Rhythm-")) family=label;
    return {make,model,family};
}

String classify(String name){
    using View=std::string_view;
    using Keys=std::initializer_list<View>;
    // Numbers split labels (808TomLo, SD01). Abbreviations must match whole
    // tokens to avoid treating "swoop", "Crash" or "Chorus" as hats.
    auto text=name.toLowerCase().toStdString();
    std::vector<View> tokens;
    std::string compact;
    for(size_t i=0;i<text.size();){
        if(text[i]<'a'||text[i]>'z'){++i;continue;}
        auto start=i++;
        while(i<text.size()&&text[i]>='a'&&text[i]<='z')++i;
        tokens.emplace_back(text.data()+start,i-start);
        compact+=tokens.back();
    }
    auto word=[&](Keys keys){
        for(auto key:keys)if(std::find(tokens.begin(),tokens.end(),key)!=tokens.end())return true;
        return false;
    };
    auto contains=[&](Keys keys){
        for(auto key:keys)if(compact.find(key)!=std::string::npos)return true;
        return false;
    };
    auto starts=[&](Keys keys){
        for(auto token:tokens)for(auto key:keys)if(token.starts_with(key))return true;
        return false;
    };
    if(contains({"rimshot","sidestick","xstick","crossstick"})||starts({"rim"}))return "Rim";
    if(contains({"kick","bassdrum","bassdrm"})||word({"bd","kik","kck","bdr","bdrm","ebd"}))return "Kick";
    if(contains({"snare","snr"})||word({"sd","sn","sdr","esd","snar"}))return "Snare";
    if(contains({"clap"})||word({"cp","clp","hclp"}))return "Clap";
    if(contains({"snap"}))return "Snap";
    if(contains({"conga","congh","congl","congm","tumba","quinto"}))return "Conga";
    if(contains({"bongo"}))return "Bongo";
    if(contains({"cowb"})||word({"cb","cwb"}))return "Cowbell";
    if(contains({"clave"})||word({"clav","clv"}))return "Clave";
    if(contains({"tamb"}))return "Tambourine";
    if(contains({"shak"})||word({"shkr","shk"}))return "Shaker";
    if(contains({"marac"})||word({"mrc"}))return "Maracas";
    if(contains({"lowtom","lotom","tomlo","floortom"})||word({"lt","ltom"}))return "LowTom";
    if(contains({"hightom","hitom","tomhi"})||word({"ht","htom"}))return "HighTom";
    if(starts({"tom"})||word({"mt","mtom","etom","rtom","ftom","btom"}))return "Tom";
    bool hat=contains({"hihat","highhat","hhopen","hhclosed"})||starts({"hat","ophat","clhat","openhat","closedhat","pedalhat"})
             ||word({"hh","hht","hhc","hho","hhcl","hhop","clhh","ophh","chh","ohh","oh","ch","phh"});
    if(hat){
        if(word({"op","o","oh","ohh","hho","hhop","ophh"})||contains({"open","hatop","ophat"}))return "OpenHat";
        if(word({"cl","c","ch","chh","hhc","hhcl","clhh","phh"})||contains({"clos","hatcl","clhat","pedal"}))return "ClosedHat";
        return "Hat";
    }
    if(contains({"cym","crash","ride","splash","china"})||word({"crsh","cymb","cr","rd"}))return "Cymbal";
    if(contains({"perc","woodblock","wblock","guiro","guira","cabasa","timbal","agogo","triangle","cajon","tabla","djembe","bamboo","cuica","claves","castanet","surdo","vibra","gong","kalimba","talkingdrum"}))return "Perc";
    if(word({"fx","sfx","efx"})||contains({"effect","sweep"}))return "FX";
    if(contains({"bass"})||word({"bs"}))return "Bass";
    if(starts({"lead"}))return "Lead";
    if(starts({"pad"}))return "Pad";
    if(contains({"synth","piano","keys","organ","strings","waveform","brass","pluck","guitar"})||word({"syn","saw","sine","square"}))return "Synth";
    if(word({"open"}))return "OpenHat";
    if(word({"closed"}))return "ClosedHat";
    return "Other";
}
}
