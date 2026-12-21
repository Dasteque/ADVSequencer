#ifndef SEQUENCER_H
#define SEQUENCER_H

// =============================================================================
// SE-02 BRAIN v18 — Sequencer.h
// Engines 1-4 here: Melody (Euclidean + walk), Bass (riffs), ML-185 (stochastic), Acid (303 rules).
// Engines 5-9 (Electro, Turing, Arp, Stabs, Pad) in Engines.h; Drums in DrumGen.h.
// =============================================================================

#include "Definitions.h"
#include "DrumGen.h"

// ─────────────────────────────────────────────────────────────────
// MELODY ENGINE STATE (Dual Euclidean polyrhythm)
// ─────────────────────────────────────────────────────────────────

struct MelodyEngine {
    int stepsA, hitsA, stepsB, hitsB;
    int notePool[POOL_SIZE]; int poolSize; int phase;
    void safeInit() {
        stepsA=16; hitsA=7; stepsB=7; hitsB=3; phase=0; poolSize=0;
        for(int i=0;i<POOL_SIZE;i++) notePool[i]=36;
    }
    void sanitize() {
        if(stepsA<2) stepsA=16; if(stepsB<2) stepsB=7;
        if(hitsA<1) hitsA=1; if(hitsB<1) hitsB=1;
        if(hitsA>stepsA) hitsA=stepsA; if(hitsB>stepsB) hitsB=stepsB;
    }
    void buildPool(int root, const ScaleDef *sc) {
        poolSize=0;
        notePool[poolSize++]=root; notePool[poolSize++]=root;
        notePool[poolSize++]=root+7; notePool[poolSize++]=root+12;
        for(int i=poolSize;i<POOL_SIZE;i++){
            int idx=rng.rng(0,sc->len-1); int oct=rng.rng(0,1);
            notePool[i]=root+sc->iv[idx]+oct*12;
        }
        poolSize=POOL_SIZE;
    }
};
static MelodyEngine melEng;

// ─────────────────────────────────────────────────────────────────
// SCALE HELPERS (degree space: d = scale step, octaves included)
// ─────────────────────────────────────────────────────────────────

static inline int degNote(int root, const ScaleDef *s, int d){
    int oct = (d >= 0) ? d / s->len : -((-d + s->len - 1) / s->len);
    int k = d - oct * s->len;
    return root + oct * 12 + s->iv[k];
}
// chord tones of the tonic (root, third, fifth): degrees 0 2 4 in 7-note scales, 0 1 3 in pentatonics
static inline bool isChordDeg(const ScaleDef *s, int d){
    int k = ((d % s->len) + s->len) % s->len;
    return (s->len == 7) ? (k == 0 || k == 2 || k == 4) : (k == 0 || k == 1 || k == 3);
}
static inline int fifthDeg(const ScaleDef *s){ return s->len == 7 ? 4 : 3; }

// ─────────────────────────────────────────────────────────────────
// ENGINE 1: POLY MELODY — Dual Euclidean rhythm + a melodic walk
// Rhythm as before (layer A places notes, layer B accents, phase drifts a
// step a bar). Pitch is no longer a random pick from a pool: a walk through
// the scale, mostly steps, an occasional leap (never past a fifth) always
// answered by a step back, accents pulled onto root/third/fifth, glide only
// on stepwise moves, and the loop's last note closes on root or fifth so
// it lands back on the downbeat. (Line rules after JIANT's gl_write.)
// ─────────────────────────────────────────────────────────────────

