#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::AudioParameterFloatAttributes percentAttr()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
                                          { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
            .withValueFromStringFunction ([] (const juce::String& s)
                                          { return s.getFloatValue() / 100.0f; });
    }

    juce::AudioParameterFloatAttributes unitAttr (const juce::String& unit)
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([unit] (float v, int)
                                          { return juce::String (v, 1) + " " + unit; })
            .withValueFromStringFunction ([] (const juce::String& s)
                                          { return s.getFloatValue(); });
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SeventhRiserAudioProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    using ID = juce::ParameterID;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // quanta voce catturare (dalla primissima parte)
    layout.add (std::make_unique<P> (ID { "capture", 1 }, "Capture", R (0.2f, 8.0f, 0.1f),  2.0f,  unitAttr ("s")));
    // durata della salita, in battute (la coda del riverbero)
    layout.add (std::make_unique<P> (ID { "length", 1 },  "Length",  R (0.5f, 32.0f, 0.5f), 4.0f,  unitAttr ("beats")));
    // decay del riverbero
    layout.add (std::make_unique<P> (ID { "decay", 1 },   "Decay",   R (0.5f, 1.0f, 0.001f), 0.92f, percentAttr()));
    // smorzamento alte frequenze (piu alto = piu scuro)
    layout.add (std::make_unique<P> (ID { "damp", 1 },    "Damp",    R (0.0f, 1.0f, 0.001f), 0.35f, percentAttr()));
    layout.add (std::make_unique<P> (ID { "width", 1 },   "Width",   R (0.0f, 1.0f, 0.001f), 1.0f,  percentAttr()));
    // stutter: ritmo che accelera verso la voce (1/4 -> 1/8 -> 1/16 -> 1/32)
    layout.add (std::make_unique<P> (ID { "stutter", 1 }, "Stutter", R (0.0f, 1.0f, 0.001f), 0.0f, percentAttr()));
    layout.add (std::make_unique<juce::AudioParameterChoice> (ID { "stutterrate", 1 }, "Stutter Rate",
                                                              juce::StringArray { "1/8", "1/16", "1/32" }, 2));
    layout.add (std::make_unique<P> (ID { "out", 1 },     "Output",  R (-24.0f, 6.0f, 0.1f), 0.0f,  unitAttr ("dB")));
    layout.add (std::make_unique<juce::AudioParameterBool> (ID { "autostart", 1 }, "Auto Start", false));

    return layout;
}

//==============================================================================
SeventhRiserAudioProcessor::SeventhRiserAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pCapture = apvts.getRawParameterValue ("capture");
    pLength  = apvts.getRawParameterValue ("length");
    pDecay   = apvts.getRawParameterValue ("decay");
    pDamp    = apvts.getRawParameterValue ("damp");
    pWidth   = apvts.getRawParameterValue ("width");
    pStutter = apvts.getRawParameterValue ("stutter");
    pStutterRate = apvts.getRawParameterValue ("stutterrate");
    pOut     = apvts.getRawParameterValue ("out");
    pAuto    = apvts.getRawParameterValue ("autostart");
}

bool SeventhRiserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SeventhRiserAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;

    const int clipNeeded  = (int) (sr * kMaxCaptureSeconds) + 1;
    const int swellNeeded = (int) (sr * (kMaxCaptureSeconds + kMaxTailSeconds)) + 1;

    if (clip.getNumSamples() < clipNeeded || swell.getNumSamples() < swellNeeded)
    {
        clip.setSize (2, clipNeeded);
        clip.clear();
        swell.setSize (2, swellNeeded);
        swell.clear();
        clipLength.store (0);
    }

    reverb.setSampleRate (sr);
    reverb.reset();

    // il riser va ricostruito: ripartiamo da zero
    stateAtomic.store ((int) State::Idle);
    swellReady.store (false);
    swellLength.store (0);
    ++buildGeneration;
    lastBuilt = BuildParams{};
    playAfterBuild = false;
    ringValue.store (0.0f);
}

//==============================================================================
// Registrazione
void SeventhRiserAudioProcessor::armRecording()
{
    if (clip.getNumSamples() == 0)
        return;

    playAfterBuild = false;
    ringValue.store (0.0f);
    stateAtomic.store ((int) State::Armed);
}

