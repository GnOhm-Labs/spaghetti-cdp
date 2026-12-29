// cdp-vsthost.exe: loads one VST3 effect and does one job with it (see vst.h). Its own
// program so that a plugin that crashes or hangs cannot take the DAW with it.
#include <windows.h>
#include <shellapi.h>

#include <map>
#include <mutex>
#include <sstream>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include "vst.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using cdp::Sound;

void *moduleHandle = nullptr; // the SDK expects a plugin DLL to define it; this is a program

namespace {

int fail(const std::string &why) {
    printf("error: %s\n", why.c_str());
    fflush(stdout);
    return 1;
}

// what the plugin's window tells us about knobs being turned
class Handler : public IComponentHandler {
  public:
    std::map<ParamID, ParamValue> turned;
    bool dirty = false;
    std::mutex m;
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue v) override {
        std::lock_guard<std::mutex> lock(m);
        turned[id] = v;
        dirty = true;
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override {
        dirty = true;
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
        QUERY_INTERFACE(iid, obj, FUnknown::iid, IComponentHandler)
        QUERY_INTERFACE(iid, obj, IComponentHandler::iid, IComponentHandler)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1000; }
    uint32 PLUGIN_API release() override { return 1000; }
};

struct Loaded {
    VST3::Hosting::Module::Ptr module;
    IPtr<IComponent> component;
    IPtr<IAudioProcessor> processor;
    IPtr<IEditController> controller;
    bool separate = false; // the controller is an object of its own
    Handler handler;
    int inCh = 2, outCh = 2;
};

HostApplication gHost;

bool load(const std::wstring &path, const std::wstring &cidText, Loaded &p, std::string &error) {
    p.module = VST3::Hosting::Module::create(cdp::vst::toUtf8(path), error);
    if (!p.module) return false;
    auto id = VST3::UID::fromString(cdp::vst::toUtf8(cidText));
    if (!id) return error = "Not a plugin class.", false;
    const auto &factory = p.module->getFactory();
    factory.setHostContext(static_cast<IHostApplication *>(&gHost));
    p.component = factory.createInstance<IComponent>(*id);
    if (!p.component || p.component->initialize(static_cast<IHostApplication *>(&gHost)) != kResultOk)
        return error = "The plugin would not start.", false;
    p.processor = FUnknownPtr<IAudioProcessor>(p.component);
    if (!p.processor) return error = "That is not an audio effect.", false;
    p.controller = FUnknownPtr<IEditController>(p.component);
    if (!p.controller) {
        TUID other;
        if (p.component->getControllerClassId(other) == kResultOk) {
            p.controller = factory.createInstance<IEditController>(VST3::UID::fromTUID(other));
            if (p.controller && p.controller->initialize(static_cast<IHostApplication *>(&gHost)) == kResultOk) p.separate = true;
            else p.controller = nullptr;
        }
    }
    if (p.controller) p.controller->setComponentHandler(&p.handler);
    if (p.separate) {
        FUnknownPtr<Steinberg::Vst::IConnectionPoint> a(p.component), b(p.controller);
        if (a && b) a->connect(b), b->connect(a);
    }
    return true;
}

// the state file: "CDPS", then the processor's part and the controller's, each with its length
std::string takeState(Loaded &p) {
    std::string out = "CDPS";
    auto part = [&](MemoryStream &s, bool ok) {
        const uint32_t n = ok ? (uint32_t)s.getSize() : 0;
        out.append((const char *)&n, 4);
        if (n) out.append(s.getData(), n);
    };
    MemoryStream component, controller;
    const bool a = p.component->getState(&component) == kResultOk;
    part(component, a);
    const bool b = p.controller && p.controller->getState(&controller) == kResultOk;
    part(controller, b);
    return out;
}

void giveState(Loaded &p, const std::string &state) {
    if (state.size() < 12 || state.compare(0, 4, "CDPS") != 0) return;
    size_t at = 4;
    auto part = [&](std::string &out) {
        uint32_t n = 0;
        if (at + 4 > state.size()) return false;
        memcpy(&n, state.data() + at, 4);
        at += 4;
        if (n > state.size() - at) return false;
        out = state.substr(at, n);
        at += n;
        return true;
    };
    std::string component, controller;
    if (!part(component) || !part(controller)) return;
    if (!component.empty()) {
        MemoryStream s(&component[0], (TSize)component.size());
        p.component->setState(&s);
        if (p.controller) {
            s.seek(0, IBStream::kIBSeekSet, nullptr);
            p.controller->setComponentState(&s);
        }
    }
    if (!controller.empty() && p.controller) {
        MemoryStream s(&controller[0], (TSize)controller.size());
        p.controller->setState(&s);
    }
}

const int kBlock = 512;

bool ready(Loaded &p, double rate, std::string &error) {
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    const int32 ins = p.component->getBusCount(kAudio, kInput), outs = p.component->getBusCount(kAudio, kOutput);
    if (ins < 1 || outs < 1) return error = "That plugin takes no sound in (an instrument?).", false;
    std::vector<SpeakerArrangement> in(ins), out(outs);
    for (int i = 0; i < ins; i++) p.processor->getBusArrangement(kInput, i, in[i]);
    for (int i = 0; i < outs; i++) p.processor->getBusArrangement(kOutput, i, out[i]);
    in[0] = out[0] = stereo;
    p.processor->setBusArrangements(in.data(), ins, out.data(), outs); // it may refuse: then as it is
    SpeakerArrangement a = stereo, b = stereo;
    p.processor->getBusArrangement(kInput, 0, a);
    p.processor->getBusArrangement(kOutput, 0, b);
    p.inCh = SpeakerArr::getChannelCount(a), p.outCh = SpeakerArr::getChannelCount(b);
    if (p.inCh < 1 || p.outCh < 1) return error = "That plugin takes no sound in.", false;
    for (int i = 0; i < ins; i++) p.component->activateBus(kAudio, kInput, i, i == 0);
    for (int i = 0; i < outs; i++) p.component->activateBus(kAudio, kOutput, i, i == 0);
    ProcessSetup setup = {kOffline, kSample32, kBlock, rate};
    if (p.processor->setupProcessing(setup) != kResultOk) return error = "The plugin refused this sample rate.", false;
    if (p.component->setActive(true) != kResultOk) return error = "The plugin would not start.", false;
    p.processor->setProcessing(true);
    return true;
}

// one block through; `in` may be null (silence), `out` null (thrown away)
bool block(Loaded &p, const Sound *in, size_t at, int frames, Sound *out, double rate, double bpm, ParameterChanges *changes) {
    const int32 ins = p.component->getBusCount(kAudio, kInput), outs = p.component->getBusCount(kAudio, kOutput);
    std::vector<std::vector<float>> data;
    std::vector<std::vector<float *>> pointers;
    std::vector<AudioBusBuffers> buses[2];
    for (int dir = 0; dir < 2; dir++) {
        const int32 count = dir ? outs : ins;
        for (int i = 0; i < count; i++) {
            SpeakerArrangement a = SpeakerArr::kStereo;
            p.processor->getBusArrangement(dir ? kOutput : kInput, i, a);
            const int channels = SpeakerArr::getChannelCount(a);
            std::vector<float *> ptr;
            for (int c = 0; c < channels; c++) {
                data.emplace_back(kBlock, 0.f);
                ptr.push_back(data.back().data()); // moving the vector keeps its storage
                if (!dir && i == 0 && in) {
                    const std::vector<float> &from = in->ch[std::min(c, (int)in->ch.size() - 1)];
                    for (int k = 0; k < frames && at + k < from.size(); k++) ptr.back()[k] = from[at + k];
                }
            }
            pointers.push_back(std::move(ptr));
            AudioBusBuffers bus;
            bus.numChannels = channels;
            bus.channelBuffers32 = pointers.back().data();
            buses[dir].push_back(bus);
        }
    }
    ProcessContext context = {};
    context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                    ProcessContext::kProjectTimeMusicValid | ProcessContext::kBarPositionValid | ProcessContext::kContTimeValid;
    context.sampleRate = rate;
    context.projectTimeSamples = context.continousTimeSamples = (TSamples)at;
    context.tempo = bpm;
    // beat and bar count from the start of the sound, so a render does not depend on where it is used
    context.projectTimeMusic = at / (double)rate * bpm / 60; // in quarter notes
    context.barPositionMusic = std::floor(context.projectTimeMusic / 4) * 4;
    context.timeSigNumerator = context.timeSigDenominator = 4;
    ProcessData d;
    d.processMode = kOffline;
    d.symbolicSampleSize = kSample32;
    d.numSamples = frames;
    d.numInputs = ins, d.numOutputs = outs;
    d.inputs = buses[0].data(), d.outputs = buses[1].data();
    d.processContext = &context;
    d.inputParameterChanges = changes;
    if (p.processor->process(d) != kResultOk) return false;
    if (out)
        for (size_t c = 0; c < out->ch.size(); c++) {
            const float *from = buses[1][0].channelBuffers32[std::min((int)c, buses[1][0].numChannels - 1)];
            for (int k = 0; k < frames; k++) out->ch[c].push_back(std::isfinite(from[k]) ? from[k] : 0.f);
        }
    return true;
}

void stop(Loaded &p) {
    if (p.processor) p.processor->setProcessing(false);
    if (p.component) p.component->setActive(false);
}

// the settings the box has taken over
struct Moves {
    std::vector<cdp::vst::Track> tracks;
    void read(const std::wstring &path) {
        std::string text;
        if (!cdp::vst::readFile(path, text, 1u << 22)) return;
        std::istringstream in(text);
        cdp::vst::Track t;
        size_t n = 0;
        while (tracks.size() < 16 && in >> t.id >> t.span >> n && n > 0 && n < 100000) {
            t.points.assign(n, {0.f, 0.f});
            for (auto &p : t.points) in >> p.first >> p.second;
            if (in) tracks.push_back(t);
        }
    }
    static double at(const cdp::vst::Track &t, double seconds) {
        const float x = (float)(t.span > 0 ? seconds / t.span : 0);
        const auto &p = t.points;
        if (x <= p.front().first) return p.front().second;
        for (size_t i = 1; i < p.size(); i++)
            if (x <= p[i].first) {
                const float w = p[i].first - p[i - 1].first;
                return w > 0 ? p[i - 1].second + (p[i].second - p[i - 1].second) * (x - p[i - 1].first) / w : p[i].second;
            }
        return p.back().second;
    }
    // a point every 64 samples of the block
    void fill(ParameterChanges &changes, size_t from, int frames, double rate) const {
        changes.clearQueue();
        for (const auto &t : tracks) {
            int32 index = 0, point = 0;
            IParamValueQueue *q = changes.addParameterData(t.id, index);
            if (!q) continue;
            double last = -1;
            for (int k = 0; k < frames; k += 64) {
                const double v = std::min(1.0, std::max(0.0, at(t, (from + k) / rate)));
                if (v != last || k == 0) q->addPoint(k, v, point), last = v;
            }
        }
    }
    void start(Loaded &p) const { // the window's side of the plugin is told too
        for (const auto &t : tracks)
            if (p.controller) p.controller->setParamNormalized(t.id, at(t, 0));
    }
};

// a plugin that will not shut down cleanly must not cost a finished job
[[noreturn]] void leave(int code) {
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), code);
    for (;;) Sleep(1000);
}

