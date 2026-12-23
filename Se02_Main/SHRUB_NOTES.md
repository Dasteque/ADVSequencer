# SHRUB on the FM-1: measured MIDI facts

Everything here was read on a real FM-1 running SHRUB V2.62 (December 2026), with the
SHRUB editor's own display and a plain Web MIDI monitor in Chrome. Only public behaviour
(MIDI in and out, values shown on the panel and in the editor) is used; SHRUB's code,
SysEx and preset formats are Xfer's and are not decoded.

## Knob scales (CC value x = CC / 127)

| Parameter | CC | Range | Curve | Check |
|---|---|---|---|---|
| ENV1/ENV2 attack, decay, release | 73 75 72 (81 82) | 0 .. 32 s | t = 32 s * x^5 | middle = 1 s |
| ENV sustain | 78 (83) | -inf .. 0 dB | level = x^2 | middle = -12 dB |
| LFO1 rate, free | 76 | 0 .. 100 Hz | f = 100 Hz * x^4 | middle = 6.26 Hz |
| LFO1 rate, BPM on | 76 | 42 even steps | 32 bar (bottom) .. fast (top) | 1/4 at step 20 (21 clicks down from the top) |
| Filter cutoff | 74 | 8 .. 22094 Hz | f = 8 Hz * 2761.75^x (exponential) | 1.08 semitones per CC step |
| BASS DCY (303 voice) | 118 | 0 .. 100 % | no time shown | |
| Reverb mix / size / decay | 91 106 107 | 0 .. 100 % | | |
| Delay time | (no CC) | tempo-synced on the unit, 1/64T .. 1/2 | | set on SHRUB |

LFO1 BPM steps from the top: fast, 1/256T, 1/512., 1/256, 1/128T, 1/256., 1/128, 1/64T,
1/128., 1/64, 1/32T, 1/64., 1/32, 1/16T, 1/32., 1/16, 1/8T, 1/16., 1/8, 1/4T, 1/8., 1/4,
1/2T, 1/4., 1/2, bar T, 1/2., bar, 2 bar T, 1.5 bar, 2 bar, then (not checked) 4 bar T,
3, 4, 8 bar T, 6, 8, 16 bar T, 12, 16, 24, 32 bar. Step i (0 = bottom) is sent as its
centre, CC = (i + 0.5) * 127 / 42.

Cutoff, measured (CC = Hz): 52=208 56=270 60=335 64=~441 70=633 76=938 80=1184 86=1768
90=2230 96=3310 100=4197 104=5397 110=7901 116=10842 120=~14500 124=18861 127=22094.
The formula is within 4 % of every reading (mean +1.2 %, the editor's display lags a
little while turning). Formula values: 0:8 8:13 16:22 24:36 32:59 40:97 48:160 56:263
64:434 72:714 80:1177 88:1939 96:3194 104:5261 112:8666 120:14276 127:22094.

## How the firmware uses the cutoff scale

On the SHRB synth voice the cutoff sits on a harmonic of the pattern's median note
(Bass 6, Acid 4, ML-185 8, Melody 10, Electro 6, Turing 8, Arp 8, Stabs 4, Pad DUB 4 /
AIR 10 / DARK 3 / GLASS 12); energy and accents move it in semitones (0.926 CC each),
kept between 40 Hz and 9 kHz. Energy 64 = the base; 127 = base + the engine's range; 0 = 0.7 × the fundamental (≥ 40 Hz), linear in CC between 0 and 64.

## What SHRUB sends (GLOBAL > MIDI OUT)

Settings on the unit: CHANNEL 1, NOTES KEYS, CC ON, PROGRAM ON.

- Knobs: plain CC from the factory map on the OUT channel, absolute 0..127, one CC per
  encoder click, only while a knob turns. (With CC OFF only SysEx goes out.)
- Preset change: Program Change only (C0 00, C0 18 seen). No knob values are sent, so a
  controller learns a preset's knob only when it turns.
- Keys: Note On / Note Off on the OUT channel (velocity 100 on the FM-1's keys).
- Transport: Start (FA) and Stop (FC) from the FM-1's play key.
- CC 14 and 15 (sequence, drum pattern) were seen once.
- A CC received on the synth channel is not echoed back as a CC (SHRUB answers with its
  own SysEx for the editor only), so a controller doesn't hear itself.
- SysEx: SHRUB's editor sync, Xfer's closed format: not used.

## Not available publicly

- Relative (+1/-1) CC input: not documented; SHRUB treats CC as absolute.
- NRPN numbers (SHRUB has 424, no table published), SysEx format, preset file format.
  Ask Xfer (steve@xferrecords.com or Feedback in the editor).

## Hardware notes (M-VAVE FM1 Open, public SDK)

- Encoders are relative in hardware; each firmware turns clicks into values.
- MIDI in: DIN (3.5 mm TRS), USB, BLE. MIDI out: USB and BLE only.