static void melodyWalk(Step *p, int root, const ScaleDef *s){
    const int dlo = -2, dhi = s->len + 4;              // about root-2 steps .. an octave and a half up
    int d = 0, last = -1, lastDelta = 0;
    bool stepBack = false;
    int lastTrig = -1;
    for(int i = PAT_LEN - 1; i >= 0; i--) if(p[i].velocity){ lastTrig = i; break; }
    for(int i = 0; i < PAT_LEN; i++){
        if(!p[i].velocity) continue;
        bool accent = euclidHit(safeMod(i, melEng.stepsB), melEng.hitsB, melEng.stepsB);
        int delta = 0;
        bool back = false;
        if(last < 0) d = 0;                             // the loop starts on the root
        else if(stepBack){ delta = (lastDelta > 0) ? -1 : 1; stepBack = false; back = true; }
        else {
            int r = rng.pct();
            if(r < 8) delta = 0;
            else if(r < 42) delta = 1;
            else if(r < 76) delta = -1;
            else if(r < 85) delta = 2;
            else if(r < 93) delta = -2;
            else delta = (rng.pct() < 50 ? 1 : -1) * rng.rng(3, 4);
        }
        d += delta;
        if(d > dhi){ d = dhi - 1; stepBack = false; }
        if(d < dlo){ d = dlo + 1; stepBack = false; }
        if(accent && last >= 0 && !isChordDeg(s, d)){   // accents land on chord tones
            int dir = (delta >= 0) ? 1 : -1;
            if(isChordDeg(s, d + dir) && d + dir <= dhi && d + dir >= dlo) d += dir;            // (after a leap: a third back at most)
            else if(!back && isChordDeg(s, d - dir) && d - dir <= dhi && d - dir >= dlo) d -= dir;
        }
        if(i == lastTrig && last >= 0){                 // cadence: root, fifth or octave, the nearest
            const int c[3] = {0, fifthDeg(s), s->len};
            int best = c[0];
            for(int k = 1; k < 3; k++) if(abs(c[k] - d) < abs(best - d)) best = c[k];
            d = best;
        }
        int realDelta = (last < 0) ? 0 : d - last;
        p[i].note = (uint8_t)constrain(degNote(root, s, d), 24, 96);
        p[i].glide = (last >= 0 && abs(realDelta) == 1 && rng.pct() < 35) ? (uint8_t)rng.rng(35, 65) : 0;
        p[i].microUs = 0;                               // no swing: the output gets quantized downstream anyway
        if(abs(realDelta) >= 3 && i != lastTrig) stepBack = true;   // any leap (thrown, snapped) is answered
        lastDelta = realDelta; last = d;
    }
}

static void genMelody(Step *p, int root, Scale sc) {
    const ScaleDef *s=&SCALES[sc];
    melEng.stepsA=16; melEng.hitsA=rng.rng(5,12);
    melEng.stepsB=rng.rng(3,15);
    melEng.hitsB=rng.rng(2,max(2,melEng.stepsB/2+1));
    melEng.phase=0; melEng.sanitize(); melEng.buildPool(root,s);
    for(int i=0;i<PAT_LEN;i++){
        int ri=(i+melEng.phase)%PAT_LEN;
        bool trig=euclidHit(ri,melEng.hitsA,melEng.stepsA);
        bool accent=euclidHit(safeMod(i,melEng.stepsB),melEng.hitsB,melEng.stepsB);
        p[i].note=0;p[i].velocity=0;p[i].microUs=0;p[i].glide=0;p[i].gate=0;p[i].stage=ST_REST;
        if(!trig) continue;
        int vel=rng.rng(80,110); if(accent)vel=constrain(vel+15,90,127); if(i%4==0)vel=constrain(vel+8,80,127);
        p[i].velocity=(uint8_t)vel; p[i].stage=ST_PLAY;
    }
    melodyWalk(p,root,s);
}

// Flux: phase moved, a new walk over the same rhythm and velocities
static void mutMelody(Step *p, int root, Scale sc) {
    const ScaleDef *s=&SCALES[sc]; melEng.phase=(melEng.phase+rng.rng(1,3))%PAT_LEN;
    melodyWalk(p,root,s);
}

// ─────────────────────────────────────────────────────────────────
// ENGINE 2: RIFF BASS — archetypes with a variation (after JIANT gen_bass)
// A one-bar riff per throw from the style's set, then 1..4 of its steps
// moved the same way in every bar (a ghost on an off 16th, a root up the
// octave or to the fifth, a weak note left out, a note a 16th late/early),
// so each V gives a riff you can recognise. Bar 4 of every 4 gets its own
// ending (an approach into the root, an octave run or a breath).
// Notes: '.' rest  '=' tie  R root  r soft root  x dead note  2 3 5 6 7 9
// scale degrees  8 octave  L fifth below  A semitone under the root.
// Flags: a accent  s slide into the next note  g ghost.
// ─────────────────────────────────────────────────────────────────

struct Riff { const char* n; const char* f; };
static const Riff RIFF_TH[] = {                       // tech house: offbeat family
    {"..R...R...R...R.", ""}, {"..8...R...8...R.", ""}, {"R.8.R.8.R.8.R.8A", "a..............."},
    {"R.8.R.8.R.8.R.85", ""}, {"R.8...8.R.8...58", "..............s."}, {"..R.r.R...R.r.R.", ""},
};
static const Riff RIFF_DH[] = {                       // deep house: walking, garage, Detroit, dub
    {"R..R..5..7.8..5R", "a.............s."}, {"R..R..5...R..7.R", "..............s."}, {"R..R..5.7..8....", ""},
    {"R=====....5R===.", "..........s....."}, {"R==5==8===5===R=", ""}, {"R=======L=======", ""},
};
static const Riff RIFF_TK[] = {                       // techno / EBM: rolling, driving
    {"RRRRRRRRRRRRRRRR", "..a...a...a...a."}, {".RRR.RRR.RRR.RRR", ""}, {"R.8RR.8RR.8RR8R8", "a...a...a...a..."},
    {"R.R.R.R.R.R.R.R.", "a...a...a...a..."}, {"R858R858R858R858", ""}, {"R.R8R.R8R.R3R8R8", "a...a...a...a..."},
    {"R.RR.R8.R.RR.R3.", "a.....a.a.....a."}, {"R.R.5.R.R.R.7.5.", "a.......a......."},
};
static const Riff* const RIFFS[BG_COUNT] = {RIFF_TH, RIFF_DH, RIFF_TK};
static const int RIFF_N[BG_COUNT] = {6, 6, 8};
static const uint8_t BASS_GATE[BG_COUNT] = {3, 4, 2};  // ticks: tech house mid, deep longer, techno dry

