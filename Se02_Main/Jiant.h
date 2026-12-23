#ifndef JIANT_H
#define JIANT_H

// =============================================================================
// SE-02 BRAIN — Jiant.h
// JIANT mode (boot option 4): the groovebox on JIANT FM's six tracks.
//   T1 DRM  drums      channel 1 (JIANT plays the GM drum map on the DRUM track, T1 by default)
//   T2 BAS  bass       channel 2 (Groove.h's bass line)
//   T3 SYN  lead       channel 3 (Melody, ML-185 or Turing, the normal sequencer)
//   T4 CHD  chords     channel 4 (this file)
//   T5 ARP  arpeggio   channel 5 (this file)
//   T6 ACD  acid line  channel 6 (this file)
// JIANT FM: each track listens on its own channel (MENU > ROUTE CH1-6), CC102 / CC103 the
// track's post-filter cutoff / resonance, CC104 DRIVE (JIANT 0.6.96 release notes).
// The three parts here read the groovebox's harmony (Groove.h: progression, scale, root)
// at the moment they play, so a new progression, scale or root is heard on the next note.
// Their rhythms come from seeds, so V gives a new one and Z / X / C reshape it.
// Included by Sequencer.h after Groove.h.
// =============================================================================

namespace jnt {

enum { T_CHD, T_ARP, T_ACD, T_N };
static const char* const TNAME[T_N] = {"CHD", "ARP", "ACD"};
static const uint8_t TCH[T_N] = {4, 5, 6};

// ── Z / X / C of each part ──
enum { CR_STAB, CR_OFFBT, CR_PUMP, CR_DUB, CR_PAD, CR_SYNC, CR_N };
static const char* const CR_NAMES[CR_N] = {"STAB", "OFFBEAT", "PUMP", "DUB", "PAD", "SYNC"};
enum { CV_TRI, CV_7TH, CV_SUS, CV_OPEN, CV_N };
static const char* const CV_NAMES[CV_N] = {"TRIAD", "7TH", "SUS", "OPEN"};
enum { CG_SHORT, CG_MED, CG_LONG, CG_N };
static const char* const CG_NAMES[CG_N] = {"SHORT", "MED", "LONG"};
static const uint8_t CG_TICKS[CG_N] = {3, 8, 16};

enum { AD_UP, AD_DOWN, AD_UPDN, AD_RAND, AD_PEDAL, AD_N };
static const char* const AD_NAMES[AD_N] = {"UP", "DOWN", "UP-DN", "RANDOM", "PEDAL"};
enum { AR_16, AR_8, AR_32, AR_N };
static const char* const AR_NAMES[AR_N] = {"1/16", "1/8", "1/32"};
static const char* const RG_NAMES[3] = {"1OCT", "2OCT", "3OCT"};

static const char* const LMH[3] = {"LOW", "MID", "HIGH"};     // acid: Z density, X slides, C accents
static const char* const DENS[3] = {"SPARSE", "MID", "BUSY"};

struct JState { uint32_t seed[T_N]; uint8_t z[T_N], x[T_N], c[T_N]; int8_t oct[T_N]; };
static JState j = {{0xC0D5u, 0xA2F0u, 0xAC1Du}, {CR_STAB, AD_UP, 1}, {CV_7TH, AR_16, 1}, {CG_MED, 1, 1}, {0, 0, 0}};
static volatile bool mute[T_N] = {false, false, false};

// Requests from the loop (handled in process(), under the pattern lock)
static volatile bool tNew[T_N] = {false, false, false}, tVary[T_N] = {false, false, false}, tRender = false, tUndo = false;

// ── Patterns (64 steps, 4 bars) ──
static uint8_t cGate[64], cVel[64];                 // chords: gate in ticks (0 = rest)
static uint8_t aHit[64], aVel[64];                  // arp: bit0 the step, bit1 its second 32nd (tick 3)
enum { A_ON = 1, A_ACC = 2, A_SLD = 4 };
static uint8_t dFl[64], dCode[64];                  // acid: flags, tone code (below)
static volatile bool changed = false;               // the screen redraws

// Acid tone codes: scale steps over the chord's root (7 = an octave up, -3 = the fifth below)
static const int8_t ACODE[7] = {0, 7, 4, 2, 6, 1, -3};
static const uint8_t AWEIGHT[7] = {42, 16, 13, 11, 8, 5, 5};   // root, octave, fifth, third, seventh, ninth, fifth below

// ── Harmony (Groove.h) ──
static inline int bar(int idx){ return (idx & 63) / 16; }
static int chordPcs(int idx, int voicing, int* pc){
    uint8_t q; int d = grv::chordDeg(bar(idx), &q);
    const ScaleDef* s = grv::hsc();
    if(!(q & Q_FMAJ)){
        int qq = q & 0x0F;
        if(voicing == CV_TRI || voicing == CV_OPEN) qq = Q_TRI;
        else if(voicing == CV_SUS) qq = (qq == Q_SUS2) ? Q_SUS2 : Q_SUS4;
        else if(qq == Q_TRI) qq = Q_7;
        q = (uint8_t)((q & 0xF0) | qq);
    }
    return chordTones(rootNote, s, d, q, 4, pc);
}
// A note in [lo, lo + 12)
static inline int fold(int n, int lo){ return lo + (((n - lo) % 12) + 12) % 12; }

// ── Renders ──
static inline int en100(){ return constrain(rawEnergy * 100 / 127, 0, 100); }

static void renderChords(){
    uint32_t sd = j.seed[T_CHD];
    int e = en100(), r = j.z[T_CHD];
    uint8_t gt = CG_TICKS[j.c[T_CHD] % CG_N];
    memset(cGate, 0, sizeof cGate); memset(cVel, 0, sizeof cVel);
    for(int i = 0; i < 64; i++){
        int s = i & 15, b = i / 16, k = (b & 1) ? i - 16 : i;      // bars 1 and 3 set the shape, 2 and 4 answer
        int h = hpct(sd, k & 31, 3), hv = hpct(sd, i, 5);
        int g = 0, v = 0;
        switch(r){
            case CR_STAB:                                          // 2..4 stabs a bar on the syncopated places
                { static const uint8_t P[6] = {0, 3, 6, 10, 11, 14};
                  for(int p = 0; p < 6; p++) if(s == P[p] && hpct(sd, p + (b & 1) * 8, 7) < 35 + e / 2){ g = gt; v = (s == 0 || s == 10) ? 104 : 92; } }
                break;
            case CR_OFFBT:                                         // the offbeat 8th, the house chord
                if((s & 3) == 2){ g = gt; v = 98; }
                else if(e > 70 && (s & 3) == 3 && h < (e - 70)){ g = 2; v = 70; }
                break;
            case CR_PUMP:                                          // every 8th, the offbeats louder
                if(!(s & 1)){ g = min((int)gt, 5); v = (s & 3) ? 100 : 74; if(e < 35 && (s & 3) == 0 && h < 60) g = 0; }
                break;
            case CR_DUB:                                           // chord on 1+ and 3+, an echo three 16ths later
                if(s == 2 || s == 10){ g = max((int)gt, 10); v = 100; }
                else if((s == 5 || s == 13) && e > 25){ g = max((int)gt, 8); v = 58; }
                else if((s == 8 || s == 0) && e > 75 && h < 40){ g = max((int)gt, 6); v = 46; }
                break;
            case CR_PAD:                                           // held through the bar
                if(s == 0){ g = 94; v = 84; }
                else if(s == 8 && e > 80 && (b & 1)){ g = 46; v = 70; }
                break;
            default:                                               // SYNC: seeded 16ths, offbeats first
                { int pr = ((s & 1) ? 34 : (s & 3) ? 24 : 10) + e / 4;
                  if(h < pr){ g = gt; v = 78 + hv / 4; } }
                break;
        }
        if(g && e < 20 && s != 0 && (s & 3) != 2 && h > 30) g = 0;   // low energy: only the main places
        cGate[i] = (uint8_t)g; cVel[i] = (uint8_t)constrain(v, 30, 120);
    }
}

static void renderArp(){
    uint32_t sd = j.seed[T_ARP];
    int e = en100(), rate = j.x[T_ARP] % AR_N;
    for(int i = 0; i < 64; i++){
        int s = i & 15, k = (i / 16 == 3) ? i : (i & 31);         // a 2-bar figure; bar 4 its own
        int pr = 40 + e * 6 / 10;                                   // how many of the places play
        bool on = (s & 3) == 0 || hpct(sd, k, 11) < pr;
        if(rate == AR_8 && (s & 1)) on = false;
        uint8_t h = on ? 1 : 0;
        if(rate == AR_32 && on && hpct(sd, k, 13) < 30 + e / 2) h |= 2;
        aHit[i] = h;
        aVel[i] = (uint8_t)((s & 3) == 0 ? 104 : 76 + hpct(sd, k, 17) / 5);
    }
}

static void renderAcid(){
    uint32_t sd = j.seed[T_ACD];
    int e = en100();
    static const uint8_t DEN[3] = {38, 55, 74}, SLD[3] = {10, 22, 38}, ACC[3] = {12, 19, 30};
    int dn = DEN[j.z[T_ACD] % 3] + (e - 50) / 4, sl = SLD[j.x[T_ACD] % 3], ac = ACC[j.c[T_ACD] % 3];
    for(int i = 0; i < 64; i++){
        int s = i & 15;
        int k = i & 31;
        if(i >= 56) k = i + 64;                                     // the last half bar is varied
        bool on = s == 0 || hpct(sd, k, 21) < dn;
        uint8_t fl = on ? A_ON : 0, code = 0;
        if(on){
            int w = hpct(sd, k, 23), acc = 0;
            for(int c = 0; c < 7; c++){ acc += AWEIGHT[c]; if(w < acc){ code = (uint8_t)c; break; } }
            if(s == 0) code = 0;
            if(hpct(sd, k, 25) < ac || (s == 0 && (i & 31) == 0)) fl |= A_ACC;
        }
        dFl[i] = fl; dCode[i] = code;
    }
    for(int i = 0; i < 64; i++)                                     // a slide only into a note
        if((dFl[i] & A_ON) && (dFl[(i + 1) & 63] & A_ON) && hpct(sd, (i & 31) + (i >= 56 ? 64 : 0), 27) < sl) dFl[i] |= A_SLD;
}

static void render(){ renderChords(); renderArp(); renderAcid(); changed = true; }

// ── Style: the parts' defaults from the drum style (Groove.h) ──
static void styleDefaults(){
    const grv::Style &st = grv::style();
    switch(st.tone){
        case grv::BT_SUB:     j.z[T_CHD] = CR_DUB;   j.c[T_CHD] = CG_LONG;  break;
        case grv::BT_TECHNO:  j.z[T_CHD] = CR_STAB;  j.c[T_CHD] = CG_SHORT; break;
        case grv::BT_MACHINE: j.z[T_CHD] = CR_PUMP;  j.c[T_CHD] = CG_SHORT; break;
        case grv::BT_ACID:    j.z[T_CHD] = CR_SYNC;  j.c[T_CHD] = CG_SHORT; break;
        default:              j.z[T_CHD] = CR_OFFBT; j.c[T_CHD] = CG_MED;   break;
    }
    if(st.part == ENGINE_PAD) j.z[T_CHD] = CR_PAD;
    j.x[T_ARP] = (st.tone == grv::BT_TECHNO || st.tone == grv::BT_MACHINE || st.tone == grv::BT_ACID) ? AR_16 : AR_8;
}

// ── MIDI out (MIDI task) ──
static int16_t cc[T_N + 3][3];            // per channel 1..6+: the last CC102 / 103 / 104 sent (-1 = not yet)
static void ccOut(uint8_t ch, int k, int v){
    static const uint8_t NUM[3] = {102, 103, 104};
    if(isMuteCC || ch < 1 || ch > 8) return;
    v = constrain(v, 0, 127);
    if(cc[ch - 1][k] == v) return;
    midiSend(fm1Bus(), (uint8_t)(0xB0 | (ch - 1)), NUM[k], (uint8_t)v, 3); cc[ch - 1][k] = (int16_t)v;
}
// By hand (manual mode), never cached away
static void cutByHand(uint8_t ch, int v){
    v = constrain(v, 0, 127);
    midiSend(fm1Bus(), (uint8_t)(0xB0 | (ch - 1)), 102, (uint8_t)v, 3); cc[ch - 1][0] = (int16_t)v;
}
static void resetCC(){ for(int c = 0; c < T_N + 3; c++) for(int k = 0; k < 3; k++) cc[c][k] = -1; }

static void nOn(int t, uint8_t n, uint8_t v){ midiSend(fm1Bus(), (uint8_t)(0x90 | (TCH[t] - 1)), n, v, 3); }
static void nOff(int t, uint8_t n){ midiSend(fm1Bus(), (uint8_t)(0x80 | (TCH[t] - 1)), n, 0, 3); }

static uint8_t cNotes[4], cN = 0; static int cLeft = 0;          // chord sounding, ticks left
static int aNote = -1, aLeft = 0, aK = 0, aBar = -1;             // arp
static int dNote = -1, dLeft = 0;                                // acid (0 = held into a slide)
static int pendArp = -1;                                         // arp: the step whose 32nd is due on tick 3

static void chordOff(){ for(int k = 0; k < cN; k++) nOff(T_CHD, cNotes[k]); cN = 0; cLeft = 0; }
static void allOff(){
    chordOff();
    if(aNote >= 0) nOff(T_ARP, (uint8_t)aNote); aNote = -1; aLeft = 0;
    if(dNote >= 0) nOff(T_ACD, (uint8_t)dNote); dNote = -1; dLeft = 0;
    pendArp = -1;
}

// The chord, voiced near the last one (no jumps), in the register of T4's octave
static void chordOn(int idx){
    int pc[4], n = chordPcs(idx, j.x[T_CHD] % CV_N, pc);
    int lo = 55 + 12 * j.oct[T_CHD];
    uint8_t nn[4]; int m = 0;
    for(int k = 0; k < n && m < 4; k++){
        int x = fold(pc[k], lo);
        if(j.x[T_CHD] % CV_N == CV_OPEN){ if(k == 0) x -= 12; else if(k == 1) x += 12; }
        nn[m++] = (uint8_t)constrain(x, 24, 108);
    }
    chordOff();
    uint8_t v = cVel[idx];
    for(int k = 0; k < m; k++){ nOn(T_CHD, nn[k], v); cNotes[k] = nn[k]; }
    cN = (uint8_t)m; cLeft = cGate[idx];
}

// The arp's note: the k-th of the chord's tones spread over 1..3 octaves
static int arpNote(int idx, int k){
    int pc[4], n = chordPcs(idx, CV_7TH, pc);
    int lo = 67 + 12 * j.oct[T_ARP];
    int r = 1 + j.c[T_ARP] % 3;
    int L[12], m = 0;
    int base[4]; for(int i = 0; i < n; i++) base[i] = fold(pc[i], lo);
    for(int a = 0; a < n; a++) for(int b = a + 1; b < n; b++) if(base[b] < base[a]){ int t = base[a]; base[a] = base[b]; base[b] = t; }
    for(int o = 0; o < r; o++) for(int i = 0; i < n && m < 12; i++) L[m++] = base[i] + 12 * o;
    if(m < 1) return -1;
    int out;
    switch(j.z[T_ARP] % AD_N){
        case AD_DOWN:  out = L[m - 1 - (k % m)]; break;
        case AD_UPDN:  { int p = m > 1 ? 2 * m - 2 : 1, q = k % p; out = L[q < m ? q : p - q]; } break;
        case AD_RAND:  out = L[hpct(j.seed[T_ARP], (idx & 31) * 4 + (k & 3), 31) % m]; break;
        case AD_PEDAL: out = (m < 2 || !(k & 1)) ? L[0] : L[1 + (k / 2) % (m - 1)]; break;   // the lowest note between the others
        default:       out = L[k % m]; break;
    }
    return constrain(out, 24, 108);
}
static void arpHit(int idx, uint8_t v, int gate){
    int n = arpNote(idx, aK++);
    if(aNote >= 0){ nOff(T_ARP, (uint8_t)aNote); aNote = -1; }
    if(n < 0) return;
    nOn(T_ARP, (uint8_t)n, v); aNote = n; aLeft = gate;
}

// The acid line's note from its code, on the chord of the bar
static int acidNote(int idx){
    uint8_t q; int d = grv::chordDeg(bar(idx), &q);
    const ScaleDef* s = grv::hsc();
    int r = degNote(rootNote, s, d);
    int c = ACODE[dCode[idx] % 7];
    int n;
    if(q & Q_FMAJ){ static const int8_t MJ[7] = {0, 12, 7, 4, 10, 2, -5}; n = r + MJ[dCode[idx] % 7]; }
    else n = r + degNote(0, s, d + c) - degNote(0, s, d);
    int lo = 43 + 12 * j.oct[T_ACD];
    int base = fold(r, lo);
    return constrain(n - r + base, 24, 96);
}

// One 16th (MIDI task, from fireStep). Mutes let the sounding note finish.
static void fire(int idx){
    idx &= 63;
    bool all = isMuteAll;
    // T4 chords
    if(cGate[idx] && !mute[T_CHD] && !all) chordOn(idx);
    // T5 arp
    if(bar(idx) != aBar){ aBar = bar(idx); aK = 0; }
    pendArp = -1;
    if((aHit[idx] & 1) && !mute[T_ARP] && !all){
        bool two = (aHit[idx] & 2) != 0;
        arpHit(idx, aVel[idx], two ? 2 : 4);
        if(two) pendArp = idx;
    }
    // T6 acid (mono, a slide = the next note on before this one off)
    uint8_t f = dFl[idx];
    if((f & A_ON) && !mute[T_ACD] && !all){
        int n = acidNote(idx);
        uint8_t v = (f & A_ACC) ? 122 : 88;
        bool slideIn = dNote >= 0 && dLeft == 0;
        if(slideIn && dNote == n){ /* tied */ }
        else { nOn(T_ACD, (uint8_t)n, v); if(dNote >= 0) nOff(T_ACD, (uint8_t)dNote); }
        dNote = n; dLeft = (f & A_SLD) ? 0 : 3;
        if(f & A_ACC) ccOut(TCH[T_ACD], 0, 30 + energy * 7 / 10 + 22);           // the accent opens the filter
    } else if(dNote >= 0 && dLeft == 0){ nOff(T_ACD, (uint8_t)dNote); dNote = -1; }
}

// Ticks 1..5 after a step: NoteOffs, the 32nd, the filters following energy (auto mode)
static void tick(int t, int step){
    if(cLeft > 0 && --cLeft == 0) chordOff();
    if(aLeft > 0 && --aLeft == 0 && aNote >= 0){ nOff(T_ARP, (uint8_t)aNote); aNote = -1; }
    if(dLeft > 0 && --dLeft == 0 && dNote >= 0){ nOff(T_ACD, (uint8_t)dNote); dNote = -1; }
    if(t == 3 && pendArp >= 0 && !mute[T_ARP] && !isMuteAll){ arpHit(pendArp, (uint8_t)(aVel[pendArp] * 4 / 5), 2); pendArp = -1; }
    if(isMuteCC) return;
    int en = energy, base = 30 + en * 7 / 10;                       // energy 0: 30, 64: 75, 127: 118
    float ph = (float)((step & 63) * 6 + t) / 384.0f;               // 0..1 over the 4 bars
    if(t == 2) ccOut(TCH[T_CHD], 0, base - 8 + (int)((5 + en / 12) * sinf(6.2831853f * ph)));
    else if(t == 4){ float tri = fabsf(fmodf(ph * 2.0f + 0.25f, 1.0f) * 2.0f - 1.0f); ccOut(TCH[T_ARP], 0, base - 6 + (int)((8 + en / 10) * tri)); }
    else if(t == 5) ccOut(TCH[T_ACD], 0, base - 12);                // back down after an accent
    else if(t == 1 && (step & 15) == 0){                            // once a bar: resonance and drive
        ccOut(TCH[T_ACD], 1, 50 + en / 3); ccOut(TCH[T_ACD], 2, 16 + en / 3);
        ccOut(TCH[T_CHD], 1, 30 + en / 6); ccOut(TCH[T_ARP], 1, 36 + en / 5);
    }
}

// ── Requests (process(), under the pattern lock) ──
static JState undoJ; static bool undoOk = false;
static void snap(){ undoJ = j; undoOk = true; }
static void undo(){ if(!undoOk) return; JState c = j; j = undoJ; undoJ = c; render(); }
static void newAll(){ for(int t = 0; t < T_N; t++) j.seed[t] = esp_random(); render(); }
static void process(){
    bool any = false;
    for(int t = 0; t < T_N; t++){
        if(tNew[t]){ tNew[t] = false; snap(); j.seed[t] = esp_random(); any = true; }
        if(tVary[t]){ tVary[t] = false; snap(); j.seed[t] ^= (esp_random() & 0x0000FF00u) | 0x100u; any = true; }
    }
    if(tUndo){ tUndo = false; if(undoOk){ JState c = j; j = undoJ; undoJ = c; any = true; } }
    if(tRender){ tRender = false; any = true; }
    static int lastE = -1;
    if(abs(rawEnergy - lastE) >= 6){ lastE = rawEnergy; any = true; }    // density follows energy
    if(any) render();
}

} // namespace jnt

// Hooks Groove.h calls (declared there)
namespace grv {
static void jStyle(){ if(jiantMode){ jnt::styleDefaults(); jnt::render(); } }
static void jNewAll(){ if(jiantMode) jnt::newAll(); }
static void jProcess(){ if(jiantMode) jnt::process(); }
static void jSnap(){ if(jiantMode) jnt::snap(); }
static void jUndo(){ if(jiantMode) jnt::undo(); }
static void jResetCC(){ jnt::resetCC(); }
}

#endif // JIANT_H
