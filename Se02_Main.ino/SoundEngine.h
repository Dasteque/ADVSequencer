#ifndef SOUNDENGINE_H
#define SOUNDENGINE_H

// =============================================================================
// SE-02 BRAIN v16.0 — SoundEngine.h
// 5-Layer Probabilistic Conditional Sound Model
//
// CC numbers and switch values VERIFIED from hardware MIDI log (Feb 2026).
// DATA1 in MIDI monitor = HEX. All values below are DECIMAL.
// Switches are PHYSICAL TOGGLERS — only exact MIDI values trigger change!
// =============================================================================

#include "Definitions.h"

// ─────────────────────────────────────────────────────────────────
// BRAIN_TO_CC: PRM Index (0-59) → Verified SE-02 CC Number
// -1 = not sent (internal-only or CC unknown/risky)
//
// HARDWARE-VERIFIED corrections vs Roland manual:
//   OSC2 WAVE  = CC 20  (log: B0 14 xx — manual said CC14 decimal, wrong)
//   M-TRIG     = CC 60  (log: B0 3C xx — manual said CC82, WRONG)
//   FLT KEY1/3 = CC 30  (log: B0 1E xx — manual said CC28, WRONG)
//   LFO WAVE   = CC 104 (log: B0 68 xx — manual said CC35, WRONG)
//   LFO MODE   = CC 108 (log: B0 6C xx — manual said CC36, WRONG)
// ─────────────────────────────────────────────────────────────────

static const int16_t BRAIN_TO_CC[PARAM_COUNT_V15] = {
//  [ 0] [ 1] [ 2] [ 3] [ 4] [ 5] [ 6] [ 7] [ 8] [ 9]
      -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  // COM_*: internal
//  [10] [11] [12] [13] [14] [15] [16] [17] [18] [19]
       7,   5,  -1,  -1,  94,  93,  12,  47,  73,  83,  // vol,glide,_,_,dlyAmt,dlyReg,dlyTim,fltAtk,ampAtk,contour
//  [20] [21] [22] [23] [24] [25] [26] [27] [28] [29]
      74,  45,  76,  71,  30,  -1,  -1,  60,  -1,  72,  // cutoff,fltDcy,ampDcy,res,KEY13▲,_,_,MTRIG▲,_,fltSus
//  [30] [31] [32] [33] [34] [35] [36] [37] [38] [39]
      43,  -1,  -1,  -1, 108,  -1,  -1,   3,  -1, 104,  // ampSus,_,_,_,LFO_MODE▲,_,_,lfoRate,_,LFO_WAVE▲
//  [40] [41] [42] [43] [44] [45] [46] [47] [48] [49]
      51,  52,  48,  49,  50,  -1,  -1,  -1,  -1,  22,  // fb,noise,mix1,mix2,mix3,_,_,_,_,RANGE1▲
//  [50] [51] [52] [53] [54] [55] [56] [57] [58] [59]
      19,  25,  21,  18,  20,  26,  16,  15,  -1,  -1   // RANGE2▲,RANGE3▲,SYNC▲,WAVE1▲,WAVE2▲,WAVE3▲,XMOD▲,xmodAmt,_,_
};

// ─────────────────────────────────────────────────────────────────
// SWITCH LOOKUP TABLES — exact MIDI values from hardware
// A wrong intermediate value = NOTHING HAPPENS on the SE-02!
// ─────────────────────────────────────────────────────────────────

// 6-position: RANGE (LO/32'/16'/8'/4'/2') and WAVEFORM (Tri/../Pulse2)
// VERIFIED: LO=0x00=0, 32'=0x19=25, 16'=0x33=51, 8'=0x4C=76, 4'=0x66=102, 2'=0x7F=127
static const uint8_t SW6[6] = {0, 25, 51, 76, 102, 127};

// 3-position: XMOD, FLT_KEY13 (LFO/KBD), LFO_MODE
// FLT_KEY13 VERIFIED: LFO(down)=0, OFF(center)=0x40=64, KBD(up)=0x7F=127
// LFO_MODE  VERIFIED: Free=0x00=0, KeySync=0x40=64, OneShot=0x7F=127
static const uint8_t SW3[3] = {0, 64, 127};

// 2-position: SYNC, M-TRIG
// SYNC   VERIFIED: OFF=0x00=0, ON=0x7F=127
// M-TRIG VERIFIED: OFF=0x00=0, ON=0x7F=127
static const uint8_t SW2[2] = {0, 127};