void SeventhRiserAudioProcessor::processArmed (juce::AudioBuffer<float>& buffer, int n)
{
    const float* L = buffer.getReadPointer (0);
    const float* R = buffer.getReadPointer (1);

    int idx = -1;
    for (int i = 0; i < n; ++i)
    {
        if (std::max (std::abs (L[i]), std::abs (R[i])) > 0.003f) // circa -50 dB
        {
            idx = i;
            break;
        }
    }

    if (idx < 0)
        return;

    // primo suono trovato: parte la cattura da qui
    recPos = 0;
    captureSamples = juce::jmax (1, (int) ((double) pCapture->load() * sampleRate));
    clipLength.store (0);
    swellReady.store (false);
    ++buildGeneration;
    lastBuilt = BuildParams{};
    stateAtomic.store ((int) State::Recording);

    writeCapture (buffer, idx, n);
}

void SeventhRiserAudioProcessor::writeCapture (juce::AudioBuffer<float>& buffer, int start, int n)
{
    const int cap = juce::jmin (clip.getNumSamples(), captureSamples);
    const int toWrite = juce::jmin (n - start, cap - recPos);

    if (toWrite > 0)
    {
        clip.copyFrom (0, recPos, buffer, 0, start, toWrite);
        clip.copyFrom (1, recPos, buffer, 1, start, toWrite);
        recPos += toWrite;
        clipLength.store (recPos);
    }

    if (recPos >= cap)
        finishRecording();
}

void SeventhRiserAudioProcessor::finishRecording()
{
    if (recPos < (int) (sampleRate * 0.1)) // meno di 0.1 s: scartata
    {
        recPos = 0;
        clipLength.store (0);
        playAfterBuild = false;
    }
    else
    {
        clipLength.store (recPos);
    }

    stateAtomic.store ((int) State::Idle);
}

//==============================================================================
// Costruzione del riser: reverse -> reverb lungo con coda -> reverse
SeventhRiserAudioProcessor::BuildParams SeventhRiserAudioProcessor::currentBuildParams (double bpm) const
{
    BuildParams p;
    p.beats   = pLength->load();
    p.decay   = pDecay->load();
    p.damp    = pDamp->load();
    p.width   = pWidth->load();
    p.bpm     = (float) bpm;
    p.clipLen = clipLength.load();
    p.stutter = pStutter->load();
    p.maxStep = 2 << juce::jlimit (0, 2, juce::roundToInt (pStutterRate->load()));
    return p;
}

void SeventhRiserAudioProcessor::startBuild (const BuildParams& p)
{
    building = p;
    swellReady.store (false);
    ++buildGeneration;

    const double tailSec = juce::jlimit (0.25, kMaxTailSeconds, (double) p.beats * 60.0 / (double) p.bpm);
    buildTotal  = juce::jmin (p.clipLen + (int) (tailSec * sampleRate), swell.getNumSamples());
    tailSamples = buildTotal - p.clipLen;
    buildPos = 0;

    swellTail.store (tailSamples);
    swellLength.store (buildTotal);

    juce::Reverb::Parameters rp;
    rp.roomSize   = p.decay;
    rp.damping    = p.damp;
    rp.width      = p.width;
    rp.wetLevel   = 0.33f;
    rp.dryLevel   = 0.0f;   // solo riverbero
    rp.freezeMode = 0.0f;

    reverb.reset();
    reverb.setParameters (rp);

    ringValue.store (0.0f);
    stateAtomic.store ((int) State::Building);
}

void SeventhRiserAudioProcessor::buildStep()
{
    const int chunk = juce::jmin (8192, buildTotal - buildPos);

    if (chunk > 0)
    {
        float* swL = swell.getWritePointer (0) + buildPos;
        float* swR = swell.getWritePointer (1) + buildPos;
        const float* cl = clip.getReadPointer (0);
        const float* cr = clip.getReadPointer (1);
        const int clipLen = building.clipLen;

        // 1) clip al contrario, seguita da silenzio (la coda del riverbero)
        for (int i = 0; i < chunk; ++i)
        {
            const int src = clipLen - 1 - (buildPos + i);
            swL[i] = src >= 0 ? cl[src] : 0.0f;
            swR[i] = src >= 0 ? cr[src] : 0.0f;
        }

        // 2) riverbero con decay alto
        reverb.processStereo (swL, swR, chunk);
        buildPos += chunk;
    }

    ringValue.store (buildTotal > 0 ? (float) buildPos / (float) buildTotal : 1.0f);

    if (buildPos >= buildTotal)
        finishBuild();
}

