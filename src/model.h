// What the plugin holds: two sources, the last render, the player, the recorder and the
// render thread. No VST and no window in here.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include "cdp.h"
#include "vst.h"

namespace cdp {

enum Slot { kA, kB, kOut, kSlots };
const int kHear = kSlots, kCap = kSlots + 1, kPlayers = kSlots + 2; // to play a box of the patch, and a piece of the capture; never saved
const double kRecordSeconds = 60;
const int kVoices = 16;
const int kLinks = 8; // the places in the effect chain
const int kBranch = 4; // in parallel, the places from here on are the lower branch

// one place in the chain: a process with its own settings
struct Link {
    int proc = -1; // -1: empty
    bool bypass = false;
    bool fromBelow = false;    // parallel, upper branch: its B is what the lower one makes
    std::vector<float> knobs; // 0..1
    Curves curves;            // the envelopes drawn for them, empty where there is none
    unsigned id = 0;          // follows the link when it is moved, new when its process changes
    VstRef vst;                  // for a VST3 effect: which, and how it is set
};

// the place of the VST3 effect among the processes
inline int vstProc() {
    static const int at = [] {
        for (size_t i = 0; i < procs().size(); i++)
            if (procs()[i].kind == Hosted) return (int)i;
        return -1;
    }();
    return at;
}
inline std::string titleOf(const Link &l) {
    if (l.proc < 0) return "empty";
    return procs()[l.proc].kind == Hosted && !l.vst.name.empty() ? l.vst.name : std::string(procs()[l.proc].name);
}

// a box's knobs: its process's, and for a VST3 effect the settings picked out of the plugin
// after them. The name points into the link, so the result is good while the link stands
inline Param knobParam(const Link &l, int k) {
    const Proc &p = procs()[l.proc];
    if (k < (int)p.params.size()) return p.params[k];
    const VstKnob &v = l.vst.knobs[k - p.params.size()];
    return Param{v.name.c_str(), "", 0, 1, v.def, Time}; // Time: shown as a percentage
}
inline bool knobMoves(const Link &l, int k) {
    if (l.proc < 0 || k < 0 || k >= (int)l.knobs.size() || k >= 64) return false;
    const Proc &p = procs()[l.proc];
    if (p.kind == Hosted) return k >= (int)p.params.size();
    return k < (int)p.params.size() && (p.varies >> k & 1) && p.params[k].scale != Choice;
}
inline bool addVstKnob(Link &l, uint32_t id, const std::string &name, float value) {
    if (l.proc != vstProc() || l.vst.knobs.size() >= kMostVstKnobs) return false;
    for (const VstKnob &k : l.vst.knobs)
        if (k.id == id) return false;
    l.vst.knobs.push_back({id, name, value});
    l.knobs.push_back(value);
    l.curves.resize(l.knobs.size());
    return true;
}

struct Settings {
    float level = 0.8f, attack = 0.005f, release = 0.15f; // attack and release in seconds
    bool loop = false;
};

} // namespace cdp
#include "patch.h"
namespace cdp {

class Model {
#include "patch_model.inl"

  public:
    // the chain, run from first to last; `current` is the one the window is editing.
    // these and the settings below belong to the window thread
    Link links[kLinks];
    int current = 0;
    bool parallel = false; // two branches of four, both fed A, then mixed
    float mix = 0.5f;      // 0 the upper branch only, 0.5 both in full, 1 the lower only
    // what each process was last set to, for when it is chosen again
    std::vector<std::vector<float>> knobs;
    std::vector<Curves> curves;
    std::atomic<float> level{0.8f}, attack{0.005f}, release{0.15f};
    std::atomic<bool> loop{false};
    bool restored = false; // a project's state has been put back: its patch is the one to show
    // the patch a new one starts from; empty: Default among the saved patches. The tests set it
    inline static std::wstring startPatch;
    std::atomic<unsigned> changed{0}; // bumped when there is something new to draw
    std::wstring programs;
    std::wstring folder; // chosen for saved and dragged files; empty: decided as they are written
    std::wstring host;   // cdp-vsthost.exe

    Model() {
        for (const Proc &p : procs()) {
            std::vector<float> v;
            for (const Param &q : p.params) v.push_back((float)toNorm(q, q.def));
            knobs.push_back(v);
            curves.push_back(Curves(p.params.size()));
        }
        for (Link &l : links) l.id = ++ids_;
        choose(0);
    }
    ~Model() {
        stopRender();
        closeEditors();
    }

    // ---- the plugins' own windows, each a helper process that writes the settings as they change ----

