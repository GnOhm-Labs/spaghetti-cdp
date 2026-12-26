// Spaghetti CDP on its own: the plugin and its window, with this program in the DAW's place.
// It gives them sound devices, MIDI, a tempo, project files and batch rendering.
#include "plugin.cpp"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <shlobj.h>

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

void *moduleHandle = nullptr; // the DLL entry point has it, a program does not

namespace {

const wchar_t *const kTitle = L"Spaghetti CDP";

std::wstring exeFolder() {
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, path, MAX_PATH);
    std::wstring s = path;
    return s.substr(0, s.find_last_of(L'\\'));
}
std::wstring leaf(const std::wstring &path) { return path.substr(path.find_last_of(L"\\/") + 1); }
std::wstring stem(const std::wstring &path) {
    const std::wstring name = leaf(path);
    return name.substr(0, name.find_last_of(L'.'));
}
std::wstring folderOf(const std::wstring &path) { return path.substr(0, path.find_last_of(L"\\/")); }

// the choices that outlast a run
std::wstring setting(const wchar_t *name) {
    wchar_t v[512] = L"";
    DWORD size = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render\\Standalone", name, RRF_RT_REG_SZ, NULL, v, &size);
    return v;
}
void keep(const wchar_t *name, const std::wstring &v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render\\Standalone", name, REG_SZ, v.c_str(),
                    (DWORD)((v.size() + 1) * sizeof(wchar_t)));
}

// the plugin, told where its programs are and that the DAW is this program
class Alone : public Plugin {
  public:
    std::wstring file; // the project on screen; empty until saved
    std::wstring projectFolder() override { return file.empty() ? L"" : folderOf(file); }
    std::string hostName() override { return "Spaghetti CDP standalone"; }
    bool ownTempo() override { return true; }
    void setTempo(double bpm) override;
    void tempoSettled() override;
    void askTempo() override;
};

Alone *newPlugin() {
    Alone *p = new Alone();
    p->initialize(nullptr);
    p->model().programs = exeFolder() + L"\\Resources\\cdp";
    p->model().host = exeFolder() + L"\\Resources\\host\\cdp-vsthost.exe";
    return p;
}
void release(Alone *p) {
    if (!p) return;
    p->terminate();
    p->Plugin::release();
}

// ---- sound devices ----

const PROPERTYKEY kFriendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

struct Device {
    std::wstring id, name;
};

template <class T> void drop(T *&p) {
    if (p) p->Release(), p = nullptr;
}

std::vector<Device> devices(EDataFlow flow) {
    std::vector<Device> out;
    IMMDeviceEnumerator *all = nullptr;
    IMMDeviceCollection *list = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&all)) &&
        SUCCEEDED(all->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &list))) {
        UINT n = 0;
        list->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            IMMDevice *d = nullptr;
            IPropertyStore *props = nullptr;
            LPWSTR id = nullptr;
            if (SUCCEEDED(list->Item(i, &d)) && SUCCEEDED(d->GetId(&id)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &props))) {
                PROPVARIANT v;
                PropVariantInit(&v);
                props->GetValue(kFriendlyName, &v);
                out.push_back({id, v.vt == VT_LPWSTR ? v.pwszVal : L"Device"});
                PropVariantClear(&v);
            }
            CoTaskMemFree(id);
            drop(props);
            drop(d);
        }
    }
    drop(list);
    drop(all);
    return out;
}

// one thread plays, and records when an input is chosen. MIDI comes to it through a queue
class Audio {
  public:
    std::wstring out, in; // device ids; out empty = the system's own, in empty = none
    std::atomic<bool> monitor{false};

    void start(Model &model) {
        stop();
        model_ = &model;
        quit_ = false;
        thread_ = std::thread([this] { run(); });
    }
    void stop() {
        quit_ = true;
        if (thread_.joinable()) thread_.join();
    }
    void midi(DWORD message) {
        std::lock_guard<std::mutex> lock(m_);
        if (notes_.size() < 512) notes_.push_back(message);
    }

