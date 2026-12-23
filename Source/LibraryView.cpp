#include "LibraryView.h"
#include "TabLogicLookAndFeel.h"

LibraryView::LibraryView (const juce::File& syncRoot)
    : rootDir (syncRoot)
{
    headerLabel.setText ("LIBRARY  //  " + rootDir.getFullPathName(), juce::dontSendNotification);
    headerLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
    headerLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (headerLabel);

    refreshBtn.onClick = [this] { refresh(); };
    addAndMakeVisible (refreshBtn);

    revealBtn.onClick = [this] { rootDir.revealToUser(); };
    addAndMakeVisible (revealBtn);

    listBox.setRowHeight (44);
    addAndMakeVisible (listBox);
    refresh();
}

LibraryView::~LibraryView() = default;

void LibraryView::refresh()
{
    rows.clear();
    if (rootDir.isDirectory())
    {
        for (const auto& entry : rootDir.findChildFiles (juce::File::findDirectories, false, "*.lukedaw"))
        {
            PackageRow r;
            r.dir = entry;
            r.name = entry.getFileNameWithoutExtension();
            auto pj = entry.getChildFile ("project.json");
            if (pj.existsAsFile())
            {
                auto parsed = juce::JSON::parse (pj);
                const auto bpm = parsed.getProperty ("tempo", 0.0).toString();
                const auto key = parsed.getProperty ("key", "").toString();
                const auto rev = parsed.getProperty ("revision", "").toString();
                r.meta = bpm + " BPM  |  " + key + "  |  " + rev;
            }
            else
            {
                r.meta = "missing project.json";
            }
            rows.add (r);
        }
    }
    listBox.updateContent();
    listBox.repaint();
}

int LibraryView::getNumRows()
{
    return rows.size();
}

void LibraryView::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= rows.size()) return;
    if (selected)
    {
        g.fillAll (TabLogicTheme::kMenuActive);
        g.setColour (TabLogicTheme::kAmberTape);
        g.fillRect (0, 0, 3, h);
    }

    const auto& r = rows.getReference (row);
    g.setColour (TabLogicTheme::kCreamText);
    g.setFont (TabLogicTheme::uiFont (14.0f, true));
    g.drawText (r.name, 14, 4, w - 24, 20, juce::Justification::centredLeft, true);

    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::lcdFont (11.0f));
    g.drawText (r.meta, 14, 24, w - 24, 16, juce::Justification::centredLeft, true);
}

void LibraryView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
}

void LibraryView::resized()
{
    auto a = getLocalBounds().reduced (16);
    auto top = a.removeFromTop (32);
    revealBtn.setBounds (top.removeFromRight (126));
    top.removeFromRight (8);
    refreshBtn.setBounds (top.removeFromRight (86));
    headerLabel.setBounds (top);
    a.removeFromTop (12);
    listBox.setBounds (a);
}
