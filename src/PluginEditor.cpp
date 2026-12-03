#include "PluginEditor.h"

namespace {
juce::String fmt (double v, int dec = 1) { return juce::String (v, dec).replaceCharacter ('.', ','); }
juce::String fmtTime (double s)
{
    const int t = (int) std::round (s);
    return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
}
}

// ================================================================== LookAndFeel

ui::LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::buttonColourId, panel);
    setColour (juce::TextButton::buttonOnColourId, red);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::Label::textColourId, ink);
    setColour (juce::TextEditor::backgroundColourId, bg);
    setColour (juce::TextEditor::textColourId, ink);
    setColour (juce::TextEditor::outlineColourId, line);
    setColour (juce::TextEditor::focusedOutlineColourId, red);
    setColour (juce::TextEditor::highlightColourId, red.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, red);
    setColour (juce::ToggleButton::textColourId, ink);
    setColour (juce::ToggleButton::tickColourId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, mute);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, red);
    setColour (juce::Slider::thumbColourId, red);
    setColour (juce::Slider::trackColourId, red.withAlpha (0.6f));
    setColour (juce::Slider::backgroundColourId, line);
}

void ui::LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto fill = b.getToggleState() ? red : c;
    if (! b.isEnabled()) fill = fill.withAlpha (0.4f);
    else if (down) fill = fill.darker (0.2f);
    else if (over) fill = fill.brighter (0.08f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (b.getToggleState() ? red : (over ? mute : line));
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
}