  private:
    struct Stream {
        IMMDevice *device = nullptr;
        IAudioClient *client = nullptr;
        void close() {
            if (client) client->Stop();
            drop(client);
            drop(device);
        }
    };

    static bool open(IMMDeviceEnumerator *all, EDataFlow flow, const std::wstring &id, int &rate, HANDLE event, Stream &s) {
        if (id.empty() || FAILED(all->GetDevice(id.c_str(), &s.device))) {
            if (flow == eCapture || FAILED(all->GetDefaultAudioEndpoint(flow, eConsole, &s.device))) return false;
        }
        if (FAILED(s.device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void **)&s.client))) return false;
        if (!rate) {
            WAVEFORMATEX *mix = nullptr;
            if (FAILED(s.client->GetMixFormat(&mix))) return false;
            rate = (int)mix->nSamplesPerSec;
            CoTaskMemFree(mix);
        }
        WAVEFORMATEX f = {};
        f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        f.nChannels = 2;
        f.nSamplesPerSec = rate;
        f.wBitsPerSample = 32;
        f.nBlockAlign = 8;
        f.nAvgBytesPerSec = rate * 8;
        DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if (event) flags |= AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        if (FAILED(s.client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, flow == eCapture ? 2000000 : 300000, 0, &f, NULL)))
            return false;
        return !event || SUCCEEDED(s.client->SetEventHandle(event));
    }

    void run() {
        CoInitializeEx(NULL, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        IMMDeviceEnumerator *all = nullptr;
        IAudioRenderClient *render = nullptr;
        IAudioCaptureClient *capture = nullptr;
        Stream play, record;
        HANDLE event = CreateEventW(NULL, FALSE, FALSE, NULL);
        int rate = 0;
        UINT32 size = 0;
        bool ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&all)) &&
                  open(all, eRender, out, rate, event, play) && SUCCEEDED(play.client->GetBufferSize(&size)) &&
                  SUCCEEDED(play.client->GetService(__uuidof(IAudioRenderClient), (void **)&render));
        const bool wanted = !in.empty();
        if (ok && wanted &&
            (!open(all, eCapture, in, rate, NULL, record) ||
             FAILED(record.client->GetService(__uuidof(IAudioCaptureClient), (void **)&capture)) || FAILED(record.client->Start()))) {
            drop(capture);
            record.close();
            model_->say("The audio input could not be opened. Pick another under Audio.");
        }
        if (ok) {
            model_->prepare(rate);
            ok = SUCCEEDED(play.client->Start());
        }
        if (!ok) model_->say("No sound: the audio output could not be opened. Pick another under Audio.");

        std::vector<float> heardL, heardR; // recorded and not yet played through
        std::vector<float> inL, inR, outL, outR;
        std::vector<DWORD> notes;
        while (ok && !quit_) {
            if (WaitForSingleObject(event, 200) != WAIT_OBJECT_0) continue;
            UINT32 padding = 0;
            if (FAILED(play.client->GetCurrentPadding(&padding))) break;
            const int frames = (int)(size - padding);
            if (capture) {
                UINT32 packet = 0;
                while (SUCCEEDED(capture->GetNextPacketSize(&packet)) && packet) {
                    BYTE *data = nullptr;
                    UINT32 got = 0;
                    DWORD flags = 0;
                    if (FAILED(capture->GetBuffer(&data, &got, &flags, NULL, NULL))) break;
                    const float *f = (const float *)data;
                    const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
                    for (UINT32 i = 0; i < got; i++) {
                        heardL.push_back(silent ? 0.f : f[2 * i]);
                        heardR.push_back(silent ? 0.f : f[2 * i + 1]);
                    }
                    capture->ReleaseBuffer(got);
                }
                if (heardL.size() > (size_t)rate) heardL.clear(), heardR.clear(); // fallen far behind
            }
            if (frames <= 0) continue;
            {
                std::lock_guard<std::mutex> lock(m_);
                notes.swap(notes_);
            }
            for (DWORD n : notes) {
                const int kind = n & 0xf0, pitch = (n >> 8) & 0x7f, velocity = (n >> 16) & 0x7f;
                if (kind == 0x90 && velocity) model_->noteOn(pitch, velocity / 127.f);
                else if (kind == 0x80 || kind == 0x90) model_->noteOff(pitch);
            }
            notes.clear();
            inL.assign(frames, 0.f), inR.assign(frames, 0.f);
            const size_t n = std::min<size_t>(heardL.size(), (size_t)frames);
            std::copy(heardL.begin(), heardL.begin() + n, inL.begin());
            std::copy(heardR.begin(), heardR.begin() + n, inR.begin());
            heardL.erase(heardL.begin(), heardL.begin() + n);
            heardR.erase(heardR.begin(), heardR.begin() + n);
            outL.assign(frames, 0.f), outR.assign(frames, 0.f);
            model_->process(capture ? inL.data() : nullptr, capture ? inR.data() : nullptr, outL.data(), outR.data(), frames);
            // a track passes through a plugin; here that would be the microphone in the speakers
            if (capture && !monitor)
                for (int i = 0; i < frames; i++) outL[i] -= inL[i], outR[i] -= inR[i];
            BYTE *data = nullptr;
            if (FAILED(render->GetBuffer(frames, &data))) break;
            float *f = (float *)data;
            for (int i = 0; i < frames; i++) {
                f[2 * i] = std::max(-1.f, std::min(1.f, outL[i]));
                f[2 * i + 1] = std::max(-1.f, std::min(1.f, outR[i]));
            }
            render->ReleaseBuffer(frames, 0);
        }
        if (ok && !quit_) model_->say("The audio device stopped. Pick one again under Audio.");
        drop(capture);
        drop(render);
        record.close();
        play.close();
        drop(all);
        CloseHandle(event);
        CoUninitialize();
    }

    Model *model_ = nullptr;
    std::thread thread_;
    std::atomic<bool> quit_{false};
    std::mutex m_;
    std::vector<DWORD> notes_;
};

