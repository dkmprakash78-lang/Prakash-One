#include "AiMidiEngine.h"
#include "PercussionEngine.h"
#include <cmath>
#include <algorithm>

AiMidiEngine::AiMidiEngine (PrakashOneAudioProcessor& processorRef)
    : juce::Thread ("PrakashOneAiWorker"),
      processor (processorRef)
{
    providerSettings.provider = AiProvider::Gemini;
    providerSettings.modelName = "gemini-2.5-flash";
}

AiMidiEngine::~AiMidiEngine()
{
    cancelAiRequest();
    stopThread (4000);
}

void AiMidiEngine::setPromptText (const juce::String& newPrompt)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    currentPrompt = newPrompt;
}

juce::String AiMidiEngine::getPromptText() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return currentPrompt;
}

void AiMidiEngine::setProvider (AiProvider newProvider)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    providerSettings.provider = newProvider;

    switch (newProvider)
    {
        case AiProvider::Gemini:
            providerSettings.modelName = "gemini-2.5-flash";
            break;
        case AiProvider::Groq:
            providerSettings.modelName = "llama-3.3-70b-versatile";
            break;
        case AiProvider::OpenRouter:
            providerSettings.modelName = "meta-llama/llama-3.3-70b-instruct:free";
            break;
        case AiProvider::Mistral:
            providerSettings.modelName = "open-mistral-nemo";
            break;
        case AiProvider::OllamaLocal:
            providerSettings.modelName = "llama3.2";
            break;
    }
}

AiMidiEngine::AiProvider AiMidiEngine::getProvider() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return providerSettings.provider;
}

juce::StringArray AiMidiEngine::getProviderNames()
{
    return {
        "Google Gemini (Free)",
        "Groq (Free Tier)",
        "OpenRouter (:free)",
        "Mistral (Free Tier)",
        "Ollama (Local Free)"
    };
}

void AiMidiEngine::setApiKey (const juce::String& key)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    providerSettings.apiKey = key.trim();
}

juce::String AiMidiEngine::getApiKey() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return providerSettings.apiKey;
}

void AiMidiEngine::setModelName (const juce::String& model)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    if (model.trim().isNotEmpty())
        providerSettings.modelName = model.trim();
}

juce::String AiMidiEngine::getModelName() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return providerSettings.modelName;
}

void AiMidiEngine::setOutcomeAndStatus (RequestStatus newStatus,
                                        GenerationOutcome newOutcome,
                                        const juce::String& message,
                                        const juce::String& errorText)
{
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        statusMessage = message;
        lastErrorText = errorText;
        animPhase = 0.0f;
    }
    generationOutcome.store (newOutcome);
    requestStatus.store (newStatus);
}

void AiMidiEngine::runAiGeneration()
{
    if (isThreadRunning())
        stopThread (1500);

    setOutcomeAndStatus (RequestStatus::Running,
                         GenerationOutcome::None,
                         "AI generating MIDI & arrangement...",
                         {});

    startThread (juce::Thread::Priority::normal);
}

void AiMidiEngine::pushStagedAiToTracks()
{
    processor.pushStagedAiNotesToActiveTracks();

    std::lock_guard<std::mutex> lock (engineMutex);
    statusMessage = "Pushed staged AI notes to AI-ON tracks (AI-OFF tracks preserved).";
    animPhase = 0.0f;
}

void AiMidiEngine::cancelAiRequest()
{
    signalThreadShouldExit();
}

AiMidiEngine::VisualBarState AiMidiEngine::getVisualBarState()
{
    std::lock_guard<std::mutex> lock (engineMutex);
    VisualBarState state;
    state.status = requestStatus.load();
    state.outcome = generationOutcome.load();
    state.animationPhase = animPhase;
    state.statusMessage = statusMessage;
    state.lastError = lastErrorText;
    return state;
}