#include "Engines.h"                                   // engines 5..9 (Electro uses the riff code below)

// The riff set and gate of the engine playing riffs (Bass or Electro)
static const Riff* riffSet(int &n){
    if(engine == ENGINE_ELECTRO){ n = RIFF_EL_N[elStyle % 3]; return RIFFS_EL[elStyle % 3]; }
    n = RIFF_N[curBassGen]; return RIFFS[curBassGen];
}
static uint8_t riffGate(){ return engine == ENGINE_ELECTRO ? EL_GATE[elStyle % 3] : BASS_GATE[curBassGen]; }

static int bassRiff = 0;                               // the riff this throw plays (F keeps it)
static char bassN[PAT_LEN+1], bassF[PAT_LEN+1], bassN4[PAT_LEN+1], bassF4[PAT_LEN+1];   // as varied: E re-renders them in a new scale
static Step bassEnd[PAT_LEN];                          // bar 4's version
static bool bassEndOn = false;

static void riffVary(char *n, char *f){
    int cnt = rng.rng(1, 1 + (rawEnergy * 100 / 127) / 30);   // more energy, a little more variation
    for(int j = 0, tries = 0; j < cnt && tries < 24; tries++){
        int p = rng.rng(1, PAT_LEN - 1), q = (p + 1) % PAT_LEN;
        char c = n[p], pc = n[p-1];
        int op = rng.rng(0, 3);
        if(p % 4 == 0 || n[q] == '=') continue;        // the beats kept; a held note kept whole
        if(op == 0 && c == '.' && (p & 1) && pc != '.' && pc != '='){ n[p] = (rng.pct() < 50) ? 'x' : 'R'; f[p] = 'g'; }
        else if(op == 1 && c == 'R') n[p] = (rng.pct() < 60) ? '8' : '5';
        else if(op == 2 && (c == 'R' || c == '5' || c == '8') && pc != '.') n[p] = '.';
        else if(op == 3 && q % 4 && ((c == '.') != (n[q] == '.')) && c != '=' && n[q] != '='){ char t = n[p]; n[p] = n[q]; n[q] = t; t = f[p]; f[p] = f[q]; f[q] = t; }
        else continue;
        j++;
    }
}

static int riffTone(char c, int root, const ScaleDef *s){
    switch(c){
        case '8': return root + 12;
        case '5': return root + 7;
        case 'L': return root - 5;
        case '3': return degNote(root, s, s->len == 7 ? 2 : 1);
        case '7': return degNote(root, s, s->len - 1);
        case '2': return degNote(root, s, 1);
        case '6': return degNote(root, s, s->len == 7 ? 5 : 3);
        case '9': return degNote(root, s, s->len + 1);
        case 'A': return root - 1;                      // semitone under the root: leads into the next "one"
        default:  return root;                          // R r x
    }
}

// Render a riff string into steps
static void riffRender(Step *p, const char *n, const char *f, int root, const ScaleDef *s, uint8_t gate){
    for(int i = 0; i < PAT_LEN; i++){ p[i].note = 0; p[i].velocity = 0; p[i].glide = 0; p[i].microUs = 0; p[i].gate = 0; p[i].stage = ST_REST; }
    bool slideNext = false;
    for(int i = 0; i < PAT_LEN; i++){
        char c = n[i], fl = f[i] ? f[i] : '.';
        if(c == '.' || c == '='){ slideNext = false; continue; }
        int ties = 0; while(i + 1 + ties < PAT_LEN && n[i + 1 + ties] == '=') ties++;
        Step &st = p[i];
        st.note = (uint8_t)foldNote(riffTone(c, root, s), 24, 72);
        int v = 96;
        if(c == 'r') v = 70;
        if(c == 'x') v = 42;
        if(fl == 'g') v = 50;
        if(fl == 'a') v = 112;
        st.velocity = (uint8_t)v;
        st.stage = ST_PLAY;
        st.gate = (c == 'x') ? 1 : (ties ? (uint8_t)(6 * (ties + 1) - 1) : gate);
        if(slideNext){ st.glide = (uint8_t)rng.rng(45, 75); st.stage = ST_SLIDE; }
        slideNext = (fl == 's');
    }
}