void CALLBACK midiIn(HMIDIIN, UINT message, DWORD_PTR audio, DWORD_PTR data, DWORD_PTR) {
    if (message == MIM_DATA) ((Audio *)audio)->midi((DWORD)data);
}

// ---- the window ----

enum {
    kNew = 100, kOpen, kSave, kSaveAs, kBatch, kExit,
    kMonitor = 120, kTempo = 130,
    kOutputs = 1000, kInputs = 1100, kMidi = 1200
};

// stands where the DAW stands: it is told of changes and asked to resize
class App : public IComponentHandler, public IComponentHandler2, public IPlugFrame {
  public:
    HWND window = NULL;

    tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
        QUERY_INTERFACE(iid, obj, FUnknown::iid, IComponentHandler)
        QUERY_INTERFACE(iid, obj, IComponentHandler::iid, IComponentHandler)
        QUERY_INTERFACE(iid, obj, IComponentHandler2::iid, IComponentHandler2)
        QUERY_INTERFACE(iid, obj, IPlugFrame::iid, IPlugFrame)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; } // lives as long as the program
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID, ParamValue) override {
        setChanged(true);
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    tresult PLUGIN_API setDirty(TBool state) override {
        if (state) setChanged(true);
        return kResultOk;
    }
    tresult PLUGIN_API requestOpenEditor(FIDString) override { return kResultOk; }
    tresult PLUGIN_API startGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API finishGroupEdit() override { return kResultOk; }

    tresult PLUGIN_API resizeView(IPlugView *, ViewRect *r) override {
        if (!r || !window || IsZoomed(window)) return kResultFalse;
        RECT want = {0, 0, r->getWidth(), r->getHeight()};
        AdjustWindowRectEx(&want, (DWORD)GetWindowLongW(window, GWL_STYLE), TRUE, 0);
        SetWindowPos(window, NULL, 0, 0, want.right - want.left, want.bottom - want.top, SWP_NOMOVE | SWP_NOZORDER);
        return kResultOk;
    }

    void begin(const std::wstring &open) {
        audio_.out = setting(L"Output");
        audio_.in = setting(L"Input");
        audio_.monitor = setting(L"Monitor") == L"1";
        midiName_ = setting(L"Midi");
        const double t = _wtof(setting(L"Tempo").c_str());
        if (t >= 20 && t <= 400) tempo_ = t;
        openMidi();
        start(open.empty() ? std::wstring() : open);
        menus();
    }
    void end() {
        closeMidi();
        stopBatch();
        finish();
    }

    bool command(int id) {
        if (batch_.window) return false;
        if (id == kNew && mayLose()) start(L"");
        else if (id == kOpen && mayLose()) {
            const std::wstring f = pickProject(false);
            if (!f.empty()) start(f);
        } else if (id == kSave) save(false);
        else if (id == kSaveAs) save(true);
        else if (id == kBatch) chooseBatch();
        else if (id == kExit) PostMessageW(window, WM_CLOSE, 0, 0);
        else if (id == kMonitor) {
            audio_.monitor = !audio_.monitor;
            keep(L"Monitor", audio_.monitor ? L"1" : L"0");
        } else if (id == kTempo) askTempo();
        else if (id >= kOutputs && id < kInputs) choose(audio_.out, L"Output", outputs_, id - kOutputs);
        else if (id >= kInputs && id < kMidi) choose(audio_.in, L"Input", inputs_, id - kInputs);
        else if (id >= kMidi && id < kMidi + 64) {
            midiName_ = id == kMidi ? L"" : midis_.size() > (size_t)(id - kMidi - 1) ? midis_[id - kMidi - 1] : L"";
            keep(L"Midi", midiName_);
            openMidi();
        } else return false;
        menus();
        return true;
    }

    void resized() {
        if (!view_) return;
        RECT c;
        GetClientRect(window, &c);
        if (c.right <= 0 || c.bottom <= 0) return;
        ViewRect r(0, 0, c.right, c.bottom);
        view_->onSize(&r);
    }

    bool mayLose() {
        if (!changed_) return true;
        const int a = MessageBoxW(window, L"Save the changes to this project first?", kTitle, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (a == IDNO) return true;
        return a == IDYES && save(false);
    }

    void menus() { // made again whenever a choice or the list of devices changes
        outputs_ = devices(eRender);
        inputs_ = devices(eCapture);
        midis_.clear();
        for (UINT i = 0; i < midiInGetNumDevs(); i++) {
            MIDIINCAPSW caps = {};
            midiInGetDevCapsW(i, &caps, sizeof(caps));
            midis_.push_back(caps.szPname);
        }
        HMENU bar = CreateMenu(), file = CreatePopupMenu(), audio = CreatePopupMenu(), out = CreatePopupMenu(),
              in = CreatePopupMenu(), midi = CreatePopupMenu();
        auto item = [](HMENU m, int id, const std::wstring &text, bool on = false) {
            AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), id, text.c_str());
        };
        item(file, kNew, L"New\tCtrl+N");
        item(file, kOpen, L"Open project...\tCtrl+O");
        item(file, kSave, L"Save project\tCtrl+S");
        item(file, kSaveAs, L"Save project as...");
        AppendMenuW(file, MF_SEPARATOR, 0, NULL);
        item(file, kBatch, L"Batch render files...");
        AppendMenuW(file, MF_SEPARATOR, 0, NULL);
        item(file, kExit, L"Exit");
        item(out, kOutputs, L"Windows default", audio_.out.empty());
        for (size_t i = 0; i < outputs_.size() && i < 90; i++)
            item(out, kOutputs + 1 + (int)i, outputs_[i].name, audio_.out == outputs_[i].id);
        item(in, kInputs, L"None", audio_.in.empty());
        for (size_t i = 0; i < inputs_.size() && i < 90; i++)
            item(in, kInputs + 1 + (int)i, inputs_[i].name, audio_.in == inputs_[i].id);
        AppendMenuW(audio, MF_POPUP, (UINT_PTR)out, L"Output");
        AppendMenuW(audio, MF_POPUP, (UINT_PTR)in, L"Input (for recording)");
        item(audio, kMonitor, L"Hear the input", audio_.monitor);
        item(midi, kMidi, L"None", midiName_.empty());
        for (size_t i = 0; i < midis_.size() && i < 60; i++) item(midi, kMidi + 1 + (int)i, midis_[i], midiName_ == midis_[i]);
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"File");
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)audio, L"Audio");
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)midi, L"MIDI");
        HMENU old = GetMenu(window);
        SetMenu(window, bar);
        if (old) DestroyMenu(old);
    }

    void batchTick();

    void liveTempo(double bpm) { // cheap enough for every step of a drag
        tempo_ = bpm;
        plugin_->model().setTempo(bpm);
    }
    void settleTempo() {
        plugin_->model().changed++;
        wchar_t text[40];
        swprintf(text, 40, L"%g", tempo_);
        keep(L"Tempo", text);
    }
    void newTempo(double bpm) {
        liveTempo(bpm);
        settleTempo();
    }

    // the rest is open to the test as well
    bool quiet = false; // no box at the end of a batch
    void setChanged(bool on) {
        if (changed_ == on) return;
        changed_ = on;
        title();
    }
    void title() {
        std::wstring t = plugin_ && !plugin_->file.empty() ? stem(plugin_->file) : L"Untitled";
        SetWindowTextW(window, (t + (changed_ ? L" *" : L"") + L" - " + kTitle).c_str());
    }

    void finish() {
        audio_.stop();
        if (view_) view_->removed(), view_->setFrame(nullptr), view_->release(), view_ = nullptr;
        ::release(plugin_);
        plugin_ = nullptr;
    }

    // a fresh copy of the plugin, with the project in it if there is one
    void start(const std::wstring &open) {
        Alone *next = newPlugin();
        if (!open.empty()) {
            std::string data;
            MemoryStream s;
            int32 n = 0;
            if (vst::readFile(open, data, 1u << 30) && !data.empty()) {
                s.write(&data[0], (int32)data.size(), &n);
                s.seek(0, IBStream::kIBSeekSet, nullptr);
            }
            if (data.empty() || next->setState(&s) != kResultOk) {
                ::release(next);
                MessageBoxW(window, (L"Could not open " + leaf(open)).c_str(), kTitle, MB_ICONWARNING);
                if (plugin_) return;
                next = newPlugin();
            } else {
                next->file = open;
            }
        }
        finish();
        plugin_ = next;
        plugin_->setComponentHandler(this);
        plugin_->model().setTempo(tempo_);
        view_ = plugin_->createView(ViewType::kEditor);
        view_->setFrame(this);
        view_->attached(window, kPlatformTypeHWND);
        resized();
        audio_.start(plugin_->model());
        changed_ = false;
        title();
    }

    std::wstring pickProject(bool saving) {
        wchar_t path[MAX_PATH] = L"";
        if (saving) wcscpy(path, plugin_->file.empty() ? L"Untitled.spaghetti" : plugin_->file.c_str());
        OPENFILENAMEW o = {sizeof(o)};
        o.hwndOwner = window;
        o.lpstrFilter = L"Spaghetti CDP project\0*.spaghetti\0All files\0*.*\0";
        o.lpstrFile = path;
        o.nMaxFile = MAX_PATH;
        o.lpstrDefExt = L"spaghetti";
        o.Flags = OFN_NOCHANGEDIR | (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        if (!(saving ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return L"";
        return path;
    }

    bool state(std::string &out) {
        MemoryStream s;
        if (plugin_->getState(&s) != kResultOk) return false;
        out.assign(s.getData(), (size_t)s.getSize());
        return true;
    }

    bool save(bool ask) {
        std::wstring f = plugin_->file;
        if (ask || f.empty()) f = pickProject(true);
        if (f.empty()) return false;
        // to one side first, so that a failure leaves the old project whole
        std::string data;
        const std::wstring side = f + L".part";
        if (!state(data) || !vst::writeFile(side, data) || !MoveFileExW(side.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            MessageBoxW(window, L"The project could not be saved there.", kTitle, MB_ICONWARNING);
            return false;
        }
        plugin_->file = f;
        changed_ = false;
        title();
        return true;
    }

    void choose(std::wstring &which, const wchar_t *name, const std::vector<Device> &from, int at) {
        which = at > 0 && at <= (int)from.size() ? from[at - 1].id : L"";
        keep(name, which);
        audio_.start(plugin_->model());
    }

    void openMidi() {
        closeMidi();
        for (UINT i = 0; i < midiInGetNumDevs(); i++) {
            MIDIINCAPSW caps = {};
            midiInGetDevCapsW(i, &caps, sizeof(caps));
            if (midiName_ != caps.szPname) continue;
            if (midiInOpen(&midi_, i, (DWORD_PTR)midiIn, (DWORD_PTR)&audio_, CALLBACK_FUNCTION) == MMSYSERR_NOERROR)
                midiInStart(midi_);
            else
                midi_ = NULL, MessageBoxW(window, L"That MIDI input is in use by another program.", kTitle, MB_ICONWARNING);
            break;
        }
    }
    void closeMidi() {
        if (!midi_) return;
        midiInStop(midi_);
        midiInClose(midi_);
        midi_ = NULL;
    }

    void askTempo();

    // ---- batch: each file becomes A in a copy of the project, and the result is saved ----

    struct Job {
        Alone *plugin = nullptr;
        std::wstring file;
    };
    struct Batch {
        HWND window = NULL, text = NULL;
        std::vector<std::wstring> files;
        std::wstring folder;
        std::string project;
        std::vector<Job> running;
        std::vector<std::wstring> failed;
        size_t next = 0, done = 0;
    } batch_;

    void chooseBatch() {
        std::vector<wchar_t> names(65536, 0);
        OPENFILENAMEW o = {sizeof(o)};
        o.hwndOwner = window;
        o.lpstrTitle = L"Choose the sounds to put through this project, one after another as Sound A";
        o.lpstrFilter = L"WAV files\0*.wav\0";
        o.lpstrFile = names.data();
        o.nMaxFile = (DWORD)names.size();
        o.Flags = OFN_NOCHANGEDIR | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
        if (!GetOpenFileNameW(&o)) return;
        std::vector<std::wstring> files; // one full path, or the folder and then each name
        const wchar_t *p = names.data();
        const std::wstring first = p;
        for (p += first.size() + 1; *p; p += wcslen(p) + 1) files.push_back(first + L"\\" + p);
        if (files.empty()) files.push_back(first);

        BROWSEINFOW b = {};
        b.hwndOwner = window;
        b.lpszTitle = L"Folder for the results. Nothing in it is overwritten.";
        b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        wchar_t folder[MAX_PATH] = L"";
        PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&b);
        if (!item) return;
        const bool got = SHGetPathFromIDListW(item, folder) != 0;
        CoTaskMemFree(item);
        if (got) runBatch(files, folder);
    }

    void runBatch(const std::vector<std::wstring> &files, const std::wstring &folder);
    void stopBatch();
    void batchProgress();

    Alone *plugin_ = nullptr;
    IPlugView *view_ = nullptr;
    Audio audio_;
    HMIDIIN midi_ = NULL;
    std::wstring midiName_;
    std::vector<Device> outputs_, inputs_;
    std::vector<std::wstring> midis_;
    double tempo_ = 120;
    bool changed_ = false;
} app;

LRESULT CALLBACK batchProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TIMER) return app.batchTick(), 0;
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(wp) == IDCANCEL)) return app.stopBatch(), 0;
    return DefWindowProcW(w, m, wp, lp);
}

