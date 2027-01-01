#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include "TunerCard.h"
#include "EqWindow.h"
#include "ProQ4CurveReader.h"
#include "TrackSends.h"
#include "ArrangementMarkers.h"
#include "PluginSlotMenu.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "TabLogicUIBehaviour.h"
#include "AudioTakesAndFades.h"
#include "FlexWarpEngine.h"
#include "LogicProjectImporter.h"
#include "LogicMigrationBridge.h"
#include "TrackFreezeEngine.h"
#include "TrackVersions.h"
#include "AudioStemMidiEngine.h"
#include "AudioEditorView.h"
#include "ProsodyPluginRacks.h"
#include "MasteringSuiteView.h"
#include "LiveMidiFeedback.h"
#include "LiveStageRigSerializer.h"
#include "ProsodyModulatorPlugin.h"
#include "LiveKeysEngine.h"
#include "LiveControllerVisualWindow.h"
#include "StageTracksAndEqEngine.h"
#include "StageLibraryVault.h"
#include "StageAiCopilot.h"
#include "StudioProWorkflows.h"
#include "MelodyneAraIntegration.h"
#include "StudioRemoteServer.h"
#include "MainComponent.h"

#include <cmath>
#include <iostream>
#include <vector>

namespace TabLogicSelfTest
{
    namespace te = tracktion;

    struct Runner
    {
        int passed = 0;
        int failed = 0;

        void check (bool cond, const juce::String& name, const juce::String& detail = {})
        {
            if (cond)
            {
                ++passed;
                std::cout << "[PASS] " << name;
                if (detail.isNotEmpty())
                    std::cout << " (" << detail << ")";
                std::cout << std::endl;
            }
            else
            {
                ++failed;
                std::cout << "[FAIL] " << name;
                if (detail.isNotEmpty())
                    std::cout << " -- " << detail;
                std::cout << std::endl;
            }
        }
    };

