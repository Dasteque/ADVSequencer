// =============================================================================
// SE-02 BRAIN v18 — generative MIDI sequencer
// M5Stack Cardputer (ADV) -> SE-02, UNO Synth Pro, TB-3, FM-1 with SHRUB
//
// CONTROLS (hold Fn to see them on screen):
//   Space play/stop
//   1 Melody 2 Bass 3 ML-185 4 Acid 5 Electro 6 Turing 7 Arp 8 Stabs 9 Pad   0 Drums
//   V new   B undo/redo   F flux   Z style / genre / mode / scene   E scale
//   X engine switch (ML-185 RAW/SCALE, Arp rate, Pad chord entry)
//   C complexity (Drums)   Tab target synth   M mute all   R / Shift+R record 4 / 8 bars
//   Up/Down energy   Left/Right root (genre)   - = octave   [ ] BPM
//   Shift+1-8 save   Ctrl+1-8 then Enter load
//   Fn+[ ] latency   Fn+R latency 0   Fn+M CC mute
// =============================================================================

#include "Definitions.h"
#include "Sequencer.h"
#include "UsbMidi.h"
#include "Interface.h"

// =============================================================================
// HARDWARE TIMER ISR
// =============================================================================

// Timer runs at 40 MHz (APB 80 MHz / 2): a tick at 124 BPM is 806451.6 counts,
// so rounding costs 0.6 ppm instead of 14 ppm with 1 MHz counts.
// Works on arduino-esp32 2.x (timerBegin(num, divider, up) / timerAlarmWrite) and
// 3.x (timerBegin(frequency) / timerAlarm), e.g. the M5Stack board package 3.3.x.
#if __has_include(<esp_arduino_version.h>)
  #include <esp_arduino_version.h>
#endif
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  #define CLK_CORE3 1
#else
  #define CLK_CORE3 0
#endif
#define TIMER_HZ 40000000ULL
static volatile uint64_t pendingIv = 0;            // new tick length, applied by the ISR at the next tick
static volatile uint32_t tickUsIdeal = 20161;      // for the jitter meter

static inline uint64_t tickCounts(int bpm){ return (TIMER_HZ * 60ULL + (uint64_t)bpm * PPQN / 2) / ((uint64_t)bpm * PPQN); }

static inline void hwAlarm(uint64_t iv){            // auto-reload alarm every iv counts
#if CLK_CORE3
    timerAlarm(hwTimer, iv, true, 0);
#else
    timerAlarmWrite(hwTimer, iv, true);
#endif
}

void IRAM_ATTR onClockISR() {
    BaseType_t w=pdFALSE;
    uint64_t iv=0;
    portENTER_CRITICAL_ISR(&timerMux);
    if(pendingIv){ iv=pendingIv; pendingIv=0; }
    bool run = allowClock && isPlaying;
    if(run){
        tickCtr++;
        if(tickCtr>=TICKS_PER_16TH){
            if(latencyComp!=0){
                nextStepUs=micros()+latencyComp;
                useLatComp=true;
            } else useLatComp=false;
            stepPending=true; tickCtr=0;
        }
    }
    portEXIT_CRITICAL_ISR(&timerMux);
    // tempo change lands right after a tick (the counter has just reloaded), so no short or long tick
    if(iv) hwAlarm(iv);
    if(run){
        vTaskNotifyGiveIndexedFromISR(midiTask,0,&w);   // outside the critical section
        if(w) portYIELD_FROM_ISR();
    }
}

// Called from the MIDI task (core 0), so the timer interrupt lives on core 0 too
static void clkInit(int bpm){
    if(hwTimer){timerEnd(hwTimer); hwTimer=NULL;}
#if CLK_CORE3
    hwTimer=timerBegin((uint32_t)TIMER_HZ);
    timerStop(hwTimer);                            // 3.x starts the counter at once: held until Play
    timerAttachInterrupt(hwTimer,&onClockISR);
#else
    hwTimer=timerBegin(0,(uint16_t)(80000000ULL/TIMER_HZ),true);
    timerAttachInterrupt(hwTimer,&onClockISR,true);
#endif
    hwAlarm(tickCounts(bpm));
    tickUsIdeal = (uint32_t)(60000000ULL/((uint64_t)bpm*PPQN));
}

static void clkStart(){
    if(!hwTimer) return;
    portENTER_CRITICAL_SAFE(&timerMux);
    tickCtr=0; stepPending=false; pendingIv=0;
    portEXIT_CRITICAL_SAFE(&timerMux);
    timerWrite(hwTimer,0);
#if CLK_CORE3
    timerStart(hwTimer);
#else
    timerAlarmEnable(hwTimer);
#endif
}

static void clkStop(){
    if(!hwTimer) return;
#if CLK_CORE3
    timerStop(hwTimer);
#else
    timerAlarmDisable(hwTimer);
#endif
}

// BPM change: no stop/start (that reset the phase and made one tick short or long).
// Playing: the ISR applies the new length at the next tick. Stopped: written now.
static void clkUpdate(int bpm){
    if(!hwTimer) return;
    uint64_t iv=tickCounts(bpm);
    tickUsIdeal = (uint32_t)(60000000ULL/((uint64_t)bpm*PPQN));
    if(isPlaying){ portENTER_CRITICAL_SAFE(&timerMux); pendingIv=iv; portEXIT_CRITICAL_SAFE(&timerMux); }
    else hwAlarm(iv);
}

// =============================================================================
// NOTE OUTPUT — gate length, rests, legato (MIDI task only)
// =============================================================================

static int curNote  = -1;   // note currently sounding, -1 = none
static int gateLeft = 0;    // ticks until NoteOff; 0 = no timer (held or silent)

static void noteOffCur(){
    if(curNote>=0){ mNoteOff((uint8_t)curNote); curNote=-1; }
    gateLeft=0;
}