void AiMidiEngine::advanceAnimation (float deltaSeconds)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    const float speed = (requestStatus.load() == RequestStatus::Running) ? 2.4f : 1.15f;
    animPhase += std::max (0.0f, deltaSeconds) * speed;
    if (animPhase > 1000.0f)
        animPhase = std::fmod (animPhase, 100.0f);
}

juce::String AiMidiEngine::buildSystemAndMusicPrompt() const
{
    juce::String promptText;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        promptText = currentPrompt;
    }

    const juce::String styleName = PrakashOneAudioProcessor::getStyleModeNames()
                                       [static_cast<int> (processor.getCurrentStyleMode())];
    const double bpm = processor.getEffectiveBpm();
    const float density = processor.getRhythmDensity();
    const float swing = processor.getSwingAmount();

    juce::String enabledTrackSummary;
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        const auto cfg = processor.getTrackConfig (t);
        enabledTrackSummary << "T" << (t + 1) << "(" << cfg.instrumentPreset
                          << ", ch=" << cfg.midiChannel
                          << ", ai=" << (cfg.aiEnabled ? "ON" : "OFF") << ") ";
    }

    juce::String percInventory;
    if (const auto* perc = &processor.getPercussionEngine())
        percInventory = perc->buildPadInventoryForAiPrompt();

    juce::String full;
    full << "You are a music MIDI generator for Prakash One VST3.\n"
         << "Style: " << styleName << ", BPM: " << juce::String (bpm, 1)
         << ", Density: " << juce::String (density, 2)
         << ", Swing: " << juce::String (swing, 2) << "\n"
         << "Tracks: " << enabledTrackSummary << "\n"
         << "Percussion Pads: " << percInventory << "\n"
         << "User Prompt: " << promptText << "\n"
         << "Return ONLY a JSON array of notes with fields: "
         << "{\"track\":0..8,\"note\":24..108,\"vel\":0.1..1.0,\"beat\":0.0..15.5,\"len\":0.125..4.0}.";
    return full;
}

