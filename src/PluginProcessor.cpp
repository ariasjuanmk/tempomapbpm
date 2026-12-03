#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "core/TimeMap.h"
#include "core/Renderer.h"
#include "core/MidiTempoMap.h"
#include "core/Click.h"

namespace {
juce::String fmt (double v) { return juce::String (v, 1).replaceCharacter ('.', ','); }

juce::String safeName (juce::String s)
{
    s = s.upToLastOccurrenceOf (".", false, false).isEmpty() ? s : s.upToLastOccurrenceOf (".", false, false);
    s = s.retainCharacters (TXT ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-áéíóúÁÉÍÓÚñÑüÜ")).trim();
    return s.isEmpty() ? juce::String ("cancion") : s;
}

bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& buf, double sr)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}
                                           .withSampleRate (sr)
                                           .withNumChannels (buf.getNumChannels())
                                           .withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
}
} // namespace

TempoMapProcessor::TempoMapProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

TempoMapProcessor::~TempoMapProcessor()
{
    worker.stopThread (8000);
}

juce::File TempoMapProcessor::outputFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TempoMap BPM");
}

bool TempoMapProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void TempoMapProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
}

// ------------------------------------------------------------------ audio

void TempoMapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = std::min (getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = inCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    bool playing = false;
    juce::int64 pos = -1;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition()) {
            playing = p->getIsPlaying();
            if (auto t = p->getTimeInSamples()) pos = *t;
        }

    // Captura: guarda el audio en su posición exacta del proyecto.
    if (capturing.load() && playing && pos >= 0 && inCh > 0) {
        audioThreadWriting.store (1);
        if (capturing.load()) {
            const juce::int64 cap = capBuf.getNumSamples();
            const int count = (int) juce::jlimit<juce::int64> (0, n, cap - pos);
            if (count > 0) {
                for (int c = 0; c < capBuf.getNumChannels(); ++c)
                    capBuf.copyFrom (c, (int) pos, buffer, std::min (c, inCh - 1), 0, count);
                if (pos < capMin.load()) capMin.store (pos);
                if (pos + count > capMax.load()) capMax.store (pos + count);
            }
        }
        audioThreadWriting.store (0);
    }

    // Clic en vivo siguiendo el tempo map.
    if (liveClick.load() && playing && pos >= 0) {
        juce::SpinLock::ScopedTryLockType lock (beatsLock);
        if (lock.isLocked() && ! liveBeatsSeconds.empty()) {
            const double sr = currentSampleRate;
            const auto L = (juce::int64) tempo::clickLength (sr);
            const float g = clickGain.load();
            // primer pulso que todavía puede sonar en este bloque
            const double fromSec = (double) (pos - L) / sr;
            auto it = std::lower_bound (liveBeatsSeconds.begin(), liveBeatsSeconds.end(), fromSec);
            for (; it != liveBeatsSeconds.end(); ++it) {
                const auto s0 = (juce::int64) std::llround (*it * sr);
                if (s0 >= pos + n) break;
                const bool accent = (std::distance (liveBeatsSeconds.begin(), it) % 4) == 0;
                for (int i = 0; i < n; ++i) {
                    const juce::int64 k = pos + i - s0;
                    if (k < 0 || k >= L) continue;
                    const float v = g * tempo::clickSample ((size_t) k, sr, accent);
                    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.addSample (c, i, v);
                }
            }
        }
    }
}

// ------------------------------------------------------------------ captura

void TempoMapProcessor::startCapture()
{
    if (busy.load() || capturing.load()) return;
    capSampleRate = currentSampleRate;
    capBuf.setSize (2, (int) (capSampleRate * maxCaptureSeconds), false, true, false);
    capBuf.clear();
    capMin.store (std::numeric_limits<juce::int64>::max());
    capMax.store (-1);
    capturing.store (true);
    setStatus (TXT ("Capturando: dale play al proyecto y dejá sonar toda la canción."));
}

double TempoMapProcessor::capturedSeconds() const
{
    const auto a = capMin.load(), b = capMax.load();
    return b > a ? (double) (b - a) / capSampleRate : 0.0;
}

