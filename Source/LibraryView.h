#pragma once

#include <JuceHeader.h>

class LibraryView : public juce::Component,
                    private juce::ListBoxModel
{
public:
    explicit LibraryView (const juce::File& syncRoot);
    ~LibraryView() override;

    void refresh();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct PackageRow
    {
        juce::File dir;
        juce::String name;
        juce::String meta;
    };

    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;

    juce::File rootDir;
    juce::Array<PackageRow> rows;
    juce::ListBox listBox { "Packages", this };
    juce::TextButton refreshBtn { "Refresh" };
    juce::TextButton revealBtn  { "Show in Finder" };
    juce::Label headerLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryView)
};
