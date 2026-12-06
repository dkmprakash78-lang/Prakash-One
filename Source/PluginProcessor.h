#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>
#include <mutex>

class PercussionEngine;
class AiMidiEngine;
class LyricsMelodyStudio;
class FormantGuideSynth;

class PrakashOneAudioProcessor : public juce::AudioProcessor,
                                 public juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int numTracks = 9;
    static constexpr int numBarsDefault = 4;
    static constexpr int numChannelRackSteps = 16;

    enum class StyleMode
    {
        SambalpuriDalkhai = 0,
        SambalpuriRasarkeli,
        SambalpuriMailajada,
        SambalpuriChutkuChuta,
        SambalpuriDholNissan,
        HipHop,
        Bollywood,
        Classical,
        Qawwali,
        Salsa
    };

    enum class TransportState
    {
        Stopped = 0,
        Playing,
        Paused
    };

    struct MidiNoteEvent
    {
        int trackIndex = 0;
        int midiChannel = 1;
        int noteNumber = 60;
        float velocity = 0.85f;
        double startBeat = 0.0;
        double lengthBeats = 0.5;
    };

    struct TrackConfig
    {
        juce::String name = "Track";
        juce::String instrumentPreset = "Piano";
        int midiChannel = 1;
        bool aiEnabled = true;
        bool muted = false;
        bool solo = false;
        float gain = 0.80f;
        float pan = 0.0f;
        int octaveShift = 0;
        float velocityScale = 1.0f;
        float humanize = 0.10f;
    };

    PrakashOneAudioProcessor();
    ~PrakashOneAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void parameterChanged (const juce::String& parameterID, float newValue) override;

    // Transport controls
    void playTransport();
    void pauseTransport();
    void stopTransport();
    TransportState getTransportState() const noexcept { return transportState.load(); }
    double getCurrentBeatPosition() const noexcept { return currentBeatPosition.load(); }
    void setCurrentBeatPosition (double newBeat);
    void masterPlayAll();
    void setMasterListenActive (bool active) noexcept;
    bool isMasterListenActive() const noexcept;

    // Channel Rack Synth Mode controls
    void setChannelRackModeEnabled (bool enabled);
    bool isChannelRackModeEnabled() const noexcept { return channelRackModeEnabled.load(); }
    void setChannelRackStep (int trackIndex, int stepIndex, float velocity);
    float getChannelRackStep (int trackIndex, int stepIndex) const;

    // Style, Speed, Rhythm, Swing
    StyleMode getCurrentStyleMode() const;
    void setStyleMode (StyleMode mode);
    static juce::StringArray getStyleModeNames();
    static juce::StringArray getInstrumentPresetNames();

    double getEffectiveBpm() const;
    float getSpeedMultiplier() const;
    float getRhythmDensity() const;
    float getSwingAmount() const;

    // 9-Track configuration & per-track AI On/Off
    TrackConfig getTrackConfig (int trackIndex) const;
    void setTrackInstrumentPreset (int trackIndex, const juce::String& presetName);
    void setTrackMidiChannel (int trackIndex, int channel1To16);
    void setTrackAiEnabled (int trackIndex, bool enabled);
    bool isTrackAiEnabled (int trackIndex) const;
    void setTrackMuted (int trackIndex, bool muted);
    void setTrackSolo (int trackIndex, bool solo);
    void setTrackOctaveShift (int trackIndex, int semitones);

    // Pattern generation, AI Staged Buffer (Run -> Push) & OFF-track protection
    void generatePatternForEnabledTracks (bool clearUnprotectedTracks = true);
    void stageAiGeneratedNotes (const std::vector<MidiNoteEvent>& aiNotes);
    bool hasStagedAiNotes() const;
    void pushStagedAiNotesToActiveTracks();
    void discardStagedAiNotes();
    void replaceNotesForTrack (int trackIndex, const std::vector<MidiNoteEvent>& newTrackNotes);
    void applyImportedMidiNotes (const std::vector<MidiNoteEvent>& importedNotes);

    // Read-only snapshots for UI / Piano Roll / AI Engine
    std::vector<MidiNoteEvent> getActiveNotesSnapshot() const;
    std::vector<MidiNoteEvent> getStagedNotesSnapshot() const;
    int getPatternLengthBeats() const noexcept { return patternLengthBeats; }

    // Sub-engines
    PercussionEngine& getPercussionEngine() noexcept { return *percussionEngine; }
    const PercussionEngine& getPercussionEngine() const noexcept { return *percussionEngine; }

    AiMidiEngine& getAiMidiEngine() noexcept { return *aiMidiEngine; }
    const AiMidiEngine& getAiMidiEngine() const noexcept { return *aiMidiEngine; }

    LyricsMelodyStudio& getLyricsMelodyStudio() noexcept { return *lyricsMelodyStudio; }
    const LyricsMelodyStudio& getLyricsMelodyStudio() const noexcept { return *lyricsMelodyStudio; }

    FormantGuideSynth& getFormantGuideSynth() noexcept { return *formantGuideSynth; }
    const FormantGuideSynth& getFormantGuideSynth() const noexcept { return *formantGuideSynth; }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void initializeDefaultTracks();
    void applyStyleTemplateToTrack (int trackIndex, StyleMode mode, std::vector<MidiNoteEvent>& targetNotes);
    void applyAiArrangementToPercussionIfEnabled();
    void renderSynthAndMidi (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, int numSamples);

    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
    int patternLengthBeats = 16;

    std::atomic<TransportState> transportState { TransportState::Stopped };
    std::atomic<double> currentBeatPosition { 0.0 };
    std::atomic<bool> masterListenActive { true };
    std::atomic<bool> channelRackModeEnabled { false };
    double samplePositionInBeat = 0.0;

    mutable std::mutex dataMutex;
    std::array<TrackConfig, numTracks> tracks;
    std::array<std::array<float, numChannelRackSteps>, numTracks> channelRackSteps {};
    std::vector<MidiNoteEvent> activeNotes;
    std::vector<MidiNoteEvent> stagedAiNotes;

    // Active note tracking per track for clean Note-Offs
    std::array<int, numTracks> currentlyPlayingNote { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::array<int, numTracks> currentlyPlayingChannel { 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    std::array<double, numTracks> synthPhase { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

    std::unique_ptr<PercussionEngine> percussionEngine;
    std::unique_ptr<AiMidiEngine> aiMidiEngine;
    std::unique_ptr<LyricsMelodyStudio> lyricsMelodyStudio;
    std::unique_ptr<FormantGuideSynth> formantGuideSynth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrakashOneAudioProcessor)
};
