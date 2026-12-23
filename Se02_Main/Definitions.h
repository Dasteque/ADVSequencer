#ifndef DEFINITIONS_H
#define DEFINITIONS_H

// =============================================================================
// SE-02 BRAIN v18 — Definitions.h
// All types, enums, structs, constants, and global state.
// Every other file includes this. Fixes all "not declared" errors.
// =============================================================================

#include <M5Cardputer.h>
#include <Preferences.h>
#include <esp_timer.h>
#include <rom/crc.h>
#include <math.h>

// ─────────────────────────────────────────────────────────────────
// ENUMS
// ─────────────────────────────────────────────────────────────────

// Order = keys 1..9, then 0
enum Engine     { ENGINE_MELODY, ENGINE_BASS, ENGINE_ML185, ENGINE_ACID, ENGINE_ELECTRO, ENGINE_TURING,
                  ENGINE_ARP, ENGINE_STABS, ENGINE_PAD, ENGINE_DRUMS, ENGINE_COUNT };
// Engine parameters on Z (the main one), X and C (the extras); the same order on the
// screen's key map. Scale always takes the next free key.
enum EngPar : uint8_t { EP_NONE, EP_SCALE, EP_BSTYLE, EP_ELSTYLE, EP_TRANGE, EP_ARPFIG, EP_ARPRATE,
                        EP_STBCOL, EP_PADSCENE, EP_PADENTRY, EP_185MODE, EP_GENRE, EP_CPLX, EP_185LEN, EP_185FX, EP_GCHAOS };
static const char* const EP_NAMES[] = {"", "SCALE", "STYLE", "STYLE", "RANGE", "FIGURE", "RATE",
                                       "COLOR", "SCENE", "ENTRY", "MODE", "GENRE", "CPLX", "LENGTH", "PROB/RAT", "CHAOS"};
static const uint8_t ENG_PARAMS[10][3] = {          // Z, X, C
    {EP_SCALE,    EP_NONE,     EP_NONE },        // MELODY
    {EP_BSTYLE,   EP_SCALE,    EP_NONE },        // BASS
    {EP_185MODE,  EP_SCALE,    EP_185FX },       // ML-185: Z RAW / SCALE / GATE, X scale, C PROB / RATCH (Shift+C length)
    {EP_SCALE,    EP_NONE,     EP_NONE },        // ACID
    {EP_ELSTYLE,  EP_SCALE,    EP_NONE },        // ELECTRO
    {EP_TRANGE,   EP_SCALE,    EP_NONE },        // TURING
    {EP_ARPFIG,   EP_ARPRATE,  EP_SCALE},        // ARP
    {EP_STBCOL,   EP_SCALE,    EP_NONE },        // STABS
    {EP_PADSCENE, EP_PADENTRY, EP_SCALE},        // PAD
    {EP_GENRE,    EP_CPLX,     EP_GCHAOS},       // DRUMS (GRIDS: X = MAP / EUCLID, C = chaos)
};
static inline bool isPolyEngine(int e){ return e == ENGINE_STABS || e == ENGINE_PAD; }
static inline bool is64Engine(int e){ return e == ENGINE_ARP || isPolyEngine(e) || e == ENGINE_DRUMS || e == ENGINE_ML185; }   // 4-bar patterns
enum Scale      { SC_MINOR, SC_DORIAN, SC_PENTA, SC_TECHNO, SC_COUNT };
enum BassGen    { BG_TECHHOUSE, BG_DEEPHOUSE, BG_TECHNO, BG_COUNT };
enum Stage      { ST_PLAY, ST_REST, ST_SLIDE, ST_SKIP };

// ─────────────────────────────────────────────────────────────────
// STRUCTS
// ─────────────────────────────────────────────────────────────────

struct Step {
    uint8_t note;
    uint8_t velocity;
    int8_t  microUs;
    uint8_t glide;
    Stage   stage;
    uint8_t gate;    // note length in clock ticks (0 = the engine's default; > 6 = held over rests)
};

