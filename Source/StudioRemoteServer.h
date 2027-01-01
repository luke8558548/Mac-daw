#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <vector>

/**
 * Built-in local Wi-Fi / USB HTTP remote server for Prosody Studio (port 8766).
 *
 * Powers the "STUDIO DAW REMOTE" mode inside the Prosody Remote Android app
 * (Samsung Galaxy Tab S12 Ultra & Z Fold) with:
 *   - Real-time Mixer Console state (tracks, faders, pan, mute/solo/rec-arm/input-mon,
 *     Bus 1 & Bus 2 sends, live peaks, Master output, transport, Capture MIDI, Undo/Redo)
 *   - Real-time MIDI Piano Roll Editor state & mutations (add/move/resize/velocity/delete
 *     notes, quantize, octave transpose, legato, humanize, live piano key auditioning).
 *
 * Uses port 8766 so Prosody Stage (port 8765) and Prosody Studio (port 8766) can run
 * simultaneously on the same Mac without any port conflict.
 */
class StudioRemoteServer : private juce::Thread
{
public:
    struct TrackSnap
    {
        int index = 0;
        juce::String name;
        juce::String colourHex = "#46B5D8";
        juce::String iconKey = "midi";
        bool isMidi = true;
        float volDb = 0.0f;      // -60..+6 dB
        float pan = 0.0f;        // -1..+1
        bool mute = false;
        bool solo = false;
        bool recArm = false;
        bool inputMon = false;
        float send1Db = -60.0f;  // Bus 1 Reverb Send (-60..+6 dB)
        float send2Db = -60.0f;  // Bus 2 Delay Send (-60..+6 dB)
        float peak = 0.0f;       // 0..1 normalized live meter
        bool eqOn = false;       // Track EQ active (Pro-Q 4 or Revamp EQ)
        bool fxOn = false;       // Track Audio FX active (not bypassed)
        int fxCount = 0;         // Number of Audio FX inserts on track
        juce::String stackName;  // Summing Stack name if inside a Track Stack
        int groupIdx = 0;        // Phase-Locked Multi-Track Group (0 = None, 1..8)
        juce::var eqJson;        // Live 7-Band Revamp EQ JSON for Prosody Touch LAN Sync
    };

    struct NoteSnap
    {
        int index = 0;
        int pitch = 60;
        double start = 0.0;      // beats (clip-relative)
        double len = 0.5;        // beats
        int vel = 100;           // 1..127
    };

    struct StateSnapshot
    {
        juce::String songTitle = "Prosody Studio";
        juce::String songKey = "G major";
        double bpm = 120.0;
        bool playing = false;
        bool recording = false;
        bool looping = false;
        bool clickOn = false;
        bool countInOn = false;
        int bar = 1;
        int beat = 1;
        double playheadBeat = 0.0;
        int selectedTrackIdx = 0;
        float masterVolDb = 0.0f;
        bool masterMute = false;
        bool masterMono = false;
        bool masterDim = false;
        int activeMixSnap = -1;
        bool jarvisActive = false;
        float masterPeakL = 0.0f;
        float masterPeakR = 0.0f;
        juce::String manifestStemType = "stem";
        int undeclaredDifferences = 0;
        juce::StringArray manifestWarnings;
        std::vector<TrackSnap> tracks;

        // Selected track MIDI editor snapshot
        juce::String clipName;
        double clipStartBeat = 0.0;
        double clipLenBeats = 16.0;
        std::vector<NoteSnap> notes;
    };

    static juce::String toCompactJson (const StateSnapshot& s)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("app", "Prosody Studio");
        o->setProperty ("song", s.songTitle);
        o->setProperty ("key", s.songKey);
        o->setProperty ("bpm", std::round (s.bpm * 10.0) * 0.1);
        o->setProperty ("playing", s.playing);
        o->setProperty ("recording", s.recording);
        o->setProperty ("loop", s.looping);
        o->setProperty ("click", s.clickOn);
        o->setProperty ("countIn", s.countInOn);
        o->setProperty ("bar", s.bar);
        o->setProperty ("beat", s.beat);
        o->setProperty ("playheadBeat", std::round (s.playheadBeat * 1000.0) * 0.001);
        o->setProperty ("selTrack", s.selectedTrackIdx);
        o->setProperty ("masterVolDb", std::round (s.masterVolDb * 10.0f) * 0.1f);
        o->setProperty ("masterMute", s.masterMute);
        o->setProperty ("mono", s.masterMono);
        o->setProperty ("dim", s.masterDim);
        o->setProperty ("mixSnap", s.activeMixSnap);
        o->setProperty ("jarvisActive", s.jarvisActive);
        o->setProperty ("masterPeakL", std::round (s.masterPeakL * 1000.0f) * 0.001f);
        o->setProperty ("masterPeakR", std::round (s.masterPeakR * 1000.0f) * 0.001f);
        {
            auto* mo = new juce::DynamicObject();
            mo->setProperty ("stemType", s.manifestStemType);
            mo->setProperty ("undeclaredDifferences", s.undeclaredDifferences);
            juce::Array<juce::var> wa;
            for (const auto& w : s.manifestWarnings) wa.add (w);
            mo->setProperty ("warnings", wa);
            o->setProperty ("manifest", juce::var (mo));
        }