static int drmTick=0, drmIdx=-1;            // ticks since the last drum step, its index

// ── CC look-ahead ──
// The next step's CCs go out during the current step (ticks 4 and 5, when the
// current note's gate is normally over), a few per tick. At the step itself only
// the NoteOn leaves, so notes and clock bytes never wait behind a CC burst
// (10 CCs on DIN took ~10 ms before the note).
static uint8_t ccqCC[10], ccqV[10], ccqN=0, ccqPos=0;
static bool ccqLoaded=false;
static int  stepTick=0;                       // ticks since the last step

static void ccQueueLoad(const StepEvent &ev){
    ccqN=0; ccqPos=0; ccqLoaded=true;
    if(!ev.trigger) return;
    uint8_t con = (PROFILES[activeProfile].flags & PF_CONTOUR_CENTERED) ? (uint8_t)(64 + ev.ccContour/2) : ev.ccContour;
    const uint8_t cc[10]={pAttack(),pDecay(),pSustain(),pGlide(),pCutoff(),pRes(),pContour(),pMod(),pNoise(),pDelay()};
    const uint8_t v[10] ={ev.ccAttack,ev.ccDecay,ev.ccSustain,ev.glide,ev.ccCutoff,ev.ccEmphasis,con,ev.ccMod,ev.ccNoise,ev.ccDelay};
    for(int i=0;i<10;i++){ if(cc[i]>=CC_CACHE_SIZE) continue; ccqCC[ccqN]=cc[i]; ccqV[ccqN]=v[i]&0x7F; ccqN++; }
}
// Send up to 'budget' CCs that actually change something (the cache skips repeats)
static void ccQueueRun(int budget){
    if(isMuteCC){ ccqPos=ccqN; return; }
    while(ccqPos<ccqN && budget>0){
        uint8_t c=ccqCC[ccqPos], v=ccqV[ccqPos]; ccqPos++;
        if(ccCache[c]==v) continue;
        mCC(c,v); budget--;
    }
}

// ── jitter meter ──
static uint32_t jLast=0, jSum=0, jCnt=0, jMax=0, jLagMax=0, jWin=0, jTick=0;
static inline void jitClock(){
    uint32_t t=micros()+dinQueuedUs();                 // when this F8 will actually be on the wire
    jTick=t;
    if(jLast){ int32_t d=(int32_t)(t-jLast)-(int32_t)tickUsIdeal; uint32_t ad=(uint32_t)(d<0?-d:d); jSum+=ad; jCnt++; if(ad>jMax) jMax=ad; }
    jLast=t;
    if(t-jWin>2000000u){ jitMaxUs=jMax; jitAvgUs=jCnt?jSum/jCnt:0; noteLagMaxUs=jLagMax; jMax=jSum=jCnt=jLagMax=0; jWin=t; }
}
static inline void jitNote(){
    uint32_t lag=(micros()+dinQueuedUs())-jTick;        // NoteOn on the wire vs its clock tick
    if(lag>jLagMax && lag<1000000u) jLagMax=lag;
}

static void fireStep(StepEvent &ev){
    uiStepIdx=ev.idx;
    if(engine==ENGINE_DRUMS){                 // SHRUB drums: every lane of the step, own channel
        noteOffCur();
        drm::fire(ev.idx); drmIdx=ev.idx; drmTick=0;
        return;
    }
    if(drm::onMask) drm::allOff();            // left the drum engine mid-step
    if(isPolyEngine(engine)){                 // chords: the poly player, own NoteOff timers
        noteOffCur();
        if(isMuteAll){ poly::allOff(); return; }
        poly::fire(ev.idx, energy);
        return;
    }
    if(poly::active()) poly::allOff();        // left a chord engine
    if(isMuteAll){ noteOffCur(); return; }
    if(!ev.trigger){ if(gateLeft==0) noteOffCur(); return; }   // rest = silence, unless a long note is still in its gate

    if(!ccqLoaded) ccQueueLoad(ev);           // (profile switched or first step: load now)
    ccQueueRun(99);                           // whatever the look-ahead didn't send yet
    ccqLoaded=false;

    if(ev.glide>0 && curNote>=0){
        // LEGATO: new NoteOn before old NoteOff -> SE-02 glides, envelopes keep running
        if(curNote!=ev.note){
            mNoteOn(ev.note,ev.velocity);
            mNoteOff((uint8_t)curNote);
        } // same pitch: tie, no retrigger
    } else {
        noteOffCur();
        mNoteOn(ev.note,ev.velocity);
    }
    jitNote();
    curNote=ev.note;
    gateLeft = ev.hold ? 0 : ev.gate;   // hold: ring until next (sliding) step
}

// =============================================================================
// SAVE / LOAD (8 slots, CRC32 verified)
// =============================================================================

// (struct SavedState lives in Sequencer.h: the Arduino IDE puts its generated prototypes
//  above the first function of this file, so a type used in a signature can't be declared here)

static SavedState slotRam[8];   // slots saved while playing (bit set in slotDirty)
static SavedState loadBuf;      // the slot waiting to be applied

