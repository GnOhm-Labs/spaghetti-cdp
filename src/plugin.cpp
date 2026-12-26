// Spaghetti CDP (first called CDP Render): the VST3 around the model.
#include <memory>

#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "base/source/fstreamer.h"

#include "editor.h"
#include "model.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace cdp;

namespace {

const int32 kStateVersion = 1;

// REAPER's own extension of VST3 (sdk/reaper_vst3_interfaces.h in github.com/justinfrankel/reaper-sdk)
class IReaperHostApplication : public FUnknown {
  public:
    virtual void *PLUGIN_API getReaperApi(const char *funcname) = 0;
    virtual void *PLUGIN_API getReaperParent(uint32 w) = 0; // 3: the project
    virtual void *PLUGIN_API reaperExtended(uint32 call, void *parm1, void *parm2, void *parm3) = 0;
};
const TUID kReaperHost = INLINE_UID(0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);

// Contents\Resources\cdp, beside the folder the plugin itself is in
std::wstring programFolder() {
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(thisModule(), path, MAX_PATH);
    std::wstring s = path;
    for (int i = 0; i < 2; i++) s = s.substr(0, s.find_last_of(L'\\'));
    return s + L"\\Resources\\cdp";
}
std::wstring helperProgram() {
    const std::wstring cdp = programFolder();
    return cdp.substr(0, cdp.find_last_of(L'\\')) + L"\\host\\cdp-vsthost.exe";
}

class Plugin : public SingleComponentEffect, public Host {
  public:
    Plugin() {
        model_.programs = programFolder();
        model_.host = helperProgram();
        processContextRequirements.needTempo();
    }

    static FUnknown *create(void *) { return (IAudioProcessor *)new Plugin(); }

    std::string hostName() override { return hostName_; }

