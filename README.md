# badtime

CPU-load MEGALOVANIA for macOS. Changes current draw on a schedule that may
excite board parts. No system audio path. Audible output is not guaranteed.

Music by Toby Fox (Undertale). See [ARRANGEMENT.md](ARRANGEMENT.md).

## Build

```bash
make
make test
make sanitize
```

Binary: `./badtime`

## Commands

```bash
./badtime probe
./badtime play intro
./badtime play megalovania
./badtime play intro --octave 1
./badtime scan --plan scan.csv
./badtime analyze scan.csv take.wav --save board.csv
./badtime play intro --profile board.csv
```

`probe` prints a five-second tone sequence, then plays it.  
`play intro` is four bars of the opening riff.  
`play megalovania` is a finite monophonic reduction (~64 s).

Without a board profile, playback prints `Acoustic output unverified.`

## Constraints

- C17, Apple Clang, `-pedantic-errors -Wall -Wextra -Werror`, `-O3` release
- Darwin: `mach_absolute_time`, `mach_wait_until`, timebase info
- No Core Audio, MIDI, bells, haptics, fans, helpers, or audio assets
- Unprivileged, foreground, normal priority; 4-minute run ceiling
- Ctrl-C / SIGTERM cancel; sleep/wake stops the run

## Verification layers

| Layer | Meaning |
| --- | --- |
| Timing tests | Scheduler deadlines, rests, preemption, cancel, suspend |
| Recorded pitch | Offline WAV + scan CSV → board profile |
| Audibility | Only a human ear on the machine |
