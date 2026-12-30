# Roadmap

One plan for all three briefs. Sizes are relative (S, M, L, XL), not calendar estimates. A milestone is finished only when its exit test passes.

| # | Milestone | Size | Exit test |
|---|---|---|---|
| 1 | **Done:** foundation (0.1) | M | CI on Windows (**passed**), macOS and Linux (**not run**) |
| 2 | **Done in software:** MIDI devices, routing, monitor (0.2) | L | Hardware procedure passed on one real piano (**not done**) |
| 3 | **Done:** transport, central screen, keyboard, rule-based Humanize (0.2) | L | A pianist uses STOP and CONTINUE in a real practice session |
| 4 | First Clavinova session: hardware tests, measured latency, first device profile, MIDI clock, audio return | L | Tests 1 to 5 of brief 2 passed and recorded |
| 5 | MusicXML import and export, voices, staves, repeats | L | Reference files survive; CONTINUE works in a score with repeats |
| 6 | **Done in software:** sampled grand piano with half-pedal and resonance (0.3) | XL | Judged by pianists; no dropouts at 128 samples on real hardware (**not done**) |
| 7 | Parts, musicians, setup assistant, routing matrix | L | Trio, quartet and quintet proposed correctly; everything can be corrected |
| 8 | **Done except printing and note entry:** notation view with dynamics, articulation and tempo (0.4) | L | Follows playback; selection matches the piano roll |
| 9 | Following a live MIDI player | XL | Keeps its place through wrong notes, rubato and jumps |
| 10 | Full automation, generated pedalling | L | Lanes stay attached to the music through edits |
| 11 | VST3 and AU hosting | XL | A crashing plug-in never stops the app's scan |
| 12 | Trained performer on cleared recordings | XL | Preferred to the rules in blind listening |
| 13 | PDF recognition with correction screen | XL | Error rate measured on a public test set and published |
| 14 | iOS, iPadOS, Android | XL | Runs on reference devices without dropouts |
| 15 | Following acoustic instruments; release | XL | |

**Why this order.** Milestone 4 comes next because nothing has been tried on a real computer or instrument yet. MusicXML comes before PDF because PDF recognition produces MusicXML. Following comes after
parts, because the app must know which part is played live.

**Start now, in parallel:** the JUCE licence route, dataset rights and a recording pilot, and the choice of a score recognition engine.