    struct Editing {
        unsigned link;
        HANDLE process;
        std::wstring state, values, log;
    };
    unsigned learning = 0; // the link taking up whatever is turned in its plugin's window

    // takes a picked setting off a box again, with its cables
    void removeVstKnob(unsigned id, int k) {
        Link *l = linkById(id);
        const int own = l && l->proc == vstProc() ? (int)procs()[l->proc].params.size() : 0;
        if (!own || k < own || k >= (int)l->knobs.size()) return;
        l->vst.knobs.erase(l->vst.knobs.begin() + (k - own));
        l->knobs.erase(l->knobs.begin() + k);
        if (k < (int)l->curves.size()) l->curves.erase(l->curves.begin() + k);
        patch.unmodulate(id, k);
        for (Mod &m : patch.mods)
            if (m.to == id && m.knob > k) m.knob--;
        changed++;
    }
    std::vector<Editing> editing; // window thread

    std::string openPlugin(Link &l, bool hidden = false) {
        for (const Editing &e : editing)
            if (e.link == l.id) return "Its window is already open.";
        const std::wstring path = vst::find(l.vst.file);
        if (l.vst.file.empty()) return "Choose a plugin first.";
        if (path.empty() || !vst::goodCid(l.vst.cid)) return l.vst.name + " is not installed here.";
        const std::wstring state = vst::scratchName(L".state"), log = vst::scratchName(L".log"), values = vst::scratchName(L".values");
        if (!l.vst.state.empty()) vst::writeFile(state, l.vst.state);
        std::vector<vst::Track> now; // the box's knobs show in the window
        for (size_t i = 0; i < l.vst.knobs.size() && i + 2 < l.knobs.size(); i++)
            now.push_back({l.vst.knobs[i].id, 1.0, {{0.f, l.knobs[i + 2]}}});
        vst::writeFile(values, vst::writeTracks(now));
        std::vector<std::wstring> args = {L"edit", path, vst::fromUtf8(l.vst.cid), state,
                                          vst::fromUtf8(l.vst.name) + L"  (press Render in Spaghetti CDP to hear changes)", values};
        if (hidden) args.push_back(L"hidden");
        HANDLE p = vst::start(host, args, log);
        if (!p) return "Cannot start the plugin helper (cdp-vsthost.exe).";
        editing.push_back({l.id, p, state, values, log});
        return "";
    }
    // takes over what the open windows have written; true when a setting changed
    bool pollEditors() {
        bool any = false;
        for (size_t i = editing.size(); i-- > 0;) {
            const Editing e = editing[i];
            const bool gone = WaitForSingleObject(e.process, 0) == WAIT_OBJECT_0;
            std::string now;
            Link *l = linkById(e.link);
            if (l && vst::readFile(e.state, now, vst::kMostState) && !now.empty() && now != l->vst.state) l->vst.state = now, any = true;
            std::string touched; // knobs turned in the window: the box follows, or takes them up
            const std::wstring list = e.state + L".touched";
            if (vst::readFile(list, touched, 1u << 20) && !touched.empty()) {
                DeleteFileW(list.c_str());
                if (l)
                    for (const vst::Setting &s : vst::readSettings(touched)) {
                        bool have = false;
                        for (size_t i = 0; i < l->vst.knobs.size() && i + 2 < l->knobs.size(); i++)
                            if (l->vst.knobs[i].id == s.id) have = true, any = any || l->knobs[i + 2] != s.value, l->knobs[i + 2] = s.value;
                        if (!have && learning == l->id && addVstKnob(*l, s.id, s.name, s.value)) any = true;
                    }
            }
            if (!gone && l) continue;
            DWORD code = 0;
            if (gone) GetExitCodeProcess(e.process, &code);
            if (code != 0) say(l ? titleOf(*l) + ": the plugin's window closed with an error." : "The plugin's window closed with an error.");
            if (!gone) TerminateProcess(e.process, 0), WaitForSingleObject(e.process, 2000);
            CloseHandle(e.process);
            for (const std::wstring *f : {&e.state, &e.values, &e.log}) DeleteFileW(f->c_str());
            DeleteFileW((e.state + L".touched").c_str());
            if (learning == e.link) learning = 0;
            editing.erase(editing.begin() + i);
        }
        if (any) changed++;
        return any;
    }
    void closeEditors() {
        for (const Editing &e : editing) {
            TerminateProcess(e.process, 0);
            WaitForSingleObject(e.process, 2000);
            CloseHandle(e.process);
            for (const std::wstring *f : {&e.state, &e.values, &e.log}) DeleteFileW(f->c_str());
        }
        editing.clear();
        learning = 0;
    }

