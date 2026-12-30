#include "EqWindow.h"
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

namespace
{
    const juce::Identifier kRevampEqTreeType ("REVAMP_EQ");
    const juce::Identifier kBandTreeType     ("BAND");
}

RevampEqState RevampEqState::makeDefault()
{
    RevampEqState s;
    s.enabled = false;
    // Matches canonical lukedaw/1 Revamp EQ defaults
    s.bands[0] = { false,    40.0, 0.0, 0.707, 1, true,  true  }; // highPass
    s.bands[1] = { false,    80.0, 0.0, 1.0,   1, false, false }; // lowShelf
    s.bands[2] = { false,   120.0, 0.0, 1.0,   1, false, true  }; // lowBell
    s.bands[3] = { false,   640.0, 0.0, 1.0,   1, false, true  }; // midBell
    s.bands[4] = { false,  3600.0, 0.0, 1.0,   1, false, true  }; // highBell
    s.bands[5] = { false, 10000.0, 0.0, 1.0,   1, false, false }; // highShelf
    s.bands[6] = { false, 15000.0, 0.0, 0.707, 1, true,  true  }; // lowPass
    return s;
}

const char* RevampEqState::bandJsonKey (int index)
{
    static constexpr const char* kKeys[7] = {
        "highPass", "lowShelf", "lowBell", "midBell", "highBell", "highShelf", "lowPass"
    };
    return kKeys[juce::jlimit (0, 6, index)];
}

const char* RevampEqState::bandLabel (int index)
{
    static constexpr const char* kLabels[7] = {
        "HP", "Lo Sh", "Lo Bl", "Mid", "Hi Bl", "Hi Sh", "LP"
    };
    return kLabels[juce::jlimit (0, 6, index)];
}

RevampEqState RevampEqState::loadFromTrack (te::AudioTrack& track)
{
    auto s = makeDefault();
    auto eqTree = track.state.getChildWithName (kRevampEqTreeType);
    if (! eqTree.isValid())
        return s;

    s.enabled = static_cast<bool> (eqTree.getProperty ("enabled", false));
    for (int i = 0; i < 7; ++i)
    {
        auto bTree = eqTree.getChildWithProperty ("key", bandJsonKey (i));
        if (! bTree.isValid())
            continue;

        auto& b = s.bands[static_cast<size_t> (i)];
        b.enabled     = static_cast<bool> (bTree.getProperty ("enabled", b.enabled));
        b.frequencyHz = static_cast<double> (bTree.getProperty ("frequencyHz", b.frequencyHz));
        b.gainDb      = static_cast<double> (bTree.getProperty ("gainDb", b.gainDb));
        b.q           = static_cast<double> (bTree.getProperty ("q", b.q));
        b.order       = static_cast<int> (bTree.getProperty ("order", b.order));
    }
    return s;
}

void RevampEqState::saveToTrack (te::AudioTrack& track, const RevampEqState& eqState)
{
    auto* um = &track.edit.getUndoManager();
    um->beginNewTransaction ("Edit 7-Band EQ");

    auto eqTree = track.state.getOrCreateChildWithName (kRevampEqTreeType, um);
    eqTree.setProperty ("enabled", eqState.enabled, um);

    for (int i = 0; i < 7; ++i)
    {
        const auto key = juce::String (bandJsonKey (i));
        auto bTree = eqTree.getChildWithProperty ("key", key);
        if (! bTree.isValid())
        {
            bTree = juce::ValueTree (kBandTreeType);
            bTree.setProperty ("key", key, nullptr);
            eqTree.addChild (bTree, -1, um);
        }

        const auto& b = eqState.bands[static_cast<size_t> (i)];
        bTree.setProperty ("enabled",     b.enabled, um);
        bTree.setProperty ("frequencyHz", b.frequencyHz, um);
        bTree.setProperty ("gainDb",      b.gainDb, um);
        bTree.setProperty ("q",           b.q, um);
        bTree.setProperty ("order",       b.order, um);
    }
}

juce::var RevampEqState::toJson() const
{
    auto* eq = new juce::DynamicObject();
    eq->setProperty ("enabled", enabled);

    for (int i = 0; i < 7; ++i)
    {
        const auto& b = bands[static_cast<size_t> (i)];
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("enabled", b.enabled);
        obj->setProperty ("frequencyHz", b.frequencyHz);
        if (b.isFilter)
        {
            obj->setProperty ("order", b.order);
            obj->setProperty ("q", b.q);
        }
        else
        {
            obj->setProperty ("gainDb", b.gainDb);
            if (b.hasQ)
                obj->setProperty ("q", b.q);
        }
        eq->setProperty (bandJsonKey (i), juce::var (obj));
    }

    return juce::var (eq);
}

