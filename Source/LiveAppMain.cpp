#include <JuceHeader.h>
#include "LivePerformanceComponent.h"

class TabLogicLiveApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return "Prosody Stage"; }
    const juce::String getApplicationVersion() override    { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override             { return false; }

    void initialise (const juce::String&) override
    {
        auto args = getCommandLineParameterArray();
        if (args.size() >= 2 && args[0] == "--render-audit")
        {
            juce::File outDir (args[1]);
            outDir.createDirectory();
            auto saveComp = [&] (juce::Component& c, const juce::String& name)
            {
                auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.5f);
                juce::PNGImageFormat png;
                auto f = outDir.getChildFile (name);
                f.deleteFile();
                if (auto os = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
                    png.writeImageToStream (img, *os);
            };
            auto stage = std::make_unique<LivePerformanceComponent>();
            stage->setSize (1440, 880);
            stage->resized();
            saveComp (*stage, "07_stage_main.png");
            stage->setActiveLayerCount (6);
            stage->resized();
            saveComp (*stage, "17_stage_6layers.png");
            stage->setActiveLayerCount (4);
            stage->setPerformModeForAudit (true);
            stage->resized();
            saveComp (*stage, "13_stage_perform.png");
            stage->setPerformModeForAudit (false);
            stage->setMixEqDrawerForAudit (true);
            stage->resized();
            saveComp (*stage, "14_stage_mix_eq.png");
            stage->setMixEqDrawerForAudit (false);
            stage->openWelcomeHub();
            stage->resized();
            saveComp (*stage, "15_stage_welcome.png");
            stage.reset();

            LiveHardwareControllerMapView rigNektar (LiveHardwareControllerMapView::ControllerTab::NektarKeys);
            rigNektar.setSize (1040, 620);
            rigNektar.resized();
            rigNektar.notifyLiveCc (21, 0.72f);
            saveComp (rigNektar, "08_stage_rig_nektar.png");

            LiveHardwareControllerMapView rigXl3 (LiveHardwareControllerMapView::ControllerTab::LaunchControlXL3);
            rigXl3.setSize (1040, 620);
            rigXl3.resized();
            rigXl3.notifyLiveCc (13, 0.65f);
            saveComp (rigXl3, "09_stage_rig_xl3.png");

            LiveHardwareControllerMapView rigJuno (LiveHardwareControllerMapView::ControllerTab::RolandJunoDS88);
            rigJuno.setSize (1040, 620);
            rigJuno.resized();
            rigJuno.notifyLiveCc (74, 0.68f);
            saveComp (rigJuno, "16_stage_rig_juno.png");

            std::_Exit (0);
        }

        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
        {
            if (auto* lc = dynamic_cast<LivePerformanceComponent*> (mainWindow->getContentComponent()))
            {
                lc->requestCloseWithSavePrompt ([] { juce::JUCEApplicationBase::quit(); });
                return;
            }
        }
        quit();
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, TabLogicTheme::kForestBg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* comp = new LivePerformanceComponent();
            setContentOwned (comp, true);
            setResizable (true, true);
            setResizeLimits (1040, 680, 3840, 2160);
            centreWithSize (1280, 800);
            setVisible (true);
            comp->showWelcomeHubIfEnabled();
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (TabLogicLiveApplication)
