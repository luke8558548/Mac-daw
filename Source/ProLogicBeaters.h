#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "EqWindow.h"
#include "ProStudioDsp.h"

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace te = tracktion;

//==============================================================================
// 1. Mix Snapshots (Mix A / B / C) — Instant Full-Console Mix Recall
//==============================================================================
namespace ProsodyMixSnapshots
{
    inline juce::String slotPropName (int slotIdx)
    {
        static const char* kKeys[3] = { "prosodyMixSnapA", "prosodyMixSnapB", "prosodyMixSnapC" };
        return kKeys[juce::jlimit (0, 2, slotIdx)];
    }

    inline const char* slotLetter (int slotIdx)
    {
        static const char* kLetters[3] = { "A", "B", "C" };
        return kLetters[juce::jlimit (0, 2, slotIdx)];
    }

    inline bool hasSnapshot (te::Edit& edit, int slotIdx)
    {
        return edit.state.getProperty (slotPropName (slotIdx), "").toString().isNotEmpty();
    }

    inline int getActiveSlot (te::Edit& edit)
    {
        return static_cast<int> (edit.state.getProperty ("prosodyMixSnapActive", -1));
    }

    inline void clearSnapshot (te::Edit& edit, int slotIdx)
    {
        edit.state.removeProperty (slotPropName (slotIdx), nullptr);
        if (getActiveSlot (edit) == slotIdx)
            edit.state.setProperty ("prosodyMixSnapActive", -1, nullptr);
    }

    /** Captures volume, pan, mute, solo, sends, trim, phase, and FX bypass states for all tracks & aux buses. */
    inline juce::String captureSnapshot (te::Edit& edit, int slotIdx)
    {
        auto* root = new juce::DynamicObject();
        if (auto mv = edit.getMasterVolumePlugin())
            root->setProperty ("masterDb", static_cast<double> (mv->getVolumeDb()));

        juce::Array<juce::var> tracksArr;
        auto captureTrack = [&tracksArr] (te::AudioTrack* tr, bool isAux)
        {
            if (tr == nullptr) return;
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", tr->itemID.toString());
            o->setProperty ("name", tr->getName());
            o->setProperty ("aux", isAux);
            if (auto* vp = tr->getVolumePlugin())
            {
                o->setProperty ("volDb", static_cast<double> (vp->getVolumeDb()));
                o->setProperty ("pan", static_cast<double> (vp->getPan()));
            }
            o->setProperty ("mute", tr->isMuted (false));
            o->setProperty ("solo", tr->isSolo (false));
            o->setProperty ("trimDb", static_cast<double> (ProsodyProStudio::getTrimDb (*tr)));
            o->setProperty ("phase", ProsodyProStudio::isPhaseInverted (*tr));
            o->setProperty ("sends", TrackSendsState::loadFromTrack (*tr).toJson());

            juce::Array<juce::var> fxEn;
            for (auto* fx : TabLogicPluginSlots::getTrackAudioFx (*tr))
                fxEn.add (fx != nullptr && fx->isEnabled());
            o->setProperty ("fxEnabled", fxEn);
            tracksArr.add (juce::var (o));
        };

        for (auto* t : TrackSendsState::getMusicalTracks (edit)) captureTrack (t, false);
        for (auto* a : TrackSendsState::getAuxBusTracks (edit))  captureTrack (a, true);

        root->setProperty ("tracks", tracksArr);
        edit.state.setProperty (slotPropName (slotIdx), juce::JSON::toString (juce::var (root), true), nullptr);
        edit.state.setProperty ("prosodyMixSnapActive", slotIdx, nullptr);
        return "Saved Mix Snapshot " + juce::String (slotLetter (slotIdx))
             + " (" + juce::String (tracksArr.size()) + " channels)";
    }

