#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "NeonLookAndFeel.h"
#include "Components.h"

class SeventhRiserAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit SeventhRiserAudioProcessorEditor (SeventhRiserAudioProcessor&);
    ~SeventhRiserAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SeventhRiserAudioProcessor& processor;

    NeonLookAndFeel lnf; // dichiarato per primo: distrutto per ultimo

    WaveformView wave;
    RiseRing ring;

    juce::TextButton recButton  { "REC" };
    juce::TextButton playButton { "PLAY" };
    juce::TextButton stopButton { "STOP" };
    juce::TextButton saveButton { "SAVE WAV" };
    DragButton dragButton { "DRAG WAV" };
    juce::ToggleButton autoToggle { "AUTO START" };
    juce::AudioProcessorValueTreeState::ButtonAttachment autoAttachment;

    std::vector<std::unique_ptr<LabeledKnob>> knobs;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeventhRiserAudioProcessorEditor)
};