    static std::vector<double> values(const Link &l) {
        std::vector<double> v;
        for (size_t i = 0; l.proc >= 0 && i < l.knobs.size(); i++) v.push_back(toPlain(knobParam(l, (int)i), l.knobs[i]));
        return v;
    }

    // ---- the chain ----

    Link &link() { return links[current]; }
    int selected() const { return links[current].proc; }
    Link *linkById(unsigned id) {
        for (Link &l : links)
            if (l.id == id) return &l;
        for (Node &n : patch.nodes)
            if (n.link.id == id && n.type == nProcess) return &n.link;
        return nullptr;
    }
    bool inPatch(unsigned id) const { return patch.node(id) != nullptr; }
    // remembers a link's settings under its process
    void stash(const Link &l) {
        if (l.proc < 0) return;
        knobs[l.proc] = l.knobs;
        curves[l.proc] = l.curves;
        const size_t own = procs()[l.proc].params.size(); // a plugin's picked settings stay with their box
        knobs[l.proc].resize(own);
        curves[l.proc].resize(own);
    }
    // puts a process (or nothing, -1) in a place, with what it was last set to
    void fill(int at, int proc) {
        Link &l = links[at];
        if (l.proc == proc) return;
        stash(l);
        l = Link();
        l.id = ++ids_;
        l.proc = proc;
        if (proc >= 0) l.knobs = knobs[proc], l.curves = curves[proc];
    }
    void choose(int proc) { fill(current, proc); }
    // empties the chain without remembering what was there: for loading a project
    void forget() {
        for (Link &l : links) l = Link(), l.id = ++ids_;
        current = 0, parallel = false, mix = 0.5f;
    }
    void swapLinks(int i, int j) {
        std::swap(links[i], links[j]);
        if (current == i) current = j;
        else if (current == j) current = i;
    }

    // what a place is fed: A, or what reached it in the last render
    std::shared_ptr<const Sound> input(const Link &l) {
        if (inPatch(l.id)) {
            auto fed = intoBox(l.id);
            return fed ? fed : sound(kA);
        }
        std::lock_guard<std::mutex> lock(m_);
        for (int i = 0; i < kLinks; i++)
            if (fedId_[i] == l.id && fed_[i]) return fed_[i];
        return slots_[kA];
    }

    // sounds: swapped whole, never edited in place

    std::shared_ptr<const Sound> sound(int slot) {
        std::lock_guard<std::mutex> lock(m_);
        return slots_[slot];
    }
    // A and B can be cut: what is rendered and played is the part from `from` to `to`
    // (shares of the whole), and the whole file is kept for the cut to be moved again
    std::shared_ptr<const Sound> whole(int slot) {
        std::lock_guard<std::mutex> lock(m_);
        return slot == kA || slot == kB ? whole_[slot] : slots_[slot];
    }
    float cutFrom(int slot) const { return from_[slot]; }
    float cutTo(int slot) const { return to_[slot]; }
    void setCut(int slot, float from, float to) {
        auto all = whole(slot);
        if (!all || (slot != kA && slot != kB)) return;
        const size_t n = all->frames();
        from = std::min(1.f, std::max(0.f, from));
        to = std::min(1.f, std::max(from, to));
        size_t a = std::min((size_t)((double)from * n + 0.5), n - 1), b = (size_t)((double)to * n + 0.5);
        b = std::min(n, std::max(b, a + 64)); // never nothing at all
        std::shared_ptr<const Sound> part = all;
        if (a > 0 || b < n) {
            Sound s;
            s.rate = all->rate;
            for (auto &ch : all->ch) s.ch.emplace_back(ch.begin() + a, ch.begin() + b);
            part = std::make_shared<const Sound>(std::move(s));
        }
        std::shared_ptr<const Sound> old;
        {
            std::lock_guard<std::mutex> lock(m_);
            old = slots_[slot];
            slots_[slot] = part;
            from_[slot] = from, to_[slot] = to;
            versions_[slot]++;
            for (Voice &v : voices_)
                if (v.slot == slot) v.slot = -1;
        }
        changed++;
    }
    std::string label(int slot) {
        std::lock_guard<std::mutex> lock(m_);
        return labels_[slot];
    }
    // a new render takes over from the one being heard, with no break: each voice goes on, fading across.
    // keep: at the same time as before; else from `from` seconds. False, and nothing done, if the slot is not playing
    bool takeOver(int slot, const Sound &s, const std::string &label, bool keep, double from) {
        if (s.empty()) return false;
        auto next = std::make_shared<const Sound>(s);
        std::shared_ptr<const Sound> freed; // after the lock is gone
        {
            std::lock_guard<std::mutex> lock(m_);
            bool heard = false;
            for (const Voice &v : voices_) heard = heard || (v.slot == slot && v.note < 0);
            if (!heard || !slots_[slot]) return false;
            freed = old_;
            old_ = slots_[slot];
            slots_[slot] = next;
            versions_[slot]++;
            labels_[slot] = label;
            const double n = (double)next->frames();
            for (Voice &v : voices_) {
                v.was = nullptr, v.fade = 0; // one crossfade at a time
                if (v.slot != slot) continue;
                v.was = old_.get();
                v.wasAt = v.at;
                v.fade = v.fadeFor = std::max(1, (int)(rate_ * 0.02));
                const double at = keep || v.note >= 0 ? v.at / old_->rate * next->rate : from * next->rate;
                v.at = std::fmod(std::max(0.0, at), n);
            }
        }
        changed++;
        return true;
    }
    void put(int slot, Sound s, const std::string &label) {
        auto next = s.empty() ? nullptr : std::make_shared<const Sound>(std::move(s));
        std::shared_ptr<const Sound> old, all; // freed after the lock is gone
        {
            std::lock_guard<std::mutex> lock(m_);
            old = slots_[slot];
            slots_[slot] = next;
            if (slot == kA || slot == kB) {
                all = whole_[slot];
                whole_[slot] = next;
                from_[slot] = 0, to_[slot] = 1;
            }
            versions_[slot]++;
            labels_[slot] = next ? label : "";
            for (Voice &v : voices_)
                if (v.slot == slot) v.slot = -1;
        }
        changed++;
    }
    std::string status() {
        std::lock_guard<std::mutex> lock(m_);
        return status_;
    }
    void say(const std::string &s) {
        {
            std::lock_guard<std::mutex> lock(m_);
            status_ = s;
        }
        changed++;
    }

