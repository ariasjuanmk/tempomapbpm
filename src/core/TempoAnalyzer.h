// Detección de pulsos y tempo map.
// Flujo de onset por flujo espectral + seguimiento de pulsos por programación dinámica (estilo Ellis 2007).
#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <functional>

namespace tempo {

constexpr double kPi = 3.14159265358979323846;

// Devuelve false para cancelar.
using Progress = std::function<bool(float)>;

struct Analysis {
    bool ok = false;
    std::vector<double> beats;   // segundos desde el inicio del audio analizado (crudos)
    std::vector<double> smooth;  // pulsos suavizados (los que se usan para todo lo demás)
    std::vector<double> bpms;    // BPM de cada intervalo entre pulsos suavizados
    double detectedBpm = 0, avg = 0, min = 0, max = 0;
};

namespace detail {

inline void fft (std::vector<double>& re, std::vector<double>& im, const std::vector<uint32_t>& rev)
{
    const size_t n = re.size();
    for (size_t i = 0; i < n; ++i) {
        const size_t j = rev[i];
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double a = -2.0 * tempo::kPi / (double) len, wr = std::cos (a), wi = std::sin (a);
        const size_t h = len >> 1;
        for (size_t i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (size_t k = 0; k < h; ++k) {
                const size_t p = i + k, q = p + h;
                const double tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
                re[q] = re[p] - tr; im[q] = im[p] - ti;
                re[p] += tr; im[p] += ti;
                const double t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
}

// Suaviza la posición de cada pulso con una recta ajustada a sus 5 vecinos:
// quita el temblor de la detección sin correr los pulsos de lugar.
inline std::vector<double> smoothBeats (const std::vector<double>& b)
{
    std::vector<double> out (b.size());
    const int n = (int) b.size();
    for (int k = 0; k < n; ++k) {
        const int lo = std::max (0, k - 2), hi = std::min (n - 1, k + 2);
        double cnt = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (int j = lo; j <= hi; ++j) { cnt++; sx += j; sy += b[(size_t) j]; sxx += (double) j * j; sxy += j * b[(size_t) j]; }
        const double den = cnt * sxx - sx * sx;
        const double m = std::abs (den) > 1e-12 ? (cnt * sxy - sx * sy) / den : 0;
        out[(size_t) k] = (sy - m * sx) / cnt + m * k;
    }
    for (size_t k = 1; k < out.size(); ++k)
        if (out[k] <= out[k - 1]) out[k] = out[k - 1] + 1e-3;
    return out;
}

} // namespace detail

// x: audio mono. fixedBpm > 0 fuerza el tempo (para los botones ÷2 y ×2).
// hintBpm > 0 elige la octava (mitad/doble) más cercana a ese valor.
inline Analysis analyze (const float* x, size_t length, double sr, double fixedBpm, double hintBpm, const Progress& progress)
{
    Analysis res;
    const int fd = sr >= 32000 ? 2 : 1;
    const double s = sr / fd;
    const size_t n = length / (size_t) fd;
    std::vector<float> y (n);
    for (size_t i = 0; i < n; ++i) {
        double a = 0;
        for (int j = 0; j < fd; ++j) a += x[i * (size_t) fd + (size_t) j];
        y[i] = (float) (a / fd);
    }

    const int N = 1024, H = 256, B = N / 2;
    if (n < (size_t) N * 4) return res;
    const size_t F = (n - (size_t) N) / (size_t) H + 1;
    const double fps = s / H;

    std::vector<double> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (2 * tempo::kPi * i / N);
    std::vector<uint32_t> rev ((size_t) N);
    const int bits = (int) std::log2 (N);
    for (int i = 0; i < N; ++i) {
        uint32_t r = 0;
        for (int b = 0; b < bits; ++b) r |= (uint32_t) (((i >> b) & 1) << (bits - 1 - b));
        rev[(size_t) i] = r;
    }

    std::vector<double> re ((size_t) N), im ((size_t) N);
    std::vector<float> prev ((size_t) B, 0.0f), env (F, 0.0f);
    for (size_t t = 0; t < F; ++t) {
        const size_t o = t * (size_t) H;
        for (int i = 0; i < N; ++i) { re[(size_t) i] = y[o + (size_t) i] * w[(size_t) i]; im[(size_t) i] = 0; }
        detail::fft (re, im, rev);
        double fl = 0;
        for (int k = 1; k < B; ++k) {
            const float m = (float) std::log1p (10.0 * std::hypot (re[(size_t) k], im[(size_t) k]));
            const float d = m - prev[(size_t) k];
            if (d > 0) fl += d;
            prev[(size_t) k] = m;
        }
        env[t] = t ? (float) fl : 0.0f;
        if (t % 800 == 0 && progress && ! progress (0.8f * (float) t / (float) F)) return res;
    }

    // Quitar la tendencia lenta y normalizar.
    const int M = (int) std::lround (fps * 0.2);
    std::vector<double> cs (F + 1, 0.0), e (F, 0.0);
    for (size_t t = 0; t < F; ++t) cs[t + 1] = cs[t] + env[t];
    double sq = 0;
    for (size_t t = 0; t < F; ++t) {
        const size_t a = t >= (size_t) M ? t - (size_t) M : 0, b = std::min (F, t + (size_t) M + 1);
        const double mu = (cs[b] - cs[a]) / (double) (b - a), v = env[t] - mu;
        e[t] = v > 0 ? v : 0;
        sq += e[t] * e[t];
    }
    const double sd = std::sqrt (sq / (double) F);
    if (sd > 0) for (auto& v : e) v /= sd;

    // Tempo global.
    double period;
    if (fixedBpm > 0) {
        period = 60.0 * fps / fixedBpm;
    } else {
        const int lmin = (int) std::floor (60 * fps / 240);
        const int lmax = (int) std::min<double> ((double) F - 2, std::ceil (60 * fps / 40));
        std::vector<double> ac ((size_t) lmax + 2, 0.0);
        for (int L = lmin; L <= lmax + 1; ++L) {
            double a = 0;
            for (size_t t = 0; t + (size_t) L < F; ++t) a += e[t] * e[t + (size_t) L];
            ac[(size_t) L] = a / (double) (F - (size_t) L);
        }
        int bl = lmin; double bv = -1e300;
        for (int L = lmin; L <= lmax; ++L) {
            const double bpm = 60 * fps / L, wt = std::exp (-0.5 * std::pow (std::log2 (bpm / 120), 2));
            const double v = ac[(size_t) L] * wt;
            if (v > bv) { bv = v; bl = L; }
        }
        double dl = 0;
        if (bl > lmin && bl < lmax) {
            const double a = ac[(size_t) bl - 1], b = ac[(size_t) bl], c = ac[(size_t) bl + 1], den = a - 2 * b + c;
            if (den < 0) dl = 0.5 * (a - c) / den;
        }
        period = bl + dl;
        if (hintBpm >= 20) {
            double bpm = 60 * fps / period;
            while (bpm > hintBpm * 1.414) bpm /= 2;
            while (bpm < hintBpm / 1.414) bpm *= 2;
            period = 60 * fps / bpm;
        }
    }

    // Puntaje local: envolvente suavizada con una gaussiana angosta.
    const int R = (int) std::lround (period);
    std::vector<double> ls (F, 0.0);
    for (size_t t = 0; t < F; ++t) {
        double a = 0;
        for (int k = -R; k <= R; ++k) {
            const long u = (long) t + k;
            if (u >= 0 && u < (long) F) a += e[(size_t) u] * std::exp (-0.5 * std::pow (k * 32.0 / period, 2));
        }
        ls[t] = a;
    }
    if (progress && ! progress (0.9f)) return res;

    // Programación dinámica: cada pulso busca al anterior cerca de un período.
    std::vector<double> score (F, 0.0);
    std::vector<long> back (F, -1);
    const double tight = 100;
    const long P2 = std::lround (2 * period), Ph = std::lround (period / 2);
    for (long t = 0; t < (long) F; ++t) {
        double bv = -1e300; long bi = -1;
        for (long p = std::max (0L, t - P2); p <= t - Ph; ++p) {
            const double r = std::log ((double) (t - p) / period), v = score[(size_t) p] - tight * r * r;
            if (v > bv) { bv = v; bi = p; }
        }
        if (bi >= 0) { score[(size_t) t] = ls[(size_t) t] + bv; back[(size_t) t] = bi; }
        else score[(size_t) t] = ls[(size_t) t];
    }
    long t = (long) F - 1; double bv = -1e300;
    for (long k = std::max (0L, (long) F - R); k < (long) F; ++k)
        if (score[(size_t) k] > bv) { bv = score[(size_t) k]; t = k; }
    std::vector<long> bt;
    while (t >= 0) { bt.push_back (t); t = back[(size_t) t]; }
    std::reverse (bt.begin(), bt.end());

    // Recortar pulsos débiles al principio y al final (silencios).
    double rms = 0;
    for (auto b : bt) rms += ls[(size_t) b] * ls[(size_t) b];
    rms = std::sqrt (rms / (double) std::max<size_t> (1, bt.size()));
    size_t a = 0, b = bt.empty() ? 0 : bt.size() - 1;
    while (a < b && ls[(size_t) bt[a]] < 0.5 * rms) a++;
    while (b > a && ls[(size_t) bt[b]] < 0.5 * rms) b--;

    for (size_t j = a; j <= b && j < bt.size(); ++j) {
        const long k = bt[j];
        double d = 0;
        if (k > 0 && k < (long) F - 1) {
            const double p = ls[(size_t) k - 1], q = ls[(size_t) k], r = ls[(size_t) k + 1], den = p - 2 * q + r;
            if (den < 0) d = std::max (-0.5, std::min (0.5, 0.5 * (p - r) / den));
        }
        res.beats.push_back (((k + d) * H + N / 2 + H / 2) / s);
    }
    res.detectedBpm = 60 * fps / period;
    if (res.beats.size() < 4) return res;

    res.smooth = detail::smoothBeats (res.beats);
    for (size_t k = 0; k + 1 < res.smooth.size(); ++k) res.bpms.push_back (60.0 / (res.smooth[k + 1] - res.smooth[k]));
    res.avg = 60.0 * (double) (res.smooth.size() - 1) / (res.smooth.back() - res.smooth.front());
    auto srt = res.bpms;
    std::sort (srt.begin(), srt.end());
    res.min = srt[(size_t) std::floor ((double) srt.size() * 0.02)];
    res.max = srt[(size_t) std::max (0.0, std::ceil ((double) srt.size() * 0.98) - 1)];
    res.ok = true;
    if (progress) progress (1.0f);
    return res;
}

} // namespace tempo
