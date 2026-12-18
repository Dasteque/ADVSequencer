CARDPUTER ADV SEQUENCER

A generative MIDI sequencer and patch generator for the **M5Stack Cardputer** (ESP32-S3), built to drive a **Roland SE-02**. It also has a built-in **Volca Kick** pattern engine, which shares the same MIDI output.

Pocket-sized, no computer needed: plug the Cardputer into the synth's MIDI IN, press Space and it plays. It can also dream up a new SE-02 sound from scratch and learn what you like.

> Status: v16.x, used and tested on real hardware (Cardputer + SE-02 and FM1). There is no automated CI, so if a build fails on your toolchain, please open an issue.

## What it does

[![Demo](https://img.youtube.com/vi/qD8-i7_Hqns/hqdefault.jpg)](https://youtu.be/qD8-i7_Hqns)

Five engines, switched with keys `1`–`5`:

| Key | Engine | What it is |
|-----|--------|------------|
| 1 | **Melody** | Dual Euclidean polyrhythm. Layer A (16 steps, 5–12 hits) places notes, layer B (3–15 steps) places accents and picks notes from the pool. The phase drifts every bar. |
| 2 | **Bass** | Probability-matrix bass with three styles (tech-house, deep-house, techno). Kick-aware, offbeat-heavy, with ghost notes and weighted interval jumps. |
| 3 | **ML-185** | Stochastic stage sequencer inspired by classic analog stage sequencers. Every step is randomly Play, Rest, Slide or Skip. |
| 4 | **Brain** | Not a sequencer. It generates a full SE-02 patch (about 60 CC parameters) and uploads it over MIDI. |
| 5 | **Volca Kick** | A separate 32-step kick pattern generator for the Korg Volca Kick on MIDI channel 10, with its own UI and master/slave clock. |

All sequencer engines share one energy control that drives the filter cutoff, resonance, contour, envelope decay, cross-mod and delay, so a pattern gets more or less aggressive together with its sound.

## Hardware

- M5Stack Cardputer (ESP32-S3)
- A MIDI out circuit (TX on GPIO 1, RX on GPIO 2, 31250 baud, 5-pin DIN or TRS-MIDI type A/B depending on your breakout)
- Roland SE-02 on MIDI channel 1 (a Circuit profile is also built in, toggled with `Q`)
- Optional: Korg Volca Kick on MIDI channel 10

## Build

You need the Arduino IDE (or arduino-cli) with:

- **arduino-esp32 core 2.x.** The hardware timer code uses the 2.x `timerBegin(num, divider, countUp)` API. Core 3.x changed that API and will not compile this as it is.
- **M5Cardputer** library (pulls in M5Unified and M5GFX)

Steps:

1. Put every file from this repo in a folder called `Se02_Main` (the Arduino IDE requires the folder name to match the `.ino`).
2. Select the board *M5Stack-Cardputer* (or ESP32-S3 Dev Module with the matching settings).
3. Compile and upload.

## Controls

```
Space        Play / Stop
1 2 3 4 5    Engine: Melody / Bass / ML-185 / Brain / Volca
V            Fresh pattern (sequencers) or generate a patch (Brain)
F            Flux: soft-mutate the current pattern
Z            Bass style (TH/DH/TEK), or scale for other engines
E            Cycle scale: minor, dorian, pentatonic, tek
X            ML-185 note source: RAW (chromatic) / SCALE
C            Brain complexity: SAFE / BOLD / WILD
Left/Right   Root note (sequencers) or category (Brain)
Up/Down      Energy.  O + Up/Down = octave
Y / N        Brain: like / dislike the last patch
Q            Device profile (SE02 / Circuit)
M            Mute all     A  Mute CC output
[ ]          BPM (40–300)
9 0          Latency compensation, R = reset
Shift+1..8   Save slot     Ctrl+1..8  Load slot
```

In Volca mode, `E` toggles Euclidean mode, `Z` cycles sound modes, Space starts and stops, arrows and `O`+arrows adjust values. Keys `1`–`4` switch back to the SE-02 engines.

## How the engines work

### Melody (Euclidean + polyrhythm)

Layer A is a 16-step Euclidean rhythm with a random number of hits. Layer B is a second Euclidean pattern of a different length that marks accents. An 8-note pool is built from the root (root, root again, fifth, octave, then random scale tones in two octaves). Accented steps draw from the upper part of the pool, ordinary steps from the root-heavy lower part. Velocity gets accent and downbeat boosts, odd steps get a small micro-timing push, and some steps glide. The pattern rotates by one step each bar.

### Bass (probability matrix)

Each of the 16 steps has a hit probability. The offbeats (steps 2, 6, 10, 14) sit at 95%, and the kick steps are low or off, so the bass leaves room for the kick. Ghost notes fill the gaps at low probability and are pulled back in velocity and timing. Pitch comes from weighted intervals (unison, octave, fifth, minor third, minor seventh) with a rubber-band rule: after a jump, the next note returns to the root 90% of the time. Tech-house, deep-house and techno differ in density, interval weights, velocity range and micro-timing. Deep-house adds occasional glide, and techno adds a rumble velocity on the kick steps.

### ML-185 (stochastic stages)

Every step gets a random stage: Play 50%, Rest 20%, Slide 15%, Skip 15%. Play and Slide steps get a note and velocity (Slide adds glide). A Skip step produces nothing and does not retrigger the previous note. Notes come either from the chosen scale across two octaves (SCALE) or chromatically from the root up two octaves (RAW). `F` re-rolls notes and velocities but keeps the stage layout, and `V` re-rolls everything. Root changes transpose the existing pattern instead of regenerating it. The grid shows the stages: green Play, cyan Slide, red Skip.

### Brain (patch generator)

A five-layer pipeline produces the SE-02 parameters:

1. **Gaussian base**: per-category means and standard deviations measured from real SE-02 patches (bass, lead, pad, stab, drum, FX).
2. **Conditional deltas**: sync, saw and square waveform choices shift the related parameters.
3. **Physics constraints**: rules from *Synth Secrets* (for example, avoiding combinations that would be silent or painful).
4. **Personal learning**: Y and N ratings are stored in flash and bias future generations (clamped to ±40).
5. **Final mapping**: continuous values go to 0–127, discrete switches snap to the values the hardware actually uses.

Complexity (SAFE, BOLD, WILD) scales how far the generator wanders from the category mean. The CC map and the discrete values (range and waveform steps 0/25/51/76/102/127, sync 0/127, LFO wave and mode tables) come from logs captured on a real SE-02. CCs are uploaded one at a time with a 150 ms pause, which the SE-02 handles safely.

### Volca Kick

A port of the standalone Volca Kick Commander. 32-step patterns with density, probability, drive and decay controls, Euclidean or random generation, sound modes (warm, balanced, punchy, natural), 48 preset rhythms, and master or slave MIDI clock with a watchdog. It uses hardware Timer 1, while the SE-02 side uses Timer 0, and it stores its patterns in its own NVS namespace.

## Timing and architecture

- A hardware timer ticks at 24 PPQN. The ISR only notifies a high-priority MIDI task on core 0, and all UART writes happen there, so display work on the main loop never jitters the clock.
- Startup uses a "golden sync" sequence: the transport start, a 3 ms guard time, then step 0 is sent before the timer is armed, so the first note and the clock stay aligned.
- Per-step latency compensation (±999 µs) and micro-timing offsets are applied in the MIDI task.
- A CC cache removes duplicate controller messages.
- The SE-02 and Volca engines share one UART. Both ISRs and both MIDI tasks check the active engine, and switching engines stops the one that is leaving.

## Repository layout

```
Se02_Main.ino    Setup, main loop, timer ISR, MIDI task, save/load slots
Definitions.h    Types, constants, scales, device profiles, MIDI helpers, RNG, timbre model
Sequencer.h      Melody, Bass and ML-185 generators, mutation, step preparation
SoundEngine.h    Brain: CC map, 5-layer generator, discrete mapping, learning
data_brain_v15.h Statistics from real SE-02 patches
Interface.h      Cardputer UI rendering
VolcaEngine.h    Volca Kick engine in namespace Volca
```

## Known limitations

- No automated CI. Builds and behaviour are verified by hand on hardware, against arduino-esp32 2.x.
- A saved slot stores the engine number, so a slot saved while Volca is active comes back in Volca mode.
- In Volca mode, keys `1`–`4` leave the engine because the main loop's engine selector grabs them first, so the original parameter-select shortcuts are unreachable until they are remapped.
- Volca `init()` does not yet send the legacy initial CC 47 value.

## Credits

Patch statistics come from real SE-02 patches. Filter and envelope rules follow Gordon Reid's *Synth Secrets* series. Roland SE-02 and Korg Volca are trademarks of their owners, and this project is not affiliated with them.