    // the latest renders that failed, newest last, for a problem report
    void trouble(const std::string &what) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        char at[16];
        snprintf(at, sizeof(at), "%02d:%02d:%02d  ", t.wHour, t.wMinute, t.wSecond);
        std::lock_guard<std::mutex> lock(m_);
        troubles_.push_back(at + what);
        if (troubles_.size() > 20) troubles_.erase(troubles_.begin());
    }
    std::vector<std::string> troubles() {
        std::lock_guard<std::mutex> lock(m_);
        return troubles_;
    }

    // rendering

    bool rendering() const { return busy_; }
    bool stopped() const { return cancel_; } // the last render was ended with Stop

    void render() {
        if (busy_) return;
        if (worker_.joinable()) worker_.join();
        struct Step {
            const Proc *proc;
            std::vector<double> values;
            Curves curves;
            unsigned id;
            int place;
            bool below;
            VstRef vst;
        };
        pollEditors();
        std::vector<Step> chain, lower; // in series everything is in `chain`
        for (int i = 0; i < kLinks; i++) {
            const Link &l = links[i];
            if (l.proc < 0 || l.bypass) continue;
            const bool under = parallel && i >= kBranch;
            (under ? lower : chain).push_back({&procs()[l.proc], values(l), l.curves, l.id, i, parallel && !under && l.fromBelow, l.vst});
        }
        if (chain.empty() && lower.empty()) return say("Put a process in the chain first (and switch it on).");
        auto a = sound(kA), b = sound(kB);
        for (const auto *branch : {&chain, &lower})
            if (!a && !branch->empty() && (*branch)[0].proc->kind != Make) return say("Load or record a sound into A first.");
        cancel_ = false;
        busy_ = true;
        const size_t count = chain.size() + lower.size();
        for (const auto *branch : {&chain, &lower})
            for (const Step &step : *branch)
                if (step.proc->kind == Hosted && step.vst.file.empty())
                    return busy_ = false, say("Choose a plugin for the VST3 effect in place " + std::to_string(step.place + 1) + ".");
        std::string name = (chain.empty() ? lower : chain)[0].proc->name;
        if (count > 1) name += " and " + std::to_string(count - 1) + " more";
        say("Rendering " + name + "...");
        const std::wstring dir = programs;
        const bool split = parallel;
        const float balance = mix;
        const std::wstring helper = host;
        const double bpm = tempo.load();
        worker_ = std::thread([this, chain, lower, count, split, balance, a, b, dir, name, helper, bpm] {
            std::string error;
            size_t junk = 0;
            bool held = false;
            std::string missing;
            // runs one line of processes on s; `other` is the lower branch's sound
            auto along = [&](const std::vector<Step> &steps, Sound &s, const Sound *other) {
                for (const Step &step : steps) {
                    if (count > 1) say("Rendering " + std::to_string(step.place + 1) + ": " + step.proc->name + "...");
                    {
                        auto fed = s.empty() ? nullptr : std::make_shared<const Sound>(s);
                        std::lock_guard<std::mutex> lock(m_);
                        fed_[step.place] = fed;
                        fedId_[step.place] = step.id;
                    }
                    if (step.proc->kind == Hosted) {
                        if (s.empty()) {
                            error = "A VST3 effect needs a sound before it.";
                            return false;
                        }
                        if (vst::find(step.vst.file).empty()) { // the sound goes on as it is
                            missing = "  (" + step.vst.name + " is not installed: passed through)";
                            continue;
                        }
                        std::vector<vst::Track> moves; // the picked settings: still, or along a drawn line
                        for (size_t i = 0; i < step.vst.knobs.size() && i + 2 < step.values.size(); i++) {
                            vst::Track t = {step.vst.knobs[i].id, s.seconds(), {}};
                            if (i + 2 < step.curves.size())
                                for (const Point &p : straight(step.curves[i + 2])) t.points.push_back({p.t, p.v});
                            if (t.points.empty()) t.points.push_back({0.f, (float)step.values[i + 2]});
                            moves.push_back(t);
                        }
                        Sound wet;
                        const std::string why = vst::process(helper, step.vst, s, step.values[0], step.values[1], bpm, wet, &cancel_, moves);
                        if (!why.empty()) {
                            error = step.vst.name + ": " + why;
                            return false;
                        }
                        s = std::move(wet);
                        continue;
                    }
                    Sound second = b ? *b : Sound();
                    if (step.below && other) second = s.empty() ? *other : atRate(*other, s.rate);
                    Runner runner(dir, &cancel_);
                    Result r = runner.run(*step.proc, step.values, s, second, step.curves);
                    if (!r.error.empty()) {
                        error = count > 1 ? std::to_string(step.place + 1) + ", " + step.proc->name + ": " + r.error : r.error;
                        return false;
                    }
                    junk += r.junk;
                    held = held || runner.held;
                    s = std::move(r.sound);
                    if (cancel_) {
                        error = "Stopped.";
                        return false;
                    }
                }
                return true;
            };
            Sound s = a ? *a : Sound();
            if (split) { // the lower branch first: the upper one may want it
                Sound under = s;
                if (along(lower, under, nullptr) && along(chain, s, &under)) s = mixed(s, under, balance);
            } else {
                along(chain, s, nullptr);
            }
            if (error.empty()) {
                put(kOut, std::move(s), name);
                say("Done: " + name + (held ? "  (a setting was held at CDP's limit for this length)" : "") + (junk ? "  (some bad samples from CDP silenced)" : "") + missing);
                audition(kOut);
            } else {
                say(error);
            }
            busy_ = false;
            changed++;
        });
    }

