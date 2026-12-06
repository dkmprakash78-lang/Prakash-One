#include "PluginProcessor.h"
#include "PercussionEngine.h"
#include "AiMidiEngine.h"
#include "LyricsMelodyStudio.h"
#include "FormantGuideSynth.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

namespace
{
    constexpr const char* paramStyleId        = "styleMode";
    constexpr const char* paramSpeedId        = "speedMult";
    constexpr const char* paramRhythmId       = "rhythmDensity";
    constexpr const char* paramSwingId        = "swingAmount";
    constexpr const char* paramMasterGainId   = "masterGain";
    constexpr const char* paramOnlineAiId     = "onlineAiEnabled";
    constexpr const char* paramChannelRackId  = "channelRackMode";

    juce::String trackAiParamId (int trackIndex)
    {
        return "trackAi_" + juce::String (trackIndex + 1);
    }

    juce::String trackChannelParamId (int trackIndex)
    {
        return "trackChan_" + juce::String (trackIndex + 1);
    }
}

PrakashOneAudioProcessor::PrakashOneAudioProcessor()
    : AudioProcessor (BusesProperties()
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PRAKASH_ONE_STATE", createParameterLayout())
{
    percussionEngine = std::make_unique<PercussionEngine> (numTracks - 1); // Track 9 (index 8) default percussion
    aiMidiEngine = std::make_unique<AiMidiEngine> (*this);

    initializeDefaultTracks();

    apvts.addParameterListener (paramStyleId, this);
    apvts.addParameterListener (paramSpeedId, this);
    apvts.addParameterListener (paramRhythmId, this);
    apvts.addParameterListener (paramSwingId, this);
    apvts.addParameterListener (paramMasterGainId, this);
    apvts.addParameterListener (paramOnlineAiId, this);
    apvts.addParameterListener (paramChannelRackId, this);

    for (int t = 0; t < numTracks; ++t)
    {
        apvts.addParameterListener (trackAiParamId (t), this);
        apvts.addParameterListener (trackChannelParamId (t), this);
    }

    generatePatternForEnabledTracks (true);
}

PrakashOneAudioProcessor::~PrakashOneAudioProcessor()
{
    apvts.removeParameterListener (paramStyleId, this);
    apvts.removeParameterListener (paramSpeedId, this);
    apvts.removeParameterListener (paramRhythmId, this);
    apvts.removeParameterListener (paramSwingId, this);
    apvts.removeParameterListener (paramMasterGainId, this);
    apvts.removeParameterListener (paramOnlineAiId, this);
    apvts.removeParameterListener (paramChannelRackId, this);

    for (int t = 0; t < numTracks; ++t)
    {
        apvts.removeParameterListener (trackAiParamId (t), this);
        apvts.removeParameterListener (trackChannelParamId (t), this);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout PrakashOneAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        paramStyleId,
        "Style Mode",
        getStyleModeNames(),
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramSpeedId,
        "Speed / Tempo",
        juce::NormalisableRange<float> (0.50f, 2.00f, 0.01f),
        1.00f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramRhythmId,
        "Rhythm Density",
        juce::NormalisableRange<float> (0.10f, 1.00f, 0.01f),
        0.65f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramSwingId,
        "Swing / Groove",
        juce::NormalisableRange<float> (0.00f, 0.75f, 0.01f),
        0.15f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramMasterGainId,
        "Master Level",
        juce::NormalisableRange<float> (0.00f, 1.00f, 0.01f),
        0.75f));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        paramOnlineAiId,
        "Online AI",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        paramChannelRackId,
        "Channel Rack Synth Mode",
        false));

    for (int t = 0; t < numTracks; ++t)
    {
        params.push_back (std::make_unique<juce::AudioParameterBool> (
            trackAiParamId (t),
            "Track " + juce::String (t + 1) + " AI",
            true));

        params.push_back (std::make_unique<juce::AudioParameterInt> (
            trackChannelParamId (t),
            "Track " + juce::String (t + 1) + " MIDI Ch",
            1,
            16,
            juce::jlimit (1, 16, t + 1)));
    }

    return { params.begin(), params.end() };
}

