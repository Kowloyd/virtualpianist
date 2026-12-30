# MIDI devices, ensembles, score import and live following

Answers section 16 of the second brief. **Built** parts work and are tested with simulated devices.
**No real piano has been connected yet.** Everything marked **design** has no code.

## 1. Where the requested modules live
Several of the 21 suggested modules are one responsibility here. Splitting them further would only add glue.

| Requested | Here | State |
|---|---|---|
| MIDIDeviceManager, MIDIInputEngine, DigitalPianoIntegrationEngine | `core/devices/MidiDeviceManager` | built |
| MIDIOutputEngine | `core/devices/MidiOutputHub` | built |
| MIDIMonitor | `core/devices/MidiMonitor` | built |
| MIDIRoutingEngine | `Project::routing` + `PlaybackPlan` + input settings | built: track to device and channel. Design: splits, merges, matrix view |
| Platform devices | `platform/juce/JuceMidiBackend` behind `MidiBackend` | built |
| MIDIClockEngine, AudioReturnEngine, DigitalPianoProfileManager, InstrumentResponseIntelligence | `core/devices/` | design |
| ScoreImportEngine, OMRRecognitionEngine, ScoreValidationEngine | `core/import/`, with recognition in a separate process | design |
| MIDIAnalysisEngine, EnsembleDetectionEngine, MusicianManager, PartAssignmentEngine, EnsembleDistributionEngine, ProjectConfigurationEngine | `core/ensemble/` | design |
| LivePerformanceTrackingEngine, EnsembleSynchronizationEngine | `core/following/` | design |

## 2. Conflicts and limits found
1. **Two sound sources cannot both be on time without a delay.** A piano that answers 20 ms late can only be matched by delaying
   everything else. Now: a shift per device. Phase 2: measure it by recording a test note, then delay the internal sound.
2. **A digital piano plays its own keys.** If the app also sends those notes back, each sounds twice. The app refuses to send a keyboard
   back to itself. To hear an app sound from the piano's keys, the user turns Local Control off on the piano. Where that setting is differs by
   model; Yamaha documents it in each model's MIDI Reference (for example CLP-525 and CLP-725).
3. **Clavinova models differ,** so there is no single Clavinova profile. Notes, pedals and program changes work as standard MIDI. System exclusive features are added
   only per model, from its MIDI Reference, and only after a test on that instrument.
4. **Audio over the same USB cable exists on some Yamaha instruments only,** and on Windows it needs Yamaha's driver. Others need an audio interface.
5. **Recognising scores from PDF is never fully reliable.** Audiveris, the most mature open engine, is Java and AGPLv3, so it cannot be built into a closed-source
   product. Options: a separately installed helper, a licensed engine, or our own model. **This needs a decision** (section 5).
6. **MIDI files do not say who plays what.** Part detection gives suggestions with reasons, never silent decisions.
7. **MIDI Format 2** holds independent patterns, not one piece. Plan: let the user choose one pattern. Low priority.
8. **iOS and Android:** MIDI input and output exist; hosting is limited (AUv3 on iOS, none on Android). Scores are recognised on a computer.

## 3. Data model
Tracks, channels, parts, musicians and devices are five separate things:

```cpp
struct Part {                      // a musical role: "Violin II"
    PartId id; std::string name; InstrumentKind instrument;
    std::vector<TrackId> tracks;   // a piano part may use two
    int writtenTransposition;      // B flat clarinet: -2
    double confidence; std::string reason;   // why this was proposed
};
struct Musician {                  // a person, or the app
    MusicianId id; std::string name; bool playsLive;
    std::vector<PartId> parts;     // one player may cover several
    std::vector<DeviceRef> inputs; int inputChannel, transpose, octave; double latencyMs;
};
struct TrackRoute { TrackId track; DeviceRef output; int channel, transpose; };  // built
struct DeviceRef { std::string id, name; };                                       // built
struct DeviceProfile {             // measured or documented, never guessed
    std::string manufacturer, model; std::vector<int> controllers; bool halfPedal, usbAudio;
    std::vector<ProgramName> programs; VelocityCurve response; double latencyMs; std::string evidence;
};
```

