# Pulsar VCO — Workshop System Computer card

Pulsar synthesis (Curtis Roads, *Microsound*, pp. 137–157), in the spirit of the Disting mk4 Pulsar algorithm.
A single-cycle **pulsaret** (sine / triangle / saw, morphable) is restarted once per fundamental period and
followed by silence. The pulsaret rate (**formant**) sets timbre without changing pitch.

## Panel

```
 ┌───────────────────────────────────────────────────────────────┐
 │ [LED0] [LED1]        MAIN              [LED2] [LED3]          │
 │ out1   out2      ┌──────────┐          pulsaret pulsaret      │
 │ level  level     │  Z up    : OCTAVE C0..C5       on out1/out2│
 │                  │  Z down  : FINE TUNE (12 st)               │
 │                  │  Z mid   : MASK COUNT (0..N)  [LED4] [LED5]│
 │                  └──────────┘                   locked  Z-mid │
 │                                                               │
 │   X                                   Y                       │
 │   Z up/down : MORPH sine>tri>saw      Z up/down : FORMANT     │
 │   Z mid     : WINDOW                              5 Hz-22 kHz │
 │               rect|attack|decay|gauss Z mid     : MASK RANGE N│
 │                                                       0..99   │
 │   CV1 = 1V/Oct fundamental     CV2 = bidirectional formant    │
 │   Audio Out 1 = pulsar         Audio Out 2 = inverse mask     │
 │   Audio In, CV Out, Pulse In/Out: unused                      │
 └───────────────────────────────────────────────────────────────┘
```

| Control | Z up | Z down | Z middle |
|---|---|---|---|
| Main | Octave, 6 steps C0 (16.35 Hz) … C5 (523.25 Hz) | Fine tune, 12-semitone range (±6 st, centre = exact C) | Number M of pulsarets masked per group |
| X | Morph: clean sine → triangle → full saw | same as Z up | Window: rectangular / linear attack / linear decay / gaussian |
| Y | Formant 5 Hz – 22 kHz (independent of pitch) | same as Z up | Group size N, 0 – 99 |
| CV1 | +1 V/Oct to fundamental | | |
| CV2 | ± offset to formant (1 V/Oct, bidirectional) | | |

Pitch = octave + fine tune + CV1. All parameters stay active when their page is not selected.

## Patch notes

- **Random mask:** pulsarets are counted in groups of N. In each group exactly M are masked, at random positions
  (new random pattern each group). M = 0 → everything on Out 1; M = N → everything on Out 2; N = 0 → no masking.
- **Inverse outputs:** Out 1 plays the un-masked pulsarets, Out 2 plays the masked ones — together they always
  contain every pulsaret once. Mix them for the full train, or patch them to different voices/VCAs.
- **Formant vs fundamental:** formant below the fundamental truncates the pulsaret; above it shortens the
  pulsaret and leaves silence in the rest of the period. Sweep Y (or modulate CV2) for vowel-like resonances.
- **Windows:** attack/decay make the pulsaret asymmetric (brighter/duller); gaussian is the softest.
- **Knob pickup:** after switching page, a knob is locked (LED 4 on) until it reaches the stored value.
  Up ↔ Down share X and Y, so only Main needs pickup between those two.
- **Boot defaults:** octave C2, fine tune centre, no masking, rectangular window. The page selected at boot
  takes its three values directly from the knobs.

## Assumptions

- "Fine tune within 12 semitones" is implemented as ±6 semitones around the octave's C, with a small dead zone
  at centre so exact C is reachable. Build with `-DFINE_TUNE_BIPOLAR=0` for 0…+12 semitones instead.
- Z down and Z up both use X = morph and Y = formant (the spec only defined Main for Z down).
- CV scaling assumes ±2048 counts ≈ ±6 V. CV2 is 1 V/Oct (set `-DCV2_Q12_PER_COUNT=…` for a different depth).
  Unpatched CV inputs are not normalisation-detected; they simply add ≈ 0 V.
- The octave knob has hysteresis so it doesn't flutter between steps.
- Pulsaret retrigger is sample-accurate (no sub-sample correction); very high fundamentals can show slight aliasing.
- No DC blocker; asymmetric windows with sparse pulsarets can carry a little DC.
- `ProcessSample()` is fixed-point only (no float, no 64-bit, no division, no heap); floats only build tables
  in the constructor. The firmware is built `copy_to_ram`.

## Build

GitHub: put the repository contents at the repo root (`main.cpp`, `CMakeLists.txt`, `.github/workflows/build.yml`),
push, and download the `pulsar_vco-uf2` artifact from the *Build Pulsar VCO* workflow run.

Locally:
```
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -DCOMPUTERCARD_DIR=/path/to/Workshop_Computer/<folder containing ComputerCard.h>
cmake --build build        # -> build/pulsar_vco.uf2
```
