#ifndef DRUMGEN_H
#define DRUMGEN_H

// =============================================================================
// SE-02 BRAIN — DrumGen.h : SHRUB DRUMS engine (key 5)
//
// Pattern generator ported from JIANT's gen_drums() (firmware/src/gen.c,
// gen_tables.c): Grids-style lane maps (a hit where the lane's level clears the
// density), per-genre maps, hat/open-hat/perc pools, hat accent cells, snare
// ghosts, bar 2/4 variations and phrase fills.
//   Portions Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
//   https://github.com/juanjiant-bit/JIANT  — GPL-3.0-only
// Because of this file the whole sketch is distributed under GPL-3.0-only.
//
// Changes vs JIANT: 16 club genres only; every random choice is a hash of
// (seed, step, lane) so ENERGY / COMPLEX sweep the SAME groove denser or
// sparser (like the Grids density knob) instead of throwing a new one;
// output is MIDI for the SHRUB drum machine on the M-VAVE FM-1; each throw
// also sets the kit: per-voice levels (DRUM CH CC 20-31) and, once their MIDI
// addresses are filled in below, the 4 sound knobs of each voice.
// =============================================================================

#include "Definitions.h"

namespace drm {

// ─────────────────────────────────────────────────────────────────
// SHRUB drum machine MIDI (SHRUB guide: DRUM CH default 10, GM notes,
// velocity 101-127 = accent, CL HAT chokes OP HAT; v1.93: CC 20-31 on the
// drum channel = mix levels of the 12 voices)
// ─────────────────────────────────────────────────────────────────

static const uint8_t CH = 10;          // SHRUB: GLOBAL > MIDI IN > DRUM CH
static inline uint8_t ch(){ return jiantMode ? 1 : (!grooveMode && chDrm) ? chDrm : CH; }   // JIANT FM: the DRUM track (T1); Settings > MIDI: the drum channel
static const int     LEN = 64;         // 4 bars of 16ths (globalStep range)

enum Voice { V_K1, V_K2, V_SD1, V_CLAP, V_SD2, V_LTOM, V_CHAT, V_HTOM, V_COW, V_FMP, V_OHAT, V_RIM, V_N };
static const char* const VOICE_NAMES[V_N] = {"KICK1","KICK2","SNR1","CLAP","SNR2","LTOM","CHAT","HTOM","COWB","FMPRC","OHAT","RIM"};

// Level CC per voice: SHRUB release notes V1.93/V1.94: CC 20-31 on DRUM CH set the 12 drum
// mix levels; since V2.23 the drum channel is isolated, so they never reach the synth.
// The notes name the slots BD SD CP LT MT HT CH OH RD CR CB CL, an older voice list than the
// guide's (V2.58) table, so the order below is the guide's table. If a level lands on the
// wrong drum, reorder this array; 0 = not sent.
static const uint8_t LEVEL_CC[V_N] = {20,21,22,23,24,25,26,27,28,29,30,31};

// The 4 sound knobs of each voice (guide): K TRANS PITCH BEND DECAY, SNARE TUNE
// SNAP FM/RING DECAY, CLAP SPREAD TONE CRISP DECAY, TOM TUNE BEND SHELL DECAY,
// HATS TUNE METAL TONE DECAY, COW/FM/RIM PITCH RATIO MOD DECAY.
// SHRUB does not publish their MIDI numbers (they are among its 424 NRPNs).
// Fill them in when known: {kind, number}; kind 1 = CC on CH, 2 = NRPN on CH.
// Until then the generator still computes the kit, it just isn't sent.
struct Addr { uint8_t kind; uint16_t num; };
static const Addr KNOB_ADDR[V_N][4] = {};   // all {0,0} = not sent

// ─────────────────────────────────────────────────────────────────
// JIANT tables (subset). Lanes: BD SD CP CH OH TM RS CB.
// '.' 0, '1'..'9' 26 a step, 'X' 255. Hit when level > 255 - density.
// ─────────────────────────────────────────────────────────────────

enum { L_BD, L_SD, L_CP, L_CH, L_OH, L_TM, L_RS, L_CB, L_N };

enum { DM_HOUSE, DM_DEEP, DM_MICRO, DM_TECHHOUSE, DM_TECHNO, DM_DETROIT, DM_DUBTECH, DM_HYPNO,
       DM_HARD, DM_ELECTRO, DM_EBM, DM_ITALO, DM_BREAKS, DM_UKG, DM_DNB, DM_IDM, DM_GRIDS };
static const char* const MAP[][L_N] = {
    {"X...8...X...8...", "", "....9.......9...", "7.3.7.3.7.3.7.3.", "..8...8...8...8.", "", ".......2......3.", ""},
    {"X...8...X...8..2", "", "....7.......7...", ".37..37..37..37.", "..8...8...8...8.", "", "...2......4.....", ""},
    {"X...8...X...8...", "", "", "..6...5.6.5...6.", "", "", "....6.......6...", ".2..2....3...2.."},
    {"X...8...X...8...", "", "....9.......9...", "7373737373737373", "..8...8...8...8.", "", "...5..5....5..5.", ""},
    {"X...9...X...9...", "", "....6.......6...", "..8...8...8...8.", "", "", "......5.....5..2", ""},
    {"X...9...X...9...", "", "....7.......7...", "6686668666866686", "..8...8...8...8.", "", "", ""},
    {"X...8...X...8...", "", "", "..5...5...5...5.", "", "", "...3......6.....", ""},
    {"X...9...X...9...", "", "", "5555555555555555", "", "..6..6....6..6..", ".4....4.4....4..", ""},
    {"X...X...X...X...", "", "....7.......7...", "8484848484848484", "..7...7...7...7.", "", "..3..3....3..3..", "......3.......3."},
    {"X.....8...8..7..", "....X.......X...", "....5.......5...", "7474747474747474", "", "", "", "6..6..6...6.6..."},
    {"X.6.X.6.X.6.X.6.", "....X.......X...", "....4.......4...", "..7...7...7...7.", "", "", "", ""},
    {"X...8...X...8...", "....9.......9...", "", "7.7.7.7.7.7.7.7.", "..7...7...7...7.", "..............44", "", ""},
    {"X.6.......8.....", "....X..3.3..X..3", "", "7.6.7.6.7.6.7.6.", "......5.......5.", "", "", ""},
    {"X......6..9.....", "....9.......9..3", "", "..7...7...7...7.", "......4.......5.", "", ".3..3.3...3..3..", ""},
    {"X.........8.....", "....X.......X..3", "", "6.5.6.5.6.5.6.5.", "", "", ".......3........", ""},
    {"", "", "", "", "", "", "", ""},   // procedural (euclids against each other)
};
static const char* const HAT_POOL[8] = {"7.7.7.7.7.7.7.7.", "7373737373737373", "..8...8...8...8.", "7.7.7.7.7.7.77.7",
                                        "7.37.37.37.37.3.", "8.5.8.5.8.5.8.55", "7..7..7.7..7..7.", "6666666666666666"};
// Which of the hat pool each genre may draw (bits 0..7): a straight house or techno groove
// doesn't get the tresillo or the shuffled hat, garage and micro do (was: any genre, any hat).
static const uint8_t HAT_OK[16] = {
    0x27, 0x15, 0x50, 0xA6, 0x86, 0xA2, 0x05, 0x82,    // HOUSE DEEP MICRO TECHH TECHN DTRT DUBT HYPNO
    0x82, 0x0B, 0x85, 0x8B, 0x29, 0x54, 0x29, 0xFF };  // HARD ELCTR EBM ITALO BRKS UKG DNB IDM
static const char* const OH_POOL[6] = {"", "..7...7...7...7.", "......7.......7.", "..............7.", "..7.......7.....", "...7...7...7...7"};
static const char* const RS_POOL[6] = {"", "...5......5.....", ".4....4.4....4..", "......5.....5...", "..5...5...5...5.", "...3..3....3..3."};
static const char* const CB_POOL[4] = {"", "5..5..5...5.5...", "......4.......4.", "2.2.2.2.2.2.2.2."};
static const char* const TM_POOL[4] = {"", "..............44", "......5.......5.", "..6..6....6..6.."};

static const uint8_t GHOST_RANK[12] = {3, 7, 11, 15, 13, 5, 9, 1, 14, 6, 10, 2};
enum { HC_FLAT, HC_HOUSE, HC_FUNK, HC_GARAGE, HC_MACHINE };
static const uint8_t HAT_CELL[5][4] = {{100,100,100,100},{100,55,80,55},{90,50,70,65},{110,40,60,90},{100,70,100,70}};
enum { FL_NONE, FL_ROLL, FL_TOM, FL_DROP, FL_HAT, FL_LINEAR, FL_KICK16, FL_DUB, FL_BREAK };

// Kits: offsets {PITCH PMOD DECAY NOISE COLOR} per lane (JIANT KIT table)
enum { KIT_909, KIT_808, KIT_CLICK, KIT_INDUS, KIT_DUB, KIT_BREAKS, KIT_N };
static const int8_t KIT[KIT_N][L_N][5] = {
    {{-2,25,-6,0,25},{0,0,6,10,10},{0,0,4,0,0},{4,0,-4,0,6},{4,0,0,0,6},{0,10,0,0,10},{0,0,0,0,0},{0,0,0,0,0}},
    {{-4,-20,22,-4,-10},{-4,-10,-8,10,-20},{-2,0,0,0,-10},{-6,0,-6,0,-20},{-6,0,-4,0,-20},{-4,-10,10,0,-10},{0,0,0,0,-10},{0,0,4,0,0}},
    {{2,10,-16,0,0},{6,0,-20,20,10},{4,0,-10,0,10},{6,0,-10,0,10},{6,0,-16,0,10},{4,0,-16,0,0},{6,0,-6,0,10},{4,0,-10,0,10}},
    {{-2,30,6,12,40},{0,20,10,20,30},{0,0,6,10,20},{0,0,8,10,20},{0,0,10,10,20},{0,20,8,10,30},{0,10,4,10,20},{0,0,0,10,20}},
    {{-6,-10,18,0,-20},{-6,0,12,8,-10},{-2,0,6,0,-10},{-2,0,0,0,-20},{-2,0,6,0,-20},{-4,0,10,0,-10},{-4,0,10,0,0},{0,0,6,0,-10}},
    {{2,6,-4,8,10},{2,6,2,16,20},{0,0,2,4,10},{0,0,4,6,0},{0,0,8,6,0},{2,6,0,8,10},{0,0,0,4,10},{0,0,0,0,0}},
};

struct Genre { const char* name; uint8_t map, kit, ghosts, hats, fill; uint8_t bpmLo, bpmHi; };
static const Genre GENRES[] = {
    {"HOUSE", DM_HOUSE,     KIT_909,    0, HC_HOUSE,   FL_ROLL,   122,127},
    {"DEEP",  DM_DEEP,      KIT_808,    0, HC_HOUSE,   FL_DROP,   118,124},
    {"MICRO", DM_MICRO,     KIT_CLICK,  0, HC_FLAT,    FL_DROP,   122,128},
    {"TECHH", DM_TECHHOUSE, KIT_909,    0, HC_HOUSE,   FL_ROLL,   124,128},
    {"TECHN", DM_TECHNO,    KIT_909,    0, HC_MACHINE, FL_DROP,   128,136},
    {"DTRT",  DM_DETROIT,   KIT_909,    0, HC_HOUSE,   FL_ROLL,   124,132},
    {"DUBT",  DM_DUBTECH,   KIT_DUB,    0, HC_FLAT,    FL_DUB,    116,124},
    {"HYPNO", DM_HYPNO,     KIT_CLICK,  0, HC_FLAT,    FL_NONE,   128,134},
    {"HARD",  DM_HARD,      KIT_INDUS,  0, HC_MACHINE, FL_DROP,   138,150},
    {"ELCTR", DM_ELECTRO,   KIT_808,    0, HC_MACHINE, FL_KICK16, 112,128},
    {"EBM",   DM_EBM,       KIT_INDUS,  0, HC_MACHINE, FL_NONE,   118,132},
    {"ITALO", DM_ITALO,     KIT_808,    0, HC_MACHINE, FL_TOM,    114,124},
    {"BRKS",  DM_BREAKS,    KIT_BREAKS, 3, HC_FUNK,    FL_LINEAR, 126,140},
    {"UKG",   DM_UKG,       KIT_909,    2, HC_GARAGE,  FL_KICK16, 128,134},
    {"DNB",   DM_DNB,       KIT_BREAKS, 2, HC_FLAT,    FL_LINEAR, 170,176},
    {"IDM",   DM_IDM,       KIT_CLICK,  2, HC_FLAT,    FL_KICK16,  86,140},
    {"GRIDS", DM_GRIDS,     KIT_909,    0, HC_FLAT,    FL_NONE,   120,135},
};
static const int GENRE_GRIDS = 16;
static const int GENRE_N = (int)(sizeof(GENRES)/sizeof(GENRES[0]));

// ─────────────────────────────────────────────────────────────────
// STATE
// ─────────────────────────────────────────────────────────────────

struct DStep { uint8_t hit, acc, vel, rat; };   // rat: (lane << 4) | rolls (2..4), 0 = none
static DStep pat[LEN];
static uint8_t laneNote[L_N];                   // SHRUB note each lane plays this throw
static uint8_t laneVoice[L_N];                  // its voice (for levels / knobs)
static uint8_t level[V_N];                      // voice levels this throw
static uint8_t knob[V_N][4];                    // voice knobs this throw (0..127)
static uint32_t seed = 0x5EED1u, poolSeed = 0xB00Cu;
static int genre = 4;                           // TECHNO
static int complexity = 40;                     // 0..100 (variation, ghosts, Grids perturbation)
static volatile bool kitPending = false;        // MIDI task sends the kit a few messages per tick
static int kitPos = 0;
static int16_t sentLevel[V_N], sentKnob[V_N][4];   // what SHRUB already has (skip repeats)
static bool sentInit = false;

// ─────────────────────────────────────────────────────────────────
// Stable randomness: hash of (seed, a, b, salt) -> same answer for the
// same step and lane whatever the density, so sweeping ENERGY morphs
// the groove instead of rerolling it.
// ─────────────────────────────────────────────────────────────────

static inline uint32_t hmix(uint32_t x){ x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
static inline uint32_t H(uint32_t a, uint32_t b, uint32_t salt){ return hmix(seed ^ hmix(a * 0x9E3779B9u ^ b * 0x85EBCA6Bu ^ salt * 0xC2B2AE35u)); }
static inline bool HP(uint32_t a, uint32_t b, uint32_t salt, uint32_t pct){ return H(a,b,salt) % 100u < pct; }
static inline int  HR(uint32_t a, uint32_t b, uint32_t salt, int lo, int hi){ return hi <= lo ? lo : lo + (int)(H(a,b,salt) % (uint32_t)(hi - lo + 1)); }
static uint32_t pq;                                   // pool stream (Flux rerolls only this)
static inline uint32_t pr(){ pq ^= pq << 13; pq ^= pq >> 17; pq ^= pq << 5; return pq; }

static inline uint32_t lvl(const char* s, uint32_t p){
    if(!s || !s[0]) return 0;
    char c = s[p & 15u];
    if(c == 'X') return 255;
    if(c >= '1' && c <= '9') return (uint32_t)(c - '0') * 26u;
    return 0;
}
static inline bool euclid(uint32_t i, uint32_t k, uint32_t n, uint32_t rot){
    if(!n || !k) return false; i = (i + rot) % n; return (i * k) % n < k;
}

static void hitLane(int i, int lane, int vel, bool acc){
    DStep &s = pat[i];
    if(!s.hit) s.vel = (uint8_t)constrain(vel, 30, 127);
    else if(!acc) s.vel = (uint8_t)constrain((s.vel + vel) / 2, 30, 127);
    s.hit |= (uint8_t)(1u << lane);
    if(acc) s.acc |= (uint8_t)(1u << lane); else s.acc &= (uint8_t)~(1u << lane);
}
static void clearRegion(int from, int to, uint8_t lanes){
    for(int i = from; i < to && i < LEN; i++){ pat[i].hit &= (uint8_t)~lanes; pat[i].acc &= pat[i].hit; if(!pat[i].hit) pat[i].rat = 0; }
}
static void roll(int i, int lane, int n){ pat[i].rat = (uint8_t)((lane << 4) | constrain(n, 2, 4)); }

// ─────────────────────────────────────────────────────────────────
// The kit: which SHRUB voice each lane plays, levels, knob values
// ─────────────────────────────────────────────────────────────────

static void pickVoices(){
    static const uint8_t TOMS[6] = {41,43,45,47,48,50};
    static const uint8_t FMP[7]  = {49,51,52,53,55,57,59};
    bool k2 = pr() % 100 < 25;
    laneNote[L_BD] = k2 ? 35 : 36;            laneVoice[L_BD] = k2 ? V_K2 : V_K1;
    bool s2 = pr() % 100 < 35;
    laneNote[L_SD] = s2 ? 40 : 38;            laneVoice[L_SD] = s2 ? V_SD2 : V_SD1;
    laneNote[L_CP] = 39;                      laneVoice[L_CP] = V_CLAP;
    laneNote[L_CH] = (pr() % 100 < 20) ? 44 : 42; laneVoice[L_CH] = V_CHAT;
    laneNote[L_OH] = 46;                      laneVoice[L_OH] = V_OHAT;
    uint8_t t = TOMS[pr() % 6];
    laneNote[L_TM] = t;                       laneVoice[L_TM] = (t >= 47) ? V_HTOM : V_LTOM;
    bool rf = pr() % 100 < 30;
    laneNote[L_RS] = rf ? FMP[pr() % 7] : 37; laneVoice[L_RS] = rf ? V_FMP : V_RIM;
    bool cf = pr() % 100 < 40;
    laneNote[L_CB] = cf ? FMP[pr() % 7] : 56; laneVoice[L_CB] = cf ? V_FMP : V_COW;
}

// Knob order per voice type, mapped from JIANT's {PITCH PMOD DECAY NOISE COLOR}
//   kick  TRANS<-COLOR PITCH<-PITCH BEND<-PMOD  DECAY<-DECAY
//   snare TUNE<-PITCH  SNAP<-NOISE  FM<-COLOR   DECAY
//   clap  SPREAD<-PMOD TONE<-PITCH  CRISP<-COLOR DECAY
//   tom   TUNE<-PITCH  BEND<-PMOD   SHELL<-COLOR DECAY
//   hats  TUNE<-PITCH  METAL<-NOISE TONE<-COLOR DECAY
//   fm/cow/rim PITCH<-PITCH RATIO<-NOISE MOD<-COLOR DECAY
static void computeKit(int energy){
    const Genre &g = GENRES[genre];
    for(int v = 0; v < V_N; v++){ level[v] = 100; for(int k = 0; k < 4; k++) knob[v][k] = 64; }
    int spread = 4 + complexity / 8;                       // how far a throw wanders from the kit
    for(int l = 0; l < L_N; l++){
        const int8_t *o = KIT[g.kit][l];                   // PITCH PMOD DECAY NOISE COLOR
        int v = laneVoice[l];
        int src[4];
        switch(v){
            case V_K1: case V_K2:          { int a[4]={o[4],o[0],o[1],o[2]}; memcpy(src,a,sizeof a); break; }
            case V_SD1: case V_SD2:        { int a[4]={o[0],o[3],o[4],o[2]}; memcpy(src,a,sizeof a); break; }
            case V_CLAP:                   { int a[4]={o[1],o[0],o[4],o[2]}; memcpy(src,a,sizeof a); break; }
            case V_LTOM: case V_HTOM:      { int a[4]={o[0],o[1],o[4],o[2]}; memcpy(src,a,sizeof a); break; }
            case V_CHAT: case V_OHAT:      { int a[4]={o[0],o[3],o[4],o[2]}; memcpy(src,a,sizeof a); break; }
            default:                       { int a[4]={o[0],o[3],o[4],o[2]}; memcpy(src,a,sizeof a); break; }
        }
        for(int k = 0; k < 4; k++){
            int val = 64 + src[k] * 3 / 2 + (int)(pr() % (uint32_t)(2*spread+1)) - spread;
            if(k == 3) val += (energy - 50) / 5;               // more energy: a bit longer tails
            knob[v][k] = (uint8_t)constrain(val, 0, 127);
        }
    }
    // Levels: kick on top, hats/percussion ride lower, a throw varies them a little
    static const uint8_t BASE[L_N] = {115, 104, 100, 88, 86, 96, 92, 84};
    for(int l = 0; l < L_N; l++){
        int v = laneVoice[l];
        level[v] = (uint8_t)constrain((int)BASE[l] + (int)(pr() % 13u) - 6, 60, 127);
    }
    kitPending = true; kitPos = 0;
}

// ─────────────────────────────────────────────────────────────────
// THE GENERATOR (JIANT gen_drums / gen_drums_idm, hash-stable)
// ─────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────
// GRIDS: Mutable Instruments Grids (Emilie Gillet, GPL-3.0-or-later), its tables and
// map logic as Hortator (DEADACTIVE) ported them to C. A 5 x 5 map of 25 drum patterns
// (kick, snare, hats; 32 steps = one bar of 32nds, every step a level 0..255): X / Y
// pick a point and the pattern is mixed from the four nodes around it; a step hits when
// its level clears the channel's FILL (here from energy), with an accent above 192;
// CHAOS lifts the levels by a random amount each bar. EUCLID: each channel its own
// length (1..32 sixteenths) and fill, from Grids' Euclidean table.
// Here: a bar is 16 sixteenths, so Grids' even steps; an odd 32nd that hits on the hats
// becomes a 2-hit roll inside the 16th. The hats' accents play the open hat.
// ─────────────────────────────────────────────────────────────────
}   // namespace drm
#include "GridsTables.h"
namespace drm {
static uint8_t gx = 64, gy = 64, gChaos = 0;     // 0..127, like Grids' knobs
static bool    gEuclid = false;
static uint8_t gLen[3] = {16, 16, 16};
static const uint8_t GRIDS_XY[5][5] = {          // drum_map[x][y]: node numbers
    {10, 8, 0, 9, 11}, {15, 7, 13, 12, 6}, {18, 14, 4, 5, 3}, {23, 16, 21, 1, 2}, {24, 19, 17, 20, 22} };
static inline uint32_t gByte(int v){ v = constrain(v, 0, 127); return (uint32_t)v * 2u + ((uint32_t)v >> 6); }
static inline uint32_t gMix(uint32_t a, uint32_t b, uint32_t bal){ return (a * (255u - bal) + b * bal) >> 8; }
static uint32_t gLevel(uint32_t step, uint32_t ch, uint32_t x, uint32_t y){
    uint32_t i = x >> 6, j = y >> 6, off = ch * 32u + (step & 31u), xb = (x << 2) & 255u, yb = (y << 2) & 255u;
    if(i > 3) i = 3; if(j > 3) j = 3;
    const uint8_t *a = grids::GRIDS_NODE[GRIDS_XY[i][j]],     *b = grids::GRIDS_NODE[GRIDS_XY[i + 1][j]];
    const uint8_t *c = grids::GRIDS_NODE[GRIDS_XY[i][j + 1]], *d = grids::GRIDS_NODE[GRIDS_XY[i + 1][j + 1]];
    return gMix(gMix(a[off], b[off], xb), gMix(c[off], d[off], xb), yb);
}
// The channel's FILL from energy (0..100): the kick fills first, then the hats, then the snare.
// Energy 50 sits where Grids' FILL knobs usually sit (kick ~80, snare ~65, hats ~73 of 127);
// EUCLID counts hits, so it gets a gentler curve (energy 50: ~4 kicks, ~3 snares a bar).
static inline int gFill(int energy, int ch){
    static const int OFF[3] = {16, 0, 8}, EOFF[3] = {4, 0, 14};
    return gEuclid ? constrain(energy * 6 / 10 + EOFF[ch], 0, 127) : constrain(20 + energy * 9 / 10 + OFF[ch], 0, 127);
}
static void genGrids(int energy){
    static const uint8_t LANE[3] = {L_BD, L_SD, L_CH};
    const uint32_t x = gByte(gx), y = gByte(gy);
    for(int i = 0; i < LEN; i++){
        uint32_t bar = (uint32_t)i / 16u, s = (uint32_t)i % 16u;
        uint32_t h = 0, ac = 0; int vel = 90; bool flam = false;
        for(uint32_t ch = 0; ch < 3; ch++){
            uint32_t thr = (~gByte(gFill(energy, ch))) & 255u;
            bool hit = false, acc = false;
            if(gEuclid){
                uint32_t len = gLen[ch] ? gLen[ch] : 16, pos = (uint32_t)i % len;
                uint32_t dens = gByte(gFill(energy, ch)) >> 3;
                hit = (grids::GRIDS_EUCLID[(len - 1u) * 32u + dens] >> pos) & 1u;
                acc = hit && pos == 0;
            } else {
                uint32_t p = (gByte(gChaos) >> 2) * HR(bar, ch, 61, 0, 255) >> 8;   // the bar's chaos for this channel
                uint32_t lv = gLevel(s * 2u, ch, x, y); lv = lv < 255u - p ? lv + p : 255u;
                hit = lv > thr; acc = hit && lv > 192u;
                if(hit && ch == 0) vel = 96 + (int)(lv >> 3) / 2;
                if(ch == 2){                                       // the odd 32nd after it: a hat flam
                    uint32_t lo = gLevel(s * 2u + 1u, ch, x, y); lo = lo < 255u - p ? lo + p : 255u;
                    flam = lo > thr;
                }
            }
            if(!hit) continue;
            int lane = LANE[ch];
            if(ch == 2 && acc && (s % 4u) == 2u) lane = L_OH;      // an accented off-beat hat: the open hat
            h |= 1u << lane; if(acc) ac |= 1u << lane;
        }
        if(!h) continue;
        DStep &st = pat[i];
        st.hit = (uint8_t)h; st.acc = (uint8_t)ac; st.vel = (uint8_t)constrain(vel, 70, 127);
        if(flam && (h & (1u << L_CH))) roll(i, L_CH, 2);
    }
}
// V on GRIDS: somewhere new on the map (and, in EUCLID, new lengths)
static void gridsThrow(){
    gx = (uint8_t)(esp_random() % 128); gy = (uint8_t)(esp_random() % 128);
    static const uint8_t LENS[] = {16, 16, 12, 14, 15, 10, 9, 7, 11, 13, 5};
    gLen[0] = 16; gLen[1] = LENS[esp_random() % 11]; gLen[2] = LENS[esp_random() % 11];
}

static void genIdm(int energy){
    int kb = HR(1,0,1,3,6), ks = HR(1,0,2,2,4), kh = HR(1,0,3,7,13), rot = HR(1,0,4,0,7);
    int a = 60;
    for(int i = 0; i < LEN; i++){
        uint32_t h = 0, b = (uint32_t)i / 16u;
        if(euclid(i, kb, 16, rot + (b == 3u ? 2u : 0u))) h |= 1u;
        if(euclid(i, ks, 16, rot + 4u) && !(h & 1u)) h |= 1u << (HP(i,0,5,50) ? L_SD : L_RS);
        if(euclid(i, kh + (b & 1u) * 2u - (b == 2u ? 3u : 0u), 16, b) && HP(i,0,6, 40 + a / 2)) h |= 1u << (HP(i,0,7,20) ? L_OH : L_CH);
        if(HP(i,0,8, complexity / 10)) h |= 1u << (L_TM + HR(i,0,9,0,2));
        if(!h) continue;
        DStep &s = pat[i];
        s.hit = (uint8_t)h; s.acc = (uint8_t)((i % 4) == 0 ? (h & 1u) : 0u);
        s.vel = (uint8_t)((h & 1u) ? 104 : HR(i,0,10,70,100));
        if((h & (1u << L_CH)) && HP(i,0,11,25)) roll(i, L_CH, HR(i,0,12,2,4));
    }
    (void)energy;
}

static void generate(int energy /*0..100*/){
    memset(pat, 0, sizeof(pat));
    const Genre &g = GENRES[genre];
    // the throw's own top end and kit voices (pool stream: Flux rerolls only this)
    pq = poolSeed ? poolSeed : 1u; pr(); pr();
    const char* map[L_N];
    for(int l = 0; l < L_N; l++) map[l] = MAP[g.map == DM_GRIDS ? DM_TECHNO : g.map][l];   // GRIDS writes its own lanes
    if(g.map != DM_IDM && g.map != DM_GRIDS){
        if(pr() % 100 < 50){                                  // a pool hat, if the genre takes it
            uint8_t okm = HAT_OK[genre & 15]; int pick = (int)(pr() % 8);
            for(int k = 0; k < 8 && !(okm & (1u << pick)); k++) pick = (pick + 1) % 8;
            if(okm & (1u << pick)) map[L_CH] = HAT_POOL[pick];
        }
        if(pr() % 100 < 40) map[L_OH] = OH_POOL[pr() % 6];
        if(pr() % 100 < 35) map[L_RS] = RS_POOL[pr() % 6];
        if(pr() % 100 < 18) map[L_CB] = CB_POOL[pr() % 4];
        if(pr() % 100 < 30) map[L_TM] = TM_POOL[pr() % 4];
    }
    pickVoices();
    computeKit(energy);

    if(g.map == DM_IDM){ genIdm(energy); return; }
    if(g.map == DM_GRIDS){ genGrids(energy); return; }

    static const int8_t OFF[L_N] = {40, 20, 20, 0, 0, -20, -20, -20};
    const int a = 60;                                        // JIANT's drum amount
    // Energy sweeps the density wide enough to hear: at 0 only the strong levels (kick, the
    // backbeat, the main hats), at 100 nearly every level. (Was (energy-50)/2: below ~40
    // nothing changed, so tilting the Cardputer upright did little to the drums.)
    uint32_t dens = (uint32_t)constrain(40 + a * 2 + (energy - 50) * 6 / 5, 20, 255);
    uint32_t chaos = (uint32_t)complexity * 40u / 100u;
    uint32_t ng = (g.ghosts * (uint32_t)a + 50u) / 100u + (complexity > 60 ? 1u : 0u);
    const uint8_t *cell = HAT_CELL[g.hats];
    const int bars = LEN / 16;

    for(int i = 0; i < LEN; i++){
        uint32_t b = (uint32_t)i / 16u, p = (uint32_t)i % 16u, h = 0, acc = 0, lvSum = 0, lvN = 0, ghostLv = 0;
        bool hatOnly = true;
        for(int l = 0; l < L_N; l++){
            uint32_t lv = lvl(map[l], p);
            if(!lv) continue;
            if(lv < 230u && b){                              // Grids: a perturbation a bar, the first bar pure
                uint32_t k = chaos * (b % 4u == 3u ? 2u : (b % 2u ? 1u : 0u)) / 2u;
                if(k) lv += H(i, l, 20) % (k + 1u);
            }
            int32_t d = (int32_t)dens + OFF[l];
            uint32_t lim = (uint32_t)constrain(d, 0, 255);
            if(lv <= 255u - lim) continue;
            if(l >= L_CH && lv < 230u && !((l == L_CH || l == L_OH) && p % 2u == 0u)
               && (H(i, l, 21) % 100u) >= 55u + (uint32_t)a * 45u / 100u) continue;   // perc and off-8th hats thinned; the 8th grid stays steady
            h |= 1u << l;
            if(lv >= 230u) acc |= 1u << l; else { lvSum += lv; lvN++; }
            if(l < L_CH || l > L_OH) hatOnly = false;
            if(lv < 90u && l < L_CH) ghostLv = lv;
        }
        if(!h) continue;
        DStep &s = pat[i];
        s.hit = (uint8_t)h; s.acc = (uint8_t)(acc & h);
        int vel = lvN ? 56 + (int)(lvSum / lvN) * 58 / 255 : 100;
        if(ghostLv) vel = 36 + (int)ghostLv * 20 / 90;
        if(hatOnly) vel = vel * cell[p % 4u] / 100;
        if(!(acc & h)) vel = vel * (88 + energy / 4) / 100;
        s.vel = (uint8_t)constrain(vel, 30, 127);
    }
    if(energy > 66 && map[L_CH][0]){                         // hats driven: the 16th after a closed hat, softly
        bool ch[LEN];
        for(int i = 0; i < LEN; i++) ch[i] = pat[i].hit & (1u << L_CH);
        for(int i = 1; i < LEN; i++){
            if((pat[i].hit & ((1u << L_CH) | (1u << L_OH))) || !ch[i-1] || !HP(i,0,22, 55 + energy / 4)) continue;
            hitLane(i, L_CH, 44 + energy / 5, false);
        }
    } else if(energy < 34){                                  // the room: half the open hats and percussion gone
        for(int i = 0; i < LEN; i++){
            // closed hats: the 16ths go under 34, the off-beats too under 15 (quarters stay)
            if((pat[i].hit & (1u << L_CH)) && (i % 2 || (energy < 15 && i % 4))){ pat[i].hit &= (uint8_t)~(1u << L_CH); pat[i].acc &= pat[i].hit; }
            if(!(pat[i].hit & 0xD0u) || !HP(i,0,23,50)) continue;
            pat[i].hit &= (uint8_t)~0xD0u; pat[i].acc &= pat[i].hit;
        }
    }
    for(int bar = 0; bar < bars && ng; bar++){               // snare ghosts, best positions first
        uint32_t placed = 0;
        for(int k = 0; k < 12 && placed < ng; k++){
            int p = GHOST_RANK[k], j = bar * 16 + p;
            if((pat[j].hit & 6u) || !HP(j,0,24, 55 + complexity / 3)) continue;
            if(p && (pat[j-1].hit & 2u) && (pat[j-1].acc & 2u)) continue;
            hitLane(j, L_SD, HR(j,0,25,34,50), false);
            placed++;
        }
    }
    if(complexity > 20){                                     // bars 2 and 4: a kick on a weak step, a perc moved
        for(int i = 16; i < LEN; i++){
            int b = i / 16, p = i % 16;
            if(!(b & 1) || p % 2 == 0) continue;
            if(!(pat[i].hit & 0x07u) && HP(i,0,26, 8 + complexity / 8) && (p == 7 || p == 10 || p == 11 || p == 14)) hitLane(i, L_BD, 80, false);   // (kit lanes only: stays put when ENERGY adds hats)
            else if((pat[i].hit & 0xC0u) && HP(i,0,27, complexity / 4)){
                uint8_t hh = pat[i].hit;
                pat[i].hit = (uint8_t)((hh & ~0xC0u) | ((hh & 0x40u) << 1) | ((hh & 0x80u) >> 1));
                pat[i].acc &= pat[i].hit;
            }
        }
    }
    {                                                        // the fill on the phrase's last bar
        int fl = g.fill, base = (bars - 1) * 16;
        int lane = map[L_SD][0] ? L_SD : map[L_CP][0] ? L_CP : L_RS;
        switch(fl){
            case FL_ROLL:
                clearRegion(base + 12, base + 16, 0x10u);
                for(int k = 0; k < 4; k++){ hitLane(base + 12 + k, lane, 70 + k * 15, k == 3); if(energy > 55 && k >= 2) roll(base + 12 + k, lane, 2); }
                break;
            case FL_TOM: {
                static const uint8_t TM[8] = {1,0,1,1,0,1,0,1};
                clearRegion(base + 8, base + 16, 0x18u);
                for(int k = 0; k < 8; k++) if(TM[k]) hitLane(base + 8 + k, L_TM, 88 + k * 3, k == 0 || k == 5);
                hitLane(0, L_OH, 110, true);                 // a crash-ish open hat on the one
                break;
            }
            case FL_DROP:   clearRegion(base + 8, base + 16, 0x01u); hitLane(base + 15, L_OH, 100, true); break;
            case FL_HAT:    for(int k = 12; k < 16; k++){ hitLane(base + k, L_CH, 70 + (k - 12) * 12, false); roll(base + k, L_CH, k < 14 ? 2 : 3); } break;
            case FL_LINEAR: {
                static const uint8_t BD[8] = {1,0,1,0,1,0,0,1}, SD[8] = {0,1,0,1,0,1,1,0};
                clearRegion(base + 8, base + 16, 0x1Fu);
                for(int k = 0; k < 8; k++){
                    if(BD[k]) hitLane(base + 8 + k, L_BD, 100, k == 0);
                    if(SD[k]) hitLane(base + 8 + k, L_SD, 84 + k * 4, k == 6);
                }
                break;
            }
            case FL_KICK16: for(int k = 12; k < 16; k++) hitLane(base + k, L_BD, 96, true); break;
            case FL_DUB:    clearRegion(base + 12, base + 16, 0x46u); hitLane(base + 12, L_RS, 110, true); break;
            case FL_BREAK:  clearRegion(base + 12, base + 16, 0xFFu); break;
            default: break;
        }
    }
    // SHRUB's closed hat chokes the open one: both on one step = an open hat cut to a click.
    // The open hat wins (it's the accent of that step).
    for(int i = 0; i < LEN; i++)
        if((pat[i].hit & (1u << L_CH)) && (pat[i].hit & (1u << L_OH))){ pat[i].hit &= (uint8_t)~(1u << L_CH); pat[i].acc &= pat[i].hit; }
}

// ─────────────────────────────────────────────────────────────────
// PUBLIC (called through Sequencer.h / the MIDI task)
// ─────────────────────────────────────────────────────────────────

static inline int energy100(){ return constrain(rawEnergy * 100 / 127, 0, 100); }
static void regen()  { generate(energy100()); }                        // same groove, new energy/complexity/genre
static void fresh()  { seed = esp_random(); poolSeed = esp_random(); if(genre == GENRE_GRIDS) gridsThrow(); generate(energy100()); }
static void flux()   { if(genre == GENRE_GRIDS) seed = esp_random(); else poolSeed = esp_random(); generate(energy100()); } // new top end + kit, same kick/snare (GRIDS: new chaos)
static int  hits()   { int n = 0; for(int i = 0; i < LEN; i++) if(pat[i].hit) n++; return n; }

// ── MIDI out (MIDI task only) ──
static uint8_t onMask = 0;          // lanes whose note is still on (NoteOff after one tick)
static uint8_t onNote[L_N];         // the note each of them was started with (a regen can change laneNote meanwhile)
static uint8_t rollLane = 0, rollN = 0;

static void noteOn (uint8_t n, uint8_t v){ midiSend(drumBus(), 0x90 | (ch() - 1), n, v, 3); }
static void noteOff(uint8_t n)           { midiSend(drumBus(), 0x80 | (ch() - 1), n, 0, 3); }
static void cc(uint8_t c, uint8_t v)     { midiSend(drumBus(), 0xB0 | (ch() - 1), c, v, 3); }

static void allOff(){
    for(int l = 0; l < L_N; l++) if(onMask & (1u << l)) noteOff(onNote[l]);
    onMask = 0; rollN = 0;
}

static uint8_t laneVel(const DStep &s, int l){
    // SHRUB: velocity 101-127 is boosted to accent -> keep accents up there, the rest under it
    return (s.acc & (1u << l)) ? (uint8_t)constrain(s.vel + 14, 112, 127) : (uint8_t)min((int)s.vel, 100);
}

// One step: NoteOn for every lane that hits (CL HAT before OP HAT order is SHRUB's choke)
static void fire(int idx){
    allOff();
    if(idx < 0 || idx >= LEN || isMuteAll) return;
    const DStep &s = pat[idx];
    for(int l = 0; l < L_N; l++){
        if(!(s.hit & (1u << l))) continue;
        onNote[l] = laneNote[l];
        noteOn(onNote[l], laneVel(s, l));
        onMask |= (uint8_t)(1u << l);
    }
    if(s.rat){ rollLane = s.rat >> 4; rollN = s.rat & 15u; }
}

// Called on every clock tick after a step (tick 1..5): NoteOffs and rolls
static void tick(int t, int idx){
    if(t == 1 && onMask){ for(int l = 0; l < L_N; l++) if(onMask & (1u << l)) noteOff(onNote[l]); onMask = 0; }
    if(rollN >= 2 && idx >= 0 && idx < LEN){
        // x2: tick 3   x3: ticks 2,4   x4: ticks 1(.5)..: approximated at 2,3,5 on a 6-tick step
        bool hitNow = (rollN == 2 && t == 3) || (rollN == 3 && (t == 2 || t == 4)) || (rollN == 4 && (t == 2 || t == 3 || t == 5));
        if(hitNow && !isMuteAll){
            uint8_t v = (uint8_t)max(40, (int)laneVel(pat[idx], rollLane) - 18);
            noteOn(laneNote[rollLane], v);
            noteOff(laneNote[rollLane]);
        }
    }
}

// The kit over MIDI, a couple of messages per call so the clock never waits
static void serviceKit(int budget){
    if(!kitPending || isMuteCC || jiantMode) return;   // JIANT: CC 16-23 are the engine's values, SHRUB's kit CCs would land there
    if(!sentInit){ for(int v = 0; v < V_N; v++){ sentLevel[v] = -1; for(int k = 0; k < 4; k++) sentKnob[v][k] = -1; } sentInit = true; }
    while(budget > 0){
        if(kitPos < V_N){
            if(LEVEL_CC[kitPos] && sentLevel[kitPos] != level[kitPos]){ cc(LEVEL_CC[kitPos], level[kitPos]); sentLevel[kitPos] = level[kitPos]; budget--; }
            kitPos++; continue;
        }
        int k = kitPos - V_N;
        if(k >= V_N * 4){ kitPending = false; return; }
        int v = k / 4, j = k % 4;
        const Addr &a = KNOB_ADDR[v][j];
        if(a.kind && sentKnob[v][j] != knob[v][j]){
            if(a.kind == 1) cc((uint8_t)a.num, knob[v][j]);
            else { cc(99, (a.num >> 7) & 0x7F); cc(98, a.num & 0x7F); cc(6, knob[v][j]); }
            sentKnob[v][j] = knob[v][j]; budget--;
        }
        kitPos++;
    }
}

} // namespace drm

#endif // DRUMGEN_H
