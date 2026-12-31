#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro–style Channel & Track Icon System:
 *  - 37 handcrafted vector icons across 7 categories (Drums, Bass, Guitars, Keys/Synths,
 *    Vocals, Strings/Brass/Winds, Audio/FX/Utility).
 *  - Automatic smart detection from track name, loaded plugins, Aux Bus state, and trackKind
 *    whenever no manual override is set (track.state["trackIcon"] is empty or "auto").
 *  - Right-click visual Icon Picker popover (juce::CallOutBox) with category filter tabs,
 *    "Auto (Smart Match)" toggle, and instant persistence to track.state["trackIcon"].
 */
namespace ProsodyTrackIcons
{
    enum class Category
    {
        All = 0,
        Drums,
        Bass,
        Guitars,
        Keys,
        Vocals,
        Orchestral,
        Utility
    };

    enum class IconId
    {
        // Drums & Percussion
        Drums = 0,
        Kick,
        Snare,
        HiHat,
        Percussion,
        DrumMachine,

        // Bass
        ElectricBass,
        UprightBass,
        SynthBass,

        // Guitars & Plucked
        AcousticGuitar,
        ElectricGuitar,
        GuitarAmp,
        Ukulele,

        // Keyboards & Synths
        GrandPiano,
        ElectricPiano,
        Organ,
        Synth,
        Pad,
        MidiKeys,

        // Vocals & Speech
        VocalMic,
        StageMic,
        Choir,
        Podcast,

        // Strings, Brass & Winds
        Strings,
        Cello,
        Brass,
        Saxophone,
        Woodwind,

        // Audio, FX & Utility
        Waveform,
        StereoWave,
        Fx,
        Reverb,
        Delay,
        Click,
        Bus,
        Stack,
        Master,

        Count
    };

    struct IconInfo
    {
        IconId id;
        const char* key;       // Persisted in track.state["trackIcon"]
        const char* label;     // Short UI label
        Category category;
        juce::uint32 tintArgb; // Logic-inspired natural tint colour
    };

    inline const std::array<IconInfo, static_cast<size_t> (IconId::Count)>& allIcons()
    {
        static const std::array<IconInfo, static_cast<size_t> (IconId::Count)> kIcons = {{
            // Drums & Percussion
            { IconId::Drums,          "drums",           "Drum Kit",     Category::Drums,      0xfff08a4b },
            { IconId::Kick,           "kick",            "Kick",         Category::Drums,      0xffe86b42 },
            { IconId::Snare,          "snare",           "Snare",        Category::Drums,      0xfff2a855 },
            { IconId::HiHat,          "hihat",           "Hi-Hat",       Category::Drums,      0xffecc660 },
            { IconId::Percussion,     "percussion",      "Percussion",   Category::Drums,      0xffde8844 },
            { IconId::DrumMachine,    "drummachine",     "808 / Pads",   Category::Drums,      0xffe85c5c },

            // Bass
            { IconId::ElectricBass,   "bass",            "Elec Bass",    Category::Bass,       0xff5498e8 },
            { IconId::UprightBass,    "upright_bass",    "Upright",      Category::Bass,       0xffb87b48 },
            { IconId::SynthBass,      "synth_bass",      "Synth Bass",   Category::Bass,       0xff6a7ef0 },

            // Guitars & Plucked
            { IconId::AcousticGuitar, "acoustic_guitar", "Acoustic Gtr", Category::Guitars,    0xffd99b52 },
            { IconId::ElectricGuitar, "electric_guitar", "Electric Gtr", Category::Guitars,    0xffd96459 },
            { IconId::GuitarAmp,      "guitar_amp",      "Guitar Amp",   Category::Guitars,    0xffc97a42 },
            { IconId::Ukulele,        "ukulele",         "Plucked",      Category::Guitars,    0xffe0ad63 },

            // Keyboards & Synths
            { IconId::GrandPiano,     "piano",           "Grand Piano",  Category::Keys,       0xffebe5d8 },
            { IconId::ElectricPiano,  "electric_piano",  "Elec Piano",   Category::Keys,       0xff6ec6c2 },
            { IconId::Organ,          "organ",           "Organ / B3",   Category::Keys,       0xffcc864e },
            { IconId::Synth,          "synth",           "Synth",        Category::Keys,       0xff9c72f2 },
            { IconId::Pad,            "pad",             "Synth Pad",    Category::Keys,       0xff62b6f0 },
            { IconId::MidiKeys,       "midi",            "MIDI Keys",    Category::Keys,       0xff92d478 },

            // Vocals & Speech
            { IconId::VocalMic,       "vocal_mic",       "Studio Mic",   Category::Vocals,     0xffe87aa4 },
            { IconId::StageMic,       "stage_mic",       "Stage Mic",    Category::Vocals,     0xffde6888 },
            { IconId::Choir,          "choir",           "Choir / BGV",  Category::Vocals,     0xffc98be8 },
            { IconId::Podcast,        "podcast",         "Speech",       Category::Vocals,     0xff78c8b0 },

            // Strings, Brass & Winds
            { IconId::Strings,        "strings",         "Strings",      Category::Orchestral, 0xffd48752 },
            { IconId::Cello,          "cello",           "Cello",        Category::Orchestral, 0xffbd6b42 },
            { IconId::Brass,          "brass",           "Brass",        Category::Orchestral, 0xffe8bf52 },
            { IconId::Saxophone,      "sax",             "Saxophone",    Category::Orchestral, 0xffe6b244 },
            { IconId::Woodwind,       "woodwind",        "Woodwind",     Category::Orchestral, 0xff8ec4c8 },

            // Audio, FX & Utility
            { IconId::Waveform,       "waveform",        "Audio",        Category::Utility,    0xff56b4e8 },
            { IconId::StereoWave,     "stereo_wave",     "Stereo Audio", Category::Utility,    0xff4ec9b0 },
            { IconId::Fx,             "fx",              "SFX / FX",     Category::Utility,    0xffc77dff },
            { IconId::Reverb,         "reverb",          "Reverb",       Category::Utility,    0xff64b5f6 },
            { IconId::Delay,          "delay",           "Delay",        Category::Utility,    0xff4dd0e1 },
            { IconId::Click,          "click",           "Click",        Category::Utility,    0xffb0bec5 },
            { IconId::Bus,            "bus",             "Aux Bus",      Category::Utility,    0xff7986cb },
            { IconId::Stack,          "stack",           "Track Stack",  Category::Utility,    0xffd4a259 },
            { IconId::Master,         "master",          "Master",       Category::Utility,    0xffe8b85a }
        }};
        return kIcons;
    }

    inline const IconInfo& infoFor (IconId id)
    {
        const auto& list = allIcons();
        const size_t idx = static_cast<size_t> (id);
        return idx < list.size() ? list[idx] : list[static_cast<size_t> (IconId::MidiKeys)];
    }

    inline bool findByKey (const juce::String& key, IconId& outId)
    {
        if (key.isEmpty() || key.equalsIgnoreCase ("auto"))
            return false;
        for (const auto& info : allIcons())
        {
            if (key.equalsIgnoreCase (info.key))
            {
                outId = info.id;
                return true;
            }
        }
        return false;
    }

