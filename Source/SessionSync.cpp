#include "SessionSync.h"
#include "TabLogicLookAndFeel.h"
#include "EqWindow.h"
#include "TrackSends.h"

#include <juce_cryptography/juce_cryptography.h>

namespace
{
    juce::var buildDefaultCompressorJson()
    {
        auto* c = new juce::DynamicObject();
        c->setProperty ("enabled", false);
        c->setProperty ("inputGainDb", 0.0);
        c->setProperty ("thresholdDb", -18.0);
        c->setProperty ("ratio", 3.0);
        c->setProperty ("kneeDb", 6.0);
        c->setProperty ("attackMs", 10.0);
        c->setProperty ("releaseMs", 180.0);
        c->setProperty ("makeupDb", 0.0);
        c->setProperty ("mix", 1.0);
        c->setProperty ("lookahead", false);
        c->setProperty ("automakeup", false);
        c->setProperty ("autoattack", false);
        c->setProperty ("autorelease", false);
        return juce::var (c);
    }
}

juce::String SessionSync::sanitiseFileName (const juce::String& name)
{
    auto clean = name.trim();
    if (clean.isEmpty())
        clean = "track";
    return juce::File::createLegalFileName (clean).replaceCharacter (' ', '_');
}

juce::String SessionSync::computeSha256Hex (const juce::String& text)
{
    juce::SHA256 hash (text.toUTF8());
    return hash.toHexString();
}

juce::String SessionSync::computeFileSha256Hex (const juce::File& file)
{
    if (! file.existsAsFile())
        return {};
    juce::MemoryBlock mb;
    if (! file.loadFileAsData (mb))
        return {};
    juce::SHA256 hash (mb.getData(), mb.getSize());
    return hash.toHexString();
}

bool SessionSync::atomicWriteText (const juce::File& target, const juce::String& content)
{
    target.getParentDirectory().createDirectory();
    auto tmp = target.getSiblingFile (target.getFileName() + ".tmp."
                                      + juce::String (juce::Random::getSystemRandom().nextInt (999999)));
    if (! tmp.replaceWithText (content))
        return false;
    return tmp.moveFileTo (target);
}

juce::String SessionSync::computeTrackInputHash (te::AudioTrack& track,
                                                 double bpm,
                                                 const juce::StringArray& pluginStateHashes)
{
    juce::String sig;
    sig << "bpm:" << juce::String (bpm, 4) << "|";
    sig << "name:" << track.getName() << "|";
    sig << "plugins:" << pluginStateHashes.joinIntoString (",") << "|";
    sig << "eq:" << juce::JSON::toString (RevampEqState::loadFromTrack (track).toJson(), true) << "|";

    for (auto* clip : track.getClips())
    {
        sig << "clip:" << clip->getName()
            << "@" << juce::String (clip->getPosition().getStart().inSeconds(), 4)
            << "-" << juce::String (clip->getPosition().getEnd().inSeconds(), 4);
        if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
        {
            for (auto* n : mc->getSequence().getNotes())
                sig << ":n" << n->getNoteNumber()
                    << "@" << juce::String (n->getStartBeat().inBeats(), 3)
                    << ":" << juce::String (n->getLengthBeats().inBeats(), 3)
                    << "v" << n->getVelocity();
            for (auto* ev : mc->getSequence().getControllerEvents())
                sig << ":cc" << ev->getType()
                    << "@" << juce::String (ev->getBeatPosition().inBeats(), 3)
                    << "=" << ev->getControllerValue();
        }
        sig << "|";
    }
    return computeSha256Hex (sig);
}

