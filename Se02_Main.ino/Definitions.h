#ifndef DEFINITIONS_H
#define DEFINITIONS_H

// =============================================================================
// SE-02 BRAIN v16.0 — Definitions.h
// All types, enums, structs, constants, and global state.
// Every other file includes this. Fixes all "not declared" errors.
// =============================================================================

#include <M5Cardputer.h>
#include <Preferences.h>
#include <esp_timer.h>
#include <rom/crc.h>
#include <math.h>
#include "data_brain_v15.h"

// ─────────────────────────────────────────────────────────────────
// ENUMS
// ─────────────────────────────────────────────────────────────────

enum Engine     { ENGINE_MELODY, ENGINE_BASS, ENGINE_ML185, ENGINE_PRESET, ENGINE_VOLCA, ENGINE_COUNT };
enum Scale      { SC_MINOR, SC_DORIAN, SC_PENTA, SC_TECHNO, SC_COUNT };
enum BassGen    { BG_TECHHOUSE, BG_DEEPHOUSE, BG_TECHNO, BG_COUNT };
enum Stage      { ST_PLAY, ST_REST, ST_SLIDE, ST_SKIP };
enum Complexity { CX_SAFE, CX_BOLD, CX_EXPERIMENTAL, CX_COUNT };

// ─────────────────────────────────────────────────────────────────
// STRUCTS
// ─────────────────────────────────────────────────────────────────

struct Step {
    uint8_t note;
    uint8_t velocity;
    int8_t  microUs;
    uint8_t glide;
    Stage   stage;
};

struct StepEvent {
    bool trigger;
    uint8_t note, velocity, glide;
    int32_t microOffUs;
    uint8_t ccCutoff, ccEmphasis, ccContour;
    uint8_t ccAttack, ccDecay, ccSustain;
    uint8_t ccMod, ccNoise, ccDelay;
};

struct ScaleDef { const int* iv; int len; };

struct DeviceProfile {
    const char* name;
    uint8_t ccCutoff, ccRes, ccDecay, ccMod;
    uint8_t ccAttack, ccSustain, ccContour;
    uint8_t ccGlide, ccNoise, ccDelay;
};

struct SlewLimiter {
    float state, riseRate, fallRate;
    void init(float v, float r, float f) { state=v; riseRate=r; fallRate=f; }
    int process(float target) {
        float d = target - state;
        if (d > 0.0f) state += fminf(d, riseRate);
        else           state += fmaxf(d, -fallRate);
        return constrain((int)(state + 0.5f), 0, 127);
    }
};

struct KeyState { char code; bool curr,prev,pressed,held; uint32_t holdStart; };

// ─────────────────────────────────────────────────────────────────
// CONSTANTS
// ─────────────────────────────────────────────────────────────────

#define MIDI_PIN_RX    2
#define MIDI_PIN_TX    1
#define MIDI_SERIAL    Serial1
#define MIDI_BAUD      31250
static const uint8_t MIDI_CH = 0;

#define PPQN           24
#define TICKS_PER_16TH 6
#define TARGET_FPS     30
#define FRAME_TIME_MS  (1000 / TARGET_FPS)
#define CC_CACHE_SIZE  128
#define PAT_LEN        16
#define POOL_SIZE       8

#define BTN_UP   ';'
#define BTN_DOWN '.'
#define BTN_LEFT ','
#define BTN_RIGHT '/'
#define KEY_LSHIFT 0xB0
#define KEY_LCTRL  0xB1
#define LAT_STEP  10
#define LAT_MAX   999
#define LAT_MIN   -999

#define DISP_W 240
#define DISP_H 135
#define HDR_H  20
#define VIZ_H  38
#define GRID_Y (HDR_H+VIZ_H)

#define CC_OSC1_WAVE  24
#define CC_OSC2_WAVE  20
#define CC_ALL_OFF    123

// Colors
#define C_BLK  0x0000
#define C_WHT  0xFFFF
#define C_GRY  0x7BEF
#define C_DGRY 0x39E7
#define C_RED  0xF800
#define C_GRN  0x07E0
#define C_BLU  0x001F
#define C_ORG  0xFD20
#define C_CYN  0x07FF
#define C_YLW  0xFFE0
#define C_MAG  0xF81F

