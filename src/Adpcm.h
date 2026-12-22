#pragma once
#include "Library.h"
namespace ccd {
// Decode Microsoft ADPCM blocks to a temporary PCM stream. Honour the fact chunk
// so a partially filled final block does not extend the sound.
inline std::unique_ptr<AudioFormatReader> adpcm(const File& file){
 MemoryBlock raw;
 if(file.getSize()>64*1024*1024||!file.loadFileAsData(raw)||raw.getSize()<70)return {};
 auto p=static_cast<const uint8*>(raw.getData());
 auto u16=[](const uint8* b){return int(ByteOrder::littleEndianShort(b));};
 auto s16=[&](const uint8* b){return (int16)u16(b);};
 if(memcmp(p,"RIFF",4)||memcmp(p+8,"WAVEfmt ",8)||u16(p+20)!=2)return {};
 int nc=u16(p+22),align=u16(p+32),coeffs=u16(p+40);
 if(nc<1||nc>2||align<7*nc||coeffs!=7||ByteOrder::littleEndianInt(p+16)<50)return {};
 uint32 frames=0;
 MemoryOutputStream pcm;
 for(size_t off=12;off+8<=raw.getSize();){
   auto length=ByteOrder::littleEndianInt(p+off+4);
   auto chunk=p+off;
   off+=8;
   if(length>raw.getSize()-off)return {};
   if(!memcmp(chunk,"fact",4)&&length>=4)frames=ByteOrder::littleEndianInt(p+off);
   if(!memcmp(chunk,"data",4)){
     for(size_t k=0;k+7*nc<=length;k+=align){
       auto block=p+off+k;
       auto end=block+std::min<size_t>(align,length-k);
       int a[2],b[2],delta[2],last[2],prev[2];
       for(int c=0;c<nc;++c){
         if(block[c]>=coeffs)return {};
         auto pair=p+42+4*block[c];
         a[c]=s16(pair);b[c]=s16(pair+2);
         delta[c]=std::max(16,u16(block+nc+2*c));
         last[c]=s16(block+3*nc+2*c);prev[c]=s16(block+5*nc+2*c);
         pcm.writeShort((int16)prev[c]);
       }
       for(int c=0;c<nc;++c)pcm.writeShort((int16)last[c]);
       auto emit=[&](int nibble,int c){
         constexpr int adapt[]={230,230,230,230,307,409,512,614,768,614,512,409,307,230,230,230,230};
         auto pred=(int64(a[c])*last[c]+int64(b[c])*prev[c])/256;
         auto value=pred+(nibble>7?nibble-16:nibble)*int64(delta[c]);
         prev[c]=last[c];last[c]=(int)jlimit<int64>(-32768,32767,value);
         pcm.writeShort((int16)last[c]);
         delta[c]=(int)jlimit<int64>(16,1<<24,int64(adapt[nibble])*delta[c]/256);
       };
       for(auto q=block+7*nc;q<end;++q){emit(*q>>4,0);emit(*q&15,nc-1);}
     }
     break;
   }
   off+=length+(length&1);
 }
 auto bytes=(int)pcm.getDataSize();
 if(frames)bytes=(int)std::min<int64>(bytes,int64(frames)*2*nc);
 if(!bytes)return {};
 int rate=(int)ByteOrder::littleEndianInt(p+24);
 if(rate<=0||rate>1000000)return {};
 MemoryOutputStream out;
 out.write("RIFF",4);out.writeInt(36+bytes);out.write("WAVEfmt ",8);out.writeInt(16);
 out.writeShort(1);out.writeShort((int16)nc);out.writeInt(rate);out.writeInt(rate*2*nc);
 out.writeShort((int16)(2*nc));out.writeShort(16);out.write("data",4);out.writeInt(bytes);
 out.write(pcm.getData(),bytes);
 WavAudioFormat format;
 return std::unique_ptr<AudioFormatReader>(format.createReaderFor(new MemoryInputStream(out.getMemoryBlock(),true),true));
}
}
