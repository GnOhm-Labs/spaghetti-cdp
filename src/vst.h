// VST3 effects in the chain. They are never loaded into the DAW's process: cdp-vsthost.exe
// loads one, does one job and ends, the way the CDP programs do.
//   cdp-vsthost classes <plugin> <out.txt>
//   cdp-vsthost render  <plugin> <class> <state|-> <in.wav> <out.wav> <tail s> <bpm>
//   cdp-vsthost edit    <plugin> <class> <state> <title>
// Included by model.h after cdp.h.
#pragma once

#include <shlobj.h>

#include <sstream>

#include "cdp.h"

namespace cdp {

// one of the plugin's own settings, picked out to be a knob of the box (its value, 0..1, is
// with the box's other knobs)
struct VstKnob {
    uint32_t id;
    std::string name;
    float def; // what it was when picked
};
const size_t kMostVstKnobs = 8;

// a box's or a slot's plugin. Only the file's name is kept, never its path, so that a
// project or patch from someone else can only reach what is installed here
struct VstRef {
    std::string file;  // "Name.vst3"; empty: none chosen yet
    std::string cid;   // the class in it, 32 hex digits
    std::string name;  // what it calls itself
    std::string state; // the plugin's own settings, as the helper wrote them
    std::vector<VstKnob> knobs;
};

namespace vst {

const size_t kMostState = 8u << 20;

inline std::wstring fromUtf8(const std::string &s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size());
    return w;
}
inline std::string toUtf8(const std::wstring &w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), NULL, NULL);
    return s;
}

inline bool goodCid(const std::string &c) {
    return c.size() == 32 && c.find_first_not_of("0123456789ABCDEFabcdef") == std::string::npos;
}

// one more folder to look in: for the tests
inline std::wstring &extraFolder() {
    static std::wstring f;
    return f;
}

struct Installed {
    std::wstring path, file, folder; // folder: the maker's, under the VST3 folder
};

inline void search(const std::wstring &dir, const std::wstring &under, std::vector<Installed> &out, int depth) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = d.cFileName;
        if (name == L"." || name == L"..") continue;
        const bool plugin = name.size() > 5 && _wcsicmp(name.c_str() + name.size() - 5, L".vst3") == 0;
        if (plugin) {
            if (_wcsicmp(name.c_str(), L"Spaghetti CDP.vst3") != 0 && _wcsicmp(name.c_str(), L"CDP Render.vst3") != 0) out.push_back({dir + L"\\" + name, name, under});
        } else if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && depth < 4) {
            search(dir + L"\\" + name, under.empty() ? name : under, out, depth + 1);
        }
    } while (FindNextFileW(h, &d));
    FindClose(h);
}

// folders the person has added to the standard ones, kept on this computer (not in projects)
inline std::vector<std::wstring> userFolders() {
    static wchar_t text[16384];
    DWORD size = sizeof(text);
    std::vector<std::wstring> all;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"PluginFolders", RRF_RT_REG_SZ, NULL, text, &size) != ERROR_SUCCESS)
        return all;
    std::wstringstream in(text);
    for (std::wstring line; std::getline(in, line);)
        if (!line.empty()) all.push_back(line);
    return all;
}
inline void setUserFolders(const std::vector<std::wstring> &folders) {
    std::wstring text;
    for (const std::wstring &f : folders) text += f + L"\n";
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"PluginFolders", REG_SZ, text.c_str(), (DWORD)((text.size() + 1) * sizeof(wchar_t)));
}

// the VST3 effects and instruments in the standard folders and the added ones, by name; nothing is loaded
inline std::vector<Installed> installed() {
    std::vector<Installed> all;
    if (!extraFolder().empty()) search(extraFolder(), L"", all, 0);
    for (int where : {CSIDL_PROGRAM_FILES_COMMON, CSIDL_LOCAL_APPDATA}) {
        wchar_t base[MAX_PATH] = L"";
        if (FAILED(SHGetFolderPathW(NULL, where, NULL, 0, base))) continue;
        search(std::wstring(base) + (where == CSIDL_LOCAL_APPDATA ? L"\\Programs\\Common\\VST3" : L"\\VST3"), L"", all, 0);
    }
    for (const std::wstring &f : userFolders()) search(f, L"", all, 0);
    std::stable_sort(all.begin(), all.end(), [](const Installed &a, const Installed &b) {
        const int f = _wcsicmp(a.folder.c_str(), b.folder.c_str());
        return f ? f < 0 : _wcsicmp(a.file.c_str(), b.file.c_str()) < 0;
    });
    return all;
}

