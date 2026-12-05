#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

namespace
{
    juce::Colour lerpColour (const juce::Colour& a, const juce::Colour& b, float t)
    {
        const float clamped = juce::jlimit (0.0f, 1.0f, t);
        return a.interpolatedWith (b, clamped);
    }
}

PrakashOneAudioProcessorEditor::PrakashOneAudioProcessorEditor (PrakashOneAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p)
{
    setupTopControls();
    setupAiBarControls();
    setupTrackPanelControls();
    setupPercussionControls();

    syncTrackUiFromProcessor();
    syncSelectedPadUiFromEngine();

    setResizable (true, true);
    setResizeLimits (760, 520, 2400, 1600);
    setSize (1180, 760);

    startTimerHz (30);
}

PrakashOneAudioProcessorEditor::~PrakashOneAudioProcessorEditor()
{
    stopTimer();
}

void PrakashOneAudioProcessorEditor::setupTopControls()
{
    playButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15803d));
    playButton.onClick = [this] { audioProcessor.playTransport(); repaint(); };
    addAndMakeVisible (playButton);

    pauseButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffb45309));
    pauseButton.onClick = [this] { audioProcessor.pauseTransport(); repaint(); };
    addAndMakeVisible (pauseButton);

    stopButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff991b1b));
    stopButton.onClick = [this] { audioProcessor.stopTransport(); repaint(); };
    addAndMakeVisible (stopButton);
    masterMonitorController.attachButtonsToParent (
        *this,
        { 260, 12, 210, 28 },
        [this] { audioProcessor.masterPlayAll(); repaint(); },
        [this]
        {
            audioProcessor.setMasterListenActive (masterMonitorController.isListenPushed());
            repaint();
        });
    styleComboBox.addItemList (PrakashOneAudioProcessor::getStyleModeNames(), 1);
    styleComboBox.setSelectedId (static_cast<int> (audioProcessor.getCurrentStyleMode()) + 1, juce::dontSendNotification);
    styleComboBox.onChange = [this]
    {
        const int idx = styleComboBox.getSelectedItemIndex();
        if (idx >= 0)
            audioProcessor.setStyleMode (static_cast<PrakashOneAudioProcessor::StyleMode> (idx));
        repaint();
    };
    addAndMakeVisible (styleComboBox);

    auto configureKnob = [this] (juce::Slider& slider, juce::Label& label, const juce::String& text)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
        addAndMakeVisible (slider);

        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (label);
    };

    configureKnob (speedSlider, speedLabel, "Speed");
    configureKnob (rhythmSlider, rhythmLabel, "Rhythm");
    configureKnob (swingSlider, swingLabel, "Swing");

    speedAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "speedMult", speedSlider);
    rhythmAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "rhythmDensity", rhythmSlider);
    swingAttachment = std::make_unique<SliderAttachment> (audioProcessor.apvts, "swingAmount", swingSlider);

    // Zoom 20% to 200%
    zoomSlider.setRange (20.0, 200.0, 1.0);
    zoomSlider.setValue (100.0, juce::dontSendNotification);
    zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
    zoomSlider.onValueChange = [this]
    {
        applyZoomFactor (static_cast<float> (zoomSlider.getValue()));
    };
    addAndMakeVisible (zoomSlider);

    zoomLabel.setText ("Zoom %", juce::dontSendNotification);
    zoomLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (zoomLabel);
}

