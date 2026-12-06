#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

PrakashOneAudioProcessorEditor::PrakashOneAudioProcessorEditor (PrakashOneAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p)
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
    zoomLabel.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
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
        label.setFont (juce::Font (juce::FontOptions (11.5f).withStyle ("Bold")));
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
    auto& engine = audioProcessor.getAiMidiEngine();

    aiProviderBox.addItemList (AiMidiEngine::getProviderNames(), 1);
    aiProviderBox.setSelectedId (static_cast<int> (engine.getProvider()) + 1, juce::dontSendNotification);
    aiProviderBox.onChange = [this]()
    {
        const int idx = aiProviderBox.getSelectedItemIndex();
        if (idx >= 0)
            audioProcessor.getAiMidiEngine().setProvider (static_cast<AiMidiEngine::AiProvider> (idx));
    };
    addAndMakeVisible (aiProviderBox);

    aiApiKeyEditor.setPasswordCharacter ('*');
    aiApiKeyEditor.setTextToShowWhenEmpty ("API Key / Ollama URL...", juce::Colours::grey);
    aiApiKeyEditor.setText (engine.getApiKey(), juce::dontSendNotification);
    addAndMakeVisible (aiApiKeyEditor);

    aiPromptEditor.setMultiLine (false);
    aiPromptEditor.setReturnKeyStartsNewLine (false);
    aiPromptEditor.setTextToShowWhenEmpty ("Describe Sambalpuri / Raga / Groove / Melody prompt for AI MIDI...", juce::Colours::lightgrey);
    aiPromptEditor.setText (engine.getPromptText(), juce::dontSendNotification);
    addAndMakeVisible (aiPromptEditor);

    runAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2563eb));
    runAiButton.onClick = [this]()
    {
        auto& ai = audioProcessor.getAiMidiEngine();
        const int provIdx = std::max (0, aiProviderBox.getSelectedItemIndex());
        ai.setProvider (static_cast<AiMidiEngine::AiProvider> (provIdx));
        ai.setApiKey (aiApiKeyEditor.getText().trim());

        const juce::String promptText = aiPromptEditor.getText().trim();
        ai.setPromptText (promptText.isEmpty() ? "Sambalpuri Dalkhai groove with flute lead" : promptText);
        ai.runAiGeneration();
        repaint();
    };
    addAndMakeVisible (runAiButton);

    pushAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0d9488));
    pushAiButton.onClick = [this]()
    {
        audioProcessor.getAiMidiEngine().pushStagedAiToTracks();
        aiStatusLabel.setText ("AI Staged Notes Pushed (AI-OFF tracks protected)", juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible (pushAiButton);

    aiStatusLabel.setText ("AI Ready", juce::dontSendNotification);
    aiStatusLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    aiStatusLabel.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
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
        label.setFont (juce::Font (juce::FontOptions (11.5f).withStyle ("Bold")));
        addAndMakeVisible (label);
    };

    setupPadSlider (padPitchSlider, padPitchLabel, "Sur Pitch", -24.0, 24.0, 1.0, 0.0);
    setupPadSlider (padTuneSlider, padTuneLabel, "Sur Tune", -100.0, 100.0, 1.0, 0.0);
    setupPadSlider (padRhythmSlider, padRhythmLabel, "Taal Dens", 0.0, 1.0, 0.01, 0.70);
    setupPadSlider (padSwingSlider, padSwingLabel, "Taal Swing", 0.0, 0.75, 0.01, 0.15);
    setupPadSlider (padGainSlider, padGainLabel, "Pad Gain", 0.0, 1.0, 0.01, 0.85);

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
        audioProcessor.getPercussionEngine().setPadSwingAmount (selectedPadIndex, static_cast<float> (padSwingSlider.getValue()));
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
                audioProcessor.getPercussionEngine().loadSampleFromFile (selectedPadIndex, chosen);
                audioProcessor.getPercussionEngine().triggerPadPreview (selectedPadIndex, 0.9f);
                syncSelectedPadUiFromEngine();
                repaint();
            }
        });
    };
    addAndMakeVisible (loadSampleButton);

    onlineAiToggle.setClickingTogglesState (true);
    addAndMakeVisible (onlineAiToggle);
    onlineAiAttachment = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "onlineAiEnabled", onlineAiToggle);
}

