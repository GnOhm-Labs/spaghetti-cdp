// The patch's side of Model: what each box made last time, and rendering only what changed.

  public:
    Patch patch; // window thread
    std::atomic<unsigned> working{0}; // the box being rendered, or 0
    std::atomic<int> runs{0};         // how many boxes have been computed, ever

    std::atomic<int> maxTime{600}; // seconds a box may take to render; 0: no limit
    std::atomic<double> carryOn{0}; // seconds into the next render that playing picks up at
    std::atomic<double> carryShare{-1}; // or, from 0, how far through it, whatever its length turns out to be
    std::atomic<unsigned long long> began{0}; // when the latest patch render started, and how long
    std::atomic<unsigned> took{0};            // the latest good one took, both in milliseconds
    std::atomic<bool> keepPlace{false}; // a new render of what is playing goes on from where the old one was

    unsigned freshId() { return ++ids_; }

    std::atomic<double> tempo{120}; // the host's, for modulators synced to it
    void setTempo(double bpm) { // from the audio thread
        if (bpm >= 20 && bpm <= 999 && std::fabs(bpm - tempo.load()) > 0.001) tempo = bpm, changed++;
    }

    unsigned addNode(int type, int proc, float x, float y) {
        Node n;
        n.type = type, n.x = x, n.y = y;
        n.link.id = freshId();
        if (type == nProcess) n.link.proc = proc, n.link.knobs = knobs[proc], n.link.curves = curves[proc];
        n.lfo.seed = n.link.id;
        patch.nodes.push_back(n);
        return n.link.id;
    }

    // a fingerprint of a box and everything that feeds it
    uint64_t fingerprint(const Patch &p, unsigned id, std::map<unsigned, uint64_t> &memo) {
        auto found = memo.find(id);
        if (found != memo.end()) return found->second;
        const Node *n = p.node(id);
        std::string s;
        if (n) {
            auto add = [&](const void *data, size_t bytes) { s.append((const char *)data, bytes); };
            add(&n->type, sizeof(n->type));
            if (n->type == nSoundA || n->type == nSoundB) {
                std::lock_guard<std::mutex> lock(m_);
                const unsigned v = versions_[n->type == nSoundA ? kA : kB];
                add(&v, sizeof(v));
            }
            if (n->type == nProcess) {
                add(&n->link.proc, sizeof(int));
                add(&n->link.bypass, sizeof(bool));
                if (n->link.proc == vstProc()) {
                    const VstRef &v = n->link.vst;
                    for (const std::string *t : {&v.file, &v.cid, &v.state}) {
                        const size_t size = t->size();
                        add(&size, sizeof(size)), add(t->data(), size);
                    }
                    for (const VstKnob &k : v.knobs) add(&k.id, sizeof(k.id));
                    const double bpm = tempo.load(); // a plugin may follow it
                    add(&bpm, sizeof(bpm));
                }
                if (!n->link.knobs.empty()) add(n->link.knobs.data(), n->link.knobs.size() * sizeof(float));
                for (size_t k = 0; k < n->link.curves.size(); k++) {
                    const Curve &c = n->link.curves[k];
                    if (c.empty()) continue;
                    add(&k, sizeof(k));
                    add(c.data(), c.size() * sizeof(Point));
                }
            }
            if (n->type == nMix) add(n->gains.data(), n->gains.size() * sizeof(float));
            for (size_t k = 0; n->type == nProcess && k < n->link.knobs.size(); k++) { // what modulates it
                const Mod *mod = p.modOn(id, (int)k);
                const Node *from = mod ? p.node(mod->from) : nullptr;
                if (!from) continue;
                const Lfo &l = from->lfo;
                const bool stepped = from->type == nStepLfo;
                add(&k, sizeof(k)), add(&mod->amount, sizeof(float)), add(&stepped, sizeof(bool));
                add(&l.shape, sizeof(int)), add(&l.sync, sizeof(bool)), add(&l.phase, sizeof(float)), add(&l.seed, sizeof(unsigned));
                if (l.sync) {
                    const double bpm = tempo.load();
                    add(&bpm, sizeof(bpm)), add(&l.division, sizeof(int)), add(&l.feel, sizeof(int));
                } else add(&l.hz, sizeof(float));
                if (stepped) add(&l.count, sizeof(int)), add(&l.glide, sizeof(float)), add(l.steps.data(), l.steps.size() * sizeof(float));
            }
            for (int i = 0; i < p.inputs(*n); i++) {
                for (const Cable &c : p.feeding(id, i)) {
                    const uint64_t from = fingerprint(p, c.from, memo);
                    add(&from, sizeof(from));
                    add(&c.out, sizeof(int));
                }
                add("|", 1);
            }
        }
        const uint64_t h = std::hash<std::string>()(s) | 1;
        memo[id] = h;
        return h;
    }

    enum BoxState { boxStale, boxDone, boxWorking };
    BoxState state(unsigned id, std::map<unsigned, uint64_t> &memo) {
        if (working == id) return boxWorking;
        const uint64_t now = fingerprint(patch, id, memo);
        std::lock_guard<std::mutex> lock(m_);
        auto m = made_.find(id);
        return m != made_.end() && m->second.print == now ? boxDone : boxStale;
    }

    // what came out of a box last time (it may be out of date), or null
    std::shared_ptr<const Sound> madeBy(unsigned id, int out = 0) {
        const Node *n = patch.node(id);
        if (n && (n->type == nSoundA || n->type == nSoundB)) return sound(n->type == nSoundA ? kA : kB);
        std::lock_guard<std::mutex> lock(m_);
        auto m = made_.find(id);
        if (m == made_.end() || out < 0 || out >= (int)m->second.out.size()) return nullptr;
        return m->second.out[out];
    }
    std::shared_ptr<const Sound> intoBox(unsigned id, int in = 0) {
        std::vector<std::shared_ptr<const Sound>> from;
        for (const Cable &c : patch.feeding(id, in))
            if (auto s = madeBy(c.from, c.out)) from.push_back(s);
        if (from.size() < 2) return from.empty() ? nullptr : from[0];
        // several cables: the sum, made again only when one of them changes
        Summed &kept = summed_[id];
        if (kept.from != from) kept.from = from, kept.sum = together(from);
        return kept.sum;
    }
    // so that the next render computes this box again: for processes that differ each time
    void again(unsigned id) {
        std::lock_guard<std::mutex> lock(m_);
        made_.erase(id);
        changed++;
    }

    std::string patchName = "untitled";

    // throws away everything rendered: the result, and what each box and place made
    void clearRender() {
        if (busy_) stopRender();
        put(kOut, Sound(), "");
        put(kHear, Sound(), "");
        summed_.clear();
        {
            std::lock_guard<std::mutex> lock(m_);
            made_.clear();
            for (auto &f : fed_) f = nullptr;
        }
        say("Render cleared.");
    }

    // renders what the target needs and no more; 0 means the Output box
    void renderPatch(unsigned target = 0) {
        if (busy_) return;
        if (worker_.joinable()) worker_.join();
        pollEditors();
        if (!target)
            for (const Node &n : patch.nodes)
                if (n.type == nOutput && (!target || patch.into(n.link.id, 0))) target = n.link.id;
        if (!target || !patch.node(target)) return say("Add an Output module and plug something into it.");
        // everything feeding the target, sources first
        std::vector<unsigned> order;
        std::function<void(unsigned)> visit = [&](unsigned id) {
            if (std::find(order.begin(), order.end(), id) != order.end()) return;
            const Node *n = patch.node(id);
            for (int i = 0; i < patch.inputs(*n); i++)
                for (const Cable &c : patch.feeding(id, i)) visit(c.from);
            order.push_back(id);
        };
        visit(target);
        std::map<unsigned, uint64_t> memo;
        std::vector<uint64_t> prints;
        for (unsigned id : order) prints.push_back(fingerprint(patch, id, memo));
        auto a = sound(kA), b = sound(kB);
        const Patch copy = patch;
        const std::wstring dir = programs;
        const std::string name = patchName;
        const double bpm = tempo.load();
        const std::wstring helper = host;
        cancel_ = false;
        busy_ = true;
        began = GetTickCount64();
        say("Rendering the patch...");
        worker_ = std::thread([this, order, prints, a, b, copy, dir, name, target, bpm, helper] {
            std::string error, missing, ran;
            bool held = false;
            int computed = 0;
            for (size_t at = 0; at < order.size() && error.empty(); at++) {
                const unsigned id = order[at];
                const Node &n = *copy.node(id);
                {
                    std::lock_guard<std::mutex> lock(m_);
                    auto m = made_.find(id);
                    if (m != made_.end() && m->second.print == prints[at]) continue;
                }
                std::vector<std::shared_ptr<const Sound>> in;
                for (int i = 0; i < copy.inputs(n); i++) {
                    std::vector<std::shared_ptr<const Sound>> fed;
                    for (const Cable &c : copy.feeding(id, i)) {
                        const Node &from = *copy.node(c.from);
                        std::shared_ptr<const Sound> s;
                        if (from.type == nSoundA) s = a;
                        else if (from.type == nSoundB) s = b;
                        else {
                            std::lock_guard<std::mutex> lock(m_);
                            auto m = made_.find(c.from);
                            if (m != made_.end() && c.out < (int)m->second.out.size()) s = m->second.out[c.out];
                        }
                        if (s) fed.push_back(s);
                    }
                    in.push_back(fed.size() < 2 ? (fed.empty() ? nullptr : fed[0]) : together(fed));
                }
                working = id;
                changed++;
                Made made;
                made.print = prints[at];
                auto give = [&](Sound s) { made.out.push_back(s.empty() ? nullptr : std::make_shared<const Sound>(std::move(s))); };
                const std::string who = n.type == nProcess ? procs()[n.link.proc].name
                                        : n.type == nMix ? "Mix" : n.type == nJoin ? "Join" : n.type == nSplit ? "Split"
                                        : n.type == nSoundA ? "Sound A" : n.type == nSoundB ? "Sound B" : "Output";
                if (n.type == nSoundA || n.type == nSoundB) {
                    if (!(n.type == nSoundA ? a : b)) error = who + " is empty: load or record a sound.";
                } else if (n.type == nMix || n.type == nJoin) {
                    Sound s;
                    for (size_t i = 0; i < in.size(); i++)
                        if (in[i]) {
                            if (n.type == nMix) add(s, *in[i], n.gains[i]);
                            else append(s, *in[i]);
                        }
                    if (s.empty()) error = who + " has nothing plugged in.";
                    else if (n.type == nMix) tame(s);
                    give(std::move(s));
                } else if (in.empty() || in[0] || procs()[n.link.proc < 0 ? 0 : n.link.proc].kind == Texture) {
                    if (n.type == nOutput) {
                        made.out.push_back(in[0]);
                    } else if (n.type == nSplit) {
                        for (int c = 0; c < 2; c++) {
                            Sound one;
                            one.rate = in[0]->rate;
                            one.ch = {in[0]->ch[std::min(c, (int)in[0]->ch.size() - 1)]};
                            give(std::move(one));
                        }
                    } else if (n.link.bypass) {
                        made.out.push_back(in.empty() ? nullptr : in[0]);
                    } else if (procs()[n.link.proc].kind == Hosted) {
                        if (!in[0]) error = who + " has nothing plugged in.";
                        else if (n.link.vst.file.empty()) error = "Choose a plugin for the VST3 effect module.";
                        else if (vst::find(n.link.vst.file).empty()) { // the sound goes on as it is
                            missing = "  (" + n.link.vst.name + " is not installed: passed through)";
                            made.out.push_back(in[0]);
                            made.print = 0; // so that it is tried again next time
                        } else {
                            say("Rendering " + n.link.vst.name + "...");
                            const std::vector<double> at = values(n.link);
                            std::vector<vst::Track> moves;
                            const double length = in[0]->seconds();
                            for (size_t i = 0; i < n.link.vst.knobs.size() && i + 2 < at.size(); i++) {
                                const int k = (int)i + 2;
                                vst::Track t = {n.link.vst.knobs[i].id, length, {}};
                                Curve line = k < (int)n.link.curves.size() ? n.link.curves[k] : Curve();
                                for (const Mod &m : copy.mods)
                                    if (m.to == id && m.knob == k)
                                        if (const Node *from = copy.node(m.from)) { // an LFO runs on through the tail
                                            t.span = length + at[0];
                                            line = lfoCurve<Curve>(from->lfo, from->type == nStepLfo, n.link.knobs[k], m.amount, t.span, bpm);
                                        }
                                for (const Point &p : straight(line)) t.points.push_back({p.t, p.v});
                                if (t.points.empty()) t.points.push_back({0.f, n.link.knobs[k]});
                                moves.push_back(t);
                            }
                            Sound wet;
                            const std::string why = vst::process(helper, n.link.vst, *in[0], at[0], at[1], bpm, wet, &cancel_, moves, maxTime);
                            if (!why.empty()) error = n.link.vst.name + ": " + why;
                            else give(std::move(wet)), computed++;
                        }
                    } else {
                        const Proc &proc = procs()[n.link.proc];
                        const bool two = proc.kind == Cross || proc.kind == Pair || proc.kind == TableTwo;
                        Sound first = !in.empty() && in[0] ? *in[0] : Sound(), second;
                        if (in.size() > 1 && in[1]) second = first.empty() ? *in[1] : atRate(*in[1], first.rate);
                        if (first.empty() && proc.kind != Make) error = who + " has nothing plugged in.";
                        else if (two && second.empty()) error = who + " needs a second sound: plug something into B.";
                        else {
                            say("Rendering " + who + "...");
                            Runner runner(dir, &cancel_, maxTime);
                            const std::vector<double> at = values(n.link);
                            Curves curves = n.link.curves; // a modulated knob's line is made now
                            curves.resize(n.link.knobs.size());
                            const double span = envelopeSpan(proc, at, first.empty() ? 0 : first.seconds());
                            for (const Mod &m : copy.mods)
                                if (m.to == id && m.knob < (int)curves.size())
                                    if (const Node *from = copy.node(m.from))
                                        curves[m.knob] = lfoCurve<Curve>(from->lfo, from->type == nStepLfo, n.link.knobs[m.knob],
                                                                         m.amount, span, bpm);
                            Result r = runner.run(proc, at, first, second, curves);
                            if (!r.error.empty()) ran = runner.ran;
                            held = held || runner.held;
                            if (!r.error.empty()) error = who + ": " + r.error;
                            else give(std::move(r.sound)), computed++;
                        }
                    }
                } else {
                    error = who + " has nothing plugged in.";
                }
                if (cancel_) error = "Stopped.";
                if (error.empty()) {
                    runs++;
                    std::lock_guard<std::mutex> lock(m_);
                    made_[id] = std::move(made);
                }
                working = 0;
            }
            working = 0;
            std::shared_ptr<const Sound> result;
            if (error.empty()) {
                std::lock_guard<std::mutex> lock(m_);
                auto m = made_.find(target);
                if (m != made_.end() && !m->second.out.empty()) result = m->second.out[0];
                else if (copy.node(target)->type == nSoundA) result = a;
                else if (copy.node(target)->type == nSoundB) result = b;
            }
            double from = carryOn.exchange(0); // where an envelope edit left off; used once
            const double share = carryShare.exchange(-1);
            if (share >= 0 && result) from = sharePlace(share, result->seconds());
            if (result) {
                const bool final = copy.node(target)->type == nOutput;
                const int slot = final ? kOut : kHear;
                heard = target;
                // what is being heard is not stopped: the new render takes over from it
                const bool carried = takeOver(slot, *result, name, keepPlace, from);
                if (!carried) put(slot, *result, name);
                say(std::string(final ? "Done: " : "Playing that module. ") + (final ? name : std::string()) +
                    "  (" + std::to_string(computed) + (computed == 1 ? " process" : " processes") + " run)" +
                    (held ? "  A setting was held at CDP's limit." : "") + missing);
                if (!carried) audition(slot, from);
                took = (unsigned)(GetTickCount64() - began);
            } else {
                say(error.empty() ? "Nothing came out." : error);
                if (error != "Stopped.") trouble((error.empty() ? "Nothing came out." : error) + (ran.empty() ? "" : "\n          command: " + ran));
            }
            busy_ = false;
            changed++;
        });
    }
    std::atomic<unsigned> heard{0}; // the box the last patch render stopped at

    // the slot view's chain (or its two branches) as boxes
    void patchFromSlots() {
        patch = Patch();
        const unsigned a = addNode(nSoundA, -1, 20, 60);
        unsigned b = 0;
        auto soundB = [&] { return b ? b : (b = addNode(nSoundB, -1, 20, 340)); };
        auto row = [&](int from, int to, float y, unsigned lower) {
            unsigned last = a;
            float x = 220;
            for (int i = from; i < to; i++) {
                const Link &l = links[i];
                if (l.proc < 0) continue;
                const unsigned id = addNode(nProcess, l.proc, x, y);
                Node &n = *patch.node(id);
                n.link.knobs = l.knobs, n.link.curves = l.curves, n.link.bypass = l.bypass, n.link.vst = l.vst;
                if (patch.inputs(n) > 0) patch.connect(last, 0, id, 0);
                if (patch.inputs(n) > 1 && (procs()[l.proc].kind != Texture || sound(kB) || l.fromBelow))
                    patch.connect(lower && l.fromBelow ? lower : soundB(), 0, id, 1);
                last = id;
                x += 200;
            }
            return last;
        };
        unsigned last;
        float right = 0;
        if (parallel) {
            const unsigned below = row(kBranch, kLinks, 260, 0);
            const unsigned above = row(0, kBranch, 60, below);
            for (const Node &n : patch.nodes) right = std::max(right, n.x);
            last = addNode(nMix, -1, right + 200, 140);
            patch.node(last)->gains[0] = std::min(1.f, 2 * (1 - mix));
            patch.node(last)->gains[1] = std::min(1.f, 2 * mix);
            patch.connect(above, 0, last, 0);
            patch.connect(below, 0, last, 1);
        } else {
            last = row(0, kLinks, 60, 0);
        }
        for (const Node &n : patch.nodes) right = std::max(right, n.x);
        const unsigned out = addNode(nOutput, -1, right + 200, parallel ? 140.f : 60.f);
        patch.connect(last, 0, out, 0);
    }

  private:
    struct Made {
        uint64_t print = 0;
        std::vector<std::shared_ptr<const Sound>> out;
    };
    std::map<unsigned, Made> made_; // under m_
    struct Summed {
        std::vector<std::shared_ptr<const Sound>> from;
        std::shared_ptr<const Sound> sum;
    };
    std::map<unsigned, Summed> summed_; // window thread

    static std::shared_ptr<const Sound> together(const std::vector<std::shared_ptr<const Sound>> &from) {
        Sound s;
        for (auto &one : from) add(s, *one, 1.f);
        tame(s);
        return std::make_shared<const Sound>(std::move(s));
    }

    static void add(Sound &to, const Sound &from, float gain) {
        const Sound s = to.empty() ? from : atRate(from, to.rate);
        if (to.empty()) to.rate = s.rate, to.ch.assign(s.ch.size(), {});
        while (to.ch.size() < s.ch.size()) to.ch.push_back(to.ch[0]);
        const size_t n = std::max(to.ch[0].size(), s.frames());
        for (size_t c = 0; c < to.ch.size(); c++) {
            to.ch[c].resize(n, 0.f);
            const std::vector<float> &in = s.ch[std::min(c, s.ch.size() - 1)];
            for (size_t i = 0; i < in.size(); i++) to.ch[c][i] += gain * in[i];
        }
    }
    static void append(Sound &to, const Sound &from) {
        const Sound s = to.empty() ? from : atRate(from, to.rate);
        if (to.empty()) {
            to = s;
            return;
        }
        while (to.ch.size() < s.ch.size()) to.ch.push_back(to.ch[0]);
        for (size_t c = 0; c < to.ch.size(); c++) {
            const std::vector<float> &in = s.ch[std::min(c, s.ch.size() - 1)];
            if (to.ch[c].size() < (size_t)to.rate * 600) to.ch[c].insert(to.ch[c].end(), in.begin(), in.end());
        }
    }
    static void tame(Sound &s) {
        float top = 0;
        for (auto &ch : s.ch)
            for (float v : ch) top = std::max(top, std::fabs(v));
        if (top > 1)
            for (auto &ch : s.ch)
                for (float &v : ch) v *= 0.98f / top;
    }