void ui::LookAndFeel::drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h, bool ticked, bool, bool over, bool)
{
    juce::Rectangle<float> r (x, y, w, h);
    r = r.withSizeKeepingCentre (18, 18);
    g.setColour (ticked ? red : bg);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (ticked ? red : (over ? mute : line));
    g.drawRoundedRectangle (r, 4.0f, 1.2f);
    if (ticked) {
        juce::Path p;
        p.startNewSubPath (r.getX() + 4, r.getCentreY());
        p.lineTo (r.getX() + 8, r.getBottom() - 4.5f);
        p.lineTo (r.getRight() - 4, r.getY() + 5);
        g.setColour (juce::Colours::white);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
}

// ================================================================== Chart

void ui::TempoChart::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (bg);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

    if (! analysis.ok || analysis.bpms.empty()) {
        g.setColour (mute);
        g.setFont (15.0f);
        g.drawText (TXT ("Capturá la pista o cargá un archivo y acá aparece el tempo map."), r, juce::Justification::centred);
        return;
    }

    const float pl = 44, pr = 12, pt = 12, pb = 24;
    const double t0 = analysis.smooth.front(), t1 = analysis.smooth.back();
    double lo = std::min ({ analysis.min, analysis.avg }), hi = std::max ({ analysis.max, analysis.avg });
    if (targetBpm >= 20) { lo = std::min (lo, targetBpm); hi = std::max (hi, targetBpm); }
    const double pad = std::max (1.0, (hi - lo) * 0.12);
    lo -= pad; hi += pad;
    auto X = [&] (double t) { return pl + (float) ((t - t0) / std::max (1e-6, t1 - t0)) * (r.getWidth() - pl - pr); };
    auto Y = [&] (double b) { return pt + (float) (1 - (b - lo) / (hi - lo)) * (r.getHeight() - pt - pb); };

    g.setFont (12.0f);
    double step = 100;
    for (double s : { 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0 }) if ((hi - lo) / s <= 5) { step = s; break; }
    for (double y = std::ceil (lo / step) * step; y <= hi; y += step) {
        g.setColour (line);
        g.drawHorizontalLine ((int) Y (y), pl, r.getWidth() - pr);
        g.setColour (mute);
        g.drawText (fmt (y, step < 1 ? 1 : 0), juce::Rectangle<float> (0, Y (y) - 8, pl - 6, 16), juce::Justification::centredRight);
    }
    const double span = t1 - t0;
    double ts = 240;
    for (double s : { 15.0, 30.0, 60.0, 120.0 }) if (span / s <= 8) { ts = s; break; }
    for (double t = std::ceil (t0 / ts) * ts; t <= t1; t += ts)
        g.drawText (fmtTime (t), juce::Rectangle<float> (X (t) - 30, r.getHeight() - pb + 4, 60, 16), juce::Justification::centred);

    // promedio
    {
        juce::Path p;
        p.startNewSubPath (pl, Y (analysis.avg));
        p.lineTo (r.getWidth() - pr, Y (analysis.avg));
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (mute);
        g.fillPath (dashed);
    }
    if (targetBpm >= 20) {
        g.setColour (red);
        g.drawLine (pl, Y (targetBpm), r.getWidth() - pr, Y (targetBpm), 2.5f);
    }
    juce::Path curve;
    for (size_t k = 0; k < analysis.bpms.size(); ++k) {
        const float x = X ((analysis.smooth[k] + analysis.smooth[k + 1]) / 2), y = Y (juce::jlimit (lo, hi, analysis.bpms[k]));
        if (k == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    g.setColour (ink);
    g.strokePath (curve, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

// ================================================================== DragTile

void ui::DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool ok = ready();
    g.setColour (ok && isMouseOver() ? panel.brighter (0.06f) : panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (ok ? (isMouseOver() ? red : red.withAlpha (0.6f)) : line);
    const float dashes[] = { 6.0f, 4.0f };
    juce::Path p, d;
    p.addRoundedRectangle (r, 10.0f);
    juce::PathStrokeType (1.5f).createDashedStroke (d, p, dashes, 2);
    g.fillPath (d);

    auto in = getLocalBounds().reduced (14, 10);
    // icono de arrastre
    auto icon = in.removeFromLeft (22).toFloat().withSizeKeepingCentre (14, 20);
    g.setColour (ok ? ink : mute.withAlpha (0.5f));
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse (icon.getX() + col * 8.0f, icon.getY() + row * 8.0f, 4.0f, 4.0f);
    in.removeFromLeft (8);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.setColour (ok ? ink : mute);
    g.drawText (title, in.removeFromTop (in.getHeight() / 2), juce::Justification::bottomLeft);
    g.setFont (13.0f);
    g.setColour (mute);
    g.drawText (ok ? sub : juce::String (TXT ("Todavía no hay archivo")), in, juce::Justification::topLeft);
}

void ui::DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! ready() || dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this, [this] { dragging = false; });
}

void ui::DragTile::mouseUp (const juce::MouseEvent& e)
{
    if (ready() && ! e.mouseWasDraggedSinceMouseDown()) file.revealToUser();
    dragging = false;
}

// ================================================================== Editor

TempoMapEditor::TempoMapEditor (TempoMapProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    title.setText ("TempoMap BPM", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    addAndMakeVisible (title);
    byline.setText (TXT ("by Juan Simón Arias"), juce::dontSendNotification);
    byline.setFont (juce::FontOptions (15.0f));
    byline.setColour (juce::Label::textColourId, ui::mute);
    addAndMakeVisible (byline);

    sourceLabel.setColour (juce::Label::textColourId, ui::mute);
    statusLabel.setColour (juce::Label::textColourId, ui::mute);
    statusLabel.setMinimumHorizontalScale (0.8f);
    for (auto* l : { &sourceLabel, &statusLabel }) addAndMakeVisible (*l);

    captureBtn.setButtonText (juce::String::fromUTF8 ("●  Capturar de la pista"));
    captureBtn.setTooltip (TXT ("Poné el plugin en la pista de la canción, tocá acá y dale play al proyecto"));
    captureBtn.onClick = [this] {
        if (proc.isCapturing()) proc.stopCapture();
        else proc.startCapture();
    };
    loadBtn.setButtonText (TXT ("Cargar archivo…"));
    loadBtn.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> (TXT ("Elegí una canción"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
                                  if (fc.getResult().existsAsFile()) proc.loadFile (fc.getResult());
                              });
    };
    analyzeBtn.setButtonText ("Analizar");
    analyzeBtn.onClick = [this] { commitNumber (guideEd, proc.guideBpm); proc.analyze(); };
    halfBtn.setTooltip (TXT ("Detectó el doble del tempo"));
    dblBtn.setTooltip (TXT ("Detectó la mitad del tempo"));
    halfBtn.onClick = [this] { if (snap.analysis.ok) { proc.guideBpm.store (snap.analysis.avg / 2); proc.analyze (snap.analysis.avg / 2); } };
    dblBtn.onClick = [this] { if (snap.analysis.ok) { proc.guideBpm.store (snap.analysis.avg * 2); proc.analyze (snap.analysis.avg * 2); } };
    renderBtn.setButtonText ("Convertir y crear WAV");
    renderBtn.setColour (juce::TextButton::buttonColourId, ui::red);
    renderBtn.onClick = [this] {
        commitNumber (guideEd, proc.guideBpm);
        commitNumber (targetEd, proc.targetBpm);
        proc.render();
    };
    folderBtn.setButtonText ("Abrir carpeta");
    folderBtn.onClick = [] {
        auto f = TempoMapProcessor::outputFolder();
        f.createDirectory();
        f.startAsProcess();
    };
    for (auto* b : { &captureBtn, &loadBtn, &analyzeBtn, &halfBtn, &dblBtn, &renderBtn, &folderBtn }) addAndMakeVisible (*b);

    guideLbl.setText ("BPM original", juce::dontSendNotification);
    targetLbl.setText ("BPM nuevo", juce::dontSendNotification);
    modeLbl.setText ("Modo", juce::dontSendNotification);
    for (auto* l : { &guideLbl, &targetLbl, &modeLbl }) { l->setColour (juce::Label::textColourId, ui::mute); addAndMakeVisible (*l); }

    for (auto* ed : { &guideEd, &targetEd }) {
        ed->setInputRestrictions (6, "0123456789.,");
        ed->setJustification (juce::Justification::centredLeft);
        ed->setFont (juce::FontOptions (18.0f, juce::Font::bold));
        ed->setIndents (10, 0);
        addAndMakeVisible (*ed);
    }
    guideEd.onReturnKey = [this] { commitNumber (guideEd, proc.guideBpm); };
    guideEd.onFocusLost = [this] { commitNumber (guideEd, proc.guideBpm); };
    targetEd.onReturnKey = [this] { commitNumber (targetEd, proc.targetBpm); chart.setData (snap.analysis, proc.targetBpm.load()); };
    targetEd.onFocusLost = targetEd.onReturnKey;
    guideEd.setText (juce::String (proc.guideBpm.load(), 1), false);
    targetEd.setText (juce::String (proc.targetBpm.load(), 1), false);

    liveClickBtn.setButtonText ("Clic en vivo");
    liveClickBtn.setTooltip (TXT ("Suena un clic en cada pulso del tempo map mientras reproducís el proyecto"));
    liveClickBtn.setToggleState (proc.liveClick.load(), juce::dontSendNotification);
    liveClickBtn.onClick = [this] { proc.liveClick.store (liveClickBtn.getToggleState()); };
    clickVol.setSliderStyle (juce::Slider::LinearHorizontal);
    clickVol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    clickVol.setRange (0.0, 1.0);
    clickVol.setValue (proc.clickGain.load(), juce::dontSendNotification);
    clickVol.setTooltip ("Volumen del clic");
    clickVol.onValueChange = [this] { proc.clickGain.store ((float) clickVol.getValue()); };
    fixedBtn.setButtonText ("Tempo fijo (tempo map)");
    fixedBtn.setTooltip ("Corrige las variaciones: cada pulso cae justo en el BPM nuevo");
    fixedBtn.setToggleState (proc.fixedTempo.load(), juce::dontSendNotification);
    fixedBtn.onClick = [this] { proc.fixedTempo.store (fixedBtn.getToggleState()); };
    modeBox.addItem ("Mantener el tono", 1);
    modeBox.addItem ("Estilo vinilo (cambia el tono)", 2);
    modeBox.setSelectedId (proc.keepPitch.load() ? 1 : 2, juce::dontSendNotification);
    modeBox.onChange = [this] { proc.keepPitch.store (modeBox.getSelectedId() == 1); };
    for (juce::Component* c : { (juce::Component*) &liveClickBtn, (juce::Component*) &clickVol, (juce::Component*) &fixedBtn, (juce::Component*) &modeBox })
        addAndMakeVisible (*c);

    const juce::String names[] = { "Promedio", TXT ("Mínimo"), TXT ("Máximo"), "Pulsos" };
    for (size_t i = 0; i < 4; ++i) {
        statName[i].setText (names[i], juce::dontSendNotification);
        statName[i].setColour (juce::Label::textColourId, ui::mute);
        statName[i].setFont (juce::FontOptions (13.0f));
        statValue[i].setText (TXT ("—"), juce::dontSendNotification);
        statValue[i].setFont (juce::FontOptions (22.0f, juce::Font::bold));
        addAndMakeVisible (statName[i]);
        addAndMakeVisible (statValue[i]);
    }
    for (juce::Component* c : { (juce::Component*) &chart, (juce::Component*) &midiTile, (juce::Component*) &clickTile, (juce::Component*) &renderTile })
        addAndMakeVisible (*c);

    setSize (900, 780);
    refreshFromSnapshot();
    startTimerHz (15);
}

TempoMapEditor::~TempoMapEditor()
{
    setLookAndFeel (nullptr);
}

double TempoMapEditor::parseBpm (const juce::String& s)
{
    return s.replaceCharacter (',', '.').getDoubleValue();
}

void TempoMapEditor::commitNumber (juce::TextEditor& ed, std::atomic<double>& target)
{
    const double v = parseBpm (ed.getText());
    if (v >= 20 && v <= 400) target.store (v);
    ed.setText (juce::String (target.load(), 1), false);
}

void TempoMapEditor::refreshFromSnapshot()
{
    snap = proc.getSnapshot();
    const auto& a = snap.analysis;
    if (snap.hasSource)
        sourceLabel.setText (snap.sourceName + TXT (" · ") + fmtTime (snap.sourceSeconds)
                                 + (snap.sourceOffset > 0.05 ? TXT (" · empieza en ") + fmtTime (snap.sourceOffset) + " del proyecto" : juce::String()),
                             juce::dontSendNotification);
    else if (! proc.isCapturing())
        sourceLabel.setText (TXT ("Poné el plugin en la pista de la canción y tocá «Capturar», o cargá un archivo."), juce::dontSendNotification);

    statValue[0].setText (a.ok ? fmt (a.avg) : TXT ("—"), juce::dontSendNotification);
    statValue[1].setText (a.ok ? fmt (a.min) : TXT ("—"), juce::dontSendNotification);
    statValue[2].setText (a.ok ? fmt (a.max) : TXT ("—"), juce::dontSendNotification);
    statValue[3].setText (a.ok ? juce::String ((int) a.smooth.size()) : TXT ("—"), juce::dontSendNotification);
    chart.setData (a, proc.targetBpm.load());
    midiTile.setFile (snap.midiFile);
    clickTile.setFile (snap.clickFile);
    renderTile.setFile (snap.renderFile);
    statusLabel.setText (snap.status, juce::dontSendNotification);
    if (! guideEd.hasKeyboardFocus (true)) guideEd.setText (juce::String (proc.guideBpm.load(), 1), false);
}

void TempoMapEditor::timerCallback()
{
    const bool cap = proc.isCapturing(), busy = proc.isBusy();
    captureBtn.setButtonText (cap ? juce::String::fromUTF8 ("■  Terminar captura") : juce::String::fromUTF8 ("●  Capturar de la pista"));
    captureBtn.setToggleState (cap, juce::dontSendNotification);
    if (cap) sourceLabel.setText (TXT ("Capturando… ") + fmtTime (proc.capturedSeconds()) + TXT (" grabados. Cuando termine la canción, tocá «Terminar captura»."), juce::dontSendNotification);

    for (auto* b : { &loadBtn, &analyzeBtn, &halfBtn, &dblBtn, &renderBtn }) b->setEnabled (! busy && ! cap);
    captureBtn.setEnabled (! busy);
    halfBtn.setEnabled (! busy && ! cap && snap.analysis.ok);
    dblBtn.setEnabled (halfBtn.isEnabled());
    fixedBtn.setEnabled (snap.analysis.ok);

    if (proc.getVersion() != lastVersion) {
        lastVersion = proc.getVersion();
        refreshFromSnapshot();
    }
    const float pr = proc.getProgress();
    if (std::abs (pr - shownProgress) > 0.002f) { shownProgress = pr; repaint (progressArea); }
}

void TempoMapEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::bg);
    auto section = [&] (juce::Rectangle<int> r, const juce::String& t) {
        g.setColour (ui::panel);
        g.fillRoundedRectangle (r.toFloat(), 12.0f);
        g.setColour (ui::line);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f, 1.0f);
        g.setColour (ui::red);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (t, r.reduced (16, 0).withHeight (30), juce::Justification::centredLeft);
    };
    section (sec1, "1  AUDIO");
    section (sec2, "2  TEMPO MAP");
    section (sec3, "3  LLEVAR AL DAW");
    section (sec4, TXT ("4  CONVERTIR LA CANCIÓN"));

    // barra de progreso
    auto pb = progressArea.toFloat();
    g.setColour (ui::line);
    g.fillRoundedRectangle (pb, 3.0f);
    if (shownProgress >= 0) {
        g.setColour (ui::red);
        g.fillRoundedRectangle (pb.withWidth (pb.getWidth() * juce::jlimit (0.0f, 1.0f, shownProgress)), 3.0f);
    }
}

