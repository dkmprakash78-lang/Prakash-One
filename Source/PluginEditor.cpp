#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PercussionEngine.h"
#include "AiMidiEngine.h"
#include "LyricsMelodyStudio.h"
#include "FormantGuideSynth.h"
#include "MidiStudioIO.h"
#include <cmath>
#include <algorithm>

PrakashOneAudioProcessorEditor::PrakashOneAudioProcessorEditor (PrakashOneAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      masterMonitorController (p)
{
    setSize (1180, 740);
    setResizable (true, true);
    setResizeLimits (760, 460, 2200, 1480);

    setupTopControls();
    setupAiBarControls();
    setupTrackPanelControls();
    setupPercussionControls();
    setupLyricsStudioControls();

    syncTrackUiFromProcessor();
    syncSelectedPadUiFromEngine();
    applyZoomFactor (100.0f);

    startTimerHz (30);
}

PrakashOneAudioProcessorEditor::~PrakashOneAudioProcessorEditor()
{
    stopTimer();
}

void PrakashOneAudioProcessorEditor::setupTopControls()
{
    zoomSlider.setRange (20.0, 200.0, 1.0);
    zoomSlider.setValue (100.0, juce::dontSendNotification);
    zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
    zoomSlider.onValueChange = [this]()
    {
        applyZoomFactor (static_cast<float> (zoomSlider.getValue()));
    };
    addAndMakeVisible (zoomSlider);

    zoomLabel.setText ("Zoom", juce::dontSendNotification);
    zoomLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    zoomLabel.setFont (juce::Font (12.0f, juce::Font::bold));
    addAndMakeVisible (zoomLabel);

    playButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15803d));
    playButton.onClick = [this]()
    {
        audioProcessor.playTransport();
    };
    addAndMakeVisible (playButton);

    pauseButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffb45309));
    pauseButton.onClick = [this]()
    {
        audioProcessor.pauseTransport();
    };
    addAndMakeVisible (pauseButton);

    masterMonitorController.attachToParent (*this);

    stopButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff991b1b));
    stopButton.onClick = [this]()
    {
        audioProcessor.stopTransport();
    };
    addAndMakeVisible (stopButton);

    lyricsTabButton.setClickingTogglesState (true);
    lyricsTabButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff312e81));
    lyricsTabButton.onClick = [this]()
    {
        showLyricsStudio = lyricsTabButton.getToggleState();
        resized();
        repaint();
    };
    addAndMakeVisible (lyricsTabButton);

    styleComboBox.addItemList (PrakashOneAudioProcessor::getStyleModeNames(), 1);
    styleComboBox.setSelectedId (static_cast<int> (audioProcessor.getCurrentStyleMode()) + 1, juce::dontSendNotification);
    styleComboBox.onChange = [this]()
    {
        const int idx = styleComboBox.getSelectedItemIndex();
        if (idx >= 0)
        {
            audioProcessor.setStyleMode (static_cast<PrakashOneAudioProcessor::StyleMode> (idx));
            audioProcessor.generatePatternForEnabledTracks (true);
            syncSelectedPadUiFromEngine();
            repaint();
        }
    };
    addAndMakeVisible (styleComboBox);

    auto configureSmallSlider = [this] (juce::Slider& slider, juce::Label& label, const juce::String& text,
                                       double minVal, double maxVal, double step, double initVal)
    {
        slider.setRange (minVal, maxVal, step);
        slider.setValue (initVal, juce::dontSendNotification);
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 18);
        addAndMakeVisible (slider);

        label.setText (text, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, juce::Colour (0xffe2e8f0));
        label.setFont (juce::Font (11.5f, juce::Font::bold));
        addAndMakeVisible (label);
    };

    configureSmallSlider (speedSlider, speedLabel, "Speed", 0.50, 2.00, 0.01, 1.00);
    configureSmallSlider (rhythmSlider, rhythmLabel, "Rhythm", 0.10, 1.00, 0.01, 0.65);
    configureSmallSlider (swingSlider, swingLabel, "Swing", 0.00, 0.75, 0.01, 0.15);

    speedAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "speedMult", speedSlider);
    rhythmAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "rhythmDensity", rhythmSlider);
    swingAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "swingAmount", swingSlider);

    rhythmSlider.onValueChange = [this]()
    {
        audioProcessor.generatePatternForEnabledTracks (true);
        repaint();
    };
    swingSlider.onValueChange = [this]()
    {
        audioProcessor.generatePatternForEnabledTracks (true);
        repaint();
    };
}

