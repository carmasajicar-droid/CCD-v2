#include "Library.h"
#include "Adpcm.h"
#include <juce_dsp/juce_dsp.h>
#include <fstream>
#include <map>
#include <vector>
#include <future>
#include <sstream>
#include <deque>
#include <cmath>
namespace ccd {
static var object(){return var(new DynamicObject);}
static void set(var& v,Identifier k,var x){v.getDynamicObject()->setProperty(k,x);}
static double db(double a){return 20*std::log10(std::max(a,1.e-9));}
var analyse(AudioFormatReader& r){
 auto n=r.lengthInSamples;
 int channels=(int)r.numChannels;
 if(n<=0||channels<1||channels>2||r.sampleRate<=0) throw std::runtime_error("invalid format");
 var v=object();
 set(v,"rate",r.sampleRate);set(v,"bits",(int)r.bitsPerSample);set(v,"floating",r.usesFloatingPointData);
 set(v,"channels",channels);set(v,"frames",n);set(v,"seconds",n/r.sampleRate);
 auto& meta=r.metadataValues;
 set(v,"info",meta.getValue("INAM",""));
 set(v,"root",jlimit(0,127,meta.getValue("MidiUnityNote","60").getIntValue()));
 for(auto key:{"Loop0Start","Loop0End","Loop0Type"}) if(meta.containsKey(key)) set(v,key,meta[key].getLargeIntValue());
 constexpr int size=4096;
 AudioBuffer<float> block(channels,size);
 double peak=0,sum=0,dc[2]{},bins[64]{},best=-1;
 int64 end=0;
 std::vector<float> data(size*2);
 bool clipped=false;
 for(int64 pos=0;pos<n;pos+=size){
   auto len=(int)std::min<int64>(size,n-pos);
   if(!r.read(&block,0,len,pos,true,true)) throw std::runtime_error("read failed");
   for(int c=0;c<channels;++c){
     double energy=0;
     auto p=block.getReadPointer(c);
     for(int i=0;i<len;++i){
       double x=p[i],a=std::abs(x);
       if(!std::isfinite(x)) throw std::runtime_error("nonfinite");
       peak=std::max(peak,a);dc[c]+=x;energy+=x*x;
       if(a>0.0001)end=std::max(end,pos+i+1);
       clipped|=x<=-1||x>=(r.usesFloatingPointData?1.0:1.0-std::ldexp(1.0,1-(int)r.bitsPerSample));
       auto& b=bins[(pos+i)*64/n];b=std::max(b,a);
     }
     sum+=energy;
     if(energy>best){best=energy;std::fill(data.begin(),data.end(),0.f);std::copy_n(p,len,data.begin());}
   }
 }
 double rms=sqrt(sum/(n*double(channels))), offset=std::abs(dc[0])>=std::abs(dc[1])?dc[0]/n:dc[1]/n;
 set(v,"peakDb",db(peak));set(v,"rmsDb",db(rms));set(v,"loudnessEstimateDb",db(rms)-0.691);
 set(v,"matchGainDb",rms>0?std::min({12.,-18-db(rms),-1-db(peak)}):0.);
 set(v,"dc",offset);set(v,"clipped",clipped);
 set(v,"endFrame",std::min(n,end+(int64)(0.005*r.sampleRate)));set(v,"fadeMs",5);
 set(v,"longTail",n-end>r.sampleRate*0.25 && n-end>n/3);
 Array<var> wave;for(auto b:bins)wave.add(roundToInt(255*std::min(1.,b)));set(v,"wave",wave);
 // Autocorrelation on the strongest window, decimated to about 12 kHz.
 int stride=std::max(1,int(r.sampleRate/12000)),count=size/stride,lag=0;
 double score=0;
 for(int k=std::max(2,int(r.sampleRate/stride/1200));k<std::min(count/2,int(r.sampleRate/stride/35));++k){
   double xy=0,xx=0,yy=0;
   for(int i=k;i<count;++i){
     double a=data[i*stride]-offset,b=data[(i-k)*stride]-offset;
     xy+=a*b;xx+=a*a;yy+=b*b;
   }
   double corr=xy/std::sqrt(xx*yy+1e-24);
   if(corr>score+0.002){score=corr;lag=k;}
 }
 set(v,"tonality",score);set(v,"pitchHz",score>0.55?r.sampleRate/(stride*lag):0.);
 static thread_local dsp::FFT fft(12);

 static thread_local dsp::WindowingFunction<float> window(size,dsp::WindowingFunction<float>::hann);
 window.multiplyWithWindowingTable(data.data(),size);
 fft.performFrequencyOnlyForwardTransform(data.data(),true);
 double weight=0,freq=0;
 for(int i=1;i<=size/2;++i){weight+=data[i];freq+=data[i]*i;}
 double power=0,low=0,high=0,logs=0;
 for(int i=1;i<=size/2;i++){
   double hz=i*r.sampleRate/size,p=double(data[i])*data[i];power+=p;
   if(hz<180)low+=p;
   if(hz>4000)high+=p;
   logs+=std::log(p+1e-24);
 }
 set(v,"lowEnergy",low/(power+1e-24));set(v,"highEnergy",high/(power+1e-24));
 set(v,"noisiness",power>0?std::exp(logs/(size/2))/(power/(size/2)+1e-24):0.);
 set(v,"centroidHz",freq/(weight+1e-24)*r.sampleRate/size);
 return v;
}

static String str(fs::path p){return String(p.generic_wstring().c_str());}
static File file(fs::path p){return File(String(fs::absolute(p).wstring().c_str()));}
static void save(fs::path p,var value){
 if(!file(p).replaceWithText(JSON::toString(value,false,10))) throw std::runtime_error("database write failed");
}
static String id(String s){return String::toHexString(s.hashCode64());}
Stats scan(fs::path root,fs::path database,std::function<void(int,int)> progress){
 Stats stats;
 root=fs::canonical(root);database=fs::weakly_canonical(database);
 auto rel=database.lexically_relative(root);
 if(!rel.empty()&&*rel.begin()!="..")throw std::runtime_error("choose a separate database");
 fs::create_directories(database/"profiles");fs::create_directories(database/"index");

 std::vector<fs::path> dirs;
 for(auto& d:fs::directory_iterator(root))if(!d.is_symlink()&&d.is_directory())dirs.push_back(d.path());
 std::sort(dirs.begin(),dirs.end());
 Array<var> machines;
 std::ofstream report(database/"warnings.tsv",std::ios::binary);
 report<<"\xef\xbb\xbf" "Машина\tФайл\tПредупреждение\n";
 struct Result {Stats totals;var entry;std::string warnings;};
 auto process=[](fs::path dir,fs::path database){
   Stats stats;
   std::ostringstream report;
   AudioFormatManager formats;formats.registerBasicFormats();
   auto name=str(dir.filename()),key=id(name);
   auto machine=parse(name);
   auto index=database/"index"/(key.toStdString()+".json");
   auto profile=database/"profiles"/index.filename();
   var prefs=JSON::parse(file(profile));
   if(!fs::exists(profile)){
     prefs=object();set(prefs,"schema",1);set(prefs,"folder",name);set(prefs,"manufacturer",machine.make);
     set(prefs,"family",machine.family);set(prefs,"alias","");set(prefs,"tags",Array<var>{});
     set(prefs,"variants","separate");set(prefs,"keyboard","auto");set(prefs,"photo","");
     set(prefs,"sounds",object());save(profile,prefs);
   } else if(!prefs.isObject())throw std::runtime_error("invalid profile JSON");
   var old=JSON::parse(file(index));
   std::map<String,var> cache;
   if((int)old["schema"]==2)if(auto a=old["sounds"].getArray())for(auto& x:*a)cache[x["path"].toString()]=x;
   std::vector<fs::path> paths;
   std::map<fs::path,std::pair<int64,int64>> attributes;
   for(auto& f:fs::recursive_directory_iterator(dir)){
     if(f.is_symlink()||!f.is_regular_file())continue;
     auto ext=str(f.path().extension()).toLowerCase();
     if(ext==".wav"||ext==".aif"||ext==".aiff"){
       paths.push_back(f.path());
       attributes[f.path()]={(int64)f.file_size(),(int64)f.last_write_time().time_since_epoch().count()};
     }
   }
   std::sort(paths.begin(),paths.end(),[](auto& a,auto& b){
     auto x=str(a),y=str(b);int cmp=x.compareNatural(y);return cmp?cmp<0:x<y;
   });
   String list;
   Array<var> sounds;
   var counts=object(),entry=object();
   int pitched=0;
   bool dirty=paths.size()!=cache.size();
   if(paths.empty())report<<name<<"\t\tПустая папка\n";
   if(machine.model.isEmpty())report<<name<<"\t\tНазвание без модели\n";
   for(auto& p:paths){
     auto path=str(p.lexically_relative(dir)),stem=str(p.stem());
     auto [size,time]=attributes.at(p);
     auto stamp=String(time);
     auto soundId=id(path);
     list+=path+"\n"; stats.bytes+=size;
     var sound=cache[path];
     if(sound["stamp"].toString()!=stamp||(int64)sound["bytes"]!=size){
       dirty=true;
       try{
         std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file(p).createInputStream()));
         bool compressed=!reader;
         if(compressed)reader=adpcm(file(p));
         if(!reader)throw std::runtime_error("unsupported audio");
         // Some legacy exports mark a PCM16 payload as IEEE float.
         if(reader->usesFloatingPointData && reader->bitsPerSample==16 && size<67108864){
           MemoryBlock raw;
           if(!file(p).loadFileAsData(raw)||raw.getSize()<44||memcmp(raw.getData(),"RIFF",4)
              ||memcmp(raw.begin()+8,"WAVEfmt ",8)||raw[20]!=3||raw[21]!=0
              ||raw[32]!=2*reader->numChannels||raw[33]!=0)throw std::runtime_error("invalid float header");
           raw[20]=1;
           WavAudioFormat format;
           reader.reset(format.createReaderFor(new MemoryInputStream(raw,false),true));
           if(!reader)throw std::runtime_error("invalid PCM16");
           sound=analyse(*reader);reader.reset();set(sound,"pcm16Fallback",true);
         }else sound=analyse(*reader);
         if(compressed)set(sound,"codec","MS ADPCM");
       }catch(const std::exception& e){++stats.errors;report<<name<<"\t"<<path<<"\t"<<e.what()<<"\n";continue;}
       ++stats.read;
       set(sound,"id",soundId);set(sound,"stamp",stamp);set(sound,"bytes",size);set(sound,"path",path);
       auto group=path.upToLastOccurrenceOf("/",false,false);
       if(!path.contains("/"))group="";
       if(group==name)group="";else if(group.startsWith(name+"/"))group=group.substring(name.length()+1);
       set(sound,"group",group);set(sound,"name",stem);
       set(sound,"variant",group+"/"+stem.trimCharactersAtEnd("0123456789 _-[]()").toLowerCase());
     }
     if((int)sound["classifier"]!=2){
       auto category=classify(stem);if(category=="Other")category=classify(sound["group"].toString());
       set(sound,"category",category);set(sound,"choke",category.endsWith("Hat")?1:0);
       set(sound,"classifier",2);dirty=true;
     }
     auto overrideData=prefs["sounds"].getProperty(Identifier(soundId),var());
     auto cat=overrideData.getProperty("category",sound["category"]).toString();
     if(cat.isEmpty())cat="Other";
     set(counts,cat,1+(int)counts.getProperty(cat,0));
     if((double)sound["tonality"]>0.8)++pitched;
     auto warn=[&](const char* msg){report<<name<<"\t"<<path<<"\t"<<msg<<"\n";};
     if((bool)sound["pcm16Fallback"])warn("Заголовок float16, прочитан как PCM16");
     if((bool)sound["clipped"])warn("Пик на пределе или выше");
     if(std::abs((double)sound["dc"])>=0.005)warn("DC");
     if((bool)sound["longTail"])warn("Длинный тихий хвост");
     if(stem.trimCharactersAtEnd("0123456789 -_").isEmpty())warn("Имя без букв");
     stats.ram+=(int64)sound["frames"]*(int)sound["channels"]*4;
     sounds.add(sound);++stats.sounds;
   }
   set(entry,"schema",1);set(entry,"folder",name);set(entry,"id",name+"-"+id(list));
   set(entry,"key",key);set(entry,"model",machine.model);set(entry,"manufacturer",prefs["manufacturer"]);
   set(entry,"alias",prefs["alias"]);set(entry,"family",prefs["family"]);set(entry,"tags",prefs["tags"]);
   set(entry,"bytes",stats.bytes);set(entry,"floatBytes",stats.ram);set(entry,"errors",stats.errors);
   set(entry,"count",sounds.size());set(entry,"categories",counts);set(entry,"keyboardSuggested",sounds.size()==1||pitched*2>sounds.size());