bool SessionSync::bounceTrackStem32Float (te::Engine& engine,
                                          te::Edit& edit,
                                          te::AudioTrack& track,
                                          const juce::File& outWav,
                                          double sampleRate,
                                          double tailSeconds)
{
    const auto baseLen = edit.getLength();
    const auto endSec = (baseLen > te::TimeDuration::fromSeconds (1.0) ? baseLen.inSeconds() : 8.0)
                        + juce::jlimit (0.0, 10.0, tailSeconds);
    te::TimeRange range (te::TimePosition::fromSeconds (0.0),
                         te::TimePosition::fromSeconds (endSec));

    juce::BigInteger tracksToRender;
    tracksToRender.setBit (track.getIndexInEditTrackList());

    // Stem rule: post-insert, pre-fader, 32-bit float WAV, no normalisation
    auto* vp = track.getVolumePlugin();
    const float savedDb  = vp != nullptr ? vp->getVolumeDb() : 0.0f;
    const float savedPan = vp != nullptr ? vp->getPan() : 0.0f;
    if (vp != nullptr)
    {
        vp->setVolumeDb (0.0f);
        vp->setPan (0.0f);
    }

    auto tmpWav = outWav.getSiblingFile (outWav.getFileName() + ".tmp.wav");
    tmpWav.deleteFile();

    te::Renderer::Parameters params (edit);
    params.destFile = tmpWav;
    params.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
    params.bitDepth = 32;
    params.sampleRateForAudio = sampleRate;
    params.blockSizeForAudio = 512;
    params.time = range;
    params.tracksToDo = tracksToRender;
    params.usePlugins = true;
    params.useMasterPlugins = false;
    params.shouldNormalise = false;
    params.checkNodesForAudio = false;

    bool renderOk = false;
    {
        const te::Edit::ScopedRenderStatus srs (edit, true);
        te::TransportControl::stopAllTransports (engine, false, true);

        te::Renderer::RenderTask task ("Auto-bounce stem: " + track.getName(), params, nullptr, nullptr);
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
        {}
        renderOk = task.errorMessage.isEmpty() && tmpWav.existsAsFile();
    }

    if (vp != nullptr)
    {
        vp->setVolumeDb (savedDb);
        vp->setPan (savedPan);
    }

    if (renderOk)
        return tmpWav.moveFileTo (outWav);
    tmpWav.deleteFile();
    return false;
}

bool SessionSync::exportTrackMidi (te::AudioTrack& track,
                                   const juce::File& outMid,
                                   double bpm)
{
    juce::MidiMessageSequence merged;
    bool hasMidiData = false;
    const int usPerQuarter = juce::roundToInt (60000000.0 / juce::jmax (20.0, bpm));
    merged.addEvent (juce::MidiMessage::tempoMetaEvent (usPerQuarter), 0.0);
    const double tpq = 960.0;

    for (auto* clip : track.getClips())
    {
        if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
        {
            const double startBeats = mc->getPosition().getStart().inSeconds() * (bpm / 60.0);
            for (auto* n : mc->getSequence().getNotes())
            {
                const double onTick  = (startBeats + n->getStartBeat().inBeats()) * tpq;
                const double offTick = (startBeats + n->getEndBeat().inBeats()) * tpq;
                const auto vel = static_cast<juce::uint8> (juce::jlimit (1, 127, n->getVelocity()));
                merged.addEvent (juce::MidiMessage::noteOn (1, n->getNoteNumber(), vel), onTick);
                merged.addEvent (juce::MidiMessage::noteOff (1, n->getNoteNumber()), offTick);
                hasMidiData = true;
            }
            for (auto* ev : mc->getSequence().getControllerEvents())
            {
                if (juce::isPositiveAndBelow (ev->getType(), 128))
                {
                    const double tick = (startBeats + ev->getBeatPosition().inBeats()) * tpq;
                    const int val7 = juce::jlimit (0, 127, ev->getControllerValue() >> 7);
                    merged.addEvent (juce::MidiMessage::controllerEvent (1, ev->getType(), val7), tick);
                    hasMidiData = true;
                }
            }
        }
    }

    if (! hasMidiData)
        return false;

    merged.sort();
    merged.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (static_cast<int> (tpq));
    mf.addTrack (merged);

    auto tmpMid = outMid.getSiblingFile (outMid.getFileName() + ".tmp.mid");
    if (auto stream = std::unique_ptr<juce::FileOutputStream> (tmpMid.createOutputStream()))
    {
        if (stream->openedOk())
        {
            stream->setPosition (0);
            stream->truncate();
            if (mf.writeTo (*stream))
            {
                stream.reset();
                return tmpMid.moveFileTo (outMid);
            }
        }
    }
    return false;
}

