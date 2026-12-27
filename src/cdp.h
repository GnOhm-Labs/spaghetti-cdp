// Running CDP: sounds in memory, a scratch folder, one program after another.
#pragma once

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "procs.h"

namespace cdp {

struct Sound {
    int rate = 0;
    std::vector<std::vector<float>> ch; // one or two, equal lengths
    size_t frames() const { return ch.empty() ? 0 : ch[0].size(); }
    double seconds() const { return rate ? (double)frames() / rate : 0; }
    bool empty() const { return frames() == 0; }
};

const double kMaxSeconds = 600; // of any sound read back, so a wild setting cannot eat the memory

// Starts a program that inherits the given handles and no others. With the usual "inherit
// everything", programs started at the same moment got hold of each other's files, and then
// could not open their own.
inline BOOL startWithOnly(std::vector<HANDLE> handles, const wchar_t *exe, wchar_t *line, DWORD flags, const wchar_t *folder,
                          STARTUPINFOW si, PROCESS_INFORMATION *pi) {
    handles.erase(std::remove(handles.begin(), handles.end(), INVALID_HANDLE_VALUE), handles.end());
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    std::vector<char> memory(size);
    STARTUPINFOEXW ex = {};
    ex.StartupInfo = si;
    ex.StartupInfo.cb = sizeof(ex);
    ex.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)memory.data();
    if (handles.empty() || !InitializeProcThreadAttributeList(ex.lpAttributeList, 1, 0, &size)) return FALSE;
    BOOL ok = UpdateProcThreadAttribute(ex.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles.data(),
                                        handles.size() * sizeof(HANDLE), NULL, NULL);
    ok = ok && CreateProcessW(exe, line, NULL, NULL, TRUE, flags | EXTENDED_STARTUPINFO_PRESENT, NULL, folder, &ex.StartupInfo, pi);
    DeleteProcThreadAttributeList(ex.lpAttributeList);
    return ok;
}

inline bool readWav(const std::wstring &path, Sound &out, int most_channels = 2) {
    FILE *f = _wfopen(path.c_str(), L"rbN");
    if (!f) return false;
    auto u16 = [](const unsigned char *p) { return (uint32_t)(p[0] | p[1] << 8); };
    auto u32 = [](const unsigned char *p) { return (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); };
    unsigned char h[12];
    int format = 0, channels = 0, bits = 0, rate = 0;
    bool ok = false;
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) {
        while (fread(h, 1, 8, f) == 8) {
            uint32_t size = u32(h + 4);
            if (!memcmp(h, "fmt ", 4) && size >= 16 && size < 1024) {
                std::vector<unsigned char> b(size + (size & 1));
                if (fread(b.data(), 1, b.size(), f) != b.size()) break;
                format = u16(&b[0]);
                channels = u16(&b[2]);
                rate = u32(&b[4]);
                bits = u16(&b[14]);
                if (format == 0xFFFE && size >= 26) format = u16(&b[24]); // extensible
            } else if (!memcmp(h, "data", 4)) {
                const int bytes = bits / 8;
                if (channels < 1 || channels > 64 || rate < 1000 || bytes < 1 || bytes > 8) break;
                if (!(format == 1 && bytes <= 4) && !(format == 3 && (bytes == 4 || bytes == 8))) break;
                const size_t frame = (size_t)bytes * channels;
                const size_t most = (size_t)(kMaxSeconds * rate);
                const int keep = std::min(channels, most_channels);
                out.rate = rate;
                out.ch.assign(keep, {});
                std::vector<unsigned char> block(frame * 4096);
                size_t left = size / frame, done = 0;
                while (left && done < most) {
                    size_t n = fread(block.data(), frame, std::min<size_t>(left, 4096), f);
                    if (!n) break;
                    for (size_t i = 0; i < n; i++) {
                        for (int c = 0; c < keep; c++) {
                            const unsigned char *p = &block[i * frame + c * bytes];
                            float v = 0;
                            if (format == 3 && bytes == 4) memcpy(&v, p, 4);
                            else if (format == 3) {
                                double d;
                                memcpy(&d, p, 8);
                                v = (float)d;
                            } else if (bytes == 1) v = (p[0] - 128) / 128.f;
                            else {
                                uint32_t s = 0;
                                for (int b = 0; b < bytes; b++) s |= (uint32_t)p[b] << (8 * (4 - bytes + b));
                                v = (float)((int32_t)s / 2147483648.0);
                            }
                            out.ch[c].push_back(std::isfinite(v) ? v : 0);
                        }
                    }
                    left -= n;
                    done += n;
                }
                ok = !out.empty();
                break;
            } else if (fseek(f, size + (size & 1), SEEK_CUR)) {
                break;
            }
        }
    }
    fclose(f);
    return ok;
}

// 32-bit float, all the channels of s, or only the one asked for
inline bool writeWav(const std::wstring &path, const Sound &s, int only = -1) {
    FILE *f = _wfopen(path.c_str(), L"wbN");
    if (!f) return false;
    const uint32_t channels = only < 0 ? (uint32_t)s.ch.size() : 1;
    const uint32_t data = (uint32_t)(s.frames() * channels * 4);
    auto u32 = [f](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f);
    u32(36 + data);
    fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(3);
    u16((uint16_t)channels);
    u32(s.rate);
    u32(s.rate * channels * 4);
    u16((uint16_t)(channels * 4));
    u16(32);
    fwrite("data", 1, 4, f);
    u32(data);
    std::vector<float> block;
    block.reserve(8192);
    for (size_t i = 0; i < s.frames(); i++) {
        for (uint32_t c = 0; c < channels; c++) block.push_back(s.ch[only < 0 ? c : only][i]);
        if (block.size() >= 8192 || i + 1 == s.frames()) {
            fwrite(block.data(), 4, block.size(), f);
            block.clear();
        }
    }
    return fclose(f) == 0;
}

