#include "PluginEditor.h"
#include "PitchEngine.h"

using namespace ids;

static juce::String midiName (float m)
{
    const int n = juce::roundToInt (m);
    return juce::String (angel::kKeyNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}

AngelVoiceEditor::AngelVoiceEditor (AngelVoiceProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      kFem (p.apvts, femininity, "Femininity", nullptr, true), kPitch (p.apvts, pitch, "Pitch", nullptr, true),
      kFormant (p.apvts, formant, "Formant", nullptr, true), kBright (p.apvts, brightness, "Brightness", nullptr, true),
      kAir (p.apvts, air, "Air", nullptr, true), kSpeed (p.apvts, tuneSpeed, "Auto-Tune Speed", nullptr, true),
      kClarity (p.apvts, clarity, "Vocal Clarity", nullptr, true), kWidth (p.apvts, width, "Stereo Width", widthOn, true),
      kReverb (p.apvts, reverbMix, "Reverb", nullptr, true), kDelay (p.apvts, delayMix, "Delay", nullptr, true),
      kFine (p.apvts, fine, "Fine Tune"), kStrength (p.apvts, tuneStrength, "Strength"),
      kThin (p.apvts, thinness, "Thinness"), kSize (p.apvts, ids::size, "Vocal Size"), kReson (p.apvts, resonance, "Resonance"),
      kHpf (p.apvts, hpf, "High-Pass"), kMud (p.apvts, mudCut, "Mud Cut"), kHarsh (p.apvts, harshCut, "Harsh Ctrl"),
      kPresence (p.apvts, presence, "Presence"), kSatLevel (p.apvts, saturation, "Saturation", satOn),
      kComp (p.apvts, compAmount, "Compressor", compOn), kDeess (p.apvts, deessAmount, "De-Esser", deessOn),
      kDeessFreq (p.apvts, deessFreq, "De-Ess Freq"),
      kMicro (p.apvts, micro, "Micro-Pitch", microOn), kChorus (p.apvts, chorus, "Chorus", chorusOn),
      kTexture (p.apvts, texture, "Airy Texture", textureOn),
      kRevSize (p.apvts, reverbSize, "Rev Size"), kRevDamp (p.apvts, reverbDamp, "Rev Damping"),
      kDelTime (p.apvts, delayTime, "Delay Time"), kDelFb (p.apvts, delayFeedback, "Feedback"),
      kMix (p.apvts, mix, "Dry / Wet"), kOut (p.apvts, output, "Output")
{
    setLookAndFeel (&lnf);

    for (auto* c : std::initializer_list<juce::Component*> {
             &kFem, &kPitch, &kFormant, &kBright, &kAir, &kSpeed, &kClarity, &kWidth, &kReverb, &kDelay,
             &kFine, &kStrength, &kThin, &kSize, &kReson, &kHpf, &kMud, &kHarsh, &kPresence, &kSatLevel,
             &kComp, &kDeess, &kDeessFreq, &kMicro, &kChorus, &kTexture, &kRevSize, &kRevDamp, &kDelTime, &kDelFb,
             &kMix, &kOut, &keyBox, &scaleBox, &engineBtn, &preserveBtn, &syncBox, &revBtn, &delBtn,
             &presetBox, &prevBtn, &nextBtn, &saveBtn, &noteLabel, &latencyLabel, &keyLbl, &scaleLbl, &syncLbl })
        addAndMakeVisible (*c);

    for (int i = 0; i < 12; ++i) keyBox.addItem (angel::kKeyNames[i], i + 1);
    for (int i = 0; i < angel::kNumScales; ++i) scaleBox.addItem (angel::kScales[i].name, i + 1);
    for (int i = 0; i < angel::delaySyncNames.size(); ++i) syncBox.addItem (angel::delaySyncNames[i], i + 1);
    keyAtt   = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, key, keyBox);
    scaleAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, scale, scaleBox);
    syncAtt  = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, delaySync, syncBox);
    engineAtt   = std::make_unique<APVTS::ButtonAttachment> (p.apvts, engineOn, engineBtn);
    preserveAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, formantPreserve, preserveBtn);
    revAtt   = std::make_unique<APVTS::ButtonAttachment> (p.apvts, reverbOn, revBtn);
    delAtt   = std::make_unique<APVTS::ButtonAttachment> (p.apvts, delayOn, delBtn);

    keyLbl.setText ("KEY", juce::dontSendNotification);     keyLbl.setJustificationType (juce::Justification::centredLeft);
    scaleLbl.setText ("SCALE", juce::dontSendNotification); scaleLbl.setJustificationType (juce::Justification::centredLeft);
    syncLbl.setText ("SYNC", juce::dontSendNotification);   syncLbl.setJustificationType (juce::Justification::centredLeft);
    for (auto* l : { &keyLbl, &scaleLbl, &syncLbl }) l->setColour (juce::Label::textColourId, theme::dim);
    noteLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    noteLabel.setColour (juce::Label::textColourId, theme::pink);
    latencyLabel.setColour (juce::Label::textColourId, theme::dim);

    presetBox.onChange = [this] { onPresetSelected(); };
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (+1); };
    saveBtn.onClick = [this] { promptSavePreset(); };
    refreshPresetList();

    setResizable (true, true);
    setResizeLimits (960, 660, 1920, 1320);
    getConstrainer()->setFixedAspectRatio (1280.0 / 880.0);
    setSize (1280, 880);
    startTimerHz (20);
}

