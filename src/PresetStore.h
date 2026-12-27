#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace ccd {
using namespace juce;
struct PresetInfo {
    String name,type,tags,author,description,folder,id;
    int rating=0;
    bool favourite=false, factory=false;
    File file;
    var doc;
    String displayName() const;
    String displayTags() const;
    String displayDescription() const;
};

class PresetStore {
public:
    File root;
    std::vector<PresetInfo> items;
    StringArray vocabulary;
    explicit PresetStore(File factory=File(), File user=File());
    void refresh();
    Result setRoot(File);
    Result save(var doc, File existing=File());
    Result rename(int i,String);
    Result duplicate(int i);
    Result remove(int i);
    Result rate(int i,int stars,bool favourite);
    Result setVocabulary(StringArray);
    Result importFile(File);
    Result exportFile(int i,File);
    Result exportZip(File);
    static Result migrate(var&);

private:
    File factoryRoot, preferences;
    bool valid(int i) const;
    Result addBatch(std::vector<var>&);
    Result canExport(File,const String&) const;
};
}
