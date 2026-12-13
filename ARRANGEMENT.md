# Arrangement

MEGALOVANIA by Toby Fox (Undertale).

This tree holds an original monophonic reduction for `badtime`. It does not
ship any sheet-music PDF or recording.

## Reference

Contour was checked against NinSheetMusic piano transcription id 5055 when
available. That file is not downloaded or shipped. Check a lawful score copy
before extending the arrangement.

## Grid

- 120 BPM, 4/4
- 16-step bar; one step = 125 ms
- Intro fixture (count from zero):

Bar roots (MIDI): 62, 60, 59, 58

| attack step | 0 | 1 | 2 | 4 | 7 | 9 | 11 | 13 | 14 | 15 |
| pitch | R | R | 74 | 69 | 68 | 67 | 65 | 62 | 65 | 67 |
| gate (steps) | 1 | 1 | 1 | 1 | 1 | 1 | 2 | 1 | 1 | 1 |

`R` is the bar root. Untied gates keep 10% silent for articulation without
moving the next onset.

`badtime play intro` plays these four bars only.

## Full tune

Bar order for `play megalovania`:

1. Intro × 4
2. Verse A × 8 (shifting roots)
3. Verse B × 2
4. Intro contour × 4
5. Bridge × 2
6. Chorus × 4
7. Bridge × 2
8. Chorus × 4
9. Ending × 2

Lead only when parts would overlap. Phrase tables live in `src/score.c`.
A repeated intro is not the full tune.

## Octave

`--octave -1|0|1|2` shifts the whole piece by that many octaves. Notes are
not folded to local resonances one at a time.

## Analyzer heuristics

Thresholds (also in `src/analyze.c`):

- Lead-in SNR ≥ 6 dB vs control + idle
- Pitch present if target or 2nd/3rd harmonic ≥ 4× idle and ≥ 3 dB vs control
- Reject clipped audio, ambiguous alignment (< 1 dB between offsets), room
  tones, and fewer than three distinct repeatable pitches
- Pass 1 must match the reverse order learned on pass 0
- Rank octaves by duration-weighted coverage; tie-break on weakest important note
- Require the opening octave jump (MIDI 74 at the chosen shift)

Failure string: `No repeatable pitch response detected.`  
Unmeasured playback: `Acoustic output unverified.`