// LFO WAVE: non-uniform spacing! CC 104 (0x68)
// VERIFIED from log: S&H=0x00, Sine=0x10, Saw=0x20, Sqr=0x4F
// PRM file stores index 0-8, Roland has 9 LFO waveforms
static const uint8_t LFO_W[9] = {
     0,   // 0: S&H (Random) — VERIFIED
    16,   // 1: Sine         — VERIFIED
    32,   // 2: Rev Sawtooth — VERIFIED
    48,   // 3: Square 1     — interpolated
    64,   // 4: Square 2     — interpolated
    79,   // 5: Square 3     — VERIFIED
    95,   // 6: Triangle     — interpolated
   111,   // 7: Random 1     — interpolated
   127    // 8: Random 2     — interpolated
};

// NVS
#define NVS_V16_NS "se02v16"
#define LEARN_COUNT PARAM_COUNT_V15

// ─────────────────────────────────────────────────────────────────
// NVS PERSISTENCE
// ─────────────────────────────────────────────────────────────────

static void learnSave() {
    Preferences p;
    p.begin(NVS_V16_NS, false);
    p.putBytes("deltas", learnDelta, sizeof(learnDelta));
    p.putUChar("valid", 0xA5);
    p.end();
}

static void learnLoad() {
    memset(learnDelta, 0, sizeof(learnDelta));
    Preferences p;
    p.begin(NVS_V16_NS, true);
    if (p.getUChar("valid", 0) == 0xA5) {
        size_t sz = p.getBytes("deltas", learnDelta, sizeof(learnDelta));
        if (sz != sizeof(learnDelta))
            memset(learnDelta, 0, sizeof(learnDelta));
    }
    p.end();
}

// ─────────────────────────────────────────────────────────────────
// LAYER 3: PHYSICS CONSTRAINTS (0-255 internal space)
//
// Index reference:
//   [14]=DLY_AMT  [17]=FLT_ATK [18]=AMP_ATK [19]=CONTOUR
//   [20]=CUTOFF   [21]=FLT_DEC [22]=AMP_DEC [23]=EMPHASIS
//   [29]=FLT_SUS  [30]=AMP_SUS [40]=FEEDBACK [41]=NOISE
//   [42]=MIX_OSC1 [52]=SYNC    [56]=XMOD
// ─────────────────────────────────────────────────────────────────

static void applyPhysics(float *v, int cat) {
    // BASS (cat 0)
    if (cat == 0) {
        if (v[20] < 40)  v[20] = 40;     // Cutoff floor
        if (v[23] > 150) v[23] = 150;    // Resonance cap
        if (v[42] < 200) v[42] = 200;    // OSC1 mix foundation
        if (v[18] > 20)  v[18] = 20;     // Amp attack instant
    }
    // LEAD (cat 1)
    else if (cat == 1) {
        if (v[20] < 40)  v[20] += 50;    // No sub-bass drone
        if (v[14] < 120) v[14] = 120;    // Leads love delay
        if (v[17] < v[18] + 20)
            v[17] = v[18] + 20;           // Brass swell: flt atk > amp atk
    }
    // PAD (cat 2)
    else if (cat == 2) {
        if (v[23] > 60)  v[23] = 60;     // Smooth resonance
        if (v[17] < 100) v[17] = 100;    // Slow filter attack
        if (v[18] < 100) v[18] = 100;    // Slow amp attack
        v[40] = 0;                         // Zero feedback
        if (v[41] > 20)  v[41] = 20;     // Minimal noise
    }
    // DRUM (cat 4)
    else if (cat == 4) {
        v[30] = 0; v[29] = 0;            // Zero sustains
        v[21] = clampf(v[21], 10, 60);   // Short filter decay
        v[22] = clampf(v[22], 10, 60);   // Short amp decay
        if (v[41] > 30 && v[41] < 180)
            v[41] = 180;                   // Snare needs noise
    }

    // Cross-conditional safety
    if (v[52] > 0.5f && v[20] < 80)  v[20] = 80;   // Sync ON → cutoff up
    if (v[40] > 180 && v[23] > 100)  v[23] = 100;   // High FB → tame res
    if (v[56] > 0.5f && v[19] < 100) v[19] = 100;   // XMOD → needs contour
}

// ─────────────────────────────────────────────────────────────────
// LAYER 5: VALUE MAPPING — Hardware-Verified
//
// Continuous knobs: PRM 0-255 → MIDI 0-127 (>> 1)
// Physical switches: PRM index → exact lookup value
// ─────────────────────────────────────────────────────────────────

