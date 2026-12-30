# Architecture

This document covers the first brief. MIDI devices, ensembles, score recognition and live following are in
[ENSEMBLE_AND_MIDI.md](ENSEMBLE_AND_MIDI.md); the central screen and transport are in [PERFORMANCE_CONTROL.md](PERFORMANCE_CONTROL.md).
It answers tasks A to K of section 27. The roadmap (task L) is in
[ROADMAP.md](../development/ROADMAP.md). Parts marked **built** exist in this repository and are tested.
Parts marked **design** are decisions for later phases; no code pretends to implement them.

## 1. Summary of decisions

| Topic | Decision | Why |
|---|---|---|
| Core | C++20 library with no JUCE or platform code (**built**) | Reusable on every platform, testable without a window or audio device, and not tied to one framework's licence |
| Framework | JUCE 9 for audio devices, MIDI devices, plug-in hosting and GUI | One dependency covers every target platform |
| GUI | JUCE, not Qt | See 2.5. Reversible: views only call `Session` |
| Notation | Our own model and our own engraver (**built**) | See 2.6 |
| Interpretation | A list of per-note deviations that never changes the score (**built**) | Non-destructive, and lets rule-based and trained performers be swapped |
| Playback | Compile the project to an immutable plan, then hand it to the audio thread (**built**) | No AI, file or curve evaluation work in the audio callback |
| AI | PyTorch training, ONNX Runtime inference on a worker thread | No Python for end users |
| Projects | Versioned JSON, atomic saves, migration chain (**built**) | Readable, recoverable, extensible |

## 2. Conflicts and infeasible assumptions in the brief

### 2.1 The named datasets cannot be used for a commercial model as they stand (highest risk)
- MAESTRO is licensed CC BY-NC-SA 4.0, which excludes commercial use.
- The ATEPP repository states CC BY 4.0, but the MIDI was transcribed from commercial recordings, and its own
  disclaimer gives no warranty of non-infringement. The labels are open; the rights underneath are not cleared.
- PianoCoRe, which combines the main open corpora, is CC BY-NC-SA.

**Decision:** use these sets only for research prototypes that are never shipped, and keep those weights out of the
product build. A shipped model needs recordings we commission or license. See [LICENSING.md](../development/LICENSING.md).

### 2.2 No dataset contains the six characters or six pianists
Nothing in these datasets is labelled "Temperamental" or "Restrained", so a model cannot learn them from that data.
Unsupervised styles can be found, but they will not line up with these names.

**Decision:** record it. Pianists play the same passages in several characters on a MIDI-capturing acoustic piano. Playing the
*same* passage in different characters is what lets a model separate character from musical content. Start with a
pilot of three characters and test whether listeners can tell them apart before paying for all six.
The Jazz Pianist needs separate jazz data; classical corpora do not cover it.

### 2.3 "AI adaptive" character changes cannot be instantaneous
A generator that shapes phrases needs to see ahead. **Decision:** generate in overlapping windows ahead of the
playhead. A manual change takes effect at the next window boundary, targeted at one beat or more ahead. "Instant" means the
next note that has not been generated yet.

### 2.4 Plug-ins
- VST3 desktop binaries cannot run on iOS or Android. iOS can host AUv3. Android has no system-wide instrument
  plug-in standard, so Android ships with the integrated piano only.
- A crashing plug-in takes an in-process host down with it. Scanning must run in a separate process from the start.
- A host cannot ask a plug-in how it responds to velocity or half-pedalling. Instrument Response Intelligence must
  *measure* it by rendering test notes, and must store the result per plug-in and preset.

### 2.5 Qt or JUCE for the interface
Qt has the richer widget set. But hosted plug-in editors need native child windows, JUCE already provides them, and combining both
means two event loops and two licences. Qt's LGPL terms are also awkward for closed-source iOS apps.
**Decision:** JUCE. Revisit only if JUCE text layout or accessibility blocks the score view.

### 2.6 Notation
Verovio is LGPL-3.0: usable in closed commercial products, but changes to it must be published, and users must be able to
replace the library. On iOS that needs a legal opinion before release. Verovio also does not provide editing.
**Decision:** our `Score` is the source of truth, and `core/notation` engraves it with the Bravura font (SIL OFL). Each symbol carries the id of its note or sign, so clicking and
following need no mapping. This covers piano and single-staff parts, not full orchestral engraving. Verovio stays an option for printing.