juce::String SessionSync::appendRevision (const juce::File& revisionsFile,
                                          const juce::String& device,
                                          const juce::StringArray& changedTrackIds)
{
    juce::Array<juce::var> list;
    juce::String parentId;

    if (revisionsFile.existsAsFile())
    {
        auto existing = juce::JSON::parse (revisionsFile);
        if (existing.isArray())
        {
            for (int i = 0; i < existing.size(); ++i)
                list.add (existing[i]);
            if (existing.size() > 0)
                parentId = existing[existing.size() - 1].getProperty ("id", "").toString();
        }
    }

    const auto nowIso = juce::Time::getCurrentTime().toISO8601 (true);
    const auto revId  = "rev-" + computeSha256Hex (nowIso + parentId + device).substring (0, 10);

    auto* rev = new juce::DynamicObject();
    rev->setProperty ("id", revId);
    rev->setProperty ("parent", parentId.isEmpty() ? juce::var() : juce::var (parentId));
    rev->setProperty ("device", device);

    juce::Array<juce::var> changedArr;
    for (const auto& tid : changedTrackIds)
        changedArr.add (tid);
    rev->setProperty ("changedTrackIds", changedArr);
    rev->setProperty ("timestamp", nowIso);

    list.add (juce::var (rev));
    atomicWriteText (revisionsFile, juce::JSON::toString (juce::var (list), true));
    return revId;
}