    /** Instantaneously recalls a saved Mix A/B/C snapshot while playing! */
    inline juce::String recallSnapshot (te::Edit& edit, int slotIdx)
    {
        const auto jsonStr = edit.state.getProperty (slotPropName (slotIdx), "").toString();
        if (jsonStr.isEmpty())
            return captureSnapshot (edit, slotIdx);

        const auto parsed = juce::JSON::parse (jsonStr);
        if (! parsed.isObject())
            return "Mix Snapshot " + juce::String (slotLetter (slotIdx)) + " was empty.";

        if (auto mv = edit.getMasterVolumePlugin())
            if (parsed.hasProperty ("masterDb"))
                mv->setVolumeDb (static_cast<float> (static_cast<double> (parsed.getProperty ("masterDb", 0.0))));

        auto tracksVar = parsed.getProperty ("tracks", juce::var());
        int restored = 0;
        if (tracksVar.isArray())
        {
            juce::Array<te::AudioTrack*> allTracks;
            for (auto* t : TrackSendsState::getMusicalTracks (edit)) allTracks.add (t);
            for (auto* a : TrackSendsState::getAuxBusTracks (edit))  allTracks.add (a);

            for (int i = 0; i < tracksVar.size(); ++i)
            {
                const auto& item = tracksVar[i];
                const auto idStr = item.getProperty ("id", "").toString();
                const auto nmStr = item.getProperty ("name", "").toString();
                te::AudioTrack* match = nullptr;
                for (auto* tr : allTracks)
                    if (tr != nullptr && tr->itemID.toString() == idStr) { match = tr; break; }
                if (match == nullptr)
                    for (auto* tr : allTracks)
                        if (tr != nullptr && tr->getName() == nmStr) { match = tr; break; }
                if (match == nullptr) continue;

                if (auto* vp = match->getVolumePlugin())
                {
                    if (item.hasProperty ("volDb"))
                        vp->setVolumeDb (static_cast<float> (static_cast<double> (item.getProperty ("volDb", 0.0))));
                    if (item.hasProperty ("pan"))
                        vp->setPan (static_cast<float> (static_cast<double> (item.getProperty ("pan", 0.0))));
                }
                match->setMute (static_cast<bool> (item.getProperty ("mute", false)));
                match->setSolo (static_cast<bool> (item.getProperty ("solo", false)));

                if (item.hasProperty ("trimDb"))
                {
                    const float trDb = static_cast<float> (static_cast<double> (item.getProperty ("trimDb", 0.0)));
                    const bool ph    = static_cast<bool> (item.getProperty ("phase", false));
                    if (std::abs (trDb) > 0.01f || ph || ProsodyProStudio::findTrimPlugin (*match) != nullptr)
                    {
                        ProsodyProStudio::setTrimDb (edit, *match, trDb);
                        ProsodyProStudio::setPhaseInverted (edit, *match, ph);
                    }
                }

                auto fxEn = item.getProperty ("fxEnabled", juce::var());
                if (fxEn.isArray())
                {
                    auto fxs = TabLogicPluginSlots::getTrackAudioFx (*match);
                    for (int s = 0; s < fxs.size() && s < fxEn.size(); ++s)
                        if (fxs[s] != nullptr)
                            fxs[s]->setEnabled (static_cast<bool> (fxEn[s]));
                }
                ++restored;
            }
        }
        edit.state.setProperty ("prosodyMixSnapActive", slotIdx, nullptr);
        return "Recalled Mix Snapshot " + juce::String (slotLetter (slotIdx))
             + " (" + juce::String (restored) + " channels)";
    }
}

//==============================================================================
// 2. Loudness-Matched FX Chain A/B (No "Louder Sounds Better" Illusion!)
//==============================================================================
namespace ProsodyAutoGainBypass
{
    inline bool isMatchedBypassActive (const te::AudioTrack& track)
    {
        return static_cast<bool> (track.state.getProperty ("abMatchBypassActive", false));
    }

