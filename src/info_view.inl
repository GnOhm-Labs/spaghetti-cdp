// The info cards: rest the pointer on a process in a list, a place in the chain or a box, and a
// little window says what it does. Included inside class Editor.

  public:
    // ---- public for the test ----

    static const int kNoTip = -1; // a process is its number, a kind of box is -2 - type
    static const int kImportTip = -100; // the one line under Reaper's Import button

    bool infoOn() const { return info_; }
    // the pick box: a list of the schemes, the one in use ticked
    void pickTheme() {
        const HWND owner = patchWin_ ? patchWin_ : window_;
        HMENU menu = CreatePopupMenu();
        for (int i = 0; i < theme::kCount; i++)
            AppendMenuW(menu, MF_STRING | (i == theme::current() ? MF_CHECKED : 0), (UINT_PTR)(i + 1), theme::kThemes[i].name);
        POINT at;
        GetCursorPos(&at);
        const int picked = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON, at.x, at.y, 0, owner, NULL);
        DestroyMenu(menu);
        if (picked) setTheme(picked - 1);
    }

    // other open copies of the plugin share the scheme: their timers notice it changed
    void setTheme(int i) {
        theme::choose(i);
        forgetTip();
        themeSeen_ = theme::current();
        repaint();
    }

    void setInfo(bool on) {
        info_ = on;
        const DWORD v = on;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Info", REG_DWORD, &v, sizeof(v));
        if (!on) hideTip();
        redraw();
        if (patchWin_) repaint();
    }

    int tipAt(int x, int y) const { // the slot view
        const POINT p = {x, y};
        for (const Hit &h : hits_)
            if (h.tip != kNoTip && PtInRect(&h.r, p)) return h.tip;
        return kNoTip;
    }

    int patchTipAt(int x, int y) { // the patch view: the lists on the left, and the boxes
        const POINT p = {x, y};
        if (PtInRect(&importBox_, p)) return kImportTip;
        for (const Hit &h : patchHits_) {
            if (h.proc < 0 && h.box < 0) continue;
            if (PtInRect(&h.r, p)) return h.proc >= 0 ? h.proc : -2 - h.box;
        }
        if (!inCanvas(x, y)) return kNoTip;
        const float wx = worldX(x), wy = worldY(y);
        for (size_t i = model_.patch.nodes.size(); i-- > 0;) { // the one on top first
            const Node &n = model_.patch.nodes[i];
            if (wx < n.x || wx > n.x + kBoxW || wy < n.y || wy > n.y + boxHeight(n)) continue;
            return n.type == nProcess ? n.link.proc : -2 - n.type;
        }
        return kNoTip;
    }

    static std::wstring tipTitle(int tip) {
        static const wchar_t *const boxes[] = {L"", L"Sound A", L"Sound B", L"Output", L"Mix", L"Join", L"Split", L"Note", L"LFO", L"Step LFO"};
        return tip >= 0 ? wide(procs()[tip].name) : std::wstring(boxes[-2 - tip]);
    }

    static std::wstring tipText(int tip) {
        static const wchar_t *const boxes[] = {
            L"",
            L"The first sound: the file or recording in A goes into the patch here.",
            L"The second sound, for processes that use two.",
            L"What arrives here is the result: Render makes it, and notes play it.",
            L"Adds its inputs together, each at its own level.",
            L"Plays its inputs one after another.",
            L"Sends the left and right channels out separately.",
            L"Your own words on the canvas. It does nothing to the sound.",
            L"Moves controls up and down as the sound goes. Drag from its diamond to a control's.",
            L"Moves controls in steps that you draw. Drag from its diamond to a control's."};
        if (tip < 0) return boxes[-2 - tip];
        std::wstring s = kAbout[tip].text;
        const Kind kind = procs()[tip].kind;
        if (kind == Cross || kind == Pair || kind == TableTwo) s += L"\nUses two sounds: A and B.";
        if (kind == Make) s += L"\nMakes its own sound, so nothing needs to go in.";
        return s;
    }

    // draws the card and returns how large it is
    SIZE paintTip(HDC dc, int tip) {
        using namespace Gdiplus;
        Graphics g(dc);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        if (tip == kImportTip) { // a small box with no more than that
            const SIZE size = {196, 28};
            SolidBrush back(panel());
            Pen edge(accent(), 1);
            g.FillRectangle(&back, 0, 0, size.cx, size.cy);
            g.DrawRectangle(&edge, 0, 0, size.cx - 1, size.cy - 1);
            text(g, L"Import sound from arranger", 10, 4, size.cx - 14, 20, 12.5f, ink());
            return size;
        }
        const std::wstring body = tipText(tip), under = tip >= 0 ? wide(procs()[tip].group) : std::wstring(L"Module");
        FontFamily family(L"Segoe UI");
        Font font(&family, 12.5f, FontStyleRegular, UnitPixel);
        RectF need;
        StringFormat plain; // our own: the shared GenericDefault() is freed with GDI+ when the last window closes, and crashes the next one
        g.MeasureString(body.c_str(), -1, &font, RectF(0, 0, kTipW - 20, 400), &plain, &need);
        const SIZE size = {kTipW, 52 + (int)need.Height + 8};
        SolidBrush back(panel()), words(ink());
        Pen edge(accent(), 1);
        g.FillRectangle(&back, 0, 0, size.cx, size.cy);
        g.DrawRectangle(&edge, 0, 0, size.cx - 1, size.cy - 1);
        text(g, tipTitle(tip), 10, 6, kTipW - 20, 22, 15, accent());
        text(g, under, 10, 28, kTipW - 20, 18, 11, dim());
        g.DrawString(body.c_str(), -1, &font, RectF(10, 50, (REAL)kTipW - 20, need.Height + 4), &plain, &words);
        return size;
    }

  private:
    static const int kTipW = 280, kTipTimer = 2;

    static bool infoSaved() { // on unless it was turned off
        DWORD v = 1, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Info", RRF_RT_REG_DWORD, NULL, &v, &size);
        return v != 0;
    }

    // the pointer moved over w and is now on this
    void hover(HWND w, int tip) {
        TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, w, 0};
        TrackMouseEvent(&leave);
        if (tip == tip_) return;
        hideTip();
        tip_ = tip;
        if (tip != kNoTip && info_) SetTimer(w, kTipTimer, 450, NULL);
    }

    void hideTip() {
        if (window_) KillTimer(window_, kTipTimer);
        if (patchWin_) KillTimer(patchWin_, kTipTimer);
        if (tipWin_) DestroyWindow(tipWin_);
        tipWin_ = NULL;
    }

    void forgetTip() { hideTip(), tip_ = kNoTip; }

    void showTip(HWND over) {
        KillTimer(over, kTipTimer);
        if (tip_ == kNoTip || !info_ || tipWin_) return;
        WNDCLASSW wc = {};
        wc.lpfnWndProc = tipProc;
        wc.hInstance = thisModule();
        wc.lpszClassName = L"CdpRenderInfo";
        RegisterClassW(&wc);
        HDC screen = GetDC(NULL), measure = CreateCompatibleDC(screen);
        const SIZE size = paintTip(measure, tip_);
        DeleteDC(measure);
        ReleaseDC(NULL, screen);
        POINT at;
        GetCursorPos(&at);
        MONITORINFO mon = {sizeof(mon)};
        GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &mon);
        int x = at.x + 16, y = at.y + 18;
        if (x + size.cx > mon.rcWork.right) x = at.x - size.cx - 8;
        if (y + size.cy > mon.rcWork.bottom) y = at.y - size.cy - 8;
        // never takes the focus or the mouse
        tipWin_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"",
                                  WS_POPUP, x, y, size.cx, size.cy, GetAncestor(window_, GA_ROOT), NULL, wc.hInstance, this);
        if (!tipWin_) return;
        SetLayeredWindowAttributes(tipWin_, 0, 255, LWA_ALPHA);
        ShowWindow(tipWin_, SW_SHOWNA);
    }

    static LRESULT CALLBACK tipProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        Editor *e = (Editor *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (e && m == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            if (e->tip_ != kNoTip) e->paintTip(dc, e->tip_);
            EndPaint(w, &ps);
            return 0;
        }
        if (e && m == WM_NCDESTROY && e->tipWin_ == w) e->tipWin_ = NULL;
        return DefWindowProcW(w, m, wp, lp);
    }

    bool info_ = infoSaved();
    int tip_ = kNoTip;
    RECT importBox_ = {}; // Reaper's Import button, when there is one
    HWND tipWin_ = NULL;