static void captureState(SavedState &s){
    s.energy_s=rawEnergy; s.rootNote_s=rootNote; s.bpm_s=internalBpm;
    s.scale_s=(int8_t)curScale; s.engine_s=(int8_t)engine;
    s.bassGen_s=(int8_t)curBassGen; s.profile_s=(int8_t)activeProfile;
    s.ml185_legacy_s=(int8_t)ml185_legacy;
    s.latency_s=latencyComp;
    memcpy(s.pat_s,pattern,sizeof(pattern));
    s.melStepsA=melEng.stepsA; s.melHitsA=melEng.hitsA;
    s.melStepsB=melEng.stepsB; s.melHitsB=melEng.hitsB;
    s.melPhase=melEng.phase;
    memcpy(s.melPool,melEng.notePool,sizeof(melEng.notePool));
    memcpy(s.bassEnd_s,bassEnd,sizeof(bassEnd)); s.bassEndOn_s=(int8_t)bassEndOn; s.bassRiff_s=(int8_t)bassRiff;
    memcpy(s.bassN_s,bassN,sizeof(bassN)); memcpy(s.bassF_s,bassF,sizeof(bassF)); memcpy(s.bassN4_s,bassN4,sizeof(bassN4)); memcpy(s.bassF4_s,bassF4,sizeof(bassF4));
    s.drmSeed_s=drm::seed; s.drmPool_s=drm::poolSeed; s.drmGenre_s=(int8_t)drm::genre; s.drmCplx_s=(int8_t)drm::complexity;
    { GenState g; genCapture(g); memcpy(&s.gen_s,&g,sizeof g); }
    s.crc=crc32_le(0,(uint8_t*)&s,sizeof(s)-4);
}

static void flashWriteSlot(int slot, const SavedState &s){
    char key[12]; snprintf(key,sizeof(key),"se_%d",slot);
    prefs.begin("se02v9",false); prefs.putBytes(key,&s,sizeof(s)); prefs.end();
}

// Stopped: straight to flash. Playing: RAM now, flash at Stop (shown as "SAVED n*").
static void saveSlot(int slot){
    captureState(slotRam[slot]);
    if(isPlaying || startPending) slotDirty |= (uint8_t)(1u<<slot);
    else { flashWriteSlot(slot, slotRam[slot]); slotDirty &= (uint8_t)~(1u<<slot); }
    saveFlash=true; saveTime=millis(); lastSaved=(int8_t)slot;
}

// Called from loop(): write pending slots once nothing is playing.
static void commitSaves(){
    if(!slotDirty || isPlaying || startPending || stopPending) return;
    for(int i=0;i<8;i++) if(slotDirty & (1u<<i)) flashWriteSlot(i, slotRam[i]);
    slotDirty=0;
    uiFlash("STORED");
}

// 0 ok, 1 empty, 2 saved by an older firmware (other size), 3 damaged
static int readSlot(int slot, SavedState &s){
    if(slotDirty & (1u<<slot)){ s=slotRam[slot]; return 0; }
    char key[12]; snprintf(key,sizeof(key),"se_%d",slot);
    int r=1;
    prefs.begin("se02v9",true);
    if(prefs.isKey(key)){
        if(prefs.getBytesLength(key)!=sizeof(s)) r=2;
        else if(prefs.getBytes(key,&s,sizeof(s))!=sizeof(s)) r=3;
        else r = (crc32_le(0,(uint8_t*)&s,sizeof(s)-4)==s.crc) ? 0 : 3;
    }
    prefs.end();
    return r;
}

// Puts a slot into the engine. Runs on the MIDI task while playing, in loop() when stopped.
static void applyState(const SavedState &s){
    rawEnergy=s.energy_s; energy=s.energy_s;
    rootNote=s.rootNote_s; internalBpm=s.bpm_s; currentBpm=s.bpm_s;
    curScale=(Scale)s.scale_s; engine=(Engine)s.engine_s;
    curBassGen=(BassGen)s.bassGen_s; activeProfile=s.profile_s;
    ml185_legacy=(bool)s.ml185_legacy_s;
    latencyComp=s.latency_s;
    memcpy(pattern,s.pat_s,sizeof(pattern));
    melEng.stepsA=s.melStepsA; melEng.hitsA=s.melHitsA;
    melEng.stepsB=s.melStepsB; melEng.hitsB=s.melHitsB;
    melEng.phase=s.melPhase;
    memcpy(melEng.notePool,s.melPool,sizeof(melEng.notePool));
    melEng.sanitize();
    memcpy(bassEnd,s.bassEnd_s,sizeof(bassEnd)); bassEndOn=s.bassEndOn_s; bassRiff=s.bassRiff_s;
    memcpy(bassN,s.bassN_s,sizeof(bassN)); memcpy(bassF,s.bassF_s,sizeof(bassF)); memcpy(bassN4,s.bassN4_s,sizeof(bassN4)); memcpy(bassF4,s.bassF4_s,sizeof(bassF4));
    drm::seed=s.drmSeed_s; drm::poolSeed=s.drmPool_s; drm::genre=constrain((int)s.drmGenre_s,0,drm::GENRE_N-1); drm::complexity=s.drmCplx_s;
    { GenState g; memcpy(&g,&s.gen_s,sizeof g); genRestore(g); }
    if(engine==ENGINE_DRUMS) trigRegen=true;      // drums rebuild from their seeds (deterministic)
    if(structEngine()) renderEngine();            // engines 6..9 rebuild from their structure
    if(engine!=ENGINE_DRUMS) shrubScene();
    tmSkip=true;
    undoSnap.valid=false;
    clkUpdate(internalBpm);
}

// Stopped: loads now. Playing: queued for the next 4-bar line (the MIDI task applies it).
static void loadSlot(int slot){
    if(loadQueued>=0){ loadQueued=-1; while(loadApplying) vTaskDelay(1); }   // a newer choice replaces the queued one
    int r=readSlot(slot, loadBuf);
    if(r){ uiFlash(r==1 ? "EMPTY" : (r==2 ? "OLD SLOT" : "BAD SLOT")); return; }
    char m[14];
    if(isPlaying || startPending){ loadQueued=(int8_t)slot; snprintf(m,sizeof m,"QUEUED %d",slot+1); }
    else { patLock(); applyState(loadBuf); patUnlock(); snprintf(m,sizeof m,"LOADED %d",slot+1); }
    uiFlash(m);
}

// =============================================================================
// MIDI TASK — Golden Sync Protocol (Core 0)
// =============================================================================

