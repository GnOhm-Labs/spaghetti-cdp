// The modulators in the patch view: the LFO and step LFO boxes, the diamonds they plug into,
// their cables and their settings on the right. Included inside class Editor.

  public:
    // ---- public for the test: where the sockets are on the screen ----

    POINT patchLfoPort(unsigned id) {
        const Node *n = model_.patch.node(id);
        return n ? toScreen(n->x + kBoxW, n->y + 60) : POINT{0, 0};
    }
    POINT patchKnobPort(unsigned id, int knob) {
        const Node *n = model_.patch.node(id);
        if (!n) return POINT{0, 0};
        long x, y;
        modPortAt(*n, knob, x, y);
        return toScreen((float)x, (float)y);
    }

  private:
    void modPortAt(const Node &n, int knob, long &x, long &y) const {
        x = (long)n.x;
        y = (long)n.y + baseHeight(n) - 11; // a closed box: all its cables come to one place
        if (n.folded) return;
        const std::vector<int> still = plainKnobs(n);
        for (size_t i = 0; i < still.size(); i++)
            if (still[i] == knob) y = (long)n.y + baseHeight(n) + (long)i * kKnobRow + 16;
    }

    void diamond(Gdiplus::Graphics &g, long x, long y, bool filled) {
        using namespace Gdiplus;
        const PointF at[] = {{(float)x, y - 7.f}, {x + 7.f, (float)y}, {(float)x, y + 7.f}, {x - 7.f, (float)y}};
        SolidBrush fill(theme::color(filled ? theme::mod : theme::well));
        Pen edge(theme::color(theme::mod), 1.5f);
        g.FillPolygon(&fill, at, 4);
        g.DrawPolygon(&edge, at, 4);
    }

    std::wstring modName(const Node &n) const {
        int number = 1;
        for (const Node &m : model_.patch.nodes) number += m.type == n.type && m.link.id < n.link.id;
        return (n.type == nStepLfo ? L"Step LFO " : L"LFO ") + std::to_wstring(number);
    }

    std::wstring rateText(const Node &n) const {
        const Lfo &l = n.lfo;
        wchar_t s[64];
        if (l.sync)
            swprintf(s, 64, L"%ls%ls at %.0f bpm", kDivisionNames[l.division], l.feel == 1 ? L" dotted" : l.feel == 2 ? L" triplet" : L"",
                     model_.tempo.load());
        else swprintf(s, 64, l.hz < 0.1f ? L"%.3f %ls" : L"%.2f %ls", (double)l.hz, n.type == nStepLfo ? L"steps/s" : L"Hz");
        return s;
    }

    // the shape as a picture: two cycles of an LFO, or the steps
    void modPicture(Gdiplus::Graphics &g, const Node &n, int x, int y, int w, int h) {
        using namespace Gdiplus;
        SolidBrush back(theme::color(theme::knobtrack)), bar(theme::color(theme::mod));
        g.FillRectangle(&back, x, y, w, h);
        if (n.type == nStepLfo) {
            const float each = (w - 4.f) / n.lfo.count;
            for (int i = 0; i < n.lfo.count; i++) {
                const float tall = std::max(1.f, n.lfo.steps[i] * (h - 4));
                g.FillRectangle(&bar, x + 2 + i * each, y + h - 2 - tall, std::max(1.f, each - 2), tall);
            }
            return;
        }
        Lfo l = n.lfo;
        l.sync = false, l.hz = 1;
        const double cycles = l.shape == sRandom ? 8 : 2;
        std::vector<PointF> at;
        for (int i = 0; i <= w - 4; i++)
            at.push_back(PointF((float)(x + 2 + i), y + h / 2.f - lfoAt(l, false, cycles * i / (w - 4), 120) * (h / 2.f - 5)));
        Pen line(theme::color(theme::mod), 1.8f);
        g.DrawLines(&line, at.data(), (INT)at.size());
    }

    // one of the little buttons painted on a box; presses are found by place in modBoxPress
    void chip(Gdiplus::Graphics &g, int x, int y, int w, const wchar_t *label, bool lit) {
        Gdiplus::SolidBrush back(lit ? accent() : panel());
        g.FillRectangle(&back, x, y, w, 20);
        text(g, label, x, y + 1, w, 18, 11, lit ? theme::color(theme::onaccent) : ink(), true);
    }

    void modBox(Gdiplus::Graphics &g, const Node &n) {
        using namespace Gdiplus;
        const int x = (int)n.x, y = (int)n.y, h = baseHeight(n);
        SolidBrush body(theme::color(theme::body)), top(theme::color(theme::mixhead)), dot(theme::color(theme::mod));
        g.FillRectangle(&body, x, y, kBoxW, h);
        g.FillRectangle(&top, x, y, kBoxW, 24);
        Pen edge(isChosen(n.link.id) ? theme::color(theme::mod) : theme::color(theme::edge), isChosen(n.link.id) ? 2.f : 1.f);
        g.DrawRectangle(&edge, x, y, kBoxW, h);
        text(g, modName(n), x + 6, y + 3, kBoxW - 24, 18, 12, ink());
        g.FillEllipse(&dot, x + kBoxW - 17, y + 7, 10, 10);
        if (n.type == nStepLfo) {
            modPicture(g, n, x + 8, y + 28, kBoxW - 16, 70);
            chip(g, x + 8, y + 104, 78, L"Free", !n.lfo.sync);
            chip(g, x + 90, y + 104, 78, L"Sync", n.lfo.sync);
        } else {
            modPicture(g, n, x + 8, y + 28, kBoxW - 16, 54);
            static const wchar_t *const shapes[] = {L"sine", L"tri", L"saw", L"sqr", L"rnd"};
            for (int i = 0; i < sShapes; i++) chip(g, x + 8 + i * 32, y + 86, 31, shapes[i], n.lfo.shape == i);
            chip(g, x + 8, y + 110, 78, L"Free", !n.lfo.sync);
            chip(g, x + 90, y + 110, 78, L"Sync", n.lfo.sync);
        }
        text(g, L"rate", x + 8, y + h - 20, 40, 16, 10, dim());
        text(g, rateText(n), x + 40, y + h - 21, kBoxW - 46, 18, 12, ink(), true);
        diamond(g, x + kBoxW, y + 60, true);
    }

    // drawing across the steps, in the box or on the right: the rectangle is in screen places
    std::function<void(int, int)> stepDrawing(unsigned id, int left, int top, int width, int height) {
        lastStep_ = -1;
        return [this, id, left, top, width, height](int x, int y) {
            Node *n = model_.patch.node(id);
            if (!n) return;
            const int i = std::min(n->lfo.count - 1, std::max(0, (x - left) * n->lfo.count / std::max(1, width)));
            const float v = std::min(1.f, std::max(0.f, 1 - (y - top) / (float)std::max(1, height)));
            const int from = lastStep_ < 0 ? i : lastStep_;
            const float was = lastStep_ < 0 ? v : n->lfo.steps[lastStep_];
            for (int k = std::min(i, from); k <= std::max(i, from); k++) // none is skipped by a quick hand
                n->lfo.steps[k] = i == from ? v : was + (v - was) * (float)(k - from) / (i - from);
            lastStep_ = i;
        };
    }

    void beginSlide(std::function<void(int, int)> slide, int x, int y) {
        pushUndo();
        slide_ = std::move(slide);
        drag_ = dragSlide;
        slide_(x, y);
    }

    void modChange(unsigned id, std::function<void(Lfo &)> change) {
        if (Node *n = model_.patch.node(id)) {
            pushUndo();
            change(n->lfo);
            host_.dirty();
        }
    }

    // a press inside a modulator box; false leaves it to move the box
    bool modBoxPress(const Node &n, int x, int y, float wx, float wy) {
        const unsigned id = n.link.id;
        const float ix = wx - n.x, iy = wy - n.y;
        const int modeY = n.type == nStepLfo ? 104 : 110;
        if (n.type == nStepLfo && ix >= 8 && ix < kBoxW - 8 && iy >= 28 && iy < 98) {
            const POINT a = toScreen(n.x + 10, n.y + 30), b = toScreen(n.x + kBoxW - 10, n.y + 96);
            beginSlide(stepDrawing(id, a.x, a.y, b.x - a.x, b.y - a.y), x, y);
            return true;
        }
        if (n.type == nLfo && iy >= 86 && iy < 106 && ix >= 8 && ix < 8 + sShapes * 32) {
            const int shape = (int)(ix - 8) / 32;
            modChange(id, [shape](Lfo &l) { l.shape = shape; });
            return true;
        }
        if (iy >= modeY && iy < modeY + 20 && ix >= 8 && ix < kBoxW - 8) {
            const bool sync = ix >= 90;
            modChange(id, [sync](Lfo &l) { l.sync = sync; });
            return true;
        }
        if (iy >= baseHeight(n) - 22) { // the rate: drag it, or click through the divisions
            if (n.lfo.sync) {
                modChange(id, [](Lfo &l) { l.division = (l.division + 1) % kDivisions; });
                return true;
            }
            const float from = n.lfo.hz;
            const int x0 = x, y0 = y;
            beginSlide(
                [this, id, from, x0, y0](int px, int py) {
                    if (Node *m = model_.patch.node(id))
                        m->lfo.hz = (float)std::min(kFastestHz, std::max(kSlowestHz, from * std::pow(1.02, (px - x0) + (y0 - py))));
                },
                x, y);
            return true;
        }
        return false;
    }

    // a press on a diamond: a new cable from either end, or one picked up off a knob
    bool modPress(float wx, float wy) {
        for (size_t i = model_.patch.nodes.size(); i-- > 0;) {
            const Node &n = model_.patch.nodes[i];
            if (isModulator(n.type)) {
                if (std::fabs(n.x + kBoxW - wx) > 10 || std::fabs(n.y + 60 - wy) > 10) continue;
                modFrom_ = n.link.id, modTo_ = 0;
                drag_ = dragMod;
                return true;
            }
            if (n.type != nProcess || !model_.patch.hasModulators()) continue;
            for (int k = 0; k < (int)n.link.knobs.size(); k++) {
                if (!knobMoves(n.link, k) || (n.folded && !model_.patch.modOn(n.link.id, k))) continue;
                long px, py;
                modPortAt(n, k, px, py);
                if (std::fabs(px - wx) > 9 || std::fabs(py - wy) > 9) continue;
                if (n.folded) { // open it, so that each cable has its own diamond
                    model_.patch.node(n.link.id)->folded = false;
                    return true;
                }
                if (const Mod *mod = model_.patch.modOn(n.link.id, k)) {
                    modFrom_ = mod->from, modTo_ = 0, modAmount_ = mod->amount;
                    pushUndo();
                    model_.patch.unmodulate(n.link.id, k);
                    host_.dirty();
                } else {
                    modFrom_ = 0, modTo_ = n.link.id, modKnob_ = k;
                }
                drag_ = dragMod;
                return true;
            }
        }
        return false;
    }

    // the modulation cable let go here
    void modRelease(float wx, float wy) {
        const float amount = modAmount_;
        modAmount_ = 0.5f;
        for (size_t i = model_.patch.nodes.size(); i-- > 0;) {
            Node &n = model_.patch.nodes[i];
            if (wx < n.x - 10 || wx > n.x + kBoxW + 10 || wy < n.y || wy > n.y + boxHeight(n)) continue;
            const Patch before = model_.patch;
            unsigned from = modFrom_, to = modTo_;
            int knob = modKnob_;
            if (from) { // dropped on a process box
                if (n.type != nProcess) return;
                std::vector<int> can;
                for (int k = 0; k < (int)n.link.knobs.size(); k++)
                    if (knobMoves(n.link, k)) can.push_back(k);
                if (can.empty()) return model_.say("CDP cannot move any control of this one over time.");
                to = n.link.id, knob = -1;
                if (n.folded) {
                    n.folded = false;
                    if (can.size() > 1) return model_.say("Opened it: drag to the diamond of the control you want.");
                    knob = can[0];
                } else {
                    const std::vector<int> still = plainKnobs(n);
                    const float under = wy - n.y - baseHeight(n);
                    const int at = under < 0 ? -1 : (int)under / kKnobRow;
                    if (at >= 0 && at < (int)still.size()) knob = still[at];
                    for (int k : can) // or one whose envelope is drawn: its diamond is not there yet
                        if (knob < 0 && can.size() == 1) knob = k;
                    if (knob < 0) return model_.say("Drop it on one of the controls with a diamond.");
                }
            } else { // dropped on a modulator, from a knob
                if (!isModulator(n.type)) return;
                from = n.link.id;
            }
            if (model_.patch.modulate(from, to, knob, amount)) remember(before), host_.dirty();
            else model_.say("CDP cannot move this control over time.");
            return;
        }
    }

    int modCableNear(float wx, float wy) const {
        for (size_t i = 0; i < model_.patch.mods.size(); i++) {
            float x1, y1, x2, y2, x, y;
            if (!modEnds(model_.patch.mods[i], x1, y1, x2, y2)) continue;
            for (int k = 0; k <= 80; k++) {
                curvePoint(x1, y1, x2, y2, k / 80.f, x, y);
                if (std::fabs(x - wx) < 7 && std::fabs(y - wy) < 7) return (int)i;
            }
        }
        return -1;
    }
    bool modEnds(const Mod &m, float &x1, float &y1, float &x2, float &y2) const {
        const Node *a = model_.patch.node(m.from), *b = model_.patch.node(m.to);
        if (!a || !b) return false;
        x1 = a->x + kBoxW, y1 = a->y + 60;
        long x, y;
        modPortAt(*b, m.knob, x, y);
        x2 = (float)x, y2 = (float)y;
        return true;
    }

    void modCables(Gdiplus::Graphics &g) {
        using namespace Gdiplus;
        for (const Mod &m : model_.patch.mods) {
            float x1, y1, x2, y2;
            if (!modEnds(m, x1, y1, x2, y2)) continue;
            Pen pen(theme::color(theme::mod), isChosen(m.from) || isChosen(m.to) ? 2.8f : 2.f);
            pen.SetDashStyle(DashStyleDash);
            cableShape(g, pen, x1, y1, x2, y2);
        }
        if (drag_ != dragMod) return;
        const Node *n = model_.patch.node(modFrom_ ? modFrom_ : modTo_);
        if (!n) return;
        Pen pen(theme::color(theme::mod), 2);
        pen.SetDashStyle(DashStyleDash);
        const float mx = worldX(dragTo_.x), my = worldY(dragTo_.y);
        if (modFrom_) cableShape(g, pen, n->x + kBoxW, n->y + 60, mx, my);
        else {
            long x, y;
            modPortAt(*n, modKnob_, x, y);
            cableShape(g, pen, mx, my, (float)x, (float)y);
        }
    }

    // a bar on the right that is set by dragging along it
    void slider(Gdiplus::Graphics &g, int x, int y, int w, const std::wstring &label, const std::wstring &value, float n,
                std::function<void(float)> set) {
        Gdiplus::SolidBrush back(panel()), fill(theme::color(theme::mod));
        g.FillRectangle(&back, x, y, w, 28);
        g.FillRectangle(&fill, x, y + 24, (int)(std::min(1.f, std::max(0.f, n)) * w), 4);
        text(g, label, x + 8, y + 3, w / 2, 20, 11, dim());
        text(g, value, x + w / 2, y + 3, w / 2 - 8, 20, 12, ink(), true);
        Hit hit;
        hit.r = RECT{x, y, x + w, y + 28};
        hit.slide = [x, w, set](int px, int) { set(std::min(1.f, std::max(0.f, (px - x) / (float)w))); };
        hits_.push_back(hit);
    }

    // the chosen modulator's settings, where a process box shows its knobs
    void modPanel(Gdiplus::Graphics &g, const Node &n, int x, int w, int height) {
        const unsigned id = n.link.id;
        const bool stepped = n.type == nStepLfo;
        const Lfo &l = n.lfo;
        int y = kTopH + 8;
        text(g, modName(n), x, y, w - 26, 26, 16, ink());
        text(g, L"Modulation", x, y + 24, w, 16, 11, dim());
        y += 46;
        auto row = [&](int count, int i, const wchar_t *label, bool lit, std::function<void()> click) {
            const int each = (w - (count - 1) * 3) / count;
            button(g, x + i * (each + 3), y, each, 22, label, lit, click);
        };
        if (stepped) {
            modPicture(g, n, x, y, w, 120);
            Hit hit;
            hit.r = RECT{x, y, x + w, y + 120};
            hit.slide = stepDrawing(id, x + 2, y + 2, w - 4, 116);
            hits_.push_back(hit);
            y += 122;
            text(g, L"Drag across the bars to draw", x, y, w, 16, 11, dim());
            y += 22;
            static const wchar_t *const counts[] = {L"8 steps", L"16 steps", L"32 steps"};
            for (int i = 0; i < 3; i++)
                row(3, i, counts[i], l.count == 8 << i, [this, id, i] { modChange(id, [i](Lfo &m) { m.count = 8 << i; }); });
            y += 30;
        } else {
            modPicture(g, n, x, y, w, 70);
            y += 76;
            static const wchar_t *const shapes[] = {L"sine", L"triangle", L"saw", L"square", L"random"};
            for (int i = 0; i < sShapes; i++)
                row(sShapes, i, shapes[i], l.shape == i, [this, id, i] { modChange(id, [i](Lfo &m) { m.shape = i; }); });
            y += 30;
        }
        text(g, L"Rate", x, y, w, 16, 11, dim());
        y += 18;
        row(2, 0, L"Free", !l.sync, [this, id] { modChange(id, [](Lfo &m) { m.sync = false; }); });
        row(2, 1, L"Sync to host", l.sync, [this, id] { modChange(id, [](Lfo &m) { m.sync = true; }); });
        y += 26;
        if (l.sync) {
            for (int i = 0; i < kDivisions; i++)
                row(kDivisions, i, kDivisionNames[i], l.division == i, [this, id, i] { modChange(id, [i](Lfo &m) { m.division = i; }); });
            y += 26;
            static const wchar_t *const feels[] = {L"straight", L"dotted", L"triplet"};
            for (int i = 0; i < 3; i++)
                row(3, i, feels[i], l.feel == i, [this, id, i] { modChange(id, [i](Lfo &m) { m.feel = i; }); });
            y += 24;
            wchar_t s[64];
            swprintf(s, 64, L"Host tempo: %.1f bpm", model_.tempo.load());
            text(g, s, x, y, w, 16, 11, dim());
            y += 24;
        } else {
            const double span = std::log(kFastestHz / kSlowestHz);
            slider(g, x, y, w, stepped ? L"steps a second" : L"cycles a second", rateText(n), (float)(std::log(l.hz / kSlowestHz) / span),
                   [this, id, span](float v) {
                       if (Node *m = model_.patch.node(id)) m->lfo.hz = (float)(kSlowestHz * std::exp(v * span));
                   });
            y += 34;
        }
        wchar_t s[32];
        if (stepped) {
            swprintf(s, 32, L"%.0f %%", l.glide * 100.0);
            slider(g, x, y, w, L"glide", s, l.glide, [this, id](float v) {
                if (Node *m = model_.patch.node(id)) m->lfo.glide = v;
            });
            y += 34;
        }
        swprintf(s, 32, L"%.0f %%", l.phase * 100.0);
        slider(g, x, y, w, L"start at", s, l.phase, [this, id](float v) {
            if (Node *m = model_.patch.node(id)) m->lfo.phase = v;
        });
        y += 38;
        text(g, L"Goes to", x, y, w, 16, 11, dim());
        y += 18;
        const int bottom = height - kBottomH - 4;
        int count = 0, hidden = 0;
        for (const Mod &mod : model_.patch.mods) {
            if (mod.from != id) continue;
            count++;
            const Node *to = model_.patch.node(mod.to);
            if (!to || y + 54 > bottom) {
                hidden++;
                continue;
            }
            const Proc &proc = procs()[to->link.proc];
            const unsigned target = mod.to;
            const int knob = mod.knob;
            text(g, wide(titleOf(to->link) + " - " + knobParam(to->link, knob).name), x, y, w - 28, 20, 12, ink());
            button(g, x + w - 22, y, 22, 20, L"x", false, [this, target, knob] {
                pushUndo();
                model_.patch.unmodulate(target, knob);
                host_.dirty();
            });
            swprintf(s, 32, L"%.0f %%", mod.amount * 100.0);
            slider(g, x, y + 22, w, L"amount", s, mod.amount, [this, target, knob](float v) {
                for (Mod &m : model_.patch.mods)
                    if (m.to == target && m.knob == knob) m.amount = v;
            });
            y += 58;
        }
        if (hidden) text(g, std::to_wstring(hidden) + L" more: make the window taller.", x, y, w, 16, 11, dim()), y += 18;
        if (!count) {
            text(g, L"Nothing yet. Open a process module and drag", x, y, w, 18, 12, dim()), y += 18;
            text(g, L"from this module's diamond to a control's.", x, y, w, 18, 12, dim()), y += 18;
        }
        if (y + 56 <= bottom) {
            text(g, L"The control stays the centre of the swing.", x, y + 6, w, 18, 12, dim());
            text(g, L"Press Render to hear a change.", x, y + 26, w, 18, 12, accent());
        }
        button(g, x, std::min(bottom - 24, y + 52), 92, 22, L"Delete module", false, [this] { removeSelected(); });
    }

    std::function<void(int, int)> slide_;
    int lastStep_ = -1, modKnob_ = 0;
    unsigned modFrom_ = 0, modTo_ = 0; // a cable being dragged: from a modulator, or back from a knob
    float modAmount_ = 0.5f;
