#include "PresetStore.h"
#include "V2Paths.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace ccd {
namespace {
constexpr int64 singleLimit=32*1024*1024, bundleLimit=64*1024*1024;
const StringArray kinds{"machine","kit","sound","fx","mod","pattern","snapshot"};
const StringArray initialTags{"Tight","Punchy","Boomy","Dry","Roomy","Lo-Fi","Crushed","Warm",
    "Bright","Dark","Vintage","Modern","Aggressive","Soft","Wide","Glitchy","Gated","Distorted","Clean"};
Result fail(const char* x){return Result::fail(String::fromUTF8(x));}
var object(){return new DynamicObject;}
void put(var& v,Identifier name,var value){v.getDynamicObject()->setProperty(name,value);}
String uid(){return Uuid().toString();}
String today(){return Time::getCurrentTime().toISO8601(true);}
bool inside(File f,File parent){return parent!=File()&&(f==parent||f.isAChildOf(parent));}
bool cleanPath(File f,File root){
    if(!inside(f,root))return false;
    for(;;){
        if(f.isSymbolicLink())return false;
        if(f==root)return true;
        auto p=f.getParentDirectory();
        if(p==f)return false;
        f=p;
    }
}
bool allowedFolder(String path){
    if(path.isEmpty())return true;
    if(path.length()>160||path.containsAnyOf("\\:*?\"<>|\r\n\t")||path.startsWith("/")||
        path.endsWith("/")||path.contains("//"))return false;
    for(auto part:StringArray::fromTokens(path,"/","")){
        if(part=="."||part==".."||part.endsWithChar('.')||part.trim()!=part||part.isEmpty())return false;
        auto stem=part.upToFirstOccurrenceOf(".",false,false).toUpperCase();
        if(stem=="CON"||stem=="AUX"||stem=="PRN"||stem=="NUL"||
           (stem.length()==4&&(stem.startsWith("COM")||stem.startsWith("LPT"))&&CharacterFunctions::isDigit(stem[3])))return false;
    }
    return true;
}
bool finite(const var& v,int depth=0){
    if(depth>64)return false;
    if(v.isDouble())return std::isfinite((double)v);
    if(auto* a=v.getArray())for(auto& x:*a)if(!finite(x,depth+1))return false;
    if(auto* ob=v.getDynamicObject())for(auto& p:ob->getProperties())if(!finite(p.value,depth+1))return false;
    return true;
}
var canonical(const var& v){
    if(auto* ob=v.getDynamicObject()){
        StringArray keys;
        for(auto& p:ob->getProperties())keys.add(p.name.toString());
        keys.sort(false);
        var out=object();
        for(auto& k:keys)put(out,k,canonical(ob->getProperty(k)));
        return out;
    }
    if(auto* a=v.getArray()){
        Array<var> out;
        for(auto& x:*a)out.add(canonical(x));
        return out;
    }
    return v;
}
String encode(const var& v){return JSON::toString(canonical(v),false,12)+"\n";}
var parseText(const String& text){
    int depth=0;
    bool quote=false,escape=false;
    for(auto c:text){
        if(escape){escape=false;continue;}
        if(quote&&c=='\\'){escape=true;continue;}
        if(c=='"'){quote=!quote;continue;}
        if(quote)continue;
        if((c=='['||c=='{')&&++depth>64)return {};
        if((c==']'||c=='}')&&--depth<0)return {};
    }
    if(quote||depth)return {};
    return JSON::parse(text);
}
var read(File f){
    if(!f.existsAsFile()||f.getSize()>singleLimit||f.isSymbolicLink())return {};
    return parseText(f.loadFileAsString());
}
Result write(File f,const var& v){
    auto text=encode(v);
    if(text.getNumBytesAsUTF8()>singleLimit)return fail("Слишком большой пресет");
    if(f.isSymbolicLink()||!f.replaceWithText(text))return fail("Не удалось записать файл");
    return Result::ok();
}
File meta(File root){return root.getChildFile(".ccd-meta");}
var metadata(File folder){
    auto m=read(meta(folder));
    return m.isObject()?m:object();
}
String keyFor(const PresetInfo& p){return (p.factory?"factory_":"user_")+p.id;}
StringArray uniqueTags(StringArray tags){
    tags.trim();tags.removeEmptyStrings();tags.removeDuplicates(true);return tags;
}
bool validRoot(File root,File factory){
    return root!=File()&&root!=root.getParentDirectory()&&!root.isSymbolicLink()&&
         !inside(root,factory)&&!inside(factory,root);
}
}
PresetStore::PresetStore(File factory,File user):factoryRoot(factory){
    File base=paths::roaming();
    if(user==File()){
        preferences=base.getChildFile("preset-folder.txt");
        auto path=preferences.loadFileAsString().trim();
        if(File::isAbsolutePath(path)&&File(path).isDirectory()&&paths::userFolder(File(path))&&validRoot(File(path),factoryRoot))user=File(path);
        else user=base.getChildFile("Presets");
    }
    if(validRoot(user,factoryRoot)){root=user;root.createDirectory();}
    refresh();
}
bool PresetStore::valid(int i)const{return isPositiveAndBelow(i,(int)items.size());}
Result PresetStore::setRoot(File folder){
    if(preferences!=File()&&!paths::userFolder(folder))
        return fail("Выберите подпапку в %APPDATA%\\CCD_v2");
    if(!validRoot(folder,factoryRoot))return fail("Выберите отдельную пользовательскую папку");
    auto result=folder.createDirectory();if(result.failed())return result;
    if(preferences!=File()&&(!preferences.getParentDirectory().createDirectory()||
       !preferences.replaceWithText(folder.getFullPathName())))return fail("Не удалось сохранить путь");
    root=folder;refresh();return Result::ok();
}
Result PresetStore::migrate(var& v){
    if(!v.isObject()||!finite(v))return fail("Повреждён JSON пресета");
    int version=(int)v.getProperty("schema",v.getProperty("version",1));
    if(version!=1&&version!=2)return fail("Неизвестная версия пресета");
    if(version==1){
        if(!v["data"].isObject())put(v,"data",v.getProperty("payload",v["state"]));
        if(!v["type"].isString())put(v,"type",v["kind"]);
        if(!v["name"].isString())put(v,"name",v["title"]);
        if(auto a=v["tags"].getArray()){
            StringArray tags;for(auto& t:*a)tags.add(t.toString());
            put(v,"tags",uniqueTags(tags).joinIntoString(", "));
        }
        for(auto k:{"payload","state","kind","title","version"})v.getDynamicObject()->removeProperty(k);
    }
    auto name=v["name"].toString().trim(),type=v["type"].toString().toLowerCase();
    if(!v["name"].isString()||name.isEmpty()||name.length()>180||!kinds.contains(type)||!v["data"].isObject())
        return fail("Нужны имя, тип и данные пресета");
    for(auto k:{"tags","folder","author","description","id","date"}){
        if(v[k].isVoid())put(v,k,"");
        if(!v[k].isString()||v[k].toString().length()>8192)return fail("Некорректные поля пресета");
    }
    if(!allowedFolder(v["folder"].toString()))return fail("Недопустимый путь папки");
    auto id=v["id"].toString();
    if(id.isEmpty())id="legacy-"+String::toHexString((type+name+v["folder"].toString()).hashCode64());
    if(id.length()>128||!id.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_."))
        return fail("Некорректный идентификатор");
    put(v,"schema",2);put(v,"name",name);put(v,"type",type);put(v,"id",id);
    return Result::ok();
}
void PresetStore::refresh(){
    items.clear();vocabulary=initialTags;
    auto prefs=root!=File()?metadata(root):object();
    if(auto a=prefs["vocabulary"].getArray()){
        vocabulary.clear();for(auto& x:*a)vocabulary.add(x.toString());
    }
    for(bool factory:{true,false}){
        File dir=factory?factoryRoot:root;
        if(dir==File()||!dir.isDirectory())continue;
        for(auto f:dir.findChildFiles(File::findFiles,true,"*.json",File::FollowSymlinks::no)){
            if(!cleanPath(f,dir))continue;
            auto v=read(f);
            if(migrate(v).failed())continue;
            PresetInfo item;
            item.file=f;item.doc=v;item.factory=factory;
            item.name=v["name"].toString();item.type=v["type"].toString();item.id=v["id"].toString();
            item.folder=v["folder"].toString();item.description=v["description"].toString();
            if(item.folder.isEmpty()&&f.getParentDirectory()!=dir)item.folder=f.getParentDirectory().getRelativePathFrom(dir).replaceCharacter('\\','/');
            item.author=v["author"].toString();item.tags=v["tags"].toString();
            auto flags=prefs.getProperty(keyFor(item),var());
            item.favourite=flags.getProperty("favourite",v["favourite"]);
            item.rating=jlimit(0,5,(int)flags.getProperty("rating",v["rating"]));
            items.push_back(item);
        }
    }
    std::sort(items.begin(),items.end(),[](auto& a,auto& b){
        if(a.factory!=b.factory)return a.factory;
        if(auto r=a.folder.compareNatural(b.folder))return r<0;
        if(auto r=a.name.compareNatural(b.name))return r<0;
        return a.id<b.id;
    });
}
Result PresetStore::save(var doc,File existing){
    doc=doc.clone();
    if(doc.isObject()&&doc["id"].toString().isEmpty())put(doc,"id",uid());
    auto check=migrate(doc);if(check.failed())return check;
    if(!validRoot(root,factoryRoot))return fail("Не выбрана папка пресетов");
    File target=existing;
    if(existing!=File()){
        auto it=std::find_if(items.begin(),items.end(),[&](auto& p){return !p.factory&&p.file==existing;});
        if(it==items.end()||!cleanPath(existing,root)||!existing.existsAsFile())return fail("Сохраните как новый пресет");
        auto old=read(existing);
        if(migrate(old).failed()||old["id"].toString()!=it->id)return fail("Файл изменён извне");
        put(doc,"id",it->id);
    }else{
        auto id=doc["id"].toString();
        for(auto& p:items)if(p.id==id){put(doc,"id",uid());break;}
        auto folder=doc["folder"].toString();
        auto parent=folder.isEmpty()?root:root.getChildFile(folder);
        if(!cleanPath(parent,root))return fail("Некорректная папка");
        auto ok=parent.createDirectory();if(ok.failed())return ok;
        target=parent.getChildFile(uid()+".json");
    }
    put(doc,"date",today());
    auto status=write(target,doc);if(status.wasOk())refresh();return status;
}
Result PresetStore::rename(int i,String name){
    if(!valid(i)||items[i].factory)return fail("Переименовать можно только собственный пресет");
    auto doc=items[i].doc.clone();put(doc,"name",name);
    return save(doc,items[i].file);
}
Result PresetStore::duplicate(int i){
    if(!valid(i))return fail("Выберите пресет");
    auto doc=items[i].doc.clone();put(doc,"id",uid());
    auto base=items[i].name+String::fromUTF8(" — копия"),n=base;
    for(int count=2;std::any_of(items.begin(),items.end(),[&](auto& p){return p.name==n;});++count)n=base+" "+String(count);
    put(doc,"name",n);return save(doc);
}
Result PresetStore::remove(int i){
    if(!valid(i)||items[i].factory||!cleanPath(items[i].file,root))return fail("Нельзя удалить этот пресет");
    auto current=read(items[i].file);
    if(migrate(current).failed()||current["id"].toString()!=items[i].id)return fail("Файл изменён извне");
    if(!items[i].file.moveToTrash())return fail("Не удалось перенести файл в корзину");
    refresh();return Result::ok();
}
Result PresetStore::rate(int i,int stars,bool favourite){
    if(!valid(i)||!validRoot(root,factoryRoot))return fail("Выберите пресет");
    auto m=metadata(root),flags=object();
    put(flags,"rating",jlimit(0,5,stars));put(flags,"favourite",favourite);
    put(m,keyFor(items[i]),flags);auto status=write(meta(root),m);
    if(status.wasOk()){items[i].rating=jlimit(0,5,stars);items[i].favourite=favourite;}
    return status;
}
Result PresetStore::setVocabulary(StringArray words){
    if(!validRoot(root,factoryRoot))return fail("Не выбрана папка пресетов");
    auto m=metadata(root);words=uniqueTags(words);
    Array<var> values;for(auto& t:words)values.add(t);
    put(m,"vocabulary",values);auto status=write(meta(root),m);
    if(status.wasOk())vocabulary=words;
    return status;
}
Result PresetStore::addBatch(std::vector<var>& docs){
    if(!validRoot(root,factoryRoot)||docs.empty())return fail("В файле нет пресетов");
    std::set<String> ids;
    for(auto& p:items)ids.insert(p.id);
    std::vector<File> destinations;
    for(auto& doc:docs){
        auto check=migrate(doc);if(check.failed())return check;
        if(!ids.insert(doc["id"].toString()).second)put(doc,"id",uid());
        auto folder=doc["folder"].toString();
        auto parent=folder.isEmpty()?root:root.getChildFile(folder);
        if(!cleanPath(parent,root))return fail("Недопустимый путь");
        destinations.push_back(parent.getChildFile(uid()+".json"));
    }
    for(size_t n=0;n<docs.size();++n){
        auto dest=destinations[n];auto status=dest.getParentDirectory().createDirectory();
        if(status.wasOk())status=write(dest,docs[n]);
        if(status.failed()){
            // Only roll back files with fresh UUIDs created in this import.
            for(size_t k=0;k<n;++k)destinations[k].deleteFile();
            return status;
        }
    }
    refresh();return Result::ok();
}
Result PresetStore::importFile(File f){
    if(!f.existsAsFile()||f.getSize()>bundleLimit)return fail("Недоступный или слишком большой файл");
    std::vector<var> docs;
    if(f.hasFileExtension("json"))docs.push_back(read(f));
    else if(f.hasFileExtension("zip")){
        ZipFile archive(f);
        if(archive.getNumEntries()>4096)return fail("В архиве слишком много файлов");
        int64 total=0;
        for(int i=0;i<archive.getNumEntries();++i){
            auto e=archive.getEntry(i);
            if(!e||e->isSymbolicLink||e->uncompressedSize<0||e->uncompressedSize>singleLimit||
               (total+=e->uncompressedSize)>bundleLimit)return fail("Недопустимый размер или ссылка в архиве");
            auto name=e->filename;
            if(name.endsWithChar('/')&&allowedFolder(name.dropLastCharacters(1)))continue;
            if(!allowedFolder(name)||!name.endsWithIgnoreCase(".json"))return fail("Ожидался архив JSON без внешних путей");
            std::unique_ptr<InputStream> input(archive.createStreamForEntry(i));
            MemoryBlock bytes;
            if(!input||input->readIntoMemoryBlock(bytes,(int)e->uncompressedSize+1)!=e->uncompressedSize)
                return fail("Неполный файл в архиве");
            docs.push_back(parseText(String::fromUTF8(bytes.begin(),(int)bytes.getSize())));
        }
    }else return fail("Выберите JSON или ZIP");
    return addBatch(docs);
}
Result PresetStore::canExport(File f,const String& ext) const{
    if(!paths::exportAllowed(f)||!f.hasFileExtension(ext)||inside(f,factoryRoot)||f.isSymbolicLink())
        return fail("Выберите файл вне фабричной библиотеки с подходящим расширением");
    if(ext=="json"&&inside(f,root))
        return fail("Для записи внутри библиотеки используйте «Сохранить как»");
    return Result::ok();
}
Result PresetStore::exportFile(int i,File f){
    if(!valid(i))return fail("Выберите пресет");
    auto result=canExport(f,"json");if(result.failed())return result;
    return write(f,items[i].doc);
}
Result PresetStore::exportZip(File f){
    auto check=canExport(f,"zip");if(check.failed())return check;
    if(items.empty()||items.size()>4096)return fail("Для архива необходимо от 1 до 4096 пресетов");
    ZipFile::Builder zip;
    int64 total=0;
    for(auto& p:items){
        auto text=encode(p.doc);auto bytes=text.getNumBytesAsUTF8();
        if(bytes>singleLimit||(total+=(int64)bytes)>bundleLimit)return fail("Слишком большой архив");
        zip.addEntry(new MemoryInputStream(text.toRawUTF8(),bytes,true),6,
                     p.type+"/"+File::createLegalFileName(p.name).substring(0,60)+"-"+uid().substring(0,8)+".json",Time::getCurrentTime());
    }
    MemoryOutputStream out;
    if(!zip.writeToStream(out,nullptr)||!f.replaceWithData(out.getData(),out.getDataSize()))return fail("Не удалось записать ZIP");
    return Result::ok();
}
}