        juce::Array<juce::var> tracksArr;
        for (const auto& t : s.tracks)
        {
            auto* to = new juce::DynamicObject();
            to->setProperty ("i", t.index);
            to->setProperty ("name", t.name);
            to->setProperty ("color", t.colourHex);
            to->setProperty ("icon", t.iconKey);
            to->setProperty ("midi", t.isMidi);
            to->setProperty ("volDb", std::round (t.volDb * 10.0f) * 0.1f);
            to->setProperty ("pan", std::round (t.pan * 100.0f) * 0.01f);
            to->setProperty ("mute", t.mute);
            to->setProperty ("solo", t.solo);
            to->setProperty ("arm", t.recArm);
            to->setProperty ("mon", t.inputMon);
            to->setProperty ("s1", std::round (t.send1Db * 10.0f) * 0.1f);
            to->setProperty ("s2", std::round (t.send2Db * 10.0f) * 0.1f);
            to->setProperty ("peak", std::round (t.peak * 1000.0f) * 0.001f);
            to->setProperty ("eqOn", t.eqOn);
            to->setProperty ("fxOn", t.fxOn);
            to->setProperty ("fxCnt", t.fxCount);
            if (t.stackName.isNotEmpty()) to->setProperty ("stack", t.stackName);
            if (t.groupIdx > 0)           to->setProperty ("grp", t.groupIdx);
            tracksArr.add (juce::var (to));
        }
        o->setProperty ("tracks", tracksArr);

        o->setProperty ("clipName", s.clipName);
        o->setProperty ("clipStartBeat", std::round (s.clipStartBeat * 1000.0) * 0.001);
        o->setProperty ("clipLenBeats", std::round (s.clipLenBeats * 1000.0) * 0.001);

        juce::Array<juce::var> notesArr;
        for (const auto& n : s.notes)
        {
            auto* no = new juce::DynamicObject();
            no->setProperty ("i", n.index);
            no->setProperty ("p", n.pitch);
            no->setProperty ("s", std::round (n.start * 1000.0) * 0.001);
            no->setProperty ("l", std::round (n.len * 1000.0) * 0.001);
            no->setProperty ("v", n.vel);
            notesArr.add (juce::var (no));
        }
        o->setProperty ("notes", notesArr);

