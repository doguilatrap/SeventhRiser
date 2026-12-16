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
    setResizeLimits (640, 400, 1200, 800);
    setSize (720, 480);

    addAndMakeVisible (wave);
    addAndMakeVisible (ring);

    recButton.setName ("rec");
    for (auto* b : { &recButton, &playButton, &stopButton, &saveButton })
        addAndMakeVisible (*b);
    addAndMakeVisible (dragButton);
    addAndMakeVisible (autoToggle);

    using P = SeventhRiserAudioProcessor;
    recButton.onClick  = [this] { processor.sendCommand (P::CmdRec); };
    playButton.onClick = [this] { processor.sendCommand (P::CmdPlay); };
    stopButton.onClick = [this] { processor.sendCommand (P::CmdStop); };

    // SAVE WAV: scegli dove salvare il riser
    saveButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (
            "Save riser as WAV",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("SeventhRiser_riser.wav"),
            "*.wav");

        juce::Component::SafePointer<SeventhRiserAudioProcessorEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;

                                  const auto f = fc.getResult();
                                  if (f != juce::File())
                                      safe->processor.exportWav (f.withFileExtension ("wav"));
                              });
    };

    // DRAG WAV: trascina il file direttamente nel playlist
    dragButton.prepareFile = [this]
    {
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory)
                           .getChildFile ("SeventhRiser_riser.wav");
        return processor.exportWav (f);
    };

    struct KnobDef { const char* id; const char* label; };
    const KnobDef defs[] = {
        { "capture", "CAPTURE" }, { "length", "LENGTH" }, { "decay",  "DECAY"  },
        { "damp",    "DAMP"    }, { "width",  "WIDTH"  }, { "out",    "OUTPUT" },
        { "stutter", "STUTTER" }, { "stutterrate", "S. RATE" }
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

    recButton.setToggleState (state == S::Armed || state == S::Recording, juce::dontSendNotification);
    recButton.setButtonText (state == S::Armed ? "ARMED" : state == S::Recording ? "STOP REC" : "REC");
    playButton.setToggleState (state == S::Playing, juce::dontSendNotification);

    const float a = processor.isSwellReady() ? 1.0f : 0.4f;
    saveButton.setAlpha (a);
    dragButton.setAlpha (a);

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
    g.drawText ("REVERSE VOCAL RISER", juce::Rectangle<int> (getWidth() - 330, 14, 300, 36),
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
    autoToggle.setBounds (transport.removeFromRight (150));

    const int btnW = juce::jlimit (60, 96, (transport.getWidth() - 40) / 5);
    for (auto* btn : { &recButton, &playButton, &stopButton, &saveButton })
    {
        btn->setBounds (transport.removeFromLeft (btnW));
        transport.removeFromLeft (8);
    }
    dragButton.setBounds (transport.removeFromLeft (btnW));

    content.removeFromTop (8);

    const int ringW = juce::jmin (230, (int) ((float) content.getWidth() * 0.27f));
    ring.setBounds (content.removeFromLeft (ringW));
    content.removeFromLeft (12);

    const int cols = 4, rows = 2;
    const int cellW = content.getWidth() / cols;
    const int cellH = content.getHeight() / rows;

    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (content.getX() + (int) (i % cols) * cellW,
                             content.getY() + (int) (i / cols) * cellH,
                             cellW, cellH);
}
