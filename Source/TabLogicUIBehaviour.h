#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Hosts native AU / VST3 editor components inside a Tracktion-managed DocumentWindow.
 */
class TabLogicPluginWindow : public juce::DocumentWindow
{
public:
    explicit TabLogicPluginWindow (te::Plugin& plug)
        : DocumentWindow (plug.getName(),
                          juce::Colour (0xff151917),
                          juce::DocumentWindow::closeButton,
                          true),
          plugin (plug)
    {
        setUsingNativeTitleBar (true);
        getConstrainer()->setMinimumOnscreenAmounts (0x10000, 50, 30, 50);
        setResizeLimits (120, 80, 4000, 4000);

        recreateEditor();

        setBoundsConstrained (getLocalBounds() + plugin.windowState->choosePositionForPluginWindow());
        updateStoredBounds = true;
    }

    ~TabLogicPluginWindow() override
    {
        updateStoredBounds = false;
        plugin.edit.flushPluginStateIfNeeded (plugin);
        setEditor (nullptr);
    }

    static std::unique_ptr<juce::Component> create (te::Plugin& plug)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&plug))
            if (ext->getAudioPluginInstance() == nullptr)
                return {};

        auto w = std::make_unique<TabLogicPluginWindow> (plug);
        if (w->getEditor() == nullptr)
            return {};

        w->setVisible (true);
        w->toFront (false);
        w->setBoundsConstrained (w->getBounds());
        return w;
    }

    te::Plugin::EditorComponent* getEditor() const noexcept { return editor.get(); }

    void setEditor (std::unique_ptr<te::Plugin::EditorComponent> newEditor)
    {
        JUCE_AUTORELEASEPOOL
        {
            setConstrainer (nullptr);
            editor.reset();

            if (newEditor != nullptr)
            {
                editor = std::move (newEditor);
                setContentNonOwned (editor.get(), true);
            }

            setResizable (editor == nullptr || editor->allowWindowResizing(), false);

            if (editor != nullptr && editor->allowWindowResizing())
                setConstrainer (editor->getBoundsConstrainer());
        }
    }

    void recreateEditor()
    {
        setEditor (nullptr);
        setEditor (plugin.createEditor());
    }

    void recreateEditorAsync()
    {
        setEditor (nullptr);
        juce::Timer::callAfterDelay (50, [sp = juce::Component::SafePointer<TabLogicPluginWindow> (this)]
        {
            if (sp != nullptr)
                sp->recreateEditor();
        });
    }

private:
    void moved() override
    {
        if (updateStoredBounds)
        {
            plugin.windowState->lastWindowBounds = getBounds();
            plugin.edit.pluginChanged (plugin);
        }
    }

    void userTriedToCloseWindow() override { plugin.windowState->closeWindowExplicitly(); }
    void closeButtonPressed() override     { userTriedToCloseWindow(); }

    std::unique_ptr<te::Plugin::EditorComponent> editor;
    te::Plugin& plugin;
    bool updateStoredBounds = false;
};

/**
 * Custom Tracktion UIBehaviour enabling:
 *  1) Native AU/VST3 plugin GUI windows (createPluginWindow / recreatePluginWindowContentAsync)
 *  2) Actual execution of offline render / freeze tasks (runTaskWithProgressBar)
 */
class TabLogicUIBehaviour : public te::UIBehaviour
{
public:
    TabLogicUIBehaviour() = default;

    std::unique_ptr<juce::Component> createPluginWindow (te::PluginWindowState& pws) override
    {
        if (auto* ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
            return TabLogicPluginWindow::create (ws->plugin);

        return {};
    }

    void recreatePluginWindowContentAsync (te::Plugin& p) override
    {
        if (auto* w = dynamic_cast<TabLogicPluginWindow*> (p.windowState->pluginWindow.get()))
        {
            w->recreateEditorAsync();
            return;
        }
        te::UIBehaviour::recreatePluginWindowContentAsync (p);
    }

    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& task) override
    {
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
        {}
    }
};