    tresult PLUGIN_API initialize(FUnknown *context) override {
        tresult result = SingleComponentEffect::initialize(context);
        if (result != kResultOk) return result;
        if (context && context->queryInterface(kReaperHost, (void **)&reaper_) != kResultOk) reaper_ = nullptr;
        Vst::IHostApplication *app = nullptr;
        if (context && context->queryInterface(Vst::IHostApplication::iid, (void **)&app) == kResultOk && app) {
            Vst::String128 name = {};
            if (app->getName(name) == kResultOk) hostName_ = report::utf8((const wchar_t *)name);
            app->release();
        }
        addAudioInput(STR16("Input"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
        addEventInput(STR16("MIDI In"), 16);
        parameters.addParameter(STR16("Level"), nullptr, 0, 0.8 / 1.5, ParameterInfo::kCanAutomate, kLevel);
        parameters.addParameter(STR16("Loop"), nullptr, 1, 0, ParameterInfo::kCanAutomate, kLoop);
        parameters.addParameter(STR16("Attack"), nullptr, 0, std::sqrt(0.005 / 2), ParameterInfo::kCanAutomate, kAttack);
        parameters.addParameter(STR16("Release"), nullptr, 0, std::sqrt(0.15 / 4), ParameterInfo::kCanAutomate, kRelease);
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override {
        model_.stopRender();
        if (reaper_) reaper_->release(), reaper_ = nullptr;
        return SingleComponentEffect::terminate();
    }

    IPlugView *PLUGIN_API createView(FIDString name) override {
        return name && strcmp(name, ViewType::kEditor) == 0 ? new Editor(model_, *this) : nullptr;
    }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement *inputs, int32 numIns, SpeakerArrangement *outputs,
                                          int32 numOuts) override {
        if (numIns != 1 || numOuts != 1 || inputs[0] != SpeakerArr::kStereo || outputs[0] != SpeakerArr::kStereo)
            return kResultFalse;
        return SingleComponentEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API setupProcessing(ProcessSetup &setup) override {
        model_.prepare(setup.sampleRate);
        return SingleComponentEffect::setupProcessing(setup);
    }

    tresult PLUGIN_API setActive(TBool state) override {
        if (!state) model_.silence();
        return SingleComponentEffect::setActive(state);
    }

    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }

    tresult PLUGIN_API process(ProcessData &data) override {
        if (data.processContext && (data.processContext->state & ProcessContext::kTempoValid))
            model_.setTempo(data.processContext->tempo);
        if (IParameterChanges *changes = data.inputParameterChanges) {
            for (int32 i = 0; i < changes->getParameterCount(); i++) {
                IParamValueQueue *q = changes->getParameterData(i);
                if (!q || q->getPointCount() <= 0) continue;
                int32 offset;
                ParamValue v;
                if (q->getPoint(q->getPointCount() - 1, offset, v) == kResultOk) apply(q->getParameterId(), v);
            }
        }
        if (data.numOutputs < 1 || data.outputs[0].numChannels < 2 || data.symbolicSampleSize != kSample32) {
            return kResultOk;
        }
        float *left = data.outputs[0].channelBuffers32[0], *right = data.outputs[0].channelBuffers32[1];
        if (!left || !right) return kResultOk;
        const float *inL = nullptr, *inR = nullptr;
        if (data.numInputs > 0 && data.inputs[0].numChannels > 0 && data.inputs[0].channelBuffers32) {
            inL = data.inputs[0].channelBuffers32[0];
            if (data.inputs[0].numChannels > 1) inR = data.inputs[0].channelBuffers32[1];
        }

        // play up to each note, so that it lands on its own sample
        int32 done = 0;
        auto upTo = [&](int32 at) {
            model_.process(inL ? inL + done : nullptr, inR ? inR + done : nullptr, left + done, right + done, at - done);
            done = at;
        };
        IEventList *events = data.inputEvents;
        const int32 count = events ? events->getEventCount() : 0;
        for (int32 i = 0; i < count; i++) {
            Event e;
            if (events->getEvent(i, e) != kResultOk) continue;
            if (e.type != Event::kNoteOnEvent && e.type != Event::kNoteOffEvent) continue;
            upTo(e.sampleOffset < done ? done : e.sampleOffset > data.numSamples ? data.numSamples : e.sampleOffset);
            if (e.type == Event::kNoteOnEvent && e.noteOn.velocity > 0) model_.noteOn(e.noteOn.pitch, e.noteOn.velocity);
            else model_.noteOff(e.type == Event::kNoteOnEvent ? e.noteOn.pitch : e.noteOff.pitch);
        }
        upTo(data.numSamples);
        data.outputs[0].silenceFlags = 0;
        return kResultOk;
    }

    // saved with the project: the settings, every knob and the three sounds
    tresult PLUGIN_API getState(IBStream *state) override {
        IBStreamer s(state, kLittleEndian);
        model_.pollEditors(); // what an open plugin window holds goes in too
        s.writeInt32(kStateVersion);
        for (int id = 0; id < kSettings; id++) s.writeFloat((float)getParamNormalized(id));
        for (const Link &l : model_.links) model_.stash(l);
        model_.stash(model_.link()); // the one being edited has the last word
        writeText(s, model_.selected() >= 0 ? key(model_.selected()) : std::string());
        s.writeInt32((int32)procs().size());
        for (size_t i = 0; i < procs().size(); i++) {
            writeText(s, key((int)i));
            s.writeInt32((int32)model_.knobs[i].size());
            for (float v : model_.knobs[i]) s.writeFloat(v);
        }
        for (int slot = 0; slot < kSlots; slot++) {
            auto sound = model_.whole(slot); // A and B go in uncut, their cuts at the end
            s.writeInt32(sound ? (int32)sound->ch.size() : 0);
            if (!sound) continue;
            writeText(s, model_.label(slot));
            s.writeInt32(sound->rate);
            s.writeInt32((int32)sound->frames());
            for (auto &ch : sound->ch) s.writeRaw(ch.data(), (TSize)(ch.size() * sizeof(float)));
        }
        // the envelopes come last: a project saved before them simply ends here
        int32 drawn = 0;
        for (auto &proc : model_.curves)
            for (auto &c : proc) drawn += !c.empty();
        s.writeInt32(drawn);
        for (size_t i = 0; i < model_.curves.size(); i++)
            for (size_t k = 0; k < model_.curves[i].size(); k++) {
                const Curve &c = model_.curves[i][k];
                if (c.empty()) continue;
                writeText(s, key((int)i));
                s.writeInt32((int32)k);
                writeCurve(s, c);
            }
        // and after those the chain, which projects from before it do not have either
        s.writeInt32(model_.current);
        for (const Link &l : model_.links) {
            writeText(s, l.proc >= 0 ? key(l.proc) : std::string());
            s.writeInt32(l.bypass);
            s.writeInt32((int32)l.knobs.size());
            for (float v : l.knobs) s.writeFloat(v);
            int32 lines = 0;
            for (const Curve &c : l.curves) lines += !c.empty();
            s.writeInt32(lines);
            for (size_t k = 0; k < l.curves.size(); k++)
                if (!l.curves[k].empty()) s.writeInt32((int32)k), writeCurve(s, l.curves[k]);
        }
        // the routing
        s.writeInt32(model_.parallel);
        s.writeFloat(model_.mix);
        for (const Link &l : model_.links) s.writeInt32(l.fromBelow);
        // and the patch, as its own text
        const std::string patch = writePatch(model_.patch);
        s.writeInt32((int32)patch.size());
        s.writeRaw(patch.data(), (TSize)patch.size());
        for (int slot : {kA, kB}) s.writeFloat(model_.cutFrom(slot)), s.writeFloat(model_.cutTo(slot));
        writeText(s, narrow(model_.folder).size() <= 1000 ? narrow(model_.folder) : std::string());
        for (const Link &l : model_.links) { // the plugins in the chain
            writeText(s, l.vst.file), writeText(s, l.vst.cid), writeText(s, l.vst.name);
            const bool fits = l.vst.state.size() <= vst::kMostState;
            s.writeInt32(fits ? (int32)l.vst.state.size() : 0);
            if (fits && !l.vst.state.empty()) s.writeRaw(l.vst.state.data(), (TSize)l.vst.state.size());
        }
        for (const Link &l : model_.links) { // the settings picked out of them, as knobs
            const size_t n = l.knobs.size() >= 2 ? std::min(l.vst.knobs.size(), l.knobs.size() - 2) : 0;
            s.writeInt32((int32)n);
            for (size_t i = 0; i < n; i++) {
                s.writeInt32((int32)l.vst.knobs[i].id);
                writeText(s, l.vst.knobs[i].name);
                s.writeFloat(l.vst.knobs[i].def);
                s.writeFloat(l.knobs[i + 2]);
                const bool drawn = i + 2 < l.curves.size() && l.curves[i + 2].size() >= 2;
                s.writeInt32(drawn);
                if (drawn) writeCurve(s, l.curves[i + 2]);
            }
        }
        return kResultOk;
    }

    tresult PLUGIN_API setState(IBStream *state) override {
        IBStreamer s(state, kLittleEndian);
        int32 version = 0, count = 0;
        if (!s.readInt32(version) || version != kStateVersion) return kResultFalse;
        for (int id = 0; id < kSettings; id++) {
            float v = 0;
            if (!s.readFloat(v) || !(v >= 0 && v <= 1)) return kResultFalse;
            setParamNormalized(id, v);
        }
        std::string chosen, name;
        if (!readText(s, chosen) || !s.readInt32(count) || count < 0 || count > 1000) return kResultFalse;
        // by name, so that a later version can add processes
        for (int32 i = 0; i < count; i++) {
            int32 n = 0;
            if (!readText(s, name) || !s.readInt32(n) || n < 0 || n > 64) return kResultFalse;
            const int at = find(name);
            for (int32 k = 0; k < n; k++) {
                float v = 0;
                if (!s.readFloat(v)) return kResultFalse;
                if (at >= 0 && k < (int32)model_.knobs[at].size() && v >= 0 && v <= 1) model_.knobs[at][k] = v;
            }
        }
        for (int slot = 0; slot < kSlots; slot++) {
            int32 channels = 0, rate = 0, frames = 0;
            if (!s.readInt32(channels) || channels < 0 || channels > 2) return kResultFalse;
            Sound sound;
            name.clear();
            if (channels) {
                if (!readText(s, name) || !s.readInt32(rate) || !s.readInt32(frames)) return kResultFalse;
                if (rate < 1000 || rate > 768000 || frames <= 0 || frames > kMaxSeconds * rate) return kResultFalse;
                sound.rate = rate;
                sound.ch.assign(channels, std::vector<float>(frames));
                const TSize bytes = (TSize)(frames * sizeof(float));
                for (auto &ch : sound.ch)
                    if (s.readRaw(ch.data(), bytes) != bytes) return kResultFalse;
            }
            model_.put(slot, std::move(sound), name);
        }
        for (auto &proc : model_.curves)
            for (auto &c : proc) c.clear();
        int32 drawn = 0;
        if (s.readInt32(drawn)) {
            if (drawn < 0 || drawn > 4000) return kResultFalse;
            for (int32 i = 0; i < drawn; i++) {
                int32 knob = 0;
                Curve c;
                if (!readText(s, name) || !s.readInt32(knob) || !readCurve(s, c)) return kResultFalse;
                const int at = find(name);
                if (at >= 0 && knob >= 0 && knob < (int32)model_.curves[at].size()) model_.curves[at][knob] = std::move(c);
            }
        }
        model_.closeEditors();
        model_.forget();
        model_.folder.clear();
        model_.patch = Patch();
        model_.restored = true;
        int32 current = 0;
        if (s.readInt32(current)) {
            if (current < 0 || current >= kLinks) return kResultFalse;
            for (int i = 0; i < kLinks; i++) {
                int32 bypass = 0, n = 0, lines = 0;
                if (!readText(s, name) || !s.readInt32(bypass) || !s.readInt32(n) || n < 0 || n > 64) return kResultFalse;
                const int at = find(name);
                model_.fill(i, at);
                Link &l = model_.links[i];
                l.bypass = bypass != 0;
                for (int32 k = 0; k < n; k++) {
                    float v = 0;
                    if (!s.readFloat(v)) return kResultFalse;
                    if (k < (int32)l.knobs.size() && v >= 0 && v <= 1) l.knobs[k] = v;
                }
                for (Curve &c : l.curves) c.clear();
                if (!s.readInt32(lines) || lines < 0 || lines > 64) return kResultFalse;
                for (int32 j = 0; j < lines; j++) {
                    int32 knob = 0;
                    Curve c;
                    if (!s.readInt32(knob) || !readCurve(s, c)) return kResultFalse;
                    if (knob >= 0 && knob < (int32)l.curves.size()) l.curves[knob] = std::move(c);
                }
            }
            model_.current = current;
            int32 split = 0, below = 0;
            float mix = 0.5f;
            if (s.readInt32(split)) { // projects from before parallel end here
                if (!s.readFloat(mix) || !(mix >= 0 && mix <= 1)) return kResultFalse;
                model_.parallel = split != 0;
                model_.mix = mix;
                for (Link &l : model_.links) {
                    if (!s.readInt32(below)) return kResultFalse;
                    l.fromBelow = below != 0;
                }
            }
            int32 bytes = 0;
            model_.patch = Patch();
            if (s.readInt32(bytes)) { // projects from before the patch end here
                if (bytes < 0 || bytes > 64000000) return kResultFalse;
                std::string text((size_t)bytes, 0);
                if (bytes && s.readRaw(&text[0], bytes) != bytes) return kResultFalse;
                if (bytes && !readPatch(text, model_.patch, [this] { return model_.freshId(); })) return kResultFalse;
                for (int slot : {kA, kB}) { // projects from before the cuts end here
                    float from = 0, to = 1;
                    if (!s.readFloat(from) || !s.readFloat(to)) break;
                    if (from >= 0 && from <= to && to <= 1) model_.setCut(slot, from, to);
                }
                std::string folder; // projects from before the folder end here; network places are not taken
                if (readText(s, folder) && folder.compare(0, 2, "\\\\") != 0 && folder.compare(0, 2, "//") != 0)
                    model_.folder = ::wide(folder);
                for (Link &l : model_.links) { // and projects from before the plugins end here
                    cdp::VstRef v;
                    int32 bytes = 0;
                    if (!readText(s, v.file) || !readText(s, v.cid) || !readText(s, v.name) || !s.readInt32(bytes) || bytes < 0 ||
                        bytes > (int32)vst::kMostState)
                        break;
                    v.state.assign(bytes, 0);
                    if (bytes && s.readRaw(&v.state[0], bytes) != bytes) break;
                    l.vst = std::move(v);
                }
                for (Link &l : model_.links) {
                    int32 n = 0;
                    if (!s.readInt32(n) || n < 0 || n > (int32)kMostVstKnobs) break;
                    for (int32 i = 0; i < n; i++) {
                        int32 id = 0;
                        std::string name;
                        float def = 0, v = 0;
                        int32 drawn = 0;
                        Curve c;
                        if (!s.readInt32(id) || !readText(s, name) || !s.readFloat(def) || !s.readFloat(v) || !s.readInt32(drawn) ||
                            (drawn && !readCurve(s, c)) || !(def >= 0 && def <= 1 && v >= 0 && v <= 1))
                            break;
                        if (addVstKnob(l, (uint32_t)id, name, v)) l.vst.knobs.back().def = def, l.curves.back() = c;
                    }
                }
            }
        } else if (find(chosen) >= 0) { // a project from before the chain: its one process
            model_.fill(0, find(chosen));
        }
        model_.changed++;
        return kResultOk;
    }

    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue v) override {
        apply(id, v);
        return SingleComponentEffect::setParamNormalized(id, v);
    }

    // Host, for the window
    void settingChanged(int id, float v) override {
        beginEdit(id);
        setParamNormalized(id, v);
        performEdit(id, v);
        endEdit(id);
    }
    void dirty() override { setDirty(true); }
    // the media folder of the project this copy of the plugin is in, once that project has been saved
    std::wstring projectFolder() override {
        if (!reaper_) return L"";
        auto projects = (void *(*)(int, char *, int))reaper_->getReaperApi("EnumProjects");
        auto media = (void (*)(void *, char *, int))reaper_->getReaperApi("GetProjectPathEx");
        void *mine = reaper_->getReaperParent(3);
        if (!projects || !media || !mine) return L"";
        char file[2048];
        for (int i = 0; i < 200; i++) {
            file[0] = 0;
            void *p = projects(i, file, (int)sizeof(file));
            if (!p) break;
            if (p != mine) continue;
            if (!file[0]) return L""; // never saved: it has no folder of its own yet
            char path[2048] = "";
            media(mine, path, (int)sizeof(path));
            return ::wide(path);
        }
        return L"";
    }

    bool inReaper() override { return reaper_ != nullptr; }
    // read through a take's audio accessor: any format REAPER plays, cut and stretched as the item is
    bool selectedItem(Sound &out, std::string &name, std::string &why) override {
        auto api = [this](const char *f) { return reaper_ ? reaper_->getReaperApi(f) : nullptr; };
        auto item = (void *(*)(void *, int))api("GetSelectedMediaItem");
        auto take = (void *(*)(void *))api("GetActiveTake");
        auto midi = (bool (*)(void *))api("TakeIsMIDI");
        auto value = (double (*)(void *, const char *))api("GetMediaItemInfo_Value");
        auto source = (void *(*)(void *))api("GetMediaItemTake_Source");
        auto sourceRate = (int (*)(void *))api("GetMediaSourceSampleRate");
        auto channels = (int (*)(void *))api("GetMediaSourceNumChannels");
        auto title = (const char *(*)(void *))api("GetTakeName");
        auto open = (void *(*)(void *))api("CreateTakeAudioAccessor");
        auto read = (int (*)(void *, int, int, double, int, double *))api("GetAudioAccessorSamples");
        auto close = (void (*)(void *))api("DestroyAudioAccessor");
        auto fail = [&why](const char *text) {
            why = text;
            return false;
        };
        if (!item || !take || !midi || !value || !source || !sourceRate || !channels || !title || !open || !read || !close)
            return fail("This REAPER cannot hand over its selected item.");
        void *it = item(nullptr, 0); // the first of those selected, in the project on screen
        if (!it) return fail("No item is selected in REAPER's arrange view.");
        void *tk = take(it);
        if (!tk) return fail("The selected item is empty.");
        if (midi(tk)) return fail("The selected item is MIDI: glue or render it to audio first.");
        void *src = source(tk);
        if (!src) return fail("The selected item has no sound.");
        const double length = value(it, "D_LENGTH");
        if (!(length > 0)) return fail("The selected item has no length.");
        if (length > kMaxSeconds) return fail("The selected item is longer than 10 minutes.");
        int rate = sourceRate(src);
        if (rate < 8000 || rate > 768000) rate = 44100;
        const int ch = std::max(1, std::min(2, channels(src)));
        const size_t frames = (size_t)(length * rate + 0.5);
        if (!frames) return fail("The selected item has no length.");
        void *a = open(tk);
        if (!a) return fail("REAPER could not open the item's sound.");
        out.rate = rate;
        out.ch.assign(ch, std::vector<float>(frames));
        const int kChunk = 16384;
        std::vector<double> buf((size_t)kChunk * ch);
        bool ok = true;
        for (size_t at = 0; ok && at < frames; at += kChunk) {
            const int n = (int)std::min<size_t>(kChunk, frames - at);
            std::fill(buf.begin(), buf.end(), 0.0); // silent stretches may be left untouched
            ok = read(a, rate, ch, (double)at / rate, n, buf.data()) >= 0;
            for (int i = 0; ok && i < n; i++)
                for (int c = 0; c < ch; c++) out.ch[c][at + i] = (float)buf[(size_t)i * ch + c];
        }
        close(a);
        if (!ok) return fail("REAPER could not read the item's sound.");
        // the take's name, without what a file name cannot hold and without its old ending
        const char *t = title(tk);
        std::string n = t ? t : "";
        const size_t dot = n.find_last_of('.');
        if (dot != std::string::npos && dot + 6 > n.size()) n.resize(dot);
        for (char &c : n)
            if ((unsigned char)c < 32 || strchr("\\/:*?\"<>|", c)) c = '_';
        name = (n.empty() ? std::string("item") : n) + ".wav";
        return true;
    }

    // for the test
    Model &model() { return model_; }

  private:
    void apply(ParamID id, ParamValue n) {
        const float v = (float)n;
        if (id == kLevel) model_.level = v * 1.5f;
        else if (id == kLoop) model_.loop = v > 0.5f;
        else if (id == kAttack) model_.attack = v * v * 2;
        else if (id == kRelease) model_.release = v * v * 4;
        else return;
        model_.changed++;
    }

    static std::string key(int i) { return std::string(procs()[i].group) + "/" + procs()[i].name; }
    static int find(const std::string &k) {
        for (size_t i = 0; i < procs().size(); i++)
            if (key((int)i) == k) return (int)i;
        return -1;
    }
    static void writeText(IBStreamer &s, const std::string &t) {
        s.writeInt32((int32)t.size());
        s.writeRaw(t.data(), (TSize)t.size());
    }
    static const int32 kBentCurve = 0x10000;
    static void writeCurve(IBStreamer &s, const Curve &c) {
        bool bends = false;
        for (const Point &p : c) bends = bends || p.bend != 0;
        s.writeInt32((int32)c.size() | (bends ? kBentCurve : 0));
        for (const Point &p : c) {
            s.writeFloat(p.t), s.writeFloat(p.v);
            if (bends) s.writeFloat(p.bend);
        }
    }
    static bool readCurve(IBStreamer &s, Curve &c) {
        int32 n = 0;
        if (!s.readInt32(n)) return false;
        const bool bends = n >= 0 && (n & kBentCurve);
        if (bends) n &= ~kBentCurve;
        if (n < 2 || n > 1000) return false;
        c.resize((size_t)n);
        float last = 0;
        for (Point &p : c) {
            if (!s.readFloat(p.t) || !s.readFloat(p.v) || !(p.t >= last && p.t <= 1 && p.v >= 0 && p.v <= 1)) return false;
            last = p.t;
            if (bends && (!s.readFloat(p.bend) || !(std::fabs(p.bend) <= kMostBend))) return false;
        }
        return true;
    }
    static bool readText(IBStreamer &s, std::string &t) {
        int32 n = 0;
        if (!s.readInt32(n) || n < 0 || n > 1000) return false;
        t.assign(n, 0);
        return n == 0 || s.readRaw(&t[0], n) == n;
    }

    Model model_;
    IReaperHostApplication *reaper_ = nullptr;
    std::string hostName_;
};

const FUID kUID(0x7A2D9C11, 0x3E5B4A08, 0x91C4D67F, 0x2B8E50A3);

} // namespace

BEGIN_FACTORY_DEF("Unofficial", "", "")

DEF_CLASS2(INLINE_UID_FROM_FUID(kUID), PClassInfo::kManyInstances, kVstAudioEffectClass, "Spaghetti CDP", 0,
           "Fx|Sampler", SPAGHETTI_VERSION, kVstVersionString, Plugin::create)

END_FACTORY
