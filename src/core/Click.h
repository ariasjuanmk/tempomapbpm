// Clic de metrónomo que sigue el tempo map.
#pragma once
#include <vector>
#include <cmath>
#include "TempoAnalyzer.h"
#include <cstddef>

namespace tempo {

// Una muestra del golpe de clic (posición i dentro del golpe). Acentúa cada 4 pulsos.
inline float clickSample (size_t i, double sr, bool accent)
{
    const double len = 0.03 * sr;
    if ((double) i >= len) return 0.0f;
    const double f = accent ? 1800.0 : 1200.0;
    return (float) (0.6 * std::sin (2 * tempo::kPi * f * (double) i / sr) * std::exp (-(double) i / (len / 5)));
}

inline size_t clickLength (double sr) { return (size_t) (0.03 * sr) + 1; }

// Archivo de clic solo: empieza en el segundo 0 del proyecto, así se alinea al soltarlo al principio.
// beats en segundos absolutos del proyecto.
inline std::vector<float> renderClickTrack (const std::vector<double>& beats, double sr, double tailSeconds = 1.0)
{
    if (beats.empty()) return {};
    const size_t L = clickLength (sr);
    std::vector<float> out ((size_t) ((beats.back() + tailSeconds) * sr) + L, 0.0f);
    for (size_t k = 0; k < beats.size(); ++k) {
        const long s0 = std::lround (beats[k] * sr);
        if (s0 < 0) continue;
        for (size_t i = 0; i < L && (size_t) s0 + i < out.size(); ++i) out[(size_t) s0 + i] += clickSample (i, sr, k % 4 == 0);
    }
    return out;
}

} // namespace tempo