   if(dirty||!old.isObject()){
     var indexData=object();set(indexData,"schema",2);set(indexData,"sounds",sounds);save(index,indexData);
   }
   return Result{stats,entry,report.str()};
 };
 // Keep at most six machines in flight and commit in folder order.
 std::deque<std::future<Result>> pending;
 auto collect=[&]{
   auto result=pending.front().get();pending.pop_front();
   machines.add(result.entry);report<<result.warnings;
   stats.read+=result.totals.read;stats.sounds+=result.totals.sounds;
   stats.errors+=result.totals.errors;stats.ram+=result.totals.ram;stats.bytes+=result.totals.bytes;
   progress(++stats.machines,(int)dirs.size());
 };
 for(auto& dir:dirs){
   pending.push_back(std::async(std::launch::async,process,dir,database));
   if(pending.size()>=6)collect();
 }
 while(!pending.empty())collect();
 if(!report.flush())throw std::runtime_error("report write failed");
 var catalog=object();set(catalog,"schema",1);set(catalog,"machines",machines);
 set(catalog,"sounds",stats.sounds);set(catalog,"bytes",stats.bytes);set(catalog,"floatBytes",stats.ram);set(catalog,"errors",stats.errors);
 save(database/"catalog.json",catalog);
 return stats;
}
}
