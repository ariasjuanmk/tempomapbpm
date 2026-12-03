// Prueba de la parte de audio sin JUCE: batería sintética con tempo variable,
// detección, render a tempo fijo y re-análisis del resultado.
#include "../src/core/TempoAnalyzer.h"
#include "../src/core/TimeMap.h"
#include "../src/core/Renderer.h"
#include "../src/core/MidiTempoMap.h"
#include "../src/core/Click.h"
#include <cstdio>
#include <fstream>
#include <random>
#include <chrono>
#include <array>

using namespace tempo;

static std::vector<float> song (double base, double amp, double dur, double sr, std::vector<double>& truth)
{
    const size_t len = (size_t) (sr * dur);
    std::vector<float> x (len, 0.0f);
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> U (-0.5f, 0.5f);
    double t = 0.5;
    while (t < dur - 1) { truth.push_back (t); t += 60.0 / (base + amp * std::sin (t / 11) + (t / dur) * 3); }
    auto add = [&] (double t0, auto fn, size_t L) {
        const size_t s0 = (size_t) std::lround (t0 * sr);
        for (size_t i = 0; i < L && s0 + i < len; ++i) x[s0 + i] += fn ((double) i);
    };
    for (size_t k = 0; k < truth.size(); ++k) {
        const double tt = truth[k], nx = k + 1 < truth.size() ? truth[k + 1] : tt + 0.6, half = (tt + nx) / 2;
        if (k % 2 == 0) add (tt, [&] (double i) { return (float) (0.9 * std::sin (2 * tempo::kPi * (50 + 90 * std::exp (-i / 250)) * i / sr) * std::exp (-i / 2500)); }, 9000);
        else add (tt, [&] (double i) { return (float) ((U (rng) * 0.9 + 0.3 * std::sin (2 * tempo::kPi * 190 * i / sr)) * std::exp (-i / 1800)); }, 7000);
        add (tt, [&] (double i) { return (float) (U (rng) * 0.25 * std::exp (-i / 120)); }, 2000);
        add (half, [&] (double i) { return (float) (U (rng) * 0.2 * std::exp (-i / 120)); }, 2000);
        const double f = std::array<double, 4> { 55, 55, 73.4, 65.4 }[(k / 4) % 4];
        add (tt, [&] (double i) { return (float) (0.35 * std::sin (2 * tempo::kPi * f * i / sr) * std::min (1.0, i / 400)); }, (size_t) ((nx - tt) * sr));
    }
    return x;
}

static double medianErr (const std::vector<double>& got, const std::vector<double>& truth)
{
    std::vector<double> e;
    for (double b : got) { double m = 1e9; for (double q : truth) m = std::min (m, std::abs (b - q)); e.push_back (m); }
    std::sort (e.begin(), e.end());
    return e[e.size() / 2] * 1000;
}

int main()
{
    const double sr = 44100;
    int fails = 0;
    for (double base : { 72.0, 84.0, 95.0, 128.0 }) {
        std::vector<double> truth;
        auto x = song (base, 3, 90, sr, truth);
        auto a = analyze (x.data(), x.size(), sr, 0, 95, nullptr);
        const double err = a.ok ? medianErr (a.smooth, truth) : 1e9;
        const bool ok = a.ok && std::abs ((long) a.smooth.size() - (long) truth.size()) <= 1 && std::abs (a.avg - base) < base * 0.05 && err < 5;
        fails += ! ok;
        std::printf ("%s base %.0f: promedio %.2f, %zu/%zu pulsos, error mediano %.2f ms\n", ok ? "OK " : "MAL", base, a.avg, a.smooth.size(), truth.size(), err);

        if (base == 95) {
            // Render a 84 BPM fijos, manteniendo tono, y volver a analizar.
            auto m = fixedMap (a.smooth, 84, sr, x.size());
            std::vector<const float*> in { x.data() };
            auto t0 = std::chrono::steady_clock::now();
            auto out = renderKeepPitch (in, x.size(), sr, m, nullptr);
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            auto b = analyze (out[0].data(), out[0].size(), sr, 0, 84, nullptr);
            // Los pulsos esperados en la salida son los puntos del mapa.
            std::vector<double> expect;
            for (size_t k = 1; k + 1 < m.o.size(); ++k) expect.push_back (m.o[k] / sr);
            const double e2 = medianErr (b.smooth, expect);
            const bool ok2 = b.ok && std::abs (b.avg - 84) < 0.3 && (b.max - b.min) < 1.5 && e2 < 8;
            fails += ! ok2;
            std::printf ("%s render fijo 84: promedio %.2f, min %.2f, max %.2f, error vs grilla %.2f ms, %.2f s de proceso\n", ok2 ? "OK " : "MAL", b.avg, b.min, b.max, e2, secs);

            auto v = renderVinyl (in, x.size(), constantMap (x.size(), 84.0 / 95.0), nullptr);
            const bool ok3 = std::abs ((double) v[0].size() - x.size() * 95.0 / 84.0) < 2;
            fails += ! ok3;
            std::printf ("%s vinilo: largo %zu\n", ok3 ? "OK " : "MAL", v[0].size());

            auto mid = midiTempoMap (a.smooth, "prueba");
            std::ofstream ("/tmp/core_test.mid", std::ios::binary).write ((const char*) mid.data(), (std::streamsize) mid.size());
            std::ofstream bt ("/tmp/core_test_beats.txt");
            for (double q : a.smooth) bt << q << "\n";

            auto clk = renderClickTrack (a.smooth, sr, 0);
            size_t peaks = 0;
            for (double q : a.smooth) peaks += std::abs (clk[(size_t) std::lround (q * sr) + 20]) > 0.1f;
            const bool ok4 = peaks == a.smooth.size();
            fails += ! ok4;
            std::printf ("%s clic: %zu/%zu golpes en su lugar\n", ok4 ? "OK " : "MAL", peaks, a.smooth.size());
        }
    }
    std::printf (fails ? "\n%d pruebas fallaron\n" : "\nTodo bien\n", fails);
    return fails;
}
