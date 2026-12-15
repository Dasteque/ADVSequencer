#ifndef SEQUENCER_H
#define SEQUENCER_H

// =============================================================================
// SE-02 BRAIN v16.0 — Sequencer.h
// Pattern generators verbatim from working v13.5.
// Engines: Melody (Euclidean), Bass (Probability Matrix), ML-185 (Stochastic)
// =============================================================================

#include "Definitions.h"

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
// BASS PROBABILITY TABLES
// ─────────────────────────────────────────────────────────────────

static const uint8_t P_TH[16]={0,10,95,8,  0,5,95,10,  0,8,95,5,  0,10,95,12};
static const uint8_t P_DH[16]={0,25,95,20, 0,28,95,25, 0,22,95,28,0,25,95,15};
static const uint8_t P_TK[16]={8,70,95,65, 8,72,95,68, 8,70,95,72,8,68,95,15};
static const uint8_t* BASS_PROB[BG_COUNT]={P_TH,P_DH,P_TK};

struct BassIV { int iv[5]; int wt[5]; };
static const BassIV BASS_IVT[BG_COUNT]={
    {{0,12,7,3,10},{75,15,7,2,1}},{{0,12,7,3,10},{60,12,8,12,8}},{{0,12,7,3,10},{88,7,3,1,1}}};
struct BassVel { int ob_lo,ob_hi,gh_lo,gh_hi,rumble; };
static const BassVel BASS_VEL[BG_COUNT]={{100,120,60,80,0},{90,110,55,75,0},{110,127,65,85,45}};
struct BassMT { int8_t offbeat,ghost; };
static const BassMT BASS_MT[BG_COUNT]={{40,-30},{50,-20},{20,-40}};

// ─────────────────────────────────────────────────────────────────
// ENGINE 1: POLY MELODY — Dual Euclidean Layers
// ─────────────────────────────────────────────────────────────────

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
        if(!trig){p[i].note=0;p[i].velocity=0;p[i].microUs=0;p[i].glide=0;p[i].stage=ST_REST;continue;}
        int poolIdx; if(i==0)poolIdx=0; else if(accent)poolIdx=rng.rng(2,POOL_SIZE-1); else poolIdx=rng.rng(0,3);
        int note=constrain(melEng.notePool[poolIdx],24,96);
        int vel=rng.rng(80,110); if(accent)vel=constrain(vel+15,90,127); if(i%4==0)vel=constrain(vel+8,80,127);
        int8_t micro=0; if(i%2==1)micro=(int8_t)rng.rng(2,8); if(rng.pct()<12)micro+=(int8_t)rng.rng(-2,2);
        uint8_t glide=0; if(i>0&&rng.pct()<15)glide=rng.rng(30,70);
        p[i].note=(uint8_t)note;p[i].velocity=(uint8_t)vel;p[i].microUs=micro;p[i].glide=glide;p[i].stage=ST_PLAY;
    }
}

static void mutMelody(Step *p, int root, Scale sc) {
    const ScaleDef *s=&SCALES[sc]; melEng.phase=(melEng.phase+rng.rng(1,3))%PAT_LEN;
    for(int k=0;k<3;k++){int idx=rng.rng(1,POOL_SIZE-1);int deg=rng.rng(0,s->len-1);int oct=rng.rng(0,1);melEng.notePool[idx]=root+s->iv[deg]+oct*12;}
    for(int i=0;i<PAT_LEN;i++){
        if(p[i].velocity==0)continue;
        bool accent=euclidHit(safeMod(i,melEng.stepsB),melEng.hitsB,melEng.stepsB);
        int poolIdx;if(i==0)poolIdx=0;else if(accent)poolIdx=rng.rng(2,POOL_SIZE-1);else poolIdx=rng.rng(0,3);
        p[i].note=(uint8_t)constrain(melEng.notePool[poolIdx],24,96);
        p[i].velocity=(uint8_t)constrain((int)p[i].velocity+rng.rng(-5,5),70,127);
    }
}

// ─────────────────────────────────────────────────────────────────
// ENGINE 2: MATRIX BASS — Probability + Weighted Intervals
// ─────────────────────────────────────────────────────────────────

static void genBass(Step *p, int root, BassGen g) {
    const uint8_t *prob=BASS_PROB[g]; const BassIV *iv=&BASS_IVT[g];
    const BassVel *vel=&BASS_VEL[g]; const BassMT *mt=&BASS_MT[g]; bool lastJump=false;
    for(int i=0;i<PAT_LEN;i++){
        bool isOff=(i==2||i==6||i==10||i==14);bool isKick=(i==0||i==4||i==8||i==12);
        bool hit=rng.pct()<(int)prob[i];
        if(!hit){p[i].note=0;p[i].velocity=0;p[i].microUs=0;p[i].glide=0;p[i].stage=ST_REST;continue;}
        int interval=0;
        if(i==2){interval=0;lastJump=false;}
        else if(lastJump&&rng.pct()<90){interval=0;lastJump=false;}
        else{int roll=rng.pct(),cum=0;for(int j=0;j<5;j++){cum+=iv->wt[j];if(roll<cum){interval=iv->iv[j];break;}}lastJump=(interval!=0);}
        int v;if(isOff)v=rng.rng(vel->ob_lo,vel->ob_hi);else if(isKick)v=vel->rumble;else v=rng.rng(vel->gh_lo,vel->gh_hi);
        int8_t micro=0;if(isOff)micro=mt->offbeat;else if(!isKick)micro=mt->ghost;
        uint8_t glide=0;if(g==BG_DEEPHOUSE&&i>0&&p[i-1].velocity>0&&rng.pct()<25)glide=rng.rng(40,80);
        p[i].note=(uint8_t)constrain(root+interval,24,72);p[i].velocity=(uint8_t)constrain(v,0,127);
        p[i].microUs=micro;p[i].glide=glide;p[i].stage=ST_PLAY;
    }
}