static void bassBuild(Step *p, int root, bool newRiff){
    const ScaleDef *s = &SCALES[curScale];
    int rn; const Riff *set = riffSet(rn);
    uint8_t gate = riffGate();
    if(newRiff) bassRiff = rng.rng(0, rn - 1);
    const Riff &r = set[bassRiff % rn];
    char n[PAT_LEN + 1], f[PAT_LEN + 1];
    memcpy(n, r.n, PAT_LEN); n[PAT_LEN] = 0;
    for(int i = 0; i < PAT_LEN; i++) f[i] = (r.f[0] && r.f[i]) ? r.f[i] : '.';
    f[PAT_LEN] = 0;
    riffVary(n, f);
    riffRender(p, n, f, root, s, gate);
    // bar 4: its own ending
    char n4[PAT_LEN + 1], f4[PAT_LEN + 1];
    memcpy(n4, n, sizeof(n4)); memcpy(f4, f, sizeof(f4));
    int e = rng.rng(0, 2);
    if(e == 0){ n4[13] = '.'; n4[14] = '.'; n4[15] = 'A'; f4[15] = 's'; }               // approach, slid into the one
    else if(e == 1){ n4[12] = '8'; n4[13] = '.'; n4[14] = '8'; n4[15] = '5'; f4[12] = 'a'; } // octave run
    else { n4[12] = '.'; n4[13] = '.'; n4[14] = '.'; n4[15] = 'R'; f4[15] = 'a'; }       // a breath, a push into the one
    if(n4[11] == '=') n4[11] = '.';
    riffRender(bassEnd, n4, f4, root, s, gate);
    bassEndOn = true;
    memcpy(bassN, n, sizeof(bassN)); memcpy(bassF, f, sizeof(bassF)); memcpy(bassN4, n4, sizeof(bassN4)); memcpy(bassF4, f4, sizeof(bassF4));
}
// The same riff and variation in the current scale (E)
static void bassRerender(Step *p, int root){
    if(!bassEndOn){ bassBuild(p, root, true); return; }
    const ScaleDef *s = &SCALES[curScale];
    riffRender(p, bassN, bassF, root, s, riffGate());
    riffRender(bassEnd, bassN4, bassF4, root, s, riffGate());
}

static void genBass(Step *p, int root){ bassBuild(p, root, true); }
// Flux: same riff, a new variation and a new ending
static void mutBass(Step *p, int root){ bassBuild(p, root, false); }
static inline bool riffEngine(){ return engine == ENGINE_BASS || engine == ENGINE_ELECTRO; }

// ─────────────────────────────────────────────────────────────────
// ENGINE 3: ML-185 — Stochastic Stage Sequencer
// ─────────────────────────────────────────────────────────────────

static void genML185(Step *p, int root, Scale sc) {
    const ScaleDef *s=&SCALES[sc];
    for(int i=0;i<PAT_LEN;i++){
        int r=rng.pct();Stage st;
        if(r<50)st=ST_PLAY;else if(r<70)st=ST_REST;else if(r<85)st=ST_SLIDE;else st=ST_SKIP;
        int note;
        if(ml185_legacy){note=root+rng.rng(0,24);}
        else{int idx2=rng.rng(0,s->len*2-1);note=root+s->iv[idx2%s->len]+(idx2/s->len)*12;}
        note=foldNote(note,24,96);
        int vel=0;if(st==ST_PLAY)vel=rng.rng(85,120);else if(st==ST_SLIDE)vel=rng.rng(70,100);
        uint8_t glide=(st==ST_SLIDE)?rng.rng(40,90):0;
        int8_t micro=0;                                   // no swing: the output is quantized downstream
        p[i].note=(uint8_t)note;p[i].velocity=(uint8_t)vel;p[i].microUs=micro;p[i].glide=glide;p[i].stage=st;
    }
}

static void mutML185(Step *p, int root, Scale sc) {
    const ScaleDef *s=&SCALES[sc];
    for(int i=0;i<PAT_LEN;i++){
        Stage st=p[i].stage;if(st==ST_REST||st==ST_SKIP)continue;
        int note;
        if(ml185_legacy){note=root+rng.rng(0,24);}
        else{int idx2=rng.rng(0,s->len*2-1);note=root+s->iv[idx2%s->len]+(idx2/s->len)*12;}
        p[i].note=(uint8_t)foldNote(note,24,96);
        if(st==ST_PLAY)p[i].velocity=(uint8_t)rng.rng(85,120);
        else if(st==ST_SLIDE)p[i].velocity=(uint8_t)rng.rng(70,100);
    }
}


