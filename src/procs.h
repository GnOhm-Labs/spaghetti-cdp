// The processes CDP.sc offers, as a table. Ranges start from CDP.sc's controls and are
// narrowed or corrected where the CDP program's own usage text says otherwise.
#pragma once

#include <string>
#include <vector>

namespace cdp {

enum Scale {
    Lin,  // a number
    Exp,  // a number, on a logarithmic knob
    Int,  // a whole number
    Time, // a fraction of the input's length, handed to CDP in seconds
    Peak, // a fraction of the input's loudest sample
    Choice, // one of a list of names
};

struct Param {
    const char *name;
    const char *flag; // "" for a plain argument
    double low, high, def;
    Scale scale;
    std::vector<const char *> choices = {}; // Choice only
    bool extra = false; // one of CDP's optional settings (extras.h)
    const char *to = nullptr; // the program call it belongs to, where that is not plain (extras.h)
};

enum Kind {
    Wave,     // mono programs: each channel on its own
    Whole,    // tries the whole file first, then each channel
    Spectral, // analyse, process, resynthesise
    Cross,    // two sounds, both analysed
    Texture,  // many events made from A (and B), following a list of notes
    Pair,     // two sounds, time domain
    Make,     // no input
    Spread,   // mono in, many channels out
    Hosted,   // not CDP: a VST3 effect, run by the helper program (vst.h)
    Table,    // waves cut from the sound by CDP, played by our own oscillator (wavetable.h)
    TableTwo, // the same, with a wave from each of two sounds
    Steps,    // the same, a wave for each step of a sequence
};

struct Proc {
    const char *group, *name;
    const char *program, *sub, *mode; // mode "" where the program has none
    Kind kind;
    std::vector<Param> params;
    const char *cmd = nullptr, *data = nullptr; // a command template and its data file (more.h)
    unsigned long long varies = 0;              // a bit for each knob CDP can move over time (varies.h)
};

// CDP's TEXTURE functions. Their parameters are listed in the order the program takes
// them; the runner writes the note list from the first few and fills in the fixed ones.
} // namespace cdp
#include "more.h"
#include "varies.h"
#include "extras.h"
namespace cdp {

inline void addTextures(std::vector<Proc> &all) {
    auto pick = [](const char *name, std::vector<const char *> c, int def, const char *flag = "") {
        return Param{name, flag, 0, (double)c.size() - 1, (double)def, Choice, c};
    };
    const std::vector<const char *> shapes = {"rise", "fall", "arch", "zigzag", "triad", "leaps"};
    const std::vector<const char *> rhythms = {"even", "swing", "gallop", "tresillo", "speed up", "slow down"};

    enum { Simple, Grouped, Decorated, Ornate, Motifs, Timed, TGrouped, TMotifs };
    const char *names[] = {"Simple", "Grouped", "Decorated", "Ornate", "Motifs", "Timed", "Timed groups", "Timed motifs"};
    const char *subs[] = {"simple", "grouped", "decorated", "ornate", "motifs", "timed", "tgrouped", "tmotifs"};
    for (int t = 0; t <= TMotifs; t++) {
        const bool line = t == Decorated || t == Ornate, rhythm = t >= Timed;
        const bool groups = t == Grouped || t == Decorated || t == TGrouped;
        const bool motif = t == Ornate || t == Motifs || t == TMotifs;
        std::vector<Param> p;
        p.push_back(pick("harmony", {"free", "major", "minor", "pentatonic", "whole tone", "chromatic", "maj chord", "min chord", "fifths"}, 3));
        p.push_back(pick("root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0));
        if (line) p.push_back(pick("line", shapes, 2));
        if (rhythm) p.push_back(pick("rhythm", rhythms, 0));
        if (motif) p.push_back(pick(t == Ornate ? "ornament" : "motif", shapes, t == Ornate ? 3 : 0));
        if (line) p.push_back(pick("placement", {"on", "before", "after"}, 0));
        p.push_back({"length s", "", 1, 60, 8, Lin});
        if (line || rhythm) p.push_back({"every s", "", 0.05, 8, 0.5, Exp});
        else {
            p.push_back({"packing s", "", 0.03, 4, t == Simple ? 0.2 : 1, Exp});
            p.push_back({"scatter", "", 0, 10, 0, Lin});
        }
        p.push_back({"gain low", "", 1, 127, 40, Int});
        p.push_back({"gain high", "", 1, 127, 80, Int});
        if (!(t == Motifs || t == TMotifs)) { // motifs take their lengths from the shape
            p.push_back({"dur low", "", 0.02, 8, 0.1, Exp});
            p.push_back({"dur high", "", 0.02, 8, 0.8, Exp});
        }
        if (!line) {
            p.push_back({"note low", "", 24, 96, 48, Int});
            p.push_back({"note high", "", 24, 96, 72, Int});
        }
        if (groups || motif) {
            p.push_back({"space", "", 0, 5, 1, Int});
            p.push_back({"space range", "", 0, 1, 0.5, Lin});
            p.push_back({"amp change", "", 0, 64, 0, Lin});
            p.push_back({"contour", "", 0, 6, 0, Int});
        }
        if (groups) {
            p.push_back({"size low", "", 1, 24, 3, Int});
            p.push_back({"size high", "", 1, 24, 6, Int});
            p.push_back({"gap ms low", "", 10, 500, 60, Exp});
            p.push_back({"gap ms high", "", 10, 500, 150, Exp});
            p.push_back({"range low", "", 1, 36, 2, Int});
            p.push_back({"range high", "", 1, 36, 7, Int});
        }
        if (motif) {
            p.push_back({"stretch low", "", 0.1, 8, 0.5, Exp});
            p.push_back({"stretch high", "", 0.1, 8, 1, Exp});
        }
        if (t == Decorated) p.push_back(pick("centring", {"centre", "above", "below", "c+a", "c+b", "a+b", "all"}, 0));
        p.push_back({"spread", "-s", 0, 1, 1, Lin});
        p.push_back(pick("whole sound", {"off", "on"}, 0, "-w"));
        all.push_back({"Texture", names[t], "texture", subs[t], "", Texture, p});
    }
}

inline const std::vector<Proc> &procs() {
    static const std::vector<Proc> all = [] {
        std::vector<Proc> list = {
        {"Waveset", "Repeat", "distort", "repeat", "", Wave, {{"repeats", "", 2, 32, 4, Int}, {"group", "-c", 1, 250, 20, Int}}},
        {"Waveset", "Repeat no stretch", "distort", "repeat2", "", Wave, {{"repeats", "", 2, 32, 4, Int}, {"group", "-c", 1, 100, 4, Int}}},
        {"Waveset", "Repeat below Hz", "distort", "replim", "", Wave, {{"repeats", "", 2, 16, 4, Int}, {"group", "-c", 1, 100, 10, Int}, {"below Hz", "-f", 440, 8000, 1000, Exp}}},
        {"Waveset", "Delete 1 in N", "distort", "delete", "1", Wave, {{"cycles", "", 2, 100, 4, Int}}},
        {"Waveset", "Keep strongest", "distort", "delete", "2", Wave, {{"cycles", "", 2, 32, 4, Int}}},
        {"Waveset", "Delete weakest", "distort", "delete", "3", Wave, {{"cycles", "", 2, 100, 4, Int}}},
        {"Waveset", "Omit", "distort", "omit", "", Wave, {{"omit", "", 1, 15, 3, Int}, {"of every", "", 2, 16, 6, Int}}},
        {"Waveset", "Divide", "distort", "divide", "", Wave, {{"divider", "", 2, 16, 2, Int}}},
        {"Waveset", "Multiply", "distort", "multiply", "", Wave, {{"multiplier", "", 2, 16, 2, Int}}},
        {"Waveset", "Fractal", "distort", "fractal", "", Wave, {{"scaling", "", 2, 1000, 20, Int}, {"loudness", "", 0.1, 1, 0.5, Lin}}},
        {"Waveset", "Telescope", "distort", "telescope", "", Wave, {{"group", "", 2, 100, 4, Int}}},
        {"Waveset", "Average", "distort", "average", "", Wave, {{"cycles", "", 2, 100, 12, Int}}},
        {"Waveset", "Replace", "distort", "replace", "", Wave, {{"cycles", "", 2, 32, 8, Int}}},
        {"Waveset", "Reverse", "distort", "reverse", "", Wave, {{"cycles", "", 1, 500, 20, Int}}},
        {"Waveset", "Interpolate", "distort", "interpolate", "", Wave, {{"repeats", "", 2, 32, 4, Int}}},
        {"Waveset", "Pitch warp", "distort", "pitch", "", Wave, {{"octaves", "", 0.1, 8, 1, Lin}}},
        {"Waveset", "Highpass cycles", "distort", "filter", "1", Wave, {{"freq Hz", "", 10, 20000, 500, Exp}}},
        {"Waveset", "Lowpass cycles", "distort", "filter", "2", Wave, {{"freq Hz", "", 10, 20000, 2000, Exp}}},
        {"Waveset", "Envelope rise", "distort", "envel", "1", Wave, {{"cycles", "", 2, 100, 20, Int}, {"trough", "-t", 0, 1, 0.1, Lin}}},
        {"Waveset", "Envelope fall", "distort", "envel", "2", Wave, {{"cycles", "", 2, 100, 20, Int}, {"trough", "-t", 0, 1, 0.1, Lin}}},
        {"Waveset", "Envelope trough", "distort", "envel", "3", Wave, {{"cycles", "", 2, 100, 20, Int}, {"trough", "", 0, 1, 0.1, Lin}}},
        {"Waveset", "Overload noise", "distort", "overload", "1", Wave, {{"clip level", "", 0.05, 0.95, 0.4, Peak}, {"depth", "", 0, 1, 0.5, Lin}}},
        {"Waveset", "Overload tone", "distort", "overload", "2", Wave, {{"gate", "", 0.02, 0.95, 0.2, Peak}, {"depth", "", 0, 1, 0.8, Lin}, {"freq Hz", "", 20, 8000, 500, Exp}}},
        {"Waveset", "Square", "distort", "reform", "1", Wave, {}},
        {"Waveset", "Square by level", "distort", "reform", "2", Wave, {}},
        {"Waveset", "Sine", "distort", "reform", "7", Wave, {}},
        {"Waveset", "Exaggerate shape", "distort", "reform", "8", Wave, {{"amount", "", 0.01, 10, 2, Exp}}},
        {"Waveset", "Double frequency", "distmore", "double", "", Wave, {{"octaves", "", 1, 4, 1, Int}}},
        {"Waveset", "Repeat spliced", "distrep", "distrep", "1", Wave, {{"repeats", "", 2, 100, 4, Int}, {"cycles", "", 1, 100, 10, Int}}},
        {"Waveset", "Swap halves", "distshift", "distshift", "2", Wave, {{"group", "", 1, 100, 4, Int}}},
        {"Waveset", "Warp by sample", "distwarp", "distwarp", "1", Wave, {{"warp", "", 0.0001, 0.1, 0.001, Exp}}},
        {"Waveset", "Warp by waveset", "distwarp", "distwarp", "2", Wave, {{"warp", "", 0.0001, 0.1, 0.001, Exp}, {"wavesets", "", 1, 100, 4, Int}}},
        {"Waveset", "Clip level", "clip", "clip", "1", Wave, {{"level", "", 0.05, 0.95, 0.5, Peak}}},
        {"Waveset", "Clip fraction", "clip", "clip", "2", Wave, {{"fraction", "", 0.01, 1, 0.5, Lin}}},
        {"Waveset", "Power half-waves", "quirk", "quirk", "1", Wave, {{"power", "", 0.1, 10, 0.4, Exp}}},
        {"Waveset", "Power whole", "quirk", "quirk", "2", Wave, {{"power", "", 0.1, 10, 0.4, Exp}}},

        {"Extend", "Doublets", "extend", "doublets", "", Whole, {{"segment s", "", 0.01, 2, 0.15, Exp}, {"repeats", "", 2, 12, 3, Int}}},
        {"Extend", "Scramble", "extend", "scramble", "1", Whole, {{"min seg s", "", 0.06, 1, 0.08, Exp}, {"max seg s", "", 0.1, 4, 0.4, Exp}, {"length s", "", 1, 30, 6, Lin}}},
        {"Extend", "Shred", "modify", "radical", "2", Whole, {{"repeats", "", 1, 16, 4, Int}, {"chunk s", "", 0.02, 0.8, 0.1, Exp}}},
        {"Extend", "Loop", "extend", "loop", "2", Whole, {{"length s", "", 1, 50, 8, Lin}, {"start", "", 0, 0.9, 0.1, Time}, {"loop ms", "", 50, 1000, 200, Exp}, {"step ms", "-l", 0, 300, 30, Lin}, {"splice ms", "-w", 2, 40, 15, Lin}, {"scatter", "-s", 0, 1, 0.1, Lin}}},
        {"Extend", "Drunk walk", "extend", "drunk", "1", Whole, {{"length s", "", 1, 30, 8, Lin}, {"locus", "", 0, 1, 0.5, Time}, {"ambitus s", "", 0.01, 4, 0.5, Exp}, {"step s", "", 0.01, 2, 0.2, Exp}, {"clock s", "", 0.05, 2, 0.15, Exp}, {"splice ms", "-s", 5, 20, 15, Lin}, {"clock rand", "-c", 0, 1, 0.1, Lin}, {"overlap", "-o", 0, 0.99, 0.2, Lin}}},
        {"Extend", "Back to back", "extend", "baktobak", "", Whole, {{"join", "", 0.05, 0.95, 0.5, Time}, {"splice ms", "", 2, 100, 15, Lin}}},
        {"Extend", "Zigzag", "extend", "zigzag", "1", Whole, {{"from", "", 0, 0.9, 0.1, Time}, {"to", "", 0.1, 0.99, 0.9, Time}, {"length s", "", 1, 60, 8, Lin}, {"min zig s", "", 0.08, 2, 0.1, Exp}, {"splice ms", "-s", 2, 25, 15, Lin}, {"max zig s", "-m", 0.2, 5, 0.8, Exp}}},
        {"Extend", "Iterate for time", "extend", "iterate", "1", Whole, {{"length s", "", 1, 60, 8, Lin}, {"delay s", "-d", 0.01, 5, 0.4, Exp}, {"delay rand", "-r", 0, 1, 0.2, Lin}, {"pitch rand", "-p", 0, 12, 2, Lin}, {"amp cut", "-a", 0, 1, 0.2, Lin}}},
        {"Extend", "Iterate N times", "extend", "iterate", "2", Whole, {{"repeats", "", 2, 100, 8, Int}, {"delay s", "-d", 0.01, 5, 0.4, Exp}, {"delay rand", "-r", 0, 1, 0.2, Lin}, {"pitch rand", "-p", 0, 12, 2, Lin}, {"amp cut", "-a", 0, 1, 0.2, Lin}}},
        {"Extend", "Freeze for time", "extend", "freeze", "1", Whole, {{"length s", "", 1, 60, 8, Lin}, {"delay s", "", 0.01, 2, 0.1, Exp}, {"delay rand", "", 0, 1, 0.3, Lin}, {"pitch rand", "", 0, 12, 0.3, Lin}, {"amp cut", "", 0, 1, 0.1, Lin}, {"from", "", 0, 0.9, 0.3, Time}, {"to", "", 0.05, 0.99, 0.7, Time}, {"gain", "", 0.25, 2, 1, Lin}}},
        {"Extend", "Freeze N times", "extend", "freeze", "2", Whole, {{"repeats", "", 2, 100, 20, Int}, {"delay s", "", 0.01, 2, 0.1, Exp}, {"delay rand", "", 0, 1, 0.3, Lin}, {"pitch rand", "", 0, 12, 0.3, Lin}, {"amp cut", "", 0, 1, 0.1, Lin}, {"from", "", 0, 0.9, 0.3, Time}, {"to", "", 0.05, 0.99, 0.7, Time}, {"gain", "", 0.25, 2, 1, Lin}}},
        {"Extend", "Hover", "hover", "hover", "", Whole, {{"read Hz", "", 1, 100, 10, Exp}, {"location", "", 0, 0.99, 0.3, Time}, {"freq rand", "", 0, 1, 0.1, Lin}, {"place rand", "", 0, 1, 0.1, Lin}, {"splice ms", "", 0, 4, 1, Lin}, {"length s", "", 1, 60, 8, Lin}}},
        {"Extend", "Hover inverted", "hover2", "hover2", "", Whole, {{"read Hz", "", 1, 100, 10, Exp}, {"location", "", 0, 0.99, 0.3, Time}, {"freq rand", "", 0, 1, 0.1, Lin}, {"place rand", "", 0, 1, 0.1, Lin}, {"length s", "", 1, 60, 8, Lin}}},
        {"Extend", "Echo", "sfecho", "echo", "", Whole, {{"delay x len", "", 1, 4, 1, Time}, {"level", "", 0, 0.99, 0.6, Lin}, {"length s", "", 1, 60, 10, Lin}, {"time rand", "-r", 0, 1, 0, Lin}}},
        {"Extend", "Shrink from end", "shrink", "shrink", "1", Whole, {{"shrinkage", "", 0.1, 0.99, 0.8, Lin}, {"gap x len", "", 1, 3, 1.05, Time}, {"contract", "", 0.1, 1, 0.9, Lin}, {"length s", "", 1, 60, 6, Lin}, {"splice ms", "", 2, 50, 10, Lin}}},
        {"Extend", "Shrink to middle", "shrink", "shrink", "2", Whole, {{"shrinkage", "", 0.1, 0.99, 0.8, Lin}, {"gap x len", "", 1, 3, 1.05, Time}, {"contract", "", 0.1, 1, 0.9, Lin}, {"length s", "", 1, 60, 6, Lin}, {"splice ms", "", 2, 50, 10, Lin}}},
        {"Extend", "Shrink from start", "shrink", "shrink", "3", Whole, {{"shrinkage", "", 0.1, 0.99, 0.8, Lin}, {"gap x len", "", 1, 3, 1.05, Time}, {"contract", "", 0.1, 1, 0.9, Lin}, {"length s", "", 1, 60, 6, Lin}, {"splice ms", "", 2, 50, 10, Lin}}},
        {"Extend", "DVD wind", "dvdwind", "dvdwind", "", Whole, {{"contraction", "", 1.1, 10, 2, Exp}, {"clip ms", "", 10, 500, 60, Exp}}},
        {"Extend", "Speed", "modify", "speed", "2", Whole, {{"semitones", "", -36, 36, -12, Lin}}},
        {"Extend", "Grain timestretch", "modify", "brassage", "2", Whole, {{"velocity", "", 0.1, 4, 0.5, Exp}}},
        {"Extend", "Grain scramble", "modify", "brassage", "4", Whole, {{"grain ms", "", 15, 500, 60, Exp}}},
        {"Extend", "Granulate", "modify", "brassage", "5", Whole, {{"density", "", 0.1, 2, 0.5, Exp}}},
        {"Extend", "Tremolo", "envel", "tremolo", "1", Whole, {{"freq Hz", "", 0.1, 100, 6, Exp}, {"depth", "", 0, 1, 0.8, Lin}, {"gain", "", 0.1, 1, 1, Lin}}},
        {"Extend", "Low/high pass", "filter", "lohi", "1", Whole, {{"cut dB", "", -96, -12, -60, Lin}, {"pass Hz", "", 20, 16000, 800, Exp}, {"stop Hz", "", 20, 16000, 2000, Exp}}},
        {"Extend", "Band pass", "filter", "variable", "2", Whole, {{"acuity", "", 0.001, 1, 0.1, Exp}, {"gain", "", 0.01, 10, 1, Exp}, {"freq Hz", "", 20, 16000, 800, Exp}}},
        {"Extend", "Resonant lowpass", "filter", "variable", "3", Whole, {{"acuity", "", 0.001, 1, 0.2, Exp}, {"gain", "", 0.01, 10, 0.7, Exp}, {"freq Hz", "", 20, 16000, 1000, Exp}}},
        {"Extend", "Resonant highpass", "filter", "variable", "4", Whole, {{"acuity", "", 0.001, 1, 0.2, Exp}, {"gain", "", 0.01, 10, 0.7, Exp}, {"freq Hz", "", 20, 16000, 1000, Exp}}},

        {"Spectral", "Time stretch", "stretch", "time", "1", Spectral, {{"factor", "", 0.25, 32, 4, Exp}}},
        {"Spectral", "Blur", "blur", "blur", "", Spectral, {{"windows", "", 2, 400, 40, Int}}},
        {"Spectral", "Average bands", "blur", "avrg", "", Spectral, {{"channels", "", 3, 255, 15, Int}}},
        {"Spectral", "Chorus amps", "blur", "chorus", "1", Spectral, {{"amp spread", "", 1, 100, 10, Exp}}},
        {"Spectral", "Chorus freqs", "blur", "chorus", "2", Spectral, {{"freq spread", "", 1, 4, 1.2, Lin}}},
        {"Spectral", "Chorus both", "blur", "chorus", "5", Spectral, {{"amp spread", "", 1, 100, 10, Exp}, {"freq spread", "", 1, 4, 1.2, Lin}}},
        {"Spectral", "Drunk walk", "blur", "drunk", "", Spectral, {{"range", "", 1, 64, 12, Int}, {"start", "", 0, 0.9, 0.1, Time}, {"length s", "", 1, 60, 6, Lin}}},
        {"Spectral", "Noise", "blur", "noise", "", Spectral, {{"noise", "", 0, 1, 0.5, Lin}}},
        {"Spectral", "Scatter", "blur", "scatter", "", Spectral, {{"keep", "", 1, 200, 30, Int}, {"block Hz", "-b", 50, 500, 50, Int}}},
        {"Spectral", "Suppress loudest", "blur", "suppress", "", Spectral, {{"partials", "", 1, 100, 8, Int}}},
        {"Spectral", "Arpeggio only", "hilite", "arpeg", "1", Spectral, {{"wave", "", 1, 4, 2, Int}, {"rate Hz", "", 0.1, 100, 3, Exp}, {"low Hz", "-l", 20, 5000, 100, Lin}, {"high Hz", "-h", 200, 20000, 6000, Exp}, {"band Hz", "-b", 100, 5000, 500, Exp}, {"amplify", "-a", 1, 20, 4, Lin}}},
        {"Spectral", "Arpeggio boost", "hilite", "arpeg", "2", Spectral, {{"wave", "", 1, 3, 2, Int}, {"rate Hz", "", 0.1, 100, 3, Exp}, {"low Hz", "-l", 20, 5000, 100, Lin}, {"high Hz", "-h", 200, 20000, 6000, Exp}, {"band Hz", "-b", 100, 5000, 500, Exp}, {"amplify", "-a", 1, 20, 4, Lin}}},
        {"Spectral", "Blur and trace", "hilite", "bltr", "", Spectral, {{"windows", "", 2, 500, 20, Int}, {"partials", "", 1, 100, 20, Int}}},
        {"Spectral", "Band filter", "hilite", "filter", "7", Spectral, {{"low Hz", "", 20, 10000, 300, Exp}, {"high Hz", "", 100, 20000, 3000, Exp}, {"skirt Hz", "", 1, 2000, 100, Exp}}},
        {"Spectral", "Pluck", "hilite", "pluck", "", Spectral, {{"gain", "", 1, 100, 8, Exp}}},
        {"Spectral", "Trace loudest", "hilite", "trace", "1", Spectral, {{"partials", "", 1, 100, 12, Int}}},
        {"Spectral", "Trace above", "hilite", "trace", "2", Spectral, {{"partials", "", 1, 100, 12, Int}, {"low Hz", "", 10, 10000, 500, Exp}}},
        {"Spectral", "Trace below", "hilite", "trace", "3", Spectral, {{"partials", "", 1, 100, 12, Int}, {"high Hz", "", 100, 20000, 3000, Exp}}},
        {"Spectral", "Trace between", "hilite", "trace", "4", Spectral, {{"partials", "", 1, 100, 12, Int}, {"low Hz", "", 10, 10000, 200, Exp}, {"high Hz", "", 100, 20000, 4000, Exp}}},
        {"Spectral", "Accumulate", "focus", "accu", "", Spectral, {{"decay", "-d", 0.001, 1, 0.2, Exp}, {"gliss oct/s", "-g", -5, 5, 0, Lin}}},
        {"Spectral", "Exaggerate", "focus", "exag", "", Spectral, {{"amount", "", 0.1, 100, 3, Exp}}},
        {"Spectral", "Fold octaves", "focus", "fold", "", Spectral, {{"low Hz", "", 20, 5000, 200, Exp}, {"high Hz", "", 100, 10000, 2000, Exp}}},
        {"Spectral", "Step freeze", "focus", "step", "", Spectral, {{"step s", "", 0.05, 2, 0.2, Exp}}},
        {"Spectral", "Invert", "strange", "invert", "1", Spectral, {}},
        {"Spectral", "Invert, keep level", "strange", "invert", "2", Spectral, {}},
        {"Spectral", "Shift all", "strange", "shift", "1", Spectral, {{"shift Hz", "", -1000, 1000, 150, Lin}}},
        {"Spectral", "Shift above", "strange", "shift", "2", Spectral, {{"shift Hz", "", -5000, 5000, 300, Lin}, {"split Hz", "", 20, 10000, 800, Exp}}},
        {"Spectral", "Shift below", "strange", "shift", "3", Spectral, {{"shift Hz", "", -5000, 5000, 300, Lin}, {"split Hz", "", 20, 10000, 800, Exp}}},
        {"Spectral", "Waver", "strange", "waver", "1", Spectral, {{"rate Hz", "", 0.5, 50, 2, Exp}, {"stretch", "", 1, 500, 3, Exp}, {"above Hz", "", 20, 5000, 200, Exp}}},

        {"Cross", "Vocode (B shapes A)", "formants", "vocode", "", Cross, {{"bands", "-f", 1, 40, 12, Int}, {"low cut Hz", "-l", 8, 500, 20, Exp}}},
        {"Cross", "Morph A into B", "morph", "morph", "1", Cross, {{"amp from", "", 0, 0.9, 0.2, Time}, {"amp to", "", 0.05, 0.99, 0.8, Time}, {"freq from", "", 0, 0.9, 0.2, Time}, {"freq to", "", 0.05, 0.99, 0.8, Time}, {"amp curve", "", 0.25, 8, 1, Exp}, {"freq curve", "", 0.25, 8, 1, Exp}}},
        {"Cross", "Interleave", "combine", "interleave", "", Cross, {{"windows", "", 1, 64, 8, Int}}},
        {"Cross", "Difference A - B", "combine", "diff", "", Cross, {{"amount", "-c", 0, 1, 0.5, Lin}}},
        };
        addTextures(list);
        addMore(list);
        // last, so that everything before it keeps its number
        list.push_back({"Plugins", "VST3 effect", "", "", "", Hosted, {{"tail s", "", 0, 30, 2, Lin}, {"mix", "", 0, 1, 1, Lin}}});
        list.push_back({"Synth", "Wavetable", "waveform", "make", "", Table,
                        {{"take", "", 0, 1, 0, Choice, {"cycles", "time slice"}}, {"position", "", 0, 1, 0.3, Lin},
                         {"cycles", "", 1, 64, 4, Int}, {"slice ms", "", 1, 100, 10, Exp}, {"pitch note", "", 12, 108, 48, Lin},
                         {"fine cents", "", -100, 100, 0, Lin}, {"length s", "", 0.1, 60, 4, Exp}, {"level", "", 0.05, 1, 0.7, Lin}}});
        list.back().varies = 1u << 1 | 1u << 4 | 1u << 5 | 1u << 7; // position, pitch, fine, level
        list.push_back({"Synth", "Wavetable morph", "waveform", "make", "", TableTwo,
                        {{"take", "", 0, 1, 0, Choice, {"cycles", "time slice"}}, {"position A", "", 0, 1, 0.3, Lin},
                         {"position B", "", 0, 1, 0.3, Lin}, {"cycles", "", 1, 64, 4, Int}, {"slice ms", "", 1, 100, 10, Exp},
                         {"sweep", "", 0, 2, 1, Choice, {"off", "A to B", "there and back"}}, {"morph", "", 0, 1, 0.5, Lin},
                         {"pitch note", "", 12, 108, 48, Lin}, {"fine cents", "", -100, 100, 0, Lin},
                         {"length s", "", 0.1, 60, 4, Exp}, {"level", "", 0.05, 1, 0.7, Lin}}});
        list.back().varies = 1u << 6 | 1u << 7 | 1u << 8 | 1u << 10;
        list.push_back({"Synth", "Waveset sequencer", "waveform", "make", "", Steps,
                        {{"steps", "", 2, 32, 8, Int}, {"melody", "", 0, 5, 4, Choice, {"rise", "fall", "arch", "zigzag", "random", "one note"}},
                         {"scale", "", 0, 4, 2, Choice, {"minor", "major", "pentatonic", "whole tone", "chromatic"}},
                         {"rhythm", "", 0, 3, 0, Choice, {"even", "swing", "gallop", "tresillo"}}, {"root note", "", 24, 96, 48, Int},
                         {"octaves", "", 1, 4, 2, Int}, {"step s", "", 0.03, 1, 0.15, Exp}, {"gate", "", 0.05, 1, 0.6, Lin},
                         {"cycles", "", 1, 32, 4, Int}, {"from", "", 0, 1, 0, Lin}, {"to", "", 0, 1, 1, Lin},
                         {"seed", "", 0, 999, 1, Int}, {"length s", "", 0.1, 60, 4.8, Exp}, {"level", "", 0.05, 1, 0.7, Lin}}});
        list.back().varies = 1u << 4 | 1u << 7 | 1u << 13;
        for (Proc &p : list)
            for (const Vary &v : kVaries)
                if (std::string(p.group) + "/" + p.name == v.key) p.varies = v.knobs;
        addExtras(list);
        return list;
    }();
    return all;
}

} // namespace cdp