void SeventhRiserAudioProcessor::finishBuild()
{
    float* a = swell.getWritePointer (0);
    float* b = swell.getWritePointer (1);

    // 3) reverse di nuovo: la coda del riverbero ora sale verso la voce
    std::reverse (a, a + buildTotal);
    std::reverse (b, b + buildTotal);

    // 4) stutter: tagli ritmici sincronizzati al BPM che accelerano verso la voce
    if (building.stutter > 0.001f)
    {
        const float beatSec = 60.0f / building.bpm;
        const float smoothCoef = 1.0f - std::exp (-1.0f / (0.0012f * (float) sampleRate));
        float phase = 0.0f, smoothed = 1.0f;

        for (int i = 0; i < buildTotal; ++i)
        {
            // avanzamento della salita: 0 all'inizio del file, 1 dove entra la voce
            const float p = tailSamples > 0 ? juce::jmin (1.0f, (float) i / (float) tailSamples) : 1.0f;

            float step = p < 0.25f ? 1.0f : p < 0.5f ? 2.0f : p < 0.75f ? 4.0f : 8.0f;
            step = juce::jmin (step, (float) building.maxStep);

            const float depth = building.stutter * juce::jlimit (0.0f, 1.0f, (p - 0.1f) / 0.4f);

            phase += (step / beatSec) / (float) sampleRate;
            phase -= std::floor (phase);

            const float target = phase < 0.6f ? 1.0f : 0.0f;
            smoothed += (target - smoothed) * smoothCoef;

            const float gain = 1.0f - depth * (1.0f - smoothed);
            a[i] *= gain;
            b[i] *= gain;
        }
    }

    float peak = 0.0f;
    for (int i = 0; i < buildTotal; ++i)
        peak = std::max ({ peak, std::abs (a[i]), std::abs (b[i]) });

    const float norm = peak > 1.0e-6f ? 0.9f / peak : 1.0f;
    for (int i = 0; i < buildTotal; ++i)
    {
        a[i] *= norm;
        b[i] *= norm;
    }

    // micro fade per evitare click
    const int fadeIn = juce::jmin (buildTotal, (int) (0.01 * sampleRate));
    for (int i = 0; i < fadeIn; ++i)
    {
        const float g = (float) i / (float) fadeIn;
        a[i] *= g;
        b[i] *= g;
    }

    const int fadeOut = juce::jmin (buildTotal, (int) (0.003 * sampleRate));
    for (int i = 0; i < fadeOut; ++i)
    {
        const float g = (float) i / (float) fadeOut;
        a[buildTotal - 1 - i] *= g;
        b[buildTotal - 1 - i] *= g;
    }

    lastBuilt = building;
    swellReady.store (true);
    ++buildGeneration;
    ringValue.store (0.0f);
    stateAtomic.store ((int) State::Idle);

    if (playAfterBuild)
    {
        playAfterBuild = false;
        startPlayback();
    }
}

//==============================================================================
// Riproduzione (anteprima)
void SeventhRiserAudioProcessor::startPlayback()
{
    if (! swellReady.load())
        return;

    playPos = 0;
    ringValue.store (0.0f);
    stateAtomic.store ((int) State::Playing);
}

void SeventhRiserAudioProcessor::stopPlayback()
{
    stateAtomic.store ((int) State::Idle);
    ringValue.store (0.0f);
}

void SeventhRiserAudioProcessor::renderPlayback (juce::AudioBuffer<float>& buffer, int n)
{
    const int len = juce::jmin (swellLength.load(), swell.getNumSamples());
    const float g = juce::Decibels::decibelsToGain (pOut->load());

    const float* s0 = swell.getReadPointer (0);
    const float* s1 = swell.getReadPointer (1);
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // il riser si somma all'ingresso: la voce del progetto continua a passare
    for (int i = 0; i < n && playPos < len; ++i, ++playPos)
    {
        L[i] += g * s0[playPos];
        R[i] += g * s1[playPos];
    }

    ringValue.store (len > 0 ? (float) playPos / (float) len : 0.0f);

    if (playPos >= len)
        stopPlayback();
}