static void MidiTaskFn(void* param) {
    clkInit(internalBpm);                   // here, so the timer interrupt is on core 0 with this task
    prepareStep(0,currentBpm);

    while(true){
        // Drum kit levels/knobs: a couple of messages per pass, never blocking the clock
        if(engine==ENGINE_DRUMS) drm::serviceKit(2);
        if(engine!=ENGINE_DRUMS) poly::sceneService(2);   // SHRUB scene: a couple of CCs per pass

        // ── Target synth switch (TAB): release the note on the OLD channel first ──
        if(profilePending>=0){
            noteOffCur(); poly::allOff();
            activeProfile=profilePending; profilePending=-1;
            memset(ccCache,0xFF,sizeof(ccCache));   // new synth: resend every CC
            ccqLoaded=false;                         // the queued CC numbers were the old synth's
            if(isPolyEngine(engine)) renderEngine();                  // voiced for the new synth's note count
            if(engine!=ENGINE_DRUMS) shrubScene();                    // its SHRUB sound, if the new target is SHRUB
        }

        // ── STOP (before START: Space twice before this task ran = stop, then a clean start) ──
        if(stopPending){
            stopPending=false;
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            clkStop();
            noteOffCur(); drm::allOff(); poly::allOff(); drmIdx=-1;
            uiStepIdx=-1;
            mAllOff(); mStop();
        }

        // ── GOLDEN SYNC: Atomic startup ──
        if(startPending && !isPlaying) startPending=false;   // play then stop before this task ran: nothing to start
        if(startPending){
            startPending=false;
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);

            globalStep=0; tmSkip=true;
            dinRSReset(); jLast=0; stepTick=0;
            mStart();
            delayMicroseconds(3000);  // SE-02 guard time

            prepareStep(0,currentBpm);

            StepEvent ev;
            portENTER_CRITICAL_SAFE(&timerMux);
            memcpy(&ev,&nextEvent,sizeof(StepEvent));
            portEXIT_CRITICAL_SAFE(&timerMux);
            fireStep(ev);
            if(recActive && recLeft>0) recLeft--;

            globalStep=1;
            prepareStep(1,currentBpm);
            { StepEvent nx; portENTER_CRITICAL_SAFE(&timerMux); memcpy(&nx,&nextEvent,sizeof(nx)); portEXIT_CRITICAL_SAFE(&timerMux); ccQueueLoad(nx); }

            // IGNITION
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=true; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            clkStart();
        }

        // ── CLOCK TICK(S) ──
        // Every pending tick gets its own F8: if this task was ever late, the
        // receivers still count the right number of clocks (pdTRUE returns them all).
        uint32_t nTicks=ulTaskNotifyTakeIndexed(0,pdTRUE,1);
        if(nTicks>0){
            for(uint32_t t=0;t<nTicks;t++){
                if(allowClock && isPlaying){ jitClock(); mClock(); }
                // Gate timer: NoteOff after N ticks (before the next step fires)
                if(gateLeft>0 && --gateLeft==0) noteOffCur();
                if(engine==ENGINE_DRUMS && drmIdx>=0 && drmTick<5) drm::tick(++drmTick, drmIdx);   // NoteOffs, rolls
                poly::tick();                                           // chord NoteOffs
                stepTick++;
                if(isPolyEngine(engine)){ if(allowClock && isPlaying && stepTick<6) polyMotion(globalStep, stepTick); }
                else if(engine!=ENGINE_DRUMS){
                    if(stepTick>=4) ccQueueRun(5);                        // look-ahead CCs: ticks 4 and 5 (up to 10)
                    else if(allowClock && isPlaying) shrubMotion(globalStep, stepTick);   // SHRUB movement: ticks 1..3
                }
            }

            if(stepPending){
                if(useLatComp)
                    while((int32_t)(micros()-nextStepUs)<0)
                        delayMicroseconds(1);
                stepPending=false;

                // ── REC: the take is over -> Stop exactly on the bar line (after N*96 clocks) ──
                if(recActive && recLeft<=0){
                    recActive=false; recDone=true;
                    portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; portEXIT_CRITICAL_SAFE(&timerMux);
                    clkStop();
                    noteOffCur(); drm::allOff(); poly::allOff(); drmIdx=-1; uiStepIdx=-1;
                    mAllOff(); mStop();
                    portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
                    continue;
                }
                // ── Queued slot: applied on the 4-bar line, old note released on its own channel ──
                if(loadQueued>=0 && globalStep==0){
                    loadApplying=true;
                    if(loadQueued>=0){
                        int8_t sl=loadQueued, oldProf=activeProfile;
                        noteOffCur(); drm::allOff(); poly::allOff(); drmIdx=-1;
                        applyState(loadBuf);
                        if(activeProfile!=oldProf) memset(ccCache,0xFF,sizeof(ccCache));
                        ccqLoaded=false;
                        prepareStep(0,currentBpm);   // step 0 from the loaded pattern
                        loadQueued=-1; loadDoneSlot=sl;
                    }
                    loadApplying=false;
                }
                // ── REC armed while playing: at the 4-bar line send Stop, then a fresh Start ──
                if(recArm && globalStep==0){
                    recBars=recArm; recLeft=recArm*16; recActive=true; recArm=0;
                    portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; portEXIT_CRITICAL_SAFE(&timerMux);
                    clkStop();
                    noteOffCur(); drm::allOff(); poly::allOff(); drmIdx=-1;
                    mAllOff(); mStop();
                    delayMicroseconds(2000);           // let the receiver see Stop before Start
                    startPending=true;                 // golden start on the next pass, step 0 = take bar 1
                    continue;
                }

                StepEvent ev;
                portENTER_CRITICAL_SAFE(&timerMux);
                memcpy(&ev,&nextEvent,sizeof(StepEvent));
                portEXIT_CRITICAL_SAFE(&timerMux);

                fireStep(ev);
                if(recActive && recLeft>0) recLeft--;
                stepTick=0;

                globalStep=(globalStep+1)%64;
                if(globalStep==0) dinRSReset();          // a fresh status byte every 4 bars
                if(trigPhaseReset){
                    trigPhaseReset=false; globalStep=0;
                    portENTER_CRITICAL_SAFE(&timerMux);
                    tickCtr=0;
                    portEXIT_CRITICAL_SAFE(&timerMux);
                }
                if(rootShiftReq){
                    portENTER_CRITICAL_SAFE(&mux); int rq=rootShiftReq; rootShiftReq=0; portEXIT_CRITICAL_SAFE(&mux);
                    int want=constrain(rootNote+rq,24,84)-rootNote;
                    int got=want?transposePattern(want):0;
                    rootNote+=got;
                    if(got!=rq) rootLimit=true;
                }
                prepareStep(globalStep,currentBpm);
                { StepEvent nx; portENTER_CRITICAL_SAFE(&timerMux); memcpy(&nx,&nextEvent,sizeof(nx)); portEXIT_CRITICAL_SAFE(&timerMux); ccQueueLoad(nx); }
            }
        }
    }
}

