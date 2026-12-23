#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <array>

namespace te = tracktion;

/**
 * Canonical 7-band Revamp EQ state matching the lukedaw/1 JSON contract:
 *   highPass, lowShelf, lowBell, midBell, highBell, highShelf, lowPass
 * Persisted directly in each te::AudioTrack's ValueTree so it survives
 * mac_project.tracktionedit saves and exports live into project.json.
 */
struct RevampEqState
{
    struct Band
    {
        bool enabled = false;
        double frequencyHz = 1000.0;
        double gainDb = 0.0;
        double q = 1.0;
        int order = 1;
        bool isFilter = false;
        bool hasQ = true;
    };

    bool enabled = false;
    std::array<Band, 7> bands;

    static RevampEqState makeDefault();
    static const char* bandJsonKey (int index);
    static const char* bandLabel (int index);

    static RevampEqState loadFromTrack (te::AudioTrack& track);
    static void saveToTrack (te::AudioTrack& track, const RevampEqState& eqState);

    juce::var toJson() const;
    static RevampEqState fromJson (const juce::var& v);
};

/**
 * 7-band Revamp EQ plugin window with per-track selector and live persistence
 * into the Edit's AudioTrack ValueTree (consumed by SessionSync).
 */
class EqPanel : public juce::Component
{
public:
    explicit EqPanel (te::Edit& editToUse, int initialTrackIndex = 0);
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct BandControls
    {
        juce::String label;
        bool isFilter = false;
        juce::ToggleButton enabled { "" };
        juce::Slider freq;
        juce::Slider gainOrQ;
    };

    te::AudioTrack* getSelectedTrack() const;
    void loadSelectedTrackEq();
    void persistCurrentEq();

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool isLoadingControls = false;

    juce::OwnedArray<BandControls> bands;
    juce::Label titleLabel;
    juce::ComboBox trackSelector;
    juce::ToggleButton masterEnableBtn { "EQ Active" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqPanel)
};
