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
        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override { quit(); }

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
