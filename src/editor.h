// The editor window: plain Win32, drawn with GDI+.
#pragma once

#define SPAGHETTI_VERSION "0.1.8" // the one place it is written for the program; installer.nsi has its own
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <map>
#include <set>
#include <memory>
using std::max;
using std::min;
#include <gdiplus.h>

#include <functional>
#include <memory>
#include <random>

#include "mutate_list.h"
#include "update.h"
#include "public.sdk/source/common/pluginview.h"
#include "model.h"
#include "report.h"
#include "info.h"
#include "theme.h"

namespace cdp {

const int kWidth = 1100, kHeight = 742;

// what the window tells the host about
struct Host {
    virtual void settingChanged(int id, float plain) = 0;
    virtual void dirty() = 0;
    // where the DAW keeps this project's media, or nothing where it cannot be asked or the project is unsaved
    virtual std::wstring projectFolder() { return L""; }
    // the DAW's own name, for a problem report
    virtual std::string hostName() { return ""; }
    // REAPER only: the sound of the item selected in the arrange view, or why there is none
    virtual bool inReaper() { return false; }
    // the standalone program only: there is no DAW to take the tempo from, so the window has a box for it
    virtual bool ownTempo() { return false; }
    virtual void setTempo(double) {}  // takes effect at once, and may come many times a second
    virtual void tempoSettled() {}    // the change is over: save it, show it elsewhere
    virtual void askTempo() {} // a box to type it in; opens after the call returns
    virtual bool selectedItem(Sound &, std::string &, std::string &why) {
        why = "Only REAPER can hand over its selected item.";
        return false;
    }
};
enum SettingId { kLevel, kLoop, kAttack, kRelease, kSettings };

inline HINSTANCE thisModule() {
    static int here;
    HINSTANCE module = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&here, &module);
    return module;
}

inline std::wstring wide(const std::string &s) {
    int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, NULL, 0);
    std::wstring w(n ? n - 1 : 0, 0);
    if (n > 1) MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], n);
    return w;
}
inline std::string narrow(const std::wstring &w) {
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, NULL, 0, NULL, NULL);
    std::string s(n ? n - 1 : 0, 0);
    if (n > 1) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, NULL, NULL);
    return s;
}

