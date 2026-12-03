// Prueba local del procesador completo (no se compila en GitHub): carga, análisis, render, estado y clic en vivo.
#include <juce_audio_processors/juce_audio_processors.h>
#include "../src/PluginProcessor.h"
#include <cstdio>


static void waitIdle (TempoMapProcessor& p) { juce::Thread::sleep (50); while (p.isBusy()) juce::Thread::sleep (20); }

int main (int, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<TempoMapProcessor> p (dynamic_cast<TempoMapProcessor*> (createPluginFilter()));
    p->prepareToPlay (44100, 512);
    p->loadFile (juce::File (argv[1]));
    waitIdle (*p);
    auto s = p->getSnapshot();
    std::printf ("estado: %s\n", s.status.toRawUTF8());
    std::printf ("analisis ok=%d promedio=%.2f pulsos=%zu\n", s.analysis.ok, s.analysis.avg, s.analysis.smooth.size());
    std::printf ("midi: %s (%lld bytes)\nclic: %s\n", s.midiFile.getFullPathName().toRawUTF8(), (long long) s.midiFile.getSize(), s.clickFile.getFullPathName().toRawUTF8());

    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        juce::Thread::sleep (100);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File ("/tmp/ui_plugin.png").deleteFile();
        juce::FileOutputStream fo (juce::File ("/tmp/ui_plugin.png"));
        juce::PNGImageFormat().writeImageToStream (img, fo);
    }
    p->targetBpm.store (84); p->fixedTempo.store (true); p->keepPitch.store (true);
    p->render(); waitIdle (*p);
    s = p->getSnapshot();
    std::printf ("render: %s -> %s (%lld bytes)\n", s.status.toRawUTF8(), s.renderFile.getFileName().toRawUTF8(), (long long) s.renderFile.getSize());

    // Guardar y recuperar estado en un procesador nuevo.
    juce::MemoryBlock mb; p->getStateInformation (mb);
    std::unique_ptr<TempoMapProcessor> q (dynamic_cast<TempoMapProcessor*> (createPluginFilter()));
    q->setStateInformation (mb.getData(), (int) mb.getSize());
    auto s2 = q->getSnapshot();
    std::printf ("estado recuperado: ok=%d pulsos=%zu promedio=%.2f objetivo=%.1f\n", s2.analysis.ok, s2.analysis.smooth.size(), s2.analysis.avg, q->targetBpm.load());

    // Clic en vivo: procesar silencio con un playhead que avanza y contar golpes.
    struct PH : juce::AudioPlayHead { juce::int64 t = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (true); i.setTimeInSamples (t); return i; } } ph;
    q->setPlayHead (&ph); q->prepareToPlay (44100, 512); q->liveClick.store (true);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    int hits = 0; juce::int64 lastHit = -100000;
    const juce::int64 end = (juce::int64) (30 * 44100);
    for (; ph.t < end; ph.t += 512) {
        buf.clear(); q->processBlock (buf, midi);
        for (int i = 0; i < 512; ++i) if (std::abs (buf.getSample (0, i)) > 0.05f && ph.t + i - lastHit > 4000) { ++hits; lastHit = ph.t + i; }
    }
    int expected = 0; for (double b : s2.analysis.smooth) expected += b * 44100 < (double) end;
    std::printf ("clic en vivo: %d golpes en 30 s (esperados %d)\n", hits, expected);

    // Captura: la canción suena en el proyecto a partir del segundo 10.
    {
        std::unique_ptr<TempoMapProcessor> c (dynamic_cast<TempoMapProcessor*> (createPluginFilter()));
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[1])));
        juce::AudioBuffer<float> song (2, (int) rd->lengthInSamples); rd->read (&song, 0, song.getNumSamples(), 0, true, true);
        PH ph2; ph2.t = 0; c->setPlayHead (&ph2); c->prepareToPlay (44100, 512);
        c->startCapture();
        const juce::int64 startAt = 10 * 44100, stopAt = startAt + song.getNumSamples();
        for (ph2.t = 0; ph2.t < stopAt + 44100; ph2.t += 512) {
            juce::AudioBuffer<float> b (2, 512); b.clear();
            for (int i = 0; i < 512; ++i) { const auto k = ph2.t + i - startAt; if (k >= 0 && k < song.getNumSamples()) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, song.getSample (ch, (int) k)); }
            c->processBlock (b, midi);
        }
        c->stopCapture(); waitIdle (*c);
        auto sc = c->getSnapshot();
        std::printf ("captura: %.1f s, empieza en %.2f s del proyecto, promedio %.2f, primer pulso %.3f (archivo: %.3f + 10)\n",
                     sc.sourceSeconds, sc.sourceOffset, sc.analysis.avg, sc.analysis.smooth.front(), s.analysis.smooth.front());
    }
    return 0;
}
