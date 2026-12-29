// The patch window: a resizable window of its own beside the slot view, with the processes on
// the left, the boxes and cables in the middle, the chosen box on the right and the result below.
// Included inside class Editor.

  public:
    // ---- public for the test ----

    HWND patchWindow() const { return patchWin_; }

    // a picture of the whole window at that size (without a window behind it)
    void paintPatch(HDC dc, int width, int height) {
        patchStale_ = true;
        composePatch(dc, width, height);
    }
    void composeCanvas(HDC dc, int width, int height) { composePatch(dc, width, height); }

    // where things are on screen, as last drawn
    POINT patchPort(unsigned id, int port, bool output) {
        const Node *n = model_.patch.node(id);
        POINT p = {0, 0};
        if (n) portAt(*n, port, output, p.x, p.y);
        p = toScreen(p.x, p.y);
        return p;
    }
    POINT patchBoxTop(unsigned id) {
        const Node *n = model_.patch.node(id);
        return n ? toScreen(n->x + kBoxW / 2, n->y + 12) : POINT{0, 0};
    }
    unsigned patchSelected() const { return sel_; }
    // for the tests and the manual's pictures: whatever this computer has saved, without saving
    void lookAs() { soundsShut_ = capShut_ = false, needFit_ = true; } // everything shown
    size_t patchChosen() const { return many_.empty() ? (sel_ ? 1 : 0) : many_.size(); }
    int patchCanvasRight() const { return canvas_.right; }
    int patchMarked() const { return markProc_; } // the process lit in the list

    void patchDown(int x, int y, bool right, bool twice) {
        travel_ = 0;
        pressAt_ = POINT{x, y};
        lastMouse_ = pressAt_;
        POINT p = {x, y};
        if (patchList_ && !PtInRect(&patchListRect_, p) && !PtInRect(&patchNameBox_, p)) {
            patchList_ = false; // a press anywhere else only closes it
            return;
        }
        if (PtInRect(&capWave_, p)) { // the capture: pick a part, or take the picked part away
            const unsigned long long at = capAt(x);
            if (right) capA_ = capB_ = 0;
            else if (capB_ > capA_ && at >= capA_ && at <= capB_) drag_ = dragCapOut;
            else capAnchor_ = at, capA_ = capB_ = at, drag_ = dragCap;
            return;
        }
        for (size_t i = 0; i < patchHits_.size(); i++) { // as in down(): knobAt puts each E before its knob
            if (!PtInRect(&patchHits_[i].r, p)) continue;
            Hit hit = patchHits_[i];
            if (!right && (hit.proc >= 0 || hit.box >= 0)) markProc_ = hit.proc, markBox_ = hit.box; // a click only lights it
            if (hit.proc >= 0) {
                if (right) toggleFavourite(hit.proc);
                else drag_ = dragItem, dragProc_ = hit.proc, dragType_ = nProcess, doubled_ = twice;
            } else if (hit.box >= 0) {
                drag_ = dragItem, dragProc_ = -1, dragType_ = hit.box, doubled_ = twice;
            } else if (hit.knob != -1 || hit.setting >= 0) {
                knobNode_ = hit.node ? hit.node : sel_;
                Node *n = model_.patch.node(knobNode_);
                if (twice && !right && typeValue(hit.knob, hit.setting)) return;
                drag_ = dragKnob, knob_ = hit.knob, setting_ = hit.setting;
                if (hit.knob >= 0 && n && hit.knob < (int)n->link.knobs.size()) {
                    pushUndo();
                    if (right) {
                        const Param q = knobParam(n->link, hit.knob);
                        n->link.knobs[hit.knob] = (float)toNorm(q, q.def);
                        host_.dirty();
                    }
                }
            } else if (hit.cut >= 0) {
                takeCut(hit, x, right);
                if (cutSlot_ >= 0) drag_ = dragMark;
            } else if (hit.drag >= 0) {
                drag_ = dragFile, dragSlot_ = hit.drag;
            } else if (hit.slide) {
                if (PtInRect(&chosenBar_, p)) { // the chosen modules' settings, scrolled
                    const bool held = PtInRect(&chosenThumb_, p);
                    listGrab_ = held ? y - chosenThumb_.top : (chosenThumb_.bottom - chosenThumb_.top) / 2;
                    drag_ = dragChosen, slide_ = hit.slide, slide_(x, y);
                } else if (PtInRect(&listBar_, p)) { // the list's scroll bar: it changes nothing in the project
                    const bool held = PtInRect(&listThumb_, p);
                    listGrab_ = held ? y - listThumb_.top : (listThumb_.bottom - listThumb_.top) / 2;
                    drag_ = dragList, slide_ = hit.slide, slide_(x, y);
                } else if (PtInRect(&tempoBox_, p)) tempoAnchor_ = y, tempoStep_ = 0, drag_ = dragSlide, slide_ = hit.slide, slide_(x, y); // nothing to undo
                else beginSlide(hit.slide, x, y);
            } else if (hit.click) {
                hit.click();
            }
            return;
        }
        if (!inCanvas(x, y)) return;
        if (PtInRect(&map_, p)) {
            lookAt(x, y);
            drag_ = dragMap;
            return;
        }
        const float wx = worldX(x), wy = worldY(y);
        dragTo_ = p;
        if (modPress(wx, wy)) return;
        // ports, then sliders, then boxes (topmost first), then cables
        for (size_t i = model_.patch.nodes.size(); i-- > 0;) {
            Node &n = model_.patch.nodes[i];
            long px, py;
            for (int out = 0; out < 2; out++) {
                const int count = out ? Patch::outputs(n) : model_.patch.inputs(n);
                for (int k = 0; k < count; k++) {
                    portAt(n, k, out != 0, px, py);
                    if (std::fabs(px - wx) > 9 || std::fabs(py - wy) > 9) continue;
                    // either end starts a new cable, however many it has already; right click a cable to cut it
                    drag_ = dragCable, cableFrom_ = n.link.id, cableOut_ = k, cableBack_ = !out;
                    return;
                }
            }
            if (wx < n.x || wx > n.x + kBoxW || wy < n.y || wy > n.y + boxHeight(n)) continue;
            const std::set<unsigned> group = many_;
            select(n.link.id);
            if (isModulator(n.type) && modBoxPress(n, x, y, wx, wy)) return;
            if (n.type == nMix && wx > n.x + 46 && wy > n.y + 28) {
                const int k = (int)(wy - n.y - 28) / 22;
                if (k >= 0 && k < model_.patch.inputs(n)) {
                    pushUndo();
                    drag_ = dragGain, gain_ = k;
                    patchMove(x, y, false);
                    return;
                }
            }
            if (n.type == nOutput && wx >= n.x + kFaderX - 9 && wy > n.y + 24 && wy < n.y + baseHeight(n) - 19) {
                if (right || twice) setSetting(kLevel, 0.8f / 1.5f);
                else {
                    drag_ = dragLevel;
                    patchMove(x, y, false);
                }
                return;
            }
            if (n.type == nProcess && wx >= n.x + kBoxW - 21 && wx <= n.x + kBoxW - 3 && wy >= n.y + 3 && wy < n.y + 21) {
                pushUndo(); // the dot at the top: this module off, or on again
                n.link.bypass = !n.link.bypass;
                host_.dirty();
                return;
            }
            if (n.type == nProcess && !n.link.knobs.empty() && wx >= n.x + kBoxW - 22 && wx <= n.x + kBoxW - 2 &&
                wy >= n.y + baseHeight(n) - 19 && wy < n.y + baseHeight(n)) {
                n.folded = !n.folded; // the arrow right of ENV
                host_.dirty();
                return;
            }
            if (n.type == nProcess && wx >= n.x + kBoxW - 64 && wx <= n.x + kBoxW - 24 && wy >= n.y + baseHeight(n) - 19 &&
                wy < n.y + baseHeight(n) && !movable(n.link.id).empty()) {
                openEnvelope(n.link.id, -1);
                return;
            }
            if (n.type == nProcess && n.link.proc == vstProc() && wx >= n.x + kBoxW - 64 && wx <= n.x + kBoxW - 24 &&
                wy >= n.y + baseHeight(n) - 19 && wy < n.y + baseHeight(n)) {
                if (n.link.vst.file.empty()) choosePlugin(n.link.id); // where ENV is on other boxes
                else openPluginWindow(n.link.id);
                return;
            }
            const float under = wy - n.y - baseHeight(n); // below the picture: knobs, then envelopes
            if (n.type == nProcess && under >= 0 && under < knobsHeight(n)) {
                if (under >= knobRows(n)) {
                    toggleMore(n.link.id);
                    InvalidateRect(patchWin_, NULL, FALSE);
                    return;
                }
                const std::vector<int> still = plainKnobs(n);
                const int at = model_.patch.hasModulators() ? (int)under / kKnobRow
                                                            : (int)under / kKnobRow * 2 + (wx >= n.x + kBoxW / 2);
                if (at < (int)still.size()) {
                    const int k = still[at];
                    if (twice && !right && typeValue(k, -1)) return;
                    pushUndo();
                    drag_ = dragKnob, knob_ = k, setting_ = -1, knobNode_ = n.link.id;
                    if (right) {
                        const Param q = knobParam(n.link, k);
                        n.link.knobs[k] = (float)toNorm(q, q.def);
                        host_.dirty();
                    }
                    return;
                }
            }
            if (n.type == nProcess && under >= knobsHeight(n)) { // a strip: a click opens its envelope
                const std::vector<int> drawn = drawnKnobs(n);
                const int at = (int)(under - knobsHeight(n)) / kStrip;
                if (at < (int)drawn.size()) {
                    openEnvelope(n.link.id, drawn[at]);
                    return;
                }
            }
            if (twice && n.type != nNote && !isModulator(n.type)) {
                renderTo(n.link.id);
                return;
            }
            if (group.count(n.link.id)) { // one of several chosen: they all move together
                choose(group);
                drag_ = dragGroup, moved_ = false, held_ = n.link.id, grabX_ = wx, grabY_ = wy;
                starts_.clear();
                for (const Node &m : model_.patch.nodes)
                    if (many_.count(m.link.id)) starts_.push_back({m.link.id, m.x, m.y});
                return;
            }
            drag_ = dragNode, moved_ = false, grabX_ = wx - n.x, grabY_ = wy - n.y;
            // to the front
            const Node copy = n;
            model_.patch.nodes.erase(model_.patch.nodes.begin() + i);
            model_.patch.nodes.push_back(copy);
            return;
        }
        if (right && modCableNear(wx, wy) >= 0) {
            pushUndo();
            const Mod cut = model_.patch.mods[modCableNear(wx, wy)];
            model_.patch.unmodulate(cut.to, cut.knob);
            host_.dirty();
            return;
        }
        const int cable = cableNear(wx, wy);
        if (cable >= 0) {
            if (right) {
                pushUndo();
                model_.patch.cables.erase(model_.patch.cables.begin() + cable);
                host_.dirty();
            }
            return;
        }
        if (twice) {
            placeAt_ = POINT{(long)wx, (long)wy}, placing_ = true;
            if (search_) SetFocus(search_);
            model_.say("Type a process name and press Enter: the module goes where you double-clicked.");
            return;
        }
        if (right) { // the right button moves the view, and leaves what is chosen alone
            drag_ = dragPan;
            return;
        }
        select(0);
        drag_ = dragBand, bandX_ = wx, bandY_ = wy;
        dragTo_ = pressAt_;
    }

    RECT tempoBox_ = {};
    bool tempoDrag_ = false, tempoMoved_ = false;
    int tempoAnchor_ = 0; // where the mouse was at the last step
    DWORD tempoStep_ = 0; // and when that was

    void patchMove(int x, int y, bool fine) {
        const int dx = x - lastMouse_.x, dy = y - lastMouse_.y;
        lastMouse_ = POINT{x, y};
        dragTo_ = lastMouse_;
        const bool dragged = std::abs(x - pressAt_.x) > 4 || std::abs(y - pressAt_.y) > 4;
        Node *n = model_.patch.node(sel_);
        if (drag_ == dragCap) {
            const unsigned long long at = capAt(x);
            capA_ = std::min(at, capAnchor_), capB_ = std::max(at, capAnchor_);
            return;
        }
        if (drag_ == dragCapOut) {
            if (std::abs(x - pressAt_.x) + std::abs(y - pressAt_.y) <= 6) return;
            drag_ = dragNone;
            if (takeCapture()) dragOut(kCap);
            return;
        }
        if (drag_ == dragList || drag_ == dragChosen) slide_(x, y);
        if (drag_ == dragSlide) {
            slide_(x, y);
        } else if (drag_ == dragMark) {
            moveCut(x);
        } else if (drag_ == dragPan) {
            panX_ += dx, panY_ += dy;
        } else if (drag_ == dragMap) {
            lookAt(x, y);
        } else if (drag_ == dragBand) { // every box the frame touches
            const float l = std::min(bandX_, worldX(x)), r = std::max(bandX_, worldX(x));
            const float t = std::min(bandY_, worldY(y)), b = std::max(bandY_, worldY(y));
            std::set<unsigned> in;
            for (const Node &m : model_.patch.nodes)
                if (dragged && m.x <= r && m.x + kBoxW >= l && m.y <= b && m.y + boxHeight(m) >= t) in.insert(m.link.id);
            choose(in);
        } else if (drag_ == dragGroup && (moved_ || dragged)) {
            if (!moved_) pushUndo(), moved_ = true;
            const float mx = std::floor((worldX(x) - grabX_) / 4) * 4, my = std::floor((worldY(y) - grabY_) / 4) * 4;
            for (const Start &s : starts_)
                if (Node *m = model_.patch.node(s.id)) m->x = s.x + mx, m->y = s.y + my;
        } else if (drag_ == dragNode && n && (moved_ || dragged)) {
            if (!moved_) pushUndo(), moved_ = true;
            n->x = std::floor((worldX(x) - grabX_) / 4) * 4;
            n->y = std::floor((worldY(y) - grabY_) / 4) * 4;
        } else if (drag_ == dragKnob) {
            // the value follows the mouse without steps: gently when moved slowly, so that a number can be
            // dialled in, and further for each pixel when moved fast. With Shift, one step of the number
            int steps = 0;
            float by = 0;
            if (fine) {
                travel_ -= dy;
                steps = travel_ / 8;
                travel_ -= steps * 8;
            } else {
                travel_ = 0;
                by = -dy * (0.001f + 0.0005f * std::min(5, std::max(0, std::abs(dy) - 1)));
            }
            if (!steps && by == 0) return;
            n = model_.patch.node(knobNode_);
            if (knob_ >= 0 && n && knob_ < (int)n->link.knobs.size()) {
                float &v = n->link.knobs[knob_];
                v = steps ? knobStepped(knobParam(n->link, knob_), v, steps) : std::min(1.f, std::max(0.f, v + by));
            } else if (setting_ >= 0) {
                const float v = settingNorm(setting_);
                setSetting(setting_, steps ? settingStepped(setting_, v, steps) : std::min(1.f, std::max(0.f, v + by)));
            }
        } else if (drag_ == dragLevel && n) {
            const float high = (float)baseHeight(*n) - 52;
            setSetting(kLevel, std::min(1.f, std::max(0.f, (n->y + 30 + high - worldY(y)) / high)));
        } else if (drag_ == dragGain && n) {
            n->gains[gain_] = std::min(1.f, std::max(0.f, (worldX(x) - n->x - 52) / (kBoxW - 66)));
        } else if (drag_ == dragFile && dragged) {
            const int slot = dragSlot_;
            drag_ = dragNone, dragSlot_ = -1;
            dragOut(slot);
        }
    }

    // ask for a number. False if it is a knob that is not one, or nothing to type into
    bool typeValue(int knob, int setting) {
        const unsigned id = knobNode_;
        Node *n = model_.patch.node(id);
        std::wstring name;
        double value, low, high, shown = 1;
        if (knob >= 0 && n && knob < (int)n->link.knobs.size()) {
            const Param q = knobParam(n->link, knob);
            if (q.scale == Choice) return false;
            if (q.scale == Time || q.scale == Peak) shown = 100; // typed as the per cent it is shown as
            name = wide(q.name) + (shown == 100 ? L" %" : L"");
            value = toPlain(q, n->link.knobs[knob]), low = q.low, high = q.high;
        } else if (setting == kLevel || setting == kAttack || setting == kRelease) {
            name = setting == kLevel ? L"level" : setting == kAttack ? L"attack s" : L"release s";
            value = settingValue(setting, settingNorm(setting)), low = 0, high = settingValue(setting, 1.f);
        } else
            return false;
        drag_ = dragNone;
        ReleaseCapture();
        wchar_t label[128];
        swprintf(label, 128, L"%ls  (%g to %g)", name.c_str(), low * shown, high * shown);
        double typed = std::floor(value * shown * 10000 + 0.5) / 10000;
        if (!(askNumber ? askNumber(label, typed) : numberDialog(label, typed))) return true;
        const double to = std::min(high, std::max(low, typed / shown));
        if (knob >= 0) {
            n = model_.patch.node(id);
            if (!n || knob >= (int)n->link.knobs.size()) return true;
            pushUndo();
            n->link.knobs[knob] = (float)std::min(1.0, std::max(0.0, toNorm(knobParam(n->link, knob), to)));
            host_.dirty();
        } else
            setSetting(setting, settingFrom(setting, to));
        return true;
    }

    struct Asking {
        double *value;
        bool done, ok;
    };
    static LRESULT CALLBACK numberProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        Asking *a = (Asking *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (a && m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
            if (LOWORD(wp) == IDOK) {
                wchar_t s[64] = L"";
                GetDlgItemTextW(w, 10, s, 64);
                for (wchar_t *p = s; *p; p++)
                    if (*p == L',') *p = L'.'; // a decimal comma will do
                wchar_t *end = s;
                const double v = wcstod(s, &end);
                if (end != s && std::isfinite(v)) *a->value = v, a->ok = true;
            }
            a->done = true;
            return 0;
        }
        if (a && m == WM_CLOSE) return a->done = true, 0;
        return DefWindowProcW(w, m, wp, lp);
    }
    bool numberDialog(const wchar_t *label, double &value) {
        static const wchar_t *const kind = L"CdpRenderNumber";
        WNDCLASSW wc = {};
        wc.lpfnWndProc = numberProc;
        wc.hInstance = thisModule();
        wc.lpszClassName = kind;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        HWND over = GetAncestor(patchWin_, GA_ROOT);
        POINT at;
        GetCursorPos(&at);
        RECT r = {0, 0, 250, 92};
        AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
        HWND w = CreateWindowExW(WS_EX_DLGMODALFRAME, kind, L"Value", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, at.x - 125,
                                 at.y - 60, r.right - r.left, r.bottom - r.top, over, NULL, wc.hInstance, NULL);
        if (!w) return false;
        Asking a = {&value, false, false};
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&a);
        auto child = [&](const wchar_t *type, const wchar_t *words, DWORD style, int x, int y, int wide_, int h, int id) {
            HWND k = CreateWindowExW(0, type, words, WS_CHILD | WS_VISIBLE | style, x, y, wide_, h, w, (HMENU)(INT_PTR)id, wc.hInstance, NULL);
            SendMessageW(k, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
            return k;
        };
        wchar_t now[64];
        swprintf(now, 64, L"%.10g", value);
        child(L"STATIC", label, 0, 14, 10, 222, 18, 0);
        HWND edit = child(L"EDIT", now, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 14, 30, 222, 22, 10);
        child(L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, 40, 60, 90, 26, IDOK);
        child(L"BUTTON", L"Cancel", WS_TABSTOP, 140, 60, 90, 26, IDCANCEL);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        EnableWindow(over, FALSE);
        MSG msg;
        while (!a.done && IsWindow(w) && GetMessageW(&msg, NULL, 0, 0) > 0)
            if (!IsDialogMessageW(w, &msg)) TranslateMessage(&msg), DispatchMessageW(&msg);
        EnableWindow(over, TRUE);
        SetForegroundWindow(over);
        DestroyWindow(w);
        return a.ok;
    }

    void patchUp(int x, int y) {
        dragTo_ = POINT{x, y};
        const int what = drag_;
        drag_ = dragNone;
        if (what == dragMark) endCut();
        if (what == dragSlide && tempoDrag_) { // the tempo is not part of the project
            if (!tempoMoved_) host_.askTempo();
            else host_.tempoSettled();
            tempoDrag_ = tempoMoved_ = false;
        } else if (what == dragSlide) host_.dirty();
        if (what == dragMod) modRelease(worldX(x), worldY(y));
        if (what == dragItem) {
            const bool dragged = std::abs(x - pressAt_.x) > 6 || std::abs(y - pressAt_.y) > 6;
            if (!dragged && doubled_) addBox(dragType_, dragProc_);
            else if (!dragged) {
                preview_ = true; // the panel on the right tells what it is
                model_.say("Double-click it to add it, or drag it onto the canvas.");
            }
            else if (inCanvas(x, y)) dropBox(dragType_, dragProc_, worldX(x), worldY(y));
        } else if (what == dragCap) {
            if (std::abs(x - pressAt_.x) <= 2) capA_ = capB_ = 0; // a click picks nothing
        } else if (what == dragCapOut) {
            capA_ = capB_ = 0; // a click on the picked part lets it go
        } else if (what == dragCable) {
            unsigned at;
            int port;
            if (cableTarget(worldX(x), worldY(y), at, port)) {
                const unsigned from = cableBack_ ? at : cableFrom_, to = cableBack_ ? cableFrom_ : at;
                const int out = cableBack_ ? port : cableOut_, in = cableBack_ ? cableOut_ : port;
                const Patch before = model_.patch;
                if (model_.patch.connect(from, out, to, in)) remember(before), host_.dirty();
                else if (from != to) model_.say("That cable would make a ring, so it was not plugged in.");
            }
        } else if ((what == dragNode || what == dragGroup) && moved_) {
            host_.dirty();
        } else if (what == dragGroup) {
            select(held_); // a click without a drag chooses just that one
        } else if (what == dragKnob || what == dragGain) {
            host_.dirty();
        }
        knob_ = setting_ = dragSlot_ = -1;
    }

    // the module and socket that a cable let go here would go into (out of, when dragged backwards)
    bool cableTarget(float wx, float wy, unsigned &id, int &port) const {
        for (size_t i = model_.patch.nodes.size(); i-- > 0;) {
            const Node &n = model_.patch.nodes[i];
            const int count = cableBack_ ? Patch::outputs(n) : model_.patch.inputs(n);
            int best = -1;
            float closest = 14;
            for (int k = 0; k < count; k++) {
                long px, py;
                portAt(n, k, cableBack_, px, py);
                const float d = std::max(std::fabs(px - wx), std::fabs(py - wy));
                if (d < closest) closest = d, best = k;
            }
            // dropped on the box itself: its first free socket
            const bool on = wx >= n.x && wx <= n.x + kBoxW && wy >= n.y && wy <= n.y + boxHeight(n);
            if (best < 0 && on)
                for (int k = 0; k < count && best < 0; k++)
                    if (cableBack_ || !model_.patch.into(n.link.id, k)) best = k;
            if (best < 0 && count > 0 && on) best = 0;
            if (best >= 0) return id = n.link.id, port = best, true;
        }
        return false;
    }

  public: // the socket a dragged cable is over swells, smoothly; the test ticks it
    void aimCable() {
        unsigned id = 0;
        int port = 0;
        const bool out = cableBack_;
        if (drag_ == dragCable && inCanvas(dragTo_.x, dragTo_.y) && cableTarget(worldX(dragTo_.x), worldY(dragTo_.y), id, port)) {
            Patch copy = model_.patch; // not one that would refuse the cable
            if (!(out ? copy.connect(id, port, cableFrom_, cableOut_) : copy.connect(cableFrom_, cableOut_, id, port))) id = 0;
        } else
            id = 0;
        if (id == aimId_ && port == aimPort_) return;
        aimId_ = id, aimPort_ = port;
        bool there = false;
        for (const Grown &g : grown_) there = there || (g.id == id && g.port == port && g.out == out);
        if (id && !there) grown_.push_back({id, port, out, 0.f});
        if (patchWin_) SetTimer(patchWin_, kGrowTimer, 15, NULL);
    }
    // a step of the swelling and of the shrinking back; false once everything is still
    bool growTick() {
        bool moving = false;
        for (size_t i = grown_.size(); i-- > 0;) {
            Grown &g = grown_[i];
            const float goal = drag_ == dragCable && g.id == aimId_ && g.port == aimPort_ && g.out == cableBack_ ? 1.f : 0.f;
            if (g.size == goal && goal > 0) continue;
            g.size += (goal - g.size) * 0.28f;
            if (std::fabs(goal - g.size) < 0.03f) g.size = goal;
            else moving = true;
            if (g.size == 0) grown_.erase(grown_.begin() + i);
        }
        return moving;
    }
    POINT socketPoint(unsigned id, int port, bool out) const { // on the screen; for the test
        long x = 0, y = 0;
        if (const Node *n = model_.patch.node(id)) portAt(*n, port, out, x, y);
        return toScreen((float)x, (float)y);
    }
    float grownBy(unsigned id, int port, bool out) const {
        for (const Grown &g : grown_)
            if (g.id == id && g.port == port && g.out == out) return g.size;
        return 0;
    }

  private:
    static const UINT_PTR kGrowTimer = 77;
    struct Grown {
        unsigned id;
        int port;
        bool out;
        float size; // 0..1
    };
    std::vector<Grown> grown_;
    unsigned aimId_ = 0;
    int aimPort_ = 0;

  public:
    RECT listBar_ = {}, listThumb_ = {}; // empty when the whole list fits
    int listAt() const { return listScroll_; }

    void patchWheel(int x, int y, int notches) {
        if (patchList_ && PtInRect(&patchListRect_, POINT{x, y})) {
            patchScroll_ -= notches * 3;
            return;
        }
        if (PtInRect(&tempoBox_, POINT{x, y})) {
            host_.setTempo(std::min(400.0, std::max(20.0, model_.tempo.load() + notches)));
            host_.tempoSettled();
            return;
        }
        if (x < kSideW) {
            listScroll_ -= notches * 3 * 23; // three rows, in pixels
        } else if (inCanvas(x, y)) { // zoom about the pointer
            const float wx = worldX(x), wy = worldY(y);
            zoom_ = std::min(1.6f, std::max(0.35f, zoom_ * std::pow(1.12f, (float)notches)));
            panX_ = x - canvas_.left - wx * zoom_;
            panY_ = y - canvas_.top - wy * zoom_;
        } else if (!many_.empty() && x >= canvas_.right) {
            chosenScroll_ -= notches * 46; // a row of knobs: here the wheel scrolls, and turns nothing
        } else {
            for (const Hit &h : patchHits_) {
                POINT p = {x, y};
                Node *n = model_.patch.node(h.node ? h.node : sel_);
                if (!PtInRect(&h.r, p) || h.knob < 0 || !n || h.knob >= (int)n->link.knobs.size()) continue;
                const Param q = knobParam(n->link, h.knob);
                float &v = n->link.knobs[h.knob];
                pushUndo();
                v = knobStepped(q, v, notches);
                host_.dirty();
                return;
            }
        }
    }

    bool patchKey(int key, bool control) {
        Node *n = model_.patch.node(sel_);
        if (key == VK_ESCAPE && patchList_) patchList_ = false;
        else if (control && key == 'Z') undo();
        else if (control && key == 'Y') redo();
        else if (control && key == 'D') duplicate();
        else if (control && key == 'S') savePatch(false);
        else if (key == VK_DELETE) removeSelected();
        else if (key == 'B' && !control && (!many_.empty() || (n && n->type == nProcess))) bypass();
        else if (key == VK_SPACE) {
            const auto out = model_.sound(kOut);
            if (model_.playhead() >= 0) model_.silence();
            else if (out && !out->empty()) model_.audition(kOut);
            else { // nothing rendered: render, and play it when it is there
                playWhenMade_ = true;
                if (!model_.rendering()) model_.renderPatch();
            }
        } else {
            return false;
        }
        return true;
    }

    static constexpr int kPatchMinW = 1060, kPatchMinH = 640;

    // ---- auto render: the Output is rendered again shortly after something in it changes ----

    bool autoRender() const { return auto_; }
    void setAutoRender(bool on) {
        auto_ = on;
        keepPlaces();
        const DWORD v = on;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Auto", REG_DWORD, &v, sizeof(v));
        autoDone_ = autoSeen_ = 0; // switched on: what is waiting is rendered now
        if (patchWin_) repaint();
    }
    static std::wstring timeName(int s) {
        return !s ? L"none" : s < 60 ? std::to_wstring(s) + L" s" : std::to_wstring(s / 60) + L" min";
    }
    void setMaxTime(int seconds) {
        model_.maxTime = seconds;
        const DWORD v = (DWORD)seconds;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"MaxTime", REG_DWORD, &v, sizeof(v));
        autoDone_ = autoSeen_ = 0; // what was stopped may be tried again
        if (patchWin_) repaint();
    }
    void pickMaxTime() {
        static const int times[] = {30, 120, 600, 1800, 0};
        HMENU menu = CreatePopupMenu();
        for (int i = 0; i < 5; i++)
            AppendMenuW(menu, MF_STRING | (model_.maxTime == times[i] ? MF_CHECKED : 0), 1 + i,
                        times[i] ? (L"Stop a module after " + timeName(times[i])).c_str() : L"No limit");
        const int picked = popUp(menu);
        if (picked) setMaxTime(times[picked - 1]);
    }
    // from the timer, with the time in milliseconds; public for the test
    // the mouse has been let go: what changed is rendered at once, with no wait for it to hold still
    void letGo() {
        if (!auto_) return;
        const DWORD now = GetTickCount();
        autoSeen_ = outputPrint(), autoSince_ = now - 1000;
        autoTick(now);
    }
    // Render turns into Stop while it works; with Auto on only once it is taking a while, so that it does not flicker
    bool showsStop() const { return model_.rendering() && (!auto_ || GetTickCount64() - model_.began > 700); }
    // a knob or a point of an envelope is being dragged: the only changes worth rendering on the way
    bool turning() const {
        for (const auto &e : envs_)
            if (e->point >= 0 || e->bending >= 0) return true;
        return drag_ == dragKnob;
    }
    // quick renders keep up with the drag; slow ones wait until it is let go
    static constexpr unsigned kLive = 1500; // ms
    bool playWhenMade_ = false; // Space was pressed with nothing rendered
    bool updateShown_ = false;  // the top bar was drawn with the update button
    RECT updateBox_ = {};       // where that button is
    void autoTick(DWORD now) {
        if (!updateShown_ && !update::newer().empty()) updateShown_ = true, repaint(); // the answer came in
        if (playWhenMade_ && !model_.rendering()) {
            playWhenMade_ = false;
            const auto out = model_.sound(kOut);
            if (out && !out->empty() && model_.playhead() < 0) model_.audition(kOut);
        }
        if (mutateStep()) return;
        if (!auto_ || model_.rendering() || model_.recording()) return;
        const bool live = turning() && model_.took < kLive;
        if (!live && (drag_ != dragNone || GetCapture())) return;
        if (!live && ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000)) { // a button still held
            autoSince_ = now;
            return;
        }
        const uint64_t print = outputPrint();
        if (print != autoSeen_) autoSeen_ = print, autoSince_ = now; // wait until it holds still
        if (!print || print == autoDone_ || (!live && now - autoSince_ < 150)) return;
        autoDone_ = print; // tried once: a failure or Stop is not started over
        const unsigned out = autoTarget();
        std::map<unsigned, uint64_t> memo;
        if (model_.state(out, memo) == Model::boxDone) return;
        model_.renderPatch(out);
    }

    // the plugin's window and the views in it take a new size, and the host is asked to fit them
    void resize(int w, int h) {
        Steinberg::ViewRect r(0, 0, w, h);
        onSize(&r);
        if (plugFrame) plugFrame->resizeView(this, &r);
    }

    // a new one starts as the saved patch called Default, where there is one. Its file is not taken
    // as the one being worked on, so that Save asks before it writes over it
    bool startFromDefault() {
        std::wstring file = Model::startPatch;
        if (file.empty()) {
            file = patchFolder() + L"\\Default.cdppatch";
            if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) file = ownFolder() + L"\\Default.cdppatch";
        }
        FILE *f = _wfopen(file.c_str(), L"rb");
        if (!f) return false;
        std::string text(2000000, 0);
        text.resize(fread(&text[0], 1, text.size(), f));
        fclose(f);
        Patch made;
        if (!readPatch(text, made, [this] { return model_.freshId(); }) || made.nodes.empty()) return false;
        model_.patch = std::move(made);
        model_.patchName = nameOf(file);
        return true;
    }

    // the patch takes the place of the slot view, in the same window
    void openPatch() {
        forgetTip();
        if (model_.patch.nodes.empty()) {
            if (model_.restored || !startFromDefault()) model_.patchFromSlots();
            undo_.clear(), redo_.clear();
        }
        if (favourites_.empty()) loadFavourites();
        needFit_ = true;
        autoSeen_ = autoDone_ = outputPrint(); // opening the window renders nothing
        if (!window_ || patchWin_) return;
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = patchProc;
        wc.hInstance = thisModule();
        wc.lpszClassName = L"CdpRenderPatch";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&wc);
        if (!patchSize_.cx) { // the first time: most of the screen the plugin is on
            MONITORINFO screen = {sizeof(screen)};
            GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &screen);
            const RECT &r = screen.rcWork;
            patchSize_.cx = std::max<LONG>(kWidth, std::min<LONG>(1500, (r.right - r.left) * 9 / 10));
            patchSize_.cy = std::max<LONG>(kHeight, std::min<LONG>(940, (r.bottom - r.top) * 85 / 100));
        }
        // the slot view's envelope windows go with the slot view
        for (size_t i = envs_.size(); i-- > 0;)
            if (!model_.inPatch(envs_[i]->link)) closeEnvelope(envs_[i].get());
        CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, patchSize_.cx, patchSize_.cy, window_, NULL,
                        wc.hInstance, this);
        if (!patchWin_) return;
        DragAcceptFiles(patchWin_, TRUE);
        search_ = makeEdit(L"", false, 101);
        SendMessageW(search_, EM_SETCUEBANNER, TRUE, (LPARAM)L"Search all processes...");
        note_ = makeEdit(L"", true, 102);
        resize(patchSize_.cx, patchSize_.cy);
        ShowWindow(patchWin_, SW_SHOW);
        InvalidateRect(patchWin_, NULL, FALSE);
    }

    void closePatch(bool back = true) {
        forgetTip();
        if (!patchWin_) return;
        // its envelope windows go with it
        for (size_t i = envs_.size(); i-- > 0;)
            if (model_.inPatch(envs_[i]->link)) closeEnvelope(envs_[i].get());
        RECT was;
        GetClientRect(patchWin_, &was);
        patchSize_ = SIZE{was.right, was.bottom};
        HWND w = patchWin_;
        patchWin_ = search_ = note_ = NULL;
        drag_ = dragNone;
        patchHits_.clear();
        SetWindowLongPtrW(w, GWLP_USERDATA, 0);
        DestroyWindow(w);
        if (patchStill_) DeleteObject(patchStill_), patchStill_ = NULL;
        if (back) {
            resize(kWidth, kHeight);
            redraw();
        } else {
            setRect(Steinberg::ViewRect(0, 0, kWidth, kHeight));
        }
    }

    // for what only shows among the boxes: much less to draw than repaint()
    void countRender(ULONGLONG now) { // from the timer: draws the canvas again as each second passes
        const unsigned id = model_.working;
        if (id != timed_) timed_ = id, timedFrom_ = now, timedSeconds_ = 0;
        const int seconds = timed_ ? (int)((now - timedFrom_) / 1000) : 0;
        if (seconds == timedSeconds_) return;
        timedSeconds_ = seconds;
        repaintCanvas();
    }
    std::wstring renderingText(unsigned id) const {
        const int s = id == timed_ ? timedSeconds_ : 0;
        if (!s) return L"rendering...";
        wchar_t t[40];
        if (s < 60) swprintf(t, 40, L"rendering... %d s", s);
        else swprintf(t, 40, L"rendering... %d min %02d s", s / 60, s % 60);
        return t;
    }
    void repaintList() { // the left column alone, quick enough to follow the mouse
        listStale_ = true;
        const RECT column = {0, kTopH, kSideW, stillH_};
        if (patchWin_) InvalidateRect(patchWin_, &column, FALSE);
    }
    // a knob being turned: the panel on the right, and the canvas where the module shows its knobs too
    void repaintKnob() {
        if (pressAt_.y >= canvas_.bottom) return repaint(); // level, attack and release, at the bottom
        const Node *n = model_.patch.node(knobNode_);
        inspectorStale_ = true;
        const RECT side = {canvas_.right, kTopH, stillW_, canvas_.bottom};
        if (patchWin_) InvalidateRect(patchWin_, &side, FALSE);
        if (n && !n->folded) repaintCanvas();
    }
    void repaintSounds() { // A and B alone, so that their markers keep up with the mouse
        soundsStale_ = true;
        const RECT strip = {canvas_.left, kTopH, canvas_.right, canvas_.top};
        if (patchWin_) InvalidateRect(patchWin_, &strip, FALSE);
    }
    void repaintCanvas() {
        canvasStale_ = true;
        if (patchWin_) InvalidateRect(patchWin_, &canvas_, FALSE);
    }
    bool dragOnCanvas() const {
        return drag_ == dragPan || drag_ == dragMod || drag_ == dragBand || drag_ == dragGroup || drag_ == dragNode || drag_ == dragCable || drag_ == dragMap || drag_ == dragGain || drag_ == dragItem;
    }

    void setSearch(const std::wstring &s) { find_ = narrow(s), listScroll_ = 0; }

  private:
    enum { dragNone, dragPan, dragNode, dragCable, dragKnob, dragGain, dragItem, dragFile, dragMap, dragMark, dragBand, dragGroup, dragSlide, dragMod, dragLevel, dragList, dragChosen, dragCap, dragCapOut };
    static const int kBoxW = 176, kSideW = 232, kInspectorW = 300, kTopH = 44, kBottomH = 150, kSoundsH = 116, kShutW = 24;

    // ---- geometry ----

    static const int kStrip = 38; // one drawn envelope, under its box
    std::vector<int> drawnKnobs(const Node &n) const { // a modulated knob shows no drawn line
        std::vector<int> in;
        for (size_t k = 0; n.type == nProcess && !n.folded && k < n.link.curves.size(); k++)
            if (!n.link.curves[k].empty() && !model_.patch.modOn(n.link.id, (int)k)) in.push_back((int)k);
        return in;
    }
    static const int kKnobRow = 36; // two knobs side by side on a box
  public: // the More button
    static const int kMoreRow = 19; // the More button under a box's knobs
    std::set<unsigned> more_;       // boxes with their optional settings open
    // an optional setting shows once it is asked for, changed, or has a modulator
    bool knobShown(const Link &l, int k) const {
        const Param q = knobParam(l, k);
        return !q.extra || more_.count(l.id) || !atDefault(q, toPlain(q, l.knobs[k])) || model_.patch.modOn(l.id, k);
    }
    int extras(const Link &l) const {
        int count = 0;
        for (size_t k = 0; k < l.knobs.size(); k++) count += knobParam(l, (int)k).extra;
        return count;
    }
    std::wstring moreText(const Link &l) const {
        return more_.count(l.id) ? std::wstring(L"Less") : L"More (" + std::to_wstring(extras(l)) + L")";
    }
    void toggleMore(unsigned id) {
        if (!more_.erase(id)) more_.insert(id);
    }
  private:
    int knobRows(const Node &n) const { // the height of the knobs alone
        const int count = (int)plainKnobs(n).size();
        return (model_.patch.hasModulators() ? count : (count + 1) / 2) * kKnobRow;
    }
    std::vector<int> plainKnobs(const Node &n) const { // the ones with no envelope drawn
        std::vector<int> in;
        for (size_t k = 0; n.type == nProcess && k < n.link.knobs.size(); k++)
            if ((k >= n.link.curves.size() || n.link.curves[k].empty() || model_.patch.modOn(n.link.id, (int)k)) &&
                knobShown(n.link, (int)k))
                in.push_back((int)k);
        return in;
    }
    int knobsHeight(const Node &n) const { // two knobs side by side; one a row, with its diamond, where there are modulators
        if (n.folded) return 0;
        return knobRows(n) + (n.type == nProcess && extras(n.link) ? kMoreRow : 0);
    }
    // a process box: its picture, then its knobs, then a strip for each envelope drawn on it
    int boxHeight(const Node &n) const {
        const int drawn = (int)drawnKnobs(n).size();
        return baseHeight(n) + knobsHeight(n) + (drawn ? drawn * kStrip + 4 : 0);
    }
    int baseHeight(const Node &n) const {
        switch (n.type) {
        case nMix: return 48 + 22 * model_.patch.inputs(n);
        case nJoin: return std::max(84, 40 + 22 * model_.patch.inputs(n));
        case nNote: return 80;
        case nOutput: return 148; // room for the meter and the fader
        case nLfo: return 152;
        case nStepLfo: return 150;
        case nProcess: return model_.patch.inputs(n) > 1 ? 112 : 100;
        default: return 100;
        }
    }
    static void portAt(const Node &n, int port, bool output, long &x, long &y) {
        x = (long)n.x + (output ? kBoxW : 0);
        y = (long)n.y + 39 + 22 * port;
    }
    POINT toScreen(float x, float y) const {
        return POINT{canvas_.left + (long)(x * zoom_ + panX_), canvas_.top + (long)(y * zoom_ + panY_)};
    }
    float worldX(int x) const { return (x - canvas_.left - panX_) / zoom_; }
    float worldY(int y) const { return (y - canvas_.top - panY_) / zoom_; }
    bool inCanvas(int x, int y) const {
        POINT p = {x, y};
        return PtInRect(&canvas_, p) != 0;
    }
    static void curvePoint(float x1, float y1, float x2, float y2, float t, float &x, float &y) {
        const float k = std::max(40.f, std::fabs(x2 - x1) / 2), u = 1 - t;
        x = u * u * u * x1 + 3 * u * u * t * (x1 + k) + 3 * u * t * t * (x2 - k) + t * t * t * x2;
        y = u * u * u * y1 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y2;
    }
    bool cableEnds(const Cable &c, float &x1, float &y1, float &x2, float &y2) const {
        const Node *a = model_.patch.node(c.from), *b = model_.patch.node(c.to);
        if (!a || !b) return false;
        long x, y;
        portAt(*a, c.out, true, x, y);
        x1 = (float)x, y1 = (float)y;
        portAt(*b, c.in, false, x, y);
        x2 = (float)x, y2 = (float)y;
        return true;
    }
  public: // the test rests the mouse on a cable
    // the cable the mouse rests on, kept by its ends: the list of them changes under it
    int hotCable() const {
        for (int i = 0; i < (int)model_.patch.cables.size(); i++) {
            const Cable &c = model_.patch.cables[i];
            if (c.from == hotFrom_ && c.out == hotOut_ && c.to == hotTo_ && c.in == hotIn_) return i;
        }
        return -1;
    }
    bool hoverCable(int x, int y) { // true if another one, or none, is lit now
        int at = -1;
        if (inCanvas(x, y)) {
            const float wx = worldX(x), wy = worldY(y);
            at = cableNear(wx, wy);
            for (const Node &n : model_.patch.nodes) // the modules lie on top of the cables
                if (wx >= n.x && wx <= n.x + kBoxW && wy >= n.y && wy <= n.y + boxHeight(n)) at = -1;
        }
        if (at == hotCable()) return false;
        if (at < 0) hotFrom_ = hotTo_ = 0;
        else {
            const Cable &c = model_.patch.cables[at];
            hotFrom_ = c.from, hotOut_ = c.out, hotTo_ = c.to, hotIn_ = c.in;
        }
        return true;
    }
    POINT cableMiddle(int i) const { // on the screen; for the test
        float x1, y1, x2, y2, x = 0, y = 0;
        if (cableEnds(model_.patch.cables[i], x1, y1, x2, y2)) curvePoint(x1, y1, x2, y2, 0.5f, x, y);
        return toScreen(x, y);
    }
  private:
    int cableNear(float wx, float wy) const {
        for (size_t i = 0; i < model_.patch.cables.size(); i++) {
            float x1, y1, x2, y2, x, y;
            if (!cableEnds(model_.patch.cables[i], x1, y1, x2, y2)) continue;
            for (int k = 0; k <= 80; k++) {
                curvePoint(x1, y1, x2, y2, k / 80.f, x, y);
                if (std::fabs(x - wx) < 7 && std::fabs(y - wy) < 7) return (int)i;
            }
        }
        return -1;
    }
    void lookAt(int x, int y) { // a press on the small map brings that place to the middle
        const float wx = mapLeft_ + (x - map_.left) / mapScale_, wy = mapTop_ + (y - map_.top) / mapScale_;
        panX_ = (canvas_.right - canvas_.left) / 2.f - wx * zoom_;
        panY_ = (canvas_.bottom - canvas_.top) / 2.f - wy * zoom_;
    }
    void bounds(float &l, float &t, float &r, float &b) const {
        l = t = 1e9f, r = b = -1e9f;
        for (const Node &n : model_.patch.nodes) {
            l = std::min(l, n.x), t = std::min(t, n.y);
            r = std::max(r, n.x + kBoxW), b = std::max(b, n.y + boxHeight(n));
        }
        if (l > r) l = t = 0, r = b = 400;
    }
    void fit() {
        float l, t, r, b;
        bounds(l, t, r, b);
        const float w = (float)(canvas_.right - canvas_.left), h = (float)(canvas_.bottom - canvas_.top);
        zoom_ = std::min(1.f, std::max(0.35f, std::min((w - 40) / (r - l), (h - 40) / (b - t))));
        panX_ = (w - (r - l) * zoom_) / 2 - l * zoom_;
        panY_ = (h - (b - t) * zoom_) / 2 - t * zoom_;
    }
    // processes picked at random between Sound A and the Output: a chain, or about every other
    // time two or three side by side into a Mix, with perhaps one before and one after. The
    // next press takes its own modules away again and makes another; Undo goes back
    void mutate(bool again = false) {
        auto a = model_.sound(kA);
        if (!a || a->empty()) { // nothing to work on yet: ask for a sound, and go on with it
            model_.say("Mutate works on Sound A: choose a sound for it.");
            wchar_t file[MAX_PATH] = L"";
            if (askFile(file, false)) loadByUser(kA, file);
            a = model_.sound(kA);
            if (!a || a->empty()) return;
        }
        std::vector<int> pool;
        for (const char *key : kMutable) {
            const int i = procByKey(key);
            if (i >= 0) pool.push_back(i);
        }
        if (pool.empty()) return;
        if (!again) pushUndo(), mutateTries_ = 6; // a chain that fails is replaced, this many times
        Patch &p = model_.patch;
        for (unsigned id : mutated_) p.remove(id);
        mutated_.clear();
        unsigned source = 0, out = 0;
        for (const Node &n : p.nodes) {
            if (n.type == nSoundA && !source) source = n.link.id;
            if (n.type == nOutput) out = n.link.id;
        }
        if (!source) source = model_.addNode(nSoundA, -1, 20, 180);
        const float left = p.node(source)->x;
        float top = p.node(source)->y; // below whatever already lies to the right of A
        for (const Node &n : p.nodes)
            if (n.type != nSoundA && n.type != nOutput && n.x + kBoxW > left + kBoxW) top = std::max(top, n.y + boxHeight(n) + 30);
        const bool side = random_() % 2 == 0; // side by side, or one chain
        const int before = side ? (int)(random_() % 2) : 2 + (int)(random_() % 3);
        const int rows = side ? 2 + (random_() % 3 == 0 ? 1 : 0) : 0;
        if (!out) out = model_.addNode(nOutput, -1, left + 5 * (kBoxW + 48), top);
        for (size_t i = p.cables.size(); i-- > 0;) // only what is new is heard
            if (p.cables[i].to == out) p.cables.erase(p.cables.begin() + i);
        std::uniform_real_distribution<float> lean(-0.2f, 0.2f);
        std::string names;
        auto along = [&](int column) { return left + column * (kBoxW + 48); };
        // one process after `from`; `link` is what stands before its name in the message
        auto add = [&](unsigned from, float x, float y, const char *link) {
            const int which = pool[random_() % pool.size()];
            const unsigned id = model_.addNode(nProcess, which, x, y);
            Node *n = p.node(id);
            for (size_t k = 0; k < n->link.knobs.size(); k++) { // near the defaults, where they are known to work
                const Param q = knobParam(n->link, (int)k);
                if (!q.extra && q.scale != Choice) n->link.knobs[k] = std::max(0.f, std::min(1.f, n->link.knobs[k] + lean(random_)));
            }
            mutateEnvelope(n->link);
            n->folded = true;
            p.connect(from, 0, id, 0);
            mutated_.push_back(id);
            names += std::string(names.empty() ? "" : link) + procs()[which].name;
            return id;
        };
        unsigned last = source;
        int column = 0;
        for (int i = 0; i < before; i++) last = add(last, along(++column), top, ", ");
        if (side) {
            std::vector<unsigned> ends;
            float y = top;
            int longest = 0;
            for (int row = 0; row < rows; row++) {
                const int length = 1 + (int)(random_() % 2);
                unsigned at = last;
                float tall = 0;
                for (int i = 0; i < length; i++) {
                    at = add(at, along(column + 1 + i), y, i ? ", " : row ? " beside " : ", then ");
                    tall = std::max(tall, (float)boxHeight(*p.node(at)));
                }
                ends.push_back(at);
                longest = std::max(longest, length);
                y += tall + 30;
            }
            column += longest + 1;
            last = model_.addNode(nMix, -1, along(column), top);
            mutated_.push_back(last);
            for (size_t i = 0; i < ends.size(); i++) p.connect(ends[i], 0, last, (int)i);
            names += ", mixed";
            if (random_() % 2) last = add(last, along(++column), top, ", then ");
        }
        Node *end = p.node(out);
        end->x = along(column + 1), end->y = top;
        p.connect(last, 0, out, 0);
        needFit_ = true;
        select(0);
        model_.say("Mutation: " + names + ". Press Mutate for another, or Undo.");
        host_.dirty();
        mutatePrint_ = outputPrint(), mutateSent_ = false;
        mutateStep();
    }
    std::vector<unsigned> mutated_; // the modules the last Mutate made
    // about every other module that can gets one or two of its settings moving: an envelope of
    // three to six points that stays around where the knob stands
    void mutateEnvelope(Link &l) {
        std::vector<int> can;
        for (size_t k = 0; k < l.knobs.size(); k++)
            if (knobMoves(l, (int)k) && !knobParam(l, (int)k).extra) can.push_back((int)k);
        if (can.empty() || random_() % 2) return;
        std::shuffle(can.begin(), can.end(), random_);
        can.resize(std::min(can.size(), (size_t)(1 + random_() % 2)));
        std::uniform_real_distribution<float> away(-0.35f, 0.35f), curve(-3.f, 3.f);
        l.curves.resize(l.knobs.size());
        for (int k : can) {
            const int points = 3 + (int)(random_() % 4);
            Curve c;
            for (int i = 0; i < points; i++)
                c.push_back({(float)i / (points - 1), std::max(0.f, std::min(1.f, l.knobs[k] + away(random_))),
                             random_() % 2 ? curve(random_) : 0.f});
            l.curves[k] = c;
        }
    }
    int mutateTries_ = 0;           // chains still to try, while the last one is not yet heard
    uint64_t mutatePrint_ = 0;
    bool mutateSent_ = false;
  public:
    // renders the new chain and, where a module in it cannot take the sound, makes another.
    // True while there is more to wait for
    bool mutateStep() {
        if (!mutateTries_) return false;
        if (model_.rendering()) return true;
        std::map<unsigned, uint64_t> memo;
        const unsigned out = autoTarget();
        if (outputPrint() != mutatePrint_ || model_.state(out, memo) == Model::boxDone) mutateTries_ = 0; // heard, or changed by hand
        else if (!mutateSent_) mutateSent_ = true, autoDone_ = mutatePrint_, model_.renderPatch(out);
        else if (model_.stopped() || !--mutateTries_) mutateTries_ = 0;
        else mutate(true);
        return mutateTries_ != 0;
    }
  private:
  public:
    void pressMutate() { mutate(); } // for the tests and the manual's pictures
  private:

    // columns by how dragged each box is from a source
    void tidy() {
        pushUndo();
        Patch &p = model_.patch;
        std::map<unsigned, int> depth;
        for (size_t pass = 0; pass < p.nodes.size(); pass++)
            for (const Cable &c : p.cables) depth[c.to] = std::max(depth[c.to], depth[c.from] + 1);
        std::map<int, float> next;
        std::vector<Node *> in;
        for (Node &n : p.nodes) in.push_back(&n);
        std::stable_sort(in.begin(), in.end(), [](const Node *a, const Node *b) { return a->y < b->y; });
        for (Node *n : in) {
            const int d = depth[n->link.id];
            n->x = 20.f + d * (kBoxW + 48);
            n->y = 40.f + next[d];
            next[d] += boxHeight(*n) + 24;
        }
        needFit_ = true;
        host_.dirty();
    }

    // ---- editing ----

    void remember(const Patch &before) {
        undo_.push_back(before);
        if (undo_.size() > 60) undo_.erase(undo_.begin());
        redo_.clear();
    }
    void pushUndo() { remember(model_.patch); }
    void undo() {
        if (undo_.empty()) return;
        redo_.push_back(model_.patch);
        model_.patch = undo_.back();
        undo_.pop_back();
        select(model_.patch.node(sel_) ? sel_ : 0);
        host_.dirty();
    }
    void redo() {
        if (redo_.empty()) return;
        undo_.push_back(model_.patch);
        model_.patch = redo_.back();
        redo_.pop_back();
        select(model_.patch.node(sel_) ? sel_ : 0);
        host_.dirty();
    }

    void select(unsigned id) {
        preview_ = false; // a box, or the empty canvas, takes the panel back
        many_.clear();
        if (sel_ == id) return;
        sel_ = 0; // so that setting the note's text does not write into another box
        const Node *n = model_.patch.node(id);
        if (note_ && n && n->type == nNote) SetWindowTextW(note_, wide(n->note).c_str());
        sel_ = id;
    }

    // several boxes at once: then none of them is "the" chosen one (sel_)
    void choose(const std::set<unsigned> &ids) {
        select(ids.size() == 1 ? *ids.begin() : 0);
        if (ids.size() > 1) {
            if (many_ != ids) chosenScroll_ = 0;
            many_ = ids;
        }
    }
    bool isChosen(unsigned id) const { return id == sel_ || many_.count(id) != 0; }
    // the chosen boxes, however many
    std::vector<unsigned> chosenIds() const {
        std::vector<unsigned> ids(many_.begin(), many_.end());
        if (ids.empty() && sel_) ids.push_back(sel_);
        return ids;
    }

    unsigned place(int type, int proc, float x, float y) {
        const unsigned id = model_.addNode(type, proc, std::floor(x / 4) * 4, std::floor(y / 4) * 4);
        select(id);
        host_.dirty();
        return id;
    }
    // a box from the list: after the chosen one if it can be, otherwise in free space
    void addBox(int type, int proc) {
        pushUndo();
        const Node *chosen = model_.patch.node(sel_);
        if (placing_) {
            placing_ = false;
            place(type, proc, (float)placeAt_.x, (float)placeAt_.y);
            return;
        }
        if (chosen && Patch::outputs(*chosen) > 0 && type != nSoundA && type != nSoundB && type != nNote) {
            const unsigned before = chosen->link.id;
            const float x = chosen->x + kBoxW + 40, y = chosen->y;
            std::vector<Cable> after;
            for (const Cable &c : model_.patch.cables)
                if (c.from == before && c.out == 0) after.push_back(c);
            const unsigned id = place(type, proc, x, y);
            if (model_.patch.inputs(*model_.patch.node(id)) && model_.patch.connect(before, 0, id, 0) && type != nOutput) {
                // it goes in between: what the chosen box fed, the new one feeds now
                for (const Cable &c : after) model_.patch.unplug(c), model_.patch.connect(id, 0, c.to, c.in);
                for (Node &n : model_.patch.nodes) // make room
                    if (n.link.id != id && n.x >= x - 20 && model_.patch.reaches(id, n.link.id)) n.x += kBoxW + 40;
            }
            return;
        }
        float x = worldX((canvas_.left + canvas_.right) / 2) - kBoxW / 2, y = worldY((canvas_.top + canvas_.bottom) / 2) - 50;
        for (bool moved = true; moved;) {
            moved = false;
            for (const Node &n : model_.patch.nodes)
                if (std::fabs(n.x - x) < kBoxW && std::fabs(n.y - y) < 96) y = n.y + boxHeight(n) + 16, moved = true;
        }
        place(type, proc, x, y);
    }
    // dragged onto the canvas; dropped on a cable, it goes in between
    void dropBox(int type, int proc, float x, float y) {
        const int cable = cableNear(x, y);
        pushUndo();
        if (cable < 0) {
            place(type, proc, x - kBoxW / 2, y - 20);
            return;
        }
        const Cable c = model_.patch.cables[cable];
        const unsigned id = place(type, proc, x - kBoxW / 2, y - 39);
        const Node &n = *model_.patch.node(id);
        if (!model_.patch.inputs(n) || !Patch::outputs(n)) return;
        model_.patch.unplug(c);
        model_.patch.connect(c.from, c.out, id, 0);
        model_.patch.connect(id, 0, c.to, c.in);
    }
    void removeSelected() {
        const std::vector<unsigned> ids = chosenIds();
        if (ids.empty()) return;
        pushUndo();
        // a box in the middle of a line leaves the line joined
        for (unsigned id : ids) {
            const std::vector<Cable> before = model_.patch.feeding(id, 0);
            std::vector<Cable> after;
            for (const Cable &c : model_.patch.cables)
                if (c.from == id && c.out == 0) after.push_back(c);
            model_.patch.remove(id);
            for (const Cable &b : before)
                for (const Cable &c : after) model_.patch.connect(b.from, b.out, c.to, c.in);
        }
        select(0);
        host_.dirty();
    }
    void duplicate() {
        const std::vector<unsigned> ids = chosenIds();
        if (ids.empty()) return;
        pushUndo();
        std::map<unsigned, unsigned> now; // each box and its copy
        for (unsigned id : ids) {
            Node copy = *model_.patch.node(id);
            copy.link.id = now[id] = model_.freshId();
            copy.x += 24, copy.y += 24;
            model_.patch.nodes.push_back(copy);
        }
        const std::vector<Cable> cables = model_.patch.cables; // those between them are copied too
        for (const Cable &c : cables)
            if (now.count(c.from) && now.count(c.to)) model_.patch.connect(now[c.from], c.out, now[c.to], c.in);
        const std::vector<Mod> mods = model_.patch.mods; // a copy is modulated as its original is
        for (const Mod &m : mods)
            if (now.count(m.to)) model_.patch.modulate(now.count(m.from) ? now[m.from] : m.from, now[m.to], m.knob, m.amount);
        std::set<unsigned> made;
        for (auto &pair : now) made.insert(pair.second);
        choose(made);
        host_.dirty();
    }
    void bypass() {
        std::vector<Node *> boxes; // of several, all go off unless all are off already
        for (unsigned id : chosenIds())
            if (Node *n = model_.patch.node(id))
                if (n->type == nProcess) boxes.push_back(n);
        if (boxes.empty()) return;
        bool off = false;
        for (Node *n : boxes) off = off || !n->link.bypass;
        pushUndo();
        for (Node *n : boxes) n->link.bypass = off;
        host_.dirty();
    }
    void renderTo(unsigned id) {
        model_.renderPatch(id);
    }

    // ---- patches as files, and favourites ----

    bool askPatchFile(wchar_t *file, bool save) {
        OPENFILENAMEW o = {};
        o.lStructSize = sizeof(o);
        o.hwndOwner = patchWin_;
        o.lpstrFilter = L"CDP patch\0*.cdppatch\0";
        o.lpstrFile = file;
        o.nMaxFile = MAX_PATH;
        o.lpstrDefExt = L"cdppatch";
        const std::wstring here = patchFolder();
        if (!here.empty()) o.lpstrInitialDir = here.c_str();
        o.Flags = OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        return save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
    }
    static std::string nameOf(const std::wstring &file) {
        std::wstring n = file.substr(file.find_last_of(L"\\/") + 1);
        return narrow(n.substr(0, n.rfind(L'.')));
    }
    void savePatch(bool as) {
        std::wstring to = patchFile_;
        if (as || to.empty()) {
            wchar_t file[MAX_PATH] = L"";
            wcsncpy(file, wide(model_.patchName).c_str(), MAX_PATH - 16);
            if (!askPatchFile(file, true)) return;
            to = file;
        }
        const std::string text = writePatch(model_.patch);
        FILE *f = _wfopen(to.c_str(), L"wb");
        const bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
        if (f) fclose(f);
        if (!ok) return model_.say("Could not write that file.");
        patchFile_ = to, model_.patchName = nameOf(to);
        model_.say("Saved the patch. The sounds are not in the file, only the modules.");
    }

  public:
    bool loadPatch(const std::wstring &file) {
        FILE *f = _wfopen(file.c_str(), L"rb");
        if (!f) return false;
        std::string text(2000000, 0);
        text.resize(fread(&text[0], 1, text.size(), f));
        fclose(f);
        Patch made;
        if (!readPatch(text, made, [this] { return model_.freshId(); })) {
            model_.say("That is not a patch this can read.");
            return false;
        }
        pushUndo();
        model_.patch = std::move(made);
        patchFile_ = file, model_.patchName = nameOf(file);
        sel_ = 0, many_.clear(), needFit_ = true;
        host_.dirty();
        return true;
    }

  private:
    static std::wstring ownFolder() {
        wchar_t docs[MAX_PATH] = L"";
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs))) return L"";
        std::wstring folder = std::wstring(docs) + L"\\Spaghetti CDP";
        CreateDirectoryW(folder.c_str(), NULL);
        return folder;
    }
    static std::wstring patchFolder() {
        const std::wstring own = ownFolder();
        if (own.empty()) return L"";
        CreateDirectoryW((own + L"\\Patches").c_str(), NULL);
        return own + L"\\Patches";
    }

  public:
    // the patches in a folder, by name
    static std::vector<std::wstring> patchesIn(const std::wstring &folder) {
        std::vector<std::wstring> found;
        WIN32_FIND_DATAW d;
        const HANDLE h = folder.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW((folder + L"\\*.cdppatch").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) return found;
        do {
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) found.push_back(folder + L"\\" + d.cFileName);
        } while (FindNextFileW(h, &d) && found.size() < 200);
        FindClose(h);
        std::sort(found.begin(), found.end(), [](const std::wstring &a, const std::wstring &b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
        return found;
    }

  private:
  public: // the test opens it
    bool patchList_ = false; // the saved patches, dropped down under the name
    RECT patchNameBox_{}, patchListRect_{};
    std::vector<std::wstring> patchFiles_;

  private:
    int patchScroll_ = 0;
    void openPatchList() {
        patchList_ = !patchList_;
        if (!patchList_) return;
        patchFiles_ = patchesIn(patchFolder());
        for (const std::wstring &f : patchesIn(ownFolder())) patchFiles_.push_back(f); // saved beside it
        patchScroll_ = 0;
    }
    // drawn over everything, and clicked before anything it covers
    void patchList(Gdiplus::Graphics &g, int width, int height) {
        patchListRect_ = RECT{};
        if (!patchList_) return;
        const int count = (int)patchFiles_.size(), rows = std::max(1, std::min(count, (height - 120) / 24));
        patchScroll_ = std::max(0, std::min(count - rows, patchScroll_));
        int w = std::max<int>(220, patchNameBox_.right - patchNameBox_.left);
        for (const std::wstring &f : patchFiles_) w = std::max(w, std::min(360, textWidth(g, wide(nameOf(f)), 12) + 28));
        const int x = std::max(4, std::min<int>(patchNameBox_.left, width - w - 8)), y = patchNameBox_.bottom + 2;
        patchListRect_ = RECT{x, y, x + w, y + rows * 24 + 8};
        Gdiplus::SolidBrush back(theme::color(theme::bg2));
        Gdiplus::Pen around(theme::color(theme::edge), 2.f);
        g.FillRectangle(&back, x, y, w, rows * 24 + 8);
        g.DrawRectangle(&around, x, y, w, rows * 24 + 8);
        const size_t before = hits_.size();
        if (!count) text(g, L"No saved patches yet", x + 8, y + 4, w - 16, 24, 12, dim());
        for (int i = 0; i < std::min(rows, count); i++) {
            const std::wstring file = patchFiles_[patchScroll_ + i];
            button(g, x + 4, y + 4 + i * 24, w - 8, 22, wide(nameOf(file)), false, [this, file] {
                patchList_ = false;
                if (loadPatch(file)) model_.say("Loaded " + model_.patchName + ". Undo brings back the one before.");
                else model_.say("That patch could not be opened.");
            });
        }
        Hit rest; // between the rows: nothing, and nothing under it either
        rest.r = patchListRect_;
        rest.click = [] {};
        hits_.push_back(rest);
        std::rotate(hits_.begin(), hits_.begin() + before, hits_.end());
    }

    void loadFavourites() {
        FILE *f = _wfopen((ownFolder() + L"\\favourites.txt").c_str(), L"rb");
        if (!f) return;
        char line[200];
        while (fgets(line, sizeof(line), f)) {
            std::string s = line;
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            if (procByKey(s) >= 0) favourites_.push_back(procByKey(s));
        }
        fclose(f);
    }
    void toggleFavourite(int proc) {
        auto at = std::find(favourites_.begin(), favourites_.end(), proc);
        if (at == favourites_.end()) favourites_.push_back(proc), model_.say(std::string(procs()[proc].name) + " added to the favourites.");
        else favourites_.erase(at), model_.say(std::string(procs()[proc].name) + " taken out of the favourites.");
        if (!patchWin_) return; // a test leaves the person's list alone
        if (FILE *f = _wfopen((ownFolder() + L"\\favourites.txt").c_str(), L"wb")) {
            for (int i : favourites_) fprintf(f, "%s\n", procKey(i).c_str());
            fclose(f);
        }
    }

    // ---- drawing ----

    // ---- the Output module's meter and volume fader, right of its picture ----

  public:
    std::function<bool(const std::wstring &, double &)> askNumber; // the tests answer in place of the box
    int travel_ = 0;                                              // of a slow drag, not yet a whole step
    void chooseBoxes(const std::set<unsigned> &ids) { choose(ids); }
    bool knobPoint(int knob, POINT &p, unsigned node = 0) const { // where a module's knob is on the right, for the tests
        for (const Hit &h : patchHits_)
            if (h.knob == knob && h.node == node) return p = POINT{(h.r.left + h.r.right) / 2, (h.r.top + h.r.bottom) / 2}, true;
        return false;
    }
    // the test drags the fader
    static const int kMeterX = kBoxW - 46, kFaderX = kBoxW - 17;
    POINT faderPoint(const Node &n, float up) const { // up: 0 at its foot, 1 at its top
        return toScreen(n.x + kFaderX, n.y + 30 + (baseHeight(n) - 52) * (1 - up));
    }

  private:
    static int pictureW(const Node &n) { return n.type == nOutput ? kBoxW - 66 : kBoxW - 24; }

    void levelStrip(Gdiplus::Graphics &g, int x, int y, int h) {
        const int top = y + 30, high = h - 52;
        Gdiplus::SolidBrush well(panel()), track(theme::color(theme::knobtrack)), fill(theme::color(theme::slider)), handle(ink()), unity(dim());
        g.FillRectangle(&well, x + kMeterX, top, 7, high);
        g.FillRectangle(&well, x + kMeterX + 9, top, 7, high);
        const float at = std::min(1.f, std::max(0.f, model_.level / 1.5f));
        const int up = (int)(at * high);
        g.FillRectangle(&track, x + kFaderX - 2, top, 4, high);
        g.FillRectangle(&fill, x + kFaderX - 2, top + high - up, 4, up);
        g.FillRectangle(&unity, x + kFaderX - 7, top + high - (int)(high / 1.5f), 4, 1); // where the sound is left as it is
        g.FillRectangle(&handle, x + kFaderX - 7, top + high - up - 3, 14, 6);
        wchar_t s[16];
        swprintf(s, 16, L"%.2f", (double)model_.level);
        text(g, s, x + kBoxW - 44, y + h - 19, 40, 16, 10, dim(), true);
    }

    // drawn over the still picture while something plays: how loud it is just now
    void paintLevels(Gdiplus::Graphics &g, int slot, float at) {
        using namespace Gdiplus;
        for (const Node &n : model_.patch.nodes) {
            if (n.type != nOutput || !(slot == kOut || (slot == kHear && model_.heard.load() == n.link.id))) continue;
            const auto made = model_.sound(slot);
            if (!made || made->ch.empty()) continue;
            const size_t from = (size_t)(at * made->frames()), to = std::min(made->frames(), from + (size_t)(made->rate * 0.05));
            const int high = baseHeight(n) - 52;
            for (int side = 0; side < 2; side++) {
                const auto &c = made->ch[std::min((size_t)side, made->ch.size() - 1)];
                float peak = 0;
                for (size_t i = from; i < to; i++) peak = std::max(peak, std::fabs((float)c[i]));
                peak *= model_.level;
                if (peak <= 0) continue;
                // 48 dB from the bottom to full scale at the top
                const float part = std::min(1.f, std::max(0.f, 1.f + 20.f * std::log10(peak) / 48.f));
                const float left = n.x + kMeterX + side * 9;
                const POINT a = toScreen(left, n.y + 30 + high * (1 - part)), b = toScreen(left + 7, n.y + 30 + high);
                if (a.x < canvas_.left || b.x > canvas_.right || a.y < canvas_.top || b.y > canvas_.bottom) continue;
                SolidBrush bar(theme::color(peak >= 1.f ? theme::play : theme::accent)); // the other colour: clipping
                g.FillRectangle(&bar, (INT)a.x, (INT)a.y, (INT)(b.x - a.x), (INT)(b.y - a.y));
            }
        }
    }

    void box(Gdiplus::Graphics &g, const Node &n, std::map<unsigned, uint64_t> &memo) {
        using namespace Gdiplus;
        const int x = (int)n.x, y = (int)n.y, h = baseHeight(n), full = boxHeight(n);
        if (isModulator(n.type)) return modBox(g, n);
        const bool off = n.type == nProcess && n.link.bypass;
        SolidBrush body(theme::color(theme::body));
        g.FillRectangle(&body, x, y, kBoxW, full);
        const Color head = n.type == nSoundA || n.type == nSoundB || n.type == nOutput ? theme::color(theme::iohead)
                           : n.type == nMix || n.type == nJoin || n.type == nSplit       ? theme::color(theme::mixhead)
                           : n.type == nNote                                              ? theme::color(theme::notehead)
                                                                                          : theme::color(theme::head);
        SolidBrush top(head);
        g.FillRectangle(&top, x, y, kBoxW, 24);
        Pen edge(isChosen(n.link.id) ? accent() : theme::color(theme::edge), isChosen(n.link.id) ? 2.f : 1.f);
        if (off) edge.SetDashStyle(DashStyleDash);
        g.DrawRectangle(&edge, x, y, kBoxW, full);
        static const wchar_t *const names[] = {L"", L"Sound A", L"Sound B", L"Output", L"Mix", L"Join end to end", L"Split channels", L"Note", L"", L""};
        const Proc *proc = n.type == nProcess ? &procs()[n.link.proc] : nullptr;
        text(g, proc ? wide(titleOf(n.link)) : names[n.type], x + 6, y + 3, off ? kBoxW - 82 : kBoxW - 24, 18, 12, off ? dim() : ink());
        if (off) text(g, L"Bypassed", x + kBoxW - 74, y + 4, 54, 16, 11, dim()); // beside the grey dot
        if (n.type == nNote) {
            text(g, n.note.empty() ? L"Type on the right." : wide(n.note), x + 6, y + 28, kBoxW - 12, h - 32, 11, ink(), false, true);
            return;
        }
        const Model::BoxState state = model_.state(n.link.id, memo);
        SolidBrush dot(off ? theme::color(theme::off) : state == Model::boxDone ? accent()
                       : state == Model::boxWorking ? theme::color(theme::working) : theme::color(theme::play));
        bool plugged = false; // the dot is hollow until sound can get to the module (or, making its own, leave it)
        for (const Cable &c : model_.patch.cables)
            plugged = plugged || (model_.patch.inputs(n) ? c.to == n.link.id : c.from == n.link.id);
        if (plugged || off) g.FillEllipse(&dot, x + kBoxW - 17, y + 7, 10, 10);
        else {
            Pen hollow(&dot, 1.6f);
            g.DrawEllipse(&hollow, x + kBoxW - 16, y + 8, 8, 8);
        }
        if (n.type == nMix) {
            for (int k = 0; k < model_.patch.inputs(n); k++) {
                const int row = y + 30 + 22 * k;
                text(g, L"in " + std::to_wstring(k + 1), x + 8, row, 38, 18, 11, dim());
                SolidBrush track(theme::color(theme::knobtrack)), fill(theme::color(theme::slider)), knob(ink());
                const int wide_ = kBoxW - 66;
                g.FillRectangle(&track, x + 52, row + 7, wide_, 5);
                g.FillRectangle(&fill, x + 52, row + 7, (int)(wide_ * n.gains[k]), 5);
                g.FillEllipse(&knob, x + 47 + (int)(wide_ * n.gains[k]), row + 4, 10, 10);
            }
            text(g, L"level of each input", x + 8, y + h - 18, kBoxW - 16, 16, 10, dim());
        } else {
            const auto made = off ? nullptr : model_.madeBy(n.link.id); // bypassed: it makes nothing, and shows none
            waveform(g, x + 12, y + 30, pictureW(n), h - 52, made);
            if (n.type == nOutput) levelStrip(g, x, y, h);
            std::wstring foot;
            if (off) foot = L""; // it says so at the top
            else if (state == Model::boxWorking) foot = renderingText(n.link.id);
            else if (n.type == nSoundA || n.type == nSoundB) foot = made ? wide(model_.label(n.type == nSoundA ? kA : kB)) : L"empty";
            else if (state == Model::boxStale) foot = made ? L"changed: needs render" : L"needs render";
            if (made && state != Model::boxStale) {
                wchar_t s[48];
                swprintf(s, 48, L"%.2f s  ", made->seconds());
                foot = s + foot;
            }
            text(g, foot, x + 6, y + h - 19, kBoxW - 70, 16, 10, dim());
            int envelopes = 0;
            for (const Curve &c : n.link.curves) envelopes += !c.empty();
            if (!movable(n.link.id).empty()) { // the button for the module's envelopes
                SolidBrush badge(envelopes ? accent() : theme::color(theme::badge));
                g.FillRectangle(&badge, x + kBoxW - 64, y + h - 19, 40, 15);
                text(g, envelopes ? L"ENV " + std::to_wstring(envelopes) : std::wstring(L"ENV"), x + kBoxW - 64, y + h - 20, 40, 17, 10,
                     envelopes ? theme::color(theme::onaccent) : ink(), true);
            }
            if (n.type == nProcess && n.link.proc == vstProc()) {
                const bool none = n.link.vst.file.empty();
                SolidBrush badge(none ? accent() : theme::color(theme::badge));
                g.FillRectangle(&badge, x + kBoxW - 64, y + h - 19, 40, 15);
                text(g, none ? L"PICK" : L"OPEN", x + kBoxW - 64, y + h - 20, 40, 17, 10, none ? theme::color(theme::onaccent) : ink(), true);
            }
            const std::vector<int> still = n.folded ? std::vector<int>() : plainKnobs(n);
            for (size_t i = 0; i < still.size(); i++) { // a drawn setting shows only its envelope, below
                const int k = still[i];
                const Param q = knobParam(n.link, k);
                const bool rows = model_.patch.hasModulators();
                const int kx = x + (rows ? 8 : 6 + (int)(i % 2) * 84), ky = y + h + (int)(rows ? i : i / 2) * kKnobRow,
                          kw = rows ? kBoxW - 16 : 80;
                SolidBrush back(panel()), fill(theme::color(theme::sel));
                g.FillRectangle(&back, kx, ky, kw, 33);
                const Mod *mod = model_.patch.modOn(n.link.id, k);
                if (mod) { // how far it swings, and a tick where it is set
                    const float v = n.link.knobs[k], lo = std::max(0.f, v - mod->amount / 2), hi = std::min(1.f, v + mod->amount / 2);
                    SolidBrush swing(theme::color(theme::mod)), tick(ink());
                    g.FillRectangle(&swing, kx + (int)(lo * kw), ky + 28, (int)((hi - lo) * kw), 5);
                    g.FillRectangle(&tick, kx + (int)(v * (kw - 2)), ky + 26, 2, 8);
                } else g.FillRectangle(&fill, kx, ky + 29, (int)(n.link.knobs[k] * kw), 4);
                if (rows && knobMoves(n.link, k)) diamond(g, x, ky + 16, mod != nullptr);
                text(g, wide(q.name), kx, ky + 1, kw, 13, 10, dim(), true);
                text(g, number(toPlain(q, n.link.knobs[k]), q), kx, ky + 13, kw, 16, 12, off ? dim() : ink(), true);
            }
            if (!n.folded && n.type == nProcess && extras(n.link)) {
                const int my = y + h + knobRows(n);
                SolidBrush plate(theme::color(theme::badge));
                g.FillRectangle(&plate, x + 6, my, kBoxW - 12, kMoreRow - 4);
                text(g, moreText(n.link), x + 6, my - 1, kBoxW - 12, kMoreRow - 2, 10, ink(), true);
            }
            if (n.folded && model_.patch.hasModulators())
                for (const Mod &mod : model_.patch.mods)
                    if (mod.to == n.link.id) {
                        diamond(g, x, y + h - 11, true);
                        break;
                    }
            if (proc && !n.link.knobs.empty()) { // right of ENV. down: open. right: closed
                SolidBrush plate(theme::color(theme::badge)), arrow(ink());
                g.FillRectangle(&plate, x + kBoxW - 21, y + h - 19, 17, 15);
                const float ax = x + kBoxW - 12.5f, ay = y + h - 11.5f;
                PointF open[] = {{ax - 4.5f, ay - 2.5f}, {ax + 4.5f, ay - 2.5f}, {ax, ay + 3.5f}};
                PointF shut[] = {{ax - 2.5f, ay - 4.5f}, {ax + 3.5f, ay}, {ax - 2.5f, ay + 4.5f}};
                g.FillPolygon(&arrow, n.folded ? shut : open, 3);
            }
            const std::vector<int> drawn = drawnKnobs(n);
            for (size_t i = 0; i < drawn.size(); i++) { // the drawn lines themselves, under the box
                const int top = y + h + knobsHeight(n) + (int)i * kStrip, gx = x + 12, gy = top + 14, gw = kBoxW - 24, gh = kStrip - 18;
                text(g, wide(knobParam(n.link, drawn[i]).name), x + 8, top, kBoxW - 16, 13, 10, dim());
                SolidBrush back(panel()), dot(accent());
                g.FillRectangle(&back, gx, gy - 1, gw, gh + 3);
                std::vector<PointF> at;
                for (const Point &p : straight(n.link.curves[drawn[i]])) at.push_back(PointF(gx + p.t * gw, gy + gh - p.v * gh));
                Pen line(off ? dim() : accent(), 1.5f);
                if (at.size() > 1) g.DrawLines(&line, at.data(), (INT)at.size());
            }
        }
        // sockets: a green ring where sound goes in, a red one where it comes out, in every theme
        SolidBrush hole(theme::color(theme::well));
        const Color grey = theme::color(theme::off); // both grey on a bypassed module, as its dot is
        Pen into(off ? grey : Color(255, 79, 190, 112), 2.4f), from(off ? grey : Color(255, 224, 82, 82), 2.4f);
        for (int out = 0; out < 2; out++) {
            const int count = out ? Patch::outputs(n) : model_.patch.inputs(n);
            for (int k = 0; k < count; k++) {
                long px, py;
                portAt(n, k, out != 0, px, py);
                const float big = grownBy(n.link.id, k, out != 0), r = 6 + 4 * big; // under a dragged cable
                Pen *ring = out ? &from : &into;
                Color colour;
                ring->GetColor(&colour);
                SolidBrush glow(Color((BYTE)(90 * big), colour.GetR(), colour.GetG(), colour.GetB()));
                g.FillEllipse(&hole, px - r, py - r, 2 * r, 2 * r);
                if (big > 0) g.FillEllipse(&glow, px - r, py - r, 2 * r, 2 * r);
                g.DrawEllipse(ring, px - r, py - r, 2 * r, 2 * r);
                if (count > 1 && (n.type == nProcess || n.type == nSplit))
                    text(g, out ? (k ? L"R" : L"L") : (k ? L"B" : L"A"), (int)px + (out ? -18 : 9), (int)py - 8, 12, 16, 11, accent());
            }
        }
    }

    void cableShape(Gdiplus::Graphics &g, Gdiplus::Pen &pen, float x1, float y1, float x2, float y2) {
        const float k = std::max(40.f, std::fabs(x2 - x1) / 2);
        g.DrawBezier(&pen, x1, y1, x1 + k, y1, x2 - k, y2, x2, y2);
    }

    void paintPatchStill(Gdiplus::Graphics &g, int width, int height) {
        using namespace Gdiplus;
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(theme::color(theme::bg2));
        prune();
        if (!model_.patch.node(sel_)) sel_ = 0;
        canvas_ = RECT{kSideW, capTop() + capHeight(), std::max(kSideW + 100, width - (sideShut_ ? kShutW : kInspectorW)), std::max(capTop() + capHeight() + 100, height - kBottomH)};
        if (needFit_) needFit_ = false, fit();
        hits_.swap(patchHits_); // the buttons made while drawing belong to this window
        hits_.clear();
        registering_ = true;
        canvasPicture(g);
        registering_ = false;
        topBar(g, width);
        sounds(g);
        captureBox(g);
        browser(g, height);
        inspector(g, width, height);
        transport(g, width, height);
        patchList(g, width, height);
        hits_.swap(patchHits_);
        if (search_) MoveWindow(search_, 10, kTopH + 6, kSideW - 20, 22, TRUE);
    }

    // A and B over the canvas, as the slot view has them
    void sounds(Gdiplus::Graphics &g) {
        const int half = (canvas_.right - canvas_.left) / 2, y = kTopH;
        if (soundsShut_) { // a thin bar that brings them back
            const int x = canvas_.left + 8, w = canvas_.right - canvas_.left - 16;
            Gdiplus::Pen around(theme::color(theme::edge), 2.f);
            g.DrawRectangle(&around, x - 5, y + 2, w + 10, kShutBox - 3);
            std::wstring names = L"Sounds";
            if (model_.sound(kA)) names += L"   A  " + wide(model_.label(kA));
            if (model_.sound(kB)) names += L"   B  " + wide(model_.label(kB));
            text(g, names, x, y + 4, w - 66, 18, 12, dim());
            button(g, x + w - 56, y + 4, 56, 18, L"Show", false, [this] { shutSounds(false); });
            return;
        }
        for (int slot : {kA, kB}) {
            const int x = canvas_.left + slot * half + 8, w = half - 14;
            const auto s = model_.sound(slot);
            std::wstring info = slot == kA ? L"A" : L"B";
            if (s) {
                wchar_t more[64];
                swprintf(more, 64, L"   %.2f s, %ls", s->seconds(), s->ch.size() > 1 ? L"stereo" : L"mono");
                info += L"   " + wide(model_.label(slot)) + more;
            }
            Gdiplus::Pen around(theme::color(theme::edge), 2.f); // the title, the picture and its buttons
            g.DrawRectangle(&around, x - 5, y + 2, w + 10, 111);
            text(g, info, x, y + 3, w - (slot == kB ? 62 : 0), 18, 12, s ? ink() : dim());
            if (slot == kB) button(g, x + w - 56, y + 3, 56, 17, L"Hide", false, [this] { shutSounds(true); });
            cutPicture(g, x, y + 21, w, 62, slot);
            soundX_[slot] = x, soundW_[slot] = w;
            const int each = (w + 3) / 4;
            auto part = [&](int i, const wchar_t *label, bool lit, std::function<void()> click) {
                button(g, x + i * each, y + 87, each - 3, 22, label, lit, click);
            };
            part(0, L"Play", false, [this, slot] { model_.audition(slot); });
            part(1, L"Stop", false, [this] { model_.silence(); });
            part(2, L"Load...", false, [this, slot] {
                wchar_t file[MAX_PATH] = L"";
                if (askFile(file, false)) loadByUser(slot, file);
            });
            if (slot == kA) {
                const bool on = model_.recording();
                part(3, on ? L"Stop rec." : L"Record", on, [this, on] {
                    model_.record(!on);
                    if (on) host_.dirty();
                });
            } else {
                part(3, L"Clear", false, [this] { model_.put(kB, Sound(), ""), host_.dirty(); });
            }
        }
    }

    // ---- the capture, in a box of its own under A and B ----

    // A and B, and the capture under them, can each be folded to a thin bar
    static const int kShutBox = 26;
    int capTop() const { return kTopH + (soundsShut_ ? kShutBox : kSoundsH); }
    int capBoxHeight() const { return capShut_ ? kShutBox : kSoundsH - 3; } // open: as tall as A's and B's
    int capHeight() const { return capBoxHeight(); }
    static bool soundsShutSaved() {
        DWORD v = 0, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"SoundsShut", RRF_RT_REG_DWORD, NULL, &v, &size);
        return v != 0;
    }
    void shutSounds(bool shut) {
        soundsShut_ = shut, needFit_ = true;
        const DWORD v = shut;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"SoundsShut", REG_DWORD, &v, sizeof(v));
    }
    static bool capShutSaved() {
        DWORD v = 0, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"CaptureShut", RRF_RT_REG_DWORD, NULL, &v, &size);
        return v != 0;
    }
    void shutCapture(bool shut) {
        capShut_ = shut;
        const DWORD v = shut;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"CaptureShut", REG_DWORD, &v, sizeof(v));
    }
    static std::wstring minutes(double seconds) {
        wchar_t s[16];
        swprintf(s, 16, L"%d:%02d", (int)seconds / 60, (int)seconds % 60);
        return s;
    }
    void captureBox(Gdiplus::Graphics &g) {
        using namespace Gdiplus;
        const int x = canvas_.left + 8, w = canvas_.right - canvas_.left - 16, y = capTop();
        capWave_ = RECT{};
        const double rate = model_.capRate();
        unsigned long long from = model_.capStart(), to = model_.capTotal();
        if (drag_ == dragCap) from = capView0_, to = capView1_; // held still while a part is being picked
        capView0_ = from, capView1_ = to;
        Pen around(theme::color(theme::edge), 2.f);
        g.DrawRectangle(&around, x - 5, y, w + 10, capBoxHeight() - 3);
        std::wstring title = L"Capture   " + minutes((to - from) / rate) + L" of " + minutes(Model::kCapSeconds);
        if (model_.capPaused) title += L"   paused";
        const bool picked = capB_ > capA_ && capB_ > from;
        if (picked) {
            wchar_t s[48];
            swprintf(s, 48, L"   %.2f s picked", (capB_ - std::max(capA_, from)) / rate);
            title += s;
        }
        text(g, title, x, y + 3, w - 66, 18, 12, to ? ink() : dim());
        button(g, x + w - 56, y + 3, 56, 18, capShut_ ? L"Show" : L"Hide", false, [this] { shutCapture(!capShut_); });
        if (capShut_) return;
        const int wy = y + 25, wh = capBoxHeight() - 58;
        SolidBrush back(panel()), wave(accent());
        g.FillRectangle(&back, x, wy, w, wh);
        capWave_ = RECT{x, wy, x + w, wy + wh};
        if (to > from) {
            const std::vector<float> at = model_.capPeaks(from, to, w); // left, then right
            bool stereo = false; // the same on both sides: one picture says it
            for (int i = 0; i < w && !stereo; i++) stereo = std::fabs(at[i] - at[w + i]) > 0.002f;
            const int lanes = stereo ? 2 : 1, tall = wh / lanes;
            for (int lane = 0; lane < lanes; lane++) {
                std::vector<RectF> bars(w);
                for (int i = 0; i < w; i++) {
                    const float half = at[lane * w + i] * (tall / 2 - (stereo ? 1 : 2));
                    bars[i] = RectF((REAL)(x + i), wy + lane * tall + tall / 2 - half - 0.5f, 1.f, 2 * half + 1);
                }
                g.FillRectangles(&wave, bars.data(), w);
            }
            if (picked) {
                const int a = capX(std::max(capA_, from)), b = std::max(a + 1, capX(capB_));
                SolidBrush wash(theme::color(theme::ink, 60)), mark(theme::color(theme::play));
                g.FillRectangle(&wash, a, wy, b - a, wh);
                g.FillRectangle(&mark, a, wy, 1, wh);
                g.FillRectangle(&mark, b - 1, wy, 1, wh);
            }
        } else {
            text(g, L"What you play is kept here: drag across it to pick a part, then drag that to a track.", x, wy, w, wh, 12, dim(), true);
        }
        const int each = (w + 3) / 6;
        auto part = [&](int i, const wchar_t *label, bool lit, std::function<void()> click) {
            button(g, x + i * each, wy + wh + 3, each - 3, 22, label, lit, click);
        };
        part(0, L"Play", false, [this] {
            if (takeCapture()) model_.audition(kCap);
        });
        part(1, L"Stop", false, [this] { model_.silence(); });
        part(2, L"Save WAV...", false, [this] {
            if (takeCapture()) save(kCap);
        });
        part(3, L"To Sound A", false, [this] {
            if (!takeCapture()) return;
            model_.put(kA, *model_.sound(kCap), "capture");
            model_.say("The captured part is now Sound A.");
            host_.dirty();
        });
        part(4, model_.capPaused ? L"Resume" : L"Pause", model_.capPaused, [this] { model_.capPaused = !model_.capPaused; });
        part(5, L"Clear", false, [this] {
            model_.silence();
            model_.capClear();
            capA_ = capB_ = 0;
        });
    }
    int capX(unsigned long long at) const {
        const int w = capWave_.right - capWave_.left;
        return capWave_.left + (capView1_ > capView0_ ? (int)((double)(at - capView0_) / (capView1_ - capView0_) * w) : 0);
    }
    unsigned long long capAt(int x) const {
        const int w = std::max<int>(1, capWave_.right - capWave_.left);
        const double share = std::min(1.0, std::max(0.0, (double)(x - capWave_.left) / w));
        return capView0_ + (unsigned long long)(share * (capView1_ - capView0_));
    }
    // the picked part, or all of it, becomes the sound that Play, Save and the drag work with
    bool takeCapture() {
        unsigned long long from = model_.capStart(), to = model_.capTotal();
        if (capB_ > capA_ && capB_ > from) from = std::max(from, capA_), to = capB_;
        Sound s = model_.capCut(from, to);
        if (s.empty()) return model_.say("Nothing has been captured yet: play something."), false;
        capPlayA_ = from, capPlayB_ = to;
        model_.put(kCap, std::move(s), "capture");
        return true;
    }

  public: // for the tests
    bool capturePoint(float share, POINT &p) const {
        if (capWave_.right <= capWave_.left) return false;
        p = POINT{capWave_.left + (int)(share * (capWave_.right - capWave_.left)), (capWave_.top + capWave_.bottom) / 2};
        return true;
    }
    double capturePicked() const { return capB_ > capA_ ? (capB_ - capA_) / model_.capRate() : 0; }
    bool captureTake() { return takeCapture(); }
    // from the timer: the picture grows as it records, a few times a second
    void captureTick(ULONGLONG now) {
        if (now - capSeen_ < 150 || capDrawn_ == model_.capTotal()) return; // shut, its seconds still count
        capSeen_ = now, capDrawn_ = model_.capTotal();
        repaintCapture();
    }
    void repaintCapture() {
        capStale_ = true;
        const RECT strip = {canvas_.left, capTop(), canvas_.right, capTop() + capBoxHeight()};
        if (patchWin_) InvalidateRect(patchWin_, &strip, FALSE);
    }

  private:
    bool capShut_ = capShutSaved(), capStale_ = false, soundsShut_ = soundsShutSaved();
    RECT capWave_ = {};
    unsigned long long capA_ = 0, capB_ = 0, capAnchor_ = 0, capView0_ = 0, capView1_ = 0, capPlayA_ = 0, capPlayB_ = 0, capDrawn_ = 0;
    ULONGLONG capSeen_ = 0;

    // where a box dragged from the list will land: its outline, and the cable it will go into
    void ghost(Gdiplus::Graphics &g) {
        using namespace Gdiplus;
        const bool dragged = std::abs(dragTo_.x - pressAt_.x) > 6 || std::abs(dragTo_.y - pressAt_.y) > 6;
        if (!dragged || !inCanvas(dragTo_.x, dragTo_.y)) return;
        const float wx = worldX(dragTo_.x), wy = worldY(dragTo_.y);
        const int cable = cableNear(wx, wy);
        Node n; // what dropBox would make
        n.type = dragType_;
        if (dragType_ == nProcess) n.link.proc = dragProc_;
        const float x = std::floor((wx - kBoxW / 2) / 4) * 4, y = std::floor((wy - (cable < 0 ? 20 : 39)) / 4) * 4;
        const int h = baseHeight(n);
        float x1, y1, x2, y2;
        if (cable >= 0 && model_.patch.inputs(n) && Patch::outputs(n) && cableEnds(model_.patch.cables[cable], x1, y1, x2, y2)) {
            Pen lit(accent(), 4);
            cableShape(g, lit, x1, y1, x2, y2);
        }
        SolidBrush wash(theme::color(theme::accent, 36));
        g.FillRectangle(&wash, x, y, (REAL)kBoxW, (REAL)h);
        Pen line(accent(), 1.5f);
        line.SetDashStyle(DashStyleDash);
        g.DrawRectangle(&line, x, y, (REAL)kBoxW, (REAL)h);
        g.DrawLine(&line, x, y + 24, x + kBoxW, y + 24);
        static const wchar_t *const names[] = {L"", L"Sound A", L"Sound B", L"Output", L"Mix", L"Join end to end", L"Split channels", L"Note", L"LFO", L"Step LFO"};
        text(g, dragType_ == nProcess ? wide(procs()[dragProc_].name) : std::wstring(names[dragType_]), (int)x + 6, (int)y + 3, kBoxW - 12, 18, 12,
             ink());
    }

    // Tidy and Fit, in the canvas's top right corner: drawn with the canvas, so that they stay
    // while it is redrawn under a drag, and pressed like any other button
    void cornerButtons(Gdiplus::Graphics &g) {
        const int y = canvas_.top + 8, fit_ = canvas_.right - 8 - 44, tidy_ = fit_ - 5 - 52;
        const size_t before = hits_.size();
        button(g, tidy_ - 5 - 66, y, 66, 24, L"Mutate", false, [this] { mutate(); });
        button(g, tidy_, y, 52, 24, L"Tidy", false, [this] { tidy(); });
        button(g, fit_, y, 44, 24, L"Fit", false, [this] { needFit_ = true; });
        if (!registering_) hits_.resize(before);
    }
    bool registering_ = false; // true while the whole window is drawn, when clicks are noted

    void canvasPicture(Gdiplus::Graphics &g) {
        using namespace Gdiplus;
        const int w = canvas_.right - canvas_.left, h = canvas_.bottom - canvas_.top;
        SolidBrush back(theme::color(theme::well)), grid(theme::color(theme::grid));
        g.FillRectangle(&back, (int)canvas_.left, (int)canvas_.top, w, h);
        const GraphicsState saved = g.Save();
        g.SetClip(Rect(canvas_.left, canvas_.top, w, h));
        const float step = 24 * zoom_;
        if (step >= 12) {
            std::vector<Rect> dots;
            for (float x = canvas_.left + std::fmod(panX_, step); x < canvas_.right; x += step)
                for (float y = canvas_.top + std::fmod(panY_, step); y < canvas_.bottom; y += step) dots.push_back(Rect((int)x, (int)y, 2, 2));
            g.SetSmoothingMode(SmoothingModeNone);
            if (!dots.empty()) g.FillRectangles(&grid, dots.data(), (int)dots.size());
            g.SetSmoothingMode(SmoothingModeAntiAlias);
        }
        g.TranslateTransform(canvas_.left + panX_, canvas_.top + panY_);
        g.ScaleTransform(zoom_, zoom_);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        // cables rest dimmed, those of the chosen module less so, and the one under the mouse is lit,
        // drawn last so that it can be followed across the others
        const int hot = hotCable();
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < (int)model_.patch.cables.size(); i++) {
                const Cable &c = model_.patch.cables[i];
                float x1, y1, x2, y2;
                if ((i == hot) != (pass == 1) || !cableEnds(c, x1, y1, x2, y2)) continue;
                const bool lit = isChosen(c.from) || isChosen(c.to);
                const Color colour = i == hot ? theme::color(theme::accent)
                                     : lit ? theme::color(theme::ink, 190) : theme::color(theme::cable, 140);
                Pen pen(colour, i == hot ? 3.6f : 2.4f);
                cableShape(g, pen, x1, y1, x2, y2);
            }
        std::map<unsigned, uint64_t> memo;
        modCables(g);
        for (const Node &n : model_.patch.nodes) box(g, n, memo);
        if (drag_ == dragCable) {
            if (const Node *n = model_.patch.node(cableFrom_)) {
                long x, y;
                portAt(*n, cableOut_, !cableBack_, x, y);
                Pen pen(accent(), 2);
                pen.SetDashStyle(DashStyleDash);
                const float mx = worldX(dragTo_.x), my = worldY(dragTo_.y);
                if (cableBack_) cableShape(g, pen, mx, my, (float)x, (float)y);
                else cableShape(g, pen, (float)x, (float)y, mx, my);
            }
        }
        if (drag_ == dragItem) ghost(g);
        g.Restore(saved);
        if (drag_ == dragBand) { // the frame being drawn
            const POINT from = toScreen(bandX_, bandY_);
            const int l = (int)std::max((long)canvas_.left, std::min(from.x, dragTo_.x)),
                      t = (int)std::max((long)canvas_.top, std::min(from.y, dragTo_.y)),
                      r = (int)std::min((long)canvas_.right - 1, std::max(from.x, dragTo_.x)),
                      b = (int)std::min((long)canvas_.bottom - 1, std::max(from.y, dragTo_.y));
            SolidBrush wash(theme::color(theme::accent, 36));
            Pen line(accent(), 1);
            g.FillRectangle(&wash, l, t, r - l, b - t);
            g.DrawRectangle(&line, l, t, r - l, b - t);
        }
        // the small map
        float l, t, r, b;
        bounds(l, t, r, b);
        const int mw = 150, mh = 100;
        map_ = RECT{canvas_.right - mw - 8, canvas_.bottom - mh - 8, canvas_.right - 8, canvas_.bottom - 8};
        const float vl = worldX(canvas_.left), vt = worldY(canvas_.top), vr = worldX(canvas_.right), vb = worldY(canvas_.bottom);
        l = std::min(l, vl), t = std::min(t, vt), r = std::max(r, vr), b = std::max(b, vb);
        mapScale_ = std::min(mw / (r - l), mh / (b - t)), mapLeft_ = l, mapTop_ = t;
        SolidBrush frame(theme::color(theme::frame, 230)), dot(theme::color(theme::dots)), chosen(accent());
        g.FillRectangle(&frame, (int)map_.left, (int)map_.top, mw, mh);
        for (const Node &n : model_.patch.nodes)
            g.FillRectangle(isChosen(n.link.id) ? &chosen : &dot, map_.left + (n.x - l) * mapScale_, map_.top + (n.y - t) * mapScale_,
                            std::max(3.f, kBoxW * mapScale_), std::max(3.f, boxHeight(n) * mapScale_));
        Pen view(dim(), 1);
        g.DrawRectangle(&view, map_.left + (vl - l) * mapScale_, map_.top + (vt - t) * mapScale_, (vr - vl) * mapScale_, (vb - vt) * mapScale_);
        wchar_t percent[16];
        swprintf(percent, 16, L"%.0f %%", zoom_ * 100);
        text(g, percent, map_.right - 60, map_.top - 18, 60, 16, 11, dim(), true);
        if (model_.patch.nodes.empty())
            text(g, L"Empty. Drag modules in from the left.", canvas_.left + 20, canvas_.top + 20, 400, 24, 13, dim());
        cornerButtons(g);
    }

    // the PDF that lies beside the CDP programs, in whatever reads PDFs here
    void openManual() {
        const std::wstring file = model_.programs + L"\\..\\Manual.pdf";
        if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) model_.say("Manual.pdf is not in the plugin's folder.");
        else ShellExecuteW(NULL, L"open", file.c_str(), NULL, NULL, SW_SHOWNORMAL);
    }

    // ---- problem reports ----

  public:
    // the zip itself; public for the test
    bool makeReport(const std::wstring &to, const std::wstring &words, bool sounds) {
        std::string t = "Spaghetti CDP problem report\r\n\r\nWhat went wrong:\r\n" + report::utf8(words) + "\r\n\r\n";
        SYSTEMTIME now;
        GetLocalTime(&now);
        char date[32];
        snprintf(date, sizeof(date), "%04d-%02d-%02d %02d:%02d", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);
        const std::string daw = host_.hostName();
        t += std::string("Made:     ") + date + "\r\nVersion:  " SPAGHETTI_VERSION "\r\nDAW:      " + (daw.empty() ? "unknown" : daw) +
             "\r\nSystem:   " + report::windowsVersion() + "\r\nAuto:     " + (auto_ ? "on" : "off") +
             "\r\nMax time: " + report::utf8(timeName(model_.maxTime)) + "\r\nTempo:    " + std::to_string(model_.tempo.load()) + "\r\n";
        for (int slot : {kA, kB, kOut}) {
            auto s = model_.sound(slot);
            t += slot == kA ? "Sound A:  " : slot == kB ? "Sound B:  " : "Output:   ";
            t += s ? std::to_string(s->seconds()) + " s, " + std::to_string(s->rate) + " Hz, " + std::to_string(s->ch.size()) + " channel(s)" : "empty";
            t += "\r\n";
        }
        t += "\r\nLast message: " + report::hideHome(model_.status()) + "\r\n\r\nRenders that failed since the plugin was opened:\r\n";
        const std::vector<std::string> failed = model_.troubles();
        for (const std::string &f : failed) t += report::hideHome(f) + "\r\n";
        if (failed.empty()) t += "none\r\n";
        report::Files files = {{"report.txt", t}, {"patch.cdppatch", report::shareablePatch(writePatch(model_.patch))}};
        if (sounds)
            for (int slot : {kA, kB})
                if (auto s = model_.sound(slot)) files.push_back({slot == kA ? "SoundA.wav" : "SoundB.wav", report::wavBytes(*s)});
        const std::string data = report::zip(files);
        FILE *f = _wfopen(to.c_str(), L"wb");
        const bool ok = f && fwrite(data.data(), 1, data.size(), f) == data.size();
        if (f) fclose(f);
        return ok;
    }

  private:
    void reportProblem() {
        const HWND from = patchWin_ ? patchWin_ : window_;
        const report::Asked a = report::ask(thisModule(), from);
        if (!a.save || !IsWindow(from)) return;
        wchar_t desk[MAX_PATH] = L"";
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) return model_.say("Cannot find the desktop.");
        SYSTEMTIME now;
        GetLocalTime(&now);
        wchar_t name[96];
        swprintf(name, 96, L"\\Spaghetti CDP report %04d-%02d-%02d %02d%02d%02d.zip", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
        const std::wstring to = std::wstring(desk) + name;
        if (!makeReport(to, a.words, a.sounds)) return model_.say("Could not write the report.");
        model_.say("The report is on your desktop. Send that file to whoever gave you the plugin.");
        ShellExecuteW(NULL, L"open", L"explorer.exe", (L"/select,\"" + to + L"\"").c_str(), NULL, SW_SHOWNORMAL);
    }

    void pickEditMode(int left, int bottom) { // the list drops from under its button
        // with Auto on nothing stops: the choice is only where the new render starts from
        const std::pair<int, const wchar_t *> modes[] = {{kEditPlays, L"Keep playing"},
            {kEditRestarts, auto_ ? L"Start the new render from the beginning" : L"Stop, then start again"},
            {kEditCarriesOn, auto_ ? L"Carry on into the new render" : L"Stop, then carry on from the same spot"},
            {kEditFromHere, auto_ ? L"Play the new render from the edit" : L"Stop, then play from the edit"}};
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, auto_ ? L"When you edit an envelope:" : L"While you edit an envelope:");
        for (const auto &m : modes) AppendMenuW(menu, MF_STRING | (editMode_ == m.first ? MF_CHECKED : 0), m.first + 1, m.second);
        POINT at = {left, bottom};
        const HWND owner = patchWin_ ? patchWin_ : window_;
        ClientToScreen(owner, &at);
        const int picked = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON, at.x, at.y, 0, owner, NULL);
        DestroyMenu(menu);
        if (picked) setEditMode(picked - 1);
    }

    // ---- render folder, max time, info, manual, theme, report ----

    static const int kToolsW = 146 + 196 + 122 + 52 + 64 + 130 + 5 * 5;
  public: // the test clicks Info, wherever it is
    bool toolsUp_ = true; // in the top row where it has room for them, else along the bottom
  private:
    void tools(Gdiplus::Graphics &g, int right, int y, int h) {
        int x = right;
        auto next = [&](const std::wstring &label, int w, bool lit, std::function<void()> click) {
            x -= w;
            button(g, x, y, w, h, label, lit, click);
            x -= 5;
        };
        next(L"Report a problem", 130, false, [this] { reportProblem(); });
        next(std::wstring(L"Theme: ") + theme::kThemes[theme::current()].name, 146, false, [this] { pickTheme(); });
        next(L"Manual", 64, false, [this] { openManual(); });
        next(L"Info", 52, info_, [this] { setInfo(!info_); });
        next(L"Max time: " + timeName(model_.maxTime), 122, false, [this] { pickMaxTime(); });
        next(folderLabel(), 196, false, [this] { pickFolder(); });
    }

    void topBar(Gdiplus::Graphics &g, int width) {
        const bool busy = showsStop();
        text(g, L"Spaghetti CDP", 12, 8, 200, 28, 17, accent());
        text(g, wide(SPAGHETTI_VERSION), 12 + textWidth(g, L"Spaghetti CDP", 17) + 4, 11, 60, 24, 12, dim());
        const bool narrow = width < 1260; // shorter words, so that the row fits the smallest window
        int x = kSideW;
        auto next = [&](const wchar_t *label, int w, bool lit, std::function<void()> click) {
            button(g, x, 9, w, 26, label, lit, click);
            x += w + 5;
        };
        next(L"New", 46, false, [this] {
            pushUndo();
            model_.patch = Patch(), sel_ = 0, many_.clear(), patchFile_.clear(), model_.patchName = "untitled";
            model_.addNode(nSoundA, -1, 20, 60);
            model_.addNode(nOutput, -1, 460, 60);
            needFit_ = true;
            host_.dirty();
        });
        next(L"Save", 48, false, [this] { savePatch(false); });
        next(narrow ? L"Save as" : L"Save as...", narrow ? 58 : 70, false, [this] { savePatch(true); });
        next(narrow ? L"Load" : L"Load...", narrow ? 46 : 56, false, [this] {
            wchar_t file[MAX_PATH] = L"";
            if (askPatchFile(file, false)) loadPatch(file);
        });
        importBox_ = RECT{};
        if (host_.inReaper()) { // beside Load: it loads a sound too, and a box says from where
            const int w = narrow ? 58 : 136;
            importBox_ = RECT{x, 9, x + w, 35};
            next(narrow ? L"Import" : L"Import selected item", w, false, [this] { pickImport(); });
        }
        x += narrow ? 0 : 8;
        next(busy ? L"Stop" : L"Render", narrow ? 56 : 80, !busy, [this, busy] {
            if (busy) model_.stopRender(), model_.say("Stopped.");
            else model_.renderPatch();
        });
        next(L"Auto", 44, auto_, [this] { setAutoRender(!auto_); });
        // what the sound does while an envelope is being drawn; lit when it is not the usual
        const int modeAt = x;
        next(L"Play mode \u25be", narrow ? 78 : 90, editMode_ != kEditRestarts, [this, modeAt] { pickEditMode(modeAt, 36); });
        const bool loop = model_.loop; // everything that is played: A, B, the result, a module, notes
        next(L"Loop", narrow ? 40 : 52, loop, [this, loop] { setSetting(kLoop, loop ? 0.f : 1.f); });
        next(L"Hear module", narrow ? 76 : 90, false, [this] {
            if (model_.patch.node(sel_)) renderTo(sel_);
            else model_.say("Choose a module first.");
        });
        x += narrow ? 0 : 8;
        next(L"Undo", narrow ? 42 : 52, false, [this] { undo(); });
        next(L"Redo", narrow ? 42 : 52, false, [this] { redo(); });
        tempoBox_ = RECT{};
        if (host_.ownTempo()) { // click to type, or drag or roll it up and down
            const int bx = x;
            wchar_t bpm[24];
            swprintf(bpm, 24, L"%g BPM", model_.tempo.load());
            button(g, bx, 9, 80, 26, bpm, false, [] {});
            hits_.pop_back(); // drawn as a button, but it is dragged
            tempoBox_ = RECT{bx, 9, bx + 80, 35};
            Hit hit;
            hit.r = tempoBox_;
            hit.slide = [this](int, int y) {
                tempoDrag_ = true;
                if (std::abs(y - pressAt_.y) <= 4 && !tempoMoved_) return;
                tempoMoved_ = true;
                // one BPM at a time, however far the mouse got since it was last heard from
                if (std::abs(tempoAnchor_ - y) < 6) return;
                const int by = y < tempoAnchor_ ? 1 : -1;
                tempoAnchor_ = y;
                // no quicker than the eye can follow: what a fast drag covers in between is dropped
                const DWORD now = GetTickCount();
                if (tempoStep_ && now - tempoStep_ < 45) return;
                tempoStep_ = now;
                host_.setTempo(std::min(400.0, std::max(20.0, std::round(model_.tempo.load()) + by)));
            };
            hits_.push_back(hit);
            x += 85;
        }
        x += narrow ? 0 : 8;
        update::start(SPAGHETTI_VERSION);
        const std::string newer = update::newer();
        updateShown_ = !newer.empty();
        // the update button is shorter where the row is full, so that the tools stay up for longer
        const int room = width - 8 - kToolsW - x;
        toolsUp_ = room >= 50 + (updateShown_ ? 72 + 8 : 0); // with room left for the patch's name
        const bool small = narrow || (toolsUp_ && room < 50 + 136 + 8);
        const int news = updateShown_ ? (small ? 72 : 136) : 0;
        int upTo = toolsUp_ ? width - 8 - kToolsW : width - 8;
        updateBox_ = RECT{};
        if (news && upTo - x >= news + 8) { // at the right end, before the tools
            upTo -= news + 5;
            updateBox_ = RECT{upTo, 9, upTo + news, 35};
            button(g, upTo, 9, news, 26, small ? L"Update" : L"New update ready", true, [this, newer] {
                model_.say("Spaghetti CDP " + newer + " is out: its download page is opening.");
                ShellExecuteW(NULL, L"open", update::kPage, NULL, NULL, SW_SHOWNORMAL);
            });
        }
        { // the patch's name, which drops down the saved ones: wide, in the middle of what is left
            const int room = upTo - x - 16;
            const int w = std::min(420, room);
            const std::wstring name = wide(model_.patchName) + L"  \u25be";
            patchNameBox_ = RECT{};
            if (w >= 50) {
                x += 8 + (room - w) / 2;
                patchNameBox_ = RECT{x, 9, x + w, 35};
                next(name.c_str(), w, false, [this] { openPatchList(); });
            }
        }
        if (toolsUp_) tools(g, width - 8, 9, 26);
    }

    void item(Gdiplus::Graphics &g, int x, int y, int w, const std::wstring &label, int proc, int type) {
        const bool lit = proc >= 0 ? proc == markProc_ : type == markBox_;
        Gdiplus::SolidBrush b(lit ? accent() : panel());
        g.FillRectangle(&b, x, y, w, 21);
        const bool favourite = proc >= 0 && std::find(favourites_.begin(), favourites_.end(), proc) != favourites_.end();
        text(g, label, x + 5, y, w - (favourite ? 20 : 8), 21, 11.5f, lit ? theme::color(theme::onaccent) : ink());
        if (favourite) { // a star, to be seen while scrolling by
            Gdiplus::PointF star[10];
            for (int i = 0; i < 10; i++) { // its points and the corners between them, from the top round
                const float a = i * 3.14159265f / 5, r = i % 2 ? 2.4f : 5.5f;
                star[i] = Gdiplus::PointF(x + w - 10 + r * std::sin(a), y + 11 - r * std::cos(a));
            }
            Gdiplus::SolidBrush fill(lit ? theme::color(theme::onaccent) : accent());
            g.FillPolygon(&fill, star, 10);
        }
        Hit hit;
        hit.r = RECT{x, y, x + w, y + 21};
        hit.proc = proc;
        hit.box = proc < 0 ? type : -1;
        hits_.push_back(hit);
    }

    void browser(Gdiplus::Graphics &g, int height) {
        static const char *const groups[] = {"Waveset", "Extend", "Grain",    "Edit",       "Envelope", "Level",
                                             "Filter",  "Pitch",  "Spectral", "Spec pitch", "Formants", "Spec mix",
                                             "Cross",   "Voice",  "Space",    "Texture",    "Synth",    "Favourites"};
        int y = kTopH + 34;
        for (int i = 0; i < 18; i++) {
            const char *name = groups[i];
            button(g, 8 + (i % 3) * 73, y + (i / 3) * 23, 71, 21, wide(name), find_.empty() && patchGroup_ == name, [this, name] {
                patchGroup_ = name, listScroll_ = 0, find_.clear();
                if (search_) SetWindowTextW(search_, L"");
            });
        }
        y += 6 * 23 + 4;
        const std::vector<int> in = listed();
        static const struct {
            const wchar_t *name;
            int type;
        } boxes[] = {{L"Sound A", nSoundA}, {L"Sound B", nSoundB}, {L"Output", nOutput}, {L"Mix", nMix},
                     {L"Join", nJoin},       {L"Split", nSplit},     {L"Note", nNote},
                     {L"LFO", nLfo},         {L"Step LFO", nStepLfo}, {L"VST3 effect", nProcess}};
        const int foot = height - kBottomH + 113; // level with the Output panel's frame
        const int boxesAt = foot - 5 * 23 - 24;
        Gdiplus::Pen around(theme::color(theme::edge), 2.f); // search, groups, processes and modules
        g.DrawRectangle(&around, 3, kTopH + 2, kSideW - 7, foot - kTopH - 2);
        const int rows = std::max(1, (boxesAt - y - 22) / 23);
        listScroll_ = std::max(0, std::min(((int)in.size() - rows) * 23, listScroll_)); // in pixels
        std::wstring head = find_.empty() ? wide(patchGroup_) : L"Found";
        head += L": " + std::to_wstring(in.size()) + ((int)in.size() > rows ? L" (wheel)" : L"");
        text(g, head, 10, y, kSideW - 16, 18, 11, dim());
        y += 20;
        const int all = (int)in.size();
        const bool more = all > rows; // then a bar says so, and can be dragged
        listBar_ = listThumb_ = RECT{};
        if (more) scrollBar(g, y, rows, all);
        // the list moves by pixels: the rows at its top and bottom edge show in part
        const RECT view = {0, y, kSideW, y + rows * 23 - 2};
        g.SetClip(Gdiplus::Rect(0, view.top, kSideW, view.bottom - view.top));
        for (int i = listScroll_ / 23, at = y - listScroll_ % 23; i < all && at < view.bottom; i++, at += 23) {
            item(g, 8, at, kSideW - (more ? 28 : 16), wide(procs()[in[i]].name), in[i], nProcess);
            RECT &r = hits_.back().r; // only what is in sight can be clicked
            r.top = std::max(r.top, view.top), r.bottom = std::min(r.bottom, view.bottom);
        }
        g.ResetClip();
        if (in.empty() && find_.empty() && patchGroup_ == "Favourites")
            text(g, L"Right-click a process to add it here.", 10, y, kSideW - 16, 18, 11, dim());
        text(g, L"Modules (double-click or drag)", 10, boxesAt, kSideW - 16, 18, 11, dim());
        for (int i = 0; i < 10; i++)
            item(g, 8 + (i % 2) * 110, boxesAt + 20 + (i / 2) * 23, 108, boxes[i].name, boxes[i].type == nProcess ? vstProc() : -1,
                 boxes[i].type);
    }

    void scrollBar(Gdiplus::Graphics &g, int top, int rows, int all) {
        const int x = kSideW - 17, w = 9, tall = rows * 23 - 2;
        const int thumb = std::max(24, tall * rows / all), room = std::max(1, tall - thumb), last = (all - rows) * 23;
        const int at = top + (room * listScroll_ + last / 2) / last;
        listBar_ = RECT{x - 3, top, x + w + 3, top + tall}; // a little wider than it looks, to be easy to hit
        listThumb_ = RECT{x - 3, at, x + w + 3, at + thumb};
        Gdiplus::SolidBrush track(theme::color(theme::panel)), handle(accent());
        g.FillRectangle(&track, x, top, w, tall);
        g.FillRectangle(&handle, x, at, w, thumb);
        Hit hit;
        hit.r = listBar_;
        hit.slide = [this, top, room, last](int, int y) {
            const int to = std::max(0, std::min(room, y - listGrab_ - top));
            listScroll_ = (to * last + room / 2) / room;
        };
        hits_.push_back(hit);
    }

    std::vector<int> listed() const {
        std::vector<int> in;
        auto lower = [](std::string s) {
            for (char &c : s) c = (char)tolower((unsigned char)c);
            return s;
        };
        if (!find_.empty()) {
            const std::string want = lower(find_);
            for (size_t i = 0; i < procs().size(); i++) // names that start with it come first
                if (lower(procs()[i].name).compare(0, want.size(), want) == 0) in.push_back((int)i);
            for (size_t i = 0; i < procs().size(); i++) {
                const size_t at = lower(procs()[i].name).find(want);
                if (at != std::string::npos && at != 0) in.push_back((int)i);
            }
        } else if (patchGroup_ == "Favourites") {
            in = favourites_;
        } else {
            for (size_t i = 0; i < procs().size(); i++)
                if (patchGroup_ == procs()[i].group) in.push_back((int)i);
        }
        return in;
    }

    void inspector(Gdiplus::Graphics &g, int width, int height) {
        const int x = width - kInspectorW + 8, w = kInspectorW - 16;
        Node *n = model_.patch.node(sel_);
        // the arrow at the top folds this part away to the edge, and back
        button(g, width - 22, kTopH + 8, 20, 24, sideShut_ ? L"<" : L">", false, [this] { sideShut_ = !sideShut_; });
        if (note_) {
            const bool show = !sideShut_ && !preview_ && n && n->type == nNote;
            if (show) MoveWindow(note_, x, kTopH + 40, w, 160, TRUE);
            ShowWindow(note_, show ? SW_SHOW : SW_HIDE);
        }
        chosenBar_ = chosenThumb_ = RECT{};
        if (sideShut_) return;
        int y = kTopH + 8;
        if (preview_) return previewPanel(g, x, y, w, height);
        if (!many_.empty()) return chosenPanel(g, x, y, w, height);
        if (!n) {
            static const wchar_t *const help[] = {
                L"Double-click a process or module to add", L"it, or drag it onto the canvas, or onto", L"a cable to put it in between.", L"",
                L"Drag from a socket to a socket. Cables", L"into the same socket are added up.", L"Right-click a cable to cut it.", L"Drag empty space to choose several,", L"right-drag it to move around.",
                L"Wheel zooms. Double-click a module to", L"hear it. Double-click empty space,", L"then type, to add a module there.", L"",
                L"Del removes, Ctrl+D copies, B", L"(or the dot on a module) bypasses,", L"Ctrl+Z undoes, Space plays.",
                L"Dot: hollow: nothing plugged in.", L"Green: rendered. Amber: needs render.", L"Blue: rendering. Grey: bypassed."};
            text(g, L"Nothing chosen", x, y, w - 26, 26, 16, ink());
            for (const wchar_t *line : help) text(g, line, x, y += 19, w, 18, 12, dim());
            return;
        }
        if (isModulator(n->type)) return modPanel(g, *n, x, w, height);
        static const wchar_t *const names[] = {L"", L"Sound A", L"Sound B", L"Output", L"Mix", L"Join end to end", L"Split channels", L"Note"};
        const Proc *proc = n->type == nProcess ? &procs()[n->link.proc] : nullptr;
        text(g, proc ? wide(titleOf(n->link)) : names[n->type], x, y, w - 26, 26, 16, ink());
        y += 30;
        if (n->type == nNote) {
            y += 168;
        }
        const unsigned id = n->link.id;
        auto third = [&](int i, const wchar_t *label, bool lit, std::function<void()> click) {
            button(g, x + i * 96, y, 92, 24, label, lit, click);
        };
        if (proc) {
            text(g, proc->kind == Hosted ? std::wstring(n->link.vst.file.empty() ? L"No plugin chosen yet" : L"VST3 effect")
                        : wide(std::string(proc->group) + "  -  " + proc->program + (*proc->sub && !proc->cmd ? std::string(" ") + proc->sub : "")),
                 x, y - 8, w, 18, 11, dim());
            y += 14;
            third(0, L"Listen here", false, [this, id] { renderTo(id); });
            third(1, L"Bypass", n->link.bypass, [this] { bypass(); });
            third(2, L"Delete", false, [this] { removeSelected(); });
            y += 28;
            third(0, L"Random", false, [this] { randomiseBox(); });
            third(1, L"Again", false, [this, id] {
                model_.again(id);
                renderTo(id);
            });
            third(2, L"Copy", false, [this] { duplicate(); });
            if (!movable(id).empty()) {
                y += 28;
                envelopeButton(g, n->link, x, y, w, 24);
            }
            if (proc->kind == Hosted) {
                y += 28;
                pluginButtons(g, n->link, x, y, 140, 24, 144, 0);
                if (!n->link.vst.file.empty()) {
                    y += 28;
                    settingButtons(g, n->link, x, y, 140, 24, 144, 0);
                }
            }
            y += 34;
            int shown = 0;
            for (size_t k = 0; k < n->link.knobs.size(); k++) { // all of them: there is no More here
                knobAt(g, n->link, (int)k, x + shown % 3 * 96, y + shown / 3 * 46, 92);
                shown++;
            }
            if (proc->params.empty()) text(g, L"Nothing to set.", x, y, w, 20, 12, dim());
            y += (shown + 2) / 3 * 46 + 8;
        } else {
            if (n->type == nSoundA || n->type == nSoundB) {
                const int slot = n->type == nSoundA ? kA : kB;
                third(0, L"Load WAV...", false, [this, slot] {
                    wchar_t file[MAX_PATH] = L"";
                    if (askFile(file, false)) loadByUser(slot, file);
                });
                third(1, L"Play", false, [this, slot] { model_.audition(slot); });
                if (slot == kA) {
                    const bool on = model_.recording();
                    third(2, on ? L"Stop rec." : L"Record input", on, [this, on] { model_.record(!on); });
                } else {
                    third(2, L"Clear", false, [this] { model_.put(kB, Sound(), ""), host_.dirty(); });
                }
                y += 30;
            } else if (n->type != nNote) {
                third(0, L"Listen here", false, [this, id] { renderTo(id); });
            }
            if (n->type != nSoundA && n->type != nSoundB) {
                third(n->type == nNote ? 0 : 1, L"Delete", false, [this] { removeSelected(); });
                y += 30;
            } else {
                third(0, L"Delete module", false, [this] { removeSelected(); });
                y += 30;
            }
            static const wchar_t *const about[] = {L"", L"The first sound: a file or a recording.", L"The second sound.",
                L"What MIDI plays and you drag out.", L"Adds its inputs together.", L"Plays its inputs one after another.",
                L"Left and right as two mono sounds.", L""};
            text(g, about[n->type], x, y, w, 18, 11, dim());
            y += 24;
        }
        // what goes in and what comes out, if there is room
        auto picture = [&](const wchar_t *title, std::shared_ptr<const Sound> s) {
            if (y + 68 > height - kBottomH) return;
            text(g, title, x, y, w, 16, 11, dim());
            waveform(g, x, y + 18, w, 46, s);
            y += 70;
        };
        if (n->type == nProcess && procs()[n->link.proc].kind >= Table) wavePictures(g, *n, x, y, w, height);
        else if (model_.patch.inputs(*n) > 0) picture(L"Into this module", model_.intoBox(id));
        if (n->type == nSoundA || n->type == nSoundB) {
            text(g, L"Drag across the part to use", x, y, w, 16, 11, dim());
            cutPicture(g, x, y + 18, w, 72, n->type == nSoundA ? kA : kB);
        } else if (n->type != nNote) {
            picture(L"Out of this module", n->type == nProcess && n->link.bypass ? nullptr : model_.madeBy(id));
        }
    }

    // the Wavetable module: where in the sound the wave is cut, and the wave that loops
    void wavePictures(Gdiplus::Graphics &g, const Node &n, int x, int &y, int w, int height) {
        using namespace Gdiplus;
        const Proc &p = procs()[n.link.proc];
        auto value = [&](int k) { return toPlain(p.params[k], n.link.knobs[k]); };
        // one input's picture, with where it is cut marked: at a place, or over a stretch
        auto source = [&](const wchar_t *title, int in, double from, double to) {
            if (y + 68 > height - kBottomH) return;
            const auto into = model_.intoBox(n.link.id, in);
            text(g, title, x, y, w, 16, 11, dim());
            waveform(g, x, y + 18, w, 46, into);
            if (into && into->frames()) {
                const int left = x + (int)(std::min(from, to) * (w - 3)), wide_ = std::max(3, (int)(std::fabs(to - from) * w));
                SolidBrush mark(theme::color(theme::working, 90));
                g.FillRectangle(&mark, std::min(left, x + w - wide_), y + 18, wide_, 46);
            }
            y += 70;
        };
        if (p.kind == TableTwo) {
            source(L"Cut from A", 0, value(1), value(1));
            source(L"Cut from B", 1, value(2), value(2));
        } else if (p.kind == Steps) source(L"The stretch the steps are cut from", 0, value(9), value(10));
        else source(L"Cut from the sound going in", 0, value(1), value(1));
        const auto made = n.link.bypass ? nullptr : model_.madeBy(n.link.id);
        if (y + 68 > height - kBottomH) return;
        if (p.kind == Steps) { // notes rather than one wave: show what was made
            text(g, L"Out of this module", x, y, w, 16, 11, dim());
            waveform(g, x, y + 18, w, 46, made);
            y += 70;
            return;
        }
        text(g, p.kind == TableTwo ? L"The wave at the start" : L"The wave that loops", x, y, w, 16, 11, dim());
        SolidBrush back(panel());
        g.FillRectangle(&back, x, y + 18, w, 46);
        if (made && made->frames()) { // three turns of what was made, from just past its fade in
            const int note = p.kind == TableTwo ? 7 : 4;
            const double hz = 440 * std::pow(2.0, (value(note) + value(note + 1) / 100 - 69) / 12);
            const size_t from = made->rate / 200, count = (size_t)(3 * made->rate / hz);
            if (count > 1 && from + count < made->frames()) {
                std::vector<PointF> line;
                for (int i = 0; i < w; i++) {
                    const float s = std::max(-1.f, std::min(1.f, made->ch[0][from + (size_t)i * count / w]));
                    line.push_back(PointF((REAL)(x + i), y + 41 - 21 * s));
                }
                Pen pen(accent(), 1.5f);
                g.DrawLines(&pen, line.data(), (INT)line.size());
            }
        }
        y += 70;
    }

    // several modules chosen: the settings of every process among them, each in its own frame
    void chosenPanel(Gdiplus::Graphics &g, int x, int y, int w, int height) {
        using namespace Gdiplus;
        wchar_t title[48];
        swprintf(title, 48, L"%d modules chosen", (int)many_.size());
        text(g, title, x, y, w - 26, 26, 16, ink());
        const int quarter = (w - 12) / 4;
        auto top = [&](int i, const wchar_t *label, std::function<void()> click) {
            button(g, x + i * (quarter + 4), y + 34, quarter, 24, label, false, click);
        };
        std::vector<const Node *> with; // those with something to set, as they lie on the canvas
        for (const Node &n : model_.patch.nodes)
            if (many_.count(n.link.id) && n.type == nProcess && !n.link.knobs.empty()) with.push_back(&n);
        std::stable_sort(with.begin(), with.end(), [](const Node *a, const Node *b) { return a->x != b->x ? a->x < b->x : a->y < b->y; });
        top(0, L"Random", [this] { randomiseBox(); });
        top(1, L"Bypass", [this] { bypass(); });
        top(2, L"Copy", [this] { duplicate(); });
        top(3, L"Delete", [this] { removeSelected(); });
        y += 66;
        const int bottom = height - kBottomH - 4, view = std::max(46, bottom - y);
        auto tall = [](const Node &n) { return 28 + ((int)n.link.knobs.size() + 2) / 3 * 46 + 2; };
        int all = -6;
        for (const Node *n : with) all += tall(*n) + 6;
        chosenScroll_ = std::max(0, std::min(chosenScroll_, all - view));
        const bool bar = all > view;
        const int wide_ = bar ? w - 12 : w, each = (wide_ - 16) / 3;
        if (with.empty()) {
            text(g, L"Nothing to set in these.", x, y, w, 18, 12, dim());
            return;
        }
        const GraphicsState saved = g.Save();
        g.SetClip(Rect(x - 2, y, w + 4, view), CombineModeIntersect);
        const size_t first = hits_.size();
        int at = y - chosenScroll_;
        for (const Node *n : with) {
            const int h = tall(*n);
            if (at + h > y && at < y + view) {
                const unsigned id = n->link.id;
                Pen around(n->link.bypass ? theme::color(theme::edge) : theme::color(theme::accent, 150), 1.5f);
                g.DrawRectangle(&around, x, at, wide_ - 1, h - 1);
                text(g, wide(titleOf(n->link)) + (n->link.bypass ? L"  (bypassed)" : L""), x + 6, at + 4, wide_ - 72, 20, 13, ink());
                button(g, x + wide_ - 64, at + 4, 60, 20, L"Random", false, [this, id] { randomise(id); });
                const size_t before = hits_.size();
                for (size_t k = 0; k < n->link.knobs.size(); k++)
                    knobAt(g, n->link, (int)k, x + 4 + (int)k % 3 * (each + 4), at + 28 + (int)k / 3 * 46, each);
                for (size_t i = before; i < hits_.size(); i++) hits_[i].node = id;
            }
            at += h + 6;
        }
        g.Restore(saved);
        for (size_t i = first; i < hits_.size(); i++) // nothing answers where it is scrolled out of sight
            hits_[i].r.top = std::max<LONG>(hits_[i].r.top, y), hits_[i].r.bottom = std::min<LONG>(hits_[i].r.bottom, y + view);
        if (!bar) return;
        const int bx = x + w - 8, thumb = std::max(24, view * view / all), room = std::max(1, view - thumb), last = all - view;
        const int ty = y + (room * chosenScroll_ + last / 2) / last;
        chosenBar_ = RECT{bx - 3, y, bx + 11, y + view};
        chosenThumb_ = RECT{bx - 3, ty, bx + 11, ty + thumb};
        SolidBrush track(theme::color(theme::panel)), handle(accent());
        g.FillRectangle(&track, bx, y, 8, view);
        g.FillRectangle(&handle, bx, ty, 8, thumb);
        Hit hit;
        hit.r = chosenBar_;
        hit.slide = [this, y, room, last](int, int my) {
            const int to = std::max(0, std::min(room, my - listGrab_ - y));
            chosenScroll_ = (to * last + room / 2) / room;
        };
        hits_.push_back(hit);
    }

    // what a single click in the list shows: the module, its settings and which of them can move
    void previewPanel(Gdiplus::Graphics &g, int x, int y, int w, int height) {
        using namespace Gdiplus;
        const int tip = markProc_ >= 0 ? markProc_ : -2 - markBox_;
        const Proc *proc = tip >= 0 ? &procs()[tip] : nullptr;
        text(g, tipTitle(tip), x, y, w - 26, 26, 16, ink());
        text(g, proc ? wide(proc->group) : std::wstring(L"Module"), x, y + 24, w, 18, 11, dim());
        y += 46;
        const std::wstring about = tipText(tip);
        FontFamily family(L"Segoe UI");
        Font font(&family, 12, FontStyleRegular, UnitPixel);
        RectF need;
        StringFormat plain; // our own: the shared GenericDefault() is freed with GDI+ when the last window closes, and crashes the next one
        g.MeasureString(about.c_str(), -1, &font, RectF(0, 0, (REAL)w, 400), &plain, &need);
        SolidBrush words(ink());
        g.DrawString(about.c_str(), -1, &font, RectF((REAL)x, (REAL)y, (REAL)w, need.Height + 4), &plain, &words);
        y += (int)need.Height + 14;
        if (!proc) return;
        if (proc->params.empty()) {
            text(g, L"Nothing to set.", x, y, w, 18, 12, dim());
            return;
        }
        text(g, L"Settings", x, y, w, 18, 11, dim());
        y += 22;
        int moving = 0;
        const int bottom = height - kBottomH - 62;
        for (size_t k = 0; k < proc->params.size(); k++) {
            const Param &q = proc->params[k];
            const bool moves = knobMoves(tip, (int)k);
            moving += moves;
            if (y + 20 > bottom) {
                if (k + 1 == proc->params.size() || y + 4 <= bottom) text(g, L"...", x, y, w, 16, 12, dim());
                y += 18;
                for (size_t rest = k + 1; rest < proc->params.size(); rest++) moving += knobMoves(tip, (int)rest);
                break;
            }
            SolidBrush back(panel());
            g.FillRectangle(&back, x, y, w, 19);
            if (moves) diamond(g, x + 9, y + 9, true);
            text(g, wide(q.name), x + 20, y, 130, 19, 12, ink());
            const std::wstring range = q.scale == Choice ? std::to_wstring(q.choices.size()) + L" choices"
                                                         : number(q.low, q) + L" to " + number(q.high, q);
            text(g, range, x + 150, y, w - 152, 19, 11, dim());
            y += 21;
        }
        y += 8;
        if (proc->kind == Hosted) {
            diamond(g, x + 9, y + 9, true);
            text(g, L"Add up to 8 of the plugin's own settings;", x + 20, y, w - 20, 18, 12, ink());
            text(g, L"LFOs and envelopes can move those.", x + 20, y + 17, w - 20, 18, 12, ink());
        } else if (moving) {
            diamond(g, x + 9, y + 9, true);
            text(g, std::to_wstring(moving) + (moving == 1 ? L" setting" : L" settings") + L" can be moved by an", x + 20, y, w - 20, 18, 12, ink());
            text(g, L"LFO or a drawn envelope.", x + 20, y + 17, w - 20, 18, 12, ink());
        } else {
            text(g, L"No setting here can be moved by an", x, y, w, 18, 12, dim());
            text(g, L"LFO or a drawn envelope.", x, y + 17, w, 18, 12, dim());
        }
    }

    // the settings of the chosen module, or of all the chosen ones, thrown anew: one step to undo
    void randomiseBox() { randomise(chosenIds()); }
    void randomise(unsigned id) { randomise(std::vector<unsigned>{id}); }
    void randomise(const std::vector<unsigned> &ids) {
        std::uniform_real_distribution<float> d(0.f, 1.f);
        bool kept = false;
        for (unsigned id : ids) {
            Node *n = model_.patch.node(id);
            if (!n || n->type != nProcess || n->link.knobs.empty()) continue;
            if (!kept) pushUndo(), kept = true;
            n = model_.patch.node(id);
            for (size_t k = 0; k < n->link.knobs.size(); k++) {
                const Param q = knobParam(n->link, (int)k);
                if (q.extra) continue; // the optional ones stay as they are
                n->link.knobs[k] = (float)toNorm(q, toPlain(q, d(random_)));
            }
        }
        if (kept) host_.dirty();
    }

    void transport(Gdiplus::Graphics &g, int width, int height) {
        // laid out and framed as A and B are: title, picture, a row of buttons
        const int y = height - kBottomH;
        const auto out = model_.sound(kOut);
        std::wstring info = L"Output";
        if (out) {
            wchar_t more[96];
            swprintf(more, 96, L"   %.2f s, %ls   ", out->seconds(), out->ch.size() > 1 ? L"stereo" : L"mono");
            info += more + wide(model_.label(kOut));
        }
        Gdiplus::Pen around(theme::color(theme::edge), 2.f);
        const int edge = canvas_.left + 3, across = canvas_.right - 1 - edge; // from A's left side to B's right
        g.DrawRectangle(&around, edge, y + 2, across, 111);
        const int left = edge + 5, inner = across - 10;
        const int right = 250, wave_ = std::max(100, inner - right - 8); // level, attack and release stand to the right
        text(g, info, left, y + 3, wave_, 18, 12, out ? ink() : dim());
        if (out) text(g, L"drag the sound to a track", left + inner - 170, y + 3, 170, 18, 11, accent());
        waveform(g, left, y + 21, wave_, 62, out);
        waveX_ = left, waveY_ = y + 21, waveW_ = wave_;
        if (out) {
            Hit drag;
            drag.r = RECT{left, y + 21, left + wave_, y + 83};
            drag.drag = kOut;
            hits_.push_back(drag);
        }
        const int each = (inner + 3) / 5;
        const bool tight = each < 100; // shorter words in a narrow window
        auto part = [&](int i, const wchar_t *label, bool lit, std::function<void()> click) {
            button(g, left + i * each, y + 87, each - 3, 22, label, lit, click);
        };
        part(0, L"Play", false, [this] { model_.audition(kOut); });
        part(1, L"Stop", false, [this] { model_.silence(); });
        part(2, tight ? L"Save..." : L"Save WAV...", false, [this] { save(kOut); });
        part(3, tight ? L"Clear" : L"Clear render", false, [this] {
            model_.clearRender();
            autoDone_ = autoSeen_ = 0; // with Auto on, it is rendered afresh at once
            host_.dirty();
        });
        part(4, tight ? L"To Sound A" : L"Send to Sound A", false, [this] {
            if (auto r = model_.sound(kOut)) {
                model_.put(kA, *r, model_.label(kOut));
                model_.say("The output is now Sound A.");
                host_.dirty();
            } else {
                model_.say("There is no output to send yet: press Render first (Listen here makes none).");
            }
        });
        const int x = left + inner - right, by = y + 31;
        wchar_t s[32];
        swprintf(s, 32, L"%.2f", (double)model_.level);
        bar(g, x, by, 82, L"level", s, settingNorm(kLevel), -1, kLevel);
        swprintf(s, 32, L"%.3f", (double)model_.attack); // how notes start and end
        bar(g, x + 86, by, 80, L"attack s", s, settingNorm(kAttack), -1, kAttack);
        swprintf(s, 32, L"%.3f", (double)model_.release);
        bar(g, x + 170, by, 80, L"release s", s, settingNorm(kRelease), -1, kRelease);
        if (!toolsUp_) tools(g, width - 8, height - 29, 22);
        text(g, wide(model_.status()), 10, height - 36, toolsUp_ ? width - 20 : width - 24 - kToolsW, 32, 12, model_.rendering() ? accent() : ink(), false, true);
    }

    // the moving line: under the canvas over the output, and over every box that is part of what
    // is playing (as far through each as through the whole, as the envelopes have it)
    void paintPatchHead(HDC dc) {
        using namespace Gdiplus;
        int slot;
        const float at = model_.playing(slot);
        if (at < 0) return;
        Graphics g(dc);
        if (patchList_) g.ExcludeClip(Rect(patchListRect_.left, patchListRect_.top, patchListRect_.right - patchListRect_.left,
                                           patchListRect_.bottom - patchListRect_.top));
        paintLevels(g, slot, at);
        Pen now(theme::color(theme::play), 2);
        if (slot == kOut) {
            const int x = waveX_ + (int)(at * waveW_);
            g.DrawLine(&now, x, waveY_, x, waveY_ + 62);
        }
        if ((slot == kA || slot == kB) && !soundsShut_) { // over its picture at the top, within the markers
            const float on = model_.cutFrom(slot) + at * (model_.cutTo(slot) - model_.cutFrom(slot));
            const int x = soundX_[slot] + (int)(on * soundW_[slot]);
            g.DrawLine(&now, x, kTopH + 21, x, kTopH + 83);
        }
        if (slot == kCap && !capShut_) { // the piece of the capture that is playing
            const int x = capX(capPlayA_ + (unsigned long long)(at * (capPlayB_ - capPlayA_)));
            if (x >= capWave_.left && x < capWave_.right) g.DrawLine(&now, x, (int)capWave_.top, x, (int)capWave_.bottom);
        }
        // the box that is heard: the one listened to, or an Output
        unsigned end = 0;
        if (slot == kHear) end = model_.heard.load();
        if (slot == kOut)
            for (const Node &n : model_.patch.nodes)
                if (n.type == nOutput && (!end || n.link.id == model_.heard.load())) end = n.link.id;
        for (const Node &n : model_.patch.nodes) {
            const bool its = slot == kA || slot == kB ? n.type == (slot == kA ? nSoundA : nSoundB)
                                                      : end && model_.patch.reaches(n.link.id, end);
            if (!its || n.type == nMix || n.type == nNote || (n.type == nProcess && n.link.bypass)) continue;
            const float wx = n.x + 12 + at * pictureW(n);
            const POINT a = toScreen(wx, n.y + 30), b = toScreen(wx, n.y + baseHeight(n) - 22);
            if (a.x > canvas_.left && a.x < canvas_.right && a.y >= canvas_.top && b.y <= canvas_.bottom) g.DrawLine(&now, (int)a.x, (int)a.y, (int)b.x, (int)b.y);
            for (size_t i = 0; i < drawnKnobs(n).size(); i++) { // and across its envelopes
                const int top = baseHeight(n) + knobsHeight(n) + (int)i * kStrip;
                const POINT c = toScreen(wx, n.y + top + 13), d = toScreen(wx, n.y + top + 36);
                if (c.x > canvas_.left && c.x < canvas_.right && c.y >= canvas_.top && d.y <= canvas_.bottom) g.DrawLine(&now, (int)c.x, (int)c.y, (int)d.x, (int)d.y);
            }
        }
    }

    // ---- the window itself ----

    HWND makeEdit(const wchar_t *text_, bool many, int id) {
        HWND e = CreateWindowExW(0, L"EDIT", text_,
                                 WS_CHILD | WS_BORDER | (many ? ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN : ES_AUTOHSCROLL | WS_VISIBLE),
                                 0, 0, 10, 10, patchWin_, (HMENU)(INT_PTR)id, thisModule(), NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        SendMessageW(e, EM_SETLIMITTEXT, many ? 600 : 60, 0);
        if (!many) {
            SetWindowLongPtrW(e, GWLP_USERDATA, (LONG_PTR)this);
            editProc_ = (WNDPROC)SetWindowLongPtrW(e, GWLP_WNDPROC, (LONG_PTR)searchProc);
        }
        return e;
    }
    // Enter in the search box adds the first process found; Escape clears it
    static LRESULT CALLBACK searchProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        Editor *e = (Editor *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
        if (m == WM_KEYDOWN && wp == VK_RETURN) {
            const std::vector<int> in = e->listed();
            if (!e->find_.empty() && !in.empty()) {
                e->addBox(nProcess, in[0]);
                SetWindowTextW(w, L"");
                SetFocus(e->patchWin_);
                e->repaint();
            }
            return 0;
        }
        if (m == WM_KEYDOWN && wp == VK_ESCAPE) {
            SetWindowTextW(w, L"");
            e->placing_ = false;
            SetFocus(e->patchWin_);
            return 0;
        }
        if (m == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;
        return CallWindowProcW(e->editProc_, w, m, wp, lp);
    }

    void composePatch(HDC dc, int width, int height) {
        HDC mem = CreateCompatibleDC(dc), still = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, width, height);
        HGDIOBJ old = SelectObject(mem, bmp);
        if (!patchStill_ || stillW_ != width || stillH_ != height) {
            if (patchStill_) DeleteObject(patchStill_);
            BITMAPINFOHEADER head = {sizeof(head), width, -height, 1, 32, BI_RGB};
            patchStill_ = CreateDIBSection(dc, (BITMAPINFO *)&head, DIB_RGB_COLORS, &stillBits_, NULL, 0);
            stillW_ = width, stillH_ = height, patchStale_ = true;
        }
        if (!patchStill_) { // no memory: nothing to draw into
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            DeleteDC(still);
            return;
        }
        HGDIOBJ before = SelectObject(still, patchStill_);
        if (patchStale_ || canvasStale_ || listStale_ || soundsStale_ || inspectorStale_ || capStale_) {
            GdiFlush();
            Gdiplus::Bitmap on(width, height, width * 4, PixelFormat32bppPARGB, (BYTE *)stillBits_);
            Gdiplus::Graphics g(&on);
            if (patchStale_) {
                paintPatchStill(g, width, height);
                listStale_ = soundsStale_ = inspectorStale_ = capStale_ = false;
            } else if (listStale_) {
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::SolidBrush back(theme::color(theme::bg2));
                g.FillRectangle(&back, 0, kTopH, kSideW, height - kBottomH + 115 - kTopH);
                std::vector<Hit> kept = hits_; // the window's buttons are made again when the drag ends
                browser(g, height);
                hits_.swap(kept);
            }
            if (!patchStale_ && soundsStale_) {
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::SolidBrush back(theme::color(theme::bg2));
                g.FillRectangle(&back, (int)canvas_.left, kTopH, (int)(canvas_.right - canvas_.left), capTop() - kTopH);
                std::vector<Hit> kept = hits_;
                sounds(g);
                hits_.swap(kept);
            }
            if (!patchStale_ && capStale_) {
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::SolidBrush back(theme::color(theme::bg2));
                g.FillRectangle(&back, (int)canvas_.left, capTop(), (int)(canvas_.right - canvas_.left), capBoxHeight());
                std::vector<Hit> kept = hits_;
                captureBox(g);
                hits_.swap(kept);
            }
            if (!patchStale_ && inspectorStale_) {
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::SolidBrush back(theme::color(theme::bg2));
                g.FillRectangle(&back, (int)canvas_.right, kTopH, width - (int)canvas_.right, (int)canvas_.bottom - kTopH);
                std::vector<Hit> kept = hits_;
                inspector(g, width, height);
                hits_.swap(kept);
            }
            if (!patchStale_ && canvasStale_) { // only the boxes moved: the rest of the window is as it was
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                canvasPicture(g);
            }
            g.Flush(Gdiplus::FlushIntentionSync);
            patchStale_ = canvasStale_ = listStale_ = soundsStale_ = inspectorStale_ = capStale_ = false;
        }
        BitBlt(mem, 0, 0, width, height, still, 0, 0, SRCCOPY);
        SelectObject(still, before);
        paintPatchHead(mem);
        BitBlt(dc, 0, 0, width, height, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        DeleteDC(still);
    }

    static LRESULT CALLBACK patchProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) {
            Editor *made = (Editor *)((CREATESTRUCTW *)lp)->lpCreateParams;
            SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)made);
            made->patchWin_ = w;
        }
        Editor *e = (Editor *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (!e) return DefWindowProcW(w, m, wp, lp);
        const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        RECT size;
        GetClientRect(w, &size);
        switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            e->composePatch(dc, std::max(1L, size.right), std::max(1L, size.bottom));
            EndPaint(w, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_GETDLGCODE: return DLGC_WANTALLKEYS; // ask the host to leave the keys to us
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            e->hideTip();
            SetFocus(w);
            SetCapture(w);
            e->patchDown(x, y, m == WM_RBUTTONDOWN || m == WM_RBUTTONDBLCLK, m == WM_LBUTTONDBLCLK);
            if (e->patchWin_ == w) e->repaint(); // "Slot view" closes it
            return 0;
        case WM_TIMER:
            if (wp == kTipTimer) e->showTip(w);
            else if (wp == kGrowTimer) {
                if (!e->growTick()) KillTimer(w, kGrowTimer);
                e->repaintCanvas();
            }
            return 0;
        case WM_MOUSELEAVE:
            e->forgetTip();
            if (e->hoverCable(-1, -1)) e->repaintCanvas();
            return 0;
        case WM_MOUSEMOVE:
            e->hover(w, e->drag_ != dragNone || (wp & (MK_LBUTTON | MK_RBUTTON)) ? kNoTip : e->patchTipAt(x, y));
            if (e->drag_ == dragNone && e->hoverCable(x, y)) e->repaintCanvas();
            if (e->drag_ != dragNone) {
                e->patchMove(x, y, (wp & MK_SHIFT) != 0);
                e->aimCable();
                if (e->drag_ == dragList) e->repaintList(), UpdateWindow(w);
                else if (e->drag_ == dragMark) e->repaintSounds(), UpdateWindow(w);
                else if (e->drag_ == dragCap) e->repaintCapture(), UpdateWindow(w);
                else if (e->drag_ == dragKnob) e->repaintKnob(), UpdateWindow(w);
                else if (e->dragOnCanvas()) e->repaintCanvas();
                else e->repaint();
                if (e->tempoDrag_) UpdateWindow(w); // drawn now, or the next step overtakes it
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            e->patchUp(x, y);
            e->aimCable(); // the swollen socket settles back
            ReleaseCapture();
            e->letGo();
            e->repaint();
            return 0;
        case WM_CAPTURECHANGED:
            if (e->drag_ != dragNone) e->drag_ = dragNone, e->knob_ = e->setting_ = e->dragSlot_ = e->cutSlot_ = -1, e->aimCable();
            return 0;
        case WM_MOUSEWHEEL: {
            POINT p = {x, y};
            ScreenToClient(w, &p);
            e->forgetTip();
            e->patchWheel(p.x, p.y, GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA);
            if (e->inCanvas(p.x, p.y)) e->repaintCanvas();
            else e->repaint();
            return 0;
        }
        case WM_KEYDOWN:
            if (e->patchKey((int)wp, GetKeyState(VK_CONTROL) < 0)) e->repaint();
            return 0;
        case WM_COMMAND:
            if (HIWORD(wp) == EN_CHANGE) {
                wchar_t s[700] = L"";
                GetWindowTextW((HWND)lp, s, 700);
                if (LOWORD(wp) == 101) e->setSearch(s), e->repaint();
                if (LOWORD(wp) == 102) {
                    Node *n = e->model_.patch.node(e->sel_);
                    if (n && n->type == nNote && n->note != narrow(s)) n->note = narrow(s), e->host_.dirty(), e->repaint();
                }
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            static HBRUSH dark = NULL;
            static int made = -1; // the brush is made again when the scheme changes
            if (made != theme::current()) {
                if (dark) DeleteObject(dark);
                made = theme::current();
                dark = CreateSolidBrush(theme::ref(theme::panel));
            }
            SetTextColor((HDC)wp, theme::ref(theme::ink));
            SetBkColor((HDC)wp, theme::ref(theme::panel));
            return (LRESULT)dark;
        }
        case WM_DROPFILES: {
            HDROP drop = (HDROP)wp;
            wchar_t file[MAX_PATH] = L"";
            POINT at = {};
            DragQueryPoint(drop, &at);
            if (DragQueryFileW(drop, 0, file, MAX_PATH)) {
                const std::wstring f = file;
                if (f.size() > 9 && !_wcsicmp(f.c_str() + f.size() - 9, L".cdppatch")) {
                    e->loadPatch(f);
                } else {
                    int slot = kA;
                    if (at.y < e->canvas_.top && !e->soundsShut_ && at.x >= (e->canvas_.left + e->canvas_.right) / 2) slot = kB; // on B's panel
                    for (const Node &n : e->model_.patch.nodes)
                        if (n.type == nSoundB && e->worldX(at.x) >= n.x && e->worldX(at.x) <= n.x + kBoxW && e->worldY(at.y) >= n.y &&
                            e->worldY(at.y) <= n.y + 100)
                            slot = kB;
                    e->loadByUser(slot, f);
                }
            }
            DragFinish(drop);
            e->repaint();
            return 0;
        }
        case WM_CLOSE: e->closePatch(); e->redraw(); return 0;
        case WM_NCDESTROY: // the DAW's window took it along
            e->patchWin_ = e->search_ = e->note_ = NULL;
            break;
        }
        return DefWindowProcW(w, m, wp, lp);
    }

    static bool autoSaved() {
        DWORD v = 0, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Auto", RRF_RT_REG_DWORD, NULL, &v, &size);
        return v != 0;
    }
    unsigned autoTarget() const { // the Output with something plugged into it
        for (const Node &n : model_.patch.nodes)
            if (n.type == nOutput && model_.patch.into(n.link.id, 0)) return n.link.id;
        return 0;
    }
    uint64_t outputPrint() {
        const unsigned out = autoTarget();
        std::map<unsigned, uint64_t> memo;
        return out ? model_.fingerprint(model_.patch, out, memo) : 0;
    }
    static int maxTimeSaved() {
        DWORD v = 600, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"MaxTime", RRF_RT_REG_DWORD, NULL, &v, &size);
        return (int)std::min<DWORD>(v, 3600);
    }
    bool auto_ = autoSaved();
    uint64_t autoSeen_ = 0, autoDone_ = 0;
    DWORD autoSince_ = 0;

    HWND patchWin_ = NULL, search_ = NULL, note_ = NULL;
    WNDPROC editProc_ = nullptr;
    std::vector<Hit> patchHits_;
    HBITMAP patchStill_ = NULL;
    int stillW_ = 0, stillH_ = 0;
    void *stillBits_ = nullptr;
    bool patchStale_ = true, doubled_ = false, canvasStale_ = false, needFit_ = true, moved_ = false, placing_ = false, cableBack_ = false;
    unsigned hotFrom_ = 0, hotTo_ = 0; // the lit cable's two modules, 0 for none
    int hotOut_ = 0, hotIn_ = 0;
    bool listStale_ = false, soundsStale_ = false, inspectorStale_ = false;
    RECT canvas_ = {kSideW, kTopH, 900, 600}, map_ = {};
    SIZE patchSize_ = {};
    float zoom_ = 1, panX_ = 0, panY_ = 0, grabX_ = 0, grabY_ = 0, mapScale_ = 1, mapLeft_ = 0, mapTop_ = 0;
    int drag_ = dragNone, dragProc_ = -1, dragType_ = 0, gain_ = 0, cableOut_ = 0, listScroll_ = 0;
    int listGrab_ = 0; // where in the scroll bar's thumb it is held
    unsigned knobNode_ = 0; // the module whose knob is held
    int chosenScroll_ = 0;  // the settings of several chosen modules
    RECT chosenBar_ = {}, chosenThumb_ = {};
    int waveX_ = 0, waveY_ = 0, waveW_ = 1;
    int soundX_[2] = {}, soundW_[2] = {1, 1}; // the pictures of A and B at the top
    bool sideShut_ = false; // the panel on the right
    int markProc_ = -1, markBox_ = -1; // the entry last clicked in the list
    bool preview_ = false;             // the right panel describes it
    unsigned sel_ = 0, cableFrom_ = 0, held_ = 0;
    std::set<unsigned> many_; // the chosen boxes when there is more than one
    struct Start {
        unsigned id;
        float x, y;
    };
    std::vector<Start> starts_; // where they were when the drag began
    float bandX_ = 0, bandY_ = 0;
    POINT pressAt_ = {}, lastMouse_ = {}, dragTo_ = {}, placeAt_ = {};
    std::string find_, patchGroup_ = "Waveset";
    std::vector<Patch> undo_, redo_;
    std::vector<int> favourites_;
    std::wstring patchFile_;