`playsLive` is one switch per musician. "I play the cello, the app plays the rest" and the reverse are the same project with
different switches. An external port has its own 16 channels, and 31 ports can be used, so an ensemble is not limited to 16 parts.

## 4. MIDI routing (built)

```text
keyboard -> port thread: echo check -> monitor -> filter, channel, transpose, velocity
                            |-> audio engine (internal sound)
                            '-> MidiOutputHub -> another device, at once
playback -> audio thread: event with exact time -> lock-free queue -> output thread -> device
```

- **Timing:** event time = block start (smoothed clock) + position in block + audio latency + device shift. The output thread wakes every millisecond.
- **No stuck notes:** every note sent is recorded and can be ended. This happens on stop, panic, disconnection, rerouting, and when an input is unplugged with keys down. Panic sends explicit
  note-offs as well as controllers 64, 66, 123 and 120, because some instruments ignore those.
- **The piano keeps its own voice:** the app sends program, volume or pedal messages only for channels where the score has them.
- **Reconnection:** devices are matched by name and identifier. Two identical pianos keep their own settings. On return, pedals and controllers are restored.
- **Loops:** a keyboard cannot feed its own output, and a message that comes straight back within 60 ms is ignored. A real key press identical in pitch and velocity to one sent to the *same* device in that
  time would be ignored too; this is rare and harmless.
- **Not yet acted on:** clock, start, stop, song position and system exclusive are shown in the monitor only.

## 5. PDF and score recognition (design)
```text
PDF -> pages -> is it vector or scan? -> recogniser (separate process) -> MusicXML + confidence
    -> checks -> correction screen -> user confirms -> Score
```
- The recogniser sits behind `OmrEngine { recognise(pages) -> MusicXml, per-symbol confidence }`, so engines can be exchanged.
- Checks that need no AI: does each bar add up, do voices overlap, are notes in the instrument's range, do ties connect.
- Nothing is playable until uncertain bars are confirmed. Unconfirmed bars stay marked in the project.
- MusicXML import comes first. It is needed anyway and gives a correct reference to measure recognition against.

## 6. Ensembles and project setup (design)
Evidence for a part is scored from track name, General MIDI program, channel, range, polyphony and clef, in that order of trust. Range alone never decides. The assistant shows its
proposal with reasons and applies it as one undoable step, never over an existing setup.

## 7. Live following (design)
```text
live notes -> matcher (score position + confidence) -> tempo model -> leader clock -> playback plan
```
- The matcher keeps several possible positions, so wrong, missing and repeated notes do not lose the place. At low confidence the accompaniment holds its tempo, then waits at the next cadence.
- The accompaniment is scheduled slightly ahead from the predicted tempo; it cannot react to a note and still be on time with it.
- The engine already accepts tempo changes during playback without cutting notes, which this needs.
- Six modes share one interface: `TempoSource`. Fixed tempo is what exists now.
- Matchmaker is an open Python library with reference algorithms and test methods for score following. We use it to compare results, not in the app.
- Following an acoustic instrument from a microphone is a separate, later project.

## 8. Hardware test procedure
Needed before any instrument is called compatible. Record model, firmware, connection and computer.
1. The piano appears under MIDI devices and is still there after unplugging and replugging.
2. Test plays four notes. Every key arrives in the monitor with believable velocity.
3. Sustain, sostenuto and soft pedals: note whether values are continuous or only on and off.
4. Play a whole piece through the piano. Stop with the pedal down: silence, no hanging note.
5. Unplug during playback: the app warns and keeps going. Plug in: playback returns.
6. Put a microphone near the piano and the computer speaker, set the timing shift, write the value down.
7. Two pianos at once; then a keyboard sending to another piano.
8. All notes off, during a dense passage.