void PrakashOneAudioProcessorEditor::handleGenerateMelodyClick()
{
    auto& studio = audioProcessor.getLyricsMelodyStudio();
    studio.setLyricsText (studioLyricsEditor.getText());
    studio.setMelodyPrompt (studioPromptEditor.getText());

    const int targetTrack = 3;
    const int midiCh = audioProcessor.getTrackConfig (targetTrack).midiChannel;
    const double maxPatternBeats = static_cast<double> (audioProcessor.getPatternLengthBeats());
    auto generated = studio.generateMelodyNotes (targetTrack, midiCh, 60, maxPatternBeats);

    audioProcessor.replaceNotesForTrack (targetTrack, generated);

    if (!generated.empty())
        audioProcessor.getFormantGuideSynth().triggerNote (generated.front().noteNumber, 0.85f);

    studioStatusLabel.setText ("Generated " + juce::String (static_cast<int> (generated.size())) + " melody notes",
                               juce::dontSendNotification);
    repaint();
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
    generateMelodyButton.onClick = [this]() { handleGenerateMelodyClick(); };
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
    studioStatusLabel.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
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
    const auto slot = audioProcessor.getPercussionEngine().getPadSlotSnapshot (selectedPadIndex);
    padPitchSlider.setValue (slot.pitchSemitones, juce::dontSendNotification);
    padTuneSlider.setValue (slot.fineTuneCents, juce::dontSendNotification);
    padRhythmSlider.setValue (slot.rhythmDensity, juce::dontSendNotification);
    padSwingSlider.setValue (slot.swingAmount, juce::dontSendNotification);
    padGainSlider.setValue (slot.gain, juce::dontSendNotification);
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
    aiEngine.advanceAnimation (1.0f / 30.0f);

    const auto visState = aiEngine.getVisualBarState();
    const float pulse = 0.5f + 0.5f * std::sin (visState.animationPhase * juce::MathConstants<float>::twoPi);

    if (visState.status == AiMidiEngine::RequestStatus::Running)
    {
        currentAiBarColour = juce::Colour (0xff1d4ed8).interpolatedWith (juce::Colour (0xff0ea5e9), pulse);
        currentAiBorderColour = juce::Colour (0xff38bdf8);
    }
    else if (visState.outcome == AiMidiEngine::GenerationOutcome::GeneratedByAi)
    {
        currentAiBarColour = juce::Colour (0xff15803d).interpolatedWith (juce::Colour (0xff22c55e), pulse * 0.45f);
        currentAiBorderColour = juce::Colour (0xff4ade80);
    }
    else if (visState.outcome == AiMidiEngine::GenerationOutcome::NotGeneratedByAi
             || visState.status == AiMidiEngine::RequestStatus::Failed)
    {
        currentAiBarColour = juce::Colour (0xff991b1b).interpolatedWith (juce::Colour (0xffef4444), pulse * 0.45f);
        currentAiBorderColour = juce::Colour (0xfff87171);
    }
    else
    {
        currentAiBarColour = juce::Colour (0xff1e293b);
        currentAiBorderColour = juce::Colour (0xff475569);
    }

    if (visState.statusMessage.isNotEmpty())
        aiStatusLabel.setText (visState.statusMessage, juce::dontSendNotification);
}

void PrakashOneAudioProcessorEditor::timerCallback()
{
    updateAiBarAnimationVisuals();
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
                studioStatusLabel.setText ("Loaded Session: " + file.getFileName(), juce::dontSendNotification);
            }
            repaint();
            return;
        }

        const int hitPad = hitTestPercussionPad (x, y);
        const int targetPad = (hitPad >= 0) ? hitPad : selectedPadIndex;
        audioProcessor.getPercussionEngine().loadSampleFromFile (targetPad, file);
        selectedPadIndex = targetPad;
        syncSelectedPadUiFromEngine();
        repaint();
        return;
    }
}

void PrakashOneAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b1120));

    auto bounds = getLocalBounds();
    const int topBarH = 44;
    const int aiBarH = 38;
    const int percH = juce::jlimit (150, 230, bounds.getHeight() / 4);

    auto topArea = bounds.removeFromTop (topBarH);
    auto aiArea = bounds.removeFromTop (aiBarH);
    auto percArea = bounds.removeFromBottom (percH);

    const int trackPanelW = juce::jlimit (250, 340, bounds.getWidth() / 4);
    auto trackArea = bounds.removeFromLeft (trackPanelW);
    auto pianoArea = bounds;

    drawTopHeader (g, topArea);
    drawAiSearchBarArea (g, aiArea);
    drawTrackPanelBackground (g, trackArea);
    drawPianoRollArea (g, pianoArea);
    drawPercussionRackArea (g, percArea);

    if (showLyricsStudio)
    {
        auto studioArea = getLocalBounds().reduced (60, 56);
        studioArea.removeFromTop (44);
        studioArea.removeFromBottom (140);
        drawLyricsStudioOverlay (g, studioArea);
    }
}

void PrakashOneAudioProcessorEditor::drawTopHeader (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff111827));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff1f2937));
    g.drawHorizontalLine (area.getBottom() - 1, static_cast<float> (area.getX()), static_cast<float> (area.getRight()));

    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (15.0f).withStyle ("Bold")));
    g.drawText ("Prakash One", area.getX() + 10, area.getY(), 115, area.getHeight(), juce::Justification::centredLeft);
}

void PrakashOneAudioProcessorEditor::drawAiSearchBarArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    auto barRect = area.reduced (8, 4).toFloat();
    g.setColour (currentAiBarColour);
    g.fillRoundedRectangle (barRect, 6.0f);

    g.setColour (currentAiBorderColour);
    g.drawRoundedRectangle (barRect, 6.0f, 1.5f);
}

void PrakashOneAudioProcessorEditor::drawTrackPanelBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff0f172a));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff1e293b));
    g.drawVerticalLine (area.getRight() - 1, static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));

    const int rowH = std::max (24, area.getHeight() / PrakashOneAudioProcessor::numTracks);
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        const int y = area.getY() + t * rowH;
        auto rowRect = juce::Rectangle<int> (area.getX(), y, area.getWidth() - 1, rowH);

        g.setColour ((t % 2 == 0) ? juce::Colour (0xff131c31) : juce::Colour (0xff0f172a));
        g.fillRect (rowRect);

        const bool aiOn = audioProcessor.isTrackAiEnabled (t);
        g.setColour (aiOn ? juce::Colour (0xff22c55e) : juce::Colour (0xffef4444));
        g.fillEllipse (static_cast<float> (rowRect.getX() + 6), static_cast<float> (rowRect.getCentreY() - 4), 8.0f, 8.0f);

        const auto cfg = audioProcessor.getTrackConfig (t);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (11.5f).withStyle ("Bold")));
        g.drawText (juce::String (t + 1) + ". " + cfg.name,
                    rowRect.getX() + 18, rowRect.getY() + 2, 92, 16, juce::Justification::centredLeft);

        g.setColour (juce::Colour (0xff94a3b8));
        g.drawHorizontalLine (rowRect.getBottom() - 1, static_cast<float> (rowRect.getX()), static_cast<float> (rowRect.getRight()));
    }
}