SessionSync::SyncResult SessionSync::saveAndAutoBounce (te::Engine& engine,
                                                        te::Edit& edit,
                                                        const juce::File& syncRootDir,
                                                        const juce::String& songName,
                                                        const juce::String& musicalKey,
                                                        double sampleRate)
{
    SyncResult result;
    const auto pkgName = sanitiseFileName (songName) + ".lukedaw";
    result.packageDir = syncRootDir.getChildFile (pkgName);

    auto pluginsDir    = result.packageDir.getChildFile ("plugins");
    auto midiDir       = result.packageDir.getChildFile ("midi");
    auto audioDir      = result.packageDir.getChildFile ("audio");
    auto stemsDir      = result.packageDir.getChildFile ("stems");
    auto tabletDir     = result.packageDir.getChildFile ("tablet");
    auto lockFile      = result.packageDir.getChildFile (".lock");
    auto revisionsFile = result.packageDir.getChildFile ("revisions.json");
    auto projectFile   = result.packageDir.getChildFile ("project.json");
    auto sessionAlias  = result.packageDir.getChildFile ("session.json");
    result.tabletManifestFile = tabletDir.getChildFile ("manifest.json");

    for (const auto& d : { pluginsDir, midiDir, audioDir, stemsDir, tabletDir })
        d.createDirectory();

    // Acquire .lock while writing package so sync clients don't race mid-save
    atomicWriteText (lockFile, "saving:" + juce::Time::getCurrentTime().toISO8601 (true));

    // Persist the Tracktion Edit XML (including per-track REVAMP_EQ ValueTree state)
    te::EditFileOperations (edit).save (true, true, false);

    auto tracks = te::getAudioTracks (edit);
    const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    const double beatsPerBar = 4.0;

    juce::StringArray changedTrackIds;
    juce::Array<juce::var> projectTracksArr;
    juce::Array<juce::var> manifestTracksArr;

    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* track = tracks[i];
        const auto trackId = sanitiseFileName (track->getName()).toLowerCase();
        const auto colourHex = "#" + TabLogicTheme::trackColour (i).toDisplayString (false).toLowerCase();

        // 1. Save Mac-only plugin metadata & opaque state
        juce::Array<juce::var> pluginRefs;
        juce::StringArray pluginStateHashes;
        juce::var instrumentVal; // null when audio track

        for (int pIdx = 0; pIdx < track->pluginList.size(); ++pIdx)
        {
            auto* p = track->pluginList[pIdx];
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                ext->flushPluginStateToValueTree();
                const auto instId = trackId + "_p" + juce::String (pIdx);
                auto pJsonFile  = pluginsDir.getChildFile (instId + ".json");
                auto pStateFile = pluginsDir.getChildFile (instId + ".state");

                const juce::String fmt = ext->desc.pluginFormatName == "AudioUnit" ? "AU" : "VST3";
                auto* pMeta = new juce::DynamicObject();
                pMeta->setProperty ("instanceId", instId);
                pMeta->setProperty ("format", fmt);
                pMeta->setProperty ("manufacturer", ext->desc.manufacturerName);
                pMeta->setProperty ("uniqueId", juce::String (ext->desc.uniqueId));
                pMeta->setProperty ("name", ext->desc.name);
                pMeta->setProperty ("version", ext->desc.version);
                atomicWriteText (pJsonFile, juce::JSON::toString (juce::var (pMeta), true));

                const auto stateStr = ext->state.toXmlString();
                atomicWriteText (pStateFile, stateStr);
                pluginStateHashes.add (computeSha256Hex (stateStr));

                if (ext->desc.isInstrument && instrumentVal.isVoid())
                    instrumentVal = ext->desc.name;

                auto* ref = new juce::DynamicObject();
                ref->setProperty ("instanceId", instId);
                ref->setProperty ("format", fmt);
                ref->setProperty ("manufacturer", ext->desc.manufacturerName);
                ref->setProperty ("name", ext->desc.name);
                ref->setProperty ("uniqueId", juce::String (ext->desc.uniqueId));
                ref->setProperty ("version", ext->desc.version);
                ref->setProperty ("stateFile", "plugins/" + instId + ".state");
                pluginRefs.add (juce::var (ref));
            }
        }

        // 2. Dirty-track hash check
        const auto inputHash = computeTrackInputHash (*track, bpm, pluginStateHashes);
        auto stemWav  = stemsDir.getChildFile (trackId + ".wav");
        auto stemJson = stemsDir.getChildFile (trackId + ".json");

        bool isDirty = ! stemWav.existsAsFile() || ! stemJson.existsAsFile();
        if (! isDirty)
        {
            auto prevMeta = juce::JSON::parse (stemJson);
            if (prevMeta.getProperty ("inputHash", "").toString() != inputHash)
                isDirty = true;
        }

        // 3. Export MIDI (notes + CC64/CC1 controller curves)
        auto midFile = midiDir.getChildFile (trackId + ".mid");
        const bool wroteMidi = exportTrackMidi (*track, midFile, bpm);
        if (wroteMidi) ++result.midiFilesWritten;

        // 4. Bounce dirty track stem (32-bit float, post-insert, pre-fader)
        juce::String stemSha256;
        if (isDirty)
        {
            if (bounceTrackStem32Float (engine, edit, *track, stemWav, sampleRate, 10.0))
            {
                stemSha256 = computeFileSha256Hex (stemWav);
                changedTrackIds.add (trackId);
                ++result.dirtyTracksRendered;
            }
        }
        else
        {
            auto prevMeta = juce::JSON::parse (stemJson);
            stemSha256 = prevMeta.getProperty ("sha256", "").toString();
            ++result.skippedCleanTracks;
        }

        auto* vp = track->getVolumePlugin();
        const double gainDb = vp != nullptr ? juce::jlimit (-96.0, 6.0, static_cast<double> (vp->getVolumeDb())) : 0.0;
        const double volumeLinear = juce::Decibels::decibelsToGain (gainDb);
        const double pan = vp != nullptr ? juce::jlimit (-1.0, 1.0, static_cast<double> (vp->getPan())) : 0.0;

        bool hasMidiClip = false;
        juce::Array<juce::var> clipsArr;
        int cIdx = 1;
        for (auto* clip : track->getClips())
        {
            const bool isMidi = (dynamic_cast<te::MidiClip*> (clip) != nullptr);
            if (isMidi) hasMidiClip = true;

            const double startBar = 1.0 + (clip->getPosition().getStart().inSeconds() * (bpm / 60.0)) / beatsPerBar;
            const double lenBars  = (clip->getPosition().getLength().inSeconds() * (bpm / 60.0)) / beatsPerBar;

            auto* cObj = new juce::DynamicObject();
            cObj->setProperty ("id", trackId + "-" + juce::String (cIdx++));
            cObj->setProperty ("startBar", startBar);
            cObj->setProperty ("lengthBars", lenBars);
            clipsArr.add (juce::var (cObj));
        }

        const juce::String kind = (hasMidiClip || ! instrumentVal.isVoid()) ? "midi" : "audio";
        const auto liveEqJson = RevampEqState::loadFromTrack (*track).toJson();

        // Canonical lukedaw/1 track object
        auto* pTrack = new juce::DynamicObject();
        pTrack->setProperty ("id", trackId);
        pTrack->setProperty ("name", track->getName());
        pTrack->setProperty ("kind", kind);
        pTrack->setProperty ("colour", colourHex);
        pTrack->setProperty ("instrument", instrumentVal);
        pTrack->setProperty ("gainDb", gainDb);
        pTrack->setProperty ("volume", volumeLinear);
        pTrack->setProperty ("pan", pan);
        pTrack->setProperty ("mute", track->isMuted (false));
        pTrack->setProperty ("solo", track->isSolo (false));
        pTrack->setProperty ("clips", clipsArr);
        pTrack->setProperty ("midi", wroteMidi ? juce::var ("midi/" + trackId + ".mid") : juce::var());
        pTrack->setProperty ("stem", stemWav.existsAsFile() ? juce::var ("stems/" + trackId + ".wav") : juce::var());
        pTrack->setProperty ("plugins", pluginRefs);
        pTrack->setProperty ("eq", liveEqJson);
        pTrack->setProperty ("compressor", buildDefaultCompressorJson());
        pTrack->setProperty ("sends", TrackSendsState::loadFromTrack (*track).toJson());
        projectTracksArr.add (juce::var (pTrack));

        // Canonical tabletdaw-import/2 manifest track object
        auto* mTrack = new juce::DynamicObject();
        mTrack->setProperty ("id", trackId);
        mTrack->setProperty ("name", track->getName());
        mTrack->setProperty ("kind", kind);
        mTrack->setProperty ("colour", colourHex);
        mTrack->setProperty ("volume", volumeLinear);
        mTrack->setProperty ("pan", pan);
        mTrack->setProperty ("mute", track->isMuted (false));
        mTrack->setProperty ("solo", track->isSolo (false));
        mTrack->setProperty ("stem", stemWav.existsAsFile() ? juce::var ("stems/" + trackId + ".wav") : juce::var());
        mTrack->setProperty ("midi", wroteMidi ? juce::var ("midi/" + trackId + ".mid") : juce::var());
        manifestTracksArr.add (juce::var (mTrack));

        // Per-stem metadata
        auto* sMeta = new juce::DynamicObject();
        sMeta->setProperty ("trackId", trackId);
        sMeta->setProperty ("inputHash", inputHash);
        sMeta->setProperty ("sha256", stemSha256);
        sMeta->setProperty ("sampleRate", sampleRate);
        sMeta->setProperty ("bitDepth", 32);
        sMeta->setProperty ("tailSec", 10.0);
        sMeta->setProperty ("preFader", true);
        sMeta->setProperty ("postInsert", true);
        atomicWriteText (stemJson, juce::JSON::toString (juce::var (sMeta), true));
    }

    // 5. Revision entry
    result.revisionId = appendRevision (revisionsFile, "mac", changedTrackIds);

    // 6. Time signature & default Intro marker
    juce::Array<juce::var> timeSig;
    timeSig.add (4);
    timeSig.add (4);

    juce::Array<juce::var> markersArr;
    auto* introMarker = new juce::DynamicObject();
    introMarker->setProperty ("name", "Intro");
    introMarker->setProperty ("bar", 1);
    introMarker->setProperty ("colour", "#4d8966");
    markersArr.add (juce::var (introMarker));

    // 7. Write project.json AND session.json alias
    auto* proj = new juce::DynamicObject();
    proj->setProperty ("format", "lukedaw/1");
    proj->setProperty ("name", songName);
    proj->setProperty ("revision", result.revisionId);
    proj->setProperty ("tempo", bpm);
    proj->setProperty ("timeSignature", timeSig);
    proj->setProperty ("key", musicalKey);
    proj->setProperty ("sampleRate", sampleRate);
    proj->setProperty ("markers", markersArr);
    proj->setProperty ("tracks", projectTracksArr);
    const auto projJson = juce::JSON::toString (juce::var (proj), true);
    atomicWriteText (projectFile, projJson);
    atomicWriteText (sessionAlias, projJson);

    // 8. Write tablet/manifest.json LAST (tabletdaw-import/2)
    auto* manifest = new juce::DynamicObject();
    manifest->setProperty ("format", "tabletdaw-import/2");
    manifest->setProperty ("project", songName);
    manifest->setProperty ("tempo", bpm);
    manifest->setProperty ("revision", result.revisionId);
    manifest->setProperty ("markers", markersArr);
    manifest->setProperty ("tracks", manifestTracksArr);
    result.ok = atomicWriteText (result.tabletManifestFile, juce::JSON::toString (juce::var (manifest), true));

    // Release .lock
    lockFile.deleteFile();

    result.message = result.ok
        ? ("Saved " + result.revisionId + " (lukedaw/1): bounced " + juce::String (result.dirtyTracksRendered)
           + " dirty, skipped " + juce::String (result.skippedCleanTracks)
           + " clean, " + juce::String (result.midiFilesWritten) + " MIDI.")
        : "Failed writing tablet/manifest.json";
    return result;
}