bool AiMidiEngine::callFreeAiEndpoint (const ProviderSettings& settings,
                                       const juce::String& fullPrompt,
                                       juce::String& outRawResponse,
                                       juce::String& outErrorReason)
{
    outRawResponse.clear();
    outErrorReason.clear();

    if (settings.provider != AiProvider::OllamaLocal && settings.apiKey.isEmpty())
    {
        outErrorReason = "API key is empty for selected free AI provider.";
        return false;
    }

    juce::URL url;
    juce::String headers = "Content-Type: application/json\r\n";
    juce::String requestBody;

    const juce::String escapedPrompt = juce::JSON::toString (juce::var (fullPrompt));

    switch (settings.provider)
    {
        case AiProvider::Gemini:
        {
            const juce::String model = settings.modelName.isNotEmpty() ? settings.modelName : "gemini-2.5-flash";
            url = juce::URL ("https://generativelanguage.googleapis.com/v1beta/models/"
                             + model + ":generateContent?key=" + settings.apiKey);
            requestBody = "{\"contents\":[{\"parts\":[{\"text\":" + escapedPrompt + "}]}]}";
            break;
        }
        case AiProvider::Groq:
        {
            const juce::String model = settings.modelName.isNotEmpty() ? settings.modelName : "llama-3.3-70b-versatile";
            url = juce::URL ("https://api.groq.com/openai/v1/chat/completions");
            headers << "Authorization: Bearer " << settings.apiKey << "\r\n";
            requestBody = "{\"model\":" + juce::JSON::toString (juce::var (model))
                          + ",\"messages\":[{\"role\":\"user\",\"content\":" + escapedPrompt + "}],\"temperature\":0.7}";
            break;
        }
        case AiProvider::OpenRouter:
        {
            const juce::String model = settings.modelName.isNotEmpty()
                                         ? settings.modelName
                                         : "meta-llama/llama-3.3-70b-instruct:free";
            url = juce::URL ("https://openrouter.ai/api/v1/chat/completions");
            headers << "Authorization: Bearer " << settings.apiKey << "\r\n"
                    << "HTTP-Referer: https://github.com/dkmprakash78-lang/Prakash-One\r\n"
                    << "X-Title: Prakash One VST3\r\n";
            requestBody = "{\"model\":" + juce::JSON::toString (juce::var (model))
                          + ",\"messages\":[{\"role\":\"user\",\"content\":" + escapedPrompt + "}],\"temperature\":0.7}";
            break;
        }
        case AiProvider::Mistral:
        {
            const juce::String model = settings.modelName.isNotEmpty() ? settings.modelName : "open-mistral-nemo";
            url = juce::URL ("https://api.mistral.ai/v1/chat/completions");
            headers << "Authorization: Bearer " << settings.apiKey << "\r\n";
            requestBody = "{\"model\":" + juce::JSON::toString (juce::var (model))
                          + ",\"messages\":[{\"role\":\"user\",\"content\":" + escapedPrompt + "}],\"temperature\":0.7}";
            break;
        }
        case AiProvider::OllamaLocal:
        {
            const juce::String model = settings.modelName.isNotEmpty() ? settings.modelName : "llama3.2";
            url = juce::URL ("http://localhost:11434/api/generate");
            requestBody = "{\"model\":" + juce::JSON::toString (juce::var (model))
                          + ",\"prompt\":" + escapedPrompt + ",\"stream\":false}";
            break;
        }
    }

    url = url.withPOSTData (requestBody);

    juce::StringPairArray responseHeaders;
    int statusCode = 0;

    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                         .withExtraHeaders (headers)
                         .withConnectionTimeoutMs (12000)
                         .withResponseHeaders (&responseHeaders)
                         .withStatusCode (&statusCode)
                         .withNumRedirectsToFollow (3);

    std::unique_ptr<juce::InputStream> stream (url.createInputStream (options));
    if (stream == nullptr)
    {
        outErrorReason = "Network connection failed or server unreachable.";
        return false;
    }

    outRawResponse = stream->readEntireStreamAsString();
    if (statusCode < 200 || statusCode >= 300 || outRawResponse.trim().isEmpty())
    {
        outErrorReason = "HTTP status " + juce::String (statusCode) + " or empty AI response.";
        return false;
    }

    return true;
}

std::vector<PrakashOneAudioProcessor::MidiNoteEvent>
AiMidiEngine::parseNotesFromAiResponse (const juce::String& rawText) const
{
    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> parsed;
    if (rawText.isEmpty())
        return parsed;

    // Extract text payload from provider JSON envelopes if present
    juce::String textToScan = rawText;
    juce::var envelope = juce::JSON::parse (rawText);
    if (envelope.isObject())
    {
        if (envelope.hasProperty ("candidates"))
        {
            auto cands = envelope["candidates"];
            if (cands.isArray() && cands.size() > 0)
            {
                auto content = cands[0]["content"];
                if (content.isObject() && content["parts"].isArray() && content["parts"].size() > 0)
                {
                    juce::String t = content["parts"][0]["text"].toString();
                    if (t.isNotEmpty())
                        textToScan = t;
                }
            }
        }
        else if (envelope.hasProperty ("choices"))
        {
            auto choices = envelope["choices"];
            if (choices.isArray() && choices.size() > 0)
            {
                juce::String content = choices[0]["message"]["content"].toString();
                if (content.isNotEmpty())
                    textToScan = content;
            }
        }
        else if (envelope.hasProperty ("response"))
        {
            juce::String r = envelope["response"].toString();
            if (r.isNotEmpty())
                textToScan = r;
        }
    }

    // Locate JSON array [...] inside textToScan
    const int startBracket = textToScan.indexOfChar ('[');
    const int endBracket = textToScan.lastIndexOfChar (']');
    if (startBracket >= 0 && endBracket > startBracket)
    {
        const juce::String jsonArrayStr = textToScan.substring (startBracket, endBracket + 1);
        juce::var arrVar = juce::JSON::parse (jsonArrayStr);
        if (arrVar.isArray())
        {
            const auto* arr = arrVar.getArray();
            for (int i = 0; i < arr->size(); ++i)
            {
                const auto& item = arr->getReference (i);
                if (!item.isObject())
                    continue;

                const int trackIdx = juce::jlimit (0, PrakashOneAudioProcessor::numTracks - 1,
                                                    static_cast<int> (item.getProperty ("track", 0)));
                if (!processor.isTrackAiEnabled (trackIdx))
                    continue;

                const int noteNum = juce::jlimit (12, 120, static_cast<int> (item.getProperty ("note", 60)));
                const float vel = juce::jlimit (0.05f, 1.0f, static_cast<float> (item.getProperty ("vel", 0.85)));
                const double beat = juce::jlimit (0.0, 15.75, static_cast<double> (item.getProperty ("beat", 0.0)));
                const double len = juce::jlimit (0.125, 4.0, static_cast<double> (item.getProperty ("len", 0.5)));

                const auto trackCfg = processor.getTrackConfig (trackIdx);

                PrakashOneAudioProcessor::MidiNoteEvent ev;
                ev.trackIndex = trackIdx;
                ev.midiChannel = trackCfg.midiChannel;
                ev.noteNumber = noteNum;
                ev.velocity = vel;
                ev.startBeat = beat;
                ev.lengthBeats = len;
                parsed.push_back (ev);
            }
        }
    }

    return parsed;
}

