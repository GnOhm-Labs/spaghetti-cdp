// The patch: boxes and the cables between them, and how it is written to a project or a file.
// Included by model.h, after Link.
#pragma once

#include <sstream>

#include "mod.h"

namespace cdp {

enum NodeType { nProcess, nSoundA, nSoundB, nOutput, nMix, nJoin, nSplit, nNote, nLfo, nStepLfo, nTypes };
inline bool isModulator(int type) { return type == nLfo || type == nStepLfo; }
const int kMostInputs = 8; // of a Mix or a Join

struct Node {
    int type = nProcess;
    float x = 0, y = 0;
    Link link; // every box has an id here; the rest is a process box's
    std::vector<float> gains = std::vector<float>(kMostInputs, 1.f); // Mix: the level of each input
    std::string note;
    Lfo lfo;             // a modulator box's
    bool folded = true; // a process box closed over its knobs and envelopes; not saved, so each opens closed
};
struct Cable {
    unsigned from = 0;
    int out = 0;
    unsigned to = 0;
    int in = 0;
};
// a modulation cable: from a modulator to one knob of a process box
struct Mod {
    unsigned from = 0, to = 0;
    int knob = 0;
    float amount = 0.5f;
};
// whether CDP can move this knob over time
inline bool knobMoves(int proc, int k) {
    const Proc &p = procs()[proc];
    return k >= 0 && k < (int)p.params.size() && k < 64 && (p.varies >> k & 1) && p.params[k].scale != Choice;
}
struct Patch {
    std::vector<Node> nodes;
    std::vector<Cable> cables;
    std::vector<Mod> mods;

    const Mod *modOn(unsigned to, int knob) const {
        for (const Mod &m : mods)
            if (m.to == to && m.knob == knob) return &m;
        return nullptr;
    }
    bool hasModulators() const {
        for (const Node &n : nodes)
            if (isModulator(n.type)) return true;
        return false;
    }
    // one modulator a knob: a new cable takes the place of the old
    bool modulate(unsigned from, unsigned to, int knob, float amount = 0.5f) {
        const Node *a = node(from), *b = node(to);
        if (!a || !b || !isModulator(a->type) || b->type != nProcess || !knobMoves(b->link, knob)) return false;
        unmodulate(to, knob);
        mods.push_back({from, to, knob, amount});
        return true;
    }
    void unmodulate(unsigned to, int knob) {
        for (size_t i = mods.size(); i-- > 0;)
            if (mods[i].to == to && mods[i].knob == knob) mods.erase(mods.begin() + i);
    }

