#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <array>
#include <atomic>
#include <functional>

namespace te = tracktion;

enum class LiveControllerProfile
{
    NektarKeyboard = 0,
    NovationMk3,
    TabletRemote,
    RolandWeighted
};

/**
 * Shared atomic hardware CC bus updated in real time from incoming MIDI (Nektar / Novation Mk3 / Roland)
 * and consumed safely on the UI/engine timer to move Ableton Macros & Keys Layer Faders live!
 */
struct LiveHardwareCcBus
{
    static LiveHardwareCcBus& instance()
    {
        static LiveHardwareCcBus inst;
        return inst;
    }

    void setProfile (LiveControllerProfile p) noexcept { profile.store (static_cast<int> (p), std::memory_order_relaxed); }
    LiveControllerProfile getProfile() const noexcept  { return static_cast<LiveControllerProfile> (profile.load (std::memory_order_relaxed)); }

    void pushIncomingCc (int ccNum, int val0to127) noexcept
    {
        const float norm = juce::jlimit (0.0f, 1.0f, static_cast<float> (val0to127) / 127.0f);
        const auto prof = getProfile();

        if (prof == LiveControllerProfile::NovationMk3)
        {
            // Novation Launch Control XL Mk3 & Launchkey / SL Mk3:
            //  - Launch Control XL3 Faders 1..4 (CC 77..80) or Launchkey (CC 41..44) -> 4 Keys Layer Volumes
            //  - Launch Control XL3 Faders 5..8 (CC 81..84) or Launchkey (CC 45..48) -> Mod, Delay, Reverb, Drone
            //  - Launch Control XL3 Row 1/2/3 Knobs (CC 13..20, CC 29..36, CC 49..56) or Pots (CC 21..28) -> 8 Macros
            if (ccNum >= 13 && ccNum <= 20)
            {
                const int m = ccNum - 13;
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if (ccNum >= 21 && ccNum <= 28)
            {
                const int m = ccNum - 21;
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if (ccNum >= 29 && ccNum <= 36)
            {
                const int m = ccNum - 29;
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if ((ccNum >= 77 && ccNum <= 80) || (ccNum >= 41 && ccNum <= 44))
            {
                const int l = (ccNum >= 77) ? (ccNum - 77) : (ccNum - 41);
                layerValues[static_cast<size_t> (l)].store (norm, std::memory_order_relaxed);
                layerDirtyMask.fetch_or (1u << l, std::memory_order_relaxed);
            }
            else if ((ccNum >= 81 && ccNum <= 84) || (ccNum >= 45 && ccNum <= 48))
            {
                const int m = 4 + ((ccNum >= 81) ? (ccNum - 81) : (ccNum - 45));
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if (ccNum == 11 || ccNum == 1)
            {
                macroValues[1].store (norm, std::memory_order_relaxed); // Swell macro
                macroDirtyMask.fetch_or (1u << 1, std::memory_order_relaxed);
            }
        }
        else if (prof == LiveControllerProfile::NektarKeyboard)
        {
            // Nektar Impact / Panorama:
            //  - Faders: CC 73..76 or CC 12..15 -> 4 Keys Layers
            //  - Pots:   CC 77..80 or CC 21..28 -> Macros
            //  - Volume/Expr Pedal (CC 7 / CC 11) -> Pad Swell Macro (1)
            if (ccNum >= 73 && ccNum <= 76)
            {
                const int l = ccNum - 73;
                layerValues[static_cast<size_t> (l)].store (norm, std::memory_order_relaxed);
                layerDirtyMask.fetch_or (1u << l, std::memory_order_relaxed);
            }
            else if (ccNum >= 12 && ccNum <= 15)
            {
                const int l = ccNum - 12;
                layerValues[static_cast<size_t> (l)].store (norm, std::memory_order_relaxed);
                layerDirtyMask.fetch_or (1u << l, std::memory_order_relaxed);
            }
            else if (ccNum >= 77 && ccNum <= 80)
            {
                const int m = ccNum - 77;
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if (ccNum >= 21 && ccNum <= 28)
            {
                const int m = ccNum - 21;
                macroValues[static_cast<size_t> (m)].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << m, std::memory_order_relaxed);
            }
            else if (ccNum == 11 || ccNum == 7)
            {
                macroValues[1].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << 1, std::memory_order_relaxed);
            }
        }
        else if (prof == LiveControllerProfile::RolandWeighted)
        {
            if (ccNum == 11 || ccNum == 1)
            {
                macroValues[1].store (norm, std::memory_order_relaxed);
                macroDirtyMask.fetch_or (1u << 1, std::memory_order_relaxed);
            }
        }
    }

    std::atomic<int> profile { 0 };
    std::array<std::atomic<float>, 8> macroValues {};
    std::array<std::atomic<float>, 4> layerValues {};
    std::atomic<uint32_t> macroDirtyMask { 0 };
    std::atomic<uint32_t> layerDirtyMask { 0 };
};

/**
 * Built-in Zero-Dependency Wi-Fi Tablet Remote Control Server (HTTP on port 8765).
 * Open http://<Mac-IP>:8765 in Safari on any iPad/tablet on the same Wi-Fi to get
 * giant glowing stage controls for Scenes (A / A+B / B), Section Pads, Play/Stop,
 * 4 Keys Layers, 8 Ableton Macros, and the 12-Key Tonic Drone Pad!
 */
class LiveTabletRemoteServer : private juce::Thread
{
public:
    struct StateSnapshot
    {
        juce::String songTitle = "Prosody Stage";
        juce::String songKey = "G major";
        double bpm = 120.0;
        bool playing = false;
        bool clickOn = false;
        bool loopOn = false;
        int sceneMode = 0; // 0=A, 1=B, 2=Both A+B
        bool droneOn = false;
        int droneKey = 7;
        int droneQuick = 0; // 0=Warm, 1=Ambient, 2=Shimmer
        int droneFilter = 78; // 0..100
        int droneVol = 72;    // 0..100
        int droneFadeInTenths = 30;  // 30 = 3.0s
        int droneFadeOutTenths = 50; // 50 = 5.0s
        juce::String liveChord;
        int songIndex = 0;
        juce::StringArray songTitles;
        int patchIndex = 0;
        juce::StringArray patchNames;
        juce::StringArray sectionNames;
        int activeSection = 0;
        int activeLayers = 4;
        std::array<bool, 8> layerOn     { true, false, false, false, false, false, false, false };
        std::array<int, 8>  layerVols   { 91, 85, 85, 85, 85, 85, 85, 85 }; // 0..100 (-60..+6 dB)
        std::array<juce::String, 8> layerNames {
            "1. MAIN PIANO", "2. WARM PAD", "3. SYNTH LEAD", "4. SUB / BASS",
            "5. E-PIANO",    "6. STRINGS",  "7. ORGAN",      "8. EXTRA"
        };
        std::array<bool, 8> layerFxBus  { true, false, true, false, true, false, true, true };
        std::array<bool, 8> layerFxDly  { true, false, true, false, false, false, false, true };
        std::array<bool, 8> layerFxRev  { true, false, true, false, true, true, true, true };
        std::array<bool, 6> fxOn { false, false, true, false, true, true };
        std::array<juce::String, 6> fxActiveNames { "Chorus", "Warm Tube", "Stage EQ", "1/4 Delay", "Hall", "Optical Comp" };
        std::array<int, 14> fxVals { 35, 45, 30, 55, 50, 50, 50, 42, 24, 62, 30, 32, 65, 65 };
        std::array<int, 8> macros { 55, 85, 45, 25, 40, 24, 30, 65 };
        int masterVol = 91; // 0..100 (-60..+6 dB, 91 = 0.0 dB)
        bool masterMute = false;
        int transposeSt = 0; // Global song transpose (-6..+6 semitones)
        juce::String mdNotes; // Per-song MD cues / chord reminders for Prosody Remote
    };

    static juce::String toCompactJson (const StateSnapshot& s)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("song", s.songTitle);
        o->setProperty ("key", s.songKey);
        o->setProperty ("bpm", juce::roundToInt (s.bpm));
        o->setProperty ("playing", s.playing);
        o->setProperty ("click", s.clickOn);
        o->setProperty ("loop", s.loopOn);
        o->setProperty ("scene", s.sceneMode);
        o->setProperty ("droneOn", s.droneOn);
        o->setProperty ("droneKey", s.droneKey);
        o->setProperty ("droneQuick", s.droneQuick);
        o->setProperty ("droneFilter", s.droneFilter);
        o->setProperty ("droneVol", s.droneVol);
        o->setProperty ("droneFadeIn", s.droneFadeInTenths);
        o->setProperty ("droneFadeOut", s.droneFadeOutTenths);
        o->setProperty ("chord", s.liveChord);
        o->setProperty ("songIdx", s.songIndex);
        o->setProperty ("patchIdx", s.patchIndex);
        o->setProperty ("activeSec", s.activeSection);
        o->setProperty ("activeLayers", juce::jlimit (4, 8, s.activeLayers));

        juce::Array<juce::var> songs, patches, secs, lays, lvols, lnames, lfxb, lfxd, lfxr, fxo, fxn, fxv, macs;
        for (const auto& sn : s.songTitles) songs.add (sn);
        for (const auto& pn : s.patchNames) patches.add (pn);
        for (const auto& sn : s.sectionNames) secs.add (sn);
        for (bool on : s.layerOn) lays.add (on);
        for (int lv : s.layerVols) lvols.add (lv);
        for (const auto& ln : s.layerNames) lnames.add (ln);
        for (bool b : s.layerFxBus) lfxb.add (b);
        for (bool b : s.layerFxDly) lfxd.add (b);
        for (bool b : s.layerFxRev) lfxr.add (b);
        for (bool on : s.fxOn) fxo.add (on);
        for (const auto& fn : s.fxActiveNames) fxn.add (fn);
        for (int fv : s.fxVals) fxv.add (fv);
        for (int mv : s.macros) macs.add (mv);

        o->setProperty ("songs", songs);
        o->setProperty ("patches", patches);
        o->setProperty ("sections", secs);
        o->setProperty ("layers", lays);
        o->setProperty ("layerVols", lvols);
        o->setProperty ("layerNames", lnames);
        o->setProperty ("layerFxBus", lfxb);
        o->setProperty ("layerFxDly", lfxd);
        o->setProperty ("layerFxRev", lfxr);
        o->setProperty ("fxOn", fxo);
        o->setProperty ("fxNames", fxn);
        o->setProperty ("fxVals", fxv);
        o->setProperty ("macros", macs);
        o->setProperty ("masterVol", s.masterVol);
        o->setProperty ("masterMute", s.masterMute);
        o->setProperty ("transpose", s.transposeSt);
        o->setProperty ("mdNotes", s.mdNotes);
        return juce::JSON::toString (juce::var (o), true);
    }

    LiveTabletRemoteServer() : juce::Thread ("TabLogicLiveRemoteServer") {}
    ~LiveTabletRemoteServer() override { stopServer(); }

    bool startServer (int listenPort = 8765)
    {
        if (running.load()) return true;
        port = listenPort;
        if (! listener.createListener (port))
            return false;
        // Bind Stage UDP Auto-Discovery responder on port 8768 (zero IP typing on tablet!)
        udpDiscovery.bindToPort (listenPort + 3);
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

    void updateSnapshot (const StateSnapshot& snap)
    {
        const juce::SpinLock::ScopedLockType sl (snapLock);
        snapshot = snap;
    }

    static juce::String getLocalLanUrl (int listenPort = 8765)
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
    std::function<void (const juce::String& cmd, const juce::String& arg1, const juce::String& arg2)> onCommand;

private:
    void pollUdpDiscovery()
    {
        if (udpDiscovery.getBoundPort() <= 0) return;
        if (udpDiscovery.waitUntilReady (true, 0) <= 0) return;
        char buf[256] = {};
        juce::String senderIp;
        int senderPort = 0;
        const int n = udpDiscovery.read (buf, sizeof (buf) - 1, false, senderIp, senderPort);
        if (n > 0 && juce::String (buf, static_cast<size_t> (n)).contains ("PROSODY_STAGE_DISCOVER"))
        {
            juce::String song;
            {
                const juce::SpinLock::ScopedLockType sl (snapLock);
                song = snapshot.songTitle;
            }
            const juce::String reply = "{\"app\":\"Prosody Stage\",\"port\":" + juce::String (port)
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

            char reqBuf[4096] = {};
            const int n = client->read (reqBuf, sizeof (reqBuf) - 1, false);
            if (n <= 0) continue;

            const juce::String req (reqBuf, static_cast<size_t> (n));
            const auto firstLine = req.upToFirstOccurrenceOf ("\r\n", false, false);
            const auto path = firstLine.fromFirstOccurrenceOf (" ", false, false)
                                       .upToFirstOccurrenceOf (" ", false, false);

            if (path.startsWith ("/api/cmd"))
            {
                const auto qs = path.fromFirstOccurrenceOf ("?", false, false);
                juce::String cmd, a1, a2;
                for (const auto& kv : juce::StringArray::fromTokens (qs, "&", ""))
                {
                    const auto k = kv.upToFirstOccurrenceOf ("=", false, false);
                    const auto v = juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false));
                    if (k == "c") cmd = v;
                    else if (k == "a") a1 = v;
                    else if (k == "b") a2 = v;
                }
                if (cmd.isNotEmpty() && onCommand)
                {
                    auto cb = onCommand;
                    juce::MessageManager::callAsync ([cb, cmd, a1, a2] { cb (cmd, a1, a2); });
                }
                sendHttp (*client, "application/json", "{\"ok\":true}");
            }
            else if (path.startsWith ("/api/ping"))
            {
                sendHttp (*client, "application/json",
                          "{\"ok\":true,\"app\":\"Prosody Stage\",\"port\":" + juce::String (port) + "}");
            }
            else if (path.startsWith ("/api/state"))
            {
                sendHttp (*client, "application/json", buildStateJson());
            }
            else
            {
                sendHttp (*client, "text/html; charset=utf-8", buildTabletHtml());
            }
            client->close();
        }
    }

    void sendHttp (juce::StreamingSocket& sock, const juce::String& contentType, const juce::String& body)
    {
        const auto utf8 = body.toRawUTF8();
        const int len = static_cast<int> (std::strlen (utf8));
        juce::String hdr;
        hdr << "HTTP/1.1 200 OK\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << len << "\r\n"
            << "Access-Control-Allow-Origin: *\r\n"
            << "Connection: close\r\n\r\n";
        sock.write (hdr.toRawUTF8(), static_cast<int> (hdr.getNumBytesAsUTF8()));
        sock.write (utf8, len);
    }

    juce::String buildStateJson()
    {
        StateSnapshot s;
        {
            const juce::SpinLock::ScopedLockType sl (snapLock);
            s = snapshot;
        }
        return toCompactJson (s);
    }

    static juce::String buildTabletHtml()
    {
        return R"HTML(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>TabLogic Live Remote</title><style>
*{box-sizing:border-box;user-select:none;-webkit-user-select:none}
body{margin:0;background:#121715;color:#ebe5d5;font-family:-apple-system,system-ui,sans-serif;padding:12px}
.top{display:flex;gap:8px;align-items:center;background:#1c2420;border:1px solid #6b4f35;border-radius:10px;padding:10px;margin-bottom:10px}
.title{flex:1;font-size:18px;font-weight:700;color:#f0c882}
.btn{border:1px solid #56412e;background:#232c28;color:#ebe5d5;border-radius:8px;padding:12px 14px;font-weight:700;font-size:14px;cursor:pointer}
.btn.on{background:#2c7c96;border-color:#5cd4f2;color:#fff}
.btn.play{background:#4f9422;color:#fff}.btn.amber{background:#a8762a;color:#fff}.btn.red{background:#b83c32;color:#fff}
.grid{display:grid;gap:8px;margin-bottom:10px}.g3{grid-template-columns:repeat(3,1fr)}.g4{grid-template-columns:repeat(4,1fr)}.g6{grid-template-columns:repeat(6,1fr)}
.card{background:#1b221f;border:1px solid #56412e;border-radius:10px;padding:10px;margin-bottom:10px}
.lbl{font-size:11px;font-weight:700;color:#cfac77;margin-bottom:6px;letter-spacing:0.6px}
input[type=range]{width:100%;accent-color:#cfac77;height:26px}
</style></head><body>
<div class="top">
  <button id="playBtn" class="btn play" onclick="cmd('play')">PLAY</button>
  <button class="btn" onclick="cmd('prev')">&lt;</button>
  <button class="btn" onclick="cmd('next')">&gt;</button>
  <div class="title" id="songTitle">TabLogic Live</div>
  <button class="btn red" onclick="cmd('panic')">PANIC</button>
</div>
<div class="card"><div class="lbl">NORD LAYER SCENES</div>
  <div class="grid g3">
    <button id="sc0" class="btn" onclick="cmd('scene','0')">SCENE A</button>
    <button id="sc2" class="btn" onclick="cmd('scene','2')">BOTH A + B</button>
    <button id="sc1" class="btn" onclick="cmd('scene','1')">SCENE B</button>
  </div>
</div>
<div class="card"><div class="lbl">LIVE SECTION PADS (QUANTIZED BAR 1)</div><div id="secs" class="grid g4"></div></div>
<div class="card"><div class="lbl">KEYS STACK LAYERS &amp; PER-LAYER FX <button class="btn" style="padding:3px 9px;margin-left:8px" onclick="cmd('addLayer')">+ Layer</button><button class="btn" style="padding:3px 9px;margin-left:4px" onclick="cmd('remLayer')">-</button></div>
  <div id="layerGrid" class="grid g4"></div>
</div>
<div class="card"><div class="lbl">8 ABLETON MACROS</div><div id="macs" class="grid g4"></div></div>
<div class="card"><div class="lbl">AMBIENT TONIC DRONE PAD <button id="drOn" class="btn" style="padding:4px 10px;margin-left:8px" onclick="cmd('droneToggle')">OFF</button></div>
  <div id="dkeys" class="grid g6"></div>
</div>
<script>
const mNames=['BRIGHT','SWELL','WARMTH','DRIVE','MOD','DELAY','REVERB','DRONE'];
const kNames=['C','C#','D','Eb','E','F','F#','G','Ab','A','Bb','B'];
function cmd(c,a='',b=''){fetch('/api/cmd?c='+encodeURIComponent(c)+'&a='+encodeURIComponent(a)+'&b='+encodeURIComponent(b)).then(()=>setTimeout(poll,60));}
const macEl=document.getElementById('macs');
mNames.forEach((n,i)=>{macEl.innerHTML+='<div><div style="font-size:10px;color:#b3ad9e">'+n+'</div><input id="m'+i+'" type="range" min="0" max="100" oninput="cmd(\'macro\','+i+',this.value)"></div>';});
const dkEl=document.getElementById('dkeys');
kNames.forEach((k,i)=>{dkEl.innerHTML+='<button id="dk'+i+'" class="btn" style="padding:10px 4px" onclick="cmd(\'droneKey\','+i+')">'+k+'</button>';});
function poll(){fetch('/api/state').then(r=>r.json()).then(s=>{
  document.getElementById('songTitle').textContent=s.song+'  ('+Math.round(s.bpm)+' BPM | '+s.key+')';
  const pb=document.getElementById('playBtn'); pb.textContent=s.playing?'STOP':'PLAY'; pb.className='btn '+(s.playing?'amber':'play');
  [0,1,2].forEach(i=>document.getElementById('sc'+i).className='btn'+(s.scene===i?' on':''));
  const lg=document.getElementById('layerGrid'); const nL=Math.max(4,Math.min(8,s.activeLayers||4));
  let lh=''; for(let i=0;i<nL;i++){
    const nm=(s.layerNames&&s.layerNames[i])||('Layer '+(i+1));
    const on=s.layers&&s.layers[i];
    const fb=s.layerFxBus&&s.layerFxBus[i], fd=s.layerFxDly&&s.layerFxDly[i], fr=s.layerFxRev&&s.layerFxRev[i];
    lh+='<div style="display:flex;flex-direction:column;gap:4px">'
      +'<button class="btn'+(on?' on':'')+'" onclick="cmd(\'layer\',\''+i+'\')">'+nm+'</button>'
      +'<div style="display:flex;gap:3px">'
      +'<button class="btn'+(fb?' on':'')+'" style="flex:1;padding:5px 2px;font-size:10px" onclick="cmd(\'lfx\',\''+i+'\',\'bus\')">FX</button>'
      +'<button class="btn'+(fd?' play':'')+'" style="flex:1;padding:5px 2px;font-size:10px" onclick="cmd(\'lfx\',\''+i+'\',\'dly\')">DLY</button>'
      +'<button class="btn'+(fr?' amber':'')+'" style="flex:1;padding:5px 2px;font-size:10px" onclick="cmd(\'lfx\',\''+i+'\',\'rev\')">REV</button>'
      +'</div></div>';
  } lg.innerHTML=lh;
  const secEl=document.getElementById('secs');
  if(secEl.childElementCount!==s.sections.length){secEl.innerHTML=s.sections.map((n,i)=>'<button id="sec'+i+'" class="btn" onclick="cmd(\'sec\','+i+')">'+n.toUpperCase()+'</button>').join('');}
  s.sections.forEach((_,i)=>{const el=document.getElementById('sec'+i);if(el)el.className='btn'+(s.activeSec===i?' amber':'');});
  const dBtn=document.getElementById('drOn'); dBtn.textContent=s.droneOn?'ON':'OFF'; dBtn.className='btn'+(s.droneOn?' on':'');
  kNames.forEach((_,i)=>document.getElementById('dk'+i).className='btn'+(s.droneKey===i&&s.droneOn?' on':''));
}).catch(()=>{});}
poll(); setInterval(poll,800);
</script></body></html>)HTML";
    }

    juce::StreamingSocket listener;
    juce::DatagramSocket udpDiscovery { true };
    std::atomic<bool> running { false };
    int port = 8765;
    juce::SpinLock snapLock;
    StateSnapshot snapshot;
};