int classes(const std::wstring &path, const std::wstring &out) {
    std::string error;
    auto module = VST3::Hosting::Module::create(cdp::vst::toUtf8(path), error);
    if (!module) return fail(error);
    std::string list;
    for (const auto &c : module->getFactory().classInfos()) {
        if (c.category() != kVstAudioEffectClass) continue;
        std::string name = c.name();
        for (char &ch : name)
            if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
        list += c.ID().toString() + "\t" + name + "\t" + c.subCategoriesString() + "\n";
    }
    if (!cdp::vst::writeFile(out, list)) return fail("Cannot write the list.");
    leave(0);
}

// many plugins take their settings in through window messages, some on a timer: without
// this they process as if not yet set up (an echo with no echoes)
void pump(DWORD ms) {
    const ULONGLONG end = GetTickCount64() + ms;
    do {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) TranslateMessage(&msg), DispatchMessageW(&msg);
        if (ms) Sleep(5);
    } while (GetTickCount64() < end);
}

int params(wchar_t **a) { // plugin class state out
    std::string error, state, list;
    Loaded p;
    if (!load(a[0], a[1], p, error)) return fail(error);
    if (std::wstring(a[2]) != L"-" && cdp::vst::readFile(a[2], state, cdp::vst::kMostState)) giveState(p, state);
    pump(300);
    const int32 count = p.controller ? p.controller->getParameterCount() : 0;
    for (int32 i = 0; i < count && i < 5000; i++) {
        ParameterInfo q = {};
        if (p.controller->getParameterInfo(i, q) != kResultOk) continue;
        if (!(q.flags & ParameterInfo::kCanAutomate) || (q.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsBypass | (1 << 4)))) continue;
        std::string name = cdp::vst::toUtf8((const wchar_t *)q.title);
        for (char &ch : name)
            if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
        list += std::to_string(q.id) + "\t" + std::to_string(p.controller->getParamNormalized(q.id)) + "\t" + name + "\n";
    }
    if (!cdp::vst::writeFile(a[3], list)) return fail("Cannot write the list.");
    leave(0);
}

