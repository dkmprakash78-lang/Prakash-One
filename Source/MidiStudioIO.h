#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>
#include <algorithm>

class MidiStudioIO
{
public:
    struct StudioSaveData
    {
        int languageIndex = 0;
        int generationModeIndex = 0;
        int formantVowelIndex = 0;
        juce::String lyricsText;
        juce::String melodyPrompt;
        std::vector<PrakashOneAudioProcessor::MidiNoteEvent> notes;
    };

    MidiStudioIO() = default;
    ~MidiStudioIO() = default;

    // Import MIDI events from a standard .mid / .midi file into MidiNoteEvent list
    static bool importMidiFileToNotes (const juce::File& midiFile,
                                       std::vector<PrakashOneAudioProcessor::MidiNoteEvent>& outNotes,
                                       int defaultTrackIndex = 3,
                                       int fallbackChannel = 4,
                                       double maxBeats = 32.0)
    {
        outNotes.clear();
        if (!midiFile.existsAsFile())
            return false;

        juce::FileInputStream inputStream (midiFile);
        if (!inputStream.openedOk())
            return false;

        juce::MidiFile midiFileData;
        if (!midiFileData.readFrom (inputStream))
            return false;

        const short timeFormat = midiFileData.getTimeFormat();
        if (timeFormat <= 0)
            return false;

        const double ticksPerQuarter = static_cast<double> (timeFormat);
        const int numTracksInFile = midiFileData.getNumTracks();

        for (int trk = 0; trk < numTracksInFile; ++trk)
        {
            const auto* seq = midiFileData.getTrack (trk);
            if (seq == nullptr)
                continue;

            const int mappedTrack = juce::jlimit (0,
                                                  PrakashOneAudioProcessor::numTracks - 1,
                                                  (trk < PrakashOneAudioProcessor::numTracks) ? trk : defaultTrackIndex);

            for (int i = 0; i < seq->getNumEvents(); ++i)
            {
                const auto* holder = seq->getEventPointer (i);
                if (holder == nullptr)
                    continue;

                const auto& msg = holder->message;
                if (!msg.isNoteOn())
                    continue;

                const double startBeat = msg.getTimeStamp() / ticksPerQuarter;
                if (startBeat < 0.0 || startBeat >= maxBeats)
                    continue;

                double lengthBeats = 0.5;
                if (holder->noteOffObject != nullptr)
                {
                    const double endBeat = holder->noteOffObject->message.getTimeStamp() / ticksPerQuarter;
                    lengthBeats = juce::jlimit (0.125, 8.0, endBeat - startBeat);
                }

                const int ch = (msg.getChannel() >= 1 && msg.getChannel() <= 16)
                                   ? msg.getChannel()
                                   : juce::jlimit (1, 16, fallbackChannel);

                PrakashOneAudioProcessor::MidiNoteEvent ev;
                ev.trackIndex = mappedTrack;
                ev.midiChannel = ch;
                ev.noteNumber = juce::jlimit (12, 120, msg.getNoteNumber());
                ev.velocity = juce::jlimit (0.05f, 1.0f, msg.getFloatVelocity());
                ev.startBeat = startBeat;
                ev.lengthBeats = lengthBeats;
                outNotes.push_back (ev);
            }
        }

        return !outNotes.empty();
    }

    // Save studio lyrics, melody prompt, mode settings & notes to JSON file
    static bool saveStudioDataToFile (const juce::File& targetFile, const StudioSaveData& data)
    {
        auto* rootObj = new juce::DynamicObject();
        rootObj->setProperty ("languageIndex", data.languageIndex);
        rootObj->setProperty ("generationModeIndex", data.generationModeIndex);
        rootObj->setProperty ("formantVowelIndex", data.formantVowelIndex);
        rootObj->setProperty ("lyricsText", data.lyricsText);
        rootObj->setProperty ("melodyPrompt", data.melodyPrompt);

        juce::Array<juce::var> notesArray;
        for (const auto& n : data.notes)
        {
            auto* nObj = new juce::DynamicObject();
            nObj->setProperty ("trackIndex", n.trackIndex);
            nObj->setProperty ("midiChannel", n.midiChannel);
            nObj->setProperty ("noteNumber", n.noteNumber);
            nObj->setProperty ("velocity", n.velocity);
            nObj->setProperty ("startBeat", n.startBeat);
            nObj->setProperty ("lengthBeats", n.lengthBeats);
            notesArray.add (juce::var (nObj));
        }

        rootObj->setProperty ("notes", notesArray);

        const juce::String jsonText = juce::JSON::toString (juce::var (rootObj), true);
        return targetFile.replaceWithText (jsonText);
    }

    // Load studio data from JSON file
    static bool loadStudioDataFromFile (const juce::File& sourceFile, StudioSaveData& outData)
    {
        if (!sourceFile.existsAsFile())
            return false;

        const juce::var parsed = juce::JSON::parse (sourceFile.loadFileAsString());
        if (!parsed.isObject())
            return false;

        outData.languageIndex = static_cast<int> (parsed.getProperty ("languageIndex", 0));
        outData.generationModeIndex = static_cast<int> (parsed.getProperty ("generationModeIndex", 0));
        outData.formantVowelIndex = static_cast<int> (parsed.getProperty ("formantVowelIndex", 0));
        outData.lyricsText = parsed.getProperty ("lyricsText", "").toString();
        outData.melodyPrompt = parsed.getProperty ("melodyPrompt", "").toString();
        outData.notes.clear();

        const juce::var notesVar = parsed.getProperty ("notes", juce::var());
        if (notesVar.isArray())
        {
            const auto* arr = notesVar.getArray();
            for (int i = 0; i < arr->size(); ++i)
            {
                const auto& item = arr->getReference (i);
                if (!item.isObject())
                    continue;

                PrakashOneAudioProcessor::MidiNoteEvent ev;
                ev.trackIndex = juce::jlimit (0, PrakashOneAudioProcessor::numTracks - 1,
                                            static_cast<int> (item.getProperty ("trackIndex", 0)));
                ev.midiChannel = juce::jlimit (1, 16, static_cast<int> (item.getProperty ("midiChannel", 1)));
                ev.noteNumber = juce::jlimit (12, 120, static_cast<int> (item.getProperty ("noteNumber", 60)));
                ev.velocity = juce::jlimit (0.05f, 1.0f, static_cast<float> (item.getProperty ("velocity", 0.8f)));
                ev.startBeat = std::max (0.0, static_cast<double> (item.getProperty ("startBeat", 0.0)));
                ev.lengthBeats = juce::jlimit (0.125, 8.0, static_cast<double> (item.getProperty ("lengthBeats", 0.5)));
                outData.notes.push_back (ev);
            }
        }

        return true;
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiStudioIO)
};