void TempoMapProcessor::stopCapture()
{
    if (! capturing.exchange (false)) return;
    for (int i = 0; i < 200 && audioThreadWriting.load(); ++i) juce::Thread::sleep (1);

    const auto a = capMin.load(), b = capMax.load();
    if (b - a < (juce::int64) (capSampleRate * 4)) {
        capBuf.setSize (0, 0);
        setStatus (TXT ("No se capturó audio suficiente. Activá la captura y dale play al proyecto."));
        return;
    }
    auto src = std::make_shared<SourceAudio>();
    src->sampleRate = capSampleRate;
    src->offsetSeconds = (double) a / capSampleRate;
    src->name = "Pista capturada";
    src->audio.setSize (2, (int) (b - a));
    for (int c = 0; c < 2; ++c) src->audio.copyFrom (c, 0, capBuf, c, (int) a, (int) (b - a));
    capBuf.setSize (0, 0);
    {
        const juce::ScopedLock sl (stateLock);
        source = src;
        analysis = {};
    }
    analyze();
}

// ------------------------------------------------------------------ tareas

bool TempoMapProcessor::runJob (std::function<void()> job)
{
    if (busy.exchange (true)) return false;
    worker.stopThread (8000);
    progress.store (0.0f);
    worker.job = [this, job] {
        job();
        progress.store (-1.0f);
        busy.store (false);
        ++version;
    };
    worker.startThread();
    return true;
}

tempo::Progress TempoMapProcessor::makeProgress (float from, float to)
{
    return [this, from, to] (float p) {
        progress.store (from + (to - from) * p);
        return ! worker.threadShouldExit();
    };
}

void TempoMapProcessor::setStatus (const juce::String& s)
{
    {
        const juce::ScopedLock sl (stateLock);
        status = s;
    }
    ++version;
}

TempoMapProcessor::Snapshot TempoMapProcessor::getSnapshot() const
{
    const juce::ScopedLock sl (stateLock);
    Snapshot s;
    s.hasSource = source != nullptr;
    if (source) {
        s.sourceName = source->name;
        s.sourceSeconds = source->audio.getNumSamples() / source->sampleRate;
        s.sourceOffset = source->offsetSeconds;
    }
    s.analysis = analysis;
    s.midiFile = midiFile;
    s.clickFile = clickFile;
    s.renderFile = renderFile;
    s.status = status;
    return s;
}

void TempoMapProcessor::loadFile (const juce::File& file)
{
    if (capturing.load()) stopCapture();
    runJob ([this, file] {
        setStatus ("Leyendo " + file.getFileName() + TXT ("…"));
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0) { setStatus (TXT ("No pude leer ese archivo. Probá con WAV, AIFF, FLAC o MP3.")); return; }
        if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 1200)) { setStatus (TXT ("El archivo es demasiado largo (máximo 20 minutos).")); return; }
        auto src = std::make_shared<SourceAudio>();
        src->sampleRate = reader->sampleRate;
        src->name = file.getFileNameWithoutExtension();
        const int nc = (int) std::min<unsigned int> (2, reader->numChannels);
        src->audio.setSize (nc, (int) reader->lengthInSamples);
        reader->read (&src->audio, 0, (int) reader->lengthInSamples, 0, true, nc > 1);
        {
            const juce::ScopedLock sl (stateLock);
            source = src;
            analysis = {};
            renderFile = juce::File();
        }
        // analizar en el mismo trabajo
        juce::AudioBuffer<float> mono (1, src->audio.getNumSamples());
        mono.clear();
        for (int c = 0; c < src->audio.getNumChannels(); ++c) mono.addFrom (0, 0, src->audio, c, 0, src->audio.getNumSamples());
        setStatus (TXT ("Analizando el tempo…"));
        auto a = tempo::analyze (mono.getReadPointer (0), (size_t) mono.getNumSamples(), src->sampleRate, 0, guideBpm.load(), makeProgress (0.1f, 1.0f));
        setAnalysis (a, src);
    });
}

void TempoMapProcessor::analyze (double fixedBpm)
{
    std::shared_ptr<const SourceAudio> src;
    {
        const juce::ScopedLock sl (stateLock);
        src = source;
    }
    if (src == nullptr) { setStatus (TXT ("Primero capturá la pista o cargá un archivo.")); return; }
    runJob ([this, src, fixedBpm] {
        setStatus (TXT ("Analizando el tempo…"));
        juce::AudioBuffer<float> mono (1, src->audio.getNumSamples());
        mono.clear();
        for (int c = 0; c < src->audio.getNumChannels(); ++c) mono.addFrom (0, 0, src->audio, c, 0, src->audio.getNumSamples());
        auto a = tempo::analyze (mono.getReadPointer (0), (size_t) mono.getNumSamples(), src->sampleRate, fixedBpm, guideBpm.load(), makeProgress (0, 1));
        if (fixedBpm <= 0 || a.ok) setAnalysis (a, src);
    });
}

