#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "NeonLookAndFeel.h"
#include "PluginProcessor.h"

//==============================================================================
// Manopola con etichetta sopra e valore sotto
class LabeledKnob : public juce::Component
{
public:
    LabeledKnob (juce::AudioProcessorValueTreeState& apvts,
                 const juce::String& paramId, const juce::String& labelText)
        : attachment (apvts, paramId, slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        addAndMakeVisible (slider);

        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (neon::makeFont (12.0f, true, 0.15f));
        label.setColour (juce::Label::textColourId, neon::violet.brighter (0.4f));
        addAndMakeVisible (label);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromTop (18));
        slider.setBounds (b);
    }

private:
    juce::Slider slider;
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

//==============================================================================
// Pulsante che si puo' trascinare nel playlist di FL Studio: porta con se il WAV
class DragButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    std::function<juce::File()> prepareFile;

    void mouseDrag (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseDrag (e);

        if (dragging || e.getDistanceFromDragStart() < 8 || ! prepareFile)
            return;

        const auto f = prepareFile();
        if (! f.existsAsFile())
            return;

        dragging = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                    [this] { dragging = false; });
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        dragging = false;
        juce::TextButton::mouseUp (e);
    }

private:
    bool dragging = false;
};

//==============================================================================
// Mostra il riser finito (o la voce catturata) con playhead
class WaveformView : public juce::Component
{
public:
    explicit WaveformView (SeventhRiserAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using S = SeventhRiserAudioProcessor::State;

        auto r = getLocalBounds().toFloat();
        g.setColour (neon::panel);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (neon::border);
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

        auto area = r.reduced (16.0f, 28.0f);

        // griglia HUD
        g.setColour (neon::border.withAlpha (0.5f));
        for (int i = 1; i < 8; ++i)
            g.drawVerticalLine ((int) (area.getX() + area.getWidth() * (float) i / 8.0f),
                                area.getY(), area.getBottom());
        g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());

        const auto state = proc.getRiserState();
        const bool ready = proc.isSwellReady();
        const float pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);

        juce::String stateText = state == S::Armed     ? "WAITING FOR VOICE"
                               : state == S::Recording ? "RECORDING"
                               : state == S::Building  ? "BUILDING"
                               : state == S::Playing   ? "RISING"
                               : ready                 ? "READY" : "EMPTY";

        g.setFont (neon::makeFont (12.0f, true, 0.2f));
        const bool hot = state == S::Armed || state == S::Recording;
        g.setColour (hot ? neon::rec.withAlpha (0.5f + 0.5f * pulse)
                         : state == S::Playing || state == S::Building ? neon::cyan : neon::violet);
        g.drawText (stateText, r.reduced (16.0f, 6.0f).toNearestInt(), juce::Justification::topRight);

        if (ready)
        {
            const int len = juce::jmin (proc.getSwellLength(), proc.getSwell().getNumSamples());
            drawPeaks (g, area, proc.getSwell(), len);

            // dove inizia la voce nel file
            const int tail = proc.getSwellTail();
            if (len > 0 && tail > 0 && tail < len)
            {
                const float mx = area.getX() + area.getWidth() * (float) tail / (float) len;
                g.setColour (neon::violet.withAlpha (0.35f));
                g.fillRect (mx - 3.0f, area.getY(), 6.0f, area.getHeight());
                g.setColour (neon::violet);
                g.fillRect (mx - 1.0f, area.getY(), 2.0f, area.getHeight());

                g.setFont (neon::makeFont (11.0f, true, 0.15f));
                g.drawText ("VOCAL", juce::Rectangle<float> (mx + 6.0f, area.getY() - 18.0f, 80.0f, 16.0f).toNearestInt(),
                            juce::Justification::centredLeft);
            }

            g.setColour (neon::text.withAlpha (0.6f));
            g.setFont (neon::makeFont (11.0f, false, 0.1f));
            g.drawText ("FILE STARTS " + juce::String (proc.getTailBeats(), 1) + " BEATS BEFORE THE VOCAL",
                        r.reduced (16.0f, 6.0f).toNearestInt(), juce::Justification::bottomLeft);

            if (state == S::Playing)
            {
                const float px = area.getX() + proc.getRingValue() * area.getWidth();
                g.setColour (neon::cyan.withAlpha (0.08f));
                g.fillRect (area.getX(), area.getY(), px - area.getX(), area.getHeight());
                g.setColour (neon::cyan.withAlpha (0.25f));
                g.fillRect (px - 3.0f, area.getY(), 6.0f, area.getHeight());
                g.setColour (neon::cyan);
                g.fillRect (px - 1.0f, area.getY(), 2.0f, area.getHeight());
            }
        }
        else if ((state == S::Recording || state == S::Building) && proc.getClipLength() > 0)
        {
            drawPeaks (g, area, proc.getClip(), juce::jmin (proc.getClipLength(), proc.getClip().getNumSamples()));
        }
        else
        {
            g.setColour (neon::text.withAlpha (0.45f));
            g.setFont (neon::makeFont (14.0f, false, 0.1f));
            g.drawText (state == S::Armed ? "PRESS PLAY IN FL STUDIO: CAPTURE STARTS AT THE FIRST SOUND"
                                          : "PRESS REC, THEN PLAY THE START OF THE VOCAL",
                        area.toNearestInt(), juce::Justification::centred);
        }
    }

