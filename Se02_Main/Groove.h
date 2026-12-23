#ifndef GROOVE_H
#define GROOVE_H

// =============================================================================
// SE-02 BRAIN — Groove.h
// GROOVEBOX mode (boot option 3): SHRUB only, three parts that play together.
//   SYN  SHRUB's synth voice (SHRB profile): Stabs, Pad, Arp or Melody
//   BAS  SHRUB's 303 bass voice (S303 profile): a bass line written against the kick
//   DRM  SHRUB's drum machine (DrumGen, channel 10)
// The drum STYLE leads: it picks the bass patterns, how the bass treats the kick,
// the register, the gate, the progressions, the scale and the synth part.
// Order of generation: drums -> harmony -> bass (reads the kick and the chords)
// -> synth (the chords; Melody and Arp leave room where the bass plays).
// Each part has its own seeds, so a new drum groove refits the same bass line to
// the new kick instead of replacing it.
// The style tables (bass patterns, kick rules, register, gate, progressions) follow
// JIANT's genre tables (gen_tables.c), Copyright (C) 2026 Juan Ignacio Antonucci
// (Juan Jiant), GPL-3.0-only.
// Included by Sequencer.h after the engines and the undo snapshot.
// =============================================================================

namespace grv {

enum { W_BAS, W_SYN, W_DRM, W_CHD, W_ARP, W_ACD, W_N };   // the first three: the mute keys A S D; the last three: JIANT mode (Jiant.h)
static const char* const WIN_NAMES[W_N] = {"BAS", "SYN", "DRM", "CHD", "ARP", "ACD"};
static inline int winN(){ return jiantMode ? W_N : 3; }
// JIANT's tracks in window order: T1 DRM, T2 BAS, T3 SYN, T4 CHD, T5 ARP, T6 ACD
static const uint8_t WIN_TRACK[W_N] = {2, 3, 1, 4, 5, 6};
static const uint8_t TRACK_WIN[7] = {0, W_DRM, W_BAS, W_SYN, W_CHD, W_ARP, W_ACD};
// Jiant.h's parts (defined there; they do nothing outside JIANT mode)
static void jStyle(); static void jNewAll(); static void jProcess(); static void jSnap(); static void jUndo(); static void jResetCC();

// ── How the bass treats the kick ──
//  ANSWER   the kick's steps belong to the kick: the bass rests there and answers between
//  SUSTAIN  the bass plays through, softer and without accent under the kick (note sidechain)
//  INTERLOCK the bass rests on the kick and may hit the step right after it
//  DOUBLE   the bass may double the kick where it would rest
enum { KM_ANSWER, KM_SUSTAIN, KM_INTERLOCK, KM_DOUBLE, KM_N };
static const char* const KM_NAMES[KM_N] = {"ANSWER", "SUSTN", "LOCK", "DOUBLE"};

// ── Bass patterns: a character a step (16 a bar; 1, 2 or 4 bars) ──
// '.' rest  '=' hold the note before  'R' root  'r' root soft  'x' dead note
// '2' '3' '5' '6' '7' '9' the chord's degrees  'L' fifth below  '8' octave
// 'A' a semitone under the next chord's root  'B' a semitone above it
// 'N' the next chord's root early.  Flags: 'a' accent  's' slide  'g' ghost
struct BArch { const char* name; const char* n; const char* f; };
enum { BA_OFFBEAT, BA_OFFOCT, BA_BOUNCE, BA_DEEPWALK, BA_ROLL16, BA_OCTBNC, BA_DETROIT, BA_SYNTHW,
       BA_ITALO, BA_ITALO16, BA_PSY, BA_UKG, BA_SPEEDG, BA_AROUND, BA_ANGULAR, BA_DUST, BA_DUB,
       BA_PEDAL, BA_DNB, BA_JUNGLE, BA_WOBBLE, BA_NITZER1, BA_NITZER2, BA_NITZER3, BA_ACID, BA_N };
static const BArch ARCH[BA_N] = {
    {"OFFBT", "..R...R...R...R.", nullptr},
    {"OFFOC", "..8...R...8...R.", nullptr},
    {"BOUNC", "R.8.R.8.R.8.R.8A", "a..............."},
    {"WALK",  "R..R..5..7.8..5R", "a.............s."},
    {"ROLL",  "RRRRRRRRRRRRRRRR", "..a...a...a...a."},
    {"OCTBN", "R.8.R.8.R.8.R.85", nullptr},
    {"DTRT",  "R..R..5.7..8....R..R..5.6..5..3.", nullptr},
    {"SYNTW", "R585R585R585R585", nullptr},
    {"ITALO", "R.8.R.8.R.8.R.8.", nullptr},
    {"ITA16", "RR88RR88RR88RR88", nullptr},
    {"PSY",   ".RRR.RRR.RRR.RRR", nullptr},
    {"UKG",   "R..R..5...R..7.N", "..............s."},
    {"SPEED", "R.8...8.R.8...58", "..............s."},
    {"ROUND", "R..x3.R.x5.5..NR", "...g....g.....s."},
    {"ANGLR", "R..R..7..R..5..8", nullptr},
    {"DUST",  "R..R.R........78", nullptr},
    {"DUB",   "R=====....5R===.", "..........s....."},
    {"PEDAL", "R===============================================================", nullptr},
    {"DNB",   "R=====..R==...7=", "..............s."},
    {"JUNGL", "R..R..R...R.R...", nullptr},
    {"WOBBL", "R=========R===5=", "..............s."},
    {"EBM1",  "R.R8R.R8R.R3R8R8", "a...a...a...a..."},
    {"EBM2",  "RR8RRR8RRR8RRR3RRR8RRR8RRR8RR2R8", "a...a...a...a...a...a...a...a..."},
    {"EBM3",  "R.RR.R8.R.RR.R3.", "a.....a.a.....a."},
    {"ACID",  nullptr, nullptr},                 // the 303's rules, written per seed
};

// ── Bass voice sound on SHRUB (CC on the bass channel): wave, res, env, decay, cutoff base ──
struct BTone { uint8_t wave, res, env, dcy, cut; };
enum { BT_HOUSE, BT_TECHNO, BT_MACHINE, BT_SUB, BT_ACID, BT_N };
static const BTone BTONE[BT_N] = {
    {  0, 30, 40, 55, 45},     // house: saw, round
    {  0, 50, 60, 45, 38},     // techno: saw, tighter
    {127, 45, 55, 40, 50},     // electro / EBM / italo: square
    {127, 20, 25, 80, 32},     // dub / dnb: low and long
    {  0, 95, 85, 55, 28},     // acid
};

// ── The styles, in DrumGen's genre order ──
// bass: three patterns   lo: the root's lowest note   km: kick rule   gate: % of a step
// prog: three progressions (Engines.h PROGS)   part: the synth part   scl: two scales   tone
struct Style { uint8_t bass[3], lo, km, gate, prog[3], part, scl[2], tone; };
static const Style STY[] = {
    {{BA_OFFBEAT, BA_BOUNCE, BA_OFFOCT},   36, KM_ANSWER,    45, {3, 2, 10},  ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_HOUSE},   // HOUSE
    {{BA_DEEPWALK, BA_OFFBEAT, BA_UKG},    36, KM_ANSWER,    50, {3, 11, 4},  ENGINE_STABS,  {SC_DORIAN, SC_MINOR}, BT_HOUSE},   // DEEP
    {{BA_OFFBEAT, BA_DEEPWALK, BA_ROLL16}, 36, KM_ANSWER,    40, {0, 1, 3},   ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_HOUSE},   // MICRO
    {{BA_OFFBEAT, BA_OFFOCT, BA_BOUNCE},   36, KM_ANSWER,    40, {0, 1, 2},   ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_HOUSE},   // TECH HOUSE
    {{BA_ROLL16, BA_OCTBNC, BA_OFFBEAT},   33, KM_SUSTAIN,   45, {0, 1, 0},   ENGINE_STABS,  {SC_MINOR, SC_MINOR},  BT_TECHNO},  // TECHNO
    {{BA_DETROIT, BA_OCTBNC, BA_SYNTHW},   36, KM_SUSTAIN,   50, {2, 7, 10},  ENGINE_PAD,    {SC_MINOR, SC_DORIAN}, BT_HOUSE},   // DETROIT
    {{BA_DUB, BA_PEDAL, BA_OFFBEAT},       31, KM_SUSTAIN,   70, {0, 3, 2},   ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_SUB},     // DUB TECHNO
    {{BA_ROLL16, BA_PSY, BA_OFFBEAT},      33, KM_SUSTAIN,   40, {0, 0, 12},  ENGINE_ARP,    {SC_MINOR, SC_DORIAN}, BT_TECHNO},  // HYPNOTIC
    {{BA_ROLL16, BA_PSY, BA_OCTBNC},       33, KM_SUSTAIN,   40, {0, 1, 1},   ENGINE_STABS,  {SC_MINOR, SC_MINOR},  BT_TECHNO},  // HARD
    {{BA_SYNTHW, BA_ITALO16, BA_ANGULAR},  36, KM_DOUBLE,    40, {1, 0, 7},   ENGINE_ARP,    {SC_MINOR, SC_MINOR},  BT_MACHINE}, // ELECTRO
    {{BA_NITZER1, BA_NITZER2, BA_NITZER3}, 33, KM_DOUBLE,    45, {0, 1, 1},   ENGINE_STABS,  {SC_MINOR, SC_MINOR},  BT_MACHINE}, // EBM
    {{BA_ITALO, BA_ITALO16, BA_SYNTHW},    36, KM_DOUBLE,    40, {9, 8, 5},   ENGINE_ARP,    {SC_MINOR, SC_MINOR},  BT_MACHINE}, // ITALO
    {{BA_ACID, BA_JUNGLE, BA_AROUND},      33, KM_INTERLOCK, 50, {0, 3, 2},   ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_ACID},    // BREAKS
    {{BA_UKG, BA_SPEEDG, BA_DEEPWALK},     33, KM_INTERLOCK, 45, {3, 11, 10}, ENGINE_STABS,  {SC_MINOR, SC_DORIAN}, BT_HOUSE},   // UK GARAGE
    {{BA_DNB, BA_JUNGLE, BA_WOBBLE},       29, KM_DOUBLE,    90, {2, 10, 0},  ENGINE_PAD,    {SC_MINOR, SC_DORIAN}, BT_SUB},     // DNB
    {{BA_JUNGLE, BA_ANGULAR, BA_DUST},     33, KM_INTERLOCK, 50, {7, 2, 12},  ENGINE_MELODY, {SC_MINOR, SC_DORIAN}, BT_MACHINE}, // IDM
};
static const int STY_N = (int)(sizeof(STY) / sizeof(STY[0]));
static inline const Style& style(){ return STY[drm::genre == drm::GENRE_GRIDS ? 4 : ((drm::genre % STY_N) + STY_N) % STY_N]; }   // GRIDS plays with the techno parts

// The synth parts Z cycles through
static const uint8_t PARTS[4] = {ENGINE_STABS, ENGINE_PAD, ENGINE_ARP, ENGINE_MELODY};
// JIANT mode: T3 is the lead (chords and arp have their own tracks, T4 and T5)
static const uint8_t JPARTS[3] = {ENGINE_MELODY, ENGINE_ML185, ENGINE_TURING};

// ── State (saved in a groovebox slot; drums and synth live in the normal state) ──
struct GrvState { uint32_t bSeed, vSeed; uint8_t arch, km, prog, win; };
static GrvState g = {0x51A7u, 0xB055u, 0, KM_SUSTAIN, 0, W_BAS};
static volatile bool mute[W_N] = {false, false, false, false, false, false};
static volatile int8_t bOct = 0;               // bass octave, Left / Right in BAS (-2 .. +2), on top of the style's register
static int8_t PROF_SYN = 3, PROF_BAS = 4;      // found by flag at init

// What the loop asks for (handled under the pattern lock, see process())
static volatile bool tNewSyn = false, tNewBas = false, tNewDrm = false, tNewAll = false;
static volatile bool tDrmRegen = false, tStyle = false, tUndo = false;
static volatile int8_t tPartEng = -1;            // Z on SYN: the next part
static volatile bool tBasVary = false, tDrmFlux = false;
static volatile int8_t tStyleDir = 0;

// ── Bass pattern ──
enum { B_ON = 1, B_TIE = 2, B_SLD = 4, B_ACC = 8, B_GHOST = 16 };
struct BStep { uint8_t note, vel, fl; };
static BStep bpat[64];
static uint8_t bGate = 5;                         // ticks a note ends with (mute, end of a tie)
static uint8_t bLeg  = 80;                        // % of the gap to the next note a plain note rings
static uint32_t lastSig = 0;
static volatile bool bassChanged = false;         // the screen redraws
static volatile int uiStep = -1;                  // the drums' and bass's step on screen

// The kick the bass plays against. On GRIDS a high fill can put a kick on most 16ths; the bass
// then reads only the ones that carry the groove (accented or on a beat), or ANSWER mode left it silent.
static inline bool kick(int i){
    const drm::DStep &d = drm::pat[i & 63];
    if(!(d.hit & 1u)) return false;
    return drm::genre != drm::GENRE_GRIDS || (d.acc & 1u) || (i & 3) == 0;
}
static inline uint8_t archNow(){ return g.arch < 3 ? style().bass[g.arch] : (uint8_t)BA_ACID; }

// ── Harmony shared with the synth part ──
static inline const ScaleDef* hsc(){ return chordScale(&SCALES[curScale]); }
static inline int chordDeg(int bar, uint8_t* q){ return progAt(g.prog, ((bar % 4) + 4) % 4, q); }
// The bass's root of the chord in bar b, in [lo, lo + 12)
static int bassRoot(int bar){
    uint8_t q; int d = chordDeg(bar, &q);
    int pc = degNote(rootNote, hsc(), d);
    int lo = style().lo;
    return lo + (((pc - lo) % 12) + 12) % 12;
}
// A degree of the chord in bar b over the bass root (k scale steps above the chord's root)
static int bassTone(int bar, int k){
    uint8_t q; int d = chordDeg(bar, &q);
    int r = bassRoot(bar);
    if(q & Q_FMAJ){ if(k == 2) return r + 4; if(k == 4) return r + 7; }
    return r + degNote(0, hsc(), d + k) - degNote(0, hsc(), d);
}
static inline bool sameChord(int b1, int b2){ uint8_t q1, q2; return chordDeg(b1, &q1) == chordDeg(b2, &q2) && q1 == q2; }

static void put(int i, int n, int vel, uint8_t fl){
    int lo = style().lo;
    while(n > lo + 26) n -= 12;
    while(n < lo - 7) n += 12;
    bpat[i].note = (uint8_t)constrain(n, 12, 96);
    bpat[i].vel  = (uint8_t)constrain(vel, 20, 127);
    bpat[i].fl   = (uint8_t)(B_ON | fl);
}

// The 303's habits (JIANT's acid rules): pitches weighted from the chord's root,
// (as in JIANT the line runs through the kick: only SUSTAIN and DOUBLE touch it)
// the beats always, the rest by energy, ~3 accents and 2..3 slides a bar.
// A 2-bar line repeated, its last half bar varied.
static void renderAcid(int amt){
    for(int i = 0; i < 64; i++){
        int k = i % 32, salt = (i >= 56) ? 40 : 0;           // bar 4's last half: a variation
        uint32_t s = g.bSeed + (uint32_t)salt;
        bool play = (k % 4 == 0) || hpct(s, k, 1) < 30 + amt / 2;
        if(!play) continue;
        int w = hpct(s, k, 2), bar = i / 16, r = bassRoot(bar), n;
        if(w < 55) n = r; else if(w < 70) n = r + 12; else if(w < 80) n = bassTone(bar, 6) - 12;
        else if(w < 90) n = bassTone(bar, 4); else if(w < 95) n = bassTone(bar, 2); else n = bassTone(bar, 1);
        uint8_t fl = 0; int vel = 96;
        if(hpct(s, k, 4) < 30){ fl |= B_ACC; vel = 115; }
        put(i, n, vel, fl);
    }
    for(int i = 0; i < 64; i++){                               // slides: between two played notes
        int k = i % 32;
        if((bpat[i].fl & B_ON) && (bpat[(i + 1) & 63].fl & B_ON) && hpct(g.bSeed, k, 6) < 22) bpat[i].fl |= B_SLD;
    }
}

static void render(){
    const Style &st = style();
    int amt = drm::energy100();
    memset(bpat, 0, sizeof bpat);
    // The style's gate (40..90) sets how legato the line is: 70..95 % of the gap to the
    // next note, never shorter than ~5/6 of a 16th. (It used to be 40..90 % of ONE
    // 16th whatever came next, which made off-beat and walking lines clipped.)
    bLeg  = (uint8_t)constrain(st.gate / 2 + 50, 70, 95);
    bGate = 5;
    uint8_t a = archNow();
    if(a == BA_ACID) renderAcid(amt);
    else {
        const BArch &A = ARCH[a];
        int len = (int)strlen(A.n);
        bool held = false;
        // A pulse (8+ notes a bar: ROLL, ITA16, PSY, EBM, SYNTW) keeps its root and octave
        // character; a phrase line gets a real riff of its own each throw.
        int dens = 0; for(int k = 0; k < 16; k++) if(A.n[k % len] != '.' && A.n[k % len] != '=') dens++;
        const bool pulse = dens >= 8;
        for(int i = 0; i < 64; i++){
            char c = A.n[i % len], f = A.f ? A.f[i % len] : '.';
            int bar = i / 16;
            const int p = i % 16;
            // The throw's motif (V): decided per step of the bar, so it repeats bar after bar like
            // a riff; bars 2 and 4 answer with ~30 % of their steps their own (which ones: F).
            const int key = ((bar & 1) && hpct(g.vSeed, p, 33) < 30) ? p + 16 : p;
            bool chg = (i % 16 == 0) && !sameChord(bar, bar - 1);
            if(c == '.'){ held = false; continue; }
            if(c == '='){ if(held) bpat[i].fl = B_TIE; continue; }
            if(kick(i) && (i % 16) && (g.km == KM_ANSWER || g.km == KM_INTERLOCK) && c != 'x' && c != 'r' && !chg){ held = false; continue; }
            int r = bassRoot(bar), nb = bar + 1, n;
            switch(c){
                case '2': case '9': n = bassTone(bar, 1); break;
                case '3': n = bassTone(bar, 2); break;
                case '5': n = bassTone(bar, 4); break;
                case '6': n = bassTone(bar, 5); break;
                case '7': n = bassTone(bar, 6); break;
                case 'L': n = bassTone(bar, 4) - 12; break;
                case '8': n = r + 12; break;
                case 'A': n = sameChord(bar, nb) ? bassTone(bar, 4) : bassRoot(nb) - 1; break;
                case 'B': n = sameChord(bar, nb) ? bassTone(bar, 4) : bassRoot(nb) + 1; break;
                case 'N': n = bassRoot(nb); break;
                default:  n = r; break;                                   // R r x
            }
            // the riff's notes: a root slot of the template becomes the octave, the fifth, the
            // seventh or the third now and then (never the bar's first step or a chord change)
            if(c == 'R' && p && !chg){
                int h = hpct(g.bSeed, key, 31);
                if(pulse){ if(h < 12) n = r + 12; else if(h < 20) n = bassTone(bar, 4); }
                else if(h < 16) n = r + 12;
                else if(h < 30) n = bassTone(bar, 4);
                else if(h < 39) n = bassTone(bar, 6);
                else if(h < 44) n = bassTone(bar, 2);
            }
            if(chg && c != 'x') n = (c == '8') ? r + 12 : r;              // the root at every chord change
            // this throw's colour: now and then the octave instead of the root
            if(c == 'R' && f != 'a' && (i % 4) && hpct(g.vSeed, i, 3) < 10) n = r + 12;
            int vel = 96; uint8_t fl = 0;
            if(c == 'r') vel = 70;
            if(c == 'x'){ vel = 42; fl |= B_GHOST; }
            if(f == 'g'){ vel = 50; fl |= B_GHOST; }
            if(f == 'a'){ vel = 112; fl |= B_ACC; }
            if(f == 's') fl |= B_SLD;
            put(i, n, vel, fl);
            held = true;
        }
    }
    // The throw's rhythm (written lines only, ACID writes its own): a weak note left out,
    // a ghost after a note, the same every bar with bars 2 and 4 a little their own.
    if(a != BA_ACID){
        const char* tn = ARCH[a].n; int tl = (int)strlen(tn), dens = 0;
        for(int k = 0; k < 16; k++) if(tn[k % tl] != '.' && tn[k % tl] != '=') dens++;
        const bool pulse = dens >= 8;
        const bool kr = (g.km == KM_ANSWER || g.km == KM_INTERLOCK);
        for(int i = 0; i < 64; i++){
            int p = i % 16, bar = i / 16;
            int key = ((bar & 1) && hpct(g.vSeed, p, 33) < 30) ? p + 16 : p;
            BStep &s = bpat[i];
            if((s.fl & B_ON) && (p % 4) && !(s.fl & (B_ACC | B_SLD)) && hpct(g.bSeed, key, 34) < (pulse ? 6 : 12)){
                s.fl = 0;                                             // left out, with its tail
                for(int j = i + 1; j < 64 && bpat[j].fl == B_TIE; j++) bpat[j].fl = 0;
            } else if(!pulse && !s.fl && (p & 1) && i && (bpat[i-1].fl & B_ON) && !(kr && kick(i))
                      && hpct(g.bSeed, key, 35) < 15){
                put(i, bpat[i-1].note, 44, B_GHOST);                  // a ghost after the note
            }
        }
        // bar 4: a turnaround into the loop's first root, on half the throws (phrase lines)
        if(!pulse && hpct(g.bSeed, 99, 36) < 50){
            static const int8_t TA[2][3] = {{4, 6, -1}, {6, 4, -1}};   // fifth, seventh, a semitone under the root (or the other way)
            const int8_t *t = TA[hpct(g.bSeed, 98, 37) & 1];
            for(int k = 0; k < 3; k++){
                int i = 61 + k;
                if(kr && kick(i)) continue;
                for(int j = i; j < 64; j++) if(bpat[j].fl == B_TIE) bpat[j].fl = 0; else if(j > i) break;
                int n = t[k] >= 0 ? bassTone(3, t[k]) : bassRoot(0) - 1;
                put(i, n, k == 2 ? 88 : 80, 0);
            }
        }
    }
    // the kick doubled where the bass rests (DOUBLE), or answered on the step after it (INTERLOCK)
    if(g.km == KM_DOUBLE || g.km == KM_INTERLOCK){
        for(int i = 0; i < 64; i++){
            int j = (g.km == KM_DOUBLE) ? i : i + 1;
            if(!kick(i) || j >= 64 || bpat[j].fl) continue;
            if(hpct(g.bSeed, j, 5) >= (g.km == KM_DOUBLE ? 30 + amt / 4 : 35)) continue;
            put(j, bassRoot(j / 16), g.km == KM_DOUBLE ? 92 : 72, 0);
        }
    }
    // SUSTAIN: under the kick softer and never accented
    if(g.km == KM_SUSTAIN)
        for(int i = 0; i < 64; i++)
            if((bpat[i].fl & B_ON) && kick(i) && (i % 16)){ bpat[i].fl &= (uint8_t)~B_ACC; bpat[i].vel = (uint8_t)max(40, min(100, (int)bpat[i].vel) - 18); }
    // bar 4's pickup into the loop's first root
    bool kickRests = (g.km == KM_ANSWER || g.km == KM_INTERLOCK) && kick(62);
    if(!bpat[62].fl && !bpat[63].fl && !kickRests && hpct(g.vSeed, 62, 7) < 60)
        put(62, sameChord(3, 0) ? bassTone(3, 4) : bassRoot(0) - 1, 84, 0);
    // low energy thins the weak notes (never a beat, an accent or a slide's target)
    if(amt < 60){
        for(int i = 0; i < 64; i++){
            BStep &s = bpat[i];
            if(!(s.fl & B_ON) || !(i % 4) || (s.fl & B_ACC)) continue;
            if(i > 0 && (bpat[i - 1].fl & B_SLD)) continue;
            if(hpct(g.bSeed, i, 9) >= 60 - amt) continue;
            s.fl = 0;
            for(int j = i + 1; j < 64 && bpat[j].fl == B_TIE; j++) bpat[j].fl = 0;
            if(i > 0) bpat[i - 1].fl &= (uint8_t)~B_SLD;
        }
    }
    bassChanged = true;
}

// Everything the bass line depends on: when it changes the line is written again
static uint32_t signature(){
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v){ h = (h ^ v) * 16777619u; };
    for(int i = 0; i < 64; i++) if(kick(i)) mix((uint32_t)i + 1u);
    mix(g.bSeed); mix(g.vSeed); mix(g.arch); mix(g.km); mix(g.prog);
    mix((uint32_t)drm::genre); mix((uint32_t)rootNote); mix((uint32_t)curScale); mix((uint32_t)(drm::energy100() / 5));
    return h;
}

