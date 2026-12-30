# Project format, version 3

A `.vaproj` file is one UTF-8 JSON object. Positions and lengths are ticks at 960 per quarter note.

| Key | Content |
|---|---|
| `format` | `"virtual-accompanist-project"` |
| `version` | `3` |
| `title` | Text |
| `score` | `ppq`, `nextNoteId`, `nextTrackId`, `tempo`, `meter`, `keys`, `markers`, `dynamics`, `hairpins`, `slurs`, `tracks` |
| `automation` | `values` (parameter to number) and `lanes` |
| `mixer` | `masterGainDb` |
| `performance` | `performer` (`literal` or `rules`) and `character` |
| `routing` | One entry per track that does not use the defaults: `track`, `output` (`id`, `name`; empty for the app), `channel` (0 to 15, or -1 as written), `transpose` |
| `transport` | `continue` (`nextBar`, `nextBeat`, `nextPhrase`, `currentPosition`, `beginning`) and `countInBars` |

Arrays inside `score` are positional to keep files small:

| Item | Order |
|---|---|
| tempo | tick, BPM, ramps to next point |
| meter | tick, numerator, denominator |
| key | tick, fifths (-7 to 7), minor |
| marker | tick, text |
| note | id, start, duration, pitch, velocity, release velocity, channel, articulations (sum of 1 staccato, 2 staccatissimo, 4 tenuto, 8 accent, 16 marcato, 32 fermata) |
| dynamic | tick, track (0 = all), name (`ppp` to `fff`, `sf`) |
| hairpin | start, end, track (0 = all), crescendo |
| slur | first note id, last note id |
| controller | tick, status byte, data 1, data 2 |

A lane is `{"parameter", "enabled", "points": [{"tick", "value", "shape"}]}`. The shape is `step`, `linear` or `bezier`;
Bezier points add `"handles": [x1, y1, x2, y2]`.

## Rules
- **Saving** writes a temporary file and then renames it over the old one.
- **Loading** checks every field. A damaged file is refused with a reason, never partly loaded.
- **Newer versions** are refused, because saving would lose what this version does not understand.
- **Unknown top-level keys** in a version this app can read are kept and written back.
- **Unknown automation parameters** are kept but have no effect; the app says so.
- **Upgrades** run one version at a time through `ProjectMigration` functions. Version 1 to 2 added routing, solo, character and transport. Version 2 to 3 added dynamics, hairpins, slurs and articulations.

Settings of MIDI devices belong to the computer, not the project. They are in `devices.json` in the application settings folder.
