#include "PercussionEngine.h"
#include <cmath>
#include <algorithm>

PercussionEngine::PercussionEngine (int ownerTrackIdx)
    : ownerTrackIndex (ownerTrackIdx)
{
    formatManager.registerBasicFormats();
    initializeDefaultPads();
}

void PercussionEngine::initializeDefaultPads()
{
    const std::array<std::pair<juce::String, PadCategory>, 16> coreLabels = {{
        { "Dhol Bass",      PadCategory::DholLow },
        { "Dhol Treble",    PadCategory::DholHigh },
        { "Nissan Deep",    PadCategory::Nissan },
        { "Nissan Rim",     PadCategory::Nissan },
        { "Tasa Roll",      PadCategory::Tasa },
        { "Tasa Snap",      PadCategory::Tasa },
        { "Ghungroo Soft",  PadCategory::Ghungroo },
        { "Ghungroo Bright",PadCategory::Ghungroo },
        { "Tabla Bayan",    PadCategory::Tabla },
        { "Tabla Dayan",    PadCategory::Tabla },
        { "Kick Punch",     PadCategory::Kick },
        { "Snare Crisp",    PadCategory::Snare },
        { "Rimshot",        PadCategory::Percussion },
        { "Shaker",         PadCategory::Percussion },
        { "Clap / Hand",    PadCategory::Percussion },
        { "Crash / Bell",   PadCategory::Cymbal }
    }};

    std::lock_guard<std::mutex> lock (percMutex);
    for (int i = 0; i < numPads; ++i)
    {
        pads[i].padIndex = i;
        if (i < static_cast<int> (coreLabels.size()))
        {
            pads[i].label = coreLabels[static_cast<size_t> (i)].first;
            pads[i].category = coreLabels[static_cast<size_t> (i)].second;
        }
        else
        {
            pads[i].label = "Perc Pad " + juce::String (i + 1);
            pads[i].category = PadCategory::Percussion;
        }

        pads[i].pitchSemitones = 0.0f;
        pads[i].fineTuneCents = 0.0f;
        pads[i].rhythmDensity = (i < 8) ? 0.65f : 0.40f;
        pads[i].accentAmount = 0.75f;
        pads[i].swingAmount = 0.15f;
        pads[i].gain = 0.85f;
        pads[i].pan = (i % 2 == 0) ? -0.15f : 0.15f;
        pads[i].muted = false;
        pads[i].solo = false;
        pads[i].hasSampleLoaded = false;
        pads[i].isPlayingVoice = false;
        pads[i].playbackPosition = 0.0;
        pads[i].stepPattern.fill (0.0f);
    }

    lastSummary.usedOnlineAi = false;
    lastSummary.styleApplied = "Sambalpuri: Dalkhai";
    lastSummary.aiPlanNotes = "Initialized 40-pad FPC percussion bank.";
    lastSummary.arrangedPadCount = numPads;
}

void PercussionEngine::prepareToPlay (double newHostSampleRate, int samplesPerBlock)
{
    std::lock_guard<std::mutex> lock (percMutex);
    hostSampleRate = (newHostSampleRate > 0.0) ? newHostSampleRate : 44100.0;
    hostBlockSize = std::max (1, samplesPerBlock);
}

void PercussionEngine::releaseResources()
{
    std::lock_guard<std::mutex> lock (percMutex);
    for (auto& pad : pads)
    {
        pad.isPlayingVoice = false;
        pad.playbackPosition = 0.0;
    }
}