// ── The synth part reads the same progression ──
static void syncProg(){
    switch(engine){
        case ENGINE_STABS: stb.prog = g.prog; break;
        case ENGINE_PAD:   pad.prog = g.prog; break;
        case ENGINE_ARP:   arp.prog = g.prog; break;
        default: break;
    }
}
static void chooseProg(){
    const Style &st = style();
    const ScaleDef* s = hsc();
    for(int t = 0; t < 12; t++){ uint8_t p = st.prog[esp_random() % 3]; if(progOk(s, p)){ g.prog = p; return; } }
    g.prog = 0;
}
static void newSynth(){
    chooseProg();
    regeneratePattern();                 // the part's own pattern (and its SHRUB scene)
    syncProg();
    if(structEngine()) renderEngine();
}
static void newBass(){ g.bSeed = esp_random(); g.vSeed = esp_random(); }

// ── Bass voice CCs (its own channel and cache) ──
static int16_t bcc[128];
static uint8_t scnPos = 0xFF;
static inline uint8_t basBus(){ return (PROFILES[PROF_BAS].flags & PF_USB) ? fm1Bus() : (uint8_t)BUS_DIN; }
static inline uint8_t basCh(){ return (uint8_t)((PROFILES[PROF_BAS].ch - 1) & 0x0F); }
// JIANT mode: the 303 voice's cutoff, resonance and accent go to T2's CC102 / CC103 / CC104 (drive);
// its wave, envelope, decay and glide have no place there and are not sent.
static inline uint8_t jMap(uint8_t c){ return c == 115 ? 102 : c == 116 ? 103 : c == 119 ? 104 : 0xFF; }
static void bCC(uint8_t c, uint8_t v){
    if(jiantMode) c = jMap(c);
    if(isMuteCC || c >= 128) return;
    v &= 0x7F; if(bcc[c] == v) return;
    midiSend(basBus(), 0xB0 | basCh(), c, v, 3); bcc[c] = v;
}
static inline const BTone& tone(){ return BTONE[archNow() == BA_ACID ? BT_ACID : style().tone]; }
static void scene(){ scnPos = 0; }
static void sceneService(){
    if(scnPos >= 5) return;
    const BTone &t = tone();
    const uint8_t c[5] = {89, 116, 117, 118, 13}, v[5] = {t.wave, t.res, t.env, t.dcy, 40};
    bCC(c[scnPos], v[scnPos]); scnPos++;
}
static void resetCC(){ for(int i = 0; i < 128; i++) bcc[i] = -1; scene(); jResetCC(); }