RevampEqState RevampEqState::fromJson (const juce::var& v)
{
    auto s = makeDefault();
    if (! v.isObject())
        return s;

    s.enabled = static_cast<bool> (v.getProperty ("enabled", false));
    for (int i = 0; i < 7; ++i)
    {
        auto bv = v.getProperty (bandJsonKey (i), juce::var());
        if (! bv.isObject())
            continue;

        auto& b = s.bands[static_cast<size_t> (i)];
        b.enabled     = static_cast<bool> (bv.getProperty ("enabled", b.enabled));
        b.frequencyHz = static_cast<double> (bv.getProperty ("frequencyHz", b.frequencyHz));
        b.gainDb      = static_cast<double> (bv.getProperty ("gainDb", b.gainDb));
        b.q           = static_cast<double> (bv.getProperty ("q", b.q));
        b.order       = static_cast<int> (bv.getProperty ("order", b.order));
    }
    return s;
}

//==============================================================================
EqPanel::EqPanel (te::Edit& editToUse, int initialTrackIndex)
    : edit (editToUse),
      selectedTrackIdx (juce::jmax (0, initialTrackIndex))
{
    titleLabel.setText ("EQ  //  7-Band Revamp Curve", juce::dontSendNotification);
    titleLabel.setFont (TabLogicTheme::uiFont (14.0f, true));
    titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (titleLabel);

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    for (int i = 0; i < tracks.size(); ++i)
        trackSelector.addItem (juce::String (i + 1) + ": " + tracks[i]->getName(), i + 1);
    if (tracks.size() > 0)
    {
        selectedTrackIdx = juce::jlimit (0, tracks.size() - 1, selectedTrackIdx);
        trackSelector.setSelectedId (selectedTrackIdx + 1, juce::dontSendNotification);
    }
    trackSelector.onChange = [this]
    {
        selectedTrackIdx = juce::jmax (0, trackSelector.getSelectedId() - 1);
        loadSelectedTrackEq();
    };
    addAndMakeVisible (trackSelector);

    masterEnableBtn.onClick = [this]
    {
        persistCurrentEq();
        triggerCurveAnim (-1);
    };
    addAndMakeVisible (masterEnableBtn);

    const auto defaults = RevampEqState::makeDefault();
    for (int i = 0; i < 7; ++i)
    {
        const auto& def = defaults.bands[static_cast<size_t> (i)];
        auto* b = new BandControls();
        b->label = RevampEqState::bandLabel (i);
        b->isFilter = def.isFilter;

        b->enabled.setButtonText (b->label);
        b->enabled.onClick = [this, b, i]
        {
            if (b->enabled.getToggleState() && ! masterEnableBtn.getToggleState())
                masterEnableBtn.setToggleState (true, juce::dontSendNotification);
            persistCurrentEq();
            triggerCurveAnim (i);
        };
        addAndMakeVisible (b->enabled);

        b->freq.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        b->freq.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
        b->freq.setRange (20.0, 20000.0, 1.0);
        b->freq.setSkewFactorFromMidPoint (1000.0);
        b->freq.setTextValueSuffix (" Hz");
        b->freq.onValueChange = [this, i]
        {
            persistCurrentEq();
            triggerCurveAnim (i);
        };
        addAndMakeVisible (b->freq);

        b->gainOrQ.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        b->gainOrQ.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
        if (def.isFilter)
        {
            b->gainOrQ.setRange (0.1, 10.0, 0.01);
            b->gainOrQ.setTextValueSuffix (" Q");
        }
        else
        {
            b->gainOrQ.setRange (-24.0, 24.0, 0.1);
            b->gainOrQ.setTextValueSuffix (" dB");
        }
        b->gainOrQ.onValueChange = [this, i]
        {
            persistCurrentEq();
            triggerCurveAnim (i);
        };
        addAndMakeVisible (b->gainOrQ);

        bands.add (b);
    }

    loadSelectedTrackEq();
    setSize (780, 412);
}

