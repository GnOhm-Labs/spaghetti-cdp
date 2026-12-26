// "Report a problem": one zip with the patch, what failed and what it ran on, and the sounds if asked.
// Nothing is sent anywhere: the person mails the file.
#pragma once
#include "model.h"

#include <windows.h>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace report {
using namespace cdp;

inline std::string utf8(const std::wstring &w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

// folders under the user's own carry their name, which the report has no use for
inline std::string hideHome(std::string text) {
    char home[MAX_PATH] = "";
    const DWORD n = GetEnvironmentVariableA("USERPROFILE", home, MAX_PATH);
    if (!n || n >= MAX_PATH) return text;
    for (size_t at = 0; at + n <= text.size(); at++)
        if (!_strnicmp(text.c_str() + at, home, n)) text.replace(at, n, "%USERPROFILE%");
    return text;
}

// the patch, without where a VST3 lies and without what it keeps of its own
inline std::string shareablePatch(const std::string &patch) {
    std::string out, line;
    for (size_t at = 0; at < patch.size();) {
        const size_t end = patch.find('\n', at);
        line = patch.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? patch.size() : end + 1;
        if (!line.compare(0, 9, "vststate ")) continue;
        if (!line.compare(0, 4, "vst ")) {
            const size_t tab = line.find('\t'), slash = line.substr(0, tab).find_last_of("\\/");
            if (slash != std::string::npos) line = "vst " + line.substr(slash + 1);
        }
        out += line + "\n";
    }
    return hideHome(out);
}

inline std::string windowsVersion() {
    typedef LONG(WINAPI * Get)(OSVERSIONINFOW *);
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    const Get get = nt ? (Get)(void *)GetProcAddress(nt, "RtlGetVersion") : nullptr;
    OSVERSIONINFOW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    if (!get || get(&v) != 0) return "Windows";
    return "Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." + std::to_string(v.dwBuildNumber);
}

// a zip with its files stored as they are
inline uint32_t crc32(const std::string &d) {
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : d) {
        c ^= b;
        for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
typedef std::vector<std::pair<std::string, std::string>> Files; // name, contents
inline std::string zip(const Files &files) {
    std::string out, list;
    auto u16 = [](std::string &s, uint32_t v) { s += (char)(v & 255), s += (char)(v >> 8 & 255); };
    auto u32 = [&](std::string &s, uint32_t v) { u16(s, v & 0xFFFF), u16(s, v >> 16); };
    SYSTEMTIME t;
    GetLocalTime(&t);
    const uint32_t time = t.wHour << 11 | t.wMinute << 5 | t.wSecond / 2, date = (t.wYear - 1980) << 9 | t.wMonth << 5 | t.wDay;
    for (const auto &f : files) {
        const uint32_t at = (uint32_t)out.size(), crc = crc32(f.second), size = (uint32_t)f.second.size();
        std::string shared; // the part both headers have
        u16(shared, 20), u16(shared, 0), u16(shared, 0), u16(shared, time), u16(shared, date);
        u32(shared, crc), u32(shared, size), u32(shared, size), u16(shared, (uint32_t)f.first.size()), u16(shared, 0);
        u32(out, 0x04034B50), out += shared, out += f.first, out += f.second;
        u32(list, 0x02014B50), u16(list, 20), list += shared;
        u16(list, 0), u16(list, 0), u16(list, 0), u32(list, 0), u32(list, at), list += f.first;
    }
    const uint32_t at = (uint32_t)out.size();
    out += list;
    u32(out, 0x06054B50), u16(out, 0), u16(out, 0), u16(out, (uint32_t)files.size()), u16(out, (uint32_t)files.size());
    u32(out, (uint32_t)list.size()), u32(out, at), u16(out, 0);
    return out;
}

inline std::string wavBytes(const Sound &s) {
    wchar_t folder[MAX_PATH], file[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, folder) || !GetTempFileNameW(folder, L"spg", 0, file)) return "";
    std::string out;
    if (writeWav(file, s))
        if (FILE *f = _wfopen(file, L"rb")) {
            char part[65536];
            for (size_t n; (n = fread(part, 1, sizeof(part), f)) > 0;) out.append(part, n);
            fclose(f);
        }
    DeleteFileW(file);
    return out;
}

// ---- the small window that asks what went wrong ----

struct Asked {
    bool save = false, sounds = false;
    std::wstring words;
};

inline LRESULT CALLBACK askProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    Asked *a = (Asked *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (a && m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDOK) {
            std::wstring words(GetWindowTextLengthW(GetDlgItem(w, 100)) + 1, 0);
            words.resize(GetWindowTextW(GetDlgItem(w, 100), &words[0], (int)words.size()));
            a->words = words, a->save = true;
            a->sounds = IsDlgButtonChecked(w, 101) == BST_CHECKED;
        }
        DestroyWindow(w);
        return 0;
    }
    if (m == WM_CLOSE) {
        DestroyWindow(w);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

inline Asked ask(HINSTANCE module, HWND from) {
    Asked a;
    WNDCLASSW c = {};
    c.lpfnWndProc = askProc;
    c.hInstance = module;
    c.lpszClassName = L"SpaghettiReport";
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    c.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&c); // fails harmlessly the second time
    const HWND owner = from ? GetAncestor(from, GA_ROOT) : NULL;
    RECT size = {0, 0, 460, 318}, over = {0, 0, 1000, 700};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectEx(&size, style, FALSE, 0);
    if (owner) GetWindowRect(owner, &over);
    const int wide_ = size.right - size.left, high = size.bottom - size.top;
    const HWND w = CreateWindowExW(0, c.lpszClassName, L"Report a problem", style, (over.left + over.right - wide_) / 2,
                                   (over.top + over.bottom - high) / 2, wide_, high, owner, NULL, module, NULL);
    if (!w) return a;
    SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&a);
    auto add = [&](const wchar_t *kind, const wchar_t *text, DWORD how, int x, int y, int cx, int cy, int id) {
        const HWND e = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | how, x, y, cx, cy, w, (HMENU)(INT_PTR)id, module, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        return e;
    };
    add(L"STATIC", L"What went wrong? What did you do, and what did you expect to hear?", 0, 12, 12, 436, 18, 0);
    const HWND edit = add(L"EDIT", L"", WS_BORDER | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 12, 34, 436, 150, 100);
    add(L"BUTTON", L"Include Sound A and Sound B (if only your sound shows the problem)", WS_TABSTOP | BS_AUTOCHECKBOX, 12, 194, 436, 20, 101);
    add(L"STATIC", L"The report holds your patch with its notes, the latest errors, and which version, DAW and Windows you use. "
                   L"It is saved as a file on your desktop. Nothing is sent: you send the file yourself.", 0, 12, 222, 436, 48, 0);
    add(L"BUTTON", L"Save report", WS_TABSTOP | BS_DEFPUSHBUTTON, 246, 278, 96, 28, IDOK);
    add(L"BUTTON", L"Cancel", WS_TABSTOP, 352, 278, 96, 28, IDCANCEL);
    const bool was = owner && IsWindowEnabled(owner);
    if (was) EnableWindow(owner, FALSE);
    ShowWindow(w, SW_SHOW);
    SetFocus(edit);
    // its own loop, so that the DAW's key shortcuts do not take what is typed
    MSG m;
    while (IsWindow(w)) {
        const BOOL got = GetMessageW(&m, NULL, 0, 0);
        if (got <= 0) {
            if (!got) PostQuitMessage((int)m.wParam);
            break;
        }
        if (!IsDialogMessageW(w, &m)) TranslateMessage(&m), DispatchMessageW(&m);
    }
    if (was) EnableWindow(owner, TRUE), SetActiveWindow(owner);
    return a;
}

} // namespace report
