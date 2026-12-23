#ifndef ENGINES_H
#define ENGINES_H

// =============================================================================
// SE-02 BRAIN — Engines.h
// Engines 5..9 and the polyphonic note player they share.
//   5 ELECTRO  syncopated electro bass (Detroit / Drexciya / robot / breaks)
//   6 TURING   Turing Machine: a 16-bit loop that mutates; ENERGY = how much
//   7 ARP      chord progression played as an arpeggio, 4 bars
//   8 STABS    dub techno chord stabs (polyphonic)
//   9 PAD      pads / atmospheres (polyphonic), built around SHRUB on the FM-1
// Everything is generated from a small "structure" (degrees, rhythm masks,
// seeds) that is rendered into notes. E (scale), root and octave moves only
// re-render it, and a slot or undo stores the structure.
// Needs degNote / isChordDeg / fifthDeg / riff code from Sequencer.h.
// Harmony, voicing, arp figures, chord play and some riffs ported from JIANT
// (Copyright (C) 2026 Juan Ignacio Antonucci, GPL-3.0-only).
// =============================================================================

#include "Definitions.h"

// Stable randomness for things that must not change when ENERGY moves
static inline uint32_t gmix(uint32_t x){ x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
static inline int hpct(uint32_t seed, int i, int salt){ return (int)(gmix(seed ^ gmix((uint32_t)i * 0x9E3779B9u + (uint32_t)salt * 0x85EBCA6Bu)) % 100u); }

// ─────────────────────────────────────────────────────────────────
// HARMONY — ported from JIANT gen.c / gen_tables.c
//   (Copyright (C) 2026 Juan Ignacio Antonucci, GPL-3.0-only)
// Chord qualities as stacks of scale steps, progressions as scale degrees with
// a quality per chord, and gvoice(): every inversion and octave (and a spread)
// of the chord is scored: no seconds below G3, no muddy close third at the
// bottom, a span kept under a tenth, each voice near the previous chord's,
// common tones held; PLANE keeps the same shape and moves it in parallel
// (techno / dub stabs). A progression that would give a diminished chord in
// the current scale is not taken (dorian has a diminished vi).
// Harmony comes from the 7-note scale; in the pentatonics from the minor.
// ─────────────────────────────────────────────────────────────────

enum { Q_TRI, Q_7, Q_9, Q_ADD9, Q_SUS2, Q_SUS4, Q_6, Q_QUART, Q_POWER, Q_11, Q_7NO5, Q_R9, Q_N };
static const int8_t QSTACK[Q_N][4] = {{0,2,4,127}, {0,2,4,6}, {0,2,6,8}, {0,2,4,8}, {0,1,4,127}, {0,3,4,127},
                                      {0,2,4,5}, {0,3,6,9}, {0,4,7,127}, {0,2,6,10}, {0,2,6,127}, {2,4,6,8}};
#define Q_FMAJ 0x10        // a major triad on the degree (the minor key's V: the leading tone)

struct Prog { uint8_t n; int8_t deg[4]; uint8_t q[4]; };
static const Prog PROGS[] = {
    {1, {0},          {Q_7}},                                 //  0 i7, a pedal
    {2, {0, 6},       {Q_TRI, Q_TRI}},                        //  1 i VII
    {2, {0, 5},       {Q_7, Q_7}},                            //  2 i7 VImaj7
    {2, {0, 3},       {Q_7, Q_7}},                            //  3 i7 iv7 (dorian: i7 IV7)
    {2, {3, 0},       {Q_7, Q_7}},                            //  4 iv7 i7 (Kerri Chandler's cell)
    {4, {0, 5, 2, 6}, {Q_TRI, Q_TRI, Q_TRI, Q_TRI}},          //  5 i VI III VII
    {4, {0, 5, 6, 3}, {Q_TRI, Q_TRI, Q_TRI, Q_TRI}},          //  6 i VI VII iv (trance)
    {4, {0, 3, 6, 2}, {Q_7, Q_7, Q_TRI, Q_TRI}},              //  7 i iv VII III
    {4, {0, 6, 5, 4}, {Q_TRI, Q_TRI, Q_TRI, Q_TRI|Q_FMAJ}},   //  8 i VII VI V (Andalusian)
    {4, {5, 6, 0, 0}, {Q_TRI, Q_TRI, Q_TRI, Q_TRI}},          //  9 VI VII i i (Aeolian cadence)
    {4, {0, 2, 6, 3}, {Q_7, Q_7, Q_7, Q_7}},                  // 10 i7 IIImaj7 VII7 iv7 (deep)
    {4, {0, 5, 6, 0}, {Q_9, Q_7, Q_7, Q_9}},                  // 11 i9 VImaj7 VII7 i9
    {2, {0, 4},       {Q_SUS4, Q_SUS2}},                      // 12 sus
    {4, {0, 5, 6, 3}, {Q_ADD9, Q_7, Q_SUS2, Q_ADD9}},         // 13 i add9 VI7 VII sus2 iv add9
};
static const int PROG_N = sizeof(PROGS) / sizeof(PROGS[0]);
// Which progressions each engine draws from (JIANT's genres: Detroit / trance / deep for the arp and pads, dub techno for stabs)
static const uint8_t POOL_ARP[] = {5, 6, 7, 8, 9, 1, 2, 13};
static const uint8_t POOL_STB[] = {0, 0, 3, 2, 4, 1};
static const uint8_t POOL_PAD[] = {2, 7, 11, 10, 3, 4, 5, 9, 13, 12};

static inline const ScaleDef* chordScale(const ScaleDef* s){ return s->len == 7 ? s : &SCALES[SC_MINOR]; }

// How many notes the target synth can hold (SE-02 / TB-3 / 303 voice: 1)
static inline int profileVoices(){ return PROFILES[activeProfile].voices; }

// The chord's notes (any octave), its stack thinned to the synth's voices
static int chordTones(int root, const ScaleDef* s, int deg, uint8_t q, int maxV, int* pc){
    int qq = q & 0x0F, n = 0;
    if(q & Q_FMAJ){ int r = degNote(root, s, deg); pc[n++] = r; pc[n++] = r + 4; pc[n++] = r + 7; }
    else for(int j = 0; j < 4 && QSTACK[qq][j] != 127; j++) pc[n++] = degNote(root, s, deg + QSTACK[qq][j]);
    if(maxV <= 1) return 1;
    if(n > maxV){
        if(n == 4 && maxV == 3){                       // drop the fifth if the stack has one, else the top
            int drop = (!(q & Q_FMAJ) && QSTACK[qq][2] == 4) ? 2 : 3;
            for(int j = drop; j < 3; j++) pc[j] = pc[j + 1];
        }
        n = maxV;
    }
    return n;
}
// A progression that gives a diminished or augmented triad in this scale is skipped
static bool progOk(const ScaleDef* s, int pi){
    const Prog &p = PROGS[pi];
    for(int k = 0; k < p.n; k++){
        if(p.q[k] & Q_FMAJ) continue;
        int qq = p.q[k] & 0x0F;
        if(qq == Q_SUS2 || qq == Q_SUS4 || qq == Q_QUART || qq == Q_POWER || qq == Q_R9) continue;
        int fifth = degNote(0, s, p.deg[k] + 4) - degNote(0, s, p.deg[k]);
        if(fifth != 7) return false;
    }
    return true;
}
static uint8_t pickProg(const uint8_t* pool, int n){
    const ScaleDef* s = chordScale(&SCALES[curScale]);
    for(int t = 0; t < 24; t++){ int pi = pool[rng.rng(0, n - 1)]; if(progOk(s, pi)) return (uint8_t)pi; }
    return 0;
}
// The progression's chord in bar b of the 4-bar loop (a progression of n chords spreads over the 4 bars)
static inline int progAt(int pi, int b, uint8_t* q){ const Prog &p = PROGS[pi % PROG_N]; int k = b * p.n / 4; if(q) *q = p.q[k]; return p.deg[k]; }
// The chord's name for the screen: upper case major, lower case minor
static void chordName(int pi, int b, char* out, size_t n){
    static const char* const R[7] = {"I","II","III","IV","V","VI","VII"};
    const ScaleDef* s = chordScale(&SCALES[curScale]);
    uint8_t q; int d = progAt(pi, b, &q);
    int third = (q & Q_FMAJ) ? 4 : degNote(0, s, d + 2) - degNote(0, s, d);
    char t[6]; snprintf(t, sizeof t, "%s", R[((d % 7) + 7) % 7]);
    if(third == 3) for(char* c = t; *c; c++) *c = (char)(*c - 'A' + 'a');
    snprintf(out, n, "%s", t);
}

// gvoice, after JIANT: the best inversion / octave / spread of the chord in lo..hi
enum { VO_CLOSE, VO_OPEN, VO_PLANE };
static int gvoice(const int* pcIn, int n, int lo, int hi, int* prev, int* np, int mode, int* out){
    int pc[4], best[4], cd[4], bcost = 0x7FFFFFFF;
    if(n <= 0) return 0;
    if(n > 4) n = 4;
    for(int j = 0; j < n; j++) pc[j] = pcIn[j];
    for(int r = 0; r < (mode == VO_PLANE ? 1 : n); r++){
        int base[4];
        for(int j = 0; j < n; j++) base[j] = j + r < n ? pc[j + r] : pc[j + r - n] + 12;
        for(int o = -1; o <= 10; o++){
            int sh = lo + (((base[0] - lo) % 12) + 12) % 12 + 12 * o - base[0];
            if(base[0] + sh < lo || base[0] + sh >= lo + 24) continue;
            for(int v = 0; v < (mode == VO_PLANE ? 1 : 2); v++){
                int cost = 0, span, j;
                for(j = 0; j < n; j++) cd[j] = base[j] + sh;
                if(v){                                    // the spread
                    if(n == 4) cd[2] -= 12; else if(n == 3) cd[1] += 12; else continue;
                    for(j = 1; j < n; j++) for(int k = j; k > 0 && cd[k] < cd[k-1]; k--){ int x = cd[k]; cd[k] = cd[k-1]; cd[k-1] = x; }
                }
                if(cd[0] < lo || cd[n-1] > hi) continue;
                for(j = 1; j < n; j++){
                    if(cd[j] <= cd[j-1]) break;
                    if(cd[j-1] < 55 && cd[j] - cd[j-1] <= 2) break;     // no seconds below G3
                }
                if(j < n) continue;
                if(cd[0] < 52 && n > 1 && cd[1] - cd[0] < 5) cost += 6; // a close third at the bottom: mud
                span = cd[n-1] - cd[0];
                if(*np && mode == VO_PLANE) cost += abs(cd[0] - prev[0]);
                else if(*np){                                           // voice by voice; a common tone held
                    for(j = 0; j < n; j++){
                        int d = 127, com = 0;
                        for(int k = 0; k < *np; k++){ int e = abs(cd[j] - prev[k]); if(e < d) d = e; com |= !e; }
                        if(n == *np) d = abs(cd[j] - prev[j]);
                        cost += 2 * d - (com ? 3 : 0);
                    }
                } else {                                                // the first: in the middle of the range
                    int m = (cd[0] + cd[n-1]) / 2 - (lo + hi) / 2 + 2;
                    cost += abs(m);
                }
                if(mode == VO_OPEN) cost += span < 12 ? 6 : 0;
                else if(span > 16) cost += 10 + (span - 16) * 2;
                if(cost < bcost){ bcost = cost; for(j = 0; j < n; j++) best[j] = cd[j]; }
            }
        }
    }
    if(bcost == 0x7FFFFFFF) for(int j = 0; j < n; j++) best[j] = pc[j] + lo + (((pc[0] - lo) % 12) + 12) % 12 - pc[0];
    for(int j = 0; j < n; j++){ out[j] = best[j]; prev[j] = best[j]; }
    *np = n;
    return n;
}
// A chord voiced for the target synth: one voice = the root around lo
static int voiceFor(int root, const ScaleDef* s, int deg, uint8_t q, int maxV, int lo, int hi, int* prev, int* np, int mode, uint8_t* out){
    int pc[4], v[4];
    int n = chordTones(root, s, deg, q, maxV, pc);
    if(maxV <= 1){
        int r = pc[0]; while(r < lo) r += 12; while(r >= lo + 12) r -= 12;
        out[0] = (uint8_t)constrain(r, 0, 127); return 1;
    }
    n = gvoice(pc, n, lo, hi, prev, np, mode, v);
    for(int j = 0; j < n; j++) out[j] = (uint8_t)constrain(v[j], 0, 127);
    return n;
}
// Octave keys move the voicing ranges by whole octaves (root C2 = the ranges as written)
static inline int octShift(int root){ int o = (root - 36) / 12; return constrain(o, -1, 2) * 12; }

// =============================================================================
// POLY PLAYER — events over 64 steps, voices with their own NoteOff timers.
// A voice remembers its channel and bus, so a synth change never leaves a note
// hanging. TIE events keep a note that is already sounding (common tones of a
// pad carry over without a new attack).
// =============================================================================

namespace poly {

static constexpr int EV_MAX = 72;
static constexpr uint8_t F_TIE = 1;
struct Ev { uint8_t step, n, vel, thr, flags; uint16_t len; uint8_t note[6]; };
static Ev  ev[EV_MAX];
static int evN = 0;

struct Voice { uint8_t note, ch, bus; uint16_t left; };
static Voice v[12];
static int vN = 0;
static uint8_t lastCut = 64;                 // for the screen

static void voiceOff(int i){
    midiSend(v[i].bus, 0x80 | v[i].ch, v[i].note, 0, 3);
    v[i] = v[--vN];
}
static void allOff(){ while(vN) voiceOff(vN - 1); }
static bool active(){ return vN > 0; }

static void add(uint8_t step, uint16_t len, uint8_t vel, uint8_t thr, uint8_t flags, const uint8_t* notes, int n){
    if(evN >= EV_MAX || n <= 0) return;
    Ev &e = ev[evN++];
    e.step = step; e.len = len; e.vel = vel; e.thr = thr; e.flags = flags; e.n = (uint8_t)min(n, 6);
    for(int k = 0; k < e.n; k++) e.note[k] = notes[k];
}

// MIDI task: once per clock tick
static void tick(){
    for(int i = vN - 1; i >= 0; i--) if(v[i].left && --v[i].left == 0) voiceOff(i);
}

// MIDI task: at a step. Events whose threshold is above the energy stay silent.
static void fire(int step, int en){
    uint8_t ch = midiCh(), bus = synthBus();
    for(int k = 0; k < evN; k++){
        const Ev &e = ev[k];
        if(e.step != step || (e.thr && en < e.thr)) continue;
        if(e.flags & F_TIE){                                   // chord change: notes that don't carry over end now
            for(int i = vN - 1; i >= 0; i--){
                if(v[i].ch != ch) continue;
                bool keep = false;
                for(int j = 0; j < e.n; j++) if(e.note[j] == v[i].note) keep = true;
                if(!keep) voiceOff(i);
            }
        }
        if(!(e.flags & F_TIE)){                                // a single note never steals a chord voice
            int used = 0; for(int i = 0; i < vN; i++) if(v[i].ch == ch) used++;
            if(used + e.n > profileVoices()) continue;
        }
        for(int j = 0; j < e.n; j++){
            int found = -1;
            for(int i = 0; i < vN; i++) if(v[i].note == e.note[j] && v[i].ch == ch){ found = i; break; }
            if(found >= 0 && (e.flags & F_TIE)){ if(v[found].left < e.len) v[found].left = e.len; continue; }
            if(found >= 0) voiceOff(found);                    // same pitch again: a new attack
            if(vN >= 12) voiceOff(0);
            midiSend(bus, 0x90 | ch, e.note[j], e.vel, 3);
            v[vN++] = {e.note[j], ch, bus, e.len};
        }
    }
}

static void transpose(int semi){
    for(int k = 0; k < evN; k++) for(int j = 0; j < ev[k].n; j++) ev[k].note[j] = (uint8_t)constrain(ev[k].note[j] + semi, 0, 127);
}

} // namespace poly

// =============================================================================
// 5  ELECTRO — riffs in the bass machinery (Sequencer.h), its own table and gate.
// Notes: R root  8 octave  5 fifth  7 b7  3 third  x dead  . rest  = tie
// Flags: a accent  s slide into the next note  g ghost
// =============================================================================

static const char* const EL_NAMES[3] = {"DREX", "ROBO", "BRKS"};
static const Riff RIFF_EL0[] = {                         // Drexciya / Detroit: syncopated, octave jumps
    {"R..R..8.R.R..5.7", "a.....a....a...."}, {"R.RR..R.8..R.R5.", "a.......a......."}, {"..R..R.8..R..R87", "..a........a...."},
    {"R..8..R..R.5..R.", "...a............"}, {"R..R.8..R..R.87.", "a....a.........."}, {"R.8..R.8.R..8.R.", "..a....a....a..."},
    {"R..R..7..R..5..8", "a........a......"},                                   // JIANT BA_ANGULAR
};
static const Riff RIFF_EL1[] = {                         // Kraftwerk / Cybotron: robotic, straight
    {"R.R.8.R.R.R.8.5.", "a...a...a...a..."}, {"RR..RR..8R..RR..", "a...a...a...a..."}, {"R...R.R.R...R.8.", "a.......a......."},
    {"R.R.R.8.R.R.R.7.", "a.......a......."}, {"R8R8R8R8R8R8R858", "a...a...a...a..."}, {"R..RR..RR..RR.8.", "a..a...a...a...."},
    {"R585R585R585R585", "a...a...a...a..."}, {"RR88RR88RR88RR88", "a...a...a...a..."}, {"R.R.5.R.R.R.7.5.", "a.......a......."},   // JIANT SYNTHW, ITALO16, SUICIDE
};
static const Riff RIFF_EL2[] = {                         // breakbeat electro: space, pushes
    {"R..R....R.R..R..", "a.......a......."}, {"R.....R...R.R...", "a.........a....."}, {"R..R.R....R..8..", "a.........a....."},
    {"R...R..R..R....5", "a......a........"}, {"R.R....R.R..R...", "a......a........"}, {"R=..R...R=..R.8.", "a...a...a...a..."},
    {"R..R.R........78", "a..............."}, {"R..R..R...R.R...", "a.........a....."},                                    // JIANT BA_DUST, BA_JUNGLE
};
static const Riff* const RIFFS_EL[3] = {RIFF_EL0, RIFF_EL1, RIFF_EL2};
static const int RIFF_EL_N[3] = {7, 9, 8};
static const uint8_t EL_GATE[3] = {2, 2, 3};             // dry: electro bass is short

// =============================================================================
// 6  TURING — after the Music Thing Turing Machine.
// A 16-bit register; step i reads it rotated by i: the low 8 bits give the
// pitch (a scale degree over RANGE octaves), other bits the gate, the accent
// and a slide. Every pass through the loop each bit may flip: ENERGY sets how
// likely. Near 0 the loop is locked, around the middle one or two notes change
// a pass, at the top it keeps moving. V new register, F flip a few bits,
// Z range 1 / 2 / 3 octaves.
// =============================================================================

struct TmState { uint16_t reg; uint8_t range; };
static TmState tm = {0xA5C3, 1};
static bool tmSkip = true;                       // the next phrase start doesn't mutate (start, new, load)

static void tmRender(Step* p, int root, const ScaleDef* s){
    int span = s->len * (tm.range + 1);
    int prevDeg = -100; bool prevOn = false;
    for(int i = 0; i < PAT_LEN; i++){
        uint16_t r = (uint16_t)((tm.reg >> i) | (tm.reg << ((16 - i) & 15)));
        int deg = (int)(r & 0xFF) * span / 256;
        bool on = ((r >> 8) & 1) || (i % 4 == 0);
        Step &st = p[i];
        st.microUs = 0; st.gate = 0; st.glide = 0;
        if(!on){ st.note = 0; st.velocity = 0; st.stage = ST_REST; prevOn = false; continue; }
        st.note = (uint8_t)foldNote(degNote(root, s, deg), 24, 96);
        st.velocity = (uint8_t)(84 + ((r >> 9) & 7) * 4 + ((r >> 12) & 1 ? 12 : 0));
        st.stage = ST_PLAY;
        if(prevOn && abs(deg - prevDeg) <= 2 && deg != prevDeg && ((r >> 10) & 1)){ st.glide = 60; st.stage = ST_SLIDE; }
        prevDeg = deg; prevOn = true;
    }
}
// One pass: each bit flips with p = 30 % * (energy/127)^2 (0 under energy 8)
static void tmMutate(){
    int en = rawEnergy;
    if(en < 8) return;
    int pm = en * en * 300 / (127 * 127);          // per mille
    for(int b = 0; b < 16; b++) if((int)(rng.next() % 1000) < pm) tm.reg ^= (uint16_t)(1u << b);
}
static int tmFlipPct(){ int en = rawEnergy; return en < 8 ? 0 : en * en * 30 / (127 * 127); }

// =============================================================================
// 7  ARP — after JIANT gen_arp: a figure over the chord's notes (indices, +4 an
// octave up), its rate and gate; holes, ghosts and held notes a figure of the
// bar kept bar after bar (the fourth bar a little its own); each chord's figure
// starts at its own start; the chord voiced close and led from the last.
// Z figure (16), X rate 16ths / 8ths.
// =============================================================================

struct ArpFig { int8_t ord[8]; uint8_t rate, gate; uint16_t mask; const char* name; };
static const ArpFig ARP_FIGS[] = {
    {{0,1,2,3,4,5,6,7}, 1, 50, 0xFFFF, "UP"},    {{0,1,2,3,2,1,-1}, 2, 60, 0xFFFF, "UPDN"},
    {{3,2,1,0,7,6,5,4}, 1, 50, 0xFFFF, "DOWN"},  {{0,3,1,3,-1},     1, 70, 0xFFFF, "ALBRT"},
    {{0,1,2,0,1,2,3,2}, 1, 75, 0xFFFF, "GLASS"}, {{0,0,0,0,0,0,0,2}, 1, 40, 0xFFFF, "PULSE"},
    {{0,3,1,3,-1},      1, 45, 0xFFFF, "SEQ"},   {{0,2,1,3,2,0,3,1}, 1, 55, 0xFFFF, "WALK"},
    {{0,2,5,-1},        1, 55, 0xFFFF, "CYC3"},  {{0,1,2,3,6,-1},   1, 55, 0xFFFF, "CYC5"},
    {{0,4,1,5,2,6,3,7}, 1, 35, 0xDB6D, "TRNC"},  {{0,2,1,3,-1},     2, 60, 0xB6DB, "BROKN"},
    {{0,4,0,4,1,5,0,4}, 1, 45, 0xFFFF, "OCTS"},  {{0,2,0,3,0,1,0,2}, 1, 50, 0xFFFF, "PEDAL"},
    {{0,2,1,3,2,4,3,5}, 1, 55, 0xFFFF, "3RDS"},  {{0,3,1,2,4,2,3,1}, 2, 60, 0xFFFF, "ZIGZG"},
};
static const int ARP_FIG_N = sizeof(ARP_FIGS) / sizeof(ARP_FIGS[0]);

struct ArpState { uint8_t prog, fig, slow; uint32_t seed; };
static ArpState arp = {5, 0, 0, 1};
static Step arpPat[64];

static void arpRender(int root, const ScaleDef* s0){
    const ScaleDef* s = chordScale(s0);
    const ArpFig &f = ARP_FIGS[arp.fig % ARP_FIG_N];
    int rate = f.rate * (arp.slow ? 2 : 1); if(rate > 4) rate = 4;
    int no = 0; while(no < 8 && f.ord[no] >= 0) no++;
    int amt = 40 + rawEnergy / 3;                       // fewer holes with energy (taken at V / F)
    uint16_t hole = 0, gh = 0, tie = 0;
    for(int i = 0; i < 16; i++){
        hole |= (uint16_t)((hpct(arp.seed, i, 11) >= 20 + amt * 3 / 4 && (i % 4)) << i);
        gh   |= (uint16_t)((hpct(arp.seed, i, 12) < 18 && (i % 4)) << i);
        tie  |= (uint16_t)((hpct(arp.seed, i, 13) < 10) << i);
    }
    int lo = 50 + octShift(root), hi = lo + 24;
    int prev[4], np = 0, c[4], cnt = 0, lastB = -1, k = 0;
    uint8_t gate = (uint8_t)constrain(f.gate * 6 / 100, 1, 5);
    for(int i = 0; i < 64; i++){
        Step &st = arpPat[i];
        st.note = 0; st.velocity = 0; st.glide = 0; st.microUs = 0; st.gate = 0; st.stage = ST_REST;
        int b = i / 16;
        if(b != lastB){                                 // the figure starts again on each chord
            uint8_t q; int d = progAt(arp.prog, b, &q);
            bool change = (b == 0) || d != progAt(arp.prog, lastB, nullptr);
            if(change || !cnt){ int pc[4]; int n = chordTones(root, s, d, q, 4, pc); cnt = gvoice(pc, n, lo, hi, prev, &np, VO_CLOSE, c); k = 0; }
            lastB = b;
        }
        if(i % rate) continue;
        int idx = i / rate, p = idx % 16;
        if(!((f.mask >> (idx % 16)) & 1)){ k++; continue; }
        bool h = (hole >> p) & 1, flip = (b == 3 && p % 4 == 2 && hpct(arp.seed, i, 14) < 40);
        if(h != flip){ k++; continue; }
        int o = f.ord[k % no];
        int n = c[(o & 3) % cnt] + (o >= 4 ? 12 : 0);
        while(n > hi + 5) n -= 12; while(n < lo - 2) n += 12;
        st.note = (uint8_t)n;
        st.velocity = (uint8_t)(((gh >> p) & 1) ? 54 : ((idx % 4 == 0 || k % no == 0) ? 92 : 78));
        st.gate = ((tie >> p) & 1) ? (uint8_t)(6 * rate - 1) : (uint8_t)(gate * rate);
        st.stage = ST_PLAY;
        k++;
    }
}
static void arpNew(){ arp.prog = pickProg(POOL_ARP, sizeof POOL_ARP); arp.fig = (uint8_t)rng.rng(0, ARP_FIG_N - 1); arp.seed = rng.next(); }
static void arpFlux(){ arp.seed = rng.next(); }

// =============================================================================
// 8  STABS — dub techno, after JIANT's CS_DUB / CS_STAB chord play:
// the dub figure is a stab on the and-of-1 and one or two more from a set
// (an extra one at high energy), the same every bar; or off-beat stabs with
// a hit on the chord change. Voiced PLANE: the same shape moved in parallel.
// ENERGY adds stabs on odd steps (fixed places per throw). Z colour.
// On SHRUB a stab scene opens the delay and reverb.
// =============================================================================

struct StabState { uint8_t prog, colour, len; uint16_t mask; uint32_t seed; };
static StabState stb = {0, 0, 3, (1u<<2)|(1u<<10), 1};
static const char* const STB_COLOURS[4] = {"m7", "m9", "min", "sus"};
static const uint8_t STB_Q[4] = {Q_7, Q_9, Q_TRI, Q_SUS4};

static void stbRender(int root, const ScaleDef* s0){
    const ScaleDef* s = chordScale(s0);
    poly::evN = 0;
    int maxV = min(profileVoices(), 4);
    int prev[4], np = 0;
    uint8_t chord[4][6]; int cn[4];
    int lo = 50 + octShift(root);
    for(int b = 0; b < 4; b++){
        uint8_t q; int d = progAt(stb.prog, b, &q);
        if(!(q & Q_FMAJ)) q = STB_Q[stb.colour % 4];                     // the colour replaces the progression's quality
        cn[b] = voiceFor(root, s, d, q, maxV, lo, lo + 26, prev, &np, VO_PLANE, chord[b]);
    }
    for(int st = 0; st < 64; st++){
        int b = st / 16, i = st % 16;
        bool inT = (stb.mask >> i) & 1;
        bool change = i == 0 && b > 0 && progAt(stb.prog, b, nullptr) != progAt(stb.prog, b - 1, nullptr);
        if(b == 3 && i >= 12 && (i & 1) && hpct(stb.seed, st, 5) < 35) inT = !inT;   // bar 4: a turn at the end
        uint8_t thr = 0;
        if(!inT && !change){                                              // extra stabs for energy, stable places
            if(!(i & 1) || hpct(stb.seed, st, 1) >= 30) continue;
            thr = (uint8_t)(55 + hpct(stb.seed, st, 2) * 70 / 100);
        }
        uint8_t vel = (uint8_t)(change ? 96 : (inT ? (i == 2 ? 92 : 80) : 72));
        poly::add((uint8_t)st, stb.len, vel, thr, 0, chord[b], cn[b]);
    }
}
static uint16_t stbFigure(){
    static const uint8_t AT[6] = {6, 10, 14, 7, 11, 13};
    if(rng.pct() < 65){                                                   // JIANT's dub figure
        uint16_t m = 1u << 2;
        int k = rng.rng(1, 2) + (rawEnergy > 84 ? 1 : 0);
        for(int j = 0; j < k; j++) m |= (uint16_t)(1u << AT[rng.rng(0, 5)]);
        return m;
    }
    uint16_t m = 0;                                                       // off-beat stabs (CS_STAB)
    for(int i = 2; i < 16; i += 4) if(rng.pct() < 60) m |= (uint16_t)(1u << i);
    return m ? m : (uint16_t)((1u << 2) | (1u << 10));
}
static void stbNew(){ stb.prog = pickProg(POOL_STB, sizeof POOL_STB); stb.mask = stbFigure(); stb.len = (uint8_t)rng.rng(2, 4); stb.seed = rng.next(); }
static void stbFlux(){ stb.mask = stbFigure(); stb.seed = rng.next(); }

// =============================================================================
// 9  PAD / ATMOS — chords from deep / Detroit / trance progressions, voiced
// with gvoice (CLOSE for DUB and DARK, OPEN for AIR and GLASS), the scene
// also colouring them (JIANT's voicing modes: DUB rich 7ths/9ths, AIR add9 and
// sus, DARK plain triads, GLASS fourths). A tone two chords share stays and
// keeps sounding (no new attack). The chord enters on the change or late
// (X: on it, an eighth, a beat, a beat and a half late; JIANT 0.9.17) and is
// held to the next. High sparkle notes between the changes, let in by ENERGY,
// when the synth has a voice to spare. Filter breathes once a phrase.
//
// SHRUB (FM-1, factory CC map, guide appendix C): a scene sets the amp
// envelope (ENV1 A 73, D 75, S 78, R 72), resonance 71, detune A/B (28/29),
// FAT 79, noise 27, LFO 1 rate 76 and the FX: reverb 91 with size 106 /
// decay 107, chorus 93, delay 94 with feedback 105, distortion 92. The
// wavetable position (20/21) drifts across the phrase. Up to 8 notes, the
// filter shared (paraphonic). Fn+M (CC mute) keeps your own SHRUB patch.
// =============================================================================

struct PadState { uint8_t prog, entry, scene; uint32_t seed; };
static PadState pad = {2, 0, 0, 1};
static const char* const PAD_SCENES[4] = {"DUB", "AIR", "DARK", "GLASS"};
static const char* const PAD_ENTRY[4]  = {"ON", "+8TH", "+1/4", "+3/8"};
static const uint8_t PAD_LO[4] = {48, 52, 43, 55}, PAD_HI[4] = {76, 84, 70, 88};
static const uint8_t PAD_MODE[4] = {VO_CLOSE, VO_OPEN, VO_CLOSE, VO_OPEN};
static const uint8_t PAD_CUT[4] = {52, 82, 36, 92};           // motion centre per scene

// The scene's voicing colour on the progression's quality (JIANT VM_RICH / SUS / PLAIN / QUART)
static uint8_t padQuality(uint8_t q, int scene, int b){
    if(q & Q_FMAJ) return q;
    switch(scene){
        case 0: return (q == Q_TRI) ? Q_7 : (q == Q_7 && b == 0 ? Q_9 : q);
        case 1: return (q == Q_TRI || q == Q_7) ? (b & 1 ? Q_SUS2 : Q_ADD9) : q;
        case 2: return Q_TRI;
        default: return Q_QUART;
    }
}

static void padRender(int root, const ScaleDef* s0){
    const ScaleDef* s = chordScale(s0);
    poly::evN = 0;
    int sc = pad.scene % 4;
    int maxV = min(profileVoices(), 4);
    int lo = PAD_LO[sc] + octShift(root), hi = PAD_HI[sc] + octShift(root);
    int off = (pad.entry % 4) * 2;
    int prev[4], np = 0;
    uint8_t top[4] = {0};
    const Prog &P = PROGS[pad.prog % PROG_N];
    int lenSteps = 64 / P.n;
    for(int c = 0; c < P.n; c++){
        uint8_t ch[6];
        int b = c * 4 / P.n;
        uint8_t q; int d = progAt(pad.prog, b, &q);
        int n = voiceFor(root, s, d, padQuality(q, sc, c), maxV, lo, hi, prev, &np, PAD_MODE[sc], ch);
        int at = (c * lenSteps + off) % 64;
        poly::add((uint8_t)at, (uint16_t)(lenSteps * 6 + 1), (uint8_t)((sc == 1 ? 66 : 72) + hpct(pad.seed, c, 4) / 8), 0, poly::F_TIE, ch, n);
        for(int q2 = b; q2 < (c + 1) * 4 / P.n; q2++) top[q2] = ch[n - 1];
    }
    if(profileVoices() < 6) return;                 // sparkles only with a voice to spare (SHRUB): never steal a chord note
    int lastSp = -8;
    for(int st = 0; st < 64; st++){
        if((st - off + 64) % lenSteps == 0 || st - lastSp < 5 || hpct(pad.seed, st, 7) >= 14) continue;
        lastSp = st;
        int b = st / 16;
        uint8_t q; int d = progAt(pad.prog, b, &q);
        int p = degNote(root, s, d + (hpct(pad.seed, st, 8) < 50 ? 4 : 2) + 7);
        while(p < top[b] + 3) p += 12; while(p > 100) p -= 12;
        uint8_t note = (uint8_t)p;
        uint8_t thr = (uint8_t)(40 + hpct(pad.seed, st, 9) * 80 / 100);
        poly::add((uint8_t)st, 30, 58, thr, 0, &note, 1);
    }
}
static void padNew(){
    pad.prog = pickProg(POOL_PAD, sizeof POOL_PAD);
    static const uint8_t OFS[6] = {0, 0, 0, 1, 2, 3};
    pad.entry = OFS[rng.rng(0, 5)];
    pad.seed = rng.next();
}
static void padFlux(){ pad.seed = rng.next(); if(rng.pct() < 40) pad.prog = pickProg(POOL_PAD, sizeof POOL_PAD); }
static int padSparkles(int en){ int n = 0; for(int k = 0; k < poly::evN; k++) if(poly::ev[k].thr && en >= poly::ev[k].thr) n++; return n; }

// ── SHRUB scenes (CC, value) ──
struct CcPair { uint8_t cc, v; };
static const CcPair SCENE_PAD[4][21] = {
  { {73,40},{75,80},{78,100},{72,85}, {71,30},{80,64},{28,20},{29,30},{79,40},{27,0},  {91,55},{106,80},{107,75},{93,30},{94,70},{105,75},{76,30},{92,0},{95,0},{102,0},{110,0} },   // DUB
  { {73,72},{75,90},{78,110},{72,110},{71,15},{80,64},{28,40},{29,45},{79,70},{27,10}, {91,90},{106,120},{107,110},{93,60},{94,30},{105,50},{76,20},{92,0},{95,0},{102,0},{110,0} },  // AIR
  { {73,55},{75,85},{78,105},{72,95}, {71,45},{80,64},{28,25},{29,15},{79,90},{27,26}, {91,70},{106,100},{107,100},{93,10},{94,40},{105,60},{76,12},{92,8},{95,0},{102,0},{110,0} },  // DARK
  { {73,20},{75,70},{78,80},{72,90},  {71,25},{80,64},{28,10},{29,60},{79,30},{27,0},  {91,75},{106,90},{107,85},{93,80},{94,50},{105,55},{76,45},{92,0},{95,0},{102,0},{110,0} },   // GLASS
};
static const CcPair SCENE_STAB[21] = {
    {73,0},{75,32},{78,0},{72,40}, {71,35},{80,90},{28,12},{29,20},{79,40},{27,0},
    {91,30},{106,60},{107,55},{93,0},{94,55},{105,62},{76,30},{92,0},{95,0},{102,0},{110,0}
};

// ── SHRUB scenes for the single-line engines (synth voice, SHRB profile) ──
// Factory CC map (guide, appendix C): 20/21 WT POS A/B, 22/23 warp A/B, 26 SUB, 27 NOISE,
// 28/29 DETUNE A/B, 72 ENV1 R, 73 ENV1 A, 75 ENV1 D, 78 ENV1 S, 79 FAT, 91 REVERB, 92 DIST,
// 93 CHORUS, 94 DELAY, 95 PHASER, 102 FLANGER, 103 COMP, 104 DIST DRIVE, 105 DELAY FB,
// 106/107 REVERB SIZE/DECAY, 108/109/110 FX FILTER CUT/RES/MIX.
// Left out on purpose: the CCs the SHRB profile already sends every step (74 cutoff, 71 res,
// 82/81/83 ENV2, 80 ENV2 amount, 70 drive, 5 glide), so the scene and the energy never fight.
// Every scene sets the same full list (from BASE), so a Pad scene never leaves reverb,
// chorus, LFO or noise behind. Kept dry on purpose: only Pad is an ambient sound.
static const CcPair SC_ELC[] = {{73,0},{75,35},{78,0},{72,10},{26,65},{27,0},{28,0},{29,4},{79,25},{22,45},{23,15},{76,30},{91,0},{106,45},{107,35},{93,0},{94,8},{105,20},{92,8},{104,25},{95,18},{102,0},{103,55},{108,127},{109,0},{110,0}};
static const CcPair SC_TUR[] = {{73,0},{75,55},{78,55},{72,40},{26,25},{27,3},{28,5},{29,8},{79,35},{22,35},{23,35},{76,30},{91,16},{106,50},{107,40},{93,0},{94,16},{105,30},{92,0},{104,0},{95,8},{102,0},{103,40},{108,127},{109,0},{110,0}};
static const CcPair SC_ARP[] = {{73,0},{75,38},{78,45},{72,32},{26,15},{27,0},{28,5},{29,8},{79,40},{22,25},{23,25},{76,30},{91,14},{106,50},{107,40},{93,0},{94,22},{105,32},{92,0},{104,0},{95,0},{102,0},{103,40},{108,127},{109,25},{110,35}};   // (78: sustain level = (CC/127)^2)
static uint32_t elSeed = 1;                // new wavetable places for Electro on every V
// The 303 bass voice (S303 profile): Electro sets BASS WAVE 89 (square) and BASS ACC 119
static const CcPair S3_ELC[] = {{89,127},{119,70}};
// Melody, Bass, ML-185 and Acid keep the SHRUB preset as it is: only cutoff, resonance and
// the tail (worked out from the pattern and the BPM). After an engine that set a scene,
// these undo what a scene leaves behind that would smear a line: slow attack, FX tails.
static const CcPair SC_LINE[] = {{73,0},{75,64},{78,100},{91,0},{93,0},{94,0},{95,0},{102,0},{110,0},{27,0},{92,0}};
static const CcPair S3_LINE[] = {{89,0},{119,64}};
static bool sceneTouched = false, scene303Touched = false;
// Envelope times worked out from the BPM (Sequencer.h envUpdate): up to 3 CCs, sent one a
// step in turn (the cache drops repeats). Line engines: the tail only (ENV1 RELEASE 72, or
// the 303's BASS DCY 118). Scene engines on SHRB: attack 73, decay 75, release 72 and
// LFO1 RATE 76 (a period of whole bars).
static volatile uint8_t envCC[4] = {CC_NONE, CC_NONE, CC_NONE, CC_NONE}, envVal[4] = {0, 0, 0, 0}, envN = 0;
static inline bool lineEngine(){ return engine == ENGINE_MELODY || engine == ENGINE_BASS || engine == ENGINE_ML185 || engine == ENGINE_ACID; }
static inline bool envEngine(){ return engine == ENGINE_STABS || engine == ENGINE_PAD || engine == ENGINE_ARP || engine == ENGINE_ELECTRO || engine == ENGINE_TURING; }
static inline void envSend(int step){ if(envN && !isMuteCC){ int k = step % envN; if(envCC[k] < 128) mCC(envCC[k], envVal[k]); } }
#define SC_N(a) (int)(sizeof(a) / sizeof((a)[0]))

namespace poly {
static const CcPair* sceneQ = nullptr;      // pending SHRUB scene, sent a few CCs per pass
static int sceneN = 0, scenePos = 0, sceneProf = -1;
static void sceneLoad(const CcPair* q, int n){ sceneQ = q; sceneN = n; scenePos = 0; sceneProf = activeProfile; }
static void sceneService(int budget){
    if(!sceneQ) return;
    if(isMuteCC || activeProfile != sceneProf){ sceneQ = nullptr; return; }   // never sent to another synth
    while(budget > 0 && scenePos < sceneN){
        uint8_t c = sceneQ[scenePos].cc, v = sceneQ[scenePos].v; scenePos++;
        if(envEngine() && (c == 72 || c == 73 || c == 75 || c == 76)) continue;   // times and LFO rate come from the BPM (envUpdate)
        mCC(c, v); budget--;
    }
    if(scenePos >= sceneN) sceneQ = nullptr;
}
} // namespace poly

static inline bool shrubTarget(){ return (PROFILES[activeProfile].flags & PF_SHRUB) != 0; }
static inline bool shrub303(){ return (PROFILES[activeProfile].flags & PF_S303) != 0; }

// The SHRUB scene of the current engine, for SHRUB targets only (SHRB synth voice, S303 bass
// voice). Sent on V, engine change, Tab to SHRUB, Z/E re-render, load and undo; a couple of
// CCs per pass of the MIDI task, and the CC cache drops values that are already there.
static void shrubScene(){
    tailUpdate(currentBpm);
    if(shrub303()){
        if(engine == ENGINE_ELECTRO){ poly::sceneLoad(S3_ELC, SC_N(S3_ELC)); scene303Touched = true; }
        else if(lineEngine() && scene303Touched){ poly::sceneLoad(S3_LINE, SC_N(S3_LINE)); scene303Touched = false; }
        return;
    }
    if(!shrubTarget()) return;
    switch(engine){
        case ENGINE_PAD:     poly::sceneLoad(SCENE_PAD[pad.scene % 4], 21); sceneTouched = true; break;
        case ENGINE_STABS:   poly::sceneLoad(SCENE_STAB, 21); sceneTouched = true; break;
        case ENGINE_ELECTRO: poly::sceneLoad(SC_ELC, SC_N(SC_ELC)); sceneTouched = true; break;
        case ENGINE_TURING:  poly::sceneLoad(SC_TUR, SC_N(SC_TUR)); sceneTouched = true; break;
        case ENGINE_ARP:     poly::sceneLoad(SC_ARP, SC_N(SC_ARP)); sceneTouched = true; break;
        default:
            if(lineEngine() && sceneTouched){ poly::sceneLoad(SC_LINE, SC_N(SC_LINE)); sceneTouched = false; }
            break;
    }
}
static inline void polyScene(){ shrubScene(); }

// Movement on SHRUB, ticks 1..3 of each step (the step's own CCs go out on ticks 4..5):
// one CC a tick at most, the cache drops repeats.
//   Melody, Bass, ML-185, Acid: only the tail (cutoff and resonance come with each step)
//   Electro WT POS A jumps to a new place each bar (stable per pattern)
//   Turing  WT POS A/B read from the register, so each mutation also changes the tone
//   Arp     the FX filter sweeps once a phrase, wider with energy
//   303 voice (S303), Electro: the accent amount follows energy
static void shrubMotion(int step, int tick){
    if(isMuteCC || tick < 1 || tick > 3) return;
    int en = energy;
    if(tick == 3) envSend(step);                       // envelope times (BPM), one CC a step
    if(lineEngine()) return;
    if(shrub303()){
        if(tick == 2 && engine == ENGINE_ELECTRO) mCC(119, (uint8_t)constrain(40 + en / 2, 0, 127));
        return;
    }
    if(!shrubTarget()) return;
    float ph = (float)(step * 6 + tick) / 384.0f;
    float tri = fabsf(fmodf(ph + 0.25f, 1.0f) * 2.0f - 1.0f);            // 0..1..0 over the phrase
    switch(engine){
        case ENGINE_ELECTRO:
            if(tick == 1) mCC(20, (uint8_t)(35 + hpct(elSeed * 977u + 13u, step / 16, 21) * 30 / 100));
            break;
        case ENGINE_TURING:
            if(tick == 1) mCC(20, (uint8_t)(35 + ((tm.reg >> 8) & 0xFF) * 35 / 255));
            else if(tick == 2) mCC(21, (uint8_t)(35 + (tm.reg & 0xFF) * 35 / 255));
            break;
        case ENGINE_ARP:
            if(tick == 1) mCC(108, (uint8_t)constrain(80 + (int)((8 + en / 8) * (tri * 2.0f - 1.0f)), 0, 127));
            break;
        default: break;
    }
}

// ── SHRUB filter cutoff (measured on the unit): f = 8 Hz * 2761.75^(CC/127), so one CC step
// is ~1.08 semitones. The cutoff sits on a harmonic of the part's register: the median
// note of the pattern (or the chords) times the engine's harmonic, so a bass, a lead and a
// pad are equally "open" for what they play. Energy and accents move it in semitones
// around that base: from energy 64 up by the engine's range below; from 64 down to 0 it
// closes all the way to just under the part's fundamental (0.7 x the median note, at
// least 40 Hz), so energy 0 is a really closed filter, not the base minus a few semitones.
// Only for the SHRB synth voice; other synths keep their own values.
//   engine   harmonic  energy +-  accent     engine   harmonic  energy +-  accent
//   Bass        6         6        +4       Electro      6         7        +7
//   Acid        4         9       +12       Turing       8         7         0
//   ML-185      8         7        +4       Arp          8         6        +3
//   Melody     10         7        +3       Stabs        4    phrase sweep 5..13
//   Pad  DUB 4, AIR 10, DARK 3, GLASS 12, phrase sweep 3..9
// Kept between 40 Hz and 9 kHz.
static const float CUT_LOG = 7.92361f;                          // ln(22094 / 8)
static const float CC_PER_SEMI = 127.0f / (12.0f * CUT_LOG / 0.693147f);   // ~0.926
static inline float hzToCutCC(float hz){ return 127.0f * logf(hz / 8.0f) / CUT_LOG; }
static inline float cutCCtoHz(float cc){ return 8.0f * expf(cc / 127.0f * CUT_LOG); }
static volatile float cutBaseCC = 70;                            // set from the pattern (envUpdate)
static volatile float cutLowCC  = 30;                            // energy 0: just under the fundamental
struct CutRule { float harm; int8_t enRange, acc; };
static CutRule cutRule(){
    switch(engine){
        case ENGINE_BASS:    return {6, 6, 4};
        case ENGINE_ACID:    return {4, 9, 12};
        case ENGINE_ML185:   return {8, 7, 4};
        case ENGINE_MELODY:  return {10, 7, 3};
        case ENGINE_ELECTRO: return {6, 7, 7};
        case ENGINE_TURING:  return {8, 7, 0};
        case ENGINE_ARP:     return {8, 6, 3};
        case ENGINE_STABS:   return {4, 0, 0};
        case ENGINE_PAD: { static const float H[4] = {4, 10, 3, 12}; return {H[pad.scene % 4], 0, 0}; }
        default:             return {6, 6, 0};
    }
}
static inline uint8_t cutClamp(float cc){ return (uint8_t)constrain((int)lroundf(cc), (int)hzToCutCC(40), (int)hzToCutCC(9000)); }
// The base from a typical note of the part (MIDI note number)
static void cutSetBase(int note){
    float f0 = 440.0f * powf(2.0f, (float)(note - 69) / 12.0f);
    float base = hzToCutCC(constrain(f0 * cutRule().harm, 150.0f, 6000.0f));
    float low  = hzToCutCC(constrain(f0 * 0.7f, 40.0f, 400.0f));
    if(low > base - 12.0f) low = base - 12.0f;                   // at least ~13 semitones to close
    cutLowCC = low; cutBaseCC = base;
}
// Energy -> cutoff CC: 0 = closed (cutLowCC), 64 = the base, 127 = base + up semitones
static inline float cutAtEnergy(int en, float up){
    if(en >= 64) return cutBaseCC + (float)(en - 64) / 63.0f * up * CC_PER_SEMI;
    return cutLowCC + (cutBaseCC - cutLowCC) * (float)en / 64.0f;
}
// A single-line engine's cutoff for one step on SHRB
static inline uint8_t shrubCutCC(bool accent){
    CutRule r = cutRule();
    return cutClamp(cutAtEnergy(energy, (float)r.enRange) + (accent ? (float)r.acc * CC_PER_SEMI : 0.0f));
}

// Slow movement, one CC a tick at most (the cache drops repeats).
// Pad: filter breathes over the phrase, depth with ENERGY; on SHRUB the wavetable
// position of both oscillators drifts over two phrases. Stabs: the dub filter sweep.
static void polyMotion(int step, int tick){
    if(isMuteCC) return;
    float ph = (float)(step * 6 + tick) / 384.0f;               // 0..1 over the 4 bars
    int en = energy;
    int cut;
    if(shrubTarget()){                                  // SHRUB: around the chords' harmonic, in semitones
        float depth = engine == ENGINE_PAD ? 3.0f + en / 20.0f : 5.0f + en / 16.0f;
        float sw = engine == ENGINE_PAD ? sinf(6.2831853f * ph) : sinf(6.2831853f * ph - 1.5707963f);
        cut = cutClamp(cutAtEnergy(en, 4.0f) + depth * sw * CC_PER_SEMI);
    } else if(engine == ENGINE_PAD){
        int base = PAD_CUT[pad.scene % 4] + (en - 64) / 5;
        int depth = 5 + en / 9;
        cut = base + (int)(depth * sinf(6.2831853f * ph));
    } else {
        int base = 40 + en / 3;
        int depth = 10 + en / 6;
        cut = base + (int)(depth * sinf(6.2831853f * ph - 1.5707963f));
    }
    cut = constrain(cut, 8, 120);
    poly::lastCut = (uint8_t)cut;
    if(tick == 5){ envSend(step); return; }            // envelope times (BPM), one CC a step
    if(tick & 1){
        if(engine == ENGINE_PAD && shrubTarget()){
            float tri = fabsf(fmodf(ph + 0.25f, 1.0f) * 2.0f - 1.0f);   // 0..1..0 over the phrase
            int wa = 20 + (int)(80 * tri), wb = 100 - (int)(70 * tri);
            if(tick == 1) mCC(20, (uint8_t)wa); else if(tick == 3) mCC(21, (uint8_t)wb);
        }
    } else if(pCutoff() != CC_NONE){
        mCC(pCutoff(), (uint8_t)cut);
    }
}

#endif // ENGINES_H
