#include <JuceHeader.h>
#include "MainComponent.h"
#include "SelfTest.h"

#include <cstdlib>

namespace
{
    int runOutOfProcessPluginScan (const juce::String& formatName,
                                   const juce::String& b64FileOrId,
                                   const juce::String& outputXmlPath)
    {
       #if JUCE_MAC
        juce::Process::setDockIconVisible (false);
       #endif

        juce::MemoryOutputStream decoded;
        if (! juce::Base64::convertFromBase64 (decoded, b64FileOrId))
            return 2;

        const juce::String fileOrId = decoded.toString();

        std::unique_ptr<juce::AudioPluginFormat> format;
       #if JUCE_PLUGINHOST_AU
        if (formatName == "AudioUnit")
            format = std::make_unique<juce::AudioUnitPluginFormat>();
       #endif
       #if JUCE_PLUGINHOST_VST3
        if (formatName == "VST3")
            format = std::make_unique<juce::VST3PluginFormat>();
       #endif

        if (format == nullptr)
            return 3;

        juce::OwnedArray<juce::PluginDescription> found;
        format->findAllTypesForFile (found, fileOrId);

        auto root = std::make_unique<juce::XmlElement> ("SCAN_RESULT");
        root->setAttribute ("format", formatName);
        root->setAttribute ("fileOrId", fileOrId);
        for (auto* desc : found)
        {
            if (auto xml = desc->createXml())
                root->addChildElement (xml.release());
        }

        juce::File outFile (outputXmlPath);
        outFile.getParentDirectory().createDirectory();
        auto tmpFile = outFile.getSiblingFile (outFile.getFileName() + ".tmp");
        if (! root->writeTo (tmpFile) || ! tmpFile.moveFileTo (outFile))
            return 4;

        return 0;
    }
}

class TabLogicDAWApplication : public juce::JUCEApplication
{
public:
    TabLogicDAWApplication() = default;

    const juce::String getApplicationName() override       { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override    { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise (const juce::String&) override
    {
        auto args = getCommandLineParameterArray();
        if (args.size() >= 1 && args[0] == "--self-test")
        {
            const int rc = TabLogicSelfTest::runAll();
            std::_Exit (rc);
        }

        if (args.size() >= 2 && args[0] == "--render-audit")
        {
            juce::File outDir (args[1]);
            outDir.createDirectory();
            auto mc = std::make_unique<MainComponent>();
            mc->setSize (1440, 900);
            mc->loadVisualAuditSession();
            mc->resized();
            auto savePng = [&] (const juce::String& name)
            {
                auto img = mc->createComponentSnapshot (mc->getLocalBounds(), true, 1.5f);
                juce::PNGImageFormat png;
                auto f = outDir.getChildFile (name);
                f.deleteFile();
                if (auto os = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
                    png.writeImageToStream (img, *os);
            };
            savePng ("01_studio_pianoroll.png");
            mc->setBottomPane (MainComponent::BottomPane::Mixer);
            mc->resized();
            savePng ("02_studio_mixer.png");
            mc->selectTrack (2); // Audio track so Audio Editor shows real audio waveform!
            mc->setBottomPane (MainComponent::BottomPane::AudioEditor);
            mc->resized();
            savePng ("03_studio_audio_editor.png");
            mc->setBottomPane (MainComponent::BottomPane::Mastering);
            mc->resized();
            savePng ("04_studio_mastering.png");
            mc->setBottomPane (MainComponent::BottomPane::AiStudio);
            mc->resized();
            savePng ("05_studio_aistudio.png");
            mc->setBottomPane (MainComponent::BottomPane::SmartControls);
            mc->resized();
            savePng ("10_studio_smart_controls.png");
            mc->setBottomPane (MainComponent::BottomPane::Play);
            mc->resized();
            savePng ("11_studio_midi_keys.png");
            mc->setBottomPane (MainComponent::BottomPane::None);
            mc->resized();
            savePng ("06_studio_tracks.png");
            mc->openWelcomeHub();
            mc->resized();
            savePng ("12_studio_welcome.png");
            mc.reset();
            std::_Exit (0);
        }

        if (args.size() >= 4 && args[0] == "--scan-plugin")
        {
            const int rc = runOutOfProcessPluginScan (args[1], args[2], args[3]);
            // Exit immediately after writing XML so buggy plugin static destructors cannot crash teardown.
            std::_Exit (rc);
        }

        mainWindow.reset (new MainWindow (getApplicationName()));
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
        {
            if (auto* mc = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
            {
                mc->requestCloseWithSavePrompt ([] { juce::JUCEApplicationBase::quit(); });
                return;
            }
        }
        quit();
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name,
                              juce::Colour (0xff121a16), // Dark forest base
                              DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* comp = new MainComponent();
            setContentOwned (comp, true);
            setResizable (true, true);
            setResizeLimits (960, 620, 4096, 2560);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            comp->showWelcomeHubIfEnabled();
        }

        void closeButtonPressed() override
        {
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (TabLogicDAWApplication)