void PrakashOneAudioProcessorEditor::drawPianoRollArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    pianoRollBounds = area;
    g.setColour (juce::Colour (0xff090d16));
    g.fillRect (area);

    const int numTracks = PrakashOneAudioProcessor::numTracks;
    const int totalBeats = std::max (1, audioProcessor.getPatternLengthBeats());
    const float laneH = static_cast<float> (area.getHeight()) / static_cast<float> (numTracks);
    const float beatW = static_cast<float> (area.getWidth()) / static_cast<float> (totalBeats);

    for (int b = 0; b <= totalBeats; ++b)
    {
        const float x = static_cast<float> (area.getX()) + static_cast<float> (b) * beatW;
        g.setColour ((b % 4 == 0) ? juce::Colour (0xff334155) : juce::Colour (0xff1e293b));
        g.drawVerticalLine (static_cast<int> (std::round (x)), static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
    }

    for (int t = 0; t < numTracks; ++t)
    {
        const float y = static_cast<float> (area.getY()) + static_cast<float> (t) * laneH;
        g.setColour (juce::Colour (0xff1e293b));
        g.drawHorizontalLine (static_cast<int> (std::round (y)), static_cast<float> (area.getX()), static_cast<float> (area.getRight()));
    }

    const auto activeNotes = audioProcessor.getActiveNotesSnapshot();
    for (const auto& n : activeNotes)
    {
        if (n.trackIndex < 0 || n.trackIndex >= numTracks)
            continue;

        const bool aiOn = audioProcessor.isTrackAiEnabled (n.trackIndex);
        const float x = static_cast<float> (area.getX()) + static_cast<float> (n.startBeat) * beatW;
        const float w = std::max (4.0f, static_cast<float> (n.lengthBeats) * beatW - 2.0f);
        const float y = static_cast<float> (area.getY()) + static_cast<float> (n.trackIndex) * laneH + 3.0f;
        const float h = std::max (6.0f, laneH - 6.0f);

        g.setColour (aiOn ? juce::Colour (0xff38bdf8) : juce::Colour (0xfff59e0b));
        g.fillRoundedRectangle (x, y, w, h, 3.0f);
    }

    const auto stagedNotes = audioProcessor.getStagedNotesSnapshot();
    for (const auto& sn : stagedNotes)
    {
        if (sn.trackIndex < 0 || sn.trackIndex >= numTracks)
            continue;

        const float x = static_cast<float> (area.getX()) + static_cast<float> (sn.startBeat) * beatW;
        const float w = std::max (4.0f, static_cast<float> (sn.lengthBeats) * beatW - 2.0f);
        const float y = static_cast<float> (area.getY()) + static_cast<float> (sn.trackIndex) * laneH + 2.0f;
        const float h = std::max (6.0f, laneH - 4.0f);

        g.setColour (juce::Colour (0xffa855f7).withAlpha (0.35f));
        g.fillRoundedRectangle (x, y, w, h, 3.0f);
        g.setColour (juce::Colour (0xffe879f9));
        g.drawRoundedRectangle (x, y, w, h, 3.0f, 1.5f);
    }

    const double playheadBeat = std::fmod (audioProcessor.getCurrentBeatPosition(), static_cast<double> (totalBeats));
    const float playheadX = static_cast<float> (area.getX()) + static_cast<float> (playheadBeat) * beatW;
    g.setColour (juce::Colour (0xfff43f5e));
    g.drawVerticalLine (static_cast<int> (std::round (playheadX)), static_cast<float> (area.getY()), static_cast<float> (area.getBottom()));
}

void PrakashOneAudioProcessorEditor::drawPercussionRackArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    percussionRackBounds = area;
    g.setColour (juce::Colour (0xff111827));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff334155));
    g.drawHorizontalLine (area.getY(), static_cast<float> (area.getX()), static_cast<float> (area.getRight()));

    auto inner = area.reduced (8, 6);
    const int controlsW = juce::jlimit (290, 380, inner.getWidth() / 3);
    auto controlsArea = inner.removeFromRight (controlsW);
    inner.removeFromRight (8);
    padGridBounds = inner;

    g.setColour (juce::Colour (0xff0f172a));
    g.fillRoundedRectangle (controlsArea.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff1e293b));
    g.drawRoundedRectangle (controlsArea.toFloat(), 6.0f, 1.0f);

    constexpr int cols = 8;
    constexpr int rows = 5;
    const int cellW = padGridBounds.getWidth() / cols;
    const int cellH = padGridBounds.getHeight() / rows;

    const int stepIdx = static_cast<int> (std::floor (audioProcessor.getCurrentBeatPosition() * 4.0))
                        % PercussionEngine::numStepsPerPattern;

    for (int i = 0; i < PercussionEngine::numPads; ++i)
    {
        const int r = i / cols;
        const int c = i % cols;
        auto cell = juce::Rectangle<int> (padGridBounds.getX() + c * cellW + 2,
                                         padGridBounds.getY() + r * cellH + 2,
                                         std::max (8, cellW - 4),
                                         std::max (8, cellH - 4));

        const auto slot = audioProcessor.getPercussionEngine().getPadSlotSnapshot (i);
        const bool isSelected = (i == selectedPadIndex);
        const bool isStepActive = (stepIdx >= 0 && stepIdx < PercussionEngine::numStepsPerPattern)
                                    && (slot.stepPattern[static_cast<size_t> (stepIdx)] > 0.001f);

        juce::Colour baseCol = isSelected ? juce::Colour (0xff2563eb)
                                          : (slot.hasSampleLoaded ? juce::Colour (0xff1e3a8a) : juce::Colour (0xff1e293b));
        if (isStepActive)
            baseCol = baseCol.brighter (0.35f);

        g.setColour (baseCol);
        g.fillRoundedRectangle (cell.toFloat(), 4.0f);

        g.setColour (isSelected ? juce::Colour (0xff93c5fd) : juce::Colour (0xff475569));
        g.drawRoundedRectangle (cell.toFloat(), 4.0f, isSelected ? 2.0f : 1.0f);

        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (10.0f).withStyle ("Bold")));
        const juce::String padText = slot.label.isNotEmpty() ? slot.label.substring (0, 8) : ("Pad " + juce::String (i + 1));
        g.drawText (juce::String (i + 1) + ":" + padText,
                    cell.reduced (2), juce::Justification::centred);
    }
}