// ── Bass player (MIDI task) ──
static int  cur = -1;         // the note sounding
static int  offT = 0;         // ticks to its NoteOff, 0 = held (tie / slide) or none
static void bOn(uint8_t n, uint8_t v){ midiSend(basBus(), 0x90 | basCh(), n, v, 3); }
static void bOff(uint8_t n){ midiSend(basBus(), 0x80 | basCh(), n, 0, 3); }
static void allOff(){ if(cur >= 0) bOff((uint8_t)cur); cur = -1; offT = 0; }

static void bassFire(int idx){
    const BStep &s = bpat[idx & 63], &nx = bpat[(idx + 1) & 63];
    bool muted = mute[W_BAS] || isMuteAll;
    bool holdOn = (nx.fl == B_TIE);
    if(s.fl & B_ON){
        if(muted){ if(cur >= 0 && offT == 0) offT = bGate; return; }   // no new note; the old one finishes
        bool slideIn = (cur >= 0 && offT == 0 && idx > 0 && (bpat[(idx - 1) & 63].fl & B_SLD));
        int n = constrain((int)s.note + 12 * bOct, 12, 108);
        if(slideIn && cur == n){ /* the same note: it just goes on */ }
        else if(slideIn){ bOn((uint8_t)n, s.vel); bOff((uint8_t)cur); }   // overlap: SHRUB's 303 glides
        else { if(cur >= 0) bOff((uint8_t)cur); bOn((uint8_t)n, s.vel); }
        cur = n;
        if(holdOn || (s.fl & B_SLD)) offT = 0;
        else if(s.fl & B_GHOST) offT = 3;                       // a ghost: half a 16th
        else {                                                  // rings into the gap before the next note
            int gap = 1;
            while(gap < 8 && !(bpat[(idx + gap) & 63].fl & (B_ON | B_TIE))) gap++;
            offT = constrain(gap * 5 * bLeg / 100, 5, 40);      // tick() counts 5 a step
        }
    } else if(s.fl & B_TIE){
        if(cur >= 0 && offT == 0 && (muted || !holdOn)){
            bool slideOut = false;                                  // a slide on the note's first step glides on
            for(int j = idx; j >= 0 && j > idx - 64; j--){ if(bpat[j & 63].fl & B_ON){ slideOut = (bpat[j & 63].fl & B_SLD) && (nx.fl & B_ON); break; } }
            if(!slideOut || muted) offT = bGate;
        }
    } else {
        if(cur >= 0 && offT == 0){ bOff((uint8_t)cur); cur = -1; }
    }
}

