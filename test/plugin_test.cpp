// Drives the plugin as a host would and saves a picture of the window.
// usage: plugin-test <cdp program folder> [picture.bmp]
#include "../src/plugin.cpp"

#include <chrono>
#include <cstdio>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"

void *moduleHandle = nullptr; // the DLL entry point has it, a test program does not

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static const int kBlock = 256;

struct Heard {
    float peak = 0;
    double rms = 0;
    bool finite = true;
};

// input: a steady tone at that level, or nothing
static Heard run(Plugin &p, float seconds, float input = 0, int note = -1, bool on = true) {
    std::vector<float> l(kBlock), r(kBlock), in(kBlock);
    float *outs[2] = {l.data(), r.data()}, *ins[2] = {in.data(), in.data()};
    AudioBusBuffers out, inb;
    out.numChannels = inb.numChannels = 2;
    out.channelBuffers32 = outs;
    inb.channelBuffers32 = ins;
    Heard h;
    double sum = 0;
    const int blocks = (int)(seconds * 48000 / kBlock) + 1;
    int t = 0;
    for (int b = 0; b < blocks; b++) {
        for (int i = 0; i < kBlock; i++) in[i] = input * (float)std::sin(t++ * 0.03);
        EventList events(8);
        if (b == 0 && note >= 0) {
            Event e = {};
            e.type = on ? Event::kNoteOnEvent : Event::kNoteOffEvent;
            if (on) e.noteOn.pitch = (int16)note, e.noteOn.velocity = 1;
            else e.noteOff.pitch = (int16)note;
            events.addEvent(e);
        }
        ProcessData data;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &inb;
        data.outputs = &out;
        data.inputEvents = &events;
        p.process(data);
        for (int i = 0; i < kBlock; i++) {
            h.finite = h.finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            h.peak = std::fmax(h.peak, std::fabs(l[i]));
            sum += (double)l[i] * l[i];
        }
    }
    h.rms = std::sqrt(sum / (blocks * kBlock));
    return h;
}

static void wait(Model &m) {
    while (m.rendering()) Sleep(20);
}

static int find(const char *name) {
    for (size_t i = 0; i < procs().size(); i++)
        if (!strcmp(procs()[i].name, name)) return (int)i;
    return 0;
}

static void picture(Editor &editor, const char *path) {
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), kWidth, -kHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bmp);
    editor.paint(dc);
    if (path) {
        BITMAPFILEHEADER head = {0x4d42, 0, 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
        head.bfSize = head.bfOffBits + kWidth * kHeight * 4;
        FILE *f = fopen(path, "wb");
        fwrite(&head, sizeof(head), 1, f);
        fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, f);
        fwrite(bits, 4, kWidth * kHeight, f);
        fclose(f);
    }
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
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

// ---- the patch: boxes, cables, rendering only what changed, saving, the window ----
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

static void patchTests(const std::string &dir, const char *path) {
    printf("patch\n");
    Plugin *p = new Plugin();
    p->initialize(nullptr);
    Model &m = p->model();
    m.programs = std::wstring(dir.begin(), dir.end());
    Sound a, b;
    a.rate = b.rate = 44100;
    a.ch.assign(2, std::vector<float>(44100));
    b.ch.assign(1, std::vector<float>(44100));
    for (int i = 0; i < 44100; i++) {
        a.ch[0][i] = a.ch[1][i] = 0.5f * (float)sin(i * 0.031) * (float)exp(-(i % 11025) / 2000.0);
        b.ch[0][i] = 0.4f * (float)sin(i * 0.011);
    }
    m.put(kA, a, "a.wav");
    m.put(kB, b, "b.wav");

    const int stretch = find("Time stretch"), repeat = find("Repeat"), vocode = find("Vocode (B shapes A)");
    CHECK(stretch >= 0 && repeat >= 0 && vocode >= 0);
    m.patch = Patch();
    const unsigned sa = m.addNode(nSoundA, -1, 20, 40), sb = m.addNode(nSoundB, -1, 20, 300);
    const unsigned x = m.addNode(nProcess, stretch, 240, 40), y = m.addNode(nProcess, repeat, 440, 40);
    const unsigned v = m.addNode(nProcess, vocode, 240, 220), mixer = m.addNode(nMix, -1, 660, 120);
    const unsigned out = m.addNode(nOutput, -1, 880, 120);
    CHECK(m.patch.connect(sa, 0, x, 0) && m.patch.connect(x, 0, y, 0) && m.patch.connect(y, 0, mixer, 0));
    CHECK(m.patch.connect(sa, 0, v, 0) && m.patch.connect(sb, 0, v, 1) && m.patch.connect(v, 0, mixer, 1));
    CHECK(m.patch.connect(mixer, 0, out, 0));
    CHECK(!m.patch.connect(y, 0, x, 0));  // a ring
    CHECK(!m.patch.connect(x, 0, x, 0));  // into itself
    CHECK(!m.patch.connect(x, 0, y, 1));  // no such socket
    CHECK(m.patch.inputs(*m.patch.node(mixer)) == 3 && m.patch.cables.size() == 7);

    auto render = [&](unsigned target) {
        const int before = m.runs;
        m.renderPatch(target);
        wait(m);
        return (int)m.runs - before;
    };
    CHECK(render(0) == 7);
    printf("  %s\n", m.status().c_str());
    CHECK(m.sound(kOut) && m.sound(kOut)->seconds() > 2);
    CHECK(render(0) == 0); // nothing changed, nothing computed
    m.patch.node(y)->link.knobs[0] = 0.4f;
    CHECK(render(0) == 3); // that box, the mix and the output
    std::map<unsigned, uint64_t> memo;
    CHECK(m.state(x, memo) == Model::boxDone);
    m.patch.node(x)->link.knobs[0] = 0.3f;
    memo.clear();
    CHECK(m.state(x, memo) == Model::boxStale && m.state(y, memo) == Model::boxStale && m.state(v, memo) == Model::boxDone);
    CHECK(render(x) == 1); // only up to the box asked for
    CHECK(m.sound(kHear) && m.heard == x);
    m.patch.node(mixer)->gains[1] = 0.25f;
    CHECK(render(0) == 3); // repeat (still to do), mix, output
    m.patch.node(y)->link.bypass = true;
    CHECK(render(0) == 3);
    CHECK(m.madeBy(y) == m.madeBy(x));
    const double mixed = m.sound(kOut)->seconds();
    m.put(kB, b, "b again.wav"); // a new sound makes what hangs from it out of date
    CHECK(render(0) == 4);       // B, vocode, mix, output

    // a new sound per channel, and one after another
    const unsigned split = m.addNode(nSplit, -1, 660, 400), join = m.addNode(nJoin, -1, 880, 400);
    CHECK(m.patch.connect(sa, 0, split, 0) && m.patch.connect(split, 0, join, 0) && m.patch.connect(split, 1, join, 1));
    render(join);
    CHECK(m.sound(kHear) && m.sound(kHear)->ch.size() == 1 && std::fabs(m.sound(kHear)->seconds() - 2) < 0.01);

    // errors name the box
    const unsigned lone = m.addNode(nProcess, repeat, 20, 500);
    render(lone);
    CHECK(m.status().find("Repeat") != std::string::npos && m.status().find("plugged") != std::string::npos);

    // several cables into one input are added up
    {
        const unsigned both = m.addNode(nProcess, repeat, 20, 640);
        CHECK(m.patch.connect(sa, 0, both, 0) && m.patch.connect(sb, 0, both, 0));
        CHECK(!m.patch.connect(sb, 0, both, 0)); // the same cable again
        CHECK(m.patch.feeding(both, 0).size() == 2 && m.intoBox(both) && m.intoBox(both) == m.intoBox(both));
        CHECK(m.intoBox(both) != m.sound(kA));
        CHECK(render(both) >= 1 && m.sound(kHear));
        Patch again;
        unsigned n = 5000;
        CHECK(readPatch(writePatch(m.patch), again, [&] { return ++n; }) && again.cables.size() == m.patch.cables.size());
        m.patch.unplug(m.patch.feeding(both, 0).back());
        CHECK(m.patch.feeding(both, 0).size() == 1 && render(both) == 1);
        m.patch.remove(both);
    }

    // as text and back
    Curve drawn = {{0, 0.2f, -2.5f}, {0.5f, 0.9f}, {1, 0.1f}};
    m.patch.node(x)->link.curves[0] = drawn;
    const unsigned note = m.addNode(nNote, -1, 500, 500);
    m.patch.node(note)->note = "two lines\nof note";
    const std::string text = writePatch(m.patch);
    Patch back;
    unsigned next = 1000;
    CHECK(readPatch(text, back, [&] { return ++next; }));
    CHECK(back.nodes.size() == m.patch.nodes.size() && back.cables.size() == m.patch.cables.size());
    CHECK(writePatch(back).size() >= text.size() - 8);
    bool curveBack = false, noteBack = false;
    for (const Node &n : back.nodes) {
        if (n.type == nProcess && n.link.proc == stretch) curveBack = n.link.curves[0].size() == 3 && n.link.curves[0][1].v == 0.9f && n.link.curves[0][0].bend == -2.5f && n.link.curves[0][1].bend == 0;
        if (n.type == nNote) noteBack = n.note == "two lines\nof note";
    }
    CHECK(curveBack && noteBack);
    CHECK(!readPatch("something else", back, [&] { return ++next; }));
    CHECK(!readPatch("cdppatch 1\nnode 1 0 0 0 0 Waveset/Nothing\n", back, [&] { return ++next; })); // cut short
    CHECK(render(0) >= 1); // the drawn envelope goes to CDP
    printf("  %s\n", m.status().c_str());
    CHECK(m.status().find("Done") == 0);

    // saved in the project
    MemoryStream *kept = new MemoryStream();
    CHECK(p->getState(kept) == kResultOk);
    kept->seek(0, IBStream::kIBSeekSet, nullptr);
    Plugin *q = new Plugin();
    q->initialize(nullptr);
    CHECK(q->setState(kept) == kResultOk);
    CHECK(q->model().patch.nodes.size() == m.patch.nodes.size() && q->model().patch.cables.size() == m.patch.cables.size());
    q->release();
    kept->release();

    // the window, worked without being shown
    Editor *editor = new Editor(m, *p); editor->lookAs(); // not what this computer has hidden
    editor->openPatch();
    CHECK(editor->patchWindow() == NULL);
    const int W = 1500, H = 900;
    patchPicture(*editor, nullptr, W, H);
    auto click = [&](int cx, int cy, bool twice = false) {
        editor->patchDown(cx, cy, false, twice);
        editor->patchUp(cx, cy);
        patchPicture(*editor, nullptr, W, H);
    };
    auto drag = [&](POINT from, POINT to) {
        editor->patchDown(from.x, from.y, false, false);
        editor->patchMove((from.x + to.x) / 2, (from.y + to.y) / 2, false);
        editor->patchMove(to.x, to.y, false);
        editor->patchUp(to.x, to.y);
        patchPicture(*editor, nullptr, W, H);
    };
    const size_t cables = m.patch.cables.size(), boxes = m.patch.nodes.size();
    drag(editor->patchPort(x, 0, true), editor->patchPort(lone, 0, false));
    CHECK(m.patch.cables.size() == cables + 1 && m.patch.into(lone, 0) && m.patch.into(lone, 0)->from == x);
    editor->patchKey('Z', true);
    CHECK(m.patch.cables.size() == cables);
    editor->patchKey('Y', true);
    CHECK(m.patch.cables.size() == cables + 1);
    patchPicture(*editor, nullptr, W, H);
    drag(editor->patchPort(lone, 0, false), POINT{600, 700}); // let go over nothing: what is plugged in stays
    CHECK(m.patch.cables.size() == cables + 1);
    unsigned source = 0;
    for (const Node &n : m.patch.nodes)
        if (n.type == nSoundA) source = n.link.id;
    drag(editor->patchPort(lone, 0, false), editor->patchPort(source, 0, true)); // a second one, from the input's end
    CHECK(source && m.patch.feeding(lone, 0).size() == 2 && m.patch.cables.size() == cables + 2);
    editor->patchKey('Z', true);
    CHECK(m.patch.feeding(lone, 0).size() == 1);
    editor->patchKey('Z', true); // and the first one too, to draw it backwards
    CHECK(m.patch.cables.size() == cables);
    drag(editor->patchPort(lone, 0, false), editor->patchPort(x, 0, true));
    CHECK(m.patch.into(lone, 0) && m.patch.into(lone, 0)->from == x);

    POINT at = editor->patchBoxTop(lone);
    drag(at, POINT{at.x + 60, at.y + 24});
    CHECK(editor->patchSelected() == lone && editor->patchBoxTop(lone).x > at.x + 30);
    editor->patchKey('B', false);
    CHECK(m.patch.node(lone)->link.bypass);
    editor->patchKey('D', true);
    CHECK(m.patch.nodes.size() == boxes + 1);
    editor->patchKey(VK_DELETE, false);
    CHECK(m.patch.nodes.size() == boxes);

    // a box from the list goes in after the chosen one
    at = editor->patchBoxTop(v);
    click(at.x, at.y);
    editor->setSearch(L"repeat");
    patchPicture(*editor, nullptr, W, H);
    const int firstY = 44 + 34 + 6 * 23 + 4 + 20 + 10; // the first one found
    const size_t had = m.patch.nodes.size();
    click(100, firstY);
    CHECK(m.patch.nodes.size() == had && editor->patchMarked() >= 0); // one click only lights it
    click(100, firstY, true);
    CHECK(m.patch.nodes.size() == had + 1);
    const unsigned added = editor->patchSelected();
    CHECK(added != v && added && m.patch.into(added, 0) && m.patch.into(added, 0)->from == v);
    CHECK(m.patch.into(mixer, 1) && m.patch.into(mixer, 1)->from == added);
    editor->patchKey(VK_DELETE, false); // and the line closes up again
    CHECK(m.patch.into(mixer, 1) && m.patch.into(mixer, 1)->from == v);
    editor->setSearch(L"");

    // the Sound A box's picture on the right marks the part to use
    for (const Node &n : m.patch.nodes) {
        if (n.type != nSoundA || !m.whole(kA)) continue;
        const POINT top = editor->patchBoxTop(n.link.id);
        click(top.x, top.y);
        const int left = W - 300 + 8, wide_ = 300 - 16;
        drag(POINT{left + wide_ / 4, 220}, POINT{left + wide_ / 2, 220});
        CHECK(std::fabs(m.cutFrom(kA) - 0.25f) < 0.01f && std::fabs(m.cutTo(kA) - 0.5f) < 0.01f);
        m.setCut(kA, 0, 1);
        patchPicture(*editor, nullptr, W, H);
        break;
    }

    // A's picture at the top of the window marks its part too
    {
        patchPicture(*editor, nullptr, W, H);
        const int half = (W - 232 - 300) / 2, left = 232 + 8, wide_ = half - 14;
        drag(POINT{left + wide_ / 4, 90}, POINT{left + wide_ / 2, 90});
        CHECK(std::fabs(m.cutFrom(kA) - 0.25f) < 0.01f && std::fabs(m.cutTo(kA) - 0.5f) < 0.01f);
        m.setCut(kA, 0, 1);
        patchPicture(*editor, nullptr, W, H);
    }

    // a box starts closed; the arrow opens it over its knobs, and a saved patch comes back closed
    {
        patchPicture(*editor, nullptr, W, H);
        const POINT top = editor->patchBoxTop(x);
        const float zoom = (float)(editor->patchPort(x, 0, true).x - top.x) / 88;
        const POINT arrow = {top.x + (int)(75 * zoom), top.y + (int)(77 * zoom)};
        CHECK(m.patch.node(x)->folded);
        click(arrow.x, arrow.y);
        CHECK(!m.patch.node(x)->folded);
        Patch back;
        unsigned next = 1000;
        CHECK(readPatch(writePatch(m.patch), back, [&] { return ++next; }));
        for (const Node &n : back.nodes) CHECK(n.folded);
        click(arrow.x, arrow.y);
        CHECK(m.patch.node(x)->folded);
        click(arrow.x, arrow.y);
    }

    // info cards: every process has its words, and the pointer finds what it is over
    {
        CHECK(sizeof(kAbout) / sizeof(*kAbout) == procs().size());
        for (size_t i = 0; i < procs().size(); i++)
            CHECK(std::string(kAbout[i].group) == procs()[i].group && std::string(kAbout[i].name) == procs()[i].name && *kAbout[i].text);
        const POINT at_ = editor->patchBoxTop(x);
        CHECK(editor->patchTipAt(at_.x, at_.y) >= 0);
        CHECK(editor->patchTipAt(W - 100, 600) == Editor::kNoTip);
        const bool was = editor->infoOn();
        click(W - 389, editor->toolsUp_ ? 22 : H - 18);
        CHECK(editor->infoOn() != was);
        click(W - 389, editor->toolsUp_ ? 22 : H - 18);
        CHECK(editor->infoOn() == was);
    }

    // the panel on the right folds away, giving its room to the canvas, and comes back
    {
        const POINT at_ = editor->patchBoxTop(x);
        click(W - 12, 44 + 20);
        CHECK(editor->patchCanvasRight() == W - 24);
        click(W - 12, 44 + 20);
        CHECK(editor->patchCanvasRight() == W - 300 && editor->patchBoxTop(x).x == at_.x);
    }

    // a knob on a box itself is dragged there
    {
        patchPicture(*editor, nullptr, W, H);
        const POINT top = editor->patchBoxTop(x);
        const float zoom = (float)(editor->patchPort(x, 0, true).x - top.x) / 88;
        m.patch.node(x)->link.curves[0].clear();
        const float was = m.patch.node(x)->link.knobs[0];
        const POINT on = {top.x - (int)(40 * zoom), top.y + (int)((100 - 12 + 16) * zoom)};
        drag(on, POINT{on.x, on.y + (was > 0.5f ? 40 : -40)});
        CHECK(m.patch.node(x)->link.knobs[0] != was && editor->patchSelected() == x);
        m.patch.node(x)->link.knobs[0] = was;
        patchPicture(*editor, nullptr, W, H);
    }

    // the knobs on the right are the chosen box's
    at = editor->patchBoxTop(x);
    click(at.x, at.y);
    m.patch.node(x)->link.curves[0].clear(); // a drawn setting is changed in its envelope instead
    // the Envelopes button of the chosen box; then the one on the box itself
    patchPicture(*editor, nullptr, W, H);
    const int had_ = editor->envelopes();
    click(W - 150, 44 + 8 + 30 + 14 + 28 + 28 + 12);
    CHECK(editor->envelopes() == had_ + 1);
    {
        const POINT top = editor->patchBoxTop(x); // its middle, 12 below its top edge
        const float zoom = (float)(editor->patchPort(x, 0, true).x - top.x) / 88;
        const int before = editor->envelopes();
        click(top.x + (int)(57 * zoom), top.y + (int)((100 - 12 - 11) * zoom));
        CHECK(editor->envelopes() == before && editor->patchSelected() == x); // the same window again
    }
    const float knob = m.patch.node(x)->link.knobs[0];
    patchPicture(*editor, nullptr, W, H);
    const int knobX = W - 300 + 8 + 30, knobY = 44 + 8 + 30 + 14 + 28 + 28 + 34 + 30;
    drag(POINT{knobX, knobY}, POINT{knobX, knobY - 60});
    CHECK(m.patch.node(x)->link.knobs[0] > knob);

    // from the slots
    m.fill(0, stretch);
    m.fill(1, repeat);
    m.patchFromSlots();
    CHECK(m.patch.nodes.size() == 4 && m.patch.cables.size() == 3);
    m.parallel = true;
    m.fill(4, vocode);
    m.patchFromSlots();
    patchPicture(*editor, nullptr, W, H);
    render(0);
    printf("  %s\n", m.status().c_str());
    CHECK(m.status().find("Done") == 0);
    m.parallel = false;

    // the picture: a patch that looks like something
    Patch show;
    CHECK(readPatch(text, show, [&] { return m.freshId(); }));
    m.patch = show;
    render(0);
    editor->openPatch();
    patchPicture(*editor, nullptr, W, H);
    for (const Node &n : m.patch.nodes)
        if (n.type == nProcess && n.link.proc == stretch) {
            const POINT top = editor->patchBoxTop(n.link.id);
            click(top.x, top.y);
            break;
        }
    patchPicture(*editor, path, W, H);
    if (getenv("TIMEPATCH")) { // how long a frame takes, with a minute of sound in the output
        Sound big;
        big.rate = 48000;
        big.ch.assign(2, std::vector<float>(48000 * 60, 0.3f));
        m.put(kOut, big, "big");
        patchPicture(*editor, nullptr, W, H);
        DWORD from = GetTickCount();
        for (int i = 0; i < 100; i++) patchPicture(*editor, nullptr, W, H);
        printf("  whole window: %.1f ms\n", (GetTickCount() - from) / 100.0);
        HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateCompatibleBitmap(screen, W, H);
        SelectObject(mem, bmp);
        from = GetTickCount();
        for (int i = 0; i < 100; i++) {
            editor->repaintCanvas();
            editor->composeCanvas(mem, W, H);
        }
        printf("  boxes only: %.1f ms\n", (GetTickCount() - from) / 100.0);
        DeleteDC(mem);
        DeleteObject(bmp);
        ReleaseDC(NULL, screen);
    }
    editor->release();
    p->release();
}

