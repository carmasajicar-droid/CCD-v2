#pragma once
#include "Model.h"
#include "WetAutomation.h"
#include "Roles.h"
#include "ClipPlayer.h"
#include "Presets.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
namespace ccd {
class Processor final:public AudioProcessor, private AsyncUpdater {
public:
 std::vector<MidiClip> clips;
 int clipIndex=-1;
 MidiClip* currentClip(){return isPositiveAndBelow(clipIndex,(int)clips.size())?&clips[clipIndex]:nullptr;}
 ClipOptions clipOptions;
 bool clipPlay=false,clipFollow=true,clipActive=false;
 bool previewing=false,scanningClips=false;
 File clipFolder;
 std::vector<File> clipFiles;
 int clipRevision=0;
 void importMidi(File);
 void selectClip(int);
 void removeClip(int);
 void previewMidi(File);
 void stopPreviewMidi();
 void setClipFolder(File);
 void armCapture(int);
 bool localCapture() const {return wrapperType==wrapperType_Standalone;}
 void stopCapture();
 void cancelCapture();
 bool recording()const;
 Result exportClip(File,int);
 void updateClip();
 int editClipHit(int index,const ClipHit* value);
 int replayClipHit(bool redo);
 WetAutomation wetAutomation;
 std::atomic<double> loopPosition{-1.};
 std::atomic<double> transportTempo{108.};
 Processor();
 Presets& presets(){return *bankManager;}
 ~Processor() override;
 // Message thread model. revision changes on load, edits from host or library changes.
 std::vector<Device> devices;
 std::vector<Sound> sounds;
 std::array<Sound,128> pads;
 Settings settings;
 bool autoKit=true;
 bool usingAutoKit() const{return autoKit&&roles.enabled&&!keyboard;}
 void useAutoKit(bool);
 std::vector<int> variantsFor(int role) const;
 int currentVariant(int role) const;
 void selectVariant(int role,int index);
 void pinVariant(int role);
 void setVariation(int role,int mode,int count);
 std::array<int,128> variationMode{},variationCount{};
 RoleConfig roles;
 RoleTable roleTable;
 void changeRoles(bool saveMachine=false);
 void hitRole(int role,float velocity);
 std::vector<int> recent;
 int browsing=-1,loaded=-1,bank=0,banks=1,variantMode=0,keyboardSound=0,budgetMB=2048;
 bool keyboard=false,stream=true;
 String status;
 int revision=0;
 std::atomic<juce::int64> cacheUsedBytes{0};
 std::atomic<int> loadedSamples{0};
 std::atomic<float> progress{0};
 std::atomic<int> currentStep{-1};
 std::array<std::atomic<float>,128> activity{};
 std::array<std::atomic<float>,2> levels{};
 void browse(int device); // leaves kit intact
 void loadDevice(int device,int bank=0);
 void setBank(int);
 void setVariants(int mode);
 void setKeyboard(bool enabled,int soundIndex=0); // loads from browsed machine
 void audition(int soundIndex);
 std::atomic<float> previewLevel{.65f};
 void hit(int note,float velocity=1); // zero = off
 void assign(int note,int soundIndex);
 int assignWav(int target,const String& path,bool role);
 void swapPads(int a,int b);
 void clearPad(int note);
 void commit(); // settings edited in-place
 void updateDevice(int device); // after metadata changes in devices
 void updateSound(int index); // after changing sounds[index]
 void memory(int mb,bool streaming);
 void compare(); // A/B
 void chooseLibrary(File root);
 void rescan();
 File rootFolder() const;
 const String getName() const override{return "CCD v2";}
 void prepareToPlay(double,int) override;
 void releaseResources() override;
 void processBlock(AudioBuffer<float>&,MidiBuffer&) override;
 bool isBusesLayoutSupported(const BusesLayout&) const override;
 bool acceptsMidi() const override{return true;}
 bool producesMidi() const override{return false;}
 bool isMidiEffect() const override{return false;}
 double getTailLengthSeconds() const override{return 12;}
 AudioProcessorEditor* createEditor() override;
 bool hasEditor() const override{return true;}
 int getNumPrograms() override{return 1;}
 int getCurrentProgram() override{return 0;}
 void setCurrentProgram(int) override{}
 const String getProgramName(int) override{return {};}
 void changeProgramName(int,const String&) override{}
 void getStateInformation(MemoryBlock&) override;
 void setStateInformation(const void*,int) override;
private:
 friend class Presets;
 struct ClipRecord {String relative,encoded;ClipOptions options;int map=0;};
 std::vector<ClipRecord> clipRecords;
 void appendClip(MidiClip,const MemoryBlock&,String,bool);
 void pollClips();
 void syncClip();
 bool clipEditFits(int count);
 void commitClipEdit();
 var clipState()const;
 void restoreClips(const var&);
 std::unique_ptr<Presets> bankManager;
 var profile()const;
 void resetLocalProfile();
 void setDemo(bool);
 Result exportPattern(File,int);
 void sendMorph(const Settings*,const Settings*,float);
 void reserveAmount(const RackParams*,const RackParams*);
 struct Impl;
 std::unique_ptr<Impl> impl;
 void handleAsyncUpdate() override;
 void restore(var,bool useState=true);
 var snapshot() const;
 void publish();
 void openCatalog();
 void applyBank(int);
 void rebuildAuto();
 void refresh();
};
AudioProcessorEditor* makeEditor(Processor&);
}