private:
    static void drawPeaks (juce::Graphics& g, juce::Rectangle<float> area,
                           const juce::AudioBuffer<float>& buf, int len)
    {
        if (len <= 0)
            return;

        const float* dl = buf.getReadPointer (0);
        const float* dr = buf.getReadPointer (1);
        const int bins = juce::jmax (1, (int) area.getWidth());

        g.setGradientFill (juce::ColourGradient (neon::violet, area.getX(), 0.0f,
                                                 neon::cyan, area.getRight(), 0.0f, false));

        for (int x = 0; x < bins; ++x)
        {
            const int s0 = (int) ((juce::int64) x * len / bins);
            const int s1 = juce::jmax (s0 + 1, (int) ((juce::int64) (x + 1) * len / bins));
            const int step = juce::jmax (1, (s1 - s0) / 24);

            float pk = 0.0f;
            for (int s = s0; s < s1 && s < len; s += step)
                pk = juce::jmax (pk, std::abs (dl[s]), std::abs (dr[s]));

            const float h = juce::jmax (1.0f, pk * area.getHeight() * 0.5f);
            g.fillRect (area.getX() + (float) x, area.getCentreY() - h, 1.0f, h * 2.0f);
        }
    }

    SeventhRiserAudioProcessor& proc;
};

//==============================================================================
// Anello centrale: avanzamento della costruzione o della riproduzione
class RiseRing : public juce::Component
{
public:
    explicit RiseRing (SeventhRiserAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (24.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
        const auto c = b.getCentre();

        const float start = -2.356f, end = 2.356f; // +-135 gradi
        const float v = juce::jlimit (0.0f, 1.0f, proc.getRingValue());
        const float angle = start + v * (end - start);
        const bool building = proc.getRiserState() == SeventhRiserAudioProcessor::State::Building;

        juce::Path track;
        track.addCentredArc (c.x, c.y, radius, radius, 0.0f, start, end, true);
        g.setColour (neon::border);
        g.strokePath (track, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        if (v > 0.001f)
        {
            juce::Path value;
            value.addCentredArc (c.x, c.y, radius, radius, 0.0f, start, angle, true);

            g.setColour (neon::cyan.withAlpha (0.10f));
            g.strokePath (value, juce::PathStrokeType (26.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
            g.setColour (neon::violet.withAlpha (0.18f));
            g.strokePath (value, juce::PathStrokeType (18.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

            g.setGradientFill (juce::ColourGradient (neon::violet, b.getX(), b.getBottom(),
                                                     neon::cyan, b.getRight(), b.getY(), false));
            g.strokePath (value, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        g.setColour (juce::Colours::white);
        g.setFont (neon::makeFont (40.0f, true));
        g.drawText (juce::String (juce::roundToInt (v * 100.0f)) + "%",
                    juce::Rectangle<float> (c.x - 70.0f, c.y - 32.0f, 140.0f, 50.0f).toNearestInt(),
                    juce::Justification::centred);

        g.setColour (neon::cyan);
        g.setFont (neon::makeFont (14.0f, true, 0.4f));
        g.drawText (building ? "BUILD" : "RISE",
                    juce::Rectangle<float> (c.x - 70.0f, c.y + 16.0f, 140.0f, 20.0f).toNearestInt(),
                    juce::Justification::centred);
    }

private:
    SeventhRiserAudioProcessor& proc;
};
