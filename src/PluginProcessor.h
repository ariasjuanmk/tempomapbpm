#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "core/TempoAnalyzer.h"
#include <atomic>
#include <functional>

// Texto con tildes: los literales del código están en UTF-8.
#define TXT(literal) juce::String (juce::CharPointer_UTF8 (literal))

// Audio que se analiza: capturado de la pista o cargado de un archivo.
struct SourceAudio {
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100;
    double offsetSeconds = 0; // dónde empieza este audio en el proyecto (para la captura)
    juce::String name;
};

class TempoMapProcessor : public juce::AudioProcessor
{
public:
    TempoMapProcessor();
    ~TempoMapProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- Captura desde la pista ----
    void startCapture();
    void stopCapture();   // pasa lo capturado a la fuente y analiza
    bool isCapturing() const { return capturing.load(); }
    double capturedSeconds() const;
    static constexpr int maxCaptureSeconds = 600;

    // ---- Tareas (en segundo plano) ----
    void loadFile (const juce::File&);
    void analyze (double fixedBpm = 0);
    void render();
    bool isBusy() const { return busy.load(); }
    float getProgress() const { return progress.load(); }

    // ---- Ajustes ----
    std::atomic<double> guideBpm { 95.0 }, targetBpm { 84.0 };
    std::atomic<bool> fixedTempo { false }, keepPitch { true };
    std::atomic<bool> liveClick { false };
    std::atomic<float> clickGain { 0.7f };

    // ---- Resultados (leer con getSnapshot desde la interfaz) ----
    struct Snapshot {
        bool hasSource = false;
        juce::String sourceName;
        double sourceSeconds = 0, sourceOffset = 0;
        tempo::Analysis analysis;
        juce::File midiFile, clickFile, renderFile;
        juce::String status;
    };
    Snapshot getSnapshot() const;
    int getVersion() const { return version.load(); }

    static juce::File outputFolder();

private:
    // Captura
    std::atomic<bool> capturing { false };
    std::atomic<int> audioThreadWriting { 0 };
    juce::AudioBuffer<float> capBuf;
    double capSampleRate = 44100;
    std::atomic<juce::int64> capMin { std::numeric_limits<juce::int64>::max() }, capMax { -1 };

    // Clic en vivo: pulsos en muestras del proyecto
    juce::SpinLock beatsLock;
    std::vector<double> liveBeatsSeconds;
    double currentSampleRate = 44100;

    // Estado compartido
    mutable juce::CriticalSection stateLock;
    std::shared_ptr<const SourceAudio> source;
    tempo::Analysis analysis;
    juce::File midiFile, clickFile, renderFile;
    juce::String status { TXT ("Capturá la pista o cargá un archivo.") };
    std::atomic<int> version { 0 };

    // Trabajo en segundo plano
    struct Worker : juce::Thread {
        Worker() : juce::Thread ("TempoMap BPM") {}
        std::function<void()> job;
        void run() override { if (job) job(); }
    } worker;
    std::atomic<bool> busy { false };
    std::atomic<float> progress { -1.0f };

    bool runJob (std::function<void()> job);
    void setStatus (const juce::String&);
    void setAnalysis (const tempo::Analysis&, std::shared_ptr<const SourceAudio>);
    void writeTempoFiles();
    tempo::Progress makeProgress (float from, float to);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TempoMapProcessor)
};
