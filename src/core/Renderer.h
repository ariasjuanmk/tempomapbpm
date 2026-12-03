// Render offline siguiendo un TimeMap.
// - Mantener tono: Signalsmith Stretch (MIT) con velocidad variable.
// - Vinilo: re-muestreo (cambia velocidad y tono juntos, como un plato).
#pragma once
#include "TimeMap.h"
#include "TempoAnalyzer.h" // Progress
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <vector>
#include <algorithm>

namespace tempo {

using Channels = std::vector<std::vector<float>>;

inline Channels renderVinyl (const std::vector<const float*>& in, size_t length, const TimeMap& m, const Progress& progress)
{
    const size_t N = (size_t) std::floor (m.outLength());
    Channels out (in.size(), std::vector<float> (N, 0.0f));
    for (size_t c = 0; c < in.size(); ++c) {
        TimeMap::Cursor f { m };
        const float* src = in[c];
        for (size_t i = 0; i < N; ++i) {
            const double p = f ((double) i);
            const long j = (long) std::floor (p);
            const float fr = (float) (p - (double) j);
            const float a = (j >= 0 && (size_t) j < length) ? src[j] : 0.0f;
            const float b = (j + 1 >= 0 && (size_t) (j + 1) < length) ? src[j + 1] : 0.0f;
            out[c][i] = a * (1 - fr) + b * fr;
            if ((i & 262143) == 0 && progress && ! progress (((float) c + (float) i / (float) N) / (float) in.size())) return {};
        }
    }
    return out;
}

inline Channels renderKeepPitch (const std::vector<const float*>& in, size_t length, double sr, const TimeMap& m, const Progress& progress)
{
    const int nc = (int) in.size();
    signalsmith::stretch::SignalsmithStretch<float> st;
    st.presetDefault (nc, (float) sr);
    const int inLat = st.inputLatency(), outLat = st.outputLatency();
    const size_t N = (size_t) std::floor (m.outLength());
    const size_t blk = 1024;

    // El estirador necesita ver un poco de audio "por delante": completamos con silencio al final.
    const double rateEnd = (m.i[m.i.size() - 1] - m.i[m.i.size() - 2]) / (m.o[m.o.size() - 1] - m.o[m.o.size() - 2]);
    const size_t pad = (size_t) inLat + (size_t) std::ceil (std::max (1.0, rateEnd) * (outLat + 2 * (int) blk)) + 64;
    Channels pin ((size_t) nc, std::vector<float> (length + pad, 0.0f));
    for (int c = 0; c < nc; ++c) std::copy (in[(size_t) c], in[(size_t) c] + length, pin[(size_t) c].begin());
    Channels out ((size_t) nc, std::vector<float> (N + blk, 0.0f));

    auto ptrs = [] (Channels& ch, size_t offset) {
        std::vector<float*> p;
        for (auto& v : ch) p.push_back (v.data() + offset);
        return p;
    };

    const double rate0 = (m.i[1] - m.i[0]) / (m.o[1] - m.o[0]);
    const size_t total = length + pad;
    size_t inPos = std::min<size_t> ((size_t) st.outputSeekLength ((float) rate0), total);
    st.outputSeek (ptrs (pin, 0), (int) inPos);

    // Para que la salida en x corresponda a la entrada f(x), hay que ir alimentando
    // el estirador adelantado según su latencia.
    TimeMap::Cursor f { m };
    for (size_t x = 0; x < N; x += blk) {
        const size_t b = std::min (blk, N - x);
        const double target = f ((double) (x + b + (size_t) outLat)) + inLat;
        const size_t inEnd = std::clamp<size_t> ((size_t) std::max (0.0, std::round (target)), inPos, total);
        st.process (ptrs (pin, inPos), (int) (inEnd - inPos), ptrs (out, x), (int) b);
        inPos = inEnd;
        if (progress && (x / blk) % 64 == 0 && ! progress ((float) x / (float) N)) return {};
    }
    for (auto& v : out) v.resize (N);
    return out;
}

} // namespace tempo