bool SessionSync::pullTabletMixChanges (te::Edit& edit,
                                        const juce::File& packageDir,
                                        juce::String& statusOut)
{
    auto projectFile  = packageDir.getChildFile ("project.json");
    auto manifestFile = packageDir.getChildFile ("tablet").getChildFile ("manifest.json");
    auto sourceFile   = manifestFile.existsAsFile() ? manifestFile : projectFile;

    if (! sourceFile.existsAsFile())
    {
        statusOut = "No tablet/manifest.json or project.json found.";
        return false;
    }

    auto parsed = juce::JSON::parse (sourceFile);
    if (! parsed.isObject())
    {
        statusOut = "Invalid sync JSON in " + sourceFile.getFileName();
        return false;
    }

    auto tracksArr = parsed.getProperty ("tracks", juce::var());
    if (! tracksArr.isArray())
    {
        statusOut = sourceFile.getFileName() + " missing tracks array.";
        return false;
    }

    // Also inspect project.json for track EQ if manifest doesn't carry full EQ blocks
    juce::var projTracksArr;
    if (projectFile.existsAsFile())
    {
        auto projParsed = juce::JSON::parse (projectFile);
        if (projParsed.isObject())
            projTracksArr = projParsed.getProperty ("tracks", juce::var());
    }

    auto tracks = te::getAudioTracks (edit);
    int updated = 0;
    for (int i = 0; i < tracksArr.size() && i < tracks.size(); ++i)
    {
        auto item = tracksArr[i];
        if (! item.isObject()) continue;
        auto* track = tracks[i];
        if (auto* vp = track->getVolumePlugin())
        {
            if (item.hasProperty ("gainDb"))
                vp->setVolumeDb (static_cast<float> (item.getProperty ("gainDb", 0.0)));
            else if (item.hasProperty ("volume"))
                vp->setVolumeDb (juce::Decibels::gainToDecibels (static_cast<float> (item.getProperty ("volume", 1.0)), -96.0f));

            if (item.hasProperty ("pan"))
                vp->setPan (static_cast<float> (item.getProperty ("pan", 0.0)));
        }
        if (item.hasProperty ("mute")) track->setMute (static_cast<bool> (item.getProperty ("mute", false)));
        if (item.hasProperty ("solo")) track->setSolo (static_cast<bool> (item.getProperty ("solo", false)));

        // Apply Revamp EQ if present in manifest item or project.json track entry
        if (item.hasProperty ("eq") && item.getProperty ("eq", juce::var()).isObject())
        {
            RevampEqState::saveToTrack (*track, RevampEqState::fromJson (item.getProperty ("eq", juce::var())));
        }
        else if (projTracksArr.isArray() && i < projTracksArr.size() && projTracksArr[i].isObject())
        {
            auto eqVar = projTracksArr[i].getProperty ("eq", juce::var());
            if (eqVar.isObject())
                RevampEqState::saveToTrack (*track, RevampEqState::fromJson (eqVar));
            auto sendsVar = projTracksArr[i].getProperty ("sends", juce::var());
            if (sendsVar.isArray())
                TrackSendsState::saveToTrack (*track, TrackSendsState::fromJson (sendsVar));
        }
        ++updated;
    }

    statusOut = "Merged tablet mix & EQ for " + juce::String (updated) + " tracks (Mac plugin state untouched).";
    return true;
}
