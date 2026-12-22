#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace {
class StandaloneV2 final : public juce::JUCEApplication {
    juce::ApplicationProperties storage;
    std::unique_ptr<juce::StandaloneFilterWindow> window;
public:
    const juce::String getApplicationName() override {return "CCD v2";}
    const juce::String getApplicationVersion() override {return JucePlugin_VersionString;}
    void initialise(const juce::String&) override {
        juce::PropertiesFile::Options options;
        options.applicationName=getApplicationName();
        options.filenameSuffix=".settings";
        options.folderName="CCD_v2";
        storage.setStorageParameters(options);
        window=std::make_unique<juce::StandaloneFilterWindow>(
            getApplicationName(),juce::Colour(0xff17191d),storage.getUserSettings(),false);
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