// the knob's 0..1 to what CDP is told, and back
inline double toPlain(const Param &p, double n) {
    if (p.scale == Exp && p.low > 0) return p.low * std::pow(p.high / p.low, n);
    double v = p.low + n * (p.high - p.low);
    return p.scale == Int || p.scale == Choice ? std::floor(v + 0.5) : v;
}
inline double toNorm(const Param &p, double v) {
    if (p.scale == Exp && p.low > 0) return std::log(v / p.low) / std::log(p.high / p.low);
    return (v - p.low) / (p.high - p.low);
}

// an optional setting left where CDP has it: then it is not passed at all
inline bool atDefault(const Param &p, double v) { return std::fabs(v - p.def) <= 1e-4 * std::max(1.0, std::fabs(p.def)); }

// an envelope: a knob's path over the sound, both axes 0..1
struct Point {
    float t, v;
    float bend = 0; // how the line to the next point curves; 0: straight
};
using Curve = std::vector<Point>;   // in time order, from t = 0 to t = 1
using Curves = std::vector<Curve>;  // one for each knob, empty where the knob stands still

// the way from one point to the next: u of the time gives this share of the change.
// above 0 starts slowly, below 0 starts fast
const float kMostBend = 12;
inline double bent(double u, double k) { return std::fabs(k) < 1e-3 ? u : std::expm1(k * u) / std::expm1(k); }

// the bend that takes the line through share s of the change at u of the time
inline float bendThrough(double u, double s) {
    double low = -kMostBend, high = kMostBend; // the share falls as the bend rises
    for (int i = 0; i < 40; i++) {
        const double mid = (low + high) / 2;
        (bent(u, mid) > s ? low : high) = mid;
    }
    return (float)((low + high) / 2);
}

inline float along(const Curve &c, float t) {
    if (t <= c.front().t) return c.front().v;
    for (size_t i = 1; i < c.size(); i++)
        if (t <= c[i].t) {
            const float w = c[i].t - c[i - 1].t;
            return w > 0 ? c[i - 1].v + (c[i].v - c[i - 1].v) * (float)bent((t - c[i - 1].t) / w, c[i - 1].bend) : c[i].v;
        }
    return c.back().v;
}

// the same line with its curves cut into short straight pieces, for drawing and for plugins
inline Curve straight(const Curve &c) {
    Curve out;
    for (size_t i = 0; i < c.size(); i++) {
        out.push_back({c[i].t, c[i].v});
        if (i + 1 == c.size() || c[i].bend == 0) continue;
        for (int j = 1; j < 48; j++) {
            const float u = j / 48.f;
            out.push_back({c[i].t + (c[i + 1].t - c[i].t) * u, c[i].v + (c[i + 1].v - c[i].v) * (float)bent(u, c[i].bend)});
        }
    }
    return out;
}

// the seconds an envelope is drawn over: the result's length where a knob sets it,
// otherwise the input's
inline double envelopeSpan(const Proc &p, const std::vector<double> &values, double length) {
    for (size_t i = 0; i < p.params.size() && i < values.size(); i++)
        if (!strcmp(p.params[i].name, "length s") || !strcmp(p.params[i].name, "length x len"))
            return p.params[i].scale == Time ? values[i] * length : values[i];
    return length > 0 ? length : 10;
}

struct Result {
    Sound sound;
    std::string error; // empty when it worked
    size_t junk = 0;   // impossible samples that were silenced
};

class Runner {
  public:
    // programs: the folder holding the CDP .exe files
    // `seconds`: how long this may run all told before it is stopped; 0: as long as it takes
    Runner(const std::wstring &programs, std::atomic<bool> *cancel = nullptr, int seconds = 600)
        : programs_(programs), cancel_(cancel), until_(seconds ? GetTickCount64() + (ULONGLONG)seconds * 1000 : 0) {}

    // The waveset programs lose exact silence at the start and the end of a sound. They get what
    // lies between, and the silence is put back around what they make.
    Result run(const Proc &proc, const std::vector<double> &values, const Sound &a, const Sound &b,
               const Curves &curves = Curves()) {
        const size_t n = a.frames();
        size_t lead = 0, trail = 0;
        auto quiet = [&](size_t i) {
            for (auto &ch : a.ch)
                if (i < ch.size() && std::fabs(ch[i]) > 1e-5f) return false;
            return true;
        };
        if (losesSilence(proc)) {
            while (lead < n && quiet(lead)) lead++;
            while (lead < n && trail < n - lead && quiet(n - 1 - trail)) trail++;
        }
        if (lead == n || !(lead + trail)) return runWhole(proc, values, a, b, curves); // nothing to keep, or all silence
        Sound middle = a;
        for (auto &ch : middle.ch) ch.assign(ch.begin() + lead, ch.end() - trail);
        Result r = runWhole(proc, values, middle, b, within(curves, (double)lead / n, (double)(n - trail) / n));
        if (r.error.empty())
            for (auto &ch : r.sound.ch) ch.insert(ch.begin(), lead, 0.f), ch.insert(ch.end(), trail, 0.f);
        return r;
    }

    static bool losesSilence(const Proc &proc) {
        const std::string cmd = proc.cmd ? proc.cmd : std::string(proc.program ? proc.program : "") + " ";
        for (const char *word : {"distort ", "distmore ", "distrep ", "distshift ", "distwarp ", "quirk ", "distmark ", "distcut ",
                                 "distortt ", "scramble ", "splinter "})
            if (cmd.rfind(word, 0) == 0) return true;
        return cmd.find("psow synth") != std::string::npos || cmd.find("tweet tweet") != std::string::npos;
    }

    // the envelopes as they run over the stretch from..to of the sound, so they stay where drawn
    static Curves within(const Curves &curves, double from, double to) {
        Curves out(curves.size());
        for (size_t i = 0; i < curves.size(); i++) {
            const Curve &c = curves[i];
            if (c.empty()) continue;
            out[i].push_back({0.f, along(c, (float)from)});
            for (const Point &p : c) {
                if (p.t <= from) out[i][0].bend = p.bend;
                else if (p.t < to) out[i].push_back({(float)((p.t - from) / (to - from)), p.v, p.bend});
            }
            out[i].push_back({1.f, along(c, (float)to)});
        }
        return out;
    }

