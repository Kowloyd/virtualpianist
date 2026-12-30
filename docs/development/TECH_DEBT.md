# Known issues and technical debt

| # | Issue | Effect | Planned fix |
|---|---|---|---|
| 19 | Every score edit engraves the whole piece again on the message thread | Could stutter on very long scores | Engrave only changed systems |
| 20 | At most two voices on a staff; rests are written only for the first | Dense polyphony is simplified on paper. Playback is not affected | With MusicXML, which names the voices |
| 21 | MIDI files have no written lengths, spelling or hands; the app works them out | Some notes may be written differently from the printed edition | MusicXML import; correction by hand |
| 22 | Opening several windows without a window manager, as on the test machine, was tried; ordinary desktops were not | Focus and stacking may need adjusting | First Windows and macOS run |
| 1 | Every edit recompiles the whole plan on the message thread | Could stutter the interface on very large scores | Compile on a worker, phase 3 |
| 3 | Notes already sounding at the seek position are not restarted | A long note is missing after a jump | Option to chase notes, phase 3 |
| 4 | Tempo automation on top of curves uses 1/32-note ramps | Timing matches fine numerical integration within 0.05% in the test | Acceptable; test guards it |
| 5 | Two tracks sharing device, channel and pitch are merged into one key | Correct for one piano | Separate per plug-in, with plug-in hosting |
| 6 | Pressing Play in the same instant the piece ends can be ignored | Press again | Command sequence numbers |
| 12 | External MIDI needs a running audio device, because the audio callback is the clock | No playback to a piano on a computer without audio output | Timer fallback, milestone 4 |
| 13 | The output thread wakes every millisecond even when idle | Slightly more battery use | Sleep when idle, before mobile |
| 14 | Echo detection compares pitch and velocity for 60 ms | A coincidental identical key press on the same device is ignored | Per-device setting, milestone 4 |
| 16 | The piano is held in memory, about 250 MB | Fine on a computer, too much for some phones | Streaming, before mobile |
| 17 | Long notes fade out after 7 to 12 s; the real strings ring longer | Audible only on very long held notes | Loops or longer files with streaming |
| 18 | No round robins: repeated notes at one velocity use the same recording | Fast repetitions can sound mechanical | Neighbouring recordings as alternates |
| 15 | Live notes held on the internal sound are released if a played note with the same key ends | Rare | Separate voices for live and playback, with the piano engine |
| 7 | Autosave runs on the message thread | Short pause on very large projects | Worker thread, phase 3 |
| 8 | Automation lanes cannot be edited from the keyboard | Accessibility gap | Phase 3 |
| 9 | Interface text is English only and not collected for translation | | Before beta |
| 10 | Very narrow windows are usable, but there is no phone layout | | Phase 9 |
| 11 | On Windows, the command-line tool may misread non-ASCII file names | The desktop app is not affected | Use wide arguments, with first Windows run |