        return juce::JSON::toString (juce::var (o), true);
    }

    /** Rich JSON export for Prosody Touch Direct LAN Wi-Fi Sync (includes 7-band Revamp EQ + Stacks + Groups). */
    static juce::String toTouchExportJson (const StateSnapshot& s)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("app", "Prosody Studio");
        o->setProperty ("song", s.songTitle);
        o->setProperty ("key", s.songKey);
        o->setProperty ("bpm", std::round (s.bpm * 10.0) * 0.1);
        o->setProperty ("masterVolDb", std::round (s.masterVolDb * 10.0f) * 0.1f);
        juce::Array<juce::var> arr;
        for (const auto& t : s.tracks)
        {
            auto* to = new juce::DynamicObject();
            to->setProperty ("index", t.index);
            to->setProperty ("name", t.name);
            to->setProperty ("color", t.colourHex);
            to->setProperty ("icon", t.iconKey);
            to->setProperty ("volDb", std::round (t.volDb * 10.0f) * 0.1f);
            to->setProperty ("pan", std::round (t.pan * 100.0f) * 0.01f);
            to->setProperty ("mute", t.mute);
            to->setProperty ("solo", t.solo);
            to->setProperty ("send1Db", std::round (t.send1Db * 10.0f) * 0.1f);
            to->setProperty ("send2Db", std::round (t.send2Db * 10.0f) * 0.1f);
            to->setProperty ("stackName", t.stackName);
            to->setProperty ("groupIdx", t.groupIdx);
            if (! t.eqJson.isVoid()) to->setProperty ("eq", t.eqJson);
            arr.add (juce::var (to));
        }
        o->setProperty ("tracks", arr);
        return juce::JSON::toString (juce::var (o), true);
    }

    struct ParsedCommand
    {
        juce::String cmd;
        juce::String a;
        juce::String b;
        juce::String d;
        juce::String e;
    };

    static ParsedCommand parseQueryString (const juce::String& qs)
    {
        ParsedCommand pc;
        for (const auto& kv : juce::StringArray::fromTokens (qs, "&", ""))
        {
            const auto k = kv.upToFirstOccurrenceOf ("=", false, false);
            const auto v = juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false));
            if      (k == "c") pc.cmd = v;
            else if (k == "a") pc.a   = v;
            else if (k == "b") pc.b   = v;
            else if (k == "d") pc.d   = v;
            else if (k == "e") pc.e   = v;
        }
        return pc;
    }

    StudioRemoteServer() : juce::Thread ("ProsodyStudioRemoteServer") {}
    ~StudioRemoteServer() override { stopServer(); }

    bool startServer (int listenPort = 8766)
    {
        if (running.load()) return true;
        port = listenPort;
        if (! listener.createListener (port))
            return false;
        // Also bind UDP auto-discovery responder (port 8767) so Android tablets find Mac with ZERO IP typing!
        udpDiscovery.bindToPort (listenPort + 1);
        running.store (true);
        startThread();
        return true;
    }

    void stopServer()
    {
        running.store (false);
        listener.close();
        udpDiscovery.shutdown();
        signalThreadShouldExit();
        stopThread (800);
    }

    bool isRunning() const noexcept { return running.load(); }
    int getPort() const noexcept { return port; }

    bool hasRecentClient (double withinSeconds = 12.0) const noexcept
    {
        const double last = lastClientPollSec.load (std::memory_order_relaxed);
        if (last <= 0.0) return false;
        return (juce::Time::getMillisecondCounterHiRes() * 0.001 - last) < withinSeconds;
    }

    void updateSnapshot (const StateSnapshot& snap)
    {
        const juce::SpinLock::ScopedLockType sl (snapLock);
        snapshot = snap;
    }

    static juce::String getLocalLanUrl (int listenPort = 8766)
    {
        juce::String ip = "127.0.0.1";
        for (const auto& addr : juce::IPAddress::getAllAddresses (false))
        {
            const auto s = addr.toString();
            if (s.startsWith ("192.168.") || s.startsWith ("10.") || s.startsWith ("172."))
            {
                ip = s;
                break;
            }
        }
        return "http://" + ip + ":" + juce::String (listenPort);
    }

    // Dispatched cleanly on the JUCE Message Thread!
    std::function<void (const ParsedCommand&)> onCommand;
    std::function<void (const juce::String& jsonBody)> onTouchMixImport;

