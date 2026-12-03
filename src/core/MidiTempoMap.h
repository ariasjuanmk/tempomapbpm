// Archivo MIDI estándar (tipo 1) con el tempo map:
// pista 1 = cambios de tempo en cada pulso + compás 4/4, pista 2 = clic (rimshot, canal 10) en cada pulso.
// Los tiempos son absolutos desde el inicio del proyecto (segundo 0 = compás 1).
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace tempo {

namespace detail {
struct Ev { long tick; std::vector<uint8_t> bytes; int order; };

inline void vlq (std::vector<uint8_t>& out, long n)
{
    std::vector<uint8_t> b { (uint8_t) (n & 127) };
    while (n >>= 7) b.insert (b.begin(), (uint8_t) ((n & 127) | 128));
    out.insert (out.end(), b.begin(), b.end());
}

inline std::vector<uint8_t> track (std::vector<Ev> ev)
{
    std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });
    std::vector<uint8_t> body;
    long last = 0;
    for (auto& e : ev) { vlq (body, e.tick - last); body.insert (body.end(), e.bytes.begin(), e.bytes.end()); last = e.tick; }
    body.insert (body.end(), { 0, 0xFF, 0x2F, 0 });
    const uint32_t L = (uint32_t) body.size();
    std::vector<uint8_t> out { 'M', 'T', 'r', 'k', (uint8_t) (L >> 24), (uint8_t) (L >> 16), (uint8_t) (L >> 8), (uint8_t) L };
    out.insert (out.end(), body.begin(), body.end());
    return out;
}

inline std::vector<uint8_t> metaText (uint8_t type, const std::string& s)
{
    std::vector<uint8_t> b { 0xFF, type };
    vlq (b, (long) s.size());
    b.insert (b.end(), s.begin(), s.end());
    return b;
}
} // namespace detail

inline std::vector<uint8_t> midiTempoMap (const std::vector<double>& beats, const std::string& title)
{
    using namespace detail;
    const int PPQ = 480;
    auto tempoEv = [] (double sec) {
        const long us = std::clamp<long> (std::lround (sec * 1e6), 1, 16777215);
        return std::vector<uint8_t> { 0xFF, 0x51, 3, (uint8_t) (us >> 16), (uint8_t) (us >> 8), (uint8_t) us };
    };
    std::vector<Ev> t0 { { 0, metaText (0x03, title.substr (0, 120)), 0 }, { 0, { 0xFF, 0x58, 4, 4, 2, 24, 8 }, 0 } };
    std::vector<Ev> t1 { { 0, metaText (0x03, "Click"), 0 } };

    // Antes del primer pulso: uno o más pulsos de entrada para que todo empiece en el segundo 0.
    const double i0 = beats[1] - beats[0];
    const size_t s = beats[0] >= 0.25 * i0 ? 0 : 1;
    const long n = std::max (1L, std::lround (beats[s] / i0));
    t0.push_back ({ 0, tempoEv (beats[s] / (double) n), 1 });
    long tick = n * PPQ;
    for (size_t k = s; k < beats.size(); ++k) {
        if (k + 1 < beats.size()) t0.push_back ({ tick, tempoEv (beats[k + 1] - beats[k]), 1 });
        t1.push_back ({ tick, { 0x99, 37, 100 }, 2 });
        t1.push_back ({ tick + 60, { 0x89, 37, 0 }, 1 });
        tick += PPQ;
    }
    std::vector<uint8_t> out { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, (uint8_t) (PPQ >> 8), (uint8_t) (PPQ & 255) };
    auto a = track (t0), b = track (t1);
    out.insert (out.end(), a.begin(), a.end());
    out.insert (out.end(), b.begin(), b.end());
    return out;
}

} // namespace tempo