// ─────────────────────────────────────────────────────────────────
// ENGINE 4: ACID — TB-303 rules, ported from JIANT gen_acid()
//   (Copyright (C) 2026 Juan Ignacio Antonucci, GPL-3.0-only)
// A pitch per step from a weighted set (root 55 %, octave 15, b7 10, 5th 10,
// 3rd 5, 2nd 5) taken from the current scale; the beats always play, other
// steps by chance (denser with energy); 3-5 accents and 2-3 slides a bar,
// a slide only between two played notes, its target sometimes the octave.
// Slide = glide INTO the next note: the MIDI task overlaps the notes (legato),
// which is a real 303 slide on the TB-3 / SHRUB 303 and glide on the SE-02.
// ─────────────────────────────────────────────────────────────────

static int acidTone(int code, const ScaleDef *s){       // semitones over the root for R 8 7 5 3 2
    switch(code){
        case 1: return 12;                               // octave
        case 2: return s->iv[s->len-1];                  // the scale's seventh (b7 in all four scales)
        case 3: return 7;                                // fifth
        case 4: return s->iv[s->len==7 ? 2 : 1];         // third
        case 5: return s->iv[1];                         // second (penta: its next step)
        default: return 0;                               // root
    }
}

static void acidPitches(Step *p, int root, const ScaleDef *s, const bool *on){
    static const uint8_t W[6] = {55, 15, 10, 10, 5, 5};  // R 8 b7 5 3 2
    for(int i=0;i<PAT_LEN;i++){
        if(!on[i]) continue;
        int r=rng.pct(), cum=0, code=0;
        for(int k=0;k<6;k++){ cum+=W[k]; if(r<cum){ code=k; break; } }
        p[i].note=(uint8_t)foldNote(root+acidTone(code,s),24,96);
    }
}

static void genAcid(Step *p, int root, Scale sc){
    const ScaleDef *s=&SCALES[sc];
    int cplx=rawEnergy*100/127;                          // energy = how busy the line is
    bool on[PAT_LEN];
    for(int i=0;i<PAT_LEN;i++){
        on[i]=(i%4==0)||(rng.pct()<45+cplx/3);
        p[i].note=0; p[i].velocity=0; p[i].glide=0; p[i].microUs=0; p[i].stage=ST_REST;
    }
    acidPitches(p,root,s,on);
    bool acc[PAT_LEN]={0}, sl[PAT_LEN]={0};
    int na=rng.rng(3,5), ns=rng.rng(2,3);
    for(int k=0,tries=0;k<na&&tries<32;tries++){ int q=rng.rng(0,PAT_LEN-1); if(on[q]&&!acc[q]){acc[q]=true;k++;} }
    int cand[PAT_LEN], nc=0;                              // every pair of played neighbours can slide
    for(int q=0;q<PAT_LEN-1;q++) if(on[q]&&on[q+1]) cand[nc++]=q;
    for(int k=0;k<ns&&nc>0;k++){
        int c=rng.rng(0,nc-1), q=cand[c]; cand[c]=cand[--nc];
        {
            sl[q]=true;
            if(p[q+1].note==(uint8_t)foldNote(root,24,96)&&rng.pct()<50) p[q+1].note=(uint8_t)foldNote(root+12,24,96);  // octave jump into the slide
        }
    }
    for(int i=0;i<PAT_LEN;i++){
        if(!on[i]) continue;
        p[i].velocity=acc[i]?112:90;                     // > 100 = accent on SHRUB's 303 voice
        p[i].stage=ST_PLAY;
        if(i>0&&sl[i-1]){ p[i].glide=(uint8_t)rng.rng(50,80); p[i].stage=ST_SLIDE; }   // glide INTO this note
    }
}

// Flux: new pitches, same rhythm, accents and slides
static void mutAcid(Step *p, int root, Scale sc){
    const ScaleDef *s=&SCALES[sc];
    bool on[PAT_LEN];
    for(int i=0;i<PAT_LEN;i++) on[i]=p[i].velocity>0;
    acidPitches(p,root,s,on);
}

// ─────────────────────────────────────────────────────────────────
// DISPATCH
// ─────────────────────────────────────────────────────────────────

// Engines 6..9 are rendered from their structure: scale, root and synth changes re-render
static inline bool structEngine(){ return engine==ENGINE_TURING || engine==ENGINE_ARP || isPolyEngine(engine); }
static void renderEngineAt(int root){
    const ScaleDef *s=&SCALES[curScale];
    switch(engine){
        case ENGINE_TURING: tmRender(pattern,root,s); break;
        case ENGINE_ARP:    arpRender(root,s); break;
        case ENGINE_STABS:  stbRender(root,s); break;
        case ENGINE_PAD:    padRender(root,s); break;
        default: break;
    }
}
static void renderEngine(){ renderEngineAt(rootNote); }