class Editor : public Steinberg::CPluginView {
  public:
    Editor(Model &model, Host &host) : model_(model), host_(host) {
        RECT work = {0, 0, 1600, 1000}; // the patcher opens at most of the screen
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        patchSize_.cx = std::max<LONG>(kWidth, std::min<LONG>(1500, (work.right - work.left) * 9 / 10));
        patchSize_.cy = std::max<LONG>(kHeight, std::min<LONG>(940, (work.bottom - work.top) * 85 / 100));
        setRect(Steinberg::ViewRect(0, 0, patchSize_.cx, patchSize_.cy));
        model_.maxTime = maxTimeSaved();
        keepPlaces();
        group_ = "Waveset";
        if (model_.selected() >= 0) group(procs()[model_.selected()].group);
    }
    ~Editor() override { close(); }

    Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString type) override {
        return strcmp(type, Steinberg::kPlatformTypeHWND) == 0 ? Steinberg::kResultTrue : Steinberg::kResultFalse;
    }

    Steinberg::tresult PLUGIN_API attached(void *parent, Steinberg::FIDString type) override {
        if (isPlatformTypeSupported(type) != Steinberg::kResultTrue) return Steinberg::kResultFalse;
        Gdiplus::GdiplusStartupInput in;
        Gdiplus::GdiplusStartup(&token_, &in, NULL);
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = proc;
        wc.hInstance = thisModule();
        wc.lpszClassName = L"CdpRenderView";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&wc); // fails harmlessly the second time
        window_ = CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, kWidth, kHeight,
                                  (HWND)parent, NULL, wc.hInstance, this);
        if (!window_) return Steinberg::kResultFalse;
        DragAcceptFiles(window_, TRUE);
        SetTimer(window_, 1, 33, NULL); // the render and the recorder report in, the playhead moves
        const Steinberg::tresult done = CPluginView::attached(parent, type);
        openPatch();
        return done;
    }

    Steinberg::tresult PLUGIN_API removed() override {
        close();
        return CPluginView::removed();
    }

    // the patcher can be dragged larger or smaller
    Steinberg::tresult PLUGIN_API canResize() override { return Steinberg::kResultTrue; }
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect *r) override {
        if (!r) return Steinberg::kResultFalse;
        const int w = std::max<int>(kPatchMinW, r->getWidth());
        const int h = std::max<int>(kPatchMinH, r->getHeight());
        r->right = r->left + w, r->bottom = r->top + h;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect *r) override {
        if (r && window_) {
            SetWindowPos(window_, NULL, 0, 0, r->getWidth(), r->getHeight(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (patchWin_) SetWindowPos(patchWin_, NULL, 0, 0, r->getWidth(), r->getHeight(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return CPluginView::onSize(r);
    }

    // draws into any device context, so that a test can take the picture
    void paint(HDC dc) {
        paintStill(dc);
        paintHead(dc);
    }

    // everything but the playhead, which moves too often to lay the window out each time
    void paintStill(HDC dc) {
        using namespace Gdiplus;
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(theme::color(theme::bg));
        hits_.clear();
        layout(g);
    }

    void paintHead(HDC dc) {
        using namespace Gdiplus;
        int slot;
        const float at = model_.playing(slot);
        if (at < 0 || slot >= kSlots) return;
        const int top = slot == kA ? 10 : slot == kB ? 104 : 478; // as layout places them
        Graphics g(dc);
        Pen now(theme::color(theme::play), 2);
        // the pictures of A and B show the whole file, what plays is the part between the markers
        const float on = slot == kOut ? at : model_.cutFrom(slot) + at * (model_.cutTo(slot) - model_.cutFrom(slot));
        const int x = 320 + (int)(on * 640);
        g.DrawLine(&now, x, top + 20, x, top + 86);
    }

    // the mouse, in window pixels; public for the test. a picture must have been painted
    void down(int x, int y, bool right) {
        for (const Hit &h : hits_) {
            POINT p = {x, y};
            if (!PtInRect(&h.r, p)) continue;
            Hit hit = h; // what follows may repaint
            if (hit.knob != -1 || hit.setting >= 0) {
                knob_ = hit.knob;
                setting_ = hit.setting;
                lastY_ = y;
                if (right) reset();
            } else if (hit.cut >= 0) {
                takeCut(hit, x, right);
            } else if (hit.drag >= 0) {
                dragSlot_ = hit.drag;
                pressX_ = x;
                pressY_ = y;
            } else if (hit.click) {
                hit.click();
            }
            return;
        }
    }

    void move(int x, int y, bool fine) {
        const float by = (lastY_ - y) * (fine ? 0.0005f : 0.005f);
        lastY_ = y;
        if (cutSlot_ >= 0) {
            moveCut(x);
        } else if (knob_ == kMixKnob) {
            model_.mix = std::min(1.f, std::max(0.f, model_.mix + by));
        } else if (knob_ >= 0) {
            if (knob_ >= (int)model_.link().knobs.size()) return;
            float &v = model_.link().knobs[knob_];
            v = std::min(1.f, std::max(0.f, v + by));
        } else if (setting_ >= 0) {
            setSetting(setting_, std::min(1.f, std::max(0.f, settingNorm(setting_) + by)));
        } else if (dragSlot_ >= 0 && (std::abs(x - pressX_) > 5 || std::abs(y - pressY_) > 5)) {
            const int slot = dragSlot_;
            dragSlot_ = -1;
            dragOut(slot);
        }
    }

    void up() {
        if (knob_ != -1) host_.dirty();
        endCut();
        knob_ = setting_ = dragSlot_ = -1;
    }

    // ---- the envelope windows, one for each module opened; public for the test ----

    int envelopes() const { return (int)envs_.size(); }
    int envelope(int i) const { return envs_[i]->knob; } // the knob lit in it, or -1
    int envelopeLanes(int i) { return (int)movable(envs_[i]->link).size(); }
    HWND envelopeWindow(int i) const { return envs_[i]->window; }

    void paintEnvelope(int i, HDC dc, int width, int height) { paintEnvelope(*envs_[i], dc, width, height); }
    void envelopeDown(int i, int x, int y, bool right) { envelopeDown(*envs_[i], x, y, right); }
    void envelopeMove(int i, int x, int y, bool fine = false) { envelopeMove(*envs_[i], x, y, fine); }
    void envelopeWheel(int i, int x, int y, int notches, bool along_) { zoomEnvelope(*envs_[i], x, y, notches, along_); }
    double envelopeZoom(int i, int lane = 0) const { return envs_[i]->views[envs_[i]->lanes[lane].knob].zoom; }
    void envelopeUp(int i) { envelopeUp(*envs_[i]); }

    void wheel(int x, int y, int notches) {
        if (x < 312 && y >= kListTop) {
            scroll_ -= notches * 2; // the next picture keeps it in range
            return;
        }
        for (const Hit &h : hits_) {
            POINT p = {x, y};
            if (!PtInRect(&h.r, p)) continue;
            if (h.knob == kMixKnob) {
                model_.mix = std::min(1.f, std::max(0.f, model_.mix + notches * 0.05f));
                host_.dirty();
            } else if (h.knob >= 0) {
                if (h.knob >= (int)model_.link().knobs.size()) return;
                const Param q = knobParam(model_.link(), h.knob);
                float &v = model_.link().knobs[h.knob];
                if (q.scale == Int || q.scale == Choice) v = (float)toNorm(q, std::min(q.high, std::max(q.low, toPlain(q, v) + notches)));
                else v = std::min(1.f, std::max(0.f, v + notches * 0.01f));
                host_.dirty();
            }
            return;
        }
    }

    void load(int slot, const std::wstring &file) {
        Sound s;
        if (!readWav(file, s)) return model_.say("That is not a WAV file this can read.");
        const std::string name = narrow(file.substr(file.find_last_of(L"\\/") + 1));
        model_.put(slot, std::move(s), name);
        model_.say("Loaded " + name);
        host_.dirty();
    }

    // a file the user picked or dropped: silence at its ends is offered to be left out
    void loadByUser(int slot, const std::wstring &file) {
        const auto was = model_.whole(slot);
        load(slot, file);
        if (model_.whole(slot) != was) offerStrip(slot);
    }
    // the shares of the sound where it is first and last heard, if a silent end is worth asking about
    bool silentEnds(int slot, float &from, float &to) {
        from = 0, to = 1;
        const auto s = model_.whole(slot);
        if (!s) return false;
        const size_t n = s->frames(), least = (size_t)(s->rate / 20);
        auto heard = [&](size_t i) {
            for (auto &ch : s->ch)
                if (std::fabs(ch[i]) > 0.001f) return true;
            return false;
        };
        size_t lead = 0, trail = 0;
        while (lead < n && !heard(lead)) lead++;
        if (lead == n) return false; // nothing but silence: there is nothing to keep
        while (!heard(n - 1 - trail)) trail++;
        if (lead >= least) from = (float)lead / n;
        if (trail >= least) to = (float)(n - trail) / n;
        return from > 0 || to < 1;
    }
    void offerStrip(int slot) { // only the markers move: the sound stays whole, and a right click brings it back
        float from, to;
        if (!silentEnds(slot, from, to)) return;
        const double seconds = model_.whole(slot)->seconds();
        wchar_t found[120], ask[400];
        if (from > 0 && to < 1) swprintf(found, 120, L"%.2f seconds of silence at the start and %.2f at the end", from * seconds, (1 - to) * seconds);
        else swprintf(found, 120, L"%.2f seconds of silence at the %ls", (from > 0 ? from : 1 - to) * seconds, from > 0 ? L"start" : L"end");
        swprintf(ask, 400, L"This sound has %ls, which can make some processes fail.\n\n"
                           L"Leave the silence out? Right click the picture to get it back.", found);
        if (MessageBoxW(patchWin_ ? patchWin_ : window_, ask, L"Spaghetti CDP", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        model_.setCut(slot, from, to);
        host_.dirty();
    }

    // shows a group, scrolled so that the chosen process is in sight if it belongs there
    void group(const char *g) {
        group_ = g;
        scroll_ = 0;
        int n = 0;
        for (size_t i = 0; i < procs().size(); i++) {
            if (group_ != procs()[i].group) continue;
            if ((int)i == model_.selected() && n / 2 >= kRows) scroll_ = n / 2 - kRows / 2;
            n++;
        }
    }

  private:
    static const int kListTop = 190, kRows = 19, kRowHeight = 25;
    static const int kMixKnob = -2; // the branch mix, which belongs to no process

    struct Hit {
        RECT r;
        std::function<void()> click;
        int knob = -1, setting = -1, drag = -1;
        bool graph = false;
        int proc = -1, box = -1; // the patch window: a process or a kind of box in the list
        int cut = -1;            // the picture of A or B, with its start and end
        std::function<void(int, int)> slide = {}; // pressed, then dragged along: the patch view's bars
        int tip = -1;            // the slot view: the process an info card is shown for
        unsigned node = 0;       // a knob of this module, 0 for the chosen one
    };

    // an envelope window: a lane for each knob of one module that can move, and how it was last drawn
    struct Lane {
        int knob, x, y, w, h; // the graph
    };
    struct Env {
        Editor *editor;
        unsigned link;
        int knob; // the one to light: clicked as it showed "envelope", or -1
        HWND window = NULL;
        std::vector<Hit> hits;
        std::vector<Lane> lanes;
        int on = 0, point = -1, gx = 0, gy = 0, gw = 1, gh = 1; // the lane in hand, and its graph
        int bending = -1; // the piece of line being bent, by the point it starts at
        POINT from = {0, 0}; // where the mouse took hold of it
        bool pulled = false;
        // the stretch of time a graph shows: how much closer, and the share at its left edge. Each knob's graph
        // has its own; zoom and left are those of the lane in hand
        struct View {
            double zoom = 1, left = 0;
        };
        std::map<int, View> views;
        double zoom = 1, left = 0;
    };

    std::vector<int> movable(unsigned link) {
        std::vector<int> in;
        if (const Link *l = model_.linkById(link)) {
            for (size_t k = 0; k < l->knobs.size() && k < 64; k++)
                if (procs()[l->proc].kind == Hosted ? knobMoves(*l, (int)k) : (procs()[l->proc].varies >> k & 1) != 0) in.push_back((int)k);
        }
        return in;
    }
    static int laneColumns(int lanes) { return lanes > 5 ? 2 : 1; }
    static int laneRows(int lanes) { return std::max(1, (lanes + laneColumns(lanes) - 1) / laneColumns(lanes)); }
    static void take(Env &e, const Lane &l) {
        e.on = l.knob, e.gx = l.x, e.gy = l.y, e.gw = l.w, e.gh = l.h;
        const Env::View &v = e.views[l.knob];
        e.zoom = v.zoom, e.left = v.left;
    }

    void paintEnvelope(Env &e, HDC dc, int width, int height) {
        Gdiplus::Graphics g(dc);
        paintEnvelope(e, g, width, height);
    }
    void paintEnvelope(Env &e, Gdiplus::Graphics &g, int width, int height) {
        using namespace Gdiplus;
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(theme::color(theme::bg));
        hits_.swap(e.hits); // the buttons made while drawing belong to that window
        hits_.clear();
        if (model_.linkById(e.link)) graph(g, e, width, height);
        hits_.swap(e.hits);
    }
    void envelopeDown(Env &e, int x, int y, bool right) {
        if (!model_.linkById(e.link)) return;
        for (const Hit &h : e.hits) {
            POINT p = {x, y};
            if (!PtInRect(&h.r, p)) continue;
            Hit hit = h; // Close takes e away
            if (hit.graph) {
                for (const Lane &l : e.lanes)
                    if (l.knob == hit.knob) take(e, l);
                if (model_.inPatch(e.link)) pushUndo();
                int slot; // quiet while the line is being drawn, unless Auto is on: then it plays until the new render takes over
                const float at = model_.playing(slot);
                if (editMode_ == kEditFromHere) { // plays on release, whether or not anything did before
                    resume_ = at >= 0 ? slot : model_.sound(kOut) ? kOut : kA;
                    editShare_ = timeAt(e, x);
                    if (!auto_) model_.silence();
                } else if (editMode_ != kEditPlays && !auto_ && at >= 0) {
                    const auto heard = model_.sound(slot);
                    resume_ = slot, resumeAt_ = editMode_ == kEditCarriesOn && heard ? at * heard->seconds() : 0;
                    model_.silence();
                }
                press(e, x, y, right);
            }
            else if (hit.click) hit.click();
            return;
        }
    }
    void envelopeMove(Env &e, int x, int y, bool fine = false) {
        if (!model_.linkById(e.link)) return;
        if (e.point >= 0) drag(e, x, y, fine);
        else if (e.bending >= 0) bend(e, x, y);
    }
    // what the sound does while a line is drawn
    static int editModeSaved() {
        DWORD v = 0, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"EnvPlays", RRF_RT_REG_DWORD, NULL, &v, &size);
        return v <= kEditFromHere ? (int)v : kEditRestarts;
    }

  public:
    enum { kEditRestarts, kEditPlays, kEditCarriesOn, kEditFromHere }; // saved by number
    int editMode() const { return editMode_; }
    void setEditMode(int mode) {
        editMode_ = mode;
        keepPlaces();
        const DWORD v = mode;
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"EnvPlays", REG_DWORD, &v, sizeof(v));
    }

  private:
    // whether a new render goes on from where the old one had got to
    void keepPlaces() { model_.keepPlace = editMode_ == kEditPlays || (auto_ && editMode_ == kEditCarriesOn); }
    void envelopeUp(Env &e) {
        if (editShare_ >= 0 && e.point >= 0 && model_.linkById(e.link) && e.point < (int)curve(e).size())
            editShare_ = curve(e)[e.point].t; // where the point was let go
        if (e.bending >= 0 && !e.pulled && model_.linkById(e.link) && e.bending < (int)curve(e).size())
            curve(e)[e.bending].bend = 0; // a right click with no drag: straight again
        if (e.point >= 0 || e.bending >= 0) host_.dirty();
        e.point = e.bending = -1;
        // what played starts again, unless Auto is about to render the change and play that
        if (resume_ >= 0) {
            if (auto_ && outputPrint() != autoDone_) {
                if (editShare_ >= 0) model_.carryShare = editShare_;
                else model_.carryOn = resumeAt_;
            } else {
                const auto heard = model_.sound(resume_);
                model_.audition(resume_, editShare_ >= 0 && heard ? Model::sharePlace(editShare_, heard->seconds()) : resumeAt_);
            }
        }
        resume_ = -1;
        editShare_ = -1;
    }

    // settings on a 0..1 knob
    float settingNorm(int id) {
        if (id == kLevel) return model_.level / 1.5f;
        if (id == kLoop) return model_.loop ? 1.f : 0.f;
        if (id == kAttack) return std::sqrt(model_.attack / 2.f);
        return std::sqrt(model_.release / 4.f);
    }
    void setSetting(int id, float n) { host_.settingChanged(id, n); }

    void reset() {
        if (knob_ == kMixKnob) {
            model_.mix = 0.5f;
        } else if (knob_ >= 0 && knob_ < (int)model_.link().knobs.size()) {
            const Param q = knobParam(model_.link(), knob_);
            model_.link().knobs[knob_] = (float)toNorm(q, q.def);
        } else if (setting_ == kLevel) setSetting(kLevel, 0.8f / 1.5f);
    }

    void randomise() {
        std::uniform_real_distribution<float> d(0.f, 1.f);
        Link &l = model_.link();
        for (size_t k = 0; k < l.knobs.size(); k++) {
            const Param q = knobParam(l, (int)k);
            l.knobs[k] = (float)toNorm(q, toPlain(q, d(random_))); // whole numbers stay whole
        }
        host_.dirty();
    }

    bool askFile(wchar_t *file, bool save) {
        OPENFILENAMEW o = {};
        o.lStructSize = sizeof(o);
        o.hwndOwner = window_;
        o.lpstrFilter = L"WAV\0*.wav\0";
        o.lpstrFile = file;
        o.nMaxFile = MAX_PATH;
        o.lpstrDefExt = L"wav";
        const std::wstring where = save ? targetFolder() : L"";
        if (!where.empty()) o.lpstrInitialDir = where.c_str();
        o.Flags = OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        return save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
    }

    void save(int slot) {
        auto s = model_.sound(slot);
        if (!s) return;
        wchar_t file[MAX_PATH] = L"";
        // the whole path, or Windows opens the window wherever it was last
        const std::wstring where = targetFolder(), name = wide(model_.label(slot));
        const std::wstring start = where.empty() || where.size() + name.size() > MAX_PATH - 10 ? name : where + L"\\" + name;
        wcsncpy(file, start.c_str(), MAX_PATH - 8);
        if (!askFile(file, true)) return;
        model_.say(writeWav(file, *s) ? "Saved." : "Could not write that file.");
    }

  public:
    // a plugin's name for a link of the chain or a box, loaded just long enough to ask
    bool usePlugin(unsigned link, const std::wstring &path, const std::string &wantCid = "") {
        std::string error;
        const std::vector<vst::Class> all = vst::classes(model_.host, path, error);
        std::vector<vst::Class> effects;
        for (const vst::Class &c : all)
            if (c.effect() && (wantCid.empty() || c.cid == wantCid)) effects.push_back(c);
        const std::wstring file = path.substr(path.find_last_of(L"\\/") + 1);
        if (effects.empty())
            return model_.say(vst::toUtf8(file) + ": " + (!error.empty() ? error : all.empty() ? "no plugin found in it." : "an instrument, not an effect.")), false;
        size_t pick = 0;
        if (effects.size() > 1 && window_) { // one file, several plugins
            HMENU menu = CreatePopupMenu();
            for (size_t i = 0; i < effects.size(); i++)
                AppendMenuW(menu, MF_STRING | (i && i % 30 == 0 ? MF_MENUBARBREAK : 0), (UINT_PTR)(i + 1), vst::fromUtf8(effects[i].name).c_str());
            const int picked = popUp(menu);
            if (!picked) return false;
            pick = (size_t)picked - 1;
        }
        Link *l = model_.linkById(link);
        if (!l || l->proc != vstProc()) return false;
        if (model_.inPatch(link)) pushUndo();
        l->vst = VstRef{vst::toUtf8(file), effects[pick].cid, effects[pick].name, ""};
        host_.dirty();
        model_.say(effects[pick].name + " chosen. Open it to set it, then Render.");
        repaint();
        return true;
    }
    void choosePlugin(unsigned link) {
        model_.say("Looking for plugins...");
        const std::vector<vst::Installed> all = vst::installed();
        if (all.empty()) model_.say("No VST3 plugins found. You can add a folder that has some.");
        HMENU menu = CreatePopupMenu(), sub = NULL;
        std::wstring folder;
        int in = 0;
        for (size_t i = 0; i < all.size() && i < 5000; i++) {
            if (all[i].folder != folder) { // the maker's folder becomes a submenu
                folder = all[i].folder;
                sub = folder.empty() ? NULL : CreatePopupMenu();
                if (sub) AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, folder.c_str()), in++;
            }
            const std::wstring name = all[i].file.substr(0, all[i].file.size() - 5);
            HMENU to = sub ? sub : menu;
            const bool column = !sub && in && in % 30 == 0;
            if (!sub) in++;
            AppendMenuW(to, MF_STRING | (column ? MF_MENUBARBREAK : 0), (UINT_PTR)(i + 1), name.c_str());
        }
        // folders of the person's own, under the plugins
        const int kAdd = 6000, kDrop = 6001;
        const std::vector<std::wstring> added = vst::userFolders();
        if (!all.empty()) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, kAdd, L"Add plugin folder...");
        if (!added.empty()) {
            HMENU drop = CreatePopupMenu();
            for (size_t i = 0; i < added.size() && i < 100; i++) AppendMenuW(drop, MF_STRING, kDrop + i, added[i].c_str());
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)drop, L"Remove an added folder");
        }
        const int picked = popUp(menu);
        if (picked == kAdd) addPluginFolder(link);
        else if (picked >= kDrop) {
            std::vector<std::wstring> left = added;
            if ((size_t)(picked - kDrop) < left.size()) left.erase(left.begin() + (picked - kDrop));
            vst::setUserFolders(left);
            model_.say("Folder removed from the plugin list. Nothing on the disk was touched.");
        } else if (picked > 0 && (size_t)picked <= all.size()) usePlugin(link, all[picked - 1].path);
    }
    void addPluginFolder(unsigned link) {
        const HRESULT ole = OleInitialize(NULL);
        BROWSEINFOW info = {};
        info.hwndOwner = patchWin_ ? patchWin_ : window_;
        info.lpszTitle = L"A folder with VST3 plugins in it";
        info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        wchar_t path[MAX_PATH] = L"";
        if (PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&info)) {
            if (!SHGetPathFromIDListW(item, path)) path[0] = 0;
            CoTaskMemFree(item);
        }
        if (SUCCEEDED(ole)) OleUninitialize();
        if (!*path) return;
        std::vector<std::wstring> folders = vst::userFolders();
        bool have = false;
        for (const std::wstring &f : folders) have = have || !_wcsicmp(f.c_str(), path);
        if (!have) folders.push_back(path), vst::setUserFolders(folders);
        choosePlugin(link); // the list again, with what that folder has
    }
    void openPluginWindow(unsigned link) {
        if (Link *l = model_.linkById(link)) {
            const std::string why = model_.openPlugin(*l);
            if (!why.empty()) model_.say(why);
        }
    }

    // the plugin's settings as knobs: chosen from its list, or by turning them in its window
    void addSetting(unsigned link) {
        Link *l = model_.linkById(link);
        if (!l || l->vst.file.empty()) return;
        if (l->vst.knobs.size() >= kMostVstKnobs) return model_.say("Eight settings is the most for one module.");
        model_.say("Asking " + l->vst.name + " for its settings...");
        std::string error;
        const std::vector<vst::Setting> all = vst::settings(model_.host, l->vst, error);
        if (all.empty()) return model_.say(!error.empty() ? error : "That plugin offers no settings to move.");
        HMENU menu = CreatePopupMenu();
        for (size_t i = 0; i < all.size() && i < 2000; i++) {
            bool have = false;
            for (const VstKnob &k : l->vst.knobs) have = have || k.id == all[i].id;
            AppendMenuW(menu, MF_STRING | (have ? MF_CHECKED | MF_GRAYED : 0) | (i && i % 30 == 0 ? MF_MENUBARBREAK : 0), (UINT_PTR)(i + 1),
                        vst::fromUtf8(all[i].name).c_str());
        }
        model_.say("Pick a setting to put on the module.");
        const int picked = popUp(menu);
        l = model_.linkById(link);
        if (!picked || !l) return;
        if (model_.inPatch(link)) pushUndo();
        const vst::Setting &s = all[picked - 1];
        if (addVstKnob(*l, s.id, s.name, s.value)) {
            if (Node *n = model_.patch.node(link)) n->folded = false;
            host_.dirty();
            repaint();
        }
    }
    void learn(unsigned link) {
        Link *l = model_.linkById(link);
        if (!l) return;
        if (model_.learning == link) {
            model_.learning = 0;
            model_.say("No longer adding what you turn.");
        } else {
            openPluginWindow(link); // says why not, if it cannot
            for (const Model::Editing &e : model_.editing)
                if (e.link == link) {
                    model_.learning = link;
                    model_.say("Turn a control in the plugin's window and it appears here. Press again when done.");
                }
        }
        repaint();
    }
    void removeSetting(unsigned link, int k) {
        if (model_.inPatch(link)) pushUndo();
        model_.removeVstKnob(link, k);
        host_.dirty();
        repaint();
    }
    void settingButtons(Gdiplus::Graphics &g, const Link &link, int x, int y, int w, int h, int dx, int dy) {
        const unsigned id = link.id;
        if (link.vst.file.empty()) return;
        button(g, x, y, w, h, L"Add setting...", false, [this, id] { addSetting(id); });
        button(g, x + dx, y + dy, w, h, L"Add by turning", model_.learning == id, [this, id] { learn(id); });
    }
    // a small cross on the knobs that were picked out of a plugin
    void removeKnobButton(Gdiplus::Graphics &g, const Link &link, int k, int x, int y, int w) {
        if (link.proc != vstProc() || k < (int)procs()[link.proc].params.size()) return;
        const unsigned id = link.id;
        button(g, x + w - 13, y + 1, 12, 12, L"x", false, [this, id, k] { removeSetting(id, k); });
    }

    static bool usableFolder(const std::wstring &f) { // there, or can be made
        if (f.empty()) return false;
        SHCreateDirectoryExW(NULL, f.c_str(), NULL);
        const DWORD a = GetFileAttributesW(f.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
    }
    // where results are written: the folder chosen, else the DAW project's, else Documents
    std::wstring targetFolder() {
        if (usableFolder(model_.folder)) return model_.folder;
        const std::wstring project = host_.projectFolder();
        if (usableFolder(project)) return project;
        wchar_t docs[MAX_PATH] = L"";
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs))) return L"";
        const std::wstring own = std::wstring(docs) + L"\\Spaghetti CDP";
        return usableFolder(own) ? own : L"";
    }
    std::wstring folderLabel() {
        std::wstring f = model_.folder;
        if (f.empty()) return host_.projectFolder().empty() ? L"Render folder: Documents" : host_.inReaper() ? L"Render folder: Reaper project" : L"Render folder: project";
        while (f.size() > 3 && (f.back() == L'\\' || f.back() == L'/')) f.pop_back();
        const size_t at = f.find_last_of(L"\\/");
        return L"Render folder: " + (at == std::wstring::npos || at + 1 >= f.size() ? f : f.substr(at + 1));
    }
    void setFolder(const std::wstring &f) {
        model_.folder = f;
        host_.dirty();
        repaint();
    }
    void pickFolder() {
        const HWND owner = patchWin_ ? patchWin_ : window_;
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, L"Choose a folder...");
        AppendMenuW(menu, MF_STRING | (model_.folder.empty() ? MF_CHECKED : 0), 2, host_.inReaper() ? L"Automatic (the Reaper project, else Documents)" : L"Automatic (the project's folder, else Documents)");
        AppendMenuW(menu, MF_STRING, 3, L"Open the folder");
        POINT at;
        GetCursorPos(&at);
        const int picked = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON, at.x, at.y, 0, owner, NULL);
        DestroyMenu(menu);
        if (picked == 2) setFolder(L"");
        if (picked == 3) {
            const std::wstring f = targetFolder();
            if (!f.empty()) ShellExecuteW(NULL, L"explore", f.c_str(), NULL, NULL, SW_SHOWNORMAL);
        }
        if (picked != 1) return;
        const HRESULT ole = OleInitialize(NULL);
        BROWSEINFOW info = {};
        info.hwndOwner = owner;
        info.lpszTitle = L"Where Spaghetti CDP puts the sounds you save or drag out, in this project";
        info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        if (PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&info)) {
            wchar_t path[MAX_PATH] = L"";
            if (SHGetPathFromIDListW(item, path)) setFolder(path);
            CoTaskMemFree(item);
        }
        if (SUCCEEDED(ole)) OleUninitialize();
    }

    // REAPER's selected item, into A or B; public for the test
    void importItem(int slot) {
        Sound s;
        std::string name, why;
        if (!host_.selectedItem(s, name, why)) return model_.say(why);
        model_.put(slot, std::move(s), name);
        model_.say("Imported " + name + (slot == kA ? " into Sound A." : " into Sound B."));
        host_.dirty();
    }
    void pickImport() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, L"Into Sound A");
        AppendMenuW(menu, MF_STRING, 2, L"Into Sound B");
        const int picked = popUp(menu);
        if (!picked) return;
        const int slot = picked == 1 ? kA : kB;
        const auto was = model_.whole(slot);
        importItem(slot);
        if (model_.whole(slot) != was) offerStrip(slot);
    }

    int popUp(HMENU menu) {
        POINT at;
        GetCursorPos(&at);
        const int picked = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON, at.x, at.y, 0,
                                               patchWin_ ? patchWin_ : window_, NULL);
        DestroyMenu(menu); // submenus go with it
        return picked;
    }
    // "Choose plugin..." and "Open plugin", for a link whose process is a VST3 effect;
    // the second goes (dx, dy) from the first
    void pluginButtons(Gdiplus::Graphics &g, const Link &link, int x, int y, int w, int h, int dx, int dy) {
        const unsigned id = link.id;
        button(g, x, y, w, h, L"Choose plugin...", link.vst.file.empty(), [this, id] { choosePlugin(id); });
        if (!link.vst.file.empty()) button(g, x + dx, y + dy, w, h, L"Open plugin", false, [this, id] { openPluginWindow(id); });
    }

    // a file that stays where it is, for the DAW to take
    std::wstring keep(int slot) {
        auto s = model_.sound(slot);
        if (!s) return L"";
        const std::wstring folder = targetFolder();
        if (folder.empty()) return L"";
        std::wstring name = wide(model_.label(slot));
        name = name.substr(0, name.rfind(L".wav"));
        for (wchar_t &c : name)
            if (wcschr(L"\\/:*?\"<>|()", c)) c = L'-';
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t stamp[40];
        swprintf(stamp, 40, L" %04d%02d%02d-%02d%02d%02d-%03d.wav", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                 t.wSecond, t.wMilliseconds);
        const std::wstring file = folder + L"\\" + name + stamp;
        return writeWav(file, *s) ? file : L"";
    }

  private:
    void dragOut(int slot) {
        const std::wstring file = keep(slot);
        if (file.empty()) return;
        ReleaseCapture();
        const HRESULT ole = OleInitialize(NULL);
        PIDLIST_ABSOLUTE item = NULL;
        if (SUCCEEDED(SHParseDisplayName(file.c_str(), NULL, &item, 0, NULL))) {
            IShellFolder *parent = NULL;
            PCUITEMID_CHILD child = NULL;
            if (SUCCEEDED(SHBindToParent(item, IID_IShellFolder, (void **)&parent, &child))) {
                IDataObject *data = NULL;
                if (SUCCEEDED(parent->GetUIObjectOf(window_, 1, &child, IID_IDataObject, NULL, (void **)&data))) {
                    DWORD effect = 0;
                    SHDoDragDrop(window_, data, NULL, DROPEFFECT_COPY, &effect);
                    data->Release();
                }
                parent->Release();
            }
            CoTaskMemFree(item);
        }
        if (SUCCEEDED(ole)) OleUninitialize();
    }

    // drawing

    static Gdiplus::Color ink() { return theme::color(theme::ink); }
    static Gdiplus::Color dim() { return theme::color(theme::dim); }
    static Gdiplus::Color accent() { return theme::color(theme::accent); }
    static Gdiplus::Color panel() { return theme::color(theme::panel); }

    static int textWidth(Gdiplus::Graphics &g, const std::wstring &s, float size) {
        using namespace Gdiplus;
        FontFamily family(L"Segoe UI");
        Font font(&family, size, FontStyleRegular, UnitPixel);
        RectF box;
        g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &box);
        return (int)box.Width + 1;
    }
    void text(Gdiplus::Graphics &g, const std::wstring &s, int x, int y, int w, int h, float size, Gdiplus::Color c,
              bool centre = false, bool wrap = false) {
        using namespace Gdiplus;
        FontFamily family(L"Segoe UI");
        Font font(&family, size, FontStyleRegular, UnitPixel);
        SolidBrush brush(c);
        StringFormat format;
        format.SetAlignment(centre ? StringAlignmentCenter : StringAlignmentNear);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(s.c_str(), -1, &font, RectF((REAL)x, (REAL)y, (REAL)w, (REAL)h), &format, &brush);
    }

    void button(Gdiplus::Graphics &g, int x, int y, int w, int h, const std::wstring &label, bool lit,
                std::function<void()> click) {
        Gdiplus::SolidBrush b(lit ? accent() : panel());
        g.FillRectangle(&b, x, y, w, h);
        text(g, label, x + 2, y, w - 4, h, 12, lit ? theme::color(theme::onaccent) : ink(), true);
        Hit hit;
        hit.r = RECT{x, y, x + w, y + h};
        hit.click = click;
        hits_.push_back(hit);
    }

    // a bar that is dragged up and down, its label above the number
    void bar(Gdiplus::Graphics &g, int x, int y, int w, const std::wstring &label, const std::wstring &value, float n,
             int knob, int setting) {
        Gdiplus::SolidBrush back(panel()), fill(theme::color(theme::sel));
        g.FillRectangle(&back, x, y, w, 42);
        g.FillRectangle(&fill, x, y + 37, (int)(n * w), 5);
        text(g, label, x, y + 2, w, 16, 11, dim(), true);
        text(g, value, x, y + 18, w, 18, 14, ink(), true);
        Hit hit;
        hit.r = RECT{x, y, x + w, y + 42};
        hit.knob = knob;
        hit.setting = setting;
        hits_.push_back(hit);
    }

    // ---- dialling in a value ----

    // the least change the number on a knob can show
    static double shownStep(const Param &q, double v) {
        const double a = std::fabs(v);
        if (q.scale == Int || q.scale == Choice) return 1;
        if (q.scale == Time || q.scale == Peak) return 0.01;
        return a > 100 ? 1 : a > 10 ? 0.1 : a > 0.1 || a == 0 ? 0.01 : 0.0001;
    }
    static float knobStepped(const Param &q, float at, int steps) {
        const double v = toPlain(q, at), step = shownStep(q, v);
        const double to = (std::floor(v / step + 0.5) + steps) * step;
        return (float)std::min(1.0, std::max(0.0, toNorm(q, std::min(q.high, std::max(q.low, to)))));
    }
    static double settingValue(int id, float n) {
        return id == kLevel ? n * 1.5 : id == kAttack ? n * n * 2.0 : n * n * 4.0;
    }
    static float settingFrom(int id, double v) {
        const double n = id == kLevel ? v / 1.5 : std::sqrt(std::max(0.0, v) / (id == kAttack ? 2.0 : 4.0));
        return (float)std::min(1.0, std::max(0.0, n));
    }
    float settingStepped(int id, float at, int steps) const {
        const double step = id == kLevel ? 0.01 : 0.001;
        return settingFrom(id, (std::floor(settingValue(id, at) / step + 0.5) + steps) * step);
    }

    static std::wstring number(double v, const Param &q) {
        const Scale scale = q.scale;
        if (scale == Choice) return wide(q.choices[(size_t)v]);
        wchar_t s[32];
        const double a = std::fabs(v);
        if (scale == Int) swprintf(s, 32, L"%d", (int)v);
        else if (scale == Time || scale == Peak) swprintf(s, 32, L"%.0f %%", v * 100);
        else swprintf(s, 32, a >= 100 ? L"%.0f" : a >= 10 ? L"%.1f" : a >= 0.1 || a == 0 ? L"%.2f" : L"%.4f", v);
        return s;
    }

    // ---- the envelope display ----

    Curve &curve(const Env &e) { return model_.linkById(e.link)->curves[e.on]; }
    // the drawing area of the lane in hand
    static int screenX(const Env &e, float t) { return e.gx + (int)std::floor((t - e.left) * e.zoom * e.gw + 0.5); }
    static int screenY(const Env &e, float v) { return e.gy + e.gh - (int)(v * e.gh + 0.5f); }
    static float timeAt(const Env &e, int x) { return (float)std::min(1.0, std::max(0.0, e.left + (x - e.gx) / (e.zoom * e.gw))); }
    static float valueAt(const Env &e, int y) { return std::min(1.f, std::max(0.f, (float)(e.gy + e.gh - y) / e.gh)); }

    int pointNear(const Env &e, int x, int y) {
        const Curve &c = curve(e);
        for (size_t i = 0; i < c.size(); i++)
            if (std::abs(screenX(e, c[i].t) - x) <= 8 && std::abs(screenY(e, c[i].v) - y) <= 8) return (int)i;
        return -1;
    }

    // left: take hold of a point, or make one. right: remove one (the two ends stay)
    void press(Env &e, int x, int y, bool right) {
        Curve &c = curve(e);
        const int found = c.empty() ? -1 : pointNear(e, x, y);
        if (right) {
            if (found > 0 && found + 1 < (int)c.size()) {
                c[found - 1].bend = 0;
                c.erase(c.begin() + found), host_.dirty();
            } else if (found < 0) { // on a line between two points: take hold of it
                const float t = timeAt(e, x);
                for (size_t i = 0; i + 1 < c.size(); i++)
                    if (t >= c[i].t && t <= c[i + 1].t && std::abs(screenY(e, along(c, t)) - y) <= 9) {
                        e.bending = (int)i, e.from = POINT{x, y}, e.pulled = false;
                        break;
                    }
            }
            return;
        }
        if (found >= 0) {
            e.point = found;
            e.from = POINT{x, y};
            return;
        }
        if (c.empty()) {
            const float rest = model_.linkById(e.link)->knobs[e.on];
            c = {{0, rest}, {1, rest}};
        }
        const Point p = {timeAt(e, x), valueAt(e, y)};
        if (p.t <= 0.005f) e.point = 0;
        else if (p.t >= 0.995f) e.point = (int)c.size() - 1;
        else {
            size_t i = 1;
            while (i + 1 < c.size() && c[i].t < p.t) i++;
            const float length = c[i].t - c[i - 1].t, part = length > 0 ? (p.t - c[i - 1].t) / length : 0;
            const float was = c[i - 1].bend;
            c.insert(c.begin() + i, p);
            c[i - 1].bend = was * part, c[i].bend = was * (1 - part); // a curve cut in two stays curved
            e.point = (int)i;
        }
        drag(e, x, y);
    }

    // fine: with Shift the point goes an eighth as far as the mouse, from where it is
    void drag(Env &e, int x, int y, bool fine = false) {
        Curve &c = curve(e);
        const int at = e.point;
        if (at >= (int)c.size()) return;
        float t = timeAt(e, x), v = valueAt(e, y);
        if (fine) {
            t = (float)std::min(1.0, std::max(0.0, c[at].t + (x - e.from.x) / (8.0 * e.zoom * e.gw)));
            v = std::min(1.f, std::max(0.f, c[at].v - (y - e.from.y) / (8.f * e.gh)));
        }
        e.from = POINT{x, y};
        c[at].v = v;
        if (at > 0 && at + 1 < (int)c.size()) c[at].t = std::min(c[at + 1].t, std::max(c[at - 1].t, t));
    }

    // the wheel zooms the time of the graph under the pointer, about the pointer; with Shift it moves along
    void zoomEnvelope(Env &e, int x, int y, int notches, bool along_) {
        if (!model_.linkById(e.link)) return;
        const Lane *under = nullptr;
        for (const Lane &l : e.lanes) // its box, with the name and the figures round the graph
            if (x >= l.x - 72 && x < l.x + l.w + 20 && y >= l.y - 29 && y < l.y + l.h + 28) under = &l;
        if (!under) return;
        Env::View &v = e.views[under->knob];
        if (along_) v.left -= notches * 0.15 / v.zoom;
        else {
            const double share = std::min(1.0, std::max(0.0, (double)(x - under->x) / under->w)), at = v.left + share / v.zoom;
            v.zoom = std::min(64.0, std::max(1.0, v.zoom * std::pow(1.25, notches)));
            if (v.zoom < 1.01) v.zoom = 1;
            v.left = at - share / v.zoom;
        }
        v.left = std::max(0.0, std::min(v.left, 1.0 - 1.0 / v.zoom));
        if (under->knob == e.on) e.zoom = v.zoom, e.left = v.left;
    }

    // the line follows the mouse, as far as a curve between its two ends can
    void bend(Env &e, int x, int y) {
        Curve &c = curve(e);
        const int at = e.bending;
        if (at + 1 >= (int)c.size()) return;
        if (std::abs(x - e.from.x) + std::abs(y - e.from.y) > 3) e.pulled = true;
        const float length = c[at + 1].t - c[at].t, rise = c[at + 1].v - c[at].v;
        if (!e.pulled || length <= 0 || std::fabs(rise) < 1e-4f) return; // a level piece has nothing to bend
        const double u = std::min(0.95, std::max(0.05, (double)(timeAt(e, x) - c[at].t) / length));
        const double s = std::min(0.999, std::max(0.001, (double)(valueAt(e, y) - c[at].v) / rise));
        c[at].bend = bendThrough(u, s);
    }

    void shape(Env &e, int knob, int which) {
        if (!model_.linkById(e.link)) return;
        std::uniform_real_distribution<float> d(0.f, 1.f);
        if (model_.inPatch(e.link)) pushUndo();
        e.on = knob;
        Curve &c = curve(e);
        if (which == 0) c = {{0, 0}, {1, 1}};
        if (which == 1) c = {{0, 1}, {1, 0}};
        if (which == 2) c = {{0, 0}, {0.5f, 1}, {1, 0}};
        if (which == 3)
            for (c.clear(); c.size() < 9;) c.push_back({c.size() / 8.f, d(random_)});
        if (which == 4) c.clear();
        host_.dirty();
    }

    void graph(Gdiplus::Graphics &g, Env &e, int width, int height) {
        using namespace Gdiplus;
        const Link &link = *model_.linkById(e.link);
        const Proc &proc = procs()[link.proc];
        const std::vector<int> knobs = movable(e.link);
        const int count = (int)knobs.size();
        if (!count) return;
        const int columns = laneColumns(count), rows = laneRows(count);
        const int colW = width / columns, pitch = (height - 68) / rows;
        const auto a = model_.input(link); // A, or what the chain fed this place last time
        const double length = a ? a->seconds() : 0;
        const double span = envelopeSpan(proc, Model::values(link), length); // the same for every lane
        const bool ofInput = a && std::fabs(span - length) < 1e-6;
        const float head = model_.playhead();

        const Lane held = {e.on, e.gx, e.gy, e.gw, e.gh};
        e.lanes.clear();
        for (int n = 0; n < count; n++) {
            const int k = knobs[n], colX = n / rows * colW, top = 8 + n % rows * pitch;
            const Lane lane = {k, colX + 72, top + 29, std::max(100, colW - 92), std::max(20, pitch - 57)};
            e.lanes.push_back(lane);
            take(e, lane);
            const Param q = knobParam(link, k);
            const Curve &c = link.curves[k];
            const int gx_ = e.gx, gy_ = e.gy, gw_ = e.gw, gh_ = e.gh;
            // Time and Peak knobs are shares of the input, which the labels say as a percentage
            auto shown = [&](float v) { return number(toPlain(q, v), q); };

            { // a thin box, so that it is plain which graph the name and the buttons belong to
                Pen edge(theme::color(theme::ink, 80), 2);
                g.DrawRectangle(&edge, colX + 4, top - 3, colW - 12, pitch - 6);
            }
            // the buttons come straight after the name, as far as the box has room
            const std::wstring name = wide(q.name);
            const int most = std::max(40, colW - 20 - 5 * 58 - 14), nameW = std::min(most, textWidth(g, name, 15) + 6);
            const int shapesX = colX + 14 + nameW + 6;
            text(g, name, colX + 14, top, nameW, 26, 15, k == e.knob && count > 1 ? accent() : ink());
            static const wchar_t *const shapes[] = {L"Rise", L"Fall", L"Arch", L"Random", L"Clear"};
            for (int i = 0; i < 5; i++)
                button(g, shapesX + i * 58, top + 3, 56, 20, shapes[i], false, [this, &e, k, i] { shape(e, k, i); });

            waveform(g, gx_, gy_, gw_, gh_, nullptr);
            if (ofInput) { // the input behind, faint, so that points can be put on its events
                const std::vector<float> &at = peaksOf(a, (int)(gw_ * e.zoom));
                const int skip = std::max(0, std::min((int)at.size() - gw_, (int)(e.left * at.size())));
                std::vector<RectF> bars;
                for (int i = 0; i < gw_; i += 2) {
                    const float half = at[skip + i] * (gh_ / 2 - 4);
                    bars.push_back(RectF((REAL)(gx_ + i), gy_ + gh_ / 2 - half - 0.5f, 2.f, 2 * half + 1));
                }
                SolidBrush wave(theme::color(theme::accent, 70));
                g.SetSmoothingMode(SmoothingModeNone);
                g.FillRectangles(&wave, bars.data(), (INT)bars.size());
                g.SetSmoothingMode(SmoothingModeAntiAlias);
            }
            Pen grid(theme::color(theme::ink, 40), 1);
            for (int i = 1; i < 4; i++) {
                g.DrawLine(&grid, gx_, gy_ + i * gh_ / 4, gx_ + gw_, gy_ + i * gh_ / 4);
                g.DrawLine(&grid, gx_ + i * gw_ / 4, gy_, gx_ + i * gw_ / 4, gy_ + gh_);
            }
            text(g, shown(1), colX + 4, gy_ - 8, 66, 18, 11, dim(), true);
            if (gh_ >= 60) text(g, shown(0.5f), colX + 4, gy_ + gh_ / 2 - 9, 66, 18, 11, dim(), true);
            text(g, shown(0), colX + 4, gy_ + gh_ - 10, 66, 18, 11, dim(), true);
            // the times, in every box
                for (int i = 0; i <= 4; i++) {
                    wchar_t s[24];
                    swprintf(s, 24, span / e.zoom < 2 ? L"%.3f s" : L"%.2f s", span * (e.left + i / 4.0 / e.zoom));
                    text(g, s, gx_ + i * gw_ / 4 - (i == 4 ? 48 : 34), gy_ + gh_ + 2, 68, 16, 11, dim(), true); // the last one stays inside the box
                }
            if (c.empty()) { // where the knob rests, until the first point is put down
                Pen rest(dim(), 1);
                rest.SetDashStyle(DashStyleDash);
                const int y = screenY(e, link.knobs[k]);
                g.DrawLine(&rest, gx_, y, gx_ + gw_, y);
            } else {
                const GraphicsState kept = g.Save(); // zoomed in, the line runs on past the sides
                g.SetClip(Rect(gx_ - 6, gy_ - 6, gw_ + 13, gh_ + 13), CombineModeIntersect);
                Pen line(ink(), 2);
                SolidBrush dot(accent());
                // one path, not rounded to whole pixels: short pieces drawn one by one come out stepped
                std::vector<PointF> path;
                for (const Point &p : straight(c)) path.push_back(PointF(e.gx + (float)((p.t - e.left) * e.zoom) * e.gw, e.gy + e.gh - p.v * e.gh));
                line.SetLineJoin(LineJoinRound);
                g.DrawLines(&line, path.data(), (INT)path.size());
                for (const Point &p : c) g.FillEllipse(&dot, screenX(e, p.t) - 5, screenY(e, p.v) - 5, 10, 10);
                g.Restore(kept);
            }
            if (e.zoom > 1) { // which part of the whole this is
                SolidBrush whole(theme::color(theme::ink, 40)), part(accent());
                g.FillRectangle(&whole, gx_, gy_ + gh_ + 1, gw_, 3);
                g.FillRectangle(&part, gx_ + (int)(e.left * gw_), gy_ + gh_ + 1, std::max(4, (int)(gw_ / e.zoom)), 3);
                wchar_t s[16];
                swprintf(s, 16, L"%.1f x", e.zoom);
                text(g, s, gx_ + gw_ - 54, gy_ + 2, 50, 18, 11, accent());
            }
            if (e.point >= 0 && held.knob == k && e.point < (int)c.size()) {
                wchar_t at[64];
                swprintf(at, 64, L"%.2f s:  ", c[e.point].t * span);
                text(g, at + shown(c[e.point].v), gx_ + 6, gy_ + 2, 160, 20, 13, accent()); // over the graph's corner
            }
            // where the playing has got to, as a share of the way through
            if (head >= 0 && head >= e.left && head <= e.left + 1 / e.zoom) {
                Pen now(theme::color(theme::play), 2);
                const int x = screenX(e, head);
                g.DrawLine(&now, x, gy_, x, gy_ + gh_);
            }
            Hit area;
            area.r = RECT{gx_ - 8, gy_ - 6, gx_ + gw_ + 9, gy_ + gh_ + 7};
            area.graph = true;
            area.knob = k;
            hits_.push_back(area);
        }
        take(e, held);
        for (const Lane &l : e.lanes) // the window may have been resized under the mouse
            if (l.knob == held.knob) take(e, l);

        const int y = height - 34, w = std::min(80, (width - 28) / 9);
        const bool busy = showsStop(), playing = head >= 0;
        button(g, width - 14 - 3 * w - 8, y, w, 24, playing ? L"Stop" : L"Play", false, [this, playing] {
            if (playing) model_.silence();
            else model_.audition(model_.sound(kOut) ? kOut : kA); // the result, once there is one
        });
        const bool boxed = model_.inPatch(e.link);
        button(g, width - 14 - 2 * w - 4, y, w, 24, busy ? L"Stop" : L"Render", true, [this, busy, boxed] {
            if (busy) model_.stopRender(), model_.say("Stopped.");
            else if (boxed) model_.renderPatch();
            else model_.render();
        });
        button(g, width - 14 - w, y, w, 24, L"Close", false, [this, &e] { closeEnvelope(&e); });
        const int room = width - 14 - 3 * w - 8 - 24;
        text(g, L"Wheel zooms (Shift moves). Shift+drag: fine.", 14, y, room, 24, 11, dim());
    }

    void knob(Gdiplus::Graphics &g, int k) {
        knobAt(g, model_.link(), k, 320 + (k % 8) * 96, 278 + (k / 8) * 46, 94);
    }

    // one knob
    void knobAt(Gdiplus::Graphics &g, const Link &link, int k, int x, int y, int w) {
        const Param q = knobParam(link, k);
        const float v = link.knobs[k];
        const bool drawn = !link.curves[k].empty();
        bar(g, x, y, w, wide(q.name), drawn ? L"envelope" : number(toPlain(q, v), q), drawn ? 0.f : v, k, -1);
        if (drawn) { // the number no longer counts: a click anywhere opens the lines
            const unsigned id = link.id;
            hits_.back().knob = -1;
            hits_.back().click = [this, id, k] { openEnvelope(id, k); };
        }
        const size_t before = hits_.size();
        removeKnobButton(g, link, k, x, y, w); // drawn over the knob, and first in line for the click
        if (hits_.size() > before && before) std::swap(hits_[before - 1], hits_[before]);
    }

    // one button for the module: every knob of it that can move, in one window
    void envelopeButton(Gdiplus::Graphics &g, const Link &link, int x, int y, int w, int h) {
        const unsigned id = link.id;
        if (movable(id).empty()) return;
        int drawn = 0;
        for (const Curve &c : link.curves) drawn += !c.empty();
        std::wstring label = L"Envelopes";
        if (drawn) label += L"  (" + std::to_wstring(drawn) + L" drawn)";
        button(g, x, y, w, h, label, drawn > 0, [this, id] { openEnvelope(id, -1); });
    }

    // the places of the chain, four to a row
    void chain(Gdiplus::Graphics &g) {
        for (int i = 0; i < kLinks; i++) {
            const Link &l = model_.links[i];
            const int x = 320 + (i % 4) * 192, y = 196 + (i / 4) * 40;
            const bool here = i == model_.current;
            const std::wstring title = std::to_wstring(i + 1) + L".  " + wide(titleOf(l));
            button(g, x, y, 188, 21, title, here, [this, i] {
                model_.current = i;
                if (model_.selected() >= 0) group(procs()[model_.selected()].group);
            });
            hits_.back().tip = l.proc; // -1 for an empty place, which is none
            auto move = [this, i](int to) {
                model_.swapLinks(i, to);
                host_.dirty();
            };
            button(g, x, y + 23, 26, 15, L"<", false, [move, i] { if (i > 0) move(i - 1); });
            button(g, x + 28, y + 23, 26, 15, L">", false, [move, i] { if (i + 1 < kLinks) move(i + 1); });
            if (l.proc < 0) continue;
            button(g, x + 58, y + 23, 50, 15, l.bypass ? L"bypassed" : L"on", !l.bypass, [this, i] {
                model_.links[i].bypass = !model_.links[i].bypass;
                host_.dirty();
            });
            const Kind kind = procs()[l.proc].kind;
            if (model_.parallel && i < kBranch && (kind == Cross || kind == Pair || kind == Texture))
                button(g, x + 112, y + 23, 46, 15, l.fromBelow ? L"B:5-8" : L"B:file", l.fromBelow, [this, i] {
                    model_.links[i].fromBelow = !model_.links[i].fromBelow;
                    host_.dirty();
                });
            button(g, x + 162, y + 23, 26, 15, L"x", false, [this, i] {
                model_.fill(i, -1);
                host_.dirty();
            });
        }
    }

    // the height of each column of a picture, kept: a sound never changes once made
    struct Peaks {
        std::weak_ptr<const Sound> of;
        int width;
        std::vector<float> at;
        int ch = -1;
    };
    std::vector<Peaks> peaks_;

    // ch -1: the channels together. The loudest of all of them is 1, so they keep their balance
    const std::vector<float> &peaksOf(const std::shared_ptr<const Sound> &s, int w, int ch = -1) {
        for (size_t i = peaks_.size(); i-- > 0;) {
            if (peaks_[i].of.expired()) peaks_.erase(peaks_.begin() + i);
        }
        for (Peaks &p : peaks_)
            if (p.width == w && p.ch == ch && p.of.lock() == s) return p.at;
        if (peaks_.size() > 200) peaks_.erase(peaks_.begin());
        float top = 0.01f;
        std::vector<float> at(w, 0.f);
        const size_t n = s->frames();
        for (int i = 0; i < w; i++) {
            const size_t from = n * i / w, to = std::max(from + 1, n * (i + 1) / w);
            const size_t step = std::max<size_t>(1, (to - from) / 200);
            for (size_t k = from; k < to && k < n; k += step)
                for (size_t c = 0; c < s->ch.size(); c++) {
                    top = std::max(top, std::fabs(s->ch[c][k]));
                    if (ch < 0 || (int)c == ch) at[i] = std::max(at[i], std::fabs(s->ch[c][k]));
                }
        }
        for (float &v : at) v /= top;
        peaks_.push_back({s, w, std::move(at), ch});
        return peaks_.back().at;
    }

    void waveform(Gdiplus::Graphics &g, int x, int y, int w, int h, const std::shared_ptr<const Sound> &s) {
        Gdiplus::SolidBrush back(panel()), ink_(accent());
        g.FillRectangle(&back, x, y, w, h);
        if (!s || w <= 0) return;
        const Gdiplus::SmoothingMode was = g.GetSmoothingMode();
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        const int lanes = s->ch.size() > 1 && h >= 24 ? 2 : 1; // stereo: left above right
        for (int lane = 0; lane < lanes; lane++) {
            const std::vector<float> &at = peaksOf(s, w, lanes > 1 ? lane : -1);
            const int top = y + lane * h / lanes, tall = h / lanes;
            std::vector<Gdiplus::RectF> bars(w);
            for (int i = 0; i < w; i++) {
                const float half = at[i] * (tall / 2 - (lanes > 1 ? 1 : 2));
                bars[i] = Gdiplus::RectF((float)(x + i), top + tall / 2 - half - 0.5f, 1.f, 2 * half + 1);
            }
            g.FillRectangles(&ink_, bars.data(), w);
        }
        if (lanes > 1) {
            Gdiplus::SolidBrush between(theme::color(theme::edge));
            g.FillRectangle(&between, x, y + h / 2, w, 1);
        }
        g.SetSmoothingMode(was);
    }

    // ---- where A and B start and end ----

    // the whole file, what is cut away darkened, and a marker at each end to drag
    void cutPicture(Gdiplus::Graphics &g, int x, int y, int w, int h, int slot) {
        const auto s = model_.whole(slot);
        waveform(g, x, y, w, h, s);
        if (!s) return;
        const bool held = cutSlot_ == slot;
        const float from = held ? cutFrom_ : model_.cutFrom(slot), to = held ? cutTo_ : model_.cutTo(slot);
        const int a = x + (int)(from * w + 0.5f), b = x + (int)(to * w + 0.5f);
        Gdiplus::SolidBrush shade(theme::color(theme::bg, 185)), mark(theme::color(theme::play));
        if (a > x) g.FillRectangle(&shade, x, y, a - x, h);
        if (b < x + w) g.FillRectangle(&shade, b, y, x + w - b, h);
        g.FillRectangle(&mark, a - 1, y, 2, h);
        g.FillRectangle(&mark, a - 1, y, 8, 10);
        g.FillRectangle(&mark, b - 1, y, 2, h);
        g.FillRectangle(&mark, b - 7, y + h - 10, 8, 10);
        if (from > 0 || to < 1) {
            wchar_t at[64];
            swprintf(at, 64, L"%.2f to %.2f s", from * s->seconds(), to * s->seconds());
            text(g, at, x + w - 160, y + 1, 156, 16, 11, ink(), true);
        }
        Hit hit;
        hit.r = RECT{x - 8, y, x + w + 9, y + h};
        hit.cut = slot;
        hits_.push_back(hit);
    }
    // a press on a marker takes it, a press anywhere else starts marking a new part by
    // dragging across it; a right click gives the whole file back
    void takeCut(const Hit &hit, int x, bool right) {
        const int slot = hit.cut, left = hit.r.left + 8, width = hit.r.right - hit.r.left - 17;
        const float from = model_.cutFrom(slot), to = model_.cutTo(slot);
        const float toFrom = std::fabs(left + from * width - x), toTo = std::fabs(left + to * width - x);
        if (right) {
            model_.setCut(slot, 0, 1);
            host_.dirty();
            return;
        }
        cutSlot_ = slot, cutLeft_ = left, cutWidth_ = width, cutFrom_ = from, cutTo_ = to;
        cutEnd_ = toTo < toFrom || (toTo == toFrom && x > left + from * width);
        cutNew_ = std::min(toFrom, toTo) > 8;
        cutAt_ = x;
    }
    void moveCut(int x) {
        const float at = std::min(1.f, std::max(0.f, (float)(x - cutLeft_) / cutWidth_));
        if (cutNew_) {
            if (std::abs(x - cutAt_) <= 4) return; // a click alone changes nothing
            const float began = std::min(1.f, std::max(0.f, (float)(cutAt_ - cutLeft_) / cutWidth_));
            cutFrom_ = std::min(began, at), cutTo_ = std::max(began, at);
        } else if (cutEnd_) cutTo_ = std::max(at, cutFrom_ + 0.002f);
        else cutFrom_ = std::min(at, cutTo_ - 0.002f);
    }
    // the sound is cut once, when the marker is let go
    void endCut() {
        if (cutSlot_ < 0) return;
        const int slot = cutSlot_;
        cutSlot_ = -1;
        if (cutFrom_ != model_.cutFrom(slot) || cutTo_ != model_.cutTo(slot)) {
            model_.setCut(slot, cutFrom_, cutTo_);
            host_.dirty();
        }
    }

    // one of A, B and the render: its picture and its buttons
    void slot(Gdiplus::Graphics &g, int y, int which, const wchar_t *title) {
        auto s = model_.sound(which);
        std::wstring info = title;
        if (s) {
            wchar_t more[64];
            swprintf(more, 64, L"   %.2f s, %ls", s->seconds(), s->ch.size() > 1 ? L"stereo" : L"mono");
            info += L"   " + wide(model_.label(which)) + more;
        }
        text(g, info, 320, y, 520, 18, 12, s ? ink() : dim());
        if (which == kOut) waveform(g, 320, y + 20, 640, 66, s);
        else cutPicture(g, 320, y + 20, 640, 66, which);
        const int x = 968;
        if (which == kOut)
            button(g, x, y - 2, 118, 20, L"Clear render", false, [this] {
                model_.clearRender();
                host_.dirty();
            });
        button(g, x, y + 20, 58, 20, L"Play", false, [this, which] { model_.audition(which); });
        button(g, x + 60, y + 20, 58, 20, L"Stop", false, [this] { model_.silence(); });
        if (which != kOut) {
            button(g, x, y + 43, 118, 20, L"Load WAV...", false, [this, which] {
                wchar_t file[MAX_PATH] = L"";
                if (askFile(file, false)) load(which, file);
            });
            if (which == kA) {
                const bool on = model_.recording();
                button(g, x, y + 66, 118, 20, on ? L"Stop recording" : L"Record input", on, [this, on] {
                    model_.record(!on);
                    if (on) host_.dirty();
                });
            } else {
                button(g, x, y + 66, 118, 20, L"Clear", false, [this] {
                    model_.put(kB, Sound(), "");
                    host_.dirty();
                });
            }
        } else {
            button(g, x, y + 43, 118, 20, L"Save WAV...", false, [this] { save(kOut); });
            button(g, x, y + 66, 118, 20, L"Result to A", false, [this] {
                if (auto r = model_.sound(kOut)) {
                    model_.put(kA, *r, model_.label(kOut));
                    model_.say("The result is now A, ready for another pass.");
                    host_.dirty();
                } else {
                    model_.say("There is no result to send yet: press Render first.");
                }
            });
            if (s) {
                Gdiplus::SolidBrush b(panel());
                g.FillRectangle(&b, 842, y, 118, 18);
                text(g, L"drag to track", 842, y, 118, 18, 11, accent(), true);
                Hit drag;
                drag.r = RECT{320, y, 960, y + 86};
                drag.drag = which;
                hits_.push_back(drag);
            }
        }
    }

    void layout(Gdiplus::Graphics &g) {
        const int selected = model_.selected();
        const Proc *now = selected >= 0 ? &procs()[selected] : nullptr;
        prune(); // envelopes of processes that are no longer in the chain

        // left: the processes
        text(g, L"Spaghetti CDP", 14, 8, 200, 30, 20, accent());
        button(g, 172, 12, 90, 24, L"Patch view", false, [this] { openPatch(); });
        button(g, 266, 12, 44, 24, L"Info", info_, [this] { setInfo(!info_); });
        button(g, 756, 713, 178, 22, folderLabel(), false, [this] { pickFolder(); });
        button(g, 940, 713, 146, 22, std::wstring(L"Theme: ") + theme::kThemes[theme::current()].name, false,
               [this] { pickTheme(); });
        static const char *const groups[] = {"Waveset", "Extend", "Grain",    "Edit",       "Envelope", "Level",
                                             "Filter",  "Pitch",  "Spectral", "Spec pitch", "Formants", "Spec mix",
                                             "Cross",   "Voice",  "Space",    "Texture",    "Synth",    "Plugins"};
        for (int i = 0; i < (int)(sizeof(groups) / sizeof(*groups)); i++) {
            const char *name = groups[i];
            button(g, 14 + (i % 4) * 74, 42 + (i / 4) * 24, 72, 22, wide(name), group_ == name, [this, name] { group(name); });
        }
        std::vector<int> in;
        for (size_t i = 0; i < procs().size(); i++)
            if (group_ == procs()[i].group) in.push_back((int)i);
        const int rows = ((int)in.size() + 1) / 2, most = std::max(0, rows - kRows);
        scroll_ = std::min(most, std::max(0, scroll_));
        wchar_t count[96];
        swprintf(count, 96, L"%d processes%ls", (int)in.size(), most ? L", wheel to scroll" : L"");
        text(g, count, 14, 166, 296, 20, 12, dim());
        for (int n = scroll_ * 2; n < (int)in.size() && n < (scroll_ + kRows) * 2; n++) {
            const int i = in[n];
            button(g, 14 + (n % 2) * 146, kListTop + (n / 2 - scroll_) * kRowHeight, 144, 23, wide(procs()[i].name),
                   i == selected, [this, i] {
                       model_.choose(i);
                       host_.dirty();
                   });
            hits_.back().tip = i;
        }
        if (most) { // the scroll bar: click above or below the thumb to turn a page
            const int height = kRows * kRowHeight - 2, thumb = std::max(20, height * kRows / rows);
            const int at = kListTop + (height - thumb) * scroll_ / most;
            Gdiplus::SolidBrush back(panel()), bar(accent());
            g.FillRectangle(&back, 306, kListTop, 8, height);
            g.FillRectangle(&bar, 306, at, 8, thumb);
            Hit up_, down_;
            up_.r = RECT{304, kListTop, 316, at};
            up_.click = [this] { scroll_ -= kRows; };
            down_.r = RECT{304, at + thumb, 316, kListTop + height};
            down_.click = [this] { scroll_ += kRows; };
            hits_.push_back(up_);
            hits_.push_back(down_);
        }

        // right: the sounds
        slot(g, 10, kA, L"A");
        slot(g, 104, kB,
             !now                                      ? L"B"
             : model_.parallel && model_.current < kBranch && model_.link().fromBelow
                 ? L"B (this one takes the lower branch instead)"
             : now->kind == Cross || now->kind == Pair ? L"B (this one uses it)"
             : now->kind == Texture                    ? L"B (optional)"
             : now->kind == Make                       ? L"B (not used: this makes its own sound, so A is not needed either)"
                                                   : L"B (not used by this one)");

        // the chain, and the settings of the place being edited
        chain(g);
        for (size_t k = 0; now && k < model_.link().knobs.size(); k++) knob(g, (int)k);
        if (now) envelopeButton(g, model_.link(), 320, 380, 200, 26);
        if (now && now->kind == Hosted) {
            const int left = movable(model_.link().id).empty() ? 320 : 528; // beside Envelopes, once there are any
            pluginButtons(g, model_.link(), left, 380, 134, 26, 138, 0);
            settingButtons(g, model_.link(), left + 276, 380, 134, 26, 138, 0);
        }
        if (!now) text(g, L"Empty. Pick a process on the left to put it here.", 320, 278, 500, 42, 12, dim());
        else if (now->params.empty()) text(g, L"Nothing to set.", 320, 278, 200, 42, 12, dim());

        const bool busy = model_.rendering();
        button(g, 320, 426, 200, 40, busy ? L"Stop render" : L"Render", !busy, [this, busy] {
            if (busy) model_.stopRender(), model_.say("Stopped.");
            else model_.render();
        });
        button(g, 528, 426, 110, 40, L"Random", false, [this] { randomise(); });
        text(g, wide(model_.status()), 650, 424, 436, 46, 12, busy ? accent() : ink(), false, true);

        slot(g, 478, kOut, L"RESULT");

        // playing
        text(g, L"PLAYING", 320, 578, 200, 18, 11, dim());
        wchar_t s[32];
        swprintf(s, 32, L"%.2f", (double)model_.level);
        bar(g, 320, 598, 120, L"level", s, settingNorm(kLevel), -1, kLevel);
        swprintf(s, 32, L"%.3f", (double)model_.attack);
        bar(g, 444, 598, 120, L"attack s", s, settingNorm(kAttack), -1, kAttack);
        swprintf(s, 32, L"%.3f", (double)model_.release);
        bar(g, 568, 598, 120, L"release s", s, settingNorm(kRelease), -1, kRelease);
        const bool loop = model_.loop;
        button(g, 692, 598, 120, 42, L"Loop", loop, [this, loop] { setSetting(kLoop, loop ? 0.f : 1.f); });

        // routing
        text(g, L"ROUTING", 828, 578, 200, 18, 11, dim());
        const bool split = model_.parallel;
        button(g, 828, 598, 120, 42, split ? L"Parallel" : L"Series", split, [this, split] {
            model_.parallel = !split;
            host_.dirty();
        });
        if (split) {
            const float m = model_.mix;
            swprintf(s, 32, L"%.0f : %.0f", std::min(1.f, 2 * (1 - m)) * 100, std::min(1.f, 2 * m) * 100);
            bar(g, 952, 598, 134, L"mix  top : bottom", s, m, kMixKnob, -1);
        }

        text(g, L"MIDI notes play the result (A until there is one). Note 60 (C4 in Reaper) is the original pitch.", 320, 654, 760, 20, 12, dim());
        text(g, L"Drag controls up or down. Shift: fine. Right click: reset. Wheel: one step. Envelopes: draw how controls move. Drop a WAV on A or B.", 320, 674, 760, 20, 12, dim());
        text(g, split ? L"Parallel: 1-4 and 5-8 both start from A, then mix. An empty row is A untouched. B:5-8 takes B from that row."
                   : L"Chain: the sound runs from 1 to 8. Click a place, then pick its process. < > move it, x empties it.", 320, 694, 760, 20, 12, dim());
        text(g, L"Runs the Composers Desktop Project programs (LGPL 2.1). Processes after CDP.sc by Bjarni Gunnarsson. Unofficial.",
             14, 714, 900, 20, 11, dim());
    }

    void redraw() {
        stale_ = patchStale_ = true;
        if (patchWin_) InvalidateRect(patchWin_, NULL, FALSE);
        if (window_) InvalidateRect(window_, NULL, FALSE);
    }

    void repaint() {
        redraw();
        for (auto &e : envs_)
            if (e->window) InvalidateRect(e->window, NULL, FALSE);
    }

    Env *findEnvelope(unsigned link) {
        for (auto &e : envs_)
            if (e->link == link) return e.get();
        return nullptr;
    }

    // a window of its own over the DAW's for each module, to be moved and sized as wanted
    void openEnvelope(unsigned link, int knob) {
        Env *e = findEnvelope(link);
        if (!e) {
            envs_.push_back(std::make_unique<Env>());
            e = envs_.back().get();
            e->editor = this, e->link = link;
        }
        e->knob = knob;
        if (!window_) return; // a test without a window draws it by hand
        if (!e->window) {
            WNDCLASSW wc = {};
            wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
            wc.lpfnWndProc = popupProc;
            wc.hInstance = thisModule();
            wc.lpszClassName = L"CdpRenderEnvelope";
            wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            RegisterClassW(&wc);
            // as large as its lanes ask for, or as one like it was left, and on the screen
            const int lanes = (int)movable(link).size();
            SIZE size = {laneColumns(lanes) > 1 ? 1200 : 820, std::max(440, 110 + 170 * laneRows(lanes))};
            if (sizes_.count(lanes)) size = sizes_[lanes];
            RECT over;
            GetWindowRect(window_, &over);
            MONITORINFO screen = {sizeof(screen)};
            GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &screen);
            const RECT &work = screen.rcWork;
            size.cx = std::min(size.cx, work.right - work.left);
            size.cy = std::min(size.cy, work.bottom - work.top);
            if (!placed_) // the first time: over the middle of the plugin
                place_ = POINT{(over.left + over.right) / 2 - size.cx / 2, over.top + 60};
            const int step = 32 * (int)((envs_.size() - 1) % 8); // so that they do not hide each other
            const int x = std::max(work.left, std::min(place_.x + step, work.right - size.cx));
            const int y = std::max(work.top, std::min(place_.y + step, work.bottom - size.cy));
            const std::wstring title = L"Envelopes: " + wide(procs()[model_.linkById(link)->proc].name);
            CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, title.c_str(),
                            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, x, y, size.cx, size.cy,
                            model_.inPatch(link) && patchWin_ ? patchWin_ : GetAncestor(window_, GA_ROOT), NULL,
                            wc.hInstance, e); // e->window is set as it is made
            if (!e->window) return;
        }
        ShowWindow(e->window, SW_SHOW);
        SetActiveWindow(e->window);
        InvalidateRect(e->window, NULL, FALSE);
    }

    void closeEnvelope(Env *which) {
        for (size_t i = 0; i < envs_.size(); i++) {
            if (envs_[i].get() != which) continue;
            std::unique_ptr<Env> gone = std::move(envs_[i]);
            envs_.erase(envs_.begin() + i);
            if (gone->window) {
                RECT was; // the next one opens where this was left
                GetWindowRect(gone->window, &was);
                const int step = 32 * (int)(i % 8);
                place_ = POINT{was.left - step, was.top - step}, placed_ = true;
                if (!gone->lanes.empty()) sizes_[(int)gone->lanes.size()] = SIZE{was.right - was.left, was.bottom - was.top};
                SetWindowLongPtrW(gone->window, GWLP_USERDATA, 0);
                DestroyWindow(gone->window);
            }
            break;
        }
        redraw();
    }

    void prune() {
        for (size_t i = envs_.size(); i-- > 0;)
            if (!model_.linkById(envs_[i]->link)) closeEnvelope(envs_[i].get());
    }

    static LRESULT CALLBACK popupProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) {
            Env *made = (Env *)((CREATESTRUCTW *)lp)->lpCreateParams;
            SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)made);
            made->window = w;
        }
        Env *e = (Env *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (!e) return DefWindowProcW(w, m, wp, lp);
        Editor *editor = e->editor; // e may be gone after a click
        switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            RECT size;
            GetClientRect(w, &size);
            const int width = std::max(1L, size.right), height = std::max(1L, size.bottom);
            BITMAPINFOHEADER head = {sizeof(head), width, -height, 1, 32, BI_RGB};
            void *bits = NULL;
            HDC mem = CreateCompatibleDC(dc);
            if (HBITMAP bmp = CreateDIBSection(dc, (BITMAPINFO *)&head, DIB_RGB_COLORS, &bits, NULL, 0)) {
                HGDIOBJ old = SelectObject(mem, bmp);
                {
                    Gdiplus::Bitmap on(width, height, width * 4, PixelFormat32bppPARGB, (BYTE *)bits);
                    Gdiplus::Graphics g(&on);
                    editor->paintEnvelope(*e, g, width, height);
                    g.Flush(Gdiplus::FlushIntentionSync);
                }
                BitBlt(dc, 0, 0, width, height, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old);
                DeleteObject(bmp);
            }
            DeleteDC(mem);
            EndPaint(w, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_GETMINMAXINFO: {
            const int lanes = (int)editor->movable(e->link).size();
            ((MINMAXINFO *)lp)->ptMinTrackSize = POINT{laneColumns(lanes) > 1 ? 1000 : 560, std::max(300, 110 + 64 * laneRows(lanes))};
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            SetCapture(w);
            editor->envelopeDown(*e, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), m == WM_RBUTTONDOWN || m == WM_RBUTTONDBLCLK);
            editor->repaint();
            return 0;
        case WM_MOUSEMOVE:
            if (e->point >= 0 || e->bending >= 0) {
                editor->envelopeMove(*e, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), (wp & MK_SHIFT) != 0);
                editor->repaint();
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            ReleaseCapture(); // ends the drag below
            editor->letGo();
            editor->repaint();
            return 0;
        case WM_CAPTURECHANGED: editor->envelopeUp(*e); return 0;
        case WM_MOUSEWHEEL: {
            POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(w, &p);
            editor->zoomEnvelope(*e, p.x, p.y, GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA, (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) != 0);
            editor->repaint();
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) editor->closeEnvelope(e);
            return 0;
        case WM_CLOSE: editor->closeEnvelope(e); return 0;
        case WM_NCDESTROY:
            e->window = NULL; // the DAW's window took it along
            break;
        }
        return DefWindowProcW(w, m, wp, lp);
    }

    void close() {
        forgetTip();
        closePatch(false); // the host's window is going: nothing to give back to it
        UnregisterClassW(L"CdpRenderPatch", thisModule());
        while (!envs_.empty()) closeEnvelope(envs_.back().get());
        UnregisterClassW(L"CdpRenderEnvelope", thisModule()); // fails while another instance has one open
        if (window_) {
            up();
            DestroyWindow(window_);
            window_ = NULL;
        }
        if (still_) DeleteObject(still_), still_ = NULL;
        if (token_) {
            Gdiplus::GdiplusShutdown(token_);
            token_ = 0;
        }
    }

    void compose(HDC dc) {
        Editor *e = this;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, kWidth, kHeight);
        HGDIOBJ old = SelectObject(mem, bmp);
        // the window as last laid out is kept, and the playhead drawn over a copy
        HDC still = CreateCompatibleDC(dc);
        if (!e->still_) e->still_ = CreateCompatibleBitmap(dc, kWidth, kHeight), e->stale_ = true;
        HGDIOBJ before = SelectObject(still, e->still_);
        if (e->stale_) e->stale_ = false, e->paintStill(still);
        BitBlt(mem, 0, 0, kWidth, kHeight, still, 0, 0, SRCCOPY);
        SelectObject(still, before);
        DeleteDC(still);
        e->paintHead(mem);
        BitBlt(dc, 0, 0, kWidth, kHeight, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
    }