HWND child(HWND parent, const wchar_t *kind, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

HWND popup(const wchar_t *kind, WNDPROC proc, const wchar_t *title, int w, int h) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = kind;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    RECT r = {0, 0, w, h}, over;
    AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
    GetWindowRect(app.window, &over);
    return CreateWindowExW(WS_EX_DLGMODALFRAME, kind, title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           (over.left + over.right - w) / 2, (over.top + over.bottom - h) / 2, r.right - r.left, r.bottom - r.top,
                           app.window, NULL, wc.hInstance, NULL);
}

void App::runBatch(const std::vector<std::wstring> &files, const std::wstring &folder) {
    if (files.empty() || !state(batch_.project)) return;
    batch_.files = files;
    batch_.folder = folder;
    batch_.failed.clear();
    batch_.next = batch_.done = 0;
    batch_.window = popup(L"SpaghettiBatch", batchProc, L"Batch render", 420, 90);
    batch_.text = child(batch_.window, L"STATIC", L"Starting...", 0, 16, 14, 390, 36, 0);
    child(batch_.window, L"BUTTON", L"Cancel", BS_PUSHBUTTON, 320, 54, 86, 26, IDCANCEL);
    EnableWindow(window, FALSE);
    SetTimer(batch_.window, 1, 100, NULL);
    batchTick();
}

