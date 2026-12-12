#include "PluginEditor.h"

SeventhRiserAudioProcessorEditor::SeventhRiserAudioProcessorEditor (SeventhRiserAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      wave (p),
      ring (p),
      autoAttachment (p.apvts, "autostart", autoToggle)
{
    setLookAndFeel (&lnf);
    setResizable (true, true);
    setResizeLimits (560, 380, 1200, 800);
    setSize (720, 480);

    addAndMakeVisible (wave);
    addAndMakeVisible (ring);

    recButton.setName ("rec");
    for (auto* b : { &recButton, &playButton, &stopButton, &clearButton })
        addAndMakeVisible (*b);
    addAndMakeVisible (autoToggle);

    using P = SeventhRiserAudioProcessor;
    recButton.onClick   = [this] { processor.sendCommand (P::CmdToggleRec); };
    playButton.onClick  = [this] { processor.sendCommand (P::CmdPlay); };
    stopButton.onClick  = [this] { processor.sendCommand (P::CmdStop); };
    clearButton.onClick = [this] { processor.sendCommand (P::CmdClear); };

    struct KnobDef { const char* id; const char* label; };
    const KnobDef defs[] = {
        { "pitch",   "PITCH"    }, { "hp",     "HP SWEEP" }, { "delay", "DELAY"  },
        { "reverb",  "REVERB"   }, { "stutter","STUTTER"  }, { "width", "WIDTH"  },
        { "deess",   "DE-ESS"   }, { "comp",   "COMP"     }, { "curve", "CURVE"  },
        { "tail",    "TAIL"     }, { "mix",    "MIX"      }, { "out",   "OUTPUT" }
    };

    for (auto& d : defs)
    {
        knobs.push_back (std::make_unique<LabeledKnob> (processor.apvts, d.id, d.label));
        addAndMakeVisible (*knobs.back());
    }

    startTimerHz (30);
}

SeventhRiserAudioProcessorEditor::~SeventhRiserAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SeventhRiserAudioProcessorEditor::timerCallback()
{
    using S = SeventhRiserAudioProcessor::State;
    const auto state = processor.getRiserState();

    recButton.setToggleState (state == S::Recording, juce::dontSendNotification);
    recButton.setButtonText (state == S::Recording ? "STOP REC" : "REC");
    playButton.setToggleState (state == S::Playing, juce::dontSendNotification);

    wave.repaint();
    ring.repaint();
}

void SeventhRiserAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto w = (float) getWidth();
    const auto h = (float) getHeight();

    g.setGradientFill (juce::ColourGradient (neon::bg0, 0.0f, 0.0f, neon::bg1, 0.0f, h, false));
    g.fillAll();

    // griglia HUD
    g.setColour (neon::violet.withAlpha (0.05f));
    for (int x = 0; x < getWidth(); x += 30)
        g.drawVerticalLine (x, 0.0f, h);
    for (int y = 0; y < getHeight(); y += 30)
        g.drawHorizontalLine (y, 0.0f, w);

    // bagliore in alto a destra
    g.setGradientFill (juce::ColourGradient (neon::violet.withAlpha (0.20f), w, 0.0f,
                                             neon::violet.withAlpha (0.0f), w - 450.0f, 230.0f, true));
    g.fillRect (getLocalBounds());

    // logo
    const auto logoFont = neon::makeFont (30.0f, true, 0.25f);
    const float w1 = neon::textWidth (logoFont, "SEVENTH");
    g.setFont (logoFont);
    g.setColour (neon::text);
    g.drawText ("SEVENTH", juce::Rectangle<float> (30.0f, 14.0f, w1 + 6.0f, 36.0f).toNearestInt(),
                juce::Justification::centredLeft);
    g.setColour (neon::cyan);
    g.drawText ("RISER", juce::Rectangle<float> (30.0f + w1 + 14.0f, 14.0f, 200.0f, 36.0f).toNearestInt(),
                juce::Justification::centredLeft);

    g.setColour (neon::violet.withAlpha (0.8f));
    g.setFont (neon::makeFont (12.0f, true, 0.3f));
    g.drawText ("VOCAL RISER ENGINE", juce::Rectangle<int> (getWidth() - 330, 14, 300, 36),
                juce::Justification::centredRight);

    // linea sotto l'header
    g.setGradientFill (juce::ColourGradient (neon::violet, 30.0f, 0.0f, neon::cyan, w - 30.0f, 0.0f, false));
    g.fillRect (30.0f, 58.0f, w - 60.0f, 2.0f);
}

void SeventhRiserAudioProcessorEditor::resized()
{
    auto b = getLocalBounds();
    b.removeFromTop (66);
    b.removeFromBottom (14);
    auto content = b.reduced (24, 0);

    const int waveH = juce::jmax (80, (int) ((float) content.getHeight() * 0.30f));
    wave.setBounds (content.removeFromTop (waveH));
    content.removeFromTop (8);

    auto transport = content.removeFromTop (36);
    for (auto* btn : { &recButton, &playButton, &stopButton, &clearButton })
    {
        btn->setBounds (transport.removeFromLeft (96));
        transport.removeFromLeft (8);
    }
    autoToggle.setBounds (transport.removeFromRight (150));

    content.removeFromTop (8);

    const int ringW = juce::jmin (230, (int) ((float) content.getWidth() * 0.27f));
    ring.setBounds (content.removeFromLeft (ringW));
    content.removeFromLeft (12);

    const int cols = 6, rows = 2;
    const int cellW = content.getWidth() / cols;
    const int cellH = content.getHeight() / rows;

    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (content.getX() + (int) (i % cols) * cellW,
                             content.getY() + (int) (i / cols) * cellH,
                             cellW, cellH);
}