  private:
    Result runWhole(const Proc &proc, const std::vector<double> &values, const Sound &a, const Sound &b, const Curves &curves) {
        Result r;
        tracks_.clear();
        if (a.empty() && proc.kind != Make) return fail("Load or record a sound first.");
        const bool two = proc.kind == Cross || proc.kind == Pair;
        if (two && b.empty()) return fail("This one needs a second sound: load B.");
        if (two && a.rate != b.rate) return fail("A and B must have the same sample rate.");
        if (proc.kind == Texture && !b.empty() && a.rate != b.rate) return fail("A and B must have the same sample rate (or clear B).");
        if (!makeFolder()) return fail("Cannot make a scratch folder.");
        makeTracks(proc, values, a, curves);
        if (proc.kind == Texture) {
            Result t = texture(proc, values, a, b);
            removeFolder();
            return t;
        }

        if (proc.cmd) {
            Result t = templated(proc, values, a, b);
            removeFolder();
            return t;
        }

        // the values as CDP takes them; times become seconds of the input
        std::vector<std::string> args;
        const double length = a.seconds();
        for (size_t i = 0; i < proc.params.size(); i++) {
            const Param &p = proc.params[i];
            double v = i < values.size() ? values[i] : p.def;
            v = std::min(p.high, std::max(p.low, v));
            if (p.scale == Time) v *= length;
            if (p.scale == Peak) v *= peak(a);
            if (p.extra) {
                const std::string word = option(p, i, v);
                if (word.empty()) args.push_back(word); // empty at its default: the place is kept
                else place(p, word, args);
            } else args.push_back(p.flag + (moves(i) ? trackName(i) : number(v, p.scale == Int)));
        }
        repair(proc, args, a, values);
        if (!writeTracks()) return fail("Cannot write the envelope files.");

        const int channels = (int)a.ch.size();
        if (proc.kind == Whole && channels == 2) {
            Sound whole;
            if (writeWav(path(L"a.wav"), a) && step(proc, "a.wav", "", "o.wav", args) && readWav(path(L"o.wav"), whole)) {
                r.sound = whole;
            }
            erase(L"o.wav");
        }
        if (r.sound.empty()) {
            Sound out;
            for (int c = 0; c < channels; c++) {
                Sound one;
                auto go = [&](const Sound &in, Sound &o) { return channel(proc, args, in, b, c, o); };
                if (!go(a, one) && !pastSilence(a, c, go, one)) {
                    r.error = error_.empty() ? "CDP gave no sound." : error_;
                    break;
                }
                out.rate = one.rate;
                out.ch.push_back(std::move(one.ch[0]));
            }
            if (r.error.empty()) {
                // random processes can give the two sides different lengths
                size_t n = 0;
                for (auto &ch : out.ch) n = std::max(n, ch.size());
                for (auto &ch : out.ch) ch.resize(n, 0.f);
                r.sound = std::move(out);
            }
        }
        // some programs leave unwritten memory in their output: drop what cannot be sound
        size_t junk = 0;
        for (auto &ch : r.sound.ch)
            for (float &v : ch)
                if (!(std::fabs(v) <= 8)) v = 0, junk++;
        r.junk = junk;
        removeFolder();
        return r;
    }

  public:
    ~Runner() { removeFolder(); }

    bool held = false; // a setting went past what CDP allows for this sound and was held at its limit
    std::string ran;   // the command that failed, for a problem report; empty after one that worked

  private:
    // ---- processes written as a command template (more.h) ----

    Result templated(const Proc &proc, const std::vector<double> &values, const Sound &a, const Sound &b) {
        const double length = a.empty() ? 0 : a.seconds();
        std::vector<std::string> knobs;
        for (size_t i = 0; i < proc.params.size(); i++) {
            const Param &p = proc.params[i];
            double v = i < values.size() ? values[i] : p.def;
            v = std::min(p.high, std::max(p.low, v));
            if (p.scale == Time) v *= length;
            if (p.scale == Peak) v *= peak(a);
            if (p.extra) knobs.push_back(option(p, i, v));
            else if (moves(i)) knobs.push_back(trackName(i));
            else if (p.scale == Choice && *p.flag == '$') knobs.push_back(p.choices[(size_t)v]);
            else knobs.push_back(number(v, p.scale == Int || p.scale == Choice));
        }
        const bool mono = proc.kind == Make || proc.kind == Spread;
        const int channels = mono ? 1 : (int)a.ch.size();
        Result r;
        if ((proc.kind == Whole || proc.kind == Pair) && channels == 2) {
            const bool fits = proc.kind != Pair || b.ch.size() == 2;
            Sound whole;
            if (fits && steps(proc, knobs, a, b, -1, whole)) r.sound = std::move(whole);
        }
        if (r.sound.empty()) {
            Sound out;
            for (int c = 0; c < channels; c++) {
                Sound one;
                auto go = [&](const Sound &in, Sound &o) { return steps(proc, knobs, in, b, c, o); };
                if (!go(a, one) && !pastSilence(a, c, go, one)) return fail(error_.empty() ? "CDP gave no sound." : error_.c_str());
                out.rate = one.rate;
                if (mono || channels == 1) out.ch = std::move(one.ch);
                else out.ch.push_back(std::move(one.ch[0]));
            }
            size_t n = 0;
            for (auto &ch : out.ch) n = std::max(n, ch.size());
            for (auto &ch : out.ch) ch.resize(n, 0.f);
            r.sound = std::move(out);
        }
        for (auto &ch : r.sound.ch)
            for (float &v : ch)
                if (!(std::fabs(v) <= 32)) v = 0, r.junk++;
        if (r.sound.ch.size() > 2) r.sound = fold(r.sound);
        const double top = peak(r.sound);
        if (top > 1)
            for (auto &ch : r.sound.ch)
                for (float &x : ch) x = (float)(x * 0.98 / top);
        return r;
    }

    // speakers on a line from left to right, in channel order
    static Sound fold(const Sound &in) {
        Sound out;
        out.rate = in.rate;
        out.ch.assign(2, std::vector<float>(in.frames(), 0.f));
        const size_t n = in.ch.size();
        for (size_t c = 0; c < n; c++) {
            const double at = (double)c / (n - 1) * 1.5707963267948966;
            const float l = (float)std::cos(at), rr = (float)std::sin(at);
            for (size_t i = 0; i < out.ch[0].size(); i++) out.ch[0][i] += l * in.ch[c][i], out.ch[1][i] += rr * in.ch[c][i];
        }
        return out;
    }

