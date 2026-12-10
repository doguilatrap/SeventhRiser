#include "PluginProcessor.h"
#include "PluginEditor.h"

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

    layout.add (std::make_unique<P> (ID { "pitch", 1 },   "Pitch",    R (0.0f, 24.0f, 0.1f),  12.0f, unitAttr ("st")));
    layout.add (std::make_unique<P> (ID { "hp", 1 },      "HP Sweep", R (0.0f, 1.0f, 0.001f), 0.6f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "delay", 1 },   "Delay",    R (0.0f, 1.0f, 0.001f), 0.5f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "reverb", 1 },  "Reverb",   R (0.0f, 1.0f, 0.001f), 0.5f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "stutter", 1 }, "Stutter",  R (0.0f, 1.0f, 0.001f), 0.4f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "width", 1 },   "Width",    R (0.0f, 1.0f, 0.001f), 0.5f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "deess", 1 },   "De-Ess",   R (0.0f, 1.0f, 0.001f), 0.3f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "comp", 1 },    "Comp",     R (0.0f, 1.0f, 0.001f), 0.3f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "curve", 1 },   "Curve",    R (-1.0f, 1.0f, 0.001f), 0.3f, percentAttr()));
    layout.add (std::make_unique<P> (ID { "tail", 1 },    "Tail",     R (0.0f, 4.0f, 0.1f),   1.5f,  unitAttr ("s")));
    layout.add (std::make_unique<P> (ID { "mix", 1 },     "Mix",      R (0.0f, 1.0f, 0.001f), 1.0f,  percentAttr()));
    layout.add (std::make_unique<P> (ID { "out", 1 },     "Output",   R (-24.0f, 6.0f, 0.1f), 0.0f,  unitAttr ("dB")));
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
    pPitch   = apvts.getRawParameterValue ("pitch");
    pHp      = apvts.getRawParameterValue ("hp");
    pDelay   = apvts.getRawParameterValue ("delay");
    pReverb  = apvts.getRawParameterValue ("reverb");
    pStutter = apvts.getRawParameterValue ("stutter");
    pWidth   = apvts.getRawParameterValue ("width");
    pDeess   = apvts.getRawParameterValue ("deess");
    pComp    = apvts.getRawParameterValue ("comp");
    pCurve   = apvts.getRawParameterValue ("curve");
    pTail    = apvts.getRawParameterValue ("tail");
    pMix     = apvts.getRawParameterValue ("mix");
    pOut     = apvts.getRawParameterValue ("out");
    pAuto    = apvts.getRawParameterValue ("autostart");
}

bool SeventhRiserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SeventhRiserAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;

    const int needed = (int) (sr * kMaxClipSeconds);
    if (clip.getNumSamples() < needed)
    {
        clip.setSize (2, needed);
        clip.clear();
        clipLength.store (0);
    }

    wet.setSize (2, juce::jmax (samplesPerBlock, 512));

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (samplesPerBlock, 512), 2 };

    pitch.prepare (sr);
    delayLine.prepare (sr);
    comp.prepare (sr);
    deesser.prepare (spec);
    stutter.prepare (sr);

    for (auto& f : hp)
    {
        f.prepare (spec);
        f.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    }

    reverb.setSampleRate (sr);

    stateAtomic.store ((int) State::Idle);
    resetDsp();
}

void SeventhRiserAudioProcessor::resetDsp()
{
    pitch.reset();
    delayLine.reset();
    comp.reset();
    deesser.reset();
    stutter.reset();
    for (auto& f : hp)
        f.reset();
    reverb.reset();
    ratioS = 1.0f;
    prShaped = 0.0f;
}

//==============================================================================
void SeventhRiserAudioProcessor::startRecording()
{
    if (clip.getNumSamples() == 0)
        return;

    clipLength.store (0);
    recPos = 0;
    playProgress.store (0.0f);
    riseAmount.store (0.0f);
    stateAtomic.store ((int) State::Recording);
}

void SeventhRiserAudioProcessor::stopRecording()
{
    if (recPos < (int) (sampleRate * 0.1)) // meno di 0.1 s: scartata
    {
        recPos = 0;
        clipLength.store (0);
    }
    else
    {
        clipLength.store (recPos);
    }

    stateAtomic.store ((int) State::Idle);
}