void App::batchTick() {
    if (!batch_.window) return;
    // the finished ones are saved
    for (size_t i = batch_.running.size(); i-- > 0;) {
        Job &job = batch_.running[i];
        Model &m = job.plugin->model();
        if (m.rendering()) continue;
        const auto result = m.sound(kOut);
        std::wstring why;
        if (!result) why = ::wide(m.status());
        else {
            std::wstring to = batch_.folder + L"\\" + stem(job.file) + L".wav";
            for (int n = 2; GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES; n++)
                to = batch_.folder + L"\\" + stem(job.file) + L" (" + std::to_wstring(n) + L").wav";
            if (!writeWav(to, *result)) why = L"the result could not be written";
        }
        if (!why.empty()) batch_.failed.push_back(leaf(job.file) + L": " + why);
        ::release(job.plugin);
        batch_.running.erase(batch_.running.begin() + i);
        batch_.done++;
    }
    // and more are started: one for each processor core but one, eight at most
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    const size_t most = std::max(1, std::min(8, (int)system.dwNumberOfProcessors - 1));
    while (batch_.running.size() < most && batch_.next < batch_.files.size()) {
        const std::wstring file = batch_.files[batch_.next++];
        Alone *p = newPlugin();
        MemoryStream s;
        int32 n = 0;
        s.write(&batch_.project[0], (int32)batch_.project.size(), &n);
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        Sound sound;
        std::wstring why;
        if (p->setState(&s) != kResultOk) why = L"the project could not be copied";
        else if (!readWav(file, sound)) why = L"not a WAV file this can read";
        if (why.empty()) {
            Model &m = p->model();
            m.setTempo(tempo_);
            m.maxTime = (int)plugin_->model().maxTime;
            m.put(kOut, Sound(), "");
            m.put(kA, std::move(sound), narrow(leaf(file)));
            m.renderPatch();
            batch_.running.push_back({p, file});
        } else {
            batch_.failed.push_back(leaf(file) + L": " + why);
            batch_.done++;
            ::release(p);
        }
    }
    batchProgress();
    if (batch_.done == batch_.files.size()) stopBatch();
}