int render(wchar_t **a) { // plugin class state in out tail bpm moves
    std::string error, state;
    Sound in;
    if (!cdp::readWav(a[3], in) || in.empty()) return fail("Cannot read the sound.");
    Loaded p;
    if (!load(a[0], a[1], p, error)) return fail(error);
    if (std::wstring(a[2]) != L"-" && cdp::vst::readFile(a[2], state, cdp::vst::kMostState)) giveState(p, state);
    const double rate = in.rate, tail = std::min(60.0, std::max(0.0, _wtof(a[5]))), bpm = _wtof(a[6]);
    if (!ready(p, rate, error)) return fail(error);
    Moves moves;
    moves.read(a[7]);
    ParameterChanges changes;
    if (!moves.tracks.empty()) {
        moves.start(p);
        moves.fill(changes, 0, kBlock, rate);
        block(p, nullptr, 0, kBlock, nullptr, rate, bpm, &changes);
    }
    const size_t late = p.processor->getLatencySamples(); // what comes out late is moved back
    if (late > (size_t)rate * 20) return fail("The plugin's delay is too long.");
    const size_t total = in.frames() + (size_t)(tail * rate) + late;
    pump(150); // long enough for that, and the most of a short render's time when it was 600
    Sound out;
    out.rate = in.rate;
    out.ch.resize(std::min(2, p.outCh));
    for (size_t at = 0; at < total; pump(0), at += kBlock) {
        const int frames = (int)std::min((size_t)kBlock, total - at);
        moves.fill(changes, at, frames, rate);
        if (!block(p, &in, at, frames, &out, rate, bpm, moves.tracks.empty() ? nullptr : &changes))
            return fail("The plugin failed while processing.");
    }
    for (auto &ch : out.ch) ch.erase(ch.begin(), ch.begin() + late);
    if (!cdp::writeWav(a[4], out)) return fail("Cannot write the sound.");
    stop(p);
    leave(0);
}