static uint8_t mapToMidi(int idx, float raw) {
    switch (idx) {
        // ── 6-POSITION PHYSICAL TOGGLERS ──
        // OSC RANGE 1/2/3 + OSC WAVEFORM 1/2/3
        // PRM stores 0-5 → MIDI must be exactly {0,25,51,76,102,127}
        case 49: case 50: case 51:   // RANGE1, RANGE2, RANGE3
        case 53: case 54: case 55:   // WAVE1,  WAVE2,  WAVE3
            return SW6[constrain((int)(raw + 0.5f), 0, 5)];

        // ── 3-POSITION PHYSICAL TOGGLERS ──
        // PRM stores 0-2 → MIDI must be exactly {0, 64, 127}
        case 24:   // FLT_KEY13:  LFO=0 / OFF=64 / KBD=127
        case 34:   // LFO_MODE:   Free=0 / KeySync=64 / OneShot=127
        case 56:   // OSC_XMOD:   O2-Flt=0 / O3-O2=64 / O3-PW=127
            return SW3[constrain((int)(raw + 0.5f), 0, 2)];

        // ── 2-POSITION PHYSICAL TOGGLERS ──
        // PRM stores 0/1 → MIDI must be exactly {0, 127}
        case 52:   // OSC_SYNC:   OFF=0 / ON=127
        case 27:   // FLT_MTRIG:  OFF=0 / ON=127
            return (raw > 0.5f) ? 127 : 0;

        // ── LFO WAVE: non-uniform table ──
        // PRM stores 0-8 → MIDI from verified hardware table
        case 39:   // LFO_WAVE: S&H=0, Sine=16, Saw=32, Sqr=79...
            return LFO_W[constrain((int)(raw + 0.5f), 0, 8)];

        // ── CONTINUOUS KNOBS ──
        // PRM 0-255 → MIDI 0-127
        default:
            return (uint8_t)(constrain((int)(raw + 0.5f), 0, 255) >> 1);
    }
}

// ─────────────────────────────────────────────────────────────────
// 5-LAYER PIPELINE
// Returns number of CC pairs written to ccOut[]/ccList[]
// ─────────────────────────────────────────────────────────────────

static int brainGenerate(uint8_t *ccOut, int *ccList) {
    const CategoryBrain *brain = &MASTER_BRAIN_V15[brainCategory];
    float sigma = CX_SIGMA[complexity];
    float v[PARAM_COUNT_V15];

    // ═══ LAYER 1: Gaussian Base ═══
    for (int i = 0; i < PARAM_COUNT_V15; i++)
        v[i] = brain->base_mean[i] + rng.gauss() * brain->base_std[i] * sigma;

    // ═══ LAYER 2: Conditional Logic ═══
    genSyncOn = (rng.pct() < 30);
    genWaveChoice = rng.rng(0, 2);
    if (genSyncOn)
        for (int i = 0; i < PARAM_COUNT_V15; i++)
            v[i] += brain->sync_on_delta[i];
    if (genWaveChoice == 1)
        for (int i = 0; i < PARAM_COUNT_V15; i++)
            v[i] += brain->saw_delta[i];
    else if (genWaveChoice == 2)
        for (int i = 0; i < PARAM_COUNT_V15; i++)
            v[i] += brain->sqr_delta[i];

    // ═══ LAYER 3: Physics Constraints ═══
    applyPhysics(v, brainCategory);

    // ═══ LAYER 4: Personal Delta ═══
    for (int i = 0; i < PARAM_COUNT_V15; i++)
        v[i] += learnDelta[brainCategory][i];
    memcpy(lastBase, v, sizeof(lastBase));

    // ═══ LAYER 5: Final Mapping ═══
    v[10] = 254.0f;  // Force volume max
    for (int i = 0; i < PARAM_COUNT_V15; i++)
        v[i] = clampf(v[i], 0.0f, 255.0f);
    memcpy(lastPatch, v, sizeof(lastPatch));

    // Build CC output — Volume first
    int count = 0;
    ccList[count] = 7;
    ccOut[count] = 127;
    count++;

    for (int i = 0; i < PARAM_COUNT_V15; i++) {
        int cc = BRAIN_TO_CC[i];
        if (cc < 0 || cc == 7) continue;

        ccList[count] = cc;
        ccOut[count] = mapToMidi(i, v[i]);
        count++;
    }
    return count;
}

// ─────────────────────────────────────────────────────────────────
// LEARNING: Y/N Feedback → Persistent Deltas
// ─────────────────────────────────────────────────────────────────

static void learnPositive() {
    float lr = 0.15f;
    for (int i = 0; i < LEARN_COUNT; i++) {
        float diff = lastPatch[i] - lastBase[i] + learnDelta[brainCategory][i];
        learnDelta[brainCategory][i] += diff * lr;
        learnDelta[brainCategory][i] = clampf(learnDelta[brainCategory][i], -40, 40);
    }
}

static void learnNegative() {
    float lr = 0.25f;
    for (int i = 0; i < LEARN_COUNT; i++) {
        float diff = lastPatch[i] - lastBase[i] + learnDelta[brainCategory][i];
        learnDelta[brainCategory][i] -= diff * lr;
        learnDelta[brainCategory][i] = clampf(learnDelta[brainCategory][i], -40, 40);
    }
}

#endif // SOUNDENGINE_H