void PrakashOneAudioProcessor::initializeDefaultTracks()
{
    const std::array<juce::String, numTracks> defaultNames = {
        "Lead / Raga",
        "Chords / Pad",
        "Bassline",
        "Flute / Melody",
        "Strings / Pluck",
        "Dhol / Low",
        "Nissan / Mid",
        "Tasa / High",
        "FPC Perc Bank"
    };

    const std::array<juce::String, numTracks> defaultInstruments = {
        "Lead Synth",
        "Warm Pad",
        "Sub Bass",
        "Indian Flute",
        "Cinematic Strings",
        "Sambalpuri Dhol",
        "Sambalpuri Nissan",
        "Sambalpuri Tasa",
        "FPC 40-Pad Rack"
    };

    std::lock_guard<std::mutex> lock (dataMutex);
    for (int t = 0; t < numTracks; ++t)
    {
        tracks[t].name = defaultNames[t];
        tracks[t].instrumentPreset = defaultInstruments[t];
        tracks[t].midiChannel = t + 1;
        tracks[t].aiEnabled = true;
        tracks[t].muted = false;
        tracks[t].solo = false;
        tracks[t].gain = (t == numTracks - 1) ? 0.90f : 0.75f;
        tracks[t].pan = 0.0f;
        tracks[t].octaveShift = 0;
        tracks[t].velocityScale = 1.0f;
        tracks[t].humanize = 0.12f;

        for (int s = 0; s < numChannelRackSteps; ++s)
            channelRackSteps[static_cast<size_t> (t)][static_cast<size_t> (s)] = (s % 4 == 0 && t < 4) ? 0.80f : 0.0f;
    }
}

void PrakashOneAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = (sampleRate > 0.0) ? sampleRate : 44100.0;
    currentBlockSize = std::max (1, samplesPerBlock);
    samplePositionInBeat = 0.0;

    if (percussionEngine != nullptr)
        percussionEngine->prepareToPlay (currentSampleRate, currentBlockSize);
}

void PrakashOneAudioProcessor::releaseResources()
{
    if (percussionEngine != nullptr)
        percussionEngine->releaseResources();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool PrakashOneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return true;
}
#endif

const juce::String PrakashOneAudioProcessor::getName() const
{
    return "Prakash One";
}

bool PrakashOneAudioProcessor::acceptsMidi() const { return true; }
bool PrakashOneAudioProcessor::producesMidi() const { return true; }
bool PrakashOneAudioProcessor::isMidiEffect() const { return false; }
double PrakashOneAudioProcessor::getTailLengthSeconds() const { return 0.25; }

int PrakashOneAudioProcessor::getNumPrograms() { return 1; }
int PrakashOneAudioProcessor::getCurrentProgram() { return 0; }
void PrakashOneAudioProcessor::setCurrentProgram (int) {}
const juce::String PrakashOneAudioProcessor::getProgramName (int) { return "Default"; }
void PrakashOneAudioProcessor::changeProgramName (int, const juce::String&) {}

void PrakashOneAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == paramStyleId)
    {
        generatePatternForEnabledTracks (true);
    }
    else if (parameterID == paramOnlineAiId && newValue >= 0.5f)
    {
        applyAiArrangementToPercussionIfEnabled();
    }
    else if (parameterID == paramChannelRackId)
    {
        channelRackModeEnabled.store (newValue >= 0.5f);
    }
    else
    {
        for (int t = 0; t < numTracks; ++t)
        {
            if (parameterID == trackAiParamId (t))
            {
                std::lock_guard<std::mutex> lock (dataMutex);
                tracks[t].aiEnabled = (newValue >= 0.5f);
            }
            else if (parameterID == trackChannelParamId (t))
            {
                std::lock_guard<std::mutex> lock (dataMutex);
                tracks[t].midiChannel = juce::jlimit (1, 16, static_cast<int> (std::round (newValue)));
            }
        }
    }
}

void PrakashOneAudioProcessor::playTransport()
{
    transportState.store (TransportState::Playing);
}

void PrakashOneAudioProcessor::pauseTransport()
{
    if (transportState.load() == TransportState::Playing)
        transportState.store (TransportState::Paused);
    else
        transportState.store (TransportState::Playing);
}

void PrakashOneAudioProcessor::stopTransport()
{
    transportState.store (TransportState::Stopped);
    currentBeatPosition.store (0.0);
    samplePositionInBeat = 0.0;
}

void PrakashOneAudioProcessor::masterPlayAll()
{
    masterListenActive.store (true);
    playTransport();
}

void PrakashOneAudioProcessor::setMasterListenActive (bool active) noexcept
{
    masterListenActive.store (active);
}

bool PrakashOneAudioProcessor::isMasterListenActive() const noexcept
{
    return masterListenActive.load();
}

void PrakashOneAudioProcessor::setChannelRackModeEnabled (bool enabled)
{
    channelRackModeEnabled.store (enabled);
    if (auto* param = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (paramChannelRackId)))
        *param = enabled;
}

