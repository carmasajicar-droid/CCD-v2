#include "Library.h"
#include "V2Paths.h"
#include <iostream>
#include <future>
#include <windows.h>
int wmain(int argc,wchar_t** argv){
 SetConsoleOutputCP(CP_UTF8);
 if(argc!=3){std::cout<<"CCDScan.exe <Samples> <Database>\n";return 1;}
 try{
   const auto directory=std::filesystem::weakly_canonical(argv[2]);
   const auto cache=std::filesystem::weakly_canonical(ccd::paths::local().getFullPathName().toWideCharPointer());
   const auto rel=directory.lexically_relative(cache);
   if(rel.empty()||*rel.begin()==".."||rel==".")throw std::runtime_error("Choose a database inside LOCALAPPDATA/CCD_v2");
   auto start=juce::Time::getMillisecondCounterHiRes();
   auto job=std::async(std::launch::async,ccd::scan,argv[1],argv[2],[](int i,int n){
     if(i%10==0||i==n)std::cout<<"\r["<<std::string(30*i/n,'#')<<std::string(30-30*i/n,' ')<<"] "<<i<<"/"<<n<<std::flush;
   });
   auto s=job.get();
   std::cout<<"\nМашин "<<s.machines<<", звуков "<<s.sounds<<", прочитано заново "<<s.read<<", ошибок "<<s.errors
    <<", байт "<<s.bytes<<", float32 "<<s.ram<<", секунд "<<(juce::Time::getMillisecondCounterHiRes()-start)/1000<<"\n";
   return s.errors?2:0;
 }catch(std::exception& e){std::cerr<<e.what();return 1;}
}
