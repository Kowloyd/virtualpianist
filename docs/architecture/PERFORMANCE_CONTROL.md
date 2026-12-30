# Central performance screen and transport

## State model
`Transport` (core) owns the musical logic. `PlaybackEngine` (audio thread) only knows samples. The screen shows what `Session::position()` and
`Transport::state()` report and keeps no copy that could disagree.

| State | Meaning | Available |
|---|---|---|
| Stopped | Start position chosen | PLAY |
| Playing | | STOP, PLAY (restarts) |
| Count-in | Clicks before the music | STOP |
| Waiting for Continue | Stopped with a place to go on from | PLAY, CONTINUE |

Recording is not listed because there is no recorder yet.

## Exact behaviour
- **PLAY** starts from the start position: the beginning, or where the user last clicked the ruler.
- **STOP** ends every note, lifts the pedals, and keeps the place.
- **CONTINUE** goes to the start of the next bar. The place counts from what the player *heard*, so audio latency is subtracted.
- **On a bar line:** if STOP falls within 0.1 s after a bar line, the player was reacting to the end of the previous bar. CONTINUE then starts with the bar that had just begun.
  STOP in bar 12 gives 13; STOP exactly as 13 begins also gives 13.
- In the last bar there is nothing to continue to, so CONTINUE is disabled.
- Other choices: next beat, next phrase, exact position, start position. Count-in: none or 1 to 4 bars, at the tempo of the bar that follows.
- Stopping during a count-in keeps the same target.
- Changing tempo, dynamics or Humanize between STOP and CONTINUE does not move the place, because it is stored in musical time.
- **Repeats** are not supported yet: MIDI files do not contain them. They arrive with MusicXML, as a play order that `Transport` follows.

## Controls and what they really do
| Control | Effect |
|---|---|
| Tempo number, -, +, Tap, Speed | All set `tempo.scale`. The score's own tempo changes stay in proportion |
| Level | Overall loudness on an S-shaped scale. Louder notes stay louder; nothing piles up at the maximum |
| Contrast | Widens or narrows differences around the piece's average loudness |
| Volume | Output level of the app, not of external pianos |
| Humanize, Amount, Character | The rule-based performer |

"Humanize Intensity" from the brief is not a separate control: it would do the same as Amount. "Pianist profile" appears when there is more than one performer to choose from.

## Humanize without a trained model
The screen says "Musical rules, not AI". The rules find the melody and phrases, shape tempo and loudness over each phrase, let the melody lead its chord,
breathe between phrases, and broaden the last bar. Nothing is random: the same settings always give the same performance. The six characters are six sets
of rule strengths. **Pedalling is not generated yet**; pedals in the file are kept and follow the rubato.

## Look
Black lacquer, graphite and string silver, after a photograph of the inside of a grand piano. The header draws 88 strings; each lights up while its key sounds. Brass marks what the player touches or should press next. Felt
red is used only for the play position, mute, and stopping everything. The artwork is drawn by the app; the photograph itself is not included.