void PrakashOneAudioProcessorEditor::setupAiBarControls()
{
    aiProviderBox.addItemList (AiMidiEngine::getProviderNames(), 1);
    aiProviderBox.setSelectedId (static_cast<int> (audioProcessor.getAiMidiEngine().getProvider()) + 1, juce::dontSendNotification);
    aiProviderBox.onChange = [this]
    {
        const int idx = aiProviderBox.getSelectedItemIndex();
        if (idx >= 0)
            audioProcessor.getAiMidiEngine().setProvider (static_cast<AiMidiEngine::AiProvider> (idx));
    };
    addAndMakeVisible (aiProviderBox);

    aiApiKeyEditor.setPasswordCharacter ('*');
    aiApiKeyEditor.setTextToShowWhenEmpty ("Free API Key (Gemini/Groq/OpenRouter/Mistral)", juce::Colours::grey);
    aiApiKeyEditor.onTextChange = [this]
    {
        audioProcessor.getAiMidiEngine().setApiKey (aiApiKeyEditor.getText());
    };
    addAndMakeVisible (aiApiKeyEditor);

    aiPromptEditor.setMultiLine (false);
    aiPromptEditor.setReturnKeyStartsNewLine (false);
    aiPromptEditor.setText (audioProcessor.getAiMidiEngine().getPromptText(), juce::dontSendNotification);
    aiPromptEditor.setTextToShowWhenEmpty ("AI Prompt Search: Sambalpuri Dalkhai, flute lead, dhol-tasa groove...", juce::Colours::white.withAlpha (0.65f));
    aiPromptEditor.onTextChange = [this]
    {
        audioProcessor.getAiMidiEngine().setPromptText (aiPromptEditor.getText());
    };
    aiPromptEditor.onReturnKey = [this]
    {
        audioProcessor.getAiMidiEngine().setPromptText (aiPromptEditor.getText());
        audioProcessor.getAiMidiEngine().runAiGeneration();
    };
    addAndMakeVisible (aiPromptEditor);

    runAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0284c7));
    runAiButton.onClick = [this]
    {
        audioProcessor.getAiMidiEngine().setPromptText (aiPromptEditor.getText());
        audioProcessor.getAiMidiEngine().setApiKey (aiApiKeyEditor.getText());
        audioProcessor.getAiMidiEngine().runAiGeneration();
    };
    addAndMakeVisible (runAiButton);

    pushAiButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff4f46e5));
    pushAiButton.onClick = [this]
    {
        audioProcessor.getAiMidiEngine().pushStagedAiToTracks();
        repaint();
    };
    addAndMakeVisible (pushAiButton);

    aiStatusLabel.setText ("AI Ready", juce::dontSendNotification);
    aiStatusLabel.setJustificationType (juce::Justification::centredLeft);
    aiStatusLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (aiStatusLabel);
}

void PrakashOneAudioProcessorEditor::setupTrackPanelControls()
{
    const auto presets = PrakashOneAudioProcessor::getInstrumentPresetNames();

    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        auto& row = trackRows[static_cast<size_t> (t)];

        row.instrumentBox.addItemList (presets, 1);
        row.instrumentBox.setSelectedId (juce::jlimit (1, presets.size(), t + 1), juce::dontSendNotification);
        row.instrumentBox.onChange = [this, t, &row]
        {
            const juce::String selected = row.instrumentBox.getText();
            if (selected.isNotEmpty())
                audioProcessor.setTrackInstrumentPreset (t, selected);
        };
        addAndMakeVisible (row.instrumentBox);

        for (int ch = 1; ch <= 16; ++ch)
            row.channelBox.addItem ("CH " + juce::String (ch), ch);
        row.channelBox.setSelectedId (t + 1, juce::dontSendNotification);
        row.channelBox.onChange = [this, t, &row]
        {
            const int selId = row.channelBox.getSelectedId();
            if (selId >= 1 && selId <= 16)
                audioProcessor.setTrackMidiChannel (t, selId);
        };
        addAndMakeVisible (row.channelBox);

        row.aiToggle.setToggleState (true, juce::dontSendNotification);
        row.aiToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::cyan);
        row.aiToggle.onClick = [this, t, &row]
        {
            audioProcessor.setTrackAiEnabled (t, row.aiToggle.getToggleState());
        };
        addAndMakeVisible (row.aiToggle);

        row.muteBtn.setClickingTogglesState (true);
        row.muteBtn.onClick = [this, t, &row]
        {
            audioProcessor.setTrackMuted (t, row.muteBtn.getToggleState());
        };
        addAndMakeVisible (row.muteBtn);

        row.soloBtn.setClickingTogglesState (true);
        row.soloBtn.onClick = [this, t, &row]
        {
            audioProcessor.setTrackSolo (t, row.soloBtn.getToggleState());
        };
        addAndMakeVisible (row.soloBtn);
    }
}

