#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <algorithm>

class FormantGuideSynth
{
public:
    enum class VowelFormant
    {
        Ooo = 0,
        Aaa
    };

    FormantGuideSynth() = default;
    ~FormantGuideSynth() = default;

    void prepare (double sampleRate)
    {
        currentSampleRate = (sampleRate > 0.0) ? sampleRate : 44100.0;
        reset();
    }

    void reset()
    {
        phase = 0.0;
        f1Low = f1Band = 0.0f;
        f2Low = f2Band = 0.0f;
    }

    void setVowel (VowelFormant newVowel) noexcept { vowel.store (newVowel); }
    VowelFormant getVowel() const noexcept { return vowel.load(); }

    void setGuideLevel (float newLevel) noexcept { guideLevel.store (juce::jlimit (0.0f, 1.0f, newLevel)); }
    float getGuideLevel() const noexcept { return guideLevel.load(); }

    void triggerNote (int midiNoteNumber, float velocity = 0.8f) noexcept
    {
        currentMidiNote.store (juce::jlimit (24, 108, midiNoteNumber));
        noteVelocity.store (juce::jlimit (0.0f, 1.0f, velocity));
        envLevel.store (1.0f);
    }

    void releaseNote() noexcept
    {
        envLevel.store (0.0f);
    }

    void renderBlock (juce::AudioBuffer<float>& outputBuffer, int numSamples, float masterGain = 0.75f)
    {
        if (numSamples <= 0 || outputBuffer.getNumChannels() <= 0)
            return;

        const float env = envLevel.load();
        const float level = guideLevel.load();
        if (env <= 0.0005f || level <= 0.0005f)
            return;

        const int note = currentMidiNote.load();
        const double freq = 440.0 * std::pow (2.0, (static_cast<double> (note) - 69.0) / 12.0);
        const double phaseInc = (juce::MathConstants<double>::twoPi * freq) / currentSampleRate;

        // Formant center frequencies (Hz) for "Ooo" vs "Aaa"
        const VowelFormant activeVowel = vowel.load();
        const float f1Freq = (activeVowel == VowelFormant::Ooo) ? 320.0f : 760.0f;
        const float f2Freq = (activeVowel == VowelFormant::Ooo) ? 800.0f : 1220.0f;

        const float g1 = std::min (0.45f, static_cast<float> (juce::MathConstants<double>::twoPi * f1Freq / currentSampleRate));
        const float g2 = std::min (0.45f, static_cast<float> (juce::MathConstants<double>::twoPi * f2Freq / currentSampleRate));
        const float qRes = 0.22f;

        const float amp = env * noteVelocity.load() * level * masterGain * 0.22f;
        const int numChans = outputBuffer.getNumChannels();

        for (int i = 0; i < numSamples; ++i)
        {
            // Rich harmonic saw/triangle source for formant shaping
            const float normPhase = static_cast<float> (phase / juce::MathConstants<double>::twoPi);
            const float sawLike = (2.0f * normPhase - 1.0f) * 0.65f
                                + std::sin (static_cast<float> (phase)) * 0.35f;

            // Formant 1 bandpass/svf
            const float hp1 = sawLike - f1Low - qRes * f1Band;
            f1Band += g1 * hp1;
            f1Low += g1 * f1Band;

            // Formant 2 bandpass/svf
            const float hp2 = sawLike - f2Low - qRes * f2Band;
            f2Band += g2 * hp2;
            f2Low += g2 * f2Band;

            const float formantOut = (f1Band * 1.35f + f2Band * 0.95f) * amp;

            for (int ch = 0; ch < numChans; ++ch)
                outputBuffer.addSample (ch, i, formantOut);

            phase += phaseInc;
            if (phase >= juce::MathConstants<double>::twoPi)
                phase -= juce::MathConstants<double>::twoPi;
        }

        // Gentle decay so guide note settles smoothly
        envLevel.store (std::max (0.0f, env - static_cast<float> (numSamples) / static_cast<float> (currentSampleRate * 0.65)));
    }

private:
    double currentSampleRate = 44100.0;
    double phase = 0.0;
    float f1Low = 0.0f, f1Band = 0.0f;
    float f2Low = 0.0f, f2Band = 0.0f;

    std::atomic<VowelFormant> vowel { VowelFormant::Ooo };
    std::atomic<float> guideLevel { 0.65f };
    std::atomic<int> currentMidiNote { 60 };
    std::atomic<float> noteVelocity { 0.8f };
    std::atomic<float> envLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FormantGuideSynth)
};