void PrakashOneAudioProcessor::setChannelRackStep (int trackIndex, int stepIndex, float velocity)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks && stepIndex >= 0 && stepIndex < numChannelRackSteps)
        channelRackSteps[static_cast<size_t> (trackIndex)][static_cast<size_t> (stepIndex)] = juce::jlimit (0.0f, 1.0f, velocity);
}

float PrakashOneAudioProcessor::getChannelRackStep (int trackIndex, int stepIndex) const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks && stepIndex >= 0 && stepIndex < numChannelRackSteps)
        return channelRackSteps[static_cast<size_t> (trackIndex)][static_cast<size_t> (stepIndex)];
    return 0.0f;
}

void PrakashOneAudioProcessor::setCurrentBeatPosition (double newBeat)
{
    const double wrapped = std::fmod (std::max (0.0, newBeat), static_cast<double> (patternLengthBeats));
    currentBeatPosition.store (wrapped);
}

PrakashOneAudioProcessor::StyleMode PrakashOneAudioProcessor::getCurrentStyleMode() const
{
    auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramStyleId));
    const int idx = choiceParam != nullptr ? choiceParam->getIndex() : 0;
    return static_cast<StyleMode> (juce::jlimit (0, 9, idx));
}

void PrakashOneAudioProcessor::setStyleMode (StyleMode mode)
{
    auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramStyleId));
    if (choiceParam != nullptr)
        *choiceParam = static_cast<int> (mode);
}

juce::StringArray PrakashOneAudioProcessor::getStyleModeNames()
{
    return {
        "Sambalpuri: Dalkhai",
        "Sambalpuri: Rasarkeli",
        "Sambalpuri: Mailajada",
        "Sambalpuri: Chutku-Chuta",
        "Sambalpuri: Dhol-Nissan",
        "Hip-Hop",
        "Bollywood",
        "Classical",
        "Qawwali",
        "Salsa"
    };
}

juce::StringArray PrakashOneAudioProcessor::getInstrumentPresetNames()
{
    return {
        "Lead Synth",
        "Warm Pad",
        "Sub Bass",
        "Indian Flute",
        "Cinematic Strings",
        "Sambalpuri Dhol",
        "Sambalpuri Nissan",
        "Sambalpuri Tasa",
        "Ghungroo / Bell",
        "Tabla / Perc",
        "FPC 40-Pad Rack",
        "Brass / Horn"
    };
}

double PrakashOneAudioProcessor::getEffectiveBpm() const
{
    const StyleMode mode = getCurrentStyleMode();
    double baseBpm = 112.0;

    switch (mode)
    {
        case StyleMode::SambalpuriDalkhai:    baseBpm = 108.0; break;
        case StyleMode::SambalpuriRasarkeli:  baseBpm = 118.0; break;
        case StyleMode::SambalpuriMailajada:  baseBpm = 96.0;  break;
        case StyleMode::SambalpuriChutkuChuta:baseBpm = 128.0; break;
        case StyleMode::SambalpuriDholNissan:baseBpm = 136.0; break;
        case StyleMode::HipHop:               baseBpm = 92.0;  break;
        case StyleMode::Bollywood:            baseBpm = 116.0; break;
        case StyleMode::Classical:            baseBpm = 84.0;  break;
        case StyleMode::Qawwali:              baseBpm = 124.0; break;
        case StyleMode::Salsa:                baseBpm = 148.0; break;
    }

    return baseBpm * static_cast<double> (getSpeedMultiplier());
}

float PrakashOneAudioProcessor::getSpeedMultiplier() const
{
    if (auto* p = apvts.getRawParameterValue (paramSpeedId))
        return p->load();
    return 1.0f;
}

float PrakashOneAudioProcessor::getRhythmDensity() const
{
    if (auto* p = apvts.getRawParameterValue (paramRhythmId))
        return p->load();
    return 0.65f;
}

float PrakashOneAudioProcessor::getSwingAmount() const
{
    if (auto* p = apvts.getRawParameterValue (paramSwingId))
        return p->load();
    return 0.15f;
}

PrakashOneAudioProcessor::TrackConfig PrakashOneAudioProcessor::getTrackConfig (int trackIndex) const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex < 0 || trackIndex >= numTracks)
        return {};
    return tracks[trackIndex];
}

void PrakashOneAudioProcessor::setTrackInstrumentPreset (int trackIndex, const juce::String& presetName)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks)
        tracks[trackIndex].instrumentPreset = presetName;
}

