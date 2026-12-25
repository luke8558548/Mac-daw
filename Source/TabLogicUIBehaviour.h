#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Fallback wrapper for VST3/AU plugins that don't supply a custom editor.
 */
struct GenericPluginEditorWrapper : public te::Plugin::EditorComponent
{
    explicit GenericPluginEditorWrapper (juce::AudioPluginInstance& inst)
    {
        genericEditor = std::make_unique<juce::GenericAudioProcessorEditor> (inst);
        addAndMakeVisible (*genericEditor);
        setSize (juce::jmax (380, genericEditor->getWidth()),
                 juce::jmax (260, genericEditor->getHeight()));
    }

    bool allowWindowResizing() override { return true; }
    juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

    void resized() override
    {
        if (genericEditor != nullptr)
            genericEditor->setBounds (getLocalBounds());
    }

    std::unique_ptr<juce::GenericAudioProcessorEditor> genericEditor;
};

/**
 * Hosts native AU / VST3 editor components inside a Logic Pro–style floating DocumentWindow,
 * propagating dynamic VST3 editor resizes (FabFilter, iZotope, UADx, Arturia, etc.) cleanly.
 */
class TabLogicPluginWindow : public juce::DocumentWindow
{
public:
    explicit TabLogicPluginWindow (te::Plugin& plug)
        : DocumentWindow (plug.getName(),
                          juce::Colour (0xff151917),
                          juce::DocumentWindow::closeButton | juce::DocumentWindow::maximiseButton,
                          true),
          plugin (plug)
    {
        setUsingNativeTitleBar (true);
        setAlwaysOnTop (true);
        getConstrainer()->setMinimumOnscreenAmounts (0x10000, 60, 40, 60);
        setResizeLimits (240, 140, 4000, 4000);

        recreateEditor();

        const bool isMelodyne = plug.getName().containsIgnoreCase ("Melodyne");
        const int targetW = juce::jmax (isMelodyne ? 1040 : 340, getWidth());
        const int targetH = juce::jmax (isMelodyne ? 640  : 220, getHeight());
        const auto stored = plugin.windowState->lastWindowBounds;
        if (stored.has_value() && ! stored->isEmpty())
            setBoundsConstrained ({ stored->getX(), stored->getY(),
                                    juce::jmax (targetW, stored->getWidth()),
                                    juce::jmax (targetH, stored->getHeight()) });
        else
            centreWithSize (targetW, targetH);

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

        std::unique_ptr<TabLogicPluginWindow> w;
        {
            // Prevent re-entrant UI events while complex VST3/AU native Cocoa/Metal views initialise
            struct Blocker : public juce::Component { void inputAttemptWhenModal() override {} };
            Blocker blocker;
            blocker.enterModalState (false);
            w = std::make_unique<TabLogicPluginWindow> (plug);
        }

        if (w == nullptr || w->getEditor() == nullptr)
            return {};

        w->setVisible (true);
        w->toFront (true);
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
        auto ed = plugin.createEditor();
        if (ed == nullptr)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&plugin))
                if (auto* inst = ext->getAudioPluginInstance())
                    ed = std::make_unique<GenericPluginEditorWrapper> (*inst);
        }
        setEditor (std::move (ed));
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

    void childBoundsChanged (juce::Component* child) override
    {
        // ResizableWindow::childBoundsChanged safely resizes the window to fit editor without re-parenting NSView
        juce::DocumentWindow::childBoundsChanged (child);
        if (child == editor.get() && editor != nullptr && editor->getWidth() > 20 && editor->getHeight() > 20)
            setBoundsConstrained (getBounds());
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
 *  1) Floating native AU/VST3 plugin GUI windows (with generic fallback & dynamic resize)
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
