# Verification record, version 0.4.0

Run on 30 December 2026, Ubuntu 24.04 x64.

| Check | Result |
|---|---|
| Core tests, GCC 13.3 and Clang 18.1, warnings as errors | 111 of 111 passed with both |
| Core tests, address and undefined-behaviour sanitizers | 110 of 110 passed, no findings, before the Windows fix |
| Core tests, thread sanitizer | 111 of 111 passed |
| **Windows** (GitHub, Visual Studio, run 52822407269) | Compiled; core and interface tests passed. The first run compiled but failed one timing test, which exposed a coarse wait in the MIDI output thread; it was fixed. **Nobody has started the application on a Windows computer yet** |
| Interface tests on a virtual display | 29 of 29 passed |
| Clean build from the release zip | Done for 0.2.0, not repeated since |
| Piano | Every fifth key in tune at three sample rates; loudness rises without steps; neighbouring keys within 5 dB; pedals, resonance and loudness limits checked. The app plays it, using 287 MB of memory in all |
| Real project files saved by 0.1 and 0.3 | Open |
| Signs in the score | The demo with pp, f, p, crescendos, accents, staccato, slur, fermata and rit. was rendered; loudness of each bar follows the signs. With the left hand at 40%, only the left hand became softer |
| Windows of the running application | At the start only the main window is shown (a fault that showed the others was found and fixed); opening, closing and remembering them after a restart work |
| Application run with injected key and mouse events | Version 0.4: opened the demo, played, STOP in bar 3 offered CONTINUE from bar 4, score, keyboard and parts windows opened. The longer 0.3 run was not repeated |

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
- macOS, iOS and Android have not been built.
- The Linux build here had JUCE's Xrandr, Xinerama, Xcursor, Xrender and XInput support off, because their headers were missing.

## Repeat it
```sh
cmake --preset core  && cmake --build --preset core  && ctest --test-dir build-core --output-on-failure
cmake --preset asan  && cmake --build --preset asan  && ctest --test-dir build-asan --output-on-failure
cmake --preset tsan  && cmake --build --preset tsan  && ctest --test-dir build-tsan --output-on-failure
```