// the info card, after every window has been closed and one is opened again (run first: nothing else may hold GDI+)
static void reopenTest() {
    Plugin *p = new Plugin();
    CHECK(p->initialize(nullptr) == kResultOk);
    Editor *editor = new Editor(p->model(), *p); editor->lookAs(); // not what this computer has hidden
    for (int turn = 0; turn < 3; ++turn) {
        HWND under = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, -3000, -3000, kWidth, kHeight, NULL, NULL, NULL, NULL);
        CHECK(editor->attached(under, kPlatformTypeHWND) == kResultTrue);
        HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
        CHECK(editor->paintTip(dc, 0).cy > 60);
        DeleteDC(dc);
        ReleaseDC(NULL, screen);
        editor->removed();
        DestroyWindow(under);
        printf("info card, window opening %d: ok\n", turn + 1);
        fflush(stdout);
    }
    editor->release();
    p->release();
}

// a stand-in for REAPER with one item selected: 0.5 s of stereo, left 0.25 and right -0.5
namespace fake {
static int selected = 1, isMidi = 0;
static double length = 0.5;
static void *item(void *, int i) { return i == 0 && selected ? (void *)&selected : nullptr; }
static void *take(void *) { return (void *)&length; }
static bool midi(void *) { return isMidi != 0; }
static double value(void *, const char *k) { return strcmp(k, "D_LENGTH") ? 0 : length; }
static void *source(void *) { return (void *)&isMidi; }
static int rate(void *) { return 48000; }
static int channels(void *) { return 2; }
static const char *title(void *) { return "drums: take 1.flac"; }
static void *open(void *) { return (void *)&selected; }
static int read(void *, int, int ch, double, int n, double *to) {
    for (int i = 0; i < n * ch; i++) to[i] = i % ch ? -0.5 : 0.25;
    return 1;
}
static void close(void *) {}
struct Host : IReaperHostApplication {
    void *PLUGIN_API getReaperApi(const char *f) override {
        const struct {
            const char *name;
            void *fn;
        } all[] = {{"GetSelectedMediaItem", (void *)item},      {"GetActiveTake", (void *)take},
                   {"TakeIsMIDI", (void *)midi},                {"GetMediaItemInfo_Value", (void *)value},
                   {"GetMediaItemTake_Source", (void *)source}, {"GetMediaSourceSampleRate", (void *)rate},
                   {"GetMediaSourceNumChannels", (void *)channels}, {"GetTakeName", (void *)title},
                   {"CreateTakeAudioAccessor", (void *)open},   {"GetAudioAccessorSamples", (void *)read},
                   {"DestroyAudioAccessor", (void *)close}};
        for (const auto &a : all)
            if (!strcmp(f, a.name)) return a.fn;
        return nullptr;
    }
    void *PLUGIN_API getReaperParent(uint32) override { return nullptr; }
    void *PLUGIN_API reaperExtended(uint32, void *, void *, void *) override { return nullptr; }
    tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
        if (FUnknownPrivate::iidEqual(iid, kReaperHost) || FUnknownPrivate::iidEqual(iid, FUnknown::iid)) return *obj = this, kResultOk;
        return *obj = nullptr, kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1000; }
    uint32 PLUGIN_API release() override { return 1000; }
};
} // namespace fake

static void importTest() {
    static fake::Host host;
    Plugin *p = new Plugin();
    CHECK(p->initialize(&host) == kResultOk);
    CHECK(p->inReaper());
    Model &m = p->model();
    Editor *editor = new Editor(m, *p); editor->lookAs(); // not what this computer has hidden
    editor->importItem(kA);
    CHECK(m.sound(kA) && m.sound(kA)->rate == 48000 && m.sound(kA)->frames() == 24000 && m.sound(kA)->ch.size() == 2);
    CHECK(m.sound(kA) && m.sound(kA)->ch[0][20000] == 0.25f && m.sound(kA)->ch[1][20000] == -0.5f);
    CHECK(m.label(kA) == "drums_ take 1.wav");
    CHECK(!m.sound(kB));
    editor->importItem(kB);
    CHECK(m.sound(kB) && m.sound(kB)->frames() == 24000);
    fake::selected = 0;
    editor->importItem(kA);
    CHECK(m.status() == "No item is selected in REAPER's arrange view." && m.sound(kA));
    fake::selected = 1, fake::isMidi = 1;
    editor->importItem(kA);
    CHECK(m.status().find("MIDI") != std::string::npos);
    editor->release();
    p->release();

    Plugin *other = new Plugin(); // in any other host there is nothing to import
    CHECK(other->initialize(nullptr) == kResultOk && !other->inReaper());
    other->release();
    printf("import selected item: checked\n");
}