void PrakashOneAudioProcessorEditor::setupAiBarControls()
{
    aiProviderBox.addItemList (AiMidiEngine::getProviderNames(), 1);
    aiProviderBox.setSelectedId (static_cast<int> (audioProcessor.getAiMidiEngine().getProvider()) + 1,
                                   juce::dontSendNotification);
    aiProviderBox.onChange = [this]()
    {
        const int idx = aiProviderBox.getSelectedItemIndex();
        if (idx >= 0)
            audioProcessor.getAiMidiEngine().setProvider (static_cast<AiMidiEngine::Provider> (idx));
    };
    addAndMakeVisible (aiProviderBox);

    aiApiKeyEditor.setPasswordCharacter ('*');
    aiApiKeyEditor.setTextToShowWhenEmpty ("API Key / Ollama URL...", juce::Colours::grey);
    addAndMakeVisible (aiApiKeyEditor);

    aiPromptEditor.setMultiLine (false);
    aiPromptEditor.setReturnKeyStartsNewLine (false);
    aiPromptEditor.setTextToShowWhenEmpty ("Describe Sambalpuri / Raga / Groove / Melody prompt for AI MIDI...", juce::Colours::lightgrey);
    addAndMakeVisible (aiPromptEditor);

    runAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2563eb));
    runAiButton.onClick = [this]()
    {
        auto& engine = audioProcessor.getAiMidiEngine();
        const int provIdx = std::max (0, aiProviderBox.getSelectedItemIndex());
        engine.setProvider (static_cast<AiMidiEngine::Provider> (provIdx));
        engine.setApiKeyOrEndpoint (aiApiKeyEditor.getText().trim());

        const juce::String promptText = aiPromptEditor.getText().trim();
        engine.requestAiMidiGeneration (promptText.isEmpty() ? "Sambalpuri Dalkhai groove with flute lead" : promptText);
    };
    addAndMakeVisible (runAiButton);

    pushAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0d9488));
    pushAiButton.onClick = [this]()
    {
        audioProcessor.pushStagedAiNotesToActiveTracks();
        aiStatusLabel.setText ("AI Staged Notes Pushed (AI-OFF tracks protected)", juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible (pushAiButton);

    aiStatusLabel.setText ("AI Ready", juce::dontSendNotification);
    aiStatusLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    aiStatusLabel.setFont (juce::Font (12.0f, juce::Font::bold));
    addAndMakeVisible (aiStatusLabel);
}

void PrakashOneAudioProcessorEditor::setupTrackPanelControls()
{
    const juce::StringArray presets = PrakashOneAudioProcessor::getInstrumentPresetNames();

    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        auto& row = trackRows[static_cast<size_t> (t)];

        row.instrumentBox.addItemList (presets, 1);
        row.instrumentBox.onChange = [this, t]()
        {
            const juce::String chosen = trackRows[static_cast<size_t> (t)].instrumentBox.getText();
            if (chosen.isNotEmpty())
                audioProcessor.setTrackInstrumentPreset (t, chosen);
        };
        addAndMakeVisible (row.instrumentBox);

        for (int ch = 1; ch <= 16; ++ch)
            row.channelBox.addItem ("Ch " + juce::String (ch), ch);

        row.channelBox.onChange = [this, t]()
        {
            const int selectedId = trackRows[static_cast<size_t> (t)].channelBox.getSelectedId();
            if (selectedId >= 1 && selectedId <= 16)
                audioProcessor.setTrackMidiChannel (t, selectedId);
        };
        addAndMakeVisible (row.channelBox);

        row.aiToggle.setClickingTogglesState (true);
        row.aiToggle.onClick = [this, t]()
        {
            const bool isOn = trackRows[static_cast<size_t> (t)].aiToggle.getToggleState();
            audioProcessor.setTrackAiEnabled (t, isOn);
            repaint();
        };
        addAndMakeVisible (row.aiToggle);

        row.muteBtn.setClickingTogglesState (true);
        row.muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffdc2626));
        row.muteBtn.onClick = [this, t]()
        {
            audioProcessor.setTrackMuted (t, trackRows[static_cast<size_t> (t)].muteBtn.getToggleState());
        };
        addAndMakeVisible (row.muteBtn);

        row.soloBtn.setClickingTogglesState (true);
        row.soloBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd97706));
        row.soloBtn.onClick = [this, t]()
        {
            audioProcessor.setTrackSolo (t, trackRows[static_cast<size_t> (t)].soloBtn.getToggleState());
        };
        addAndMakeVisible (row.soloBtn);
    }
}