    static Sound atRate(const Sound &in, int rate) {
        if (in.empty() || in.rate == rate) return in;
        Sound out;
        out.rate = rate;
        const size_t n = (size_t)((double)in.frames() * rate / in.rate);
        for (auto &ch : in.ch) {
            std::vector<float> made(n);
            for (size_t i = 0; i < n; i++) {
                const double at = (double)i * in.rate / rate;
                const size_t k = (size_t)at;
                const float next = k + 1 < ch.size() ? ch[k + 1] : 0.f;
                made[i] = (float)(ch[k] + (next - ch[k]) * (at - k));
            }
            out.ch.push_back(std::move(made));
        }
        return out;
    }

    // the two branches added up, turned down only if that would clip
    static Sound mixed(const Sound &upper, const Sound &lower, float balance) {
        const int rate = upper.empty() ? lower.rate : upper.rate;
        const Sound under = atRate(lower, rate);
        Sound out;
        out.rate = rate;
        const size_t channels = std::max(upper.ch.size(), under.ch.size());
        out.ch.assign(channels, std::vector<float>(std::max(upper.empty() ? 0 : upper.frames(), under.empty() ? 0 : under.frames())));
        auto add = [&](const Sound &from, float gain) {
            if (from.empty()) return;
            for (size_t c = 0; c < channels; c++) {
                const std::vector<float> &in = from.ch[std::min(c, from.ch.size() - 1)];
                for (size_t i = 0; i < in.size(); i++) out.ch[c][i] += gain * in[i];
            }
        };
        add(upper, std::min(1.f, 2 * (1 - balance)));
        add(under, std::min(1.f, 2 * balance));
        float top = 0;
        for (auto &ch : out.ch)
            for (float v : ch) top = std::max(top, std::fabs(v));
        if (top > 1)
            for (auto &ch : out.ch)
                for (float &v : ch) v *= 0.98f / top;
        return out;
    }