void PrakashOneAudioProcessorEditor::setupPercussionControls()
{
    auto setupPadKnob = [this] (juce::Slider& s, juce::Label& l, const juce::String& name,
                               double minV, double maxV, double stepV, double initV)
    {
        s.setRange (minV, maxV, stepV);
        s.setValue (initV, juce::dontSendNotification);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 48, 14);
        addAndMakeVisible (s);

        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (l);
    };

    setupPadKnob (padPitchSlider, padPitchLabel, "Sur Pitch", -24.0, 24.0, 0.5, 0.0);
    padPitchSlider.onValueChange = [this]
    {
        audioProcessor.getPercussionEngine().setPadPitchSemitones (selectedPadIndex, static_cast<float> (padPitchSlider.getValue()));
    };

    setupPadKnob (padTuneSlider, padTuneLabel, "Fine Tune", -100.0, 100.0, 1.0, 0.0);
    padTuneSlider.onValueChange = [this]
    {
        audioProcessor.getPercussionEngine().setPadFineTuneCents (selectedPadIndex, static_cast<float> (padTuneSlider.getValue()));
    };

    setupPadKnob (padRhythmSlider, padRhythmLabel, "Taal Fill", 0.0, 1.0, 0.01, 0.5);
    padRhythmSlider.onValueChange = [this]
    {
        audioProcessor.getPercussionEngine().setPadRhythmDensity (selectedPadIndex, static_cast<float> (padRhythmSlider.getValue()));
        repaint();
    };

    setupPadKnob (padSwingSlider, padSwingLabel, "Groove", 0.0, 0.75, 0.01, 0.15);
    padSwingSlider.onValueChange = [this]
    {
        audioProcessor.getPercussionEngine().setPadSwingAmount (selectedPadIndex, static_cast<float> (padSwingSlider.getValue()));
    };

    setupPadKnob (padGainSlider, padGainLabel, "Pad Vol", 0.0, 1.0, 0.01, 0.85);
    padGainSlider.onValueChange = [this]
    {
        audioProcessor.getPercussionEngine().setPadGain (selectedPadIndex, static_cast<float> (padGainSlider.getValue()));
    };

    loadSampleButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Select One-Shot Percussion Sample",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile())
            {
                audioProcessor.getPercussionEngine().loadSampleFromFile (selectedPadIndex, file);
                syncSelectedPadUiFromEngine();
                repaint();
            }
        });
    };
    addAndMakeVisible (loadSampleButton);

    onlineAiToggle.setColour (juce::ToggleButton::textColourId, juce::Colour (0xff38bdf8));
    addAndMakeVisible (onlineAiToggle);
    onlineAiAttachment = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "onlineAiEnabled", onlineAiToggle);
}

void PrakashOneAudioProcessorEditor::applyZoomFactor (float newZoomPercent)
{
    zoomPercent = juce::jlimit (20.0f, 200.0f, newZoomPercent);
    const float scale = zoomPercent / 100.0f;
    const int baseW = 1180;
    const int baseH = 760;

    const int targetW = juce::jlimit (760, 2400, static_cast<int> (std::round (baseW * scale)));
    const int targetH = juce::jlimit (520, 1600, static_cast<int> (std::round (baseH * scale)));
    setSize (targetW, targetH);
}

void PrakashOneAudioProcessorEditor::updateAiBarAnimationVisuals()
{
    auto& ai = audioProcessor.getAiMidiEngine();
    ai.advanceAnimation (1.0f / 30.0f);
    const auto vis = ai.getVisualBarState();

    const juce::Colour neutralFill (0xff1e293b);
    const juce::Colour neutralBorder (0xff475569);

    const juce::Colour skyBlueBase (0xff0284c7);
    const juce::Colour skyBlueGlow (0xff38bdf8);

    const juce::Colour greenBase (0xff15803d);
    const juce::Colour greenGlow (0xff22c55e);

    const juce::Colour redBase (0xffb91c1c);
    const juce::Colour redGlow (0xffef4444);

    juce::Colour targetFill = neutralFill;
    juce::Colour targetBorder = neutralBorder;

    if (vis.status == AiMidiEngine::RequestStatus::Running)
    {
        // Sky blue animated pulse during AI processing
        const float wave = 0.5f + 0.5f * std::sin (vis.animationPhase * 4.5f);
        targetFill = lerpColour (skyBlueBase, skyBlueGlow, wave * 0.65f);
        targetBorder = skyBlueGlow;
    }
    else if (vis.outcome == AiMidiEngine::GenerationOutcome::GeneratedByAi)
    {
        // Green animation upon successful AI generation
        const float flash = std::max (0.0f, 1.0f - vis.animationPhase * 0.45f);
        const float pulse = 0.25f * (0.5f + 0.5f * std::sin (vis.animationPhase * 3.0f));
        targetFill = lerpColour (greenBase, greenGlow, juce::jlimit (0.0f, 1.0f, flash + pulse));
        targetBorder = greenGlow;
    }
    else if (vis.outcome == AiMidiEngine::GenerationOutcome::NotGeneratedByAi)
    {
        // Red animation when AI did not generate
        const float flash = std::max (0.0f, 1.0f - vis.animationPhase * 0.45f);
        const float pulse = 0.25f * (0.5f + 0.5f * std::sin (vis.animationPhase * 5.0f));
        targetFill = lerpColour (redBase, redGlow, juce::jlimit (0.0f, 1.0f, flash + pulse));
        targetBorder = redGlow;
    }

    currentAiBarColour = lerpColour (currentAiBarColour, targetFill, 0.28f);
    currentAiBorderColour = lerpColour (currentAiBorderColour, targetBorder, 0.35f);

    aiPromptEditor.setColour (juce::TextEditor::backgroundColourId, currentAiBarColour);
    aiPromptEditor.setColour (juce::TextEditor::outlineColourId, currentAiBorderColour);
    aiPromptEditor.setColour (juce::TextEditor::focusedOutlineColourId, currentAiBorderColour);
    aiStatusLabel.setText (vis.statusMessage, juce::dontSendNotification);
    aiStatusLabel.setColour (juce::Label::textColourId, currentAiBorderColour.brighter (0.45f));
}