void PrakashOneAudioProcessor::setTrackMidiChannel (int trackIndex, int channel1To16)
{
    if (trackIndex < 0 || trackIndex >= numTracks)
        return;

    const int clamped = juce::jlimit (1, 16, channel1To16);
    {
        std::lock_guard<std::mutex> lock (dataMutex);
        tracks[trackIndex].midiChannel = clamped;
    }

    if (auto* param = dynamic_cast<juce::AudioParameterInt*> (apvts.getParameter (trackChannelParamId (trackIndex))))
        *param = clamped;
}

void PrakashOneAudioProcessor::setTrackAiEnabled (int trackIndex, bool enabled)
{
    if (trackIndex < 0 || trackIndex >= numTracks)
        return;

    {
        std::lock_guard<std::mutex> lock (dataMutex);
        tracks[trackIndex].aiEnabled = enabled;
    }

    if (auto* param = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (trackAiParamId (trackIndex))))
        *param = enabled;
}

bool PrakashOneAudioProcessor::isTrackAiEnabled (int trackIndex) const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex < 0 || trackIndex >= numTracks)
        return false;
    return tracks[trackIndex].aiEnabled;
}

void PrakashOneAudioProcessor::setTrackMuted (int trackIndex, bool muted)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks)
        tracks[trackIndex].muted = muted;
}

void PrakashOneAudioProcessor::setTrackSolo (int trackIndex, bool solo)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks)
        tracks[trackIndex].solo = solo;
}

void PrakashOneAudioProcessor::setTrackOctaveShift (int trackIndex, int semitones)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (trackIndex >= 0 && trackIndex < numTracks)
        tracks[trackIndex].octaveShift = juce::jlimit (-3, 3, semitones);
}

void PrakashOneAudioProcessor::applyStyleTemplateToTrack (int trackIndex,
                                                         StyleMode mode,
                                                         std::vector<MidiNoteEvent>& targetNotes)
{
    TrackConfig cfg;
    {
        std::lock_guard<std::mutex> lock (dataMutex);
        cfg = tracks[trackIndex];
    }

    // Bhopali / Yaman inspired scale intervals in MIDI semitones relative to C4 (60)
    std::vector<int> scale = { 0, 2, 4, 7, 9, 12, 14, 16 };
    if (mode == StyleMode::SambalpuriRasarkeli || mode == StyleMode::SambalpuriChutkuChuta)
        scale = { 0, 2, 5, 7, 9, 12, 14, 17 };
    else if (mode == StyleMode::HipHop)
        scale = { 0, 3, 5, 7, 10, 12, 15, 17 };
    else if (mode == StyleMode::Salsa)
        scale = { 0, 2, 4, 5, 7, 9, 11, 12 };

    const float density = getRhythmDensity();
    const float swing = getSwingAmount();
    const int baseOctaveOffset = cfg.octaveShift * 12;

    const int stepsPerBar = (mode == StyleMode::SambalpuriDalkhai
                          || mode == StyleMode::SambalpuriRasarkeli
                          || mode == StyleMode::Salsa) ? 6 : 8;
    const double stepBeatLen = 4.0 / static_cast<double> (stepsPerBar);

    for (int bar = 0; bar < 4; ++bar)
    {
        for (int s = 0; s < stepsPerBar; ++s)
        {
            const int globalStep = bar * stepsPerBar + s;
            const bool isStrongBeat = (s == 0) || (stepsPerBar == 8 && s == 4) || (stepsPerBar == 6 && s == 3);
            const float stepProb = isStrongBeat ? 1.0f : density;

            const float pseudoHash = std::fmod (std::abs (std::sin ((globalStep + 1) * 12.9898f + (trackIndex + 1) * 78.233f)), 1.0f);
            if (!isStrongBeat && pseudoHash > stepProb)
                continue;

            double beatPos = static_cast<double> (bar) * 4.0 + static_cast<double> (s) * stepBeatLen;
            if ((s % 2) == 1)
                beatPos += stepBeatLen * swing * 0.45;

            int noteMidi = 60 + baseOctaveOffset;
            if (trackIndex == 0 || trackIndex == 3)
            {
                const int idx = (globalStep + trackIndex * 2) % static_cast<int> (scale.size());
                noteMidi = 60 + scale[static_cast<size_t> (idx)] + baseOctaveOffset;
            }
            else if (trackIndex == 1 || trackIndex == 4)
            {
                const int chordRoot = scale[static_cast<size_t> (bar % static_cast<int> (scale.size()))];
                noteMidi = 60 + chordRoot + ((s % 2 == 0) ? 0 : 7) + baseOctaveOffset;
            }
            else if (trackIndex == 2)
            {
                const int root = scale[static_cast<size_t> (bar % static_cast<int> (scale.size()))];
                noteMidi = 36 + root + baseOctaveOffset;
            }
            else
            {
                // Percussion / Sambalpuri Dhol, Nissan, Tasa, Pad mapping
                const std::array<int, 4> percNotes = { 36, 38, 42, 46 };
                noteMidi = percNotes[static_cast<size_t> ((globalStep + trackIndex) % 4)] + baseOctaveOffset;
            }

            MidiNoteEvent ev;
            ev.trackIndex = trackIndex;
            ev.midiChannel = cfg.midiChannel;
            ev.noteNumber = juce::jlimit (12, 120, noteMidi);
            const float baseVel = isStrongBeat ? 0.92f : 0.68f;
            ev.velocity = juce::jlimit (0.05f, 1.0f, baseVel * cfg.velocityScale);
            ev.startBeat = beatPos;
            ev.lengthBeats = stepBeatLen * 0.85;
            targetNotes.push_back (ev);
        }
    }
}

