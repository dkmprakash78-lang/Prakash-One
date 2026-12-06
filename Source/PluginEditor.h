#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PercussionEngine.h"
#include "AiMidiEngine.h"
#include "LyricsMelodyStudio.h"
#include "FormantGuideSynth.h"
#include "MidiStudioIO.h"
#include "MasterMonitor.h"
#include <array>

class PrakashOneAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       public juce::Timer,
                                       public juce::FileDragAndDropTarget
{
public:
    explicit PrakashOneAudioProcessorEditor (PrakashOneAudioProcessor&);
    ~PrakashOneAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct TrackRowUI
    {
        juce::ComboBox instrumentBox;
        juce::ComboBox channelBox;
        juce::ToggleButton aiToggle { "AI" };
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
    };

    void setupTopControls();
    void setupAiBarControls();
    void setupTrackPanelControls();
    void setupPercussionControls();
    void setupLyricsStudioControls();
    void handleGenerateMelodyClick();
    void applyZoomFactor (float newZoomPercent);
    void updateAiBarAnimationVisuals();
    void syncTrackUiFromProcessor();
    void syncSelectedPadUiFromEngine();
    int hitTestPercussionPad (int x, int y) const;

    void drawTopHeader (juce::Graphics& g, juce::Rectangle<int> area);
    void drawAiSearchBarArea (juce::Graphics& g, juce::Rectangle<int> area);
    void drawTrackPanelBackground (juce::Graphics& g, juce::Rectangle<int> area);
    void drawPianoRollArea (juce::Graphics& g, juce::Rectangle<int> area);
    void drawPercussionRackArea (juce::Graphics& g, juce::Rectangle<int> area);
    void drawLyricsStudioOverlay (juce::Graphics& g, juce::Rectangle<int> area);

    PrakashOneAudioProcessor& audioProcessor;

    // Zoom control (20% to 200%)
    float zoomPercent = 100.0f;
    juce::Slider zoomSlider;
    juce::Label zoomLabel;

    // Transport controls (Play / Pause / Stop + Lyrics Studio Tab toggle)
    juce::TextButton playButton { "Play" };
    juce::TextButton pauseButton { "Pause" };
    MasterMonitorController masterMonitorController;
    juce::TextButton stopButton { "Stop" };
    juce::TextButton lyricsTabButton { "Lyrics Studio" };
    bool showLyricsStudio = false;

    // Style mode, Speed, Rhythm, Swing
    juce::ComboBox styleComboBox;
    juce::Slider speedSlider;
    juce::Slider rhythmSlider;
    juce::Slider swingSlider;
    juce::Label speedLabel;
    juce::Label rhythmLabel;
    juce::Label swingLabel;

    // AI Prompt Search Bar + Provider + Run + Push
    juce::ComboBox aiProviderBox;
    juce::TextEditor aiApiKeyEditor;
    juce::TextEditor aiPromptEditor;
    juce::TextButton runAiButton { "Run" };
    juce::TextButton pushAiButton { "Push" };
    juce::Label aiStatusLabel;

    // Animated AI bar color state
    juce::Colour currentAiBarColour { juce::Colour (0xff1e293b) };
    juce::Colour currentAiBorderColour { juce::Colour (0xff475569) };

    // 9 Tracks UI
    std::array<TrackRowUI, PrakashOneAudioProcessor::numTracks> trackRows;

    // Piano roll & percussion rack interactive state
    juce::Rectangle<int> pianoRollBounds;
    juce::Rectangle<int> percussionRackBounds;
    juce::Rectangle<int> padGridBounds;
    int selectedPadIndex = 0;

    // Selected pad Sur (Pitch/Tune) & Taal (Rhythm/Swing/Gain) + Online AI toggle
    juce::Slider padPitchSlider;
    juce::Slider padTuneSlider;
    juce::Slider padRhythmSlider;
    juce::Slider padSwingSlider;
    juce::Slider padGainSlider;
    juce::Label padPitchLabel;
    juce::Label padTuneLabel;
    juce::Label padRhythmLabel;
    juce::Label padSwingLabel;
    juce::Label padGainLabel;
    juce::TextButton loadSampleButton { "Load Sample" };
    juce::ToggleButton onlineAiToggle { "Online AI" };

    // Lyrics & Melody Studio UI controls
    juce::ComboBox studioLangBox;
    juce::ComboBox studioGenModeBox;
    juce::TextEditor studioPromptEditor;
    juce::TextEditor studioLyricsEditor;
    juce::TextButton formantOooButton { "Guide: Ooo" };
    juce::TextButton formantAaaButton { "Guide: Aaa" };
    juce::TextButton generateMelodyButton { "Generate Melody" };
    juce::TextButton importMidiButton { "Import MIDI" };
    juce::TextButton saveStudioButton { "Save Studio" };
    juce::Label studioStatusLabel;

    std::unique_ptr<juce::FileChooser> fileChooser;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> speedAttachment;
    std::unique_ptr<SliderAttachment> rhythmAttachment;
    std::unique_ptr<SliderAttachment> swingAttachment;
    std::unique_ptr<ButtonAttachment> onlineAiAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrakashOneAudioProcessorEditor)
};