// ─────────────────────────────────────────────────────────────────
// NAME TABLES
// ─────────────────────────────────────────────────────────────────

static const char* ENG_NAMES[] = {"MEL","BAS","185","BRN","VLC"};
static const char* SC_NAMES[]  = {"min","dor","pnt","tek"};
static const char* BG_NAMES[]  = {"T.H","D.H","TEK"};
static const char* ST_CHARS[]  = {"P","R","S","K"};
static const char* NOTE_NAMES[]= {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

// Brain
#define BRAIN_CAT_COUNT 6
static const char* BRAIN_CAT_NAMES[] = {"BASS","LEAD","PAD","STAB","DRUM","FX"};
static const char* CX_NAMES[]   = {"SAFE","BOLD","WILD"};
static const float CX_SIGMA[]   = {0.10f, 0.50f, 1.50f};
static const uint16_t CX_COLORS[] = {C_GRN, C_ORG, C_RED};

// ─────────────────────────────────────────────────────────────────
// DEVICE PROFILES
// ─────────────────────────────────────────────────────────────────

static const DeviceProfile PROFILES[] = {
    {"SE02", 74, 71, 52, 16,  47, 53, 59,   5, 41, 83},
    {"CIRC", 74, 71, 75, 80,  73, 76, 77,   5, 41, 83},
};
#define NUM_PROFILES 2
static int activeProfile = 0;

static inline uint8_t pCutoff()  { return PROFILES[activeProfile].ccCutoff; }
static inline uint8_t pRes()     { return PROFILES[activeProfile].ccRes; }
static inline uint8_t pDecay()   { return PROFILES[activeProfile].ccDecay; }
static inline uint8_t pMod()     { return PROFILES[activeProfile].ccMod; }
static inline uint8_t pAttack()  { return PROFILES[activeProfile].ccAttack; }
static inline uint8_t pSustain() { return PROFILES[activeProfile].ccSustain; }
static inline uint8_t pContour() { return PROFILES[activeProfile].ccContour; }
static inline uint8_t pGlide()   { return PROFILES[activeProfile].ccGlide; }
static inline uint8_t pNoise()   { return PROFILES[activeProfile].ccNoise; }
static inline uint8_t pDelay()   { return PROFILES[activeProfile].ccDelay; }

// ─────────────────────────────────────────────────────────────────
// SCALE DATA
// ─────────────────────────────────────────────────────────────────

static const int IV_MIN[]={0,2,3,5,7,8,10}, IV_DOR[]={0,2,3,5,7,9,10};
static const int IV_PEN[]={0,3,5,7,10},      IV_TEK[]={0,3,5,7,10};
static const ScaleDef SCALES[SC_COUNT]={{IV_MIN,7},{IV_DOR,7},{IV_PEN,5},{IV_TEK,5}};

// ─────────────────────────────────────────────────────────────────
// PRNG (with Gaussian for Brain)
// ─────────────────────────────────────────────────────────────────

class Rng {
    uint32_t s_ = 0xCAFEBABE;
public:
    void seed(uint32_t v)    { s_ = v ? v : 0xDEADBEEF; }
    uint32_t next()          { s_^=s_<<13; s_^=s_>>17; s_^=s_<<5; return s_; }
    int  pct()               { return (int)(next() % 100); }
    int  rng(int lo, int hi) { return (lo>=hi)?lo:lo+(int)(next()%(uint32_t)(hi-lo+1)); }
    float f()                { return (float)(next()&0xFFFF)/65535.0f; }
    float gauss() {
        float u1 = f(); float u2 = f();
        if(u1 < 1e-10f) u1 = 1e-10f;
        return sqrtf(-2.0f * logf(u1)) * cosf(6.28318530f * u2);
    }
};
static Rng rng;

// ─────────────────────────────────────────────────────────────────
// UTILITY FUNCTIONS
// ─────────────────────────────────────────────────────────────────

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float logCurve(float x, float lo, float hi, float k = 3.0f) {
    float t = constrain(x, 0.0f, 1.0f);
    return lo + ((expf(k*t)-1.0f)/(expf(k)-1.0f)) * (hi - lo);
}

static inline int safeMod(int a, int b) { return (b > 0) ? (a % b) : 0; }

static bool euclidHit(int s, int h, int l) {
    if (l <= 0 || h <= 0) return false;
    if (h >= l) return true;
    return ((s * h) % l) < h;
}

// ─────────────────────────────────────────────────────────────────
// INPUT SYSTEM
// ─────────────────────────────────────────────────────────────────

struct InputSys {
    KeyState k[32]; int n;
    bool modO, modShift, modCtrl;
    uint32_t rUp,rDn,rLt,rRt,rBU,rBD,rL9,rL0;
    void init() {
        n=0; modO=modShift=modCtrl=false; memset(k,0,sizeof(k));
        rUp=rDn=rLt=rRt=rBU=rBD=rL9=rL0=0;
        char t[]={' ','z','e','g','f','v','m','a','r','c',
                  '1','2','3','4','5','6','7','8',
                  BTN_UP,BTN_DOWN,BTN_LEFT,BTN_RIGHT,'[',']','9','0',
                  'x','q','y','n'};
        n=sizeof(t);
        for(int i=0;i<n&&i<32;i++) k[i].code=t[i];
    }
    void scan(uint32_t now) {
        for(int i=0;i<n;i++){
            k[i].prev=k[i].curr;
            k[i].curr=M5Cardputer.Keyboard.isKeyPressed(k[i].code);
            k[i].pressed=k[i].curr&&!k[i].prev;
            k[i].held=k[i].curr;
            if(k[i].pressed) k[i].holdStart=now;
        }
        modO=M5Cardputer.Keyboard.isKeyPressed('o');
        modShift=M5Cardputer.Keyboard.isKeyPressed(KEY_LSHIFT);
        modCtrl=M5Cardputer.Keyboard.isKeyPressed(KEY_LCTRL);
    }
    bool pressed(char c) const {
        for(int i=0;i<n;i++) if(k[i].code==c) return k[i].pressed;
        return false;
    }
    bool repeat(char c, uint32_t *t, uint32_t now,
                uint32_t initMs=300, uint32_t intMs=45) {
        for(int i=0;i<n;i++){
            if(k[i].code!=c) continue;
            if(k[i].pressed){ *t=now+initMs; return true; }
            if(k[i].held && now>=*t){ *t=now+intMs; return true; }
        }
        return false;
    }
};
static InputSys inp;

// ─────────────────────────────────────────────────────────────────
// TIMBRE ENGINE
// ─────────────────────────────────────────────────────────────────

struct TimbreState {
    int cutoff, emphasis, contour;
    int flt1Attack, flt1Decay, flt1Sustain;
    int xmod, noise, delayRgn;
    SlewLimiter slewCut, slewEmph, slewCon;
    void reset() {
        cutoff=40;emphasis=0;contour=50;flt1Attack=5;flt1Decay=50;flt1Sustain=10;xmod=0;noise=0;delayRgn=10;
        slewCut.init(40,12,4);slewEmph.init(0,3,3);slewCon.init(50,6,5);
    }
    void compute(int en, int vel, bool accent, Engine eng) {
        float e=(float)en/127.0f;flt1Attack=map(en,0,127,4,0);
        if(eng==ENGINE_BASS){flt1Decay=constrain(map(en,0,127,25,55),15,70);flt1Sustain=8;}
        else{flt1Decay=constrain(map(en,0,127,40,20)+(accent?-8:0),8,90);flt1Sustain=map(en,0,127,0,20);}
        float tCut=logCurve(e,25,95,2.5f)+(float)(vel-80)*0.5f;if(accent)tCut+=12;cutoff=slewCut.process(tCut);
        emphasis=slewEmph.process(logCurve(e,0,35,3));float tC=logCurve(e,35,100,2);if(accent)tC+=8;contour=slewCon.process(tC);
        xmod=map(en,0,127,0,15);delayRgn=map(en,0,127,0,18);noise=0;
    }
    void applySafety() {
        float bri=(float)cutoff/127+(float)xmod/127+(float)emphasis/127;
        if(bri>2.1f){cutoff=constrain(cutoff-8,0,127);emphasis=constrain(emphasis-5,0,80);}
        if(xmod>80&&cutoff>85) cutoff=85;
    }
};

// ─────────────────────────────────────────────────────────────────
// GLOBAL STATE
// ─────────────────────────────────────────────────────────────────

static Step pattern[PAT_LEN];
static TimbreState timbre;
static volatile Engine  engine     = ENGINE_BASS;
static Scale   curScale   = SC_MINOR;
static BassGen curBassGen = BG_TECHHOUSE;
static bool    ml185_legacy = false;
static int     rootNote   = 36;
static int     energy     = 20;
static int     rawEnergy  = 20;
static Complexity complexity = CX_BOLD;
static int brainCategory = 0;

static volatile bool trigFresh=false, trigFlux=false, trigPhaseReset=false, trigRegen=false;
static uint8_t ccCache[CC_CACHE_SIZE];
static volatile int currentBpm=124, internalBpm=124, globalStep=0;
static volatile bool isPlaying=false, isMuteAll=false, isMuteCC=false;
static volatile int16_t latencyComp=0;

static portMUX_TYPE timerMux=portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t midiTask=NULL;
static hw_timer_t *hwTimer=NULL;
static volatile int tickCtr=0;
static volatile bool stepPending=false, allowClock=false, startPending=false, stopPending=false;
static volatile uint32_t nextStepUs=0;
static volatile bool useLatComp=false;

static StepEvent nextEvent;
static Preferences prefs;
static volatile bool saveFlash=false;
static volatile uint32_t saveTime=0;
static M5Canvas sprite(&M5Cardputer.Display);
static uint32_t flashTime=0;
static char flashMsg[12]="";
static uint16_t flashColor=C_WHT;
static int uiPB=-1,uiPS=-1,uiPE=-1,uiPR=-1,uiPL=999,uiMode=-1,uiProf=-1;

// Brain state
static float learnDelta[BRAIN_CAT_COUNT][PARAM_COUNT_V15];
static float lastPatch[PARAM_COUNT_V15];
static float lastBase[PARAM_COUNT_V15];
static bool canRate = false;
static bool genSyncOn = false;
static int  genWaveChoice = 0;
static bool brainActive = false;
static bool brainDone = false;
static int  brainProgress = 0;
static int  brainTotal = 0;
static uint32_t brainDoneTime = 0;

// ─────────────────────────────────────────────────────────────────
// MIDI LOW-LEVEL
// ─────────────────────────────────────────────────────────────────

static inline void mWait(int n){while(MIDI_SERIAL.availableForWrite()<n) delayMicroseconds(10);}
static void mRaw(uint8_t b){mWait(1);MIDI_SERIAL.write(b);Serial.write(b);}
static void mCC(uint8_t cc, uint8_t val){val&=0x7F;if(cc<CC_CACHE_SIZE&&ccCache[cc]==val)return;mWait(3);mRaw(0xB0|MIDI_CH);mRaw(cc);mRaw(val);if(cc<CC_CACHE_SIZE)ccCache[cc]=val;}
static void mNoteOn(uint8_t n, uint8_t v){mWait(3);mRaw(0x90|MIDI_CH);mRaw(n&0x7F);mRaw(v&0x7F);}
static void mNoteOff(uint8_t n){mWait(3);mRaw(0x80|MIDI_CH);mRaw(n&0x7F);mRaw(0);}
static void mClock(){mWait(1);mRaw(0xF8);}
static void mStart(){mWait(1);mRaw(0xFA);}
static void mStop(){mWait(1);mRaw(0xFC);}
static void mAllOff(){mCC(CC_ALL_OFF,0);}

static void sendStepCCs(StepEvent *ev){mCC(pAttack(),ev->ccAttack);mCC(pDecay(),ev->ccDecay);mCC(pSustain(),ev->ccSustain);mCC(pGlide(),ev->glide);mCC(pCutoff(),ev->ccCutoff);mCC(pRes(),ev->ccEmphasis);mCC(pContour(),ev->ccContour);mCC(pMod(),ev->ccMod);mCC(pNoise(),ev->ccNoise);mCC(pDelay(),ev->ccDelay);}

#endif // DEFINITIONS_H