void TempoMapEditor::resized()
{
    auto r = getLocalBounds().reduced (16);
    auto head = r.removeFromTop (40);
    title.setBounds (head.removeFromLeft (182));
    byline.setBounds (head.removeFromLeft (240).withTrimmedTop (5));
    r.removeFromTop (6);

    auto bottom = r.removeFromBottom (40);
    progressArea = bottom.removeFromTop (6);
    statusLabel.setBounds (bottom.withTrimmedTop (4));
    r.removeFromBottom (8);

    // 1 · Audio
    sec1 = r.removeFromTop (88);
    {
        auto in = sec1.reduced (16, 0).withTrimmedTop (32).withTrimmedBottom (14);
        captureBtn.setBounds (in.removeFromLeft (220));
        in.removeFromLeft (8);
        loadBtn.setBounds (in.removeFromLeft (150));
        in.removeFromLeft (14);
        sourceLabel.setBounds (in);
    }
    r.removeFromTop (10);

    // 4 · Convertir (abajo)
    sec4 = r.removeFromBottom (88);
    {
        auto in = sec4.reduced (16, 0).withTrimmedTop (32).withTrimmedBottom (14);
        targetLbl.setBounds (in.removeFromLeft (76));
        targetEd.setBounds (in.removeFromLeft (80));
        in.removeFromLeft (14);
        fixedBtn.setBounds (in.removeFromLeft (196));
        in.removeFromLeft (8);
        modeBox.setBounds (in.removeFromLeft (210).reduced (0, 2));
        in.removeFromLeft (12);
        renderBtn.setBounds (in);
    }
    r.removeFromBottom (10);

    // 3 · Llevar al DAW
    sec3 = r.removeFromBottom (116);
    {
        folderBtn.setBounds (sec3.getRight() - 16 - 120, sec3.getY() + 6, 120, 24);
        auto in = sec3.reduced (16, 0).withTrimmedTop (36).withTrimmedBottom (14);
        const int w = (in.getWidth() - 20) / 3;
        midiTile.setBounds (in.removeFromLeft (w));
        in.removeFromLeft (10);
        clickTile.setBounds (in.removeFromLeft (w));
        in.removeFromLeft (10);
        renderTile.setBounds (in);
    }
    r.removeFromBottom (10);

    // 2 · Tempo map
    sec2 = r;
    {
        auto in = sec2.reduced (16, 0).withTrimmedTop (32).withTrimmedBottom (14);
        auto row = in.removeFromTop (36);
        guideLbl.setBounds (row.removeFromLeft (90));
        guideEd.setBounds (row.removeFromLeft (80));
        row.removeFromLeft (8);
        analyzeBtn.setBounds (row.removeFromLeft (100));
        row.removeFromLeft (6);
        halfBtn.setBounds (row.removeFromLeft (44));
        row.removeFromLeft (6);
        dblBtn.setBounds (row.removeFromLeft (44));
        clickVol.setBounds (row.removeFromRight (110));
        liveClickBtn.setBounds (row.removeFromRight (120));
        in.removeFromTop (10);

        auto stats = in.removeFromTop (46);
        const int w = stats.getWidth() / 4;
        for (size_t i = 0; i < 4; ++i) {
            auto s = stats.removeFromLeft (w);
            statName[i].setBounds (s.removeFromTop (16));
            statValue[i].setBounds (s);
        }
        in.removeFromTop (8);
        chart.setBounds (in);
    }
}