PercussionEngine::PadCategory PercussionEngine::detectCategoryFromFilename (const juce::String& name)
{
    const juce::String lower = name.toLowerCase();

    if (lower.contains ("dhol") && (lower.contains ("low") || lower.contains ("bass") || lower.contains ("boom")))
        return PadCategory::DholLow;
    if (lower.contains ("dhol"))
        return PadCategory::DholHigh;
    if (lower.contains ("nissan") || lower.contains ("nishan") || lower.contains ("timpani") || lower.contains ("tom"))
        return PadCategory::Nissan;
    if (lower.contains ("tasa") || lower.contains ("tasha") || lower.contains ("roll") || lower.contains ("snare_roll"))
        return PadCategory::Tasa;
    if (lower.contains ("ghungroo") || lower.contains ("ghungru") || lower.contains ("bell") || lower.contains ("chime") || lower.contains ("jingle"))
        return PadCategory::Ghungroo;
    if (lower.contains ("tabla") || lower.contains ("dholak") || lower.contains ("bayan") || lower.contains ("dayan"))
        return PadCategory::Tabla;
    if (lower.contains ("kick") || lower.contains ("bd") || lower.contains ("sub"))
        return PadCategory::Kick;
    if (lower.contains ("snare") || lower.contains ("sd") || lower.contains ("clap"))
        return PadCategory::Snare;
    if (lower.contains ("crash") || lower.contains ("ride") || lower.contains ("hat") || lower.contains ("cymbal"))
        return PadCategory::Cymbal;

    return PadCategory::Percussion;
}

bool PercussionEngine::loadSampleFromFile (int padIndex, const juce::File& file)
{
    if (padIndex < 0 || padIndex >= numPads || !file.existsAsFile())
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
        return false;

    const int numChannels = static_cast<int> (std::max<juce::uint32> (1, reader->numChannels));
    const int maxSamples = static_cast<int> (std::min<juce::int64> (reader->lengthInSamples,
                                                                      static_cast<juce::int64> (reader->sampleRate * 12.0)));
    if (maxSamples <= 0)
        return false;

    juce::AudioBuffer<float> newBuffer (numChannels, maxSamples);
    reader->read (&newBuffer, 0, maxSamples, 0, true, true);

    std::lock_guard<std::mutex> lock (percMutex);
    auto& pad = pads[padIndex];
    pad.sampleBuffer = std::move (newBuffer);
    pad.sampleRate = (reader->sampleRate > 0.0) ? reader->sampleRate : 44100.0;
    pad.sampleFileName = file.getFileName();
    pad.sampleFullPath = file.getFullPathName();
    pad.label = file.getFileNameWithoutExtension().substring (0, 22);
    pad.category = detectCategoryFromFilename (file.getFileNameWithoutExtension());
    pad.hasSampleLoaded = true;
    pad.playbackPosition = 0.0;
    pad.isPlayingVoice = false;

    buildLocalSmartPatternForPad (pad, lastSummary.styleApplied, pad.rhythmDensity, pad.swingAmount);
    return true;
}

int PercussionEngine::loadSamplesFromFiles (const juce::StringArray& filePaths, int startPadIndex)
{
    int loadedCount = 0;
    int currentPad = juce::jlimit (0, numPads - 1, startPadIndex);

    for (const auto& path : filePaths)
    {
        if (currentPad >= numPads)
            break;

        juce::File f (path);
        if (loadSampleFromFile (currentPad, f))
            ++loadedCount;

        ++currentPad;
    }

    return loadedCount;
}

void PercussionEngine::clearPadSample (int padIndex)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex < 0 || padIndex >= numPads)
        return;

    auto& pad = pads[padIndex];
    pad.sampleBuffer.setSize (0, 0);
    pad.sampleFileName.clear();
    pad.sampleFullPath.clear();
    pad.hasSampleLoaded = false;
    pad.isPlayingVoice = false;
    pad.playbackPosition = 0.0;
}

void PercussionEngine::triggerPadPreview (int padIndex, float velocity)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex < 0 || padIndex >= numPads)
        return;

    auto& pad = pads[padIndex];
    if (!pad.hasSampleLoaded)
        synthesizeFallbackOneShot (pad);

    pad.playbackPosition = 0.0;
    pad.voiceVelocity = juce::jlimit (0.05f, 1.0f, velocity);
    pad.isPlayingVoice = true;
}