void App::batchProgress() {
    const std::wstring t = std::to_wstring(batch_.done) + L" of " + std::to_wstring(batch_.files.size()) + L" done, " +
                           std::to_wstring(batch_.failed.size()) + L" failed";
    SetWindowTextW(batch_.text, t.c_str());
}

void App::stopBatch() {
    if (!batch_.window) return;
    KillTimer(batch_.window, 1);
    const size_t total = batch_.files.size(), done = batch_.done;
    for (Job &job : batch_.running) ::release(job.plugin); // terminate stops its render
    batch_.running.clear();
    EnableWindow(window, TRUE);
    DestroyWindow(batch_.window);
    batch_.window = NULL;
    std::wstring t = std::to_wstring(done - batch_.failed.size()) + L" of " + std::to_wstring(total) + L" files rendered to\n" +
                     batch_.folder;
    if (done < total) t += L"\nStopped before the rest.";
    for (size_t i = 0; i < batch_.failed.size() && i < 12; i++) t += (i ? L"\n" : L"\n\nFailed:\n") + batch_.failed[i];
    if (batch_.failed.size() > 12) t += L"\n...and " + std::to_wstring(batch_.failed.size() - 12) + L" more";
    if (!quiet) MessageBoxW(window, t.c_str(), kTitle, batch_.failed.empty() ? MB_ICONINFORMATION : MB_ICONWARNING);
}

