#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP.h"

class SeventhRiserAudioProcessor : public juce::AudioProcessor
{
public:
    enum class State : int { Idle = 0, Recording = 1, Playing = 2 };
    enum Command : int { CmdNone = 0, CmdToggleRec, CmdPlay, CmdStop, CmdClear };

    static constexpr double kMaxClipSeconds = 30.0;

    SeventhRiserAudioProcessor();
    ~SeventhRiserAudioProcessor() override = default;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SeventhRiser"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Chiamati dalla UI (thread messaggi) -> eseguiti nel thread audio
    void sendCommand (Command c) { pendingCommand.store ((int) c); }

    // Letti dalla UI
    State  getRiserState() const   { return (State) stateAtomic.load(); }
    int    getClipLength() const   { return clipLength.load(); }
    double getSampleRateHz() const { return sampleRate; }
    float  getPlayProgress() const { return playProgress.load(); }
    float  getRiseAmount() const   { return riseAmount.load(); }
    const juce::AudioBuffer<float>& getClip() const { return clip; }

private:
    void handleCommand (int cmd);
    void startRecording();
    void stopRecording();
    void startPlayback();
    void stopPlayback();
    void resetDsp();
    void recordBlock (juce::AudioBuffer<float>& buffer, int n);
    void renderRiser (juce::AudioBuffer<float>& buffer, int n, double bpm);

    // parametri
    std::atomic<float>* pPitch   = nullptr;
    std::atomic<float>* pHp      = nullptr;
    std::atomic<float>* pDelay   = nullptr;
    std::atomic<float>* pReverb  = nullptr;
    std::atomic<float>* pStutter = nullptr;
    std::atomic<float>* pWidth   = nullptr;
    std::atomic<float>* pDeess   = nullptr;
    std::atomic<float>* pComp    = nullptr;
    std::atomic<float>* pCurve   = nullptr;
    std::atomic<float>* pTail    = nullptr;
    std::atomic<float>* pMix     = nullptr;
    std::atomic<float>* pOut     = nullptr;
    std::atomic<float>* pAuto    = nullptr;

    // clip registrata
    juce::AudioBuffer<float> clip;
    juce::AudioBuffer<float> wet;
    std::atomic<int>   stateAtomic { 0 };
    std::atomic<int>   clipLength { 0 };
    std::atomic<int>   pendingCommand { 0 };
    std::atomic<float> playProgress { 0.0f };
    std::atomic<float> riseAmount { 0.0f };
    int recPos = 0, playPos = 0;
    bool wasHostPlaying = false;
    double sampleRate = 44100.0;

    // DSP
    riser::PitchShifter pitch;
    riser::PingPongDelay delayLine;
    riser::SimpleCompressor comp;
    riser::DeEsser deesser;
    riser::StutterGate stutter;
    juce::dsp::StateVariableTPTFilter<float> hp[2];
    juce::Reverb reverb;
    float ratioS = 1.0f, prShaped = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeventhRiserAudioProcessor)
};
