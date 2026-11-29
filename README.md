# Pulsar VCO — Workshop System Computer card

Pulsar synthesis (Curtis Roads, *Microsound*, pp. 137–157), in the spirit of the Disting mk4 Pulsar algorithm.
A single-cycle **pulsaret** (sine / triangle / saw, morphable) is restarted once per fundamental period and
followed by silence. The pulsaret rate (**formant**) sets timbre without changing pitch.

## Panel

```
 ┌─────────────────────────────────────────────────────────────┐
 │  [LED0] [LED1]      MAIN            [LED2] [LED3]           │
 │  out1   out2     ┌────────┐         trig   mask             │
 │  level  level    │  FREQ  │ page A                          │
 │                  │  MASK  │ page B                          │
 │                  └────────┘         [LED4] [LED5]           │
 │      X                Y             pageB  locked           │
 │   MORPH / WINDOW   FORMANT / MASK RANGE                     │
 │                                                             │
 │   Z switch:  UP / DOWN = page A     MIDDLE = page B         │
 │                                                             │
 │   CV1 = 1V/Oct fundamental      CV2 = 1V/Oct formant        │
 │   Audio Out 1 = pulsar          Audio Out 2 = pulsar -1 oct │
 │   Audio In, CV Out, Pulse In/Out: unused                    │
 └─────────────────────────────────────────────────────────────┘
```

| Control | Page A (Z up/down) | Page B (Z middle) |
|---|---|---|
| Main | Fundamental, 20 Hz – 16 kHz (exp.) | Number of pulsarets masked (0…N) per group of N |
| X | Morph: sine → triangle → saw | Window: rectangular / linear attack / linear decay / gaussian |
| Y | Formant frequency, 20 Hz – 16 kHz | N = masking group size, 0 – 99 |
| CV1 | +1 V/Oct to fundamental | — |
| CV2 | +1 V/Oct to formant | — |

## Patch notes

- **Low formant vs. fundamental:** formant below the fundamental truncates the pulsaret (duty > 100%).
  Formant above it shortens the pulsaret; silence fills the rest of the period.
- **Formant sweeps:** hold a pitch, sweep Y (or CV2 with an envelope/LFO) for vowel-like resonant sweeps.
- **Masking:** with N = 8 and Main at ~½, 4 of every 8 pulsaret are muted, evenly distributed (Bresenham pattern),
  giving sub-harmonic rhythmic textures. N = 0 disables masking.
- **Windows:** attack/decay windows make the pulsaret asymmetric and brighter/duller; gaussian is smoothest.
- **Audio Out 2** is the same engine at half the fundamental. By default it keeps the same formant, so the
  spectral character stays put while pitch drops. Build with `-DSUB_HALVES_FORMANT=1` to halve the formant too.
- **Knob pickup:** after switching page, knobs are locked (LED 5 on) until they reach the stored value.
  Page B starts at: no masking, rectangular window.
- Build with `-DFORMANT_FOLLOWS_FUNDAMENTAL=1` to make the Y knob a ratio (1×–800×) relative to the fundamental.

## Assumptions / notes

- The spec says "up or down determines function"; this card treats **Up and Down as the same page (A)** and Middle as page B.
- CV scaling assumes ±2048 ≈ ±6 V (12 counts/Q12-octave). Unpatched CV inputs are not normalised-detected;
  they are simply added as offsets (~0 when unpatched). Tune/calibrate if your unit differs.
- The fundamental retriggers the pulsaret at sample resolution (no sub-sample correction), so very high
  fundamentals may show slight aliasing/jitter.
- Audio is not DC-blocked; asymmetric windows with sparse pulsarets can carry a small DC component.
- Fixed-point only in `ProcessSample()`; floats are used solely to build tables in the constructor.

## Build

Locally:
```
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -DCOMPUTERCARD_DIR=/path/to/Workshop_Computer/<folder containing ComputerCard.h>
cmake --build build
# -> build/pulsar_vco.uf2
```
Hold BOOTSEL (or use the card's bootloader mode), copy the `.uf2` to the mounted drive.

GitHub: push the repo; the *Build Pulsar VCO* workflow clones `pico-sdk` and `Workshop_Computer`, builds, and uploads
`pulsar_vco-uf2` as a workflow artifact.