    inline const char* categoryName (Category c)
    {
        switch (c)
        {
            case Category::All:        return "All";
            case Category::Drums:      return "Drums";
            case Category::Bass:       return "Bass";
            case Category::Guitars:    return "Guitars";
            case Category::Keys:       return "Keys";
            case Category::Vocals:     return "Vocals";
            case Category::Orchestral: return "Orch";
            case Category::Utility:    return "Audio/FX";
        }
        return "All";
    }

    //==========================================================================
    // Smart Auto-Detection from Track Name, Plugins, Aux Bus & Track Kind
    //==========================================================================
    inline bool matchKeywordToIcon (const juce::String& textLower, IconId& outId)
    {
        if (textLower.isEmpty())
            return false;

        auto has = [&] (const char* token) { return textLower.contains (token); };
        auto hasWord = [&] (const char* word)
        {
            const juce::String padded = " " + textLower + " ";
            const juce::String w (word);
            return padded.contains (" " + w + " ")
                || padded.contains (" " + w + "-")
                || padded.contains ("-" + w + " ")
                || padded.contains ("_" + w + "_")
                || padded.contains (" " + w + "_")
                || padded.contains ("_" + w + " ")
                || textLower == w
                || textLower.startsWith (w + " ")
                || textLower.endsWith (" " + w);
        };

        // Specific drums & percussion first
        if (has ("kick") || has ("bass drum") || has ("bassdrum") || hasWord ("bd"))
            { outId = IconId::Kick; return true; }
        if (has ("snare") || has ("rimshot") || has ("clap") || hasWord ("sd"))
            { outId = IconId::Snare; return true; }
        if (has ("hi-hat") || has ("hihat") || has ("hi hat") || has ("cymbal") || has ("crash") || has ("ride")
            || has ("overhead") || hasWord ("oh") || hasWord ("hh"))
            { outId = IconId::HiHat; return true; }
        if (has ("808") || has ("909") || has ("drum machine") || has ("drummachine") || has ("mpc")
            || has ("tr-8") || has ("beat") || has ("groovebox"))
            { outId = IconId::DrumMachine; return true; }
        if (has ("perc") || has ("conga") || has ("bongo") || has ("shaker") || has ("tambourine")
            || has ("cajon") || has ("timbale") || has ("cowbell") || has ("marimba") || has ("glock"))
            { outId = IconId::Percussion; return true; }
        if (has ("drum") || has ("kit") || has ("tom") || has ("sd3") || has ("ezdrummer")
            || has ("addictive drums") || has ("superior drummer") || has ("bfd") || has ("battery")
            || has ("slate drums") || has ("ssd5"))
            { outId = IconId::Drums; return true; }

        // Bass
        if (has ("upright") || has ("double bass") || has ("contrabass") || has ("acoustic bass"))
            { outId = IconId::UprightBass; return true; }
        if (has ("synth bass") || has ("sub bass") || has ("subbass") || has ("moog bass")
            || has ("reese") || hasWord ("sub"))
            { outId = IconId::SynthBass; return true; }
        if (has ("bass") || has ("trilian") || has ("modo bass") || has ("p-bass") || has ("j-bass"))
            { outId = IconId::ElectricBass; return true; }

        // Guitars & Plucked
        if (has ("ukulele") || has ("uke") || has ("banjo") || has ("mandolin") || has ("harp") || has ("lute"))
            { outId = IconId::Ukulele; return true; }
        if (has ("amp") || has ("cab") || has ("neural dsp") || has ("archetype") || has ("guitar rig")
            || has ("amplitube") || has ("helix") || has ("kemper") || has ("tonex"))
            { outId = IconId::GuitarAmp; return true; }
        if (has ("acoustic") || has ("nylon") || has ("steel string") || has ("ac gtr") || has ("agtr"))
            { outId = IconId::AcousticGuitar; return true; }
        if (has ("guitar") || has ("gtr") || has ("egtr") || has ("strat") || has ("tele")
            || has ("les paul") || has ("riff") || has ("power chord"))
            { outId = IconId::ElectricGuitar; return true; }

        // Keyboards & Synths
        if (has ("organ") || has ("hammond") || has ("b3") || has ("b-3") || has ("leslie") || has ("vox continental"))
            { outId = IconId::Organ; return true; }
        if (has ("rhodes") || has ("wurlitzer") || has ("wurli") || has ("electric piano") || has ("e-piano")
            || has ("epiano") || has ("electra") || has ("clav") || hasWord ("ep"))
            { outId = IconId::ElectricPiano; return true; }
        if (has ("piano") || has ("grand") || has ("keyscape") || has ("pianoteq") || has ("upright piano")
            || has ("felt") || has ("steinway") || has ("ivory"))
            { outId = IconId::GrandPiano; return true; }
        if (has ("pad") || has ("shimmer") || has ("atmos") || has ("ambient") || has ("drone") || has ("texture"))
            { outId = IconId::Pad; return true; }
        if (has ("synth") || has ("lead") || has ("arp") || has ("pluck") || has ("serum") || has ("omnisphere")
            || has ("prophet") || has ("juno") || has ("jupiter") || has ("moog") || has ("diva")
            || has ("analog lab") || has ("anthem") || has ("massive") || has ("pigments") || has ("sylenth"))
            { outId = IconId::Synth; return true; }
        if (has ("keys") || has ("keyboard") || has ("midi"))
            { outId = IconId::MidiKeys; return true; }

        // Vocals & Speech
        if (has ("choir") || has ("bgv") || has ("backing") || has ("harmony") || has ("harmonies")
            || has ("gang") || has ("ensemble vox") || has ("bv"))
            { outId = IconId::Choir; return true; }
        if (has ("podcast") || has ("speech") || has ("narrat") || has ("voiceover") || has ("spoken")
            || has ("talk") || has ("dialogue") || has ("interview"))
            { outId = IconId::Podcast; return true; }
        if (has ("stage") || has ("live vox") || has ("sm58") || has ("handheld") || has ("rap"))
            { outId = IconId::StageMic; return true; }
        if (has ("vocal") || has ("vox") || has ("voice") || has ("singer") || has ("mic")
            || has ("melodyne") || has ("auto-tune") || has ("autotune"))
            { outId = IconId::VocalMic; return true; }

        // Strings, Brass & Winds
        if (has ("cello"))
            { outId = IconId::Cello; return true; }
        if (has ("string") || has ("violin") || has ("viola") || has ("orchestra") || has ("orch")
            || has ("spitfire") || has ("chamber") || has ("pizz"))
            { outId = IconId::Strings; return true; }
        if (has ("sax"))
            { outId = IconId::Saxophone; return true; }
        if (has ("brass") || has ("trumpet") || has ("trombone") || has ("horn") || has ("tuba") || has ("flugel"))
            { outId = IconId::Brass; return true; }
        if (has ("flute") || has ("clarinet") || has ("oboe") || has ("bassoon") || has ("woodwind") || has ("piccolo"))
            { outId = IconId::Woodwind; return true; }

        // FX & Utility
        if (has ("reverb") || has ("verb") || has ("hall") || has ("plate") || has ("chamber") || has ("valhalla") || has ("pro-r"))
            { outId = IconId::Reverb; return true; }
        if (has ("delay") || has ("echo") || has ("slap") || has ("echoboy"))
            { outId = IconId::Delay; return true; }
        if (has ("click") || has ("metronome") || has ("guide") || has ("cue"))
            { outId = IconId::Click; return true; }
        if (has ("sfx") || has ("riser") || has ("impact") || has ("sweep") || has ("foley")
            || has ("noise") || has ("whoosh") || has ("boom") || hasWord ("fx"))
            { outId = IconId::Fx; return true; }
        if (has ("master") || has ("mixbus") || has ("mix bus") || has ("stereo out") || has ("2-bus"))
            { outId = IconId::Master; return true; }
        if (has ("stack") || has ("folder") || has ("group") || has ("submix"))
            { outId = IconId::Stack; return true; }
        if (has ("bus") || has ("aux") || has ("send") || has ("return"))
            { outId = IconId::Bus; return true; }

        return false;
    }