std::vector<PrakashOneAudioProcessor::MidiNoteEvent>
AiMidiEngine::buildFallbackNotesForEnabledTracks() const
{
    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> fallback;
    const std::array<int, 7> scale = { 60, 62, 64, 67, 69, 72, 74 };

    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        if (!processor.isTrackAiEnabled (t))
            continue;

        const auto cfg = processor.getTrackConfig (t);
        for (int step = 0; step < 8; ++step)
        {
            PrakashOneAudioProcessor::MidiNoteEvent ev;
            ev.trackIndex = t;
            ev.midiChannel = cfg.midiChannel;
            ev.noteNumber = juce::jlimit (12, 120, scale[static_cast<size_t> ((step + t) % static_cast<int> (scale.size()))] + cfg.octaveShift * 12);
            ev.velocity = (step % 2 == 0) ? 0.88f : 0.68f;
            ev.startBeat = static_cast<double> (step) * 2.0;
            ev.lengthBeats = 1.25;
            fallback.push_back (ev);
        }
    }

    return fallback;
}

void AiMidiEngine::run()
{
    ProviderSettings settingsCopy;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        settingsCopy = providerSettings;
    }

    const juce::String fullPrompt = buildSystemAndMusicPrompt();
    juce::String rawResponse;
    juce::String errorReason;

    const bool netOk = callFreeAiEndpoint (settingsCopy, fullPrompt, rawResponse, errorReason);
    if (threadShouldExit())
        return;

    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> aiNotes;
    if (netOk)
        aiNotes = parseNotesFromAiResponse (rawResponse);

    if (netOk && !aiNotes.empty())
    {
        processor.stageAiGeneratedNotes (aiNotes);
        setOutcomeAndStatus (RequestStatus::Succeeded,
                             GenerationOutcome::GeneratedByAi,
                             "AI generated " + juce::String (static_cast<int> (aiNotes.size())) + " notes (Staged - click Push).",
                             {});
    }
    else
    {
        // AI generation did not succeed -> stage local fallback & mark Red (NotGeneratedByAi)
        auto fallbackNotes = buildFallbackNotesForEnabledTracks();
        processor.stageAiGeneratedNotes (fallbackNotes);

        const juce::String reason = errorReason.isNotEmpty()
                                        ? errorReason
                                        : "AI response did not return valid MIDI notes.";

        setOutcomeAndStatus (RequestStatus::Failed,
                             GenerationOutcome::NotGeneratedByAi,
                             "Not generated by AI (" + reason + ")",
                             reason);
    }
}
