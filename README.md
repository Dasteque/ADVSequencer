CARDPUTER ADV SEQUENCER

A generative MIDI sequencer for the **M5Stack Cardputer** (ESP32-S3), built around a **Roland SE-02**. It also drives an IK UNO Synth Pro, a Roland TB-3 and an M-VAVE FM-1 running SHRUB: chords and pads for SHRUB's synth voice and a full drum-pattern engine for its drum machine.

Pocket-sized, no computer needed: plug the Cardputer into the synth's MIDI IN, press Space and it plays.

<img width="970" height="830" alt="3d769c25-2e92-47e0-b52e-c8481f13f149" src="https://github.com/user-attachments/assets/d10ea7cd-1d2b-44a6-8bc8-f478e3849f0c" />

> Status: v18. Engines 1–4 and the drums have been used on real hardware for a long time; engines 5–9 are new in v18 and verified in simulation. There is no automated CI, so if a build fails on your toolchain, please open an issue.

## Demo

[![SE-02 Brain demo](https://img.youtube.com/vi/qD8-i7_Hqns/hqdefault.jpg)](https://youtu.be/qD8-i7_Hqns)

Video: https://youtu.be/qD8-i7_Hqns

## What it does

Ten engines: `1`–`9` and `0` for the drums.

| Key | Engine | What it is |
|-----|--------|------------|
| 1 | **Melody** | Dual Euclidean rhythm (layer A notes, layer B accents, phase drifting a step a bar) with a melodic walk through the scale: mostly steps, leaps answered by a step back, accents on root/third/fifth, the loop closing on root or fifth. |
| 2 | **Bass** | Riff bass: a one-bar riff per throw from the style's set (tech house, deep house, techno), varied in 1–4 steps, with its own ending every fourth bar. Ties, ghosts, dead notes, accents and slides. |
| 3 | **ML-185** | Stochastic stage sequencer inspired by classic analog stage sequencers. Every step is randomly Play, Rest, Slide or Skip. |
| 4 | **Acid** | TB-303 rules: weighted root/octave/b7/5th/3rd/2nd from the scale, 3–5 accents and 2–3 real slides a bar. Made for the TB-3 and SHRUB's 303 voice. Ported from JIANT. |
| 5 | **Electro** | Syncopated electro bass in three styles: Detroit/Drexciya, robotic (Kraftwerk/Cybotron), breakbeat. Short and dry, accents off the beat, its own ending every fourth bar. |
| 6 | **Turing** | After the Music Thing Turing Machine: a 16-bit loop that mutates. Energy sets how much: locked near 0, one or two notes a pass in the middle, constantly moving at the top. |
| 7 | **Arp** | A chord progression arpeggiated with one of 16 figures from JIANT (up, Alberti, Glass, pedal, trance gate, broken thirds ...), holes, ghosts and held notes kept bar after bar. |
| 8 | **Stabs** | Dub techno chord stabs: mostly one chord with a move in bar 4, short stabs on the off-beats, more of them with energy. Polyphonic. |
| 9 | **Pad** | Pads and atmospheres: slow chords with voice leading, common tones held over, high sparkle notes that energy lets in, slow filter and wavetable movement. On SHRUB it also sets the envelope and the reverb, chorus and delay. Polyphonic. |
| 0 | **SHRUB Drums** | 4-bar, 8-lane drum patterns for the SHRUB drum machine (FM-1, MIDI channel 10) in 16 club genres. Each throw also sets the kit. Generator ported from JIANT. |

All sequencer engines share one energy control that drives the filter cutoff, resonance, contour, envelope decay, cross-mod and delay, so a pattern gets more or less aggressive together with its sound.

## Hardware

- M5Stack Cardputer (ESP32-S3)
- A MIDI out circuit (TX on GPIO 1, RX on GPIO 2, 31250 baud, 5-pin DIN or TRS-MIDI type A/B depending on your breakout)
- Roland SE-02 (ch 1), IK UNO Synth Pro Desktop (ch 2), Roland TB-3 (ch 3), M-VAVE FM-1 with SHRUB (synth on ch 4, its 303 bass voice on ch 5). `Tab` switches the target synth: MIDI channel and CC map change together
- Optional: M-VAVE FM-1 with SHRUB firmware, drums on its DRUM CH (default 10)

## Build

You need the Arduino IDE (or arduino-cli) with:

- **arduino-esp32 core 2.0.17 or 3.x** (also the M5Stack board package 3.3.x). The clock timer code has a branch for each timer API.
- **M5Cardputer** library (pulls in M5Unified and M5GFX)

Build check: v18 compiles with the real toolchains, with the Arduino IDE's generated prototypes, against arduino-esp32 2.0.17 (gcc 8.4, ESP32S3 Dev Module, also linked) and 3.3.10 (gcc 14.2, M5Cardputer board), both USB modes, M5Cardputer 1.1.1 / M5Unified 0.3.1 / M5GFX 0.3.1. About 570 KB of flash and 46 KB of static RAM (the 65 KB screen buffer is allocated at start).

Steps:

1. Put every file from this repo in a folder called `Se02_Main` (the Arduino IDE requires the folder name to match the `.ino`).
2. Select the board *M5Stack-Cardputer* (or ESP32-S3 Dev Module with the matching settings).
3. Compile and upload.

## MIDI over USB (Cardputer ADV / Cardputer → FM-1 with SHRUB)

At power-on a boot menu asks for the MIDI output: **1 DIN** (every synth on TRS/DIN) or **2 USB+DIN**. In USB mode the Cardputer is a class-compliant USB-MIDI device, which SHRUB (v1.50+) accepts on the FM-1's USB-C in host mode. The SHRB and S303 profiles and the drums go over USB; SE-02, UNO and TB-3 stay on DIN; clock, start and stop go to both. The choice is remembered and picked automatically after 3 seconds. The header shows `USB` when the FM-1 is connected and `USB?` when it is not.

Arduino IDE settings for USB mode: **USB Mode: USB-OTG (TinyUSB)**, **USB CDC On Boot: Disabled**. Uploading then needs download mode (hold G0 while plugging in). Built with other settings, the sketch runs as before and option 2 is greyed out. Connection: a USB-C OTG adapter on the FM-1 and a normal cable to the Cardputer is the safe route; a direct C-to-C cable may or may not work depending on how the FM-1 port signals host mode. The FM-1 does not power the controller; the Cardputer runs on its battery.

## Controls

Hold **Fn** to see the key map for the current engine on screen.

```
Space          Play / Stop
1 .. 9         Melody / Bass / ML-185 / Acid / Electro / Turing / Arp / Stabs / Pad
0              SHRUB Drums
V              New pattern
B              Undo / redo the last V, F, Z or scale change
F              Flux: keep the idea, vary it
Z              Bass style / Electro style / Turing range / Arp figure / Stabs colour / Pad scene / Drum genre
E              Scale: the pattern stays, its notes move into the new scale
X              ML-185 RAW/SCALE, Arp rate 1/16 or 1/8, Pad chord entry (on the change or late)
C              Drum complexity 0-100
Tab            Target synth: SE-02 / UNO / TB-3 / SHRUB / SHRUB 303
M              Mute all
Up / Down      Energy
Left / Right   Root (Drums: genre)
- / =          Octave down / up
[ / ]          BPM
Shift+1..8     Save slot (while playing: kept in RAM, written to flash at Stop)
Ctrl+1..8      Arm a slot, Enter loads it (while playing: on the next 4-bar line)
R              Record a 4-bar take into the next sequencer (R again cancels)
Shift+R        Same, 8 bars
Fn+[ / Fn+]    Latency compensation
Fn+R           Latency to 0
Fn+M           Mute CC output
Fn+O           Flip the screen 180 degrees (remembered)
```

Save and load read the physical keys, so they work with Shift/Ctrl held (older versions checked `'1'` while the library reported `'!'`, and never saved). A slot stores the pattern, the bass riff with its bar-4 ending, the drums as their seeds and engines 6–9 as their structure (register, progression, rhythm, scene). Slots from v17 show OLD SLOT.

## How the engines work

### Melody (Euclidean rhythm, melodic walk)

Layer A is a 16-step Euclidean rhythm with a random number of hits, layer B a second Euclidean pattern of a different length that marks accents, and the pattern rotates by one step each bar. The pitches are a walk through the scale: mostly steps (a repeated note now and then, a third, rarely a leap of a fourth or fifth, every leap answered by a step back), accents pulled onto root, third or fifth, glide only on stepwise moves, and the last note of the loop on root or fifth so it lands back on the downbeat. `F` moves the phase and walks a new line over the same rhythm. Measured over 2000 patterns: every note in the scale, 2 % of moves wider than a seventh (35 % with the old note pool), 98 % of accents on chord tones.

### Bass (riffs)

Each throw picks a one-bar riff from the style's set, ported from JIANT's bass archetypes: offbeat, octave offbeat, bounce and pickups for tech house; walking, garage, Detroit, dub and long pedal notes for deep house; rolling 16ths, psy, EBM, dark 8ths and Nitzer-style figures for techno. Then 1–4 of its steps change the same way in every bar (a ghost on an off sixteenth, a root up the octave or to the fifth, a weak note dropped, a note moved a sixteenth), more with higher energy, so each riff is recognisable but never the stock version. Every fourth bar ends differently: a semitone approach slid into the one, an octave run, or a breath and a push. Tied notes are held, dead notes are one tick long, accents go out at velocity 112, slides as overlapping notes; note length follows the style (deep house longer, techno dry). `F` keeps the riff and throws a new variation and ending.

### ML-185 (stochastic stages)

Every step gets a random stage: Play 50%, Rest 20%, Slide 15%, Skip 15%. Play and Slide steps get a note and velocity (Slide adds glide). A Skip step produces nothing and does not retrigger the previous note. Notes come either from the chosen scale across two octaves (SCALE) or chromatically from the root up two octaves (RAW). `F` re-rolls notes and velocities but keeps the stage layout, and `V` re-rolls everything. Root changes transpose the existing pattern instead of regenerating it. The grid shows the stages: green Play, cyan Slide, red Skip.

### Acid

Ported from JIANT's `gen_acid`, which follows the TB-303's habits. Every step that plays picks a pitch from a weighted set taken from the current scale: root 55 %, octave 15 %, seventh 10 %, fifth 10 %, third 5 %, second 5 %. The beats always play, the other steps by chance (more of them with higher energy). Each pattern gets 3–5 accents (velocity 112, above SHRUB's accent threshold, and the accent opens the filter like on a 303) and 2–3 slides, a slide only between two played notes and its target sometimes jumping to the octave. A slide is played as overlapping notes, so the TB-3 and SHRUB's 303 voice slide for real and the SE-02 glides. `F` rethrows the pitches and keeps rhythm, accents and slides.

### SHRUB Drums

The pattern generator is ported from [JIANT](https://github.com/juanjiant-bit/JIANT) (`gen_drums`): every genre is a map of eight lanes (kick, snare, clap, closed hat, open hat, tom, rim, cowbell), each step a level, and a step hits when its level clears the density. On top come per-throw hat, open-hat and percussion lines from pools, hat accent cells, snare ghosts, bar 2 and 4 variations, and a fill on the fourth bar (roll, toms, drop, hat roll, linear, kick run, dub, break). Genres: house, deep, micro, tech house, techno, Detroit, dub techno, hypnotic, hard techno, electro, EBM, italo, breaks, UK garage, drum & bass, IDM.

Changes from JIANT: every random choice is a hash of (seed, step, lane), so the energy control sweeps the same groove denser or sparser, like the density knob on Grids, while kick, snare and clap stay where they are. Output is MIDI for SHRUB: notes on the drum channel with lanes mapped to SHRUB's GM drum notes (kick 1 or 2, snare 1 or 2, clap, hats, toms, rim, cowbell or FM percussion, chosen per throw), velocity above 100 for accents (SHRUB's accent threshold), and rolls as extra hits inside the step. Each throw also computes a kit from JIANT's kit tables (909, 808, click, industrial, dub, breaks), but nothing of it is sent yet: SHRUB sets drum levels only on its DRUMS page, and CC 20–31 are its synth oscillator controls, so sending them on channel 10 could move the synth when IN CH is OMNI. Once the MIDI numbers are confirmed on the unit, fill them into `LEVEL_CC` and `KNOB_ADDR` in `DrumGen.h` (CC or NRPN) and the kit goes out a couple of messages per clock tick.

### Electro

The riff machinery of Bass with its own sets. DREX: syncopated sixteenths with octave jumps (Drexciya, Detroit electro). ROBO: straight, mechanical figures (Kraftwerk, Cybotron). BRKS: space and pushes for breakbeat electro. Gate of 2 ticks, accents at velocity 112 that open the filter like the Acid accents, the same bar-4 endings as Bass. `Z` changes the style, `F` keeps the riff and varies it.

### Turing

A 16-bit register; step *i* reads it rotated by *i*. The low eight bits are the pitch, a degree across 1–3 octaves of the scale (`Z`), other bits decide the gate (the beats always play), accent and a slide between neighbouring degrees. At the start of every pass through the loop each bit may flip, with a chance of 30 % × (energy/127)²: under energy 8 the loop is locked, at 64 about one flip a pass, at the top a few. `V` throws a new register, `F` flips two or three bits by hand. The info line shows the register; the screen marks its bits above the steps.

### Harmony (Arp, Stabs, Pad)

Ported from JIANT's harmony code. Chord qualities are stacks of scale steps (triad, 7th, 9th, add9, sus2, sus4, 6th, fourths ...), progressions are scale degrees with a quality per chord: i7 pedal, i–VII, i7–VImaj7, i7–iv7, Kerri Chandler's iv7–i7, i–VI–III–VII, the trance i–VI–VII–iv, i–iv–VII–III, the Andalusian i–VII–VI–V (with a major V, so its leading tone is the only note outside the scale), the Aeolian VI–VII–i, the deep i7–IIImaj7–VII7–iv7 and i9–VImaj7–VII7–i9, and a few sus and add9 ones. A progression that would give a diminished chord in the current scale is not used (dorian's vi), and in the pentatonic scales the chords come from the natural minor. Each engine draws from its own set: Detroit and trance for the arp, dub techno for the stabs, deep and Detroit for the pads.

Voicing is JIANT's `gvoice`: every inversion and octave of the chord, and a spread version, is scored, and the cheapest wins. No seconds below G3, no muddy close third at the bottom, a span kept under a tenth, each voice near the same voice of the last chord, a shared tone held. PLANE voicing keeps one shape and moves it in parallel, which is how techno and dub stabs move. Measured over 18 000 chords: no diminished chord, no second below G3, nothing wider than two octaves, the pad voices moving 1.3 semitones on average between chords. On a synth with fewer voices the stack is thinned (the fifth goes first): UNO Synth Pro 3 notes, SE-02 and TB-3 the roots.

### Arp

JIANT's `gen_arp`: one of 16 figures over the chord's notes, each with its own order, rate, gate and gate mask (`Z`): UP, UPDN, DOWN, ALBRT (Alberti), GLASS, PULSE, SEQ, WALK, CYC3, CYC5, TRNC (trance gate x.xx.xx.), BROKN, OCTS, PEDAL, 3RDS, ZIGZG. The holes, ghost notes and held notes are a figure of the bar repeated bar after bar, with the fourth bar a little its own; the figure starts over on each chord. `X` halves the rate. `F` throws new holes, ghosts and ties over the same chords and figure.

### Stabs

Dub techno after JIANT's chord play: either the dub figure (a stab on the and-of-1, then one or two more from a set, another one at high energy) or off-beat stabs, the same every bar, a hit on a chord change, and a turn at the end of bar 4. The colour (`Z`: m7, m9, min, sus) replaces the progression's quality, and the chords move in parallel (PLANE). Short stabs (2–4 ticks). Energy adds stabs on odd steps; their places are fixed per throw, so energy makes the same groove denser instead of rerolling it. The filter sweeps once a phrase. On SHRUB a stab scene goes out with the pattern: no sustain, short release, delay 85 with feedback 82, reverb 60, so the stabs echo the way dub techno stabs do.

### Pad (atmospheres, built for SHRUB)

Chords from the deep and Detroit progressions, voiced CLOSE (DUB, DARK) or OPEN (AIR, GLASS), with the scene's colour on top (JIANT's voicing modes: DUB 7ths and 9ths, AIR add9 and sus2, DARK plain triads, GLASS fourths). A tone two chords share keeps sounding without a new attack (measured on i7–IIImaj7–VII7–iv7: 16 chord notes, 12 attacks). As in JIANT 0.9.17 the chord can enter on the change or an eighth, a beat or a beat and a half late (`X`), held to the next one. High single notes from the scale ("sparkles") sit between the chord changes; each has its own energy threshold, so turning energy up lets more in. The filter breathes once a phrase, deeper with energy.

On SHRUB (SHRB profile) the pad uses what the synth can do. It holds up to 4 chord notes plus a sparkle (SHRUB plays 8 notes; the filter is shared, so the filter movement moves the whole chord). Each scene (`Z`: DUB, AIR, DARK, GLASS) sets, through SHRUB's factory CC map: amp envelope (ENV1 attack 73, decay 75, sustain 78, release 72), resonance 71, detune A/B 28/29, FAT 79, noise 27, LFO 1 rate 76, reverb mix 91 with size 106 and decay 107, chorus 93, delay 94 with feedback 105, distortion 92. While it plays, the wavetable position of both oscillators (CC 20/21) drifts across the phrase. The scene goes out a couple of CCs per pass of the MIDI task, never in a burst. Fn+M (CC mute) leaves your own SHRUB patch alone.

On other synths the chord engines voice down: UNO Synth Pro 3 notes (paraphonic), SE-02 and TB-3 the chord roots. `Tab` re-voices the pattern for the new synth.

### SHRUB sound per engine

When the target is SHRUB (`Tab` → SHRB), every engine, not only Pad, sets its own sound through SHRUB's factory CC map and moves it while playing. The scene goes out on V, on an engine change, on Tab to SHRUB and after a load, a couple of CCs per pass; the movement uses ticks 1–3 of each step, so it never collides with the step's own CCs or the clock. Cutoff, resonance, ENV2 and drive stay with the energy control as before.

| Engine | Scene | Moves while playing |
|---|---|---|
| Melody | plucked envelope, light detune, delay and room | wavetable A over the phrase, deeper with energy |
| Bass | sub up, dry, compressor, a little distortion | sub level and distortion drive follow energy |
| ML-185 | phaser, some delay | wavetable B against the phrase |
| Acid | no sub, raw saw, distortion, short delay | distortion drive and delay rise with energy |
| Electro | short and dry, warped wave, phaser | wavetable A jumps to a new place each bar (new places on every V) |
| Turing | wide, long tails | wavetable A/B read from the shift register, so each mutation also changes the tone |
| Arp | short notes into delay and reverb | the FX filter sweeps once a phrase |
| Stabs, Pad | as before | as before |

On the 303 voice (`Tab` → S303) Acid, Electro and Bass set BASS WAVE (CC 89: saw for Acid and Bass, square for Electro) and the accent amount (CC 119), which then follows energy. SE-02, UNO and TB-3 get none of this. Fn+M (CC mute) sends nothing.

## Slots on stage

Saving writes to flash, and a flash write stops both cores for a few milliseconds (longer when the NVS page needs an erase), which would bend the clock. So a save made while playing stays in RAM: the popup says SAVED n*, the info line UNSTORED, and the slots go to flash the moment you press Stop (STORED). Switching the Cardputer off before Stop loses them.

A load while playing waits for the next 4-bar line (LOAD n >BAR1 on the info line). The MIDI task applies it between steps: the sounding note is released on its own synth first, so changing synth with a slot leaves nothing hanging. Root and octave moves while playing are applied by the MIDI task between steps too. Slots saved by an older firmware show OLD SLOT instead of failing silently.

## Battery

Wi-Fi and Bluetooth are never started, so the radio draws nothing. The firmware runs the CPU at 160 MHz (the timer, UART and USB clocks do not change), never sets up the speaker, amp, microphone or IMU, lets core 1 sleep between screen frames, and dims the backlight after 30 s without a key (any key brings it back, and still does its job).

The screen is drawn into a buffer and only the 5-row bands that changed are sent to the display: a step change sends about 15 of 135 rows, so the SPI transfer drops from about 13 ms to about 1.4 ms per frame.

The header shows the battery (one ADC read every 5 s, smoothed); hold Fn to see the voltage. While charging the voltage reads high, so the icon shows nearly full.

## Recording into another sequencer

R makes a clean take for a sequencer or DAW that follows the clock. From stop it sends Start, plays 4 bars (Shift+R: 8) and sends Stop exactly on the bar line, after 384 (768) clocks, with every note released. While playing, R arms the take: at the next 4-bar line the Cardputer sends Stop, then a fresh Start, so the receiver's bar 1 is the pattern's bar 1. The info line shows REC ARM, then REC 2/4. Arm the receiver for recording first. If it drops out of record on Stop, start the take from stop instead.

## Timing and architecture

The Cardputer is the clock master. A hardware timer ticks at 24 PPQN and only wakes a high-priority MIDI task on core 0; all MIDI output happens there, so drawing the screen on core 1 never touches timing.

- **Timer**: 40 MHz counts (0.6 ppm rounding; at 1 MHz counts 124 BPM drifted about 0.9 ms a minute). The timer is created by the MIDI task, so its interrupt lives on core 0 too. A BPM change is applied by the interrupt right after a tick, so no tick comes out short or long.
- **No lost clocks**: if the task is ever late, every pending tick still gets its own F8.
- **CC look-ahead**: the next step's CCs go out on ticks 4–5 of the current step (when the current note's gate is normally over), up to five per tick. At the step only the NoteOn leaves. Measured on a model of the DIN UART (31250 baud, 128-byte FIFO) with the real MIDI task code at high energy: NoteOns used to leave 0.5–0.7 ms after their clock on average and up to 7 ms late, now always 320 µs (exactly the F8 byte before them).
- **Running status** on DIN: a run of CCs costs 2 bytes each instead of 3. A fresh status byte is forced at start and every 4 bars.
- **Jitter meter**: hold Fn while playing; the bottom line shows how far the clock bytes deviate from the ideal grid and how late NoteOns leave after their tick (max over 2 s, microseconds, estimated from the UART FIFO fill).
- **Golden sync start**: Start, a 3 ms guard, step 0, then the timer is armed.

## Repository layout

```
Se02_Main.ino    Setup, main loop, timer ISR, MIDI task, save/load slots
Definitions.h    Types, constants, scales, device profiles, MIDI helpers, RNG, timbre model
Sequencer.h      Melody, Bass, ML-185 and Acid generators, dispatch, undo, step preparation
Engines.h        Electro, Turing, Arp, Stabs, Pad and the polyphonic note player
Interface.h      Cardputer UI rendering
DrumGen.h        SHRUB Drums engine (generator ported from JIANT, GPL-3.0)
UiKit.h          Digitakt-style monochrome UI widgets
UsbMidi.h        USB-MIDI device (TinyUSB MIDI class of arduino-esp32 2.x)
```

## Known limitations

- The SHRUB scene values (envelope, FX mixes) are chosen by ear from the parameter names in SHRUB's factory CC map; SHRUB's own value curves may make some scenes stronger or weaker than intended.
- No automated CI. Builds and behaviour are verified by hand on hardware, against arduino-esp32 2.x.
- SHRUB's drum voice knobs (tune, decay and so on) are not yet sent: their MIDI addresses are unpublished.
- CC 20–31 are assumed to follow SHRUB's voice order (kick 1, kick 2, snare 1, clap, snare 2, low tom, closed hat, high tom, cowbell, FM perc, open hat, rim). Check once and reorder `LEVEL_CC` if needed.

## Credits

The Turing engine follows the idea of Tom Whitwell's Turing Machine (Music Thing Modular). The drum generator, the harmony (chord qualities, progressions, voicing), the arp figures, the dub stab figure, the pad entry and several electro riffs are ported from JIANT by Juan Ignacio Antonucci (GPL-3.0-only). Roland, IK Multimedia, M-VAVE and Xfer Records product names are trademarks of their owners, and this project is not affiliated with them.

## License

GPL-3.0-only. `DrumGen.h` and `Engines.h` contain code and tables ported from JIANT, which is GPL-3.0-only, so the whole sketch is distributed under the same license. Add the GPL-3.0 text as `LICENSE`.