    /** Automatically infers the best icon for a track from its name, plugins, bus role, and kind. */
    inline IconId inferIconForTrack (const te::AudioTrack& track)
    {
        IconId matched = IconId::MidiKeys;

        // 1. Track name always gets top priority (e.g. "Drums", "Lead Vocal", "Electric Guitar")
        const auto nameLower = track.getName().toLowerCase();
        if (matchKeywordToIcon (nameLower, matched))
            return matched;

        // 2. Aux Bus fallback (e.g. "Bus 1" without reverb/delay in its name)
        if (TrackSendsState::isAuxBusTrack (track))
            return IconId::Bus;

        // 3. Loaded instrument or audio FX plugins (e.g. Keyscape, Superior Drummer, Neural DSP)
        for (auto* p : track.pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                if (matchKeywordToIcon (ext->getName().toLowerCase(), matched))
                    return matched;
            }
        }

        // 4. Fallback based on track kind (Audio vs Software Instrument)
        const bool isAudio = (track.state.getProperty ("trackKind", "").toString() == "audio");
        if (isAudio)
        {
            const int ch = static_cast<int> (track.state.getProperty ("audioChannels", 1));
            return ch >= 2 ? IconId::StereoWave : IconId::Waveform;
        }
        return IconId::MidiKeys;
    }

    inline juce::String getStoredIconKey (const te::AudioTrack& track)
    {
        return track.state.getProperty ("trackIcon", "").toString();
    }

    inline bool isAutoIcon (const te::AudioTrack& track)
    {
        const auto key = getStoredIconKey (track);
        IconId tmp = IconId::MidiKeys;
        return ! findByKey (key, tmp);
    }

    inline void setTrackIconKey (te::AudioTrack& track, const juce::String& key)
    {
        if (key.isEmpty() || key.equalsIgnoreCase ("auto"))
            track.state.removeProperty ("trackIcon", nullptr);
        else
            track.state.setProperty ("trackIcon", key, nullptr);
    }

    inline void setTrackIcon (te::AudioTrack& track, IconId id)
    {
        setTrackIconKey (track, infoFor (id).key);
    }

    inline void setTrackIconAuto (te::AudioTrack& track)
    {
        setTrackIconKey (track, "");
    }

    /** Returns the active icon for a track (manual override if set, otherwise auto-inferred). */
    inline IconId resolveIconForTrack (const te::AudioTrack& track)
    {
        IconId manual = IconId::MidiKeys;
        if (findByKey (getStoredIconKey (track), manual))
            return manual;
        return inferIconForTrack (track);
    }

    //==========================================================================
    // Crisp Handcrafted Logic-Inspired Vector Icon Renderer
    //==========================================================================
    inline void drawIconGlyph (juce::Graphics& g, IconId id, juce::Rectangle<float> r, juce::Colour primary)
    {
        const float w = r.getWidth();
        const float h = r.getHeight();
        const float cx = r.getCentreX();
        const float cy = r.getCentreY();
        const float s = juce::jmin (w, h);
        const float stroke = juce::jmax (1.1f, s * 0.08f);

        const juce::Colour hi = primary.brighter (0.45f);
        const juce::Colour dk = TabLogicTheme::kForestBg.darker (0.25f);
        const juce::Colour cream = TabLogicTheme::kCreamText;

        auto px = [&] (float nx) { return cx + (nx - 0.5f) * s; };
        auto py = [&] (float ny) { return cy + (ny - 0.5f) * s; };

        switch (id)
        {
            case IconId::Drums:
            {
                // Cymbals on left/right stands
                g.setColour (juce::Colour (0xffecc660));
                g.fillEllipse (px (0.06f), py (0.14f), s * 0.30f, s * 0.11f);
                g.fillEllipse (px (0.64f), py (0.14f), s * 0.30f, s * 0.11f);
                g.setColour (cream.withAlpha (0.55f));
                g.drawLine (px (0.21f), py (0.25f), px (0.21f), py (0.86f), stroke * 0.8f);
                g.drawLine (px (0.79f), py (0.25f), px (0.79f), py (0.86f), stroke * 0.8f);
                // Toms
                g.setColour (primary.darker (0.15f));
                g.fillRoundedRectangle (px (0.26f), py (0.30f), s * 0.21f, s * 0.18f, s * 0.04f);
                g.fillRoundedRectangle (px (0.53f), py (0.30f), s * 0.21f, s * 0.18f, s * 0.04f);
                // Center Kick Drum
                g.setColour (primary);
                g.fillEllipse (px (0.24f), py (0.42f), s * 0.52f, s * 0.50f);
                g.setColour (cream.withAlpha (0.90f));
                g.fillEllipse (px (0.31f), py (0.49f), s * 0.38f, s * 0.36f);
                g.setColour (dk);
                g.fillEllipse (px (0.52f), py (0.68f), s * 0.10f, s * 0.10f);
                break;
            }
            case IconId::Kick:
            {
                // Legs
                g.setColour (cream.withAlpha (0.65f));
                g.drawLine (px (0.22f), py (0.72f), px (0.10f), py (0.90f), stroke);
                g.drawLine (px (0.78f), py (0.72f), px (0.90f), py (0.90f), stroke);
                // Shell + rim
                g.setColour (primary);
                g.fillEllipse (px (0.14f), py (0.14f), s * 0.72f, s * 0.72f);
                g.setColour (cream.withAlpha (0.92f));
                g.fillEllipse (px (0.23f), py (0.23f), s * 0.54f, s * 0.54f);
                // Port hole
                g.setColour (dk);
                g.fillEllipse (px (0.52f), py (0.52f), s * 0.15f, s * 0.15f);
                // Lugs
                g.setColour (hi);
                g.drawEllipse (px (0.14f), py (0.14f), s * 0.72f, s * 0.72f, stroke * 0.9f);
                break;
            }
            case IconId::Snare:
            {
                // Crossed drumsticks
                g.setColour (juce::Colour (0xffe8c98a));
                g.drawLine (px (0.14f), py (0.16f), px (0.62f), py (0.42f), stroke * 1.0f);
                g.drawLine (px (0.86f), py (0.16f), px (0.38f), py (0.42f), stroke * 1.0f);
                // Snare shell
                g.setColour (primary);
                g.fillRoundedRectangle (px (0.14f), py (0.42f), s * 0.72f, s * 0.36f, s * 0.08f);
                // Top head
                g.setColour (cream.withAlpha (0.92f));
                g.fillEllipse (px (0.14f), py (0.34f), s * 0.72f, s * 0.20f);
                g.setColour (hi);
                g.drawEllipse (px (0.14f), py (0.34f), s * 0.72f, s * 0.20f, stroke * 0.8f);
                // Tension rods
                g.setColour (cream.withAlpha (0.75f));
                for (int k = 0; k < 4; ++k)
                {
                    const float lx = px (0.24f + static_cast<float> (k) * 0.173f);
                    g.drawLine (lx, py (0.50f), lx, py (0.76f), stroke * 0.65f);
                }
                break;
            }
            case IconId::HiHat:
            {
                // Stand rod & tripod
                g.setColour (cream.withAlpha (0.70f));
                g.drawLine (px (0.50f), py (0.12f), px (0.50f), py (0.88f), stroke);
                g.drawLine (px (0.50f), py (0.72f), px (0.26f), py (0.90f), stroke * 0.9f);
                g.drawLine (px (0.50f), py (0.72f), px (0.74f), py (0.90f), stroke * 0.9f);
                // Top & bottom cymbals
                g.setColour (primary);
                g.fillEllipse (px (0.12f), py (0.25f), s * 0.76f, s * 0.16f);
                g.setColour (primary.darker (0.22f));
                g.fillEllipse (px (0.14f), py (0.39f), s * 0.72f, s * 0.14f);
                g.setColour (hi);
                g.fillEllipse (px (0.38f), py (0.23f), s * 0.24f, s * 0.08f);
                break;
            }
            case IconId::Percussion:
            {
                // Conga body
                juce::Path p;
                p.startNewSubPath (px (0.24f), py (0.24f));
                p.lineTo (px (0.76f), py (0.24f));
                p.quadraticTo (px (0.82f), py (0.54f), px (0.66f), py (0.88f));
                p.lineTo (px (0.34f), py (0.88f));
                p.quadraticTo (px (0.18f), py (0.54f), px (0.24f), py (0.24f));
                p.closeSubPath();
                g.setColour (primary);
                g.fillPath (p);
                // Head
                g.setColour (cream.withAlpha (0.92f));
                g.fillEllipse (px (0.24f), py (0.16f), s * 0.52f, s * 0.18f);
                // Bands
                g.setColour (dk.withAlpha (0.55f));
                g.drawLine (px (0.23f), py (0.48f), px (0.77f), py (0.48f), stroke * 0.9f);
                g.drawLine (px (0.29f), py (0.68f), px (0.71f), py (0.68f), stroke * 0.9f);
                break;
            }
            case IconId::DrumMachine:
            {
                // 4x4 Pad Grid (MPC / 808 style)
                g.setColour (primary.darker (0.45f));
                g.fillRoundedRectangle (px (0.10f), py (0.12f), s * 0.80f, s * 0.76f, s * 0.08f);
                g.setColour (primary.withAlpha (0.85f));
                g.drawRoundedRectangle (px (0.10f), py (0.12f), s * 0.80f, s * 0.76f, s * 0.08f, stroke * 0.7f);
                const float padSz = s * 0.17f;
                const float gap = s * 0.05f;
                for (int row = 0; row < 3; ++row)
                {
                    for (int col = 0; col < 3; ++col)
                    {
                        const bool lit = ((row == 0 && col == 0) || (row == 1 && col == 2) || (row == 2 && col == 1));
                        g.setColour (lit ? hi : primary.withAlpha (0.65f));
                        g.fillRoundedRectangle (px (0.18f) + static_cast<float> (col) * (padSz + gap),
                                                py (0.20f) + static_cast<float> (row) * (padSz + gap),
                                                padSz, padSz, s * 0.03f);
                    }
                }
                break;
            }
            case IconId::ElectricBass:
            case IconId::ElectricGuitar:
            {
                const bool isBass = (id == IconId::ElectricBass);
                // Diagonal neck + headstock
                g.setColour (juce::Colour (0xffd8b482));
                g.drawLine (px (0.44f), py (0.56f), px (0.82f), py (0.16f), stroke * (isBass ? 2.1f : 1.8f));
                g.setColour (primary.brighter (0.15f));
                g.fillRoundedRectangle (px (0.76f), py (0.09f), s * 0.16f, s * 0.12f, s * 0.03f);
                // Guitar / Bass solid body (lower-left)
                g.setColour (primary);
                g.fillEllipse (px (0.12f), py (0.48f), s * 0.44f, s * 0.40f);
                g.fillEllipse (px (0.28f), py (0.36f), s * 0.30f, s * 0.30f);
                // Pickguard & pickups
                g.setColour (cream.withAlpha (0.88f));
                g.fillEllipse (px (0.26f), py (0.54f), s * 0.18f, s * 0.18f);
                g.setColour (dk);
                g.drawLine (px (0.26f), py (0.74f), px (0.38f), py (0.62f), stroke * 0.9f);
                if (isBass)
                {
                    // Bold "B" accent dot on headstock
                    g.setColour (cream);
                    g.fillEllipse (px (0.81f), py (0.12f), s * 0.05f, s * 0.05f);
                }
                break;
            }
            case IconId::UprightBass:
            case IconId::Cello:
            case IconId::Strings:
            {
                const float scale = (id == IconId::Strings) ? 0.88f : 1.0f;
                // Neck & scroll
                g.setColour (dk.brighter (0.35f));
                g.drawLine (px (0.50f), py (0.10f), px (0.50f), py (0.72f), stroke * 1.4f);
                g.fillEllipse (px (0.44f), py (0.08f), s * 0.12f, s * 0.10f);
                // Figure-8 body
                g.setColour (primary);
                g.fillEllipse (px (0.50f - 0.20f * scale), py (0.36f), s * 0.40f * scale, s * 0.26f * scale);
                g.fillEllipse (px (0.50f - 0.26f * scale), py (0.54f), s * 0.52f * scale, s * 0.34f * scale);
                // F-holes & bridge
                g.setColour (dk);
                g.fillRect (px (0.42f), py (0.62f), s * 0.16f, stroke * 0.9f);
                g.drawLine (px (0.37f), py (0.56f), px (0.35f), py (0.68f), stroke * 0.7f);
                g.drawLine (px (0.63f), py (0.56f), px (0.65f), py (0.68f), stroke * 0.7f);
                // Endpin for Upright / Cello
                if (id != IconId::Strings)
                {
                    g.setColour (cream.withAlpha (0.8f));
                    g.drawLine (px (0.50f), py (0.86f), px (0.50f), py (0.95f), stroke * 0.8f);
                }
                else
                {
                    // Diagonal bow for Violin/Strings
                    g.setColour (cream.withAlpha (0.85f));
                    g.drawLine (px (0.16f), py (0.78f), px (0.86f), py (0.28f), stroke * 0.8f);
                }
                break;
            }
            case IconId::SynthBass:
            {
                // Sawtooth wave + bold sub bar
                juce::Path saw;
                saw.startNewSubPath (px (0.10f), py (0.64f));
                saw.lineTo (px (0.36f), py (0.24f));
                saw.lineTo (px (0.36f), py (0.64f));
                saw.lineTo (px (0.64f), py (0.24f));
                saw.lineTo (px (0.64f), py (0.64f));
                saw.lineTo (px (0.90f), py (0.24f));
                g.setColour (primary);
                g.strokePath (saw, juce::PathStrokeType (stroke * 1.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
                // Sub-bass speaker bar
                g.setColour (hi);
                g.fillRoundedRectangle (px (0.14f), py (0.74f), s * 0.72f, s * 0.14f, s * 0.05f);
                break;
            }
            case IconId::AcousticGuitar:
            case IconId::Ukulele:
            {
                const bool uke = (id == IconId::Ukulele);
                // Diagonal neck
                g.setColour (primary.darker (0.28f));
                g.drawLine (px (0.48f), py (0.52f), px (0.84f), py (0.16f), stroke * (uke ? 1.5f : 1.9f));
                g.fillRoundedRectangle (px (0.78f), py (0.09f), s * 0.14f, s * 0.11f, s * 0.03f);
                // Round acoustic figure-8 body
                g.setColour (primary);
                const float r1 = uke ? 0.36f : 0.44f;
                const float r2 = uke ? 0.26f : 0.32f;
                g.fillEllipse (px (0.12f), py (0.48f), s * r1, s * r1);
                g.fillEllipse (px (0.30f), py (0.34f), s * r2, s * r2);
                // Soundhole
                g.setColour (dk);
                g.fillEllipse (px (0.33f), py (0.50f), s * 0.15f, s * 0.15f);
                g.setColour (hi);
                g.drawEllipse (px (0.33f), py (0.50f), s * 0.15f, s * 0.15f, stroke * 0.55f);
                break;
            }
            case IconId::GuitarAmp:
            {
                // Combo amp cabinet
                g.setColour (primary.darker (0.35f));
                g.fillRoundedRectangle (px (0.12f), py (0.18f), s * 0.76f, s * 0.68f, s * 0.08f);
                g.setColour (primary);
                g.drawRoundedRectangle (px (0.12f), py (0.18f), s * 0.76f, s * 0.68f, s * 0.08f, stroke);
                // Control strip with knobs
                g.setColour (hi);
                g.fillRect (px (0.16f), py (0.24f), s * 0.68f, s * 0.14f);
                g.setColour (dk);
                for (int k = 0; k < 4; ++k)
                    g.fillEllipse (px (0.22f + static_cast<float> (k) * 0.16f), py (0.27f), s * 0.08f, s * 0.08f);
                // Grille cloth & speaker cone
                g.setColour (dk.brighter (0.12f));
                g.fillRoundedRectangle (px (0.18f), py (0.43f), s * 0.64f, s * 0.37f, s * 0.04f);
                g.setColour (primary.withAlpha (0.55f));
                g.drawEllipse (px (0.33f), py (0.46f), s * 0.34f, s * 0.31f, stroke * 0.9f);
                g.fillEllipse (px (0.45f), py (0.56f), s * 0.10f, s * 0.10f);
                break;
            }
            case IconId::GrandPiano:
            {
                // Grand piano silhouette (top-down curved wing)
                juce::Path body;
                body.startNewSubPath (px (0.14f), py (0.76f));
                body.lineTo (px (0.14f), py (0.26f));
                body.cubicTo (px (0.14f), py (0.10f), px (0.56f), py (0.10f), px (0.60f), py (0.32f));
                body.cubicTo (px (0.64f), py (0.48f), px (0.86f), py (0.46f), px (0.86f), py (0.62f));
                body.lineTo (px (0.86f), py (0.76f));
                body.closeSubPath();
                g.setColour (primary.darker (0.25f));
                g.fillPath (body);
                g.setColour (primary);
                g.strokePath (body, juce::PathStrokeType (stroke * 0.9f));
                // White & black keys along bottom
                g.setColour (cream);
                g.fillRoundedRectangle (px (0.14f), py (0.72f), s * 0.72f, s * 0.16f, s * 0.03f);
                g.setColour (dk);
                for (int k = 0; k < 5; ++k)
                    if (k != 2)
                        g.fillRect (px (0.22f + static_cast<float> (k) * 0.125f), py (0.72f), s * 0.07f, s * 0.09f);
                break;
            }
            case IconId::ElectricPiano:
            case IconId::MidiKeys:
            {
                // Crisp piano keyboard
                g.setColour (id == IconId::ElectricPiano ? primary.darker (0.30f) : primary.darker (0.45f));
                g.fillRoundedRectangle (px (0.10f), py (0.20f), s * 0.80f, s * 0.60f, s * 0.08f);
                g.setColour (cream.withAlpha (0.94f));
                g.fillRoundedRectangle (px (0.14f), py (0.36f), s * 0.72f, s * 0.40f, s * 0.04f);
                // Top panel strip for Electric Piano
                g.setColour (primary);
                g.fillRoundedRectangle (px (0.14f), py (0.24f), s * 0.72f, s * 0.10f, s * 0.03f);
                // Black keys
                g.setColour (dk);
                const float bks[4] = { 0.24f, 0.37f, 0.56f, 0.69f };
                for (float bx : bks)
                    g.fillRect (px (bx), py (0.36f), s * 0.085f, s * 0.24f);
                break;
            }
            case IconId::Organ:
            {
                // Drawbars + dual manual keyboard (Hammond B3)
                g.setColour (primary.darker (0.35f));
                g.fillRoundedRectangle (px (0.10f), py (0.14f), s * 0.80f, s * 0.72f, s * 0.07f);
                // Drawbars on top
                for (int k = 0; k < 5; ++k)
                {
                    g.setColour ((k % 2 == 0) ? cream : primary);
                    const float dh = s * (0.12f + static_cast<float> (k % 3) * 0.05f);
                    g.fillRect (px (0.18f + static_cast<float> (k) * 0.14f), py (0.18f), s * 0.08f, dh);
                }
                // Upper & lower manuals
                g.setColour (cream.withAlpha (0.92f));
                g.fillRect (px (0.16f), py (0.48f), s * 0.68f, s * 0.14f);
                g.fillRect (px (0.16f), py (0.66f), s * 0.68f, s * 0.14f);
                g.setColour (dk);
                for (int k = 0; k < 4; ++k)
                {
                    g.fillRect (px (0.24f + static_cast<float> (k) * 0.15f), py (0.48f), s * 0.06f, s * 0.08f);
                    g.fillRect (px (0.24f + static_cast<float> (k) * 0.15f), py (0.66f), s * 0.06f, s * 0.08f);
                }
                break;
            }
            case IconId::Synth:
            {
                // Synth chassis + knobs + waveform screen
                g.setColour (primary.darker (0.42f));
                g.fillRoundedRectangle (px (0.10f), py (0.16f), s * 0.80f, s * 0.68f, s * 0.08f);
                g.setColour (primary);
                g.drawRoundedRectangle (px (0.10f), py (0.16f), s * 0.80f, s * 0.68f, s * 0.08f, stroke * 0.8f);
                // Knobs
                g.setColour (hi);
                for (int k = 0; k < 3; ++k)
                    g.fillEllipse (px (0.18f + static_cast<float> (k) * 0.16f), py (0.24f), s * 0.11f, s * 0.11f);
                // Mini wave LCD
                g.setColour (dk);
                g.fillRoundedRectangle (px (0.66f), py (0.23f), s * 0.18f, s * 0.14f, s * 0.02f);
                // Keys
                g.setColour (cream.withAlpha (0.92f));
                g.fillRoundedRectangle (px (0.16f), py (0.48f), s * 0.68f, s * 0.30f, s * 0.03f);
                g.setColour (dk);
                g.fillRect (px (0.28f), py (0.48f), s * 0.08f, s * 0.18f);
                g.fillRect (px (0.46f), py (0.48f), s * 0.08f, s * 0.18f);
                g.fillRect (px (0.64f), py (0.48f), s * 0.08f, s * 0.18f);
                break;
            }
            case IconId::Pad:
            {
                // Layered atmospheric sine waves + sparkle
                for (int layer = 0; layer < 3; ++layer)
                {
                    juce::Path wave;
                    const float lf = static_cast<float> (layer);
                    const float yOff = py (0.34f + lf * 0.18f);
                    wave.startNewSubPath (px (0.10f), yOff);
                    wave.cubicTo (px (0.32f), yOff - s * 0.14f, px (0.68f), yOff + s * 0.14f, px (0.90f), yOff);
                    g.setColour (primary.withAlpha (0.45f + lf * 0.25f));
                    g.strokePath (wave, juce::PathStrokeType (stroke * 1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                g.setColour (hi);
                g.fillEllipse (px (0.72f), py (0.16f), s * 0.11f, s * 0.11f);
                break;
            }
            case IconId::VocalMic:
            {
                // Large-diaphragm studio condenser microphone
                g.setColour (primary);
                g.fillRoundedRectangle (px (0.32f), py (0.12f), s * 0.36f, s * 0.48f, s * 0.17f);
                g.setColour (dk.withAlpha (0.45f));
                g.drawLine (px (0.35f), py (0.28f), px (0.65f), py (0.28f), stroke * 0.7f);
                g.drawLine (px (0.35f), py (0.38f), px (0.65f), py (0.38f), stroke * 0.7f);
                // U-cradle & stand
                juce::Path cradle;
                cradle.addArc (px (0.22f), py (0.24f), s * 0.56f, s * 0.46f,
                               juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, true);
                g.setColour (cream.withAlpha (0.85f));
                g.strokePath (cradle, juce::PathStrokeType (stroke * 1.0f));
                g.drawLine (px (0.50f), py (0.70f), px (0.50f), py (0.88f), stroke * 1.0f);
                g.drawLine (px (0.32f), py (0.88f), px (0.68f), py (0.88f), stroke * 1.1f);
                break;
            }
            case IconId::StageMic:
            {
                // Tilted dynamic handheld SM58-style mic
                g.setColour (cream.withAlpha (0.80f));
                g.drawLine (px (0.22f), py (0.82f), px (0.56f), py (0.44f), stroke * 2.4f);
                g.setColour (primary);
                g.fillEllipse (px (0.46f), py (0.14f), s * 0.38f, s * 0.38f);
                g.setColour (hi);
                g.drawLine (px (0.50f), py (0.30f), px (0.80f), py (0.38f), stroke * 0.8f);
                break;
            }
            case IconId::Choir:
            {
                // Three vocal silhouettes / heads
                auto drawPerson = [&] (float cxN, float cyN, float sc, juce::Colour col)
                {
                    g.setColour (col);
                    g.fillEllipse (px (cxN - 0.11f * sc), py (cyN - 0.18f * sc), s * 0.22f * sc, s * 0.22f * sc);
                    g.fillRoundedRectangle (px (cxN - 0.16f * sc), py (cyN + 0.08f * sc), s * 0.32f * sc, s * 0.26f * sc, s * 0.10f * sc);
                };
                drawPerson (0.26f, 0.56f, 0.82f, primary.darker (0.22f));
                drawPerson (0.74f, 0.56f, 0.82f, primary.darker (0.22f));
                drawPerson (0.50f, 0.46f, 1.00f, primary);
                break;
            }
            case IconId::Podcast:
            {
                // Speech bubble with sound bars
                g.setColour (primary);
                g.fillRoundedRectangle (px (0.12f), py (0.16f), s * 0.76f, s * 0.54f, s * 0.14f);
                juce::Path tail;
                tail.addTriangle (px (0.28f), py (0.68f), px (0.44f), py (0.68f), px (0.22f), py (0.88f));
                g.fillPath (tail);
                g.setColour (dk);
                const float hs[4] = { 0.16f, 0.28f, 0.22f, 0.14f };
                for (int k = 0; k < 4; ++k)
                    g.fillRoundedRectangle (px (0.26f + static_cast<float> (k) * 0.14f), py (0.43f - hs[k] * 0.5f), s * 0.07f, s * hs[k], s * 0.02f);
                break;
            }
            case IconId::Brass:
            {
                // Trumpet silhouette
                g.setColour (primary);
                g.drawLine (px (0.12f), py (0.50f), px (0.66f), py (0.50f), stroke * 1.6f);
                juce::Path bell;
                bell.startNewSubPath (px (0.58f), py (0.46f));
                bell.lineTo (px (0.88f), py (0.26f));
                bell.lineTo (px (0.88f), py (0.74f));
                bell.lineTo (px (0.58f), py (0.54f));
                bell.closeSubPath();
                g.fillPath (bell);
                // Valves
                g.setColour (hi);
                for (int k = 0; k < 3; ++k)
                    g.fillRect (px (0.30f + static_cast<float> (k) * 0.09f), py (0.34f), s * 0.055f, s * 0.24f);
                break;
            }
            case IconId::Saxophone:
            {
                // J-curved saxophone
                juce::Path sax;
                sax.startNewSubPath (px (0.28f), py (0.18f));
                sax.lineTo (px (0.42f), py (0.24f));
                sax.lineTo (px (0.42f), py (0.74f));
                sax.quadraticTo (px (0.42f), py (0.88f), px (0.58f), py (0.84f));
                sax.quadraticTo (px (0.72f), py (0.80f), px (0.72f), py (0.56f));
                g.setColour (primary);
                g.strokePath (sax, juce::PathStrokeType (stroke * 1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                // Bell flare
                g.setColour (hi);
                g.fillEllipse (px (0.58f), py (0.46f), s * 0.26f, s * 0.14f);
                break;
            }
            case IconId::Woodwind:
            {
                // Diagonal flute with tone keys
                g.setColour (primary);
                g.drawLine (px (0.14f), py (0.82f), px (0.86f), py (0.18f), stroke * 2.0f);
                g.setColour (cream);
                for (int k = 0; k < 4; ++k)
                {
                    const float t = 0.28f + static_cast<float> (k) * 0.15f;
                    g.fillEllipse (px (t) - s * 0.04f, py (0.96f - t) - s * 0.04f, s * 0.08f, s * 0.08f);
                }
                break;
            }
            case IconId::Waveform:
            {
                g.setColour (primary);
                static const float hs[7] = { 0.22f, 0.46f, 0.72f, 0.48f, 0.80f, 0.40f, 0.20f };
                for (int k = 0; k < 7; ++k)
                {
                    const float bh = s * hs[k];
                    g.fillRoundedRectangle (px (0.11f + static_cast<float> (k) * 0.118f), cy - bh * 0.5f, s * 0.075f, bh, s * 0.03f);
                }
                break;
            }
            case IconId::StereoWave:
            {
                static const float hs[6] = { 0.18f, 0.34f, 0.24f, 0.36f, 0.26f, 0.16f };
                for (int k = 0; k < 6; ++k)
                {
                    const float bh = s * hs[k];
                    const float kx = px (0.14f + static_cast<float> (k) * 0.13f);
                    g.setColour (primary);
                    g.fillRoundedRectangle (kx, py (0.31f) - bh * 0.5f, s * 0.08f, bh, s * 0.02f);
                    g.setColour (hi);
                    g.fillRoundedRectangle (kx, py (0.69f) - bh * 0.5f, s * 0.08f, bh, s * 0.02f);
                }
                break;
            }
            case IconId::Fx:
            {
                // 4-point sparkle star + smaller accent star
                auto drawStar = [&] (float sx, float sy, float rad, juce::Colour col)
                {
                    juce::Path star;
                    star.startNewSubPath (sx, sy - rad);
                    star.quadraticTo (sx, sy, sx + rad, sy);
                    star.quadraticTo (sx, sy, sx, sy + rad);
                    star.quadraticTo (sx, sy, sx - rad, sy);
                    star.quadraticTo (sx, sy, sx, sy - rad);
                    star.closeSubPath();
                    g.setColour (col);
                    g.fillPath (star);
                };
                drawStar (px (0.44f), py (0.50f), s * 0.34f, primary);
                drawStar (px (0.76f), py (0.26f), s * 0.16f, hi);
                break;
            }
            case IconId::Reverb:
            {
                // Expanding concentric acoustic reflections
                for (int k = 0; k < 3; ++k)
                {
                    const float kf = static_cast<float> (k);
                    const float rad = s * (0.18f + kf * 0.14f);
                    g.setColour (primary.withAlpha (0.95f - kf * 0.25f));
                    g.drawEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, stroke * 1.1f);
                }
                g.setColour (hi);
                g.fillEllipse (cx - s * 0.07f, cy - s * 0.07f, s * 0.14f, s * 0.14f);
                break;
            }
            case IconId::Delay:
            {
                // Tap-decay echoing bars
                for (int k = 0; k < 4; ++k)
                {
                    const float kf = static_cast<float> (k);
                    const float bh = s * (0.72f - kf * 0.15f);
                    g.setColour (primary.withAlpha (1.0f - kf * 0.22f));
                    g.fillRoundedRectangle (px (0.16f + kf * 0.19f), py (0.86f) - bh, s * 0.12f, bh, s * 0.04f);
                }
                break;
            }
            case IconId::Click:
            {
                // Metronome pyramid + pendulum arm
                juce::Path tri;
                tri.startNewSubPath (px (0.50f), py (0.14f));
                tri.lineTo (px (0.80f), py (0.86f));
                tri.lineTo (px (0.20f), py (0.86f));
                tri.closeSubPath();
                g.setColour (primary.darker (0.28f));
                g.fillPath (tri);
                g.setColour (primary);
                g.strokePath (tri, juce::PathStrokeType (stroke));
                // Pendulum
                g.setColour (TabLogicTheme::kAmberTape);
                g.drawLine (px (0.50f), py (0.76f), px (0.74f), py (0.26f), stroke * 1.2f);
                g.fillEllipse (px (0.64f), py (0.34f), s * 0.12f, s * 0.12f);
                break;
            }
            case IconId::Bus:
            {
                // Routing arrows converging into a bus rail
                g.setColour (primary);
                g.drawLine (px (0.14f), py (0.28f), px (0.48f), py (0.50f), stroke * 1.2f);
                g.drawLine (px (0.14f), py (0.72f), px (0.48f), py (0.50f), stroke * 1.2f);
                g.drawLine (px (0.48f), py (0.50f), px (0.84f), py (0.50f), stroke * 1.4f);
                juce::Path arrow;
                arrow.addTriangle (px (0.88f), py (0.50f), px (0.68f), py (0.34f), px (0.68f), py (0.66f));
                g.setColour (hi);
                g.fillPath (arrow);
                break;
            }
            case IconId::Stack:
            {
                // Stacked folder / summing layers
                g.setColour (primary.darker (0.30f));
                g.fillRoundedRectangle (px (0.14f), py (0.18f), s * 0.72f, s * 0.22f, s * 0.05f);
                g.setColour (primary.darker (0.12f));
                g.fillRoundedRectangle (px (0.14f), py (0.41f), s * 0.72f, s * 0.22f, s * 0.05f);
                g.setColour (primary);
                g.fillRoundedRectangle (px (0.14f), py (0.64f), s * 0.72f, s * 0.22f, s * 0.05f);
                break;
            }
            case IconId::Master:
            {
                // Vinyl / Master disc
                g.setColour (primary.darker (0.35f));
                g.fillEllipse (px (0.12f), py (0.12f), s * 0.76f, s * 0.76f);
                g.setColour (primary);
                g.drawEllipse (px (0.12f), py (0.12f), s * 0.76f, s * 0.76f, stroke);
                g.drawEllipse (px (0.24f), py (0.24f), s * 0.52f, s * 0.52f, stroke * 0.65f);
                g.setColour (hi);
                g.fillEllipse (px (0.37f), py (0.37f), s * 0.26f, s * 0.26f);
                g.setColour (dk);
                g.fillEllipse (px (0.46f), py (0.46f), s * 0.08f, s * 0.08f);
                break;
            }
            case IconId::Count:
                break;
        }
    }

    /** Draws the track icon inside a crisp Logic-style dark rounded badge. */
    inline void drawTrackIconBadge (juce::Graphics& g,
                                    IconId id,
                                    juce::Rectangle<float> bounds,
                                    juce::Colour trackAccent,
                                    bool isHovered = false)
    {
        const auto& info = infoFor (id);
        const juce::Colour tint (info.tintArgb);

        juce::ColourGradient bg (TabLogicTheme::kForestBg.brighter (isHovered ? 0.14f : 0.04f),
                                 bounds.getX(), bounds.getY(),
                                 TabLogicTheme::kForestBg.darker (0.15f),
                                 bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (bounds, 4.0f);

        g.setColour (isHovered ? TabLogicTheme::kAmberTape.withAlpha (0.90f)
                               : trackAccent.withAlpha (0.42f));
        g.drawRoundedRectangle (bounds.reduced (0.4f), 4.0f, isHovered ? 1.2f : 0.8f);

        drawIconGlyph (g, id, bounds.reduced (bounds.getWidth() * 0.11f), tint);
    }

    //==========================================================================
    // Logic Pro–style Right-Click Track Icon Picker Popover (CallOutBox)
    //==========================================================================
    class TrackIconPickerComponent : public juce::Component
    {
    public:
        TrackIconPickerComponent (te::AudioTrack& targetTrack,
                                  std::function<void ()> onChangedCb)
            : track (targetTrack),
              onChanged (std::move (onChangedCb))
        {
            autoIcon = inferIconForTrack (track);
            activeIcon = resolveIconForTrack (track);
            currentlyAuto = isAutoIcon (track);

            autoBtn.setButtonText ("Auto (" + juce::String (infoFor (autoIcon).label) + ")");
            autoBtn.setClickingTogglesState (false);
            autoBtn.setColour (juce::TextButton::buttonColourId,
                               currentlyAuto ? TabLogicTheme::kAmberTape.darker (0.35f) : TabLogicTheme::kPanelDark);
            autoBtn.setColour (juce::TextButton::textColourOffId,
                               currentlyAuto ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            autoBtn.onClick = [this]
            {
                setTrackIconAuto (track);
                if (onChanged) onChanged();
                dismiss();
            };
            addAndMakeVisible (autoBtn);

            static const Category kCats[8] = {
                Category::All, Category::Drums, Category::Bass, Category::Guitars,
                Category::Keys, Category::Vocals, Category::Orchestral, Category::Utility
            };
            for (auto c : kCats)
            {
                auto* btn = new juce::TextButton (categoryName (c));
                btn->onClick = [this, c] { selectCategory (c); };
                catButtons.add (btn);
                addAndMakeVisible (btn);
            }

            gridContent = std::make_unique<GridContent> (*this);
            viewport.setViewedComponent (gridContent.get(), false);
            viewport.setScrollBarsShown (true, false);
            addAndMakeVisible (viewport);

            selectCategory (Category::All);
            setSize (418, 326);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kHeaderBg);
            g.fillRect (0.0f, 0.0f, b.getWidth(), 34.0f);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawHorizontalLine (34, 0.0f, b.getWidth());
            g.drawVerticalLine (82, 34.0f, b.getHeight());

            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (11.5f, true));
            g.drawText ("TRACK ICON", 10, 0, 110, 34, juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto top = getLocalBounds().removeFromTop (34).reduced (8, 5);
            autoBtn.setBounds (top.removeFromRight (172));

            auto body = getLocalBounds().withTrimmedTop (35);
            auto sidebar = body.removeFromLeft (82).reduced (5, 6);
            for (auto* b : catButtons)
            {
                b->setBounds (sidebar.removeFromTop (26));
                sidebar.removeFromTop (3);
            }

            viewport.setBounds (body.reduced (6, 6));
            layoutGrid();
        }

    private:
        struct GridContent : public juce::Component
        {
            TrackIconPickerComponent& owner;
            int hoveredIdx = -1;

            explicit GridContent (TrackIconPickerComponent& o) : owner (o) {}

            void paint (juce::Graphics& g) override
            {
                const int cols = 4;
                const int tileW = 74;
                const int tileH = 62;
                const int gap = 5;

                for (int i = 0; i < static_cast<int> (owner.filteredIcons.size()); ++i)
                {
                    const auto id = owner.filteredIcons[static_cast<size_t> (i)];
                    const auto& info = infoFor (id);
                    const int col = i % cols;
                    const int row = i / cols;
                    juce::Rectangle<float> tile (static_cast<float> (col * (tileW + gap)),
                                                 static_cast<float> (row * (tileH + gap)),
                                                 static_cast<float> (tileW),
                                                 static_cast<float> (tileH));

                    const bool isCur = (! owner.currentlyAuto && id == owner.activeIcon);
                    const bool isAutoCur = (owner.currentlyAuto && id == owner.activeIcon);
                    const bool isHov = (i == hoveredIdx);

                    g.setColour (isCur ? TabLogicTheme::kAmberTape.darker (0.62f)
                                       : (isHov ? TabLogicTheme::kHeaderBg.brighter (0.14f)
                                                : TabLogicTheme::kPanelDark));
                    g.fillRoundedRectangle (tile, 6.0f);

                    g.setColour (isCur ? TabLogicTheme::kAmberTape
                                       : (isAutoCur ? TabLogicTheme::kAmberTape.withAlpha (0.55f)
                                                    : (isHov ? TabLogicTheme::kCreamText.withAlpha (0.45f)
                                                             : TabLogicTheme::kWalnutEdge.withAlpha (0.65f))));
                    g.drawRoundedRectangle (tile.reduced (0.5f), 6.0f, isCur ? 1.5f : 0.9f);

                    juce::Rectangle<float> iconBox (tile.getCentreX() - 17.0f, tile.getY() + 6.0f, 34.0f, 34.0f);
                    drawTrackIconBadge (g, id, iconBox, juce::Colour (info.tintArgb), isHov || isCur);

                    g.setColour (isCur ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText.withAlpha (0.90f));
                    g.setFont (TabLogicTheme::uiFont (9.2f, isCur));
                    g.drawText (info.label,
                                juce::Rectangle<float> (tile.getX() + 2.0f, tile.getBottom() - 18.0f,
                                                        tile.getWidth() - 4.0f, 15.0f).toNearestInt(),
                                juce::Justification::centred, true);
                }
            }

            int hitTestIndex (juce::Point<int> pt) const
            {
                const int cols = 4;
                const int tileW = 74;
                const int tileH = 62;
                const int gap = 5;
                const int col = pt.x / (tileW + gap);
                const int row = pt.y / (tileH + gap);
                if (col < 0 || col >= cols || row < 0) return -1;
                if (pt.x - col * (tileW + gap) > tileW) return -1;
                if (pt.y - row * (tileH + gap) > tileH) return -1;
                const int idx = row * cols + col;
                return (idx >= 0 && idx < static_cast<int> (owner.filteredIcons.size())) ? idx : -1;
            }

            void mouseMove (const juce::MouseEvent& e) override
            {
                const int idx = hitTestIndex (e.getPosition());
                if (idx != hoveredIdx)
                {
                    hoveredIdx = idx;
                    repaint();
                }
            }

            void mouseExit (const juce::MouseEvent&) override
            {
                if (hoveredIdx != -1)
                {
                    hoveredIdx = -1;
                    repaint();
                }
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                const int idx = hitTestIndex (e.getPosition());
                if (idx >= 0 && idx < static_cast<int> (owner.filteredIcons.size()))
                {
                    setTrackIcon (owner.track, owner.filteredIcons[static_cast<size_t> (idx)]);
                    if (owner.onChanged) owner.onChanged();
                    owner.dismiss();
                }
            }
        };

        void selectCategory (Category c)
        {
            selectedCat = c;
            filteredIcons.clear();
            for (const auto& info : allIcons())
                if (c == Category::All || info.category == c)
                    filteredIcons.push_back (info.id);

            const int catIdx = static_cast<int> (c);
            for (int i = 0; i < catButtons.size(); ++i)
            {
                const bool active = (i == catIdx);
                catButtons[i]->setColour (juce::TextButton::buttonColourId,
                                          active ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
                catButtons[i]->setColour (juce::TextButton::textColourOffId,
                                          active ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
            }
            layoutGrid();
            if (gridContent != nullptr)
                gridContent->repaint();
        }

        void layoutGrid()
        {
            if (gridContent == nullptr) return;
            const int cols = 4;
            const int tileW = 74;
            const int tileH = 62;
            const int gap = 5;
            const int rows = juce::jmax (1, (static_cast<int> (filteredIcons.size()) + cols - 1) / cols);
            const int w = cols * tileW + (cols - 1) * gap;
            const int h = rows * tileH + (rows - 1) * gap;
            gridContent->setSize (w, h);
        }

        void dismiss()
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }

        te::AudioTrack& track;
        std::function<void ()> onChanged;
        IconId autoIcon = IconId::MidiKeys;
        IconId activeIcon = IconId::MidiKeys;
        bool currentlyAuto = true;
        Category selectedCat = Category::All;
        std::vector<IconId> filteredIcons;

        juce::TextButton autoBtn;
        juce::OwnedArray<juce::TextButton> catButtons;
        juce::Viewport viewport;
        std::unique_ptr<GridContent> gridContent;
    };

    /** Opens the Logic Pro–style Track Icon Picker anchored to a screen-space rectangle. */
    inline void showIconPicker (te::AudioTrack& track,
                                juce::Rectangle<int> screenAnchor,
                                std::function<void ()> onChanged)
    {
        auto content = std::make_unique<TrackIconPickerComponent> (track, std::move (onChanged));
        juce::CallOutBox::launchAsynchronously (std::move (content), screenAnchor, nullptr);
    }
}