static void mutBass(Step *p, int root, BassGen g) {
    const BassIV *iv=&BASS_IVT[g]; const BassVel *vel=&BASS_VEL[g]; bool lastJump=false;
    for(int i=0;i<PAT_LEN;i++){
        if(p[i].velocity==0)continue;
        bool isOff=(i==2||i==6||i==10||i==14);bool isKick=(i==0||i==4||i==8||i==12);
        int interval=0;if(i==2){interval=0;lastJump=false;}
        else if(lastJump&&rng.pct()<90){interval=0;lastJump=false;}
        else{int roll=rng.pct(),cum=0;for(int j=0;j<5;j++){cum+=iv->wt[j];if(roll<cum){interval=iv->iv[j];break;}}lastJump=(interval!=0);}
        p[i].note=(uint8_t)constrain(root+interval,24,72);
        int v;if(isOff)v=rng.rng(vel->ob_lo,vel->ob_hi);else if(isKick)v=vel->rumble;else v=rng.rng(vel->gh_lo,vel->gh_hi);
        p[i].velocity=(uint8_t)constrain(v,30,127);
    }
}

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
        note=constrain(note,24,96);
        int vel=0;if(st==ST_PLAY)vel=rng.rng(85,120);else if(st==ST_SLIDE)vel=rng.rng(70,100);
        uint8_t glide=(st==ST_SLIDE)?rng.rng(40,90):0;
        int8_t micro=(int8_t)rng.rng(-3,5);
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
        p[i].note=(uint8_t)constrain(note,24,96);
        if(st==ST_PLAY)p[i].velocity=(uint8_t)rng.rng(85,120);
        else if(st==ST_SLIDE)p[i].velocity=(uint8_t)rng.rng(70,100);
    }
}

// ─────────────────────────────────────────────────────────────────
// DISPATCH
// ─────────────────────────────────────────────────────────────────

static void regeneratePattern(){rng.seed(esp_random());switch(engine){case ENGINE_MELODY:genMelody(pattern,rootNote,curScale);break;case ENGINE_BASS:genBass(pattern,rootNote,curBassGen);break;case ENGINE_ML185:genML185(pattern,rootNote,curScale);break;default:break;}}
static void softMutatePattern(){switch(engine){case ENGINE_MELODY:mutMelody(pattern,rootNote,curScale);break;case ENGINE_BASS:mutBass(pattern,rootNote,curBassGen);break;case ENGINE_ML185:mutML185(pattern,rootNote,curScale);break;default:break;}}
static void transposePattern(int semi){for(int i=0;i<PAT_LEN;i++){if(pattern[i].velocity>0)pattern[i].note=(uint8_t)constrain((int)pattern[i].note+semi,24,96);}}

// ─────────────────────────────────────────────────────────────────
// STEP PREPARATION (verbatim from v13.5)
// ─────────────────────────────────────────────────────────────────

static void prepareStep(int step, int bpm) {
    if(trigFresh){trigFresh=false;regeneratePattern();trigPhaseReset=true;rawEnergy=constrain(rawEnergy+rng.rng(-13,13),0,127);}
    if(trigFlux){trigFlux=false;softMutatePattern();}
    if(trigRegen){trigRegen=false;regeneratePattern();}
    energy=(int)((float)energy*0.92f+(float)rawEnergy*0.08f);energy=constrain(energy,0,127);
    if(engine==ENGINE_MELODY&&(step%PAT_LEN)==0&&step>0) melEng.phase=(melEng.phase+1)%PAT_LEN;
    int idx;if(engine==ENGINE_MELODY)idx=(step+melEng.phase)%PAT_LEN;else idx=step%PAT_LEN;
    Step *s=&pattern[idx];
    StepEvent ev;memset(&ev,0,sizeof(ev));
    if(engine==ENGINE_ML185&&s->stage==ST_SKIP){portENTER_CRITICAL_SAFE(&timerMux);memcpy(&nextEvent,&ev,sizeof(StepEvent));portEXIT_CRITICAL_SAFE(&timerMux);return;}
    ev.trigger=(s->velocity>0);
    if(ev.trigger){
        ev.note=s->note;ev.velocity=s->velocity;ev.glide=s->glide;ev.microOffUs=(int32_t)s->microUs*100;
        bool accent=(idx%4==0);timbre.compute(energy,s->velocity,accent,engine);timbre.applySafety();
        ev.ccCutoff=(uint8_t)constrain(timbre.cutoff,0,127);ev.ccEmphasis=(uint8_t)constrain(timbre.emphasis,0,127);
        ev.ccContour=(uint8_t)constrain(timbre.contour,0,127);ev.ccAttack=(uint8_t)constrain(timbre.flt1Attack,0,127);
        ev.ccDecay=(uint8_t)constrain(timbre.flt1Decay,0,127);ev.ccSustain=(uint8_t)constrain(timbre.flt1Sustain,0,127);
        ev.ccMod=(uint8_t)constrain(timbre.xmod,0,127);ev.ccNoise=(uint8_t)constrain(timbre.noise,0,127);
        ev.ccDelay=(uint8_t)constrain(timbre.delayRgn,0,127);
    }
    portENTER_CRITICAL_SAFE(&timerMux);memcpy(&nextEvent,&ev,sizeof(StepEvent));portEXIT_CRITICAL_SAFE(&timerMux);
}

#endif // SEQUENCER_H