struct StepEvent {
    bool trigger;
    uint8_t note, velocity, glide;
    int32_t microOffUs;
    uint8_t ccCutoff, ccEmphasis, ccContour;
    uint8_t ccAttack, ccDecay, ccSustain;
    uint8_t ccMod, ccNoise, ccDelay;
    int8_t  idx;    // pattern index of this step (for UI cursor)
    uint8_t gate;   // gate length in clock ticks (NoteOff after N ticks)
    bool    hold;   // next step slides into this one: keep note on (legato)
    uint8_t ratchet;// ML-185: 2 or 3 hits inside this 16th (0 = one)
};

struct ScaleDef { const int* iv; int len; };

struct DeviceProfile {
    const char* name;
    uint8_t ch;      // MIDI channel 1-16
    uint8_t flags;   // PF_* below
    uint8_t ccCutoff, ccRes, ccDecay, ccMod;
    uint8_t ccAttack, ccSustain, ccContour;
    uint8_t ccGlide, ccNoise, ccDelay;
    uint8_t voices;  // notes it can hold at once (chord engines voice down to this)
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

struct KeyState { char code; bool curr,prev,pressed,held,released; uint32_t holdStart; };

// ─────────────────────────────────────────────────────────────────
// CONSTANTS
// ─────────────────────────────────────────────────────────────────

#define MIDI_PIN_RX    2
#define MIDI_PIN_TX    1
#define MIDI_SERIAL    Serial1
#define MIDI_BAUD      31250
// MIDI channel comes from the active device profile (see midiCh())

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
// Modifier / special key codes as the M5Cardputer library reports them
// (value_first of its key map: Keyboard_def.h)
#ifndef KEY_LEFT_CTRL
#define KEY_LEFT_CTRL  0x80
#endif
#ifndef KEY_LEFT_SHIFT
#define KEY_LEFT_SHIFT 0x81
#endif
#ifndef KEY_FN
#define KEY_FN         0xff
#endif
#ifndef KEY_ENTER
#define KEY_ENTER      0x28
#endif
#define KEY_OPT_RAW ((char)0x00)   // Opt's code in the Cardputer key map (KEY_OPT; no other key has 0 on the first layer)
#ifndef KEY_TAB
#define KEY_TAB    0x2B   // M5Cardputer Keyboard_def.h value
#endif
#ifndef KEY_BACKSPACE
#define KEY_BACKSPACE 0x2A   // M5Cardputer Keyboard_def.h value
#endif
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

static const char* ENG_NAMES[] = {"MEL","BAS","185","ACD","ELC","TUR","ARP","STB","PAD","DRM"};
static const char* ENG_LONG[]  = {"MELODY","BASS","ML-185","ACID","ELECTRO","TURING","ARP","STABS","PAD","DRUMS"};
static const char* SC_NAMES[]  = {"min","dor","pnt","tek"};
static const char* BG_NAMES[]  = {"T.H","D.H","TEK"};
static const char* ST_CHARS[]  = {"P","R","S","K"};
static const char* NOTE_NAMES[]= {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};


// ─────────────────────────────────────────────────────────────────
// DEVICE PROFILES
// ─────────────────────────────────────────────────────────────────

// TAB cycles the target synth. Each profile = MIDI channel + which CC the
// sequencer's timbre values go to. CC_NONE = that value is not sent at all
// (so the synth keeps whatever its own patch has).
#define CC_NONE 0xFF
#define PF_CONTOUR_CENTERED 0x01   // env amount is bipolar on the synth: 64 = zero
#define PF_USB              0x02   // this synth is reached over USB-MIDI in USB mode (FM-1)
#define PF_SHRUB            0x04   // SHRUB synth voice: every engine sends its own envelope / oscillator / FX scene
#define PF_S303             0x08   // SHRUB 303 bass voice: Acid / Electro / Bass set its wave and accent
#define PF_JIANT            0x10   // JIANT FM tracks: only in JIANT mode (boot option 4), Tab skips them

static const DeviceProfile PROFILES[] = {
//   name   ch flags                cutoff res  decay mod  attack sus  contour glide noise    delay   voices
    // Roland SE-02 — official Roland MIDI Implementation Chart:
    // FLT DECAY1=52, XMOD O2FLT=16, FLT ATTACK1=47, FLT SUSTAIN1=53, CONTOUR=59,
    // GLIDE=5, NOISE=41, DLY REGEN=83
    {"SE02", 1, 0,                    74,   71,  52,   16,  47,    53,  59,     5,    41,      83,      1},
    // IK UNO Synth Pro Desktop — map from UNO Synth PRO X chart (same family):
    // FLT1 CUTOFF=28, RES=29, FLT ENV DEC=54, DRIVE=90, FLT ENV ATK=53,
    // FLT ENV SUS=55, FLT1 ENV AMT=31 (bipolar), GLIDE TIME=5.
    // Noise/delay left alone: lead patch + onboard FX stay as designed.
    {"UNO",  2, PF_CONTOUR_CENTERED,  28,   29,  54,   90,  53,    55,  31,     5,  CC_NONE, CC_NONE, 3},   // paraphonic, 3 notes
    // Roland TB-3 — official MIDI Implementation: CUTOFF=74, RESONANCE=71,
    // ENV MOD pad X=12. TB-3 has no CCs for decay/attack/sustain/glide.
    {"TB3",  3, 0,                    74,   71, CC_NONE, CC_NONE, CC_NONE, CC_NONE, 12, CC_NONE, CC_NONE, CC_NONE, 1},
    // M-VAVE FM-1 + SHRUB, synth voice — SHRUB guide, Appendix C (factory CC map):
    // CUTOFF=74, RES=71, ENV2 DECAY=82, filter DRIVE=70, ENV2 ATTACK=81,
    // ENV2 SUSTAIN=83, ENV2->cutoff depth=80, GLIDE=5. FX mixes left to the preset.
    {"SHRB", 4, PF_USB|PF_SHRUB,      74,   71,  82,   70,  81,    83,  80,     5,  CC_NONE, CC_NONE, 6},   // up to 8 notes; 6 leaves room for unison
    // SHRUB 303 BASS voice (set GLOBAL > MIDI IN > BASS CH = 5 on the FM-1):
    // BASS CUT=115, BASS RES=116, BASS DCY=118, BASS ENV=117, BASS GLD=13.
    // Overlapping notes = slide, velocity > 100 = accent (both done by the sequencer).
    {"S303", 5, PF_USB|PF_S303,              115,  116, 118, CC_NONE, CC_NONE, CC_NONE, 117,   13,  CC_NONE, CC_NONE, 1},
    // JIANT FM (JIANT mode only): track N on channel N (MENU > ROUTE CH1-6); CC102 / CC103 the
    // track's post-filter cutoff / resonance, CC104 DRIVE (JIANT 0.6.96). The rest stays the track's sound.
    {"JNT3", 3, PF_USB|PF_JIANT,     102,  103, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, 1},   // T3 lead
    {"JNT2", 2, PF_USB|PF_JIANT,     102,  103, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, CC_NONE, 1},   // T2 bass
};
#define NUM_PROFILES (int)(sizeof(PROFILES)/sizeof(PROFILES[0]))
static int activeProfile = 0;
static volatile int8_t profilePending = -1;   // set by TAB, applied by the MIDI task
static bool grooveMode = false;                     // boot option 3: SHRUB groovebox (Groove.h)
static bool jiantMode = false;                      // boot option 4: JIANT FM, six tracks (Groove.h + Jiant.h; grooveMode is on too)
// Settings > MIDI: the synth and drum channels. 0 = ORIGINAL (the profile's channel; SHRUB's drums 10),
// 1..16 = that channel. Only for the single engines: the groovebox and JIANT keep their fixed channels.
static uint8_t chSyn = 0, chDrm = 0;
static volatile int8_t chReqSyn = -1, chReqDrm = -1;   // asked by the menu, applied in the MIDI task (notes off first)
static inline uint8_t synChNum(){ return (!grooveMode && chSyn) ? chSyn : PROFILES[activeProfile].ch; }
static inline uint8_t midiCh(){ return (uint8_t)((synChNum()-1)&0x0F); }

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
// PRNG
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

// Fold a note into [lo,hi] by octaves (keeps pitch class, unlike constrain)
static inline int foldNote(int n, int lo, int hi) {
    while (n > hi) n -= 12;
    while (n < lo) n += 12;
    return n;
}

static bool euclidHit(int s, int h, int l) {
    if (l <= 0 || h <= 0) return false;
    if (h >= l) return true;
    return ((s * h) % l) < h;
}

// ─────────────────────────────────────────────────────────────────
// INPUT SYSTEM
// ─────────────────────────────────────────────────────────────────

struct InputSys {
    KeyState k[48]; int n;
    bool modShift, modCtrl, modFn;
    uint32_t rUp,rDn,rLt,rRt,rBU,rBD,rOU,rOD;
    void init() {
        n=0; modShift=modCtrl=modFn=false; memset(k,0,sizeof(k));
        rUp=rDn=rLt=rRt=rBU=rBD=rOU=rOD=0;
        char t[]={' ','v','b','f','c','z','x','e','m','r','o',
                  '1','2','3','4','5','6','7','8','9','0',
                  BTN_UP,BTN_DOWN,BTN_LEFT,BTN_RIGHT,'[',']','-','=',
                  (char)KEY_TAB,(char)KEY_ENTER,'a','s','d','l',KEY_OPT_RAW,'p','i','`',(char)KEY_BACKSPACE};
        n=sizeof(t);
        for(int i=0;i<n&&i<48;i++) k[i].code=t[i];
    }
    // Reads the PHYSICAL keys (the key map's first layer). isKeyPressed('1') fails
    // while Shift/Ctrl are held, because the library then reports '!' (second layer):
    // that is why Shift/Ctrl+1..8 never saved or loaded before.
    void scan(uint32_t now) {
        bool down[256]; memset(down,0,sizeof(down));
        for(const auto &kp : M5Cardputer.Keyboard.keyList())
            down[(uint8_t)M5Cardputer.Keyboard.getKeyValue(kp).value_first]=true;
        modShift=down[(uint8_t)KEY_LEFT_SHIFT];
        modCtrl =down[(uint8_t)KEY_LEFT_CTRL];
        modFn   =down[(uint8_t)KEY_FN];
        for(int i=0;i<n;i++){
            k[i].prev=k[i].curr;
            k[i].curr=down[(uint8_t)k[i].code];
            k[i].pressed=k[i].curr&&!k[i].prev;
            k[i].held=k[i].curr;
            k[i].released=!k[i].curr&&k[i].prev;
            if(k[i].pressed) k[i].holdStart=now;
        }
    }
    bool anyPressed() const { for(int i=0;i<n;i++) if(k[i].pressed) return true; return false; }
    bool pressed(char c) const {
        for(int i=0;i<n;i++) if(k[i].code==c) return k[i].pressed;
        return false;
    }
    bool released(char c) const {
        for(int i=0;i<n;i++) if(k[i].code==c) return k[i].released;
        return false;
    }
    uint32_t heldFor(char c, uint32_t now) const {       // ms the key has been down, 0 = up
        for(int i=0;i<n;i++) if(k[i].code==c) return k[i].curr ? now-k[i].holdStart : 0;
        return 0;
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
// ML-185 output mode (Z): the pattern is always written RAW (chromatic, root + 0..24);
// SCALE moves every note to the nearest note of the scale, GATE lets through only the
// notes already in it and cuts the rest (a rest). Switching never rewrites the pattern.
enum { M185_RAW, M185_SCALE, M185_GATE, M185_N };
static uint8_t ml185Mode = M185_SCALE;
static const char* const M185_NAMES[M185_N] = {"RAW", "SCALE", "GATE"};
static int     rootNote   = 36;
static int     energy     = 20;
static int     rawEnergy  = 20;
static volatile uint16_t energyHand = 0;   // counts energy moves by hand (Up / Down, tilt): manual mode sends the cutoff only for these
static uint8_t elStyle    = 0;      // Electro: DREX / ROBO / BRKS

static volatile bool trigFresh=false, trigFlux=false, trigPhaseReset=false, trigRegen=false;
static uint8_t ccCache[CC_CACHE_SIZE];
static volatile int currentBpm=124, internalBpm=124, globalStep=0;
static volatile int8_t uiStepIdx=-1;   // pattern index of the step that last sounded
static int8_t   loadArm=-1;            // Ctrl+1..8 armed this slot: Enter loads it
static uint32_t loadArmT=0;
static int8_t   lastSaved=-1;          // for the SAVED n message
static volatile bool isPlaying=false, isMuteAll=false, isMuteCC=true;   // boots in MANUAL: no automation until I (or Fn+M) turns it on
static volatile int16_t latencyComp=0;

static portMUX_TYPE timerMux=portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t midiTask=NULL;
// Pattern edits (V / F / Z / E / undo / transpose) run on the MIDI task while playing and on
// loop() while stopped; this mutex keeps the two from overlapping at the moment of Start/Stop.
static SemaphoreHandle_t patMx=NULL;
static inline void patLock(){ if(patMx) xSemaphoreTake(patMx, portMAX_DELAY); }
static inline void patUnlock(){ if(patMx) xSemaphoreGive(patMx); }
static hw_timer_t *hwTimer=NULL;
static volatile int tickCtr=0;
static volatile bool stepPending=false, allowClock=false, startPending=false, stopPending=false;
// ── Loop recording into another sequencer: Start on a 4-bar boundary, Stop after N bars ──
static volatile uint8_t recArm=0;      // bars of an armed take (waits for the next 4-bar line), 0 = none
static volatile bool    recActive=false, recDone=false;
static volatile int16_t recLeft=0;     // steps still to play in the take
static volatile uint8_t recBars=0;
static volatile uint32_t nextStepUs=0;
static volatile bool useLatComp=false;

static StepEvent nextEvent;
static Preferences prefs;
static volatile bool saveFlash=false;
// Live-safe slots: saves while playing stay in RAM until Stop (a flash write stalls both cores),
// loads while playing wait for the next 4-bar line and are applied by the MIDI task.
static volatile uint8_t slotDirty=0;          // bit per slot: saved in RAM, not yet in flash
static volatile int8_t  loadQueued=-1;        // slot waiting for the phrase line
static volatile bool    loadApplying=false;
static volatile int8_t  loadDoneSlot=-1;      // set by the task, shown by the UI
static volatile int8_t  rootShiftReq=0;       // root/octave moves requested while playing
static volatile bool    rootLimit=false;
// Battery (ADC on G10, read every 5 s in loop): smoothed millivolts and an estimated percentage
static int16_t batMv=0;
// Settings > Energy saving: the screen dims after DIM_MS (0 = never) to DIM_TO; any key wakes it
static const uint32_t DIM_MS[5] = {10000, 30000, 60000, 120000, 0};
static const char* const DIM_NAMES[5] = {"10 S", "30 S", "1 MIN", "2 MIN", "NEVER"};
static const uint8_t DIM_TO[3] = {0, 12, 40};
static const char* const DIMTO_NAMES[3] = {"DARK", "5%", "15%"};
static uint8_t dimIdx = 1, dimToIdx = 1;
// The battery's trend: one reading a minute, the last 16 (Settings > Energy saving)
static int8_t batMin[16]; static uint8_t batMinN = 0, batMinP = 0;
// Settings (BtnGO): a root list and its pages; the manual (Esc): one page per engine or window
enum SetPage { SP_ROOT, SP_BT, SP_MIDI, SP_POWER, SP_MAP };
static bool setMenu = false; static uint8_t setPage = SP_ROOT; static int setSel = 0;
static bool manOpen = false; static int manTop = 0;
// REC (R): the Cardputer follows the recorder. Short R stops everything and waits for the
// recorder's MIDI clock + Start; with COUNT-IN it lets one bar (96 clocks) go by first, then plays
// REC_LEN bars, step for clock, and stops after the last step. Hold R: the REC window.
enum { XR_OFF, XR_WAIT, XR_RUN };
static volatile uint8_t xRec = XR_OFF;
static volatile int xIdx = -1;                       // clocks since Start (0 = the first one)
static const uint8_t REC_LEN[3] = {16, 32, 64};
static uint8_t recLenIdx = 0, recCountIn = 1, recEndStop = 0;
static volatile bool xRecReq = false, xCancelReq = false; static volatile uint8_t xDone = 0;   // 1 done, 2 stopped by the recorder
static bool recMenu = false; static int recSel = 0;
// Realtime bytes from Bluetooth (its notify callback) to the MIDI task: one writer, one reader
static volatile uint8_t xinBuf[64]; static volatile uint8_t xinH = 0, xinT = 0;
static inline void xinPush(uint8_t b){ uint8_t n = (uint8_t)((xinH + 1) & 63); if(n == xinT) return; xinBuf[xinH] = b; xinH = n; }
static inline int xCountTicks(){ return recCountIn ? 96 : 0; }
static int8_t  batPct=-1;                     // -1 = no reading yet
static volatile uint32_t saveTime=0;
static M5Canvas sprite(&M5Cardputer.Display);
static uint32_t flashTime=0;
static char flashMsg[14]="";
static uint16_t flashColor=C_WHT;
static int uiPB=-1,uiPS=-1,uiPE=-1,uiPR=-1,uiPL=999,uiMode=-1,uiProf=-1;


// ─────────────────────────────────────────────────────────────────
// MIDI LOW-LEVEL
// ─────────────────────────────────────────────────────────────────

// Two buses: DIN (Serial1, 31250 baud) and USB-MIDI (UsbMidi.h, chosen in the boot menu).
// In USB mode the profiles flagged PF_USB (the FM-1 / SHRUB) and the drums go to USB,
// everything else stays on DIN; clock / start / stop go to both.
#define BUS_DIN 1
#define BUS_USB 2
#define BUS_BLE 4
enum OutMode : uint8_t { OUT_DIN = 0, OUT_USB = 1 };
static volatile uint8_t outMode = OUT_DIN;
// GO menu settings (se02cfg: "led", "bri"), written when stopped
static constexpr int BRI_N = 5; static const uint8_t BRI[BRI_N] = {40, 80, 128, 190, 255};   // display backlight levels
// LED: OFF / ON. On Cardputer-ADV the LED's power comes from GPIO38, the backlight's PWM
// pin (256 Hz): under 100 % the LED loses power on every PWM low and forgets its colour.
// A faster PWM (40 kHz, v22) kills the backlight driver below 100 %, so with LED ON the
// screen goes to full while the LED has something to show, and back afterwards.
enum { LED_OFF, LED_ON, LED_MODES };
static uint8_t ledMode = LED_ON; static int briLvl = 2; static bool cfgDirty = false;
static bool ledShowing = false;     // the LED has something to show (tilt, Bluetooth, test flash)
static uint32_t ledTestUntil = 0;   // a short white LED flash: at power-on and when LED is switched on, to show it works
// SHRUB preset window (P): the preset chosen (Program Change 0..127 = SHRUB 001..128),
// sent by the MIDI task when pcPending >= 0. Kept in se02cfg "pst".
static int shrubPreset = 0;
static volatile int16_t pcPending = -1;
struct GridsSave { uint8_t x, y, chaos, euclid, len[3]; };   // GRIDS' map point in a slot (its own key, gd_n)
static bool tiltOn = false;                          // Opt: tilt sets energy (Cardputer-ADV IMU)
static volatile bool lfoSync = false;               // SHRUB LFO1 in BPM (sync) mode: Fn+L, kept in flash
static void (*usbOut)(uint8_t, uint8_t, uint8_t, uint8_t) = nullptr;   // set when USB mode starts
static void (*bleOut)(uint8_t, uint8_t, uint8_t, uint8_t) = nullptr;   // set when Bluetooth MIDI starts (BleMidi.h)
static volatile bool bleLink = false;     // a BLE-MIDI device is connected and ready
static volatile uint8_t bleRoute = 0;     // 0: FM-1 traffic goes to BLE instead of USB/DIN, 1: to BLE as well

static inline void mWait(int n){while(MIDI_SERIAL.availableForWrite()<n) delayMicroseconds(10);}

// DIN with running status: a channel message repeats no status byte while the
// status stays the same (a CC run: 2 bytes each instead of 3). Real-time bytes
// (F8 clock, FA start, FC stop) don't break running status (MIDI 1.0 spec);
// system messages do. dinRSReset() forces a fresh status byte (start, every 4 bars).
static uint8_t dinRS = 0;
static inline void dinRSReset(){ dinRS = 0; }
static inline void dinSend(uint8_t st, uint8_t d1, uint8_t d2, uint8_t n){
    if(st >= 0xF8){ mWait(1); MIDI_SERIAL.write(st); return; }        // real-time: one byte, RS untouched
    bool skip = (st < 0xF0) && (st == dinRS);
    if(st >= 0xF0) dinRS = 0; else dinRS = st;
    mWait(skip ? n - 1 : n);
    if(!skip) MIDI_SERIAL.write(st);
    if(n>1) MIDI_SERIAL.write(d1 & 0x7F);
    if(n>2) MIDI_SERIAL.write(d2 & 0x7F);
}
// Bytes still waiting in the UART FIFO (no TX ring buffer: 128-byte FIFO) -> their wire time
#define DIN_FIFO 128
#define DIN_BYTE_US 320                                   // 10 bits at 31250 baud
static inline uint32_t dinQueuedUs(){ int q = DIN_FIFO - MIDI_SERIAL.availableForWrite(); return q > 0 ? (uint32_t)q * DIN_BYTE_US : 0; }

// Clock jitter meter (MIDI task), shown on the Fn screen: deviation of each F8's
// moment on the wire from the ideal tick, and how late each NoteOn leaves after
// its clock tick. Published every 2 s (max and mean, microseconds).
static volatile uint32_t jitMaxUs = 0, jitAvgUs = 0, noteLagMaxUs = 0;
// USB first: it is not slowed down by the DIN UART
static inline void midiSend(uint8_t bus, uint8_t st, uint8_t d1, uint8_t d2, uint8_t n){
    if((bus & BUS_USB) && usbOut) usbOut(st, d1 & 0x7F, d2 & 0x7F, n);
    if((bus & BUS_BLE) && bleOut) bleOut(st, d1 & 0x7F, d2 & 0x7F, n);
    if(bus & BUS_DIN) dinSend(st, d1, d2, n);
}
// Where the FM-1's traffic goes (SHRUB profiles, drums, the groovebox, clock): USB in USB mode,
// DIN otherwise; with a Bluetooth MIDI device connected, to it instead (or as well: bleRoute 1)
static inline uint8_t fm1Bus(){
    uint8_t b = (outMode == OUT_USB) ? BUS_USB : BUS_DIN;
    if(bleLink) b = bleRoute ? (uint8_t)(b | BUS_BLE) : (uint8_t)BUS_BLE;
    return b;
}
static inline uint8_t synthBus(){
    if(PROFILES[activeProfile].flags & PF_USB) return fm1Bus();
    return BUS_DIN;
}
static inline uint8_t clockBus(){ return (uint8_t)(BUS_DIN | fm1Bus()); }
static inline uint8_t drumBus() { return fm1Bus(); }

static void mCC(uint8_t cc, uint8_t val){if(cc>=CC_CACHE_SIZE)return; /* CC_NONE */ val&=0x7F;if(ccCache[cc]==val)return;midiSend(synthBus(),0xB0|midiCh(),cc,val,3);ccCache[cc]=val;}
static void mNoteOn(uint8_t n, uint8_t v){midiSend(synthBus(),0x90|midiCh(),n,v,3);}
static void mNoteOff(uint8_t n){midiSend(synthBus(),0x80|midiCh(),n,0,3);}
static void mClock(){midiSend(clockBus(),0xF8,0,0,1);}
static void mStart(){midiSend(clockBus(),0xFA,0,0,1);}
static void mStop(){midiSend(clockBus(),0xFC,0,0,1);}
static void mAllOff(){mCC(CC_ALL_OFF,0);}

// (step CCs are sent by the look-ahead queue in Se02_Main.ino: ccQueueLoad / ccQueueRun)

#endif // DEFINITIONS_H