    // what an optional setting adds to a command: nothing while it is left alone
    std::string option(const Param &p, size_t i, double v) const {
        if (!moves(i) && atDefault(p, v)) return "";
        const char *flag = *p.flag == '!' || *p.flag == '^' ? p.flag + 1 : p.flag;
        if (p.scale == Choice) return flag; // a switch takes no number
        return flag + (moves(i) ? trackName(i) : number(v, p.scale == Int));
    }

    // Most settings go at the end. "!" takes the place of the command's "-fN"; "^" has to stand
    // right after that, or after the output file where there is none
    static void place(const Param &p, const std::string &word, std::vector<std::string> &args) {
        if (*p.flag != '!' && *p.flag != '^') return args.push_back(word);
        auto bands = std::find_if(args.begin(), args.end(), [](const std::string &a) {
            return a.size() > 2 && a[0] == '-' && (a[1] == 'f' || a[1] == 'p') && isdigit((unsigned char)a[2]);
        });
        if (bands != args.end()) {
            if (*p.flag == '!') *bands = word;
            else args.insert(bands + 1, word);
            return;
        }
        for (size_t i = args.size(); i-- > 0;)
            if (args[i].size() > 1 && args[i][0] == 'o' && args[i].find('.') != std::string::npos) {
                args.insert(args.begin() + i + 1, word);
                return;
            }
        args.push_back(word);
    }

    // the optional settings that belong to this step of a template
    static void addOptions(const Proc &proc, const std::vector<std::string> &knobs, std::vector<std::string> &args) {
        if (args.size() < 2) return;
        const std::string two = args[0] + " " + args[1], three = args.size() > 2 ? two + " " + args[2] : two;
        for (size_t i = 0; i < proc.params.size() && i < knobs.size(); i++) {
            const Param &p = proc.params[i];
            if (!p.extra || !p.to || knobs[i].empty() || (two != p.to && three != p.to)) continue;
            place(p, knobs[i], args);
        }
        // CDP takes some settings only in company: the other half gets a plain value
        auto has = [&](const char *flag) {
            return std::any_of(args.begin(), args.end(), [&](const std::string &a) { return a.compare(0, 2, flag) == 0; });
        };
        if (two == "cascade cascade" && (has("-N") || has("-C") || has("-a"))) {
            if (!has("-N")) args.push_back("-N4");
            if (!has("-C")) args.push_back("-C1");
            std::stable_partition(args.begin(), args.end(), [](const std::string &w) { return w != "-a"; }); // -a comes after them
        }
        if (two == "synspline synspline" && has("-d") && !has("-v")) args.push_back("-v100");
    }

    // one channel (or, with c < 0, the whole file) through every step of the template
    bool steps(const Proc &proc, const std::vector<std::string> &knobs, const Sound &a, const Sound &b, int c, Sound &result) {
        clearFolder();
        if (!writeTracks()) return false;
        const bool spectral = proc.kind == Spectral || proc.kind == Cross;
        const bool two = proc.kind == Cross || proc.kind == Pair;
        auto put = [&](const wchar_t *name, const Sound &s) {
            if (c >= 0) return writeWav(path(name), s, std::min(c, (int)s.ch.size() - 1));
            return writeWav(path(name), s);
        };
        if (!a.empty() && !put(L"a.wav", a)) return false;
        if (two && !put(L"b.wav", b)) return false;
        if (proc.data && !writeData(proc.data, knobs, a)) return false;
        const bool anaOut = spectral && std::string(proc.cmd).find("{o}") != std::string::npos;
        if (spectral) {
            if (!call("pvoc", {"anal", "1", "a.wav", "a.ana"})) return false;
            if (two && !call("pvoc", {"anal", "1", "b.wav", "b.ana"})) return false;
        }
        std::vector<std::string> words;
        std::stringstream in(proc.cmd);
        for (std::string w; in >> w;) words.push_back(w);
        words.push_back(";;");
        std::vector<std::string> args;
        for (const std::string &w : words) {
            if (w == ";;") {
                addOptions(proc, knobs, args);
                // a program that writes numbered files may end badly after writing them
                if (args.size() > 1 && !call(args[0], std::vector<std::string>(args.begin() + 1, args.end())) &&
                    !(std::string(proc.cmd).find("{o}") == std::string::npos && GetFileAttributesW(path(L"o0.wav").c_str()) != INVALID_FILE_ATTRIBUTES))
                    return false;
                args.clear();
                continue;
            }
            std::string s = w;
            auto swap = [&](const std::string &what, const std::string &with) {
                for (size_t at; (at = s.find(what)) != std::string::npos;) s.replace(at, what.size(), with);
            };
            swap("{i}", spectral ? "a.ana" : "a.wav");
            swap("{j}", spectral ? "b.ana" : "b.wav");
            swap("{o}", anaOut ? "o.ana" : "o.wav");
            swap("{data}", "data.txt");
            if (!a.empty()) swap("{len}", std::to_string(a.seconds()));
            for (size_t k = knobs.size(); k > 0; k--) swap("{" + std::to_string(k) + "}", knobs[k - 1]);
            args.push_back(s);
        }
        if (anaOut && !call("pvoc", {"synth", "o.ana", "o.wav"})) return false;
        if (!readWav(path(L"o.wav"), result, 16) || result.empty()) {
            // some programs write several numbered files: they are laid end to end
            result = Sound();
            for (int n = 0; n < 1000; n++) {
                Sound part;
                if (!readWav(path(L"o" + std::to_wstring(n) + L".wav"), part, 16) &&
                    !readWav(path(L"o" + std::wstring(n < 10 ? L"00" : n < 100 ? L"0" : L"") + std::to_wstring(n) + L".wav"), part, 16) && !readWav(path(L"o_" + std::to_wstring(n) + L".wav"), part, 16)) {
                    if (n > 1) break;
                    continue;
                }
                if (result.empty()) result = std::move(part);
                else if (part.ch.size() == result.ch.size())
                    for (size_t k = 0; k < part.ch.size(); k++) result.ch[k].insert(result.ch[k].end(), part.ch[k].begin(), part.ch[k].end());
                if (result.frames() > (size_t)result.rate * 600) break;
            }
        }
        return !result.empty();
    }

