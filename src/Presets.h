#pragma once
#include "Model.h"
#include "PresetStore.h"
#include <deque>
namespace ccd {
class Processor;
class Presets {
public:
 explicit Presets(Processor&);
 PresetStore store;
 int scope=31,locks=0; // 1 Kit/mapping,2 Sound,4 FX,8 Mod,16 Pattern
 int morphMacro=-1; // -1 disabled, 0..7
 float mix=0,intensity=.3f;
 bool dirty=false,demo=false,hasA=false,hasB=false;
 String activeId,activeName="Original";
 std::array<String,8> macroNames;
 var pattern;
 int activeIndex() const;
 void load(int index);
 void save(String name,String type,String tags,String author,String description,String folder,int selectedPad=-1,bool overwrite=false);
 void init();
 void resetMachine();
 void undo();
 void redo();
 void revert();
 void randomize();
 void capture(bool sideB);
 void recall(bool sideB);
 void morph(float value);
 void toggleDemo();
 bool followHost=false;
 void patternChanged();
 Result exportMidi(File,int bars=4);
 void setFollow(bool);
 void renameMacro(int index,String name);
 void result(Result);
 void tick();
 void edited();
 void sync();
 var state()const;
 void readState(const var&);
private:
 Processor& p;
 struct Point {var doc;Settings settings;};
 std::unique_ptr<Point> a,b;
 std::deque<var> previous,next;
 var baseline,last;
 double editTime=0;
 bool blending=false;
 bool ignoreNext=false;
 void startBlend();
 void restorePoint(const var&);
 void stopBlend();
 bool internal=false;
 int lastTicket=-1;
 float lastMacro=-1;
 var full()const;
 void apply(const var&,String type,int mask);
 void remember();
 void report(String);
};
}
