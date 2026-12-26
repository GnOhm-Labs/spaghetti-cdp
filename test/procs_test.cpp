// Runs every process on a generated stereo sound, at its defaults, and at the low and
// high end of every knob. usage: procs-test <folder with the CDP programs> [--ends [group] | group]
#include <cstdio>

#include "../src/cdp.h"

using namespace cdp;

// pitched bursts with a little noise: wavesets, events and a spectrum to work on
static Sound material(int rate, double seconds, double base) {
    Sound s;
    s.rate = rate;
    s.ch.assign(2, std::vector<float>((size_t)(rate * seconds)));
    unsigned seed = 1;
    for (size_t i = 0; i < s.ch[0].size(); i++) {
        double t = (double)i / rate, beat = std::fmod(t, 0.5);
        double env = std::min(1.0, beat / 0.005) * std::exp(-beat * 6);
        double f = base * (1 + (int)(t * 2) % 3 * 0.5);
        for (int c = 0; c < 2; c++) {
            seed = seed * 1103515245 + 12345;
            double noise = ((int)((seed >> 16) % 2001) - 1000) / 1000.0;
            double v = std::sin(6.283185307 * f * (c + 1) * t) + 0.4 * std::sin(6.283185307 * f * 3.1 * t) + 0.05 * noise;
            s.ch[c][i] = (float)(0.4 * env * v);
        }
    }
    return s;
}

// how much x differs from y: 0 the same, about 1 or more unrelated
struct Like {
    double length, level, samples;
};
static Like compare(const Sound &x, const Sound &y) {
    double xx = 0, yy = 0, dd = 0;
    for (size_t c = 0; c < std::max(x.ch.size(), y.ch.size()); c++) {
        const size_t n = std::max(x.frames(), y.frames());
        for (size_t i = 0; i < n; i++) {
            const double a = c < x.ch.size() && i < x.ch[c].size() ? x.ch[c][i] : 0;
            const double b = c < y.ch.size() && i < y.ch[c].size() ? y.ch[c][i] : 0;
            xx += a * a, yy += b * b, dd += (a - b) * (a - b);
        }
    }
    const double frames = std::max<double>(1, y.frames());
    return {std::fabs((double)x.frames() - (double)y.frames()) / frames,
            std::fabs(std::sqrt(xx) - std::sqrt(yy)) / std::max(1e-9, std::sqrt(yy)),
            std::sqrt(dd) / std::max(1e-9, std::sqrt(yy))};
}