static void autoTest(const std::string &dir) {
    // Auto waits while a mouse button is held, so none of this can be checked then
    if ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000) {
        printf("auto render: NOT CHECKED, a mouse button is held down\n");
        return;
    }
    Plugin *p = new Plugin();
    CHECK(p->initialize(nullptr) == kResultOk);
    Model &m = p->model();
    m.programs = std::wstring(dir.begin(), dir.end());
    Sound s;
    s.rate = 48000;
    s.ch.assign(1, std::vector<float>(48000));
    for (size_t i = 0; i < 48000; i++) s.ch[0][i] = 0.5f * std::sin(i * 0.05f);
    m.put(kA, s, "tone.wav");
    Editor *editor = new Editor(m, *p); editor->lookAs(); // not what this computer has hidden
    const bool was = editor->autoRender();
    const unsigned a = m.addNode(nSoundA, -1, 0, 0), x = m.addNode(nProcess, find("Repeat"), 200, 0), o = m.addNode(nOutput, -1, 400, 0);
    CHECK(m.patch.connect(a, 0, x, 0) && m.patch.connect(x, 0, o, 0));
    editor->setAutoRender(false);
    editor->autoTick(1000), editor->autoTick(2000);
    CHECK(!m.rendering() && !m.sound(kOut)); // off: nothing happens
    editor->setAutoRender(true);
    editor->autoTick(3000);
    CHECK(!m.rendering()); // not before it has held still
    editor->autoTick(3500);
    wait(m);
    CHECK(m.sound(kOut) != nullptr && m.runs.load() > 0);
    const int runs = m.runs.load();
    editor->autoTick(4000), editor->autoTick(5000);
    CHECK(!m.rendering() && m.runs.load() == runs); // nothing changed
    m.patch.node(x)->link.knobs[0] = 0.5f * m.patch.node(x)->link.knobs[0] + 0.1f;
    editor->autoTick(6000), editor->autoTick(6500);
    wait(m);
    CHECK(m.runs.load() > runs); // a knob moved
    { // a new render takes over from the one being heard: it is not stopped and started again
        m.prepare(48000);
        m.loop = true;
        m.audition(kOut);
        std::vector<float> l(4800), r(4800);
        m.process(nullptr, nullptr, l.data(), r.data(), 4800);
        const double was = m.playhead() * m.sound(kOut)->seconds();
        Sound other = *m.sound(kOut);
        CHECK(!m.takeOver(kHear, other, "", true, 0)); // not what is playing
        CHECK(m.takeOver(kOut, other, "again", true, 0));
        m.process(nullptr, nullptr, l.data(), r.data(), 4800);
        CHECK(std::fabs(m.playhead() * m.sound(kOut)->seconds() - was - 0.1) < 0.01); // from where it was
        CHECK(m.takeOver(kOut, other, "again", false, 0));
        m.process(nullptr, nullptr, l.data(), r.data(), 480);
        CHECK(m.playhead() * m.sound(kOut)->seconds() < 0.05);
        m.silence();
        m.loop = false;
    }
    { // letting go of the mouse does not wait for the next tick
        const int had = m.runs.load();
        m.patch.node(x)->link.knobs[0] = 0.5f * m.patch.node(x)->link.knobs[0] + 0.2f;
        editor->letGo();
        CHECK(m.rendering() || m.runs.load() > had);
        wait(m);
    }
    { // Keep playing: a new render goes on from where the old one had got to
        ProcessSetup setup = {kRealtime, kSample32, kBlock, 48000};
        p->setupProcessing(setup);
        p->setActive(true);
        const int was = editor->editMode();
        editor->setEditMode(Editor::kEditPlays);
        int slot;
        m.audition(kOut);
        run(*p, 0.8f);
        const float before = m.playing(slot) * (float)m.sound(kOut)->seconds();
        m.patch.node(x)->link.knobs[1] = 0.5f * m.patch.node(x)->link.knobs[1] + 0.3f;
        editor->letGo();
        wait(m);
        run(*p, 0.05f);
        const float after = m.playing(slot) * (float)m.sound(kOut)->seconds();
        CHECK(slot == kOut && before > 0.6f && std::fabs(after - before) < 0.3f);
        editor->setEditMode(Editor::kEditRestarts); // the others start the new one from the top
        m.patch.node(x)->link.knobs[1] = 0.5f * m.patch.node(x)->link.knobs[1] + 0.05f;
        editor->letGo();
        wait(m);
        run(*p, 0.05f);
        CHECK(m.playing(slot) * (float)m.sound(kOut)->seconds() < 0.3f);
        m.silence();
        editor->setEditMode(was);
        p->setActive(false);
    }
    { // a problem report: the patch, what failed, and the sounds only when asked for
        Plugin *p = new Plugin();
        CHECK(p->initialize(nullptr) == kResultOk);
        Model &m = p->model();
        m.programs = std::wstring(dir.begin(), dir.end());
        Sound s;
        s.rate = 44100;
        s.ch.assign(1, std::vector<float>(4410, 0.25f));
        m.put(kA, s, "private name");
        Editor *editor = new Editor(m, *p); editor->lookAs(); // not what this computer has hidden
        m.patch = Patch();
        m.addNode(nSoundA, -1, 20, 60);
        const unsigned end = m.addNode(nOutput, -1, 460, 60);
        m.renderPatch(end); // nothing plugged into the output: it fails
        wait(m);
        CHECK(!m.troubles().empty());
        wchar_t folder[MAX_PATH];
        GetTempPathW(MAX_PATH, folder);
        const std::wstring to = std::wstring(folder) + L"spaghetti-report-test.zip";
        auto read = [&] {
            std::string all;
            if (FILE *f = _wfopen(to.c_str(), L"rb")) {
                char part[65536];
                for (size_t n; (n = fread(part, 1, sizeof(part), f)) > 0;) all.append(part, n);
                fclose(f);
            }
            return all;
        };
        CHECK(editor->makeReport(to, L"it made no sound", false));
        const std::string plain = read();
        CHECK(plain.compare(0, 2, "PK") == 0 && plain.find("it made no sound") != std::string::npos);
        CHECK(plain.find("patch.cdppatch") != std::string::npos && plain.find("cdppatch 1") != std::string::npos);
        CHECK(plain.find("plugged") != std::string::npos);
        CHECK(plain.find("SoundA.wav") == std::string::npos && plain.find("private name") == std::string::npos);
        CHECK(editor->makeReport(to, L"", true));
        CHECK(read().find("SoundA.wav") != std::string::npos);
        const std::string cut = report::shareablePatch("cdppatch 1\nvst C:\\Users\\someone\\a.vst3\tid\tName\nvststate 0102\nend\n");
        CHECK(cut == "cdppatch 1\nvst a.vst3\tid\tName\nend\n");
        DeleteFileW(to.c_str());
        editor->release();
        p->release();
    }
    { // a box that runs past the max time is stopped
        const int most = m.maxTime;
        Runner quick(std::wstring(dir.begin(), dir.end()), nullptr, 1);
        Sleep(1100);
        const int i = find("Time stretch"); // slow enough on a long sound to be caught at it
        Link slow;
        slow.proc = i;
        for (const Param &q : procs()[i].params) slow.knobs.push_back((float)toNorm(q, q.def));
        Result r = quick.run(procs()[i], Model::values(slow), *m.sound(kA), Sound(), {});
        CHECK(r.error.find("max time") != std::string::npos);
        editor->setMaxTime(30);
        CHECK(m.maxTime == 30);
        editor->setMaxTime(most);
    }
    { // the Wavetable module: a wave cut from A, played at the pitch asked for
        Runner runner(std::wstring(dir.begin(), dir.end()), nullptr, 60);
        const Proc &p = procs()[find("Wavetable")];
        Sound a;
        a.rate = 48000;
        a.ch.assign(2, std::vector<float>(48000));
        for (int i = 0; i < 48000; i++) // one tone that turns into another half way
            a.ch[0][i] = a.ch[1][i] = 0.5f * (float)std::sin(i * 6.2831853 * (i < 24000 ? 220 : 517) / 48000);
        std::vector<double> v;
        for (const Param &q : p.params) v.push_back(q.def);
        v[4] = 69, v[6] = 1; // the A above middle C, for a second
        auto crossings = [](const Sound &s) {
            int n = 0;
            for (size_t i = 1; i < s.frames(); i++) n += s.ch[0][i - 1] < 0 && s.ch[0][i] >= 0;
            return n;
        };
        auto loudest = [](const Sound &s) {
            float top = 0;
            for (float x : s.ch[0]) top = std::max(top, std::fabs(x));
            return top;
        };
        for (int take = 0; take < 2; take++) {
            v[0] = take;
            Result r = runner.run(p, v, a, Sound(), {});
            CHECK(r.error.empty() && r.sound.ch.size() == 2 && r.sound.frames() == 48000);
            if (!r.error.empty()) continue;
            CHECK(loudest(r.sound) > 0.5 && loudest(r.sound) <= 0.71);
            CHECK(crossings(r.sound) >= 438); // once a cycle at the least
        }
        Curves curves(p.params.size());
        curves[1] = {{0, 0}, {1, 1}};
        curves[4] = {{0, 0.5f}, {1, 0.7f}};
        Result swept = runner.run(p, v, a, Sound(), curves);
        CHECK(swept.error.empty() && swept.sound.frames() == 48000 && loudest(swept.sound) > 0.5);
        Sound quiet = a;
        for (auto &ch : quiet.ch) std::fill(ch.begin(), ch.end(), 0.f);
        CHECK(!runner.run(p, v, quiet, Sound(), {}).error.empty());
    }
    { // the morph takes a wave from each of two sounds, the sequencer a wave for each step
        Runner runner(std::wstring(dir.begin(), dir.end()), nullptr, 60);
        Sound a, b;
        a.rate = b.rate = 48000;
        a.ch.assign(1, std::vector<float>(48000)), b.ch = a.ch;
        for (int i = 0; i < 48000; i++)
            a.ch[0][i] = 0.5f * (float)std::sin(i * 6.2831853 * 220 / 48000), b.ch[0][i] = i % 100 < 50 ? 0.4f : -0.4f;
        auto defaults = [](const Proc &p) {
            std::vector<double> v;
            for (const Param &q : p.params) v.push_back(q.def);
            return v;
        };
        const Proc &morph = procs()[find("Wavetable morph")];
        Result r = runner.run(morph, defaults(morph), a, b, {});
        CHECK(r.error.empty() && r.sound.frames() == 192000);
        CHECK(!runner.run(morph, defaults(morph), a, Sound(), {}).error.empty());
        const Proc &seq = procs()[find("Waveset sequencer")];
        for (int melody = 0; melody < 6; melody++) {
            std::vector<double> v = defaults(seq);
            v[1] = melody, v[3] = melody % 4, v[12] = 1.5;
            Result s = runner.run(seq, v, a, Sound(), {});
            CHECK(s.error.empty() && s.sound.frames() == 72000);
            float top = 0;
            if (s.error.empty())
                for (float x : s.sound.ch[0]) top = std::max(top, std::fabs(x));
            CHECK(top > 0.3 && top <= 0.71);
        }
    }
    { // the stereo-only modules take a mono sound too
        Runner runner(std::wstring(dir.begin(), dir.end()), nullptr, 60);
        Sound a;
        a.rate = 48000;
        a.ch.assign(1, std::vector<float>(48000));
        for (int i = 0; i < 48000; i++) a.ch[0][i] = 0.5f * (float)std::sin(i * 6.2831853 * 220 / 48000);
        for (const char *name : {"Narrow stereo", "Mirror stereo", "Spin stereo", "Gather to stereo", "Widen by phase", "Invert one channel"}) {
            const Proc &p = procs()[find(name)];
            std::vector<double> v;
            for (const Param &q : p.params) v.push_back(q.def);
            CHECK(runner.run(p, v, a, Sound(), {}).error.empty());
        }
    }
    { // Scatter asked to keep more blocks than there are keeps as many as it can
        Runner runner(std::wstring(dir.begin(), dir.end()), nullptr, 60);
        Sound a;
        a.rate = 48000;
        a.ch.assign(1, std::vector<float>(48000));
        for (int i = 0; i < 48000; i++) a.ch[0][i] = 0.5f * (float)std::sin(i * 6.2831853 * 220 / 48000);
        const Proc &p = procs()[find("Scatter")];
        CHECK(runner.run(p, {200, 500}, a, Sound(), {}).error.empty());
        CHECK(runner.run(p, {30, 50}, a, Sound(), {}).error.empty());
        Curves curves(p.params.size());
        curves[0] = {{0, 0}, {1, 1}};
        curves[1] = {{0, 0}, {1, 1}};
        CHECK(runner.run(p, {30, 50}, a, Sound(), curves).error.empty());
    }
    { // a long silent stretch is one very long cycle: CDP is given more room for it
        Runner runner(std::wstring(dir.begin(), dir.end()), nullptr, 60);
        Sound a;
        a.rate = 48000;
        a.ch.assign(1, std::vector<float>(48000 * 10, 0.f));
        for (int i = 0; i < 48000; i++) a.ch[0][i] = a.ch[0][48000 * 9 + i] = 0.4f * (float)std::sin(i * 6.2831853 * 220 / 48000);
        const Proc &p = procs()[find("Repeat no stretch")];
        std::vector<double> v;
        for (const Param &q : p.params) v.push_back(q.def);
        const Result r = runner.run(p, v, a, Sound(), {});
        CHECK(r.error.empty() && !r.sound.empty());
    }
    { // an added plugin folder is searched too; this computer's own list is put back after
        const std::vector<std::wstring> mine = vst::userFolders();
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        const std::wstring folder = std::wstring(temp) + L"spaghetti-folder-test", one = folder + L"\\Zz Folder Test.vst3";
        CreateDirectoryW(folder.c_str(), NULL);
        CreateDirectoryW(one.c_str(), NULL);
        vst::setUserFolders({folder});
        CHECK(vst::find("Zz Folder Test.vst3") == one);
        vst::setUserFolders(mine);
        CHECK(vst::find("Zz Folder Test.vst3").empty() && vst::userFolders() == mine);
        RemoveDirectoryW(one.c_str()), RemoveDirectoryW(folder.c_str());
    }
    { // the update button: only for a higher number, and only then in the top bar
        CHECK(update::isNewer("v0.1.10", "0.1.9") && update::isNewer("0.2.0", "0.1.9"));
        CHECK(!update::isNewer("v0.1.8", "0.1.8") && !update::isNewer("v0.1.7", "0.1.8") && !update::isNewer("v9<x>", "0.1.8"));
        CHECK(update::newer().empty());
    }
    { // Mutate: a new chain each time, in place of the last one
        const Patch before = m.patch;
        editor->pressMutate();
        const size_t first = m.patch.nodes.size();
        for (int i = 0; i < 6; i++) editor->pressMutate();
        CHECK(m.patch.nodes.size() <= before.nodes.size() + 10 && first <= before.nodes.size() + 10); // none pile up
        int heard = 0, mixed = 0, moving = 0; // a chain that fails is replaced, so each press ends in a sound
        for (int i = 0; i < 30; i++) {
            editor->pressMutate();
            while (editor->mutateStep()) Sleep(10);
            unsigned out = 0;
            for (const Node &n : m.patch.nodes)
                if (n.type == nOutput) out = n.link.id;
                else if (n.type == nMix) mixed++;
                else
                    for (const Curve &c : n.link.curves) moving += !c.empty();
            std::map<unsigned, uint64_t> memo;
            heard += m.state(out, memo) == Model::boxDone;
        }
        printf("mutations heard: %d of 30, side by side: %d, envelopes: %d\n", heard, mixed, moving);
        CHECK(heard == 30 && mixed > 0 && mixed < 30 && moving > 0);
        m.patch = before;
    }
    { // the dot at the top of a module switches it off and on
        const unsigned d = m.addNode(nProcess, find("Repeat"), 200, 200);
        auto press = [&] {
            const POINT top = editor->patchBoxTop(d);
            const float zoom = (float)(editor->patchPort(d, 0, true).x - top.x) / 88;
            const int at = top.x + (int)(76 * zoom);
            editor->patchDown(at, top.y, false, false), editor->patchUp(at, top.y);
        };
        press();
        CHECK(m.patch.node(d)->link.bypass);
        press();
        CHECK(!m.patch.node(d)->link.bypass);
        m.patch.remove(d);
    }
    { // CDP's optional settings: out of the way until More, and then kept in sight once changed
        const unsigned w = m.addNode(nProcess, find("Pitch warp"), 200, 200);
        Link &l = m.patch.node(w)->link;
        CHECK(l.knobs.size() == 3 && !editor->knobShown(l, 1) && !editor->knobShown(l, 2) && editor->extras(l) == 2);
        editor->toggleMore(w);
        CHECK(editor->knobShown(l, 1) && editor->knobShown(l, 2));
        editor->toggleMore(w);
        l.knobs[1] = 0.f;
        CHECK(editor->knobShown(l, 1) && !editor->knobShown(l, 2) && knobMoves(l, 1));
    }
    m.patch.cables.pop_back(); // nothing into the Output: nothing to do
    editor->autoTick(7000), editor->autoTick(8000);
    CHECK(!m.rendering());
    editor->setAutoRender(was);
    editor->release();
    p->release();
    printf("auto render: checked\n");
}