### 2.7 Six pianos are a storage problem
Estimate for one microphone position: 30 sampled notes x 8 velocities x 2 round robins x 15 s x 48 kHz stereo 24-bit
= about 2.1 GB uncompressed. Six pianos are about 12 GB before releases and pedal resonance.
**Decision:** the app includes one compact piano; the others are optional downloads. Mobile uses fewer layers and losslessly compressed samples.

### 2.8 Smaller corrections
- iOS and iPadOS are one app with adaptive layouts, so `apps/ios` and `apps/ipados` become one target.
- "Automate everything" covers two kinds of parameter. *Performance* parameters (timing, velocity, articulation) are applied when the
  plan is compiled. *Sound* parameters (gain, pan, plug-in controls) must run in the audio callback. They share one lane format but not one evaluation path.
- 176.4 and 192 kHz are supported by the engine but do not make a sampled piano sound better; samples will be 48 kHz.
- Learning a named pianist's identity raises personality-rights questions. Personalities stay generic.

## 3. Layers and dependencies

```text
apps/desktop, apps/cli, (apps/ios, apps/android)     entry points
        |
gui/shared                                           views; call Session, contain no musical logic
        |                 platform/juce              audio, MIDI, plug-in and file adapters
        |                        |
        +-----------> core/app/Session <-------------+
                             |
   projects   automation   performance   score   midi   audio   events   common
```

Rules: `core` never includes JUCE or a platform header. A module may depend only on modules below it. Modules tell each
other about changes through `EventBus`; the audio thread is reached only through `PlaybackEngine`.

| Adapter | Desktop | iOS/iPadOS | Android |
|---|---|---|---|
| Audio device | JUCE (**built**; run only on Linux so far) | JUCE | JUCE (Oboe) |
| MIDI input | JUCE (**built**, not tried with hardware) | JUCE, CoreMIDI | JUCE |
| Files | paths (**built**) | document picker, security-scoped access | storage access framework |
| Plug-ins | VST3, AU on macOS | AUv3 | none |
| Lifecycle | window close (**built**) | suspend and resume, background audio | same |

## 4. Interfaces and data structures

| Interface | Role | State |
|---|---|---|
| `Score`, `Note`, `Track`, `TempoMap`, `MeterMap` | What is written. `NoteId` values are stable and never reused | built |
| `Project`, `ProjectStore` | All saved state as one value; every edit is undoable | built |
| `ParameterRegistry`, `AutomationLane` | Any module registers a parameter and gets automation, saving and an editor | built |
| `PerformanceGenerator` -> `Performance` | Interpretation as a tempo shape plus `{NoteId, delay, duration scale, velocity}` | built; a literal and a rule-based performer exist, no trained one |
| `PlaybackPlan` | Sorted events with exact sample positions, plus controller checkpoints for seeking | built |
| `Instrument` | Sound source: prepare, process, latency | built |
| `Session` | The application without a GUI | built |
| `Transport` | PLAY, STOP, CONTINUE and the musical position | built |
| `MidiDeviceManager`, `MidiOutputHub` | MIDI devices, routing, monitoring | built, tested with simulated devices |
| `ScoreAnalysis` | Voices, harmony, cadences and climaxes, with confidence values. A simple phrase finder exists | design |
| `InstrumentResponse` | Measured velocity curve, release, pedal behaviour, usable range | design, phase 4 and 5 |

Rubato is a factor on the tempo that moves all voices and pedals together. Per-note delays come on top and are never
negative, so starting at a bar line cannot miss a note. Both stay separate from the written tempo, as section 10.4 requires.

## 5. Audio and MIDI event flow (built)

```text
MESSAGE THREAD                                             AUDIO THREAD
edit -> ProjectStore -> ProjectChanged
          Session: Score + Performance + automation
                   -> PlaybackPlan::compile
          setPlan  ---------- atomic pointer ----------->  adopt plan, keep musical position
          play / stop / seek / gain --- atomics -------->  locate, restore pedal and controllers
          collectGarbage <------- lock-free queue -------  retired plans
MIDI THREADS -> postLiveMidi --- lock-free queue ------->  live notes
OUTPUT THREAD <---------------- lock-free queue --------  timed events for external instruments
                                                           events -> Instrument -> gain -> device
GUI timer <---------- atomics ---------------------------  position, playing, peak
```

- The audio callback does not allocate, free, lock or wait. A test counts heap calls, and ThreadSanitizer checks the hand-offs.
- Order at one instant: note-offs, then controllers, then note-ons.
- A full event buffer is flushed to the instrument, never dropped, so note-offs cannot be lost.
- Seeking replays at most 256 events from a checkpoint, so its cost is bounded.
- Offline rendering uses the same engine as playback.