void PrakashOneAudioProcessorEditor::drawLyricsStudioOverlay (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xe6090d16));
    g.fillRoundedRectangle (area.toFloat(), 10.0f);

    g.setColour (juce::Colour (0xff6366f1));
    g.drawRoundedRectangle (area.toFloat(), 10.0f, 2.0f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (15.0f).withStyle ("Bold")));
    g.drawText ("Lyrics & Melody Studio (Odia / Hindi / English + Ooo/Aaa Formant Guide + MIDI/Save)",
                area.getX() + 14, area.getY() + 6, area.getWidth() - 28, 22, juce::Justification::centredLeft);
}

void PrakashOneAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    const int topBarH = 44;
    const int aiBarH = 38;
    const int percH = juce::jlimit (150, 230, bounds.getHeight() / 4);

    auto topArea = bounds.removeFromTop (topBarH);
    auto aiArea = bounds.removeFromTop (aiBarH);
    auto percArea = bounds.removeFromBottom (percH);

    const int trackPanelW = juce::jlimit (250, 340, bounds.getWidth() / 4);
    auto trackArea = bounds.removeFromLeft (trackPanelW);

    auto topInner = topArea.reduced (8, 6);
    topInner.removeFromLeft (115);

    playButton.setBounds (topInner.removeFromLeft (52));
    topInner.removeFromLeft (4);
    pauseButton.setBounds (topInner.removeFromLeft (56));
    topInner.removeFromLeft (4);
    stopButton.setBounds (topInner.removeFromLeft (50));
    topInner.removeFromLeft (6);

    auto masterArea = topInner.removeFromLeft (juce::jmin (190, std::max (126, topInner.getWidth() / 4)));
    masterMonitorController.attachButtonsToParent (
        *this,
        masterArea,
        [this]() { audioProcessor.playTransport(); },
        [this]() { audioProcessor.playTransport(); });
    topInner.removeFromLeft (6);

    lyricsTabButton.setBounds (topInner.removeFromLeft (96));
    topInner.removeFromLeft (6);

    styleComboBox.setBounds (topInner.removeFromLeft (juce::jlimit (130, 195, topInner.getWidth() / 4)));
    topInner.removeFromLeft (6);

    auto zoomArea = topInner.removeFromRight (juce::jlimit (120, 175, topInner.getWidth() / 4));
    zoomLabel.setBounds (zoomArea.removeFromLeft (38));
    zoomSlider.setBounds (zoomArea);

    auto placeParamPair = [&] (juce::Label& lbl, juce::Slider& sld, int w)
    {
        if (topInner.getWidth() < w + 48)
            return;
        lbl.setBounds (topInner.removeFromLeft (48));
        sld.setBounds (topInner.removeFromLeft (w));
        topInner.removeFromLeft (4);
    };

    placeParamPair (speedLabel, speedSlider, 82);
    placeParamPair (rhythmLabel, rhythmSlider, 82);
    placeParamPair (swingLabel, swingSlider, 82);

    auto aiInner = aiArea.reduced (12, 7);
    pushAiButton.setBounds (aiInner.removeFromRight (56));
    aiInner.removeFromRight (5);
    runAiButton.setBounds (aiInner.removeFromRight (52));
    aiInner.removeFromRight (6);
    aiStatusLabel.setBounds (aiInner.removeFromRight (juce::jlimit (120, 210, aiInner.getWidth() / 4)));
    aiInner.removeFromRight (6);
    aiProviderBox.setBounds (aiInner.removeFromLeft (juce::jlimit (95, 135, aiInner.getWidth() / 5)));
    aiInner.removeFromLeft (5);
    aiApiKeyEditor.setBounds (aiInner.removeFromLeft (juce::jlimit (110, 170, aiInner.getWidth() / 4)));
    aiInner.removeFromLeft (5);
    aiPromptEditor.setBounds (aiInner);

    const int rowH = std::max (24, trackArea.getHeight() / PrakashOneAudioProcessor::numTracks);
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        const int y = trackArea.getY() + t * rowH;
        auto rowRect = juce::Rectangle<int> (trackArea.getX() + 108, y + 3, trackArea.getWidth() - 114, std::max (18, rowH - 6));
        auto& row = trackRows[static_cast<size_t> (t)];

        row.soloBtn.setBounds (rowRect.removeFromRight (22));
        rowRect.removeFromRight (2);
        row.muteBtn.setBounds (rowRect.removeFromRight (22));
        rowRect.removeFromRight (2);
        row.aiToggle.setBounds (rowRect.removeFromRight (38));
        rowRect.removeFromRight (2);
        row.channelBox.setBounds (rowRect.removeFromRight (56));
        rowRect.removeFromRight (2);
        row.instrumentBox.setBounds (rowRect);
    }

    auto percInner = percArea.reduced (8, 6);
    const int controlsW = juce::jlimit (290, 380, percInner.getWidth() / 3);
    auto controlsArea = percInner.removeFromRight (controlsW).reduced (8, 6);

    auto topBtnRow = controlsArea.removeFromTop (24);
    loadSampleButton.setBounds (topBtnRow.removeFromLeft (98));
    topBtnRow.removeFromLeft (8);
    onlineAiToggle.setBounds (topBtnRow);
    controlsArea.removeFromTop (4);

    const int sliderRows = 5;
    const int eachRowH = std::max (18, controlsArea.getHeight() / sliderRows);

    auto layoutPadRow = [&] (juce::Label& lbl, juce::Slider& sld)
    {
        auto r = controlsArea.removeFromTop (eachRowH);
        lbl.setBounds (r.removeFromLeft (68));
        sld.setBounds (r);
    };

    layoutPadRow (padPitchLabel, padPitchSlider);
    layoutPadRow (padTuneLabel, padTuneSlider);
    layoutPadRow (padRhythmLabel, padRhythmSlider);
    layoutPadRow (padSwingLabel, padSwingSlider);
    layoutPadRow (padGainLabel, padGainSlider);

    auto studioArea = getLocalBounds().reduced (60, 56);
    studioArea.removeFromTop (44);
    studioArea.removeFromBottom (140);
    auto sInner = studioArea.reduced (14, 32);

    auto topRow = sInner.removeFromTop (28);
    studioLangBox.setBounds (topRow.removeFromLeft (140));
    topRow.removeFromLeft (8);
    studioGenModeBox.setBounds (topRow.removeFromLeft (140));
    topRow.removeFromLeft (8);
    formantOooButton.setBounds (topRow.removeFromLeft (96));
    topRow.removeFromLeft (6);
    formantAaaButton.setBounds (topRow.removeFromLeft (96));
    topRow.removeFromLeft (8);
    studioStatusLabel.setBounds (topRow);
    sInner.removeFromTop (8);

    auto promptRow = sInner.removeFromTop (28);
    studioPromptEditor.setBounds (promptRow);
    sInner.removeFromTop (8);

    auto bottomBtns = sInner.removeFromBottom (30);
    generateMelodyButton.setBounds (bottomBtns.removeFromLeft (135));
    bottomBtns.removeFromLeft (8);
    importMidiButton.setBounds (bottomBtns.removeFromLeft (110));
    bottomBtns.removeFromLeft (8);
    saveStudioButton.setBounds (bottomBtns.removeFromLeft (115));
    sInner.removeFromBottom (8);

    studioLyricsEditor.setBounds (sInner);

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
