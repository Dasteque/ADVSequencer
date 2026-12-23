# ADVSequencer

**A pocket generative MIDI sequencer and groovebox for the M5Stack Cardputer (ESP32-S3).** No laptop, no DAW: plug the Cardputer into a synth, press Space, and it writes and plays techno, electro and house parts live.

Built around a **Roland SE-02**, it also drives an IK UNO Synth Pro, a Roland TB-3 and the **M-VAVE FM-1** running **SHRUB** or **JIANT FM**, over DIN/TRS MIDI, USB-C or Bluetooth.

[![YouTube](https://img.shields.io/badge/YouTube-Watch%20the%20review-red?logo=youtube)](https://youtu.be/Z-uTCIp3reU)
![License](https://img.shields.io/badge/license-GPL--3.0-blue)
![Platform](https://img.shields.io/badge/platform-Cardputer%20%7C%20Cardputer%20ADV-orange)

> Status: v26. REC following the recorder's clock is new in v26, Settings (GO) and the manual (Esc) in v25, JIANT mode (boot option 4) in v24; these are verified in simulation only. Engines 1–4, the drums, the groovebox and the USB connection to SHRUB are tested on real hardware. There is no automated CI, so if a build fails on your toolchain, please open an issue.

## Video

[![I Turned a $60 Cardputer into a Generative Groovebox — video review](https://img.youtube.com/vi/Z-uTCIp3reU/maxresdefault.jpg)](https://youtu.be/Z-uTCIp3reU)

▶️ **Watch the review on YouTube: https://youtu.be/Z-uTCIp3reU**

Earlier demo: https://youtu.be/qD8-i7_Hqns

## Screenshots

![SE-02 Brain screens](docs/screenshots/overview.png)

| | |
|---|---|
| ![Boot menu](docs/screenshots/01_boot.png) | ![Melody engine](docs/screenshots/02_melody.png) |
| **Boot menu**: DIN, USB (FM-1), SHRUB groovebox, JIANT FM | **Melody**: dual Euclidean rhythm and a melodic walk |
| ![Acid engine](docs/screenshots/03_acid.png) | ![ML-185 engine](docs/screenshots/04_ml185.png) |
| **Acid**: 303 lines with accents and slides | **ML-185**: 8 stochastic stages, after 3st's ML-185 |
| ![Stabs engine](docs/screenshots/05_stabs.png) | ![Grids drums](docs/screenshots/06_grids.png) |
| **Stabs**: dub techno chords | **Drums**: 16 genres + Mutable Instruments Grids |
| ![JIANT chords track](docs/screenshots/11_jiant_chords.png) | ![JIANT acid track](docs/screenshots/12_jiant_acid.png) |
| **JIANT mode**: six tracks, T4 chords | **JIANT mode**: T6 acid line |
| ![Groovebox bass](docs/screenshots/13_groove_bass.png) | ![REC waiting](docs/screenshots/10_rec.png) |
| **Groovebox**: the bass written against the kick | **REC**: follows the recorder's clock, 16/32/64 bars |
| ![Settings](docs/screenshots/07_settings.png) | ![Energy saving](docs/screenshots/08_energy.png) |
| **Settings** (GO): Bluetooth, MIDI channels, energy saving | **Energy saving**: dimming, battery trend, time left |
| ![Manual](docs/screenshots/09_manual.png) | |
| **Manual** (Esc): a page for every engine | |

The screenshots are drawn by the firmware's own UI code, rendered on a PC.

## Modes at a glance

| Boot option | Mode | Output |
|---|---|---|
| 1 **DIN** | Ten engines for any synth, Tab picks the synth (channel + CC map) | DIN/TRS |
| 2 **USB** | The same, the FM-1 / SHRUB on USB-C, the others on DIN | USB + DIN |
| 3 **GRV** | SHRUB groovebox: drums, bass and synth from one drum style | USB (or DIN) |
| 4 **JNT** | JIANT FM groovebox on all six tracks: drums, bass, lead, chords, arp, acid | USB (or DIN) |

Everywhere: energy on Up/Down or by tilting the Cardputer ADV, automation on/off (I), mutes, undo, 8 slots, Bluetooth MIDI, REC into a recorder, a manual on Esc.

## What it does

Ten engines: `1`–`9` and `0` for the drums.

| Key | Engine | What it is |
|-----|--------|------------|
| 1 | **Melody** | Dual Euclidean rhythm (layer A notes, layer B accents, phase drifting a step a bar) with a melodic walk through the scale: mostly steps, leaps answered by a step back, accents on root/third/fifth, the loop closing on root or fifth. |
| 2 | **Bass** | Riff bass: a one-bar riff per throw from the style's set (tech house, deep house, techno), varied in 1–4 steps, with its own ending every fourth bar. Ties, ghosts, dead notes, accents and slides. |
| 3 | **ML-185** | Stochastic stage sequencer after 3st's ML-185 (Max for Live): 8 stages with pitch, velocity, length 1–8 and a mode (none, one hit, every pulse with a division, held). RAW, SCALE or GATE, probability and ratchets. |
| 4 | **Acid** | TB-303 rules: weighted root/octave/b7/5th/3rd/2nd from the scale, 3–5 accents and 2–3 real slides a bar. Made for the TB-3 and SHRUB's 303 voice. Ported from JIANT. |
| 5 | **Electro** | Syncopated electro bass in three styles: Detroit/Drexciya, robotic (Kraftwerk/Cybotron), breakbeat. Short and dry, accents off the beat, its own ending every fourth bar. |
| 6 | **Turing** | After the Music Thing Turing Machine: a 16-bit loop that mutates. Energy sets how much: locked near 0, one or two notes a pass in the middle, constantly moving at the top. |
| 7 | **Arp** | A chord progression arpeggiated with one of 16 figures from JIANT (up, Alberti, Glass, pedal, trance gate, broken thirds ...), holes, ghosts and held notes kept bar after bar. |
| 8 | **Stabs** | Dub techno chord stabs: mostly one chord with a move in bar 4, short stabs on the off-beats, more of them with energy. Polyphonic. |
| 9 | **Pad** | Pads and atmospheres: slow chords with voice leading, common tones held over, high sparkle notes that energy lets in, slow filter and wavetable movement. On SHRUB it also sets the envelope and the reverb, chorus and delay. Polyphonic. |
| 0 | **SHRUB Drums** | 4-bar, 8-lane drum patterns for the SHRUB drum machine (FM-1, MIDI channel 10) in 16 club genres, plus **GRIDS** (Mutable Instruments' drum map, X/Y, Euclid, chaos). Each throw also sets the kit. Generator ported from JIANT. |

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
- **NimBLE-Arduino** by h2zero, for Bluetooth MIDI (optional: without it the rest works)

Build check: v20 compiles with the real toolchains, with the Arduino IDE's generated prototypes, against arduino-esp32 2.0.17 (gcc 8.4, ESP32S3 Dev Module, also linked) and 3.3.10 (gcc 14.2, M5Cardputer board), both USB modes, M5Cardputer 1.1.1 / M5Unified 0.3.1 / M5GFX 0.3.1. About 570 KB of flash and 46 KB of static RAM (the 65 KB screen buffer is allocated at start).

Steps:

1. Put every file from this repo in a folder called `Se02_Main` (the Arduino IDE requires the folder name to match the `.ino`).
2. Select the board *M5Stack-Cardputer* (or ESP32-S3 Dev Module with the matching settings).
3. Compile and upload.

## MIDI over USB (Cardputer ADV / Cardputer → FM-1 with SHRUB)

At power-on a boot menu asks for the mode: **1 DIN** (every synth on TRS/DIN), **2 USB+DIN** or **3 GRV**, the SHRUB groovebox (see below; on USB when the build has USB-MIDI, otherwise on DIN). In USB mode the Cardputer is a class-compliant USB-MIDI device, which SHRUB (v1.50+) accepts on the FM-1's USB-C in host mode. The SHRB and S303 profiles and the drums go over USB; SE-02, UNO and TB-3 stay on DIN; clock, start and stop go to both. The choice is remembered and picked automatically after 4 seconds. The header shows `USB` when the FM-1 is connected and `USB?` when it is not.

Arduino IDE settings for USB mode: **USB Mode: USB-OTG (TinyUSB)**, **USB CDC On Boot: Disabled**. Uploading then needs download mode (hold G0 while plugging in). Built with other settings, the sketch runs as before and option 2 is greyed out. Connection: a USB-C OTG adapter on the FM-1 and a normal cable to the Cardputer is the safe route; a direct C-to-C cable may or may not work depending on how the FM-1 port signals host mode. The FM-1 does not power the controller; the Cardputer runs on its battery.

## Groovebox (boot option 3)

One FM-1 with SHRUB as a whole groovebox: three parts play together, each on its own SHRUB input.

| Window | Plays | Channel |
|---|---|---|
| BAS | SHRUB's 303 bass voice: a bass line written against the kick | 5 (S303) |
| SYN | SHRUB's synth voice: Stabs, Pad, Arp or Melody | 4 (SHRB) |
| DRM | SHRUB's drum machine | 10 |

The **drum style leads**. Choosing a style (Z or Left/Right in DRM, 16 styles from HOUSE to IDM) sets the bass's three patterns, how the bass treats the kick, its register and gate, the progressions, the scale, the synth part and the 303 voice's sound. Generation runs in that order: drums, then the harmony, then the bass (it reads the kick and the chords), then the synth part on the same chords. Melody and Arp leave room where the bass starts a note off the beat. Each style has three bass patterns (Z), but a pattern is only the rhythm's skeleton: every V on BAS writes a new riff on it (now and then the octave, fifth, seventh or third instead of the root, a weak note left out, a ghost after a note), repeated bar after bar with bars 2 and 4 answering a little differently, and on half the throws a turnaround in bar 4 (fifth, seventh, a semitone under the root) into the loop. Pulsing patterns (ROLL, ITA16, PSY, EBM, SYNTW) keep their pulse and vary only root, octave and fifth. F keeps the riff and changes which steps of bars 2 and 4 answer. A bass note rings into the gap before the next one (70–95 % of it, by the style; at least 5/6 of a 16th); ghost notes stay short, ties and slides hold as before. The drums keep a steady 8th-note hat grid (only the 16ths in between are thinned), take a pooled hat pattern only if it suits the style (no tresillo hats in house or techno), never put a closed and an open hat on one step (SHRUB's choke would cut the open one), and energy sweeps the density over its whole range: at 0 the 16th hats go, near 0 the off-beat ones too. Arp and Melody give way to the bass only where the bass line has room; over a rolling bass they lock with it.

Each part keeps its own seeds. A new drum groove keeps the bass line's identity and refits it to the new kick; a new bass leaves drums and synth alone.

How the bass treats the kick (X in BAS), after JIANT's kick rules:
- **ANSWER**: the kick's steps belong to the kick, the bass rests there and answers between.
- **SUSTN**: the bass plays through, softer and without accent under the kick (a sidechain written in the notes).
- **LOCK**: the bass rests on the kick and may hit the step right after it.
- **DOUBLE**: the bass may double the kick where it would rest.

The ACID pattern runs through the kick, as a 303 line does (only SUSTN and DOUBLE touch it).

```
Tab            Window: BAS -> SYN -> DRM (same order as the mute keys A S D) (header: the style and the three parts)
V              New pattern for the window's part, in the style
V held         New drums, bass and synth together, in the style
A / S / D      Mute bass / synth / drums at once: no new note is sent, the sounding one finishes
M              Mute all
Z              DRM: style   BAS: bass pattern (the style's three, then ACID)   SYN: part (Stabs Pad Arp Melody)
X              DRM: complexity   BAS: kick rule   SYN: the part's sound (stab colour, pad scene, arp figure)
F              SYN / DRM: flux   BAS: a new variation of the same line
C              BAS / SYN: scale
Up / Down      Energy for all three parts
Left / Right   DRM: style   SYN: root (a semitone; the bass follows the key)   BAS: bass octave -2..+2 (kept in the slot)
- =  [ ]       Octave, BPM
B              Undo the last V
Shift / Ctrl+1..8   Save / load: the groovebox keeps its own 8 slots (drums, bass and synth together)
```

The SHRUB settings it expects: IN CH 4, BASS CH 5, DRUM CH 10.

## JIANT mode (boot option 4)

A groovebox for [JIANT FM](https://github.com/juanjiant-bit/JIANT) on the M-VAVE FM-1, on all six of its tracks. It is its own boot mode: the other modes and engines are unchanged. Everything goes to the FM-1 over USB (DIN in a build without USB-MIDI), or over Bluetooth when a BLE device is connected.

| Track | Window | Channel | Part |
|---|---|---|---|
| T1 | DRM | 1 | the drum generator (17 styles incl. Grids), GM notes 35–81 |
| T2 | BAS | 2 | the groovebox bass, written against the kick |
| T3 | SYN | 3 | lead: Melody, ML-185 or Turing (Z) |
| T4 | CHD | 4 | chords: STAB, OFFBEAT, PUMP, DUB, PAD, SYNC (Z); triad, 7th, sus, open (X); gate (C) |
| T5 | ARP | 5 | arpeggio: up, down, up-down, random, pedal (Z); 1/16, 1/8, 1/32 (X); 1–3 octaves (C) |
| T6 | ACD | 6 | acid line: density (Z), slides (X), accents (C) |

All parts share the groovebox's harmony: the drum style picks the progression, the scale and the parts' defaults; C on BAS or SYN changes the scale, Left / Right on SYN the root. Chords, arp and acid read the chord at the moment they play, so a new progression is heard on the next note.

On the FM-1: set **MENU > ROUTE** to **CH1-6** (track N listens on channel N), keep the DRUM engine on T1, and set the clock to follow the input the Cardputer is on (USB, TRS, or USB+BT).

Keys: **Tab** T1 → T6, **1–6** mute a track (the sounding note finishes), **M** all, **V** new part of the window, **V held** everything, **F** vary, **B** undo, **Z / X / C** the window's settings, **Left / Right** octave (root on SYN, style on DRM), **Up / Down** energy, **P** Program Change to the window's track. Slots (Shift / Ctrl + 1–8) are JIANT mode's own.

Automation (on with **I**, off at boot): CC102 (cutoff) follows energy on T2–T6, with a slow movement on chords and arp and the accents opening the acid; CC103 (resonance) and CC104 (drive) once a bar. Nothing goes to the drum track (JIANT uses CC16–23 there for the engine's values). In manual mode Up / Down and the tilt move CC102 of the window's track; on the DRM window, of all five melodic tracks. JIANT's cutoff curve is not documented: the range (energy 0 → CC 25, 127 → CC 120) is a first guess to tune by ear.

## Settings (GO)

**GO** opens Settings: a list of pages, each opened with **Enter** or **Right**. **Up / Down** move, **Left / Right** change a value, **Esc** (the `` ` `` key) or **Del** goes back, **GO** closes from anywhere. The music keeps playing.

- **BLUETOOTH**: on/off, scan, route, disconnect / forget, the devices found (see below).
- **MIDI**: **SYNTH CH** and **DRUM CH**, each **ORIGINAL** or channel 1–16. ORIGINAL is our default: the synth profile's channel (Tab: SE-02 1, UNO, TB-3, SHRUB 4, S303 5) and SHRUB's drum channel 10. Another channel moves the notes and the CCs of engines 1–9 (synth) or engine 0 (drums) there; Tab still picks the CC map. Changing it stops what sounds on the old channel first. The groovebox and JIANT mode keep their fixed channels. Kept in flash.
- **ENERGY SAVING**: brightness, LED, **DIM AFTER** (10 s, 30 s, 1 min, 2 min, never) and **DIM TO** (dark, 5 %, 15 %); any key wakes the screen and still does its job. Below: the battery's voltage and level, its **trend** (one reading a minute; after 5 minutes the %/h and the time left, or CHARGING when it rises) and the time since power-on. The Cardputer can't tell charging directly, so the trend is how it shows.
- **MIDI MAPPING**: coming: your own CC map per synth, learned from its knobs or typed in, with a manual page.

## Manual (Esc)

**Esc** (the `` ` `` key) opens the manual of what is on screen: the engine (Melody … Pad, Drums, Grids when it is the genre), the groovebox window (BAS, SYN, DRM) or the JIANT track (T1–T6). What it does and its keys, then the keys that work everywhere. **Up / Down** scroll, **Left / Right** a page, **Esc** or **Del** close. The music keeps playing. Fn held still shows the key map.

## RGB LED

The Cardputer's LED (GPIO21) shows, at about a quarter of its brightness:

- **tilt on (Opt):** the energy, green at 0, then yellow, orange, red at 127;
- **Bluetooth on, not connected:** slow blue blink (1 Hz);
- **connected, nothing being sent:** steady blue;
- **sending** (packets in the last 150 ms, so all the time while playing, the clock goes out): fast blue blink;
- otherwise off. When the tilt and Bluetooth are both on, the tilt colour wins.

**Cardputer-ADV: the LED and the backlight share power.** The Stamp-S3A's LED (data GPIO21) gets its power from GPIO38, which is also the display backlight, dimmed by a 256 Hz PWM. Under 100 % the LED loses power every cycle and forgets its colour (dark, or dim with green flashes). A faster PWM was tried (v22): the backlight driver doesn't take it and the screen goes dark under 100 %. So with **LED ON the screen goes to 100 % while the LED has something to show** (Bluetooth on or the tilt on) and back to your brightness when it hasn't; that costs battery. LED OFF keeps your brightness always.

LED OFF / ON in Settings > Energy saving (Enter or Left/Right). It flashes white for half a second at power-on and when switched on, so you can see it works. It is driven straight through the core's `neopixelWrite` on GPIO21, so it works with any M5Unified version (M5.Led only knows the Cardputer's LED from 0.3.1 on).

## Manual mode (I)

The device **boots in manual mode**: no automation goes out until you turn it on. **I** switches the automation on; while it runs, the header shows the **A** badge, and the whole automation picture (step CCs, the SHRUB scene, the groovebox's 303 voice) goes out fresh at that moment. **I** again turns it off: the sequencer sends only its notes and their velocity, no CC at all (no cutoff or resonance per step, no tail, no scenes, no LFO, no drum kit levels, nothing on the groovebox's 303 voice). Energy then becomes a hand on the filter: **Up / Down** or the **tilt** (Opt) send the cutoff, and only when you move it. On SHRUB it follows the part's energy curve (closed at 0, the base at 64, at least an octave above it at 127); on other synths the energy itself is the CC; in the groovebox the 303 voice's BASS CUT moves with it. Switching engine, mode (Z/X/C), a new pattern (V/F), a style or loading a slot sends nothing in manual mode; V also leaves the energy where you put it. The new curve goes out with your next move. Fn+M is the same switch.

## SHRUB presets (P)

**P** opens the preset window: the number (001–128) big, the neighbours small. Left / Right one preset, Up / Down ten (both wrap). The choice goes to SHRUB as a Program Change (0–127 = 001–128) on its synth channel (IN 4) 250 ms after the last move, so scrolling doesn't load every preset on the way; Enter sends at once, P closes (sending a choice still waiting). After the change the firmware sends its own CCs again (cutoff, resonance, tail, scenes), as before. The last preset is kept in flash. SHRUB has to accept Program Change on its MIDI input (not checked on the unit yet). The Cardputer doesn't read which preset the FM-1 is on.

## Tilt → energy (Opt, Cardputer-ADV)

**Opt** switches it on and off (TILT ON / TILT OFF; the ENRG knob then reads TILT). The Cardputer-ADV's BMI270 sensor reads the angle between the Cardputer and the table: lying flat is energy 127, standing upright 0, on any edge; in between it follows the angle, with 10° of dead zone at each end so both ends are easy to hit. It smooths over about 0.2 s, and while you shake or move it fast (the reading far from 1 g) it keeps the last value. While tilt is on, Up/Down don't change energy. The drums (and the groovebox drums) are built from energy, so they are rebuilt when the angle has really moved, at most once a bar. The original Cardputer has no sensor: Opt shows NO GYRO. Not saved: it's off at power-on.

## Bluetooth MIDI (BtnGO menu)

The **GO** button (the small one on the side, G0) opens Settings; Bluetooth is its first page. GO again closes it. The music keeps playing meanwhile; the other keys wait until the menu is closed.

```
BLUETOOTH   ON / OFF (kept in flash; OFF stops the radio and frees its memory)
SCAN        4 s in the background; MIDI devices first, then by signal (RSSI)
ROUTE       BLE ONLY: the FM-1's traffic goes over Bluetooth instead of USB/DIN
            BLE + USB/DIN: both (only when they are different devices, or you get every note twice)
DISCONNECT  drop the link (FORGET when not connected: no more auto-reconnect)
LED         OFF / ON (SCREEN 100% while it shows something): the RGB LED (below)
BRIGHTNESS  < > or ENTER: display backlight in 5 steps (16 .. 100 %); both kept in flash
device rows ENTER connects; * marks the connected one
^ v  move     ENTER  select     GO  close
```

What goes over Bluetooth is the FM-1's traffic: the SHRB and S303 profiles, the SHRUB drums, the groovebox, and clock/start/stop (clock also stays on DIN for the other synths). SE-02, UNO and TB-3 stay on DIN. The header shows ` BLE` (or ` BLE+`) where it showed ` USB`. The last device is remembered and reconnected at power-on and whenever the link drops (every 5 s). The menu's bottom line shows the connection interval, packets sent and anything lost.

It is standard BLE-MIDI: the Cardputer is the central and writes without response to the MIDI characteristic, with a connection interval of 7.5–15 ms. Every message carries the millisecond the MIDI task sent it, so the receiver can keep the spacing even though Bluetooth delivers in bursts. The MIDI task only drops messages into a lock-free queue; a separate task on core 1 packs them (several per packet) and writes them every 2 ms, so the clock never waits for the radio.

On SHRUB: GLOBAL → PORTS → BLUETOOTH ON (the first time the FM-1 restarts once); it appears as `SHRUB-XXXX`. SHRUB plays Bluetooth MIDI a fixed time after its timestamp (about 19 ms), so next to DIN synths it sounds that much later.

Needs the library **NimBLE-Arduino** by h2zero (Library Manager; checked with 2.6.1); the sketch includes it at the top of Se02_Main.ino. Without the library, set `#define SE02_BLE 1` there to 0 and the rest builds; the menu then says Bluetooth isn't built in. With it the firmware is about 850 KB (default partition is fine); static RAM stays around 48 KB.

## Controls

Hold **Fn** to see the key map for the current engine on screen.

```
Space          Play / Stop
1 .. 9         Melody / Bass / ML-185 / Acid / Electro / Turing / Arp / Stabs / Pad
0              SHRUB Drums
V              New pattern
B              Undo / redo the last V, F, Z or scale change
F              Flux: keep the idea, vary it
Z / X / C      The engine's parameters: Z the main one, X and C the extras (table below)
Tab            Target synth: SE-02 / UNO / TB-3 / SHRUB / SHRUB 303
M              Mute all
Up / Down      Energy
Left / Right   Root (Drums: genre)
- / =          Octave down / up
[ / ]          BPM
Shift+1..8     Save slot (while playing: kept in RAM, written to flash at Stop)
Ctrl+1..8      Arm a slot, Enter loads it (while playing: on the next 4-bar line)
R              REC: stop, follow the recorder's clock + Start, play 16/32/64 bars (R again cancels)
R held         The REC window: length, count-in, the end
Fn+[ / Fn+]    Latency compensation
Fn+R           Latency to 0
Fn+M           Automation on/off (same as I)
Fn+O           Flip the screen 180 degrees (remembered)
GO (side key)  Bluetooth menu
P              SHRUB preset window (below)
I              Automation on/off (off at boot; A badge = on); same switch as Fn+M
Opt            Tilt -> energy on/off (Cardputer-ADV gyro): flat = max, standing up = 0
Fn+L           SHRUB LFO1 mode: FREE (Hz) or SYNC (BPM switch on in the preset), remembered
```

Every engine, the same three keys (scale always takes the next free one; a scale change keeps the pattern and moves its notes into the new scale):

```
engine    Z          X            C
Melody    scale      -            -
Bass      style      scale        -
ML-185    RAW/SCALE/GATE  scale  PLAIN/PROB/RATCH   (Shift+C length 16/FREE, Up/Down RAW octave)
Acid      scale      -            -
Electro   style      scale        -
Turing    range      scale        -
Arp       figure     rate 1/16-8  scale
Stabs     colour     scale        -
Pad       scene      chord entry  scale
Drums     genre      complexity   -        (GRIDS: X = MAP/EUCLID, C = chaos, Left/Right X, Shift+Left/Right Y)
groovebox DRM: Z style, X complexity   BAS: Z pattern, X kick rule, C scale   SYN: Z part, X sound, C scale
```

E does nothing any more (it was the scale).

Save and load read the physical keys, so they work with Shift/Ctrl held (older versions checked `'1'` while the library reported `'!'`, and never saved). A slot stores the pattern, the bass riff with its bar-4 ending, the drums as their seeds and engines 6–9 as their structure (register, progression, rhythm, scene). Slots from v17 show OLD SLOT.

## How the engines work

### Melody (Euclidean rhythm, melodic walk)

Layer A is a 16-step Euclidean rhythm with a random number of hits, layer B a second Euclidean pattern of a different length that marks accents, and the pattern rotates by one step each bar. The pitches are a walk through the scale: mostly steps (a repeated note now and then, a third, rarely a leap of a fourth or fifth, every leap answered by a step back), accents pulled onto root, third or fifth, glide only on stepwise moves, and the last note of the loop on root or fifth so it lands back on the downbeat. `F` moves the phase and walks a new line over the same rhythm. Measured over 2000 patterns: every note in the scale, 2 % of moves wider than a seventh (35 % with the old note pool), 98 % of accents on chord tones.

### Bass (riffs)

Each throw picks a one-bar riff from the style's set, ported from JIANT's bass archetypes: offbeat, octave offbeat, bounce and pickups for tech house; walking, garage, Detroit, dub and long pedal notes for deep house; rolling 16ths, psy, EBM, dark 8ths and Nitzer-style figures for techno. Then 1–4 of its steps change the same way in every bar (a ghost on an off sixteenth, a root up the octave or to the fifth, a weak note dropped, a note moved a sixteenth), more with higher energy, so each riff is recognisable but never the stock version. Every fourth bar ends differently: a semitone approach slid into the one, an octave run, or a breath and a push. Tied notes are held, dead notes are one tick long, accents go out at velocity 112, slides as overlapping notes; note length follows the style (deep house longer, techno dry). `F` keeps the riff and throws a new variation and ending.

### ML-185 (stochastic stages)

After **ML-185 by 3st** (Max for Live, "heavily inspired by RYK's M-185" for the Roland System 100m), its logic rebuilt from the device; nothing of the patch is copied. Eight **stages**; each has a pitch (−36…+35 semitones around the centre, root + 2 octaves: C2 → C4), a velocity (0–126), a **length** of 1–8 sixteenths and a **mode**: `0` no trigger, `I` one trigger on the stage's first pulse, `II` a trigger on every pulse thinned by the stage's **division** (1 every pulse, 2 the 1st 3rd 5th…, 3 the 1st 4th 7th…, 4 the 1st 5th…), `I-` one trigger held as long as the stage lasts. **V** is 3st's Random: every stage's pitch (uniform over six octaves, chromatic) and velocity (uniform 0–126), the layout untouched. **F** throws a new layout (lengths, modes, divisions; on the device that's by hand) and keeps the notes. **Up / Down** move the RAW notes an octave (3st's Coarse Tune, ±2). **Z**: RAW / SCALE (each note to the nearest of the scale) / GATE (only stages whose note is in the scale). **X**: the scale (3st has none). **C**: our additions, off by default: PLAIN, PROB (the II pulses after the first, each by chance, more with energy), RATCH (an I stage's trigger hit 2 times inside the 16th, 3 at high energy), PROB+RAT. **Shift+C**: length 16 (fixed: 16 pulses, then from the top) or FREE (all 8 stages added up, polymetric, starting over every 4 bars). Not taken over: direction (forward/back/ping-pong/random), the Aux CC layer, swing, the 1/32 and 1/8 clocks. The info line lists the stages (`3I 5M2 4H 2-`: length, then I, M + division for II, H for I-, - for 0). A slot keeps the stages.

### Acid

Ported from JIANT's `gen_acid`, which follows the TB-303's habits. Every step that plays picks a pitch from a weighted set taken from the current scale: root 55 %, octave 15 %, seventh 10 %, fifth 10 %, third 5 %, second 5 %. The beats always play, the other steps by chance (more of them with higher energy). Each pattern gets 3–5 accents (velocity 112, above SHRUB's accent threshold, and the accent opens the filter like on a 303) and 2–3 slides, a slide only between two played notes and its target sometimes jumping to the octave. A slide is played as overlapping notes, so the TB-3 and SHRUB's 303 voice slide for real and the SE-02 glides. `F` rethrows the pitches and keeps rhythm, accents and slides.

### SHRUB Drums

The pattern generator is ported from [JIANT](https://github.com/juanjiant-bit/JIANT) (`gen_drums`): every genre is a map of eight lanes (kick, snare, clap, closed hat, open hat, tom, rim, cowbell), each step a level, and a step hits when its level clears the density. On top come per-throw hat, open-hat and percussion lines from pools, hat accent cells, snare ghosts, bar 2 and 4 variations, and a fill on the fourth bar (roll, toms, drop, hat roll, linear, kick run, dub, break). Genres: house, deep, micro, tech house, techno, Detroit, dub techno, hypnotic, hard techno, electro, EBM, italo, breaks, UK garage, drum & bass, IDM.

**GRIDS** (the 17th genre, after IDM; `Z` or Left/Right gets there, `Z` leaves it). Mutable Instruments' Grids by Emilie Gillet: its 25-pattern drum map and Euclidean table (`GridsTables.h`, GPL-3.0-or-later) and its map logic, taken from the C port in [Hortator](https://github.com/DeadActive/hortator) by DEADACTIVE. A 5 × 5 map of drum patterns (kick, snare, hats; every step of the bar a level 0–255): **X / Y** pick a point and the pattern is mixed from the four nodes around it, so moving a little changes it a little. A step hits when its level clears the channel's fill, which comes from **energy** (the kick fills first, then the hats, then the snare); levels above 192 are accents, an accented off-beat hat plays the open hat, and an odd 32nd on the hats becomes a flam. **Left / Right** = X, **Shift + Left / Right** = Y (8 a press); **X** = MAP or EUCLID (each channel its own length and hit count from Grids' Euclidean table; V throws the lengths, e.g. 16/12/7); **C** = chaos (0, 32, 64, 96, 127: the levels lifted by a random amount each bar, F throws new chaos); **V** = a new point on the map. With the tilt on (Opt), GRIDS takes it for **X / Y** (left/right and towards/away, flat = the middle) instead of energy, rebuilt at most once a beat. In the groovebox GRIDS plays with the techno parts, and the bass reads only Grids' accented or on-beat kicks. The screen shows X and Y; a slot keeps the point, the chaos and the mode.

Changes from JIANT: every random choice is a hash of (seed, step, lane), so the energy control sweeps the same groove denser or sparser, like the density knob on Grids, while kick, snare and clap stay where they are. Output is MIDI for SHRUB: notes on the drum channel with lanes mapped to SHRUB's GM drum notes (kick 1 or 2, snare 1 or 2, clap, hats, toms, rim, cowbell or FM percussion, chosen per throw), velocity above 100 for accents (SHRUB's accent threshold), and rolls as extra hits inside the step. Each throw also builds a kit from JIANT's kit tables (909, 808, click, industrial, dub, breaks): the 12 voice levels go out on CC 20–31 of the drum channel (SHRUB release notes V1.93; since V2.23 the drum channel is isolated from the synth even with IN CH = OMNI), a couple of messages per clock tick so timing is not disturbed. The order follows the guide's voice table; if a level lands on the wrong drum, reorder `LEVEL_CC` in `DrumGen.h`. The four sound knobs of each voice are computed too, but SHRUB does not publish their NRPN numbers; fill them into `KNOB_ADDR` and they are sent as well.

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

When the target is SHRUB (`Tab` → SHRB or S303), the engines treat the SHRUB preset in two ways.

**Melody, Bass, ML-185, Acid keep your preset.** They move only cutoff and resonance (with energy and accents, every step) and set the tail.

The cutoff on SHRUB's synth voice follows music, not raw numbers. SHRUB's filter runs from 8 Hz to 22094 Hz exponentially (measured: f = 8 Hz · 2761.75^(CC/127), one CC step ≈ 1.08 semitones). Every single-line and chord engine puts its cutoff on a harmonic of what it plays, the median note of the pattern (or of the chords) times the engine's harmonic: Bass 6, Acid 4, ML-185 8, Melody 10, Electro 6, Turing 8, Arp 8, Stabs 4, Pad by scene (DUB 4, AIR 10, DARK 3, GLASS 12). So a bass, a lead and a pad are equally open for their register. That base is energy 64. Above it energy opens the filter in semitones (Bass +6, Acid +9, ML-185 +7, Melody +7, Electro +7, Turing +7, Arp +6); below it energy closes it all the way down, so at energy 0 the cutoff sits just under the part's fundamental (0.7 × the median note, at least 40 Hz, always at least ~13 semitones under the base): a really closed filter. With the tilt (Opt) that is the whole sweep from standing up to lying flat, accents open it (Acid +12, Electro +7, Bass and ML-185 +4, Melody and Arp +3), and Stabs and Pad sweep a few semitones over the phrase. It never goes under 40 Hz or over 9 kHz. On the groovebox's 303 voice, energy 0 puts BASS CUT 30 under the tone's value. SE-02, UNO and TB-3 keep their own cutoff values; the 303 voice's BASS CUT isn't measured yet and keeps them too. All measured scales are in `SHRUB_NOTES.md`. Nothing else: no wavetables, no FX, no envelope shape. The tail is worked out from the pattern and the BPM so each note rings for a musical length and stops before the next one:

1. the typical distance between two notes in the loop (the median; slides are left out, they join anyway);
2. the free time after the typical gate;
3. the engine's share of it: Bass 50 % (tight, out of the kick's way), Acid 35 % (a dry 303), ML-185 60 %, Melody 90 % (notes join);
4. snapped down to a note value at the current BPM (1/64, 1/32, dotted 1/32, 1/16, dotted 1/16, 1/8, dotted 1/8, 1/4, dotted 1/4, 1/2);
5. sent as ENV1 RELEASE (CC 72) on the synth voice, or as BASS DCY (CC 118) on the 303 voice, where the decay runs from the note's start and so gets a share of the whole distance (Bass 85 %, Acid 70 %, ML-185 80 %, Melody 90 %).

It is recomputed with every new pattern and every bar, so a BPM change lands on the next bar. SHRUB's ENV knobs run from 0 to 32 s with 1 s at the middle (read on the unit), which is the power law ms = 32000 · (CC/127)^5; the tail is sent through its inverse (`ENV_MS_MAX`, `ENV_POW` in `Sequencer.h`). BASS DCY shows only 0 to 100 % on the unit, so its time isn't known: an exponential knob from 30 ms to 3 s is assumed (`BDCY_MS_MIN/MAX`).

After an engine that sets a scene (Pad, Stabs, Arp, Electro, Turing), the first line engine once undoes what would smear a line: slow attack, sustain, reverb, chorus, delay, phaser, flanger, FX filter, noise, distortion (on the 303 voice: saw wave, middle accent). After that it touches only cutoff, resonance and tail.

**Pad, Stabs, Arp, Electro, Turing set a scene.** These shape the sound on purpose: Pad its four ambient scenes, Stabs a dub echo, Arp delay and reverb with an FX filter sweep, Electro a dry, warped sound with phaser (and a square wave on the 303 voice), Turing wide tails with the wavetable read from its register. Their envelope times and LFO1 rate also follow the BPM instead of fixed values: Electro decay 70 % of the note distance and tail 40 % of the free time, Turing decay one note distance and tail 70 %, Arp decay 3/4 and release 1/2 of an arp step, Stabs decay a dotted 1/16 and release a 1/16, Pad attack / decay / release in beats per scene (DUB 1/2 2 2, AIR 2 1 4, DARK 1 1 2, GLASS 1/4 1 1, capped by how long a chord lasts). LFO1 runs a whole number of bars: Electro 1, Turing 2, Arp 1, Stabs 2, Pad DUB 1, AIR 4, DARK 8, GLASS 1/2. LFO1 RATE was read on the unit as 0 to 100 Hz with 6.26 Hz at the middle (Hz = 100 · x^4); with the LFO's BPM switch on in the preset, SHRUB reads the knob as 42 even steps of note lengths (fast at the top, 1/4 at the middle, 32 bar at the bottom): tell the firmware with **Fn+L** (LFO FREE / LFO SYNC, kept in flash) and it sends the step's centre instead (1/2 = CC 53, bar = 44, 2 bar = 35, read on the unit; 4 bar = 26 and 8 bar = 17 assume the bottom of the list continues the same way, not checked yet). The delay time isn't in SHRUB's CC map: it is tempo-synced on the unit (1/64T to 1/2), set it there.

SE-02, UNO and TB-3 get none of this. Fn+M (CC mute) sends nothing.

## Slots on stage

Saving writes to flash, and a flash write stops both cores for a few milliseconds (longer when the NVS page needs an erase), which would bend the clock. So a save made while playing stays in RAM: the popup says SAVED n*, the info line UNSTORED, and the slots go to flash the moment you press Stop (STORED). Switching the Cardputer off before Stop loses them.

A load while playing waits for the next 4-bar line (LOAD n >BAR1 on the info line). The MIDI task applies it between steps: the sounding note is released on its own synth first, so changing synth with a slot leaves nothing hanging. Root and octave moves while playing are applied by the MIDI task between steps too. Slots saved by an older firmware show OLD SLOT instead of failing silently.

## Battery

The header shows the battery as three white sections (one per third of charge); below 20 % the frame turns red. Hold Fn to see the voltage. The reading is M5Stack's own for Cardputer and Cardputer-ADV (M5Unified `Power.getBatteryVoltage()` / `getBatteryLevel()`, as in M5Stack's battery example): the voltage on GPIO10 times two, and the level (mV − 3300) · 100 / 800, so 3.3 V is 0 % and 4.1 V is 100 %. It is read every 2 s and the icon shows the median of the last three readings, so ADC noise doesn't make it flicker. The Cardputer can't tell when it is charging (M5Stack: no charge status on this hardware): on USB with the power switch on the voltage reads high and the icon shows nearly full; with the switch off the battery is disconnected and the last value stays.

## REC: recording into the FM-1 (or any recorder)

The recorder leads: the Cardputer follows its MIDI clock, so the take can't drift and starts and ends exactly where the recorder counts. This is for a device that records what it receives and sends clock while it records, like SHRUB on the FM-1 (REC from stop counts in one bar, then records from bar 1).

**Hold R** (0.6 s) for the REC window:
- **LENGTH**: 16, 32 or 64 bars.
- **COUNT-IN**: 1 BAR (16 steps) or OFF. With 1 BAR the Cardputer lets the first 96 clocks after Start go by (the recorder's count-in, e.g. SHRUB's IN 4..IN 1) and plays from the next one; OFF plays from the first clock.
- **AT THE END**: QUIET (every note off, nothing else) or SEND STOP (a MIDI Stop after the last step, for a recorder that should stop then).
Up / Down a row, Left / Right or Enter the value, R or Esc closes. Kept in flash.

**R** (short): our own playback stops, our clock stops, and the screen says WAITING FOR CLOCK + START. Then start recording on the recorder. On its **Start** (or Continue) the Cardputer resets to bar 1; every clock that comes in is one of our ticks (6 to a 16th, the tempo read from the clock for the screen and the tails). With the count-in the screen counts COUNT-IN 1..4; then REC 1/16 … in the info line. After the last step's last tick of the last bar every note is released and the Cardputer goes back to its own clock, stopped (REC DONE). A Stop from the recorder ends it at once (REC STOPPED); a new Start begins again from bar 1. **R** again or **Space** cancels.

Inputs: USB (the FM-1 as host sends its clock to the Cardputer), DIN/TRS MIDI IN on GPIO 2 if your breakout has an input, and Bluetooth (the linked device's clock). All are listened to; use one. While following, the Cardputer sends no clock, Start or Stop of its own (no loop back into the recorder), only notes and CCs. Everything else works as usual: the engine, the groovebox and JIANT mode, energy, tilt, mutes.

On SHRUB: press REC on the FM-1 from stop; its count-in and clock then drive the Cardputer. SHRUB's guide says its MIDI OUT sends clock with Start and Stop while its own transport leads; whether that clock reaches the Cardputer over the FM-1's USB host port is not checked on the unit yet. If CLOCK IN on SHRUB is set to the Cardputer's input, set it back to AUTO or off for REC, so the two don't wait for each other.

## Timing and architecture

The Cardputer is the clock master (except in REC, where it follows the recorder). A hardware timer ticks at 24 PPQN and only wakes a high-priority MIDI task on core 0; all MIDI output happens there, so drawing the screen on core 1 never touches timing.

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
Groove.h         Groovebox mode: styles, the bass against the kick, the three parts (style tables after JIANT, GPL-3.0)
Interface.h      Cardputer UI rendering
DrumGen.h        SHRUB Drums engine (generator ported from JIANT, GPL-3.0)
UiKit.h          Digitakt-style monochrome UI widgets
UsbMidi.h        USB-MIDI device (TinyUSB MIDI class of arduino-esp32 2.x)
GridsTables.h    Mutable Instruments Grids: drum map and Euclidean table (GPL-3.0-or-later, via Hortator)
BleMidi.h        Bluetooth LE MIDI central (NimBLE-Arduino): scan, connect, packets, routing
Jiant.h          JIANT mode: chords, arp and acid on JIANT FM's tracks 4..6
SHRUB_NOTES.md   SHRUB's knob scales and MIDI output, measured on an FM-1
docs/screenshots The screens shown above
```

## Known limitations

- The SHRUB scene values (envelope, FX mixes) are chosen by ear from the parameter names in SHRUB's factory CC map; SHRUB's own value curves may make some scenes stronger or weaker than intended.
- No automated CI. Builds and behaviour are verified by hand on hardware, against arduino-esp32 2.x.
- SHRUB's drum voice knobs (tune, decay and so on) are not yet sent: their MIDI addresses are unpublished.
- CC 20–31 are assumed to follow SHRUB's voice order (kick 1, kick 2, snare 1, clap, snare 2, low tom, closed hat, high tom, cowbell, FM perc, open hat, rim). Check once and reorder `LEVEL_CC` if needed.

## Credits

The Turing engine follows the idea of Tom Whitwell's Turing Machine (Music Thing Modular). The ML-185 engine follows the logic of 3st's ML-185 Max for Live device (no code copied). The GRIDS genre ports the drum map of Mutable Instruments Grids by Émilie Gillet (GPL-3.0-or-later), via the C port in Hortator. The drum generator, the harmony (chord qualities, progressions, voicing), the arp figures, the dub stab figure, the pad entry and several electro riffs are ported from JIANT by Juan Ignacio Antonucci (GPL-3.0-only). Roland, IK Multimedia, M-VAVE and Xfer Records product names are trademarks of their owners, and this project is not affiliated with them.

## License

GPL-3.0-only. `DrumGen.h` and `Engines.h` contain code and tables ported from JIANT, which is GPL-3.0-only, so the whole sketch is distributed under the same license. The GPL-3.0 text is in `LICENSE`.
