#pragma once

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace riser
{

//==============================================================================
// Pitch shifter granulare (due tap con finestra di Hann sfasati di 0.5).
// Semplice e leggero: va benissimo per un riser vocale.
class PitchShifter
{
public:
    void prepare (double sampleRate)
    {
        const int size = juce::nextPowerOfTwo ((int) (sampleRate * 0.25));
        mask = size - 1;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.0f);
        window = (float) (sampleRate * 0.06);
        reset();
    }

    void reset()
    {
        for (auto& b : buf)
            std::fill (b.begin(), b.end(), 0.0f);
        writePos = 0;
        phase = 0.0f;
    }

    void process (float& l, float& r, float ratio)
    {
        buf[0][(size_t) writePos] = l;
        buf[1][(size_t) writePos] = r;

        float outL = 0.0f, outR = 0.0f;

        for (int tap = 0; tap < 2; ++tap)
        {
            float ph = phase + 0.5f * (float) tap;
            if (ph >= 1.0f)
                ph -= 1.0f;

            const float win = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * ph);
            const float delay = ph * window + 2.0f;

            float rp = (float) writePos - delay;
            if (rp < 0.0f)
                rp += (float) (mask + 1);

            const int i0 = ((int) rp) & mask;
            const int i1 = (i0 + 1) & mask;
            const float frac = rp - std::floor (rp);

            outL += win * (buf[0][(size_t) i0] + frac * (buf[0][(size_t) i1] - buf[0][(size_t) i0]));
            outR += win * (buf[1][(size_t) i0] + frac * (buf[1][(size_t) i1] - buf[1][(size_t) i0]));
        }

        writePos = (writePos + 1) & mask;
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);

        l = outL;
        r = outR;
    }

private:
    std::vector<float> buf[2];
    int writePos = 0, mask = 0;
    float phase = 0.0f, window = 2048.0f;
};

//==============================================================================
// Delay ping-pong stereo, tempo gestito da fuori (in campioni).
class PingPongDelay
{
public:
    void prepare (double sampleRate)
    {
        const int size = juce::nextPowerOfTwo ((int) (sampleRate * 4.5));
        mask = size - 1;
        bufL.assign ((size_t) size, 0.0f);
        bufR.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        writePos = 0;
        needsSnap = true;
    }

    void setTarget (float samples)
    {
        target = samples;
        if (needsSnap)
        {
            timeSamples = samples;
            needsSnap = false;
        }
    }

    void process (float& l, float& r, float feedback, float wet)
    {
        timeSamples += (target - timeSamples) * 0.0003f;

        const float dl = read (bufL, timeSamples);
        const float dr = read (bufR, timeSamples);

        bufL[(size_t) writePos] = 0.5f * (l + r) + feedback * dr;
        bufR[(size_t) writePos] = dl;

        l += wet * dl;
        r += wet * dr;

        writePos = (writePos + 1) & mask;
    }

private:
    float read (const std::vector<float>& b, float delaySamples) const
    {
        float rp = (float) writePos - delaySamples;
        if (rp < 0.0f)
            rp += (float) (mask + 1);

        const int i0 = ((int) rp) & mask;
        const int i1 = (i0 + 1) & mask;
        const float f = rp - std::floor (rp);
        return b[(size_t) i0] + f * (b[(size_t) i1] - b[(size_t) i0]);
    }

    std::vector<float> bufL, bufR;
    int writePos = 0, mask = 0;
    float timeSamples = 1000.0f, target = 1000.0f;
    bool needsSnap = true;
};

//==============================================================================
// Piccolo compressore in ingresso (stereo linkato). amount 0..1
class SimpleCompressor
{
public:
    void prepare (double sampleRate)
    {
        attack  = std::exp (-1.0f / (0.005f * (float) sampleRate));
        release = std::exp (-1.0f / (0.120f * (float) sampleRate));
        reset();
    }

    void reset() { env = 0.0f; }

    void process (float& l, float& r, float amount)
    {
        if (amount < 0.01f)
            return;

        const float level = std::max (std::abs (l), std::abs (r));
        env = level > env ? attack * env + (1.0f - attack) * level
                          : release * env + (1.0f - release) * level;

        const float thresholdDb = -6.0f - 24.0f * amount;
        const float ratio       = 2.0f + 4.0f * amount;
        const float envDb       = juce::Decibels::gainToDecibels (env, -100.0f);
        const float over        = std::max (0.0f, envDb - thresholdDb);
        const float reductionDb = -over * (1.0f - 1.0f / ratio);
        const float makeupDb    = -thresholdDb * (1.0f - 1.0f / ratio) * 0.4f;
        const float g           = juce::Decibels::decibelsToGain (reductionDb + makeupDb);

        l *= g;
        r *= g;
    }

private:
    float attack = 0.99f, release = 0.999f, env = 0.0f;
};

//==============================================================================
// De-esser a banda singola (sopra 6 kHz). amount 0..1
class DeEsser
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        hp.prepare (spec);
        hp.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        hp.setCutoffFrequency (6000.0f);
        attack  = std::exp (-1.0f / (0.001f * (float) spec.sampleRate));
        release = std::exp (-1.0f / (0.050f * (float) spec.sampleRate));
        reset();
    }

    void reset()
    {
        hp.reset();
        env = 0.0f;
    }

    void process (float& l, float& r, float amount)
    {
        const float bl = hp.processSample (0, l);
        const float br = hp.processSample (1, r);

        if (amount < 0.01f)
            return;

        const float level = std::max (std::abs (bl), std::abs (br));
        env = level > env ? attack * env + (1.0f - attack) * level
                          : release * env + (1.0f - release) * level;

        const float threshold = juce::jmap (amount, 0.5f, 0.02f);
        const float g = env > threshold ? threshold / env : 1.0f;

        l -= bl * (1.0f - g);
        r -= br * (1.0f - g);
    }

private:
    juce::dsp::StateVariableTPTFilter<float> hp;
    float attack = 0.9f, release = 0.999f, env = 0.0f;
};

//==============================================================================
// Gate ritmico (stutter) con bordi addolciti.
class StutterGate
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        smoothCoef = 1.0f - std::exp (-1.0f / (0.0012f * (float) sr));
        reset();
    }

    void reset()
    {
        phase = 0.0f;
        smoothed = 1.0f;
    }

    float next (float cyclesPerSecond, float depth)
    {
        phase += cyclesPerSecond / (float) sampleRate;
        phase -= std::floor (phase);

        const float target = phase < 0.6f ? 1.0f : 0.0f;
        smoothed += (target - smoothed) * smoothCoef;
        return 1.0f - depth * (1.0f - smoothed);
    }

private:
    double sampleRate = 44100.0;
    float phase = 0.0f, smoothed = 1.0f, smoothCoef = 0.05f;
};

} // namespace riser
