#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <atomic>
#include <mutex>
#include <vector>

class AiMidiEngine : public juce::Thread
{
public:
    enum class AiProvider
    {
        Gemini = 0,
        Groq,
        OpenRouter,
        Mistral,
        OllamaLocal
    };

    enum class RequestStatus
    {
        Idle = 0,
        Running,
        Succeeded,
        Failed
    };

    enum class GenerationOutcome
    {
        None = 0,
        GeneratedByAi,      // AI se successfully generate hua -> Green
        NotGeneratedByAi    // AI se generate nahi ho paya -> Red
    };

    struct ProviderSettings
    {
        AiProvider provider = AiProvider::Gemini;
        juce::String apiKey;
        juce::String modelName = "gemini-2.5-flash";
        juce::String customEndpoint;
    };

    struct VisualBarState
    {
        RequestStatus status = RequestStatus::Idle;
        GenerationOutcome outcome = GenerationOutcome::None;
        float animationPhase = 0.0f; // 0.0 to 1.0+ continuous animation phase
        juce::String statusMessage = "Ready";
        juce::String lastError;
    };

    explicit AiMidiEngine (PrakashOneAudioProcessor& processorRef);
    ~AiMidiEngine() override;

    // Prompt & Provider controls
    void setPromptText (const juce::String& newPrompt);
    juce::String getPromptText() const;

    void setProvider (AiProvider newProvider);
    AiProvider getProvider() const;
    static juce::StringArray getProviderNames();

    void setApiKey (const juce::String& key);
    juce::String getApiKey() const;

    void setModelName (const juce::String& model);
    juce::String getModelName() const;

    // Run (fetch/stage AI notes) & Push (apply staged notes to AI-ON tracks only)
    void runAiGeneration();
    void pushStagedAiToTracks();
    void cancelAiRequest();

    // Status & animated search-bar visual state
    RequestStatus getRequestStatus() const noexcept { return requestStatus.load(); }
    GenerationOutcome getGenerationOutcome() const noexcept { return generationOutcome.load(); }
    VisualBarState getVisualBarState();
    void advanceAnimation (float deltaSeconds);

    void run() override;

private:
    juce::String buildSystemAndMusicPrompt() const;
    bool callFreeAiEndpoint (const ProviderSettings& settings,
                               const juce::String& fullPrompt,
                               juce::String& outRawResponse,
                               juce::String& outErrorReason);

    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> parseNotesFromAiResponse (const juce::String& rawText) const;
    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> buildFallbackNotesForEnabledTracks() const;

    void setOutcomeAndStatus (RequestStatus newStatus,
                              GenerationOutcome newOutcome,
                              const juce::String& message,
                              const juce::String& errorText = {});

    PrakashOneAudioProcessor& processor;

    mutable std::mutex engineMutex;
    juce::String currentPrompt = "Sambalpuri Dalkhai groove with expressive flute lead, warm pad chords, deep bass, and dynamic dhol-tasa percussion";
    ProviderSettings providerSettings;
    juce::String statusMessage = "Ready";
    juce::String lastErrorText;
    float animPhase = 0.0f;

    std::atomic<RequestStatus> requestStatus { RequestStatus::Idle };
    std::atomic<GenerationOutcome> generationOutcome { GenerationOutcome::None };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiMidiEngine)
};