void PrakashOneAudioProcessorEditor::syncTrackUiFromProcessor()
{
    const auto presets = PrakashOneAudioProcessor::getInstrumentPresetNames();
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        const auto cfg = audioProcessor.getTrackConfig (t);
        auto& row = trackRows[static_cast<size_t> (t)];

        const int presetIdx = presets.indexOf (cfg.instrumentPreset);
        if (presetIdx >= 0)
            row.instrumentBox.setSelectedId (presetIdx + 1, juce::dontSendNotification);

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
    if (!padGridBounds.contains (x, y) || padGridBounds.isEmpty())
        return -1;

    const int cols = 10;
    const int rows = 4;
    const int cellW = padGridBounds.getWidth() / cols;
    const int cellH = padGridBounds.getHeight() / rows;
    if (cellW <= 0 || cellH <= 0)
        return -1;

    const int col = juce::jlimit (0, cols - 1, (x - padGridBounds.getX()) / cellW);
    const int row = juce::jlimit (0, rows - 1, (y - padGridBounds.getY()) / cellH);
    const int idx = row * cols + col;
    return (idx >= 0 && idx < PercussionEngine::numPads) ? idx : -1;
}

bool PrakashOneAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const juce::String lower = f.toLowerCase();
        if (lower.endsWith (".wav") || lower.endsWith (".aif") || lower.endsWith (".aiff")
            || lower.endsWith (".flac") || lower.endsWith (".ogg"))
            return true;
    }
    return false;
}

void PrakashOneAudioProcessorEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    int targetPad = hitTestPercussionPad (x, y);
    if (targetPad < 0)
        targetPad = selectedPadIndex;

    selectedPadIndex = targetPad;
    audioProcessor.getPercussionEngine().loadSamplesFromFiles (files, targetPad);
    syncSelectedPadUiFromEngine();
    repaint();
}

void PrakashOneAudioProcessorEditor::timerCallback()
{
    updateAiBarAnimationVisuals();
    repaint();
}

void PrakashOneAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff090d16));

    const auto bounds = getLocalBounds();
    const int topH = 74;
    const int aiBarH = 44;
    const int percH = 225;

    auto topArea = bounds.removeFromTop (topH);
    auto aiArea = bounds.removeFromTop (aiBarH);
    auto percArea = bounds.removeFromBottom (percH);

    const int trackPanelW = juce::jlimit (260, 440, static_cast<int> (bounds.getWidth() * 0.32f));
    auto trackArea = bounds.removeFromLeft (trackPanelW);
    auto pianoArea = bounds;

    drawTopHeader (g, topArea);
    drawAiSearchBarArea (g, aiArea);
    drawTrackPanelBackground (g, trackArea);
    drawPianoRollArea (g, pianoArea);
    drawPercussionRackArea (g, percArea);
}

