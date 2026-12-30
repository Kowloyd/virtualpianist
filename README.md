# Virtual Accompanist

A standalone music application for shaping expressive piano performance. This is version 0.4.0. It opens MIDI files and
plays them on a recorded concert grand or through connected digital pianos, with tempo, dynamics and a rule-based Humanize under direct control.
The score window shows the music as notation, where dynamics, articulation and tempo can be written in for the piano to play.

**Not in this version:** the AI pianists, MusicXML and PDF import, live following and plug-in hosting. See
[STATUS.md](docs/development/STATUS.md).

## Build

You need CMake 3.22 or newer, Git, and a C++20 compiler (Visual Studio 2022, Xcode 15, GCC 13 or Clang 18). JUCE 9.0.7 is downloaded automatically.

On Ubuntu or Debian, first install:

```sh
sudo apt install build-essential cmake git libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev
```

Then, on any system:

```sh
cmake --preset release
cmake --build --preset release --parallel
```

The application is in `build/apps/desktop/VirtualAccompanist_artefacts/`. Try it with `resources/demo/evening_waltz.mid`.

| To | Do |
|---|---|
| Use a JUCE copy you already have | add `-DVA_JUCE_PATH=/path/to/JUCE` to the first command |
| Build only the core and tests (no JUCE, fast) | use the preset `core` instead of `release` |
| Run the tests | `ctest --test-dir build -C Release --output-on-failure` |

## Using the application

| Action | Control |
|---|---|
| Play or stop / return to start | Space / Home |
| Continue from the next bar | Enter |
| All notes off | Esc twice |
| Play notes on the computer keyboard | A to P, with the Keyboard window open |
| Move the play position | Click the ruler |
| Zoom / scroll sideways | Ctrl or Cmd + wheel / Shift + wheel |
| Select notes | Click or drag; Shift adds; Ctrl or Cmd + A selects all |
| Transpose / by an octave | Up, Down / with Shift |
| Change velocity | Alt + Up, Down |
| Write a dynamic, articulation or slur | In the Score window, select notes, then press the sign. Press it again to remove it |
| Crescendo, diminuendo, rit., accel. | Select from the first to the last note, then press the sign |
| Change the tempo from a place on | Select a note, type the number, press Set tempo |
| Remove a sign | Click it, then Delete |
| Automation | Click to add, drag to move, double-click to remove, right-click for the curve shape |

## Connecting a digital piano
1. Connect the piano by USB and switch it on. Open **MIDI devices**; it should appear under both headings.
2. Under *Pianos and sound modules*, switch on **Use** and press **Test**. You should hear four notes from the piano.
3. Open **Parts** and choose the piano as the output of each part. Press PLAY.
4. If each key you play sounds twice, switch off *Play in app* for that keyboard.

Command line: `va_cli info|convert|perform|render <input> [output]`.

The piano is a modified version of Salamander Grand Piano V3 by Alexander Holm, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).
Music symbols: Bravura, copyright Steinberg Media Technologies GmbH, SIL Open Font License 1.1.

## Documents
- [Architecture](docs/architecture/ARCHITECTURE.md) , [MIDI and ensembles](docs/architecture/ENSEMBLE_AND_MIDI.md), [transport and screen](docs/architecture/PERFORMANCE_CONTROL.md), [project format](docs/architecture/PROJECT_FORMAT.md)
- [Roadmap](docs/development/ROADMAP.md), [status](docs/development/STATUS.md), [platforms](docs/development/PLATFORMS.md), [known issues](docs/development/TECH_DEBT.md)
- [Licensing](docs/development/LICENSING.md): read this before distributing anything
- [Verification](docs/testing/VERIFICATION.md)