double *tempoAsked;
LRESULT CALLBACK tempoProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDOK) {
            wchar_t v[32] = L"";
            GetDlgItemTextW(w, 10, v, 32);
            const double t = _wtof(v);
            if (t >= 20 && t <= 400) *tempoAsked = t;
        }
        EnableWindow(app.window, TRUE);
        DestroyWindow(w);
        return 0;
    }
    if (m == WM_CLOSE) return SendMessageW(w, WM_COMMAND, IDCANCEL, 0), 0;
    return DefWindowProcW(w, m, wp, lp);
}

void App::askTempo() {
    double t = tempo_;
    tempoAsked = &t;
    HWND w = popup(L"SpaghettiTempo", tempoProc, L"Tempo", 240, 84);
    wchar_t now[32];
    swprintf(now, 32, L"%g", tempo_);
    child(w, L"STATIC", L"BPM (20 - 400)", 0, 16, 18, 100, 20, 0);
    HWND edit = child(w, L"EDIT", now, WS_BORDER | WS_TABSTOP, 130, 15, 90, 22, 10);
    child(w, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, 38, 50, 86, 26, IDOK);
    child(w, L"BUTTON", L"Cancel", WS_TABSTOP, 134, 50, 86, 26, IDCANCEL);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);
    EnableWindow(window, FALSE);
    MSG m;
    while (IsWindow(w) && GetMessageW(&m, NULL, 0, 0) > 0)
        if (!IsDialogMessageW(w, &m)) TranslateMessage(&m), DispatchMessageW(&m);
    SetForegroundWindow(window);
    newTempo(t);
}

