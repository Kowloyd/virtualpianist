# Verification record, version 0.3.0

Run on 30 December 2026, Ubuntu 24.04 x64.

| Check | Result |
|---|---|
| Core tests, GCC 13.3 and Clang 18.1, warnings as errors | 93 of 93 passed with both |
| Core tests, address and undefined-behaviour sanitizers | 93 of 93 passed, no findings |
| Core tests, thread sanitizer | 93 of 93 passed. It first found a race while loading the piano, which was fixed |
| Interface tests on a virtual display | 22 of 22 passed |
| Clean build from the release zip | Done for 0.2.0, not repeated for 0.3.0 |
| Piano | Every fifth key in tune at three sample rates; loudness rises without steps; neighbouring keys within 5 dB; pedals, resonance and loudness limits checked. The app plays it, using 287 MB of memory in all |
| A real project file saved by 0.1 | Opens |
| Application run with injected key and mouse events | Opened the demo, Humanize on, keyboard opened, played, STOP in bar 2, CONTINUE from bar 3, MIDI devices opened |

## Scenarios from the briefs
| Scenario | State |
|---|---|
| STOP mid-bar, on a bar line; CONTINUE after tempo, time signature, dynamics and Humanize changes; count-in | Automated tests pass |
| Several channels, several devices, more than 16 parts, unplugging and reconnecting, feedback, panic, stuck notes | Automated tests pass **with simulated devices** |
| CONTINUE with repeats; adaptive accompaniment; PDF scores; acoustic following | Not possible yet, the features do not exist |
| Anything with a real Clavinova or other instrument | **Not tested.** Procedure in ENSEMBLE_AND_MIDI.md, section 8 |

## What this does not show
- Nobody has listened to it on speakers, and no MIDI instrument was connected.
- The test machine has no MIDI system, so the JUCE MIDI adapter was compiled and started but has never carried a message.
- Whether Humanize sounds musical is a question for pianists. The tests only show that it follows its rules.
- Windows, macOS, iOS and Android have not been built.
- The Linux build here had JUCE's Xrandr, Xinerama, Xcursor, Xrender and XInput support off, because their headers were missing.

## Repeat it
```sh
cmake --preset core  && cmake --build --preset core  && ctest --test-dir build-core --output-on-failure
cmake --preset asan  && cmake --build --preset asan  && ctest --test-dir build-asan --output-on-failure
cmake --preset tsan  && cmake --build --preset tsan  && ctest --test-dir build-tsan --output-on-failure
```