    void stopRender() {
        cancel_ = true;
        if (worker_.joinable()) worker_.join();
        busy_ = false;
    }

    // recording the track into A

    bool recording() const { return recording_; }

    void record(bool on) {
        if (on == recording_) return;
        if (on) {
            std::lock_guard<std::mutex> lock(m_);
            take_.rate = (int)(rate_ + 0.5);
            take_.ch.assign(2, std::vector<float>((size_t)(kRecordSeconds * rate_)));
            taken_ = 0;
            recording_ = true;
        } else {
            Sound s;
            {
                std::lock_guard<std::mutex> lock(m_);
                recording_ = false;
                s = std::move(take_);
                take_ = Sound();
                for (auto &ch : s.ch) ch.resize(taken_);
            }
            if (s.empty()) return say("Nothing arrived at the plugin's input. Is the transport running?");
            put(kA, std::move(s), "recording");
            say("Recorded into A.");
        }
        changed++;
    }

    // playing

    void prepare(double rate) {
        std::lock_guard<std::mutex> lock(m_);
        rate_ = rate;
        for (Voice &v : voices_) v.slot = -1;
        const size_t size = (size_t)(rate * kCapSeconds);
        if (size != cap_[0].size()) { // another rate: what was kept would play at the wrong one
            for (auto &c : cap_) c.assign(size, 0.f);
            capPeak_.assign(kCapSeconds * kCapBins * 2, 0.f); // left and right of each bin
            capRate_ = rate;
            capTotal_ = 0;
        }
    }

    // ---- the capture: a rolling copy of the last two minutes of what was played (silence between is left out).
    // Places in it are counted in frames from its first one, and so stay on the same sound as it rolls ----
    static const int kCapSeconds = 120, kCapBins = 200; // bins: peaks a second, for the picture
    std::atomic<bool> capPaused{false};
    unsigned long long capTotal() const { return capTotal_; }
    unsigned long long capStart() const {
        std::lock_guard<std::mutex> lock(m_);
        return capTotal_ > cap_[0].size() ? capTotal_ - cap_[0].size() : 0;
    }
    double capRate() const { return capRate_; }
    void capClear() {
        std::lock_guard<std::mutex> lock(m_);
        capTotal_ = 0;
        std::fill(capPeak_.begin(), capPeak_.end(), 0.f);
        changed++;
    }
    // the outline of the stretch from..to in w columns, the left side's and then the right's, the loudest at 1
    std::vector<float> capPeaks(unsigned long long from, unsigned long long to, int w) const {
        std::vector<float> at(2 * std::max(0, w), 0.f);
        std::lock_guard<std::mutex> lock(m_);
        const double bin = capRate_ / kCapBins;
        if (to <= from || capPeak_.empty()) return at;
        float top = 0.01f;
        for (int i = 0; i < w; i++) {
            const auto a = (unsigned long long)((from + (to - from) * (double)i / w) / bin);
            const auto b = std::max(a + 1, (unsigned long long)((from + (to - from) * (double)(i + 1) / w) / bin));
            for (int c = 0; c < 2; c++) {
                for (auto k = a; k < b; k++) at[c * w + i] = std::max(at[c * w + i], capPeak_[2 * (k % (capPeak_.size() / 2)) + c]);
                top = std::max(top, at[c * w + i]);
            }
        }
        for (float &v : at) v /= top;
        return at;
    }
    // a copy of the stretch from..to, taken a piece at a time so that the audio is not held up
    Sound capCut(unsigned long long from, unsigned long long to) const {
        Sound s;
        s.ch.assign(2, {});
        {
            std::lock_guard<std::mutex> lock(m_);
            const unsigned long long size = cap_[0].size(), first = capTotal_ > size ? capTotal_ - size : 0;
            from = std::max(from, first), to = std::min<unsigned long long>(to, capTotal_);
            s.rate = (int)capRate_;
        }
        if (to <= from) return Sound();
        for (auto &c : s.ch) c.reserve((size_t)(to - from));
        for (auto at = from; at < to;) {
            std::lock_guard<std::mutex> lock(m_);
            const size_t size = cap_[0].size();
            if (!size) return Sound();
            const size_t start = (size_t)(at % size), n = (size_t)std::min<unsigned long long>({to - at, size - start, 65536});
            for (int c = 0; c < 2; c++) s.ch[c].insert(s.ch[c].end(), cap_[c].begin() + start, cap_[c].begin() + start + n);
            at += n;
        }
        return s;
    }