    /** Toggles all Audio FX bypass with automatic gain compensation so you hear true tone/compression A/B! */
    inline juce::String toggleLoudnessMatchedFxAB (te::AudioTrack& track)
    {
        auto fxs = TabLogicPluginSlots::getTrackAudioFx (track);
        if (fxs.isEmpty())
            return track.getName() + " has no Audio FX to A/B.";

        const bool currentlyBypassed = isMatchedBypassActive (track);
        auto* vp = track.getVolumePlugin();

        if (! currentlyBypassed)
        {
            // Estimate typical gain boost from active FX chain (compressors/saturators/EQs) & compensate
            float estBoostDb = 0.0f;
            for (auto* p : fxs)
            {
                if (p == nullptr || ! p->isEnabled()) continue;
                const auto low = p->getName().toLowerCase();
                if (low.contains ("comp") || low.contains ("1176") || low.contains ("la-2a")
                    || low.contains ("ssl") || low.contains ("limit") || low.contains ("ozone"))
                    estBoostDb += 1.5f;
                else if (low.contains ("sat") || low.contains ("tape") || low.contains ("tube") || low.contains ("decap"))
                    estBoostDb += 1.0f;
                else if (low.contains ("eq") || low.contains ("pro-q") || low.contains ("pultec"))
                    estBoostDb += 0.5f;
            }
            estBoostDb = juce::jlimit (0.5f, 4.5f, estBoostDb);

            if (vp != nullptr)
            {
                const float origDb = vp->getVolumeDb();
                track.state.setProperty ("abMatchOrigVolDb", origDb, nullptr);
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, origDb + estBoostDb));
            }
            for (auto* p : fxs)
                if (p != nullptr) p->setEnabled (false);
            track.state.setProperty ("abMatchBypassActive", true, nullptr);
            return track.getName() + " FX A/B: BYPASSED (Loudness-Matched +" + juce::String (estBoostDb, 1) + " dB)";
        }
        else
        {
            for (auto* p : fxs)
                if (p != nullptr) p->setEnabled (true);
            if (vp != nullptr && track.state.hasProperty ("abMatchOrigVolDb"))
                vp->setVolumeDb (static_cast<float> (track.state.getProperty ("abMatchOrigVolDb", 0.0)));
            track.state.setProperty ("abMatchBypassActive", false, nullptr);
            return track.getName() + " FX A/B: FX CHAIN ACTIVE";
        }
    }
}

//==============================================================================
// 3. Multi-Track Spectral Clash Overlay (Pro-Q–Style Frequency Masking Finder)
//==============================================================================
namespace ProsodySpectralClash
{
    static constexpr int kNumBands = 20;

    inline double bandCenterHz (int b)
    {
        // Log-spaced from 45 Hz to 14 kHz
        const double t = static_cast<double> (b) / static_cast<double> (kNumBands - 1);
        return 45.0 * std::pow (14000.0 / 45.0, t);
    }