int main(int argc, char **argv) {
    cdp::update::state().off = true; // tests ask nobody for updates
    setvbuf(stdout, NULL, _IONBF, 0); // a crash must not take the failed checks with it
    if (argc < 2) return 2;
    const std::string dir = argv[1];
    Model::startPatch = L"no such patch";
    reopenTest();
    importTest();
    autoTest(argv[1]);

    Plugin *p = new Plugin();
    CHECK(p->initialize(nullptr) == kResultOk);
    ProcessSetup setup = {kRealtime, kSample32, kBlock, 48000};
    p->setupProcessing(setup);
    p->setActive(true);
    Model &m = p->model();
    m.programs = std::wstring(dir.begin(), dir.end());

    // as it opens: the track passes through
    CHECK(run(*p, 0.2f).rms == 0);
    Heard h = run(*p, 0.5f, 0.5f);
    CHECK(h.peak > 0.49f && h.peak <= 0.5f);

    // record the input, then play it from a key
    m.record(true);
    run(*p, 2, 0.5f);
    m.record(false);
    CHECK(m.sound(kA) && std::fabs(m.sound(kA)->seconds() - 2) < 0.05);
    CHECK(run(*p, 0.5f, 0, 60).rms > 0.1);
    run(*p, 0.5f, 0, 60, false);
    CHECK(run(*p, 0.3f).rms < 0.0001);

    // render on the thread, hear the result, check it is the render that plays
    m.choose(find("Time stretch"));
    m.render();
    wait(m);
    printf("status: %s\n", m.status().c_str());
    CHECK(m.sound(kOut) && m.sound(kOut)->seconds() > 7);
    h = run(*p, 0.5f); // the render auditions itself
    CHECK(h.finite && h.rms > 0.05);
    m.silence();

    // an octave up lasts half as long
    m.loop = false;
    run(*p, 0.1f, 0, 72);
    run(*p, 4.2f);
    CHECK(run(*p, 0.2f).rms < 0.0001);

    // loop holds it past its end
    m.loop = true;
    run(*p, 5, 0, 72);
    CHECK(run(*p, 0.5f).rms > 0.05);
    run(*p, 0.5f, 0, 72, false);
    CHECK(run(*p, 0.3f).rms < 0.0001);

    // cross needs B, and says so
    m.choose(find("Vocode (B shapes A)"));
    m.render();
    wait(m);
    CHECK(m.status().find("second sound") != std::string::npos);
    m.put(kB, *m.sound(kA), "b");
    m.render();
    wait(m);
    printf("status: %s\n", m.status().c_str());
    CHECK(m.status().find("Done") == 0);

    // a slow one can be stopped, and nothing is left behind
    m.choose(find("Time stretch"));
    m.link().knobs[0] = 1;
    m.render();
    Sleep(30);
    m.stopRender();
    CHECK(!m.rendering());

    // state: a new instance holds what the old one did
    m.choose(find("Loop"));
    m.link().knobs[2] = 0.3f;
    p->settingChanged(kLevel, 0.25f);
    p->settingChanged(kLoop, 1);
    MemoryStream *stream = new MemoryStream();
    CHECK(p->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Plugin *q = new Plugin();
    q->initialize(nullptr);
    CHECK(q->setState(stream) == kResultOk);
    Model &n = q->model();
    CHECK(n.selected() == m.selected() && n.link().knobs[2] == 0.3f && n.loop && std::fabs(n.level - 0.375f) < 1e-6);
    for (int slot = 0; slot < kSlots; slot++) {
        CHECK((bool)n.sound(slot) == (bool)m.sound(slot));
        if (n.sound(slot) && m.sound(slot)) CHECK(n.sound(slot)->ch == m.sound(slot)->ch);
    }
    // a project saved before envelopes and the chain: its one process lands in place 1
    MemoryStream *older = new MemoryStream();
    {
        IBStreamer out(older, kLittleEndian);
        const std::string key = "Waveset/Repeat";
        out.writeInt32(1);
        for (int i = 0; i < kSettings; i++) out.writeFloat(0.5f);
        out.writeInt32((int32)key.size());
        out.writeRaw(key.data(), (TSize)key.size());
        out.writeInt32(1);
        out.writeInt32((int32)key.size());
        out.writeRaw(key.data(), (TSize)key.size());
        out.writeInt32(1);
        out.writeFloat(0.7f);
        for (int i = 0; i < kSlots; i++) out.writeInt32(0);
    }
    older->seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(q->setState(older) == kResultOk);
    CHECK(n.current == 0 && n.selected() == find("Repeat") && n.link().knobs[0] == 0.7f && n.links[1].proc == -1);
    // damaged state is refused, not followed
    MemoryStream *bad = new MemoryStream();
    bad->write((void *)"nonsense nonsense", 17, nullptr);
    bad->seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(q->setState(bad) != kResultOk);

    // the window, pressed like a mouse would
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &in, NULL);
    Plugin *w = new Plugin();
    w->initialize(nullptr);
    w->model().programs = m.programs;
    Editor *editor = new Editor(w->model(), *w); editor->lookAs(); // not what this computer has hidden
    picture(*editor, nullptr);
    editor->down(40, 200, false); // first waveset process
    picture(*editor, nullptr);
    CHECK(w->model().selected() == find("Repeat"));
    const float before = w->model().link().knobs[0];
    editor->down(340, 292, false);
    editor->move(340, 242, false);
    editor->up();
    CHECK(w->model().link().knobs[0] > before);
    editor->down(340, 292, true); // right click resets
    editor->up();
    CHECK(std::fabs(w->model().link().knobs[0] - before) < 1e-5);
    Sound tone;
    tone.rate = 48000;
    tone.ch.assign(2, std::vector<float>(96000));
    for (int i = 0; i < 96000; i++) tone.ch[0][i] = tone.ch[1][i] = 0.6f * (float)(std::sin(i * 0.02) * std::exp(-(i % 24000) / 6000.0));
    w->model().put(kA, tone, "test tone.wav");
    picture(*editor, nullptr);
    editor->down(400, 446, false); // Render
    wait(w->model());
    CHECK(w->model().sound(kOut));
    const std::wstring kept = editor->keep(kOut); // what a drag hands to the DAW
    CHECK(!kept.empty());
    Sound back;
    CHECK(readWav(kept, back) && back.frames() == w->model().sound(kOut)->frames());
    DeleteFileW(kept.c_str());
    picture(*editor, argc > 2 ? argv[2] : nullptr);

    // a texture, chosen and rendered from the window
    editor->group("Texture");
    w->model().choose(find("Grouped"));
    picture(*editor, nullptr);
    editor->down(400, 446, false);
    wait(w->model());
    CHECK(w->model().sound(kOut) && w->model().sound(kOut)->ch.size() == 2 && w->model().label(kOut) == "Grouped");
    picture(*editor, argc > 2 ? argv[2] : nullptr);

    // a generator needs no sound at all
    w->model().put(kA, Sound(), "");
    w->model().put(kB, Sound(), "");
    w->model().choose(find("Sine wave"));
    editor->group("Synth");
    picture(*editor, nullptr);
    editor->down(400, 446, false);
    wait(w->model());
    CHECK(w->model().label(kOut) == "Sine wave" && w->model().sound(kOut) && w->model().sound(kOut)->seconds() > 3);

    // a long group scrolls, and a process far down can be picked
    editor->group("Spectral");
    picture(*editor, nullptr);
    const int before_scroll = w->model().selected();
    for (int i = 0; i < 100; i++) editor->wheel(100, 400, -1);
    picture(*editor, argc > 3 ? argv[3] : nullptr);
    editor->down(40, 200, false);
    CHECK(w->model().selected() != before_scroll && std::string(procs()[w->model().selected()].group) == "Spectral");
    for (const Proc &proc : procs()) // a saved setting is found again by group and name
        CHECK(&procs()[find(proc.name)] == &proc || std::string(procs()[find(proc.name)].group) != proc.group);

    // an envelope: opened with E, drawn with the mouse, heard in the render, kept in the project
    w->model().put(kA, tone, "test tone.wav");
    const int gain = find("Gain");
    CHECK(procs()[gain].varies & 1);
    w->model().choose(gain);
    editor->group("Level");
    w->model().render();
    wait(w->model());
    const Sound plain = *w->model().sound(kOut);
    picture(*editor, nullptr);
    editor->down(400, 393, false); // the module's Envelopes button
    editor->up();
    picture(*editor, nullptr);
    Model &wm = w->model();
    CHECK(editor->envelopes() == 1 && editor->envelope(0) == -1 && wm.link().curves[0].empty());
    // drawn by hand at 820 x 420: the graph is 72..800 across, 37..332 down
    envelopePicture(*editor, 0, nullptr);
    { // the wheel zooms the envelope's time about the pointer, and out again
        editor->envelopeWheel(0, 300, 200, 6, false);
        CHECK(editor->envelopeZoom(0) > 3);
        if (editor->envelopeLanes(0) > 1) CHECK(editor->envelopeZoom(0, 1) == 1); // the other graphs stay as they were
        editor->envelopeWheel(0, 300, 200, 3, true);
        editor->envelopeWheel(0, 300, 200, -30, false);
        CHECK(editor->envelopeZoom(0) == 1);
    }
    editor->envelopeDown(0, 72, 332, false); // the start, taken to the bottom
    editor->envelopeUp(0);
    editor->envelopeDown(0, 436, 90, false); // a point in the middle, then dragged
    editor->envelopeMove(0, 500, 80);
    editor->envelopeUp(0);
    const Curve &line = wm.links[0].curves[0];
    CHECK(line.size() == 3 && line[0].t == 0 && line[0].v == 0 && std::fabs(line[1].t - (500 - 72) / 728.f) < 1e-4);
    // quiet while a point is held, and playing again when it is let go
    {
        int slot;
        const bool autoBefore = editor->autoRender();
        editor->setAutoRender(false);
        const int was = editor->editMode();
        editor->setEditMode(Editor::kEditPlays);
        wm.audition(kA);
        run(*w, 0.5f);
        editor->envelopeDown(0, 500, 80, false);
        run(*w, 0.05f);
        CHECK(wm.playing(slot) >= 0); // left playing
        editor->envelopeUp(0);
        editor->setEditMode(Editor::kEditRestarts);
        wm.audition(kA);
        run(*w, 0.5f);
        editor->envelopeDown(0, 500, 80, false);
        run(*w, 0.05f);
        CHECK(wm.playing(slot) < 0);
        editor->envelopeUp(0);
        run(*w, 0.05f);
        CHECK(wm.playing(slot) >= 0 && slot == kA);
        wm.silence();
        run(*w, 0.05f);
        editor->envelopeDown(0, 500, 80, false), editor->envelopeUp(0); // nothing playing: nothing starts
        run(*w, 0.05f);
        CHECK(wm.playing(slot) < 0);
        editor->setEditMode(Editor::kEditCarriesOn);
        wm.audition(kA);
        run(*w, 0.8f);
        const float left = wm.playing(slot);
        editor->envelopeDown(0, 500, 80, false);
        run(*w, 0.05f);
        CHECK(wm.playing(slot) < 0);
        editor->envelopeUp(0);
        run(*w, 0.05f);
        CHECK(left > 0 && wm.playing(slot) >= left - 0.01f); // on from there, not from the top
        wm.silence();
        run(*w, 0.05f);
        // from the edit: the point is at (500, 80), 0.59 of the way along the graph
        editor->setEditMode(Editor::kEditFromHere);
        editor->envelopeDown(0, 500, 80, false), editor->envelopeUp(0);
        run(*w, 0.05f);
        const double seconds = wm.sound(slot >= 0 ? slot : kOut) ? wm.sound(slot >= 0 ? slot : kOut)->seconds() : 0;
        CHECK(wm.playing(slot) >= 0);
        CHECK(std::fabs(wm.playing(slot) - Model::sharePlace((500 - 72) / 728.0, seconds) / seconds) < 0.05);
        wm.silence();
        run(*w, 0.05f);
        const bool autoWas = editor->autoRender(); // with Auto on, no mode stops it
        editor->setAutoRender(true);
        for (int mode : {Editor::kEditRestarts, Editor::kEditCarriesOn, Editor::kEditFromHere, Editor::kEditPlays}) {
            editor->setEditMode(mode);
            wm.audition(kA);
            run(*w, 0.3f);
            editor->envelopeDown(0, 500, 80, false);
            run(*w, 0.05f);
            CHECK(wm.playing(slot) >= 0);
            editor->envelopeUp(0);
            wm.silence();
            run(*w, 0.05f);
        }
        editor->setAutoRender(autoWas);
        editor->setEditMode(was);
        editor->setAutoRender(autoBefore);
    }
    // a right drag bends the line between two points, a right click straightens it again
    {
        const Curve before = wm.links[0].curves[0];
        const float t = (before[0].t + before[1].t) / 2, v = along(before, t);
        const int x = 72 + (int)(t * 728 + 0.5f), y = 332 - (int)(v * 295 + 0.5f);
        editor->envelopeDown(0, x, y, true);
        editor->envelopeMove(0, x, y + 60);
        editor->envelopeUp(0);
        const Curve &now = wm.links[0].curves[0];
        CHECK(now.size() == before.size() && now[0].bend != 0 && now[1].bend == 0);
        CHECK(along(now, t) < v - 0.1f && now[1].v == before[1].v); // pulled down, the ends where they were
        envelopePicture(*editor, 0, nullptr);
        const int low = 332 - (int)(along(now, t) * 295 + 0.5f);
        editor->envelopeDown(0, x, low, true), editor->envelopeUp(0);
        CHECK(wm.links[0].curves[0][0].bend == 0);
        // kept through a save: in the DAW's state and in a patch file
        Curve c = {{0, 0}, {0.5f, 1}, {1, 0.25f}};
        c[0].bend = 3.5f;
        CHECK(std::fabs(bendThrough(0.5, bent(0.5, 3.5)) - 3.5f) < 1e-3f);
        CHECK(std::fabs(along(c, 0.25f) - (float)bent(0.5, 3.5)) < 1e-5f);
        CHECK(straight(c).size() > c.size());
        const Curve was = wm.links[0].curves[0];
        wm.links[0].curves[0] = c;
        MemoryStream stream;
        CHECK(w->getState(&stream) == kResultOk);
        wm.links[0].curves[0].clear();
        wm.links[0].curves[0] = was;
        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        Plugin *q = new Plugin(); // loaded elsewhere: loading closes this one's windows
        CHECK(q->initialize(nullptr) == kResultOk);
        CHECK(q->setState(&stream) == kResultOk);
        const Curve &kept = q->model().links[0].curves[0];
        CHECK(kept.size() == 3 && kept[0].bend == 3.5f && kept[1].bend == 0);
        q->release();
    }
    // the playhead follows what plays
    wm.audition(kA);
    run(*w, 0.5f);
    CHECK(wm.playhead() > 0.23f && wm.playhead() < 0.28f);
    envelopePicture(*editor, 0, argc > 4 ? argv[4] : nullptr);
    wm.silence();
    run(*w, 0.1f);
    CHECK(wm.playhead() < 0);
    wm.audition(kA);
    run(*w, 2.5f); // past the end
    CHECK(wm.playhead() < 0);
    wm.audition(kA);
    run(*w, 0.5f);
    picture(*editor, argc > 3 ? argv[3] : nullptr); // the line on A
    // Loop holds what the Play buttons start, and lets it run out when switched off
    w->settingChanged(kLoop, 1);
    wm.audition(kA);
    run(*w, 4.5f);
    CHECK(wm.playhead() > 0.2f && wm.playhead() < 0.3f); // a quarter into the third time round
    w->settingChanged(kLoop, 0);
    run(*w, 2.5f);
    CHECK(wm.playhead() < 0);
    editor->down(400, 446, false); // Render
    wait(wm);
    const Sound shaped = *wm.sound(kOut);
    float first = 0, firstPlain = 0;
    for (int i = 0; i < 4800; i++) first = std::fmax(first, std::fabs(shaped.ch[0][i])), firstPlain = std::fmax(firstPlain, std::fabs(plain.ch[0][i]));
    CHECK(firstPlain > 0.1f && first < firstPlain * 0.3f); // it starts near silence now

    // one window for a module, with a lane for every knob that can move
    {
        int many = -1;
        for (size_t i = 0; i < procs().size() && many < 0; i++)
            if (procs()[i].varies == 3 && procs()[i].params.size() >= 2) many = (int)i;
        CHECK(many >= 0);
        Plugin *two = new Plugin();
        two->initialize(nullptr);
        Model &tm = two->model();
        tm.programs = m.programs;
        tm.put(kA, tone, "test tone.wav");
        tm.fill(0, many);
        Editor *view = new Editor(tm, *two); view->lookAs(); // not what this computer has hidden
        picture(*view, nullptr);
        view->down(400, 393, false);
        CHECK(view->envelopes() == 1 && view->envelopeLanes(0) == 2);
        envelopePicture(*view, 0, nullptr);
        view->envelopeDown(0, 436, 300, false); // the lower lane is 220..354 down
        view->envelopeUp(0);
        CHECK(tm.links[0].curves[0].empty() && tm.links[0].curves[1].size() == 3);
        view->envelopeDown(0, 436, 90, false); // the upper is 44..178
        view->envelopeUp(0);
        CHECK(tm.links[0].curves[0].size() == 3 && tm.links[0].curves[1].size() == 3);
        envelopePicture(*view, 0, argc > 4 ? argv[4] : nullptr);
    }

    // waveset processes get past a silent start, and a silent side
    {
        Sound late = tone;
        for (auto &ch : late.ch) ch.insert(ch.begin(), 200000, 0.f);
        if (late.ch.size() < 2) late.ch.push_back(std::vector<float>(late.frames(), 0.f));
        else std::fill(late.ch[1].begin(), late.ch[1].end(), 0.f);
        Plugin *two = new Plugin();
        two->initialize(nullptr);
        Model &tm = two->model();
        tm.programs = m.programs;
        tm.put(kA, late, "late.wav");
        tm.fill(0, find("Repeat"));
        tm.links[0].curves.resize(2);
        tm.links[0].curves[0] = {{0, 0}, {1, 0.3f}}; // and with an envelope
        tm.render();
        wait(tm);
        CHECK(tm.status().find("Done") == 0);
        if (tm.status().find("Done") != 0) printf("%s\n", tm.status().c_str());
        auto made = tm.sound(kOut);
        CHECK(made && made->ch.size() == 2 && made->frames() > late.frames() && made->ch[0][199999] == 0);
        Sound none = late;
        std::fill(none.ch[0].begin(), none.ch[0].end(), 0.f);
        tm.put(kA, none, "none.wav");
        tm.render();
        wait(tm);
        CHECK(tm.status().find("silent") != std::string::npos);
    }

    // the part of A to use is marked by dragging across its picture, and can be moved or undone
    {
        Plugin *two = new Plugin();
        two->initialize(nullptr);
        Model &tm = two->model();
        tm.programs = m.programs;
        tm.put(kA, tone, "test tone.wav");
        const size_t all = tone.ch[0].size();
        tm.fill(0, find("Gain"));
        Editor *view = new Editor(tm, *two); view->lookAs(); // not what this computer has hidden
        picture(*view, nullptr);
        view->down(480, 60, false); // a quarter of the way along
        view->move(640, 60, false);
        view->up();
        CHECK(std::fabs(tm.cutFrom(kA) - 0.25f) < 0.01f && std::fabs(tm.cutTo(kA) - 0.5f) < 0.01f);
        CHECK(std::fabs((double)tm.sound(kA)->frames() - all * 0.25) < all * 0.02 && tm.whole(kA)->frames() == all);
        tm.render();
        wait(tm);
        CHECK(tm.status().find("Done") == 0 && tm.sound(kOut)->frames() < all / 2);
        picture(*view, argc > 3 ? argv[3] : nullptr);
        view->down(640, 60, false); // the end marker, taken further
        view->move(800, 60, false);
        view->up();
        CHECK(std::fabs(tm.cutTo(kA) - 0.75f) < 0.01f && std::fabs(tm.cutFrom(kA) - 0.25f) < 0.01f);
        picture(*view, nullptr);
        view->down(700, 60, false); // a click alone changes nothing
        view->up();
        CHECK(std::fabs(tm.cutTo(kA) - 0.75f) < 0.01f);
        MemoryStream *kept = new MemoryStream();
        CHECK(two->getState(kept) == kResultOk);
        kept->seek(0, IBStream::kIBSeekSet, nullptr);
        Plugin *three = new Plugin();
        three->initialize(nullptr);
        CHECK(three->setState(kept) == kResultOk);
        CHECK(three->model().cutFrom(kA) == tm.cutFrom(kA) && three->model().sound(kA)->frames() == tm.sound(kA)->frames() && three->model().whole(kA)->frames() == all);
        picture(*view, nullptr);
        view->down(600, 60, true); // right click: the whole file again
        view->up();
        CHECK(tm.cutFrom(kA) == 0 && tm.cutTo(kA) == 1 && tm.sound(kA)->frames() == all);
    }

    // the render can be thrown away
    {
        Plugin *two = new Plugin();
        two->initialize(nullptr);
        Model &tm = two->model();
        tm.programs = m.programs;
        tm.put(kA, tone, "test tone.wav");
        tm.fill(0, find("Gain"));
        tm.patchFromSlots();
        tm.renderPatch();
        wait(tm);
        unsigned box = 0;
        for (const Node &n : tm.patch.nodes)
            if (n.type == nProcess) box = n.link.id;
        CHECK(tm.sound(kOut) && tm.madeBy(box));
        Editor *view = new Editor(tm, *two); view->lookAs(); // not what this computer has hidden
        picture(*view, nullptr);
        view->down(1000, 486, false); // Clear render
        view->up();
        CHECK(!tm.sound(kOut) && !tm.madeBy(box) && tm.sound(kA));
        tm.renderPatch();
        wait(tm);
        CHECK(tm.sound(kOut) && tm.madeBy(box));
    }

    // the chain: a second process in place 2 is fed by the first
    picture(*editor, nullptr);
    editor->down(320 + 192 + 90, 205, false); // place 2
    CHECK(wm.current == 1 && wm.selected() == -1);
    picture(*editor, nullptr); // an empty place draws
    wm.choose(find("Repeat"));
    wm.render();
    wait(wm);
    CHECK(wm.status().find("Done") == 0 && wm.label(kOut) == "Gain and 1 more");
    const size_t both = wm.sound(kOut)->frames();
    CHECK(both > shaped.frames() * 3 / 2); // repeated, so longer
    CHECK(wm.input(wm.links[1]) && wm.input(wm.links[1])->ch == shaped.ch);
    picture(*editor, nullptr);
    editor->down(320 + 192 + 100, 226, false); // bypass it
    CHECK(wm.links[1].bypass);
    wm.render();
    wait(wm);
    CHECK(wm.sound(kOut)->frames() == shaped.frames() && wm.label(kOut) == "Gain");
    picture(*editor, nullptr);
    editor->down(320 + 192 + 100, 226, false);
    picture(*editor, nullptr);
    editor->down(320 + 192 + 10, 226, false); // "<": it moves to the front, Gain to place 2
    CHECK(wm.links[0].proc == find("Repeat") && wm.links[1].proc == gain && wm.current == 0);
    picture(*editor, nullptr);
    CHECK(editor->envelopes() == 1); // the window went along with its process

    wm.current = 0;

    // the eighth place, in the second row
    picture(*editor, nullptr);
    editor->down(320 + 3 * 192 + 90, 245, false);
    CHECK(wm.current == 7);
    wm.choose(find("Gain"));
    wm.render();
    wait(wm);
    CHECK(wm.status().find("Done") == 0 && wm.input(wm.links[7]) && wm.input(wm.links[7])->frames() > 0);
    picture(*editor, argc > 2 ? argv[2] : nullptr);
    wm.fill(7, -1);
    wm.current = 0;

    // parallel: both rows start from A and are mixed
    {
        Plugin *two = new Plugin();
        two->initialize(nullptr);
        Model &pm = two->model();
        pm.programs = m.programs;
        pm.put(kA, tone, "test tone.wav");
        pm.fill(0, find("Gain"));
        pm.links[0].knobs[0] = (float)toNorm(procs()[find("Gain")].params[0], 0.5);
        pm.parallel = true; // the lower row is empty: A untouched
        auto loudest = [&] {
            float top = 0;
            for (float v : pm.sound(kOut)->ch[0]) top = std::fmax(top, std::fabs(v));
            return top;
        };
        float dry = 0;
        for (float v : tone.ch[0]) dry = std::fmax(dry, std::fabs(v));
        auto go = [&] {
            pm.render();
            wait(pm);
            CHECK(pm.status().find("Done") == 0);
        };
        pm.mix = 0;
        go();
        CHECK(std::fabs(loudest() - dry * 0.5f) < 0.02f); // the upper row alone
        pm.mix = 1;
        go();
        CHECK(std::fabs(loudest() - dry) < 0.02f); // the lower alone
        pm.mix = 0.5f;
        go();
        CHECK(loudest() > dry * 1.1f && loudest() <= 1.0f); // both
        pm.fill(4, find("Repeat"));
        go();
        CHECK(pm.sound(kOut)->frames() > tone.ch[0].size() * 3 / 2); // as long as the longer branch
        CHECK(pm.input(pm.links[4])->ch == tone.ch);
        // a two-sound process takes the lower row as its B, with none loaded
        pm.fill(0, find("Vocode (B shapes A)"));
        pm.render();
        wait(pm);
        CHECK(pm.status().find("second sound") != std::string::npos);
        Editor *view = new Editor(pm, *two); view->lookAs(); // not what this computer has hidden
        picture(*view, nullptr);
        view->down(320 + 130, 226, false); // B:file to B:below
        CHECK(pm.links[0].fromBelow);
        go();
        picture(*view, nullptr);
        view->down(1000, 620, false); // the mix bar
        view->move(1000, 600, false);
        view->up();
        CHECK(pm.mix > 0.55f);
        picture(*view, argc > 2 ? argv[2] : nullptr);
        MemoryStream *kept = new MemoryStream();
        CHECK(two->getState(kept) == kResultOk);
        kept->seek(0, IBStream::kIBSeekSet, nullptr);
        Plugin *three = new Plugin();
        three->initialize(nullptr);
        CHECK(three->setState(kept) == kResultOk);
        CHECK(three->model().parallel && three->model().mix == pm.mix && three->model().links[0].fromBelow && three->model().links[4].proc == find("Repeat"));
        view->down(880, 620, false); // back to series
        CHECK(!pm.parallel);
    }

    // the whole chain is kept in the project, envelopes and all
    wm.links[1].bypass = false;
    wm.links[0].bypass = true;
    MemoryStream *drawn = new MemoryStream();
    CHECK(w->getState(drawn) == kResultOk);
    drawn->seek(0, IBStream::kIBSeekSet, nullptr);
    Plugin *again = new Plugin();
    again->initialize(nullptr);
    CHECK(again->setState(drawn) == kResultOk);
    Model &am = again->model();
    CHECK(am.links[0].proc == wm.links[0].proc && am.links[0].bypass && am.links[1].proc == gain && am.links[2].proc == -1);
    CHECK(am.links[0].knobs == wm.links[0].knobs && am.current == wm.current);
    CHECK(am.links[1].curves[0].size() == 3 && am.links[1].curves[0][1].v == wm.links[1].curves[0][1].v);

    wm.current = 1;
    picture(*editor, nullptr);
    envelopePicture(*editor, 0, nullptr);
    editor->envelopeDown(0, 500, 80, true); // right click takes the middle point away
    editor->envelopeUp(0);
    CHECK(wm.links[1].curves[0].size() == 2);
    envelopePicture(*editor, 0, nullptr);
    editor->envelopeDown(0, 780, 398, false); // Close
    CHECK(editor->envelopes() == 0);

    // the real windows: each E opens its own, the mouse draws in it, they go with the plugin's window
    wm.fill(0, find("Gain")); // two gains, so that there are two E knobs
    CHECK(wm.links[0].proc == gain && wm.links[1].proc == gain);
    HWND host = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, -3000, -3000, kWidth, kHeight, NULL, NULL, NULL, NULL);
    CHECK(editor->attached(host, kPlatformTypeHWND) == kResultTrue);
    { // the window paints itself, then again with only the playhead moved
        ShowWindow(host, SW_SHOWNA);
        HWND view = GetWindow(host, GW_CHILD);
        auto orange = [&](int x, int y) {
            HDC dc = GetDC(view), mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, kWidth, kHeight);
            HGDIOBJ old = SelectObject(mem, bmp);
            SendMessageW(view, WM_PRINTCLIENT, (WPARAM)mem, PRF_CLIENT);
            bool found = false;
            for (int i = x - 2; i <= x + 2; i++) {
                const COLORREF c = GetPixel(mem, i, y);
                found = found || (GetRValue(c) > 200 && GetGValue(c) > 140 && GetBValue(c) < 120);
            }
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            ReleaseDC(view, dc);
            return found;
        };
        wm.audition(kA);
        run(*w, 0.5f);
        CHECK(orange(320 + 160, 40));
        run(*w, 0.5f);
        CHECK(orange(320 + 320, 40) && !orange(320 + 160, 40)); // no trail left behind
        wm.silence();
        CHECK(!orange(320 + 320, 40));
    }
    wm.current = 0;
    picture(*editor, nullptr);
    editor->down(400, 393, false);
    editor->up();
    wm.current = 1;
    picture(*editor, nullptr);
    editor->down(400, 393, false);
    editor->up();
    CHECK(editor->envelopes() == 2);
    HWND one = editor->envelopeWindow(0), two = editor->envelopeWindow(1);
    CHECK(one && two && one != two && IsWindowVisible(one) && IsWindowVisible(two));
    picture(*editor, nullptr);
    editor->down(400, 393, false); // again: the same window, not a third
    editor->up();
    CHECK(editor->envelopes() == 2);
    UpdateWindow(one);
    UpdateWindow(two);
    RECT size;
    GetClientRect(one, &size);
    const size_t points = wm.links[0].curves[0].size(), other = wm.links[1].curves[0].size();
    const LPARAM middle = MAKELPARAM(size.right / 2, size.bottom / 3);
    SendMessageW(one, WM_LBUTTONDOWN, MK_LBUTTON, middle);
    SendMessageW(one, WM_LBUTTONUP, 0, middle);
    CHECK(wm.links[0].curves[0].size() == (points ? points + 1 : 3) && wm.links[1].curves[0].size() == other);
    SendMessageW(one, WM_CLOSE, 0, 0);
    CHECK(!IsWindow(one) && IsWindow(two) && editor->envelopes() == 1);
    wm.fill(1, -1); // emptying the place closes its window
    picture(*editor, nullptr);
    CHECK(!IsWindow(two) && editor->envelopes() == 0);
    wm.current = 0;
    picture(*editor, nullptr);
    editor->down(400, 393, false);
    editor->up();
    HWND popup = editor->envelopeWindow(0);
    CHECK(popup != NULL);
    editor->removed();
    CHECK(!IsWindow(popup) && editor->envelopes() == 0);
    DestroyWindow(host);

    // the patch view itself: takes the slot view's place in the same window, takes the mouse and typing, goes with it
    {
        HWND under = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, -3000, -3000, kWidth, kHeight, NULL, NULL, NULL, NULL);
        CHECK(editor->attached(under, kPlatformTypeHWND) == kResultTrue);
        ShowWindow(under, SW_SHOWNA);
        HWND view = GetWindow(under, GW_CHILD);
        editor->openPatch();
        HWND patch = editor->patchWindow();
        CHECK(patch && IsWindowVisible(patch) && GetParent(patch) == view);
        ViewRect size_;
        RECT shown_, inner;
        editor->getSize(&size_);
        GetClientRect(view, &shown_);
        GetClientRect(patch, &inner);
        CHECK(size_.getWidth() >= kWidth && size_.getHeight() >= kHeight && shown_.right == size_.getWidth() && inner.right == shown_.right && inner.bottom == shown_.bottom);
        ViewRect bigger(0, 0, 1400, 880);
        CHECK(editor->checkSizeConstraint(&bigger) == kResultTrue && bigger.getWidth() == 1400);
        editor->onSize(&bigger); // as the host does when its window is dragged
        GetClientRect(patch, &inner);
        CHECK(inner.right == 1400 && inner.bottom == 880);
        editor->openPatch(); // again: the same one
        CHECK(editor->patchWindow() == patch);
        UpdateWindow(patch);
        const size_t boxes = wm.patch.nodes.size();
        CHECK(boxes > 0);
        HWND search = FindWindowExW(patch, NULL, L"EDIT", NULL);
        CHECK(search != NULL);
        SetWindowTextW(search, L"time stretch");
        SendMessageW(search, WM_KEYDOWN, VK_RETURN, 0);
        CHECK(wm.patch.nodes.size() == boxes + 1);
        UpdateWindow(patch);
        SendMessageW(patch, WM_KEYDOWN, VK_DELETE, 0);
        CHECK(wm.patch.nodes.size() == boxes);
        POINT at = editor->patchBoxTop(wm.patch.nodes[0].link.id);
        SendMessageW(patch, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(at.x, at.y));
        SendMessageW(patch, WM_LBUTTONUP, 0, MAKELPARAM(at.x, at.y));
        CHECK(editor->patchSelected() == wm.patch.nodes.back().link.id);
        UpdateWindow(patch);
        SendMessageW(patch, WM_CLOSE, 0, 0);
        CHECK(!IsWindow(patch) && !editor->patchWindow());
        editor->getSize(&size_);
        GetClientRect(view, &shown_);
        CHECK(size_.getWidth() == kWidth && size_.getHeight() == kHeight && shown_.right == kWidth && shown_.bottom == kHeight);
        ViewRect asked(0, 0, 1400, 880);
        editor->checkSizeConstraint(&asked);
        CHECK(asked.getWidth() == 1400 && asked.getHeight() == 880); // there is no fixed-size view any more
        editor->openPatch();
        patch = editor->patchWindow();
        CHECK(patch != NULL);
        editor->removed();
        CHECK(!IsWindow(patch) && !editor->patchWindow());
        DestroyWindow(under);
    }

    patchTests(dir, argc > 5 ? argv[5] : nullptr);

    { // several boxes: framed with the left button, then moved, copied and removed as one
        Plugin *sp = new Plugin();
        sp->initialize(nullptr);
        Model &m = sp->model();
        m.patch = Patch();
        const unsigned a = m.addNode(nProcess, find("Repeat"), 100, 100), b = m.addNode(nProcess, find("Echo"), 320, 100);
        const unsigned c = m.addNode(nProcess, find("Repeat"), 700, 400);
        CHECK(m.patch.connect(a, 0, b, 0) && m.patch.connect(b, 0, c, 0));
        Editor *se = new Editor(m, *sp); se->lookAs(); // not what this computer has hidden
        se->openPatch();
        patchPicture(*se, nullptr, 1500, 900);
        const POINT ta = se->patchBoxTop(a), tb = se->patchBoxTop(b);
        const POINT from = {ta.x - 110, ta.y - 20}, to = {tb.x + 20, tb.y + 40};
        auto drag = [&](POINT p, POINT q, bool right) {
            se->patchDown(p.x, p.y, right, false);
            se->patchMove((p.x + q.x) / 2, (p.y + q.y) / 2, false);
            se->patchMove(q.x, q.y, false);
            se->patchUp(q.x, q.y);
            patchPicture(*se, nullptr, 1500, 900);
        };
        drag(from, to, false);
        CHECK(se->patchChosen() == 2);
        drag(from, POINT{from.x + 30, from.y}, true); // the right button moves the view only
        CHECK(se->patchChosen() == 2 && se->patchBoxTop(a).x == ta.x + 30);
        const float ax = m.patch.node(a)->x, bx = m.patch.node(b)->x, cx = m.patch.node(c)->x;
        const POINT grab = se->patchBoxTop(a);
        drag(grab, POINT{grab.x, grab.y + 100}, false);
        CHECK(se->patchChosen() == 2 && m.patch.node(a)->y > 100 && m.patch.node(a)->y == m.patch.node(b)->y);
        CHECK(m.patch.node(a)->x == ax && m.patch.node(b)->x == bx && m.patch.node(c)->x == cx && m.patch.node(c)->y == 400);
        se->patchKey('B', false);
        CHECK(m.patch.node(a)->link.bypass && m.patch.node(b)->link.bypass && !m.patch.node(c)->link.bypass);
        se->patchKey('D', true);
        CHECK(m.patch.nodes.size() == 5 && m.patch.cables.size() == 3 && se->patchChosen() == 2);
        se->patchKey(VK_DELETE, false);
        CHECK(m.patch.nodes.size() == 3 && m.patch.cables.size() == 2);
        se->patchKey('Z', true);
        CHECK(m.patch.nodes.size() == 5);
        se->patchKey('Z', true);
        patchPicture(*se, nullptr, 1500, 900);
        drag(from, POINT{from.x + 1, from.y}, false); // a plain click on nothing lets go
        CHECK(se->patchChosen() == 0);
        drag(POINT{from.x + 30, from.y}, POINT{to.x + 30, to.y + 100}, false);
        CHECK(se->patchChosen() == 2);
        const POINT one = se->patchBoxTop(b);
        se->patchDown(one.x, one.y, false, false);
        se->patchUp(one.x, one.y);
        CHECK(se->patchChosen() == 1 && se->patchSelected() == b);
        drag(POINT{from.x + 30, from.y}, POINT{to.x + 30, to.y + 100}, false);
        se->patchDown(to.x + 30, to.y + 200, false, false); // for the picture: the frame while drawn
        se->patchUp(to.x + 30, to.y + 200);
        se->patchDown(from.x + 30, from.y, false, false);
        se->patchMove(to.x + 30, to.y + 100, false);
        patchPicture(*se, "select.bmp", 1500, 900);
        se->patchUp(to.x + 30, to.y + 100);
        se->release();
        sp->release();
    }

    { // modulators: shapes, lines, saving, rendering, tempo, and the cables dragged by hand
        printf("modulators\n");
        Lfo l;
        l.hz = 1;
        for (int shape = 0; shape < sShapes; shape++) {
            l.shape = shape;
            float low = 9, high = -9;
            for (int i = 0; i < 4000; i++) {
                const float v = lfoAt(l, false, i * 0.005, 120);
                low = std::min(low, v), high = std::max(high, v);
            }
            CHECK(low >= -1.001f && high <= 1.001f && high - low > 1);
        }
        l.shape = sSquare;
        const Curve square = lfoCurve<Curve>(l, false, 0.5f, 0.5f, 4, 120);
        CHECK(square.front().t == 0 && square.back().t == 1 && std::fabs(along(square, 0.1f) - 0.75f) < 0.01f &&
              std::fabs(along(square, 0.15f) - 0.25f) < 0.01f);
        for (size_t i = 1; i < square.size(); i++) CHECK(square[i].t > square[i - 1].t);
        l.sync = true, l.division = 2; // a quarter note
        CHECK(std::fabs(lfoUnit(l, 120) - 0.5) < 1e-9 && std::fabs(lfoUnit(l, 60) - 1) < 1e-9);
        l.feel = 1;
        CHECK(std::fabs(lfoUnit(l, 120) - 0.75) < 1e-9);

        Plugin *lp = new Plugin();
        lp->initialize(nullptr);
        Model &m = lp->model();
        m.programs = std::wstring(dir.begin(), dir.end());
        Sound in;
        in.rate = 44100;
        in.ch.assign(1, std::vector<float>(44100));
        for (int i = 0; i < 44100; i++) in.ch[0][i] = 0.5f * (float)sin(i * 0.05);
        m.put(kA, in, "tone.wav");
        m.patch = Patch();
        const int stretch = find("Time stretch"), echo = find("Echo");
        const unsigned a = m.addNode(nSoundA, -1, 20, 40), x = m.addNode(nProcess, stretch, 260, 40);
        const unsigned out = m.addNode(nOutput, -1, 520, 40), osc = m.addNode(nLfo, -1, 20, 320);
        const unsigned seq = m.addNode(nStepLfo, -1, 260, 320);
        CHECK(m.patch.connect(a, 0, x, 0) && m.patch.connect(x, 0, out, 0));
        CHECK(!m.patch.connect(osc, 0, x, 0)); // no sound comes out of a modulator
        CHECK(!m.patch.modulate(x, x, 0) && !m.patch.modulate(osc, a, 0) && !m.patch.modulate(osc, x, 7));
        m.renderPatch();
        wait(m);
        const auto still = m.sound(kOut);
        CHECK(still && still->frames() > 0);
        CHECK(m.patch.modulate(osc, x, 0, 0.3f));
        m.patch.node(osc)->lfo.hz = 2;
        std::map<unsigned, uint64_t> memo;
        CHECK(m.state(x, memo) == Model::boxStale);
        m.renderPatch();
        wait(m);
        const auto moved = m.sound(kOut);
        CHECK(moved && moved->frames() > 0 && still && moved->frames() != still->frames());
        m.patch.node(osc)->lfo.sync = true;
        memo.clear();
        const uint64_t at120 = m.fingerprint(m.patch, x, memo);
        m.setTempo(90);
        memo.clear();
        CHECK(m.fingerprint(m.patch, x, memo) != at120);
        m.setTempo(0); // nonsense is not taken
        CHECK(std::fabs(m.tempo.load() - 90) < 0.01);

        CHECK(m.patch.modulate(seq, x, 0, 0.6f) && m.patch.mods.size() == 1); // the new cable takes the old one's place
        m.patch.node(seq)->lfo.steps[3] = 0.25f, m.patch.node(seq)->lfo.glide = 0.5f;
        Patch read;
        unsigned id = 100;
        CHECK(readPatch(writePatch(m.patch), read, [&] { return ++id; }));
        CHECK(read.nodes.size() == 5 && read.mods.size() == 1 && std::fabs(read.mods[0].amount - 0.6f) < 0.001f);
        for (const Node &n : read.nodes) {
            if (n.type == nStepLfo) CHECK(n.lfo.steps[3] == 0.25f && n.lfo.glide == 0.5f);
            if (n.type == nLfo) CHECK(n.lfo.sync && n.lfo.hz == 2);
        }

        Editor *le = new Editor(m, *lp); le->lookAs(); // not what this computer has hidden
        le->openPatch();
        patchPicture(*le, nullptr, 1500, 900);
        auto drag = [&](POINT p, POINT q, bool right) {
            le->patchDown(p.x, p.y, right, false);
            le->patchMove((p.x + q.x) / 2, (p.y + q.y) / 2, false);
            le->patchMove(q.x, q.y, false);
            le->patchUp(q.x, q.y);
            patchPicture(*le, nullptr, 1500, 900);
        };
        m.patch.mods.clear();
        patchPicture(*le, nullptr, 1500, 900);
        drag(le->patchLfoPort(osc), le->patchBoxTop(x), false); // onto a closed box with one knob that moves
        CHECK(m.patch.mods.size() == 1 && !m.patch.node(x)->folded);
        le->patchKey('Z', true);
        CHECK(m.patch.mods.empty());
        le->patchKey('Y', true);
        patchPicture(*le, nullptr, 1500, 900);
        const POINT knob = le->patchKnobPort(x, 0);
        drag(knob, POINT{knob.x - 20, knob.y + 200}, false); // pulled off and dropped on nothing
        CHECK(m.patch.mods.empty());
        drag(le->patchKnobPort(x, 0), le->patchLfoPort(seq), false); // from the knob to the modulator
        CHECK(m.patch.mods.size() == 1 && m.patch.mods[0].from == seq);
        const unsigned e = m.addNode(nProcess, echo, 520, 260);
        m.patch.node(e)->folded = false;
        patchPicture(*le, nullptr, 1500, 900);
        drag(le->patchLfoPort(osc), le->patchKnobPort(e, 1), false);
        CHECK(m.patch.mods.size() == 2 && m.patch.modOn(e, 1) && !m.patch.modOn(e, 2));
        le->patchDown(le->patchBoxTop(osc).x, le->patchBoxTop(osc).y, false, false);
        le->patchUp(le->patchBoxTop(osc).x, le->patchBoxTop(osc).y);
        patchPicture(*le, "lfo_free.bmp", 1500, 900);
        le->patchKey('D', true); // a copy of an LFO alone brings no cables
        CHECK(m.patch.mods.size() == 2);
        le->patchKey('Z', true);
        le->patchDown(le->patchBoxTop(seq).x, le->patchBoxTop(seq).y, false, false);
        le->patchUp(le->patchBoxTop(seq).x, le->patchBoxTop(seq).y);
        patchPicture(*le, "lfo_step.bmp", 1500, 900);
        m.renderPatch();
        wait(m);
        CHECK(m.sound(kOut) && m.sound(kOut)->frames() > 0);
        printf("  %s\n", m.status().c_str());
        le->patchKey(VK_DELETE, false); // the step LFO goes, and its cable with it
        CHECK(m.patch.mods.size() == 1 && m.patch.nodes.size() == 5);
        le->release();
        lp->release();
    }

    { // where files go: the chosen folder, kept with the project, else Documents outside Reaper
        Plugin *fp = new Plugin(), *again = new Plugin();
        fp->initialize(nullptr);
        again->initialize(nullptr);
        Editor *fe = new Editor(fp->model(), *fp); fe->lookAs(); // not what this computer has hidden
        CHECK(fp->projectFolder().empty() && fe->folderLabel() == L"Render folder: Documents");
        CHECK(fe->targetFolder().find(L"\\Spaghetti CDP") != std::wstring::npos);
        wchar_t here[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, here);
        const std::wstring chosen = std::wstring(here) + L"\\chosen \x00e6\x00f8";
        fe->setFolder(chosen);
        CHECK(fe->targetFolder() == chosen && fe->folderLabel() == L"Render folder: chosen \x00e6\x00f8");
        Sound s;
        s.rate = 44100;
        s.ch.assign(1, std::vector<float>(1000, 0.2f));
        fp->model().put(kA, s, "kept.wav");
        const std::wstring file = fe->keep(kA);
        CHECK(file.compare(0, chosen.size(), chosen) == 0 && GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES);
        MemoryStream state;
        CHECK(fp->getState(&state) == kResultOk);
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        CHECK(again->setState(&state) == kResultOk && again->model().folder == chosen);
        DeleteFileW(file.c_str());
        RemoveDirectoryW(chosen.c_str());
        fe->release();
        fp->release();
        again->release();
    }

    { // VST3 effects, run by the helper with our own small test effect
        const std::wstring host = vst::fromUtf8(HOST_EXE);
        vst::extraFolder() = vst::fromUtf8(FX_DIR);
        const std::wstring fx = vst::find("CDPTestFx.vst3");
        CHECK(!fx.empty() && vst::find("..\\CDPTestFx.vst3").empty());
        std::string error;
        const std::vector<vst::Class> all = vst::classes(host, fx, error);
        CHECK(error.empty() && all.size() == 1 && all[0].name == "CDP Test Fx" && all[0].effect());
        VstRef ref = {"CDPTestFx.vst3", all.empty() ? "" : all[0].cid, "CDP Test Fx", ""};
        Sound in, out;
        in.rate = 44100;
        in.ch.assign(1, std::vector<float>(2000, 0.f));
        in.ch[0][0] = 0.8f;
        error = vst::process(host, ref, in, 0.5, 1, 120, out, nullptr);
        if (!error.empty()) printf("%s\n", error.c_str());
        CHECK(error.empty() && out.ch.size() == 2 && out.frames() > 4410 && out.frames() < 4500);
        CHECK(std::fabs(out.ch[0][0] - 0.4f) < 1e-4f && std::fabs(out.ch[1][4410] - 0.2f) < 1e-4f);
        CHECK(vst::process(host, ref, in, 0.5, 0.5, 120, out, nullptr).empty() && std::fabs(out.ch[0][0] - 0.6f) < 1e-4f);
        auto stateOf = [](float gain) { // as the helper writes it
            std::string s = "CDPS";
            const uint32_t four = 4, none = 0;
            s.append((const char *)&four, 4), s.append((const char *)&gain, 4), s.append((const char *)&none, 4);
            return s;
        };
        ref.state = stateOf(1.f);
        CHECK(vst::process(host, ref, in, 0, 1, 120, out, nullptr).empty() && std::fabs(out.ch[0][0] - 0.8f) < 1e-4f);
        ref.state = stateOf(0.125f);
        error = vst::process(host, ref, in, 0, 1, 120, out, nullptr);
        if (error != "The plugin crashed.") printf("%s\n", error.c_str());
        CHECK(error == "The plugin crashed.");
        ref.state = stateOf(1.f);

        { // its settings as knobs, moved by nothing, a drawn line and an LFO
            const std::vector<vst::Setting> offered = vst::settings(host, ref, error);
            CHECK(offered.size() == 1 && offered[0].id == 1 && offered[0].name == "Gain");
            Plugin *kp = new Plugin(), *kb = new Plugin();
            kp->initialize(nullptr);
            kb->initialize(nullptr);
            Model &m = kp->model();
            m.host = host;
            auto done = [&] {
                while (m.rendering()) Sleep(20);
            };
            Sound long_;
            long_.rate = 44100;
            long_.ch.assign(1, std::vector<float>(44100, 0.5f));
            m.put(kA, long_, "flat.wav");
            m.fill(0, vstProc());
            m.links[0].vst = ref;
            m.links[0].knobs[0] = 0; // no tail
            CHECK(addVstKnob(m.links[0], 1, "Gain", 0.2f) && !addVstKnob(m.links[0], 1, "Gain", 0.2f));
            CHECK(m.links[0].knobs.size() == 3 && knobMoves(m.links[0], 2) && !knobMoves(m.links[0], 0));
            auto at = [&](double seconds) { return m.sound(kOut)->ch[0][(size_t)(seconds * 44100)]; };
            m.render(), done(); // the echo a tenth of a second later adds 0.125
            CHECK(m.sound(kOut) && std::fabs(at(0.05) - 0.1f) < 1e-3f);
            m.links[0].curves[2] = {{0, 0}, {1, 1}};
            m.render(), done();
            CHECK(at(0.05) < 0.05f && std::fabs(at(0.5) - 0.375f) < 0.02f);
            m.links[0].curves[2].clear();
            m.patchFromSlots();
            unsigned box = 0;
            for (const Node &n : m.patch.nodes)
                if (n.link.proc == vstProc()) box = n.link.id;
            const unsigned lfo = m.addNode(nLfo, -1, 0, 300);
            m.patch.node(lfo)->lfo.shape = sSquare, m.patch.node(lfo)->lfo.hz = 2;
            CHECK(m.patch.modulate(lfo, box, 2, 0.4f) && !m.patch.modulate(lfo, box, 0, 0.4f));
            m.clearRender();
            m.renderPatch(), done();
            CHECK(m.sound(kOut) && std::fabs(at(0.05) - 0.2f) < 0.01f && std::fabs(at(0.3)) < 0.14f);
            // saved with the patch and with the project
            Patch again;
            CHECK(readPatch(writePatch(m.patch), again, [&] { return m.freshId(); }));
            bool found = false;
            for (const Node &n : again.nodes)
                found = found || (n.link.vst.knobs.size() == 1 && n.link.knobs.size() == 3 && n.link.vst.knobs[0].name == "Gain" &&
                                  std::fabs(n.link.knobs[2] - 0.2f) < 1e-5f);
            CHECK(found && again.mods.size() == 1);
            m.links[0].curves[2] = {{0, 0}, {1, 1}};
            MemoryStream state;
            CHECK(kp->getState(&state) == kResultOk);
            state.seek(0, IBStream::kIBSeekSet, nullptr);
            CHECK(kb->setState(&state) == kResultOk);
            const Link &l = kb->model().links[0];
            CHECK(l.vst.knobs.size() == 1 && l.knobs.size() == 3 && l.curves.size() == 3 && l.curves[2].size() == 2);
            CHECK(kb->model().patch.mods.size() == 1);
            {
                Editor *ke = new Editor(m, *kp); ke->lookAs(); // not what this computer has hidden
                m.current = 0;
                picture(*ke, "knob_slots.bmp");
                ke->patchDown(1, 1, false, false), ke->patchUp(1, 1);
                patchPicture(*ke, nullptr, 1500, 900);
                m.patch.node(box)->folded = false;
                patchPicture(*ke, nullptr, 1500, 900);
                ke->patchDown(ke->patchBoxTop(box).x, ke->patchBoxTop(box).y, false, false);
                ke->patchUp(ke->patchBoxTop(box).x, ke->patchBoxTop(box).y);
                patchPicture(*ke, "knob_patch.bmp", 1500, 900);
                ke->release();
            }
            m.removeVstKnob(box, 2);
            CHECK(m.patch.mods.empty() && m.patch.node(box)->link.knobs.size() == 2 && m.patch.node(box)->link.vst.knobs.empty());
            kp->release();
            kb->release();
        }

        // in the chain, the patch, and both ways of saving
        Plugin *vp = new Plugin(), *back = new Plugin();
        vp->initialize(nullptr);
        back->initialize(nullptr);
        Model &m = vp->model();
        m.host = host;
        auto done = [&] {
            while (m.rendering()) Sleep(20);
        };
        m.put(kA, in, "tick.wav");
        m.fill(0, vstProc());
        m.render(), done();
        CHECK(!m.sound(kOut)); // nothing chosen yet
        m.links[0].vst = ref;
        CHECK(titleOf(m.links[0]) == "CDP Test Fx");
        m.render(), done();
        CHECK(m.sound(kOut) && std::fabs(m.sound(kOut)->ch[0][0] - 0.8f) < 1e-4f && m.sound(kOut)->frames() > 4400);
        m.clearRender();
        m.links[0].vst.file = "NotHere.vst3";
        m.render(), done();
        CHECK(m.sound(kOut) && m.sound(kOut)->frames() == 2000 && m.status().find("not installed") != std::string::npos);
        m.links[0].vst.file = ref.file;
        m.patchFromSlots();
        m.clearRender();
        m.renderPatch(), done();
        CHECK(m.sound(kOut) && std::fabs(m.sound(kOut)->ch[0][0] - 0.8f) < 1e-4f);
        Patch again;
        CHECK(readPatch(writePatch(m.patch), again, [&] { return m.freshId(); }));
        bool found = false;
        for (const Node &n : again.nodes)
            found = found || (n.link.proc == vstProc() && n.link.vst.file == ref.file && n.link.vst.cid == ref.cid &&
                              n.link.vst.name == ref.name && n.link.vst.state == ref.state);
        CHECK(found);
        { // a box dragged from the list shows where it will land, and lands there
            Editor *ge = new Editor(m, *vp); ge->lookAs(); // not what this computer has hidden
            const Patch kept = m.patch;
            m.patch = Patch();
            patchPicture(*ge, nullptr, 1500, 900);
            ge->patchDown(115, 250, false, false); // the first process in the list
            ge->patchMove(700, 420, false);
            patchPicture(*ge, "ghost.bmp", 1500, 900);
            ge->patchUp(700, 420);
            CHECK(m.patch.nodes.size() == 1);
            if (m.patch.nodes.size() == 1) {
                const POINT top = ge->patchBoxTop(m.patch.nodes[0].link.id);
                CHECK(std::abs(top.x - 700) <= 4 && std::abs(top.y - 412) <= 4);
            }
            // a single click describes the entry on the right
            const struct {
                int x, y;
                const char *picture;
            } clicks[] = {{115, 250, "preview.bmp"}, {170, 759, "preview_box.bmp"}, {60, 736, "preview_box2.bmp"}};
            for (auto &c : clicks) {
                patchPicture(*ge, nullptr, 1500, 900);
                ge->patchDown(c.x, c.y, false, false), ge->patchUp(c.x, c.y);
                patchPicture(*ge, c.picture, 1500, 900);
            }
            CHECK(m.patch.nodes.size() == 1); // nothing added by looking
            m.patch = kept;
            ge->release();
        }
        {
            Editor *ve = new Editor(m, *vp); ve->lookAs(); // not what this computer has hidden
            m.current = 0;
            picture(*ve, "vst_slots.bmp");
            for (const Node &n : m.patch.nodes)
                if (n.link.proc == vstProc()) {
                    ve->patchDown(1, 1, false, false), ve->patchUp(1, 1);
                    patchPicture(*ve, nullptr, 1500, 900);
                    m.patch.node(n.link.id)->folded = false;
                    patchPicture(*ve, nullptr, 1500, 900);
                    ve->patchDown(ve->patchBoxTop(n.link.id).x, ve->patchBoxTop(n.link.id).y, false, false);
                    ve->patchUp(ve->patchBoxTop(n.link.id).x, ve->patchBoxTop(n.link.id).y);
                }
            patchPicture(*ve, "vst_patch.bmp", 1500, 900);
            ve->release();
        }
        MemoryStream state;
        CHECK(vp->getState(&state) == kResultOk);
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        CHECK(back->setState(&state) == kResultOk);
        const Link &l = back->model().links[0];
        CHECK(l.proc == vstProc() && l.vst.file == ref.file && l.vst.state == ref.state && l.vst.name == ref.name);
        vp->release();
        back->release();

        // a plugin's own window, unseen: ours, as it has one
        const std::wstring self = vst::fromUtf8(SELF_VST);
        const std::vector<vst::Class> mine = vst::classes(host, self, error);
        CHECK(mine.size() == 1);
        const std::wstring file = vst::scratchName(L".state"), log = vst::scratchName(L".log");
        HANDLE p = mine.empty() ? NULL : vst::start(host, {L"edit", self, vst::fromUtf8(mine[0].cid), file, L"test", L"hidden"}, log);
        CHECK(p != NULL);
        if (p) {
            struct Ask {
                DWORD pid;
                HWND found;
            } ask = {GetProcessId(p), NULL};
            for (int i = 0; i < 200 && !ask.found && WaitForSingleObject(p, 50) != WAIT_OBJECT_0; i++)
                EnumWindows([](HWND w, LPARAM a) -> BOOL {
                    Ask *ask = (Ask *)a;
                    DWORD pid = 0;
                    wchar_t cls[32] = L"";
                    GetWindowThreadProcessId(w, &pid);
                    GetClassNameW(w, cls, 32);
                    if (pid == ask->pid && !wcscmp(cls, L"cdp-vsthost")) ask->found = w;
                    return !ask->found;
                }, (LPARAM)&ask);
            CHECK(ask.found != NULL);
            Sleep(700);
            if (ask.found) PostMessageW(ask.found, WM_CLOSE, 0, 0);
            const bool ended = WaitForSingleObject(p, 10000) == WAIT_OBJECT_0;
            DWORD code = 1;
            GetExitCodeProcess(p, &code);
            if (!ended) TerminateProcess(p, 1);
            std::string kept;
            CHECK(ended && code == 0 && vst::readFile(file, kept, vst::kMostState) && kept.compare(0, 4, "CDPS") == 0 && kept.size() > 12);
            if (code) {
                std::string text;
                vst::readFile(log, text, 100000);
                printf("%s\n", text.c_str());
            }
            CloseHandle(p);
        }
        DeleteFileW(file.c_str());
        DeleteFileW(log.c_str());
        vst::extraFolder().clear();
    }

    { // the list's scroll bar: dragged to the end and back, and not there when everything fits
        Plugin *bp = new Plugin();
        bp->initialize(nullptr);
        Editor *be = new Editor(bp->model(), *bp); be->lookAs(); // not what this computer has hidden
        be->openPatch();
        patchPicture(*be, nullptr, 1500, 900);
        const RECT bar = be->listBar_, thumb = be->listThumb_;
        CHECK(bar.bottom > bar.top && thumb.top == bar.top && be->listAt() == 0);
        const int x = (bar.left + bar.right) / 2;
        be->patchDown(x, thumb.top + 3, false, false);
        be->patchMove(x, 2000, false);
        patchPicture(*be, nullptr, 1500, 900);
        const int end = be->listAt();
        CHECK(end > 0 && be->listThumb_.bottom == bar.bottom);
        be->patchMove(x, -500, false);
        be->patchUp(x, -500);
        patchPicture(*be, nullptr, 1500, 900);
        CHECK(be->listAt() == 0);
        be->patchDown(x, bar.bottom - 2, false, false); // a press on the track goes there
        be->patchUp(x, bar.bottom - 2);
        patchPicture(*be, nullptr, 1500, 900);
        CHECK(be->listAt() == end);
        be->setSearch(L"telescope");
        patchPicture(*be, nullptr, 1500, 900);
        CHECK(be->listBar_.bottom == 0);
        { // the cable under the mouse is lit, none is where there is no cable
            Model &bm = bp->model();
            bm.patch = Patch();
            const unsigned one = bm.addNode(nSoundA, -1, 0, 0), two = bm.addNode(nOutput, -1, 500, 120);
            CHECK(bm.patch.connect(one, 0, two, 0));
            patchPicture(*be, nullptr, 1500, 900);
            const POINT on = be->cableMiddle(0);
            CHECK(be->hotCable() == -1 && be->hoverCable(on.x, on.y) && be->hotCable() == 0);
            CHECK(!be->hoverCable(on.x, on.y));
            patchPicture(*be, nullptr, 1500, 900);
            CHECK(be->hoverCable(on.x, on.y - 60) && be->hotCable() == -1);
        }
        { // several chosen: all their settings on the right, each knob turning its own module
            Model &bm = bp->model();
            bm.patch = Patch();
            const unsigned one = bm.addNode(nProcess, find("Repeat"), 0, 0), two = bm.addNode(nProcess, find("Repeat"), 300, 0);
            be->chooseBoxes({one, two});
            patchPicture(*be, nullptr, 1500, 900);
            POINT p = {};
            CHECK(be->knobPoint(0, p, one) && be->knobPoint(0, p, two));
            const float was1 = bm.patch.node(one)->link.knobs[0], was2 = bm.patch.node(two)->link.knobs[0];
            be->patchDown(p.x, p.y, false, false);
            be->patchMove(p.x, p.y - 60, false);
            be->patchUp(p.x, p.y - 60);
            CHECK(bm.patch.node(two)->link.knobs[0] != was2 && bm.patch.node(one)->link.knobs[0] == was1);
            CHECK(be->patchChosen() == 2);
        }
        { // a cable dragged over a socket: it swells, and settles back when the cable is let go
            Model &bm = bp->model();
            bm.patch = Patch();
            const unsigned one = bm.addNode(nSoundA, -1, 0, 0), two = bm.addNode(nOutput, -1, 500, 120);
            patchPicture(*be, nullptr, 1500, 900);
            const POINT from = be->socketPoint(one, 0, true), to = be->socketPoint(two, 0, false);
            be->patchDown(from.x, from.y, false, false);
            be->patchMove(to.x, to.y, false);
            be->aimCable();
            for (int i = 0; i < 40; i++) be->growTick();
            CHECK(be->grownBy(two, 0, false) == 1.f && !be->growTick());
            be->patchUp(to.x, to.y);
            be->aimCable();
            for (int i = 0; i < 40; i++) be->growTick();
            CHECK(be->grownBy(two, 0, false) == 0 && bm.patch.cables.size() == 1);
        }
        { // the capture keeps what is played, and only that; a part of it can be picked and taken
            Model &bm = bp->model();
            bm.patch = Patch();
            bm.prepare(48000);
            bm.capClear();
            Sound s;
            s.rate = 48000;
            s.ch.assign(1, std::vector<float>(48000, 0.5f));
            bm.put(kA, s, "one");
            std::vector<float> l(48000, 0.25f), r(48000, 0.25f); // the track's own sound, which is not kept
            bm.process(l.data(), r.data(), l.data(), r.data(), 4800);
            CHECK(bm.capTotal() == 0);
            bm.audition(kA);
            std::fill(l.begin(), l.end(), 0.f), std::fill(r.begin(), r.end(), 0.f);
            bm.process(nullptr, nullptr, l.data(), r.data(), 24000);
            bm.silence();
            CHECK(bm.capTotal() == 24000);
            const Sound kept = bm.capCut(0, 24000);
            CHECK(kept.frames() == 24000 && std::fabs(kept.ch[0][12000] - l[12000]) < 1e-6f);
            be->lookAs();
            patchPicture(*be, nullptr, 1500, 900);
            POINT a = {}, b = {};
            CHECK(be->capturePoint(0.25f, a) && be->capturePoint(0.75f, b));
            be->patchDown(a.x, a.y, false, false);
            be->patchMove(b.x, b.y, false);
            be->patchUp(b.x, b.y);
            CHECK(std::fabs(be->capturePicked() - 0.25) < 0.01);
            CHECK(be->captureTake() && bm.sound(kCap) && std::fabs(bm.sound(kCap)->seconds() - 0.25) < 0.01);
            bm.audition(kCap); // playing a piece of it does not record it again
            bm.process(nullptr, nullptr, l.data(), r.data(), 4800);
            CHECK(bm.capTotal() == 24000);
            bm.silence();
            bm.capPaused = true;
            bm.audition(kA);
            bm.process(nullptr, nullptr, l.data(), r.data(), 4800);
            CHECK(bm.capTotal() == 24000);
            bm.capPaused = false;
            bm.silence();
        }
        bp->model().working = 7; // a long render counts its seconds on its own module
        be->countRender(1000);
        CHECK(be->renderingText(7) == L"rendering...");
        be->countRender(46000);
        CHECK(be->renderingText(7) == L"rendering... 45 s" && be->renderingText(8) == L"rendering...");
        be->countRender(66000);
        CHECK(be->renderingText(7) == L"rendering... 1 min 05 s");
        bp->model().working = 0;
        be->countRender(67000);
        CHECK(be->renderingText(7) == L"rendering...");
        be->release();
        bp->release();
    }

    { // every scheme draws both views in its own background; the one picked before is put back
        Plugin *tp = new Plugin();
        tp->initialize(nullptr);
        Editor *te = new Editor(tp->model(), *tp); te->lookAs(); // not what this computer has hidden
        const int before = theme::current();
        for (int i = 0; i < theme::kCount; i++) {
            te->setTheme(i);
            const std::string file = "theme" + std::to_string(i) + ".bmp";
            picture(*te, file.c_str());
            unsigned char px[3] = {};
            if (FILE *f = fopen(file.c_str(), "rb")) {
                fseek(f, -(long)(kWidth * 4), SEEK_END); // the start of the last row, which is bare background
                if (fread(px, 1, 3, f) != 3) failures++;
                fclose(f);
            }
            const COLORREF want = theme::ref(theme::bg);
            if (px[2] != GetRValue(want) || px[1] != GetGValue(want) || px[0] != GetBValue(want) || theme::saved() != i)
                failures++, printf("FAIL theme %d\n", i);
            remove(file.c_str());
        }
        te->setTheme(before);
        te->release();
        tp->release();
    }
    printf(failures ? "%d failure(s)\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