// =============================================================================
// ROOT / OCTAVE — transpose instead of regenerating (all engines)
// =============================================================================

static void shiftRoot(int d){
    if(isPlaying || startPending){                  // the MIDI task applies it between steps
        portENTER_CRITICAL_SAFE(&mux); rootShiftReq=(int8_t)constrain(rootShiftReq+d,-60,60); portEXIT_CRITICAL_SAFE(&mux);
        return;
    }
    int want=constrain(rootNote+d,24,84)-rootNote;
    if(want==0) return;
    patLock(); int got=transposePattern(want); rootNote+=got; patUnlock();
    if(got!=want) uiFlash("LIMIT",C_ORG);
}

// =============================================================================
// BOOT MENU — choose the MIDI output before anything starts
//   1 / Left / Up    DIN MIDI   (TRS/DIN on Serial1, every synth)
//   2 / Right / Down USB + DIN  (FM-1 / SHRUB and the drums on USB-C, the rest on DIN)
//   Enter / Space    start.  Untouched for 3 s: starts with the last choice.
// The USB stack can only be set up at boot, hence a menu and not a key.
// =============================================================================

#ifndef KEY_ENTER
#define KEY_ENTER 0x28
#endif

static bool bootUsbAsked=false;   // 2 pressed in a build without USB-MIDI

static void drawBoot(uint8_t sel, int countdown){
    sprite.fillSprite(C_BLK);
    ui::header("BOOT", "SE-02 BRAIN v18", currentBpm, false);
    ui::text(DISP_W/2, 22, "MIDI OUTPUT", 1, ui::FG, MC_DATUM);
    const char* title[2] = {"DIN", "USB+DIN"};
    const char* sub[2]   = {"ALL SYNTHS", USBMIDI_AVAILABLE ? "FM-1 ON USB-C" : USBMIDI_WHY};
    for(int i = 0; i < 2; i++){
        int x = 6 + i * 117, y = 32, w = 111, h = 46;
        bool on = (sel == i);
        if(on) sprite.fillRect(x, y, w, h, ui::FG); else sprite.drawRect(x, y, w, h, ui::FG);
        uint16_t c = on ? ui::BG : ui::FG;
        char k[4]; snprintf(k, sizeof(k), "%d", i + 1);
        ui::text(x + 6, y + 4, k, 1, c);
        ui::text(x + w/2, y + 22, title[i], 2, c, MC_DATUM);
        ui::text(x + w/2, y + 42, sub[i], 1, c, MC_DATUM);
        if(i == 1 && !USBMIDI_AVAILABLE) for(int d = 0; d < w; d += 3) sprite.drawPixel(x + d, y + h/2, c);   // greyed out
    }
    // where things go in the selected mode
    if(!USBMIDI_AVAILABLE && bootUsbAsked){
        ui::text(DISP_W/2, 83, "USB-MIDI IS NOT IN THIS BUILD", 1, ui::FG, TC_DATUM);
    } else if(sel == OUT_USB){
        ui::text(DISP_W/2, 83, "USB: FM-1   DIN: SE02 UNO TB3", 1, ui::FG, TC_DATUM);
    } else {
        ui::text(DISP_W/2, 83, "DIN: EVERY SYNTH + DRUMS", 1, ui::FG, TC_DATUM);
    }
    char r[12] = "";
    if(countdown > 0) snprintf(r, sizeof(r), "AUTO %d", countdown);
    ui::info("1/2 SELECT  ENTER START", r[0] ? r : nullptr);
    present();
}

static uint8_t bootMenu(){
    // Keys are read like in loop() (physical keys, press edges), not with isChange():
    // the ADV keyboard chip delivers one event per update, and a press could be missed.
    Preferences p;
    p.begin("se02cfg", true); uint8_t sel = p.getUChar("out", OUT_DIN); p.end();
    if(sel > OUT_USB || !USBMIDI_AVAILABLE) sel = OUT_DIN;
    uint8_t first = sel;
    uint32_t t0 = millis(), lastDraw = 0;
    bool touched = false;
    int lastCd = -1;
    inp.init();
    while(true){
        M5Cardputer.update();
        uint32_t now = millis();
        inp.scan(now);
        if(inp.pressed('1') || inp.pressed(BTN_LEFT) || inp.pressed(BTN_UP)){ sel = OUT_DIN; touched = true; }
        if(inp.pressed('2') || inp.pressed(BTN_RIGHT) || inp.pressed(BTN_DOWN)){
            touched = true;
            if(USBMIDI_AVAILABLE) sel = OUT_USB; else bootUsbAsked = true;
        }
        if(inp.pressed((char)KEY_ENTER) || inp.pressed(' ')) break;
        uint32_t el = now - t0;
        if(!touched && el >= 4000) break;
        int cd = touched ? 0 : (int)((4000 - el + 999) / 1000);
        if(now - lastDraw > 60 || cd != lastCd){ drawBoot(sel, cd); lastDraw = now; lastCd = cd; }
        delay(5);
    }
    if(sel != first){ p.begin("se02cfg", false); p.putUChar("out", sel); p.end(); }
    // let go of Enter/Space so it doesn't start playback in loop()
    for(uint32_t t = millis(); millis() - t < 600; ){ M5Cardputer.update(); inp.scan(millis()); if(!inp.k[0].held) { bool any=false; for(int i=0;i<inp.n;i++) if(inp.k[i].held) any=true; if(!any) break; } delay(5); }
    inp.init();
    return sel;
}