void TempoMapProcessor::setAnalysis (const tempo::Analysis& a, std::shared_ptr<const SourceAudio> src)
{
    if (worker.threadShouldExit()) return;
    if (! a.ok) {
        {
            const juce::ScopedLock sl (stateLock);
            analysis = {};
        }
        setStatus (TXT ("No encontré un pulso claro. Probá poner el BPM aproximado en «BPM original» y analizar de nuevo."));
        return;
    }
    {
        const juce::ScopedLock sl (stateLock);
        analysis = a;
        // pasar los pulsos a tiempo del proyecto
        for (auto& b : analysis.beats) b += src->offsetSeconds;
        for (auto& b : analysis.smooth) b += src->offsetSeconds;
    }
    {
        auto beats = getSnapshot().analysis.smooth;
        const juce::SpinLock::ScopedLockType sl (beatsLock);
        liveBeatsSeconds.swap (beats);
    }
    guideBpm.store (std::round (a.avg * 10) / 10);
    writeTempoFiles();
    const double spread = (a.max - a.min) / a.avg * 100;
    setStatus ("Tempo map listo: promedio " + fmt (a.avg) + " BPM"
               + (spread < 1.5 ? TXT (", prácticamente constante.") : TXT (", varía un ") + fmt (spread) + " %.")
               + TXT (" Arrastrá el MIDI o el clic al proyecto."));
}

void TempoMapProcessor::writeTempoFiles()
{
    juce::String name;
    std::vector<double> beats;
    {
        const juce::ScopedLock sl (stateLock);
        name = safeName (source ? source->name : juce::String ("cancion"));
        beats = analysis.smooth;
    }
    if (beats.size() < 4) return;
    auto folder = outputFolder();
    folder.createDirectory();

    auto mid = tempo::midiTempoMap (beats, (name + " tempo map").toStdString());
    auto midF = folder.getChildFile (name + " tempo map.mid");
    midF.replaceWithData (mid.data(), mid.size());

    const double sr = 48000;
    auto clk = tempo::renderClickTrack (beats, sr);
    juce::AudioBuffer<float> cb (1, (int) clk.size());
    cb.copyFrom (0, 0, clk.data(), (int) clk.size());
    auto clkF = folder.getChildFile (name + " clic.wav");
    writeWav (clkF, cb, sr);

    const juce::ScopedLock sl (stateLock);
    midiFile = midF;
    clickFile = clkF;
}

void TempoMapProcessor::render()
{
    std::shared_ptr<const SourceAudio> src;
    tempo::Analysis a;
    {
        const juce::ScopedLock sl (stateLock);
        src = source;
        a = analysis;
    }
    if (src == nullptr) { setStatus (TXT ("Primero capturá la pista o cargá un archivo.")); return; }
    const double target = targetBpm.load(), guide = guideBpm.load();
    const bool fixed = fixedTempo.load() && a.ok, keep = keepPitch.load();
    if (target < 20 || target > 400) { setStatus ("El BPM nuevo tiene que estar entre 20 y 400."); return; }
    if (! fixed && (guide < 20 || guide > 400)) { setStatus ("El BPM original tiene que estar entre 20 y 400."); return; }

    runJob ([this, src, a, target, guide, fixed, keep] {
        setStatus ("Convirtiendo a " + fmt (target) + TXT (" BPM…"));
        const auto len = (size_t) src->audio.getNumSamples();
        tempo::TimeMap m;
        if (fixed) {
            auto beats = a.smooth; // vuelven a tiempo del audio capturado
            for (auto& b : beats) b -= src->offsetSeconds;
            m = tempo::fixedMap (beats, target, src->sampleRate, len);
        } else {
            m = tempo::constantMap (len, target / guide);
        }
        std::vector<const float*> in;
        for (int c = 0; c < src->audio.getNumChannels(); ++c) in.push_back (src->audio.getReadPointer (c));
        auto out = keep ? tempo::renderKeepPitch (in, len, src->sampleRate, m, makeProgress (0, 0.95f))
                        : tempo::renderVinyl (in, len, m, makeProgress (0, 0.95f));
        if (out.empty() || worker.threadShouldExit()) { setStatus (TXT ("Conversión cancelada.")); return; }

        juce::AudioBuffer<float> buf ((int) out.size(), (int) out[0].size());
        for (int c = 0; c < buf.getNumChannels(); ++c) buf.copyFrom (c, 0, out[(size_t) c].data(), buf.getNumSamples());
        const auto peak = buf.getMagnitude (0, buf.getNumSamples());
        if (peak > 1.0f) buf.applyGain (0.999f / peak);

        auto name = safeName (src->name) + " " + juce::String (target, 1).replace (".0", "") + "bpm" + (fixed ? " fijo" : "") + (keep ? "" : " vinilo");
        auto f = outputFolder().getChildFile (name + ".wav");
        if (! writeWav (f, buf, src->sampleRate)) { setStatus ("No pude guardar el WAV en " + outputFolder().getFullPathName()); return; }
        {
            const juce::ScopedLock sl (stateLock);
            renderFile = f;
        }
        setStatus ("Listo: " + f.getFileName() + ". Arrastralo al proyecto.");
    });
}