void PrakashOneAudioProcessorEditor::setupPercussionControls()
{
    auto setupPadSlider = [this] (juce::Slider& slider, juce::Label& label, const juce::String& name,
                                  double minVal, double maxVal, double step, double initVal)
    {
        slider.setRange (minVal, maxVal, step);
        slider.setValue (initVal, juce::dontSendNotification);
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
        addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, juce::Colour (0xfff8fafc));
        label.setFont (juce::Font (11.5f, juce::Font::bold));
        addAndMakeVisible (label);
    };

    setupPadSlider (padPitchSlider, padPitchLabel, "Sur Pitch", -24.0, 24.0, 1.0, 0.0);
    setupPadSlider (padTuneSlider, padTuneLabel, "Sur Tune", -100.0, 100.0, 1.0, 0.0);
    setupPadSlider (padRhythmSlider, padRhythmLabel, "Taal Dens", 0.0, 1.0, 0.01, 0.70);
    setupPadSlider (padSwingSlider, padSwingLabel, "Taal Swing", 0.0, 0.75, 0.01, 0.15);
    setupPadSlider (padGainSlider, padGainLabel, "Pad Gain", 0.0, 1.25, 0.01, 0.85);

    padPitchSlider.onValueChange = [this]()
    {
        audioProcessor.getPercussionEngine().setPadPitchSemitones (selectedPadIndex, static_cast<float> (padPitchSlider.getValue()));
    };

    padTuneSlider.onValueChange = [this]()
    {
        audioProcessor.getPercussionEngine().setPadFineTuneCents (selectedPadIndex, static_cast<float> (padTuneSlider.getValue()));
    };

    padRhythmSlider.onValueChange = [this]()
    {
        audioProcessor.getPercussionEngine().setPadRhythmDensity (selectedPadIndex, static_cast<float> (padRhythmSlider.getValue()));
    };

    padSwingSlider.onValueChange = [this]()
    {
        audioProcessor.getPercussionEngine().setPadSwing (selectedPadIndex, static_cast<float> (padSwingSlider.getValue()));
    };

    padGainSlider.onValueChange = [this]()
    {
        audioProcessor.getPercussionEngine().setPadGain (selectedPadIndex, static_cast<float> (padGainSlider.getValue()));
    };

    loadSampleButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff4f46e5));
    loadSampleButton.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Select WAV / AIFF / FLAC Percussion Sample for Pad " + juce::String (selectedPadIndex + 1),
            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.wav;*.aif;*.aiff;*.flac;*.ogg");

        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            const juce::File chosen = fc.getResult();
            if (chosen.existsAsFile())
            {
                audioProcessor.getPercussionEngine().loadSampleForPad (selectedPadIndex, chosen);
                audioProcessor.getPercussionEngine().triggerPadPreview (selectedPadIndex, 0.9f);
                repaint();
            }
        });
    };
    addAndMakeVisible (loadSampleButton);

    onlineAiToggle.setClickingTogglesState (true);
    addAndMakeVisible (onlineAiToggle);
    onlineAiAttachment = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "onlineAiEnabled", onlineAiToggle);
}