void PrakashOneAudioProcessor::generatePatternForEnabledTracks (bool clearUnprotectedTracks)
{
    const StyleMode mode = getCurrentStyleMode();
    std::vector<MidiNoteEvent> rebuiltNotes;

    {
        std::lock_guard<std::mutex> lock (dataMutex);

        // Keep existing notes for tracks whose AI knob is OFF (protected)
        if (!clearUnprotectedTracks)
        {
            rebuiltNotes = activeNotes;
        }
        else
        {
            for (const auto& existing : activeNotes)
            {
                if (existing.trackIndex >= 0 && existing.trackIndex < numTracks
                    && !tracks[existing.trackIndex].aiEnabled)
                {
                    rebuiltNotes.push_back (existing);
                }
            }
        }

        // Regenerate only tracks with aiEnabled == true
        for (int t = 0; t < numTracks; ++t)
        {
            if (tracks[t].aiEnabled)
            {
                applyStyleTemplateToTrack (t, mode, rebuiltNotes);
            }
        }

        activeNotes = std::move (rebuiltNotes);
    }

    if (percussionEngine != nullptr)
    {
        const bool onlineAiOn = (apvts.getRawParameterValue (paramOnlineAiId) != nullptr
                                 && apvts.getRawParameterValue (paramOnlineAiId)->load() >= 0.5f);
        percussionEngine->arrangePads (getStyleModeNames() [static_cast<int> (mode)],
                                       getRhythmDensity(),
                                       getSwingAmount(),
                                       onlineAiOn);
    }
}

void PrakashOneAudioProcessor::stageAiGeneratedNotes (const std::vector<MidiNoteEvent>& aiNotes)
{
    std::lock_guard<std::mutex> lock (dataMutex);
    stagedAiNotes.clear();

    // Only stage notes for tracks whose AI knob is ON
    for (const auto& note : aiNotes)
    {
        if (note.trackIndex >= 0 && note.trackIndex < numTracks
            && tracks[note.trackIndex].aiEnabled)
        {
            MidiNoteEvent copy = note;
            copy.midiChannel = tracks[note.trackIndex].midiChannel;
            copy.noteNumber = juce::jlimit (0, 127, copy.noteNumber + tracks[note.trackIndex].octaveShift * 12);
            stagedAiNotes.push_back (copy);
        }
    }
}

bool PrakashOneAudioProcessor::hasStagedAiNotes() const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    return !stagedAiNotes.empty();
}

void PrakashOneAudioProcessor::pushStagedAiNotesToActiveTracks()
{
    std::lock_guard<std::mutex> lock (dataMutex);
    if (stagedAiNotes.empty())
        return;

    std::vector<MidiNoteEvent> nextActive;
    nextActive.reserve (activeNotes.size() + stagedAiNotes.size());

    // Preserve every track where AI is OFF; replace only tracks where AI is ON
    for (const auto& existing : activeNotes)
    {
        if (existing.trackIndex >= 0 && existing.trackIndex < numTracks
            && !tracks[existing.trackIndex].aiEnabled)
        {
            nextActive.push_back (existing);
        }
    }

    for (const auto& staged : stagedAiNotes)
    {
        if (staged.trackIndex >= 0 && staged.trackIndex < numTracks
            && tracks[staged.trackIndex].aiEnabled)
        {
            nextActive.push_back (staged);
        }
    }

    activeNotes = std::move (nextActive);
    stagedAiNotes.clear();
}

void PrakashOneAudioProcessor::discardStagedAiNotes()
{
    std::lock_guard<std::mutex> lock (dataMutex);
    stagedAiNotes.clear();
}