static void regeneratePattern(){
    rng.seed(esp_random());
    if(engine!=ENGINE_DRUMS) memset(pattern,0,sizeof(pattern));
    switch(engine){
        case ENGINE_MELODY:  genMelody(pattern,rootNote,curScale); break;
        case ENGINE_BASS:
        case ENGINE_ELECTRO: genBass(pattern,rootNote); break;
        case ENGINE_ML185:   genML185(pattern,rootNote,curScale); break;
        case ENGINE_ACID:    genAcid(pattern,rootNote,curScale); break;
        case ENGINE_TURING:  tm.reg=(uint16_t)rng.next(); if(!tm.reg) tm.reg=0x5A3C; tmSkip=true; renderEngine(); break;
        case ENGINE_ARP:     arpNew(); renderEngine(); break;
        case ENGINE_STABS:   stbNew(); renderEngine(); break;
        case ENGINE_PAD:     padNew(); renderEngine(); break;
        case ENGINE_DRUMS:   drm::regen(); break;
        default: break;
    }
    elSeed = elSeed * 1103515245u + 12345u;
    if(engine!=ENGINE_DRUMS) shrubScene();          // SHRUB targets: the engine's sound
}
static void softMutatePattern(){
    switch(engine){
        case ENGINE_MELODY:  mutMelody(pattern,rootNote,curScale); break;
        case ENGINE_BASS:
        case ENGINE_ELECTRO: mutBass(pattern,rootNote); break;
        case ENGINE_ML185:   mutML185(pattern,rootNote,curScale); break;
        case ENGINE_ACID:    mutAcid(pattern,rootNote,curScale); break;
        case ENGINE_TURING:  { int n=rng.rng(2,3); for(int i=0;i<n;i++) tm.reg^=(uint16_t)(1u<<rng.rng(0,15)); renderEngine(); } break;
        case ENGINE_ARP:     arpFlux(); renderEngine(); break;
        case ENGINE_STABS:   stbFlux(); renderEngine(); break;
        case ENGINE_PAD:     padFlux(); renderEngine(); break;
        case ENGINE_DRUMS:   drm::flux(); break;
        default: break;
    }
}
// Transpose the whole pattern without destroying it.
// The shift is limited so that NO note hits the range edge (no collapsing).
// Returns the shift actually applied (may be smaller than requested, or 0).
// Engines 6..9 simply re-render at the new root (the caller keeps the root in range).
static int transposePattern(int semi){
    if(structEngine()){ if(semi) renderEngineAt(rootNote+semi); return semi; }
    int lo=127,hi=0; bool any=false;
    for(int i=0;i<PAT_LEN;i++) if(pattern[i].velocity>0){
        any=true; if(pattern[i].note<lo)lo=pattern[i].note; if(pattern[i].note>hi)hi=pattern[i].note;
    }
    if(any) semi=constrain(semi,24-lo,96-hi);
    if(semi==0) return 0;
    for(int i=0;i<PAT_LEN;i++) if(pattern[i].velocity>0) pattern[i].note=(uint8_t)(pattern[i].note+semi);
    for(int i=0;i<PAT_LEN;i++) if(bassEnd[i].velocity>0) bassEnd[i].note=(uint8_t)constrain((int)bassEnd[i].note+semi,24,96);
    if(engine==ENGINE_MELODY)   // keep the note pool in the same key for later Flux
        for(int k=0;k<POOL_SIZE;k++) melEng.notePool[k]=foldNote(melEng.notePool[k]+semi,24,96);
    return semi;
}

// ─────────────────────────────────────────────────────────────────
// UNDO (B): one step back and forth. A snapshot is taken right before
// V, F, Z or a scale change rewrites the pattern; B swaps it with the
// current state (B again = redo). Drums are stored as their seeds,
// engines 6..9 as their structure.
// ─────────────────────────────────────────────────────────────────

struct GenState { TmState tm; ArpState arp; StabState stb; PadState pad; uint8_t elStyle; };
static void genCapture(GenState &g){ g.tm=tm; g.arp=arp; g.stb=stb; g.pad=pad; g.elStyle=elStyle; }
static void genRestore(const GenState &g){ tm=g.tm; arp=g.arp; stb=g.stb; pad=g.pad; elStyle=g.elStyle; }