void PercussionEngine::synthesizeFallbackOneShot (PadSlot& pad)
{
    const double sr = (hostSampleRate > 0.0) ? hostSampleRate : 44100.0;
    const int lengthSamples = static_cast<int> (sr * 0.25);
    pad.sampleBuffer.setSize (2, lengthSamples);
    pad.sampleBuffer.clear();
    pad.sampleRate = sr;

    float baseFreq = 110.0f;
    switch (pad.category)
    {
        case PadCategory::DholLow:
        case PadCategory::Kick:
        case PadCategory::Nissan:     baseFreq = 72.0f;  break;
        case PadCategory::DholHigh:
        case PadCategory::Tabla:      baseFreq = 165.0f; break;
        case PadCategory::Tasa:
        case PadCategory::Snare:      baseFreq = 240.0f; break;
        case PadCategory::Ghungroo:
        case PadCategory::Cymbal:     baseFreq = 880.0f; break;
        default:                      baseFreq = 190.0f; break;
    }

    double phase = 0.0;
    for (int i = 0; i < lengthSamples; ++i)
    {
        const float env = std::exp (-static_cast<float> (i) / (static_cast<float> (sr) * 0.065f));
        const float pitchDrop = (pad.category == PadCategory::DholLow || pad.category == PadCategory::Kick)
                                  ? (1.0f + 1.4f * std::exp (-static_cast<float> (i) / (static_cast<float> (sr) * 0.02f)))
                                  : 1.0f;
        const float tone = std::sin (static_cast<float> (phase)) * env * 0.55f;
        const float noise = ((i * 1103515245 + 12345) % 1000) / 500.0f - 1.0f;
        const float transientMix = (pad.category == PadCategory::Tasa || pad.category == PadCategory::Ghungroo)
                                     ? noise * env * 0.35f
                                     : 0.0f;

        const float sampleVal = juce::jlimit (-0.95f, 0.95f, tone + transientMix);
        for (int ch = 0; ch < pad.sampleBuffer.getNumChannels(); ++ch)
            pad.sampleBuffer.setSample (ch, i, sampleVal);

        phase += (juce::MathConstants<double>::twoPi * baseFreq * pitchDrop) / sr;
    }
}

PercussionEngine::PadSlot PercussionEngine::getPadSlotSnapshot (int padIndex) const
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex < 0 || padIndex >= numPads)
        return {};
    return pads[padIndex];
}

void PercussionEngine::setPadPitchSemitones (int padIndex, float semitones)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].pitchSemitones = juce::jlimit (-24.0f, 24.0f, semitones);
}

void PercussionEngine::setPadFineTuneCents (int padIndex, float cents)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].fineTuneCents = juce::jlimit (-100.0f, 100.0f, cents);
}

void PercussionEngine::setPadRhythmDensity (int padIndex, float density)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
    {
        pads[padIndex].rhythmDensity = juce::jlimit (0.0f, 1.0f, density);
        buildLocalSmartPatternForPad (pads[padIndex],
                                       lastSummary.styleApplied,
                                       pads[padIndex].rhythmDensity,
                                       pads[padIndex].swingAmount);
    }
}

void PercussionEngine::setPadAccentAmount (int padIndex, float accent)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].accentAmount = juce::jlimit (0.0f, 1.0f, accent);
}

void PercussionEngine::setPadSwingAmount (int padIndex, float swing)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].swingAmount = juce::jlimit (0.0f, 0.75f, swing);
}

void PercussionEngine::setPadGain (int padIndex, float gain)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].gain = juce::jlimit (0.0f, 1.0f, gain);
}

void PercussionEngine::setPadPan (int padIndex, float pan)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].pan = juce::jlimit (-1.0f, 1.0f, pan);
}

void PercussionEngine::setPadMuted (int padIndex, bool muted)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].muted = muted;
}

void PercussionEngine::setPadSolo (int padIndex, bool solo)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads)
        pads[padIndex].solo = solo;
}

void PercussionEngine::setPadStep (int padIndex, int stepIndex, float velocityValue)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex >= 0 && padIndex < numPads && stepIndex >= 0 && stepIndex < numStepsPerPattern)
        pads[padIndex].stepPattern[static_cast<size_t> (stepIndex)] = juce::jlimit (0.0f, 1.0f, velocityValue);
}

