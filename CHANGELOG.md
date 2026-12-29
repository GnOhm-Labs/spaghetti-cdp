# What has been added

## 0.1.8

- A **New update ready** button in the top bar when a newer release is out. It opens the download page. To know,
  the program asks GitHub for the latest version number when its window is first opened.
- **Mutate** with nothing in Sound A now asks for a sound, where it only wrote a line at the bottom.
- A chain Mutate makes that cannot take the sound is replaced with another one by itself.
- Mutate also builds side by side patches: two or three branches into a Mix.
- Mutate sometimes draws random envelopes, so a setting changes while the sound plays.

## 0.1.7

### New
- **Wavetable** (under Synth): cuts one wave out of the sound going in and loops it as an oscillator. Envelopes and
  LFOs can move where the wave is cut, the pitch and the level.
- **Wavetable morph**: a wave from A and a wave from B, blended or swept from one to the other.
- **Waveset sequencer**: a short wave cut from along the sound for each step, played as a melody and rhythm.
- **Mutate** (top right of the patch): puts a random chain of processes between Sound A and the Output.
- **On/off dot**: click the dot at the top of a module to bypass it, and again to bring it back. The dot is hollow
  while nothing is plugged in.
- **Add plugin folder...** at the foot of the plugin list, for VST3 plugins kept outside the standard folders.

### Better
- A bypassed module shows no waveform or playhead, says "Bypassed" by its dot, and its sockets turn grey.
- After Clear render, Auto renders again by itself; with nothing rendered, Space renders and plays.
- The stereo-only modules under Space now take a mono sound.
- VST3 effects get beat and bar position (bar 1 is the start of the sound), for effects that follow the beat.
- VST3 effect renders start sooner: a short sound renders two to three times faster.

### Fixed
- A plugin that changes its settings on its own clock no longer makes Auto render over and over while its window
  is open.
- Spectral Scatter no longer stops when "keep" is more than its blocks allow: it keeps as many as it can.
- Waveset modules no longer stop with "exceeds buffer size" on sounds with a long silent stretch.
- Scatter events now says what it needs when a sound has no silent gaps.

## 0.1.6

### New
- **Capture**: a box under Sound A and B that keeps the last two minutes of what was played. Drag across it to pick a
  part, then drag that to a track, save it as a WAV, or send it to Sound A.
- **Envelope zoom**: the mouse wheel zooms the graph under the pointer, Shift+wheel moves along, and Shift-dragging a
  point moves it finely.
- **Several modules at once**: their settings on the right, each framed, with Random for all or for one.
- **Installer choices**: VST3, standalone program, or both, and their folders.

### Better
- With Auto on, a new render takes over from the one playing without a break, and quick renders follow a drag.
- Inputs are green rings and outputs red rings; the ring a dragged cable would go into swells; cables are dimmed and
  light up under the pointer.
- Controls and the start and end markers drag smoothly, and all of a module's settings are on the right.
- The process list is framed, has a scroll bar and marks favourites with a star.
- A module counts the seconds while it renders.
- A new manual.
- Sounds A and B and the Capture box can each be hidden to give the patch more room.
- In Reaper, Import selected item sits beside Load, with a box saying what it does.
- Stereo sounds are drawn as two waveforms, mono sounds as one.
- The waveset processes keep the silence at the start and end of a sound.
- Loading a sound with silence at its start or end asks whether to leave it out.

## 0.1.5 and before

- The patcher, with chains, splits, mixes, joins and notes, rendering only what changed.
- Envelopes with curves, LFO and step LFO modules, VST3 effects as modules.
- Load, record or import sounds; hear any module; loop; MIDI; drag results to a track; save as WAV.
- The standalone program, with project files and batch rendering.
- Saved patches, colour themes, info cards and "Report a problem".
- Fixes to the CDP programs ([docs/cdp-changes.md](docs/cdp-changes.md)).
