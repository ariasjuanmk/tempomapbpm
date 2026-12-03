// Mapa de tiempo: para cada posición del audio de salida, qué posición del original va ahí.
// Lineal por tramos, en muestras.
#pragma once
#include <vector>
#include <cmath>
#include <cstddef>

namespace tempo {

struct TimeMap {
    std::vector<double> o, i; // salida -> entrada (muestras), crecientes

    double outLength() const { return o.back(); }

    // Para consultas en orden creciente (barato). Fuera del mapa extrapola con el último tramo.
    struct Cursor {
        const TimeMap& m;
        size_t j = 0;
        double operator() (double x) {
            while (j + 2 < m.o.size() && m.o[j + 1] <= x) ++j;
            const double o0 = m.o[j], o1 = m.o[j + 1];
            return m.i[j] + (m.i[j + 1] - m.i[j]) * (x - o0) / (o1 - o0);
        }
    };
};

// Mismo cambio de velocidad para todo el tema. ratio = BPM nuevo / BPM original.
inline TimeMap constantMap (size_t length, double ratio)
{
    return { { 0.0, (double) length / ratio }, { 0.0, (double) length } };
}

// Clava cada pulso detectado a una grilla exacta de targetBpm.
// beats: segundos desde el inicio del audio. Antes del primer pulso y después del último
// se usa el tempo del primer y del último intervalo.
inline TimeMap fixedMap (const std::vector<double>& beats, double targetBpm, double sr, size_t length)
{
    TimeMap m;
    const double T = 60.0 / targetBpm, dur = (double) length / sr;
    const size_t n = beats.size();
    const double r0 = T / (beats[1] - beats[0]), rL = T / (beats[n - 1] - beats[n - 2]);
    const double t0 = beats[0] * r0;
    m.o.push_back (0); m.i.push_back (0);
    for (size_t k = 0; k < n; ++k) { m.o.push_back ((t0 + (double) k * T) * sr); m.i.push_back (beats[k] * sr); }
    m.o.push_back ((t0 + (double) (n - 1) * T + std::max (0.0, dur - beats[n - 1]) * rL) * sr);
    m.i.push_back ((double) length);
    return m;
}

} // namespace tempo