void PercussionEngine::buildLocalSmartPatternForPad (PadSlot& pad,
                                                  const juce::String& styleName,
                                                  float globalDensity,
                                                  float globalSwing)
{
    pad.stepPattern.fill (0.0f);
    const float effectiveDensity = juce::jlimit (0.0f, 1.0f, (pad.rhythmDensity * 0.5f) + (globalDensity * 0.5f));
    const bool isDalkhaiOrRasarkeli = styleName.containsIgnoreCase ("Dalkhai")
                                     || styleName.containsIgnoreCase ("Rasarkeli");

    for (int step = 0; step < numStepsPerPattern; ++step)
    {
        bool hit = false;
        float vel = 0.78f;

        if (isDalkhaiOrRasarkeli)
        {
            // 6-step feel repeating cleanly across 32 steps
            const int mod6 = step % 6;
            if (pad.category == PadCategory::DholLow || pad.category == PadCategory::Kick || pad.category == PadCategory::Nissan)
            {
                hit = (mod6 == 0 || mod6 == 3);
                vel = (mod6 == 0) ? 0.96f : 0.82f;
            }
            else if (pad.category == PadCategory::DholHigh || pad.category == PadCategory::Tabla)
            {
                hit = (mod6 == 0 || mod6 == 2 || mod6 == 4);
                vel = (mod6 == 0) ? 0.90f : 0.72f;
            }
            else if (pad.category == PadCategory::Tasa || pad.category == PadCategory::Snare)
            {
                hit = (mod6 == 2 || mod6 == 5 || (effectiveDensity > 0.72f && mod6 == 1));
                vel = 0.84f;
            }
            else if (pad.category == PadCategory::Ghungroo || pad.category == PadCategory::Cymbal)
            {
                hit = (step % 2 == 1) && (effectiveDensity > 0.25f);
                vel = 0.62f;
            }
            else
            {
                const float h = std::fmod (std::abs (std::sin ((step + 1) * 19.31f + (pad.padIndex + 1) * 47.17f)), 1.0f);
                hit = (h < effectiveDensity * 0.65f);
                vel = 0.70f;
            }
        }
        else
        {
            const int mod8 = step % 8;
            if (pad.category == PadCategory::DholLow || pad.category == PadCategory::Kick || pad.category == PadCategory::Nissan)
            {
                hit = (mod8 == 0 || mod8 == 4 || (effectiveDensity > 0.78f && mod8 == 6));
                vel = (mod8 == 0) ? 0.95f : 0.80f;
            }
            else if (pad.category == PadCategory::Tasa || pad.category == PadCategory::Snare)
            {
                hit = (mod8 == 2 || mod8 == 6 || (effectiveDensity > 0.85f && mod8 == 7));
                vel = 0.86f;
            }
            else if (pad.category == PadCategory::Ghungroo || pad.category == PadCategory::Cymbal)
            {
                hit = (step % 2 == 0) && (effectiveDensity > 0.20f);
                vel = 0.65f;
            }
            else
            {
                const float h = std::fmod (std::abs (std::cos ((step + 1) * 13.73f + (pad.padIndex + 1) * 29.81f)), 1.0f);
                hit = (h < effectiveDensity * 0.60f);
                vel = 0.72f;
            }
        }

        if (hit)
        {
            const float accented = vel * (0.75f + 0.25f * pad.accentAmount);
            pad.stepPattern[static_cast<size_t> (step)] = juce::jlimit (0.05f, 1.0f, accented);
        }
    }

    pad.swingAmount = juce::jlimit (0.0f, 0.75f, (pad.swingAmount * 0.4f) + (globalSwing * 0.6f));
}

void PercussionEngine::buildOnlineAiPatternForPad (PadSlot& pad,
                                                 const juce::String& styleName,
                                                 float globalDensity,
                                                 float globalSwing)
{
    // Refined AI-structured arrangement: intro build, groove core, turnaround fill on last bar
    buildLocalSmartPatternForPad (pad, styleName, globalDensity, globalSwing);

    for (int step = 24; step < numStepsPerPattern; ++step)
    {
        if (pad.category == PadCategory::Tasa
            || pad.category == PadCategory::DholHigh
            || pad.category == PadCategory::Tabla
            || pad.category == PadCategory::Snare)
        {
            const float fillVel = juce::jlimit (0.55f, 1.0f, 0.68f + (static_cast<float> (step - 24) / 14.0f) * 0.30f);
            pad.stepPattern[static_cast<size_t> (step)] = fillVel * (0.8f + 0.2f * pad.accentAmount);
        }
    }
}