void PrakashOneAudioProcessor::replaceNotesForTrack (int trackIndex, const std::vector<MidiNoteEvent>& newTrackNotes)
{
    if (trackIndex < 0 || trackIndex >= numTracks)
        return;

    std::lock_guard<std::mutex> lock (dataMutex);

    activeNotes.erase (
        std::remove_if (activeNotes.begin(), activeNotes.end(),
                        [trackIndex] (const MidiNoteEvent& n) { return n.trackIndex == trackIndex; }),
        activeNotes.end());

    const double maxBeats = static_cast<double> (std::max (1, patternLengthBeats));
    const int fallbackCh = std::max (1, tracks[static_cast<size_t> (trackIndex)].midiChannel);

    for (auto note : newTrackNotes)
    {
        note.trackIndex = trackIndex;
        if (note.midiChannel < 1 || note.midiChannel > 16)
            note.midiChannel = fallbackCh;
        note.noteNumber = juce::jlimit (0, 127, note.noteNumber);
        note.velocity = juce::jlimit (0.01f, 1.0f, note.velocity);
        note.startBeat = std::max (0.0, note.startBeat);
        note.lengthBeats = std::max (0.05, note.lengthBeats);

        if (note.startBeat < maxBeats)
        {
            note.lengthBeats = std::min (note.lengthBeats, maxBeats - note.startBeat);
            activeNotes.push_back (note);
        }
    }
}

void PrakashOneAudioProcessor::applyImportedMidiNotes (const std::vector<MidiNoteEvent>& importedNotes)
{
    std::lock_guard<std::mutex> lock (dataMutex);

    const double maxBeats = static_cast<double> (std::max (1, patternLengthBeats));

    for (auto note : importedNotes)
    {
        const int trackIdx = juce::jlimit (0, numTracks - 1, note.trackIndex);
        note.trackIndex = trackIdx;

        if (note.midiChannel < 1 || note.midiChannel > 16)
            note.midiChannel = std::max (1, tracks[static_cast<size_t> (trackIdx)].midiChannel);

        note.noteNumber = juce::jlimit (0, 127, note.noteNumber);
        note.velocity = juce::jlimit (0.01f, 1.0f, note.velocity);
        note.startBeat = std::max (0.0, note.startBeat);
        note.lengthBeats = std::max (0.05, note.lengthBeats);

        if (note.startBeat < maxBeats)
        {
            note.lengthBeats = std::min (note.lengthBeats, maxBeats - note.startBeat);
            activeNotes.push_back (note);
        }
    }
}

void PrakashOneAudioProcessor::applyAiArrangementToPercussionIfEnabled()
{
    if (percussionEngine == nullptr)
        return;

    const bool onlineAiOn = (apvts.getRawParameterValue (paramOnlineAiId) != nullptr
                             && apvts.getRawParameterValue (paramOnlineAiId)->load() >= 0.5f);

    percussionEngine->arrangePads (getStyleModeNames() [static_cast<int> (getCurrentStyleMode())],
                                   getRhythmDensity(),
                                   getSwingAmount(),
                                   onlineAiOn);
}

std::vector<PrakashOneAudioProcessor::MidiNoteEvent> PrakashOneAudioProcessor::getActiveNotesSnapshot() const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    return activeNotes;
}

std::vector<PrakashOneAudioProcessor::MidiNoteEvent> PrakashOneAudioProcessor::getStagedNotesSnapshot() const
{
    std::lock_guard<std::mutex> lock (dataMutex);
    return stagedAiNotes;
}

void PrakashOneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    renderSynthAndMidi (buffer, midiMessages, numSamples);
}

