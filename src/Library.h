#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <filesystem>
#include <functional>
namespace ccd {
namespace fs=std::filesystem;
using namespace juce;
struct Machine { String make,model,family; };
Machine parse(String);
String classify(String);
var analyse(AudioFormatReader&);
struct Stats {int machines=0,sounds=0,read=0,errors=0; int64 bytes=0,ram=0;};
Stats scan(fs::path root,fs::path database,std::function<void(int,int)> progress);
}