// a plugin that is not on screen (in a batch) has no tempo box, so these are only ever the window's
void Alone::setTempo(double bpm) { app.liveTempo(bpm); }
void Alone::tempoSettled() { app.settleTempo(); }
void Alone::askTempo() { PostMessageW(app.window, WM_COMMAND, kTempo, 0); }

LRESULT CALLBACK mainProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_COMMAND:
        if (!lp && app.command(LOWORD(wp))) return 0;
        break;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) app.resized();
        return 0;
    case WM_GETMINMAXINFO: {
        RECT r = {0, 0, 1060, 640}; // the patcher's smallest
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, TRUE, 0);
        ((MINMAXINFO *)lp)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_DEVICECHANGE:
        app.menus();
        break;
    case WM_CLOSE:
        if (!app.mayLose()) return 0;
        app.end();
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    OleInitialize(NULL);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = mainProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"SpaghettiCDP";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);
    app.window = CreateWindowExW(0, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                                 1200, 800, NULL, NULL, instance, NULL);
    if (!app.window) return 1;

    int count = 0;
    LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &count);
    app.begin(args && count > 1 ? args[1] : L"");
    LocalFree(args);
    // the patcher wants all the room there is: maximized, unless the shortcut asked for something else
    ShowWindow(app.window, show == SW_SHOWNORMAL || show == SW_SHOWDEFAULT ? SW_SHOWMAXIMIZED : show);

    ACCEL keys[] = {{FCONTROL | FVIRTKEY, 'N', kNew}, {FCONTROL | FVIRTKEY, 'O', kOpen}, {FCONTROL | FVIRTKEY, 'S', kSave}};
    HACCEL accelerators = CreateAcceleratorTableW(keys, 3);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if ((m.hwnd == app.window || IsChild(app.window, m.hwnd)) && TranslateAcceleratorW(app.window, accelerators, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    DestroyAcceleratorTable(accelerators);
    OleUninitialize();
    return 0;
}