    // The waveset programs stop when a sound begins with a long stretch of exact silence.
    // Then CDP gets what follows it, and the silence is put back in front.
    template <class Go> bool pastSilence(const Sound &a, int c, Go go, Sound &out) {
        if (error_.find("ALL ZEROES") == std::string::npos) return false;
        const std::vector<float> &in = a.ch[std::min(c, (int)a.ch.size() - 1)];
        size_t lead = 0;
        while (lead < in.size() && in[lead] == 0) lead++;
        if (lead == in.size()) { // an empty channel stays empty, if another has something in it
            for (auto &other : a.ch)
                for (float v : other)
                    if (v != 0) {
                        out = Sound();
                        out.rate = a.rate;
                        out.ch.assign(1, in);
                        return true;
                    }
            error_ = "The sound going into this is silent.";
            return false;
        }
        if (!lead) return false;
        Sound rest = a;
        for (auto &ch : rest.ch) ch.erase(ch.begin(), ch.begin() + std::min(lead, ch.size()));
        const std::vector<std::string> drawn = tracks_;
        for (std::string &t : tracks_) t = later(t, (double)lead / a.rate);
        eraseOutputs();
        const bool ok = writeTracks() && go(rest, out);
        tracks_ = drawn;
        if (ok) out.ch[0].insert(out.ch[0].begin(), lead, 0.f);
        return ok;
    }

    // an envelope file read from a later start: the line stays where it was drawn over the sound
    static std::string later(const std::string &track, double by) {
        std::stringstream in(track);
        std::string out, value, before;
        for (double t; in >> t >> value;) {
            if (t <= by) {
                before = value;
                continue;
            }
            if (out.empty() && !before.empty() && t - by >= 0.0002) out = "0.0000 " + before + "\n";
            char at[32];
            snprintf(at, 32, "%.4f ", t - by);
            out += at + value + "\n";
        }
        if (out.empty() && !before.empty()) out = "0.0000 " + before + "\n";
        return out;
    }

    // ---- envelopes: CDP takes a file of "time value" lines where it takes a number ----

    void makeTracks(const Proc &proc, const std::vector<double> &values, const Sound &a, const Curves &curves) {
        const double length = a.empty() ? 0 : a.seconds(), span = envelopeSpan(proc, values, length);
        const double loudest = a.empty() ? 1 : peak(a);
        tracks_.assign(proc.params.size(), "");
        for (size_t i = 0; i < proc.params.size() && i < curves.size(); i++) {
            const Param &p = proc.params[i];
            const Curve &c = curves[i];
            if (c.empty() || p.scale == Choice) continue;
            // the drawn line is sampled, since a straight line on the knob is a curve on some scales
            std::vector<float> times;
            for (int k = 0; k <= 200; k++) times.push_back(k / 200.f);
            for (const Point &point : straight(c)) times.push_back(point.t);
            std::sort(times.begin(), times.end());
            double last = -1;
            for (float t : times) {
                const double seconds = t * span;
                if (seconds - last < 0.0002) continue;
                last = seconds;
                double v = toPlain(p, along(c, t));
                if (p.scale == Time) v *= length;
                if (p.scale == Peak) v *= loudest;
                char line[64];
                snprintf(line, 64, "%.4f %s\n", seconds, number(v, p.scale == Int).c_str());
                tracks_[i] += line;
            }
        }
    }

    bool moves(size_t i) const { return i < tracks_.size() && !tracks_[i].empty(); }
    static std::string trackName(size_t i) { return "e" + std::to_string(i) + ".brk"; }

    bool writeTracks() {
        for (size_t i = 0; i < tracks_.size(); i++) {
            if (tracks_[i].empty()) continue;
            FILE *f = _wfopen(path(wide(trackName(i))).c_str(), L"wbN");
            if (!f) return false;
            fputs(tracks_[i].c_str(), f);
            fclose(f);
        }
        return true;
    }

    bool writeData(const char *what, const std::vector<std::string> &knobs, const Sound &a) {
        FILE *f = _wfopen(path(L"data.txt").c_str(), L"wbN");
        if (!f) return false;
        const double length = a.empty() ? 0 : a.seconds();
        for (const char *p = what; *p; p++) {
            if (*p == '/') {
                fputc('\n', f);
            } else if (*p == '{') {
                const char *end = strchr(p, '}');
                if (!end) break;
                const std::string key(p + 1, end);
                if (key == "beats" && knobs.size() > 1) { // knob 1 beats a minute, knob 2 how many
                    for (int b = 0; b < atoi(knobs[1].c_str()); b++) fprintf(f, "%.5f\n", b * 60.0 / atof(knobs[0].c_str()));
                } else if (key.compare(0, 3, "len") == 0) fprintf(f, "%.4f", key.size() > 4 ? length * atof(key.c_str() + 4) : length);
                else {
                    const int k = atoi(key.c_str());
                    if (k >= 1 && k <= (int)knobs.size()) fputs(knobs[k - 1].c_str(), f);
                }
                p = end;
            } else {
                fputc(*p, f);
            }
        }
        fputc('\n', f);
        fclose(f);
        return true;
    }

