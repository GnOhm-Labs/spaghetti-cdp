// Asks GitHub, once in a run, whether a newer release is out. It only reads the release's
// number: nothing is downloaded or installed, and the page it opens is written here.
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <mutex>
#include <string>
#include <thread>

namespace cdp {
namespace update {

const wchar_t *const kPage = L"https://github.com/GnOhm-Labs/spaghetti-cdp/releases/latest";

struct State {
    std::mutex lock;
    std::string newer; // the version to offer; empty while there is none
    bool asked = false;
    bool off = false; // set by the tests, which ask nobody
};
inline State &state() {
    static State *s = new State; // never freed: the asking thread may outlive the window
    return *s;
}

// "v0.1.10" against "0.1.9"; anything but digits and dots is not a version
inline bool isNewer(std::string tag, const std::string &mine) {
    if (!tag.empty() && tag[0] == 'v') tag.erase(0, 1);
    if (tag.empty() || tag.size() > 20 || tag.find_first_not_of("0123456789.") != std::string::npos) return false;
    const char *a = tag.c_str(), *b = mine.c_str();
    for (int i = 0; i < 4; i++) {
        char *end = nullptr;
        const long x = strtol(a, &end, 10);
        a = *end ? end + 1 : end;
        const long y = strtol(b, &end, 10);
        b = *end ? end + 1 : end;
        if (x != y) return x > y;
    }
    return false;
}

inline void found(const std::string &tag, const std::string &mine) {
    if (!isNewer(tag, mine)) return;
    std::lock_guard<std::mutex> lock(state().lock);
    state().newer = tag[0] == 'v' ? tag.substr(1) : tag;
}
inline std::string newer() {
    std::lock_guard<std::mutex> lock(state().lock);
    return state().newer;
}

inline std::string latestTag() {
    std::string body;
    HINTERNET net = WinHttpOpen(L"SpaghettiCDP", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!net) return "";
    WinHttpSetTimeouts(net, 5000, 5000, 5000, 5000);
    HINTERNET host = WinHttpConnect(net, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET ask = host ? WinHttpOpenRequest(host, L"GET", L"/repos/GnOhm-Labs/spaghetti-cdp/releases/latest", NULL, WINHTTP_NO_REFERER,
                                              WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                         : NULL;
    if (ask && WinHttpSendRequest(ask, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(ask, NULL)) {
        char block[4096];
        DWORD n = 0;
        while (body.size() < 500000 && WinHttpReadData(ask, block, sizeof(block), &n) && n) body.append(block, n);
    }
    if (ask) WinHttpCloseHandle(ask);
    if (host) WinHttpCloseHandle(host);
    WinHttpCloseHandle(net);
    size_t at = body.find("\"tag_name\"");
    if (at == std::string::npos) return "";
    at = body.find('"', body.find(':', at));
    const size_t end = at == std::string::npos ? at : body.find('"', at + 1);
    return end == std::string::npos ? "" : body.substr(at + 1, end - at - 1);
}

inline void start(const std::string &mine) {
    {
        std::lock_guard<std::mutex> lock(state().lock);
        if (state().asked || state().off) return;
        state().asked = true;
    }
    // the plugin stays loaded while the question is out, even if the host lets go of it
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&kPage, &self)) return;
    std::thread([mine] { found(latestTag(), mine); }).detach();
}

} // namespace update
} // namespace cdp