// =============================================================================
// SETUP
// =============================================================================

static uint8_t blFull=128; static bool blDim=false; static uint32_t lastKeyMs=0;
static uint8_t scrRot=1; static bool rotDirty=false;   // screen rotation (1 or 3), saved when stopped

void setup(){
    // Power: 160 MHz is plenty (APB stays 80 MHz: the 40 MHz clock timer, UART and USB are unchanged).
    // Radio is never started. Speaker, amp, mic and IMU are not used, so they are never set up:
    // the ES8311 stays in its power-down reset state and the BMI270 in suspend.
    setCpuFrequencyMhz(160);
    auto cfg=M5.config();
    cfg.internal_spk=false; cfg.internal_mic=false; cfg.internal_imu=false; cfg.internal_rtc=false;
    M5Cardputer.begin(cfg,true);
    // Screen orientation: stored (Fn+O flips it 180 degrees). Library versions differ in the
    // panel's rotation offset, so landscape is checked, and the choice is kept in flash.
    { Preferences p; p.begin("se02cfg", true); scrRot = p.getUChar("rot", 1); p.end(); }
    if(scrRot != 1 && scrRot != 3) scrRot = 1;
    M5Cardputer.Display.setRotation(scrRot);
    if(M5Cardputer.Display.width() < M5Cardputer.Display.height()){            // came out portrait: the other axis
        for(uint8_t r = 0; r < 4; r++){ M5Cardputer.Display.setRotation(r); if(M5Cardputer.Display.width() > M5Cardputer.Display.height()){ scrRot = r; break; } }
    }
    M5Cardputer.Display.fillScreen(C_BLK);
    sprite.createSprite(DISP_W,DISP_H);
    sprite.setTextDatum(TL_DATUM);

    // ── MIDI output chosen at boot (USB stack can only start now) ──
    outMode = bootMenu();
    if(outMode == OUT_USB){ usbmidi::begin(); usbOut = usbmidi::send; }

    Serial.begin(115200);
    MIDI_SERIAL.begin(MIDI_BAUD,SERIAL_8N1,MIDI_PIN_RX,MIDI_PIN_TX);
    delay(50);
    memset(ccCache,0xFF,sizeof(ccCache));
    timbre.reset();
    inp.init();
    rng.seed(esp_random());
    melEng.safeInit();
    regeneratePattern();
    prepareStep(0,internalBpm);
    patMx=xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(MidiTaskFn,"MIDI",8192,NULL,configMAX_PRIORITIES-1,&midiTask,0);
    vTaskPrioritySet(NULL,configMAX_PRIORITIES-2);
    blFull=M5Cardputer.Display.getBrightness(); if(blFull<32) blFull=128;
    renderUI();
}

// Battery: one ADC read every 5 s (tens of microseconds), smoothed, mapped with a Li-ion curve.
// While charging over USB the voltage reads high, so the icon shows near full.
static int batPercent(int mv){
    static const int16_t V[] = {3300,3500,3600,3700,3750,3800,3850,3900,4000,4100,4150};
    static const int8_t  P[] = {   0,   5,  10,  20,  30,  45,  55,  65,  80,  93, 100};
    if(mv <= V[0]) return 0;
    for(int i = 1; i < 11; i++) if(mv <= V[i]) return P[i-1] + (P[i]-P[i-1]) * (mv - V[i-1]) / (V[i] - V[i-1]);
    return 100;
}
static void batteryPoll(uint32_t now){
    static uint32_t last = 0;
    if(last && now - last < 5000) return;
    last = now;
    int mv = M5.Power.getBatteryVoltage();
    if(mv < 2500 || mv > 5000) return;              // no battery / bad reading
    batMv = batMv ? (int16_t)((batMv * 3 + mv) / 4) : (int16_t)mv;
    batPct = (int8_t)batPercent(batMv);
}

// Backlight: dims after 30 s without a key, any key brings it back (the key still works).
static constexpr uint8_t  BL_DIM=12;
static constexpr uint32_t BL_IDLE_MS=30000;
static void backlight(uint32_t now, bool key){
    if(key){ lastKeyMs=now; if(blDim){ blDim=false; M5Cardputer.Display.setBrightness(blFull); } }
    else if(!blDim && now-lastKeyMs>BL_IDLE_MS){ blDim=true; M5Cardputer.Display.setBrightness(BL_DIM); }
}

// =============================================================================
// MAIN LOOP
// =============================================================================

