// The standalone program, run with its window never shown: projects, sound devices and batch.
// usage: standalone-test <work folder>   (run from beside Spaghetti CDP.exe, for its Resources)
#define wWinMain appMain
#include "../src/standalone.cpp"
#undef wWinMain

#include <cstdio>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static void pump(DWORD ms) {
    const DWORD end = GetTickCount() + ms;
    MSG m;
    while (GetTickCount() < end) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) TranslateMessage(&m), DispatchMessageW(&m);
        Sleep(10);
    }
}

int wmain(int argc, wchar_t **argv) {
    cdp::update::state().off = true; // tests ask nobody for updates
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) return 2;
    const std::wstring work = argv[1];
    OleInitialize(NULL);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = mainProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"SpaghettiTest";
    RegisterClassW(&wc);
    app.window = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 1200, 800, NULL, NULL, wc.hInstance, NULL);
    app.quiet = true;
    { // a new one opens as the patch called Default
        Patch two;
        Node a, b;
        a.type = nSoundA, a.link.id = 1, b.type = nOutput, b.link.id = 2, b.x = 300;
        two.nodes = {a, b};
        Model::startPatch = work + L"\\Default.cdppatch";
        CHECK(vst::writeFile(Model::startPatch, writePatch(two)));
        app.begin(L"");
        pump(500);
        CHECK(app.plugin_->model().patch.nodes.size() == 2 && app.plugin_->model().patchName == "Default");
        Model::startPatch = L"no such patch";
        app.start(L"");
    }
    pump(1000);
    CHECK(app.plugin_ && app.view_ && GetMenu(app.window));
    printf("opened; audio says: %s\n", app.plugin_->model().status().c_str());

    // a patch with one process between A and the Output
    int proc = -1;
    for (size_t i = 0; i < procs().size() && proc < 0; i++)
        if (std::string(procs()[i].group) == "Waveset" && procs()[i].kind != Make) proc = (int)i;
    Model &m = app.plugin_->model();
    m.patch = Patch();
    m.fill(0, proc);
    m.patchFromSlots();
    printf("process: %s, %d boxes\n", procs()[proc].name, (int)m.patch.nodes.size());

    // save, reopen: the patch comes back
    const size_t boxes = m.patch.nodes.size();
    app.plugin_->file = work + L"\\p.spaghetti";
    CHECK(app.save(false));
    app.start(L"");
    app.start(work + L"\\p.spaghetti");
    pump(500);
    CHECK(app.plugin_->file == work + L"\\p.spaghetti");
    CHECK(app.plugin_->model().patch.nodes.size() == boxes);
    CHECK(app.plugin_->projectFolder() == work);

    // the tempo box: there, rolled with the wheel, and typed tempo goes the same way
    {
        Editor *e = static_cast<Editor *>(app.view_);
        RECT c;
        GetClientRect(app.window, &c);
        // a window that is not shown is never painted, so the test paints it into a picture
        Gdiplus::Bitmap picture(c.right, c.bottom, PixelFormat32bppRGB);
        auto draw = [&] {
            Gdiplus::Graphics g(&picture);
            HDC dc = g.GetHDC();
            HDC mem = CreateCompatibleDC(NULL);
            HBITMAP bits = CreateBitmap(1, 1, 1, 32, NULL);
            HBITMAP dib;
            BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), c.right, -c.bottom, 1, 32}};
            void *pixels;
            dib = CreateDIBSection(mem, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
            HGDIOBJ old = SelectObject(mem, dib);
            e->paintPatch(mem, c.right, c.bottom);
            BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(dib), DeleteObject(bits), DeleteDC(mem);
            g.ReleaseHDC(dc);
        };
        draw();
        const RECT box = e->tempoBox_;
        CHECK(box.right - box.left == 80);
        const std::wstring before = setting(L"Tempo");
        const double was = app.plugin_->model().tempo.load();
        e->patchWheel(box.left + 5, box.top + 5, 3);
        CHECK(app.plugin_->model().tempo.load() == was + 3);
        app.newTempo(174);
        CHECK(app.plugin_->model().tempo.load() == 174);
        // a press and release without moving asks for the box to type in; dragging up raises it
        e->patchDown(box.left + 40, box.top + 10, false, false);
        e->patchMove(box.left + 40, box.top - 20, false);
        e->patchUp(box.left + 40, box.top - 20);
        CHECK(app.plugin_->model().tempo.load() == 175); // one step, however far
        app.newTempo(174);
        draw();
        { // the same drag as the window gets it from a mouse
            const HWND w = FindWindowExW(GetWindow(app.window, GW_CHILD), NULL, L"CdpRenderPatch", NULL);
            const int x = box.left + 40;
            SendMessageW(w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, 30));
            for (int y = 28; y >= -70; y -= 2) SendMessageW(w, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y)), Sleep(25);
            SendMessageW(w, WM_LBUTTONUP, 0, MAKELPARAM(x, -70));
            printf("window drag up 100 px: 174 -> %g\n", app.plugin_->model().tempo.load());
            CHECK(app.plugin_->model().tempo.load() == 190);
            app.newTempo(174);
        }
        const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        picture.Save((work + L"\\window.png").c_str(), &png, NULL);
        { // the Output module's fader, and its meter while something plays
            Model &m = app.plugin_->model();
            const float level = m.level;
            const Node *out = nullptr;
            for (const Node &n : m.patch.nodes)
                if (n.type == nOutput) out = &n;
            CHECK(out);
            const POINT half = e->faderPoint(*out, 0.5f), top = e->faderPoint(*out, 1.2f);
            e->patchDown(half.x, half.y, false, false);
            e->patchUp(half.x, half.y);
            CHECK(std::fabs(m.level - 0.75f) < 0.03f);
            e->patchDown(half.x, half.y, false, false);
            e->patchMove(top.x, top.y, false);
            e->patchUp(top.x, top.y);
            CHECK(std::fabs(m.level - 1.5f) < 0.01f);
            e->patchDown(half.x, half.y, true, false); // right click: as it was from the start
            e->patchUp(half.x, half.y);
            CHECK(std::fabs(m.level - 0.8f) < 0.01f);
            Sound s;
            s.rate = 44100;
            s.ch.assign(2, std::vector<float>(441000));
            for (int i = 0; i < 441000; i++) s.ch[0][i] = 0.6f * (float)std::sin(i * 0.03), s.ch[1][i] = s.ch[0][i] * 0.2f;
            m.put(kOut, s, "tone");
            m.audition(kOut);
            std::vector<float> l(512), r(512);
            m.process(nullptr, nullptr, l.data(), r.data(), 512);
            draw();
            picture.Save((work + L"\\meter.png").c_str(), &png, NULL);
            m.silence();
            m.put(kOut, Sound(), "");
            m.level = level;
            draw();
        }
        { // a knob: follows a slow mouse gently and without steps, a double-click takes a typed value
            Model &m = app.plugin_->model();
            unsigned id = 0;
            for (const Node &n : m.patch.nodes)
                if (n.type == nProcess) id = n.link.id;
            const Node *n = m.patch.node(id);
            CHECK(n && !n->link.knobs.empty());
            const Param q = knobParam(n->link, 0);
            const POINT on = e->faderPoint(*n, 0.5f);
            const POINT body = {on.x - 80, on.y};
            e->patchDown(body.x, body.y, false, false); // choose it, so its knobs are on the right
            e->patchUp(body.x, body.y);
            draw();
            POINT k = {};
            CHECK(e->knobPoint(0, k));
            auto plain = [&] { return toPlain(q, m.patch.node(id)->link.knobs[0]); };
            std::wstring asked;
            double answer = q.low + 7;
            e->askNumber = [&](const std::wstring &label, double &v) { return asked = label, v = answer, true; };
            e->patchDown(k.x, k.y, false, true);
            CHECK(!asked.empty() && std::fabs(plain() - answer) < 0.01);
            const double before_ = plain();
            e->patchDown(k.x, k.y, false, false);
            const float turned = m.patch.node(id)->link.knobs[0];
            for (int i = 1; i <= 15; i++) e->patchMove(k.x, k.y - i, false); // 15 pixels, slowly
            { // with Auto on a quick render does not wait for the knob to be let go
                const bool was = e->autoRender();
                for (int i = 0; i < 1000 && m.rendering(); i++) Sleep(20);
                m.took = 0;
                const unsigned long long before = m.began;
                Sleep(20);
                e->setAutoRender(true);
                e->autoTick(GetTickCount());
                CHECK(m.began > before);
                for (int i = 0; i < 1000 && m.rendering(); i++) Sleep(20);
                printf("live render while dragging: %u ms (%s)\n", m.took.load(), m.status().c_str());
                e->setAutoRender(was);
            }
            e->patchUp(k.x, k.y - 15);
            printf("knob %s: typed %g, slow drag of 15 px -> %g\n", q.name, before_, plain());
            CHECK(std::fabs(m.patch.node(id)->link.knobs[0] - turned - 0.015f) < 0.001f);
            answer = 1e9; // past the end: the end
            e->patchDown(k.x, k.y, false, true);
            CHECK(std::fabs(plain() - q.high) < 0.01 * std::max(1.0, q.high));
            e->askNumber = nullptr;
        }
        { // a wide window, as when maximized: theme to report a problem are in the top row
            Gdiplus::Bitmap broad(2200, c.bottom, PixelFormat32bppRGB);
            Gdiplus::Graphics g(&broad);
            HDC dc = g.GetHDC();
            HDC mem = CreateCompatibleDC(NULL);
            BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), 2200, -c.bottom, 1, 32}};
            void *pixels;
            HBITMAP dib = CreateDIBSection(mem, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
            HGDIOBJ old = SelectObject(mem, dib);
            e->paintPatch(mem, 2200, c.bottom);
            BitBlt(dc, 0, 0, 2200, c.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(dib), DeleteDC(mem);
            g.ReleaseHDC(dc);
            broad.Save((work + L"\\wide.png").c_str(), &png, NULL);
            draw();
        }
        { // the drop-down of saved patches lists what is in a folder, by name
            const std::wstring in = work + L"\\patches";
            CreateDirectoryW(in.c_str(), NULL);
            for (const wchar_t *name : {L"\\zebra.cdppatch", L"\\Apple.cdppatch", L"\\other.txt"}) CHECK(vst::writeFile(in + name, "x"));
            const auto found = Editor::patchesIn(in);
            CHECK(found.size() == 2 && found[0] == in + L"\\Apple.cdppatch" && found[1] == in + L"\\zebra.cdppatch");
            CHECK(Editor::patchesIn(work + L"\\nothing").empty());
        }
        { // the name drops the list down, a press elsewhere closes it, a row loads its patch
            draw();
            const RECT n = e->patchNameBox_;
            CHECK(n.right > n.left);
            e->patchDown(n.left + 5, n.top + 5, false, false);
            e->patchUp(n.left + 5, n.top + 5);
            CHECK(e->patchList_);
            const std::wstring in = work + L"\\patches\\Apple.cdppatch";
            CHECK(vst::writeFile(in, writePatch(app.plugin_->model().patch)));
            e->patchFiles_ = {in, work + L"\\patches\\zebra.cdppatch"};
            draw();
            picture.Save((work + L"\\list.png").c_str(), &png, NULL);
            const RECT l = e->patchListRect_;
            e->patchDown(l.left + 20, l.bottom + 200, false, false);
            CHECK(!e->patchList_);
            e->patchDown(n.left + 5, n.top + 5, false, false);
            e->patchUp(n.left + 5, n.top + 5);
            e->patchFiles_ = {in};
            draw();
            e->patchDown(e->patchListRect_.left + 20, e->patchListRect_.top + 14, false, false);
            CHECK(!e->patchList_ && app.plugin_->model().patchName == "Apple");
            draw();
        }
        app.newTempo(was);
        if (before.empty()) RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\CDP Render\\Standalone", L"Tempo");
        else keep(L"Tempo", before);
    }

    // three sounds and one file that is not a sound
    std::vector<std::wstring> files;
    for (int k = 0; k < 3; k++) {
        Sound s;
        s.rate = 44100;
        s.ch.assign(2, std::vector<float>(44100));
        for (int i = 0; i < 44100; i++) s.ch[0][i] = s.ch[1][i] = 0.5f * (float)std::sin(i * 0.02 * (k + 1));
        files.push_back(work + L"\\in" + std::to_wstring(k) + L".wav");
        CHECK(writeWav(files.back(), s));
    }
    files.push_back(work + L"\\bad.wav");
    CHECK(vst::writeFile(files.back(), "not a sound"));
    const std::wstring out = work + L"\\out";
    CreateDirectoryW(out.c_str(), NULL);
    for (int round = 0; round < 2; round++) { // the second must not overwrite the first
        app.runBatch(files, out);
        for (int i = 0; i < 600 && app.batch_.window; i++) pump(100);
        CHECK(!app.batch_.window);
        CHECK(app.batch_.failed.size() == 1);
        for (auto &f : app.batch_.failed) printf("failed, as meant: %ls\n", f.c_str());
    }
    for (int k = 0; k < 3; k++)
        for (const wchar_t *tail : {L".wav", L" (2).wav"}) {
            Sound s;
            CHECK(readWav(out + L"\\in" + std::to_wstring(k) + tail, s) && !s.empty());
        }
    CHECK(IsWindowEnabled(app.window));
    app.changed_ = false;
    app.end();
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