    Node *node(unsigned id) {
        for (Node &n : nodes)
            if (n.link.id == id) return &n;
        return nullptr;
    }
    const Node *node(unsigned id) const { return const_cast<Patch *>(this)->node(id); }
    const Cable *into(unsigned to, int in) const { // the first of them
        for (const Cable &c : cables)
            if (c.to == to && c.in == in) return &c;
        return nullptr;
    }
    // whether sound from `from` arrives, by any way, at `to`
    bool reaches(unsigned from, unsigned to) const {
        if (from == to) return true;
        std::vector<unsigned> seen = {from};
        for (size_t i = 0; i < seen.size(); i++)
            for (const Cable &c : cables) {
                if (c.from != seen[i]) continue;
                if (c.to == to) return true;
                if (std::find(seen.begin(), seen.end(), c.to) == seen.end()) seen.push_back(c.to);
            }
        return false;
    }
    int inputs(const Node &n) const {
        if (n.type == nProcess) {
            const Kind k = procs()[n.link.proc].kind;
            return k == Make ? 0 : k == Cross || k == Pair || k == Texture || k == TableTwo ? 2 : 1;
        }
        if (n.type == nMix || n.type == nJoin) { // always one free
            int top = 0;
            for (const Cable &c : cables)
                if (c.to == n.link.id) top = std::max(top, c.in + 1);
            return std::min(kMostInputs, std::max(2, top + 1));
        }
        return n.type == nOutput || n.type == nSplit ? 1 : 0;
    }
    static int outputs(const Node &n) { return n.type == nOutput || n.type == nNote || isModulator(n.type) ? 0 : n.type == nSplit ? 2 : 1; }
    // any number of cables may share an input (their sounds are added); no rings, no doubles
    bool connect(unsigned from, int out, unsigned to, int in) {
        const Node *a = node(from), *b = node(to);
        if (!a || !b || out < 0 || out >= outputs(*a) || in < 0 || in >= inputs(*b) || reaches(to, from)) return false;
        for (const Cable &c : cables)
            if (c.from == from && c.out == out && c.to == to && c.in == in) return false;
        cables.push_back({from, out, to, in});
        return true;
    }
    void unplug(const Cable &was) {
        const Cable it = was; // it may be one of those in the list
        for (size_t i = cables.size(); i-- > 0;)
            if (cables[i].from == it.from && cables[i].out == it.out && cables[i].to == it.to && cables[i].in == it.in)
                cables.erase(cables.begin() + i);
    }
    std::vector<Cable> feeding(unsigned to, int in) const {
        std::vector<Cable> all;
        for (const Cable &c : cables)
            if (c.to == to && c.in == in) all.push_back(c);
        return all;
    }
    void remove(unsigned id) {
        for (size_t i = mods.size(); i-- > 0;)
            if (mods[i].from == id || mods[i].to == id) mods.erase(mods.begin() + i);
        for (size_t i = cables.size(); i-- > 0;)
            if (cables[i].from == id || cables[i].to == id) cables.erase(cables.begin() + i);
        for (size_t i = nodes.size(); i-- > 0;)
            if (nodes[i].link.id == id) nodes.erase(nodes.begin() + i);
    }
};

inline std::string procKey(int i) { return std::string(procs()[i].group) + "/" + procs()[i].name; }
inline int procByKey(const std::string &k) {
    for (size_t i = 0; i < procs().size(); i++)
        if (procKey((int)i) == k) return (int)i;
    return -1;
}

// plain lines, so that a patch can be read, mailed and mended
inline std::string writePatch(const Patch &p) {
    std::ostringstream out;
    out << "cdppatch 1\n";
    for (const Node &n : p.nodes) {
        out << "node " << n.link.id << ' ' << n.type << ' ' << n.x << ' ' << n.y << ' ' << (int)n.link.bypass << ' '
            << (n.type == nProcess ? procKey(n.link.proc) : std::string("-")) << '\n';
        if (n.type == nProcess) {
            out << "knobs";
            for (float v : n.link.knobs) out << ' ' << v;
            out << '\n';
            for (size_t i = 0; i < n.link.vst.knobs.size() && i + 2 < n.link.knobs.size(); i++)
                out << "vstknob " << n.link.vst.knobs[i].id << ' ' << n.link.vst.knobs[i].def << ' ' << n.link.knobs[i + 2] << ' '
                    << n.link.vst.knobs[i].name << '\n';
            if (!n.link.vst.file.empty()) {
                out << "vst " << n.link.vst.file << '\t' << n.link.vst.cid << '\t' << n.link.vst.name << '\n';
                if (!n.link.vst.state.empty()) out << "vststate " << vst::toHex(n.link.vst.state) << '\n';
            }
            for (size_t k = 0; k < n.link.curves.size(); k++) {
                if (n.link.curves[k].empty()) continue;
                out << "curve " << k;
                for (const Point &q : n.link.curves[k]) {
                    out << ' ' << q.t << ' ' << q.v;
                    if (q.bend != 0) out << " b" << q.bend;
                }
                out << '\n';
            }
        }
        if (n.type == nMix) {
            out << "gains";
            for (float v : n.gains) out << ' ' << v;
            out << '\n';
        }
        if (isModulator(n.type)) {
            const Lfo &l = n.lfo;
            out << "lfo " << l.shape << ' ' << (int)l.sync << ' ' << l.hz << ' ' << l.division << ' ' << l.feel << ' ' << l.count
                << ' ' << l.glide << ' ' << l.phase << ' ' << l.seed << '\n';
            if (n.type == nStepLfo) {
                out << "steps";
                for (float v : l.steps) out << ' ' << v;
                out << '\n';
            }
        }
        if (n.type == nNote) {
            std::string text = n.note;
            for (char &c : text)
                if (c == '\r' || c == '\n') c = '\x1f';
            out << "note " << text << '\n';
        }
    }
    for (const Cable &c : p.cables) out << "cable " << c.from << ' ' << c.out << ' ' << c.to << ' ' << c.in << '\n';
    for (const Mod &m : p.mods) out << "mod " << m.from << ' ' << m.to << ' ' << m.knob << ' ' << m.amount << '\n';
    out << "end\n";
    return out.str();
}

// `fresh` hands out ids, so that a loaded patch cannot collide with what is already open
template <class Fresh> bool readPatch(const std::string &text, Patch &p, Fresh fresh) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.compare(0, 10, "cdppatch 1") != 0) return false;
    Patch made;
    std::vector<std::pair<unsigned, unsigned>> ids; // as written, as now
    auto now = [&](unsigned was) {
        for (auto &i : ids)
            if (i.first == was) return i.second;
        return 0u;
    };
    Node *last = nullptr;
    bool ended = false;
    while (std::getline(in, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string what;
        words >> what;
        if (what == "node") {
            Node n;
            unsigned was = 0;
            int bypass = 0;
            std::string key;
            if (!(words >> was >> n.type >> n.x >> n.y >> bypass) || n.type < 0 || n.type >= nTypes || made.nodes.size() >= 500 ||
                !(std::fabs(n.x) < 1e6f && std::fabs(n.y) < 1e6f))
                return false;
            std::getline(words >> std::ws, key);
            last = nullptr;
            if (n.type == nProcess) {
                n.link.proc = procByKey(key);
                if (n.link.proc < 0) continue; // a process this version does not have
                for (const Param &q : procs()[n.link.proc].params) n.link.knobs.push_back((float)toNorm(q, q.def));
                n.link.curves = Curves(n.link.knobs.size());
                n.link.bypass = bypass != 0;
            }
            n.link.id = fresh();
            ids.push_back({was, n.link.id});
            made.nodes.push_back(n);
            last = &made.nodes.back();
        } else if (what == "vstknob" && last) {
            uint32_t id = 0;
            float def = 0, v = 0;
            std::string name;
            if (!(words >> id >> def >> v) || !(def >= 0 && def <= 1 && v >= 0 && v <= 1)) return false;
            std::getline(words >> std::ws, name);
            if (addVstKnob(last->link, id, name.substr(0, 60), v)) last->link.vst.knobs.back().def = def;
        } else if (what == "vst" && last) {
            std::string rest;
            std::getline(words >> std::ws, rest);
            const size_t a = rest.find('\t'), b = a == std::string::npos ? a : rest.find('\t', a + 1);
            if (b == std::string::npos) return false;
            last->link.vst.file = rest.substr(0, a);
            last->link.vst.cid = rest.substr(a + 1, b - a - 1);
            last->link.vst.name = rest.substr(b + 1, 200);
        } else if (what == "vststate" && last) {
            std::string hex;
            words >> hex;
            if (hex.size() <= 2 * vst::kMostState) last->link.vst.state = vst::fromHex(hex);
        } else if (what == "knobs" && last) {
            float v;
            for (size_t k = 0; words >> v; k++)
                if (k < last->link.knobs.size() && v >= 0 && v <= 1) last->link.knobs[k] = v;
        } else if (what == "curve" && last) {
            size_t k = 0;
            Curve c;
            Point q;
            float before = 0;
            if (!(words >> k)) return false;
            while (words >> q.t >> q.v) {
                if (!(q.t >= before && q.t <= 1 && q.v >= 0 && q.v <= 1) || c.size() >= 1000) return false;
                before = q.t;
                q.bend = 0;
                if ((words >> std::ws).peek() == 'b') {
                    words.get();
                    if (!(words >> q.bend) || !(std::fabs(q.bend) <= kMostBend)) return false;
                }
                c.push_back(q);
            }
            if (k < last->link.curves.size() && c.size() >= 2) last->link.curves[k] = c;
        } else if (what == "gains" && last) {
            float v;
            for (size_t k = 0; words >> v; k++)
                if (k < last->gains.size() && v >= 0 && v <= 2) last->gains[k] = v;
        } else if (what == "lfo" && last) {
            Lfo l;
            int sync = 0;
            if (!(words >> l.shape >> sync >> l.hz >> l.division >> l.feel >> l.count >> l.glide >> l.phase >> l.seed)) return false;
            if (l.shape < 0 || l.shape >= sShapes || !(l.hz >= kSlowestHz * 0.99 && l.hz <= kFastestHz * 1.01) || l.division < 0 ||
                l.division >= kDivisions || l.feel < 0 || l.feel > 2 || l.count < 1 || l.count > kMostSteps ||
                !(l.glide >= 0 && l.glide <= 1 && l.phase >= 0 && l.phase <= 1))
                return false;
            l.sync = sync != 0;
            last->lfo = l;
        } else if (what == "steps" && last) {
            float v;
            for (size_t k = 0; words >> v; k++)
                if (k < last->lfo.steps.size() && v >= 0 && v <= 1) last->lfo.steps[k] = v;
        } else if (what == "mod") {
            Mod m;
            if (!(words >> m.from >> m.to >> m.knob >> m.amount)) return false;
            if (m.amount >= 0 && m.amount <= 1 && made.mods.size() < 2000) made.modulate(now(m.from), now(m.to), m.knob, m.amount);
            last = nullptr;
        } else if (what == "note" && last) {
            std::getline(words >> std::ws, last->note);
            for (char &c : last->note)
                if (c == '\x1f') c = '\n';
        } else if (what == "cable") {
            Cable c;
            if (!(words >> c.from >> c.out >> c.to >> c.in)) return false;
            if (now(c.from) && now(c.to) && c.in >= 0 && c.in < kMostInputs && c.out >= 0 && c.out < 2 &&
                !made.reaches(now(c.to), now(c.from)) && made.cables.size() < 2000)
                made.cables.push_back({now(c.from), c.out, now(c.to), c.in});
            last = nullptr;
        } else if (what == "end") {
            ended = true;
            break;
        }
    }
    if (!ended) return false;
    p = std::move(made);
    return true;
}

} // namespace cdp