void PrakashOneAudioProcessorEditor::setupLyricsStudioControls()
{
    studioLangBox.addItemList (LyricsMelodyStudio::getLanguageNames(), 1);
    studioLangBox.setSelectedId (1, juce::dontSendNotification);
    studioLangBox.onChange = [this]()
    {
        const int idx = std::max (0, studioLangBox.getSelectedItemIndex());
        audioProcessor.getLyricsMelodyStudio().setLanguage (static_cast<LyricsMelodyStudio::LanguageMode> (idx));
    };
    addAndMakeVisible (studioLangBox);

    studioGenModeBox.addItemList (LyricsMelodyStudio::getGenerationModeNames(), 1);
    studioGenModeBox.setSelectedId (1, juce::dontSendNotification);
    studioGenModeBox.onChange = [this]()
    {
        const int idx = std::max (0, studioGenModeBox.getSelectedItemIndex());
        audioProcessor.getLyricsMelodyStudio().setGenerationMode (static_cast<LyricsMelodyStudio::GenerationMode> (idx));
    };
    addAndMakeVisible (studioGenModeBox);

    studioPromptEditor.setMultiLine (false);
    studioPromptEditor.setReturnKeyStartsNewLine (false);
    studioPromptEditor.setTextToShowWhenEmpty ("Melody mood / raga / taala prompt...", juce::Colours::lightgrey);
    studioPromptEditor.onTextChange = [this]()
    {
        audioProcessor.getLyricsMelodyStudio().setMelodyPrompt (studioPromptEditor.getText());
    };
    addAndMakeVisible (studioPromptEditor);

    studioLyricsEditor.setMultiLine (true);
    studioLyricsEditor.setReturnKeyStartsNewLine (true);
    studioLyricsEditor.setTextToShowWhenEmpty ("Enter Odia / Hindi / English lyrics here...", juce::Colours::lightgrey);
    studioLyricsEditor.onTextChange = [this]()
    {
        audioProcessor.getLyricsMelodyStudio().setLyricsText (studioLyricsEditor.getText());
    };
    addAndMakeVisible (studioLyricsEditor);

    formantOooButton.setClickingTogglesState (true);
    formantOooButton.setToggleState (true, juce::dontSendNotification);
    formantOooButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff0284c7));
    formantOooButton.onClick = [this]()
    {
        formantOooButton.setToggleState (true, juce::dontSendNotification);
        formantAaaButton.setToggleState (false, juce::dontSendNotification);
        audioProcessor.getFormantGuideSynth().setVowel (FormantGuideSynth::VowelFormant::Ooo);
        audioProcessor.getFormantGuideSynth().triggerNote (64, 0.85f);
        studioStatusLabel.setText ("Formant Guide: Ooo", juce::dontSendNotification);
    };
    addAndMakeVisible (formantOooButton);

    formantAaaButton.setClickingTogglesState (true);
    formantAaaButton.setToggleState (false, juce::dontSendNotification);
    formantAaaButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffea580c));
    formantAaaButton.onClick = [this]()
    {
        formantAaaButton.setToggleState (true, juce::dontSendNotification);
        formantOooButton.setToggleState (false, juce::dontSendNotification);
        audioProcessor.getFormantGuideSynth().setVowel (FormantGuideSynth::VowelFormant::Aaa);
        audioProcessor.getFormantGuideSynth().triggerNote (67, 0.85f);
        studioStatusLabel.setText ("Formant Guide: Aaa", juce::dontSendNotification);
    };
    addAndMakeVisible (formantAaaButton);

    generateMelodyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff16a34a));
    generateMelodyButton.onClick = [this]()
    {
        auto& studioRef = audioProcessor.getLyricsMelodyStudio();
        studioRef.setLyricsText (studioLyricsEditor.getText());
        studioRef.setMelodyPrompt (studioPromptEditor.getText());

        const int targetTrack = 3;
        const int midiCh = audioProcessor.getTrackConfig (targetTrack).midiChannel;
        const double maxPatternBeats = static_cast<double> (audioProcessor.getPatternLengthBeats());
        std::vector<PrakashOneAudioProcessor::MidiNoteEvent> generatedNotes =
            studioRef.generateMelodyNotes (targetTrack, midiCh, 60, maxPatternBeats);

        audioProcessor.replaceNotesForTrack (targetTrack, generatedNotes);

        if (!generatedNotes.empty())
            audioProcessor.getFormantGuideSynth().triggerNote (generatedNotes.front().noteNumber, 0.85f);

        studioStatusLabel.setText ("Generated " + juce::String (static_cast<int> (generatedNotes.size())) + " melody notes",
                                   juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible (generateMelodyButton);

    importMidiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2563eb));
    importMidiButton.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Import MIDI File (.mid / .midi)",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.mid;*.midi");

        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            const juce::File chosen = fc.getResult();
            if (chosen.existsAsFile())
            {
                std::vector<PrakashOneAudioProcessor::MidiNoteEvent> imported;
                if (MidiStudioIO::importMidiFileToNotes (chosen, imported, 3, 4, 16.0))
                {
                    audioProcessor.applyImportedMidiNotes (imported);
                    studioStatusLabel.setText ("Imported " + juce::String (static_cast<int> (imported.size())) + " MIDI notes",
                                               juce::dontSendNotification);
                    repaint();
                }
                else
                {
                    studioStatusLabel.setText ("Failed to read MIDI file", juce::dontSendNotification);
                }
            }
        });
    };
    addAndMakeVisible (importMidiButton);

    saveStudioButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff9333ea));
    saveStudioButton.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Save Lyrics & Melody Studio Session (.json)",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("PrakashOneStudio.json"),
            "*.json");

        auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            const juce::File target = fc.getResult();
            if (target != juce::File())
            {
                MidiStudioIO::StudioSaveData saveData;
                saveData.languageIndex = std::max (0, studioLangBox.getSelectedItemIndex());
                saveData.generationModeIndex = std::max (0, studioGenModeBox.getSelectedItemIndex());
                saveData.formantVowelIndex = (audioProcessor.getFormantGuideSynth().getVowel() == FormantGuideSynth::VowelFormant::Aaa) ? 1 : 0;
                saveData.lyricsText = studioLyricsEditor.getText();
                saveData.melodyPrompt = studioPromptEditor.getText();
                saveData.notes = audioProcessor.getActiveNotesSnapshot();

                if (MidiStudioIO::saveStudioDataToFile (target, saveData))
                    studioStatusLabel.setText ("Saved: " + target.getFileName(), juce::dontSendNotification);
                else
                    studioStatusLabel.setText ("Save failed", juce::dontSendNotification);
            }
        });
    };
    addAndMakeVisible (saveStudioButton);

    studioStatusLabel.setText ("Studio Ready", juce::dontSendNotification);
    studioStatusLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    studioStatusLabel.setFont (juce::Font (12.0f, juce::Font::bold));
    addAndMakeVisible (studioStatusLabel);

    const bool vis = showLyricsStudio;
    studioLangBox.setVisible (vis);
    studioGenModeBox.setVisible (vis);
    studioPromptEditor.setVisible (vis);
    studioLyricsEditor.setVisible (vis);
    formantOooButton.setVisible (vis);
    formantAaaButton.setVisible (vis);
    generateMelodyButton.setVisible (vis);
    importMidiButton.setVisible (vis);
    saveStudioButton.setVisible (vis);
    studioStatusLabel.setVisible (vis);
}

