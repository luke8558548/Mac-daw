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
            mc->enableVisualAuditLoopAndIo();
            mc->setBottomPane (MainComponent::BottomPane::Mixer);
            mc->resized();
            savePng ("18_studio_loop_io_mixer.png");
            mc->setBottomPane (MainComponent::BottomPane::PianoRoll);
            mc->resized();
            savePng ("19_studio_loop_pianoroll.png");
            mc->openWelcomeHub();
            mc->resized();
            savePng ("12_studio_welcome.png");
            mc.reset();

            // Visual audit of upgraded Musical & Guitar/Amp Plugin Picker Popovers!
            {
                auto auditRoot = outDir.getChildFile ("_picker_audit_tmp");
                auditRoot.createDirectory();
                te::Engine pEng { "PickerAudit" };
                auto addMock = [&] (const char* name, const char* maker, const char* fmt, bool isInst)
                {
                    juce::PluginDescription d;
                    d.name = name;
                    d.manufacturerName = maker;
                    d.pluginFormatName = fmt;
                    d.isInstrument = isInst;
                    d.fileOrIdentifier = juce::String (fmt) + "::" + name;
                    d.uniqueId = d.fileOrIdentifier.hashCode();
                    pEng.getPluginManager().knownPluginList.addType (d);
                };
                // Representative set mirroring Luke's studio library (with AU+VST3 pairs to test Best dedup!)
                addMock ("Keyscape", "Spectrasonics", "VST3", true);
                addMock ("Keyscape", "Spectrasonics", "AudioUnit", true);
                addMock ("UADx Electra 88 Vintage Keys", "Universal Audio", "VST3", true);
                addMock ("Analog Lab V", "Arturia", "VST3", true);
                addMock ("Addictive Drums 2", "XLN Audio", "VST3", true);
                addMock ("Addictive Drums 2", "XLN Audio", "AudioUnit", true);
                addMock ("Addictive Keys", "XLN Audio", "VST3", true);
                addMock ("Ample Guitar T", "Ample Sound", "VST3", true);
                addMock ("Trilian", "Spectrasonics", "VST3", true);
                addMock ("Acid V", "Arturia", "VST3", true);
                addMock ("Omnisphere", "Spectrasonics", "VST3", true);
                addMock ("LABS", "Spitfire Audio", "VST3", true);
                addMock ("SWAM Cello", "Audio Modeling", "VST3", true);
                addMock ("UADx Anthem Analog Synthesizer", "Universal Audio", "VST3", true);

                addMock ("Morgan Amps Suite", "Neural DSP", "VST3", false);
                addMock ("Morgan Amps Suite", "Neural DSP", "AudioUnit", false);
                addMock ("Tone King Imperial MKII", "Neural DSP", "VST3", false);
                addMock ("Archetype Plini X", "Neural DSP", "VST3", false);
                addMock ("Mesa Boogie Mark IIC+ Suite", "Neural DSP", "VST3", false);
                addMock ("Archetype Cory Wong X", "Neural DSP", "VST3", false);
                addMock ("Archetype John Mayer X", "Neural DSP", "VST3", false);
                addMock ("UADx Dream '65 Reverb Amp", "Universal Audio", "VST3", false);
                addMock ("UADx Ruby '63 Top Boost", "Universal Audio", "VST3", false);
                addMock ("UADx Paradise Guitar Studio", "Universal Audio", "VST3", false);
                addMock ("Darkglass Ultra", "Neural DSP", "VST3", false);
                addMock ("Melodyne", "Celemony", "VST3", false);
                addMock ("UADx Topline Vocal Suite", "Universal Audio", "VST3", false);
                addMock ("FabFilter Pro-Q 4", "FabFilter", "VST3", false);
                addMock ("UADx 1176 FET Compressor", "Universal Audio", "VST3", false);
                addMock ("UADx LA-2A Tube Compressor", "Universal Audio", "VST3", false);
                addMock ("ValhallaVintageVerb", "Valhalla DSP", "VST3", false);
                addMock ("H-Delay Stereo", "Waves", "VST3", false);
                addMock ("Ozone 12", "iZotope", "VST3", false);

                auto pEdit = te::createEmptyEdit (pEng, auditRoot.getChildFile ("p.tracktionedit"));
                pEdit->ensureNumberOfAudioTracks (1);
                auto* tr = te::getAudioTracks (*pEdit)[0];
                auto saveComp = [&] (juce::Component& c, const juce::String& name)
                {
                    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
                    juce::PNGImageFormat png;
                    auto f = outDir.getChildFile (name);
                    f.deleteFile();
                    if (auto os = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
                        png.writeImageToStream (img, *os);
                };

                TabLogicPluginSlots::PluginPickerPopover instPop (*pEdit, tr, TabLogicPluginSlots::SlotKind::Instrument, nullptr, nullptr, nullptr);
                instPop.resized();
                saveComp (instPop, "13_picker_instruments.png");

                TabLogicPluginSlots::PluginPickerPopover fxPop (*pEdit, tr, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, nullptr, nullptr);
                fxPop.selectCategoryForTest ("Guitar");
                saveComp (fxPop, "14_picker_guitar_amps.png");

                pEdit.reset();
                auditRoot.deleteRecursively();
            }

            std::_Exit (0);
        }

        if (args.size() >= 4 && args[0] == "--scan-plugin")
        {
            const int rc = runOutOfProcessPluginScan (args[1], args[2], args[3]);
            // Exit immediately after writing XML so buggy plugin static destructors cannot crash teardown.
            std::_Exit (rc);
        }

        mainWindow.reset (new MainWindow (getApplicationName()));

        // Jarvis / macOS Shortcuts / CLI hands-free Logic Pro migration trigger:
        //   "Prosody Studio" --migrate-logic "Idea 3"
        if (args.size() >= 2 && args[0] == "--migrate-logic")
        {
            const juce::String songArg = args[1];
            if (auto* mc = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
            {
                juce::Component::SafePointer<MainComponent> safeMc (mc);
                juce::Timer::callAfterDelay (900, [safeMc, songArg]
                {
                    if (safeMc != nullptr)
                        safeMc->triggerJarvisLogicMigration (songArg, true);
                });
            }
        }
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