te::AudioTrack* EqPanel::getSelectedTrack() const
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty())
        return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

void EqPanel::loadSelectedTrackEq()
{
    auto* track = getSelectedTrack();
    const auto state = track != nullptr ? RevampEqState::loadFromTrack (*track) : RevampEqState::makeDefault();

    isLoadingControls = true;
    masterEnableBtn.setToggleState (state.enabled, juce::dontSendNotification);
    for (int i = 0; i < 7 && i < bands.size(); ++i)
    {
        const auto& src = state.bands[static_cast<size_t> (i)];
        auto* dst = bands[i];
        dst->enabled.setToggleState (src.enabled, juce::dontSendNotification);
        dst->freq.setValue (src.frequencyHz, juce::dontSendNotification);
        dst->gainOrQ.setValue (src.isFilter ? src.q : src.gainDb, juce::dontSendNotification);
    }
    isLoadingControls = false;
    triggerCurveAnim (-1);
}

void EqPanel::triggerCurveAnim (int activeBand)
{
    if (activeBand >= 0)
    {
        lastTouchedBand = activeBand;
        lastTouchMs = juce::Time::getMillisecondCounterHiRes();
    }
    if (! isTimerRunning())
        startTimerHz (60);
    repaint();
}

void EqPanel::timerCallback()
{
    bool moving = false;
    const float tgtMaster = masterEnableBtn.getToggleState() ? 1.0f : 0.0f;
    if (std::abs (tgtMaster - animMasterMix) > 0.005f) { animMasterMix += (tgtMaster - animMasterMix) * 0.28f; moving = true; }
    else animMasterMix = tgtMaster;

    for (int i = 0; i < 7 && i < bands.size(); ++i)
    {
        const auto* b = bands[i];
        const double tf = b->freq.getValue();
        const double tg = b->isFilter ? 0.0 : b->gainOrQ.getValue();
        const float  tm = b->enabled.getToggleState() ? 1.0f : 0.0f;
        auto& af = animFreq[static_cast<size_t> (i)];
        auto& ag = animGain[static_cast<size_t> (i)];
        auto& am = animBandMix[static_cast<size_t> (i)];
        if (std::abs (tf - af) > 1.0)    { af += (tf - af) * 0.30;  moving = true; } else af = tf;
        if (std::abs (tg - ag) > 0.02)   { ag += (tg - ag) * 0.30;  moving = true; } else ag = tg;
        if (std::abs (tm - am) > 0.005f) { am += (tm - am) * 0.28f; moving = true; } else am = tm;
    }

    if ((juce::Time::getMillisecondCounterHiRes() - lastTouchMs) < 350.0)
        moving = true;

    repaint();
    if (! moving) stopTimer();
}

void EqPanel::persistCurrentEq()
{
    if (isLoadingControls)
        return;

    auto* track = getSelectedTrack();
    if (track == nullptr)
        return;

    auto state = RevampEqState::loadFromTrack (*track);
    state.enabled = masterEnableBtn.getToggleState();

    for (int i = 0; i < 7 && i < bands.size(); ++i)
    {
        auto& dst = state.bands[static_cast<size_t> (i)];
        const auto* src = bands[i];
        dst.enabled     = src->enabled.getToggleState();
        dst.frequencyHz = src->freq.getValue();
        if (dst.isFilter)
            dst.q = src->gainOrQ.getValue();
        else
            dst.gainDb = src->gainOrQ.getValue();
    }

    RevampEqState::saveToTrack (*track, state);
}

