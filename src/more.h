// Every further CDP process, one line each, run from a command template.
//
//   group|name|kind|command|knob; knob; ...|data file
//
// kind   w  mono program, each channel on its own      a  whole file, else each channel
//        s  spectral ({i} and {o} are analysis files)  c  spectral, two sounds
//        x  time domain, two sounds                    g  makes a sound, needs none
//        m  mono in, many channels out (folded to stereo)
// command  {i} {j} {o} are the files, {1} {2} ... the knobs, ";;" separates several steps
// knob     name low high default [e logarithmic | i whole | t x input length | p x input peak]
//          or name=first/second/third default-number for a list of names ($name= passes the word)
// data     a text file written as data.txt: "/" is a new line, {1} a knob, {len} the input's
//          length in seconds, {len*0.5} half of it
#pragma once

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <sstream>

namespace cdp {

#include "more_list.h"

inline void addMore(std::vector<Proc> &all) {
    static std::deque<std::string> keep; // Proc and Param hold plain pointers
    auto hold = [](const std::string &s) {
        keep.push_back(s);
        return keep.back().c_str();
    };
    auto split = [](const std::string &s, char by) {
        std::vector<std::string> out;
        std::stringstream in(s);
        for (std::string part; std::getline(in, part, by);) out.push_back(part);
        return out;
    };
    auto trim = [](std::string s) {
        const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    for (const char *block : kMore) {
        for (const std::string &line : split(block, '\n')) {
            const std::vector<std::string> f = split(line, '|');
            if (f.size() < 4) continue;
            const char kind = f[2][0];
            Proc p = {hold(f[0]), hold(f[1]), "", "", "", kind == 'w' ? Wave : kind == 'a' ? Whole : kind == 's' ? Spectral : kind == 'c' ? Cross : kind == 'x' ? Pair : kind == 'g' ? Make : Spread, {}};
            p.cmd = hold(f[3]);
            if (f.size() > 5) p.data = hold(f[5]);
            if (f.size() > 4) {
                for (std::string knob : split(f[4], ';')) {
                    knob = trim(knob);
                    if (knob.empty()) continue;
                    const size_t eq = knob.find('=');
                    Param q = {"", "", 0, 0, 0, Lin};
                    if (eq != std::string::npos) {
                        const size_t space = knob.rfind(' ');
                        const bool text = knob[0] == '$'; // the command gets the word, not its number
                        q.name = hold(knob.substr(text ? 1 : 0, eq - (text ? 1 : 0)));
                        if (text) q.flag = "$";
                        for (const std::string &c : split(knob.substr(eq + 1, space - eq - 1), '/')) q.choices.push_back(hold(c));
                        q.high = (double)q.choices.size() - 1;
                        q.def = atof(knob.c_str() + space);
                        q.scale = Choice;
                    } else {
                        std::vector<std::string> w;
                        for (const std::string &s : split(knob, ' '))
                            if (!s.empty()) w.push_back(s);
                        char type = 0;
                        if (w.size() > 4 && w.back().size() == 1 && strchr("eitp", w.back()[0])) type = w.back()[0], w.pop_back();
                        if (w.size() < 4) continue;
                        std::string name = w[0];
                        for (size_t k = 1; k + 3 < w.size(); k++) name += " " + w[k];
                        q.name = hold(name);
                        q.low = atof(w[w.size() - 3].c_str());
                        q.high = atof(w[w.size() - 2].c_str());
                        q.def = atof(w[w.size() - 1].c_str());
                        q.scale = type == 'e' ? Exp : type == 'i' ? Int : type == 't' ? Time : type == 'p' ? Peak : Lin;
                    }
                    p.params.push_back(q);
                }
            }
            all.push_back(p);
        }
    }
}

} // namespace cdp
