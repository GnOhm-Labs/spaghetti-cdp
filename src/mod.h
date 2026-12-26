// The patch's modulators: an LFO and a step LFO. They make no sound. At render time each
// becomes a line over the sound, the same kind that is drawn by hand, around the knob it moves.
// Included by patch.h.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace cdp {

enum LfoShape { sSine, sTriangle, sSaw, sSquare, sRandom, sShapes };
const int kMostSteps = 32;
const double kSlowestHz = 0.01, kFastestHz = 20;
const int kDivisions = 6;
inline const wchar_t *const kDivisionNames[kDivisions] = {L"1/1", L"1/2", L"1/4", L"1/8", L"1/16", L"1/32"};
const double kBeats[kDivisions] = {4, 2, 1, 0.5, 0.25, 0.125}; // quarter notes in each

struct Lfo {
    int shape = sSine;
    bool sync = false; // to the host's tempo
    float hz = 0.5f;   // free: cycles a second (a step LFO: steps a second)
    int division = 3;  // synced: the length of a cycle (a step LFO: of a step)
    int feel = 0;      // straight, dotted, triplet
    int count = 16;    // steps
    float glide = 0, phase = 0;
    unsigned seed = 1; // for the random shape
    std::vector<float> steps = {.5f, .9f, .3f, .7f, 1,  .1f, .6f, .4f, .2f, .8f, .5f, 1,  0,  .7f, .3f, .6f,
                                .5f, .9f, .3f, .7f, 1,  .1f, .6f, .4f, .2f, .8f, .5f, 1,  0,  .7f, .3f, .6f};
};

// how long a cycle is (a step LFO: a step), in seconds
inline double lfoUnit(const Lfo &l, double bpm) {
    if (!l.sync) return 1 / std::min(kFastestHz, std::max(kSlowestHz, (double)l.hz));
    const double feel = l.feel == 1 ? 1.5 : l.feel == 2 ? 2.0 / 3 : 1;
    return kBeats[std::min(kDivisions - 1, std::max(0, l.division))] * feel * 60 / std::min(999.0, std::max(20.0, bpm));
}

inline float lfoRandom(unsigned seed, long long cycle) { // the same every time it is asked
    unsigned long long x = (unsigned long long)cycle * 0x9E3779B97F4A7C15ull + seed * 0xBF58476D1CE4E5B9ull;
    x ^= x >> 31, x *= 0x94D049BB133111EBull, x ^= x >> 29;
    return (float)((x >> 40) / (double)(1u << 24)) * 2 - 1;
}

// where the modulator is, -1..1, so many seconds into the sound
inline float lfoAt(const Lfo &l, bool stepped, double seconds, double bpm) {
    const double pos = seconds / lfoUnit(l, bpm) + l.phase * (stepped ? l.count : 1);
    const long long whole = (long long)std::floor(pos);
    const double f = pos - whole;
    if (stepped) {
        const int count = std::min(kMostSteps, std::max(1, l.count)), i = (int)(((whole % count) + count) % count);
        float v = l.steps[i];
        if (l.glide > 0 && f < l.glide) {
            const float before = l.steps[(i + count - 1) % count];
            v = before + (v - before) * (float)(f / l.glide);
        }
        return 2 * v - 1;
    }
    switch (l.shape) {
    case sTriangle: return (float)(f < 0.25 ? 4 * f : f < 0.75 ? 2 - 4 * f : 4 * f - 4);
    case sSaw: return (float)(2 * f - 1);
    case sSquare: return f < 0.5 ? 1.f : -1.f;
    case sRandom: return lfoRandom(l.seed, whole);
    default: return (float)std::sin(6.283185307179586 * f);
    }
}

// the knob's line over `span` seconds: it swings around `base`, up to half its travel each way
template <class Curve> Curve lfoCurve(const Lfo &l, bool stepped, float base, float amount, double span, double bpm) {
    const double unit = lfoUnit(l, bpm), cycles = span / unit / (stepped ? 1.0 / 8 : 1);
    std::vector<double> at = {0, span};
    const int even = (int)std::min(6000.0, std::max(64.0, cycles * 32));
    for (int i = 1; i < even; i++) at.push_back(span * i / even);
    // where it jumps, a point on each side keeps the edge upright
    if (stepped || l.shape == sSaw || l.shape == sSquare || l.shape == sRandom) {
        const double every = !stepped && l.shape == sSquare ? 0.5 : 1;
        const double start = l.phase * (stepped ? l.count : 1);
        double edge = std::ceil(start / every) * every;
        for (int i = 0; i < 2500; i++, edge += every) {
            const double s = (edge - start) * unit;
            if (s >= span) break;
            if (s > 0.001) at.push_back(s - 0.0003), at.push_back(s + 0.0003);
        }
    }
    std::sort(at.begin(), at.end());
    Curve c;
    for (double s : at) {
        const float t = span > 0 ? (float)std::min(1.0, s / span) : 0;
        if (!c.empty() && t <= c.back().t) continue;
        c.push_back({t, std::min(1.f, std::max(0.f, base + amount * 0.5f * lfoAt(l, stepped, s, bpm)))});
    }
    if (c.size() < 2) c = {{0, base}, {1, base}};
    return c;
}

} // namespace cdp
