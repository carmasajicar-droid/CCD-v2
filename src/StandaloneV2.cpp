#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "Processor.h"
#include "ResourceCheck.h"
namespace {
class StandaloneV2 final : public juce::JUCEApplication,private juce::Timer {
    int elapsed=0;
    void finish(int code){stopTimer();setApplicationReturnValue(code);quit();}
    // Optional isolated diagnostic. Uses the real standalone device callback
    // and message loop, without opening the user's property file.
    void timerCallback() override {
        auto& p=*static_cast<ccd::Processor*>(window->getAudioProcessor());
        ++elapsed;
        if(!p.localCapture()){finish(71);return;}
        if(elapsed==5){
            if(!window->getDeviceManager().getCurrentAudioDevice()){finish(72);return;}
            p.armCapture(8);
        }
        if(elapsed==7||elapsed==34)p.hit(36,.4f);
        if(elapsed==9||elapsed==36)p.hit(36,0);
        if(elapsed==40)p.stopCapture();
        if(elapsed==46){
            auto* c=p.currentClip();
            if(!c||c->hits.size()!=2||c->hits[1].beat<4){finish(73);return;}
            auto h=c->hits[1];h.velocity=71;
            if(p.editClipHit(1,&h)<0){finish(74);return;}
            juce::MemoryBlock state;
            p.getStateInformation(state);p.setStateInformation(state.getData(),int(state.getSize()));
            if(!p.currentClip()||p.currentClip()->hits.size()!=2||p.currentClip()->hits[1].velocity!=71){finish(75);return;}
            p.clipPlay=true;p.updateClip();
        }
        if(elapsed==51){
            if(p.loopPosition.load()<0){finish(76);return;}
            p.clipPlay=false;p.updateClip();
        }
        if(elapsed==55)finish(p.loopPosition.load()<0?0:77);
    }
    juce::ApplicationProperties storage;
    std::unique_ptr<juce::StandaloneFilterWindow> window;
public:
    const juce::String getApplicationName() override {return "CCD v2";}
    const juce::String getApplicationVersion() override {return JucePlugin_VersionString;}
    void initialise(const juce::String& args) override {
        if(args.trim()=="--check-ccd-resources"){
            if(!ccd::resourceCheckRequested()){finish(78);return;}
            auto processor=std::make_unique<ccd::Processor>();
            std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
            auto report=ccd::paths::profileRoot().getChildFile("result.txt");
            finish(report.loadFileAsString().trimEnd().endsWith("PASS")?0:79);
            return;
        }
        bool probe=args.trim()=="--check-local-capture";
        juce::PropertiesFile::Options options;
        options.applicationName=getApplicationName();
        options.filenameSuffix=".settings";
        // Keep the standalone window and device settings in the same isolated
        // profile as the editor when launching a portable test instance.
        options.folderName=ccd::paths::profileRoot()==juce::File()
            ?juce::String("CCD_v2"):ccd::paths::roaming().getFullPathName();
        storage.setStorageParameters(options);
        window=std::make_unique<juce::StandaloneFilterWindow>(
            getApplicationName(),juce::Colour(0xff17191d),probe?nullptr:storage.getUserSettings(),false);
        if(probe){startTimer(100);return;}
        window->setVisible(true);
    }
    void systemRequestedQuit() override {
        if(juce::ModalComponentManager::getInstance()->cancelAllModalComponents()){
            juce::Timer::callAfterDelay(100,[]{
                if(auto* app=juce::JUCEApplicationBase::getInstance())app->systemRequestedQuit();
            });
            return;
        }
        if(window)window->pluginHolder->savePluginState();
        quit();
    }
    void shutdown() override {
        window.reset();
        storage.saveIfNeeded();
    }
};
}
JUCE_CREATE_APPLICATION_DEFINE(StandaloneV2)