// ------------------------------------------------------------------ estado

void TempoMapProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree v ("TempoMapBPM");
    v.setProperty ("guide", guideBpm.load(), nullptr);
    v.setProperty ("target", targetBpm.load(), nullptr);
    v.setProperty ("fixed", fixedTempo.load(), nullptr);
    v.setProperty ("keepPitch", keepPitch.load(), nullptr);
    v.setProperty ("liveClick", liveClick.load(), nullptr);
    v.setProperty ("clickGain", clickGain.load(), nullptr);
    const auto s = getSnapshot();
    if (s.analysis.ok) {
        juce::String beats;
        for (double b : s.analysis.smooth) beats << juce::String (b, 5) << " ";
        v.setProperty ("beats", beats.trim(), nullptr);
        v.setProperty ("midi", s.midiFile.getFullPathName(), nullptr);
        v.setProperty ("click", s.clickFile.getFullPathName(), nullptr);
        v.setProperty ("source", s.sourceName, nullptr);
    }
    if (auto xml = v.createXml()) copyXmlToBinary (*xml, dest);
}

void TempoMapProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto v = juce::ValueTree::fromXml (*xml);
    if (! v.hasType ("TempoMapBPM")) return;
    guideBpm.store (v.getProperty ("guide", 95.0));
    targetBpm.store (v.getProperty ("target", 84.0));
    fixedTempo.store (v.getProperty ("fixed", false));
    keepPitch.store (v.getProperty ("keepPitch", true));
    liveClick.store (v.getProperty ("liveClick", false));
    clickGain.store ((float) (double) v.getProperty ("clickGain", 0.7));

    // Se guarda el tempo map (no el audio): el clic en vivo y los archivos siguen funcionando.
    auto tokens = juce::StringArray::fromTokens (v.getProperty ("beats").toString(), " ", "");
    tempo::Analysis a;
    for (auto& t : tokens) if (t.isNotEmpty()) a.smooth.push_back (t.getDoubleValue());
    if (a.smooth.size() >= 4) {
        a.beats = a.smooth;
        for (size_t k = 0; k + 1 < a.smooth.size(); ++k) a.bpms.push_back (60.0 / (a.smooth[k + 1] - a.smooth[k]));
        a.avg = 60.0 * (double) (a.smooth.size() - 1) / (a.smooth.back() - a.smooth.front());
        auto srt = a.bpms;
        std::sort (srt.begin(), srt.end());
        a.min = srt[(size_t) std::floor ((double) srt.size() * 0.02)];
        a.max = srt[(size_t) std::max (0.0, std::ceil ((double) srt.size() * 0.98) - 1)];
        a.detectedBpm = a.avg;
        a.ok = true;
        {
            const juce::ScopedLock sl (stateLock);
            analysis = a;
            midiFile = juce::File (v.getProperty ("midi").toString());
            clickFile = juce::File (v.getProperty ("click").toString());
            status = TXT ("Tempo map de «") + v.getProperty ("source").toString() + TXT ("» recuperado. Para convertir audio, capturá o cargá la canción de nuevo.");
        }
        const juce::SpinLock::ScopedLockType sl (beatsLock);
        liveBeatsSeconds = a.smooth;
    }
    ++version;
}

juce::AudioProcessorEditor* TempoMapProcessor::createEditor()
{
    return new TempoMapEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TempoMapProcessor();
}