AngelVoiceEditor::~AngelVoiceEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void AngelVoiceEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    auto& fp = angel::factoryPresets();
    for (size_t i = 0; i < fp.size(); ++i) presetBox.addItem (fp[i].name, (int) i + 1);
    userFiles = proc.getUserPresetFiles();
    if (userFiles.size() > 0)
    {
        presetBox.addSeparator();
        for (int i = 0; i < userFiles.size(); ++i) presetBox.addItem ("USER: " + userFiles[i].getFileNameWithoutExtension(), 100 + i);
    }
    int sel = 0;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == proc.currentPresetName || presetBox.getItemText (i) == "USER: " + proc.currentPresetName)
            sel = presetBox.getItemId (i);
    if (sel > 0) presetBox.setSelectedId (sel, juce::dontSendNotification);
    else presetBox.setText (proc.currentPresetName, juce::dontSendNotification);
}

void AngelVoiceEditor::onPresetSelected()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id < 100) proc.loadFactoryPreset (id - 1);
    else if (id - 100 < userFiles.size()) proc.loadUserPreset (userFiles[id - 100]);
}

void AngelVoiceEditor::stepPreset (int dir)
{
    const int n = presetBox.getNumItems();
    if (n == 0) return;
    int idx = presetBox.getSelectedItemIndex();
    if (idx < 0) idx = 0;
    for (int tries = 0; tries < n; ++tries)
    {
        idx = (idx + dir + n) % n;
        if (presetBox.getItemId (idx) > 0) break;
    }
    presetBox.setSelectedItemIndex (idx, juce::sendNotificationSync);
}

void AngelVoiceEditor::promptSavePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", proc.currentPresetName);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<AngelVoiceEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r == 1 && safe != nullptr)
        {
            if (safe->proc.saveUserPreset (w->getTextEditorContents ("name"))) safe->refreshPresetList();
        }
    }), true);
}

void AngelVoiceEditor::timerCallback()
{
    const float in = proc.getDetectedMidi(), out = proc.getOutputMidi();
    noteLabel.setText (in > 0.0f ? "IN " + midiName (in) + "   >   OUT " + midiName (out) : "IN --   >   OUT --", juce::dontSendNotification);
    latencyLabel.setText ("LATENCY " + juce::String (proc.getLatencyMs()) + " ms", juce::dontSendNotification);
}

//==============================================================================
void AngelVoiceEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    const float s = getWidth() / 1280.0f;
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, (float) getHeight(), false));
    g.fillAll();

    // neon haze
    g.setGradientFill (juce::ColourGradient (purple.withAlpha (0.16f), 220.0f * s, 20.0f * s, juce::Colours::transparentBlack, 220.0f * s, 420.0f * s, true));
    g.fillRect (getLocalBounds());
    g.setGradientFill (juce::ColourGradient (pink.withAlpha (0.10f), 1100.0f * s, 700.0f * s, juce::Colours::transparentBlack, 1100.0f * s, 1100.0f * s, true));
    g.fillRect (getLocalBounds());

    // title with glow
    const auto titleR = juce::Rectangle<float> (26 * s, 8 * s, 420 * s, 50 * s);
    g.setFont (juce::Font (juce::FontOptions (40.0f * s, juce::Font::bold)));
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (pink.withAlpha (0.07f * (float) (4 - i)));
        for (float dx : { -1.0f, 1.0f }) for (float dy : { -1.0f, 1.0f })
            g.drawText ("ANGEL VOICE", titleR.translated (dx * i * 1.5f * s, dy * i * 1.5f * s), juce::Justification::centredLeft);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, titleR.getX(), titleR.getY(), pink.brighter (0.2f), titleR.getRight() * 0.7f, titleR.getBottom(), false));
    g.drawText ("ANGEL VOICE", titleR, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (11.0f, true));
    g.drawText ("UNDERGROUND VOCAL TRANSFORMER", juce::Rectangle<float> (30 * s, 52 * s, 400 * s, 16 * s), juce::Justification::centredLeft);

    for (auto& p : panels)
    {
        g.setColour (panel.withAlpha (0.85f));
        g.fillRoundedRectangle (p.r, 12.0f * s);
        g.setColour (panelEdge.withAlpha (0.9f));
        g.drawRoundedRectangle (p.r.reduced (0.5f), 12.0f * s, 1.2f);
        g.setColour (purple);
        g.setFont (font (11.0f, true));
        g.drawText (p.name, p.r.withTrimmedLeft (16 * s).withHeight (24 * s), juce::Justification::centredLeft);
        g.setColour (pink.withAlpha (0.6f));
        g.fillRoundedRectangle (p.r.getX() + 14 * s, p.r.getY() + 22 * s, 26 * s, 2.0f * s, 1.0f);
    }
}

