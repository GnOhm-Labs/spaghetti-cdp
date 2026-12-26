// The colour schemes. The one picked is kept for the user, not with the project.
#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

namespace theme {

enum Role {
    bg, bg2, well, panel, body, head, frame, edge, grid, badge, dots, ink, dim, accent, sel, iohead, mixhead, notehead, slider, cable, play, working, off, onaccent, knobtrack, mod,
    kRoles
};
struct Theme {
    const wchar_t *name;
    unsigned rgb[kRoles]; // in the order of Role
};
inline const Theme kThemes[] = {
    {L"Green",
     {0x181a1b, 0x18191b, 0x141516, 0x272b2d, 0x222527, 0x33383b, 0x1e2022, 0x3a3f42, 0x2b2e30,
      0x3e4648, 0x565c60, 0xe6e8e4, 0x848a8a, 0x78c4aa, 0x3e685c, 0x3f6f62, 0x4a4266, 0x4a4a4a,
      0x5b5277, 0x6f8f86, 0xf0b45a, 0x6fb0ff, 0x646464, 0x121616, 0x1b1d1f, 0xb79cf5}},
    {L"Black and white",
     {0x000000, 0x000000, 0x000000, 0x141414, 0x0c0c0c, 0x262626, 0x101010, 0x4a4a4a, 0x222222,
      0x303030, 0x606060, 0xffffff, 0x8c8c8c, 0xffffff, 0x4d4d4d, 0x404040, 0x333333, 0x383838,
      0x6e6e6e, 0x9a9a9a, 0xff4040, 0xbbbbbb, 0x555555, 0x000000, 0x1f1f1f, 0x9a7cff}},
    {L"Paper",
     {0xf4f2ec, 0xf4f2ec, 0xffffff, 0xe6e3da, 0xfbfaf7, 0xdedad0, 0xffffff, 0xa8a49a, 0xdcd9d0,
      0xd2cec4, 0xa8a49a, 0x151515, 0x6c6a64, 0x151515, 0xc4c0b4, 0xc9c5b8, 0xd8d5cc, 0xe4e1d8,
      0xb4b0a4, 0x55534d, 0xc8401e, 0x2b62c4, 0xb4b0a4, 0xffffff, 0xdad7ce, 0x6a3fc0}},
    {L"Amber",
     {0x0e0a04, 0x0e0a04, 0x080602, 0x1e1608, 0x151005, 0x2e220b, 0x171104, 0x4a3810, 0x251c09,
      0x33260c, 0x6a5016, 0xffc25a, 0xa07a36, 0xffa318, 0x5c420e, 0x4e380c, 0x3a2c10, 0x33280e,
      0x7a5814, 0xb07c1c, 0xfff0c8, 0xffd98a, 0x5a4a2a, 0x140e02, 0x1a1307, 0xff7a5c}},
    {L"Blue slate",
     {0x141a24, 0x131923, 0x0e131b, 0x212b3a, 0x1b2330, 0x2c394d, 0x182030, 0x3b4b63, 0x263142,
      0x34435a, 0x526785, 0xe4ecf7, 0x8292aa, 0x6fb2ff, 0x2f507c, 0x2e5585, 0x4a4478, 0x3d4a5e,
      0x52649a, 0x6c8cb4, 0xff8a7a, 0x9ae6c0, 0x5a6474, 0x0c1420, 0x151b26, 0xc39bff}},
};
const int kCount = (int)(sizeof(kThemes) / sizeof(*kThemes));

inline int saved() {
    DWORD v = 0, size = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Theme", RRF_RT_REG_DWORD, NULL, &v, &size);
    return v < (DWORD)kCount ? (int)v : 0;
}
inline int &current() {
    static int at = saved();
    return at;
}
inline void choose(int i) {
    if (i < 0 || i >= kCount) return;
    current() = i;
    const DWORD v = (DWORD)i;
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render", L"Theme", REG_DWORD, &v, sizeof(v));
}

inline Gdiplus::Color color(Role r, int alpha = 255) {
    const unsigned c = kThemes[current()].rgb[r];
    return Gdiplus::Color((BYTE)alpha, (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c);
}
inline COLORREF ref(Role r) {
    const unsigned c = kThemes[current()].rgb[r];
    return RGB(c >> 16, c >> 8 & 255, c & 255);
}

} // namespace theme
