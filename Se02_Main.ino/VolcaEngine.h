#ifndef VOLCAENGINE_H
#define VOLCAENGINE_H

// =============================================================================
// VolcaEngine.h — Volca Kick Commander v1.0
// Faithful port of standalone legacy .ino into namespace Volca {}
//
// Activated by pressing '5' → engine == ENGINE_VOLCA
// Shares Serial1 MIDI with SE-02 — all writes gated by volcaIsActive()
// Uses hardware Timer 1 (SE-02 uses Timer 0)
// Uses global `sprite` canvas for display (same 240×135)
// Own input debounce via lastKeyTime (does NOT use SE-02 InputSys)
// Own NVS namespace "kickcmd" (does NOT collide with "se02v9")
//
// Public API:
//   Volca::init()         — call once from setup()
//   Volca::handleInput()  — call from loop() when engine == ENGINE_VOLCA
//   Volca::stop()         — call when switching AWAY from Volca
// =============================================================================

#include "Definitions.h"

// ── MIDI gate: only write to Serial1 when Volca is the active engine ──
// engine is volatile Engine in Definitions.h — safe to read from ISR/task
static inline bool volcaIsActive() { return (engine == ENGINE_VOLCA); }

namespace Volca {

// ─────────────────────────────────────────────────────────────────
// CONSTANTS (prefixed or scoped to avoid collisions)
// ─────────────────────────────────────────────────────────────────

static const uint8_t V_MIDI_CH = 9;  // Volca Kick = channel 10 (0-indexed 9)

#define V_CC_PULSE_COLOUR  40
#define V_CC_PULSE_LEVEL   41
#define V_CC_AMP_ATTACK    42
#define V_CC_AMP_DECAY     43
#define V_CC_DRIVE         44
#define V_CC_TONE          45
#define V_CC_RESO_PITCH    46
#define V_CC_RESO_BEND     47
#define V_CC_RESO_TIME     48
#define V_CC_ACCENT        49

#define V_PPQN            24
#define V_TICKS_PER_16TH  6
#define V_WATCHDOG_TIMEOUT_MS 1000
#define V_UART_MIN_FREE   8
#define V_LATENCY_STEP    10
#define V_LATENCY_MAX     999
#define V_LATENCY_MIN    -999

// Legacy uses HEADER_H=18 (SE-02 HDR_H=20) — keep original value
#define V_HEADER_H 18
// VIZ_H=38 matches SE-02, use as-is from Definitions.h

// ─────────────────────────────────────────────────────────────────
// SIN LUT (legacy, kept for potential future use)
// ─────────────────────────────────────────────────────────────────

static const uint8_t sin_lut[256] PROGMEM = {
    128,131,134,137,140,143,146,149,152,155,158,162,165,167,170,173,
    176,179,182,185,188,190,193,196,198,201,203,206,208,211,213,215,
    218,220,222,224,226,228,230,232,234,235,237,238,240,241,243,244,
    245,246,248,249,250,250,251,252,253,253,254,254,254,255,255,255,
    255,255,255,255,254,254,254,253,253,252,251,250,250,249,248,246,
    245,244,243,241,240,238,237,235,234,232,230,228,226,224,222,220,
    218,215,213,211,208,206,203,201,198,196,193,190,188,185,182,179,
    176,173,170,167,165,162,158,155,152,149,146,143,140,137,134,131,
    128,124,121,118,115,112,109,106,103,100,97,93,90,88,85,82,
    79,76,73,70,67,65,62,59,57,54,52,49,47,44,42,40,
    37,35,33,31,29,27,25,23,21,20,18,17,15,14,12,11,
    10,9,7,6,5,5,4,3,2,2,1,1,1,0,0,0,
    0,0,0,0,1,1,1,2,2,3,4,5,5,6,7,9,
    10,11,12,14,15,17,18,20,21,23,25,27,29,31,33,35,
    37,40,42,44,47,49,52,54,57,59,62,65,67,70,73,76,
    79,82,85,88,90,93,97,100,103,106,109,112,115,118,121,124
};

// ─────────────────────────────────────────────────────────────────
// PATTERN DATA (48 preset rhythms)
// ─────────────────────────────────────────────────────────────────

static const uint32_t patterns[48] PROGMEM = {
    0x88888888, 0x8888A8A8, 0x88A888A8, 0xA8A8A8A8,
    0x88888A88, 0x8A888A88, 0xA888A888, 0x88A88AA8,
    0xA8A88A88, 0xAAA8AAA8, 0xA8AAA8AA, 0xAAAAAAAA,
    0x88888880, 0x88A88A80, 0xA8A8A8A0, 0xAAAAAAA0,

    0x92449244, 0xA4A24A42, 0x92929292, 0xA924A924,
    0x96969696, 0xAA55AA55, 0x96A596A5, 0xDB6DB6DB,
    0xA55AA55A, 0xCACACACA, 0xB6B6B6B6, 0xDB6D96B4,
    0xA9A9A9A9, 0xD6D6D6D6, 0xB4D2B4D2, 0xEDB6EDB6,

    0x82082082, 0x92042092, 0xA4208420, 0xB2490249,
    0x88208820, 0xA4A0A4A0, 0xC930C930, 0xDB24DB24,
    0x92489248, 0xA5A2A5A2, 0xCA4ACA4A, 0xD96CD96C,
    0xB292B292, 0xE4A6E4A6, 0xCB4ECB4E, 0xF6DEF6DE
};

static const int scaleNotes[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const char* noteNames[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

// ─────────────────────────────────────────────────────────────────
// ENUMS & STRUCTS (all Volca-local)
// ─────────────────────────────────────────────────────────────────

enum ClockMode { CLOCK_MASTER, CLOCK_SLAVE };
enum ParamSelect { PARAM_DENSITY, PARAM_PROB, PARAM_DRIVE, PARAM_DECAY };
enum SoundMode { SOUND_WARM, SOUND_BALANCED, SOUND_PUNCHY, SOUND_NATURAL };

struct KickParams {
    uint8_t dMin;
    uint8_t dMax;
    uint8_t prob;
    uint8_t density;
} __attribute__((packed));

struct StepInfo {
    uint8_t flags;
    uint8_t velocity;
    uint8_t bend;
    uint8_t plock_drive;
} __attribute__((packed, aligned(4)));

struct SavedPattern {
    KickParams params;
    StepInfo steps[32];
    int8_t swing;
    uint8_t scale;
    uint8_t octave;
    int16_t latency;
    uint8_t soundMode;
    uint32_t crc32;
} __attribute__((packed));

#define VSTEP_IS_ACTIVE(s) ((s).flags & 0x01)
#define VSTEP_IS_ACCENT(s) ((s).flags & 0x02)
#define VSTEP_IS_PLOCK(s)  ((s).flags & 0x04)
#define VSTEP_SET_ACTIVE(s) ((s).flags |= 0x01)
#define VSTEP_SET_ACCENT(s) ((s).flags |= 0x02)
#define VSTEP_SET_PLOCK(s)  ((s).flags |= 0x04)

struct PreCalcStep {
    bool trigger;
    uint8_t note;
    uint8_t velocity;
    bool isAccent;
    uint8_t ccDrive;
    uint8_t ccDecay;
    uint8_t ccTone;
    uint8_t ccResoBend;
    uint8_t ccResoTime;
    uint8_t ccAttack;
    uint8_t ccAccent;
    bool sendCC;
};

// ─────────────────────────────────────────────────────────────────
// RNG (Volca-local, no collision with SE-02 Rng)
// ─────────────────────────────────────────────────────────────────

class XorShift {
    uint32_t state = 0xCAFEBABE;
public:
    void seed(uint32_t s) { state = s ? s : 0xDEADBEEF; }
    uint32_t next() { uint32_t x=state; x^=x<<13; x^=x>>17; x^=x<<5; state=x; return x; }
    uint8_t percent() { return (uint8_t)(next() % 100); }
};

// ─────────────────────────────────────────────────────────────────
// ENGINE STATE (renamed from legacy 'engine' to avoid collision
// with the global Engine enum 'engine' in Definitions.h)
// ─────────────────────────────────────────────────────────────────

struct EngineState {
    KickParams params;
    int last_drive = -1;
    int last_decay = -1;
    int last_tone = -1;
    int last_reso_bend = -1;
    int last_reso_time = -1;
    int last_attack = -1;
    int last_accent = -1;
    uint8_t last_note = 255;

    void sendCC(uint8_t cc, uint8_t val, int &last) {
        if (val != last && volcaIsActive()) {
            while (MIDI_SERIAL.availableForWrite() < 3) delayMicroseconds(10);
            MIDI_SERIAL.write(0xB0 | V_MIDI_CH);
            MIDI_SERIAL.write(cc);
            MIDI_SERIAL.write(val);
            last = val;
        }
    }

    void resetCC() {
        last_drive = last_decay = last_tone = -1;
        last_reso_bend = last_reso_time = -1;
        last_attack = last_accent = -1;
    }
};

// ─────────────────────────────────────────────────────────────────
// ALL VOLCA STATE (inside namespace — zero collisions)
// ─────────────────────────────────────────────────────────────────

static XorShift vrng;
static EngineState veng;

static portMUX_TYPE vmux      = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE vtimerMux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE vslaveMux = portMUX_INITIALIZER_UNLOCKED;

static QueueHandle_t paramQueue;
static QueueHandle_t patternQueue;
static TaskHandle_t  midiTaskHandle = NULL;

// Volca reuses the global `sprite` canvas from Definitions.h
// No separate spriteMain needed — same 240×135 display

static KickParams uiParams = {60, 60, 100, 4};
static StepInfo   nextPattern[32];
static StepInfo   activePattern[32];

static volatile int  currentBpm = 126;
static volatile int  internalBpm = 126;
static volatile int  scaleIndex = 0;
static volatile int  currentOctave = 3;
static volatile int  scaleIndex_atomic = 0;
static volatile int  currentOctave_atomic = 3;

static volatile int  globalStep = 0;
static volatile bool isPlaying = false;
static volatile bool isEuclidean = false;
static volatile bool isMuteAuto = false;
static volatile bool isMuteAll = false;

static volatile ClockMode clockMode = CLOCK_MASTER;
static volatile unsigned long lastMidiClockTime = 0;
static volatile int64_t expectedClockInterval = 0;
static volatile int  clockTickCounter = 0;
static volatile bool clockTickPending = false;

static volatile bool startPending = false;
static volatile bool stopPending = false;
static volatile bool allowClockFire = false;
static volatile bool paramsAckFlag = true;
static volatile bool patternAckFlag = true;

static PreCalcStep nextStepData;
static hw_timer_t *hardwareTimer = NULL;

static ParamSelect selectedParam = PARAM_DENSITY;
static SoundMode   soundMode = SOUND_BALANCED;
static int8_t      swingAmount = 0;
static volatile bool saveIndicator = false;
static volatile unsigned long saveIndicatorTime = 0;

// UI dirty tracking
static int      lBpm = -1, lStep = -1, lOctave = -1, lScale = -1;
static char     cachedNoteStr[8] = "C3";
static KickParams lParams = {0, 0, 0, 0};
static int      lSelectedParam = -1;
static int      lLatency = 999;
static int      lSoundMode = -1;

static volatile int16_t  latencyCompensation = 0;
static volatile uint32_t nextStepMicros = 0;
static volatile bool     useCompensation = false;

// Legacy input debounce (NOT using SE-02 InputSys)
static uint32_t lastKeyTime = 0;

// ─────────────────────────────────────────────────────────────────
// PATTERN GENERATION
// ─────────────────────────────────────────────────────────────────

static void generatePattern(int density) {
    density = constrain(density, 0, 47);
    uint32_t pat = pgm_read_dword(&patterns[density]);

    for (int i = 0; i < 32; i++) {
        bool act = (pat >> (31 - i)) & 1;
        nextPattern[i].flags = 0;

        if (act) {
            VSTEP_SET_ACTIVE(nextPattern[i]);
            if (i % 8 == 0 || (density >= 16 && i % 4 == 2)) {
                VSTEP_SET_ACCENT(nextPattern[i]);
            }
        }

        nextPattern[i].velocity = act ? 100 : 0;
        nextPattern[i].bend = 64;
        nextPattern[i].plock_drive = 0;
    }
}

static void loadPresetPattern(int density) {
    generatePattern(density);
    xQueueOverwrite(patternQueue, nextPattern);
    asm volatile("" ::: "memory");
    patternAckFlag = false;
}

static void commitParams() {
    uiParams.prob    = constrain(uiParams.prob,    0, 100);
    uiParams.dMin    = constrain(uiParams.dMin,    0, 127);
    uiParams.dMax    = constrain(uiParams.dMax,    0, 127);
    uiParams.density = constrain(uiParams.density, 0, 47);

    xQueueOverwrite(paramQueue, &uiParams);
    asm volatile("" ::: "memory");
    paramsAckFlag = false;
}

// ─────────────────────────────────────────────────────────────────
// SAVE / LOAD (NVS namespace "kickcmd" — no collision with SE-02)
// ─────────────────────────────────────────────────────────────────

static void saveToFlash(int slot) {
    SavedPattern sp;
    sp.params    = uiParams;
    sp.swing     = swingAmount;
    sp.scale     = scaleIndex;
    sp.octave    = currentOctave;
    sp.latency   = latencyCompensation;
    sp.soundMode = (uint8_t)soundMode;
    memcpy(sp.steps, nextPattern, sizeof(nextPattern));
    sp.crc32 = crc32_le(0, (uint8_t*)&sp, sizeof(sp) - 4);

    char key[16];
    snprintf(key, sizeof(key), "pat_%d", slot);

    Preferences p;
    p.begin("kickcmd", false);
    p.putBytes(key, &sp, sizeof(SavedPattern));
    p.end();

    saveIndicator = true;
    saveIndicatorTime = millis();
}

static void loadFromFlash(int slot) {
    char key[16];
    snprintf(key, sizeof(key), "pat_%d", slot);

    Preferences p;
    p.begin("kickcmd", true);

    if (p.isKey(key)) {
        SavedPattern sp;
        size_t len = p.getBytes(key, &sp, sizeof(SavedPattern));

        if (len == sizeof(SavedPattern)) {
            if (crc32_le(0, (uint8_t*)&sp, sizeof(sp) - 4) == sp.crc32) {
                uiParams = sp.params;
                swingAmount = sp.swing;
                scaleIndex = sp.scale;
                currentOctave = sp.octave;
                latencyCompensation = sp.latency;
                soundMode = (SoundMode)sp.soundMode;

                portENTER_CRITICAL_SAFE(&vmux);
                scaleIndex_atomic = sp.scale;
                currentOctave_atomic = sp.octave;
                portEXIT_CRITICAL_SAFE(&vmux);

                memcpy(nextPattern, sp.steps, sizeof(nextPattern));

                xQueueOverwrite(paramQueue, &uiParams);
                xQueueOverwrite(patternQueue, nextPattern);
                asm volatile("" ::: "memory");
                paramsAckFlag = false;
                patternAckFlag = false;

                saveIndicator = true;
                saveIndicatorTime = millis();
            }
        }
    }

    p.end();
}

// ─────────────────────────────────────────────────────────────────
// EUCLIDEAN
// ─────────────────────────────────────────────────────────────────

static bool euclideanStep(int step, int pulses, int steps) {
    if (pulses == 0) return false;
    if (pulses >= steps) return true;
    return ((step * pulses) % steps) < pulses;
}

// ─────────────────────────────────────────────────────────────────
// STEP PREPARATION (called from MIDI task context)
// ─────────────────────────────────────────────────────────────────

static void prepareNextStep(int stepIndex, int bpm) {
    PreCalcStep pc = {};
    StepInfo step = activePattern[stepIndex];

    int eucDensity = map(veng.params.density, 0, 47, 0, 32);
    bool isTrigger = isEuclidean ?
                     euclideanStep(stepIndex, eucDensity, 32) :
                     VSTEP_IS_ACTIVE(step);

    if (isTrigger && stepIndex != 0 && vrng.percent() >= veng.params.prob)
        isTrigger = false;

    pc.trigger = isTrigger;

    if (isTrigger) {
        pc.isAccent = VSTEP_IS_ACCENT(step);

        int32_t base_drive = VSTEP_IS_PLOCK(step) ?
                             step.plock_drive :
                             veng.params.dMax;

        int32_t drive_boost = 0, decay_boost = 0;
        int32_t tone_base = 0, bend_base = 0, time_base = 0, attack_base = 0;

        switch (soundMode) {
            case SOUND_WARM:
                drive_boost = pc.isAccent ? 10 : 0;
                decay_boost = pc.isAccent ? 8 : -12;
                tone_base = 35; bend_base = 65; time_base = 35; attack_base = 12;
                break;
            case SOUND_BALANCED:
                drive_boost = pc.isAccent ? 15 : 0;
                decay_boost = pc.isAccent ? 5 : -10;
                tone_base = 50; bend_base = 65; time_base = 40; attack_base = 15;
                break;
            case SOUND_PUNCHY:
                drive_boost = pc.isAccent ? 20 : 0;
                decay_boost = pc.isAccent ? 3 : -8;
                tone_base = 70; bend_base = 75; time_base = 30; attack_base = 25;
                break;
            case SOUND_NATURAL:
                drive_boost = pc.isAccent ? 12 : 0;
                decay_boost = pc.isAccent ? 6 : -10;
                tone_base = 45; bend_base = 60; time_base = 38; attack_base = 12;
                break;
        }

        int32_t final_drive = base_drive + drive_boost;
        pc.ccDrive = constrain(final_drive, 0, 127);

        int32_t decay_offset = decay_boost;
        if (bpm > 130) decay_offset -= 10;
        int32_t drive_reduction = (pc.ccDrive * 60) / 100;
        decay_offset -= drive_reduction;
        pc.ccDecay = constrain((int32_t)veng.params.dMin + decay_offset, 10, 127);

        int32_t final_tone = tone_base;
        if (pc.ccDrive > 80) final_tone -= 10;
        if (veng.params.density > 32) final_tone += 5;
        pc.ccTone = constrain(final_tone, 0, 127);

        int32_t final_bend = bend_base;
        if (veng.params.density > 24) final_bend -= (veng.params.density - 24) * 2;
        pc.ccResoBend = constrain(final_bend, 0, 127);

        int32_t final_time = time_base;
        if (bpm > 130) final_time -= 15;
        else if (bpm < 100) final_time += 10;
        if (veng.params.density > 32) final_time -= 10;
        pc.ccResoTime = constrain(final_time, 10, 127);

        int32_t final_attack = attack_base;
        if (bpm > 140) final_attack += 15;
        if (veng.params.density > 32) final_attack += 10;
        pc.ccAttack = constrain(final_attack, 0, 127);

        pc.ccAccent = pc.isAccent ? 127 : 0;

        int note = scaleNotes[scaleIndex_atomic] + (currentOctave_atomic * 12);
        pc.note = constrain(note, 0, 127);
        pc.velocity = step.velocity;
        pc.sendCC = !isMuteAuto && !isMuteAll;
    }

    portENTER_CRITICAL_SAFE(&vtimerMux);
    nextStepData = pc;
    portEXIT_CRITICAL_SAFE(&vtimerMux);
}

// ─────────────────────────────────────────────────────────────────
// TIMER ISR — Uses hardware Timer 1 (SE-02 uses Timer 0)
// ─────────────────────────────────────────────────────────────────

static void IRAM_ATTR onClockTimer() {
    portENTER_CRITICAL_ISR(&vtimerMux);

    // Gate: Volca ISR does NOTHING when SE-02 owns the MIDI bus
    if (engine != ENGINE_VOLCA) {
        portEXIT_CRITICAL_ISR(&vtimerMux);
        return;
    }

    if (allowClockFire && clockMode == CLOCK_MASTER && isPlaying) {
        BaseType_t w = pdFALSE;
        vTaskNotifyGiveIndexedFromISR(midiTaskHandle, 0, &w);

        clockTickCounter++;
        if (clockTickCounter >= V_TICKS_PER_16TH) {
            if (latencyCompensation != 0) {
                nextStepMicros = micros() + latencyCompensation;
                useCompensation = true;
            } else {
                useCompensation = false;
            }
            clockTickPending = true;
            clockTickCounter = 0;
        }

        if (w) portYIELD_FROM_ISR();
    }

    portEXIT_CRITICAL_ISR(&vtimerMux);
}

// ─────────────────────────────────────────────────────────────────
// CLOCK TIMER MANAGEMENT
// ─────────────────────────────────────────────────────────────────

static void initClockTimer(int bpm) {
    if (hardwareTimer) { timerEnd(hardwareTimer); hardwareTimer = NULL; }

    uint64_t interval = (60000000ULL * 1000) / ((uint64_t)bpm * V_PPQN) / 1000;

    portENTER_CRITICAL_SAFE(&vtimerMux);
    expectedClockInterval = interval;
    portEXIT_CRITICAL_SAFE(&vtimerMux);

    hardwareTimer = timerBegin(1, 80, true);  // Timer 1 (SE-02 uses Timer 0)
    timerAttachInterrupt(hardwareTimer, &onClockTimer, true);
    timerAlarmWrite(hardwareTimer, interval, true);
}

static void startClockTimer() {
    if (!hardwareTimer) return;
    portENTER_CRITICAL_SAFE(&vtimerMux);
    clockTickCounter = 0;
    clockTickPending = false;
    portEXIT_CRITICAL_SAFE(&vtimerMux);
    timerAlarmEnable(hardwareTimer);
}

static void stopClockTimer() {
    if (hardwareTimer) timerAlarmDisable(hardwareTimer);
}

static void updateClockTimer(int bpm) {
    if (!hardwareTimer) return;
    timerAlarmDisable(hardwareTimer);

    uint64_t interval = (60000000ULL * 1000) / ((uint64_t)bpm * V_PPQN) / 1000;

    portENTER_CRITICAL_SAFE(&vtimerMux);
    expectedClockInterval = interval;
    portEXIT_CRITICAL_SAFE(&vtimerMux);

    timerAlarmWrite(hardwareTimer, interval, true);

    bool p;
    portENTER_CRITICAL_SAFE(&vmux);
    p = isPlaying;
    portEXIT_CRITICAL_SAFE(&vmux);
    if (p) timerAlarmEnable(hardwareTimer);
}

// ─────────────────────────────────────────────────────────────────
// MIDI HELPERS (gated by volcaIsActive)
// ─────────────────────────────────────────────────────────────────

static inline void midiWrite(uint8_t b) {
    if (!volcaIsActive()) return;
    while (MIDI_SERIAL.availableForWrite() < 1) delayMicroseconds(5);
    MIDI_SERIAL.write(b);
}

static inline void midiWait(int n) {
    while (MIDI_SERIAL.availableForWrite() < n) delayMicroseconds(5);
}

// ─────────────────────────────────────────────────────────────────
// MIDI TASK (FreeRTOS, Core 0, full legacy behavior)
// Includes MASTER mode, SLAVE mode, and watchdog.
// All MIDI writes gated by volcaIsActive().
// ─────────────────────────────────────────────────────────────────

static void MidiTask(void *parameter) {
    KickParams qP;
    StepInfo qS[32];

    prepareNextStep(0, currentBpm);

    while (true) {
        // Gate: Volca task sleeps when SE-02 owns the MIDI bus
        if (!volcaIsActive()) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        // ── START ──
        if (startPending) {
            startPending = false;
            if (volcaIsActive()) { midiWait(1); MIDI_SERIAL.write(0xFA); }
            globalStep = 0;
            prepareNextStep(0, currentBpm);

            portENTER_CRITICAL_SAFE(&vtimerMux);
            allowClockFire = true;
            portEXIT_CRITICAL_SAFE(&vtimerMux);
        }

        // ── STOP ──
        if (stopPending) {
            stopPending = false;

            portENTER_CRITICAL_SAFE(&vtimerMux);
            allowClockFire = false;
            portEXIT_CRITICAL_SAFE(&vtimerMux);

            if (volcaIsActive()) {
                midiWait(4);
                MIDI_SERIAL.write(0xFC);
                MIDI_SERIAL.write(0xB0 | V_MIDI_CH);
                MIDI_SERIAL.write(123);
                MIDI_SERIAL.write(0);
            }
            veng.last_note = 255;
        }

        // ── MASTER MODE: clock tick from ISR ──
        if (ulTaskNotifyTakeIndexed(0, pdTRUE, 1) > 0) {
            // Send MIDI clock
            midiWrite(0xF8);

            if (clockTickPending) {
                if (useCompensation) {
                    while ((int32_t)(micros() - nextStepMicros) < 0)
                        delayMicroseconds(1);
                }
                clockTickPending = false;

                if (!isMuteAll && volcaIsActive()) {
                    // Send CCs before note
                    if (nextStepData.trigger && nextStepData.sendCC) {
                        veng.sendCC(V_CC_AMP_ATTACK, nextStepData.ccAttack, veng.last_attack);
                        veng.sendCC(V_CC_DRIVE,      nextStepData.ccDrive,  veng.last_drive);
                        veng.sendCC(V_CC_TONE,       nextStepData.ccTone,   veng.last_tone);
                        veng.sendCC(V_CC_AMP_DECAY,  nextStepData.ccDecay,  veng.last_decay);
                        veng.sendCC(V_CC_RESO_BEND,  nextStepData.ccResoBend, veng.last_reso_bend);
                        veng.sendCC(V_CC_RESO_TIME,  nextStepData.ccResoTime, veng.last_reso_time);
                        veng.sendCC(V_CC_ACCENT,     nextStepData.ccAccent, veng.last_accent);
                    }

                    // Send note
                    if (nextStepData.trigger) {
                        midiWait(V_UART_MIN_FREE);
                        if (veng.last_note < 128) {
                            MIDI_SERIAL.write(0x80 | V_MIDI_CH);
                            MIDI_SERIAL.write(veng.last_note);
                            MIDI_SERIAL.write(0);
                        }
                        MIDI_SERIAL.write(0x90 | V_MIDI_CH);
                        MIDI_SERIAL.write(nextStepData.note);
                        MIDI_SERIAL.write(nextStepData.velocity);
                        veng.last_note = nextStepData.note;
                    }
                }

                globalStep = (globalStep + 1) % 32;
                prepareNextStep(globalStep, currentBpm);
            }
        }

        // ── Param / Pattern queue updates ──
        if (!paramsAckFlag && xQueueReceive(paramQueue, &qP, 0)) {
            veng.params = qP;
            paramsAckFlag = true;
            prepareNextStep(globalStep, currentBpm);
        }
        if (!patternAckFlag && xQueueReceive(patternQueue, qS, 0)) {
            memcpy(activePattern, qS, sizeof(activePattern));
            patternAckFlag = true;
            prepareNextStep(globalStep, currentBpm);
        }

        // ── SLAVE MODE: read MIDI clock from Serial1 ──
        if (clockMode == CLOCK_SLAVE && volcaIsActive()) {
            while (MIDI_SERIAL.available()) {
                if (MIDI_SERIAL.read() == 0xF8) {
                    unsigned long now = micros();

                    portENTER_CRITICAL_SAFE(&vslaveMux);
                    lastMidiClockTime = now;
                    portEXIT_CRITICAL_SAFE(&vslaveMux);

                    portENTER_CRITICAL_SAFE(&vtimerMux);
                    clockTickCounter++;
                    if (clockTickCounter >= V_TICKS_PER_16TH) {
                        clockTickPending = true;
                        clockTickCounter = 0;
                    }
                    portEXIT_CRITICAL_SAFE(&vtimerMux);

                    // Forward clock
                    midiWait(1);
                    MIDI_SERIAL.write(0xF8);
                }
            }

            if (clockTickPending) {
                clockTickPending = false;

                if (isPlaying) {
                    StepInfo step = activePattern[globalStep];

                    int eucDensity = map(veng.params.density, 0, 47, 0, 32);
                    bool isTrigger = isEuclidean ?
                                     euclideanStep(globalStep, eucDensity, 32) :
                                     VSTEP_IS_ACTIVE(step);

                    if (isTrigger && globalStep != 0 && vrng.percent() >= veng.params.prob)
                        isTrigger = false;

                    if (isTrigger && !isMuteAll && volcaIsActive()) {
                        bool isAcc = VSTEP_IS_ACCENT(step);

                        int32_t drv = VSTEP_IS_PLOCK(step) ? step.plock_drive : veng.params.dMax;
                        int32_t drive_boost=0, decay_boost=0, tone_base=0, bend_base=0, time_base=0, attack_base=0;

                        switch (soundMode) {
                            case SOUND_WARM:
                                drive_boost=isAcc?10:0; decay_boost=isAcc?8:-12;
                                tone_base=35; bend_base=65; time_base=35; attack_base=12; break;
                            case SOUND_BALANCED:
                                drive_boost=isAcc?15:0; decay_boost=isAcc?5:-10;
                                tone_base=50; bend_base=65; time_base=40; attack_base=15; break;
                            case SOUND_PUNCHY:
                                drive_boost=isAcc?20:0; decay_boost=isAcc?3:-8;
                                tone_base=70; bend_base=75; time_base=30; attack_base=25; break;
                            case SOUND_NATURAL:
                                drive_boost=isAcc?12:0; decay_boost=isAcc?6:-10;
                                tone_base=45; bend_base=60; time_base=38; attack_base=12; break;
                        }

                        int32_t final_drive = constrain(drv + drive_boost, (int32_t)0, (int32_t)127);
                        int32_t decay_offset = decay_boost - (currentBpm > 130 ? 10 : 0);
                        decay_offset -= (final_drive * 60) / 100;
                        int32_t final_decay  = constrain((int32_t)veng.params.dMin + decay_offset, (int32_t)10, (int32_t)127);
                        int32_t final_tone   = constrain(tone_base - (final_drive>80?10:0) + (veng.params.density>32?5:0), (int32_t)0, (int32_t)127);
                        int32_t final_bend   = constrain(bend_base - (veng.params.density>24?(veng.params.density-24)*2:0), (int32_t)0, (int32_t)127);
                        int32_t final_time   = constrain(time_base - (currentBpm>130?15:0) + (currentBpm<100?10:0) - (veng.params.density>32?10:0), (int32_t)10, (int32_t)127);
                        int32_t final_attack = constrain(attack_base + (currentBpm>140?15:0) + (veng.params.density>32?10:0), (int32_t)0, (int32_t)127);
                        int32_t final_accent = isAcc ? 127 : 0;

                        int note = scaleNotes[scaleIndex_atomic] + (currentOctave_atomic * 12);
                        note = constrain(note, 0, 127);

                        if (!isMuteAuto) {
                            veng.sendCC(V_CC_AMP_ATTACK, final_attack, veng.last_attack);
                            veng.sendCC(V_CC_DRIVE,      final_drive,  veng.last_drive);
                            veng.sendCC(V_CC_TONE,       final_tone,   veng.last_tone);
                            veng.sendCC(V_CC_AMP_DECAY,  final_decay,  veng.last_decay);
                            veng.sendCC(V_CC_RESO_BEND,  final_bend,   veng.last_reso_bend);
                            veng.sendCC(V_CC_RESO_TIME,  final_time,   veng.last_reso_time);
                            veng.sendCC(V_CC_ACCENT,     final_accent, veng.last_accent);
                        }

                        midiWait(V_UART_MIN_FREE);
                        if (veng.last_note < 128) {
                            MIDI_SERIAL.write(0x80 | V_MIDI_CH);
                            MIDI_SERIAL.write(veng.last_note);
                            MIDI_SERIAL.write(0);
                        }
                        MIDI_SERIAL.write(0x90 | V_MIDI_CH);
                        MIDI_SERIAL.write(note);
                        MIDI_SERIAL.write(step.velocity);
                        veng.last_note = note;
                    }

                    globalStep = (globalStep + 1) % 32;
                }
            }

            // ── SLAVE WATCHDOG ──
            unsigned long lastTime;
            portENTER_CRITICAL_SAFE(&vslaveMux);
            lastTime = lastMidiClockTime;
            portEXIT_CRITICAL_SAFE(&vslaveMux);

            if (millis() - (lastTime / 1000) > V_WATCHDOG_TIMEOUT_MS) {
                portENTER_CRITICAL_SAFE(&vmux);
                clockMode = CLOCK_MASTER;
                portEXIT_CRITICAL_SAFE(&vmux);
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────────
// VISUALIZER (exact legacy code, uses global sprite)
// ─────────────────────────────────────────────────────────────────

class Visualizer {
public:
    static void drawEnvelope(M5Canvas* s, int x, int y, int w, int h, uint8_t v, bool act) {
        s->drawRect(x, y, w, h, act ? C_WHT : C_DGRY);
        if (act) s->drawRect(x+1, y+1, w-2, h-2, C_DGRY);
        int att = w / 4;
        int dec = map(v, 0, 127, w/4, w-2);
        s->drawLine(x+2, y+h-2, x+att, y+2, C_WHT);
        s->drawLine(x+att, y+2, x+dec, y+h-2, C_WHT);
    }

    static void drawWaveform(M5Canvas* s, int x, int y, int w, int h, uint8_t v, bool act) {
        s->drawRect(x, y, w, h, act ? C_WHT : C_DGRY);
        if (act) s->drawRect(x+1, y+1, w-2, h-2, C_DGRY);
        int mid = y + h / 2;
        int amp = map(v, 0, 127, 2, h/2-2);
        for (int i = 2; i < w-2; i += 2)
            s->drawPixel(x+i, mid + ((i%4==0) ? amp : -amp), C_WHT);
        if (v > 90) s->drawRect(x+w-4, y, 4, h, C_RED);
    }

    static void drawDensityTicks(M5Canvas* s, int x, int y, int w, int h, uint8_t d, bool act) {
        s->drawRect(x, y, w, h, act ? C_WHT : C_DGRY);
        if (act) s->drawRect(x+1, y+1, w-2, h-2, C_DGRY);
        for (int i = 0; i < 48; i++) {
            int tx = x + 3 + (i * (w-6) / 48);
            int bh = 2;
            if (i < d) bh = (i%4==0) ? h-6 : h-10;
            if (tx < x+w-3) s->fillRect(tx, y+h-bh-3, 1, bh, (i<d) ? C_WHT : C_DGRY);
        }
    }

    static void drawProbabilityPie(M5Canvas* s, int x, int y, int r, uint8_t p, bool act) {
        if (act) s->drawRect(x-r-2, y-r-2, r*2+4, r*2+4, C_WHT);
        s->drawCircle(x, y, r, C_DGRY);
        s->fillCircle(x, y, r-2, C_BLK);
        s->fillCircle(x, y, (r-2)*p/100, C_WHT);
    }

    static void drawLatencyBar(M5Canvas* s, int x, int y, int w, int h, int16_t lat) {
        s->drawRect(x, y, w, h, C_DGRY);
        s->fillRect(x+1, y+1, w-2, h-2, C_BLK);
        int center = x + w/2;
        s->drawLine(center, y+2, center, y+h-3, C_GRY);
        if (lat == 0) {
            s->fillRect(center-1, y+h/2-2, 3, 5, C_WHT);
        } else {
            int bar_x = map(lat, V_LATENCY_MIN, V_LATENCY_MAX, x+2, x+w-3);
            bar_x = constrain(bar_x, x+2, x+w-3);
            uint16_t color = (lat > 0) ? C_ORG : C_GRN;
            if (lat > 0) s->fillRect(center, y+h/2-1, bar_x-center, 3, color);
            else         s->fillRect(bar_x, y+h/2-1, center-bar_x, 3, color);
            s->fillRect(bar_x-1, y+2, 3, h-4, color);
        }
    }
};

// ─────────────────────────────────────────────────────────────────
// RENDER UI (exact legacy layout, uses global sprite)
// ─────────────────────────────────────────────────────────────────

static void renderElektronUI() {
    sprite.fillSprite(C_BLK);

    // ── Header row ──
    sprite.setTextColor(C_WHT);
    sprite.setTextSize(2);
    sprite.setCursor(2, 4);
    sprite.printf("%3d", currentBpm);

    if (clockMode == CLOCK_MASTER) {
        sprite.fillRect(50, 2, 28, 14, C_WHT);
        sprite.setTextColor(C_BLK);
        sprite.setCursor(52, 4);
        sprite.print("MST");
    } else {
        sprite.fillRect(50, 2, 28, 14, C_RED);
        sprite.setTextColor(C_WHT);
        sprite.setCursor(52, 4);
        sprite.print("SLV");
    }

    int octave = currentOctave;
    int scale = scaleIndex;
    if (scale != lScale || octave != lOctave) {
        snprintf(cachedNoteStr, sizeof(cachedNoteStr), "%s%d", noteNames[scale], octave);
        lScale = scale;
        lOctave = octave;
    }
    sprite.setTextColor(C_WHT);
    sprite.setTextSize(2);
    sprite.setCursor(88, 4);
    sprite.print(cachedNoteStr);

    sprite.setTextSize(1);
    if (isEuclidean) sprite.drawString("EUC", 140, 8);
    if (isMuteAuto)  sprite.drawString("A", 198, 8);
    if (isMuteAll)   sprite.drawString("M", 210, 8);

    sprite.setTextColor(C_WHT);
    sprite.setTextSize(2);
    sprite.setCursor(165, 4);
    switch (soundMode) {
        case SOUND_WARM:     sprite.print("W"); break;
        case SOUND_BALANCED: sprite.print("B"); break;
        case SOUND_PUNCHY:   sprite.print("P"); break;
        case SOUND_NATURAL:  sprite.print("N"); break;
    }

    // VOLCA badge (distinguishes from SE-02 modes)
    sprite.fillRect(195, 2, 28, 14, C_ORG);
    sprite.setTextColor(C_BLK);
    sprite.setTextSize(1);
    sprite.setCursor(197, 5);
    sprite.print("KICK");

    if (isPlaying) sprite.fillTriangle(225, 4, 225, 18, 235, 11, C_WHT);
    else           sprite.drawRect(225, 4, 10, 14, C_WHT);

    // ── Visualizers ──
    int y = V_HEADER_H;
    int w = 58;
    int h = VIZ_H - 2;

    Visualizer::drawDensityTicks(&sprite, 1, y+1, w, h, uiParams.density, selectedParam==PARAM_DENSITY);
    Visualizer::drawProbabilityPie(&sprite, w+4+w/2, y+h/2, 14, uiParams.prob, selectedParam==PARAM_PROB);
    Visualizer::drawWaveform(&sprite, (w+1)*2+1, y+1, w, h, uiParams.dMax, selectedParam==PARAM_DRIVE);
    Visualizer::drawEnvelope(&sprite, (w+1)*3+1, y+1, w, h, uiParams.dMin, selectedParam==PARAM_DECAY);

    sprite.setTextSize(1);
    sprite.setTextColor(selectedParam==PARAM_DENSITY ? C_WHT : C_GRY);
    sprite.setCursor(4, y+h-8); sprite.printf("D:%d", uiParams.density);
    sprite.setTextColor(selectedParam==PARAM_PROB ? C_WHT : C_GRY);
    sprite.setCursor(w+1+4, y+h-8); sprite.printf("P:%d", uiParams.prob);
    sprite.setTextColor(selectedParam==PARAM_DRIVE ? C_WHT : C_GRY);
    sprite.setCursor((w+1)*2+4, y+h-8); sprite.printf("DR:%d", uiParams.dMax);
    sprite.setTextColor(selectedParam==PARAM_DECAY ? C_WHT : C_GRY);
    sprite.setCursor((w+1)*3+4, y+h-8); sprite.printf("DC:%d", uiParams.dMin);

    // ── Step grid (32 steps, show 16 at a time) ──
    y = V_HEADER_H + VIZ_H;
    int cw = 28, ch = 35, gap = 2;

    for (int i = 0; i < 16; i++) {
        int cx = (i % 8) * (cw + gap);
        int cy = y + (i / 8) * (ch + gap);
        int stepIndex = i + ((globalStep >= 16) ? 16 : 0);
        bool act = VSTEP_IS_ACTIVE(activePattern[stepIndex]);

        if (stepIndex == globalStep && isPlaying) {
            if (globalStep == 0) {
                if (act) { sprite.fillRect(cx,cy,cw,ch,C_BLK); sprite.drawRect(cx,cy,cw,ch,C_RED); }
                else       sprite.fillRect(cx,cy,cw,ch,C_RED);
            } else {
                if (act) { sprite.fillRect(cx,cy,cw,ch,C_BLK); sprite.drawRect(cx,cy,cw,ch,C_WHT); }
                else       sprite.fillRect(cx,cy,cw,ch,C_WHT);
            }
        } else {
            if (VSTEP_IS_ACCENT(activePattern[stepIndex]))
                sprite.fillRect(cx, cy, cw, ch, C_WHT);
            else if (act) {
                sprite.fillRect(cx, cy, cw, ch, C_WHT);
                sprite.fillRect(cx+2, cy+2, cw-4, ch-4, C_BLK);
            }
            else sprite.drawRect(cx, cy, cw, ch, C_DGRY);
        }

        if ((stepIndex + 1) % 4 == 0) {
            sprite.setTextSize(1);
            if (stepIndex == globalStep && isPlaying)
                sprite.setTextColor(C_BLK);
            else
                sprite.setTextColor(C_GRY);
            sprite.setCursor(cx+2, cy+ch-8);
            sprite.printf("%d", stepIndex+1);
        }
    }

    // ── Latency indicator ──
    if (latencyCompensation != 0) {
        sprite.setTextSize(1);
        sprite.setTextColor(latencyCompensation > 0 ? C_ORG : C_GRN);
        sprite.setCursor(2, 16);
        sprite.printf("LAT:%+dus", latencyCompensation);
        Visualizer::drawLatencyBar(&sprite, 70, 16, 60, 8, latencyCompensation);
    }

    // ── Save indicator ──
    if (saveIndicator && (millis() - saveIndicatorTime < 800)) {
        sprite.fillRect(100, 60, 40, 15, C_WHT);
        sprite.setTextColor(C_BLK);
        sprite.drawString("SAVED", 105, 65);
    } else {
        saveIndicator = false;
    }

    sprite.pushSprite(0, 0);
}

// ─────────────────────────────────────────────────────────────────
// updateUI() — dirty check + render
// ─────────────────────────────────────────────────────────────────

static void updateUI() {
    bool dirty = (currentBpm != lBpm ||
                  globalStep != lStep ||
                  latencyCompensation != lLatency ||
                  (int)soundMode != lSoundMode ||
                  memcmp(&uiParams, &lParams, sizeof(KickParams)) != 0 ||
                  (int)selectedParam != lSelectedParam);

    if (dirty) {
        renderElektronUI();
        lBpm = currentBpm;
        lStep = globalStep;
        lLatency = latencyCompensation;
        lSoundMode = (int)soundMode;
        lParams = uiParams;
        lSelectedParam = (int)selectedParam;
    }
}

// ─────────────────────────────────────────────────────────────────
// PUBLIC: init() — called once from setup()
// ─────────────────────────────────────────────────────────────────

static void init() {
    paramQueue   = xQueueCreate(1, sizeof(KickParams));
    patternQueue = xQueueCreate(1, sizeof(StepInfo) * 32);

    vrng.seed(esp_random() ^ 0xB00B1E5);

    generatePattern(4);
    memcpy(activePattern, nextPattern, sizeof(activePattern));
    veng.params = uiParams;
    scaleIndex_atomic = scaleIndex;
    currentOctave_atomic = currentOctave;

    initClockTimer(internalBpm);

    xTaskCreatePinnedToCore(MidiTask, "VMIDI", 10000, NULL,
                            configMAX_PRIORITIES - 1, &midiTaskHandle, 0);
}

// ─────────────────────────────────────────────────────────────────
// PUBLIC: handleInput() — called from main loop() when active
// Uses LEGACY INPUT MODEL: raw isKeyPressed + debounce timing
// ─────────────────────────────────────────────────────────────────

static void handleInput() {
    uint32_t now = millis();

    // Legacy debounce: skip if keyboard unchanged
    // (SE-02 uses InputSys, but legacy Volca used isChange + timing)
    if (!M5Cardputer.Keyboard.isChange()) {
        updateUI();
        return;
    }

    bool keyReady   = (now - lastKeyTime) > 80;
    bool valueReady = (now - lastKeyTime) > 50;

    if (keyReady) {
        // ── Param select (1-4 within Volca mode) ──
        // NOTE: Key '5' is handled by Se02_Main to EXIT Volca mode
        if (M5Cardputer.Keyboard.isKeyPressed('1')) { selectedParam = PARAM_DENSITY; lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('2')) { selectedParam = PARAM_PROB;    lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('3')) { selectedParam = PARAM_DRIVE;   lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('4')) { selectedParam = PARAM_DECAY;   lastKeyTime = now; }

        // ── Toggles ──
        if (M5Cardputer.Keyboard.isKeyPressed('e')) { isEuclidean = !isEuclidean; lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('a')) { isMuteAuto  = !isMuteAuto;  lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('m')) { isMuteAll   = !isMuteAll;   lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('z')) { soundMode = (SoundMode)(((int)soundMode+1)%4); lastKeyTime = now; }
        if (M5Cardputer.Keyboard.isKeyPressed('r')) { latencyCompensation = 0; lastKeyTime = now; }

        // ── Play/Stop ──
        if (M5Cardputer.Keyboard.isKeyPressed(' ')) {
            portENTER_CRITICAL_SAFE(&vmux);
            isPlaying = !isPlaying;
            bool p = isPlaying;
            portEXIT_CRITICAL_SAFE(&vmux);

            if (p) {
                globalStep = 0;
                portENTER_CRITICAL_SAFE(&vtimerMux);
                clockTickCounter = 0; clockTickPending = false;
                portEXIT_CRITICAL_SAFE(&vtimerMux);
                if (clockMode == CLOCK_MASTER) { startPending = true; startClockTimer(); }
            } else {
                if (clockMode == CLOCK_MASTER) { stopPending = true; stopClockTimer(); }
            }
            lastKeyTime = now;
        }

        // ── Save/Load (Shift/Ctrl + 1-8) ──
        for (int i = 0; i < 8; i++) {
            if (M5Cardputer.Keyboard.isKeyPressed(KEY_LSHIFT) &&
                M5Cardputer.Keyboard.isKeyPressed('1' + i)) {
                saveToFlash(i); lastKeyTime = now;
            }
            if (M5Cardputer.Keyboard.isKeyPressed(KEY_LCTRL) &&
                M5Cardputer.Keyboard.isKeyPressed('1' + i)) {
                loadFromFlash(i); lastKeyTime = now;
            }
        }
    }

    if (valueReady) {
        // ── Latency ──
        if (M5Cardputer.Keyboard.isKeyPressed('9')) {
            latencyCompensation = constrain(latencyCompensation - V_LATENCY_STEP, V_LATENCY_MIN, V_LATENCY_MAX);
            lastKeyTime = now;
        }
        if (M5Cardputer.Keyboard.isKeyPressed('0')) {
            latencyCompensation = constrain(latencyCompensation + V_LATENCY_STEP, V_LATENCY_MIN, V_LATENCY_MAX);
            lastKeyTime = now;
        }

        // ── L/R: param adjust ──
        if (M5Cardputer.Keyboard.isKeyPressed(BTN_LEFT) || M5Cardputer.Keyboard.isKeyPressed(BTN_RIGHT)) {
            int dir = M5Cardputer.Keyboard.isKeyPressed(BTN_RIGHT) ? 1 : -1;

            if (selectedParam == PARAM_DENSITY) { uiParams.density = constrain(uiParams.density+dir, 0, 47); loadPresetPattern(uiParams.density); }
            if (selectedParam == PARAM_PROB)    uiParams.prob = constrain(uiParams.prob + (dir*5), 0, 100);
            if (selectedParam == PARAM_DRIVE)   uiParams.dMax = constrain(uiParams.dMax + (dir*5), 0, 127);
            if (selectedParam == PARAM_DECAY)   uiParams.dMin = constrain(uiParams.dMin + (dir*5), 0, 127);

            commitParams();
            lastKeyTime = now;
        }

        // ── Up/Down: note/octave ──
        bool oct = M5Cardputer.Keyboard.isKeyPressed('o');

        if (M5Cardputer.Keyboard.isKeyPressed(BTN_UP)) {
            if (oct) currentOctave = constrain(currentOctave+1, 0, 7);
            else     scaleIndex = (scaleIndex + 1) % 12;
            portENTER_CRITICAL_SAFE(&vmux);
            scaleIndex_atomic = scaleIndex; currentOctave_atomic = currentOctave;
            portEXIT_CRITICAL_SAFE(&vmux);
            lastKeyTime = now;
        }
        if (M5Cardputer.Keyboard.isKeyPressed(BTN_DOWN)) {
            if (oct) currentOctave = constrain(currentOctave-1, 0, 7);
            else     scaleIndex = (scaleIndex + 11) % 12;
            portENTER_CRITICAL_SAFE(&vmux);
            scaleIndex_atomic = scaleIndex; currentOctave_atomic = currentOctave;
            portEXIT_CRITICAL_SAFE(&vmux);
            lastKeyTime = now;
        }

        // ── BPM (master only) ──
        if (clockMode == CLOCK_MASTER) {
            if (M5Cardputer.Keyboard.isKeyPressed(']')) {
                internalBpm = constrain(internalBpm+1, 40, 300);
                currentBpm = internalBpm; updateClockTimer(internalBpm);
                lastKeyTime = now;
            }
            if (M5Cardputer.Keyboard.isKeyPressed('[')) {
                internalBpm = constrain(internalBpm-1, 40, 300);
                currentBpm = internalBpm; updateClockTimer(internalBpm);
                lastKeyTime = now;
            }
        }
    }

    updateUI();
}

// ─────────────────────────────────────────────────────────────────
// PUBLIC: stop() — called when switching AWAY from Volca engine
// ─────────────────────────────────────────────────────────────────

static void stop() {
    if (isPlaying) {
        portENTER_CRITICAL_SAFE(&vmux);
        isPlaying = false;
        portEXIT_CRITICAL_SAFE(&vmux);

        portENTER_CRITICAL_SAFE(&vtimerMux);
        allowClockFire = false;
        portEXIT_CRITICAL_SAFE(&vtimerMux);

        stopClockTimer();
        stopPending = true;
    }
    veng.resetCC();
    lBpm = -1;  // Force UI dirty on next activation
}

} // namespace Volca

#endif // VOLCAENGINE_H