void SeventhRiserAudioProcessor::startPlayback()
{
    if (clipLength.load() <= 0)
        return;

    resetDsp();
    playPos = 0;
    playProgress.store (0.0f);
    riseAmount.store (0.0f);
    stateAtomic.store ((int) State::Playing);
}

void SeventhRiserAudioProcessor::stopPlayback()
{
    stateAtomic.store ((int) State::Idle);
    playProgress.store (0.0f);
    riseAmount.store (0.0f);
}

void SeventhRiserAudioProcessor::handleCommand (int cmd)
{
    switch (cmd)
    {
        case CmdToggleRec:
            if (getRiserState() == State::Recording)
                stopRecording();
            else
                startRecording();
            break;

        case CmdPlay:
            if (getRiserState() == State::Recording)
                stopRecording();
            startPlayback();
            break;

        case CmdStop:
            if (getRiserState() == State::Recording)
                stopRecording();
            else
                stopPlayback();
            break;

        case CmdClear:
            stateAtomic.store ((int) State::Idle);
            clipLength.store (0);
            recPos = 0;
            playPos = 0;
            playProgress.store (0.0f);
            riseAmount.store (0.0f);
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

    bpm = juce::jlimit (30.0, 300.0, bpm);

    handleCommand (pendingCommand.exchange (0));

    // Auto start: parte da solo quando premi play nel DAW
    if (pAuto->load() > 0.5f && hostPlaying && ! wasHostPlaying
        && getRiserState() == State::Idle && clipLength.load() > 0)
        startPlayback();

    wasHostPlaying = hostPlaying;

    switch (getRiserState())
    {
        case State::Recording: recordBlock (buffer, n); break;
        case State::Playing:   renderRiser (buffer, n, bpm); break;
        case State::Idle:      break; // passthrough
    }
}

void SeventhRiserAudioProcessor::recordBlock (juce::AudioBuffer<float>& buffer, int n)
{
    const int cap = clip.getNumSamples();
    const int toWrite = juce::jmin (n, cap - recPos);

    if (toWrite > 0)
    {
        clip.copyFrom (0, recPos, buffer, 0, 0, toWrite);
        clip.copyFrom (1, recPos, buffer, 1, 0, toWrite);
        recPos += toWrite;
        clipLength.store (recPos);
    }

    if (recPos >= cap)
        stopRecording();
}

void SeventhRiserAudioProcessor::renderRiser (juce::AudioBuffer<float>& buffer, int n, double bpm)
{
    if (wet.getNumSamples() < n)
        wet.setSize (2, n, false, false, true);

    const int clipLen = juce::jmin (clipLength.load(), clip.getNumSamples());

    const float pitchSemis  = pPitch->load();
    const float hpAmt       = pHp->load();
    const float delayAmt    = pDelay->load();
    const float reverbAmt   = pReverb->load();
    const float stutterAmt  = pStutter->load();
    const float widthAmt    = pWidth->load();
    const float deessAmt    = pDeess->load();
    const float compAmt     = pComp->load();
    const float curve       = pCurve->load();
    const float mix         = pMix->load();
    const float outGain     = juce::Decibels::decibelsToGain (pOut->load());

    const int tailSamples = (int) (pTail->load() * sampleRate);
    const int total       = clipLen + tailSamples;
    const int fadeLen     = juce::jmax ((int) (0.01 * sampleRate), tailSamples / 2);

    const float beatSec = (float) (60.0 / bpm);
    const float expo    = std::pow (2.5f, curve); // curve > 0: parte piano e accelera

    const float* cl = clip.getReadPointer (0);
    const float* cr = clip.getReadPointer (1);
    float* wl = wet.getWritePointer (0);
    float* wr = wet.getWritePointer (1);
    float* L  = buffer.getWritePointer (0);
    float* R  = buffer.getWritePointer (1);

    const int startPos = playPos;
    int processed = 0;

    float pr = prShaped;
    float cyclesPerSec = 1.0f, depth = 0.0f, fb = 0.25f, delayWet = 0.0f, ratioTarget = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        if (playPos >= total)
            break;

        // parametri "a controllo" aggiornati ogni 32 campioni
        if ((i & 31) == 0)
        {
            const float p01 = clipLen > 0 ? juce::jlimit (0.0f, 1.0f, (float) playPos / (float) clipLen) : 1.0f;
            pr = std::pow (p01, expo);

            ratioTarget = std::pow (2.0f, pitchSemis * pr / 12.0f);

            const float hz = juce::jmin (20.0f * std::pow (300.0f, hpAmt * pr), (float) sampleRate * 0.45f);
            for (auto& f : hp)
                f.setCutoffFrequency (hz);

            // delay: da 1/4 a 1/16 mentre sale
            const float delaySamples = beatSec * (float) sampleRate * juce::jmap (pr, 1.0f, 0.25f);
            delayLine.setTarget (juce::jlimit (64.0f, (float) (sampleRate * 4.0), delaySamples));
            fb       = juce::jmin (0.85f, 0.25f + 0.6f * pr * delayAmt);
            delayWet = delayAmt * (0.2f + 0.6f * pr);

            // stutter: 1/4 -> 1/8 -> 1/16 -> 1/32
            const float step = pr < 0.25f ? 1.0f : pr < 0.5f ? 2.0f : pr < 0.75f ? 4.0f : 8.0f;
            cyclesPerSec = step / beatSec;
            depth = stutterAmt * juce::jlimit (0.0f, 1.0f, (pr - 0.1f) / 0.4f);
        }

        float l = playPos < clipLen ? cl[playPos] : 0.0f;
        float r = playPos < clipLen ? cr[playPos] : 0.0f;

        // 1) compressore
        comp.process (l, r, compAmt);

        // 2) pitch shift
        ratioS += (ratioTarget - ratioS) * 0.002f;
        {
            const float inL = l, inR = r;
            pitch.process (l, r, ratioS);
            const float pm = juce::jlimit (0.0f, 1.0f, (ratioS - 1.0f) * 30.0f); // evita il comb a ratio = 1
            l = inL + pm * (l - inL);
            r = inR + pm * (r - inR);
        }

        // 3) de-esser (dopo il pitch, dove le "S" diventano taglienti)
        deesser.process (l, r, deessAmt);

        // 4) high-pass sweep (2 filtri in serie = 24 dB/ott)
        l = hp[1].processSample (0, hp[0].processSample (0, l));
        r = hp[1].processSample (1, hp[0].processSample (1, r));

        // 5) stutter
        const float gate = stutter.next (cyclesPerSec, depth);
        l *= gate;
        r *= gate;

        // 6) delay ping-pong
        delayLine.process (l, r, fb, delayWet);

        wl[i] = l;
        wr[i] = r;

        ++playPos;
        ++processed;
    }

    if (processed > 0)
    {
        // 7) reverb sempre piu' grande e luminoso
        juce::Reverb::Parameters rp;
        rp.roomSize   = 0.35f + 0.6f * pr;
        rp.damping    = 0.5f - 0.35f * pr;
        rp.width      = 1.0f;
        rp.freezeMode = 0.0f;
        rp.dryLevel   = 1.0f;
        rp.wetLevel   = reverbAmt * (0.05f + 0.25f * pr);
        reverb.setParameters (rp);
        reverb.processStereo (wl, wr, processed);

        // 8) stereo width + fade finale + mix
        const float widen = 1.0f + widthAmt * pr * 2.5f;

        for (int i = 0; i < processed; ++i)
        {
            float l = wl[i], r = wr[i];

            const float m = 0.5f * (l + r);
            const float s = 0.5f * (l - r) * widen;
            l = m + s;
            r = m - s;

            const float fade = juce::jlimit (0.0f, 1.0f, (float) (total - (startPos + i)) / (float) fadeLen);
            const float g = fade * outGain;

            L[i] = L[i] * (1.0f - mix) + l * g * mix;
            R[i] = R[i] * (1.0f - mix) + r * g * mix;
        }
    }

    prShaped = pr;
    riseAmount.store (pr);
    playProgress.store (clipLen > 0 ? juce::jlimit (0.0f, 1.0f, (float) playPos / (float) clipLen) : 0.0f);

    if (playPos >= total)
        stopPlayback();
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