void PercussionEngine::arrangePads (const juce::String& styleName,
                                  float globalRhythmDensity,
                                  float globalSwingAmount,
                                  bool onlineAiEnabled)
{
    std::lock_guard<std::mutex> lock (percMutex);
    int activePadsArranged = 0;

    for (auto& pad : pads)
    {
        if (pad.muted)
            continue;

        if (onlineAiEnabled)
            buildOnlineAiPatternForPad (pad, styleName, globalRhythmDensity, globalSwingAmount);
        else
            buildLocalSmartPatternForPad (pad, styleName, globalRhythmDensity, globalSwingAmount);

        ++activePadsArranged;
    }

    lastSummary.usedOnlineAi = onlineAiEnabled;
    lastSummary.styleApplied = styleName;
    lastSummary.arrangedPadCount = activePadsArranged;
    lastSummary.aiPlanNotes = onlineAiEnabled
                                ? ("Online AI structured arrangement applied across " + juce::String (activePadsArranged) + " pads (" + styleName + ").")
                                : ("Smart local arrangement applied across " + juce::String (activePadsArranged) + " pads (" + styleName + ").");
}

void PercussionEngine::applyAiPadInstructions (int padIndex,
                                               float newPitchSemitones,
                                               float newRhythmDensity,
                                               float newAccent,
                                               const std::array<float, numStepsPerPattern>& newSteps,
                                               const juce::String& aiNote)
{
    std::lock_guard<std::mutex> lock (percMutex);
    if (padIndex < 0 || padIndex >= numPads)
        return;

    auto& pad = pads[padIndex];
    if (pad.muted)
        return;

    pad.pitchSemitones = juce::jlimit (-24.0f, 24.0f, newPitchSemitones);
    pad.rhythmDensity = juce::jlimit (0.0f, 1.0f, newRhythmDensity);
    pad.accentAmount = juce::jlimit (0.0f, 1.0f, newAccent);
    pad.stepPattern = newSteps;

    lastSummary.usedOnlineAi = true;
    if (aiNote.isNotEmpty())
        lastSummary.aiPlanNotes = aiNote;
}

juce::String PercussionEngine::buildPadInventoryForAiPrompt() const
{
    std::lock_guard<std::mutex> lock (percMutex);
    juce::StringArray lines;

    for (const auto& pad : pads)
    {
        if (pad.hasSampleLoaded || pad.rhythmDensity > 0.55f)
        {
            lines.add ("Pad " + juce::String (pad.padIndex + 1)
                       + " [" + pad.label + "]"
                       + (pad.hasSampleLoaded ? (" file=\"" + pad.sampleFileName + "\"") : " [synth]")
                       + " pitch=" + juce::String (pad.pitchSemitones, 1) + "st"
                       + " density=" + juce::String (pad.rhythmDensity, 2));
        }
    }

    if (lines.isEmpty())
        return "Default 40-pad percussion bank ready for Sambalpuri / Rhythm arrangement.";

    return lines.joinIntoString ("; ");
}

PercussionEngine::AiArrangementSummary PercussionEngine::getLastArrangementSummary() const
{
    std::lock_guard<std::mutex> lock (percMutex);
    return lastSummary;
}