void PrakashOneAudioProcessorEditor::applyZoomFactor (float newZoomPercent)
{
    zoomPercent = juce::jlimit (20.0f, 200.0f, newZoomPercent);
    const float scale = zoomPercent / 100.0f;

    const int targetW = juce::jlimit (760, 2200, static_cast<int> (std::round (1180.0f * scale)));
    const int targetH = juce::jlimit (460, 1480, static_cast<int> (std::round (740.0f * scale)));

    if (getWidth() != targetW || getHeight() != targetH)
        setSize (targetW, targetH);
    else
        resized();
}

void PrakashOneAudioProcessorEditor::syncTrackUiFromProcessor()
{
    const juce::StringArray presets = PrakashOneAudioProcessor::getInstrumentPresetNames();

    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        const auto cfg = audioProcessor.getTrackConfig (t);
        auto& row = trackRows[static_cast<size_t> (t)];

        int presetIdx = presets.indexOf (cfg.instrumentPreset);
        if (presetIdx < 0)
            presetIdx = 0;
        row.instrumentBox.setSelectedItemIndex (presetIdx, juce::dontSendNotification);
        row.channelBox.setSelectedId (juce::jlimit (1, 16, cfg.midiChannel), juce::dontSendNotification);
        row.aiToggle.setToggleState (cfg.aiEnabled, juce::dontSendNotification);
        row.muteBtn.setToggleState (cfg.muted, juce::dontSendNotification);
        row.soloBtn.setToggleState (cfg.solo, juce::dontSendNotification);
    }
}

void PrakashOneAudioProcessorEditor::syncSelectedPadUiFromEngine()
{
    const auto padCfg = audioProcessor.getPercussionEngine().getPadConfig (selectedPadIndex);
    padPitchSlider.setValue (padCfg.pitchSemitones, juce::dontSendNotification);
    padTuneSlider.setValue (padCfg.fineTuneCents, juce::dontSendNotification);
    padRhythmSlider.setValue (padCfg.rhythmDensity, juce::dontSendNotification);
    padSwingSlider.setValue (padCfg.swingAmount, juce::dontSendNotification);
    padGainSlider.setValue (padCfg.gain, juce::dontSendNotification);
}

