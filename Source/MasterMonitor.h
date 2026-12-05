#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>

class PrakashOneAudioProcessor;

// Standalone header for Master Play and Master Listen-Push controls
// Can be included cleanly without altering existing core logic files.
class MasterMonitorController
{
public:
    MasterMonitorController() = default;
    ~MasterMonitorController() = default;

    // Master Play: starts/resumes all ON tracks & percussion for live listening
    void triggerMasterPlay (std::function<void()> startTransportFn,
                            std::function<void(bool)> setMasterMuteFn = nullptr)
    {
        listenPushed.store (true);
        if (setMasterMuteFn)
            setMasterMuteFn (false);
        if (startTransportFn)
            startTransportFn();
    }

    // Master Push (for listening): pushes/unmutes live monitoring so all ON elements are heard;
    // pressing again toggles listen-mute cleanly without touching AI staged notes.
    bool triggerMasterPushListen (std::function<void(bool)> setMasterMuteFn = nullptr,
                                  std::function<void()> ensurePlayingFn = nullptr)
    {
        const bool nextListenState = !listenPushed.load();
        listenPushed.store (nextListenState);

        if (setMasterMuteFn)
            setMasterMuteFn (!nextListenState);

        if (nextListenState && ensurePlayingFn)
            ensurePlayingFn();

        return nextListenState;
    }

    bool isListenPushed() const noexcept { return listenPushed.load(); }
    void setListenPushed (bool active) noexcept { listenPushed.store (active); }

    // Attaches standalone Master Play & Master Push (Listen) buttons into any parent Component
    void attachButtonsToParent (juce::Component& parent,
                              juce::Rectangle<int> bounds,
                              std::function<void()> onPlayClicked,
                              std::function<void()> onPushListenClicked)
    {
        if (masterPlayButton == nullptr)
        {
            masterPlayButton = std::make_unique<juce::TextButton> ("Master Play");
            masterPlayButton->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff16a34a));
            masterPlayButton->onClick = [this, onPlayClicked]
            {
                triggerMasterPlay (onPlayClicked);
                updateButtonVisuals();
            };
            parent.addAndMakeVisible (*masterPlayButton);
        }

        if (masterPushListenButton == nullptr)
        {
            masterPushListenButton = std::make_unique<juce::TextButton> ("Push Listen");
            masterPushListenButton->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0ea5e9));
            masterPushListenButton->onClick = [this, onPushListenClicked]
            {
                triggerMasterPushListen (nullptr, onPushListenClicked);
                updateButtonVisuals();
            };
            parent.addAndMakeVisible (*masterPushListenButton);
        }

        const int halfW = std::max (60, (bounds.getWidth() - 6) / 2);
        masterPlayButton->setBounds (bounds.getX(), bounds.getY(), halfW, bounds.getHeight());
        masterPushListenButton->setBounds (bounds.getX() + halfW + 6, bounds.getY(), halfW, bounds.getHeight());
        updateButtonVisuals();
    }

    void updateButtonVisuals()
    {
        if (masterPushListenButton != nullptr)
        {
            const bool active = listenPushed.load();
            masterPushListenButton->setButtonText (active ? "Push: LIVE" : "Push: MUTED");
            masterPushListenButton->setColour (juce::TextButton::buttonColourId,
                                                   active ? juce::Colour (0xff0284c7) : juce::Colour (0xff475569));
        }
    }

private:
    std::atomic<bool> listenPushed { true };
    std::unique_ptr<juce::TextButton> masterPlayButton;
    std::unique_ptr<juce::TextButton> masterPushListenButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterMonitorController)
};
