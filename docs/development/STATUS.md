# Feature status, version 0.4.0

**Complete** = works and is tested. **Partial** = the listed part works. **Planned** = no code yet.

| Module | Status | What works | Not yet |
|---|---|---|---|
| Transport | Partial | PLAY, STOP, CONTINUE with five targets, count-in, start position | Repeats, recording |
| Central screen | Partial | Transport, position, tempo with tap and typing, dynamics, both hands, Humanize; everything else in its own window | Phone layout |
| Humanize | Partial | Rule-based performer, six characters, amount, automation of amount. **Not AI** | Trained models, morphing, pianist profiles, generated pedalling |
| MIDI devices | Partial | Several inputs and outputs, hot-plug, filter, transpose, forwarding, timing shift, monitor, panic. **Simulated devices only** | Clock, system exclusive, profiles, audio return |
| Routing | Partial | Each track to any device and channel | Matrix view, splits, merges, presets |
| Parts panel | Complete | Mute, solo, show, output, channel | |
| Score window | Partial | Two staves for piano, one for other parts, key and time signatures, voices, beams, ties, triplets; writing dynamics, hairpins, articulation, slurs, tempo, rit. and accel.; follows playback | Entering and moving notes, repeats, lyrics, ornaments, pedal signs, printing |
| Left and right hand | Partial | Separate loudness. Hands come from the track names or are worked out from the notes | Correcting a wrongly assigned note by hand |
| Virtual keyboard | Complete | 25 to 88 keys, mouse, touch, computer keys, live and playback display | |
| Piano roll | Partial | View, select, transpose, velocity, delete | Drawing and moving notes; showing performed timing |
| MIDI files | Complete | Formats 0 and 1 | Format 2 |
| Playback engine | Complete | Sample-accurate, tempo changes without cutting notes | |
| Project files | Complete | Format 3, opens projects from 0.1 on | Templates |
| Automation | Partial | Six parameters, three curve shapes | LFO, recording, scopes |
| Ensembles, musicians, setup assistant | Planned | Data model designed | |
| MusicXML, PDF recognition | Planned | | |
| Live following, accompaniment, practice | Planned | | |
| Piano Sound Engine | Partial | One concert grand: 5 layers, half-pedal, sostenuto, una corda, resonance, release noise, room | Other pianos, round robins, streaming, tuning and temperament, microphone positions |
| Plug-in host, mixer channels, mobile apps | Planned | | |