void PrakashOneAudioProcessorEditor::drawTopHeader (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff111827));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff1f2937));
    g.drawLine (static_cast<float> (area.getX()), static_cast<float> (area.getBottom() - 1),
                static_cast<float> (area.getRight()), static_cast<float> (area.getBottom() - 1), 1.0f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (20.0f, juce::Font::bold));
    g.drawText ("Prakash One", area.getX() + 14, area.getY() + 8, 175, 28, juce::Justification::centredLeft);

    const juce::String bpmStr = "BPM: " + juce::String (audioProcessor.getEffectiveBpm(), 1);
    const juce::String stateStr = (audioProcessor.getTransportState() == PrakashOneAudioProcessor::TransportState::Playing)
                                      ? "PLAYING"
                                      : ((audioProcessor.getTransportState() == PrakashOneAudioProcessor::TransportState::Paused)
                                             ? "PAUSED"
                                             : "STOPPED");
    g.setColour (juce::Colour (0xff38bdf8));
    g.setFont (juce::Font (12.0f, juce::Font::bold));
    g.drawText (stateStr + "  |  " + bpmStr, area.getX() + 14, area.getY() + 40, 210, 22, juce::Justification::centredLeft);
}

void PrakashOneAudioProcessorEditor::drawAiSearchBarArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff0f172a));
    g.fillRect (area);

    // Animated glow border around the AI search bar region
    auto glowRect = area.reduced (6, 4).toFloat();
    g.setColour (currentAiBorderColour.withAlpha (0.35f));
    g.drawRoundedRectangle (glowRect.expanded (1.5f), 7.0f, 2.0f);
}

void PrakashOneAudioProcessorEditor::drawTrackPanelBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff111827));
    g.fillRect (area);

    const int rowH = std::max (28, area.getHeight() / PrakashOneAudioProcessor::numTracks);
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        juce::Rectangle<int> r (area.getX() + 4, area.getY() + t * rowH + 2, area.getWidth() - 8, rowH - 4);
        const bool aiOn = audioProcessor.isTrackAiEnabled (t);
        g.setColour (aiOn ? juce::Colour (0xff172554).withAlpha (0.45f) : juce::Colour (0xff1f2937));
        g.fillRoundedRectangle (r.toFloat(), 5.0f);

        g.setColour (aiOn ? juce::Colour (0xff38bdf8).withAlpha (0.5f) : juce::Colour (0xffef4444).withAlpha (0.45f));
        g.drawRoundedRectangle (r.toFloat(), 5.0f, 1.0f);
    }
}

void PrakashOneAudioProcessorEditor::drawPianoRollArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    pianoRollBounds = area.reduced (6, 4);
    g.setColour (juce::Colour (0xff0b1120));
    g.fillRoundedRectangle (pianoRollBounds.toFloat(), 6.0f);

    g.setColour (juce::Colour (0xff1e293b));
    g.drawRoundedRectangle (pianoRollBounds.toFloat(), 6.0f, 1.0f);

    const int totalBeats = std::max (1, audioProcessor.getPatternLengthBeats());
    const int minNote = 36;
    const int maxNote = 84;
    const int noteSpan = std::max (1, maxNote - minNote);

    const float w = static_cast<float> (pianoRollBounds.getWidth());
    const float h = static_cast<float> (pianoRollBounds.getHeight());

    // Beat grid lines
    for (int b = 0; b <= totalBeats; ++b)
    {
        const float x = pianoRollBounds.getX() + (static_cast<float> (b) / static_cast<float> (totalBeats)) * w;
        g.setColour ((b % 4 == 0) ? juce::Colour (0xff334155) : juce::Colour (0xff172033));
        g.drawVerticalLine (static_cast<int> (std::round (x)), static_cast<float> (pianoRollBounds.getY()),
                            static_cast<float> (pianoRollBounds.getBottom()));
    }

    // Active notes
    const auto notes = audioProcessor.getActiveNotesSnapshot();
    const float noteRowH = std::max (3.0f, h / static_cast<float> (noteSpan));
    for (const auto& ev : notes)
    {
        const float nx = pianoRollBounds.getX()
                         + (static_cast<float> (std::fmod (ev.startBeat, static_cast<double> (totalBeats))) / static_cast<float> (totalBeats)) * w;
        const float nw = std::max (4.0f, static_cast<float> (ev.lengthBeats / static_cast<double> (totalBeats)) * w);
        const float normPitch = 1.0f - juce::jlimit (0.0f, 1.0f, static_cast<float> (ev.noteNumber - minNote) / static_cast<float> (noteSpan));
        const float ny = pianoRollBounds.getY() + normPitch * (h - noteRowH);

        const juce::Colour trackCol = juce::Colour::fromHSV (static_cast<float> (ev.trackIndex) / static_cast<float> (PrakashOneAudioProcessor::numTracks),
                                                             0.75f, 0.90f, 0.90f);
        g.setColour (trackCol);
        g.fillRoundedRectangle (nx, ny, nw, noteRowH, 2.0f);
    }

    // Playhead line
    const double beatPos = audioProcessor.getCurrentBeatPosition();
    const float playX = pianoRollBounds.getX() + static_cast<float> (beatPos / static_cast<double> (totalBeats)) * w;
    g.setColour (juce::Colour (0xfffacc15));
    g.drawLine (playX, static_cast<float> (pianoRollBounds.getY()), playX, static_cast<float> (pianoRollBounds.getBottom()), 2.0f);
}