void AngelVoiceEditor::resized()
{
    const float s = getWidth() / 1280.0f;
    gUiScale = s;
    auto R = [s] (float x, float y, float w, float h)
    { return juce::Rectangle<int> (juce::roundToInt (x * s), juce::roundToInt (y * s), juce::roundToInt (w * s), juce::roundToInt (h * s)); };
    auto RF = [s] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * s, y * s, w * s, h * s); };

    // header
    presetBox.setBounds (R (560, 18, 300, 32));
    prevBtn.setBounds (R (522, 18, 34, 32));
    nextBtn.setBounds (R (864, 18, 34, 32));
    saveBtn.setBounds (R (906, 18, 70, 32));
    noteLabel.setBounds (R (990, 12, 270, 24));
    latencyLabel.setBounds (R (990, 38, 270, 20));
    noteLabel.setFont (theme::font (14.0f, true));
    latencyLabel.setFont (theme::font (11.0f, true));

    // main knobs
    KnobBox* mains[10] = { &kFem, &kPitch, &kFormant, &kBright, &kAir, &kSpeed, &kClarity, &kWidth, &kReverb, &kDelay };
    for (int i = 0; i < 10; ++i) mains[i]->setBounds (R (20.0f + 124.0f * i, 80, 124, 200));

    panels.clear();
    const float rowY[3] = { 290, 490, 690 }, rowH = 188;
    auto addPanel = [&] (const char* name, float x, float y, float w) { panels.push_back ({ name, RF (x, y, w, rowH) }); };

    // ---- row 1
    addPanel ("PITCH ENGINE", 20, rowY[0], 420);
    addPanel ("VOICE CHARACTER", 452, rowY[0], 300);
    addPanel ("TONE / EQ", 764, rowY[0], 496);

    engineBtn.setBounds (R (36, rowY[0] + 34, 166, 26));
    preserveBtn.setBounds (R (36, rowY[0] + 66, 166, 26));
    keyLbl.setBounds (R (36, rowY[0] + 98, 50, 16));    keyBox.setBounds (R (36, rowY[0] + 114, 58, 28));
    scaleLbl.setBounds (R (102, rowY[0] + 98, 66, 16)); scaleBox.setBounds (R (102, rowY[0] + 114, 100, 28));
    kFine.setBounds (R (212, rowY[0] + 32, 100, 150));
    kStrength.setBounds (R (318, rowY[0] + 32, 100, 150));

    kThin.setBounds (R (462, rowY[0] + 32, 92, 150));
    kSize.setBounds (R (554, rowY[0] + 32, 92, 150));
    kReson.setBounds (R (646, rowY[0] + 32, 92, 150));

    KnobBox* eq[4] = { &kHpf, &kMud, &kHarsh, &kPresence };
    for (int i = 0; i < 4; ++i) eq[i]->setBounds (R (774.0f + 120.0f * i, rowY[0] + 32, 114, 150));

    // ---- row 2
    addPanel ("DYNAMICS / SATURATION", 20, rowY[1], 500);
    addPanel ("MOTION", 532, rowY[1], 460);
    addPanel ("OUTPUT", 1004, rowY[1], 256);

    kComp.setBounds (R (30, rowY[1] + 32, 118, 150));
    kDeess.setBounds (R (150, rowY[1] + 32, 118, 150));
    kDeessFreq.setBounds (R (270, rowY[1] + 32, 118, 150));
    kSatLevel.setBounds (R (390, rowY[1] + 32, 118, 150));

    kMicro.setBounds (R (546, rowY[1] + 32, 138, 150));
    kChorus.setBounds (R (686, rowY[1] + 32, 138, 150));
    kTexture.setBounds (R (826, rowY[1] + 32, 138, 150));

    kMix.setBounds (R (1010, rowY[1] + 32, 122, 150));
    kOut.setBounds (R (1132, rowY[1] + 32, 122, 150));

    // ---- row 3
    addPanel ("SPACE: REVERB + DELAY", 20, rowY[2], 1240);

    revBtn.setBounds (R (40, rowY[2] + 40, 120, 28));
    kRevSize.setBounds (R (190, rowY[2] + 32, 130, 150));
    kRevDamp.setBounds (R (330, rowY[2] + 32, 130, 150));
    delBtn.setBounds (R (560, rowY[2] + 40, 120, 28));
    kDelTime.setBounds (R (710, rowY[2] + 32, 130, 150));
    syncLbl.setBounds (R (870, rowY[2] + 50, 60, 16));
    syncBox.setBounds (R (870, rowY[2] + 68, 130, 28));
    kDelFb.setBounds (R (1050, rowY[2] + 32, 130, 150));

    repaint();
}