void PrakashOneAudioProcessor::renderSynthAndMidi (juce::AudioBuffer<float>& buffer,
                                                   juce::MidiBuffer& midiMessages,
                                                   int numSamples)
{
    const TransportState state = transportState.load();
    const double bpm = getEffectiveBpm();
    const double beatsPerSample = bpm / (60.0 * currentSampleRate);

    std::vector<MidiNoteEvent> notesSnapshot;
    std::array<TrackConfig, numTracks> trackSnapshot;
    std::array<std::array<float, numChannelRackSteps>, numTracks> rackStepsSnapshot {};
    {
        std::lock_guard<std::mutex> lock (dataMutex);
        notesSnapshot = activeNotes;
        trackSnapshot = tracks;
        rackStepsSnapshot = channelRackSteps;
    }

    bool anySolo = false;
    for (int t = 0; t < numTracks; ++t)
    {
        if (trackSnapshot[t].solo)
        {
            anySolo = true;
            break;
        }
    }

    const float masterGain = (apvts.getRawParameterValue (paramMasterGainId) != nullptr)
                               ? apvts.getRawParameterValue (paramMasterGainId)->load()
                               : 0.75f;

    if (state != TransportState::Playing)
    {
        // Send Note-Off for any active notes when paused/stopped
        for (int t = 0; t < numTracks; ++t)
        {
            if (currentlyPlayingNote[t] >= 0)
            {
                midiMessages.addEvent (juce::MidiMessage::noteOff (currentlyPlayingChannel[t],
                                                                  currentlyPlayingNote[t]),
                                      0);
                currentlyPlayingNote[t] = -1;
            }
        }
        return;
    }

    if (!masterListenActive.load())
    {
        for (int t = 0; t < numTracks; ++t)
        {
            if (currentlyPlayingNote[t] >= 0)
            {
                midiMessages.addEvent (juce::MidiMessage::noteOff (currentlyPlayingChannel[t],
                                                                  currentlyPlayingNote[t]),
                                      0);
                currentlyPlayingNote[t] = -1;
            }
        }
        const double nextBeat = std::fmod (currentBeatPosition.load() + beatsPerSample * static_cast<double> (numSamples),
                                           static_cast<double> (patternLengthBeats));
        currentBeatPosition.store (nextBeat);
        return;
    }

    const double startBeat = currentBeatPosition.load();
    const double endBeat = startBeat + beatsPerSample * static_cast<double> (numSamples);
    const bool rackModeActive = channelRackModeEnabled.load();

    if (rackModeActive)
    {
        const double beatsPerRackStep = static_cast<double> (patternLengthBeats) / static_cast<double> (numChannelRackSteps);
        const double wrappedStart = std::fmod (startBeat, static_cast<double> (patternLengthBeats));
        const double wrappedEnd = std::fmod (endBeat, static_cast<double> (patternLengthBeats));

        for (int step = 0; step < numChannelRackSteps; ++step)
        {
            const double stepBeat = static_cast<double> (step) * beatsPerRackStep;
            const bool inRange = (wrappedStart <= wrappedEnd)
                                     ? (stepBeat >= wrappedStart && stepBeat < wrappedEnd)
                                     : (stepBeat >= wrappedStart || stepBeat < wrappedEnd);
            if (!inRange)
                continue;

            const int sampleOffset = juce::jlimit (0, numSamples - 1,
                                                 static_cast<int> (std::max (0.0, (stepBeat - wrappedStart) / beatsPerSample)));

            for (int t = 0; t < numTracks; ++t)
            {
                const bool trackAudible = !trackSnapshot[t].muted && (!anySolo || trackSnapshot[t].solo);
                const float stepVel = rackStepsSnapshot[static_cast<size_t> (t)][static_cast<size_t> (step)];
                if (!trackAudible || stepVel <= 0.001f)
                    continue;

                if (currentlyPlayingNote[t] >= 0)
                {
                    midiMessages.addEvent (juce::MidiMessage::noteOff (currentlyPlayingChannel[t],
                                                                      currentlyPlayingNote[t]),
                                          sampleOffset);
                }

                const int ch = juce::jlimit (1, 16, trackSnapshot[t].midiChannel);
                const int rackNote = juce::jlimit (24, 108, 60 + (t % 7) * 2 + trackSnapshot[t].octaveShift * 12);
                midiMessages.addEvent (juce::MidiMessage::noteOn (ch, rackNote, juce::jlimit (0.01f, 1.0f, stepVel * trackSnapshot[t].gain)),
                                      sampleOffset);
                currentlyPlayingNote[t] = rackNote;
                currentlyPlayingChannel[t] = ch;
            }
        }
    }

    for (int t = 0; t < numTracks; ++t)
    {
        const bool trackAudible = !trackSnapshot[t].muted && (!anySolo || trackSnapshot[t].solo);
        if (!trackAudible)
        {
            if (currentlyPlayingNote[t] >= 0)
            {
                midiMessages.addEvent (juce::MidiMessage::noteOff (currentlyPlayingChannel[t],
                                                                  currentlyPlayingNote[t]),
                                      0);
                currentlyPlayingNote[t] = -1;
            }
            continue;
        }

        if (!rackModeActive)
        {
            // Check if a note starts inside this block for this track
            for (const auto& ev : notesSnapshot)
            {
                if (ev.trackIndex != t)
                    continue;

                const double noteStart = std::fmod (ev.startBeat, static_cast<double> (patternLengthBeats));
                bool hitsBlock = false;
                int sampleOffset = 0;

                if (endBeat <= static_cast<double> (patternLengthBeats))
                {
                    if (noteStart >= startBeat && noteStart < endBeat)
                    {
                        hitsBlock = true;
                        sampleOffset = juce::jlimit (0, numSamples - 1,
                                                     static_cast<int> ((noteStart - startBeat) / beatsPerSample));
                    }
                }
                else
                {
                    if (noteStart >= startBeat || noteStart < std::fmod (endBeat, static_cast<double> (patternLengthBeats)))
                    {
                        hitsBlock = true;
                        sampleOffset = 0;
                    }
                }

                if (hitsBlock)
                {
                    if (currentlyPlayingNote[t] >= 0)
                    {
                        midiMessages.addEvent (juce::MidiMessage::noteOff (currentlyPlayingChannel[t],
                                                                          currentlyPlayingNote[t]),
                                              sampleOffset);
                    }

                    const int ch = juce::jlimit (1, 16, trackSnapshot[t].midiChannel);
                    const float vel = juce::jlimit (0.01f, 1.0f, ev.velocity * trackSnapshot[t].gain);
                    midiMessages.addEvent (juce::MidiMessage::noteOn (ch, ev.noteNumber, vel), sampleOffset);
                    currentlyPlayingNote[t] = ev.noteNumber;
                    currentlyPlayingChannel[t] = ch;
                }
            }
        }

        // Simple light preview oscillator so Synth works immediately even before routing external VSTs
        if (currentlyPlayingNote[t] >= 0)
        {
            const double freq = 440.0 * std::pow (2.0, (static_cast<double> (currentlyPlayingNote[t]) - 69.0) / 12.0);
            const double phaseInc = (juce::MathConstants<double>::twoPi * freq) / currentSampleRate;
            const float amp = 0.045f * trackSnapshot[t].gain * masterGain;

            for (int i = 0; i < numSamples; ++i)
            {
                const float sampleVal = static_cast<float> (std::sin (synthPhase[t])) * amp;
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    buffer.addSample (ch, i, sampleVal);

                synthPhase[t] += phaseInc;
                if (synthPhase[t] >= juce::MathConstants<double>::twoPi)
                    synthPhase[t] -= juce::MathConstants<double>::twoPi;
            }
        }
    }

    // Mix FPC-style 40-pad percussion engine output
    if (percussionEngine != nullptr)
    {
        percussionEngine->renderBlock (buffer,
                                       midiMessages,
                                       startBeat,
                                       beatsPerSample,
                                       numSamples,
                                       static_cast<double> (patternLengthBeats),
                                       trackSnapshot[numTracks - 1].midiChannel,
                                       masterGain);
    }

    const double nextBeat = std::fmod (endBeat, static_cast<double> (patternLengthBeats));
    currentBeatPosition.store (nextBeat);
}