//==============================================================================
void SeventhRiserAudioProcessor::handleCommand (int cmd)
{
    switch (cmd)
    {
        case CmdRec:
            switch (getRiserState())
            {
                case State::Armed:     stateAtomic.store ((int) State::Idle); break;
                case State::Recording: finishRecording(); break;
                default:               armRecording(); break;
            }
            break;

        case CmdPlay:
            switch (getRiserState())
            {
                case State::Recording:
                    finishRecording();
                    playAfterBuild = true;
                    break;
                case State::Idle:
                    if (swellReady.load())
                        startPlayback();
                    else if (clipLength.load() > 0)
                        playAfterBuild = true;
                    break;
                case State::Building:  playAfterBuild = true; break;
                case State::Playing:   startPlayback(); break;
                case State::Armed:     break;
            }
            break;

        case CmdStop:
            playAfterBuild = false;
            switch (getRiserState())
            {
                case State::Playing:   stopPlayback(); break;
                case State::Recording: finishRecording(); break;
                case State::Armed:     stateAtomic.store ((int) State::Idle); break;
                default: break;
            }
            break;

        case CmdClear:
            stateAtomic.store ((int) State::Idle);
            clipLength.store (0);
            swellLength.store (0);
            swellReady.store (false);
            ++buildGeneration;
            lastBuilt = BuildParams{};
            playAfterBuild = false;
            ringValue.store (0.0f);
            break;

        default:
            break;
    }
}

//==============================================================================
void SeventhRiserAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;

    double bpm = 120.0;
    bool hostPlaying = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm())
                bpm = *b;
        }
    }

    bpm = juce::jlimit (30.0, 300.0, std::round (bpm * 10.0) / 10.0);

    handleCommand (pendingCommand.exchange (0));

    // Auto start: il riser parte quando premi play nel DAW
    if (pAuto->load() > 0.5f && hostPlaying && ! wasHostPlaying
        && getRiserState() == State::Idle && swellReady.load())
        startPlayback();

    wasHostPlaying = hostPlaying;

    auto st = getRiserState();

    // Se cambi manopole (o il tempo), il riser si ricostruisce da solo
    if (st == State::Idle && clipLength.load() > 0)
    {
        const auto p = currentBuildParams (bpm);
        if (! (p == lastBuilt))
        {
            startBuild (p);
            st = State::Building;
        }
    }
    else if (st == State::Building)
    {
        const auto p = currentBuildParams (bpm);
        if (! (p == building))
            startBuild (p);
    }

    switch (st)
    {
        case State::Idle:      break; // passthrough
        case State::Armed:     processArmed (buffer, n); break;
        case State::Recording: writeCapture (buffer, 0, n); break;
        case State::Building:  buildStep(); break;
        case State::Playing:   renderPlayback (buffer, n); break;
    }
}

//==============================================================================
juce::File SeventhRiserAudioProcessor::exportWav (const juce::File& target)
{
    if (! swellReady.load())
        return {};

    const int gen = buildGeneration.load();
    const int len = juce::jmin (swellLength.load(), swell.getNumSamples());
    if (len <= 0)
        return {};

    juce::AudioBuffer<float> copy (2, len);
    for (int ch = 0; ch < 2; ++ch)
        copy.copyFrom (ch, 0, swell, ch, 0, len);

    // se nel frattempo e' ripartita una costruzione, la copia non e' valida
    if (gen != buildGeneration.load() || ! swellReady.load())
        return {};

    target.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (target.createOutputStream());
    if (stream == nullptr)
        return {};

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        return {};

    stream.release(); // ora lo possiede il writer
    writer->writeFromAudioSampleBuffer (copy, 0, len);
    writer.reset();

    return target;
}

//==============================================================================
juce::AudioProcessorEditor* SeventhRiserAudioProcessor::createEditor()
{
    return new SeventhRiserAudioProcessorEditor (*this);
}

void SeventhRiserAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SeventhRiserAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SeventhRiserAudioProcessor();
}