// Finds the knobs CDP can move over time. An envelope held still has to sound like the
// knob set there (a program that cannot read the file may silently take it as zero), and
// a sloping one has to run. Prints "V|group/name|bits" for each process that has any.
static void probe(Runner &runner, const Proc &p, const Sound &a, const Sound &b) {
    std::vector<double> def;
    for (const Param &q : p.params) def.push_back(q.def);
    const Sound other = p.kind == Cross || p.kind == Pair ? b : Sound();
    auto good = [](const Result &r) {
        double peak = 0;
        for (auto &ch : r.sound.ch)
            for (float v : ch) peak = std::max(peak, (double)std::fabs(v));
        return r.error.empty() && !r.sound.empty() && peak > 0.001;
    };
    const Result base = runner.run(p, def, a, other);
    unsigned long long bits = 0;
    for (size_t i = 0; good(base) && i < p.params.size() && i < 64; i++) {
        const Param &q = p.params[i];
        const std::string name = q.name;
        if (q.scale == Choice || name == "seed" || name == "length s" || name == "length x len") continue;
        const std::string data = p.data ? p.data : "";
        if (data.find("{" + std::to_string(i + 1) + "}") != std::string::npos) continue;
        if (data.find("{beats}") != std::string::npos) continue;
        const float home = (float)toNorm(q, q.def);
        bool works = false, refused = false;
        for (double step : {0.2, -0.2, 0.45, -0.45}) {
            if (works || refused) break;
            float there = (float)std::min(1.0, std::max(0.0, home + step));
            auto set = def;
            set[i] = toPlain(q, there);
            if (std::fabs(set[i] - def[i]) < 1e-9) continue;
            there = (float)toNorm(q, set[i]);
            const Result fixed = runner.run(p, set, a, other);
            if (!good(fixed)) continue;
            if (compare(fixed.sound, base.sound).samples < 0.05) continue; // no telling: try further
            const Result again = runner.run(p, set, a, other);
            if (!good(again)) continue;
            const bool random = compare(again.sound, fixed.sound).samples > 0.02;
            Curves curves(p.params.size());
            curves[i] = {{0, there}, {1, there}};
            const Result flat = runner.run(p, def, a, other, curves);
            if (!good(flat)) {
                refused = true;
                break;
            }
            const Like like = compare(flat.sound, fixed.sound), moved = compare(flat.sound, base.sound);
            if (random) {
                // the same length and loudness as the setting, and not as the default's
                works = like.length < 0.1 && like.level < 0.25 &&
                        (moved.length > 2 * like.length + 0.05 || moved.level > 2 * like.level + 0.05);
            } else {
                works = like.length < 0.03 && like.samples < 0.25 && like.samples < moved.samples * 0.5;
            }
            if (works) {
                curves[i] = {{0, home}, {1, there}};
                works = good(runner.run(p, def, a, other, curves));
                if (!works) refused = true;
            }
        }
        if (works) bits |= 1ull << i;
        printf("  %s %s / %s: %s\n", works ? "yes" : "no ", p.name, q.name, refused ? "refused" : "");
    }
    if (bits) printf("V|%s/%s|%llu\n", p.group, p.name, bits);
    fflush(stdout);
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const std::string dir = argv[1];
    const bool ends = argc > 2 && !strcmp(argv[2], "--ends");
    const std::string only = ends ? (argc > 3 ? argv[3] : "") : argc > 2 ? argv[2] : "";
    const Sound a = material(48000, 3, 220), b = material(48000, 3, 330);
    Runner runner(std::wstring(dir.begin(), dir.end()));
    int bad = 0, total = 0;
    // every knob that takes an envelope moving at once, gently
    if (argc > 2 && !strcmp(argv[2], "--drawn")) {
        for (const Proc &p : procs()) {
            if (!p.varies) continue;
            std::vector<double> def;
            Curves curves(p.params.size());
            for (size_t i = 0; i < p.params.size(); i++) {
                def.push_back(p.params[i].def);
                const float home = (float)toNorm(p.params[i], p.params[i].def);
                if (p.varies >> i & 1) curves[i] = {{0, home}, {0.5f, home < 0.85f ? home + 0.1f : home - 0.1f}, {1, home}};
            }
            Result r = runner.run(p, def, a, p.kind == Cross || p.kind == Pair ? b : Sound(), curves);
            total++;
            if (!r.error.empty() || r.sound.empty()) bad++, printf("FAIL %s / %s  %s\n", p.group, p.name, r.error.c_str());
        }
        printf("%d of %d drawn runs failed\n", bad, total);
        return bad != 0;
    }
    if (argc > 2 && !strcmp(argv[2], "--varies")) {
        for (const Proc &p : procs())
            if (argc < 4 || !strcmp(argv[3], p.group)) probe(runner, p, a, b);
        return 0;
    }
    for (const Proc &p : procs()) {
        if (p.kind == Hosted) continue; // not CDP's
        if (only == "--more" ? !p.cmd : !only.empty() && only != p.group) continue;
        std::vector<double> def;
        for (const Param &q : p.params) def.push_back(q.def);
        std::vector<std::pair<std::string, std::vector<double>>> cases = {{"default", def}};
        if (ends) {
            for (size_t i = 0; i < def.size(); i++) {
                for (int hi = 0; hi < 2; hi++) {
                    auto v = def;
                    v[i] = hi ? p.params[i].high : p.params[i].low;
                    cases.push_back({std::string(p.params[i].name) + (hi ? " high" : " low"), v});
                }
            }
        }
        if (p.kind == Texture) {
            cases.push_back({"with B", def});
            // every harmony and every built-in shape
            for (size_t i = 0; i < def.size(); i++)
                for (int k = 1; ends && p.params[i].scale == Choice && k < (int)p.params[i].high; k++) {
                    auto v = def;
                    v[i] = k;
                    cases.push_back({std::string(p.params[i].name) + " " + p.params[i].choices[k], v});
                }
        }
        for (auto &c : cases) {
            total++;
            Result r = runner.run(p, c.second, a, p.kind == Cross || p.kind == Pair || (p.kind == Texture && c.first == "with B") ? b : Sound());
            double peak = 0;
            for (auto &ch : r.sound.ch)
                for (float v : ch) peak = std::max(peak, (double)std::fabs(v));
            const bool ok = r.error.empty() && !r.sound.empty() && peak > 0.001;
            if (!ok) bad++;
            if (r.junk) printf("junk %s %s: %zu samples silenced\n", p.name, c.first.c_str(), r.junk);
            if (!ok || !ends) {
                printf("%-4s %-9s %-22s %-18s %zu ch %6.2f s peak %.2f  %s\n", ok ? "ok" : "FAIL", p.group, p.name,
                       c.first.c_str(), r.sound.ch.size(), r.sound.seconds(), peak, r.error.c_str());
            }
        }
    }
    // texture keeps a stereo source's sides apart: a silent right stays silent
    for (const Proc &p : procs()) {
        if (p.kind != Texture) continue;
        std::vector<double> def;
        for (const Param &q : p.params) def.push_back(q.def);
        Sound oneSided = a;
        std::fill(oneSided.ch[1].begin(), oneSided.ch[1].end(), 0.f);
        Result r = runner.run(p, def, oneSided, Sound());
        double side[2] = {0, 0};
        for (size_t c = 0; c < r.sound.ch.size() && c < 2; c++)
            for (float v : r.sound.ch[c]) side[c] = std::max(side[c], (double)std::fabs(v));
        total++;
        if (!(side[0] > 0.001 && side[1] == 0)) {
            bad++;
            printf("FAIL %s stereo: left %.3f right %.3f %s\n", p.name, side[0], side[1], r.error.c_str());
        }
    }
    printf("%d of %d runs gave no sound\n", bad, total);
    return bad != 0;
}