private:
    void pollUdpDiscovery()
    {
        if (udpDiscovery.getBoundPort() <= 0) return;
        if (udpDiscovery.waitUntilReady (true, 0) <= 0) return;
        char buf[256] = {};
        juce::String senderIp;
        int senderPort = 0;
        const int n = udpDiscovery.read (buf, sizeof (buf) - 1, false, senderIp, senderPort);
        if (n > 0 && juce::String (buf, static_cast<size_t> (n)).contains ("PROSODY_STUDIO_DISCOVER"))
        {
            juce::String song;
            {
                const juce::SpinLock::ScopedLockType sl (snapLock);
                song = snapshot.songTitle;
            }
            const juce::String reply = "{\"app\":\"Prosody Studio\",\"port\":" + juce::String (port)
                                     + ",\"song\":\"" + song.replace ("\"", "") + "\"}";
            udpDiscovery.write (senderIp, senderPort, reply.toRawUTF8(), static_cast<int> (reply.getNumBytesAsUTF8()));
        }
    }

    void run() override
    {
        while (! threadShouldExit() && running.load())
        {
            pollUdpDiscovery();
            if (listener.waitUntilReady (true, 120) <= 0)
                continue;
            std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
            if (client == nullptr) continue;

            juce::MemoryBlock reqData;
            char chunk[4096];
            int totalRead = 0;
            while (totalRead < 65536)
            {
                const int n = client->read (chunk, sizeof (chunk), false);
                if (n <= 0) break;
                reqData.append (chunk, static_cast<size_t> (n));
                totalRead += n;
                const auto curStr = reqData.toString();
                const int hdrEnd = curStr.indexOf ("\r\n\r\n");
                if (hdrEnd >= 0)
                {
                    int contentLen = 0;
                    for (const auto& line : juce::StringArray::fromLines (curStr.substring (0, hdrEnd)))
                        if (line.startsWithIgnoreCase ("Content-Length:"))
                            contentLen = line.fromFirstOccurrenceOf (":", false, false).trim().getIntValue();
                    const int bodyHave = totalRead - (hdrEnd + 4);
                    if (bodyHave >= contentLen) break;
                }
                if (client->waitUntilReady (true, 80) <= 0) break;
            }
            if (totalRead <= 0) { client->close(); continue; }

            const juce::String req = reqData.toString();
            const auto firstLine = req.upToFirstOccurrenceOf ("\r\n", false, false);
            const auto method = firstLine.upToFirstOccurrenceOf (" ", false, false);
            const auto path = firstLine.fromFirstOccurrenceOf (" ", false, false)
                                       .upToFirstOccurrenceOf (" ", false, false);

            lastClientPollSec.store (juce::Time::getMillisecondCounterHiRes() * 0.001, std::memory_order_relaxed);

            if (method == "OPTIONS")
            {
                sendCorsPreflight (*client);
            }
            else if (path.startsWith ("/api/cmd"))
            {
                const auto pc = parseQueryString (path.fromFirstOccurrenceOf ("?", false, false));
                if (pc.cmd.isNotEmpty() && onCommand)
                {
                    auto cb = onCommand;
                    juce::MessageManager::callAsync ([cb, pc] { cb (pc); });
                }
                sendHttp (*client, "application/json", "{\"ok\":true}");
            }
            else if (path.startsWith ("/api/state"))
            {
                StateSnapshot copy;
                {
                    const juce::SpinLock::ScopedLockType sl (snapLock);
                    copy = snapshot;
                }
                sendHttp (*client, "application/json", toCompactJson (copy));
            }
            else if (path.startsWith ("/api/touch/export"))
            {
                StateSnapshot copy;
                {
                    const juce::SpinLock::ScopedLockType sl (snapLock);
                    copy = snapshot;
                }
                sendHttp (*client, "application/json", toTouchExportJson (copy));
            }
            else if (path.startsWith ("/api/touch/import"))
            {
                const int hdrEnd = req.indexOf ("\r\n\r\n");
                const auto body = (hdrEnd >= 0) ? req.substring (hdrEnd + 4).trim() : juce::String();
                if (body.startsWith ("{") && onTouchMixImport)
                {
                    auto cb = onTouchMixImport;
                    juce::MessageManager::callAsync ([cb, body] { cb (body); });
                    sendHttp (*client, "application/json", "{\"ok\":true,\"applied\":true}");
                }
                else
                {
                    sendHttp (*client, "application/json", "{\"ok\":false,\"error\":\"Empty JSON body\"}");
                }
            }
            else if (path.startsWith ("/api/ping"))
            {
                sendHttp (*client, "application/json",
                          "{\"ok\":true,\"app\":\"Prosody Studio\",\"port\":" + juce::String (port) + "}");
            }
            else
            {
                sendHttp (*client, "text/plain; charset=utf-8",
                          "Prosody Studio Remote Server running on " + getLocalLanUrl (port)
                          + " - Connect using Prosody Remote app (Studio DAW Remote tab).");
            }
            client->close();
        }
    }

    static void sendCorsPreflight (juce::StreamingSocket& sock)
    {
        juce::String hdr;
        hdr << "HTTP/1.1 204 No Content\r\n"
            << "Access-Control-Allow-Origin: *\r\n"
            << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            << "Access-Control-Allow-Headers: Content-Type\r\n"
            << "Access-Control-Allow-Private-Network: true\r\n"
            << "Content-Length: 0\r\n"
            << "Connection: close\r\n\r\n";
        sock.write (hdr.toRawUTF8(), static_cast<int> (hdr.getNumBytesAsUTF8()));
    }

    static void sendHttp (juce::StreamingSocket& sock, const juce::String& contentType, const juce::String& body)
    {
        const auto utf8 = body.toRawUTF8();
        const int len = static_cast<int> (std::strlen (utf8));
        juce::String hdr;
        hdr << "HTTP/1.1 200 OK\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << len << "\r\n"
            << "Access-Control-Allow-Origin: *\r\n"
            << "Access-Control-Allow-Private-Network: true\r\n"
            << "Cache-Control: no-store\r\n"
            << "Connection: close\r\n\r\n";
        sock.write (hdr.toRawUTF8(), static_cast<int> (hdr.getNumBytesAsUTF8()));
        if (len > 0)
            sock.write (utf8, len);
    }

    juce::StreamingSocket listener;
    juce::DatagramSocket udpDiscovery { true };
    int port = 8766;
    std::atomic<bool> running { false };
    std::atomic<double> lastClientPollSec { 0.0 };
    juce::SpinLock snapLock;
    StateSnapshot snapshot;
};
