// The Wavetable module's oscillator. CDP's "waveform make" cuts one wave out of the sound
// going in; this plays such waves round and round at a chosen pitch.
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace cdp {
namespace wavetable {

const int kSize = 4096;   // samples in one wave, whatever length CDP cut
const int kPlaces = 64;   // the places along the sound a moving position stops at

// one wave, kept in halved band widths so that a high pitch does not fold back
struct Table {
    std::vector<std::vector<float>> level; // 4096 samples each; level 0 is the whole wave, level k > 0 holds 2048 >> k harmonics
};

// a round (circular) low pass: `keep` is the share of the sample rate that stays
inline std::vector<float> lowPass(const std::vector<float> &in, double keep, int size) {
    const double pi = 3.14159265358979323846;
    const double step = (double)in.size() / size, cut = std::min(keep, 0.5);
    const int reach = (int)std::ceil(8 / (2 * cut));
    const long long n = (long long)in.size();
    std::vector<float> out(size);
    for (int i = 0; i < size; i++) {
        const double at = i * step;
        const long long first = (long long)std::ceil(at - reach), last = (long long)std::floor(at + reach);
        double sum = 0, weights = 0;
        for (long long j = first; j <= last; j++) {
            const double d = j - at, x = 2 * pi * cut * d;
            const double w = (std::fabs(x) < 1e-9 ? 1 : std::sin(x) / x) * (0.5 + 0.5 * std::cos(pi * d / (reach + 1)));
            sum += w * in[(size_t)((j % n + n) % n)];
            weights += w;
        }
        out[i] = (float)(sum / weights);
    }
    return out;
}

// the usual fast Fourier transform, in place; the size is a power of two
inline void fft(std::vector<std::complex<double>> &a, bool back) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = (back ? 2 : -2) * 3.14159265358979323846 / len;
        const std::complex<double> turn(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1);
            for (size_t k = 0; k < len / 2; k++, w *= turn) {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
            }
        }
    }
}

// false for a silent cut
inline bool build(const std::vector<float> &wave, Table &t) {
    if (wave.size() < 2) return false;
    const std::vector<float> base = lowPass(wave, 0.5 * std::min(1.0, (double)kSize / wave.size()), kSize);
    std::vector<std::complex<double>> parts(base.begin(), base.end());
    fft(parts, false);
    parts[0] = 0; // no standing offset
    std::vector<std::vector<float>> level;
    double top = 0;
    // the whole wave first, then each time half as many harmonics
    for (int harmonics = kSize / 2; harmonics >= 1; harmonics /= 2) {
        std::vector<std::complex<double>> some = parts;
        for (int k = harmonics + 1; k < kSize - harmonics; k++) some[k] = 0;
        fft(some, true);
        level.emplace_back(kSize);
        for (int i = 0; i < kSize; i++) level.back()[i] = (float)(some[i].real() / kSize);
        if (level.size() == 1) {
            for (float x : level[0]) top = std::max(top, (double)std::fabs(x));
            if (top < 1e-4) return false;
            harmonics = kSize / 2; // the next one holds 1024
        }
    }
    // one scale for all, small enough that none of them goes over full
    top = 0;
    for (auto &l : level)
        for (float x : l) top = std::max(top, (double)std::fabs(x));
    for (auto &l : level)
        for (float &x : l) x = (float)(x / top);
    t.level = std::move(level);
    return true;
}

// the wave at `phase` 0..1, for a pitch that moves `step` table samples per output sample
inline float read(const Table &t, double phase, double step) {
    size_t k = 0;
    // level k holds 2048 >> k harmonics; all stay below half the output rate while 2^k >= step
    while (k + 1 < t.level.size() && (double)(1u << k) < step) k++;
    const std::vector<float> &w = t.level[k];
    const double at = phase * kSize;
    const size_t i = (size_t)at % kSize;
    const double f = at - std::floor(at);
    return (float)(w[i] + (w[(i + 1) % kSize] - w[i]) * f);
}

} // namespace wavetable
} // namespace cdp