    /** Computes an approximate 20-band spectral energy profile (0..1) from a track's audio clips. */
    inline std::array<float, kNumBands> analyzeTrackSpectrum (te::AudioTrack& track)
    {
        std::array<float, kNumBands> mags {};
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        juce::File audioFile;
        for (auto* c : track.getClips())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            {
                auto f = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                if (f.existsAsFile()) { audioFile = f; break; }
            }
        }
        if (! audioFile.existsAsFile())
            return mags;

        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (audioFile));
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples < 2048)
            return mags;

        const double sr = reader->sampleRate;
        const int fftOrder = 11; // 2048-point FFT
        const int fftSize = 1 << fftOrder;
        juce::dsp::FFT fft (fftOrder);
        juce::dsp::WindowingFunction<float> win (static_cast<size_t> (fftSize), juce::dsp::WindowingFunction<float>::hann);

        const int maxFrames = 12;
        const juce::int64 stride = juce::jmax<juce::int64> (fftSize, reader->lengthInSamples / maxFrames);
        juce::AudioBuffer<float> tmp (1, fftSize);
        std::vector<float> fftBuf (static_cast<size_t> (fftSize * 2), 0.0f);
        std::vector<float> avgSpec (static_cast<size_t> (fftSize / 2), 0.0f);
        int framesUsed = 0;

        for (int f = 0; f < maxFrames; ++f)
        {
            const juce::int64 start = static_cast<juce::int64> (f) * stride;
            if (start + fftSize > reader->lengthInSamples) break;
            reader->read (&tmp, 0, fftSize, start, true, false);
            const float* src = tmp.getReadPointer (0);
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            for (int i = 0; i < fftSize; ++i) fftBuf[static_cast<size_t> (i)] = src[i];
            win.multiplyWithWindowingTable (fftBuf.data(), static_cast<size_t> (fftSize));
            fft.performFrequencyOnlyForwardTransform (fftBuf.data());
            for (int k = 1; k < fftSize / 2; ++k)
                avgSpec[static_cast<size_t> (k)] += fftBuf[static_cast<size_t> (k)];
            ++framesUsed;
        }
        if (framesUsed <= 0) return mags;

        float peakBand = 1.0e-5f;
        for (int b = 0; b < kNumBands; ++b)
        {
            const double fc = bandCenterHz (b);
            const double fLo = fc / 1.18;
            const double fHi = fc * 1.18;
            const int k0 = juce::jlimit (1, fftSize / 2 - 1, static_cast<int> (fLo * fftSize / sr));
            const int k1 = juce::jlimit (k0, fftSize / 2 - 1, static_cast<int> (fHi * fftSize / sr));
            float sum = 0.0f;
            for (int k = k0; k <= k1; ++k) sum += avgSpec[static_cast<size_t> (k)];
            const float v = std::log1p ((sum / static_cast<float> (juce::jmax (1, k1 - k0 + 1))) / static_cast<float> (framesUsed));
            mags[static_cast<size_t> (b)] = v;
            peakBand = juce::jmax (peakBand, v);
        }
        for (auto& m : mags) m = juce::jlimit (0.0f, 1.0f, m / peakBand);
        return mags;
    }

    class SpectralClashDialog : public juce::Component
    {
    public:
        SpectralClashDialog (te::Edit& e, int initA, int initB, std::function<void ()> onMixChangedCb)
            : edit (e), onMixChanged (std::move (onMixChangedCb))
        {
            titleLabel.setText ("SPECTRAL CLASH OVERLAY (FREQUENCY MASKING)", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
            titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            auto tracks = TrackSendsState::getMusicalTracks (edit);
            for (int i = 0; i < tracks.size(); ++i)
            {
                const juce::String nm = "T" + juce::String (i + 1) + ": " + tracks[i]->getName();
                trackABox.addItem (nm, i + 1);
                trackBBox.addItem (nm, i + 1);
            }
            if (tracks.size() >= 1) trackABox.setSelectedId (juce::jlimit (1, tracks.size(), initA + 1), juce::dontSendNotification);
            if (tracks.size() >= 2) trackBBox.setSelectedId (juce::jlimit (1, tracks.size(), initB + 1), juce::dontSendNotification);
            else if (tracks.size() == 1) trackBBox.setSelectedId (1, juce::dontSendNotification);

            trackABox.onChange = [this] { recompute(); };
            trackBBox.onChange = [this] { recompute(); };
            addAndMakeVisible (trackABox);
            addAndMakeVisible (trackBBox);

            carveBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.28f));
            carveBtn.onClick = [this] { carveWorstClashOnTrackB(); };
            addAndMakeVisible (carveBtn);

            statusLabel.setFont (TabLogicTheme::uiFont (11.0f, false));
            statusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
            addAndMakeVisible (statusLabel);

            recompute();
            setSize (620, 380);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));

            auto plot = plotBounds.toFloat();
            g.setColour (TabLogicTheme::kForestBg.darker (0.25f));
            g.fillRoundedRectangle (plot, 6.0f);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (plot, 6.0f, 1.0f);

            // Frequency grid lines
            const double freqs[5] = { 100.0, 250.0, 1000.0, 3000.0, 10000.0 };
            const char* labels[5] = { "100", "250", "1k", "3k", "10k" };
            for (int i = 0; i < 5; ++i)
            {
                const float norm = static_cast<float> (std::log (freqs[i] / 45.0) / std::log (14000.0 / 45.0));
                const float x = plot.getX() + 12.0f + norm * (plot.getWidth() - 24.0f);
                g.setColour (TabLogicTheme::kGridSub);
                g.drawVerticalLine (static_cast<int> (x), plot.getY() + 6.0f, plot.getBottom() - 18.0f);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
                g.setFont (TabLogicTheme::lcdFont (8.5f));
                g.drawText (labels[i], static_cast<int> (x) - 14, static_cast<int> (plot.getBottom()) - 16, 28, 14, juce::Justification::centred);
            }

            // Red clash highlight columns where both tracks have high energy!
            const float innerW = plot.getWidth() - 24.0f;
            const float innerH = plot.getHeight() - 30.0f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float overlap = juce::jmin (specA[static_cast<size_t> (b)], specB[static_cast<size_t> (b)]);
                if (overlap > 0.52f)
                {
                    const float x = plot.getX() + 12.0f + (static_cast<float> (b) / static_cast<float> (kNumBands - 1)) * innerW;
                    const float bw = innerW / static_cast<float> (kNumBands);
                    g.setColour (TabLogicTheme::kRecordRed.withAlpha ((overlap - 0.45f) * 0.55f));
                    g.fillRect (x - bw * 0.5f, plot.getY() + 8.0f, bw, innerH);
                }
            }

            auto drawCurve = [&] (const std::array<float, kNumBands>& sp, juce::Colour col)
            {
                juce::Path p;
                for (int b = 0; b < kNumBands; ++b)
                {
                    const float x = plot.getX() + 12.0f + (static_cast<float> (b) / static_cast<float> (kNumBands - 1)) * innerW;
                    const float y = (plot.getBottom() - 20.0f) - sp[static_cast<size_t> (b)] * innerH;
                    if (b == 0) p.startNewSubPath (x, y);
                    else        p.lineTo (x, y);
                }
                g.setColour (col);
                g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };

            drawCurve (specA, juce::Colour (0xff46b5d8)); // Track A = Cyan
            drawCurve (specB, TabLogicTheme::kAmberTape); // Track B = Amber

            if (worstClashBand >= 0)
            {
                const float x = plot.getX() + 12.0f + (static_cast<float> (worstClashBand) / static_cast<float> (kNumBands - 1)) * innerW;
                g.setColour (TabLogicTheme::kRecordRed);
                g.drawVerticalLine (static_cast<int> (x), plot.getY() + 8.0f, plot.getBottom() - 20.0f);
                const int hz = juce::roundToInt (bandCenterHz (worstClashBand));
                const juce::String tag = "CLASH @ " + (hz >= 1000 ? (juce::String (hz / 1000.0, 1) + " kHz") : (juce::String (hz) + " Hz"));
                juce::Rectangle<float> tr (juce::jlimit (plot.getX() + 6.0f, plot.getRight() - 108.0f, x - 50.0f),
                                           plot.getY() + 10.0f, 102.0f, 18.0f);
                g.setColour (TabLogicTheme::kRecordRed.darker (0.35f));
                g.fillRoundedRectangle (tr, 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::lcdFont (8.6f));
                g.drawText (tag, tr.toNearestInt(), juce::Justification::centred);
            }
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (16, 12);
            titleLabel.setBounds (a.removeFromTop (22));
            a.removeFromTop (6);
            auto row = a.removeFromTop (26);
            trackABox.setBounds (row.removeFromLeft (195));
            row.removeFromLeft (8);
            trackBBox.setBounds (row.removeFromLeft (195));
            row.removeFromLeft (10);
            carveBtn.setBounds (row);
            a.removeFromTop (10);
            statusLabel.setBounds (a.removeFromBottom (22));
            a.removeFromBottom (6);
            plotBounds = a;
        }

    private:
        void recompute()
        {
            specA = {}; specB = {}; worstClashBand = -1;
            auto tracks = TrackSendsState::getMusicalTracks (edit);
            const int ia = trackABox.getSelectedId() - 1;
            const int ib = trackBBox.getSelectedId() - 1;
            if (ia >= 0 && ia < tracks.size()) specA = analyzeTrackSpectrum (*tracks[ia]);
            if (ib >= 0 && ib < tracks.size()) specB = analyzeTrackSpectrum (*tracks[ib]);

            float worst = 0.50f;
            for (int b = 0; b < kNumBands; ++b)
            {
                const float ov = juce::jmin (specA[static_cast<size_t> (b)], specB[static_cast<size_t> (b)]);
                if (ov > worst) { worst = ov; worstClashBand = b; }
            }

            if (worstClashBand >= 0)
            {
                const int hz = juce::roundToInt (bandCenterHz (worstClashBand));
                const juce::String hzStr = hz >= 1000 ? (juce::String (hz / 1000.0, 1) + " kHz") : (juce::String (hz) + " Hz");
                carveBtn.setButtonText ("Carve -2.5 dB @ " + hzStr);
                carveBtn.setEnabled (true);
                statusLabel.setText ("Cyan = Track A  |  Amber = Track B  |  Peak frequency masking detected around " + hzStr + ".", juce::dontSendNotification);
            }
            else
            {
                carveBtn.setButtonText ("No Clash Detected");
                carveBtn.setEnabled (false);
                statusLabel.setText ("Cyan = Track A  |  Amber = Track B  |  No major audio masking clash found (requires audio clips on both tracks).", juce::dontSendNotification);
            }
            repaint();
        }

        void carveWorstClashOnTrackB()
        {
            if (worstClashBand < 0) return;
            auto tracks = TrackSendsState::getMusicalTracks (edit);
            const int ib = trackBBox.getSelectedId() - 1;
            if (ib < 0 || ib >= tracks.size()) return;

            auto* trB = tracks[ib];
            const double hz = bandCenterHz (worstClashBand);
            auto eq = RevampEqState::loadFromTrack (*trB);
            eq.enabled = true;
            // Pick mid band 3 or 4 closest to clash frequency
            int targetBand = (hz < 350.0) ? 2 : (hz < 1800.0 ? 3 : 4);
            eq.bands[static_cast<size_t> (targetBand)].enabled     = true;
            eq.bands[static_cast<size_t> (targetBand)].frequencyHz = hz;
            eq.bands[static_cast<size_t> (targetBand)].gainDb      = -2.5;
            eq.bands[static_cast<size_t> (targetBand)].q           = 1.8;
            RevampEqState::saveToTrack (*trB, eq);
            if (onMixChanged) onMixChanged();
            statusLabel.setText ("Carved -2.5 dB @ " + juce::String (juce::roundToInt (hz)) + " Hz on '" + trB->getName() + "' Revamp EQ!", juce::dontSendNotification);
        }

        te::Edit& edit;
        std::function<void ()> onMixChanged;
        juce::Label titleLabel, statusLabel;
        juce::ComboBox trackABox, trackBBox;
        juce::TextButton carveBtn { "Carve Clash" };
        juce::Rectangle<int> plotBounds;
        std::array<float, kNumBands> specA {}, specB {};
        int worstClashBand = -1;
    };

    inline void showSpectralClashDialog (juce::Component* parent, te::Edit& edit, int initA, int initB, std::function<void ()> onMixChanged)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Spectral Clash Overlay (Multi-Track Frequency Masking)";
        opts.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        opts.content.setOwned (new SpectralClashDialog (edit, initA, initB, std::move (onMixChanged)));
        opts.componentToCentreAround = parent;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = true;
        opts.launchAsync();
    }
}