    // the place a share of the way through a sound, with at least a second left to hear
    static double sharePlace(double share, double seconds) { return std::max(0.0, std::min(share * seconds, seconds - 1.0)); }

    // from the window: play a slot once at its own pitch, or stop it.
    // from: seconds into it to begin at, if it is that long
    void audition(int slot, double from = 0) {
        std::lock_guard<std::mutex> lock(m_);
        for (Voice &v : voices_)
            if (v.note < 0) v.slot = -1;
        if (slot < 0 || !slots_[slot]) return;
        start(slot, -1, 60, 1.f);
        const double at = from * slots_[slot]->rate;
        if (at > 0 && at < (double)slots_[slot]->frames())
            for (Voice &v : voices_)
                if (v.slot == slot && v.age == ages_) v.at = at;
    }
    void silence() {
        std::lock_guard<std::mutex> lock(m_);
        for (Voice &v : voices_) v.slot = -1;
        head_ = -1;
    }
    // what the newest voice plays and how far through it is, 0..1; -1 while nothing plays.
    // no lock: the window asks often, and the audio thread must not find it taken
    float playing(int &slot) const {
        const float h = head_;
        slot = h < 0 ? -1 : (int)h / 2;
        return h < 0 ? -1 : h - 2 * slot;
    }
    // the same for envelopes, which follow A and the result only
    float playhead() const {
        int slot;
        const float at = playing(slot);
        return slot == kA || slot == kOut || slot == kHear ? at : -1;
    }

    // audio thread. MIDI plays the render, or A while there is none
    void noteOn(int note, float velocity) {
        std::unique_lock<std::mutex> lock(m_, std::try_to_lock);
        if (!lock) return;
        const int slot = slots_[kOut] ? kOut : kA;
        if (slots_[slot]) start(slot, note, note, velocity);
    }
    void noteOff(int note) {
        std::unique_lock<std::mutex> lock(m_, std::try_to_lock);
        if (!lock) return;
        for (Voice &v : voices_)
            if (v.slot >= 0 && v.note == note) v.held = false;
    }