inline std::wstring find(const std::string &file) {
    const std::wstring want = fromUtf8(file);
    for (const Installed &i : installed())
        if (_wcsicmp(i.file.c_str(), want.c_str()) == 0) return i.path;
    return L"";
}

inline bool readFile(const std::wstring &path, std::string &out, size_t most) {
    FILE *f = _wfopen(path.c_str(), L"rbN");
    if (!f) return false;
    out.clear();
    char block[65536];
    size_t n;
    while ((n = fread(block, 1, sizeof(block), f)) > 0 && out.size() <= most) out.append(block, n);
    fclose(f);
    return out.size() <= most;
}
inline bool writeFile(const std::wstring &path, const std::string &data) {
    FILE *f = _wfopen(path.c_str(), L"wbN");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    return fclose(f) == 0 && ok;
}

inline std::wstring scratchName(const wchar_t *end) {
    static std::atomic<unsigned> serial{0};
    wchar_t temp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, temp);
    return std::wstring(temp) + L"cdpvsthost-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) +
           L"-" + std::to_wstring(serial++) + end;
}

// helpers go when the DAW goes, however it goes
inline HANDLE job() {
    static HANDLE j = [] {
        HANDLE h = CreateJobObjectW(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(h, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
        return h;
    }();
    return j;
}

// an argument as CommandLineToArgvW reads it back. File names cannot hold a quote, and a
// title has its quotes taken out
inline std::wstring quoted(std::wstring a) {
    for (wchar_t &c : a)
        if (c == L'"') c = L'\'';
    size_t slashes = 0;
    while (slashes < a.size() && a[a.size() - 1 - slashes] == L'\\') slashes++;
    return L"\"" + a + std::wstring(slashes, L'\\') + L"\"";
}

// starts the helper; what it prints goes to `log`
inline HANDLE start(const std::wstring &exe, const std::vector<std::wstring> &args, const std::wstring &log) {
    std::wstring line = quoted(exe);
    for (const std::wstring &a : args) line += L" " + quoted(a);
    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), NULL, TRUE};
    HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, 0, NULL);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out;
    si.hStdError = out;
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buffer(line.begin(), line.end());
    buffer.push_back(0);
    const BOOL ok = startWithOnly({out}, exe.c_str(), buffer.data(), CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, si, &pi);
    CloseHandle(out);
    if (!ok) return NULL;
    AssignProcessToJobObject(job(), pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

// runs the helper to its end; returns what went wrong, or nothing
inline std::string run(const std::wstring &exe, const std::vector<std::wstring> &args, std::atomic<bool> *cancel, DWORD limit) {
    const std::wstring log = scratchName(L".log");
    HANDLE p = start(exe, args, log);
    if (!p) return "Cannot start the plugin helper (cdp-vsthost.exe).";
    const ULONGLONG began = GetTickCount64();
    std::string error;
    for (;;) {
        if (WaitForSingleObject(p, 50) == WAIT_OBJECT_0) {
            DWORD code = 1;
            GetExitCodeProcess(p, &code);
            if (code >= 0xC0000000u) error = "The plugin crashed.";
            else if (code != 0) {
                // the helper's own complaint is the last line that starts with "error: "
                std::string text;
                readFile(log, text, 1u << 20);
                const size_t at = text.rfind("error: ");
                error = at == std::string::npos ? "The plugin helper failed." : text.substr(at + 7, text.find_first_of("\r\n", at) - at - 7);
            }
            break;
        }
        const bool stop = cancel && cancel->load();
        if (stop || GetTickCount64() - began > limit) {
            TerminateProcess(p, 1);
            WaitForSingleObject(p, 2000);
            error = stop ? "Stopped." : "The plugin took too long and was stopped.";
            break;
        }
    }
    CloseHandle(p);
    DeleteFileW(log.c_str());
    return error;
}

struct Class {
    std::string cid, name, kind;
    bool effect() const { return kind.find("Instrument") == std::string::npos; }
};

inline std::vector<Class> classes(const std::wstring &exe, const std::wstring &plugin, std::string &error) {
    std::vector<Class> all;
    const std::wstring out = scratchName(L".txt");
    error = run(exe, {L"classes", plugin, out}, nullptr, 30000);
    std::string text;
    if (error.empty() && readFile(out, text, 1u << 20)) {
        std::istringstream lines(text);
        std::string line;
        while (std::getline(lines, line)) {
            const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) continue;
            Class c = {line.substr(0, a), line.substr(a + 1, b - a - 1), line.substr(b + 1)};
            if (goodCid(c.cid)) all.push_back(c);
        }
    }
    DeleteFileW(out.c_str());
    return all;
}