// Ticks 1..5 of a step: NoteOff timer; the bass voice's cutoff and accent follow energy
static void tick(int t){
    if(offT > 0 && --offT == 0 && cur >= 0){ bOff((uint8_t)cur); cur = -1; }
    if(t == 1) sceneService();
    else if(t == 2) bCC(115, (uint8_t)constrain(energy >= 64 ? tone().cut + energy / 3 : tone().cut + 21 - (64 - energy) * 51 / 64, 0, 127));   // energy 0: 30 below the tone's cut
    else if(t == 3) bCC(119, (uint8_t)constrain(40 + energy / 2, 0, 127));
}

// Melody and Arp leave room where the bass starts a note (not on the beats)
static inline bool synthYield(int idx){
    if(engine != ENGINE_MELODY && engine != ENGINE_ARP) return false;
    if(!(bpat[idx & 63].fl & B_ON) || !(idx % 4)) return false;
    // A busy bass (rolling 16ths, octave bounce) is a carpet, not a phrase: the arp and the
    // melody lock with it instead of going quiet on most steps (they used to drop ~half
    // their notes over such lines). They give way only to a bass note that stands out.
    int near = 0;
    for(int k = -2; k <= 2; k++) if(bpat[(idx + k) & 63].fl & B_ON) near++;
    if(near >= 3) return false;
    return hpct(g.bSeed ^ 0x51u, idx & 63, 13) < 55;
}

