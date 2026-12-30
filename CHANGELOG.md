# Changelog

## 0.4.0 (30 December 2026)
- Score window: the music as notation, following playback. Dynamics (ppp to fff, sf), crescendo and diminuendo, staccato, staccatissimo, tenuto, accent, marcato, fermata, slurs, tempo, ritardando and accelerando can be written in, and the piano plays them. Undo works for all of them.
- Separate loudness for the pianist's left and right hand, also available as automation.
- New main window with only the basic controls: transport, tempo, dynamics, Humanize. Score, piano roll, keyboard, parts, automation, MIDI devices, piano and audio are independent windows that remember their places.
- The photograph of a grand piano is now the background; its strings light up while their keys sound.
- Even timing on external pianos under Windows, whose ordinary timer is too coarse. Found by the first Windows build.
- Project format 3. Older projects open; older versions cannot open projects from 0.4.

## 0.3.0 (30 December 2026)
- A real piano: a recorded concert grand with five velocity layers, on all 88 keys, included with the application.
- Dampers with half-pedalling, sostenuto and una corda; string resonance; key and pedal noises; room sound.
- Piano panel: room, resonance, brightness and mechanical noise.
- A soft limiter keeps very loud passages from distorting harshly.
- The build on GitHub starts only by hand.

## 0.2.0 (30 December 2026)
- MIDI devices: several pianos and keyboards at once, hot-plug, per-device settings, monitor, all notes off.
- Each track can play on any connected device and channel.
- PLAY, STOP and CONTINUE from the next bar, with count-in and other targets.
- New central screen: tempo with tap and typing, dynamics level and contrast, Humanize, large position display.
- Rule-based Humanize with six characters. It is not AI.
- Playable on-screen keyboard; parts panel with mute, solo, visibility and routing.
- New look, inspired by the inside of a grand piano.
- Changed: dynamics now follow a curve that keeps contrasts, so levels other than 100% sound different from 0.1.
- Changed: tempo and edits during playback no longer cut sounding notes.
- Changed: MIDI keyboards are set up under MIDI devices instead of Audio settings; keyboards chosen in 0.1 need choosing again.
- Project format 2. Projects from 0.1 open; 0.1 cannot open projects from 0.2.

## 0.1.0 (30 December 2026)
First functional foundation.
- Shared C++20 core: MIDI files, tempo and meter maps, score model, automation, project files, undo, playback engine, offline rendering.
- Desktop application: piano roll, transport, tempo, dynamics and volume, automation lanes, autosave and recovery, MIDI and WAV export, MIDI keyboard input.
- Command-line tool for inspecting, converting and rendering.
- Unit, interface and sanitizer tests; CI definition for five platforms.
- Architecture, licensing register, roadmap and status documents.