struct Snapshot {
    bool valid; Engine eng;
    Step pat[PAT_LEN]; MelodyEngine mel;
    Step bEnd[PAT_LEN]; bool bEndOn; int bRiff;
    char bN[PAT_LEN+1], bF[PAT_LEN+1], bN4[PAT_LEN+1], bF4[PAT_LEN+1];
    uint32_t dSeed, dPool; int dGenre, dCplx;
    GenState gen;
};
// One save slot (8 in NVS, CRC32 checked). Engines 5..9 as their structure.
struct SavedState {
    int energy_s, rootNote_s, bpm_s;
    int8_t scale_s, engine_s, bassGen_s, profile_s;
    int8_t ml185_legacy_s;
    int16_t latency_s;
    Step pat_s[PAT_LEN];
    int melStepsA, melHitsA, melStepsB, melHitsB, melPhase;
    int melPool[POOL_SIZE];
    // v17: the bass riff (with its bar-4 ending) and the drums as their seeds
    Step bassEnd_s[PAT_LEN]; int8_t bassEndOn_s, bassRiff_s;
    char bassN_s[PAT_LEN+1], bassF_s[PAT_LEN+1], bassN4_s[PAT_LEN+1], bassF4_s[PAT_LEN+1];
    uint32_t drmSeed_s, drmPool_s; int8_t drmGenre_s, drmCplx_s;
    // v18: engines 5..9 as their structure
    GenState gen_s;
    uint32_t crc;
} __attribute__((packed));

static Snapshot undoSnap = {};
static volatile bool trigUndo=false, trigRescale=false;

static void takeSnapshot(Snapshot &s){
    s.valid=true; s.eng=engine;
    memcpy(s.pat,pattern,sizeof(pattern)); s.mel=melEng;
    memcpy(s.bEnd,bassEnd,sizeof(bassEnd)); s.bEndOn=bassEndOn; s.bRiff=bassRiff;
    memcpy(s.bN,bassN,sizeof(bassN)); memcpy(s.bF,bassF,sizeof(bassF)); memcpy(s.bN4,bassN4,sizeof(bassN4)); memcpy(s.bF4,bassF4,sizeof(bassF4));
    s.dSeed=drm::seed; s.dPool=drm::poolSeed; s.dGenre=drm::genre; s.dCplx=drm::complexity;
    genCapture(s.gen);
}
static void restoreSnapshot(const Snapshot &s){
    memcpy(pattern,s.pat,sizeof(pattern)); melEng=s.mel;
    memcpy(bassEnd,s.bEnd,sizeof(bassEnd)); bassEndOn=s.bEndOn; bassRiff=s.bRiff;
    memcpy(bassN,s.bN,sizeof(bassN)); memcpy(bassF,s.bF,sizeof(bassF)); memcpy(bassN4,s.bN4,sizeof(bassN4)); memcpy(bassF4,s.bF4,sizeof(bassF4));
    drm::seed=s.dSeed; drm::poolSeed=s.dPool; drm::genre=s.dGenre; drm::complexity=s.dCplx;
    genRestore(s.gen);
    if(s.eng==ENGINE_DRUMS) drm::regen();
    if(structEngine()) renderEngine();
    if(engine!=ENGINE_DRUMS) shrubScene();
}
static inline bool canUndo(){ return undoSnap.valid && undoSnap.eng==engine; }

// Pending pattern requests (V / F / Z / engine or scale change).
// Called from prepareStep while playing, and from loop() while stopped,
// so the screen shows the new pattern immediately.
static void processPatternTriggers(bool playing){
    if(trigUndo){ trigUndo=false; if(canUndo()){ Snapshot cur; takeSnapshot(cur); restoreSnapshot(undoSnap); undoSnap=cur; } }
    if(trigFresh||trigFlux||trigRescale) takeSnapshot(undoSnap);
    if(trigRescale){ trigRescale=false;                 // E (scale) or Z on engines 6..9: same idea, re-rendered
        if(riffEngine()) bassRerender(pattern,rootNote);
        else if(structEngine()){ renderEngine(); if(isPolyEngine(engine)) shrubScene(); }
        else softMutatePattern(); }
    if(trigFresh){trigFresh=false;if(engine==ENGINE_DRUMS)drm::fresh();else regeneratePattern();if(playing)trigPhaseReset=true;rawEnergy=constrain(rawEnergy+rng.rng(-13,13),0,127);}
    if(trigFlux){trigFlux=false;softMutatePattern();}
    if(trigRegen){trigRegen=false;regeneratePattern();}
}

// Gate length per engine, in clock ticks (6 ticks = one 16th)
static uint8_t gateTicks(){
    switch(engine){
        case ENGINE_BASS: case ENGINE_ACID: case ENGINE_TURING: case ENGINE_ARP: return 3;
        case ENGINE_ELECTRO: return 2;
        default: return 4;
    }
}

