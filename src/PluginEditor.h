#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace ui {
const juce::Colour bg { 0xff141414 }, panel { 0xff1e1e1e }, line { 0xff353535 }, ink { 0xfff1eee8 },
                   mute { 0xffa9a59e }, red { 0xffff4a3d };

// Gráfico del tempo pulso a pulso.
class TempoChart : public juce::Component
{
public:
    void setData (const tempo::Analysis& a, double target) { analysis = a; targetBpm = target; repaint(); }
    void paint (juce::Graphics&) override;
private:
    tempo::Analysis analysis;
    double targetBpm = 0;
};

// Recuadro que se arrastra al DAW. Un clic simple muestra el archivo en la carpeta.
class DragTile : public juce::Component
{
public:
    DragTile (juce::String titleText, juce::String hint) : title (std::move (titleText)), sub (std::move (hint)) {}
    void setFile (const juce::File& f) { file = f; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    bool ready() const { return file.existsAsFile(); }
    juce::String title, sub;
    juce::File file;
    bool dragging = false;
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled, bool over, bool down) override;
};
} // namespace ui

class TempoMapEditor : public juce::AudioProcessorEditor,
                       public juce::DragAndDropContainer,
                       private juce::Timer
{
public:
    explicit TempoMapEditor (TempoMapProcessor&);
    ~TempoMapEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshFromSnapshot();
    void commitNumber (juce::TextEditor&, std::atomic<double>&);
    static double parseBpm (const juce::String&);

    TempoMapProcessor& proc;
    ui::LookAndFeel lnf;
    TempoMapProcessor::Snapshot snap;
    int lastVersion = -1;

    juce::Label title, byline, sourceLabel, statusLabel;
    juce::TextButton captureBtn, loadBtn, analyzeBtn, halfBtn { TXT ("÷2") }, dblBtn { TXT ("×2") }, renderBtn, folderBtn;
    juce::Label guideLbl, targetLbl, modeLbl;
    juce::TextEditor guideEd, targetEd;
    juce::ToggleButton liveClickBtn, fixedBtn;
    juce::Slider clickVol;
    juce::ComboBox modeBox;
    std::array<juce::Label, 4> statName, statValue;
    ui::TempoChart chart;
    ui::DragTile midiTile { "Tempo map MIDI", "Arrastralo al proyecto" },
                 clickTile { "Clic (WAV)", TXT ("Arrastralo al compás 1") },
                 renderTile { TXT ("Canción convertida"), "Arrastrala al proyecto" };
    std::unique_ptr<juce::FileChooser> chooser;
    float shownProgress = -1;
    juce::Rectangle<int> progressArea, sec1, sec2, sec3, sec4;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TempoMapEditor)
};