#include "patch_view.inl"
#include "mod_view.inl"
#include "info_view.inl"

  private:
    static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        Editor *e = (Editor *)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (!e) return DefWindowProcW(w, m, wp, lp);
        switch (m) {
        case WM_PRINTCLIENT: e->compose((HDC)wp); return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            e->compose(dc);
            EndPaint(w, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_TIMER:
            if (wp == kTipTimer) {
                e->showTip(w);
                return 0;
            }
            if (!e->model_.editing.empty() && e->model_.pollEditors()) e->host_.dirty();
            e->autoTick(GetTickCount());
            if (e->seen_ != e->model_.changed.load() || e->themeSeen_ != theme::current()) {
                e->seen_ = e->model_.changed.load();
                e->themeSeen_ = theme::current();
                e->repaint();
            }
            e->countRender(GetTickCount64());
            e->captureTick(GetTickCount64());
            if (int slot; e->head_ != e->model_.playing(slot) + 2 * slot) {
                e->head_ = e->model_.playing(slot) + 2 * slot;
                InvalidateRect(w, NULL, FALSE); // not redraw(): only the line has moved
                if (e->patchWin_) InvalidateRect(e->patchWin_, NULL, FALSE);
                for (auto &env : e->envs_)
                    if (env->window) InvalidateRect(env->window, NULL, FALSE);
            }
            return 0;
        case WM_DROPFILES: {
            HDROP drop = (HDROP)wp;
            wchar_t file[MAX_PATH] = L"";
            POINT at = {};
            DragQueryPoint(drop, &at);
            if (DragQueryFileW(drop, 0, file, MAX_PATH)) e->loadByUser(at.y >= 104 && at.y < 196 ? kB : kA, file);
            DragFinish(drop);
            e->repaint();
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            e->hideTip();
            SetCapture(w);
            e->down(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), m == WM_RBUTTONDOWN || m == WM_RBUTTONDBLCLK);
            e->repaint();
            return 0;
        case WM_MOUSEMOVE:
            e->move(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), (wp & MK_SHIFT) != 0);
            if (e->knob_ != -1 || e->setting_ >= 0 || e->cutSlot_ >= 0) e->repaint();
            e->hover(w, wp & (MK_LBUTTON | MK_RBUTTON) ? kNoTip : e->tipAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)));
            return 0;
        case WM_MOUSELEAVE: e->forgetTip(); return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            ReleaseCapture();
            e->up();
            e->letGo();
            e->repaint();
            return 0;
        case WM_CAPTURECHANGED: e->up(); return 0;
        case WM_MOUSEWHEEL: {
            POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(w, &p);
            e->forgetTip();
            e->wheel(p.x, p.y, GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA);
            e->repaint();
            return 0;
        }
        }
        return DefWindowProcW(w, m, wp, lp);
    }

    Model &model_;
    Host &host_;
    HWND window_ = NULL;
    int themeSeen_ = theme::current();
    // how long the module being rendered has been at it, for its own line of text
    unsigned timed_ = 0;
    ULONGLONG timedFrom_ = 0;
    int timedSeconds_ = 0;
    ULONG_PTR token_ = 0;
    std::vector<Hit> hits_;
    int resume_ = -1; // what an envelope edit silenced
    int editMode_ = editModeSaved();
    double resumeAt_ = 0, editShare_ = -1; // the second: how far along the edit was made
    std::string group_;
    int scroll_ = 0;
    std::vector<std::unique_ptr<Env>> envs_;
    POINT place_ = {};
    bool placed_ = false;
    std::map<int, SIZE> sizes_; // by the number of lanes
    int cutSlot_ = -1, cutLeft_ = 0, cutWidth_ = 1;
    bool cutEnd_ = false, cutNew_ = false;
    int cutAt_ = 0;
    float cutFrom_ = 0, cutTo_ = 1;
    int knob_ = -1, setting_ = -1, dragSlot_ = -1, lastY_ = 0, pressX_ = 0, pressY_ = 0;
    unsigned seen_ = 0;
    float head_ = -1;
    HBITMAP still_ = NULL;
    bool stale_ = true;
    std::mt19937 random_{std::random_device{}()};
};

} // namespace cdp