void EqPanel::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);

    auto graphArea = getLocalBounds().reduced (16).withTrimmedTop (38).removeFromTop (155).toFloat();
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRoundedRectangle (graphArea, 6.0f);

    // Subtle white grid + 0 dB center line
    g.setColour (TabLogicTheme::kGridSub);
    for (int i = 1; i < 6; ++i)
        g.drawVerticalLine (static_cast<int> (graphArea.getX() + graphArea.getWidth() * (static_cast<float> (i) / 6.0f)),
                            graphArea.getY(), graphArea.getBottom());
    g.setColour (TabLogicTheme::kGridBeat);
    g.drawHorizontalLine (static_cast<int> (graphArea.getCentreY()), graphArea.getX(), graphArea.getRight());

    // Smoothly morphed 60fps EQ curve + glowing fill gradient + animated band nodes!
    juce::Path curve, fill;
    const int steps = 140;
    const float zeroY = graphArea.getCentreY();
    for (int s = 0; s <= steps; ++s)
    {
        const float norm = static_cast<float> (s) / static_cast<float> (steps);
        const double freq = 20.0 * std::pow (1000.0, norm);
        double db = 0.0;

        if (animMasterMix > 0.005f)
        {
            for (int bi = 0; bi < bands.size() && bi < 7; ++bi)
            {
                const float bm = animBandMix[static_cast<size_t> (bi)];
                if (bm <= 0.005f) continue;
                const auto* b = bands[bi];
                const double bf = juce::jmax (20.0, animFreq[static_cast<size_t> (bi)]);
                if (b->isFilter)
                {
                    if (b->label == "HP" && freq < bf)
                        db -= 18.0 * std::log2 (bf / freq) * static_cast<double> (bm);
                    else if (b->label == "LP" && freq > bf)
                        db -= 18.0 * std::log2 (freq / bf) * static_cast<double> (bm);
                }
                else
                {
                    const double dist = std::log2 (freq / bf);
                    db += animGain[static_cast<size_t> (bi)] * static_cast<double> (bm) * std::exp (-dist * dist * 1.6);
                }
            }
            db *= static_cast<double> (animMasterMix);
        }
        db = juce::jlimit (-24.0, 24.0, db);
        const float x = graphArea.getX() + norm * graphArea.getWidth();
        const float y = zeroY - static_cast<float> (db / 24.0) * (graphArea.getHeight() * 0.45f);
        if (s == 0)
        {
            curve.startNewSubPath (x, y);
            fill.startNewSubPath (x, zeroY);
            fill.lineTo (x, y);
        }
        else
        {
            curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
    }
    fill.lineTo (graphArea.getRight(), zeroY);
    fill.closeSubPath();

    const auto lineCol = TabLogicTheme::kMutedCream.withAlpha (0.4f).interpolatedWith (TabLogicTheme::kAmberTape, animMasterMix);
    g.setColour (juce::Colour (0xff36c9b8).withAlpha (0.16f * animMasterMix));
    g.fillPath (fill);
    g.setColour (lineCol);
    g.strokePath (curve, juce::PathStrokeType (2.2f));

    // Crisp animated band dots directly on the EQ graph!
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    for (int bi = 0; bi < bands.size() && bi < 7; ++bi)
    {
        const float bm = animBandMix[static_cast<size_t> (bi)] * animMasterMix;
        if (bm <= 0.02f) continue;
        const double bf = juce::jlimit (20.0, 20000.0, animFreq[static_cast<size_t> (bi)]);
        const float normX = static_cast<float> (std::log (bf / 20.0) / std::log (1000.0));
        const float bx = graphArea.getX() + normX * graphArea.getWidth();
        const float by = zeroY - static_cast<float> (animGain[static_cast<size_t> (bi)] * bm / 24.0) * (graphArea.getHeight() * 0.45f);
        const bool pulseOn = (bi == lastTouchedBand && (nowMs - lastTouchMs) < 340.0);
        const float pFrac = pulseOn ? static_cast<float> (1.0 - (nowMs - lastTouchMs) / 340.0) : 0.0f;
        const float r = 4.2f + pFrac * 2.5f;
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.28f * bm + 0.35f * pFrac));
        g.fillEllipse (bx - r - 3.0f, by - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f);
        g.setColour (TabLogicTheme::kLcdText.withAlpha (0.92f * bm));
        g.fillEllipse (bx - r, by - r, r * 2.0f, r * 2.0f);
    }

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (graphArea, 6.0f, 1.0f);
}

void EqPanel::resized()
{
    auto a = getLocalBounds().reduced (16);
    auto topBar = a.removeFromTop (28);
    titleLabel.setBounds (topBar.removeFromLeft (240));
    masterEnableBtn.setBounds (topBar.removeFromRight (104));
    topBar.removeFromRight (10);
    trackSelector.setBounds (topBar.removeFromRight (210));

    a.removeFromTop (172);

    const int colW = a.getWidth() / juce::jmax (1, bands.size());
    for (auto* b : bands)
    {
        auto col = a.removeFromLeft (colW).reduced (4, 0);
        b->enabled.setBounds (col.removeFromTop (24));
        b->freq.setBounds (col.removeFromTop (76));
        b->gainOrQ.setBounds (col.removeFromTop (76));
    }
}