void PrakashOneAudioProcessorEditor::drawPercussionRackArea (juce::Graphics& g, juce::Rectangle<int> area)
{
    percussionRackBounds = area.reduced (6, 4);
    g.setColour (juce::Colour (0xff111827));
    g.fillRoundedRectangle (percussionRackBounds.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff273549));
    g.drawRoundedRectangle (percussionRackBounds.toFloat(), 6.0f, 1.0f);

    const int leftControlsW = std::min (470, percussionRackBounds.getWidth() / 2);
    auto leftBox = percussionRackBounds.removeFromLeft (leftControlsW).reduced (8);
    padGridBounds = percussionRackBounds.reduced (8);

    const auto summary = audioProcessor.getPercussionEngine().getLastArrangementSummary();
    g.setColour (summary.usedOnlineAi ? juce::Colour (0xff38bdf8) : juce::Colour (0xffa3e635));
    g.setFont (juce::Font (12.0f, juce::Font::bold));
    g.drawText ("FPC 40-Pad Rack  |  " + summary.aiPlanNotes,
                leftBox.getX(), leftBox.getY() - 2, leftBox.getWidth(), 18, juce::Justification::centredLeft);

    // Draw 40 pads (10 cols x 4 rows)
    const int cols = 10;
    const int rows = 4;
    const int cellW = padGridBounds.getWidth() / cols;
    const int cellH = padGridBounds.getHeight() / rows;

    for (int p = 0; p < PercussionEngine::numPads; ++p)
    {
        const int r = p / cols;
        const int c = p % cols;
        juce::Rectangle<int> padRect (padGridBounds.getX() + c * cellW + 2,
                                     padGridBounds.getY() + r * cellH + 2,
                                     std::max (8, cellW - 4),
                                     std::max (8, cellH - 4));

        const auto slot = audioProcessor.getPercussionEngine().getPadSlotSnapshot (p);
        const bool selected = (p == selectedPadIndex);

        juce::Colour fill = slot.hasSampleLoaded ? juce::Colour (0xff1e3a8a) : juce::Colour (0xff1f2937);
        if (slot.isPlayingVoice)
            fill = juce::Colour (0xff0284c7);
        if (selected)
            fill = fill.brighter (0.25f);

        g.setColour (fill);
        g.fillRoundedRectangle (padRect.toFloat(), 4.0f);

        g.setColour (selected ? juce::Colour (0xfffacc15) : juce::Colour (0xff475569));
        g.drawRoundedRectangle (padRect.toFloat(), 4.0f, selected ? 2.0f : 1.0f);

        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (10.0f, juce::Font::bold));
        g.drawText (juce::String (p + 1), padRect.reduced (2), juce::Justification::topLeft);
        g.setFont (juce::Font (9.0f));
        g.drawText (slot.label, padRect.reduced (2, 12), juce::Justification::centred);
    }
}

void PrakashOneAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    const int topH = 74;
    const int aiBarH = 44;
    const int percH = 225;

    auto topArea = bounds.removeFromTop (topH);
    auto aiArea = bounds.removeFromTop (aiBarH);
    auto percArea = bounds.removeFromBottom (percH);

    const int trackPanelW = juce::jlimit (260, 440, static_cast<int> (bounds.getWidth() * 0.32f));
    auto trackArea = bounds.removeFromLeft (trackPanelW);

    // Top bar layout
    int x = topArea.getX() + 225;
    playButton.setBounds (x, topArea.getY() + 14, 58, 30); x += 64;
    pauseButton.setBounds (x, topArea.getY() + 14, 62, 30); x += 68;
    stopButton.setBounds (x, topArea.getY() + 14, 58, 30); x += 68;
    masterMonitorController.attachButtonsToParent (
    *this,
    { x, topArea.getY() + 15, 210, 28 },
    [this] { audioProcessor.masterPlayAll(); repaint(); },
    [this]
    {
        audioProcessor.setMasterListenActive (masterMonitorController.isListenPushed());
        repaint();
    });
