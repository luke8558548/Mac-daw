#include "TimelineView.h"
#include "TabLogicLookAndFeel.h"

TimelineView::TimelineView (te::Edit& editToUse)
    : edit (editToUse)
{
    startTimerHz (30);
}

TimelineView::~TimelineView()
{
    stopTimer();
}

void TimelineView::timerCallback()
{
    repaint();
}

float TimelineView::timeToX (double seconds, float areaX, float areaW) const
{
    return areaX + static_cast<float> (seconds / juce::jmax (1.0, viewLengthSec)) * areaW;
}

void TimelineView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kForestBg);
    g.fillRoundedRectangle (bounds, 8.0f);

    const float rulerH = 28.0f;
    const float trackH = 74.0f;
    const float gridX = headerWidth;
    const float gridW = juce::jmax (10.0f, bounds.getWidth() - headerWidth - 8.0f);

    auto tracks = te::getAudioTracks (edit);
    const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    const double secPerBeat = 60.0 / juce::jmax (20.0, bpm);
    const int totalBeats = static_cast<int> (std::ceil (viewLengthSec / secPerBeat));

    // Ruler background
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), rulerH);

    // Crisp white grid lines + bar numbers
    for (int b = 0; b <= totalBeats; ++b)
    {
        const double sec = b * secPerBeat;
        const float x = timeToX (sec, gridX, gridW);
        const bool isBar = (b % 4 == 0);

        g.setColour (isBar ? TabLogicTheme::kWhiteGridMajor : TabLogicTheme::kWhiteGrid);
        g.drawVerticalLine (static_cast<int> (x), isBar ? 0.0f : rulerH, bounds.getHeight());

        if (isBar)
        {
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (juce::FontOptions (11.5f, juce::Font::plain));
            g.drawText (juce::String (b / 4 + 1), static_cast<int> (x) + 4, 4, 28, 20,
                        juce::Justification::centredLeft);
        }
    }

    // Track rows & saturated regions
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* track = tracks[i];
        const float y = rulerH + static_cast<float> (i) * trackH;
        const auto tCol = TabLogicTheme::trackColour (i);

        // Track header
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRect (0.0f, y, headerWidth - 1.0f, trackH - 1.0f);
        g.setColour (tCol);
        g.fillRect (0.0f, y, 4.0f, trackH - 1.0f);

        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (track->getName(), 12, static_cast<int> (y) + 12,
                    static_cast<int> (headerWidth) - 20, 20, juce::Justification::centredLeft, true);

        // Visible instrument name beneath track title
        juce::String instLabel = "Audio Track";
        for (auto* p : track->pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                instLabel = ext->getName();
                break;
            }
        }
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (juce::FontOptions (11.0f, juce::Font::plain));
        g.drawText (instLabel, 12, static_cast<int> (y) + 34,
                    static_cast<int> (headerWidth) - 20, 18, juce::Justification::centredLeft, true);

        // Horizontal separator
        g.setColour (TabLogicTheme::kWhiteGrid);
        g.drawHorizontalLine (static_cast<int> (y + trackH - 1.0f), 0.0f, bounds.getWidth());

        // Regions (clips)
        for (auto* clip : track->getClips())
        {
            const float rx = timeToX (clip->getPosition().getStart().inSeconds(), gridX, gridW);
            const float rx2 = timeToX (clip->getPosition().getEnd().inSeconds(), gridX, gridW);
            juce::Rectangle<float> r (rx, y + 8.0f, juce::jmax (12.0f, rx2 - rx), trackH - 17.0f);

            g.setColour (tCol.withAlpha (0.88f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.45f));
            g.drawRoundedRectangle (r, 5.0f, 1.0f);

            g.setColour (TabLogicTheme::kForestBg.darker (0.4f));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (clip->getName(), r.toNearestInt().reduced (6, 2),
                        juce::Justification::topLeft, true);
        }
    }

    // Amber tape thread playhead
    const double playSec = edit.getTransport().getPosition().inSeconds();
    const float px = timeToX (playSec, gridX, gridW);
    if (px >= gridX && px <= bounds.getWidth())
    {
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawVerticalLine (static_cast<int> (px), 0.0f, bounds.getHeight());
        juce::Path cap;
        cap.addTriangle (px - 6.0f, 0.0f, px + 6.0f, 0.0f, px, 10.0f);
        g.fillPath (cap);
    }

    g.setColour (TabLogicTheme::kPanelBorder);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    if (e.position.x > headerWidth)
    {
        const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - headerWidth - 8.0f);
        const double ratio = juce::jlimit (0.0, 1.0, static_cast<double> ((e.position.x - headerWidth) / gridW));
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (ratio * viewLengthSec));
        repaint();
    }
}