// ── Style: its defaults for the other parts ──
static void applyStyle(){
    const Style &st = style();
    g.km = st.km; g.arch = 0;
    curScale = (Scale)st.scl[0];
    Engine p = (Engine)st.part;
    if(jiantMode) p = st.tone == BT_TECHNO ? ENGINE_TURING : ENGINE_MELODY;   // T3: the lead
    if(engine != p){ engine = p; }
    scene();
    jStyle();
}

// ── Undo of the last V (synth and drums through the normal snapshot, the bass seeds here) ──
static GrvState undoG; static bool undoOk = false;
static void snap(){ takeSnapshot(undoSnap); undoG = g; undoOk = true; jSnap(); }

// Requests from the loop, on the MIDI task while playing (prepareStep) or in loop() when stopped
static void process(){
    if(!grooveMode) return;
    if(tUndo){ tUndo = false;
        if(undoOk && undoSnap.valid){
            Snapshot c; takeSnapshot(c); GrvState gc = g;
            engine = undoSnap.eng; restoreSnapshot(undoSnap); drm::regen(); g = undoG; syncProg(); if(structEngine()) renderEngine();
            undoSnap = c; undoG = gc;
            jUndo();
        }
    }
    if(tNewAll){ tNewAll = false; tNewSyn = tNewBas = tNewDrm = false; snap();
        const Style &st = style();
        curScale = (Scale)st.scl[esp_random() % 2];
        g.arch = (uint8_t)(esp_random() % 3);
        drm::fresh(); newBass(); newSynth(); scene(); jNewAll();
    }
    if(tNewDrm){ tNewDrm = false; snap(); drm::fresh(); }
    if(tNewBas){ tNewBas = false; snap(); newBass(); }
    if(tNewSyn){ tNewSyn = false; snap(); newSynth(); }
    if(tBasVary){ tBasVary = false; snap(); g.vSeed = esp_random(); }
    if(tDrmFlux){ tDrmFlux = false; snap(); drm::flux(); }
    if(tStyle){ tStyle = false;
        drm::genre = (drm::genre + drm::GENRE_N + tStyleDir) % drm::GENRE_N; tStyleDir = 0;
        applyStyle(); drm::regen(); newSynth();
    }
    if(tPartEng >= 0){ snap(); engine = (Engine)tPartEng; tPartEng = -1; newSynth(); }
    if(tDrmRegen){ tDrmRegen = false; drm::regen(); }
    jProcess();
    uint32_t sig = signature();
    if(sig != lastSig){ lastSig = sig; render(); }
}

// Boot into the groovebox: SHRUB's two voices, the style's parts, a first groove
static void init(){
    for(int i = 0; i < NUM_PROFILES; i++){
        if(jiantMode){                                    // JIANT FM: T3 the lead, T2 the bass
            if((PROFILES[i].flags & PF_JIANT) && PROFILES[i].ch == 3) PROF_SYN = (int8_t)i;
            if((PROFILES[i].flags & PF_JIANT) && PROFILES[i].ch == 2) PROF_BAS = (int8_t)i;
            continue;
        }
        if(PROFILES[i].flags & PF_SHRUB) PROF_SYN = (int8_t)i;
        if(PROFILES[i].flags & PF_S303)  PROF_BAS = (int8_t)i;
    }
    activeProfile = PROF_SYN;
    resetCC();
    applyStyle();
    drm::fresh(); newBass(); newSynth(); jNewAll();
    lastSig = signature(); render();
}

} // namespace grv

#endif // GROOVE_H