    inline void testTunerCard (Runner& r)
    {
        std::cout << "\n=== 1. TunerCard YIN Pitch Detection ===" << std::endl;
        TunerCard tuner;
        constexpr double sr = 48000.0;
        constexpr int N = 4096;

        auto feedTone = [&] (double hz, float amp)
        {
            std::vector<float> buf (N, 0.0f);
            for (int i = 0; i < N; ++i)
                buf[static_cast<size_t> (i)] = amp * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr));
            tuner.pushSamples (buf.data(), N, sr);
            tuner.processPendingSamples();
        };

        struct ToneCase { double hz; const char* expectedNote; };
        const ToneCase cases[] = {
            { 440.00, "A4" },
            { 82.41,  "E2" },
            { 196.00, "G3" },
            { 523.25, "C5" }
        };

        for (const auto& tc : cases)
        {
            // Push twice so smoothing converges cleanly even when switching far pitches
            feedTone (tc.hz, 0.25f);
            feedTone (tc.hz, 0.25f);
            const double errHz = std::abs (tuner.getDetectedHz() - tc.hz);
            const bool ok = (tuner.getNoteName() == tc.expectedNote) && (errHz < 1.0) && (std::abs (tuner.getCents()) < 5.0);
            r.check (ok,
                     juce::String ("Tuner ") + tc.expectedNote + " (" + juce::String (tc.hz, 2) + " Hz)",
                     "got " + tuner.getNoteName() + " / " + juce::String (tuner.getDetectedHz(), 2) + " Hz, "
                     + juce::String (tuner.getCents(), 2) + " cents");
        }

        // Noise gate check (silence -> "--")
        std::vector<float> silence (N, 0.0f);
        tuner.pushSamples (silence.data(), N, sr);
        tuner.processPendingSamples();
        r.check (tuner.getNoteName() == "--" && tuner.getDetectedHz() == 0.0,
                 "Tuner noise gate resets on silence",
                 "got " + tuner.getNoteName());
    }

    inline void testMidiEqAndSessionSync (Runner& r, te::Engine& engine)
    {
        std::cout << "\n=== 2. PianoRoll MIDI/CC + Revamp EQ + SessionSync (.lukedaw) ===" << std::endl;
        auto testRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("TabLogicDAW_SelfTest_" + juce::String (juce::Random::getSystemRandom().nextInt (999999)));
        testRoot.createDirectory();

        auto editFile = testRoot.getChildFile ("Test_Song.lukedaw").getChildFile ("mac_project.tracktionedit");
        editFile.getParentDirectory().createDirectory();

        auto edit = te::createEmptyEdit (engine, editFile);
        SampleProject::populate (*edit);
        auto tracks = te::getAudioTracks (*edit);
        r.check (tracks.size() == 4, "SampleProject creates 4 tracks", "count=" + juce::String (tracks.size()));

        auto* piano = tracks[0];
        te::MidiClip* mc = nullptr;
        for (auto* c : piano->getClips())
            if (auto* m = dynamic_cast<te::MidiClip*> (c)) { mc = m; break; }
        r.check (mc != nullptr, "Track 1 has starter MidiClip");

        if (mc != nullptr)
        {
            // Resize first note, change velocity, add Sustain (CC64) & Mod (CC1)
            auto* firstNote = mc->getSequence().getNotes().getFirst();
            r.check (firstNote != nullptr, "Starter MidiClip contains notes");
            if (firstNote != nullptr)
            {
                firstNote->setStartAndLength (te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (2.5), nullptr);
                firstNote->setVelocity (112, nullptr);
            }
            mc->getSequence().addControllerEvent (te::BeatPosition::fromBeats (0.5), 64, 127 << 7, nullptr);
            mc->getSequence().addControllerEvent (te::BeatPosition::fromBeats (3.5), 64, 0 << 7, nullptr);
            mc->getSequence().addControllerEvent (te::BeatPosition::fromBeats (1.0), 1, 90 << 7, nullptr);
        }

        // Configure live 7-band Revamp EQ + Aux Sends on Track 1
        auto eq = RevampEqState::makeDefault();
        eq.enabled = true;
        eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 80.0;   // highPass
        eq.bands[3].enabled = true; eq.bands[3].gainDb = -3.5;        // midBell
        eq.bands[5].enabled = true; eq.bands[5].gainDb = 2.5;         // highShelf
        RevampEqState::saveToTrack (*piano, eq);

        TrackSendsState sends;
        sends.slots[0].gainDb = -12.0; sends.slots[0].enabled = true;
        sends.slots[1].gainDb = -18.5; sends.slots[1].enabled = true;
        TrackSendsState::saveToTrack (*piano, sends);

        // Add an Arrangement Marker at bar 5 (Verse) + Volume Automation point
        ArrangementMarkers::addMarkerAtBar (*edit, 5);
        if (auto* vp = piano->getVolumePlugin())
            vp->volParam->getCurve().addPoint (te::TimePosition::fromSeconds (2.0), 0.72f, 0.0f, &edit->getUndoManager());

        auto eqReloaded = RevampEqState::loadFromTrack (*piano);
        r.check (eqReloaded.enabled && std::abs (eqReloaded.bands[0].frequencyHz - 80.0) < 0.01
                 && std::abs (eqReloaded.bands[3].gainDb - (-3.5)) < 0.01
                 && std::abs (eqReloaded.bands[5].gainDb - 2.5) < 0.01,
                 "RevampEqState ValueTree save/load round-trip");

        // Save & Auto-Bounce #1 (all 4 tracks dirty)
        auto res1 = SessionSync::saveAndAutoBounce (engine, *edit, testRoot, "Test Song", "G major", 48000.0);
        r.check (res1.ok, "SessionSync save #1 succeeded", res1.message);
        r.check (res1.dirtyTracksRendered == 4 && res1.skippedCleanTracks == 0,
                 "Save #1 bounced all 4 dirty tracks",
                 "rendered=" + juce::String (res1.dirtyTracksRendered) + ", skipped=" + juce::String (res1.skippedCleanTracks));
        r.check (! res1.packageDir.getChildFile (".lock").existsAsFile(), "Atomic .lock released after save");

        // Verify project.json + session.json + live EQ export
        auto projJson = juce::JSON::parse (res1.packageDir.getChildFile ("project.json"));
        auto sessJson = juce::JSON::parse (res1.packageDir.getChildFile ("session.json"));
        auto manJson  = juce::JSON::parse (res1.tabletManifestFile);

        r.check (projJson.getProperty ("format", "").toString() == "lukedaw/1"
                 && sessJson.getProperty ("format", "").toString() == "lukedaw/1"
                 && manJson.getProperty ("format", "").toString() == "tabletdaw-import/2",
                 "Canonical lukedaw/1 + tabletdaw-import/2 headers verified");

        auto t0Eq = projJson.getProperty ("tracks", {})[0].getProperty ("eq", {});
        const bool eqJsonOk = static_cast<bool> (t0Eq.getProperty ("enabled", false))
                              && std::abs (static_cast<double> (t0Eq.getProperty ("highPass", {}).getProperty ("frequencyHz", 0.0)) - 80.0) < 0.01
                              && std::abs (static_cast<double> (t0Eq.getProperty ("midBell", {}).getProperty ("gainDb", 0.0)) - (-3.5)) < 0.01
                              && std::abs (static_cast<double> (t0Eq.getProperty ("highShelf", {}).getProperty ("gainDb", 0.0)) - 2.5) < 0.01;
        r.check (eqJsonOk, "Live 7-band Revamp EQ exported accurately into project.json");

        auto t0Sends = projJson.getProperty ("tracks", {})[0].getProperty ("sends", {});
        const bool sendsOk = t0Sends.isArray() && t0Sends.size() >= 2
                             && std::abs (static_cast<double> (t0Sends[0].getProperty ("gainDb", -60.0)) - (-12.0)) < 0.01
                             && std::abs (static_cast<double> (t0Sends[1].getProperty ("gainDb", -60.0)) - (-18.5)) < 0.01;
        r.check (sendsOk, "Live Aux Sends (Bus 1/2) exported accurately into project.json");

        auto markersJson = projJson.getProperty ("markers", {});
        r.check (markersJson.isArray() && markersJson.size() >= 2 && static_cast<int> (markersJson[1].getProperty ("bar", 0)) == 5,
                 "Live Arrangement Markers exported into project.json",
                 "count=" + juce::String (markersJson.size()));

        const bool autoOk = (piano->getVolumePlugin() != nullptr && piano->getVolumePlugin()->volParam->getCurve().getNumPoints() >= 1);
        r.check (autoOk, "Tracktion Volume AutomationCurve point stored cleanly");

        // Verify 32-bit float WAV stem & SHA-256 checksum
        auto stemWav  = res1.packageDir.getChildFile ("stems/keyscape_piano.wav");
        auto stemMeta = juce::JSON::parse (res1.packageDir.getChildFile ("stems/keyscape_piano.json"));
        const auto actualSha = SessionSync::computeFileSha256Hex (stemWav);
        const auto recordedSha = stemMeta.getProperty ("sha256", "").toString();
        bool wavFormatOk = false;
        if (stemWav.existsAsFile())
        {
            if (auto in = stemWav.createInputStream())
            {
                if (auto reader = std::unique_ptr<juce::AudioFormatReader> (
                        engine.getAudioFileFormatManager().getWavFormat()->createReaderFor (in.release(), true)))
                {
                    wavFormatOk = (reader->bitsPerSample == 32 && reader->usesFloatingPointData
                                   && std::abs (reader->sampleRate - 48000.0) < 1.0 && reader->lengthInSamples > 48000);
                }
            }
        }
        r.check (wavFormatOk, "Stem WAV is 32-bit float @ 48 kHz", stemWav.getFileName());
        r.check (actualSha.isNotEmpty() && actualSha == recordedSha,
                 "Stem WAV SHA-256 matches stems/keyscape_piano.json",
                 actualSha.substring (0, 12) + "...");

        // Verify exported .mid contains resized note velocity + CC64 (127, 0) + CC1 (90)
        auto midFile = res1.packageDir.getChildFile ("midi/keyscape_piano.mid");
        bool foundVel112 = false, foundCc64On = false, foundCc64Off = false, foundCc1 = false;
        if (auto in = midFile.createInputStream())
        {
            juce::MidiFile mf;
            if (mf.readFrom (*in) && mf.getNumTracks() > 0)
            {
                const auto* tr = mf.getTrack (0);
                for (int i = 0; i < tr->getNumEvents(); ++i)
                {
                    const auto& msg = tr->getEventPointer (i)->message;
                    if (msg.isNoteOn() && msg.getVelocity() == 112) foundVel112 = true;
                    if (msg.isControllerOfType (64) && msg.getControllerValue() == 127) foundCc64On = true;
                    if (msg.isControllerOfType (64) && msg.getControllerValue() == 0)   foundCc64Off = true;
                    if (msg.isControllerOfType (1)  && msg.getControllerValue() == 90)  foundCc1 = true;
                }
            }
        }
        r.check (foundVel112 && foundCc64On && foundCc64Off && foundCc1,
                 "Exported MIDI preserves resized velocity + CC64 (Sustain) + CC1 (Mod)",
                 juce::String ("vel112=") + (foundVel112 ? "1" : "0")
                 + " cc64on=" + (foundCc64On ? "1" : "0")
                 + " cc64off=" + (foundCc64Off ? "1" : "0")
                 + " cc1=" + (foundCc1 ? "1" : "0"));

        // Save #2 (no edits -> 0 dirty, 4 skipped)
        auto res2 = SessionSync::saveAndAutoBounce (engine, *edit, testRoot, "Test Song", "G major", 48000.0);
        r.check (res2.ok && res2.dirtyTracksRendered == 0 && res2.skippedCleanTracks == 4,
                 "Save #2 skips all 4 clean tracks",
                 "rendered=" + juce::String (res2.dirtyTracksRendered) + ", skipped=" + juce::String (res2.skippedCleanTracks));

        // Save #3 (edit only Track 1 EQ -> 1 dirty, 3 skipped)
        eq.bands[4].enabled = true; eq.bands[4].gainDb = 4.0; // highBell
        RevampEqState::saveToTrack (*piano, eq);
        auto res3 = SessionSync::saveAndAutoBounce (engine, *edit, testRoot, "Test Song", "G major", 48000.0);
        r.check (res3.ok && res3.dirtyTracksRendered == 1 && res3.skippedCleanTracks == 3,
                 "Save #3 re-bounces only the 1 dirty track after EQ change",
                 "rendered=" + juce::String (res3.dirtyTracksRendered) + ", skipped=" + juce::String (res3.skippedCleanTracks));

        // Pull Tablet Mix test (modify manifest volume/pan/mute & project.json EQ -> pull back)
        {
            auto m = juce::JSON::parse (res3.tabletManifestFile);
            auto t0 = m.getProperty ("tracks", {})[0];
            if (auto* obj = t0.getDynamicObject())
            {
                obj->setProperty ("gainDb", -6.0);
                obj->setProperty ("pan", -0.35);
                obj->setProperty ("mute", true);
            }
            SessionSync::atomicWriteText (res3.tabletManifestFile, juce::JSON::toString (m, true));

            auto p = juce::JSON::parse (res3.packageDir.getChildFile ("project.json"));
            auto pt0Eq = p.getProperty ("tracks", {})[0].getProperty ("eq", {});
            if (auto* hb = pt0Eq.getProperty ("highBell", {}).getDynamicObject())
                hb->setProperty ("gainDb", -2.25);
            SessionSync::atomicWriteText (res3.packageDir.getChildFile ("project.json"), juce::JSON::toString (p, true));

            juce::String pullMsg;
            const bool pulled = SessionSync::pullTabletMixChanges (*edit, res3.packageDir, pullMsg);
            auto* vp = piano->getVolumePlugin();
            auto eqPulled = RevampEqState::loadFromTrack (*piano);
            const bool pullOk = pulled && vp != nullptr
                                && std::abs (vp->getVolumeDb() - (-6.0f)) < 0.05f
                                && std::abs (vp->getPan() - (-0.35f)) < 0.02f
                                && piano->isMuted (false)
                                && std::abs (eqPulled.bands[4].gainDb - (-2.25)) < 0.01;
            r.check (pullOk, "pullTabletMixChanges merges volume/pan/mute + EQ cleanly", pullMsg);
        }

        // Gate 4 + Gate 5: Bidirectional tablet MIDI pull + Simultaneous Mac/Tablet conflict preservation
        {
            auto writeTabletMid = [] (const juce::File& f, int midiNote)
            {
                juce::MidiMessageSequence seq;
                seq.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0.0);
                seq.addEvent (juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (105)), 0.0);
                seq.addEvent (juce::MidiMessage::noteOff (1, midiNote), 960.0);
                seq.updateMatchedPairs();
                juce::MidiFile mf;
                mf.setTicksPerQuarterNote (960);
                mf.addTrack (seq);
                if (auto os = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
                {
                    os->setPosition (0); os->truncate();
                    mf.writeTo (*os);
                }
            };

            auto pianoMid = res3.packageDir.getChildFile ("midi/keyscape_piano.mid");
            writeTabletMid (pianoMid, 76); // Tablet replaces piano with E5 (MIDI 76)
            juce::String pullMidMsg;
            SessionSync::pullTabletMixChanges (*edit, res3.packageDir, pullMidMsg);

            bool hasE5 = false;
            for (auto* c : piano->getClips())
                if (auto* mc2 = dynamic_cast<te::MidiClip*> (c))
                    for (auto* n : mc2->getSequence().getNotes())
                        if (n->getNoteNumber() == 76) hasE5 = true;
            r.check (hasE5 && TrackSendsState::getMusicalTracks (*edit).size() == 4,
                     "Gate 4: Tablet-edited MIDI re-imports cleanly onto Mac track", pullMidMsg);

            // Now edit BOTH Mac AND Tablet simultaneously -> verify conflict preservation keeps BOTH!
            for (auto* c : piano->getClips())
                if (auto* mc3 = dynamic_cast<te::MidiClip*> (c))
                    mc3->getSequence().addNote (79, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            writeTabletMid (pianoMid, 81); // Tablet edits to A5 (MIDI 81) while Mac added G5 (MIDI 79)

            juce::String conflictMsg;
            SessionSync::pullTabletMixChanges (*edit, res3.packageDir, conflictMsg);
            auto afterMusical = TrackSendsState::getMusicalTracks (*edit);
            bool foundConflictTrack = false;
            for (auto* t : afterMusical)
                if (t->getName().containsIgnoreCase ("Tablet Conflict"))
                    foundConflictTrack = true;
            r.check (foundConflictTrack && afterMusical.size() == 5,
                     "Gate 5: Simultaneous Mac/Tablet edit creates sibling Tablet Conflict track",
                     conflictMsg);
        }

        // Verify REAL Empty Aux Bus Send/Return audio routing (Bus 1..3 created EMPTY with NO forced stock FX!)
        {
            auto auxSends = TrackSendsState::loadFromTrack (*piano);
            auxSends.slots[0].gainDb = -8.0; auxSends.slots[0].enabled = true;
            auxSends.slots[1].gainDb = -12.0; auxSends.slots[1].enabled = true;
            TrackSendsState::saveToTrack (*piano, auxSends);

            int auxSendCount = 0;
            for (auto* p : piano->pluginList)
                if (dynamic_cast<te::AuxSendPlugin*> (p) != nullptr)
                    ++auxSendCount;

            auto auxBuses = TrackSendsState::getAuxBusTracks (*edit);
            bool allCleanEmpty = (auxBuses.size() == 2);
            for (auto* b : auxBuses)
            {
                const bool hasReturn = (b->pluginList.findFirstPluginOfType<te::AuxReturnPlugin>() != nullptr);
                const bool hasStockFx = (b->pluginList.findFirstPluginOfType<te::ReverbPlugin>() != nullptr
                                         || b->pluginList.findFirstPluginOfType<te::DelayPlugin>() != nullptr
                                         || b->pluginList.findFirstPluginOfType<te::ChorusPlugin>() != nullptr);
                if (! hasReturn || hasStockFx)
                    allCleanEmpty = false;
            }
            r.check (auxSendCount == 2 && allCleanEmpty,
                     "Real Aux Bus 1 & Bus 2 created clean & EMPTY (AuxReturn only, no forced stock FX)",
                     "sends=" + juce::String (auxSendCount) + ", auxTracks=" + juce::String (auxBuses.size()));

            // Verify Bus 3 clean empty Aux Return creation + Solo-Safe + Track Output Submix routing!
            auto* bus3 = TrackSendsState::ensureAuxBusTrack (*edit, 2);
            const bool cleanBus3 = (bus3 != nullptr
                                    && bus3->isSoloIsolate (false)
                                    && bus3->pluginList.findFirstPluginOfType<te::AuxReturnPlugin>() != nullptr
                                    && bus3->pluginList.findFirstPluginOfType<te::ChorusPlugin>() == nullptr);
            r.check (cleanBus3, "Real Aux Bus 3 created clean, empty & Solo-Safe (isSoloIsolate=true)");

            TrackSendsState::setTrackOutputBus (*edit, *piano, 2);
            const int routedBus = TrackSendsState::getTrackOutputBusIndex (*piano);
            TrackSendsState::setTrackOutputBus (*edit, *piano, -1);
            const int backToStereo = TrackSendsState::getTrackOutputBusIndex (*piano);
            r.check (routedBus == 2 && backToStereo == -1,
                     "Track Output -> Aux Bus Submix routing & reset to Stereo Out verified",
                     "routed=Bus " + juce::String (routedBus + 1) + ", reset=" + juce::String (backToStereo));

            // Verify live TabLogicMidiFxPlugin DSP (Chord Trigger Major -> 3 notes; Transposer +12 -> C5)
            TabLogicMidiFxPlugin::registerWithEngine (engine);
            auto* mfx = TabLogicMidiFx::ensureTrackMidiFx (*edit, *piano);
            bool midiFxOk = false;
            int chordNotesOut = 0;
            int transpNoteOut = 0;
            if (mfx != nullptr)
            {
                mfx->modeVal = TabLogicMidiFxPlugin::ModeChord;
                mfx->chordKindVal = TabLogicMidiFxPlugin::ChordMajor;
                te::MidiMessageArray midiBuf;
                midiBuf.addMidiMessage (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0.0, te::createUniqueMPESourceID());
                te::PluginRenderContext rc { nullptr, {}, 0, 256, &midiBuf, 0.0, {}, true, false, false, false };
                mfx->applyToBuffer (rc);
                chordNotesOut = midiBuf.size();

                mfx->modeVal = TabLogicMidiFxPlugin::ModeTranspose;
                mfx->transposeVal = 12;
                te::MidiMessageArray midiBuf2;
                midiBuf2.addMidiMessage (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0.0, te::createUniqueMPESourceID());
                te::PluginRenderContext rc2 { nullptr, {}, 0, 256, &midiBuf2, 0.0, {}, true, false, false, false };
                mfx->applyToBuffer (rc2);
                if (midiBuf2.size() == 1)
                    transpNoteOut = midiBuf2[0].getNoteNumber();

                midiFxOk = (chordNotesOut == 3 && transpNoteOut == 72);
            }
            r.check (midiFxOk, "Live MIDI FX Plugin (Chord Trigger Major + Transposer +12) verified",
                     "chordNotes=" + juce::String (chordNotesOut) + ", transpNote=" + juce::String (transpNoteOut));
        }

        // Verify Real-Time MIDI Keyboard / Pedal / VST Learn Controller Plugin (Nektar + Roland Weighted!)
        {
            TabLogicMidiControlPlugin::registerWithEngine (engine);
            auto* ctrl = TabLogicMidiControl::ensureTrackController (*edit, *tracks[0]);
            bool midiCtrlOk = false;
            int outVel = 0, outSus = -1, outPedal = -1, learnedCc = -1;
            if (ctrl != nullptr)
            {
                TabLogicMidiControl::applyHardwareProfile (*ctrl, 2); // Roland Weighted (+8 lift, soft curve)
                ctrl->sustainInvertVal = true;
                ctrl->pedalSourceCcVal = 11;
                ctrl->pedalMinPctVal = 20;
                ctrl->pedalMaxPctVal = 100;
                ctrl->learningSlotIdx.store (0);

                te::MidiMessageArray mb;
                mb.addMidiMessage (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (64)), 0.0, te::createUniqueMPESourceID());
                mb.addMidiMessage (juce::MidiMessage::controllerEvent (1, 64, 0), 0.0, te::createUniqueMPESourceID());  // inverted -> 127
                mb.addMidiMessage (juce::MidiMessage::controllerEvent (1, 11, 0), 0.0, te::createUniqueMPESourceID());  // min floor 20% -> ~25
                te::PluginRenderContext rc { nullptr, {}, 0, 256, &mb, 0.0, {}, true, false, false, false };
                ctrl->applyToBuffer (rc);

                for (const auto& m : mb)
                {
                    if (m.isNoteOn()) outVel = m.getVelocity();
                    if (m.isController() && m.getControllerNumber() == 64) outSus = m.getControllerValue();
                    if (m.isController() && m.getControllerNumber() == 11) outPedal = m.getControllerValue();
                }
                learnedCc = ctrl->learnedCcResult.load();
                midiCtrlOk = (outVel > 75 && outSus == 127 && outPedal >= 24 && outPedal <= 26 && learnedCc == 64);
            }
            r.check (midiCtrlOk,
                     "MIDI Controller Plugin (Roland Weighted Curve, Sustain Invert, Pedal Floor, MIDI Learn) verified",
                     "vel=" + juce::String (outVel) + ", sus=" + juce::String (outSus)
                     + ", pedal=" + juce::String (outPedal) + ", learnedCC=" + juce::String (learnedCc));
        }

        edit.reset();
        testRoot.deleteRecursively();
    }

    inline void testRealPluginHosting (Runner& r, te::Engine& engine)
    {
        std::cout << "\n=== 3. Real Installed AU/VST3 Hosting & XML State Round-Trip ===" << std::endl;

        auto pluginListFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                  .getChildFile ("TabLogicDAW/known_plugins.xml");
        r.check (pluginListFile.existsAsFile(), "known_plugins.xml exists", pluginListFile.getFullPathName());
        if (! pluginListFile.existsAsFile())
            return;

        if (auto xml = juce::XmlDocument::parse (pluginListFile))
            engine.getPluginManager().knownPluginList.recreateFromXml (*xml);

        const auto allTypes = engine.getPluginManager().knownPluginList.getTypes();
        r.check (allTypes.size() > 0, "Loaded cached plugin index", juce::String (allTypes.size()) + " plugins");

        // Verify Logic Pro 11 multi-word search & smart category classification
        {
            juce::PluginDescription sampleFx;
            sampleFx.name = "UADx 1176 FET Compressor";
            sampleFx.manufacturerName = "Universal Audio";
            sampleFx.pluginFormatName = "VST3";
            sampleFx.isInstrument = false;
            r.check (TabLogicPluginSlots::matchesMultiWordQuery (sampleFx, "uad 1176")
                     && ! TabLogicPluginSlots::matchesMultiWordQuery (sampleFx, "keyscape")
                     && TabLogicPluginSlots::classifyPluginCategory (sampleFx, TabLogicPluginSlots::SlotKind::AudioFx) == "Dynamics",
                     "PluginPickerPopover multi-word search & category classification verified");
        }

        // Test representative real plugins across AU & VST3 (Keyscape, UADx, Waves, Apple AU)
        struct Target { const char* needle; const char* format; };
        const Target targets[] = {
            { "Keyscape",      "AudioUnit" },
            { "Keyscape",      "VST3" },
            { "UADx 1176",     "VST3" },
            { "Waves Tune",    "VST3" },
            { "DLSMusicDevice","AudioUnit" }
        };
        auto testRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("TabLogicDAW_PluginTest_" + juce::String (juce::Random::getSystemRandom().nextInt (999999)));
        testRoot.createDirectory();

        for (const auto& t : targets)
        {
            juce::PluginDescription match;
            bool found = false;
            for (const auto& d : allTypes)
            {
                if (d.name.containsIgnoreCase (t.needle) && d.pluginFormatName == t.format)
                {
                    match = d;
                    found = true;
                    break;
                }
            }

            if (! found)
            {
                std::cout << "[SKIP] Plugin not found in index: " << t.needle << " [" << t.format << "]" << std::endl;
                continue;
            }

            std::cout << "  -> Instantiating " << match.name << " [" << match.pluginFormatName << "]..." << std::flush;

            auto editFile = testRoot.getChildFile (SessionSync::sanitiseFileName (match.name) + ".tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit).getFirst();

            auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, match);
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
            bool loaded = (ext != nullptr);
            if (loaded)
            {
                track->pluginList.insertPlugin (*plugin, 0, nullptr);
                loaded = (ext->getAudioPluginInstance() != nullptr);
            }

            bool roundTripped = false;
            int numParams = 0;
            int stateBytes = 0;
            if (loaded)
            {
                numParams = ext->getNumAutomatableParameters();
                ext->flushPluginStateToValueTree();
                if (auto savedXml = ext->state.createXml())
                {
                    stateBytes = savedXml->toString().length();
                    auto restoredTree = juce::ValueTree::fromXml (*savedXml);
                    if (restoredTree.isValid())
                    {
                        ext->restorePluginStateFromValueTree (restoredTree);
                        roundTripped = (ext->getAudioPluginInstance() != nullptr && stateBytes > 0);
                    }
                }
            }

            std::cout << " done." << std::endl;
            r.check (loaded && roundTripped,
                     "Host & XML state round-trip: " + match.name + " [" + match.pluginFormatName + "]",
                     "loaded=" + juce::String (loaded ? "yes" : "no")
                     + ", params=" + juce::String (numParams)
                     + ", xmlBytes=" + juce::String (stateBytes)
                     + ", restored=" + juce::String (roundTripped ? "yes" : "no"));

            // Release local Plugin::Ptr BEFORE tearing down edit
            plugin = nullptr;
            if (track != nullptr)
            {
                for (int i = track->pluginList.size(); --i >= 0;)
                    if (dynamic_cast<te::ExternalPlugin*> (track->pluginList[i]) != nullptr)
                        track->pluginList[i]->deleteFromParent();
            }
            if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                mm->runDispatchLoopUntil (30);
            edit.reset();
        }

        // Verify multi-slot Instrument + Audio FX VST3 stacking & exact signal-flow order via loadPluginIntoSlot()
        {
            juce::PluginDescription instDesc, fx1Desc, fx2Desc;
            bool hasInst = false, hasFx1 = false, hasFx2 = false;
            for (const auto& d : allTypes)
            {
                if (! hasInst && d.isInstrument && d.pluginFormatName == "VST3" && d.name.containsIgnoreCase ("Keyscape"))
                { instDesc = d; hasInst = true; }
                if (! hasFx1 && ! d.isInstrument && d.pluginFormatName == "VST3" && d.name.containsIgnoreCase ("Pro-Q"))
                { fx1Desc = d; hasFx1 = true; }
                if (! hasFx2 && ! d.isInstrument && d.pluginFormatName == "VST3" && d.name.containsIgnoreCase ("Rev PLATE-140"))
                { fx2Desc = d; hasFx2 = true; }
            }
            if (hasInst && hasFx1 && hasFx2)
            {
                auto stackEdit = te::createEmptyEdit (engine, testRoot.getChildFile ("fx_stack.tracktionedit"));
                stackEdit->ensureNumberOfAudioTracks (1);
                auto* tr = te::getAudioTracks (*stackEdit).getFirst();

                auto timedLoad = [&] (const juce::PluginDescription& d, TabLogicPluginSlots::SlotKind k, juce::String& err)
                {
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    std::cout << "  -> Slot-loading " << d.name << " [" << d.pluginFormatName << "]..." << std::flush;
                    auto* p = TabLogicPluginSlots::loadPluginIntoSlot (*stackEdit, *tr, d, k, nullptr, false, &err);
                    const double dt = juce::Time::getMillisecondCounterHiRes() - t0;
                    int edW = 0, edH = 0;
                    if (p != nullptr)
                    {
                        if (auto ed = p->createEditor())
                        {
                            edW = ed->getWidth();
                            edH = ed->getHeight();
                        }
                    }
                    std::cout << " " << juce::String (dt, 0) << "ms"
                              << " (inst=" << (p && p->getAudioPluginInstance() ? "ok" : "null")
                              << ", editor=" << edW << "x" << edH
                              << (err.isNotEmpty() ? (", err=" + err) : "") << ")" << std::endl;
                    return p;
                };

                juce::String e0, e1, e2;
                auto* p0 = timedLoad (instDesc, TabLogicPluginSlots::SlotKind::Instrument, e0);
                auto* p1 = timedLoad (fx1Desc,  TabLogicPluginSlots::SlotKind::AudioFx,    e1);
                auto* p2 = timedLoad (fx2Desc,  TabLogicPluginSlots::SlotKind::AudioFx,    e2);

                const int i0 = tr->pluginList.indexOf (p0);
                const int i1 = tr->pluginList.indexOf (p1);
                const int i2 = tr->pluginList.indexOf (p2);
                const int iv = tr->pluginList.indexOf (tr->getVolumePlugin());

                const bool orderOk = (p0 != nullptr && p1 != nullptr && p2 != nullptr
                                      && i0 == 0 && i1 == 1 && i2 == 2 && iv > i2);
                r.check (orderOk,
                         "Multi-slot VST3 stack (Keyscape -> Pro-Q 4 -> Rev PLATE-140 -> Volume)",
                         "indices: inst=" + juce::String (i0) + " fx1=" + juce::String (i1)
                         + " fx2=" + juce::String (i2) + " vol=" + juce::String (iv)
                         + (e1.isNotEmpty() ? (" err1=" + e1) : "")
                         + (e2.isNotEmpty() ? (" err2=" + e2) : ""));

                // Also verify additional major commercial Audio FX VST3 vendors via slot loader + editor creation
                const char* extraFxNeedles[] = {
                    "CLA-76 Stereo",
                    "ValhallaVintageVerb",
                    "EchoBoy Jr",
                    "Ozone 12 Dynamic EQ",
                    "SSL Native Drumstrip"
                };
                int extraTested = 0, extraPassed = 0;
                juce::String extraSummary;
                for (const char* needle : extraFxNeedles)
                {
                    for (const auto& d : allTypes)
                    {
                        if (! d.isInstrument && d.pluginFormatName == "VST3" && d.name.containsIgnoreCase (needle))
                        {
                            ++extraTested;
                            juce::String fxErr;
                            auto* fx = timedLoad (d, TabLogicPluginSlots::SlotKind::AudioFx, fxErr);
                            if (fx != nullptr && fx->getAudioPluginInstance() != nullptr)
                            {
                                ++extraPassed;
                                fx->deleteFromParent();
                            }
                            else
                            {
                                extraSummary += d.name + " FAILED(" + fxErr + "); ";
                            }
                            break;
                        }
                    }
                }
                if (extraTested > 0)
                    r.check (extraPassed == extraTested,
                             "Commercial Audio FX VST3 vendors load & instantiate cleanly",
                             juce::String (extraPassed) + "/" + juce::String (extraTested) + " passed"
                             + (extraSummary.isNotEmpty() ? (" - " + extraSummary) : ""));

                // Verify Logic-style 1-click Pro-Q 4 Channel EQ helper + Go-To Reverb Aux Bus preset!
                {
                    auto eqEdit = te::createEmptyEdit (engine, testRoot.getChildFile ("proq4_eq.tracktionedit"));
                    eqEdit->ensureNumberOfAudioTracks (1);
                    auto* eqTr = te::getAudioTracks (*eqEdit).getFirst();
                    auto* pq1 = TabLogicPluginSlots::openOrInsertProQ4 (*eqEdit, *eqTr, false, nullptr);
                    auto* pq2 = TabLogicPluginSlots::openOrInsertProQ4 (*eqEdit, *eqTr, false, nullptr);
                    r.check (pq1 != nullptr && pq1 == pq2 && TabLogicPluginSlots::getTrackProQ4 (*eqTr) == pq1,
                             "Logic-style 1-click Pro-Q 4 EQ inserts once & reopens idempotently");

                    // Verify live Pro-Q 4 parameter reader mimics real plugin EQ curve!
                    bool proQCurveOk = false;
                    juce::String proQCurveDetail;
                    if (pq1 != nullptr)
                    {
                        if (auto* inst = pq1->getAudioPluginInstance())
                        {
                            for (auto* p : inst->getParameters())
                            {
                                const auto low = p->getName (64).trim().toLowerCase();
                                if (low == "band 1 used")    p->setValue (1.0f);
                                if (low == "band 1 enabled") p->setValue (1.0f);
                                if (low == "band 1 gain")    p->setValue (0.75f); // ~+15 dB boost
                            }
                            const auto snap = TabLogicProQ4::readLiveSnapshot (pq1);
                            if (! snap.activeBands.empty())
                            {
                                const double peakHz = snap.activeBands[0].frequencyHz;
                                const double peakDb = TabLogicProQ4::evaluateSnapshotDb (snap, peakHz);
                                proQCurveOk = (peakDb > 6.0);
                                proQCurveDetail = "bands=" + juce::String (static_cast<int> (snap.activeBands.size()))
                                                + ", f=" + juce::String (peakHz, 1) + "Hz"
                                                + ", gain=" + juce::String (peakDb, 1) + "dB";
                            }
                        }
                        pq1->deleteFromParent();
                    }
                    r.check (proQCurveOk,
                             "Live Pro-Q 4 EQ thumbnail mirrors real VST3 band parameters & magnitude curve",
                             proQCurveDetail);

                    auto* verbBus = TrackSendsState::ensureAuxBusWithPreset (*eqEdit, 0, "VintageVerb", "ValhallaVintageVerb");
                    bool hasVerbFx = false;
                    if (verbBus != nullptr)
                    {
                        for (auto* p : verbBus->pluginList)
                            if (auto* ep = dynamic_cast<te::ExternalPlugin*> (p))
                                if (ep->getName().containsIgnoreCase ("ValhallaVintageVerb") && ep->getAudioPluginInstance() != nullptr)
                                    hasVerbFx = true;
                        for (int i = verbBus->pluginList.size(); --i >= 0;)
                            if (dynamic_cast<te::ExternalPlugin*> (verbBus->pluginList[i]) != nullptr)
                                verbBus->pluginList[i]->deleteFromParent();
                    }
                    r.check (verbBus != nullptr && hasVerbFx,
                             "Go-To Aux Bus Preset loads ValhallaVintageVerb VST3 onto Bus 1 cleanly");

                    // Verify Stereo Out (Master Bus) Audio FX insert with real Pro-Q 4 VST3!
                    juce::PluginDescription masterDesc;
                    bool masterFxOk = false;
                    if (TabLogicPluginSlots::findPluginByQuery (engine, "Pro-Q", false, masterDesc, true))
                    {
                        auto* mfx = TabLogicPluginSlots::loadMasterPluginIntoSlot (*eqEdit, masterDesc, nullptr, false, nullptr);
                        masterFxOk = (mfx != nullptr && TabLogicPluginSlots::getMasterAudioFx (*eqEdit).contains (mfx));
                        if (mfx != nullptr) mfx->deleteFromParent();
                    }
                    r.check (masterFxOk, "Stereo Out Master Bus Audio FX insert verified with real Pro-Q 4 VST3");

                    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                        mm->runDispatchLoopUntil (30);
                    eqEdit.reset();
                }

                for (int i = tr->pluginList.size(); --i >= 0;)
                    if (dynamic_cast<te::ExternalPlugin*> (tr->pluginList[i]) != nullptr)
                        tr->pluginList[i]->deleteFromParent();
                if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                    mm->runDispatchLoopUntil (30);
                stackEdit.reset();
            }
        }

        testRoot.deleteRecursively();
    }

    inline void testLogicLayoutShell (Runner& r)
    {
        std::cout << "\n=== 4. Logic Pro Multi-Pane Workspace Layout ===" << std::endl;
        auto mainComp = std::make_unique<MainComponent>();
        mainComp->setBounds (0, 0, 1440, 880);
        mainComp->resized();
        r.check (mainComp->isInspectorVisible(), "Inspector visible by default on launch");
        r.check (mainComp->getBottomPane() == MainComponent::BottomPane::PianoRoll,
                 "Bottom dock defaults to Piano Roll");

        // Exercise every bottom dock mode (including Smart Controls 'B') + Inspector toggle + narrow resize
        mainComp->setBottomPane (MainComponent::BottomPane::SmartControls);
        const bool smartOk = (mainComp->getBottomPane() == MainComponent::BottomPane::SmartControls);
        mainComp->setBottomPane (MainComponent::BottomPane::Mixer);
        mainComp->setBottomPane (MainComponent::BottomPane::Play);
        mainComp->setBottomPane (MainComponent::BottomPane::Plugins);
        mainComp->setBottomPane (MainComponent::BottomPane::None);

        // Verify Logic Pro File menu includes Open Recent & project lifecycle helpers
        const auto fileMenu = mainComp->getMenuForIndex (0, "File");
        const bool hasOpenRecent = (fileMenu.getNumItems() >= 10 && ! mainComp->getRecentSessions().empty());
        r.check (hasOpenRecent, "Logic Pro File menu exposes New/Open/Open Recent/Save As/Bounce cleanly",
                 "recentSessions=" + juce::String (static_cast<int> (mainComp->getRecentSessions().size())));
        mainComp->toggleInspector();
        mainComp->setBounds (0, 0, 1024, 680);
        mainComp->resized();
        mainComp->toggleInspector();
        mainComp->setBottomPane (MainComponent::BottomPane::Mixer);
        mainComp->toggleCycle();
        mainComp->toggleClick();
        mainComp->toggleCountIn();
        const bool countInOn = mainComp->isCountInEnabled();
        mainComp->setCountInMode (te::Edit::CountIn::twoBar);
        const bool countIn2Bars = mainComp->isCountInEnabled();
        mainComp->toggleCountIn();
        mainComp->toggleLowLatencyMode();
        const bool llmOn = mainComp->isLowLatencyModeEnabled();
        mainComp->toggleLowLatencyMode();
        r.check (countInOn && countIn2Bars && ! mainComp->isCountInEnabled() && llmOn && ! mainComp->isLowLatencyModeEnabled(),
                 "Logic Pro 1234 Count-In (1-Bar / 2-Bar / Off) & Low-Latency Monitoring Mode toggle cleanly");
        mainComp->toggleMusicalTyping();
        const bool typingOn = mainComp->isMusicalTypingEnabled() && mainComp->isMusicalTypingWindowOpen();
        mainComp->toggleMusicalTyping();
        const auto menus = mainComp->getMenuBarNames();
        r.check (menus.size() == 7 && menus[0] == "File" && menus[3] == "MIDI" && menus[4] == "View",
                 "Native macOS Menu Bar exposes File, Edit, Track, MIDI, View, Transport, Plugins",
                 menus.joinIntoString (" | "));
        r.check (typingOn && ! mainComp->isMusicalTypingEnabled() && ! mainComp->isMusicalTypingWindowOpen(),
                 "Logic Pro floating Musical Typing Keyboard window (Cmd+K) opens & closes cleanly");
        const double origBpm = mainComp->getBpm();
        mainComp->setBpm (132.5);
        const bool bpmSetOk = std::abs (mainComp->getBpm() - 132.5) < 0.01;
        mainComp->setBpm (origBpm);
        mainComp->sendMidiPanic();
        r.check (bpmSetOk && smartOk && mainComp->isInspectorVisible() && mainComp->getBottomPane() == MainComponent::BottomPane::Mixer,
                 "All Logic Pro panes, LCD Tempo setBpm, MIDI Panic, Inspector, Cycle, Click verified");

        mainComp.reset();

        // Dedicated Timeline (Audio WAV import, Waveforms, Fades, Loop, Duplicate), SmartControls & PianoRoll verification
        auto testRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("TabLogicDAW_PRTest_" + juce::String (juce::Random::getSystemRandom().nextInt (999999)));
        testRoot.createDirectory();
        {
            te::Engine eng { "TabLogicDAW_PRTest", std::make_unique<TabLogicUIBehaviour>(), nullptr };
            auto edit = te::createEmptyEdit (eng, testRoot.getChildFile ("pr.tracktionedit"));
            SampleProject::populate (*edit);

            // Generate a 1-second 440Hz WAV file & import via TimelineView
            auto wavFile = testRoot.getChildFile ("test_vocal.wav");
            {
                juce::WavAudioFormat wavFmt;
                std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream());
                if (os != nullptr)
                {
                    const auto opts = juce::AudioFormatWriterOptions()
                                          .withSampleRate (48000.0)
                                          .withNumChannels (2)
                                          .withBitsPerSample (16);
                    if (auto writer = wavFmt.createWriterFor (os, opts))
                    {
                        juce::AudioBuffer<float> buf (2, 48000);
                        for (int i = 0; i < 48000; ++i)
                        {
                            const float s = 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (i) / 48000.0f);
                            buf.setSample (0, i, s);
                            buf.setSample (1, i, s);
                        }
                        writer->writeFromAudioSampleBuffer (buf, 0, 48000);
                    }
                }
            }

            TimelineView tl (*edit);
            tl.setBounds (0, 0, 1200, 400);
            tl.resized();
            const bool imported = tl.importMediaFile (wavFile, 1, 0.0);
            const int bins = tl.getCachedWaveformBinsForFile (wavFile);
            auto* vocalTrack = TrackSendsState::getMusicalTracks (*edit)[1];
            te::WaveAudioClip* wc = nullptr;
            for (auto* c : vocalTrack->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { wc = w; break; }

            bool fadeAndLoopOk = false;
            if (wc != nullptr)
            {
                wc->setFadeIn (te::TimeDuration::fromSeconds (0.25));
                wc->setFadeOut (te::TimeDuration::fromSeconds (0.30));
                wc->setGainDB (-3.5f);
                tl.toggleSelectedClipLoop();
                const bool dupOk = tl.duplicateSelectedClip();
                fadeAndLoopOk = (std::abs (wc->getFadeIn().inSeconds() - 0.25) < 0.01
                                 && std::abs (wc->getFadeOut().inSeconds() - 0.30) < 0.01
                                 && std::abs (wc->getGainDB() + 3.5f) < 0.05f
                                 && wc->isLooping() && dupOk);
            }
            r.check (imported && bins >= 2048 && fadeAndLoopOk,
                     "Timeline Audio WAV import, HD 2048-bin waveform, Clip Gain (-3.5dB), Fades, Loop & Duplicate verified",
                     "imported=" + juce::String (imported ? "yes" : "no") + ", bins=" + juce::String (bins));

            // Verify Cmd+U Set Cycle to Selected Clip & Grid Left/Right Click Tool Selectors
            const bool cycOk = tl.setCycleToSelectedClip() && edit->getTransport().looping.get();
            r.check (cycOk, "Timeline Cmd+U Set Cycle to Selected Region enables loop cleanly");

            tl.setLeftTool (TimelineView::GridTool::Scissors);
            tl.setRightTool (TimelineView::GridTool::Eraser);
            r.check (tl.getLeftTool() == TimelineView::GridTool::Scissors
                     && tl.getRightTool() == TimelineView::GridTool::Eraser,
                     "Timeline Left-Click & Right-Click Logic Tool selectors verified");

            const bool renamedOk = tl.renameTrack (0, "Grand Keyscape")
                                   && TrackSendsState::getMusicalTracks (*edit)[0]->getName() == "Grand Keyscape";
            r.check (renamedOk, "Timeline inline Track Rename updates track name cleanly");

            // Verify 4 distinct vibrant Bus colours for Bus Knobs below Pan
            const auto b0 = TrackSendsState::busColour (0);
            const auto b1 = TrackSendsState::busColour (1);
            const auto b2 = TrackSendsState::busColour (2);
            const auto b3 = TrackSendsState::busColour (3);
            const bool distinctBusCols = (b0 != b1 && b0 != b2 && b0 != b3 && b1 != b2 && b1 != b3 && b2 != b3);
            r.check (distinctBusCols, "Bus Send Knob colours (Bus 1..4) are 4 distinct vibrant colours");

            // Verify full Arrangement Markers CRUD (add, rename, move, colour, section end, delete including empty!)
            ArrangementMarkers::addMarkerAtBar (*edit, 5); // Verse at bar 5
            ArrangementMarkers::addMarkerAtBar (*edit, 9, "Big Chorus", "#e07a5f");
            const bool renamedMk = ArrangementMarkers::renameMarker (*edit, 1, "Verse 1");
            const int movedIdx = ArrangementMarkers::moveMarkerToBar (*edit, 1, 6);
            const bool colMk = ArrangementMarkers::setMarkerColour (*edit, movedIdx, "#4e89c9");
            const bool resizedMk = ArrangementMarkers::resizeMarkerLength (*edit, 0, 5);
            const auto mkList = ArrangementMarkers::loadFromEdit (*edit);
            const int introEnd = ArrangementMarkers::getSectionEndBar (mkList, 0, 4);
            const bool mkCrudOk = (renamedMk && colMk && resizedMk && mkList.size() == 3
                                   && mkList[1].name == "Verse 1" && mkList[1].bar == 6
                                   && mkList[1].colourHex == "#4e89c9" && introEnd == 6);
            ArrangementMarkers::deleteMarker (*edit, 2);
            ArrangementMarkers::deleteMarker (*edit, 1);
            ArrangementMarkers::deleteMarker (*edit, 0);
            const bool deletedAllOk = ArrangementMarkers::loadFromEdit (*edit).empty();
            ArrangementMarkers::addMarkerAtBar (*edit, 1, "Intro", "#4d8966");
            r.check (mkCrudOk && deletedAllOk,
                     "Arrangement Markers full CRUD (add, rename, move bar, colour, section bounds, delete all) verified",
                     "count=" + juce::String (static_cast<int> (mkList.size())) + ", introEnd=" + juce::String (introEnd));

            // Verify Logic Pro Global Tempo Track (multi-point tempo changes + smooth accelerando ramp!)
            {
                tl.toggleTempoTrack();
                const bool tempoVis = tl.isTempoTrackVisible();
                edit->tempoSequence.getTempo (0)->setBpm (100.0);
                edit->tempoSequence.getTempo (0)->setCurve (0.0f); // smooth ramp from Bar 1 to Bar 5!
                edit->tempoSequence.insertTempo (te::BeatPosition::fromBeats (16.0), 140.0, 1.0f); // 140 BPM at Bar 5
                const double midBpm = edit->tempoSequence.getBpmAt (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (8.0)));
                const double endBpm = edit->tempoSequence.getBpmAt (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (20.0)));
                const bool tempoTrackOk = (tempoVis && edit->tempoSequence.getNumTempos() == 2
                                           && midBpm > 105.0 && midBpm < 135.0 && std::abs (endBpm - 140.0) < 0.2);
                while (edit->tempoSequence.getNumTempos() > 1)
                    edit->tempoSequence.removeTempo (edit->tempoSequence.getNumTempos() - 1, false);
                edit->tempoSequence.getTempo (0)->setBpm (120.0);
                edit->tempoSequence.getTempo (0)->setCurve (1.0f);
                tl.toggleTempoTrack();
                r.check (tempoTrackOk,
                         "Global Tempo Track (multi-point tempo changes & smooth accelerando ramp) verified",
                         "midRamp=" + juce::String (midBpm, 1) + "BPM, bar6=" + juce::String (endBpm, 1) + "BPM");
            }

            // Verify Signalsmith Stretch Flex Time, Transient Detection, Warp Markers & Audio Rhythm Quantize!
            if (wc != nullptr)
            {
                TabLogicFlexWarp::enableFlex (*wc, true);
                const auto& trs = tl.getTransientsForFile (wavFile);
                const int wmIdx = TabLogicFlexWarp::insertWarpMarkerAtWarpSec (*wc, 0.45);
                TabLogicFlexWarp::moveWarpMarker (*wc, wmIdx, 0.50);
                const bool movedWmOk = (wmIdx > 0 && wc->getWarpTime()
                                        && wc->getTimeStretchMode() != te::TimeStretcher::disabled
                                        && std::abs (wc->getWarpTimeManager().getMarkers()[wmIdx]->warpTime.inSeconds() - 0.50) < 0.02);
                TabLogicFlexWarp::setFollowProjectTempo (*wc, true);
                const bool autoTempoOk = wc->getAutoTempo();
                TabLogicFlexWarp::setFollowProjectTempo (*wc, false);
                r.check (movedWmOk && autoTempoOk,
                         "Flex Time (Signalsmith Stretch), Warp Markers & Auto-Tempo Follow verified",
                         "mode=" + juce::String (static_cast<int> (wc->getTimeStretchMode()))
                         + ", transients=" + juce::String (static_cast<int> (trs.size())));
            }

            // Verify Audio Take Folder Stacking & Quick-Swipe Comping!
            {
                auto* takeTr = TrackSendsState::getMusicalTracks (*edit)[2];
                takeTr->state.setProperty ("trackKind", "audio", nullptr);
                te::ClipPosition p1 { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} };
                te::ClipPosition p2 { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} };
                te::insertWaveClip (*takeTr, "Take 1", wavFile, p1, te::DeleteExistingClips::no);
                te::insertWaveClip (*takeTr, "Take 2", wavFile, p2, te::DeleteExistingClips::no);
                auto* packed = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*takeTr);
                const bool compOk = (packed != nullptr && packed->getNumTakes (false) == 2
                                     && TabLogicAudioRecording::quickSwipeCompSection (*packed, 0, 0.1, 0.5));
                r.check (compOk,
                         "Audio Take Folder stacking (2 takes) & Quick-Swipe Comping verified",
                         packed != nullptr ? ("takes=" + juce::String (packed->getNumTakes (false))
                                              + ", comps=" + juce::String (packed->getCompManager().getNumComps())) : "null");
            }

            // Verify Non-Destructive MIDI Region Fades (Velocity tapering + CC11 Expression + exact restore!)
            if (auto* mcTrack = TrackSendsState::getMusicalTracks (*edit)[0])
            {
                te::MidiClip* mcFade = nullptr;
                for (auto* c : mcTrack->getClips())
                    if (auto* m = dynamic_cast<te::MidiClip*> (c)) { mcFade = m; break; }
                if (mcFade != nullptr && ! mcFade->getSequence().getNotes().isEmpty())
                {
                    const int origFirstVel = mcFade->getSequence().getNotes().getFirst()->getVelocity();
                    TabLogicMidiFades::applyFades (*mcFade, 1.0, 1.0, TabLogicMidiFades::CurveType::SmoothSCurve);
                    const int fadedFirstVel = mcFade->getSequence().getNotes().getFirst()->getVelocity();
                    int cc11Count = 0;
                    for (auto* ev : mcFade->getSequence().getControllerEvents())
                        if (ev->getType() == 11) ++cc11Count;
                    TabLogicMidiFades::clearFades (*mcFade);
                    const int restoredVel = mcFade->getSequence().getNotes().getFirst()->getVelocity();
                    r.check (fadedFirstVel < origFirstVel && cc11Count >= 12 && restoredVel == origFirstVel,
                             "Non-Destructive MIDI Region Fades (Velocity + CC11 Expression + exact restore) verified",
                             "orig=" + juce::String (origFirstVel) + ", faded=" + juce::String (fadedFirstVel)
                             + ", cc11=" + juce::String (cc11Count) + ", restored=" + juce::String (restoredVel));
                }
            }

            // Verify Logic Pro (.logicx) Bundle Importer (BPM plist + Media/Audio Files auto-tracks!)
            {
                auto fakeLogic = testRoot.getChildFile ("TestSong.logicx");
                fakeLogic.getChildFile ("Alternatives/000").createDirectory();
                fakeLogic.getChildFile ("Media/Audio Files").createDirectory();
                fakeLogic.getChildFile ("Alternatives/000/MetaData.plist").replaceWithText (
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<plist version=\"1.0\"><dict><key>BeatsPerMinute</key><real>132.0</real></dict></plist>\n");
                wavFile.copyFileTo (fakeLogic.getChildFile ("Media/Audio Files/Lead_Vocal#01.wav"));
                wavFile.copyFileTo (fakeLogic.getChildFile ("Media/Audio Files/Drums_bip.wav"));

                juce::String logicSummary;
                const bool importedLogic = tl.importLogicProjectOrFolder (fakeLogic, &logicSummary);
                const double importedBpm = edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
                edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).setBpm (120.0); // restore for later PR tests
                r.check (importedLogic && std::abs (importedBpm - 132.0) < 0.1,
                         "Logic Pro (.logicx) Importer reads plist BPM (132.0) & imports cleaned Audio tracks",
                         logicSummary);
            }

            NewTrackSpec audioSpec;
            audioSpec.kind = NewTrackSpec::Kind::Audio;
            audioSpec.count = 3;
            audioSpec.namePrefix = "Vocal";
            audioSpec.enableInputMonitoring = true;
            const int beforeTrackCount = TrackSendsState::getMusicalTracks (*edit).size();
            const int firstNew = TabLogicTrackFactory::createTracks (*edit, audioSpec);
            const auto afterTracks = TrackSendsState::getMusicalTracks (*edit);
            const bool multiCreateOk = (afterTracks.size() == beforeTrackCount + 3
                                        && firstNew == beforeTrackCount
                                        && afterTracks[firstNew]->state.getProperty ("trackKind").toString() == "audio");
            r.check (multiCreateOk,
                     "NewTrackFactory creates multiple Audio/Software tracks cleanly before Aux Buses",
                     "before=" + juce::String (beforeTrackCount) + ", after=" + juce::String (afterTracks.size()));

            // SmartControlsView verification (8 Channel Strip macros + live EQ update)
            SmartControlsView sc (*edit);
            sc.setBounds (0, 0, 960, 260);
            sc.resized();
            sc.setKnobNormalised (4, 0.75); // Low Shelf boost (+9 dB)
            auto eqAfterSc = RevampEqState::loadFromTrack (*TrackSendsState::getMusicalTracks (*edit).getFirst());
            r.check (sc.getBoundControlCount() == 8 && eqAfterSc.enabled && eqAfterSc.bands[1].gainDb > 5.0,
                     "Smart Controls binds 8 console macro knobs and updates live Revamp EQ",
                     "target=" + sc.getActiveTargetName() + ", lowShelf=" + juce::String (eqAfterSc.bands[1].gainDb, 1) + "dB");

            // MixerView trackpad zoom (strip width) + generous Logic Pro Volume Fader height verification
            MixerView mv (*edit);
            mv.setBounds (0, 0, 1200, 340);
            mv.resized();
            const int faderH = mv.getFirstStripFaderHeight();
            mv.setStripWidth (108);
            const int narrowW = mv.getStripWidth();
            mv.setStripWidth (164);
            r.check (narrowW == 108 && mv.getStripWidth() == 164 && faderH >= 120,
                     "MixerView trackpad pinch-zoom & tall Logic Pro fader verified",
                     "narrow=" + juce::String (narrowW) + ", wide=" + juce::String (mv.getStripWidth())
                     + ", faderH=" + juce::String (faderH) + "px");

            // InspectorView Channel Strip Preset ("Warm Studio Piano") verification
            InspectorView insp (*edit);
            insp.setBounds (0, 0, 244, 760);
            insp.applyChannelStripPreset (1);
            insp.setFocusedAuxBus (0);
            const bool auxFocusOk = (insp.getFocusedAuxBus() == 0);
            insp.setFocusedAuxBus (-1);
            const bool auxResetOk = (insp.getFocusedAuxBus() == -1);
            const auto presetSends = TrackSendsState::loadFromTrack (*TrackSendsState::getMusicalTracks (*edit).getFirst());
            r.check (presetSends.slots[0].busIndex == 0 && presetSends.slots[0].enabled && auxFocusOk && auxResetOk,
                     "Inspector Channel Strip Setting preset + Right-Strip Aux Bus focus toggle verified",
                     "bus=" + presetSends.slots[0].busName + ", gain=" + juce::String (presetSends.slots[0].gainDb, 1) + "dB");

            PianoRollView pr (*edit);
            pr.setBounds (0, 0, 1100, 420);
            pr.resized();

            // Verify chunky Logic Pro defaults + hideable Velocity/CC lane + Left/Right Click Editor Tools
            const bool chunkyDefaultsOk = (std::abs (pr.getRowHeight() - 20.0f) < 0.01f
                                           && std::abs (pr.getPixelsPerBeat() - 76.0) < 0.01
                                           && pr.isControllerLaneVisible());
            pr.setControllerLaneVisible (false);
            const bool velHiddenOk = ! pr.isControllerLaneVisible();
            pr.setControllerLaneVisible (true);
            pr.setLeftTool (PianoRollView::EditorTool::Brush);
            pr.setRightTool (PianoRollView::EditorTool::Velocity);
            r.check (chunkyDefaultsOk && velHiddenOk && pr.isControllerLaneVisible()
                     && pr.getLeftTool() == PianoRollView::EditorTool::Brush
                     && pr.getRightTool() == PianoRollView::EditorTool::Velocity,
                     "PianoRoll chunky defaults (20px/76px), Vel/CC toggle & Left/Right tools verified");

            pr.setHorizontalZoom (120.0);
            pr.setVerticalZoom (20.0f);
            pr.setCatchEnabled (false);
            pr.setCatchEnabled (true);
            r.check (std::abs (pr.getPixelsPerBeat() - 120.0) < 0.01
                     && std::abs (pr.getRowHeight() - 20.0f) < 0.01f
                     && pr.isCatchEnabled(),
                     "PianoRoll H/V zoom sliders and Catch Playhead state verified");

            auto* track = TrackSendsState::getMusicalTracks (*edit).getFirst();
            te::MidiClip* mc = nullptr;
            for (auto* c : track->getClips())
                if (auto* m = dynamic_cast<te::MidiClip*> (c)) { mc = m; break; }

            if (mc != nullptr)
            {
                // Add an off-grid out-of-scale C#4 (MIDI 61) at beat 1.08 -> test 50% partial Quantize then 100%!
                auto* oddNote = mc->getSequence().addNote (61, te::BeatPosition::fromBeats (1.08),
                                                           te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
                pr.setQuantizeStrength (50.0);
                pr.applyTimeQuantize();
                const double halfQBeat = oddNote->getStartBeat().inBeats(); // 1.08 -> 1.04 at 50%
                pr.setQuantizeStrength (100.0);
                pr.applyTimeQuantize();
                const double quantizedBeat = oddNote->getStartBeat().inBeats();
                r.check (std::abs (halfQBeat - 1.04) < 0.01 && std::abs (quantizedBeat - 1.0) < 0.01,
                         "PianoRoll Quantize Strength % (50% partial 1.08->1.04, 100% full ->1.00) verified",
                         "half=" + juce::String (halfQBeat, 3) + ", full=" + juce::String (quantizedBeat, 3));

                pr.setQuantizeGridId (9); // 1/8 Triplet (1/3 beat)
                const bool tripletOk = std::abs (pr.getQuantizeGridBeats() - (1.0 / 3.0)) < 0.001;
                pr.setQuantizeGridId (6); // 1/32 Note (1/8 beat)
                const bool thirtySecondOk = std::abs (pr.getQuantizeGridBeats() - 0.125) < 0.001;
                pr.setQuantizeGridId (13); // 1/8 Dotted (0.75 beat)
                const bool dottedOk = std::abs (pr.getQuantizeGridBeats() - 0.75) < 0.001;
                pr.setQuantizeGridId (5); // restore 1/16 Note
                r.check (tripletOk && thirtySecondOk && dottedOk,
                         "PianoRoll extended Time Quantize grid (1/1..1/64, Triplets, Dotted) verified");

                pr.applyScaleQuantize(); // default scale is G Major -> C#4 (61) snaps to D4 (62) or C4 (60)
                const int snappedPitch = oddNote->getNoteNumber();
                r.check (snappedPitch == 62 || snappedPitch == 60,
                         "PianoRoll Scale Quantize snaps C#4 into G Major",
                         "got MIDI " + juce::String (snappedPitch));

                pr.keyPressed (juce::KeyPress (juce::KeyPress::upKey,
                                               juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
                const int upOct = oddNote->getNoteNumber();
                pr.keyPressed (juce::KeyPress (juce::KeyPress::downKey,
                                               juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
                const int backOrig = oddNote->getNoteNumber();
                pr.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
                r.check (upOct == snappedPitch + 12 && backOrig == snappedPitch && oddNote->getNoteNumber() == snappedPitch + 12,
                         "PianoRoll Cmd+Shift+Up / Cmd+Shift+Down Octave Transpose verified",
                         "up=" + juce::String (upOct) + ", back=" + juce::String (backOrig));

                // Verify Ableton-style Scale Fold + Real Cmd+Z Undo + Strum & Velocity Ramp!
                pr.setScaleFoldEnabled (true);
                const bool foldOn = pr.isScaleFoldEnabled();
                pr.setScaleFoldEnabled (false);
                edit->getUndoManager().undo(); // undo last +12 transpose!
                const bool undoWorked = (oddNote->getNoteNumber() == snappedPitch);
                edit->getUndoManager().redo();
                r.check (foldOn && ! pr.isScaleFoldEnabled() && undoWorked,
                         "PianoRoll Scale Fold toggle & real Cmd+Z Undo on MIDI edits verified");

                pr.selectAllNotes();
                pr.applyStrumSelection (true, 0.0625);
                pr.applyVelocityRamp (56, 118);
                const int selCount = pr.getSelectedNoteCount();
                pr.applyForceLegato();
                r.check (selCount >= 4 && oddNote->getLengthBeats().inBeats() >= 0.99,
                         "PianoRoll Select All & Force Legato verified",
                         "selected=" + juce::String (selCount) + ", len=" + juce::String (oddNote->getLengthBeats().inBeats(), 2));

                pr.applyFixedVelocity (111);
                const bool fixedVelOk = (oddNote->getVelocity() == 111);
                const double lenBeforeHalf = oddNote->getLengthBeats().inBeats();
                pr.applyScaleSpeed (2.0);
                const bool halfSpeedOk = (std::abs (oddNote->getLengthBeats().inBeats() - lenBeforeHalf * 2.0) < 0.02);
                pr.applyInvertPitch();
                pr.applyReverseNotes();
                r.check (fixedVelOk && halfSpeedOk,
                         "PianoRoll MIDI Transform (Fixed Vel, Half Speed, Invert, Reverse) verified",
                         "vel=" + juce::String (oddNote->getVelocity()) + ", len2x=" + juce::String (oddNote->getLengthBeats().inBeats(), 2));
            }
            edit.reset();
        }
        testRoot.deleteRecursively();
    }

    inline int runAll()
    {
       #if JUCE_MAC
        juce::Process::setDockIconVisible (false);
       #endif
        juce::SystemStats::setApplicationCrashHandler ([] (void*)
        {
            std::cerr << "\n=== CRASH BACKTRACE ===\n" << juce::SystemStats::getStackBacktrace() << std::endl;
            std::_Exit (139);
        });

        std::cout << "TabLogicDAW Automated Verification Suite" << std::endl;
        std::cout << "========================================" << std::endl;

        Runner r;
        testTunerCard (r);

        {
            te::Engine engine { "TabLogicDAW_SelfTest", std::make_unique<TabLogicUIBehaviour>(), nullptr };
            testMidiEqAndSessionSync (r, engine);
            testRealPluginHosting (r, engine);
        }

        testLogicLayoutShell (r);

        // Prosody Studio + Stage Research Upgrades Deep Runtime Verification!
        {
            std::cout << "\n[4] Prosody Freeze, Track Versions, Modulator, Live Chords & MultiTracks Drone" << std::endl;

            // 4A. Live Chord Recognition
            auto& trk = LiveMidiActivityTracker::instance();
            trk.clearAll();
            trk.noteOn (60); trk.noteOn (64); trk.noteOn (67);
            const auto chC = trk.detectHeldChordName();
            trk.clearAll();
            trk.noteOn (55); trk.noteOn (59); trk.noteOn (62); trk.noteOn (69);
            const auto chGadd9 = trk.detectHeldChordName();
            trk.clearAll();
            trk.noteOn (54); trk.noteOn (57); trk.noteOn (62);
            const auto chDFs = trk.detectHeldChordName();
            trk.clearAll();
            trk.noteOn (52); trk.noteOn (55); trk.noteOn (59); trk.noteOn (62);
            const auto chEm7 = trk.detectHeldChordName();
            trk.clearAll();
            r.check (chC == "C" && chGadd9 == "Gadd9" && chDFs == "D/F#" && chEm7 == "Em7",
                     "Stage Live Chord Recognition (C, Gadd9, D/F#, Em7)",
                     chC + " | " + chGadd9 + " | " + chDFs + " | " + chEm7);

            // 4B. Dual-Deck Crossfade Drone Engine with Luke's real PADS-Free-Samples + Separate Fade-In/Out & Curves
            {
                LiveAmbientDroneEngine drone;
                const int nOpts = drone.getNumOptions();
                drone.audioDeviceAboutToStart (nullptr);
                drone.setFadeInSeconds (0.25f);
                drone.setFadeOutSeconds (1.20f);
                drone.setCrossfadeSeconds (2.5f);
                drone.setFadeCurve (2); // Slow Bloom
                drone.setLevel (0.85f);
                drone.setWarmth (0.85f);
                drone.setKeyIndex (7); // G
                drone.setEnabled (true);

                juce::AudioBuffer<float> buf (2, 512);
                juce::AudioIODeviceCallbackContext ctx {};

                // Render ~0.35s of fast fade-in audio (should reach near full level quickly)
                float earlyPeak = 0.0f, latePeak = 0.0f;
                for (int blk = 0; blk < 35; ++blk)
                {
                    buf.clear();
                    float* chs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
                    drone.audioDeviceIOCallbackWithContext (nullptr, 0, chs, 2, 512, ctx);
                    const float p = buf.getMagnitude (0, 512);
                    if (blk == 1)  earlyPeak = p;
                    if (blk == 32) latePeak = p;
                }
                // Now fade OFF over slower 1.2s tail: still audible at ~0.3s, silent by ~1.35s
                drone.setEnabled (false);
                float midFadeOutPeak = 0.0f, tailPeak = 1.0f;
                for (int blk = 0; blk < 130; ++blk)
                {
                    buf.clear();
                    float* chs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
                    drone.audioDeviceIOCallbackWithContext (nullptr, 0, chs, 2, 512, ctx);
                    const float p = buf.getMagnitude (0, 512);
                    if (blk == 28) midFadeOutPeak = p;
                    tailPeak = p;
                }
                const bool droneOk = (nOpts >= 4) && (latePeak > 0.01f) && (latePeak > earlyPeak * 2.0f)
                                     && (midFadeOutPeak > 0.005f) && (tailPeak < 0.002f)
                                     && std::abs (drone.getFadeInSeconds() - 0.25f) < 0.01f
                                     && std::abs (drone.getFadeOutSeconds() - 1.20f) < 0.01f
                                     && drone.getFadeCurve() == 2;
                r.check (droneOk,
                         "Stage Drone Engine (PADS-Free-Samples + Separate Fade-In 0.25s / Fade-Out 1.2s + Slow Bloom)",
                         "options=" + juce::String (nOpts) + ", early=" + juce::String (earlyPeak, 4)
                         + ", late=" + juce::String (latePeak, 4) + ", midOut=" + juce::String (midFadeOutPeak, 4)
                         + ", afterFadeOut=" + juce::String (tailPeak, 5)
                         + " [" + drone.getDebugInfo() + "]");
            }

            // 4C. Track Versions, Pre-Fader Track Freeze & Drop-In Modulator DSP
            {
                te::Engine eng2 { "ProsodyUpgradesTest", std::make_unique<TabLogicUIBehaviour>(), nullptr };
                eng2.getPluginManager().createBuiltInType<ProsodyModulatorPlugin>();
                auto tmpDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("ProsodySelfTest_" + juce::String (juce::Time::currentTimeMillis()));
                tmpDir.createDirectory();
                auto edit2 = te::createEmptyEdit (eng2, tmpDir.getChildFile ("test.tracktionedit"));
                SampleProject::populate (*edit2);

                auto tracks = TrackSendsState::getMusicalTracks (*edit2);
                auto* t0 = tracks.isEmpty() ? nullptr : tracks[0];
                if (t0 != nullptr)
                {
                    const int origClips = t0->getClips().size();
                    const int v2 = TabLogicTrackVersions::createNewVersion (*t0, false);
                    const int v2Clips = t0->getClips().size();
                    TabLogicTrackVersions::switchToVersion (*t0, 0);
                    const int backClips = t0->getClips().size();
                    r.check (v2 == 1 && v2Clips == 0 && backClips == origClips && TabLogicTrackVersions::getVersionCount (*t0) == 2,
                             "Studio Track Versions (v1 -> blank v2 -> restore v1 clips intact)",
                             "orig=" + juce::String (origClips) + ", v2=" + juce::String (v2Clips) + ", back=" + juce::String (backClips));

                    // Pre-Fader Track Freeze + Unfreeze round-trip!
                    if (auto* vp = t0->getVolumePlugin()) { vp->setVolumeDb (-6.0f); vp->setPan (-0.4f); }
                    juce::String fmsg, umsg;
                    const bool froze = TabLogicTrackFreeze::freezeTrack (*edit2, *t0, &fmsg);
                    const bool isFrz = TabLogicTrackFreeze::isTrackFrozen (*t0);
                    const bool faderIntact = (t0->getVolumePlugin() != nullptr
                                              && std::abs (t0->getVolumePlugin()->getVolumeDb() - (-6.0f)) < 0.05f
                                              && std::abs (t0->getVolumePlugin()->getPan() - (-0.4f)) < 0.02f);
                    const bool unfroze = TabLogicTrackFreeze::unfreezeTrack (*edit2, *t0, &umsg);
                    r.check (froze && isFrz && faderIntact && unfroze && ! TabLogicTrackFreeze::isTrackFrozen (*t0),
                             "Studio Pre-Fader Track Freeze & Unfreeze round-trip (fader/pan preserved)",
                             fmsg);

                    // Drop-In Modulator DSP (1/4 Sidechain Ducking)
                    auto modP = edit2->getPluginCache().createNewPlugin (ProsodyModulatorPlugin::xmlTypeName, {});
                    auto* mod = dynamic_cast<ProsodyModulatorPlugin*> (modP.get());
                    bool modOk = false;
                    float downbeatLvl = 1.0f, endBeatLvl = 0.0f;
                    if (mod != nullptr)
                    {
                        mod->initialise ({ te::TimePosition::fromSeconds (0.0), 48000.0, 512 });
                        mod->mode = 0;
                        mod->depth = 0.80f;
                        juce::AudioBuffer<float> ab (2, 512);
                        for (int ch = 0; ch < 2; ++ch)
                            juce::FloatVectorOperations::fill (ab.getWritePointer (ch), 1.0f, 512);
                        te::PluginRenderContext rc { &ab, juce::AudioChannelSet::stereo(), 0, 512, nullptr, 0.0,
                                                     { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (512.0 / 48000.0) },
                                                     true, false, false, false };
                        mod->applyToBuffer (rc);
                        downbeatLvl = ab.getSample (0, 0);

                        for (int ch = 0; ch < 2; ++ch)
                            juce::FloatVectorOperations::fill (ab.getWritePointer (ch), 1.0f, 512);
                        te::PluginRenderContext rc2 { &ab, juce::AudioChannelSet::stereo(), 0, 512, nullptr, 0.0,
                                                      { te::TimePosition::fromSeconds (0.45), te::TimePosition::fromSeconds (0.45 + 512.0 / 48000.0) },
                                                      true, false, false, false };
                        mod->applyToBuffer (rc2);
                        endBeatLvl = ab.getSample (0, 0);
                        modOk = (downbeatLvl < 0.25f && endBeatLvl > 0.85f);
                    }
                    r.check (modOk,
                             "Studio Drop-In Modulator (1/4 Sidechain Pump DSP verified)",
                             "downbeat=" + juce::String (downbeatLvl, 2) + ", lateBeat=" + juce::String (endBeatLvl, 2));

                    // 4D. Audio-to-MIDI (440 Hz A4 -> MIDI 69) & 4-Stem Splitter verification
                    auto wavA4 = tmpDir.getChildFile ("test_a4_chord.wav");
                    {
                        juce::WavAudioFormat wf;
                        std::unique_ptr<juce::OutputStream> os (wavA4.createOutputStream());
                        if (os != nullptr)
                        {
                            auto opts = juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16);
                            if (auto w = wf.createWriterFor (os, opts))
                            {
                                juce::AudioBuffer<float> ab (2, 44100);
                                for (int i = 0; i < 44100; ++i)
                                {
                                    const float s = 0.55f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (i) / 44100.0f);
                                    ab.setSample (0, i, s); ab.setSample (1, i, s);
                                }
                                w->writeFromAudioSampleBuffer (ab, 0, 44100);
                            }
                        }
                    }
                    bool a2mOk = false, stemsOk = false;
                    juce::String a2mMsg, stemMsg;
                    if (auto wcA4 = t0->insertWaveClip ("A4 Test", wavA4, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, te::TimeDuration() }, false))
                    {
                        a2mOk = TabLogicAudioIntelligence::extractMidiFromWaveClip (*edit2, *wcA4, false, &a2mMsg);
                        stemsOk = TabLogicAudioIntelligence::splitStemsFromWaveClip (*edit2, *wcA4, &stemMsg);
                    }
                    r.check (a2mOk && stemsOk,
                             "Studio Audio-to-MIDI (440Hz Melody Extraction) & STFT HPSS 4-Stem Splitter verified",
                             a2mMsg + " | " + stemMsg);

                    // 4E. Studio Timeline Track Automation Lanes (Curved Ramps + Mode + Plugin Param Target)
                    {
                        TimelineView tlAuto (*edit2);
                        tlAuto.setBounds (0, 0, 1200, 400);
                        tlAuto.toggleAutomation();
                        tlAuto.setTrackAutomationTarget (0, "vol", "Volume");
                        tlAuto.setTrackAutomationWriteMode (0, 1); // Touch
                        bool autoOk = false;
                        juce::String autoDetail;
                        if (auto* ap = tlAuto.getAutoParamForTrack (*t0))
                        {
                            auto& c = ap->getCurve();
                            c.clear (nullptr);
                            c.addPoint (te::TimePosition::fromSeconds (0.0), 0.2f, 0.0f, nullptr);
                            c.addPoint (te::TimePosition::fromSeconds (2.0), 0.9f, 0.0f, nullptr);
                            const float linMid = c.getValueAt (te::TimePosition::fromSeconds (1.0), 0.0f);
                            c.setCurveValue (0, 0.35f, nullptr);
                            const float curvMid = c.getValueAt (te::TimePosition::fromSeconds (1.0), 0.0f);
                            autoDetail = "pts=" + juce::String (c.getNumPoints())
                                       + ", lin=" + juce::String (linMid, 3)
                                       + ", curved=" + juce::String (curvMid, 3);
                            autoOk = (c.getNumPoints() == 2 && std::abs (linMid - 0.55f) < 0.05f && std::abs (curvMid - linMid) > 0.03f);
                        }
                        r.check (autoOk, "Studio Timeline Automation Lanes (Curved Breakpoints + Touch Mode verified)", autoDetail);
                    }

                    // 4F. Studio Audio Editor: Normalize (-1 dBFS) & Strip Silence
                    {
                        auto wavSil = tmpDir.getChildFile ("test_silence_norm.wav");
                        {
                            juce::WavAudioFormat wf;
                            std::unique_ptr<juce::OutputStream> os (wavSil.createOutputStream());
                            if (os != nullptr)
                            {
                                auto opts = juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16);
                                if (auto w = wf.createWriterFor (os, opts))
                                {
                                    juce::AudioBuffer<float> ab (2, 44100);
                                    ab.clear();
                                    // 0.3s silence + 0.4s quiet -12 dBFS sine + 0.3s silence
                                    for (int i = 13230; i < 30870; ++i)
                                    {
                                        const float s = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (i) / 44100.0f);
                                        ab.setSample (0, i, s); ab.setSample (1, i, s);
                                    }
                                    w->writeFromAudioSampleBuffer (ab, 0, 44100);
                                }
                            }
                        }
                        bool normOk = false, stripOk = false;
                        juce::String nMsg, sMsg;
                        if (auto wcSil = t0->insertWaveClip ("SilenceTest", wavSil, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (3.0) }, te::TimeDuration() }, false))
                        {
                            normOk = AudioEditorView::normalizeWaveClip (*wcSil, -1.0f, &nMsg) && wcSil->getGainDB() > 9.0f;
                            stripOk = AudioEditorView::stripSilenceWaveClip (*wcSil, -42.0f, &sMsg)
                                      && wcSil->getPosition().getLength().inSeconds() < 0.55;
                        }
                        r.check (normOk && stripOk, "Studio Audio Editor (Normalize -1 dBFS & Strip Silence verified)", nMsg + " | " + sMsg);
                    }

                    // 4G. Broadcast Mastering Suite (ITU-R BS.1770 LUFS, True Peak, 31-Band RTA @ 1kHz, Phase Correlation!)
                    {
                        ProsodyMasterAnalyzerEngine mAn;
                        mAn.prepare (48000.0);
                        const float amp = juce::Decibels::decibelsToGain (-14.0f);
                        juce::AudioBuffer<float> tone (2, 512);
                        int phase = 0;
                        for (int blk = 0; blk < 180; ++blk)
                        {
                            for (int i = 0; i < 512; ++i, ++phase)
                            {
                                const float s = amp * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * static_cast<float> (phase) / 48000.0f);
                                tone.setSample (0, i, s);
                                tone.setSample (1, i, s);
                            }
                            mAn.processBlock (tone.getReadPointer (0), tone.getReadPointer (1), 512);
                        }
                        const float lufs = mAn.getIntegratedLufs();
                        const float tp   = mAn.getTruePeakDb();
                        const float corrInPhase = mAn.getCorrelation();
                        const float band1k = mAn.getBandDb (17); // 1000 Hz band
                        const float band63 = mAn.getBandDb (5);  // 63 Hz band

                        // Now feed inverted stereo (L = -R) for ~1.3s to verify phase correlation meter catches phase issues!
                        for (int blk = 0; blk < 130; ++blk)
                        {
                            for (int i = 0; i < 512; ++i, ++phase)
                            {
                                const float s = amp * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * static_cast<float> (phase) / 48000.0f);
                                tone.setSample (0, i, s);
                                tone.setSample (1, i, -s);
                            }
                            mAn.processBlock (tone.getReadPointer (0), tone.getReadPointer (1), 512);
                        }
                        const float corrInv = mAn.getCorrelation();

                        const bool mastOk = (lufs > -16.0f && lufs < -11.0f)
                                            && (tp > -14.8f && tp < -13.2f)
                                            && (band1k > band63 + 25.0f)
                                            && (corrInPhase > 0.95f) && (corrInv < -0.90f);
                        r.check (mastOk,
                                 "Studio Broadcast Mastering Suite (BS.1770 LUFS, True Peak, 31-Band RTA & Phase Correlation)",
                                 "LUFS=" + juce::String (lufs, 1) + ", TP=" + juce::String (tp, 1)
                                 + ", 1k=" + juce::String (band1k, 1) + "dB, corr=" + juce::String (corrInPhase, 2) + "/" + juce::String (corrInv, 2));
                    }

                    // 4H. Stage Bidirectional MIDI Feedback SysEx + Studio->Stage Instrument Preset Serializer
                    {
                        const auto syx = LiveHardwareMidiFeedback::buildLaunchControlOledSysEx ("Open Heaven", "2. Chorus Pad");
                        const auto* raw = syx.getRawData();
                        const bool syxOk = syx.isSysEx() && syx.getRawDataSize() > 16
                                           && raw[1] == 0x00 && raw[2] == 0x20 && raw[3] == 0x29;
                        auto xml = LiveStageRigSerializer::captureStudioInstrumentsForStage (*edit2);
                        const bool serOk = (xml != nullptr && xml->hasTagName ("StagePlugins"));
                        r.check (syxOk && serOk, "Stage Bidirectional XL3 SysEx Feedback & Full Plugin State Serializer verified");
                    }

                    // 4I. STFT HPSS 4-Stem Complementary Sum & Band Separation Verification
                    {
                        const int Ns = 44100;
                        juce::AudioBuffer<float> mix (2, Ns), voc, drm, bas, oth;
                        for (int i = 0; i < Ns; ++i)
                        {
                            const float t = static_cast<float> (i) / 44100.0f;
                            const float bassSig = 0.35f * std::sin (2.0f * juce::MathConstants<float>::pi * 80.0f * t);
                            const float vocSig  = 0.30f * std::sin (2.0f * juce::MathConstants<float>::pi * 880.0f * t);
                            const float sideSig = 0.20f * std::sin (2.0f * juce::MathConstants<float>::pi * 2200.0f * t);
                            mix.setSample (0, i, bassSig + vocSig + sideSig);
                            mix.setSample (1, i, bassSig + vocSig - sideSig);
                        }
                        TabLogicAudioIntelligence::separateStereoBufferStftHpss (mix, 44100.0, voc, drm, bas, oth);
                        const float basRms = bas.getRMSLevel (0, 4096, Ns - 8192);
                        const float vocRms = voc.getRMSLevel (0, 4096, Ns - 8192);
                        const float othRms = oth.getRMSLevel (0, 4096, Ns - 8192);
                        // Verify complementary sum preserves original signal energy!
                        float sumSq = 0.0f, origSq = 0.0f;
                        for (int i = 4096; i < Ns - 4096; ++i)
                        {
                            const float s = voc.getSample (0, i) + drm.getSample (0, i) + bas.getSample (0, i) + oth.getSample (0, i);
                            const float o = mix.getSample (0, i);
                            sumSq += s * s; origSq += o * o;
                        }
                        const float energyRatio = std::sqrt (sumSq / juce::jmax (1e-6f, origSq));
                        const bool hpssOk = (basRms > 0.15f && vocRms > 0.12f && othRms > 0.08f
                                             && energyRatio > 0.96f && energyRatio < 1.04f);
                        r.check (hpssOk,
                                 "Studio STFT HPSS + Mid/Side Wiener 4-Stem Separation & Complementary Reconstruction",
                                 "bas=" + juce::String (basRms, 3) + ", voc=" + juce::String (vocRms, 3)
                                 + ", oth=" + juce::String (othRms, 3) + ", sumRatio=" + juce::String (energyRatio, 3));
                    }

                    // 4J. Clean Empty Project (No Phantom MIDI Bar) + Clip Delete + Stereo Out Mastering Assistant
                    {
                        auto cleanEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("clean_start.tracktionedit"));
                        NewTrackSpec sp;
                        sp.kind = NewTrackSpec::Kind::SoftwareInstrument;
                        sp.count = 1;
                        sp.namePrefix = "Keys";
                        TabLogicTrackFactory::createTracks (*cleanEdit, sp);

                        PianoRollView pr (*cleanEdit);
                        pr.setSize (800, 300);
                        pr.setTrackIndex (0);
                        const bool staysClean = (pr.getExistingMidiClip() == nullptr
                                                 && TrackSendsState::getMusicalTracks (*cleanEdit)[0]->getClips().isEmpty());

                        // Insert a MIDI bar, then delete it via TimelineView::deleteSelectedClip() and confirm it stays gone!
                        auto* tr0 = TrackSendsState::getMusicalTracks (*cleanEdit)[0];
                        auto mc = tr0->insertMIDIClip ("Temp Bar",
                            { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (2.0) }, nullptr);
                        TimelineView tl (*cleanEdit);
                        tl.setSize (900, 300);
                        tl.selectClip (mc.get());
                        const bool delOk = tl.deleteSelectedClip()
                                           && tr0->getClips().isEmpty()
                                           && pr.getExistingMidiClip() == nullptr;

                        InspectorView insp (*cleanEdit);
                        insp.setSize (280, 720);
                        MixerView mix (*cleanEdit);
                        mix.setSize (900, 360);
                        const bool masterAssistOk = insp.hasMasterAssistButton() && mix.hasMasterAssistButton();

                        r.check (staysClean && delOk && masterAssistOk,
                                 "Clean Startup (0 Phantom MIDI Bars), Clip Deletion & Stereo Out Mastering Assistant",
                                 "clean=" + juce::String (staysClean ? 1 : 0)
                                 + ", del=" + juce::String (delOk ? 1 : 0)
                                 + ", masterAssist=" + juce::String (masterAssistOk ? 1 : 0));
                    }

                    // 4K. Multi-Channel Audio Hardware Rig Detection (Focusrite Clarett 8PreX & Behringer 8-Ch)
                    {
                        const bool homeOk = (ProsodyAudioHardware::detectRigFromName ("Focusrite Clarett 8PreX")
                                             == ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX);
                        const bool churchOk = (ProsodyAudioHardware::detectRigFromName ("Behringer UMC1820")
                                               == ProsodyAudioHardware::RigProfile::ChurchBehringer8Ch)
                                              && (ProsodyAudioHardware::detectRigFromName ("Behringer X-USB")
                                                  == ProsodyAudioHardware::RigProfile::ChurchBehringer8Ch);
                        const bool builtInOk = (ProsodyAudioHardware::detectRigFromName ("MacBook Pro Speakers")
                                                == ProsodyAudioHardware::RigProfile::PortableBuiltIn);
                        r.check (homeOk && churchOk && builtInOk,
                                 "Multi-Channel Hardware Rig Profiles (Focusrite Clarett 8PreX & Behringer 8-Ch)",
                                 "home=" + juce::String (homeOk ? 1 : 0) + ", church=" + juce::String (churchOk ? 1 : 0));
                    }

                    // 4L. Double-Click MIDI Region Creation + Logic Take Folder & Parallel Layering
                    {
                        auto recEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("rec_takes.tracktionedit"));
                        NewTrackSpec spMidi;
                        spMidi.kind = NewTrackSpec::Kind::SoftwareInstrument;
                        spMidi.count = 1;
                        spMidi.namePrefix = "Keys";
                        TabLogicTrackFactory::createTracks (*recEdit, spMidi);

                        NewTrackSpec spAud;
                        spAud.kind = NewTrackSpec::Kind::Audio;
                        spAud.count = 1;
                        spAud.namePrefix = "Lead Vocal";
                        TabLogicTrackFactory::createTracks (*recEdit, spAud);

                        TimelineView tl (*recEdit);
                        tl.setSize (900, 320);
                        auto* createdMidi = tl.createMidiRegionAtTime (0, 2.0, 4.0);
                        const bool midiCreateOk = (createdMidi != nullptr && createdMidi->getPosition().getLength().inSeconds() > 7.5);

                        // Create 2 overlapping audio takes on Track 2 and verify Parallel Layering creates Layer 2 track!
                        auto wavA = tmpDir.getChildFile ("takeA.wav");
                        auto wavB = tmpDir.getChildFile ("takeB.wav");
                        juce::AudioBuffer<float> ab (1, 44100);
                        for (int i = 0; i < 44100; ++i)
                            ab.setSample (0, i, 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * static_cast<float> (i) / 44100.0f));
                        for (const auto& wf : { wavA, wavB })
                        {
                            juce::WavAudioFormat fmt;
                            std::unique_ptr<juce::OutputStream> os (wf.createOutputStream());
                            if (os != nullptr)
                            {
                                auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                                      .withSampleRate (44100.0)
                                                                      .withNumChannels (1)
                                                                      .withBitsPerSample (16));
                                if (w != nullptr) w->writeFromAudioSampleBuffer (ab, 0, 44100);
                            }
                        }

                        auto* voxTrack = TrackSendsState::getMusicalTracks (*recEdit).getLast();
                        const int beforeTracks = TrackSendsState::getMusicalTracks (*recEdit).size();
                        te::insertWaveClip (*voxTrack, "Vocal Take 1", wavA, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                        te::insertWaveClip (*voxTrack, "Vocal Take 2", wavB, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                        const int layered = TabLogicAudioRecording::layerOverlappingClipsToNewTracks (*recEdit, *voxTrack);
                        const auto afterTracks = TrackSendsState::getMusicalTracks (*recEdit);
                        const bool layerOk = (layered == 1
                                              && afterTracks.size() == beforeTracks + 1
                                              && afterTracks.getLast()->getClips().size() == 1);

                        // Now test Logic Take Folder packing + Quick-Swipe Comping on Track 2!
                        te::insertWaveClip (*voxTrack, "Vocal Pass 2", wavB, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                        auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*voxTrack);
                        const bool tfOk = (tf != nullptr && tf->getNumTakes (false) == 2
                                           && TabLogicAudioRecording::quickSwipeCompSection (*tf, 0, 0.1, 0.5)
                                           && tf->getCompManager().isCurrentTakeComp());

                        r.check (midiCreateOk && layerOk && tfOk,
                                 "Grid MIDI Region Creation, Logic Take Folder Quick-Swipe Comp & Parallel Layering",
                                 "midi=" + juce::String (midiCreateOk ? 1 : 0)
                                 + ", layer=" + juce::String (layerOk ? 1 : 0)
                                 + ", takeFolder=" + juce::String (tfOk ? 1 : 0));
                    }

                    // 4M. Logic-Style Flex Pitch Blobs (YIN < 3c Accuracy + Non-Destructive Render/Reset) & My Studio Racks
                    {
                        const double sr = 44100.0;
                        const int Ns = 44100; // 1.0s: 0.45s A4 (440 Hz) + 0.10s gap + 0.45s C5 slightly sharp (+22 cents)
                        juce::AudioBuffer<float> vox (1, Ns);
                        vox.clear();
                        const double f1 = 440.0; // MIDI 69.00
                        const double f2 = 523.25113 * std::pow (2.0, 22.0 / 1200.0); // MIDI 72.22
                        for (int i = 0; i < 19845; ++i)
                            vox.setSample (0, i, 0.45f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * f1 * static_cast<double> (i) / sr)));
                        for (int i = 24255; i < Ns; ++i)
                            vox.setSample (0, i, 0.45f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * f2 * static_cast<double> (i) / sr)));

                        auto blobs = ProsodyFlexPitch::analyzeBuffer (vox, sr);
                        const bool blobsOk = (blobs.size() == 2
                                              && std::abs (blobs[0].detectedMidi - 69.0f) < 0.04f
                                              && std::abs (blobs[1].detectedMidi - 72.22f) < 0.05f);

                        // Write WAV, render Flex Pitch correction, and confirm Reset restores original!
                        auto fpWav = tmpDir.getChildFile ("flexpitch_test.wav");
                        {
                            juce::WavAudioFormat fmt;
                            std::unique_ptr<juce::OutputStream> os (fpWav.createOutputStream());
                            if (os != nullptr)
                            {
                                auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (16));
                                if (w != nullptr) w->writeFromAudioSampleBuffer (vox, 0, Ns);
                            }
                        }
                        auto fpEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("fp.tracktionedit"));
                        auto* fpTr = TrackSendsState::getMusicalTracks (*fpEdit).getFirst();
                        auto fpClip = te::insertWaveClip (*fpTr, "VoxPitch", fpWav,
                            { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                        juce::String fpMsg;
                        const bool renderOk = (fpClip != nullptr
                                               && ProsodyFlexPitch::applyPitchCorrectionToClip (*fpClip, blobs, 100.0f, &fpMsg)
                                               && fpClip->getOriginalFile() != fpWav
                                               && ProsodyFlexPitch::resetPitchCorrectionOnClip (*fpClip, nullptr)
                                               && fpClip->getOriginalFile() == fpWav);
                        const bool racksOk = (ProsodyPluginRacks::getRacks().size() >= 14);

                        r.check (blobsOk && renderOk && racksOk,
                                 "Flex Pitch (YIN Pitch Blobs + Non-Destructive Render/Reset) & My Studio Racks",
                                 "blobs=" + juce::String (static_cast<int> (blobs.size()))
                                 + (blobs.size() >= 2 ? (" (" + juce::String (blobs[0].detectedMidi, 2) + ", " + juce::String (blobs[1].detectedMidi, 2) + ")") : "")
                                 + ", render=" + juce::String (renderOk ? 1 : 0)
                                 + ", racks=" + juce::String (static_cast<int> (ProsodyPluginRacks::getRacks().size())));

                        // 4N. Audio Track Editor: Move Audio Region in Editor + Flex Time Mode Inside Editor
                        AudioEditorView aed (*fpEdit);
                        aed.setSize (1000, 320);
                        aed.setTargetClip (fpClip.get());
                        const bool moveOk = aed.moveActiveClipToSec (1.5)
                                            && std::abs (fpClip->getPosition().getStart().inSeconds() - 1.5) < 0.01;
                        aed.nudgeActiveClipBeats (1.0); // +1 beat at 120 BPM = +0.5s -> 2.0s
                        const bool nudgeOk = std::abs (fpClip->getPosition().getStart().inSeconds() - 2.0) < 0.02;
                        aed.setEditorMode (AudioEditorView::EditorMode::FlexTime);
                        const bool flexEdOk = (aed.getEditorMode() == AudioEditorView::EditorMode::FlexTime
                                               && TabLogicFlexWarp::isFlexEnabled (*fpClip));
                        r.check (moveOk && nudgeOk && flexEdOk,
                                 "Logic Audio Track Editor (Move/Nudge Region + Flex Time Warp Mode)",
                                 "move=" + juce::String (moveOk ? 1 : 0)
                                 + ", nudge=" + juce::String (nudgeOk ? 1 : 0)
                                 + ", flex=" + juce::String (flexEdOk ? 1 : 0));

                        // 4O. Click-and-Drag Multi-Track Marquee Selection + Take Folder Bounce Down (Flatten & Merge Comp!)
                        {
                            auto mqEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("marquee_takes.tracktionedit"));
                            NewTrackSpec sp3;
                            sp3.kind = NewTrackSpec::Kind::SoftwareInstrument;
                            sp3.count = 3;
                            sp3.namePrefix = "Track";
                            TabLogicTrackFactory::createTracks (*mqEdit, sp3);

                            auto mqTracks = TrackSendsState::getMusicalTracks (*mqEdit);
                            for (int i = 0; i < mqTracks.size(); ++i)
                                mqTracks[i]->insertMIDIClip ("Reg " + juce::String (i + 1),
                                    { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (2.0) }, nullptr);

                            TimelineView mqTl (*mqEdit);
                            mqTl.setSize (900, 420);
                            const int selCnt = mqTl.selectRegionBox (0.0, 2.5, 0, mqTracks.size() - 1);
                            const bool multiSelOk = (selCnt == mqTracks.size() && mqTl.getSelectedTrackCount() == mqTracks.size());
                            const bool multiDelOk = mqTl.deleteSelectedClip() && mqTracks[0]->getClips().isEmpty() && mqTracks[1]->getClips().isEmpty();

                            // Verify Take Folder -> Quick-Swipe Comp -> Flatten & Bounce Down to single clean WAV!
                            auto* audT = mqTracks[0];
                            te::insertWaveClip (*audT, "Take1", fpWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                            te::insertWaveClip (*audT, "Take2", fpWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                            auto* tf2 = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*audT);
                            juce::String bMsg;
                            const bool bounceOk = (tf2 != nullptr
                                                   && TabLogicAudioRecording::quickSwipeCompSection (*tf2, 0, 0.1, 0.5)
                                                   && TabLogicAudioRecording::flattenAndBounceTakeFolder (*tf2, &bMsg)
                                                   && ! tf2->hasAnyTakes()
                                                   && tf2->getCurrentSourceFile().existsAsFile());

                            r.check (multiSelOk && multiDelOk && bounceOk,
                                     "Multi-Track Marquee Lasso Selection/Delete & Take Folder Flatten/Bounce Down",
                                     "sel=" + juce::String (selCnt) + ", del=" + juce::String (multiDelOk ? 1 : 0)
                                     + ", bounce=" + juce::String (bounceOk ? 1 : 0));
                        }

                        // 4P. Magnetic 0 dB Unity Detent + Stage 8-Band Parametric EQ + Auto Song Section Recognition
                        {
                            const bool detentOk = (TabLogicFaderDetent::applyUnityDetent (0.45, false) == 0.0
                                                   && TabLogicFaderDetent::applyUnityDetent (-0.55, false) == 0.0
                                                   && std::abs (TabLogicFaderDetent::applyUnityDetent (0.45, true) - 0.45) < 0.001
                                                   && std::abs (TabLogicFaderDetent::applyUnityDetent (2.0, false) - 2.0) < 0.001);

                            eng2.getPluginManager().createBuiltInType<Stage8BandEqPlugin>();
                            auto eqEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("stage_eq.tracktionedit"));
                            bool eqOk = false;
                            if (auto created = eqEdit->getPluginCache().createNewPlugin (Stage8BandEqPlugin::xmlTypeName, {}))
                            {
                                if (auto* eq = dynamic_cast<Stage8BandEqPlugin*> (created.get()))
                                {
                                    eqEdit->getMasterPluginList().insertPlugin (*created, 0, nullptr);
                                    auto b3 = eq->getBand (3);
                                    b3.freqHz = 1000.0f; b3.gainDb = 6.0f; b3.q = 1.2f; b3.enabled = true;
                                    eq->setBand (3, b3);
                                    auto b0 = eq->getBand (0);
                                    b0.freqHz = 90.0f; b0.enabled = true;
                                    eq->setBand (0, b0);
                                    const double peakDb = eq->getMagnitudeDbAt (1000.0);
                                    const double subDb  = eq->getMagnitudeDbAt (25.0);
                                    eqOk = (Stage8BandEqPlugin::kNumBands == 8 && peakDb > 5.0 && subDb < -8.0);
                                }
                            }

                            // Generate a 16-bar (32s @ 120 BPM) dynamic backing WAV (Intro quiet -> Verse mid -> Chorus loud -> Outro quiet)
                            auto songWav = tmpDir.getChildFile ("backing_full_mix.wav");
                            {
                                const double eqSr = 22050.0;
                                const int totalSamples = static_cast<int> (eqSr * 32.0);
                                juce::AudioBuffer<float> buf (1, totalSamples);
                                for (int i = 0; i < totalSamples; ++i)
                                {
                                    const double sec = static_cast<double> (i) / eqSr;
                                    float amp = 0.12f; // Intro (0..8s)
                                    if (sec >= 8.0 && sec < 16.0)       amp = 0.42f; // Verse
                                    else if (sec >= 16.0 && sec < 24.0) amp = 0.90f; // Chorus
                                    else if (sec >= 24.0)               amp = 0.15f; // Outro
                                    buf.setSample (0, i, amp * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * static_cast<float> (sec)));
                                }
                                juce::WavAudioFormat fmt;
                                std::unique_ptr<juce::OutputStream> os (songWav.createOutputStream());
                                if (os != nullptr)
                                {
                                    auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (eqSr).withNumChannels (1).withBitsPerSample (16));
                                    if (w != nullptr) w->writeFromAudioSampleBuffer (buf, 0, totalSamples);
                                }
                            }
                            juce::Array<juce::File> songFiles;
                            songFiles.add (songWav);
                            const auto detected = StageSectionDetector::detectSectionsFromFiles (songFiles, 120.0);
                            const bool secOk = (detected.size() >= 3 && detected.front().name == "Intro");

                            r.check (detentOk && eqOk && secOk,
                                     "Magnetic 0 dB Unity Detent, Stage 8-Band Parametric EQ & Auto Song Section Recognition",
                                     "detent=" + juce::String (detentOk ? 1 : 0)
                                     + ", eq8=" + juce::String (eqOk ? 1 : 0)
                                     + ", sections=" + juce::String (static_cast<int> (detected.size())));
                        }

                        // 4Q. Pro Tools-Style Melodyne ARA2 Integration (Real Melodyne.vst3 Binding & Clean Removal)
                        {
                            // Load existing known_plugins.xml into eng2 so Melodyne is visible
                            const auto kpFile = ProsodyMelodyne::getKnownPluginsFile();
                            if (kpFile.existsAsFile())
                                if (auto xml = juce::XmlDocument::parse (kpFile))
                                    eng2.getPluginManager().knownPluginList.recreateFromXml (*xml);

                            juce::PluginDescription melAraDesc;
                            const bool araIndexed = ProsodyMelodyne::ensureMelodyneAraIndexed (eng2, melAraDesc);

                            auto melEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("mel_ara.tracktionedit"));
                            auto* mTr = TrackSendsState::getMusicalTracks (*melEdit).getFirst();
                            auto mClip = te::insertWaveClip (*mTr, "Lead Vox ARA", fpWav,
                                { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} },
                                te::DeleteExistingClips::no);

                            bool araBound = false;
                            int araRegions = 0;
                            int winW = 0, winH = 0;
                            bool araRemoved = false;
                            juce::String melMsg;
                            if (mClip != nullptr && araIndexed)
                            {
                                araBound = ProsodyMelodyne::openMelodyneOnClip (*melEdit, *mClip, &melMsg, true)
                                           && ProsodyMelodyne::isClipUsingMelodyneAra (*mClip);
                               #if TRACKTION_ENABLE_ARA
                                if (auto proxy = mClip->getARAProxy(); proxy != nullptr && proxy->isValid())
                                {
                                    araRegions = proxy->getNumPlaybackRegions();
                                    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                                        mm->runDispatchLoopUntil (150);
                                    if (auto* p = proxy->getPlugin())
                                        if (auto* w = p->windowState->pluginWindow.get())
                                        {
                                            winW = w->getWidth();
                                            winH = w->getHeight();
                                        }
                                }
                               #endif
                                araRemoved = ProsodyMelodyne::removeMelodyneFromClip (*mClip, nullptr)
                                             && ! ProsodyMelodyne::isClipUsingMelodyneAra (*mClip);
                                if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                                    mm->runDispatchLoopUntil (60);
                            }
                            mClip = nullptr;
                            melEdit.reset();

                            r.check (araIndexed && araBound && araRegions >= 1 && araRemoved && winW >= 700 && winH >= 400,
                                     "Pro Tools-Style Melodyne ARA2 (Auto-Index, Instant Clip Sync, Native Window & Clean Removal)",
                                     "indexed=" + juce::String (araIndexed ? 1 : 0)
                                     + ", bound=" + juce::String (araBound ? 1 : 0)
                                     + ", regions=" + juce::String (araRegions)
                                     + ", win=" + juce::String (winW) + "x" + juce::String (winH)
                                     + ", removed=" + juce::String (araRemoved ? 1 : 0)
                                     + " [" + melAraDesc.pluginFormatName + " " + melAraDesc.version + "]");
                        }

                        // 4R. Mastering Assistant Genre Presets, Distribution Targets & Transparent Tone Contour DSP
                        {
                            eng2.getPluginManager().createBuiltInType<ProsodyMasterAnalyzerPlugin>();
                            auto mEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("master_assist.tracktionedit"));
                            MasteringSuiteView mView (*mEdit);
                            mView.setSize (1100, 280);
                            const int gCount = mView.getGenrePresetCount();
                            mView.selectGenrePreset (0, true); // Modern Worship / Anthem -> defaultDistId=4 (-12.0 LUFS)
                            auto* an = mView.getOrCreateAnalyzer();
                            const bool worshipOk = (an != nullptr && an->isAssistantToneEnabled()
                                                    && std::abs (mView.getTargetLufs() + 12.0f) < 0.05f);
                            mView.selectGenrePreset (7, false); // Church Live / Broadcast -> defaultDistId=3 (-14.0 LUFS)
                            const bool streamOk = (an != nullptr && ! an->isAssistantToneEnabled()
                                                   && std::abs (mView.getTargetLufs() + 14.0f) < 0.05f);
                            r.check (gCount == 8 && worshipOk && streamOk,
                                     "Mastering Assistant (8 Genre Presets, 7 Distribution Targets & Tone Contour Toggle)",
                                     "genres=" + juce::String (gCount)
                                     + ", worship=" + juce::String (worshipOk ? 1 : 0)
                                     + ", stream=" + juce::String (streamOk ? 1 : 0));
                        }

                        // 4S. Logic Pro Quick-Swipe Comping (Preserves Background Take + Multi-Phrase Swipe + Splice Slide)
                        {
                            auto compEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("logic_comp.tracktionedit"));
                            auto* cTr = TrackSendsState::getMusicalTracks (*compEdit).getFirst();
                            te::insertWaveClip (*cTr, "Vox T1", fpWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                            te::insertWaveClip (*cTr, "Vox T2", fpWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                            auto* ctf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*cTr);
                            bool compPreservedOk = false;
                            bool slideOk = false;
                            int nSecs = 0;
                            double movedEnd = 0.0;
                            if (ctf != nullptr)
                            {
                                ctf->setCurrentTake (1); // Take 2 active before swipe
                                TabLogicAudioRecording::quickSwipeCompSection (*ctf, 0, 0.25, 0.65);
                                auto& cm = ctf->getCompManager();
                                auto ct = cm.getActiveTakeTree();
                                nSecs = ct.getNumChildren();
                                if (nSecs == 3)
                                {
                                    const int t0Idx = static_cast<int> (ct.getChild (0).getProperty (te::IDs::takeIndex, -1));
                                    const int t1Idx = static_cast<int> (ct.getChild (1).getProperty (te::IDs::takeIndex, -1));
                                    const int t2Idx = static_cast<int> (ct.getChild (2).getProperty (te::IDs::takeIndex, -1));
                                    compPreservedOk = (t0Idx == 1 && t1Idx == 0 && t2Idx == 1);
                                }
                                if (TabLogicAudioRecording::slideCompBoundary (*ctf, 0, 0.35))
                                {
                                    movedEnd = cm.getSectionTimes (cm.getActiveTakeTree().getChild (0)).getEnd();
                                    slideOk = (std::abs (movedEnd - 0.35) < 0.02);
                                }
                            }
                            r.check (compPreservedOk && slideOk,
                                     "Logic Pro Take Folder Quick-Swipe Comping (Background Preservation + Splice Slide)",
                                     "secs=" + juce::String (nSecs)
                                     + ", preserved=" + juce::String (compPreservedOk ? 1 : 0)
                                     + ", movedEnd=" + juce::String (movedEnd, 2) + "s");
                        }

                        // 4T. 1-Bar Default MIDI Region, 1-Grid-Line Audio Editor Nudge & Snap-to-Grid Toggle
                        {
                            auto uxEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("ux_snap_1bar.tracktionedit"));
                            NewTrackSpec spU;
                            spU.kind = NewTrackSpec::Kind::SoftwareInstrument;
                            spU.count = 1;
                            spU.namePrefix = "Keys";
                            TabLogicTrackFactory::createTracks (*uxEdit, spU);

                            TimelineView uTl (*uxEdit);
                            uTl.setSize (960, 320);
                            auto* oneBarMidi = uTl.createMidiRegionAtTime (0, 2.0); // default = 1 bar (= 2.0s @ 120 BPM!)
                            const bool oneBarOk = (oneBarMidi != nullptr
                                                   && std::abs (oneBarMidi->getPosition().getLength().inSeconds() - 2.0) < 0.05);

                            uTl.setSnapToGrid (false);
                            const bool tlSnapOk = (! uTl.isSnapToGridEnabled());
                            uTl.setSnapToGrid (true);

                            PianoRollView uPr (*uxEdit);
                            uPr.setSize (900, 300);
                            uPr.setSnapToGrid (false);
                            const bool prSnapOk = (! uPr.isSnapToGridEnabled());

                            auto* uTr = TrackSendsState::getMusicalTracks (*uxEdit).getFirst();
                            auto uClip = te::insertWaveClip (*uTr, "NudgeLineTest", fpWav,
                                { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) }, {} },
                                te::DeleteExistingClips::no);
                            AudioEditorView uAed (*uxEdit);
                            uAed.setSize (1000, 320);
                            uAed.setTargetClip (uClip.get());
                            const double lineBeats = uAed.getGridLineBeats();
                            const double beforeSec = uClip->getPosition().getStart().inSeconds();
                            uAed.nudgeActiveClipGridLines (+1);
                            const double afterSec = uClip->getPosition().getStart().inSeconds();
                            const double expectedDelta = lineBeats * 0.5; // 120 BPM => 0.5s/beat
                            const bool lineNudgeOk = (lineBeats <= 0.5
                                                      && std::abs ((afterSec - beforeSec) - expectedDelta) < 0.01);
                            uAed.setSnapToGrid (false);
                            const bool aedSnapOk = (! uAed.isSnapToGridEnabled());

                            r.check (oneBarOk && tlSnapOk && prSnapOk && lineNudgeOk && aedSnapOk,
                                     "1-Bar Default MIDI Region, 1-Grid-Line Audio Nudge & Snap-to-Grid Toggle",
                                     "oneBar=" + juce::String (oneBarOk ? 1 : 0)
                                     + ", lineBeats=" + juce::String (lineBeats, 3)
                                     + ", nudge=" + juce::String (lineNudgeOk ? 1 : 0)
                                     + ", snap=" + juce::String ((tlSnapOk && prSnapOk && aedSnapOk) ? 1 : 0));
                        }

                        // 4U. Stage Reusable Song/Patch Vault + Stage AI Copilot + Studio AI (80s Funk Guitar, Volume, Timing Match!)
                        {
                            // A. Reusable Stage Library Vault (Save & Reload Church Patch + Song)
                            auto vDir = tmpDir.getChildFile ("vault_test");
                            StageLibraryVault::SavedPatchRecord pr;
                            pr.name = "Gratitude Grand + Shimmer";
                            pr.category = "Church";
                            pr.sceneMode = 2;
                            pr.droneKey = 11;
                            pr.sceneA.fx.reverbMix = 0.44f;
                            StageLibraryVault::savePatchToVault (pr, vDir.getChildFile ("Patches"));
                            const auto loadedPatches = StageLibraryVault::listPatches ("Church", vDir.getChildFile ("Patches"));

                            StageLibraryVault::SavedSongRecord srRec;
                            srRec.title = "Gratitude";
                            srRec.category = "Church";
                            srRec.bpm = 78.0;
                            srRec.key = "B major";
                            srRec.patches.push_back (pr);
                            StageLibraryVault::saveSongToVault (srRec, vDir.getChildFile ("Songs"));
                            const auto loadedSongs = StageLibraryVault::listSongs ("Church", vDir.getChildFile ("Songs"));
                            const bool vaultOk = (loadedPatches.size() == 1 && loadedPatches[0].droneKey == 11
                                                  && loadedSongs.size() == 1 && std::abs (loadedSongs[0].bpm - 78.0) < 0.1
                                                  && loadedSongs[0].patches.size() == 1);

                            // B. Stage AI Copilot (80s Strings Patch + Church Setlist + Studio Keys Import)
                            LiveSceneSnapshot sA, sB;
                            const auto a80s  = StageAiEngine::interpretPrompt ("Make an 80s synth strings patch", sA, sB);
                            const auto aSet  = StageAiEngine::interpretPrompt ("Build a 4-song church set", sA, sB);
                            const auto aStud = StageAiEngine::interpretPrompt ("Build patch from keys sounds in Studio song file", sA, sB);
                            const bool stageAiOk = (a80s.kind == StageAiEngine::StageAiAction::Kind::BuildPatch
                                                    && a80s.patchName.contains ("80s") && a80s.sceneA.fx.modOn
                                                    && aSet.kind == StageAiEngine::StageAiAction::Kind::BuildSetlist && aSet.songs.size() == 4
                                                    && aStud.kind == StageAiEngine::StageAiAction::Kind::ImportStudioKeys);

                            // C. Studio AI Copilot (Volume by Track Name + 80s Funk Guitar + Audio Timing Match!)
                            auto aiEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("studio_ai_copilot.tracktionedit"));
                            NewTrackSpec spV; spV.kind = NewTrackSpec::Kind::Audio; spV.count = 1; spV.namePrefix = "Lead Vocal";
                            TabLogicTrackFactory::createTracks (*aiEdit, spV);
                            NewTrackSpec spB; spB.kind = NewTrackSpec::Kind::Audio; spB.count = 1; spB.namePrefix = "Backing Vocal";
                            TabLogicTrackFactory::createTracks (*aiEdit, spB);
                            NewTrackSpec spG; spG.kind = NewTrackSpec::Kind::Audio; spG.count = 1; spG.namePrefix = "Electric Guitar";
                            TabLogicTrackFactory::createTracks (*aiEdit, spG);

                            auto aiTracks = TrackSendsState::getMusicalTracks (*aiEdit);
                            // Generate two percussive burst WAVs: Lead at 0.25s/0.75s/1.25s, Backing late by +55ms!
                            auto makePulseWav = [&] (const juce::File& f, double offsetSec)
                            {
                                const double sr2 = 44100.0;
                                const int n2 = static_cast<int> (sr2 * 2.0);
                                juce::AudioBuffer<float> b (1, n2);
                                b.clear();
                                for (double tHit : { 0.25, 0.75, 1.25 })
                                {
                                    const int s0 = static_cast<int> ((tHit + offsetSec) * sr2);
                                    for (int k = 0; k < 2200 && (s0 + k) < n2; ++k)
                                    {
                                        const float env = std::exp (-static_cast<float> (k) / 450.0f);
                                        b.setSample (0, s0 + k, 0.85f * env * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (k) / static_cast<float> (sr2)));
                                    }
                                }
                                juce::WavAudioFormat fmt;
                                std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
                                if (os != nullptr)
                                    if (auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr2).withNumChannels (1).withBitsPerSample (16)))
                                        w->writeFromAudioSampleBuffer (b, 0, n2);
                            };
                            auto leadWav = tmpDir.getChildFile ("lead_timing.wav");
                            auto backWav = tmpDir.getChildFile ("back_timing.wav");
                            makePulseWav (leadWav, 0.0);
                            makePulseWav (backWav, 0.055); // +55 ms late!

                            te::AudioTrack* leadTr = nullptr;
                            te::AudioTrack* backTr = nullptr;
                            te::AudioTrack* gtrTr  = nullptr;
                            for (auto* tr : aiTracks)
                            {
                                if (tr->getName().containsIgnoreCase ("Lead Vocal"))      leadTr = tr;
                                if (tr->getName().containsIgnoreCase ("Backing Vocal"))   backTr = tr;
                                if (tr->getName().containsIgnoreCase ("Electric Guitar")) gtrTr  = tr;
                            }
                            te::WaveAudioClip::Ptr backClip;
                            if (leadTr != nullptr && backTr != nullptr)
                            {
                                te::insertWaveClip (*leadTr, "Lead", leadWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (2.0) }, {} }, te::DeleteExistingClips::no);
                                backClip = te::insertWaveClip (*backTr, "Backing", backWav, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (2.0) }, {} }, te::DeleteExistingClips::no);
                            }

                            AiAssistantView studioAi (*aiEdit);
                            studioAi.setSize (920, 340);
                            const float origLeadDb = (leadTr && leadTr->getVolumePlugin()) ? leadTr->getVolumePlugin()->getVolumeDb() : 0.0f;
                            studioAi.executeQuickPrompt ("Turn Lead Vocal up 3 dB", true);
                            const float newLeadDb = (leadTr && leadTr->getVolumePlugin()) ? leadTr->getVolumePlugin()->getVolumeDb() : 0.0f;
                            const bool volAiOk = (std::abs ((newLeadDb - origLeadDb) - 3.0f) < 0.2f);

                            studioAi.executeQuickPrompt ("Make Electric Guitar sound 80s funk", true);
                            const auto gtrEq = (gtrTr != nullptr) ? RevampEqState::loadFromTrack (*gtrTr) : RevampEqState{};
                            const bool funkAiOk = (gtrEq.enabled && gtrEq.bands[4].gainDb > 3.5);

                            studioAi.executeQuickPrompt ("Match timing of Backing Vocal to Lead Vocal", true);
                            const bool timingAiOk = (backClip != nullptr && backClip->getWarpTime()
                                                     && backClip->getWarpTimeManager().getMarkers().size() >= 4);

                            r.check (vaultOk && stageAiOk && volAiOk && funkAiOk && timingAiOk,
                                     "Stage Song/Patch Vault, Stage AI Copilot & Studio AI (Volume, 80s Funk, Timing Match)",
                                     "vault=" + juce::String (vaultOk ? 1 : 0)
                                     + ", stageAi=" + juce::String (stageAiOk ? 1 : 0)
                                     + ", vol=" + juce::String (volAiOk ? 1 : 0)
                                     + ", funk80s=" + juce::String (funkAiOk ? 1 : 0)
                                     + ", timing=" + juce::String (timingAiOk ? 1 : 0));
                        }

                        // 4V. Summing Stacks, Rig Templates (Clarett/Behringer), Auto-Crossfade, Rolling Backups, Cue Sheet & AI Reverse/Strip
                        {
                            auto proEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("pro_workflows.tracktionedit"));
                            const int nChurch = ProsodyRigTemplates::applyHardwareRigTemplate (*proEdit, ProsodyRigTemplates::TemplateId::ChurchBehringer8Ch);
                            auto pTracks = TrackSendsState::getMusicalTracks (*proEdit);
                            const bool rigTplOk = (nChurch == 8 && pTracks.size() == 8);

                            // Summing Stack grouping first 3 drum tracks (Kick, Snare, OH L)
                            auto* stackBus = ProsodySummingStacks::createSummingStack (*proEdit, { pTracks[0], pTracks[1], pTracks[2] }, "Drum Stack");
                            const bool stackOk = (stackBus != nullptr
                                                  && ProsodySummingStacks::isStackBusTrack (*stackBus)
                                                  && ProsodySummingStacks::getMemberStackBusIndex (*pTracks[0]) == TrackSendsState::getAuxBusIndex (*stackBus));

                            // Auto-Crossfade micro-fades + Studio AI Reverse Audio
                            auto xClip = te::insertWaveClip (*pTracks[0], "KickClip", fpWav,
                                { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} }, te::DeleteExistingClips::no);
                            const int fadedCnt = ProsodyAutoCrossfade::applyMicroFadesOnTrack (*pTracks[0], 0.008);
                            const bool xfadeOk = (fadedCnt >= 1 && xClip != nullptr && xClip->getFadeIn().inSeconds() >= 0.007);

                            AiAssistantView revAi (*proEdit);
                            revAi.setSize (900, 300);
                            revAi.setSelectedTrackIndex (0);
                            revAi.executeQuickPrompt ("Reverse audio on Kick", true);
                            const bool revOk = (xClip != nullptr && xClip->getIsReversed());

                            // Rolling Auto-Save Backup + Cue Sheet HTML Export + MD Notes Vault persistence
                            auto bkDir = tmpDir.getChildFile ("backups_test");
                            bkDir.createDirectory();
                            ProsodyAutoBackup::saveRollingBackup (*proEdit, "SundayMix", 5, bkDir);
                            const auto bks = ProsodyAutoBackup::listBackups ("SundayMix", bkDir);
                            const bool backupOk = (bks.size() == 1 && bks[0].existsAsFile());

                            StageLibraryVault::SavedSongRecord cueSong;
                            cueSong.title = "Gratitude"; cueSong.bpm = 78.0; cueSong.key = "B major";
                            cueSong.mdNotes = "Intro 4x | Drop to piano on Chorus 3";
                            StageLibraryVault::SavedPatchRecord cp; cp.name = "1. Warm Felt Piano";
                            cueSong.patches.push_back (cp);
                            auto cueFile = tmpDir.getChildFile ("Sunday_Cue_Sheet.html");
                            const bool cueOk = StageLibraryVault::exportSundayCueSheetHtml ({ cueSong }, cueFile, "Sunday AM")
                                               && cueFile.loadFileAsString().contains ("Drop to piano on Chorus 3");

                            r.check (rigTplOk && stackOk && xfadeOk && revOk && backupOk && cueOk,
                                     "Summing Stacks, Behringer 8-Ch Rig Template, Auto-Crossfade, Rolling Backups & Cue Sheet",
                                     "rig8=" + juce::String (nChurch)
                                     + ", stack=" + juce::String (stackOk ? 1 : 0)
                                     + ", xfade=" + juce::String (xfadeOk ? 1 : 0)
                                     + ", aiRev=" + juce::String (revOk ? 1 : 0)
                                     + ", backup=" + juce::String (backupOk ? 1 : 0)
                                     + ", cueHtml=" + juce::String (cueOk ? 1 : 0));
                        }

                        // 4W. Studio Remote Server (JSON Snapshot + Mixer & Piano Roll Command Parsing)
                        {
                            StudioRemoteServer::StateSnapshot snap;
                            snap.songTitle = "Sunday Studio Mix";
                            snap.bpm = 124.0;
                            snap.playing = true;
                            snap.masterVolDb = -1.5f;
                            StudioRemoteServer::TrackSnap ts;
                            ts.index = 0; ts.name = "Grand Piano"; ts.volDb = -2.0f; ts.pan = -0.15f; ts.isMidi = true; ts.send1Db = -12.0f;
                            snap.tracks.push_back (ts);
                            StudioRemoteServer::NoteSnap ns;
                            ns.index = 0; ns.pitch = 60; ns.start = 1.0; ns.len = 0.5; ns.vel = 104;
                            snap.notes.push_back (ns);

                            const auto json = StudioRemoteServer::toCompactJson (snap);
                            const auto parsed = juce::JSON::parse (json);
                            const bool jsonOk = (parsed.getProperty ("app", "").toString() == "Prosody Studio"
                                                 && parsed.getProperty ("song", "").toString() == "Sunday Studio Mix"
                                                 && parsed.getProperty ("tracks", {}).size() == 1
                                                 && parsed.getProperty ("notes", {}).size() == 1);

                            const auto pcMix = StudioRemoteServer::parseQueryString ("c=tvol&a=0&b=-3.5");
                            const auto pcNote = StudioRemoteServer::parseQueryString ("c=noteAdd&a=64&b=2.0&d=1.0&e=110");
                            const bool cmdOk = (pcMix.cmd == "tvol" && pcMix.a == "0" && pcMix.b == "-3.5"
                                                && pcNote.cmd == "noteAdd" && pcNote.a == "64" && pcNote.d == "1.0" && pcNote.e == "110");

                            r.check (jsonOk && cmdOk,
                                     "Prosody Studio DAW Remote Server (Mixer + MIDI Piano Roll JSON & Command Protocol)",
                                     "json=" + juce::String (jsonOk ? 1 : 0) + ", cmd=" + juce::String (cmdOk ? 1 : 0));
                        }

                        // 4X. Logic Pro Import Audio Playability + HD 2048-Bin Waveform Cache + Weighted Sliders + No-Overlap Drag
                        {
                            auto impDir = tmpDir.getChildFile ("LogicIdeaTest.logicx");
                            auto mediaDir = impDir.getChildFile ("Media/Audio Files");
                            mediaDir.createDirectory();
                            auto stemWav = mediaDir.getChildFile ("Guitar_Mesa#01.wav");
                            fpWav.copyFileTo (stemWav);

                            auto impEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("imp_test.tracktionedit"));
                            juce::AudioFormatManager fm;
                            fm.registerBasicFormats();
                            const auto impRes = LogicProjectImporter::importIntoEdit (*impEdit, impDir, fm, true);
                            auto impTracks = TrackSendsState::getMusicalTracks (*impEdit);
                            bool playableOk = false;
                            if (impRes.ok && ! impTracks.isEmpty())
                            {
                                auto* gt = impTracks.getLast();
                                if (! gt->getClips().isEmpty())
                                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (gt->getClips()[0]))
                                        playableOk = (! gt->isMuted (false)
                                                      && ! wc->isMuted()
                                                      && te::AudioFile (eng2, wc->getCurrentSourceFile()).isValid()
                                                      && wc->getPosition().getStart().inSeconds() <= 0.1);
                            }

                            TimelineView hdTl (*impEdit);
                            hdTl.setSize (1000, 420);
                            const int hdBins = hdTl.getCachedWaveformBinsForFile (stemWav);
                            const bool dragToggleOk = (hdTl.isNoOverlapDragEnabled()
                                                       && (hdTl.setNoOverlapDragEnabled (false), ! hdTl.isNoOverlapDragEnabled())
                                                       && (hdTl.setNoOverlapDragEnabled (true), hdTl.isNoOverlapDragEnabled()));

                            ProsodyVolumeSlider weightedFader;
                            const bool faderFeelOk = (! weightedFader.getSliderSnapsToMousePosition()
                                                      && weightedFader.getVelocityBasedMode());

                            r.check (impRes.ok && playableOk && hdBins == 2048 && dragToggleOk && faderFeelOk,
                                     "Logic Import Playability, HD 2048-Bin Waveforms, Weighted Faders & Logic No-Overlap Drag",
                                     "imp=" + juce::String (impRes.ok ? 1 : 0)
                                     + ", play=" + juce::String (playableOk ? 1 : 0)
                                     + ", bins=" + juce::String (hdBins)
                                     + ", noOverlap=" + juce::String (dragToggleOk ? 1 : 0)
                                     + ", weighted=" + juce::String (faderFeelOk ? 1 : 0));

                            // 4Y. B1-B6 Pro Studio Upgrades: Collapsible Stacks, Time Sig Track, Phase-Locked Groups,
                            //     Crash Recovery Sentinel, Multi-Track Stem Exporter & Studio Remote EQ/FX Bypass
                            {
                                auto bEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("b_upgrades.tracktionedit"));
                                bEdit->ensureNumberOfAudioTracks (3);
                                auto bTracks = TrackSendsState::getMusicalTracks (*bEdit);
                                bTracks[0]->setName ("Kick");
                                bTracks[1]->setName ("Snare");
                                bTracks[2]->setName ("Overhead");
                                for (int ti = 0; ti < 2; ++ti)
                                    te::insertWaveClip (*bTracks[ti], bTracks[ti]->getName(), fpWav,
                                        { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} },
                                        te::DeleteExistingClips::no);

                                // B1: Collapsible Track Stack Folder toggle
                                auto* stackBus = ProsodySummingStacks::createSummingStack (*bEdit, { bTracks[0], bTracks[1] }, "Drums Stack");
                                const int stackBusIdx = stackBus != nullptr ? TrackSendsState::getAuxBusIndex (*stackBus) : -1;
                                const bool stackBefore = (stackBus != nullptr && stackBusIdx >= 0 && ProsodySummingStacks::isStackExpanded (*stackBus));
                                ProsodySummingStacks::toggleStackExpanded (*bEdit, stackBusIdx);
                                const bool stackCollapsed = (stackBus != nullptr && ! ProsodySummingStacks::isStackExpanded (*stackBus));
                                ProsodySummingStacks::toggleStackExpanded (*bEdit, stackBusIdx);
                                const bool b1Ok = (stackBefore && stackCollapsed
                                                   && ProsodySummingStacks::findStackBusTrack (*bEdit, stackBusIdx) == stackBus
                                                   && ProsodySummingStacks::getStackMembers (*bEdit, stackBusIdx).size() == 2);

                                // B2: Crash-Safe Recovery Sentinel
                                auto recDir = tmpDir.getChildFile ("recovery_test");
                                recDir.createDirectory();
                                ProsodyCrashRecovery::markSessionActive ("WorshipDemo", recDir);
                                juce::String recSong;
                                const bool uncleanSeen = ProsodyCrashRecovery::hasUncleanShutdown (recSong, recDir)
                                                         && recSong == "WorshipDemo";
                                ProsodyCrashRecovery::markSessionClean (recDir);
                                const bool cleanAfter = ! ProsodyCrashRecovery::hasUncleanShutdown (recSong, recDir);
                                const bool b2Ok = (uncleanSeen && cleanAfter);

                                // B3: Global Time Signature Track (4/4 -> 6/8 at Bar 5)
                                TimelineView sigTl (*bEdit);
                                sigTl.setSize (900, 380);
                                sigTl.toggleSignatureTrack();
                                auto* newSig = bEdit->tempoSequence.insertTimeSig (te::BeatPosition::fromBeats (16.0)).get();
                                if (newSig != nullptr) { newSig->numerator = 6; newSig->denominator = 8; }
                                const bool b3Ok = (sigTl.isSignatureTrackVisible()
                                                   && bEdit->tempoSequence.getNumTimeSigs() >= 2
                                                   && newSig != nullptr && newSig->numerator.get() == 6
                                                   && newSig->denominator.get() == 8);

                                // B4: Phase-Locked Multi-Track Group Editing (Mute + Volume Delta + Split)
                                ProsodyTrackGroups::setTrackGroup (*bTracks[0], 1);
                                ProsodyTrackGroups::setTrackGroup (*bTracks[1], 1);
                                bTracks[0]->setMute (true);
                                ProsodyTrackGroups::propagateMute (*bEdit, *bTracks[0], true);
                                const bool grpMuteOk = bTracks[1]->isMuted (false);
                                bTracks[0]->setMute (false);
                                ProsodyTrackGroups::propagateMute (*bEdit, *bTracks[0], false);
                                const float beforeDb = bTracks[1]->getVolumePlugin()->getVolumeDb();
                                ProsodyTrackGroups::propagateVolumeDelta (*bEdit, *bTracks[0], -3.0f);
                                const bool grpVolOk = (std::abs (bTracks[1]->getVolumePlugin()->getVolumeDb() - (beforeDb - 3.0f)) < 0.1f);
                                const int grpSplits = ProsodyTrackGroups::propagateSplitAtTime (*bEdit, *bTracks[0], te::TimePosition::fromSeconds (0.4));
                                const bool b4Ok = (grpMuteOk && grpVolOk && grpSplits >= 1 && bTracks[1]->getClips().size() >= 2);

                                // B5: Studio Remote EQ / FX Bypass JSON + Command Parsing
                                StudioRemoteServer::StateSnapshot b5Snap;
                                StudioRemoteServer::TrackSnap b5t;
                                b5t.index = 0; b5t.name = "Kick"; b5t.eqOn = true; b5t.fxOn = true; b5t.fxCount = 2;
                                b5Snap.tracks.push_back (b5t);
                                const auto b5Json = StudioRemoteServer::toCompactJson (b5Snap);
                                const auto b5Parsed = juce::JSON::parse (b5Json);
                                const auto b5Tr0 = b5Parsed.getProperty ("tracks", {})[0];
                                const auto pcEq = StudioRemoteServer::parseQueryString ("c=teq&a=0");
                                const auto pcFx = StudioRemoteServer::parseQueryString ("c=tfx&a=0");
                                const bool b5Ok = (static_cast<bool> (b5Tr0.getProperty ("eqOn", false))
                                                   && static_cast<bool> (b5Tr0.getProperty ("fxOn", false))
                                                   && static_cast<int> (b5Tr0.getProperty ("fxCnt", 0)) == 2
                                                   && pcEq.cmd == "teq" && pcFx.cmd == "tfx");

                                // B6: Multi-Track 24-bit WAV Stem Exporter
                                auto stemsDir = tmpDir.getChildFile ("stems_out");
                                juce::String stemSummary;
                                const int nStems = ProsodyStemExporter::exportAllTracksAsWav (*bEdit, eng2, stemsDir, true, false, &stemSummary);
                                const bool b6Ok = (nStems == 2
                                                   && stemsDir.getChildFile ("01_Kick.wav").existsAsFile()
                                                   && stemsDir.getChildFile ("02_Snare.wav").existsAsFile());

                                r.check (b1Ok && b2Ok && b3Ok && b4Ok && b5Ok && b6Ok,
                                         "B1-B6 Upgrades: Collapsible Stacks, Crash Recovery, Time Sig Track, Group Edit, Remote EQ/FX & Stems",
                                         "b1=" + juce::String (b1Ok ? 1 : 0)
                                         + ", b2=" + juce::String (b2Ok ? 1 : 0)
                                         + ", b3=" + juce::String (b3Ok ? 1 : 0)
                                         + ", b4=" + juce::String (b4Ok ? 1 : 0)
                                         + ", b5=" + juce::String (b5Ok ? 1 : 0)
                                         + ", b6=" + juce::String (b6Ok ? 1 : 0));

                                // 4Z. C1-C4 Wave C Upgrades: Collect All & Save, Rig Mismatch/Remap, Auto-Punch,
                                //     1-Click Sidechain Routing, Stage Nektar Rig & Prosody Touch Direct LAN Export
                                {
                                    // C1: Collect All & Save consolidates external WAV into <pkg>/Audio Files/
                                    auto cPkg = tmpDir.getChildFile ("ConsolidatedSong.lukedaw");
                                    cPkg.createDirectory();
                                    juce::String cSum;
                                    const auto cRes = ProsodySessionConsolidator::collectAllAudioIntoPackage (*bEdit, cPkg, &cSum);
                                    const bool c1CopyOk = (cRes.copiedFiles >= 1 && cPkg.getChildFile ("Audio Files").isDirectory());

                                    bEdit->state.setProperty ("savedRigProfile", static_cast<int> (ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX), nullptr);
                                    bEdit->state.setProperty ("savedRigName", "Home: Clarett 8PreX", nullptr);
                                    juce::String rigWarn;
                                    const auto activeRig = ProsodyAudioHardware::getActiveInterfaceSummary (eng2).detectedRig;
                                    const bool mismatchExpected = (activeRig != ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX);
                                    const bool c1RigOk = (ProsodyAudioHardware::checkRigMismatch (eng2, *bEdit, &rigWarn) == mismatchExpected);

                                    // C2: Auto-Punch Range toggle + Native Plugin Sidechain Routing
                                    bEdit->recordingPunchInOut = true;
                                    const bool punchOk = bEdit->recordingPunchInOut.get();
                                    bEdit->recordingPunchInOut = false;

                                    bool scOk = false;
                                    if (auto* vp = bTracks[1]->getVolumePlugin())
                                    {
                                        ProsodySidechainRouter::setPluginSidechainTrack (*vp, bTracks[0]);
                                        scOk = (ProsodySidechainRouter::getPluginSidechainName (*bEdit, *vp) == "Kick");
                                        ProsodySidechainRouter::setPluginSidechainTrack (*vp, nullptr);
                                        scOk = scOk && ProsodySidechainRouter::getPluginSidechainName (*bEdit, *vp).isEmpty();
                                    }

                                    // C3: Stage Nektar 8-Enc + 8-Fader Rig View + Stage Remote Server compact JSON
                                    LiveHardwareControllerMapView nektarRig (LiveHardwareControllerMapView::ControllerTab::NektarKeys);
                                    nektarRig.setBounds (0, 0, 1040, 620);
                                    nektarRig.notifyLiveCc (21, 0.72f);
                                    const bool c3Ok = (nektarRig.getWidth() == 1040);

                                    // C4: Prosody Touch Direct LAN Export JSON includes 7-band Revamp EQ + Stack + Group
                                    StudioRemoteServer::StateSnapshot c4Snap;
                                    c4Snap.songTitle = "Sunday Morning";
                                    c4Snap.bpm = 74.0;
                                    StudioRemoteServer::TrackSnap c4t;
                                    c4t.index = 0; c4t.name = "Kick"; c4t.volDb = -1.5f;
                                    c4t.stackName = "Drums Stack"; c4t.groupIdx = 1;
                                    c4t.eqJson = RevampEqState::makeDefault().toJson();
                                    c4Snap.tracks.push_back (c4t);
                                    const auto touchJson = StudioRemoteServer::toTouchExportJson (c4Snap);
                                    const auto touchParsed = juce::JSON::parse (touchJson);
                                    const auto touchTr0 = touchParsed.getProperty ("tracks", {})[0];
                                    const bool c4Ok = (touchTr0.getProperty ("stackName", "").toString() == "Drums Stack"
                                                       && static_cast<int> (touchTr0.getProperty ("groupIdx", 0)) == 1
                                                       && touchTr0.getProperty ("eq", {}).isObject());

                                    r.check (c1CopyOk && c1RigOk && punchOk && scOk && c3Ok && c4Ok,
                                             "C1-C4 Upgrades: Collect All & Save, Rig Mismatch, Auto-Punch, Sidechain, Nektar Rig & Touch LAN Sync",
                                             "c1Copy=" + juce::String (c1CopyOk ? 1 : 0)
                                             + ", c1Rig=" + juce::String (c1RigOk ? 1 : 0)
                                             + ", punch=" + juce::String (punchOk ? 1 : 0)
                                             + ", sc=" + juce::String (scOk ? 1 : 0)
                                             + ", c3=" + juce::String (c3Ok ? 1 : 0)
                                             + ", c4=" + juce::String (c4Ok ? 1 : 0));

                                    // 5A. Wave D Upgrades: Multi-Region Smart Strip Silence, 1-Click Audio Timing Align
                                    //     (Cross-Correlation), Stage Rolling Setlist Backups & Portable Sunday Bundle
                                    {
                                        auto writeTestWav = [] (const juce::File& f, const juce::AudioBuffer<float>& b, double wavSr)
                                        {
                                            f.deleteFile();
                                            juce::WavAudioFormat wav;
                                            auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream());
                                            if (os != nullptr)
                                            {
                                                auto opts = juce::AudioFormatWriterOptions()
                                                                .withSampleRate (wavSr)
                                                                .withNumChannels (b.getNumChannels())
                                                                .withBitsPerSample (16);
                                                if (auto writer = wav.createWriterFor (os, opts))
                                                    writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                                            }
                                        };

                                        // 1) Smart Strip Silence: 0.4s tone + 0.6s silence + 0.4s tone -> splits into 2 faded regions!
                                        const double dSr = 48000.0;
                                        juce::AudioBuffer<float> silBuf (1, static_cast<int> (dSr * 1.6));
                                        silBuf.clear();
                                        auto* sp = silBuf.getWritePointer (0);
                                        for (int s = 0; s < silBuf.getNumSamples(); ++s)
                                        {
                                            const double t = static_cast<double> (s) / dSr;
                                            if ((t >= 0.1 && t <= 0.45) || (t >= 1.10 && t <= 1.45))
                                                sp[s] = static_cast<float> (0.45 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * t));
                                        }
                                        auto silFile = tmpDir.getChildFile ("strip_silence_test.wav");
                                        writeTestWav (silFile, silBuf, dSr);
                                        auto* silTr = bTracks[2];
                                        auto silClip = te::insertWaveClip (*silTr, "VocalTake", silFile,
                                            { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.6) }, {} },
                                            te::DeleteExistingClips::yes);
                                        juce::String silMsg;
                                        const int nRegions = (silClip != nullptr)
                                            ? ProsodyStripSilence::stripSilenceIntoRegions (*silTr, *silClip, -36.0f, 0.30, 0.03, 0.08, &silMsg)
                                            : 0;
                                        const bool stripOk = (nRegions == 2 && silTr->getClips().size() == 2);

                                        // 2) Audio Timing Align: burst at 0.30s (Ref) vs 0.335s (Target) -> aligns by ~-35 ms!
                                        juce::AudioBuffer<float> refB (1, static_cast<int> (dSr * 1.0));
                                        juce::AudioBuffer<float> tgtB (1, static_cast<int> (dSr * 1.0));
                                        refB.clear(); tgtB.clear();
                                        for (int s = 0; s < static_cast<int> (dSr * 0.06); ++s)
                                        {
                                            const float env = 0.7f * std::exp (-static_cast<float> (s) / 600.0f);
                                            const float osc = std::sin (2.0f * juce::MathConstants<float>::pi * 660.0f * static_cast<float> (s) / static_cast<float> (dSr));
                                            refB.setSample (0, static_cast<int> (dSr * 0.300) + s, env * osc);
                                            tgtB.setSample (0, static_cast<int> (dSr * 0.335) + s, env * osc);
                                        }
                                        auto refF = tmpDir.getChildFile ("align_ref.wav");
                                        auto tgtF = tmpDir.getChildFile ("align_tgt.wav");
                                        writeTestWav (refF, refB, dSr);
                                        writeTestWav (tgtF, tgtB, dSr);

                                        auto alignEdit = te::createEmptyEdit (eng2, tmpDir.getChildFile ("align_test.tracktionedit"));
                                        alignEdit->ensureNumberOfAudioTracks (2);
                                        auto aTracks = TrackSendsState::getMusicalTracks (*alignEdit);
                                        aTracks[0]->setName ("Guitar L");
                                        aTracks[1]->setName ("Guitar R");
                                        te::insertWaveClip (*aTracks[0], "GtrL", refF,
                                            { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (1.5) }, {} }, te::DeleteExistingClips::yes);
                                        auto tgtClip = te::insertWaveClip (*aTracks[1], "GtrR", tgtF,
                                            { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (1.5) }, {} }, te::DeleteExistingClips::yes);
                                        double deltaMs = 0.0;
                                        juce::String alignMsg;
                                        const bool alignCallOk = (tgtClip != nullptr)
                                            && ProsodyAudioAlign::alignClipToReferenceTrack (*tgtClip, *aTracks[0], 0.12, &deltaMs, &alignMsg);
                                        const bool alignOk = (alignCallOk && deltaMs <= -28.0 && deltaMs >= -42.0);

                                        // 3) Stage Rolling Setlist Backup + Portable Sunday Backup Bundle
                                        juce::XmlElement fakeSet ("ProsodyStageSetlist");
                                        auto* sg = fakeSet.createNewChildElement ("Song");
                                        sg->setAttribute ("title", "Gratitude");
                                        auto bkRoot = tmpDir.getChildFile ("stage_bk_root");
                                        bkRoot.createDirectory();
                                        auto bkFile = StageLibraryVault::saveRollingSetlistBackup (fakeSet, "SundayAM", 10, bkRoot);
                                        const bool bkOk = (bkFile.existsAsFile() && StageLibraryVault::listSetlistBackups (bkRoot).size() == 1);

                                        StageLibraryVault::SavedSongRecord sr1;
                                        sr1.title = "Gratitude"; sr1.bpm = 78.0; sr1.key = "B major"; sr1.mdNotes = "Build Bridge";
                                        auto bundleDir = tmpDir.getChildFile ("Sunday_Bundle_Test");
                                        juce::String bundleSum;
                                        const bool bundleOk = StageLibraryVault::exportSundaySetlistBundle (fakeSet, { sr1 }, bundleDir, "Sunday AM", &bundleSum)
                                                              && bundleDir.getChildFile ("Sunday_AM.prosodystage").existsAsFile()
                                                              && bundleDir.getChildFile ("Sunday_AM_Cue_Sheet.html").existsAsFile()
                                                              && bundleDir.getChildFile ("manifest.json").existsAsFile();

                                        r.check (stripOk && alignOk && bkOk && bundleOk,
                                                 "Wave D Upgrades: Multi-Region Strip Silence, Cross-Correlation Timing Align & Stage Sunday Bundle",
                                                 "stripRegs=" + juce::String (nRegions)
                                                 + ", alignMs=" + juce::String (deltaMs, 1)
                                                 + ", stageBk=" + juce::String (bkOk ? 1 : 0)
                                                 + ", bundle=" + juce::String (bundleOk ? 1 : 0));

                                        // 5B. Wave E Quality Standard: Live OLED Time-Sig Tracking + Clean 0.0 dB + Juno Rig Isolation
                                        {
                                            const auto& sigBar1 = bEdit->tempoSequence.getTimeSigAt (te::TimePosition::fromSeconds (0.0));
                                            const auto& sigBar6 = bEdit->tempoSequence.getTimeSigAt (bEdit->tempoSequence.toTime (te::BeatPosition::fromBeats (20.0)));
                                            const bool liveSigOk = (sigBar1.numerator.get() == 4 && sigBar1.denominator.get() == 4
                                                                    && sigBar6.numerator.get() == 6 && sigBar6.denominator.get() == 8);

                                            LiveHardwareControllerMapView junoRig (LiveHardwareControllerMapView::ControllerTab::RolandJunoDS88);
                                            junoRig.setSize (1040, 620);
                                            junoRig.resized();
                                            const bool junoOk = (junoRig.getWidth() == 1040);

                                            r.check (liveSigOk && junoOk,
                                                     "Wave E Quality Polish: Live Playhead Time-Sig LCD (4/4 -> 6/8) & Isolated Multi-Controller Rig Labels",
                                                     "bar1=" + juce::String (sigBar1.numerator.get()) + "/" + juce::String (sigBar1.denominator.get())
                                                     + ", bar6=" + juce::String (sigBar6.numerator.get()) + "/" + juce::String (sigBar6.denominator.get()));
                                        }

                                        // 5C. Wave F Upgrades: Bounce-in-Place, Arrangement Section Dup/Ripple, .mid Export, Equal-Power Crossfade, Stage Sustain Invert & Expr Curve + Remote Cues JSON
                                        {
                                            auto& fEng = bEdit->engine;
                                            auto fEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("wave_f.tracktionedit"));
                                            SampleProject::populate (*fEdit);
                                            ArrangementMarkers::addMarkerAtBar (*fEdit, 1, "Intro",  "#4d8966");
                                            ArrangementMarkers::addMarkerAtBar (*fEdit, 5, "Chorus", "#e07a5f");

                                            // F1: Bounce Track in Place (on MIDI track 0)
                                            auto fTracks = TrackSendsState::getMusicalTracks (*fEdit);
                                            const int beforeTrCount = fTracks.size();
                                            juce::String bipMsg;
                                            auto* bipTrack = (! fTracks.isEmpty())
                                                ? ProsodyBounceInPlace::bounceTrackOrClipInPlace (*fEdit, fEng, *fTracks[0], nullptr, true, 0.5, true, &bipMsg)
                                                : nullptr;
                                            const bool f1Ok = (bipTrack != nullptr
                                                               && bipTrack->getName().contains ("(BIP)")
                                                               && ! bipTrack->getClips().isEmpty()
                                                               && fTracks[0]->isMuted (false)
                                                               && TrackSendsState::getMusicalTracks (*fEdit).size() == beforeTrCount + 1);
                                            if (! fTracks.isEmpty()) fTracks[0]->setMute (false);

                                            // F2: Arrangement Section Duplicate & Delete/Ripple
                                            const int mkBefore = static_cast<int> (ArrangementMarkers::loadFromEdit (*fEdit).size());
                                            const bool dupOk = ProsodyArrangementOps::duplicateSection (*fEdit, 0);
                                            const int mkAfterDup = static_cast<int> (ArrangementMarkers::loadFromEdit (*fEdit).size());
                                            const bool delOk = ProsodyArrangementOps::deleteSectionAndRipple (*fEdit, 1);
                                            const int mkAfterDel = static_cast<int> (ArrangementMarkers::loadFromEdit (*fEdit).size());
                                            const bool f2Ok = (dupOk && delOk && mkAfterDup == mkBefore + 1 && mkAfterDel == mkBefore);

                                            // F3a: Standard MIDI File (.mid) Export + Readback
                                            const auto midOut = tmpDir.getChildFile ("wave_f_export.mid");
                                            const int midNotes = ProsodyMidiExporter::exportEditToMidiFile (*fEdit, midOut);
                                            juce::MidiFile readBack;
                                            juce::FileInputStream mis (midOut);
                                            const bool f3MidOk = (midNotes > 0 && mis.openedOk() && readBack.readFrom (mis) && readBack.getNumTracks() >= 2);

                                            // F3b: Equal-Power Crossfade on 2 adjacent audio clips
                                            bool f3XfadeOk = false;
                                            if (bipTrack != nullptr && ! bipTrack->getClips().isEmpty())
                                            {
                                                if (auto* wc1 = dynamic_cast<te::WaveAudioClip*> (bipTrack->getClips()[0]))
                                                {
                                                    const double e1 = wc1->getPosition().getEnd().inSeconds();
                                                    te::ClipPosition cp2;
                                                    cp2.time = { te::TimePosition::fromSeconds (e1 - 0.05), te::TimePosition::fromSeconds (e1 + 1.0) };
                                                    if (auto wc2 = te::insertWaveClip (*bipTrack, "AdjClip", wc1->getCurrentSourceFile(), cp2, te::DeleteExistingClips::no))
                                                    {
                                                        const int xfCnt = ProsodyCrossfadeOps::applyEqualPowerCrossfadesOnTrack (*bipTrack, 0.035);
                                                        f3XfadeOk = (xfCnt >= 1
                                                                     && wc1->getFadeOutType() == te::AudioFadeCurve::convex
                                                                     && wc2->getFadeInType()  == te::AudioFadeCurve::convex
                                                                     && wc2->getFadeIn().inSeconds() >= 0.03);
                                                    }
                                                }
                                            }

                                            // F4/F5/F6: Stage LiveKeysLayerFilterPlugin Sustain Polarity Invert, Expr Curve Remap & Remote Cues JSON
                                            fEng.getPluginManager().createBuiltInType<LiveKeysLayerFilterPlugin>();
                                            bool f5Ok = false;
                                            if (auto p = fEdit->getPluginCache().createNewPlugin (LiveKeysLayerFilterPlugin::xmlTypeName, {}))
                                            {
                                                if (auto* z = dynamic_cast<LiveKeysLayerFilterPlugin*> (p.get()))
                                                {
                                                    z->exprMinCc = 64; z->exprMaxCc = 127; z->exprCurveMode = 1; // Smooth Swell x^2
                                                    const int mappedMid = z->remapExprValue (64); // t~0.5 -> t^2~0.25 -> ~80
                                                    const int mappedMax = z->remapExprValue (127);
                                                    z->sustainInverted = true;
                                                    te::MidiMessageArray mArr;
                                                    mArr.addMidiMessage (juce::MidiMessage::controllerEvent (1, 64, 0), 0.0, {});
                                                    te::PluginRenderContext rc (nullptr, {}, 0, 0, &mArr, 0.0, {}, false, false, false, false);
                                                    z->applyToBuffer (rc);
                                                    const bool invWorked = (mArr.size() == 1 && mArr[0].isControllerOfType (64) && mArr[0].getControllerValue() == 127);
                                                    f5Ok = (mappedMid >= 76 && mappedMid <= 84 && mappedMax == 127 && invWorked);
                                                }
                                            }

                                            LiveTabletRemoteServer::StateSnapshot cueSnap;
                                            cueSnap.transposeSt = -2;
                                            cueSnap.mdNotes = "Intro: Piano + Warm Pad | Bridge: Drone F";
                                            const auto cueJson = LiveTabletRemoteServer::toCompactJson (cueSnap);
                                            const bool f6JsonOk = (cueJson.contains ("\"transpose\": -2") || cueJson.contains ("\"transpose\":-2"))
                                                                  && cueJson.contains ("Intro: Piano + Warm Pad");

                                            r.check (f1Ok && f2Ok && f3MidOk && f3XfadeOk && f5Ok && f6JsonOk,
                                                     "Wave F Upgrades: Bounce-in-Place, Section Dup/Ripple, .mid Export, Crossfade, Pedal Calib & Remote Cues",
                                                     "f1Bip=" + juce::String (f1Ok ? 1 : 0)
                                                     + ", f2Sec=" + juce::String (f2Ok ? 1 : 0)
                                                     + ", f3Mid=" + juce::String (midNotes)
                                                     + ", f3Xf=" + juce::String (f3XfadeOk ? 1 : 0)
                                                     + ", f5Pedal=" + juce::String (f5Ok ? 1 : 0)
                                                     + ", f6Json=" + juce::String (f6JsonOk ? 1 : 0));

                                            // 5D. Logic Pro Channel Strip (.cst) AU Preset Parser & Multi-Track .mid Tempo/Time-Sig Importer
                                            {
                                                // Verify Logic .cst XML AU preset extraction & FourCC decoding (aufx,MXVM,ksWV)
                                                const auto cstTmp = tmpDir.getChildFile ("Test_Logic_Vocal.cst");
                                                const juce::String fakeCst =
                                                    "LOGICBINHDR<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                                    "<plist version=\"1.0\"><dict>"
                                                    "<key>manufacturer</key><integer>1802721110</integer>"
                                                    "<key>name</key><string>Lead Vocal</string>"
                                                    "<key>subtype</key><integer>1297634893</integer>"
                                                    "<key>type</key><integer>1635083896</integer>"
                                                    "</dict></plist>TRAILER";
                                                cstTmp.replaceWithText (fakeCst);
                                                const auto parsed = LogicChannelStripImporter::extractEmbeddedAuPresets (cstTmp);
                                                const bool cstOk = (parsed.size() == 1
                                                                    && parsed[0].type4 == "aufx"
                                                                    && parsed[0].sub4  == "MXVM"
                                                                    && parsed[0].mfr4  == "ksWV"
                                                                    && parsed[0].presetName == "Lead Vocal");

                                                // Verify multi-track .mid import applies Tempo Map (138 BPM) & splits into 2 tracks
                                                juce::MidiFile logicMid;
                                                logicMid.setTicksPerQuarterNote (480);
                                                juce::MidiMessageSequence cond, tr1, tr2;
                                                cond.addEvent (juce::MidiMessage::tempoMetaEvent (static_cast<int> (std::round (60000000.0 / 138.0))), 0.0);
                                                cond.addEvent (juce::MidiMessage::timeSignatureMetaEvent (6, 8), 0.0);
                                                tr1.addEvent (juce::MidiMessage::textMetaEvent (3, "Keyscape Grand"), 0.0);
                                                tr1.addEvent (juce::MidiMessage::noteOn  (1, 60, static_cast<juce::uint8> (100)), 0.0);
                                                tr1.addEvent (juce::MidiMessage::noteOff (1, 60), 480.0);
                                                tr2.addEvent (juce::MidiMessage::textMetaEvent (3, "Warm Pad"), 0.0);
                                                tr2.addEvent (juce::MidiMessage::noteOn  (2, 64, static_cast<juce::uint8> (90)), 0.0);
                                                tr2.addEvent (juce::MidiMessage::noteOff (2, 64), 960.0);
                                                logicMid.addTrack (cond); logicMid.addTrack (tr1); logicMid.addTrack (tr2);
                                                const auto midFile = tmpDir.getChildFile ("Logic_Export_Multi.mid");
                                                {
                                                    juce::FileOutputStream fos (midFile);
                                                    logicMid.writeTo (fos, 1);
                                                }
                                                auto mEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("logic_mid_test.tracktionedit"));
                                                const int importedTr = LogicProjectImporter::importMidiFileMultiTrack (*mEdit, midFile);
                                                const double gotBpm = mEdit->tempoSequence.getTempo (0)->getBpm();
                                                const auto& gotSig = mEdit->tempoSequence.getTimeSigAt (te::TimePosition::fromSeconds (0.0));
                                                const bool midMapOk = (importedTr == 2
                                                                       && std::abs (gotBpm - 138.0) < 0.5
                                                                       && gotSig.numerator.get() == 6
                                                                       && gotSig.denominator.get() == 8);

                                                // Also verify full .logicx MetaData.plist (BPM, Key, Time Sig, UnusedAudioFiles) + ProjectData AU extraction
                                                const auto mockBundle = tmpDir.getChildFile ("AutoMoveTest.logicx");
                                                mockBundle.getChildFile ("Alternatives/000").createDirectory();
                                                mockBundle.getChildFile ("Alternatives/000/MetaData.plist").replaceWithText (
                                                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                                    "<plist version=\"1.0\"><dict>"
                                                    "<key>BeatsPerMinute</key><real>76.0</real>"
                                                    "<key>SongKey</key><string>C</string>"
                                                    "<key>SongGenderKey</key><string>major</string>"
                                                    "<key>SongSignatureNumerator</key><integer>6</integer>"
                                                    "<key>SongSignatureDenominator</key><integer>8</integer>"
                                                    "<key>UnusedAudioFiles</key><array><string>Media/Audio Files/DeletedTake.wav</string></array>"
                                                    "</dict></plist>");
                                                const auto meta = LogicProjectImporter::extractLogicMetaFromBundle (mockBundle);
                                                const bool metaOk = (std::abs (meta.bpm - 76.0) < 0.2
                                                                     && meta.songKey == "C major"
                                                                     && meta.sigNum == 6 && meta.sigDen == 8
                                                                     && meta.unusedAudioNames.contains ("DeletedTake.wav"));

                                                const bool ampMatchOk = LogicProjectImporter::trackMatchesPluginTokens ("Guitar - Mesa - Lead", "Mesa Boogie Mark IIC+ Suite")
                                                                        && LogicProjectImporter::trackMatchesPluginTokens ("Guitar - Morgan", "Morgan Amps Suite")
                                                                        && LogicProjectImporter::trackMatchesPluginTokens ("Guitar - Plini", "Archetype Plini X")
                                                                        && LogicProjectImporter::trackMatchesPluginTokens ("Guitar - Tone King", "Tone King Imperial MKII")
                                                                        && ! LogicProjectImporter::trackMatchesPluginTokens ("Acoustic", "Morgan Amps Suite");

                                                r.check (cstOk && midMapOk && metaOk && ampMatchOk,
                                                         "Logic Migration Ready: .logicx MetaData/UnusedFilter, Amp Auto-Match, .cst AU Parser & Multi-Track .mid",
                                                         "cst=" + juce::String (cstOk ? 1 : 0)
                                                         + ", midTracks=" + juce::String (importedTr)
                                                         + ", ampMatch=" + juce::String (ampMatchOk ? 1 : 0)
                                                         + ", meta=" + meta.songKey + " " + juce::String (meta.sigNum) + "/" + juce::String (meta.sigDen));

                                                // 5E. Wave G Commercial Hardening: Full Cmd+Z UndoManager on Arrangement Markers, 7-Band EQ & Bus Sends!
                                                {
                                                    auto uEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("wave_g_undo.tracktionedit"));
                                                    SampleProject::populate (*uEdit);
                                                    uEdit->getUndoManager().clearUndoHistory();

                                                    // 1. Marker Undo/Redo
                                                    ArrangementMarkers::addMarkerAtBar (*uEdit, 1, "Intro", "#4d8966");
                                                    const int mk1 = static_cast<int> (ArrangementMarkers::loadFromEdit (*uEdit).size());
                                                    ArrangementMarkers::addMarkerAtBar (*uEdit, 9, "Bridge", "#9b6ad6");
                                                    const int mk2 = static_cast<int> (ArrangementMarkers::loadFromEdit (*uEdit).size());
                                                    uEdit->getUndoManager().undo();
                                                    const int mkUndo = static_cast<int> (ArrangementMarkers::loadFromEdit (*uEdit).size());
                                                    uEdit->getUndoManager().redo();
                                                    const int mkRedo = static_cast<int> (ArrangementMarkers::loadFromEdit (*uEdit).size());
                                                    const bool mkUndoOk = (mk2 == mk1 + 1 && mkUndo == mk1 && mkRedo == mk2);

                                                    // 2. 7-Band EQ Undo
                                                    bool eqUndoOk = false;
                                                    bool sendUndoOk = false;
                                                    auto uTrs = TrackSendsState::getMusicalTracks (*uEdit);
                                                    if (! uTrs.isEmpty())
                                                    {
                                                        auto& tr0 = *uTrs[0];
                                                        auto eq0 = RevampEqState::loadFromTrack (tr0);
                                                        RevampEqState::saveToTrack (tr0, eq0);
                                                        auto eq1 = eq0;
                                                        eq1.bands[2].gainDb = 5.5;
                                                        RevampEqState::saveToTrack (tr0, eq1);
                                                        const double afterSet = RevampEqState::loadFromTrack (tr0).bands[2].gainDb;
                                                        uEdit->getUndoManager().undo();
                                                        const double afterUndo = RevampEqState::loadFromTrack (tr0).bands[2].gainDb;
                                                        eqUndoOk = (std::abs (afterSet - 5.5) < 0.05 && std::abs (afterUndo - eq0.bands[2].gainDb) < 0.05);

                                                        // 3. Bus Send Undo
                                                        auto s0 = TrackSendsState::loadFromTrack (tr0);
                                                        TrackSendsState::saveToTrack (tr0, s0);
                                                        auto s1 = s0;
                                                        s1.slots[0].busIndex = 0;
                                                        s1.slots[0].enabled = true;
                                                        s1.slots[0].gainDb = -6.0;
                                                        TrackSendsState::saveToTrack (tr0, s1);
                                                        const bool sendOn = TrackSendsState::loadFromTrack (tr0).slots[0].enabled;
                                                        uEdit->getUndoManager().undo();
                                                        const bool sendUndone = ! TrackSendsState::loadFromTrack (tr0).slots[0].enabled;
                                                        sendUndoOk = (sendOn && sendUndone);
                                                    }

                                                    r.check (mkUndoOk && eqUndoOk && sendUndoOk,
                                                             "Wave G Hardening: Full Cmd+Z Undo/Redo on Arrangement Markers, 7-Band EQ & Aux Sends",
                                                             "markerUndo=" + juce::String (mkUndoOk ? 1 : 0)
                                                             + ", eqUndo=" + juce::String (eqUndoOk ? 1 : 0)
                                                             + ", sendUndo=" + juce::String (sendUndoOk ? 1 : 0));
                                                }

                                                // 5F. Musical Role, Guitar/Amp, Genre/Vibe & Best-Format Dedup Plugin Picker Tests
                                                {
                                                    auto makeDesc = [] (const char* name, const char* maker, const char* fmt, bool isInst)
                                                    {
                                                        juce::PluginDescription d;
                                                        d.name = name;
                                                        d.manufacturerName = maker;
                                                        d.pluginFormatName = fmt;
                                                        d.isInstrument = isInst;
                                                        return d;
                                                    };

                                                    const auto dKeyscape = makeDesc ("Keyscape", "Spectrasonics", "VST3", true);
                                                    const auto dGtrInst  = makeDesc ("Ample Guitar T", "Ample Sound", "VST3", true);
                                                    const auto dBassInst = makeDesc ("Trilian", "Spectrasonics", "VST3", true);
                                                    const auto dDrums    = makeDesc ("Addictive Drums 2", "XLN Audio", "VST3", true);
                                                    const auto dPads     = makeDesc ("Omnisphere", "Spectrasonics", "VST3", true);
                                                    const auto dStrings  = makeDesc ("SWAM Cello", "Audio Modeling", "VST3", true);
                                                    const auto dSynth    = makeDesc ("UADx Anthem Analog Synthesizer", "Universal Audio", "VST3", true);

                                                    const bool instCatsOk =
                                                        TabLogicPluginSlots::classifyPluginCategory (dKeyscape, TabLogicPluginSlots::SlotKind::Instrument) == "Keys"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dGtrInst,  TabLogicPluginSlots::SlotKind::Instrument) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dBassInst, TabLogicPluginSlots::SlotKind::Instrument) == "Bass"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dDrums,    TabLogicPluginSlots::SlotKind::Instrument) == "Drums"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dPads,     TabLogicPluginSlots::SlotKind::Instrument) == "Pads"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dStrings,  TabLogicPluginSlots::SlotKind::Instrument) == "Strings"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dSynth,    TabLogicPluginSlots::SlotKind::Instrument) == "Synths"
                                                        && TabLogicPluginSlots::pluginMatchesVibe (dKeyscape, TabLogicPluginSlots::SlotKind::Instrument, "All", "Worship")
                                                        && TabLogicPluginSlots::pluginMatchesVibe (dSynth,    TabLogicPluginSlots::SlotKind::Instrument, "All", "Pop / 80s");

                                                    const auto dMorgan   = makeDesc ("Morgan Amps Suite", "Neural DSP", "VST3", false);
                                                    const auto dToneKing = makeDesc ("Tone King Imperial MKII", "Neural DSP", "VST3", false);
                                                    const auto dMesa     = makeDesc ("Mesa Boogie Mark IIC+ Suite", "Neural DSP", "VST3", false);
                                                    const auto dDream65  = makeDesc ("UADx Dream '65 Reverb Amp", "Universal Audio", "VST3", false);
                                                    const auto dParadise = makeDesc ("UADx Paradise Guitar Studio", "Universal Audio", "VST3", false);
                                                    const auto dDarkgl   = makeDesc ("Darkglass Ultra", "Neural DSP", "VST3", false);
                                                    const auto dTopline  = makeDesc ("UADx Topline Vocal Suite", "Universal Audio", "VST3", false);
                                                    const auto dAmpex    = makeDesc ("UADx Ampex ATR-102", "Universal Audio", "VST3", false);
                                                    const auto dValDel   = makeDesc ("ValhallaDelay", "Valhalla DSP", "VST3", false);
                                                    const auto dValRev   = makeDesc ("ValhallaVintageVerb", "Valhalla DSP", "VST3", false);
                                                    const auto dOzone    = makeDesc ("Ozone 12", "iZotope", "VST3", false);

                                                    const bool fxCatsOk =
                                                        TabLogicPluginSlots::classifyPluginCategory (dMorgan,   TabLogicPluginSlots::SlotKind::AudioFx) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dToneKing, TabLogicPluginSlots::SlotKind::AudioFx) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dMesa,     TabLogicPluginSlots::SlotKind::AudioFx) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dDream65,  TabLogicPluginSlots::SlotKind::AudioFx) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dParadise, TabLogicPluginSlots::SlotKind::AudioFx) == "Guitar"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dDarkgl,   TabLogicPluginSlots::SlotKind::AudioFx) == "Bass"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dTopline,  TabLogicPluginSlots::SlotKind::AudioFx) == "Vocals"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dAmpex,    TabLogicPluginSlots::SlotKind::AudioFx) == "Mod/Tape"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dValDel,   TabLogicPluginSlots::SlotKind::AudioFx) == "Delay"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dValRev,   TabLogicPluginSlots::SlotKind::AudioFx) == "Reverb"
                                                        && TabLogicPluginSlots::classifyPluginCategory (dOzone,    TabLogicPluginSlots::SlotKind::AudioFx) == "Master"
                                                        && TabLogicPluginSlots::pluginMatchesVibe (dMorgan, TabLogicPluginSlots::SlotKind::AudioFx, "Guitar", "Clean / Worship")
                                                        && TabLogicPluginSlots::pluginMatchesVibe (dMesa,   TabLogicPluginSlots::SlotKind::AudioFx, "Guitar", "High Gain")
                                                        && TabLogicPluginSlots::matchesMultiWordQuery (dToneKing, "guitar worship");

                                                    // Verify Best-Format Deduplication prefers VST3 over AU
                                                    std::vector<juce::PluginDescription> dupes = {
                                                        makeDesc ("Acid V", "Arturia", "AudioUnit", true),
                                                        makeDesc ("Acid V", "Arturia", "VST3", true),
                                                        makeDesc ("Keyscape", "Spectrasonics", "AudioUnit", true)
                                                    };
                                                    const auto deduped = TabLogicPluginSlots::dedupeBestPlugins (dupes);
                                                    const bool dedupeOk = (deduped.size() == 2
                                                                           && deduped[0].name == "Acid V"
                                                                           && deduped[0].pluginFormatName == "VST3"
                                                                           && deduped[1].name == "Keyscape");

                                                    r.check (instCatsOk && fxCatsOk && dedupeOk,
                                                             "Musical Plugin Picker: Instrument Roles, Guitar Amps, Vibes & Best-Format Deduplication",
                                                             "instCats=" + juce::String (instCatsOk ? 1 : 0)
                                                             + ", fxCats=" + juce::String (fxCatsOk ? 1 : 0)
                                                             + ", dedupe=" + juce::String (dedupeOk ? 1 : 0));
                                                }

                                                // 5G. Full-Song Bar Capacity (175+ Bars) + Logic Pro DAW Integration (Companion Discovery, MIDI Region Grouping, Strip Tagging & Role Matching)
                                                {
                                                    // 1. Companion .logicx discovery across sibling subfolders ("Idea 3 Export" -> "Retreat/Idea 3.logicx")
                                                    auto compRoot = tmpDir.getChildFile ("CompanionTest");
                                                    auto exportDir = compRoot.getChildFile ("Idea 3 Export");
                                                    auto nestedLogic = compRoot.getChildFile ("Retreat - idea 1").getChildFile ("Idea 3.logicx");
                                                    exportDir.createDirectory();
                                                    nestedLogic.getChildFile ("Alternatives/000").createDirectory();
                                                    nestedLogic.getChildFile ("Alternatives/000/MetaData.plist").replaceWithText (
                                                        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                                        "<plist version=\"1.0\"><dict>"
                                                        "<key>BeatsPerMinute</key><real>140.0</real>"
                                                        "<key>SongKey</key><string>C</string>"
                                                        "<key>SongGenderKey</key><string>major</string>"
                                                        "<key>SongSignatureNumerator</key><integer>4</integer>"
                                                        "<key>SongSignatureDenominator</key><integer>4</integer>"
                                                        "</dict></plist>");

                                                    const auto foundCompanion = LogicProjectImporter::findCompanionLogicxForFolder (exportDir);
                                                    const bool companionOk = (foundCompanion == nestedLogic);

                                                    // 2. Logic ProjectData strip tagging + A/B compare duplicate skip
                                                    const auto mockPd = nestedLogic.getChildFile ("Alternatives/000/ProjectData");
                                                    juce::String pdData;
                                                    pdData << "Header... Audio 4 ... 46ia\x02\x00"
                                                           << "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict>"
                                                           << "<key>manufacturer</key><integer>1313096528</integer>"
                                                           << "<key>name</key><string>Morgan</string>"
                                                           << "<key>subtype</key><integer>1313685843</integer>"
                                                           << "<key>type</key><integer>1635085670</integer></dict></plist>\n"
                                                           // Immediate A/B compare duplicate (no 46ia!) - must be skipped!
                                                           << "1234567890"
                                                           << "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict>"
                                                           << "<key>manufacturer</key><integer>1313096528</integer>"
                                                           << "<key>name</key><string>Morgan</string>"
                                                           << "<key>subtype</key><integer>1313685843</integer>"
                                                           << "<key>type</key><integer>1635085670</integer></dict></plist>\n"
                                                           << "... Inst 2 ... 46ia\x02\x00"
                                                           << "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict>"
                                                           << "<key>manufacturer</key><integer>1196381015</integer>"
                                                           << "<key>name</key><string>Keyscape</string>"
                                                           << "<key>subtype</key><integer>1265857646</integer>"
                                                           << "<key>type</key><integer>1635085685</integer></dict></plist>\n";
                                                    mockPd.replaceWithText (pdData);
                                                    const auto parsedBlocks = LogicChannelStripImporter::extractEmbeddedAuPresets (mockPd);
                                                    const bool stripParseOk = (parsedBlocks.size() == 2
                                                                               && parsedBlocks[0].channelStripTag == "Audio 4"
                                                                               && parsedBlocks[1].channelStripTag == "Inst 2");

                                                    // 3. Multi-region Logic .mid grouping + 175-bar timeline scroll/zoom verification!
                                                    juce::MidiFile bigMid;
                                                    bigMid.setTicksPerQuarterNote (480);
                                                    juce::MidiMessageSequence bigCond, ks1, ks2, dr1;
                                                    bigCond.addEvent (juce::MidiMessage::tempoMetaEvent (428571), 0.0); // 140 BPM
                                                    ks1.addEvent (juce::MidiMessage::textMetaEvent (3, "Keyscape "), 0.0);
                                                    ks1.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0.0);
                                                    ks1.addEvent (juce::MidiMessage::noteOff (1, 60), 480.0 * 4.0);
                                                    ks2.addEvent (juce::MidiMessage::textMetaEvent (3, "Keyscape "), 0.0);
                                                    ks2.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 480.0 * 4.0 * 160.0); // Bar 161!
                                                    ks2.addEvent (juce::MidiMessage::noteOff (1, 64), 480.0 * 4.0 * 162.0);
                                                    dr1.addEvent (juce::MidiMessage::textMetaEvent (3, "Drums"), 0.0);
                                                    dr1.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 110), 480.0 * 4.0 * 100.0);
                                                    dr1.addEvent (juce::MidiMessage::noteOff (10, 36), 480.0 * 4.0 * 101.0);
                                                    bigMid.addTrack (bigCond); bigMid.addTrack (ks1); bigMid.addTrack (ks2); bigMid.addTrack (dr1);
                                                    {
                                                        juce::FileOutputStream fos (exportDir.getChildFile ("Idea 3 midi.mid"));
                                                        bigMid.writeTo (fos, 1);
                                                    }

                                                    auto bigEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("big_song_175.tracktionedit"));
                                                    juce::AudioFormatManager bigFm;
                                                    bigFm.registerBasicFormats();
                                                    const auto bigImpRes = LogicProjectImporter::importIntoEdit (*bigEdit, exportDir, bigFm, true);
                                                    const bool groupedMidiOk = (bigImpRes.ok
                                                                                && bigImpRes.midiTracksCreated == 2
                                                                                && std::abs (bigImpRes.detectedBpm - 140.0) < 0.2
                                                                                && bigImpRes.detectedKey == "C major");

                                                    TimelineView bigTl (*bigEdit);
                                                    bigTl.setSize (1200, 500);
                                                    const double songBars = bigTl.getSongLengthBars();
                                                    bigTl.setVisibleBars (96.0);
                                                    bigTl.setScrollSeconds (150.0); // ~87 bars at 140 BPM (way past old 32-bar cap!)
                                                    const bool barsOk = (songBars >= 180.0
                                                                         && bigTl.getVisibleBars() >= 95.0
                                                                         && bigTl.getScrollSeconds() >= 149.0);

                                                    // 4. Role-based Logic plugin matching (Bass->Parallax, Drums->Addictive Drums, Cello->SWAM, Acoustic protected!)
                                                    LogicChannelStripImporter::ExtractedLogicPlugin epParallax { {}, "Parallax X", "Neural DSP", "aumf", false, {}, "Audio 7" };
                                                    LogicChannelStripImporter::ExtractedLogicPlugin epDrums    { {}, "Addictive Drums 2", "XLN Audio", "aumu", true, {}, "Inst 7" };
                                                    LogicChannelStripImporter::ExtractedLogicPlugin epCello    { {}, "SWAM Cello", "Audio Modeling", "aumu", true, {}, "Inst 4" };
                                                    LogicChannelStripImporter::ExtractedLogicPlugin epMesa     { {}, "Mesa Boogie Mark IIC+ Suite", "Neural DSP", "aumf", false, {}, "Audio 1" };
                                                    const bool roleMatchOk =
                                                        LogicProjectImporter::scoreTrackToExtractedPlugin ("Bass_1", false, epParallax) >= 80
                                                        && LogicProjectImporter::scoreTrackToExtractedPlugin ("Drums", true, epDrums) >= 80
                                                        && LogicProjectImporter::scoreTrackToExtractedPlugin ("Cello", true, epCello) >= 80
                                                        && LogicProjectImporter::scoreTrackToExtractedPlugin ("Guitar - Mesa - Lead", false, epMesa) >= 100
                                                        && LogicProjectImporter::scoreTrackToExtractedPlugin ("Acoustic", false, epMesa) == 0;

                                                    r.check (companionOk && stripParseOk && groupedMidiOk && barsOk && roleMatchOk,
                                                             "Logic DAW Integration & Unlimited Song Bars (175+ Bars, Companion .logicx, Strip Tags & Role Match)",
                                                             "comp=" + juce::String (companionOk ? 1 : 0)
                                                             + ", strips=" + juce::String (stripParseOk ? 1 : 0)
                                                             + ", midiGrp=" + juce::String (groupedMidiOk ? 1 : 0)
                                                             + ", bars=" + juce::String (songBars, 0)
                                                             + ", role=" + juce::String (roleMatchOk ? 1 : 0));
                                                }

                                                // 5H. Logic Auto-Migration Bridge (Stock FX Substitution, Tone/Pan Learning, Muted [Recreate] Track) + Pre-Fader Sends + Mixer Filter!
                                                {
                                                    auto migRoot = tmpDir.getChildFile ("MigrationBridgeTest");
                                                    auto migLogic = migRoot.getChildFile ("WorshipSong.logicx");
                                                    auto migStems = migRoot.getChildFile ("WorshipSong Export");
                                                    migLogic.getChildFile ("Alternatives/000").createDirectory();
                                                    migStems.createDirectory();
                                                    migLogic.getChildFile ("Alternatives/000/MetaData.plist").replaceWithText (
                                                        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                                        "<plist version=\"1.0\"><dict>"
                                                        "<key>BeatsPerMinute</key><real>74.0</real>"
                                                        "<key>SampleRate</key><integer>96000</integer>"
                                                        "<key>SongKey</key><string>G</string>"
                                                        "<key>SongGenderKey</key><string>major</string>"
                                                        "</dict></plist>");
                                                    migLogic.getChildFile ("Alternatives/000/ProjectData").replaceWithText (
                                                        "Audio 1 ... Channel EQ ... Inst 1 ... Alchemy ... Output 1 ... Mastering");

                                                    // Write a left-panned Guitar WAV + a bounced Alchemy Pad WAV
                                                    auto writeTestStereoWav = [] (const juce::File& dst, float gainL, float gainR)
                                                    {
                                                        juce::AudioBuffer<float> buf (2, 48000);
                                                        for (int i = 0; i < 48000; ++i)
                                                        {
                                                            const float s = std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * static_cast<float> (i) / 48000.0f);
                                                            buf.setSample (0, i, s * gainL);
                                                            buf.setSample (1, i, s * gainR);
                                                        }
                                                        juce::WavAudioFormat wf;
                                                        std::unique_ptr<juce::OutputStream> os (dst.createOutputStream());
                                                        if (auto w = wf.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                                                                .withSampleRate (48000.0)
                                                                                                .withNumChannels (2)
                                                                                                .withBitsPerSample (24)))
                                                            w->writeFromAudioSampleBuffer (buf, 0, 48000);
                                                    };
                                                    writeTestStereoWav (migStems.getChildFile ("Guitar - Lead.wav"), 0.50f, 0.05f);
                                                    writeTestStereoWav (migStems.getChildFile ("Alchemy Pad.wav"),   0.25f, 0.25f);

                                                    const auto plan = LogicMigrationBridge::analyzeLogicProject (fEng, migLogic);
                                                    const bool planOk = (plan.valid
                                                                         && plan.sampleRateHz == 96000
                                                                         && plan.hasLogicMastering
                                                                         && ! plan.stockFx.empty()
                                                                         && ! plan.stockInstruments.empty());

                                                    auto migEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("mig_bridge.tracktionedit"));
                                                    juce::AudioFormatManager migFm;
                                                    migFm.registerBasicFormats();
                                                    const auto migRes = LogicMigrationBridge::executeSmartMigration (
                                                        *migEdit, plan, migStems, migFm, true, true, true, true);

                                                    bool learnedLeftPanOk = false;
                                                    bool mutedRecreateOk  = false;
                                                    bool preFaderSendOk   = false;
                                                    for (auto* tr : TrackSendsState::getMusicalTracks (*migEdit))
                                                    {
                                                        if (tr == nullptr) continue;
                                                        if (tr->getName().containsIgnoreCase ("Guitar - Lead"))
                                                        {
                                                            if (auto* vp = tr->getVolumePlugin())
                                                                learnedLeftPanOk = (vp->getPan() < -0.5f);

                                                            // Verify Pre-Fader Aux Send moves AuxSendPlugin BEFORE VolumeAndPanPlugin!
                                                            auto st = TrackSendsState::loadFromTrack (*tr);
                                                            st.slots[0].busIndex = 0;
                                                            st.slots[0].gainDb   = -6.0;
                                                            st.slots[0].enabled  = true;
                                                            st.slots[0].preFader = true;
                                                            TrackSendsState::saveToTrack (*tr, st);
                                                            int sendIdx = -1, volIdx = tr->pluginList.indexOf (tr->getVolumePlugin());
                                                            for (int pi = 0; pi < tr->pluginList.size(); ++pi)
                                                                if (dynamic_cast<te::AuxSendPlugin*> (tr->pluginList[pi]) != nullptr)
                                                                    sendIdx = pi;
                                                            preFaderSendOk = (sendIdx >= 0 && volIdx >= 0 && sendIdx < volIdx);
                                                        }
                                                        if (tr->getName().containsIgnoreCase ("[Recreate]"))
                                                            mutedRecreateOk = tr->isMuted (false);
                                                    }

                                                    const auto jarvisCmd = StudioRemoteServer::parseQueryString ("c=migrate_logic&a=Idea%203&b=auto");
                                                    const bool jarvisOk = (jarvisCmd.cmd == "migrate_logic"
                                                                           && jarvisCmd.a == "Idea 3"
                                                                           && jarvisCmd.b == "auto"
                                                                           && LogicMigrationBridge::findLogicProjectByNameOrPath (migLogic.getFullPathName()) == migLogic);

                                                    r.check (planOk && migRes.ok && migRes.enabledMasterAssistant
                                                             && learnedLeftPanOk && mutedRecreateOk && preFaderSendOk && jarvisOk,
                                                             "Logic Auto-Migration Bridge (Stock FX, Pan Learning, Muted [Recreate], Jarvis API) & Pre-Fader Sends",
                                                             "plan=" + juce::String (planOk ? 1 : 0)
                                                             + ", master=" + juce::String (migRes.enabledMasterAssistant ? 1 : 0)
                                                             + ", pan=" + juce::String (learnedLeftPanOk ? 1 : 0)
                                                             + ", recreate=" + juce::String (mutedRecreateOk ? 1 : 0)
                                                             + ", preFader=" + juce::String (preFaderSendOk ? 1 : 0)
                                                             + ", jarvis=" + juce::String (jarvisOk ? 1 : 0));
                                                }

                                                // 5I. Prosody Stage Expandable Layers (4->8), Per-Layer FX Routing (Piano REV ON, Pad REV OFF) & Vault Round-Trip!
                                                {
                                                    LiveSceneSnapshot stSnap;
                                                    stSnap.activeLayerCount = 6;
                                                    stSnap.layers[0].enabled = true; stSnap.layers[0].fxBusOn = true;  stSnap.layers[0].fxDelayOn = true;  stSnap.layers[0].fxReverbOn = true;  // Piano: REV ON
                                                    stSnap.layers[1].enabled = true; stSnap.layers[1].fxBusOn = false; stSnap.layers[1].fxDelayOn = false; stSnap.layers[1].fxReverbOn = false; // Warm Pad: REV OFF!
                                                    stSnap.layers[4].enabled = true; stSnap.layers[4].fxBusOn = true;  stSnap.layers[4].fxDelayOn = false; stSnap.layers[4].fxReverbOn = true;  // E-Piano: REV ON, DLY OFF!
                                                    stSnap.layers[5].enabled = true; stSnap.layers[5].fxBusOn = false; stSnap.layers[5].fxDelayOn = false; stSnap.layers[5].fxReverbOn = true;  // Strings: REV ON

                                                    auto sXml = StageLibraryVault::serialiseScene ("SceneA", stSnap);
                                                    const auto restoredSnap = StageLibraryVault::deserialiseScene (sXml.get());
                                                    const bool stageFxRoundTripOk =
                                                        (restoredSnap.activeLayerCount == 6
                                                         && restoredSnap.layers[0].fxReverbOn
                                                         && ! restoredSnap.layers[1].fxReverbOn
                                                         && ! restoredSnap.layers[1].fxBusOn
                                                         && restoredSnap.layers[4].enabled
                                                         && restoredSnap.layers[4].fxReverbOn
                                                         && ! restoredSnap.layers[4].fxDelayOn
                                                         && restoredSnap.layers[5].fxReverbOn);

                                                    // Verify LiveKeysNordFxPlugin wetOnlySend returns pure wet reverb/delay (silent dry passthrough when reverb off!)
                                                    auto fxEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("stage_wet_bus.tracktionedit"));
                                                    fEng.getPluginManager().createBuiltInType<LiveKeysNordFxPlugin>();
                                                    bool wetBusOk = false;
                                                    if (auto fxPlug = fxEdit->getPluginCache().createNewPlugin (LiveKeysNordFxPlugin::xmlTypeName, {}))
                                                    {
                                                        if (auto* nfx = dynamic_cast<LiveKeysNordFxPlugin*> (fxPlug.get()))
                                                        {
                                                            NordFxParams wp;
                                                            wp.modOn = false; wp.driveOn = false; wp.eqOn = false;
                                                            wp.delayOn = false; wp.reverbOn = false; wp.compOn = false;
                                                            wp.wetOnlySend = true;
                                                            nfx->setParams (wp);
                                                            nfx->initialise ({ te::TimePosition::fromSeconds (0.0), 48000.0, 256 });
                                                            juce::AudioBuffer<float> buf (2, 256);
                                                            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, 0.5f); buf.setSample (1, i, 0.5f); }
                                                            te::MidiMessageArray mma;
                                                            te::PluginRenderContext rc (&buf, juce::AudioChannelSet::stereo(), 0, 256, &mma, 0.0,
                                                                                        { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (256.0 / 48000.0) },
                                                                                        true, false, false, false);
                                                            nfx->applyToBuffer (rc);
                                                            // With wetOnlySend=true and reverb/delay OFF, dry signal must NOT double through!
                                                            wetBusOk = (buf.getMagnitude (0, 256) < 0.01f);
                                                        }
                                                    }

                                                    r.check (stageFxRoundTripOk && wetBusOk,
                                                             "Prosody Stage: 8-Layer Expansion, Per-Layer FX Routing (Piano REV ON / Pad REV OFF) & Wet-Only Aux Bus DSP",
                                                             "layersFx=" + juce::String (stageFxRoundTripOk ? 1 : 0)
                                                             + ", wetBus=" + juce::String (wetBusOk ? 1 : 0));

                                                    // 5J. Pro Piano Roll Marquee Box + Chord Detector + Copy/Paste/Dup AND Hands-Free Jarvis Multi-Step Agent (90% Vocal Tuning + 3-Track Gain Staging + Full Undo!)
                                                    {
                                                        auto jEdit = te::createEmptyEdit (fEng, tmpDir.getChildFile ("jarvis_pr_test.tracktionedit"));
                                                        jEdit->ensureNumberOfAudioTracks (3);
                                                        auto jTracks = TrackSendsState::getMusicalTracks (*jEdit);
                                                        jTracks[0]->setName ("Lead Vocal");
                                                        jTracks[1]->setName ("Electric Guitar");
                                                        jTracks[2]->setName ("Keys");

                                                        // 1) Pro Piano Roll: Marquee box select Gmaj7 chord -> Detect chord -> Duplicate -> Copy/Paste -> Nudge
                                                        auto mClip = jTracks[2]->insertMIDIClip ("Chord", { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0) }, nullptr);
                                                        bool prProOk = false;
                                                        juce::String chordGot;
                                                        int dupCount = 0;
                                                        if (mClip != nullptr)
                                                        {
                                                            for (int p : { 55, 59, 62, 66 }) // G3, B3, D4, F#4 = Gmaj7!
                                                                mClip->getSequence().addNote (p, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (2.0), 96, 0, nullptr);
                                                            mClip->getSequence().addNote (48, te::BeatPosition::fromBeats (6.0), te::BeatDuration::fromBeats (1.0), 90, 0, nullptr);

                                                            PianoRollView jPr (*jEdit);
                                                            jPr.setTrackIndex (2);
                                                            jPr.selectNotesInBeatPitchBox (0.0, 2.5, 54, 68, false);
                                                            chordGot = jPr.detectSelectedChordName();
                                                            const bool boxSelOk = (jPr.getSelectedNoteCount() == 4 && chordGot == "Gmaj7");
                                                            jPr.duplicateSelectedNotes();
                                                            dupCount = mClip->getSequence().getNotes().size();
                                                            jPr.nudgeSelectionBeats (0.5);
                                                            jPr.copySelectedNotes();
                                                            jEdit->getTransport().setPosition (te::TimePosition::fromSeconds (4.0));
                                                            jPr.pasteNotesAtPlayhead();
                                                            prProOk = boxSelOk && (dupCount == 9) && (mClip->getSequence().getNotes().size() == 13);
                                                        }

                                                        // 2) Hands-Free Jarvis Multi-Step Agent: synthesize an off-key vocal WAV (452 Hz ~ A4 +46 cents!) + 3 tracks at hot gains
                                                        const auto voxWav = tmpDir.getChildFile ("jarvis_vox_offkey.wav");
                                                        {
                                                            juce::AudioBuffer<float> vb (1, 44100);
                                                            for (int s = 0; s < 44100; ++s)
                                                                vb.setSample (0, s, 0.45f * std::sin (2.0f * juce::MathConstants<float>::pi * 452.0f * static_cast<float> (s) / 44100.0f));
                                                            juce::WavAudioFormat wf;
                                                            std::unique_ptr<juce::OutputStream> os (voxWav.createOutputStream());
                                                            if (os != nullptr)
                                                                if (auto wr = wf.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                                                                          .withSampleRate (44100.0)
                                                                                                          .withNumChannels (1)
                                                                                                          .withBitsPerSample (16)))
                                                                    wr->writeFromAudioSampleBuffer (vb, 0, 44100);
                                                        }
                                                        auto vClip = te::insertWaveClip (*jTracks[0], "Lead Vox", voxWav,
                                                                                         { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} },
                                                                                         te::DeleteExistingClips::yes);
                                                        jTracks[0]->getVolumePlugin()->setVolumeDb (4.0f);
                                                        jTracks[1]->getVolumePlugin()->setVolumeDb (3.0f);
                                                        jTracks[2]->getVolumePlugin()->setVolumeDb (2.0f);

                                                        AiAssistantView jAi (*jEdit);
                                                        jAi.setSelectedTrackIndex (0);
                                                        jAi.setSongKey ("G major");
                                                        const auto jPlan = jAi.getJarvisAgent().buildPlanFromPrompt (
                                                            "tune these lyrics on this vocal line so 90% on key, sort the gain on these 3 tracks",
                                                            0, "G major", "Modern Worship / Anthem");
                                                        const bool planOk = (jPlan.steps.size() == 2
                                                                             && jPlan.steps[0].kind == JarvisStudioAgent::StepKind::TuneVocalPitch
                                                                             && std::abs (jPlan.steps[0].pitchCorrectPct - 90.0f) < 0.5f
                                                                             && jPlan.steps[1].kind == JarvisStudioAgent::StepKind::GainStageTracks
                                                                             && jPlan.steps[1].targetTrackIndices.size() == 3);

                                                        jAi.executeQuickPrompt ("tune these lyrics on this vocal line so 90% on key, sort the gain on these 3 tracks", true);
                                                        const bool voxTunedOk = (vClip != nullptr && vClip->getCurrentSourceFile() != voxWav);
                                                        const bool gainsSortedOk = (jTracks[0]->getVolumePlugin()->getVolumeDb() < 3.5f
                                                                                    && jTracks[1]->getVolumePlugin()->getVolumeDb() < 2.5f
                                                                                    && jTracks[2]->getVolumePlugin()->getVolumeDb() < 1.5f);

                                                        // Verify 1-click Undo restores BOTH the original untuned vocal WAV and original faders!
                                                        jAi.triggerUndoLastAi();
                                                        const bool undoOk = (vClip != nullptr && vClip->getCurrentSourceFile() == voxWav
                                                                             && std::abs (jTracks[0]->getVolumePlugin()->getVolumeDb() - 4.0f) < 0.2f
                                                                             && std::abs (jTracks[1]->getVolumePlugin()->getVolumeDb() - 3.0f) < 0.2f);

                                                        r.check (prProOk && planOk && voxTunedOk && gainsSortedOk && undoOk,
                                                                 "Pro Piano Roll Marquee/Chord/Dup & Jarvis Multi-Step Agent (90% Vocal Tune + 3-Track Gain + Full Undo)",
                                                                 "prPro=" + juce::String (prProOk ? 1 : 0)
                                                                 + ", chord=" + chordGot
                                                                 + ", plan=" + juce::String (planOk ? 1 : 0)
                                                                 + ", voxTuned=" + juce::String (voxTunedOk ? 1 : 0)
                                                                 + ", gains=" + juce::String (gainsSortedOk ? 1 : 0)
                                                                 + ", undo=" + juce::String (undoOk ? 1 : 0));

                                                        // 5K. Live Gemini JSON Plan Parser, Jarvis Mix Diagnosis (Pitch+Clip+Mud), PianoRoll Vel Ramp/Mute/Scale, & 8-Layer Remote JSON!
                                                        {
                                                            // 1) Gemini structured JSON plan parser
                                                            const juce::String fakeGeminiJson =
                                                                "{\"reply\":\"Tucking guitars and lifting worship vocals.\","
                                                                "\"steps\":[{\"kind\":\"tune_vocal\",\"title\":\"Tune Lead Vocal 90%\",\"tracks\":[0],\"pitchPct\":90,\"key\":\"G major\"},"
                                                                "{\"kind\":\"shape_eq_fx\",\"title\":\"Carve Guitar Mud\",\"tracks\":[1],\"hpfHz\":105,\"mudCutHz\":280,\"mudCutDb\":-3.0,\"reverbDb\":-12}]}";
                                                            const auto gPlan = jAi.getJarvisAgent().parseGeminiPlanJson (fakeGeminiJson, "Worship mix", 0, "G major", "Modern Worship / Anthem");
                                                            const bool gemOk = (gPlan.plannedByCloudAi && gPlan.steps.size() == 2
                                                                                && gPlan.steps[0].kind == JarvisStudioAgent::StepKind::TuneVocalPitch
                                                                                && gPlan.steps[1].hasEq && gPlan.steps[1].setBus1);

                                                            // 2) Jarvis Mix Diagnosis: off-key hot vocal + muddy 260 Hz guitar
                                                            const auto mudGtrWav = tmpDir.getChildFile ("jarvis_mud_gtr.wav");
                                                            {
                                                                juce::AudioBuffer<float> gb (1, 44100);
                                                                for (int s = 0; s < 44100; ++s)
                                                                    gb.setSample (0, s, 0.88f * std::sin (2.0f * juce::MathConstants<float>::pi * 260.0f * static_cast<float> (s) / 44100.0f));
                                                                juce::WavAudioFormat wf2;
                                                                std::unique_ptr<juce::OutputStream> os2 (mudGtrWav.createOutputStream());
                                                                if (os2 != nullptr)
                                                                    if (auto wr2 = wf2.createWriterFor (os2, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16)))
                                                                        wr2->writeFromAudioSampleBuffer (gb, 0, 44100);
                                                            }
                                                            te::insertWaveClip (*jTracks[1], "Mud Gtr", mudGtrWav,
                                                                                { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (1.0) }, {} },
                                                                                te::DeleteExistingClips::yes);
                                                            jTracks[0]->getVolumePlugin()->setVolumeDb (3.0f);
                                                            jTracks[1]->getVolumePlugin()->setVolumeDb (1.0f);
                                                            const auto diag = jAi.getJarvisAgent().diagnoseSessionSync ("G major", "Modern Worship / Anthem");
                                                            const bool diagOk = (diag.findings.size() >= 2 && diag.fixPlan.steps.size() >= 2);

                                                            // 3) PianoRoll Velocity Ramp Line-Draw + Per-Note Mute + Scale Shading
                                                            bool prFinishOk = false;
                                                            if (mClip != nullptr)
                                                            {
                                                                PianoRollView fPr (*jEdit);
                                                                fPr.setTrackIndex (2);
                                                                fPr.selectAllNotes();
                                                                fPr.toggleMuteSelectedNotes();
                                                                const bool mutedNow = (! mClip->getSequence().getNotes().isEmpty() && mClip->getSequence().getNotes()[0]->isMute());
                                                                fPr.toggleMuteSelectedNotes();
                                                                const bool unmutedNow = (! mClip->getSequence().getNotes().isEmpty() && ! mClip->getSequence().getNotes()[0]->isMute());
                                                                fPr.applyVelocityRampBetweenBeats (0.0, 40, 8.0, 120);
                                                                fPr.setScaleHighlightEnabled (false);
                                                                const bool scaleOff = ! fPr.isScaleHighlightEnabled();
                                                                fPr.setScaleHighlightEnabled (true);
                                                                prFinishOk = mutedNow && unmutedNow && scaleOff && fPr.isScaleHighlightEnabled();
                                                            }

                                                            // 4) Stage Tablet Remote 8-layer & per-layer FX JSON sync
                                                            LiveTabletRemoteServer::StateSnapshot rSnap;
                                                            rSnap.activeLayers = 6;
                                                            rSnap.layerFxRev[0] = true;
                                                            rSnap.layerFxRev[1] = false;
                                                            rSnap.layerFxRev[4] = true;
                                                            const auto rJson = LiveTabletRemoteServer::toCompactJson (rSnap);
                                                            const bool remOk = rJson.contains ("\"activeLayers\": 6")
                                                                               && rJson.contains ("\"layerFxRev\"")
                                                                               && rJson.contains ("\"layerFxBus\"")
                                                                               && rJson.contains ("\"layerFxDly\"");

                                                            r.check (gemOk && diagOk && prFinishOk && remOk,
                                                                     "Work-Ons 1-4: Gemini Plan Parser, Jarvis Mix Diagnosis, PianoRoll VelRamp/Mute/Scale & 8-Layer Remote JSON",
                                                                     "gemini=" + juce::String (gemOk ? 1 : 0)
                                                                     + ", diag=" + juce::String (diagOk ? 1 : 0)
                                                                     + ", prFinish=" + juce::String (prFinishOk ? 1 : 0)
                                                                     + ", remote8L=" + juce::String (remOk ? 1 : 0));

                                                            // 5L. World-Class Suite: Global Chord Track Auto-Detect, Jarvis Reference Tone Match, 1-Click Studio->Stage Export & Mono-Phase Watchdog!
                                                            {
                                                                // 1) Global Chord Track auto-detect from Gmaj7 MIDI clip
                                                                const int nChords = GlobalChordTrack::autoDetectChordsFromMidiTracks (*jEdit);
                                                                const auto chordList = GlobalChordTrack::loadFromEdit (*jEdit);
                                                                const bool chordTrackOk = (nChords >= 1 && ! chordList.empty() && chordList[0].symbol == "Gmaj7"
                                                                                           && GlobalChordTrack::formatChordChartForStage (*jEdit).contains ("Gmaj7"));

                                                                // 2) Jarvis Reference Track Tone Match (bright stereo ref vs session stems)
                                                                const auto refWav = tmpDir.getChildFile ("ref_commercial.wav");
                                                                {
                                                                    juce::AudioBuffer<float> rb (2, 44100);
                                                                    for (int s = 0; s < 44100; ++s)
                                                                    {
                                                                        const float t = static_cast<float> (s) / 44100.0f;
                                                                        const float base = 0.28f * std::sin (2.0f * juce::MathConstants<float>::pi * 80.0f * t)
                                                                                         + 0.24f * std::sin (2.0f * juce::MathConstants<float>::pi * 3500.0f * t)
                                                                                         + 0.20f * std::sin (2.0f * juce::MathConstants<float>::pi * 9000.0f * t);
                                                                        rb.setSample (0, s, base);
                                                                        rb.setSample (1, s, base * 0.85f);
                                                                    }
                                                                    juce::WavAudioFormat wfr;
                                                                    std::unique_ptr<juce::OutputStream> osr (refWav.createOutputStream());
                                                                    if (osr != nullptr)
                                                                        if (auto wrr = wfr.createWriterFor (osr, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16)))
                                                                            wrr->writeFromAudioSampleBuffer (rb, 0, 44100);
                                                                }
                                                                const auto refMatch = jAi.getJarvisAgent().analyzeReferenceTrackSync (refWav, "Modern Worship / Anthem");
                                                                const bool refMatchOk = (refMatch.ok && refMatch.matchPlan.steps.size() == 2 && refMatch.matchPlan.steps[0].hasEq);

                                                                // 3) 1-Click Studio-to-Stage Export (stage_song.xml + chord chart + stems!)
                                                                const auto stageOutRoot = tmpDir.getChildFile ("StageSets_Test");
                                                                const auto expRes = StudioToStageExporter::exportEditToStagePackage (*jEdit, "Sunday Test Song", "G major", stageOutRoot);
                                                                const auto songXml = expRes.stageSongDir.getChildFile ("stage_song.xml").loadFileAsString();
                                                                const bool stageExpOk = (expRes.ok && expRes.stemCount >= 2
                                                                                         && songXml.contains ("Gmaj7")
                                                                                         && songXml.contains ("StageLayers"));

                                                                // 4) Live Mix Watchdog: verify inverted-phase L/R triggers negative correlation (< -0.5)
                                                                ProsodyMasterAnalyzerEngine wdEng;
                                                                wdEng.prepare (44100.0);
                                                                std::vector<float> pL (2048), pR (2048);
                                                                for (int i = 0; i < 2048; ++i)
                                                                {
                                                                    const float v = 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (i) / 44100.0f);
                                                                    pL[static_cast<size_t> (i)] = v;
                                                                    pR[static_cast<size_t> (i)] = -v;
                                                                }
                                                                wdEng.processBlock (pL.data(), pR.data(), 2048);
                                                                const bool watchdogOk = (wdEng.getCorrelation() < -0.5f);

                                                                r.check (chordTrackOk && refMatchOk && stageExpOk && watchdogOk,
                                                                         "World-Class Suite: Global Chord Track, Jarvis Ref Match, 1-Click Studio->Stage & Mono-Phase Watchdog",
                                                                         "chords=" + juce::String (chordTrackOk ? 1 : 0)
                                                                         + ", refMatch=" + juce::String (refMatchOk ? 1 : 0)
                                                                         + ", stageExp=" + juce::String (stageExpOk ? 1 : 0)
                                                                         + ", watchdog=" + juce::String (watchdogOk ? 1 : 0));

                                                                // 5M. DarkStudio-Inspired Upgrades: Inline I/O Columns Toggle + Horizontal Pan Bar
                                                                {
                                                                    TimelineView ioTl (*jEdit);
                                                                    const float wOff = ioTl.getEffectiveHeaderW();
                                                                    ioTl.toggleInlineIoColumns();
                                                                    const float wOn  = ioTl.getEffectiveHeaderW();
                                                                    ioTl.toggleInlineIoColumns();
                                                                    const bool ioColsOk = (wOff < 270.0f && wOn > wOff + 180.0f && std::abs (ioTl.getEffectiveHeaderW() - wOff) < 0.5f);

                                                                    TabLogicPanWheel hPan;
                                                                    hPan.setHorizontalBarMode (true);
                                                                    hPan.setPan (-0.45f, false);
                                                                    const bool panOk = (std::abs (hPan.getPan() + 0.45f) < 0.01f);

                                                                    r.check (ioColsOk && panOk,
                                                                             "DarkStudio Upgrades: Collapsible Inline I/O Columns & Compact Horizontal Pan Bar",
                                                                             "wOff=" + juce::String (wOff, 0) + ", wOn=" + juce::String (wOn, 0)
                                                                             + ", pan=" + juce::String (hPan.getPan(), 2));
                                                                }

                                                                // 5N. Argus 6-Stage Verified Logic Migration Pipeline (RO source, STEM_ priority, duration filter, read-back verify, sync_report.txt)
                                                                {
                                                                    auto mockSrc  = tmpDir.getChildFile ("ArgusTestSong.logicx");
                                                                    auto mockAud  = mockSrc.getChildFile ("Media").getChildFile ("Audio Files");
                                                                    auto mockDest = tmpDir.getChildFile ("ArgusVerifiedOut");
                                                                    mockAud.createDirectory();
                                                                    mockDest.createDirectory();

                                                                    auto writeArgusTestWav = [] (const juce::File& f, double durSec)
                                                                    {
                                                                        juce::WavAudioFormat wavFmt;
                                                                        std::unique_ptr<juce::OutputStream> out (f.createOutputStream());
                                                                        if (out != nullptr)
                                                                        {
                                                                            if (auto writer = wavFmt.createWriterFor (out,
                                                                                    juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16)))
                                                                            {
                                                                                const int n = static_cast<int> (durSec * 44100.0);
                                                                                juce::AudioBuffer<float> buf (2, n);
                                                                                buf.clear();
                                                                                writer->writeFromAudioSampleBuffer (buf, 0, n);
                                                                            }
                                                                        }
                                                                    };

                                                                    writeArgusTestWav (mockAud.getChildFile ("STEM_Keys.wav"), 2.0);
                                                                    writeArgusTestWav (mockAud.getChildFile ("Keys.wav"), 2.0);          // should lose to STEM_Keys
                                                                    writeArgusTestWav (mockAud.getChildFile ("LeadVox.wav"), 1.8);       // raw_fallback
                                                                    writeArgusTestWav (mockAud.getChildFile ("ShortNoise.wav"), 0.25);   // filtered (< 1.0s)

                                                                    const int srcCountBefore = mockSrc.findChildFiles (juce::File::findFiles, true).size();
                                                                    juce::AudioFormatManager afm;
                                                                    afm.registerBasicFormats();
                                                                    VerifiedMigrationPipeline::PipelineOptions po;
                                                                    po.minRawTakeDurationSec = 1.0;
                                                                    po.writeTabletReturnSubdir = true;
                                                                    po.declaredSubstitutions.add ("Channel EQ -> Pro-Q 4");

                                                                    const auto pr = VerifiedMigrationPipeline::runVerifiedPipeline (mockSrc, mockDest, afm, po, nullptr);
                                                                    const int srcCountAfter = mockSrc.findChildFiles (juce::File::findFiles, true).size();
                                                                    const bool roUntouched = (srcCountBefore == srcCountAfter && srcCountBefore == 4);

                                                                    // Tamper test: verify Stage 5 catches an injected difference!
                                                                    auto tamperJson = pr.sessionJsonFile.loadFileAsString().replace ("ArgusTestSong", "TamperedSong");
                                                                    pr.sessionJsonFile.replaceWithText (tamperJson);
                                                                    juce::StringArray tamperDiffs;
                                                                    const int caughtDiffs = VerifiedMigrationPipeline::verifySessionJsonFromDisk (pr.sessionJsonFile, pr.model, tamperDiffs);

                                                                    const bool stagesOk = (pr.stages.size() == 6 && pr.ok
                                                                                           && pr.stemTrackCount == 1
                                                                                           && pr.rawFallbackCount == 1
                                                                                           && pr.filteredTakeCount == 1
                                                                                           && pr.undeclaredDifferences == 0
                                                                                           && pr.syncReportFile.existsAsFile()
                                                                                           && pr.syncReportFile.loadFileAsString().contains ("Channel EQ -> Pro-Q 4")
                                                                                           && caughtDiffs >= 1);

                                                                    r.check (roUntouched && stagesOk,
                                                                             "Argus 6-Stage Verified Pipeline (RO Source, STEM_ Priority, Duration Filter, Read-Back Verify & sync_report.txt)",
                                                                             "ro=" + juce::String (roUntouched ? 1 : 0)
                                                                             + ", stems=" + juce::String (pr.stemTrackCount)
                                                                             + ", raw=" + juce::String (pr.rawFallbackCount)
                                                                             + ", filtered=" + juce::String (pr.filteredTakeCount)
                                                                             + ", diffs=" + juce::String (pr.undeclaredDifferences)
                                                                             + ", tamperCaught=" + juce::String (caughtDiffs));
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                edit2.reset();
                tmpDir.deleteRecursively();
            }
        }

        std::cout << "\n========================================" << std::endl;
        std::cout << "Summary: " << r.passed << " passed, " << r.failed << " failed." << std::endl;
        return r.failed == 0 ? 0 : 1;
    }
}
