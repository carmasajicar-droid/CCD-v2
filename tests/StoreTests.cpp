#include "PresetStore.h"
#include "V2Paths.h"
#include <gtest/gtest.h>
namespace ccd {
namespace {
struct StoreTests:testing::Test{
    File base=File::createTempFile("ccdStore");
    File factory=base.getChildFile("Factory"),user=base.getChildFile("User");
    void SetUp() override {ASSERT_TRUE(factory.createDirectory().wasOk());}
    void TearDown() override {base.deleteRecursively();}
    var preset(String type){
        auto v=JSON::parse(R"({"schema":2,"name":"Room","tags":"Roomy, Dry","folder":"Drums/A","data":{"gain":0.5}})");
        v.getDynamicObject()->setProperty("type",type);return v;
    }
};
TEST_F(StoreTests,VersionIsolation){
    auto old=File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Codex Cora/CCD");
    EXPECT_FALSE(paths::userFolder(old.getChildFile("Presets")));
    EXPECT_TRUE(paths::userFolder(paths::roaming().getChildFile("Presets")));
    EXPECT_EQ(paths::local().getFileName(),"CCD_v2");
    auto previous=base.getChildFile("v1.json");
    ASSERT_TRUE(previous.replaceWithText(JSON::toString(preset("sound"))));
    auto original=previous.loadFileAsString();
    PresetStore bank(factory,user);
    ASSERT_TRUE(bank.importFile(previous).wasOk());
    EXPECT_TRUE(bank.exportFile(0,previous).failed());
    EXPECT_EQ(previous.loadFileAsString(),original);
}
TEST_F(StoreTests,SevenKindsAndBundle){
    PresetStore store(factory,user);
    for(auto type:{"machine","kit","sound","fx","mod","pattern","snapshot"})
        ASSERT_TRUE(store.save(preset(type)).wasOk());
    ASSERT_EQ(store.items.size(),7u);
    auto zip=base.getChildFile("all.zip");
    ASSERT_TRUE(store.exportZip(zip).wasOk());
    PresetStore other(factory,base.getChildFile("Other"));
    ASSERT_TRUE(other.importFile(zip).wasOk());
    ASSERT_EQ(other.items.size(),7u);
    for(auto& p:other.items){
        EXPECT_EQ(p.folder,"Drums/A");
        EXPECT_EQ((int)p.doc["schema"],2);
        EXPECT_DOUBLE_EQ((double)p.doc["data"]["gain"],0.5);
        EXPECT_EQ(p.tags,"Roomy, Dry");
        EXPECT_TRUE(p.file.isAChildOf(other.root));
    }
    auto single=base.getChildFile("one.json");
    ASSERT_TRUE(other.exportFile(0,single).wasOk());
    ASSERT_TRUE(other.importFile(single).wasOk());
    EXPECT_EQ(other.items.size(),8u);
}
TEST_F(StoreTests,FactoryProtectedMetadataPersists){
    auto f=factory.getChildFile("fx.json");
    ASSERT_TRUE(f.replaceWithText(JSON::toString(preset("fx"))));
    auto text=f.loadFileAsString();
    PresetStore store(factory,user);
    ASSERT_EQ(store.items.size(),1u);
    ASSERT_TRUE(store.items[0].factory);
    EXPECT_TRUE(store.remove(0).failed());
    EXPECT_TRUE(store.rename(0,"No").failed());
    EXPECT_TRUE(store.save(preset("mod"),f).failed());
    EXPECT_TRUE(store.rate(0,4,true).wasOk());
    EXPECT_TRUE(store.setVocabulary({"A","B","a"}).wasOk());
    EXPECT_TRUE(store.duplicate(0).wasOk());
    ASSERT_EQ(store.items.size(),2u);
    EXPECT_TRUE(store.rename(1,"New").wasOk());
    store.refresh();
    EXPECT_EQ(store.items[1].name,"New");
    EXPECT_EQ(store.items[0].rating,4);
    EXPECT_TRUE(store.items[0].favourite);
    EXPECT_EQ(store.vocabulary.size(),2);
    EXPECT_EQ(f.loadFileAsString(),text);
}
TEST_F(StoreTests,MigrationAndInvalidInput){
    auto old=JSON::parse(R"({"version":1,"kind":"sound","title":"Old","tags":["Warm","Dry"],"payload":{"test":1}})");
    ASSERT_TRUE(PresetStore::migrate(old).wasOk());
    EXPECT_EQ(old["tags"].toString(),"Warm, Dry");
    EXPECT_EQ((int)old["data"]["test"],1);
    EXPECT_EQ((int)old["schema"],2);
    PresetStore store(factory,user);
    old.getDynamicObject()->setProperty("schema",99);
    EXPECT_TRUE(store.save(old).failed());
    auto v=preset("kit");
    v.getDynamicObject()->setProperty("folder","../Factory");
    EXPECT_TRUE(store.save(v).failed());
    EXPECT_TRUE(store.setRoot(factory).failed());
    EXPECT_TRUE(store.items.empty());
}
TEST_F(StoreTests,RejectsEntireUnsafeZip){
    auto doc=JSON::toString(preset("sound"));
    ZipFile::Builder b;
    for(auto name:{"valid.json","../evil.json"})
        b.addEntry(new MemoryInputStream(doc.toRawUTF8(),doc.getNumBytesAsUTF8(),true),6,name,Time::getCurrentTime());
    MemoryOutputStream data;
    ASSERT_TRUE(b.writeToStream(data,nullptr));
    auto f=base.getChildFile("bad.zip");
    ASSERT_TRUE(f.replaceWithData(data.getData(),data.getDataSize()));
    PresetStore store(factory,user);
    ASSERT_TRUE(store.importFile(f).failed());
    EXPECT_TRUE(store.items.empty());
    EXPECT_FALSE(base.getChildFile("evil.json").exists());
}
}
}
