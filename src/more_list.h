// name|...: see more.h. Blocks are kept short of the compiler's limit on one string.
inline const char *const kMore[] = {
R"CDP(
Waveset|Average shape|w|distort average {i} {o} {1}|cycles 2 100 8 i
Waveset|Divide pitch|w|distort divide {i} {o} {1}|divide by 2 16 2 i
Waveset|Multiply pitch|w|distort multiply {i} {o} {1}|multiply 2 16 2 i
Waveset|Reverse groups|w|distort reverse {i} {o} {1}|cycles 1 500 20 i
Waveset|Rising envelopes|w|distort envel 1 {i} {o} {1} -t{2} -e{3}|cycles 1 200 20 i; trough 0 1 0; curve 0.1 8 1 e
Waveset|Falling envelopes|w|distort envel 2 {i} {o} {1} -t{2} -e{3}|cycles 1 200 20 i; trough 0 1 0; curve 0.1 8 1 e
Waveset|Troughed envelopes|w|distort envel 3 {i} {o} {1} {2} -e{3}|cycles 1 200 20 i; trough 0 1 0.2; curve 0.1 8 1 e
Waveset|Drawn envelope|w|distort envel 4 {i} {o} {data} {1}|cycles 1 200 20 i; peak at 0.05 0.95 0.2|0 0/{2} 1/1 0
Waveset|Add harmonics|w|distort harmonic {i} {o} {data} -p{4}|second 0 1 0.5; third 0 1 0.3; fifth 0 1 0.2; input level 0.1 1 0.5|2 {1}/3 {2}/5 {3}
Waveset|Strongest replaces|w|distort replace {i} {o} {1}|cycles 2 100 6 i
Waveset|Shuffle|w|distort shuffle {i} {o} {1} -c{2}|$order=abcd-dcba/abcd-badc/abcd-aacc/abc-cab/ab-abab/abcd-abca 0; group 1 100 4 i
Waveset|Remove low cycles|w|distort filter 1 {i} {o} {1}|below Hz 40 4000 200 e
Waveset|Remove high cycles|w|distort filter 2 {i} {o} {1}|above Hz 200 12000 2000 e
Waveset|Keep cycle band|w|distort filter 3 {i} {o} {1} {2}|low Hz 40 1000 150 e; high Hz 1200 12000 3000 e
Waveset|Interpolate stretch|w|distort interpolate {i} {o} {1}|multiply 2 32 4 i
Waveset|Pulsed|w|distort pulsed 1 {i} {o} {data} {1} {2} {3} {4} {5} {6} 0 0|start 0 0.8 0 t; duration 0.1 1 1 t; rate Hz 0.5 50 8 e; rate rand 0 12 0; time rand 0 1 0.1; amp rand 0 1 0.1|0 0/0.1 1/1 0
Waveset|Pulsed loop|w|distort pulsed 2 {i} {o} {data} {1} {2} {3} {4} {5} {6} {7} 0 0|start 0 0.8 0.1 t; duration 0.2 2 1 t; rate Hz 0.5 50 8 e; rate rand 0 12 0; time rand 0 1 0.1; amp rand 0 1 0.1; grab s 0.005 0.5 0.05 e|0 0/0.1 1/1 0
Waveset|Interleave two|x|distort interact 1 {i} {j} {o}|
Waveset|Borrow wavelengths|x|distort interact 2 {i} {j} {o}|
Waveset|Brightness sort|w|distmore bright 2 {i} {o} {data} -s{1}|splice ms 2 15 5|0/{len*0.12}/{len*0.25}/{len*0.37}/{len*0.5}/{len*0.62}/{len*0.75}/{len*0.87}
Waveset|Reverse tails|w|distmore segsbkwd {1} {i} {o} {data}|pattern 1 9 1 i|0/{len*0.12}/{len*0.25}/{len*0.37}/{len*0.5}/{len*0.62}/{len*0.75}/{len*0.87}
Waveset|Zigzag sound|w|distmore segszig 2 {i} {o} {1} -s{2} -p{3}|zigs 1 40 6 i; shrink to ms 0 500 0; part used 0.2 1 1
Waveset|Mark interpolate|w|distmark distmark 1 {i} {o} {data} {1} -s{2} -r{3}|unit ms 5 100 20 e; stretch 1 16 4 e; random 0 1 0|{len*0.1}/{len*0.3}/{len*0.5}/{len*0.7}/{len*0.9}
Waveset|Cut with decay|w|distcut distcut 1 {i} o {1} {2}|cycles 10 1000 200 i; decay 0.2 6 1 e
Waveset|Repeat for length|w|distortt repeat {i} {o} {1} {2} {3} {4}|cycles 1 100 4 i; repeats 2 16 4 i; skip ms 1 500 1; length x len 1.1 8 2 t
Waveset|Cantor holes|w|cantor set 1 {i} o {1} {2} {3} {4} {5}|hole % 10 80 33; dig 0.05 1 0.5; trigger 0.1 1 0.6; splice ms 3 50 10; max s 6 120 30
Extend|Iterate with fade|a|extend iterate 2 {i} {o} {1} -d{2} -r{3} -p{4} -f{5}|repeats 2 60 8 i; delay s 0.02 3 0.3 e; delay rand 0 1 0; pitch rand 0 12 0; fade 0 1 0.3
Extend|Repeat at rhythm|a|extend repetitions {i} {o} {data} {1}|level 0.1 1 0.7; spacing s 0.05 3 0.5 e|0/{2}/{len*0.5}/{len}/{len*1.25}/{len*2}
Extend|Sequence of pitches|a|extend sequence {i} {o} {data} {1}|level 0.1 1 0.7; step s 0.05 2 0.3 e; a -24 24 0 i; b -24 24 4 i; c -24 24 7 i; d -24 24 12 i|0 {3} 1/{2} {4} 1/{len} {5} 1/{len*1.5} {6} 1
Extend|Bounce|a|bounce bounce {i} {o} {1} {2} {3} {4} {5}|bounces 1 40 8 i; first gap s 0.05 3 0.5 e; shorten 0.5 0.99 0.8; end level 0 1 0.1; decay curve 0.2 4 1
Extend|Cascade echoes|a|cascade cascade 1 {i} {o} {1} {2} {3}|clip s 0.01 1 0.2 e; echoes 1 16 4 i; clip max s 0.02 2 1 e
Extend|Cascade panned|m|cascade cascade 3 {i} {o} {1} {2} {3}|clip s 0.01 1 0.2 e; echoes 1 16 4 i; clip max s 0.02 2 1 e
Extend|Resync polyrhythm|m|ceracu ceracu {i} {o} {data} {1} 2 {2} 0 0|min cycle s 0.05 2 0.25 e; length s 1 40 8|10 12 15
Extend|Syncopated spread|m|madrid madrid 1 {i} {o} {1} 2 {2} {3} {4} {5}|length s 3 40 8; streams 2 8 3 i; delete 0 8 1 i; step s 0.02 2 0.25 e; scatter 0 1 0
Extend|Staggered tessellation|m|tesselate tesselate {i} {o} {data} 2 {1} {2} 0|cycle s 0.05 3 0.5 e; length s 1 40 8; resync 2 64 5 i|{3}/0
Extend|Shifting cycles|m|shifter shifter 1 {i} {o} {data} {1} {2} 2 8 1 1 1|cycle s 0.5 10 2; length s 2 40 10|5 7 9
Extend|Iterate along line|a|iterline iterline 1 {i} {o} {data} {1} {2} {3} {4} 0 0 1|length s 3 30 6; delay s 0.02 2 0.2 e; delay rand 0 1 0; pitch rand 0 12 0; from -24 24 0; to -24 24 12|0 {5}/{1} {6}
Extend|Iterate packet line|a|iterfof iterfof 3 {i} {o} {data} {1}|length s 3 30 5; from note 24 96 48 i; to note 24 96 72 i|0 {2}/{1} {3}
Extend|Stutter|a|stutter stutter {i} {o} {data} {1} {2} {3} 0 {4} {5} -t{6}|length s 1 40 8; join 1 5 1 i; silence prob 0 1 0.2; max silence s 0 1 0.2; seed 1 256 7 i; pitch range 0 3 0|{len*0.2}/{len*0.4}/{len*0.6}/{len*0.8}
Extend|Scramble forwards|w|scramble scramble 1 {i} {o} {1} {2} -c{3} -t{4} -a{5}|length s 1 30 4; seed 0 256 7 i; group 1 256 8 i; pitch range 0 12 0; level range 0 1 0
Extend|Scramble backwards|w|scramble scramble 2 {i} {o} {1} {2} -c{3}|length s 1 30 4; seed 0 256 7 i; group 1 256 8 i
Extend|Scramble all wavesets|w|scramble scramble 3 {i} {o} {1} -c{2} -t{3}|seed 0 256 7 i; group 1 256 8 i; pitch range 0 12 0
Extend|Sort by size up|w|scramble scramble 9 {i} {o} {1} -c{2}|seed 0 256 7 i; group 1 256 8 i
Extend|Sort by level|w|scramble scramble 9 {i} {o} {1} -c{2} -a{3}|seed 0 256 7 i; group 1 256 8 i; level range 0 1 0.8
Extend|Elements soft to loud|w|sorter sorter 1 {i} {o} {1}|element s 0 1 0.15
Extend|Elements loud to soft|w|sorter sorter 2 {i} {o} {1}|element s 0 1 0.15
Extend|Elements long to short|w|sorter sorter 3 {i} {o} {1}|element s 0 1 0.15
Extend|Elements short to long|w|sorter sorter 4 {i} {o} {1}|element s 0 1 0.15
Extend|Elements shuffled|w|sorter sorter 5 {i} {o} {1} {2}|element s 0 1 0.15; seed 0 256 0 i
Extend|Repeat elements|a|repeater repeater 1 {i} {o} {data} -r{3} -p{4}|repeats 2 30 4 i; gap s 0.1 2 0.6 e; delay rand 1 2 1; pitch rand 0 12 0|{len*0.1} {len*0.25} {1} {2}/{len*0.5} {len*0.65} {1} {2}
Extend|Envelope repeat|w|envspeak envspeak 1 {i} {o} {1} {2} 0 {3} 0|window ms 5 200 50 e; splice ms 2 30 15; repeats 2 10 3 i
Extend|Envelope reverse|w|envspeak envspeak 2 {i} {o} {1} {2} 0|window ms 5 200 50 e; splice ms 2 30 15
Extend|Envelope attenuate|w|envspeak envspeak 3 {i} {o} {1} {2} 0 {3} {4}|window ms 5 100 15 e; splice ms 2 15 3; every 2 8 2 i; cut dB -96 -1 -24
Extend|Envelope shorten|w|envspeak envspeak 8 {i} {o} {1} {2} 0 {3} 0 {4}|window ms 5 200 50 e; splice ms 2 30 15; repeats 2 10 3 i; ratio 0.1 1 0.5
Extend|Envelope shuffle|w|envspeak envspeak 11 {i} {o} {1} {2} {3}|window ms 5 100 15 e; splice ms 2 15 3; seed 0 4 1 i
Extend|Pitched packets|a|pulser pulser 1 {i} {o} {1} {2} 0.005 0.02 0.01 0.05 0.02 0.08 {3} {4}|length s 1 30 4; note 24 96 48 i; speed s 0.05 1 0.1 e; scatter 0 1 0.1
Extend|Source packets|a|pulser pulser 2 {i} {o} {1} 0.005 0.02 0.01 0.05 0.02 0.08 {2} {3}|length s 1 30 4; speed s 0.05 1 0.1 e; scatter 0 1 0.1
Extend|Random point packets|a|pulser pulser 3 {i} {o} 0 {1} 0.005 0.02 0.01 0.05 0.02 0.08 {2} {3}|length s 1 30 4; speed s 0.05 1 0.1 e; scatter 0 1 0.1
Extend|Motor pulses|a|motor motor 1 {i} {o} {1} {2} {3} {4} {5} {6}|length s 1 30 4; inner Hz 2 100 20 e; outer Hz 0.1 10 2 e; inner duty 0 1 0.5; outer duty 0.1 1 0.8; symmetry 0 1 0.5
Extend|Splinters lead in|a|splinter splinter 1 {i} {o} {1} {2} {3} {4} {5} {6}|at 0.05 0.95 0.6 t; wavesets 1 50 5 i; shrinks 2 60 20 i; extra 0 40 5 i; pulse 1 Hz 1 50 8 e; pulse 2 Hz 1 50 30 e
Extend|Splinters tail off|a|splinter splinter 2 {i} {o} {1} {2} {3} {4} {5} {6}|at 0.05 0.95 0.4 t; wavesets 1 50 5 i; shrinks 2 60 20 i; extra 0 40 5 i; pulse 1 Hz 1 50 8 e; pulse 2 Hz 1 50 30 e
Extend|Fracture|m|fracture fracture 1 {i} {o} {data} 8 {1} {2} {3} {4}|streams 4 16 6 i; pulse s 0.05 2 0.2 e; envelope depth 0 1 0.8; stack interval 0 12 0 i|0 0 0 0.02 1 0.2 0.8 0.4 0.6 0.6 0.4 0.8 0.2 1 0/{len} 0 0 0.02 1 0.2 0.8 0.4 0.6 0.6 0.4 0.8 0.2 1 0
Extend|Crumble|m|crumble sound 1 {i} {o} 0 {1} {2} 1 {3} {4} {5} {6} 1 0 {7}|split 2 s 0.1 10 1; split 4 s 0.1 10 1; size s 0.02 2 0.2 e; random size 0 1 0.3; in scatter 0 1 0.3; out scatter 0 1 0.3; seed 1 256 7 i
Extend|Rotor notes|a|rotor rotor 1 {i} {o} {data} {1} {2} {3} {4} 16 17 0 {5} {6} -d3|events 3 127 12 i; low note 0 127 48 i; high note 0 127 72 i; step s 0.01 1 0.15 e; length s 1 60 8 i; group gap s 1 20 2 e|0 0/0.02 1/0.2 0
Extend|Brownian texture|m|brownian motion 2 {i} {o} 2 {1} {2} {3} {4} 1 {5} 0.3 {6} {7}|length s 3 40 8; low note 24 96 48 e; high note 36 108 84 e; start note 24 108 60; step 0.125 12 2; tick s 0.02 1 0.15 e; seed 1 255 7 i
Extend|Crystal events|a|crystal rotate 2 {i} {o} {data} {1} {2} {3} {4} {5} {6} {7}|spin xy -10 10 0.3; spin xz -10 10 0.2; width s 0.05 2 0.5 e; step s 0.1 3 0.6 e; length s 1 40 8; low note 24 96 48 i; high note 36 108 84 i|0.5 0.5 0.5/-0.5 -0.5 0.5/-0.5 0.5 -0.5/0.5 -0.5 -0.5/0 0 0.02 1 0.3 0
Level|Normalise envelope|a|envel warp 1 {i} {o} {1}|window ms 5 200 30 e
Level|Reverse envelope|a|envel warp 2 {i} {o} {1}|window ms 5 200 30 e
Level|Exaggerate envelope|a|envel warp 3 {i} {o} {1} {2}|window ms 5 200 30 e; power 0.1 10 2 e
Level|Attenuate envelope|a|envel warp 4 {i} {o} {1} {2}|window ms 5 200 30 e; gain 0 1 0.5
Level|Lift envelope|a|envel warp 5 {i} {o} {1} {2}|window ms 5 200 30 e; lift 0 1 0.2
Level|Stretch envelope|a|envel warp 6 {i} {o} {1} {2}|window ms 5 200 30 e; stretch 0.25 8 2 e
Level|Flatten envelope|a|envel warp 7 {i} {o} {1} {2}|window ms 5 200 30 e; windows 2 100 10 i
Level|Envelope gate|a|envel warp 8 {i} {o} {1} {2} {3}|window ms 5 200 30 e; gate 0 0.8 0.1 p; smooth 0 100 10 i
Level|Invert envelope|a|envel warp 9 {i} {o} {1} {2} {3}|window ms 5 200 30 e; gate 0 0.5 0.01 p; mirror 0.05 1 0.5 p
Level|Limit|a|envel warp 10 {i} {o} {1} {2} {3}|window ms 5 200 30 e; limit 0.05 1 0.7 p; threshold 0.05 1 0.4 p
Level|Corrugate|a|envel warp 11 {i} {o} {1} {2} {3}|window ms 5 200 30 e; trough windows 1 10 2 i; peak separation 2 100 8 i
Level|Expand envelope|a|envel warp 12 {i} {o} {1} {2} {3} {4}|window ms 5 200 30 e; gate 0 0.5 0.02 p; threshold 0.05 1 0.5 p; smooth 0 100 10 i
Level|Ceiling|a|envel warp 14 {i} {o} {1}|window ms 5 200 30 e
Level|Ducked|a|envel warp 15 {i} {o} {1} {2} {3}|window ms 5 200 30 e; gate 0 0.9 0.2 p; threshold 0.05 1 0.5 p
Level|Swell|a|envel swell {i} {o} {1} {2}|peak at 0.02 0.98 0.5 t; curve=linear/exponential 1
Level|Attack|a|envel attack 4 {i} {o} {1} {2} {3}|gain 1 10 3; onset ms 5 500 20 e; decay ms 5 1000 200 e
Level|Attack at time|a|envel attack 3 {i} {o} {1} {2} {3} {4}|at 0.02 0.9 0.5 t; gain 1 10 1.5; onset ms 5 500 20 e; decay ms 5 1000 200 e
Level|Dovetail|a|envel dovetail 1 {i} {o} {1} {2} 1 1|fade in 0 0.45 0.1 t; fade out 0 0.45 0.2 t
Level|Curtail|a|envel curtail 3 {i} {o} {1} 1|fade from 0.02 0.95 0.5 t
Level|Exponential decay|a|envnu expdecay {i} {o} {1} {2}|from 0 0.9 0.2 t; to 0.1 1 1 t
Level|Peak pulses|w|envnu peakchop 1 {i} {o} {1} {2} {3} {4} {5} -s{6} -r{7}|window ms 1 64 30 i; width ms 5 500 60 e; rise ms 1 100 10 e; per minute 30 600 120 e; gain 0.1 1 1; scatter 0 1 0; repeats 0 16 1 i
Level|Impose B's envelope|x|envel impose 1 {i} {j} {o} {1}|window ms 5 200 30 e
Level|Replace with B's envelope|x|envel replace 1 {i} {j} {o} {1}|window ms 5 200 30 e
Level|Tremolo narrowing|a|tremolo tremolo 1 {i} {o} {1} {2} {3} {4}|freq Hz 0.1 100 6 e; depth 0 1 1; gain 0.1 1 1; narrow 1 20 4 i
Level|Tremolo after peak|a|tremenv tremenv {i} {o} {1} {2} {3} {4}|freq Hz 0.1 100 8 e; depth 0 1 1; window ms 1 40 10 i; narrow 1 20 2 i
)CDP",
R"CDP(
Level|Shudder|a|modify shudder {i} {o} {1} {2} {3} {4} {5} {6} {7} {8}|from 0 0.9 0 t; rate Hz 0.5 50 8 e; scatter 0 1 0.2; stereo spread 0 1 0.5; depth low 0 1 0.5; depth high 0 1 1; width low 0.02 1 0.05 e; width high 0.02 2 0.2 e
Level|Gain|a|modify loudness 1 {i} {o} {1}|gain 0 8 1
Level|Normalise|a|modify loudness 3 {i} {o} -l{1}|level 0.05 1 0.9
Level|Invert phase|a|modify loudness 6 {i} {o}|
Level|Force level|a|modify loudness 4 {i} {o} -l{1}|level 0.05 1 1
Filter|Boost or cut below|a|filter fixed 1 {i} {o} {1} {2}|dB -48 24 -18; freq Hz 20 16000 500 e
Filter|Boost or cut above|a|filter fixed 2 {i} {o} {1} {2}|dB -48 24 -18; freq Hz 20 16000 3000 e
Filter|Boost or cut band|a|filter fixed 3 {i} {o} {1} {2} {3}|width Hz 10 5000 300 e; dB -48 24 12; freq Hz 20 16000 1000 e
Filter|Harmonic bank|a|filter bank 1 {i} {o} {1} {2} {3} {4} -t{5}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 110 e; high Hz 200 12000 4000 e; tail s 0 4 0.5
Filter|Odd harmonic bank|a|filter bank 2 {i} {o} {1} {2} {3} {4} -t{5}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 110 e; high Hz 200 12000 4000 e; tail s 0 4 0.5
Filter|Subharmonic bank|a|filter bank 3 {i} {o} {1} {2} {3} {4} -t{5}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 100 e; high Hz 200 12000 3000 e; tail s 0 4 0.5
Filter|Offset harmonic bank|a|filter bank 4 {i} {o} {1} {2} {3} {4} {5} -t{6}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 110 e; high Hz 200 12000 4000 e; offset Hz 1 500 37 e; tail s 0 4 0.5
Filter|Even spaced bank|a|filter bank 5 {i} {o} {1} {2} {3} {4} {5} -t{6}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 200 e; high Hz 200 12000 4000 e; filters 2 40 8 i; tail s 0 4 0.5
Filter|Interval bank|a|filter bank 6 {i} {o} {1} {2} {3} {4} {5} -t{6}|Q 1 1000 50 e; gain 0.1 100 4 e; low Hz 30 2000 110 e; high Hz 200 12000 4000 e; semitones 0.5 24 7; tail s 0 4 0.5
Filter|Tuned chord bank|a|filter userbank 2 {i} {o} {data} {1} {2} -t{3}|Q 1 2000 200 e; gain 0.1 100 8 e; tail s 0 4 1; root 24 84 48 i; second 0 36 7 i; third 0 36 12 i; fourth 0 36 16 i|{4} 1/{4} 1
Filter|Changing chords|a|filter varibank 2 {i} {o} {data} {1} {2} -t{3} -h{4}|Q 1 2000 200 e; gain 0.1 100 8 e; tail s 0 4 1; harmonics 1 16 2 i; first note 24 84 48 i; then 24 84 53 i; finally 24 84 55 i|0 {5} 1/{len*0.5} {6} 1/{len} {7} 1
Filter|Phase shift|a|filter phasing 1 {i} {o} {1} {2} -t{3}|gain -1 1 0.6; delay ms 0.1 50 4 e; tail s 0 2 0.2
Filter|Phaser|a|filter phasing 2 {i} {o} {1} {2} -t{3}|gain -1 0.95 0.6; delay ms 0.1 50 4 e; tail s 0 2 0.2
Filter|Sweeping notch|a|filter sweeping 1 {i} {o} {1} {2} {3} {4} {5} -p{6}|acuity 0.0001 1 0.1 e; gain 0.01 4 0.7 e; low Hz 20 4000 100 e; high Hz 200 16000 5000 e; sweep Hz 0 50 0.5; phase 0 1 0.25
Filter|Sweeping bandpass|a|filter sweeping 2 {i} {o} {1} {2} {3} {4} {5} -p{6}|acuity 0.0001 1 0.1 e; gain 0.01 4 0.7 e; low Hz 20 4000 100 e; high Hz 200 16000 5000 e; sweep Hz 0 50 0.5; phase 0 1 0.25
Filter|Sweeping lowpass|a|filter sweeping 3 {i} {o} {1} {2} {3} {4} {5} -p{6}|acuity 0.0001 1 0.1 e; gain 0.01 4 0.7 e; low Hz 20 4000 100 e; high Hz 200 16000 5000 e; sweep Hz 0 50 0.5; phase 0 1 0.25
Filter|Sweeping highpass|a|filter sweeping 4 {i} {o} {1} {2} {3} {4} {5} -p{6}|acuity 0.0001 1 0.1 e; gain 0.01 4 0.7 e; low Hz 20 4000 100 e; high Hz 200 16000 5000 e; sweep Hz 0 50 0.5; phase 0 1 0.25
Filter|Iterated filtering|w|filter iterated 2 {i} {o} {data} {1} {2} {3} {4} -r{5} -p{6}|Q 1 1000 50 e; gain 0.1 40 2 e; delay s 0.02 2 0.25 e; length x len 1.5 8 3 t; delay rand 0 1 0; pitch rand 0 12 0; root 24 84 48 i; fifth 0 36 7 i|{7} 1/{7} 1
Filter|Tuned chord with partials|a|filter varibank2 2 {i} {o} {data} {1} {2} -t{3}|Q 1 2000 100 e; gain 0.1 100 8 e; tail s 0 4 1; root 24 84 48 i; second partial 1 9 3; third partial 1 12 5|0 {4} 1/#/0 1 1 {5} 0.6 {6} 0.4
Pitch|Speed ratio|a|modify speed 1 {i} {o} {1}|ratio 0.1 8 0.5 e
Pitch|Accelerate|a|modify speed 5 {i} {o} {1} {2}|final speed 0.1 8 2 e; by time 0.1 4 1 t
Pitch|Vibrato|a|modify speed 6 {i} {o} {1} {2}|rate Hz 0.1 30 5 e; depth 0 12 0.5
Pitch|Ring modulate|a|modify radical 5 {i} {o} {1}|freq Hz 1 5000 220 e
Pitch|Cross modulate with B|x|modify radical 6 {i} {j} {o}|
Pitch|Stack transpositions|a|modify stack {i} {o} {1} {2} {3} 0 {4} 1 -n|interval -24 24 7; copies 2 16 3 i; top level 0.1 2 1; gain 0.1 2 1
Pitch|Stadium echo|a|modify revecho 3 {i} {o} -g{1} -r{2} -s{3} -e{4}|gain 0.1 1 0.65; roll off 0.001 1 1; size 0.1 4 1 e; echoes 2 200 23 i
Pitch|Verges|a|verges verges {i} {o} {data} -t{1} -e{2} -d{3}|semitones -12 12 5; curve 1 8 2; glide ms 20 500 100 e|{len*0.15}/{len*0.45}/{len*0.75}
Pitch|Delay line|a|modify revecho 1 {i} {o} {1} {2} {3} {4}|delay ms 1 2000 250 e; mix 0 1 0.5; feedback -0.95 0.95 0.5; tail s 0 8 1.5
Pitch|Modulated delay|a|modify revecho 2 {i} {o} {1} {2} {3} {4} {5} 0 0 {6}|delay ms 1 500 20 e; mix 0 1 0.5; feedback -0.95 0.95 0.5; depth 0 1 0.5; mod Hz 0.05 20 0.5 e; tail s 0 4 1
Pitch|Resonant delay|a|newdelay newdelay {i} {o} {1} {2} {3}|note 24 96 48 i; mix 0.001 1 0.6; feedback -0.99 0.99 0.9
Pitch|Phasor streams|m|phasor phasor {i} {o} {1} {2} {3} 2|streams 2 8 4 i; packet Hz 0.1 20 1 e; shift 0 12 0.5
Pitch|Multi echo reverb|m|mchanrev mchanrev {i} {o} {1} {2} {3} {4} 8 1 8|gain 0.1 1 0.6; roll off 0.1 1 1; size 0.1 4 1 e; echoes 2 1000 100 i
Pitch|Scattered iteration|m|mchiter iter 2 {i} {o} 8 {1} -d{2} -r{3} -p{4} -f{5}|repeats 2 60 10 i; delay s 0.02 3 0.3 e; delay rand 0 1 0.2; pitch rand 0 12 1; fade 0 1 0.3
Spectral|Shuffle windows|s|blur shuffle {i} {o} {1} {2}|$order=abcd-dcba/abcd-badc/abcd-aacc/abc-cab/ab-abab/abcd-abca 0; group 1 64 4 i
Spectral|Weave|s|blur weave {i} {o} {data}|ahead 1 40 8 i; back 0 20 3 i|{1}/-{2}
Spectral|Spread peaks|s|blur spread {i} {o} -f{1} -s{2}|formant detail 2 40 8 i; spread 0 1 0.8
Spectral|Focus on peaks|s|focus focus {i} {o} -f4 {1} {2}|peaks 1 16 4 i; width oct 0.084 2 0.2 e
Spectral|Freeze amplitudes|s|focus freeze 1 {i} {o} {data}|at 0.05 0.9 0.3 t; release at 0.1 0.98 0.8 t|a{1}/{2}
Spectral|Freeze frequencies|s|focus freeze 2 {i} {o} {data}|at 0.05 0.9 0.3 t; release at 0.1 0.98 0.8 t|a{1}/{2}
Spectral|Freeze spectrum|s|focus freeze 3 {i} {o} {data}|at 0.05 0.9 0.3 t; release at 0.1 0.98 0.8 t|a{1}/{2}
Spectral|Hold moments|s|focus hold {i} {o} {data}|first 0.02 0.45 0.2 t; second 0.5 0.95 0.6 t; hold s 0.1 8 1.5 e|{1} {3}/{2} {3}
Spectral|Graphic EQ|s|hilite greq 1 {i} {o} {data}|width oct 0.084 4 0.5 e; band 1 30 16000 200 e; band 2 30 16000 800 e; band 3 30 16000 3000 e|{1}/{2}/{3}/{4}
Spectral|Notch EQ|s|hilite greq 1 {i} {o} {data} -r|width oct 0.084 4 0.5 e; band 1 30 16000 200 e; band 2 30 16000 800 e; band 3 30 16000 3000 e|{1}/{2}/{3}/{4}
Spectral|Transpose band|s|hilite band {i} {o} {data}|low Hz 20 8000 200 e; high Hz 100 16000 2000 e; transpose ratio 0.25 4 1.5 e; level 0 2 1|{1} {2} 1010 {4} {3}
Spectral|Vowels|s|hilite vowels {i} {o} {data} {1} {2} {3} {4}|half width 0.01 2 0.1 e; steepness 0.1 10 1 e; range 0 1 0.8; threshold 0 1 0.1; $first=ee/i/e/ai/a/ar/o/or/oa/u/oo/xx/x 5; $then=ee/i/e/ai/a/ar/o/or/oa/u/oo/xx/x 10|0 {5}/{len} {6}
Spectral|Shepard glide|s|strange glis 1 {i} {o} -f4 {1}|semitones/s -48 48 6
Spectral|Inharmonic glide|s|strange glis 2 {i} {o} -f4 {1} {2}|semitones/s -48 48 6; step Hz 46.875 2000 217 e
Spectral|Self glissando|s|strange glis 3 {i} {o} -f4 {1}|semitones/s -48 48 6
Spectral|Stretch above|s|stretch spectrum 1 {i} {o} {1} {2} {3} -d{4}|above Hz 50 8000 500 e; max stretch 0.25 4 1.5 e; exponent 0.1 8 1 e; depth 0 1 1
Spectral|Stretch below|s|stretch spectrum 2 {i} {o} {1} {2} {3} -d{4}|below Hz 100 12000 2000 e; max stretch 0.25 4 1.5 e; exponent 0.1 8 1 e; depth 0 1 1
Spectral|Time stretch moving|s|stretch time 1 {i} {o} {data}|start factor 0.25 16 1 e; end factor 0.25 16 4 e|0 {1}/{len} {2}
Spectral|Glisten|s|glisten glisten {i} {o} {1} {2} -p{3} -d{4} -v{5}|$groups=2/4/8/16/32/64 2; hold windows 1 128 16 i; pitch rand 0 12 0; length rand 0 1 0; split rand 0 1 0
Spectral|Rattle (Caltrain)|s|caltrain caltrain {i} {o} {1} {2}|blur s 0.01 3 0.3 e; above Hz 100 8000 1500 e
Spectral|Self similarity|s|selfsim selfsim {i} {o} {1}|similar windows 1 200 10 i
Spectral|Super accumulate|s|superaccu superaccu 1 {i} {o} -d{1} -g{2}|decay 0.01 0.9 0.5; gliss oct/s -5 5 0
Spectral|Tempered resonance|s|superaccu superaccu 2 {i} {o} -d{1} -g{2}|decay 0.01 0.9 0.5; gliss oct/s -5 5 0
Spectral|Chord resonance|s|superaccu superaccu 4 {i} {o} {data} -d{1}|decay 0.01 0.9 0.5; root 24 96 45 i; second 24 96 52 i; third 24 96 61 i|{2} {3} {4}
Spectral|Suppress in band|s|suppress partials {i} {o} {data} {1} {2} {3}|low Hz 20 8000 100 e; high Hz 200 16000 4000 e; partials 1 100 10 i|0 {len}
Spectral|Specfold fold|s|specfold specfold 1 {i} {o} {1} {2} {3}|from channel 1 200 10 i; channels 4 400 64 i; folds 1 16 3 i
Spectral|Specfold invert|s|specfold specfold 2 {i} {o} {1} {2}|from channel 1 200 10 i; channels 4 500 200 i
Spectral|Specfold random|s|specfold specfold 3 {i} {o} {1} {2} {3}|from channel 1 200 10 i; channels 4 500 200 i; seed 1 64 7 i
Spectral|Randomise windows|s|specnu rand {i} {o} -t{1} -g{2}|scope s 0.02 3 0.3 e; group 1 64 4 i
Spectral|Squeeze around|s|specnu squeeze {i} {o} {1} {2}|centre Hz 50 8000 800 e; squeeze 0.01 0.99 0.4
Spectral|Remove pitch|s|specnu remove 1 {i} {o} {1} {2} {3} {4}|low note 24 96 56 i; high note 24 108 58 i; up to Hz 200 16000 8000 e; amount 0 1 1
Spectral|Keep pitch only|s|specnu remove 2 {i} {o} {1} {2} {3} {4}|low note 24 96 56 i; high note 24 108 58 i; up to Hz 200 16000 8000 e; amount 0 1 1
Spectral|Spectral gain|s|spec gain {i} {o} {1}|gain 0.01 8 1 e
Spectral|Spectral gate|s|spec gate {i} {o} {1}|threshold 0.0001 0.5 0.01 e
Spectral|Spectral cut|s|spec cut {i} {o} {1} {2}|from 0 0.8 0.2 t; to 0.1 1 0.7 t
Spectral|Magnify moment|s|spec magnify {i} {o} {1} {2}|at 0 0.95 0.3 t; length s 0.2 30 5
Spec pitch|Delete odd harmonics|s|repitch getpitch 1 {i} g.ana g.frq ;; pitch altharms 1 {i} g.frq {o}|
Spec pitch|Delete even harmonics|s|repitch getpitch 1 {i} g.ana g.frq ;; pitch altharms 2 {i} g.frq {o}|
Spec pitch|Octave up, same voice|s|repitch getpitch 1 {i} g.ana g.frq ;; pitch octmove 1 {i} g.frq {o} {1}|ratio 2 8 2 i
Spec pitch|Octave down, same voice|s|repitch getpitch 1 {i} g.ana g.frq ;; pitch octmove 2 {i} g.frq {o} {1}|ratio 2 8 2 i
Spec pitch|Octave down with bass|s|repitch getpitch 1 {i} g.ana g.frq ;; pitch octmove 3 {i} g.frq {o} {1} {2}|ratio 2 8 2 i; bass 0 8 1
Spec pitch|Octave up above|s|pitch transp 1 {i} {o} {1} -d{2}|above Hz 50 8000 800 e; depth 0 1 1
Spec pitch|Octave down below|s|pitch transp 2 {i} {o} {1} -d{2}|below Hz 50 8000 800 e; depth 0 1 1
Spec pitch|Octaves up and down|s|pitch transp 3 {i} {o} {1} -d{2}|split Hz 50 8000 800 e; depth 0 1 1
Spec pitch|Transpose above|s|pitch transp 4 {i} {o} {1} {2}|above Hz 50 8000 800 e; semitones 0 36 7
Spec pitch|Transpose below|s|pitch transp 5 {i} {o} {1} {2}|below Hz 50 8000 800 e; semitones -36 0 -7
Spec pitch|Split transpose|s|pitch transp 6 {i} {o} {1} {2} {3}|split Hz 50 8000 800 e; upper -36 36 7; lower -36 36 -12
Spec pitch|Tune to chord|s|pitch tune 2 {i} {o} {data} -f{1} -c{2}|focus 0 1 1; clarity 0 1 0.5; root 24 96 48 i; second 24 96 55 i; third 24 96 64 i|{3} {4} {5}
Spec pitch|Pick harmonics|s|pitch pick 1 {i} {o} {1} -c{2}|fundamental Hz 20 4000 220 e; clarity 0 1 1
Spec pitch|Pick octaves|s|pitch pick 2 {i} {o} {1} -c{2}|fundamental Hz 20 4000 220 e; clarity 0 1 1
Spec pitch|Pick odd partials|s|pitch pick 3 {i} {o} {1} -c{2}|fundamental Hz 20 4000 220 e; clarity 0 1 1
Spec pitch|Pick linear series|s|pitch pick 4 {i} {o} {1} {2} -c{3}|fundamental Hz 20 4000 220 e; step Hz 10 2000 110 e; clarity 0 1 1
Spec pitch|Pick offset series|s|pitch pick 5 {i} {o} {1} {2} -c{3}|fundamental Hz 20 4000 220 e; step Hz 1 2000 110 e; clarity 0 1 1
)CDP",
R"CDP(
Spec pitch|Chord over sound|s|pitch chord {i} {o} {data} -x|first -24 36 4 i; second -24 36 7 i; third -24 36 12 i|{1}/{2}/{3}
Spec pitch|Chord, same voice|s|pitch chordf {i} {o} -f4 {data} -x|first -24 36 4 i; second -24 36 7 i; third -24 36 12 i|{1}/{2}/{3}
Spec pitch|Transpose (spectrum)|s|repitch transpose 3 {i} {o} {1}|semitones -36 36 5
Spec pitch|Transpose, same voice|s|repitch transposef 3 {i} {o} -f4 {1}|semitones -36 36 5
Spec pitch|Shift inside band|s|strange shift 4 {i} {o} {1} {2} {3}|shift Hz -5000 5000 300; low Hz 20 8000 300 e; high Hz 100 16000 3000 e
Spec pitch|Shift outside band|s|strange shift 5 {i} {o} {1} {2} {3}|shift Hz -5000 5000 300; low Hz 20 8000 300 e; high Hz 100 16000 3000 e
Spec pitch|Approximate melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch approx 1 g.frq g2.frq -p{1} -t{2} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|pitch range 0.1 24 3 e; time ms 10 1000 100 e
Spec pitch|Exaggerate melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch exag 1 g.frq g2.frq {1} {2} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|mean note 24 96 57; range 0.1 8 2 e
Spec pitch|Invert melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch invert 1 g.frq g2.frq 0 -m{1} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|mean note 24 96 57
Spec pitch|Quantise melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch quantise 1 g.frq g2.frq {data} -o ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|root 24 96 48 i; second 24 96 52 i; third 24 96 55 i|{1}/{2}/{3}
Spec pitch|Random melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch randomise 1 g.frq g2.frq {1} {2} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|semitones 0 48 5; every ms 20 1000 150 e
Spec pitch|Smooth melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch smooth 1 g.frq g2.frq {1} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|window ms 20 2000 300 e
Spec pitch|Vibrato on pitch|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch vibrato 1 g.frq g2.frq {1} {2} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|rate Hz 0.5 30 6 e; semitones 0.05 12 1 e
Spec pitch|Shift melody|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch pchshift g.frq g2.frq {1} ;; formants get {i} g.for -f4 ;; combine make g2.frq g.for {o}|semitones -36 36 7
Spec pitch|Vowel voice on pitch|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch vowels g.frq {o} {data} {1} {2} {3} 1 0|half width 0.01 2 0.2 e; steepness 0.1 10 1 e; range 0 1 0.9; $first=ee/i/ai/e/a/ar/o/or/u/x/xx/n 5; $then=ee/i/ai/e/a/ar/o/or/u/x/xx/n 6|0 {4}/{len} {5}
Spec pitch|Harmonics on pitch|s|repitch getpitch 1 {i} g.ana g.frq ;; repitch synth g.frq {o} {data}|first 0 1 1; second 0 1 0.5; third 0 1 0.3; fourth 0 1 0.2; fifth 0 1 0.1|{1} {2} {3} {4} {5}
Formants|Formant sharpen|s|formants get {i} g.for -f4 ;; formants put 2 {i} g.for {o}|
Formants|Moving moment (oneform)|s|formants get {i} g.for -f4 ;; oneform get g.for g.1f {1} ;; oneform put 2 {i} g.1f {o}|moment 0 0.95 0.3 t
Formants|Narrow formants|s|specfnu specfnu 1 {i} {o} {1}|narrowing 1 100 8 e
Formants|Squeeze formants|s|specfnu specfnu 2 {i} {o} {1} {2}|squeeze 1 10 3; around 1 4 2 i
Formants|Invert formants|s|specfnu specfnu 3 {i} {o} {1}|strength 0 1 1
Formants|Rotate formants|s|specfnu specfnu 4 {i} {o} {1}|rate Hz -20 20 1
Formants|Spectral negative|s|specfnu specfnu 5 {i} {o}|
Formants|Suppress formants|s|specfnu specfnu 6 {i} {o} {1}|$formant=1/2/3/4/12/13/23/123 0
Formants|Sine speech|s|specfnu specfnu 23 {i} {o} 0 {1} -a{2}|sine amount 0 1 1; gain 0.1 4 1
Formants|Vocoder (voice on B)|c|formants get {j} g.for -f4 ;; formants put 1 {i} g.for {o}|
Formants|B impose on A|c|formants get {j} g.for -f4 ;; formants put 2 {i} g.for {o}|
Spec mix|Sum|c|combine sum {i} {j} {o} -c{1}|amount of B 0 1 1
Spec mix|Maximum|c|combine max {i} {j} {o}|
Spec mix|Mean, pitch|c|combine mean 1 {i} {j} {o}|
Spec mix|Mean, frequency|c|combine mean 2 {i} {j} {o}|
Spec mix|B level, mean pitch|c|combine mean 5 {i} {j} {o}|
Spec mix|Loudest, mean freq|c|combine mean 8 {i} {j} {o}|
Spec mix|Cross amplitudes|c|combine cross {i} {j} {o} -i{1}|amount 0 1 1
Spec mix|Hybrid A freqs B amps|c|specsphinx specsphinx 1 {i} {j} {o} -a{1} -f{2}|A level kept 0 1 0; B freq added 0 1 0
Spec mix|Multiply spectra|c|specsphinx specsphinx 2 {i} {j} {o} -g{1}|gain 0.1 20 4 e
Spec mix|Twin envelopes|c|spectwin spectwin 1 {i} {j} {o} -f{1} -e{2}|B frequencies 0 1 0.5; B envelope 0 1 0.5
Spec mix|Envelope of B|c|specenv specenv {i} {j} {o} {1}|window 1 64 8 i
Spec mix|Partials toward B|c|specross partials {i} {j} {o} 1 2 40 1 40 3000 0.01 1 {1}|amount 0 1 1
Spec mix|Morph spectral peaks|c|newmorph newmorph 1 {i} {j} {o} 0 {1} {2} {3} {4}|morph from 0 0.8 0.1 t; morph to 0.2 1 0.9 t; curve 0.2 5 1; peaks 1 16 6 i
Spec mix|Tune to B peaks|c|newmorph newmorph2 1 {j} g.txt {1} ;; newmorph newmorph2 2 {i} {o} g.txt {2} {3} 1 {1}|peaks 1 16 6 i; from 0 0.8 0.1 t; to 0.2 1 0.9 t
Spec mix|Bridge A to B|c|morph bridge 1 {i} {j} {o}|
Spec mix|Glide between moments|c|spec grab {i} g1.ana {1} ;; spec grab {j} g2.ana {2} ;; morph glide g1.ana g2.ana {o} {3}|moment of A 0 0.95 0.3 t; moment of B 0 0.95 0.3 t; length s 0.2 20 3
Spec mix|Clean using B as noise|c|specnu clean {i} {j} {o} {1} {2}|persist ms 0 1000 20; noise gain 1 40 2 e
Spec mix|Subtract B as noise|c|specnu subtract {i} {j} {o} {1} {2}|persist ms 0 1000 20; noise gain 1 40 2 e
Grain|Pitch shift (grains)|w|modify brassage 1 {i} {o} {1}|semitones -24 24 7
Grain|Grain reverb|w|modify brassage 3 {i} {o} {1} {2} {3}|density 2 40 8 e; pitch spread oct 0 0.33 0.1; level 0.1 1 0.7
Grain|Brassage (all controls)|w|modify brassage 6 {i} {o} {1} {2} {3} {4} {5} 0.5 5 5 -r{6} -j{7}|velocity 0.05 8 0.5 e; density 0.1 20 2 e; grain ms 15 500 60 e; semitones -24 24 0; level 0.1 1 1; search ms 0 2000 0 i; scatter 0 1 0.5
Grain|Sausage (two sounds)|x|modify sausage {i} {j} {o} {1} {2} {1} {2} {3} 0 1 0.5 5 5 {3} 0 1 0.5 5 5|velocity 0.05 8 0.5 e; density 0.1 20 2 e; grain ms 15 500 80 e
Grain|Drop grains|w|grain omit {i} {o} {1} {2}|keep 1 16 2 i; out of 2 32 3 i
Grain|Duplicate grains|w|grain duplicate {i} {o} {1}|copies 2 16 3 i
Grain|Time warp grains|w|grain timewarp {i} {o} {1}|stretch 0.1 10 2 e
Grain|Repitch grains|w|grain repitch 1 {i} {o} {data}|first -36 36 0 i; second -36 36 7 i; third -36 36 -5 i|{1}/{2}/{3}
Grain|Chord each grain|w|grain repitch 2 {i} {o} {data}|first -36 36 0 i; second -36 36 7 i; third -36 36 12 i|{1}/{2}/{3}
Grain|Rhythm of grains|w|grain rerhythm 1 {i} {o} {data}|first x 0.1 8 0.5 e; second x 0.1 8 1 e; third x 0.1 8 2 e|{1}/{2}/{3}
Grain|Stutter rhythm|w|grain rerhythm 2 {i} {o} {data}|first x 0.1 8 0.5 e; second x 0.1 8 0.25 e; third x 0.1 8 1 e|{1}/{2}/{3}
Grain|Reverse grain order|w|grain reverse {i} {o}|
Grain|Reorder grains|w|grain reorder {i} {o} {1}|$order=adb:c/ba:c/dcba:e/aabb:c/abab:c/ca:b 0
Grain|Reverse segments|w|grain grev 1 {i} {o} {1} {2} {3}|window ms 5 200 30 e; trough 0.05 0.95 0.5; group 1 32 2 i
Grain|Repeat segments|w|grain grev 2 {i} {o} {1} {2} {3} {4}|window ms 5 200 30 e; trough 0.05 0.95 0.5; group 1 32 1 i; repeats 2 16 3 i
Grain|Delete segments|w|grain grev 3 {i} {o} {1} {2} {3} {4} {5}|window ms 5 200 30 e; trough 0.05 0.95 0.5; group 1 32 1 i; keep 1 16 1 i; out of 2 32 3 i
Grain|Silence segments|w|grain grev 4 {i} {o} {1} {2} {3} {4} {5}|window ms 5 200 30 e; trough 0.05 0.95 0.5; group 1 32 1 i; keep 1 16 1 i; out of 2 32 2 i
Grain|Stretch segments|w|grain grev 5 {i} {o} {1} {2} {3} {4}|window ms 5 200 30 e; trough 0.05 0.95 0.5; group 1 32 1 i; stretch 1 16 3 e
Grain|Rolled r extend|w|grain r_extend 2 {i} {o} {1} 15 {2} {4} {3} 4 0 0 0 1 0|gate 0.01 0.9 0.1 e; extend x 2 16 4 e; segment repeats 1 4 2 i; pitch range 2 6 2 i
Grain|Multichannel wrappage|m|wrappage wrappage {i} {o} {1} 8 8 4 {2} {2} {3} {3} {4} {4} {5} {5} 1 1 5 5 5 5 0 0.5 {6}|centre 0 8 4; velocity 0.05 8 0.5 e; density 0.5 20 3 e; grain ms 15 500 80 e; pitch st -24 24 0; length s 1 60 8 e
Edit|Reverse|a|modify radical 1 {i} {o}|
Edit|Scrub|a|modify radical 3 {i} {o} {1} -l{2} -h{3}|length s 1 60 8 e; down semitones 0 24 7; up semitones 0 24 7
Edit|Lower resolution|a|modify radical 4 {i} {o} {1} {2}|bits 1 16 8 i; rate divide 1 128 4 i
Edit|Bit crush|a|modify radical 7 {i} {o} {1}|bits 1 16 6 i
Edit|Mask a section|a|sfedit masks 1 {i} {o} {data}|from 0 0.8 0.3 t; to 0.1 0.99 0.6 t|{1} {2}
Edit|Insert silence|a|sfedit insil 1 {i} {o} {1} {2}|at 0 0.99 0.5 t; seconds 0.01 10 1 e
Edit|Cut a section|a|sfedit cut 1 {i} {o} {1} {2}|from 0 0.8 0.1 t; to 0.1 1 0.7 t
Edit|Remove a section|a|sfedit excise 1 {i} {o} {1} {2}|from 0 0.8 0.3 t; to 0.1 0.99 0.6 t
Edit|Zero-crossing cut|a|sfedit zcut 1 {i} {o} {1} {2}|from 0 0.8 0.1 t; to 0.1 1 0.7 t
Edit|Join A then B|x|sfedit join {i} {j} {o} -w{1}|splice ms 1 500 15 e
Edit|Switch between A and B|x|sfedit twixt 1 {i} {j} {o} {data} {1}|splice ms 2 15 15 e; first cut 0.05 0.3 0.2 t; second cut 0.35 0.6 0.45 t; third cut 0.65 0.95 0.75 t|0/{2}/{3}/{4}/{len}
Edit|Random switch A and B|x|sfedit twixt 3 {i} {j} {o} {data} {1} {2}|splice ms 2 15 15 e; segments 4 200 24 i; first cut 0.05 0.3 0.2 t; second cut 0.35 0.6 0.45 t; third cut 0.65 0.95 0.75 t|0/{3}/{4}/{5}/{len}
Edit|Noise burst cut|w|sfedit noisecut {i} {o} {1} {2} {3} {4}|splice ms 1 50 15 e; noise above Hz 1000 12000 6000 e; longest noise ms 1 50 50 e; shortest tone ms 1 500 50 e
Edit|Falling slices|w|envcut envcut 1 {i} {o} {2} {1} {3}|attack ms 1 50 5; length s 0.05 2 0.3 e; decay shape 0.2 5 1 e
Edit|Gate to silence|a|gate gate 1 {i} {o} {1}|level dB -96 0 -36
Edit|Gate and close up|a|gate gate 2 {i} {o} {1}|level dB -96 0 -36
Edit|Trim both ends|a|topantail2 topantail {i} {o} {1} {1}|level 0.001 0.5 0.02 e
Edit|Regular pulse|w|retime retime 1 {i} {o} {data} {1}|MM 30 300 120 i; first at 0.01 0.4 0.1 t; second at 0.4 0.7 0.5 t; third at 0.7 0.95 0.8 t|{2} {3} {4}
Edit|Shorten events|w|retime retime 3 {i} {o} {1} {2} {3} 5|gap ms 1 500 20 e; event ms 1 1000 100 e; new width ms 1 1000 40 e
Edit|Events to tempo|w|retime retime 4 {i} {o} {1} {2} 1|MM 30 600 140 i; gap ms 1 500 20 e
Edit|Change event speed|w|retime retime 5 {i} {o} {1} {2}|factor 0.1 10 2 e; gap ms 1 500 20 e
Edit|Repeat one event|w|retime retime 8 {i} {o} {1} {2} 1 {3} {4}|MM 30 600 160 i; event at 0 0.95 0.2 t; repeats 2 64 8 i; gap ms 1 500 20 e
Edit|Even out events|w|retime retime 10 {i} {o} {2} {1}|evening 0 1 0.7; gap ms 1 500 20 e
Edit|Move peak to time|w|retime retime 13 {i} {o} {1}|seconds 0.1 30 3 e
Synth|Sine wave|g|synth wave 1 {o} 48000 1 {1} {2} -a{3}|length s 0.1 60 4 e; freq Hz 20 8000 220 e; level 0.05 1 0.7
Synth|Square wave|g|synth wave 2 {o} 48000 1 {1} {2} -a{3}|length s 0.1 60 4 e; freq Hz 20 8000 110 e; level 0.05 1 0.5
Synth|Saw wave|g|synth wave 3 {o} 48000 1 {1} {2} -a{3}|length s 0.1 60 4 e; freq Hz 20 8000 110 e; level 0.05 1 0.5
Synth|Ramp wave|g|synth wave 4 {o} 48000 1 {1} {2} -a{3}|length s 0.1 60 4 e; freq Hz 20 8000 110 e; level 0.05 1 0.5
Synth|Noise|g|synth noise {o} 48000 2 {1} -a{2}|length s 0.1 60 4 e; level 0.05 1 0.5
Synth|Chord|g|synth chord 1 {o} {data} 48000 1 {1} -a{2}|length s 0.1 60 4 e; level 0.05 1 0.7; root 24 96 48 i; second 24 96 55 i; third 24 96 64 i|{3}/{4}/{5}
Synth|Spectral band|g|synth spectra {o} {1} {2} {3} {4} {5} {6} 48000|length s 0.5 60 4 e; centre Hz 50 8000 500 e; spread Hz 10 4000 200 e; max focus 0.01 0.99 0.9; min focus 0.01 0.99 0.2; variation 0 1 0.5
Synth|Click track|g|clicknew clicks {o} {data} 48000|BPM 30 300 120 i; beats 2 256 16 i|{beats}
Synth|Impulse stream|g|impulse impulse {o} {1} {2} {3} {4} {5} {6} -g{7} -s48000|length s 0.1 60 4 e; pitch 1 100 36; chirp 0 30 5; slope 1 20 4; peaks 1 200 10 i; level 0.05 1 0.7; gap 0 4 0
Synth|Nested oscillation|g|multiosc multiosc 1 {o} {1} {2} {3} {4} 48000 5|length s 0.1 60 4 e; drive Hz 0.05 4000 110 e; inner Hz 0.01 4000 3 e; inner depth 0 1 0.5
Synth|Nested oscillation 2|g|multiosc multiosc 2 {o} {1} {2} {3} {4} {5} {6} 48000 5|length s 0.1 60 4 e; drive Hz 0.05 4000 110 e; second Hz 0.01 4000 3 e; second depth 0 1 0.5; third Hz 0.01 4000 0.4 e; third depth 0 1 0.5
)CDP",
R"CDP(
Synth|Spline waves|g|synspline synspline {o} 48000 {1} {2} {3} {4} {5}|length s 0.1 60 4 e; freq Hz 1 4000 110 e; points per half 0 64 6 i; morph cycles 0 4096 64 i; seed 1 64 7 i
Synth|Additive partials|g|newsynth synthesis 1 {o} {data} 48000 {1} {2}|length s 0.1 60 4 e; freq Hz 20 4000 110 e; second ratio 1.1 4 2; second level 0 1 0.5; third ratio 4.1 9 5; third level 0 1 0.3|0 1 1 {3} {4} {5} {6}
Synth|Wave packets|g|newsynth synthesis 2 {o} {data} 48000 {1} {2}|length s 0.1 60 4 e; freq Hz 2 4000 55 e; second ratio 1.1 4 2; second level 0 1 0.5; third ratio 4.1 9 5; third level 0 1 0.3|0 1 1 {3} {4} {5} {6}
Synth|Fractal spikes|g|newsynth synthesis 4 {o} 48000 {1} {2} {3} {4} {5} {6} {7} {8}|length s 0.5 60 4 e; freq Hz 1 2000 55 e; attack 0 1 0.1; attack curve 0.25 4 1 e; decay 0 1 0.5; decay curve 0.25 4 1 e; attack to hold 0.1 1 0.5; glide to wave 0.1 1 0.5
Synth|Duffing oscillator|g|newsynth synthesis 5 {o} 48000 {1} {2} {3} {4} {5}|length s 0.5 60 4 e; freq Hz 1 200 110 e; damping 0.15 2 0.3 e; k 0.1 2 1 e; b 20 50 30
Space|Pan position|w|modify space 1 {i} {o} {1}|position -1 1 0.5
Space|Pan sweep|a|modify scaledpan {i} {o} {data}|from -1 1 -1; to -1 1 1|0 {1}/{len} {2}
Space|Narrow stereo|a|modify space 4 {i} {o} {1}|width -1 1 0.5
Space|Mirror stereo|a|modify space 2 {i} {o}|
Space|Spin stereo|a|spin stereo 1 {i} {o} {1} {2} {3}|turns/s -10 10 0.5 ; doppler st 0 12 0; buffer 1 64 16 i
Space|Convolve with B|x|modify convolve 1 {i} {j} {o}|
Space|Gather to stereo|a|tostereo tostereo {i} {o} {1} {2}|mono until 0 0.9 0.1 t; stereo by 0.1 1 0.9 t
Space|Spread from centre|m|mchanpan mchanpan 4 {i} {o} 8 {1} {2} {3} {4}|centre 1 8 1; spread 1 8 8; depth 1 4 2 i; rolloff 0 1 0.5
Space|Circle around|m|mchanpan mchanpan 9 {i} {o} 8 1 {1} {2}|turns/s 0.05 10 0.5 e; focus 0 1 1
Space|Scatter events|m|mchanpan mchanpan 10 {i} {o} 8|
Space|Shred to speakers|m|mchshred shred 1 {i} {o} {1} {2} {3} 8|repeats 1 16 3 i; chunk s 0.02 0.8 0.15 e; scatter 0 4 1
Space|Zigzag to speakers|m|mchzig zag 1 {i} {o} {1} {2} {3} {4} 8|from 0 0.8 0.1 t; to 0.2 0.99 0.9 t; length s 3.001 60 8 e; min zig s 0.05 2 0.3 e
Space|Iterate to speakers|m|mchiter iter 1 {i} {o} 8 {1} -d{2} -r{3} -p{4} -a{5}|length s 3 60 8 e; delay s 0.02 5 0.3 e; delay rand 0 1 0.3; pitch rand 0 12 0; level rand 0 1 0
Space|Pass by (tangent)|m|tangent onefile 1 {i} m.mix {1} {2} {3} {4} ;; newmix multichan m.mmx {o}|length s 6 30 6 e; repeats 3 100 24 i; angle 90 135 110; decay 0.8 1 0.95
Space|Transit glancing|m|transit simple 1 {i} m.mix 1 {1} {2} {3} {4} ;; newmix multichan m.mmx {o}|length s 6 60 8 e; repeats 3 100 16 i; angle 22.5 85 45; decay 0.8 1 0.95
Space|Transit close|m|transit simple 4 {i} m.mix 1.5 {1} {2} {3} {4} ;; newmix multichan m.mmx {o}|length s 6 60 8 e; repeats 3 100 16 i; angle 68 90 80; decay 0.8 1 0.95
Grain|Random walk texture|m|newtex newtex 1 {i} {o} {data} {1} 8 {2} {3} 1|length s 1 60 8 e; voices 1 8 4 i; change s 0.05 2 0.3 e; second ratio 1.01 2 1.5; third ratio 2.01 4 3|0 1 1 {4} 1 {5} 1
Voice|Stretch voice|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow stretch {i} {o} g.brk {1} {2}|stretch 0.25 8 2 e; grains kept 1 8 1 i
Voice|Stretch and transpose|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow strtrans {i} {o} g.brk {1} {2} {3}|stretch 1 8 2 e; grains kept 1 8 1 i; semitones -24 24 5
Voice|Duplicate grains|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow dupl {i} {o} g.brk {1} {2}|repeats 2 16 3 i; grains 1 8 1 i
Voice|Delete grains|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow delete {i} {o} g.brk {1} {2}|keep 1 in 2 8 2 i; grains 1 8 1 i
Voice|Sustain a grain|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow sustain {i} {o} g.brk {1} {2} 1 {3} {4} {5} 1|at 0.05 0.9 0.3 t; length s 4 30 6; vib Hz 0 20 5; vib depth 0 3 0.5; semitones -24 24 0
Voice|Split the voice|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow split {i} {o} g.brk {1} {2} {3}|subharmonic 3 8 3 i; up semitones 0 48 19; balance 0 8 1
Voice|Scatter in space|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow space {i} {o} g.brk {1} {2} {3} 0|subharmonic 2 5 2 i; separation -1 1 1; balance 0.1 8 1 e
Voice|Sing on a new pitch|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow synth 1 {i} {o} {data} g.brk {3}|first Hz 20 2000 220 e; second Hz 20 2000 330 e; depth 0 1 1|{1} 1/{2} 0.8
Voice|Noise whisper|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow synth 5 {i} {o} g.brk {1}|depth 0 1 1
Voice|Tweet voice|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; tweet tweet 1 {i} {o} 0 g.brk {1} {2} {3}|min level dB -60 0 -48; peaks 1 100 8 i; chirp 0 30 5
Voice|Noise the grains|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; tweet tweet 3 {i} {o} 0 g.brk {1}|min level dB -60 0 -48
Voice|New voice features|w|pvoc anal 1 {i} v.ana ;; repitch getpitch 2 v.ana g.ana g.brk ;; psow features 1 {i} {o} g.brk {1} {2} {3} {4} {5} {6} {7} {8} {9} 1|grains 1 8 1 i; semitones -24 24 0; vib Hz 0 20 5; vib depth 0 3 1; formant st -12 12 3; hoarseness 0 1 0; attenuation 0 1 1; subharmonic 0 8 0 i; sub level 0 1 0
Envelope|Draw a shape|a|envel scaled {i} {data} {o}|start 0 1 0; one third 0 1 1; two thirds 0 1 0.3; end 0 1 0|0 {1}/1 {2}/2 {3}/3 {4}
Envelope|Rhythm, rising|a|envel cyclic 1 e.evl 10 {len} {1} 0 {2} {3} ;; envel impose 2 {i} e.evl {o}|beat s 0.05 4 0.25 e; lowest 0 1 0; shape 0.1 8 1 e
Envelope|Rhythm, falling|a|envel cyclic 2 e.evl 10 {len} {1} 0 {2} {3} ;; envel impose 2 {i} e.evl {o}|beat s 0.05 4 0.25 e; lowest 0 1 0; shape 0.1 8 2 e
Envelope|Rhythm, both|a|envel cyclic 3 e.evl 10 {len} {1} 0 {2} {3} ;; envel impose 2 {i} e.evl {o}|beat s 0.05 4 0.25 e; lowest 0 1 0; shape 0.1 8 1 e
Envelope|Time grids|a|envel timegrid {i} {o} {1} {2} {3}|grids 2 16 4 i; width s 0.02 1 0.1 e; splice ms 2 100 10 e
Envelope|Flatten syllables|w|flatten flatten {i} {o} {1} {2}|element s 0.05 2 0.2 e; rise ms 20 25 20
Envelope|Spike at a peak|w|spike spike {i} {o} {1} {2} {3}|at 0.05 0.95 0.3 t; rise 1 100 4 e; fall 1 100 4 e
Envelope|Constrict silences|a|constrict constrict {i} {o} {1}|percent 0 200 100
Envelope|Add silence at end|a|silend silend 1 {i} {o} {1}|seconds 0.1 30 2 e
Envelope|Insert many gaps|a|manysil manysil {i} {o} {data} {1}|splice ms 1 100 15 e; first at 0.05 0.3 0.2 t; second at 0.35 0.6 0.45 t; third at 0.65 0.95 0.75 t; gap s 0.02 4 0.3 e|{2} {5}/{3} {5}/{4} {5}
Edit|Invert phase (utility)|a|phase phase 1 {i} {o}|
Space|Widen by phase|a|phase phase 2 {i} {o} -t{1}|amount 0 1 0.7
Space|Invert one channel|a|chanphase chanphase {i} {o} {1}|channel 1 2 2 i
Space|A left, B right|x|submix interleave {i} {j} {o}|
Edit|Mix in B|x|submix merge {i} {j} {o} -s{1} -k{2}|B enters s 0 20 0; A over B 0.1 10 1 e
Edit|Crossfade to B|x|submix crossfade 2 {i} {j} {o} -p{1}|skew 0.2 5 1 e
Edit|Balance A and B|x|submix balance {i} {j} {o} -k{1}|A level 0 1 0.5
Edit|In-between steps|x|submix inbetween 1 {i} {j} o {1}|steps 2 16 5 i
Edit|In-between waveforms|x|submix inbetween2 {i} {j} o {1} {2}|steps 2 16 5 i; cutoff Hz 100 12000 4000 e
Edit|Subtract B|x|subtract subtract {i} {j} {o}|
Grain|Grain extend|w|grainex extend {i} {o} {1} {2} {3} {4} {5}|window ms 5 200 30 e; trough 0.05 0.95 0.5; add s 0.5 30 3 e; from 0 0.8 0.2 t; to 0.1 1 0.8 t
Grain|Wave packet|w|packet packet 2 {i} {o} {1} {2} {3} {4}|at 0.05 0.9 0.3 t; packet ms 2 1000 100 e; narrowing 0 10 1; centring -1 1 0
Grain|Found wave packet|w|packet packet 1 {i} {o} {1} {2} {3} {4}|at 0.05 0.9 0.3 t; shortest ms 2 500 50 e; narrowing 0 10 1; centring -1 1 0
Grain|Zigzag hover|w|hover hover {i} {o} {1} {2} {3} {4} {5} {6}|rate Hz 0.5 200 8 e; at 0 0.95 0.3 t; rate rand 0 1 0; place rand 0 1 0.1; splice ms 0.5 30 3 e; length s 1 60 8 e
Waveset|Scramble wavesets|w|scramble scramble 1 {i} {o} {1} {2} -c{3} -t{4}|length s 1 30 4 e; seed 1 256 7 i; group 1 256 4 i; transpose st 0 12 0
Waveset|Fractalise|w|frfractal fractal {i} {o} {1} -s{2}|layers 2 8 3 i; splice ms 2 50 5
Waveset|Partition blocks|w|partition partition 2 {i} o {1} {2}|parts 2 16 4 i; block s 0.01 2 0.15 e
Synth|Chaotic map|g|chirikov chirikov 1 {o} {1} {2} {3} 48000 5|length s 0.5 60 4 e; freq Hz 20 4000 220 e; damping 0 1 0.3
Synth|Circle map|g|chirikov chirikov 2 {o} {1} {2} {3} 48000 5|length s 0.5 60 4 e; freq Hz 20 4000 220 e; damping 0 1 0.3
Synth|Twisting strands|g|strands strands 2 {o} {1} {2} {3} {4} {5} {6} {7} 0.2 0.2 0.5 0.1 1 0.2 {8}|length s 1 60 8 e; bands 1 8 3 i; threads 2 20 4 i; step ms 1 500 50 e; low note 24 72 36 i; high note 48 108 84 i; twist 0 8 2; seed 1 64 7 i
Synth|Filtered noise|g|synfilt synfilt 1 {o} {data} 48000 1 {2} {3} {4} {5}|length s 0.5 60 4 e; Q 1 1000 60 e; harmonics 1 40 8 i; rolloff dB -48 0 -6; seed 1 64 7 i; from note 24 96 48 i; to note 24 96 60 i|0 {6}/{1} {7}
Synth|Pulse packets|g|pulser synth 1 {o} {data} {1} {2} 0.002 0.01 0.005 0.02 0.02 0.1 {3} {4}|length s 0.5 60 4 e; pitch note 24 96 48 i; gap s 0.05 1 0.1 e; scatter 0 1 0.1; second 0 1 0.5; third 0 1 0.3|1 1/2 {5}/3 {6}
Spectral|Join A then B (spectra)|c|analjoin join {i} {j} {o}|
Spectral|Stretch without artefacts|s|spectstr stretch {i} {o} {1} {2} {3}|stretch 0.5 16 4 e; discohere 0 1 0.5; rand 0 1 0.5
Spectral|Swap reals and imags|w|matrix matrix 3 {i} {o} {1} 4|$channels=256/512/1024/2048/4096 2
Spectral|Flip phases|w|matrix matrix 4 {i} {o} {1} 4|$channels=256/512/1024/2048/4096 2
Spec pitch|Tune to nearest note|s|spectune tune 1 {i} {o}|
Spec pitch|Vary toward chord|s|tunevary tunevary {i} {o} {data} -f{1} -c{2}|focus 0 1 1; clarity 0 1 0.5; root 24 96 48 i; second 24 96 55 i; third 24 96 64 i|0 {3} {4} {5}/{len} {3} {4} {5}
Filter|Random filter bank|a|filtrage filtrage 1 f.txt {len} {1} {2} {3} 1 {4} 0.1 1 1 -s{5} ;; filter varibank 2 {i} {o} f.txt {6} {7}|bands 2 40 8 i; low note 24 72 36 i; high note 48 120 96 i; spread rand 0 1 0.5; seed 1 64 7 i; Q 1 1000 60 e; gain 0.1 40 2 e
)CDP",
};
