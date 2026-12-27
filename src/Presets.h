#pragma once
#include "Model.h"
#include "PresetStore.h"
#include <deque>
#include <juce_audio_processors/juce_audio_processors.h>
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
 float amount() const noexcept {return amountValue;}
 void setAmount(float);
 void amountGesture(bool);
 bool renderAmount(Settings&) noexcept;
 void writeAmount(var&) const;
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
 void tick(bool hostEdit=false);
 void edited(const var& project);
 void sync();
 var state()const;
 void readState(const var&);
private:
 Processor& p;
 struct Point {var doc;Settings settings;};
 std::unique_ptr<Point> a,b,source,target;
 AudioParameterFloat* strength=nullptr;
 int amountMask=0;
 int pinnedDiscrete=0;
 Settings committed;
 float amountValue=1.f;
 double amountEdited=0;
 struct Range {Settings start,end;float committed=1;int mask=0;};
 std::array<Range,3> ranges;
 std::atomic<int> middle{2};
 int reader=0,writer=1;
 bool automated=false;
 void publishRange();
 void clearAmount();
 void changeAmount(float,bool);
 void readAmount(const var&,bool restoring=false);
 bool pinEdits();
 void pinDiscreteEdits(const var& project);
 var amountState() const;
 std::unique_ptr<Point> endpoint() const;
 bool switchEndpoint(bool);
 void interpolate(float);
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
 var full(bool includeRange=true)const;
 void apply(const var&,String type,int mask,bool defer=false);
 void remember();
 void report(String);
};
}