bool PrakashOneAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* PrakashOneAudioProcessor::createEditor()
{
    return new PrakashOneAudioProcessorEditor (*this);
}

void PrakashOneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    if (xml != nullptr)
    {
        for (int t = 0; t < numTracks; ++t)
        {
            auto* trackEl = xml->createNewChildElement ("TrackConfig");
            trackEl->setAttribute ("index", t);
            trackEl->setAttribute ("name", tracks[t].name);
            trackEl->setAttribute ("instrument", tracks[t].instrumentPreset);
            trackEl->setAttribute ("channel", tracks[t].midiChannel);
            trackEl->setAttribute ("aiEnabled", tracks[t].aiEnabled ? 1 : 0);
            trackEl->setAttribute ("octaveShift", tracks[t].octaveShift);
        }

        copyXmlToBinary (*xml, destData);
    }
}

void PrakashOneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState == nullptr)
        return;

    if (xmlState->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
    }

    std::lock_guard<std::mutex> lock (dataMutex);
    for (auto* child : xmlState->getChildIterator())
    {
        if (child->hasTagName ("TrackConfig"))
        {
            const int idx = child->getIntAttribute ("index", -1);
            if (idx >= 0 && idx < numTracks)
            {
                tracks[idx].name = child->getStringAttribute ("name", tracks[idx].name);
                tracks[idx].instrumentPreset = child->getStringAttribute ("instrument", tracks[idx].instrumentPreset);
                tracks[idx].midiChannel = juce::jlimit (1, 16, child->getIntAttribute ("channel", tracks[idx].midiChannel));
                tracks[idx].aiEnabled = (child->getIntAttribute ("aiEnabled", 1) != 0);
                tracks[idx].octaveShift = juce::jlimit (-3, 3, child->getIntAttribute ("octaveShift", 0));
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PrakashOneAudioProcessor();
}