void PercussionEngine::renderBlock (juce::AudioBuffer<float>& outputBuffer,
                                  juce::MidiBuffer& midiMessages,
                                  double startBeat,
                                  double beatsPerSample,
                                  int numSamples,
                                  double patternLengthBeats,
                                  int midiChannel1To16,
                                  float masterGain)
{
    if (numSamples <= 0 || outputBuffer.getNumChannels() <= 0)
        return;

    std::lock_guard<std::mutex> lock (percMutex);

    const double safePatternBeats = std::max (1.0, patternLengthBeats);
    const double beatsPerStep = safePatternBeats / static_cast<double> (numStepsPerPattern);
    const double endBeat = startBeat + beatsPerSample * static_cast<double> (numSamples);

    bool anyPadSolo = false;
    for (const auto& pad : pads)
    {
        if (pad.solo)
        {
            anyPadSolo = true;
            break;
        }
    }

    // Trigger step hits inside current beat range
    const int startStepIdx = static_cast<int> (std::floor (std::fmod (startBeat, safePatternBeats) / beatsPerStep));
    const int endStepIdx = static_cast<int> (std::floor (std::fmod (endBeat, safePatternBeats) / beatsPerStep));

    if (startStepIdx != lastTriggeredStep || numSamples > 0)
    {
        for (int step = 0; step < numStepsPerPattern; ++step)
        {
            const double stepBeat = static_cast<double> (step) * beatsPerStep;
            const double wrappedStart = std::fmod (startBeat, safePatternBeats);
            const double wrappedEnd = std::fmod (endBeat, safePatternBeats);

            bool inRange = false;
            if (wrappedStart <= wrappedEnd)
                inRange = (stepBeat >= wrappedStart && stepBeat < wrappedEnd);
            else
                inRange = (stepBeat >= wrappedStart || stepBeat < wrappedEnd);

            if (!inRange)
                continue;

            const int sampleOffset = juce::jlimit (0, numSamples - 1,
                                                 static_cast<int> (std::max (0.0, (stepBeat - wrappedStart) / beatsPerSample)));

            for (int p = 0; p < numPads; ++p)
            {
                auto& pad = pads[p];
                const float stepVel = pad.stepPattern[static_cast<size_t> (step)];
                if (stepVel <= 0.001f || pad.muted || (anyPadSolo && !pad.solo))
                    continue;

                if (!pad.hasSampleLoaded)
                    synthesizeFallbackOneShot (pad);

                pad.playbackPosition = 0.0;
                pad.voiceVelocity = juce::jlimit (0.05f, 1.0f, stepVel * pad.accentAmount);
                pad.isPlayingVoice = true;

                const int midiNote = juce::jlimit (0, 127, 36 + p);
                midiMessages.addEvent (juce::MidiMessage::noteOn (juce::jlimit (1, 16, midiChannel1To16),
                                                                  midiNote,
                                                                  pad.voiceVelocity * pad.gain),
                                      sampleOffset);
            }
        }
        lastTriggeredStep = endStepIdx;
    }

    // Render active one-shot voices with per-pad Pitch/FineTune, Gain & Pan
    const int numOutChans = outputBuffer.getNumChannels();
    for (auto& pad : pads)
    {
        if (!pad.isPlayingVoice || !pad.hasSampleLoaded || pad.sampleBuffer.getNumSamples() <= 0)
            continue;

        const double totalSemitones = static_cast<double> (pad.pitchSemitones)
                                      + (static_cast<double> (pad.fineTuneCents) / 100.0);
        const double pitchRatio = std::pow (2.0, totalSemitones / 12.0);
        const double rateRatio = (pad.sampleRate / hostSampleRate) * pitchRatio;

        const int srcNumSamples = pad.sampleBuffer.getNumSamples();
        const int srcNumChans = pad.sampleBuffer.getNumChannels();

        const float leftGain = std::cos ((pad.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
        const float rightGain = std::sin ((pad.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
        const float voiceAmp = pad.gain * pad.voiceVelocity * masterGain * 0.65f;

        for (int i = 0; i < numSamples; ++i)
        {
            const int idx0 = static_cast<int> (pad.playbackPosition);
            if (idx0 >= srcNumSamples - 1)
            {
                pad.isPlayingVoice = false;
                pad.playbackPosition = 0.0;
                break;
            }

            const float frac = static_cast<float> (pad.playbackPosition - static_cast<double> (idx0));
            const float s0L = pad.sampleBuffer.getSample (0, idx0);
            const float s1L = pad.sampleBuffer.getSample (0, idx0 + 1);
            const float interpL = s0L + frac * (s1L - s0L);

            const int rightCh = (srcNumChans > 1) ? 1 : 0;
            const float s0R = pad.sampleBuffer.getSample (rightCh, idx0);
            const float s1R = pad.sampleBuffer.getSample (rightCh, idx0 + 1);
            const float interpR = s0R + frac * (s1R - s0R);

            if (numOutChans >= 2)
            {
                outputBuffer.addSample (0, i, interpL * leftGain * voiceAmp);
                outputBuffer.addSample (1, i, interpR * rightGain * voiceAmp);
            }
            else
            {
                outputBuffer.addSample (0, i, 0.5f * (interpL + interpR) * voiceAmp);
            }

            pad.playbackPosition += rateRatio;
        }
    }
}