void loop(){
    static uint32_t lastFrame=0;
    uint32_t now=millis();
    if(now-lastFrame<FRAME_TIME_MS){vTaskDelay(1);return;}   // idle core 1 between frames (taskYIELD never let it sleep)
    lastFrame=now;

    M5Cardputer.update();
    inp.scan(now);
    backlight(now, inp.anyPressed() || inp.modFn || inp.modShift || inp.modCtrl);
    batteryPoll(now);

    bool drums=(engine==ENGINE_DRUMS), pitched=!drums;
    bool fn=inp.modFn, sh=inp.modShift, ct=inp.modCtrl, plain=!fn&&!sh&&!ct;

    // ── Load confirmation: Ctrl+1..8 arms a slot, Enter loads it, anything else cancels ──
    if(loadArm>=0){
        if(inp.pressed((char)KEY_ENTER)){ int sl=loadArm; loadArm=-1; loadSlot(sl); }
        else if(now-loadArmT>4000 || (inp.anyPressed() && !ct)){ loadArm=-1; uiFlash("CANCEL"); }
    }

    // ── Shift+1..8 save, Ctrl+1..8 load (with confirmation) ──
    if((sh||ct) && !fn){
        for(int i=0;i<8;i++){
            if(!inp.pressed('1'+i)) continue;
            if(sh){ saveSlot(i); }
            else  { loadArm=(int8_t)i; loadArmT=now; }
        }
    }

    // ── R: record a 4-bar loop into the next sequencer, Shift+R: 8 bars, R again: cancel ──
    if(!fn && !ct && inp.pressed('r')){
        uint8_t bars = sh ? 8 : 4;
        if(recActive || recArm){
            recArm=0; recActive=false; uiFlash("REC OFF");
        } else if(isPlaying){
            recArm=bars; uiFlash(sh ? "REC 8 ARMED" : "REC 4 ARMED");
        } else {
            recBars=bars; recLeft=bars*16; recActive=true; recArm=0;
            clkStop();
            portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; tickCtr=0; stepPending=false; portEXIT_CRITICAL_SAFE(&timerMux);
            portENTER_CRITICAL_SAFE(&mux); isPlaying=true; portEXIT_CRITICAL_SAFE(&mux);
            globalStep=0; startPending=true;
            uiFlash(sh ? "REC 8 BARS" : "REC 4 BARS");
        }
    }
    if(recDone){ recDone=false; uiFlash("REC DONE"); }
    if(loadDoneSlot>=0){ char m[14]; snprintf(m,sizeof m,"LOADED %d",loadDoneSlot+1); loadDoneSlot=-1; uiFlash(m); }
    if(rootLimit){ rootLimit=false; uiFlash("LIMIT",C_ORG); }
    if(loadQueued>=0 && !isPlaying && !startPending && !loadApplying){   // stopped before the phrase line
        int sl=loadQueued; loadQueued=-1; patLock(); applyState(loadBuf); patUnlock();
        char m[14]; snprintf(m,sizeof m,"LOADED %d",sl+1); uiFlash(m);
    }
    commitSaves();
    if(rotDirty && !isPlaying && !startPending){ Preferences p; p.begin("se02cfg", false); p.putUChar("rot", scrRot); p.end(); rotDirty=false; }

    // ── 1..9 engines, 0 drums ──
    if(plain){
        static const char EK[ENGINE_COUNT] = {'1','2','3','4','5','6','7','8','9','0'};
        for(int e=0;e<ENGINE_COUNT;e++){
            if(!inp.pressed(EK[e]) || engine==(Engine)e) continue;
            if(e==ENGINE_DRUMS) profilePending=-1;
            engine=(Engine)e; trigRegen=true; uiFlash(ENG_LONG[e]);
        }
        drums=(engine==ENGINE_DRUMS); pitched=!drums;
    }

    // ── Fn layer: rarely used settings (hold Fn = key map on screen) ──
    if(fn){
        if(inp.repeat('[',&inp.rBD,now,300,50)) latencyComp=constrain(latencyComp-LAT_STEP,LAT_MIN,LAT_MAX);
        if(inp.repeat(']',&inp.rBU,now,300,50)) latencyComp=constrain(latencyComp+LAT_STEP,LAT_MIN,LAT_MAX);
        if(inp.pressed('r')){ latencyComp=0; uiFlash("LAT 0"); }
        if(inp.pressed('m')){ isMuteCC=!isMuteCC; uiFlash(isMuteCC?"CC OFF":"CC ON"); }
        if(inp.pressed('o')){                                   // flip the screen 180 degrees
            scrRot = (uint8_t)((scrRot + 2) & 3);
            M5Cardputer.Display.setRotation(scrRot);
            presentInvalidate(); rotDirty = true; uiFlash("ROTATE");
        }
    }

    if(plain){
        // ── Space: play / stop (Golden Sync) ──
        if(inp.pressed(' ')){
            portENTER_CRITICAL_SAFE(&mux);
            isPlaying=!isPlaying; bool p=isPlaying;
            portEXIT_CRITICAL_SAFE(&mux);
            recArm=0; recActive=false;
            if(p){
                clkStop();
                portENTER_CRITICAL_SAFE(&timerMux);
                allowClock=false; tickCtr=0; stepPending=false;
                portEXIT_CRITICAL_SAFE(&timerMux);
                globalStep=0; startPending=true;
                uiFlash("PLAY");
            } else {
                portENTER_CRITICAL_SAFE(&timerMux);
                allowClock=false;
                portEXIT_CRITICAL_SAFE(&timerMux);
                clkStop(); stopPending=true;
                uiFlash("STOP");
            }
        }

        // ── V: generate ──
        if(inp.pressed('v')){ trigFresh=true; uiFlash("NEW"); }

        // ── B: undo / redo the last V, F or scale change ──
        if(inp.pressed('b')){
            if(canUndo()){ trigUndo=true; uiFlash("UNDO"); } else uiFlash("NO UNDO");
        }

        // ── F: flux (keep the idea, vary it) ──
        if(inp.pressed('f')){ trigFlux=true; uiFlash("FLUX"); }

        // ── Z: style / genre / mode / scene (engines 6..9: the same idea re-rendered, undoable) ──
        if(inp.pressed('z')){
            switch(engine){
                case ENGINE_DRUMS:   drm::genre=(drm::genre+1)%drm::GENRE_N; trigRegen=true; uiFlash(drm::GENRES[drm::genre].name); break;
                case ENGINE_BASS:    curBassGen=(BassGen)(((int)curBassGen+1)%BG_COUNT); trigRegen=true; uiFlash(BG_NAMES[curBassGen]); break;
                case ENGINE_ELECTRO: elStyle=(uint8_t)((elStyle+1)%3); trigRegen=true; uiFlash(EL_NAMES[elStyle]); break;
                case ENGINE_TURING:  tm.range=(uint8_t)((tm.range+1)%3); trigRescale=true; { char b[12]; snprintf(b,sizeof b,"RANGE %d OCT",tm.range+1); uiFlash(b); } break;
                case ENGINE_ARP:     arp.fig=(uint8_t)((arp.fig+1)%ARP_FIG_N); trigRescale=true; uiFlash(ARP_FIGS[arp.fig].name); break;
                case ENGINE_STABS:   stb.colour=(uint8_t)((stb.colour+1)%4); trigRescale=true; uiFlash(STB_COLOURS[stb.colour]); break;
                case ENGINE_PAD:     pad.scene=(uint8_t)((pad.scene+1)%4); trigRescale=true; uiFlash(PAD_SCENES[pad.scene]); break;
                default: break;
            }
        }

        // ── E: scale (every pitched engine; the pattern stays, its notes move into the new scale) ──
        if(inp.pressed('e') && pitched){
            curScale=(Scale)(((int)curScale+1)%SC_COUNT);
            trigRescale=true; uiFlash(SC_NAMES[curScale]);
        }

        // ── X: the engine's own switch ──
        if(inp.pressed('x')){
            if(engine==ENGINE_ML185){ ml185_legacy=!ml185_legacy; trigRegen=true; uiFlash(ml185_legacy?"RAW":"SCALE"); }
            else if(engine==ENGINE_ARP){ arp.slow=!arp.slow; trigRescale=true; uiFlash(arp.slow?"RATE 1/8":"RATE 1/16"); }
            else if(engine==ENGINE_PAD){ pad.entry=(uint8_t)((pad.entry+1)%4); trigRescale=true; char b[14]; snprintf(b,sizeof b,"ENTRY %s",PAD_ENTRY[pad.entry]); uiFlash(b); }
        }

        // ── C: drum complexity 0..100 ──
        if(inp.pressed('c') && drums){
            drm::complexity=(drm::complexity+20)%120; trigRegen=true;
            char b[12]; snprintf(b,sizeof(b),"CPLX %d",drm::complexity); uiFlash(b);
        }

        // ── Tab: target synth ──
        if(inp.pressed((char)KEY_TAB) && pitched){
            int cur=(profilePending>=0)?profilePending:activeProfile;
            int nx=(cur+1)%NUM_PROFILES;
            profilePending=(int8_t)nx;
            uiFlash(PROFILES[nx].name);
        }

        // ── M: mute all ──
        if(inp.pressed('m')){ isMuteAll=!isMuteAll; uiFlash(isMuteAll?"MUTE":"UNMUTE"); }

        // ── - / = : octave down / up (one key, no modifier) ──
        if(pitched){
            if(inp.repeat('-',&inp.rOD,now,400,200)){ uiFlash("OCT-"); shiftRoot(-12); }
            if(inp.repeat('=',&inp.rOU,now,400,200)){ uiFlash("OCT+"); shiftRoot(12); }
        }

        // ── Up / Down: energy ──
        if(inp.repeat(BTN_UP,  &inp.rUp,now,250,40)){ rawEnergy=constrain(rawEnergy+2,0,127); if(drums) trigRegen=true; }
        if(inp.repeat(BTN_DOWN,&inp.rDn,now,250,40)){ rawEnergy=constrain(rawEnergy-2,0,127); if(drums) trigRegen=true; }

        // ── Left / Right: root (pitched), genre (drums) ──
        for(int dir=-1; dir<=1; dir+=2){
            bool hit = (dir<0) ? inp.repeat(BTN_LEFT,&inp.rLt,now,300,80) : inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80);
            if(!hit) continue;
            if(drums){ drm::genre=(drm::genre+drm::GENRE_N+dir)%drm::GENRE_N; trigRegen=true; uiFlash(drm::GENRES[drm::genre].name); }
            else shiftRoot(dir);
        }

        // ── [ ] : BPM ──
        if(inp.repeat(']',&inp.rBU,now,300,60)){internalBpm=constrain(internalBpm+1,40,300); currentBpm=internalBpm; clkUpdate(internalBpm);}
        if(inp.repeat('[',&inp.rBD,now,300,60)){internalBpm=constrain(internalBpm-1,40,300); currentBpm=internalBpm; clkUpdate(internalBpm);}
    }

    // ── Stopped: apply pattern requests now, so the screen is up to date ──
    // (while playing, prepareStep() on the MIDI task does this)
    if(!isPlaying && !startPending){ patLock(); processPatternTriggers(false); patUnlock(); }

    // ── UI refresh ──
    static int16_t uiPRec=-1; static int8_t uiPBat=-2; int16_t recSig=recActive?recLeft:(recArm?1000+recArm:(loadQueued>=0?2000+loadQueued:(slotDirty?3000:-1)));
    bool dirty=(batPct!=uiPBat||recSig!=uiPRec||currentBpm!=uiPB||globalStep!=uiPS||energy!=uiPE||rootNote!=uiPR
                ||(int)engine!=uiMode||latencyComp!=uiPL||activeProfile!=uiProf||flashMsg[0]!=0
                ||inp.modFn||loadArm>=0||saveFlash);
    if(dirty){
        renderUI();
        uiPBat=batPct; uiPRec=recSig; uiPB=currentBpm; uiPS=globalStep; uiPE=energy; uiPR=rootNote;
        uiMode=(int)engine; uiPL=latencyComp; uiProf=activeProfile;
    }
}