x += 218;
    styleComboBox.setBounds (x, topArea.getY() + 14, 185, 30); x += 195;

    const int knobW = 64;
    const int knobH = 56;
    speedLabel.setBounds (x, topArea.getY() + 2, knobW, 14);
    speedSlider.setBounds (x, topArea.getY() + 16, knobW, knobH); x += knobW + 6;

    rhythmLabel.setBounds (x, topArea.getY() + 2, knobW, 14);
    rhythmSlider.setBounds (x, topArea.getY() + 16, knobW, knobH); x += knobW + 6;

    swingLabel.setBounds (x, topArea.getY() + 2, knobW, 14);
    swingSlider.setBounds (x, topArea.getY() + 16, knobW, knobH);

    // Zoom slider on right of top bar
    zoomLabel.setBounds (topArea.getRight() - 210, topArea.getY() + 20, 56, 22);
    zoomSlider.setBounds (topArea.getRight() - 152, topArea.getY() + 18, 140, 26);

    // AI search bar layout
    auto aiInner = aiArea.reduced (10, 7);
    aiProviderBox.setBounds (aiInner.removeFromLeft (165));
    aiInner.removeFromLeft (6);
    aiApiKeyEditor.setBounds (aiInner.removeFromLeft (170));
    aiInner.removeFromLeft (6);
    pushAiButton.setBounds (aiInner.removeFromRight (64));
    aiInner.removeFromRight (6);
    runAiButton.setBounds (aiInner.removeFromRight (64));
    aiInner.removeFromRight (8);
    aiStatusLabel.setBounds (aiInner.removeFromRight (200));
    aiInner.removeFromRight (6);
    aiPromptEditor.setBounds (aiInner);

    // 9 Tracks layout
    const int rowH = std::max (28, trackArea.getHeight() / PrakashOneAudioProcessor::numTracks);
    for (int t = 0; t < PrakashOneAudioProcessor::numTracks; ++t)
    {
        auto& row = trackRows[static_cast<size_t> (t)];
        juce::Rectangle<int> r (trackArea.getX() + 8, trackArea.getY() + t * rowH + 4, trackArea.getWidth() - 16, rowH - 8);

        row.soloBtn.setBounds (r.removeFromRight (26));
        r.removeFromRight (3);
        row.muteBtn.setBounds (r.removeFromRight (26));
        r.removeFromRight (4);
        row.aiToggle.setBounds (r.removeFromRight (44));
        r.removeFromRight (4);
        row.channelBox.setBounds (r.removeFromRight (68));
        r.removeFromRight (4);
        row.instrumentBox.setBounds (r);
    }

    // Percussion left controls layout
    const int leftControlsW = std::min (470, percArea.reduced (6, 4).getWidth() / 2);
    auto leftBox = percArea.reduced (6, 4).removeFromLeft (leftControlsW).reduced (8);
    auto topPercRow = leftBox.removeFromTop (30).withTrimmedTop (14);
    loadSampleButton.setBounds (topPercRow.removeFromLeft (115));
    topPercRow.removeFromLeft (12);
    onlineAiToggle.setBounds (topPercRow.removeFromLeft (120));

    auto knobRow = leftBox.withTrimmedTop (8);
    const int pKnobW = std::max (56, knobRow.getWidth() / 5);
    juce::Slider* pSliders[5] = { &padPitchSlider, &padTuneSlider, &padRhythmSlider, &padSwingSlider, &padGainSlider };
    juce::Label* pLabels[5]   = { &padPitchLabel, &padTuneLabel, &padRhythmLabel, &padSwingLabel, &padGainLabel };

    for (int k = 0; k < 5; ++k)
    {
        const int kx = knobRow.getX() + k * pKnobW;
        pLabels[k]->setBounds (kx, knobRow.getY(), pKnobW, 14);
        pSliders[k]->setBounds (kx, knobRow.getY() + 14, pKnobW, knobRow.getHeight() - 14);
    }
}
