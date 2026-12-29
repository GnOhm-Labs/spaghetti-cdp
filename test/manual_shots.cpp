// Draws the manual's pictures from the code as it is, without opening a window.
// usage: manual-shots <cdp program folder> <folder for the .bmp files>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#define private public // a picture tool: it reaches into the editor to set the scene
#include "../src/plugin.cpp"
#undef private

#include <cstdio>
#include <memory>

void *moduleHandle = nullptr; // the DLL entry point has it, a program does not

static void wait(Model &m) {
    while (m.rendering()) Sleep(20);
}

static int find(const char *name) {
    for (size_t i = 0; i < procs().size(); i++)
        if (!strcmp(procs()[i].name, name)) return (int)i;
    return 0;
}

static void envelopePicture(Editor &editor, int which, const char *path) {
    const int width = 820, height = 420;
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bmp);
    editor.paintEnvelope(which, dc, width, height);
    if (path) {
        BITMAPFILEHEADER head = {0x4d42, 0, 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
        head.bfSize = head.bfOffBits + width * height * 4;
        FILE *f = fopen(path, "wb");
        fwrite(&head, sizeof(head), 1, f);
        fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, f);
        fwrite(bits, 4, width * height, f);
        fclose(f);
    }
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
}

static void patchPicture(Editor &editor, const char *path, int width, int height) {
    HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(mem, bmp);
    editor.paintPatch(mem, width, height);
    SelectObject(mem, old);
    if (path) {
        BITMAPINFOHEADER h = {sizeof(h), width, height, 1, 24, BI_RGB};
        const int stride = (width * 3 + 3) & ~3;
        std::vector<unsigned char> px((size_t)stride * height);
        GetDIBits(mem, bmp, 0, height, px.data(), (BITMAPINFO *)&h, DIB_RGB_COLORS);
        BITMAPFILEHEADER f = {0x4d42, (DWORD)(sizeof(f) + sizeof(h) + px.size()), 0, 0, sizeof(f) + sizeof(h)};
        if (FILE *out = fopen(path, "wb")) {
            fwrite(&f, sizeof(f), 1, out);
            fwrite(&h, sizeof(h), 1, out);
            fwrite(px.data(), 1, px.size(), out);
            fclose(out);
        }
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
}

struct ShotHost : Host { // a Reaper-like host, so the pictures show everything there is
    void settingChanged(int, float) override {}
    void dirty() override {}
    bool inReaper() override { return true; }
};

// a part of a picture, or a card drawn by itself
template <class Draw> static void save(const std::string &path, int width, int height, Draw draw) {
    HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(mem, bmp);
    draw(mem);
    SelectObject(mem, old);
    BITMAPINFOHEADER h = {sizeof(h), width, height, 1, 24, BI_RGB};
    std::vector<unsigned char> px((size_t)((width * 3 + 3) & ~3) * height);
    GetDIBits(mem, bmp, 0, height, px.data(), (BITMAPINFO *)&h, DIB_RGB_COLORS);
    BITMAPFILEHEADER f = {0x4d42, (DWORD)(sizeof(f) + sizeof(h) + px.size()), 0, 0, sizeof(f) + sizeof(h)};
    if (FILE *out = fopen(path.c_str(), "wb")) {
        fwrite(&f, sizeof(f), 1, out);
        fwrite(&h, sizeof(h), 1, out);
        fwrite(px.data(), 1, px.size(), out);
        fclose(out);
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
}

int main(int argc, char **argv) {
    cdp::update::state().off = true; // tests ask nobody for updates
    if (argc < 3) return printf("usage: manual-shots <cdp folder> <output folder>\n"), 2;
    const std::string dir = argv[1], out = std::string(argv[2]) + "/";
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &in, NULL);
    Model::startPatch = L"no such patch"; // not the Default of whoever runs this

    Sound a;
    a.rate = 48000;
    a.ch.assign(2, std::vector<float>(96000));
    unsigned noise = 1;
    for (int i = 0; i < 96000; i++) {
        const int b = i % 16000;
        noise = noise * 1103515245u + 12345u;
        const double n = ((noise >> 16) % 32768) / 16384.0 - 1.0;
        const bool low = (i / 16000) % 2 == 0;
        a.ch[0][i] = a.ch[1][i] = (float)((low ? std::sin(b * 0.012) : 0.6 * n + 0.4 * std::sin(b * 0.06)) * std::exp(-b / (low ? 3500.0 : 1800.0)) * 0.7);
    }
    Sound bb = a;
    for (auto &c : bb.ch)
        for (size_t i = 0; i < c.size(); i++) c[i] = (float)(0.5 * std::sin(i * 0.02) * (0.6 + 0.4 * std::sin(i * 0.0003)));

    static ShotHost host;
    auto scene = [&](Plugin *&p, Editor *&v) {
        p = new Plugin();
        p->initialize(nullptr);
        Model &m = p->model();
        m.programs = std::wstring(dir.begin(), dir.end());
        m.put(kA, a, "drums.wav");
        m.put(kB, bb, "drone.wav");
        m.patch = Patch();
        v = new Editor(m, host);
        v->lookAs();
        v->setTheme(0);
    };
    const int before = theme::saved();
    Plugin *p;
    Editor *v;

    { // the window, the envelopes, the card and the other themes
        scene(p, v);
        Model &m = p->model();
        const unsigned s = m.addNode(nSoundA, -1, 20, 180), r = m.addNode(nProcess, find("Repeat"), 230, 180);
        const unsigned t = m.addNode(nProcess, find("Time stretch"), 440, 180), e = m.addNode(nProcess, find("Echo"), 650, 180);
        const unsigned o = m.addNode(nOutput, -1, 860, 180);
        m.patch.connect(s, 0, r, 0), m.patch.connect(r, 0, t, 0), m.patch.connect(t, 0, e, 0), m.patch.connect(e, 0, o, 0);
        Curve &c = m.patch.node(t)->link.curves[0];
        c = {{0, .25f}, {.05f, .21f}, {.25f, .70f}, {.5f, .35f}, {.75f, .75f}, {.78f, .75f}, {1, .50f}};
        c[2].bend = -3.5f, c[3].bend = -3.f;
        v->openPatch();
        patchPicture(*v, nullptr, 1920, 1000);
        const POINT top = v->patchBoxTop(t);
        v->patchDown(top.x, top.y, false, false), v->patchUp(top.x, top.y);
        m.prepare(48000);
        m.renderPatch(), wait(m);
        { // something in the capture, with a part picked
            std::vector<float> l(48000), r(48000);
            for (int slot : {(int)kA, (int)kOut, (int)kB, (int)kOut}) {
                m.audition(slot);
                for (int i = 0; i < 3; i++) m.process(nullptr, nullptr, l.data(), r.data(), 48000);
                m.silence();
            }
        }
        patchPicture(*v, nullptr, 1920, 1000);
        v->patchKey('F', false);
        patchPicture(*v, nullptr, 1920, 1000);
        {
            POINT from = {}, to = {};
            v->capturePoint(0.34f, from), v->capturePoint(0.52f, to);
            v->patchDown(from.x, from.y, false, false), v->patchMove(to.x, to.y, false), v->patchUp(to.x, to.y);
        }
        patchPicture(*v, (out + "patch.bmp").c_str(), 1920, 1000);
        v->openEnvelope(t, -1);
        envelopePicture(*v, 0, (out + "env.bmp").c_str());
        HDC screen = GetDC(NULL), measure = CreateCompatibleDC(screen);
        const SIZE card = v->paintTip(measure, find("Time stretch"));
        DeleteDC(measure);
        ReleaseDC(NULL, screen);
        save(out + "card.bmp", card.cx, card.cy, [&](HDC dc) { v->paintTip(dc, find("Time stretch")); });
        for (int i = 1; i < theme::kCount; i++) {
            v->setTheme(i);
            patchPicture(*v, (out + "theme" + std::to_string(i) + ".bmp").c_str(), 1920, 1000);
        }
        v->setTheme(0);
    }
    { // a module with its optional settings open
        scene(p, v);
        Model &m = p->model();
        const unsigned d = m.addNode(nProcess, find("Drop grains"), 300, 100);
        m.patch.node(d)->folded = false;
        v->toggleMore(m.patch.node(d)->link.id);
        v->openPatch();
        patchPicture(*v, nullptr, 1500, 1000);
        const POINT top = v->patchBoxTop(d);
        v->patchDown(top.x, top.y, false, false), v->patchUp(top.x, top.y);
        patchPicture(*v, (out + "more.bmp").c_str(), 1500, 1000);
    }
    { // LFOs
        scene(p, v);
        Model &m = p->model();
        const unsigned s = m.addNode(nSoundA, -1, 20, 40), t = m.addNode(nProcess, find("Time stretch"), 240, 40);
        const unsigned f = m.addNode(nProcess, find("Band pass"), 460, 40), e = m.addNode(nProcess, find("Echo"), 680, 40);
        const unsigned o = m.addNode(nOutput, -1, 900, 40), lfo = m.addNode(nLfo, -1, 20, 300), step = m.addNode(nStepLfo, -1, 240, 330);
        m.patch.connect(s, 0, t, 0), m.patch.connect(t, 0, f, 0), m.patch.connect(f, 0, e, 0), m.patch.connect(e, 0, o, 0);
        for (unsigned id : {t, f, e}) m.patch.node(id)->folded = false;
        auto &steps = m.patch.node(step)->lfo.steps;
        static const float shape[16] = {.5f, .9f, .3f, .7f, 1, .1f, .6f, .4f, .2f, .8f, .5f, 1, 0, .7f, .3f, .6f};
        for (size_t i = 0; i < steps.size() && i < 16; i++) steps[i] = shape[i];
        m.patch.node(step)->lfo.sync = true;
        m.patch.modulate(lfo, t, 0, .4f), m.patch.modulate(lfo, e, 1, .4f), m.patch.modulate(step, f, 2, .65f);
        v->openPatch();
        patchPicture(*v, nullptr, 1500, 900);
        const POINT top = v->patchBoxTop(step);
        v->patchDown(top.x, top.y, false, false), v->patchUp(top.x, top.y);
        m.renderPatch(), wait(m);
        patchPicture(*v, nullptr, 1500, 900);
        patchPicture(*v, (out + "lfo.bmp").c_str(), 1500, 900);
    }
    { // several modules chosen: their settings side by side on the right
        scene(p, v);
        Model &m = p->model();
        const unsigned r = m.addNode(nProcess, find("Repeat"), 20, 80), t = m.addNode(nProcess, find("Time stretch"), 230, 80);
        const unsigned e = m.addNode(nProcess, find("Echo"), 440, 80);
        m.patch.connect(r, 0, t, 0), m.patch.connect(t, 0, e, 0);
        v->openPatch();
        v->chooseBoxes({r, t, e});
        patchPicture(*v, nullptr, 1500, 900);
        patchPicture(*v, (out + "multi.bmp").c_str(), 1500, 900);
    }
    theme::choose(before);
    printf("done\n");
    return 0;
}