    void clearFolder() {
        WIN32_FIND_DATAW found;
        HANDLE h = FindFirstFileW(path(L"*").c_str(), &found);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) erase(found.cFileName);
        } while (FindNextFileW(h, &found));
        FindClose(h);
    }

    // A TEXTURE run: a note list and one stereo result. CDP takes only mono sources, so a
    // stereo sound goes through once per side with the same seed, which repeats the events
    Result texture(const Proc &proc, const std::vector<double> &values, const Sound &a, const Sound &b) {
        const std::string sub = proc.sub;
        auto at = [&](size_t i) {
            const Param &p = proc.params[i];
            double v = i < values.size() ? values[i] : p.def;
            v = std::min(p.high, std::max(p.low, v));
            return p.scale == Int || p.scale == Choice ? std::floor(v + 0.5) : v;
        };
        std::vector<double> v;
        for (size_t i = 0; i < proc.params.size(); i++) v.push_back(at(i));
        // a low above its high is put the right way round
        for (size_t i = 0; i + 1 < v.size(); i++) {
            const std::string name = proc.params[i].name;
            if (name.size() > 4 && name.compare(name.size() - 4, 4, " low") == 0 && v[i] > v[i + 1]) std::swap(v[i], v[i + 1]);
        }
        auto find = [&](const char *name) {
            for (size_t i = 0; i < proc.params.size(); i++)
                if (!strcmp(proc.params[i].name, name)) return (int)v[i];
            return -1;
        };
        const int harmony = find("harmony"), root = 60 + find("root"), sources = b.empty() ? 1 : 2;
        if (!writeNotes(root, harmony, find("line"), find("rhythm"), std::max(find("motif"), find("ornament"))))
            return fail("Cannot write the note list.");

        std::string program = sub;
        const int placement = find("placement");
        if (placement > 0) program = (placement == 1 ? "pre" : "post") + std::string(sub == "ornate" ? "ornate" : "decor");
        std::vector<std::string> args = {program, harmony > 0 ? "1" : "5", "a.wav"};
        if (sources == 2) args.push_back("b.wav");
        args.push_back("o.wav");
        args.push_back("notes.txt");
        std::vector<std::string> flags;
        if (!writeTracks()) return fail("Cannot write the envelope files.");
        const std::string first = "1", last = std::to_string(sources);
        for (size_t i = 0; i < proc.params.size(); i++) {
            const Param &p = proc.params[i];
            const std::string name = p.name;
            if (name == "harmony" || name == "root" || name == "line" || name == "rhythm" || name == "motif" ||
                name == "ornament" || name == "placement")
                continue; // these went into the note list or the program's name
            if (name == "whole sound") {
                if (v[i] > 0) flags.push_back("-w");
                continue;
            }
            if (*p.flag) {
                flags.push_back(p.flag + (moves(i) ? trackName(i) : number(v[i], false)));
                continue;
            }
            if (name == "space") args.push_back("0"); // no time grid for the groups
            args.push_back(moves(i) ? trackName(i) : number(v[i], p.scale == Int || p.scale == Choice));
            if (name == "scatter") args.insert(args.end(), {"0", first, last});
            if (name == "every s") args.insert(args.end(), {first, last});
        }
        if (sub == "simple") args.push_back("0"); // no events left out
        args.insert(args.end(), flags.begin(), flags.end());
        static std::atomic<unsigned> turn{0};
        args.push_back("");
        const bool stereo = a.ch.size() > 1 || b.ch.size() > 1;
        Result r;
        // TEXTURE trips over itself on the odd seed, so a failure is tried again with another
        for (int attempt = 0;; attempt++) {
            args.back() = "-r" + std::to_string(1 + (unsigned)((GetTickCount64() * 2654435761u + turn++ * 7919u) % 30000));
            r.sound = Sound();
            bool ok = true;
            for (int side = 0; ok && side < (stereo ? 2 : 1); side++) {
                auto write = [&](const wchar_t *name, const Sound &from) {
                    return writeWav(path(name), from, std::min(side, (int)from.ch.size() - 1));
                };
                if (!write(L"a.wav", a) || (sources == 2 && !write(L"b.wav", b))) return fail("Cannot write the scratch files.");
                erase(L"o.wav"); // CDP will not write over a file
                Sound out;
                ok = call(proc.program, args) && readWav(path(L"o.wav"), out) && !out.empty();
                if (!ok) break;
                if (!stereo) r.sound = std::move(out);
                else { // each side of the result comes from the run fed with that side
                    r.sound.rate = out.rate;
                    r.sound.ch.push_back(std::move(out.ch[std::min(side, (int)out.ch.size() - 1)]));
                }
            }
            if (ok) break;
            if (attempt == 3 || (cancel_ && cancel_->load()))
                return fail(error_.empty() ? "CDP gave no sound." : error_.c_str());
        }
        // many notes on top of each other can go far over full scale
        const double top = peak(r.sound);
        if (top > 1)
            for (auto &ch : r.sound.ch)
                for (float &x : ch) x = (float)(x * 0.98 / top);
        return r;
    }

    // TEXTURE's "notedata": the sources' pitch, then the line or rhythm, the harmony and
    // the motif, whichever this function uses. Each note: time, source, pitch, level, length
    bool writeNotes(int root, int harmony, int line, int rhythm, int motif) {
        static const std::vector<std::vector<int>> scales = {{}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
            {0, 2, 4, 7, 9}, {0, 2, 4, 6, 8, 10}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 4, 7}, {0, 3, 7}, {0, 7}};
        static const std::vector<std::vector<int>> shapes = {{0, 2, 4, 7}, {7, 4, 2, 0}, {0, 4, 7, 4}, {0, 5, 2, 7},
            {0, 4, 7, 12}, {0, 12, -5, 7}};
        static const std::vector<std::vector<double>> rhythms = {{0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5},
            {0, 0.67, 1, 1.67, 2, 2.67, 3, 3.67}, {0, 0.25, 0.5, 1, 1.25, 1.5, 2, 2.25, 2.5, 3}, {0, 0.75, 1.5, 2, 2.75, 3.5},
            {0, 0.9, 1.65, 2.25, 2.7, 3.05, 3.3, 3.5}, {0, 0.2, 0.45, 0.8, 1.25, 1.85, 2.6, 3.5}};
        FILE *f = _wfopen(path(L"notes.txt").c_str(), L"wbN");
        if (!f) return false;
        fprintf(f, "60 60\n"); // both sources count as middle C (one source: the spare is ignored)
        auto note = [&](double time, int pitch, double length) { fprintf(f, "%.3f 1 %d 64 %.3f\n", time, pitch, length); };
        if (line >= 0) {
            fprintf(f, "#%d\n", (int)shapes[line].size());
            for (size_t i = 0; i < shapes[line].size(); i++) note((double)i, root + shapes[line][i], 1);
        }
        if (rhythm >= 0) {
            fprintf(f, "#%d\n", (int)rhythms[rhythm].size());
            for (double t : rhythms[rhythm]) note(t, root, 0.5);
        }
        if (harmony > 0) {
            fprintf(f, "#%d\n", (int)scales[harmony].size());
            for (int s : scales[harmony]) note(0, root + s, 0);
        }
        if (motif >= 0) {
            fprintf(f, "#%d\n", (int)shapes[motif].size());
            for (size_t i = 0; i < shapes[motif].size(); i++) note(i * 0.15, root + shapes[motif][i], 0.2);
        }
        fclose(f);
        return true;
    }

    static double peak(const Sound &s) {
        double m = 0;
        for (auto &ch : s.ch)
            for (float v : ch) m = std::max(m, (double)std::fabs(v));
        return m;
    }

    static Result fail(const char *why) {
        Result r;
        r.error = why;
        return r;
    }

    static std::string number(double v, bool whole) {
        char s[32];
        if (whole) snprintf(s, 32, "%d", (int)std::floor(v + 0.5));
        else snprintf(s, 32, "%.5f", v);
        return s;
    }

    // settings that would contradict each other, or the sound's length, are put in order
    // (a knob with an envelope is left as drawn; where another depends on it, its resting value counts)
    static void repair(const Proc &p, std::vector<std::string> &a, const Sound &in, const std::vector<double> &values) {
        const std::string program = p.program, sub = p.sub, mode = p.mode;
        const double length = in.seconds();
        auto moving = [&](int i) { return a[i].find(".brk") != std::string::npos; };
        auto get = [&](int i) {
            if (!moving(i)) return atof(a[i].c_str() + strlen(p.params[i].flag));
            const double v = i < (int)values.size() ? values[i] : p.params[i].def;
            return p.params[i].scale == Time ? v * length : v;
        };
        auto put = [&](int i, double v) {
            if (!moving(i)) a[i] = p.params[i].flag + number(v, p.params[i].scale == Int);
        };
        auto atLeast = [&](int i, double v) { if (get(i) < v) put(i, v); };
        auto atMost = [&](int i, double v) { if (get(i) > v) put(i, v); };
        if (sub == "omit") atMost(0, get(1) - 1);
        if (sub == "scramble") {
            atMost(1, length * 0.9);
            atMost(0, get(1) * 0.8);
            atLeast(2, get(1) + 0.1);
        }
        if (sub == "drunk" && program == "extend") atMost(2, length * 0.5);
        if (sub == "zigzag") {
            atMost(0, length - std::min(0.3, length * 0.5) - 0.05);
            atMost(1, length - 0.01);
            atLeast(1, get(0) + std::min(0.3, length * 0.5));
            atLeast(2, length + 1);
            atMost(5, get(1) - get(0));
            atMost(3, get(5) * 0.5);
        }
        if (sub == "freeze") {
            atMost(5, length - 0.1);
            atLeast(6, get(5) + 0.08);
            atMost(1, (get(6) - get(5)) * 0.9);
        }
        // these write a longer sound than they read
        if ((sub == "iterate" || sub == "freeze") && mode == "1") atLeast(0, length * 1.1 + 0.1);
        if (sub == "echo") atLeast(2, get(0) + length + 0.1);
        if (program == "shrink") {
            atLeast(2, get(0));
            atLeast(3, get(1) + length + 0.1);
        }
        if (program == "morph") {
            atLeast(1, get(0) + 0.01);
            atLeast(3, get(2) + 0.01);
        }
        if (sub == "avrg" && ((int)get(0) % 2) == 0) put(0, get(0) + 1);
    }

    bool channel(const Proc &proc, const std::vector<std::string> &args, const Sound &a, const Sound &b, int c, Sound &out) {
        const std::string n = std::to_string(c);
        const std::string in = "a" + n + ".wav", in2 = "b" + n + ".wav", done = "o" + n + ".wav";
        if (!writeWav(path(wide(in)), a, c)) return false;
        if (proc.kind == Cross && !writeWav(path(wide(in2)), b, std::min(c, (int)b.ch.size() - 1))) return false;
        if (proc.kind == Wave || proc.kind == Whole) {
            if (!step(proc, in, "", done, args)) return false;
        } else {
            const std::string anaA = "a" + n + ".ana", anaB = "b" + n + ".ana", anaO = "o" + n + ".ana";
            if (!call("pvoc", {"anal", "1", in, anaA})) return false;
            if (proc.kind == Cross && !call("pvoc", {"anal", "1", in2, anaB})) return false;
            if (!step(proc, anaA, proc.kind == Cross ? anaB : "", anaO, args)) return false;
            if (!call("pvoc", {"synth", anaO, done})) return false;
        }
        return readWav(path(wide(done)), out);
    }

    bool step(const Proc &proc, const std::string &in, const std::string &in2, const std::string &out,
              const std::vector<std::string> &params) {
        std::vector<std::string> a = {proc.sub};
        if (*proc.mode) a.push_back(proc.mode);
        a.push_back(in);
        if (!in2.empty()) a.push_back(in2);
        a.push_back(out);
        a.insert(a.end(), params.begin(), params.end());
        return call(proc.program, a);
    }

    static std::wstring wide(const std::string &s) { return std::wstring(s.begin(), s.end()); }
    std::wstring path(const std::wstring &name) const { return folder_ + L"\\" + name; }
    void erase(const std::wstring &name) { DeleteFileW(path(name).c_str()); }
    void eraseOutputs() { // o.wav, o0.wav and the like, in the scratch folder
        WIN32_FIND_DATAW found;
        HANDLE h = FindFirstFileW(path(L"o*").c_str(), &found);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) erase(found.cFileName);
        } while (FindNextFileW(h, &found));
        FindClose(h);
    }

    bool makeFolder() {
        static std::atomic<unsigned> serial{0};
        wchar_t temp[MAX_PATH];
        if (!GetTempPathW(MAX_PATH, temp)) return false;
        folder_ = std::wstring(temp) + L"cdpvst-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                  std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(serial++);
        return CreateDirectoryW(folder_.c_str(), NULL) != 0;
    }

    // only ever the folder made above, which holds plain files
    void removeFolder() {
        if (folder_.empty()) return;
        WIN32_FIND_DATAW found;
        HANDLE h = FindFirstFileW(path(L"*").c_str(), &found);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) erase(found.cFileName);
            } while (FindNextFileW(h, &found));
            FindClose(h);
        }
        RemoveDirectoryW(folder_.c_str());
        folder_.clear();
    }

    // one program, its output kept for the error line; stopped after two minutes or on cancel
    bool call(const std::string &program, std::vector<std::string> args) {
        args.erase(std::remove(args.begin(), args.end(), std::string()), args.end()); // settings left alone
        if (until_ && GetTickCount64() > until_) { // the box's time is up before this one starts
            error_ = program + " took longer than the max time and was stopped.";
            return false;
        }
        int limited = 0;
        // some of the newer programs crash now and then on input they take the next time
        for (int attempt = 0;; attempt++) {
            crashed_ = false;
            if (once(program, args)) {
                ran.clear();
                return true;
            }
            ran = program;
            for (const std::string &s : args) ran += " " + s;
            if (!crashed_ && limited < 4 && hold(args)) limited++, attempt--;
            else if (!crashed_ || attempt == 3) return false;
            eraseOutputs(); // it will not write over what the crash left behind
        }
    }

    // many limits depend on how long the sound is: CDP names them, so the value is brought inside
    bool hold(std::vector<std::string> &args) {
        const size_t at = error_.find("Value (");
        double value, low, high;
        if (at == std::string::npos ||
            sscanf(error_.c_str() + at, "Value (%lf) out of range (%lf to %lf)", &value, &low, &high) != 3 || low > high)
            return false;
        const double room = std::min(0.001, (high - low) / 4), want = value < low ? low + room : high - room;
        bool changed = false;
        for (std::string &a : args) {
            size_t from = 0;
            if (a.size() > 2 && a[0] == '-' && isalpha((unsigned char)a[1])) from = 2; // past its flag
            char *end = nullptr;
            const double v = strtod(a.c_str() + from, &end);
            if (end == a.c_str() + from || *end || std::fabs(v - value) > 1e-5) continue;
            const bool whole = a.find('.', from) == std::string::npos;
            a = a.substr(0, from) + number(whole ? (value < low ? std::ceil(low) : std::floor(high)) : want, whole);
            changed = held = true;
        }
        return changed;
    }

    bool once(const std::string &program, const std::vector<std::string> &args) {
        const std::wstring exe = programs_ + L"\\" + wide(program) + L".exe";
        std::wstring line = L"\"" + exe + L"\"";
        for (const std::string &s : args) line += L" " + wide(s); // names and numbers only: no spaces

        SECURITY_ATTRIBUTES inherit = {sizeof(inherit), NULL, TRUE};
        const std::wstring log = path(L"log.txt");
        HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, 0, NULL);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &inherit, OPEN_EXISTING, 0, NULL);
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = nul;
        si.hStdOutput = out;
        si.hStdError = out;
        PROCESS_INFORMATION pi = {};
        std::vector<wchar_t> buffer(line.begin(), line.end());
        buffer.push_back(0);
        BOOL started = startWithOnly({nul, out}, exe.c_str(), buffer.data(), CREATE_NO_WINDOW, folder_.c_str(), si, &pi);
        CloseHandle(out);
        CloseHandle(nul);
        if (!started) {
            error_ = "Cannot start " + program + ".exe";
            return false;
        }
        DWORD code = 1;
        for (;;) {
            if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
                GetExitCodeProcess(pi.hProcess, &code);
                break;
            }
            const bool stop = cancel_ && cancel_->load();
            if (stop || (until_ && GetTickCount64() > until_)) {
                TerminateProcess(pi.hProcess, 1);
                WaitForSingleObject(pi.hProcess, 2000);
                error_ = stop ? "Stopped." : program + " took longer than the max time and was stopped.";
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                return false;
            }
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (code != 0 && getenv("CDPVST_SHOW")) printf("exit %lu\n", code), show(line, log);
        crashed_ = code >= 0xC0000000u && code < 0xFFFFFF00u; // not CDP's own -1, -3 and so on
        if (code != 0) error_ = lastLines(log);
        return code == 0;
    }

    // for finding out why a command fails (procs-test)
    static void show(const std::wstring &line, const std::wstring &log) {
        printf("%ls\n", line.c_str());
        if (FILE *f = _wfopen(log.c_str(), L"rbN")) {
            std::string text(1500, 0);
            text.resize(fread(&text[0], 1, text.size(), f));
            fclose(f);
            printf("%s\n", text.c_str());
        }
    }

    static std::string lastLines(const std::wstring &log) {
        FILE *f = _wfopen(log.c_str(), L"rbN");
        if (!f) return "CDP failed.";
        std::string text(4000, 0);
        text.resize(fread(&text[0], 1, text.size(), f));
        fclose(f);
        // CDP names the kind of error on one line and says what is wrong on the lines after
        std::string line, last, errors;
        for (char c : text + "\n") {
            if (c != '\n' && c != '\r') {
                line += c;
                continue;
            }
            const size_t at = line.find_first_not_of(" \t");
            if (at != std::string::npos) {
                last = line;
                const bool error = line.compare(at, 6, "ERROR:") == 0;
                if (error || !errors.empty()) {
                    const size_t from = error ? line.find_first_not_of(" \t", at + 6) : at;
                    const std::string what = from == std::string::npos ? "" : line.substr(from);
                    if (what != "INCORRECT USE" && what != "INVALID DATA") errors += (errors.empty() ? "" : " ") + what;
                    else if (errors.empty()) errors = "";
                }
            }
            line.clear();
        }
        if (!errors.empty()) return errors;
        return last.empty() ? "CDP failed." : last;
    }

    std::vector<std::string> tracks_; // each knob's envelope file, empty if it stands still
    std::wstring programs_, folder_;
    std::atomic<bool> *cancel_;
    ULONGLONG until_ = 0;
    std::string error_;
    bool crashed_ = false;
};

} // namespace cdp