// Pattern index that will sound on a given global step
static int playIndex(int step, int phase){
    if(is64Engine(engine)) return step%64;
    return (engine==ENGINE_MELODY)?(step+phase)%PAT_LEN:step%PAT_LEN;
}

// The step that plays at a global step (bar 4 of a riff engine: its ending; Arp: 4 bars)
static inline const Step* stepAt(int step, int idx){
    if(riffEngine()&&bassEndOn&&((step/PAT_LEN)%4)==3) return &bassEnd[idx];
    if(engine==ENGINE_ARP) return &arpPat[idx];
    return &pattern[idx];
}

// ─────────────────────────────────────────────────────────────────
// STEP PREPARATION
// ─────────────────────────────────────────────────────────────────

static void prepareStep(int step, int bpm) {
    (void)bpm;
    patLock(); processPatternTriggers(true); patUnlock();
    // Energy smoothing in float: the old int version truncated and got stuck
    // up to ~12 below the target when rising. Resync if energy was set externally (load).
    static float energyF=20.0f;
    if((int)lroundf(energyF)!=energy) energyF=(float)energy;
    energyF=energyF*0.92f+(float)rawEnergy*0.08f;
    energy=constrain((int)lroundf(energyF),0,127);
    if(engine==ENGINE_MELODY&&(step%PAT_LEN)==0&&step>0) melEng.phase=(melEng.phase+1)%PAT_LEN;
    // Turing: every pass through the loop may flip bits (ENERGY = how likely)
    if(engine==ENGINE_TURING&&(step%PAT_LEN)==0){ if(tmSkip) tmSkip=false; else { tmMutate(); renderEngine(); } }
    int idx=playIndex(step,melEng.phase);
    if(engine==ENGINE_DRUMS||isPolyEngine(engine)){   // drums / chords: the MIDI task plays them itself
        StepEvent dev;memset(&dev,0,sizeof(dev));dev.idx=(int8_t)idx;
        portENTER_CRITICAL_SAFE(&timerMux);memcpy(&nextEvent,&dev,sizeof(StepEvent));portEXIT_CRITICAL_SAFE(&timerMux);
        return;
    }
    const Step *s=stepAt(step,idx);
    StepEvent ev;memset(&ev,0,sizeof(ev));
    ev.idx=(int8_t)idx;
    if(engine==ENGINE_ML185&&s->stage==ST_SKIP){portENTER_CRITICAL_SAFE(&timerMux);memcpy(&nextEvent,&ev,sizeof(StepEvent));portEXIT_CRITICAL_SAFE(&timerMux);return;}
    ev.trigger=(s->velocity>0);
    if(ev.trigger){
        ev.note=s->note;ev.velocity=s->velocity;ev.glide=s->glide;ev.microOffUs=(int32_t)s->microUs*100;
        ev.gate=s->gate?s->gate:gateTicks();
        // Look ahead: if the next step glides INTO this note, hold it (legato)
        int ns=(step+1)%64;
        int nphase=melEng.phase;
        if(engine==ENGINE_MELODY&&(ns%PAT_LEN)==0&&ns>0) nphase=(nphase+1)%PAT_LEN;
        int nidx=playIndex(ns,nphase);
        const Step *n=stepAt(ns,nidx);
        bool nextSkip=(engine==ENGINE_ML185&&n->stage==ST_SKIP);
        ev.hold=(n->velocity>0&&n->glide>0&&!nextSkip);
        bool accent=(engine==ENGINE_ACID||engine==ENGINE_ELECTRO)?(s->velocity>=110):(idx%4==0);   // 303 / electro accents open the filter
        timbre.compute(energy,s->velocity,accent,engine);timbre.applySafety();
        ev.ccCutoff=(uint8_t)constrain(timbre.cutoff,0,127);ev.ccEmphasis=(uint8_t)constrain(timbre.emphasis,0,127);
        ev.ccContour=(uint8_t)constrain(timbre.contour,0,127);ev.ccAttack=(uint8_t)constrain(timbre.flt1Attack,0,127);
        ev.ccDecay=(uint8_t)constrain(timbre.flt1Decay,0,127);ev.ccSustain=(uint8_t)constrain(timbre.flt1Sustain,0,127);
        ev.ccMod=(uint8_t)constrain(timbre.xmod,0,127);ev.ccNoise=(uint8_t)constrain(timbre.noise,0,127);
        ev.ccDelay=(uint8_t)constrain(timbre.delayRgn,0,127);
    }
    portENTER_CRITICAL_SAFE(&timerMux);memcpy(&nextEvent,&ev,sizeof(StepEvent));portEXIT_CRITICAL_SAFE(&timerMux);
}

#endif // SEQUENCER_H