int PrakashOneAudioProcessorEditor::hitTestPercussionPad (int x, int y) const
{
    if (!padGridBounds.contains (x, y))
        return -1;

    constexpr int cols = 8;
    constexpr int rows = 5;
    const int cellW = padGridBounds.getWidth() / cols;
    const int cellH = padGridBounds.getHeight() / rows;
    if (cellW <= 0 || cellH <= 0)
        return -1;

    const int col = juce::jlimit (0, cols - 1, (x - padGridBounds.getX()) / cellW);
    const int row = juce::jlimit (0, rows - 1, (y - padGridBounds.getY()) / cellH);
    const int idx = row * cols + col;
    return (idx >= 0 && idx < PercussionEngine::numPads) ? idx : -1;
}

void PrakashOneAudioProcessorEditor::updateAiBarAnimationVisuals()
{
    auto& aiEngine = audioProcessor.getAiMidiEngine();
    aiEngine.tickAnimation (1.0f / 30.0f);

    const auto state = aiEngine.getStatusState();
    const float phase = aiEngine.getAnimationPhase();
    const float pulse = 0.5f + 0.5f * std::sin (phase * juce::MathConstants<float>::twoPi);

    if (state == AiMidiEngine::StatusState::Working)
    {
        currentAiBarColour = juce::Colour (0xff1d4ed8).interpolatedWith (juce::Colour (0xff0ea5e9), pulse);
        currentAiBorderColour = juce::Colour (0xff38bdf8);
    }
    else if (state == AiMidiEngine::StatusState::StagedReady)
    {
        currentAiBarColour = juce::Colour (0xff0f766e).interpolatedWith (juce::Colour (0xff10b981), pulse * 0.6f);
        currentAiBorderColour = juce::Colour (0xff34d399);
    }
    else if (state == AiMidiEngine::StatusState::Error)
    {
        currentAiBarColour = juce::Colour (0xff991b1b).interpolatedWith (juce::Colour (0xffef4444), pulse * 0.5f);
        currentAiBorderColour = juce::Colour (0xfff87171);
    }
    else
    {
        currentAiBarColour = juce::Colour (0xff1e293b);
        currentAiBorderColour = juce::Colour (0xff475569);
    }

    aiStatusLabel.setText (aiEngine.getStatusMessage(), juce::dontSendNotification);
}

void PrakashOneAudioProcessorEditor::timerCallback()
{
    updateAiBarAnimationVisuals();
    masterMonitorController.syncFromProcessor();
    repaint();
}

bool PrakashOneAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (file.hasFileExtension ("wav;aif;aiff;flac;ogg;mid;midi;json"))
            return true;
    }
    return false;
}

void PrakashOneAudioProcessorEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (!file.existsAsFile())
            continue;

        if (file.hasFileExtension ("mid;midi"))
        {
            std::vector<PrakashOneAudioProcessor::MidiNoteEvent> imported;
            if (MidiStudioIO::importMidiFileToNotes (file, imported, 3, 4, 16.0))
            {
                audioProcessor.applyImportedMidiNotes (imported);
                studioStatusLabel.setText ("Dropped MIDI: " + file.getFileName(), juce::dontSendNotification);
            }
            repaint();
            return;
        }

        if (file.hasFileExtension ("json"))
        {
            MidiStudioIO::StudioSaveData loaded;
            if (MidiStudioIO::loadStudioDataFromFile (file, loaded))
            {
                studioLangBox.setSelectedItemIndex (loaded.languageIndex, juce::dontSendNotification);
                studioGenModeBox.setSelectedItemIndex (loaded.generationModeIndex, juce::dontSendNotification);
                studioLyricsEditor.setText (loaded.lyricsText, juce::dontSendNotification);
                studioPromptEditor.setText (loaded.melodyPrompt, juce::dontSendNotification);
                audioProcessor.getLyricsMelodyStudio().setLanguage (static_cast<LyricsMelodyStudio::LanguageMode> (loaded.languageIndex));
                audioProcessor.getLyricsMelodyStudio().setGenerationMode (static_cast<LyricsMelodyStudio::GenerationMode> (loaded.generationModeIndex));
                audioProcessor.getLyricsMelodyStudio().setLyricsText (loaded.lyricsText);
                audioProcessor.getLyricsMelodyStudio().setMelodyPrompt (loaded.melodyPrompt);
                audioProcessor.applyImportedMidiNotes (loaded.notes);
                studioStatusLabel.setText ("Loaded Session: " + file.getFile