// a setting's path while the sound is made: points of (share of `span` seconds, value)
struct Track {
    uint32_t id;
    double span;
    std::vector<std::pair<float, float>> points;
};
inline std::string writeTracks(const std::vector<Track> &tracks) {
    std::ostringstream out;
    out.precision(9);
    for (const Track &t : tracks) {
        out << t.id << ' ' << t.span << ' ' << t.points.size();
        for (auto &p : t.points) out << ' ' << p.first << ' ' << p.second;
        out << '\n';
    }
    return out.str();
}

// a setting the plugin offers, or one turned in its window
struct Setting {
    uint32_t id;
    float value;
    std::string name;
};
inline std::vector<Setting> readSettings(const std::string &text) {
    std::vector<Setting> all;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line) && all.size() < 5000) {
        std::istringstream words(line);
        Setting s;
        if (!(words >> s.id >> s.value) || !(s.value >= 0 && s.value <= 1)) continue;
        std::getline(words >> std::ws, s.name);
        while (!s.name.empty() && (s.name.back() == '\r' || s.name.back() == '\t')) s.name.pop_back();
        if (s.name.size() > 60) s.name.resize(60);
        if (!s.name.empty()) all.push_back(s);
    }
    return all;
}

inline std::vector<Setting> settings(const std::wstring &exe, const VstRef &v, std::string &error) {
    const std::wstring path = find(v.file), out = scratchName(L".txt"), state = scratchName(L".state");
    std::string text;
    if (path.empty() || !goodCid(v.cid)) error = v.name + " is not installed here.";
    else {
        if (!v.state.empty()) writeFile(state, v.state);
        error = run(exe, {L"params", path, fromUtf8(v.cid), v.state.empty() ? L"-" : state, out}, nullptr, 60000);
        if (error.empty()) readFile(out, text, 1u << 20);
    }
    DeleteFileW(out.c_str()), DeleteFileW(state.c_str());
    return readSettings(text);
}

// the whole sound through the plugin, with `tail` seconds more for it to ring out
inline std::string process(const std::wstring &exe, const VstRef &v, const Sound &in, double tail, double mix, double bpm, Sound &out,
                           std::atomic<bool> *cancel, const std::vector<Track> &moves = {}, int seconds = 600) {
    const std::wstring path = find(v.file);
    const std::wstring a = scratchName(L"-in.wav"), b = scratchName(L"-out.wav"), state = scratchName(L".state"), path2 = scratchName(L".moves");
    std::string error;
    if (path.empty() || !goodCid(v.cid)) error = v.name + " is not installed here.";
    else if (!writeWav(a, in) || (!v.state.empty() && !writeFile(state, v.state)) || !writeFile(path2, writeTracks(moves))) error = "Cannot write the scratch files.";
    else error = run(exe, {L"render", path, fromUtf8(v.cid), v.state.empty() ? L"-" : state, a, b, std::to_wstring(tail),
                           std::to_wstring(bpm), path2}, cancel, seconds ? (DWORD)seconds * 1000 : INFINITE);
    DeleteFileW(path2.c_str());
    Sound wet;
    if (error.empty() && (!readWav(b, wet) || wet.empty())) error = "The plugin gave no sound.";
    DeleteFileW(a.c_str()), DeleteFileW(b.c_str()), DeleteFileW(state.c_str());
    if (!error.empty()) return error;
    const float w = (float)std::min(1.0, std::max(0.0, mix));
    for (size_t c = 0; c < wet.ch.size(); c++) {
        const std::vector<float> &dry = in.ch[std::min(c, in.ch.size() - 1)];
        for (size_t i = 0; i < wet.ch[c].size(); i++) wet.ch[c][i] = w * wet.ch[c][i] + (1 - w) * (i < dry.size() ? dry[i] : 0.f);
    }
    // the silence the tail did not use is left off
    size_t end = wet.frames();
    while (end > in.frames()) {
        bool quiet = true;
        for (auto &ch : wet.ch) quiet = quiet && std::fabs(ch[end - 1]) < 3e-5f;
        if (!quiet) break;
        end--;
    }
    for (auto &ch : wet.ch) ch.resize(end);
    out = std::move(wet);
    return "";
}

inline std::string toHex(const std::string &s) {
    static const char *const d = "0123456789abcdef";
    std::string h;
    for (unsigned char c : s) h += d[c >> 4], h += d[c & 15];
    return h;
}
inline std::string fromHex(const std::string &h) {
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    std::string s;
    for (size_t i = 0; i + 1 < h.size(); i += 2) {
        const int a = v(h[i]), b = v(h[i + 1]);
        if (a < 0 || b < 0) return "";
        s += (char)(a * 16 + b);
    }
    return s;
}

} // namespace vst
} // namespace cdp