    // audio thread. inputs may be null; outputs may be the same buffers as inputs
    void process(const float *inL, const float *inR, float *outL, float *outR, int frames) {
        std::unique_lock<std::mutex> lock(m_, std::try_to_lock);
        if (lock && recording_ && inL) {
            for (int i = 0; i < frames && taken_ < take_.frames(); i++, taken_++) {
                take_.ch[0][taken_] = inL[i];
                take_.ch[1][taken_] = inR ? inR[i] : inL[i];
            }
            if (taken_ >= take_.frames()) changed++;
        }
        // the track passes through, the sounds are added
        for (int i = 0; i < frames; i++) {
            const float l = inL ? inL[i] : 0.f, r = inR ? inR[i] : l;
            outL[i] = l;
            outR[i] = r;
        }
        if (!lock) return;
        const bool keeping = !capPaused && !cap_[0].empty();
        const int room = std::min(frames, (int)mix_[0].size());
        int kept = 0; // how far into this block something sounded that the capture should have
        if (keeping)
            for (auto &m : mix_) std::fill(m.begin(), m.begin() + room, 0.f);
        const float up = (float)(1.0 / std::max(1.0, (double)attack * rate_));
        const float down = (float)(1.0 / std::max(1.0, (double)release * rate_));
        const float gain = level;
        const bool looping = loop;
        for (Voice &v : voices_) {
            if (v.slot < 0) continue;
            const Sound *s = slots_[v.slot].get();
            if (!s) {
                v.slot = -1;
                continue;
            }
            const size_t n = s->frames();
            const double step = s->rate / rate_ * std::pow(2.0, (v.pitch - 60) / 12.0);
            const bool wraps = looping; // notes and the Play buttons alike
            for (int i = 0; i < frames; i++) {
                if (v.at >= n) {
                    if (!wraps) {
                        v.slot = -1;
                        break;
                    }
                    v.at = std::fmod(v.at, (double)n);
                }
                v.env = v.held ? std::min(1.f, v.env + up) : v.env - down;
                if (v.env <= 0) {
                    v.slot = -1;
                    break;
                }
                const float g = v.env * v.velocity * gain;
                auto sample = [&](const Sound &snd, int side, double where) { // four-point Hermite
                    const float *d = snd.ch[side < (int)snd.ch.size() ? side : 0].data();
                    const size_t len = snd.frames(), k = (size_t)where;
                    const float f = (float)(where - k);
                    auto at = [&](size_t j) { return j < len ? d[j] : wraps ? d[j % len] : 0.f; };
                    const float a = k && k - 1 < len ? d[k - 1] : 0.f, b = at(k), c = at(k + 1), e = at(k + 2);
                    const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2 * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
                    return ((c3 * f + c2) * f + c1) * f + b;
                };
                float l = sample(*s, 0, v.at), r = sample(*s, 1, v.at);
                if (v.fade > 0 && v.was) { // out of the old render, into the new
                    const float w = (float)v.fade / v.fadeFor;
                    l += w * (sample(*v.was, 0, v.wasAt) - l);
                    r += w * (sample(*v.was, 1, v.wasAt) - r);
                    v.wasAt += step / s->rate * v.was->rate;
                    v.fade--;
                }
                outL[i] += g * l;
                outR[i] += g * r;
                if (keeping && v.slot != kCap && i < room) mix_[0][i] += g * l, mix_[1][i] += g * r, kept = std::max(kept, i + 1);
                v.at += step;
            }
        }
        float head = -1;
        unsigned newest = 0;
        for (const Voice &v : voices_)
            if (v.slot >= 0 && slots_[v.slot] && v.age >= newest) { // both in one number: 2 x slot + place
                newest = v.age;
                head = 2 * v.slot + (float)std::min(0.999, v.at / slots_[v.slot]->frames());
            }
        head_ = head;
        const size_t size = cap_[0].size(), bin = std::max<size_t>(1, (size_t)(capRate_ / kCapBins));
        for (int i = 0; i < kept; i++) {
            const unsigned long long n = capTotal_;
            cap_[0][n % size] = mix_[0][i], cap_[1][n % size] = mix_[1][i];
            for (int c = 0; c < 2; c++) {
                float &peak = capPeak_[2 * (size_t)(n / bin % (capPeak_.size() / 2)) + c];
                peak = n % bin ? std::max(peak, std::fabs(mix_[c][i])) : std::fabs(mix_[c][i]);
            }
            capTotal_ = n + 1;
        }
    }

  private:
    struct Voice {
        int slot = -1, note = -1, pitch = 60;
        double at = 0;
        float env = 0, velocity = 1;
        bool held = false;
        unsigned age = 0;
        const Sound *was = nullptr; // the render being faded out of (it is old_), where it is in it, samples left
        double wasAt = 0;
        int fade = 0, fadeFor = 1;
    };

    // with the lock held
    void start(int slot, int note, int pitch, float velocity) {
        Voice *use = &voices_[0];
        for (Voice &v : voices_) {
            if (v.slot < 0) {
                use = &v;
                break;
            }
            if (v.age < use->age) use = &v;
        }
        *use = Voice();
        use->slot = slot;
        use->note = note;
        use->pitch = pitch;
        use->velocity = velocity;
        use->held = true;
        use->age = ++ages_;
    }

    mutable std::mutex m_;
    std::vector<float> cap_[2], capPeak_, mix_[2] = {std::vector<float>(1 << 16), std::vector<float>(1 << 16)};
    double capRate_ = 48000;
    std::atomic<unsigned long long> capTotal_{0};
    std::vector<std::string> troubles_;
    std::shared_ptr<const Sound> slots_[kPlayers];
    std::shared_ptr<const Sound> whole_[2]; // A and B uncut
    std::shared_ptr<const Sound> old_; // what a new render took over from
    std::atomic<float> from_[2]{{0.f}, {0.f}}, to_[2]{{1.f}, {1.f}};
    unsigned versions_[kPlayers] = {};
    std::string labels_[kPlayers], status_ = "Load a WAV into A (or drop one here), pick a process, press Render.";
    Voice voices_[kVoices];
    unsigned ages_ = 0;
    double rate_ = 48000;
    std::atomic<float> head_{-1};
    std::shared_ptr<const Sound> fed_[kLinks]; // what went into each place last time
    unsigned fedId_[kLinks] = {}, ids_ = 0;
    Sound take_;
    size_t taken_ = 0;
    std::atomic<bool> recording_{false}, busy_{false}, cancel_{false};
    std::thread worker_;
};

} // namespace cdp
