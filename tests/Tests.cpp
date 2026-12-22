#include <gtest/gtest.h>
#include "Library.h"
using namespace ccd;
TEST(Parser,Names){
 EXPECT_EQ(parse("Akai MPC500").family,"MPC");
 EXPECT_EQ(parse("Boss DR-55").model,"DR-55");
 EXPECT_EQ(parse("4-In-The-Floor Percussion-Combo").make,"4-In-The-Floor");
 EXPECT_EQ(parse("Acetone Rhythm-Ace-FR-7L").family,"Rhythm-Ace");
 EXPECT_EQ(parse("Alesis HR16B").family,"HR16");
}
TEST(Classifier,Categories){
 EXPECT_EQ(classify("FR-6 - HH_Cl"),"ClosedHat");
 EXPECT_EQ(classify("FR-6 - HH_Op"),"OpenHat");
 EXPECT_EQ(classify("BD01"),"Kick");
 EXPECT_EQ(classify("Snare 10"),"Snare");
 EXPECT_EQ(classify("???"),"Other");
}
static MemoryBlock wav(int bits,bool fp){
 MemoryOutputStream out;
 int bytes=bits/8;
 out.write("RIFF",4);out.writeInt(36+4*bytes);out.write("WAVEfmt ",8);out.writeInt(16);
 out.writeShort(fp?3:1);out.writeShort(1);out.writeInt(44100);out.writeInt(44100*bytes);
 out.writeShort((short)bytes);out.writeShort((short)bits);out.write("data",4);out.writeInt(4*bytes);
 for(int v:{0,1,-1,0}){
   if(fp)out.writeFloat(v*0.5f);
   else if(bits==8)out.writeByte((char)(128+64*v));
   else {for(int j=1;j<bytes;++j)out.writeByte(0);out.writeByte((char)(64*v));} 
 }
 return out.getMemoryBlock();
}
TEST(Import,NativeFloatNull){
 for(int bits:{8,16,24,32,0}){
   auto raw=wav(bits?bits:32,!bits);
   WavAudioFormat format;
   std::unique_ptr<AudioFormatReader> reader(format.createReaderFor(new MemoryInputStream(raw,false),true));
   ASSERT_NE(reader,nullptr);
   auto v=analyse(*reader);
   EXPECT_EQ((int)v["root"],60);
   EXPECT_NEAR((double)v["peakDb"],-6.0206,0.001);
   AudioBuffer<float> data(1,4);
   ASSERT_TRUE(reader->read(&data,0,4,0,true,false));
   float reference[]={0,0.5f,-0.5f,0};
   EXPECT_EQ(memcmp(data.getReadPointer(0),reference,sizeof reference),0);
 }
}
TEST(Index,Incremental){
 auto tmp=File::createTempFile("ccd");
 ASSERT_TRUE(tmp.createDirectory().wasOk());
 auto machine=tmp.getChildFile(String(L"Samples/Тест Модель/Барабаны"));
 ASSERT_TRUE(machine.createDirectory().wasOk());
 auto raw=wav(16,false);
 auto sample=machine.getChildFile("BD.wav");
 ASSERT_TRUE(sample.replaceWithData(raw.getData(),raw.getSize()));
 fs::path root(tmp.getFullPathName().toWideCharPointer());
 auto run=[&]{return scan(root/"Samples",root/"db",[](int,int){});};
 EXPECT_EQ(run().read,1);EXPECT_EQ(run().read,0);
 MemoryBlock after; ASSERT_TRUE(sample.loadFileAsData(after)); EXPECT_TRUE(after==raw);
 auto other=wav(24,false);
 ASSERT_TRUE(sample.replaceWithData(other.getData(),other.getSize()));
 EXPECT_EQ(run().read,1);
 EXPECT_TRUE(sample.deleteFile());EXPECT_EQ(run().sounds,0);
 tmp.deleteRecursively();
}
