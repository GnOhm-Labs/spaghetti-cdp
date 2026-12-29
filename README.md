# Spaghetti CDP

**Patch sounds through the Composers Desktop Project, like modules on a cable.**
A VST3 plugin and a standalone program for 64-bit Windows, by GnOhm-Labs and Vagelis Mitsioulis.

**Made together with [Claude Code](https://claude.com/claude-code):** the ideas, the choices and the testing
are GnOhm-Labs'; Claude, Anthropic's AI, wrote the code with me.

Version 0.1.8, an early build. Unofficial: not made or endorsed by the Composers Desktop Project.

![The patcher: a sound split through two processes, mixed and sent to the Output](docs/screenshots/patcher.png)

## Download

Get **Spaghetti-CDP-Setup-0.1.8.exe** from the [releases page](https://github.com/GnOhm-Labs/spaghetti-cdp/releases)
(64-bit Windows). The installer lets you choose the VST3, the standalone program, or both.

> **Windows will probably warn you.** The installer is not code-signed, so you may see *"Windows protected your PC"*.
> Click **More info**, then **Run anyway**. Only do that for a copy downloaded from this page. Your browser may also
> ask whether to keep the file.

## What it is

The [Composers Desktop Project](https://www.composersdesktop.com/) (CDP) is a large set of programs for
transforming sound, made by composers over many years. Each one reads a whole sound file and writes a new
one, and they are normally run from a command line.

Spaghetti CDP puts them in a patcher. Load a sound, drop processes on the canvas, pull cables between
them, press **Render**, and drag the result to your DAW's track. It is **not** a live effect.

## What it does

- **Hundreds of CDP processes** in 18 groups, with their settings as controls.
- **A patcher**: chains, splits, mixes, joins and notes. Only what changed is rendered again.
- **Envelopes** for settings CDP can move over time, with points and curves you can bend.
- **LFO and step LFO** modules, free or synced to tempo, cabled to any movable setting.
- **Wavetable, wavetable morph and waveset sequencer**: play waves cut from your own sounds.
- **Mutate**: a random chain of modules to start from.
- **VST3 effects** as modules in the patch, from the standard folders or your own.
- **Sound A and B**: load, drop or record; pick a part of the file by dragging across it.
- **Listening**: hear any module on its own, loop, play from MIDI, level meter and fader on the Output.
- **Capture**: a rolling copy of the last two minutes you heard; pick a part and drag it to a track.
- **Small screens**: hide the sample boxes or the Capture box to give the patch more room.
- **Auto render** that keeps the sound going while you change things.
- **Results**: drag to a track, save as WAV, or send back to Sound A for another pass.
- **In Reaper**: import the selected item, and save renders with the project.
- **Standalone**: its own audio and MIDI settings, project files, tempo, and batch rendering of many files.
- Saved patches with a drop-down, themes, info cards, a manual and a "Report a problem" button.

![The envelope window](docs/screenshots/envelopes.png)

The full guide is [Manual.pdf](Manual.pdf), and what changed is in [CHANGELOG.md](CHANGELOG.md).

## What is ours, and what comes from others

| Part | Who made it | License |
|---|---|---|
| The plugin and standalone program: patcher, envelopes, LFOs, VST3 hosting, playback, recording, batch, themes, installer, manual, icon | GnOhm-Labs/Claude Code | MIT |
| The sound processing itself: the CDP programs ([CDP8](https://github.com/ComposersDesktop/CDP8)) | The Composers Desktop Project and its contributors | LGPL 2.1 |
| Fixes to the CDP source so that processes stop crashing or doing nothing ([list](docs/cdp-changes.md), [patch](docs/cdp8-fixes.patch)) | GnOhm-Labs, on CDP's code | LGPL 2.1 |
| The choice of processes and the starting ranges of their settings, from [CDP.sc](https://github.com/bjarnig/CDP.sc) | Bjarni Gunnarsson | MIT |
| Plugin interface: the [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk) | Steinberg | MIT |
| Runtime code built into the programs: MinGW-w64 and winpthreads | Their authors | See `LICENSE-runtime.txt` |

## Credits

- **The Composers Desktop Project** and everyone who wrote its programs. The sound of this program is theirs.
- **Bjarni Gunnarsson**, whose CDP.sc is where this started, and who kindly agreed to this use.
- **GnOhm-Labs** and **Vagelis Mitsioulis** (co-creator), Spaghetti CDP. Made together with Claude Code, Anthropic's AI coding tool.

## Known limits

- When its window is first opened, it asks GitHub for the number of the latest release, to show an update button.
- Windows only. The installer is not code-signed, so Windows warns before running it.
- Filter banks can clip at low Q ([details](docs/cdp-changes.md#filter-banks-clip-at-low-q-2026-12-26)).
- **Spin stereo** and **Gather to stereo** need a stereo input.
- Some processes only work on certain material (silent gaps between sounds, or a clearly pitched voice),
  and say so when they cannot.
- Left out: CDP programs that play or record, that have their own windows, that only report numbers or
  convert files, or that need a hand-written score.

## Build

MSYS2 UCRT64, with the VST3 SDK (path in `CMakeLists.txt`).

CDP, from <https://github.com/ComposersDesktop/CDP8> (LGPL 2.1; built from commit 28bc42c):

    git clone https://github.com/ComposersDesktop/CDP8.git cdp8
    CC="gcc -std=gnu17 -w" CXX="g++ -w" cmake -S cdp8 -B cdp8-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DUSE_LOCAL_PORTAUDIO=OFF -DCMAKE_EXE_LINKER_FLAGS=-static -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    ninja -C cdp8-build -k 0      # some unrelated C++ extras fail; that is expected

`distwarp` is switched off upstream, so build it by hand:

    cd cdp8/dev/standnew && L=../../../cdp8-build/dev && gcc -std=gnu17 -w -O2 -static -DWIN32 \
        -I../include -I../newinclude -o ../../NewRelease/distwarp.exe distwarp.c \
        $L/cdp2k/libcdp2k.a $L/newsfsys/libsfsys.a $L/pvxio2/libpvxio2.a -lole32 -luuid

Many CDP programs crashed or failed at random on memory errors; the fixes made to the CDP8 source are listed in `docs/cdp-changes.md`.
Copy the programs from `cdp8/NewRelease` to `bin/` (not the playback, record or window ones) and `strip bin/*.exe`.

The plugin, written straight into `L:\VST3-Test`:

    CC=clang CXX=clang++ cmake -S . -B build -G Ninja && ninja -C build

Tests:

    build/plugin-test.exe 'L:\CDPVST\bin' build/window.bmp
    build/procs-test.exe 'L:\CDPVST\bin' --ends   # every process, every control at both ends
    build/procs-test.exe 'L:\CDPVST\bin' --varies > probe.log && python scripts/probe.py probe.log   # which controls get an E

## License

Spaghetti CDP is © 2026 GnOhm-Labs under the MIT License (`LICENSE.txt`). The CDP programs it runs are
under the LGPL 2.1. Notices for CDP.sc and the VST 3 SDK are in `LICENSE-CDP.sc.txt` and `LICENSE-VST3.txt`,
and those for the MinGW-w64 runtime and winpthreads in `LICENSE-runtime.txt`. VST is a registered trademark
of Steinberg Media Technologies GmbH.
