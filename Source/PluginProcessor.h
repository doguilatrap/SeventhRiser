#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

// SeventhRiser: crea un "reverse reverb riser" da una voce.
//   1. REC: cattura la primissima parte della voce (parte dal primo suono)
//   2. il plugin inverte la clip, applica un riverbero con decay lungo,
//      renderizza anche la coda ("leave remainder") e inverte di nuovo
//   3. PLAY per ascoltare, SAVE WAV / DRAG WAV per portarlo nel playlist
class SeventhRiserAudioProcessor : public juce::AudioProcessor
{
public:
    enum class State : int { Idle = 0, Armed, Recording, Building, Playing };
    enum Command : int { CmdNone = 0, CmdRec, CmdPlay, CmdStop, CmdClear };

    static constexpr double kMaxCaptureSeconds = 8.0;
    static constexpr double kMaxTailSeconds = 12.0;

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
    double getTailLengthSeconds() const override { return 0.0; }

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

    // Chiamati dalla UI (thread messaggi), eseguiti nel thread audio
    void sendCommand (Command c) { pendingCommand.store ((int) c); }

    // Letti dalla UI
    State  getRiserState() const   { return (State) stateAtomic.load(); }
    int    getClipLength() const   { return clipLength.load(); }
    int    getSwellLength() const  { return swellLength.load(); }
    int    getSwellTail() const    { return swellTail.load(); }
    bool   isSwellReady() const    { return swellReady.load(); }
    float  getRingValue() const    { return ringValue.load(); }
    float  getTailBeats() const    { return pLength->load(); }
    double getSampleRateHz() const { return sampleRate; }
    const juce::AudioBuffer<float>& getClip() const  { return clip; }
    const juce::AudioBuffer<float>& getSwell() const { return swell; }

    // Scrive il riser come WAV 24 bit. Ritorna il file, o File() se non e' pronto.
    juce::File exportWav (const juce::File& target);

private:
    struct BuildParams
    {
        float beats = 0.0f, decay = 0.0f, damp = 0.0f, width = 0.0f, bpm = 0.0f, stutter = 0.0f;
        int clipLen = 0, maxStep = 0;

        bool operator== (const BuildParams& o) const
        {
            return beats == o.beats && decay == o.decay && damp == o.damp
                && width == o.width && bpm == o.bpm && clipLen == o.clipLen
                && stutter == o.stutter && maxStep == o.maxStep;
        }
    };

    void handleCommand (int cmd);
    void armRecording();
    void processArmed (juce::AudioBuffer<float>& buffer, int n);
    void writeCapture (juce::AudioBuffer<float>& buffer, int start, int n);
    void finishRecording();

    BuildParams currentBuildParams (double bpm) const;
    void startBuild (const BuildParams& p);
    void buildStep();
    void finishBuild();

    void startPlayback();
    void stopPlayback();
    void renderPlayback (juce::AudioBuffer<float>& buffer, int n);

    // parametri
    std::atomic<float>* pCapture = nullptr;
    std::atomic<float>* pLength  = nullptr;
    std::atomic<float>* pDecay   = nullptr;
    std::atomic<float>* pDamp    = nullptr;
    std::atomic<float>* pWidth   = nullptr;
    std::atomic<float>* pStutter = nullptr;
    std::atomic<float>* pStutterRate = nullptr;
    std::atomic<float>* pOut     = nullptr;
    std::atomic<float>* pAuto    = nullptr;

    // audio
    juce::AudioBuffer<float> clip;   // la voce catturata
    juce::AudioBuffer<float> swell;  // il riser finito
    juce::Reverb reverb;

    std::atomic<int>   stateAtomic { 0 };
    std::atomic<int>   pendingCommand { 0 };
    std::atomic<int>   clipLength { 0 };
    std::atomic<int>   swellLength { 0 };
    std::atomic<int>   swellTail { 0 };
    std::atomic<int>   buildGeneration { 0 };
    std::atomic<bool>  swellReady { false };
    std::atomic<float> ringValue { 0.0f };

    int recPos = 0, captureSamples = 0;
    int playPos = 0;
    int buildPos = 0, buildTotal = 0, tailSamples = 0;
    bool playAfterBuild = false;
    bool wasHostPlaying = false;
    BuildParams lastBuilt, building;
    double sampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeventhRiserAudioProcessor)
};