Next step (phase 5): replace the single instrument with a routing graph of tracks, instruments, inserts and buses. It will be compiled
and handed over the same way as the plan, with delay compensation from `latencySamples()`.

## 6. AI training and inference (design)

**Input per note:** pitch, written onset and duration, metrical position, voice, staff, notated dynamics and articulation, harmony,
and position in phrase and section.
**Output per note:** local tempo, onset deviation, log articulation ratio, velocity; plus pedal curves.
This representation is independent of absolute tempo and loudness, so a model cannot simply store one recording.

```text
score features -> context encoder (transformer over notes, relative positions)
style embedding (pianist) + character embedding (weighted mix) -> conditioning
        -> performance decoder (autoregressive or latent-variable; chosen by experiment)
        -> constraint layer -> Performance
```

- **Baselines first:** the literal performer, then a small rule-based performer, then a bidirectional recurrent model, then transformers. A larger
  model is adopted only if it wins in listening tests.
- **Blending** mixes character embeddings, not output MIDI. Smooth interpolation is not guaranteed by the architecture; it must
  be trained for (mixed-condition training) and measured at intermediate points.
- **Constraint layer:** ordinary code that preserves note order within a voice and limits velocity, chord spread and tempo change.
- **Splits are by composition,** with arrangements and transpositions of a work kept in the same split. Performer-held-out tests are separate.
- **Evaluation:** distance to human performances compared with how far *humans differ from each other*, character recognition by listeners, and
  blind preference against the baselines.
- **Runtime:** ONNX Runtime on a worker thread, windows of about 8 bars with 2 bars overlap. If a model is missing or fails, the app plays
  literally and says so.
- **Honest labelling:** every model file carries a card with its status (prototype or trained), data sources, licences and scores. A release
  build refuses models whose sources are not cleared for commercial use.

## 7. Plug-in hosting (design)

- `platform/juce/PluginHost` wraps JUCE's VST3 and AudioUnit hosts. A hosted plug-in becomes an `Instrument`, so the rest of the app does not change.
- Scanner: a separate executable that loads one plug-in at a time. If it crashes or hangs, that plug-in is listed as failed and scanning continues.
- State: opaque data per instance, with format, identifier and version. If a plug-in is missing, its slot keeps the state unchanged, stays silent, and offers *Locate*, *Replace* or *Use integrated piano*.
- Version 1 hosts in-process and autosaves before loading a new plug-in. Out-of-process hosting is a later option because it adds latency and complexity.
- Editors open in their own windows, because their sizes and scaling are not under our control.

## 8. Integrated piano

**Built** (`core/piano`): `PianoBank` loads a manifest and FLAC files in the background; `SampledPiano` plays them. The engine is shared and pianos are data.
- 30 recorded keys, 5 layers. Between layers, loudness and brightness are shaped continuously, so there is no audible step. Measured loudness is evened out along the keyboard.
- The pedal is continuous from 0 to 127 and changes how firmly the dampers touch. The highest keys have no dampers, as on a real piano.
- Sostenuto holds the keys that were down. Una corda is softer and darker, by filtering; it was not recorded separately.
- Resonance: two tuned resonators per key, driven by what is sounding, active only where strings are free.
- Room: a network of eight delays.

**Design:** streaming from disk, more pianos as optional downloads, round robins, temperaments, microphone positions.
`DiagnosticTone` remains for tests, and as a fallback when the recordings are missing.

## 9. Automation data model

**Built:** lanes belong to a registered parameter. Points hold a tick, a value and the shape to the next point: step, linear or
cubic Bezier. An enabled lane with points overrides the static value; values are clamped to the parameter range. A drag is one undo step.

**Next (phase 3):**
- *Scope* per lane: project, track, voice, section or phrase.
- *Anchors:* a point can refer to a `NoteId`, bar or phrase, and moves with it when the music is edited.
- *Generators:* LFO, envelope and AI curves are stored as their settings, and converted to points only when the user edits them.
- *Recording* from controls and MIDI controllers through a queue, with thinning afterwards.
- *Character lanes* hold weight vectors instead of single values, using the same time and anchor system.

## 10. Project format

See [PROJECT_FORMAT.md](PROJECT_FORMAT.md). When plug-in states and recordings arrive, the JSON becomes one entry in a zip container; the
migration chain covers that change.
