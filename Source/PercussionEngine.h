#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>
#include <mutex>

class PercussionEngine
{
public:
    static constexpr int numPads = 40;
    static constexpr int numStepsPerPattern = 32;

    enum class PadCategory
    {
        Auto = 0,
        DholLow,
        DholHigh,
        Nissan,
        Tasa,
        Ghungroo,
        Tabla,
        Kick,
        Snare,
        Percussion,
        Cymbal
    };

    struct PadSlot
    {
        int padIndex = 0;
        juce::String label = "Pad";
        juce::String sampleFileName;
        juce::String sampleFullPath;
        PadCategory category = PadCategory::Auto;

        // Sur / Pitch & Tune controls
        float pitchSemitones = 0.0f;   // -24.0 to +24.0 semitones
        float fineTuneCents = 0.0f;    // -100.0 to +100.0 cents

        // Taal / Rhythm & Mix controls
        float rhythmDensity = 0.50f;   // 0.0 to 1.0 step fill / pattern activity
        float accentAmount = 0.70f;    // 0.0 to 1.0 velocity accent
        float swingAmount = 0.15f;     // 0.0 to 0.75 per-pad groove
        float gain = 0.85f;            // 0.0 to 1.0 level
        float pan = 0.0f;              // -1.0 (L) to +1.0 (R)
        bool muted = false;
        bool solo = false;

        // Step trigger matrix (0.0 = off, >0.0 = velocity scale)
        std::array<float, numStepsPerPattern> stepPattern {};

        // Loaded one-shot audio buffer & playback cursor
        juce::AudioBuffer<float> sampleBuffer;
        double sampleRate = 44100.0;
        bool hasSampleLoaded = false;
        double playbackPosition = 0.0;
        bool isPlayingVoice = false;
        float voiceVelocity = 0.0f;
    };

    struct AiArrangementSummary
    {
        bool usedOnlineAi = false;
        juce::String styleApplied;
        juce::String aiPlanNotes;
        int arrangedPadCount = 0;
    };

    explicit PercussionEngine (int ownerTrackIdx = 8);
    ~PercussionEngine() = default;

    void prepareToPlay (double hostSampleRate, int samplesPerBlock);
    void releaseResources();

    // Sample loading (Drag & Drop from FL Studio or external folders)
    bool loadSampleFromFile (int padIndex, const juce::File& file);
    int loadSamplesFromFiles (const juce::StringArray& filePaths, int startPadIndex = 0);
    void clearPadSample (int padIndex);
    void triggerPadPreview (int padIndex, float velocity = 0.90f);

    // Per-pad Sur (Pitch/Tune) & Taal (Rhythm/Groove) controls
    PadSlot getPadSlotSnapshot (int padIndex) const;
    void setPadPitchSemitones (int padIndex, float semitones);
    void setPadFineTuneCents (int padIndex, float cents);
    void setPadRhythmDensity (int padIndex, float density);
    void setPadAccentAmount (int padIndex, float accent);
    void setPadSwingAmount (int padIndex, float swing);
    void setPadGain (int padIndex, float gain);
    void setPadPan (int padIndex, float pan);
    void setPadMuted (int padIndex, bool muted);
    void setPadSolo (int padIndex, bool solo);
    void setPadStep (int padIndex, int stepIndex, float velocityValue);

    // Smart Local Arranger & Online AI Arranger
    void arrangePads (const juce::String& styleName,
                      float globalRhythmDensity,
                      float globalSwingAmount,
                      bool onlineAiEnabled);

    void applyAiPadInstructions (int padIndex,
                                 float newPitchSemitones,
                                 float newRhythmDensity,
                                 float newAccent,
                                 const std::array<float, numStepsPerPattern>& newSteps,
                                 const juce::String& aiNote);

    juce::String buildPadInventoryForAiPrompt() const;
    AiArrangementSummary getLastArrangementSummary() const;

    // Real-time audio & MIDI rendering
    void renderBlock (juce::AudioBuffer<float>& outputBuffer,
                      juce::MidiBuffer& midiMessages,
                      double startBeat,
                      double beatsPerSample,
                      int numSamples,
                      double patternLengthBeats,
                      int midiChannel1To16,
                      float masterGain);

private:
    void initializeDefaultPads();
    static PadCategory detectCategoryFromFilename (const juce::String& name);
    void buildLocalSmartPatternForPad (PadSlot& pad,
                                       const juce::String& styleName,
                                       float globalDensity,
                                       float globalSwing);
    void buildOnlineAiPatternForPad (PadSlot& pad,
                                     const juce::String& styleName,
                                     float globalDensity,
                                     float globalSwing);
    void synthesizeFallbackOneShot (PadSlot& pad);

    int ownerTrackIndex = 8;
    double hostSampleRate = 44100.0;
    int hostBlockSize = 512;

    juce::AudioFormatManager formatManager;
    mutable std::mutex percMutex;
    std::array<PadSlot, numPads> pads;
    AiArrangementSummary lastSummary;
    int lastTriggeredStep = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PercussionEngine)
};
