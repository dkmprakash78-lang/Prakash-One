#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>
#include <cmath>

class LyricsMelodyStudio
{
public:
    enum class LanguageMode
    {
        Odia = 0,
        Hindi,
        English
    };

    enum class GenerationMode
    {
        Offline = 0,
        OnlineAi
    };

    LyricsMelodyStudio() = default;
    ~LyricsMelodyStudio() = default;

    void setLanguage (LanguageMode newLang) noexcept { language.store (newLang); }
    LanguageMode getLanguage() const noexcept { return language.load(); }

    void setGenerationMode (GenerationMode newMode) noexcept { genMode.store (newMode); }
    GenerationMode getGenerationMode() const noexcept { return genMode.load(); }

    void setLyricsText (const juce::String& text)
    {
        const juce::ScopedLock sl (lock);
        lyricsText = text;
    }

    juce::String getLyricsText() const
    {
        const juce::ScopedLock sl (lock);
        return lyricsText;
    }

    void setMelodyPrompt (const juce::String& prompt)
    {
        const juce::ScopedLock sl (lock);
        melodyPrompt = prompt;
    }

    juce::String getMelodyPrompt() const
    {
        const juce::ScopedLock sl (lock);
        return melodyPrompt;
    }

    static juce::StringArray getLanguageNames()
    {
        return { "Odia (ଓଡ଼ିଆ)", "Hindi (हिंदी)", "English" };
    }

    static juce::StringArray getGenerationModeNames()
    {
        return { "Offline Studio", "Online AI" };
    }

    // Generate melody MIDI notes from lyrics + prompt + language + offline/online mode
    std::vector<PrakashOneAudioProcessor::MidiNoteEvent> generateMelodyNotes (int targetTrackIndex = 3,
                                                                             int midiChannel = 4,
                                                                             int baseMidiNote = 60,
                                                                             double maxBeats = 16.0) const
    {
        juce::String lyrics;
        juce::String prompt;
        {
            const juce::ScopedLock sl (lock);
            lyrics = lyricsText.trim();
            prompt = melodyPrompt.trim();
        }

        const juce::String combined = (lyrics + " " + prompt).trim();
        const LanguageMode lang = language.load();
        const GenerationMode mode = genMode.load();

        // Scale offsets per language flavor (Odia/Sambalpuri & Indian modal feel vs English melodic)
        std::vector<int> scaleOffsets;
        if (lang == LanguageMode::Odia)
            scaleOffsets = { 0, 2, 4, 7, 9, 12, 14, 16 };
        else if (lang == LanguageMode::Hindi)
            scaleOffsets = { 0, 2, 3, 7, 8, 12, 14, 15 };
        else
            scaleOffsets = { 0, 2, 4, 5, 7, 9, 11, 12 };

        const int count = juce::jlimit (4, 32, combined.isEmpty() ? 12 : std::min (32, combined.length()));
        const double stepBeats = std::max (0.25, (maxBeats * 0.75) / static_cast<double> (count));

        std::vector<PrakashOneAudioProcessor::MidiNoteEvent> notes;
        notes.reserve (static_cast<size_t> (count));

        for (int i = 0; i < count; ++i)
        {
            const juce::juce_wchar ch = combined.isNotEmpty() ? combined[i % combined.length()] : static_cast<juce::juce_wchar> ('A' + i);
            const int charCode = static_cast<int> (ch);

            int scaleIdx = std::abs (charCode + i * ((mode == GenerationMode::OnlineAi) ? 3 : 2))
                           % static_cast<int> (scaleOffsets.size());

            const int octaveBump = (mode == GenerationMode::OnlineAi && (i % 6 == 5)) ? 12 : 0;
            const int noteNum = juce::jlimit (36, 96, baseMidiNote + scaleOffsets[static_cast<size_t> (scaleIdx)] + octaveBump);

            const double beatPos = std::fmod (static_cast<double> (i) * stepBeats, std::max (1.0, maxBeats - 0.5));
            const float vel = (i % 4 == 0) ? 0.90f : 0.72f;

            PrakashOneAudioProcessor::MidiNoteEvent ev;
            ev.trackIndex = juce::jlimit (0, PrakashOneAudioProcessor::numTracks - 1, targetTrackIndex);
            ev.midiChannel = juce::jlimit (1, 16, midiChannel);
            ev.noteNumber = noteNum;
            ev.velocity = vel;
            ev.startBeat = beatPos;
            ev.lengthBeats = stepBeats * 0.85;
            notes.push_back (ev);
        }

        return notes;
    }

private:
    mutable juce::CriticalSection lock;
    juce::String lyricsText;
    juce::String melodyPrompt = "Expressive emotional melody with smooth phrasing";

    std::atomic<LanguageMode> language { LanguageMode::Odia };
    std::atomic<GenerationMode> genMode { GenerationMode::Offline };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricsMelodyStudio)
};