// ---- the plugin's own window ----

struct Window : public IPlugFrame {
    HWND hwnd = NULL;
    IPtr<IPlugView> view;
    Loaded *p = nullptr;
    std::wstring state;
    std::string kept;
    ParameterChanges changes;
    int ticks = 0;
    // Some plugins run on a clock and change their saved settings by themselves, which would
    // start a render again and again. So settings are only taken after the person has used
    // the window. (Hidden, for the tests, there is nobody: every change is taken.)
    bool hidden = false, used = false;
    ULONGLONG usedAt = 0;
    void touched() { used = true, usedAt = GetTickCount64(); }
    void watch() { // a button held over one of this process's windows, menus of the plugin's included
        if (!((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000)) return;
        POINT at;
        DWORD owner = 0;
        if (GetCursorPos(&at)) GetWindowThreadProcessId(WindowFromPoint(at), &owner);
        if (owner == GetCurrentProcessId()) touched();
    }
    void note(const std::map<ParamID, ParamValue> &turned) { // for the box to follow, or to take up
        std::string lines;
        for (auto &t : turned)
            for (int32 i = 0, n = p->controller->getParameterCount(); i < n; i++) {
                ParameterInfo q = {};
                if (p->controller->getParameterInfo(i, q) != kResultOk || q.id != t.first) continue;
                if (q.flags & ParameterInfo::kIsBypass) break;
                lines += std::to_string(t.first) + "\t" + std::to_string(t.second) + "\t" + cdp::vst::toUtf8((const wchar_t *)q.title) + "\n";
                break;
            }
        if (lines.empty()) return;
        if (FILE *f = _wfopen((state + L".touched").c_str(), L"ab")) fwrite(lines.data(), 1, lines.size(), f), fclose(f);
    }

    void client(int w, int h) {
        RECT r = {0, 0, w, h};
        AdjustWindowRectEx(&r, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE, 0);
        SetWindowPos(hwnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    }
    tresult PLUGIN_API resizeView(IPlugView *v, ViewRect *r) override {
        if (!v || !r) return kInvalidArgument;
        client(r->getWidth(), r->getHeight());
        v->onSize(r);
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
        QUERY_INTERFACE(iid, obj, FUnknown::iid, IPlugFrame)
        QUERY_INTERFACE(iid, obj, IPlugFrame::iid, IPlugFrame)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1000; }
    uint32 PLUGIN_API release() override { return 1000; }

    void save() {
        const std::string now = takeState(*p);
        if (now == kept || now.size() > cdp::vst::kMostState) return;
        const std::wstring part = state + L".part";
        if (cdp::vst::writeFile(part, now) && MoveFileExW(part.c_str(), state.c_str(), MOVEFILE_REPLACE_EXISTING)) kept = now;
    }
    void tick() {
        // knobs turned in the window reach the processor only through a block of sound
        changes.clearQueue();
        std::map<ParamID, ParamValue> turned;
        {
            std::lock_guard<std::mutex> lock(p->handler.m);
            turned.swap(p->handler.turned);
        }
        for (auto &t : turned) {
            int32 index = 0, point = 0;
            if (IParamValueQueue *q = changes.addParameterData(t.first, index)) q->addPoint(0, t.second, point);
        }
        watch();
        if (!turned.empty() && (hidden || (usedAt && GetTickCount64() - usedAt < 3000))) note(turned);
        Sound nothing;
        block(*p, nullptr, 0, kBlock, nullptr, 48000, 120, &changes);
        if (++ticks % 15 == 0 && (hidden || (used && GetTickCount64() - usedAt > 600))) save(), used = false;
    }
};

LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Window *w = (Window *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (w && m == WM_TIMER) return w->tick(), 0;
    if (w && m == WM_SIZE && w->view && wp != SIZE_MINIMIZED) {
        ViewRect r(0, 0, LOWORD(lp), HIWORD(lp));
        if (w->view->canResize() == kResultTrue) w->view->onSize(&r);
    }
    if (m == WM_CLOSE) return PostQuitMessage(0), 0;
    return DefWindowProcW(h, m, wp, lp);
}

int edit(wchar_t **a, bool hidden) { // plugin class state title values
    std::string error, state;
    Loaded p;
    if (!load(a[0], a[1], p, error)) return fail(error);
    if (cdp::vst::readFile(a[2], state, cdp::vst::kMostState)) giveState(p, state);
    if (!ready(p, 48000, error)) return fail(error);
    if (!p.controller) return fail("That plugin has no window.");
    Moves moves; // the box's knobs show in the window
    moves.read(a[4]);
    if (!moves.tracks.empty()) {
        ParameterChanges changes;
        moves.start(p);
        moves.fill(changes, 0, kBlock, 48000);
        block(p, nullptr, 0, kBlock, nullptr, 48000, 120, &changes);
    }
    Window w;
    w.p = &p;
    w.state = a[2];
    w.hidden = hidden;
    w.view = owned(p.controller->createView(ViewType::kEditor));
    if (!w.view || w.view->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) return fail("That plugin has no window.");
    ViewRect size;
    w.view->getSize(&size);
    WNDCLASSW c = {};
    c.lpfnWndProc = wndProc;
    c.hInstance = GetModuleHandleW(NULL);
    c.lpszClassName = L"cdp-vsthost";
    c.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&c);
    const bool grows = w.view->canResize() == kResultTrue;
    w.hwnd = CreateWindowExW(0, c.lpszClassName, a[3], grows ? WS_OVERLAPPEDWINDOW : WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             CW_USEDEFAULT, CW_USEDEFAULT, 400, 300, NULL, NULL, c.hInstance, NULL);
    w.client(size.getWidth(), size.getHeight());
    w.view->setFrame(&w);
    if (w.view->attached(w.hwnd, kPlatformTypeHWND) != kResultOk) return fail("The plugin's window would not open.");
    SetWindowLongPtrW(w.hwnd, GWLP_USERDATA, (LONG_PTR)&w);
    if (hidden || state.empty()) w.save(); // a box with no settings yet gets the ones it opens with
    else w.kept = takeState(p); // as it opens: nothing has been changed yet
    if (!hidden) {
        ShowWindow(w.hwnd, SW_SHOW);
        SetForegroundWindow(w.hwnd);
    }
    SetTimer(w.hwnd, 1, 33, NULL);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        const UINT m = msg.message;
        if (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDOWN || m == WM_RBUTTONUP || m == WM_MBUTTONDOWN ||
            m == WM_MOUSEWHEEL || m == WM_MOUSEHWHEEL || m == WM_KEYDOWN || m == WM_SYSKEYDOWN || m == WM_POINTERDOWN || m == WM_POINTERUP ||
            m == WM_POINTERWHEEL)
            w.touched();
        TranslateMessage(&msg), DispatchMessageW(&msg);
    }
    KillTimer(w.hwnd, 1);
    w.tick();
    if (hidden || w.used) w.save();
    w.view->removed();
    stop(p);
    leave(0);
}

} // namespace

int wmain(int argc, wchar_t **argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); // a crash is reported, not shown
    SetProcessDPIAware();
    OleInitialize(NULL);
    const std::wstring job = argc > 1 ? argv[1] : L"";
    if (job == L"classes" && argc == 4) return classes(argv[2], argv[3]);
    if (job == L"params" && argc == 6) return params(argv + 2);
    if (job == L"render" && argc == 10) return render(argv + 2);
    if (job == L"edit" && (argc == 7 || argc == 8)) return edit(argv + 2, argc == 8);
    return fail("Usage: see vst.h.");
}
