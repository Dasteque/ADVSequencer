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

// Bluetooth MIDI needs the NimBLE-Arduino library (h2zero, Library Manager).
// The Arduino IDE adds a library to the build only when it sees a plain
// #include of it in the sketch, so it is included here. No library installed?
// Set SE02_BLE to 0 and the rest builds without Bluetooth.
#ifndef SE02_BLE
#define SE02_BLE 1
#endif
#if SE02_BLE
#include <NimBLEDevice.h>
#endif
#include "Definitions.h"
#include "Sequencer.h"
#include "UsbMidi.h"
#include "BleMidi.h"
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
static uint8_t ratN = 0, ratVel = 0, ratGate = 0; static int ratNote = -1;   // ML-185 ratchet: hits in this 16th, their velocity and length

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
    if(lineEngine() && (shrubTarget() || shrub303())){   // SHRUB: the preset stays, only cutoff and resonance move
        const uint8_t cc[2]={pCutoff(),pRes()}, v[2]={ev.ccCutoff,ev.ccEmphasis};
        for(int i=0;i<2;i++){ if(cc[i]>=CC_CACHE_SIZE) continue; ccqCC[ccqN]=cc[i]; ccqV[ccqN]=v[i]&0x7F; ccqN++; }
        return;
    }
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
    ratN=0;                                   // a ratchet never runs into the next step
    bool synMute=false, yield=false;
    if(grooveMode){                           // groovebox: drums and bass on their own channels, then the synth part
        int gs=globalStep&63;
        grv::uiStep=gs;
        if(grv::mute[grv::W_DRM]) drm::allOff(); else drm::fire(gs);
        drmIdx=gs; drmTick=0;
        grv::bassFire(gs);
        if(jiantMode) jnt::fire(gs);              // JIANT: chords, arp, acid on tracks 4..6
        synMute=grv::mute[grv::W_SYN];
        yield=grv::synthYield(gs);
    }
    if(engine==ENGINE_DRUMS){                 // SHRUB drums: every lane of the step, own channel
        noteOffCur();
        drm::fire(ev.idx); drmIdx=ev.idx; drmTick=0;
        return;
    }
    if(!grooveMode && drm::onMask) drm::allOff();   // left the drum engine mid-step
    if(isPolyEngine(engine)){                 // chords: the poly player, own NoteOff timers
        noteOffCur();
        if(isMuteAll){ poly::allOff(); return; }
        if(synMute) return;                   // muted part: no new chord, the sounding ones finish
        poly::fire(ev.idx, energy);
        return;
    }
    if(poly::active()) poly::allOff();        // left a chord engine
    if(isMuteAll){ noteOffCur(); return; }
    if(!ev.trigger || synMute || yield){ if(gateLeft==0) noteOffCur(); return; }   // rest = silence, unless a long note is still in its gate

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
    ratNote = ev.note; ratN = ev.ratchet; ratVel = (uint8_t)(ev.velocity*3/4); ratGate = ev.ratchet ? (uint8_t)(6/ev.ratchet - 1) : 0;
    if(ratN){ gateLeft = ratGate; }
}

// =============================================================================
// SAVE / LOAD (8 slots, CRC32 verified)
// =============================================================================

// (struct SavedState lives in Sequencer.h: the Arduino IDE puts its generated prototypes
//  above the first function of this file, so a type used in a signature can't be declared here)

static SavedState slotRam[8];   // slots saved while playing (bit set in slotDirty)
static SavedState loadBuf;      // the slot waiting to be applied
static grv::GrvState grvSlotRam[8], grvLoadBuf;
static int8_t grvOctRam[8], grvOctLoad=0;
static MlState mlSlotRam[8], mlLoadBuf; static bool mlLoadOk=false;
static GridsSave gdSlotRam[8], gdLoadBuf; static bool gdLoadOk=false;
static GridsSave gridsNow(){ GridsSave g{drm::gx, drm::gy, drm::gChaos, (uint8_t)drm::gEuclid, {drm::gLen[0], drm::gLen[1], drm::gLen[2]}}; return g; }   // ML-185 stages, their own key (mr_n)
static jnt::JState jtSlotRam[8], jtLoadBuf; static bool jtLoadOk=false;   // JIANT mode: tracks 4..6 (their own key, jt_n)
static inline const char* slotNs(){ return jiantMode ? "se02jt" : grooveMode ? "se02gb" : "se02v9"; }   // the groovebox and JIANT keep their own 8 slots

static void captureState(SavedState &s){
    s.energy_s=rawEnergy; s.rootNote_s=rootNote; s.bpm_s=internalBpm;
    s.scale_s=(int8_t)curScale; s.engine_s=(int8_t)engine;
    s.bassGen_s=(int8_t)curBassGen; s.profile_s=(int8_t)activeProfile;
    s.ml185_legacy_s=(int8_t)(10+ml185Mode);          // 10+: the 3-way mode (older slots: 1 RAW / 0 SCALE)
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
    prefs.begin(slotNs(),false); prefs.putBytes(key,&s,sizeof(s));
    snprintf(key,sizeof(key),"mr_%d",slot); prefs.putBytes(key,&mlSlotRam[slot],sizeof(mlSlotRam[slot]));
    snprintf(key,sizeof(key),"gd_%d",slot); prefs.putBytes(key,&gdSlotRam[slot],sizeof(gdSlotRam[slot]));
    if(grooveMode){ snprintf(key,sizeof(key),"gv_%d",slot); prefs.putBytes(key,&grvSlotRam[slot],sizeof(grv::GrvState));
                    snprintf(key,sizeof(key),"go_%d",slot); prefs.putChar(key,grvOctRam[slot]); }
    if(jiantMode){ snprintf(key,sizeof(key),"jt_%d",slot); prefs.putBytes(key,&jtSlotRam[slot],sizeof(jnt::JState)); }
    prefs.end();
}

// Stopped: straight to flash. Playing: RAM now, flash at Stop (shown as "SAVED n*").
static void saveSlot(int slot){
    captureState(slotRam[slot]); grvSlotRam[slot]=grv::g; grvOctRam[slot]=grv::bOct; mlSlotRam[slot]=ml; gdSlotRam[slot]=gridsNow(); jtSlotRam[slot]=jnt::j;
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
    if(slotDirty & (1u<<slot)){ s=slotRam[slot]; grvLoadBuf=grvSlotRam[slot]; grvOctLoad=grvOctRam[slot]; mlLoadBuf=mlSlotRam[slot]; mlLoadOk=true; gdLoadBuf=gdSlotRam[slot]; gdLoadOk=true; jtLoadBuf=jtSlotRam[slot]; jtLoadOk=true; return 0; }
    char key[12]; snprintf(key,sizeof(key),"se_%d",slot);
    int r=1;
    prefs.begin(slotNs(),true);
    if(prefs.isKey(key)){
        if(prefs.getBytesLength(key)!=sizeof(s)) r=2;
        else if(prefs.getBytes(key,&s,sizeof(s))!=sizeof(s)) r=3;
        else r = (crc32_le(0,(uint8_t*)&s,sizeof(s)-4)==s.crc) ? 0 : 3;
        { char mk[12]; snprintf(mk,sizeof(mk),"mr_%d",slot);
          mlLoadOk = prefs.getBytesLength(mk)==sizeof(mlLoadBuf) && prefs.getBytes(mk,&mlLoadBuf,sizeof(mlLoadBuf))==sizeof(mlLoadBuf);
          snprintf(mk,sizeof(mk),"gd_%d",slot);
          gdLoadOk = prefs.getBytesLength(mk)==sizeof(gdLoadBuf) && prefs.getBytes(mk,&gdLoadBuf,sizeof(gdLoadBuf))==sizeof(gdLoadBuf); }
        if(r==0 && grooveMode){
            snprintf(key,sizeof(key),"gv_%d",slot);
            if(prefs.getBytesLength(key)!=sizeof(grv::GrvState) || prefs.getBytes(key,&grvLoadBuf,sizeof(grv::GrvState))!=sizeof(grv::GrvState)) r=2;
            snprintf(key,sizeof(key),"go_%d",slot); grvOctLoad=(int8_t)constrain((int)prefs.getChar(key,0),-2,2);
        }
        if(r==0 && jiantMode){
            snprintf(key,sizeof(key),"jt_%d",slot);
            jtLoadOk = prefs.getBytesLength(key)==sizeof(jnt::JState) && prefs.getBytes(key,&jtLoadBuf,sizeof(jnt::JState))==sizeof(jnt::JState);
        }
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
    ml185Mode = s.ml185_legacy_s>=10 ? (uint8_t)constrain(s.ml185_legacy_s-10,0,M185_N-1) : (s.ml185_legacy_s ? M185_RAW : M185_SCALE);
    latencyComp=s.latency_s;
    memcpy(pattern,s.pat_s,sizeof(pattern));
    melEng.stepsA=s.melStepsA; melEng.hitsA=s.melHitsA;
    melEng.stepsB=s.melStepsB; melEng.hitsB=s.melHitsB;
    melEng.phase=s.melPhase;
    memcpy(melEng.notePool,s.melPool,sizeof(melEng.notePool));
    melEng.sanitize();
    memcpy(bassEnd,s.bassEnd_s,sizeof(bassEnd)); bassEndOn=s.bassEndOn_s; bassRiff=s.bassRiff_s;
    memcpy(bassN,s.bassN_s,sizeof(bassN)); memcpy(bassF,s.bassF_s,sizeof(bassF)); memcpy(bassN4,s.bassN4_s,sizeof(bassN4)); memcpy(bassF4,s.bassF4_s,sizeof(bassF4));
    if(gdLoadOk){ drm::gx=gdLoadBuf.x&127; drm::gy=gdLoadBuf.y&127; drm::gChaos=gdLoadBuf.chaos&127; drm::gEuclid=gdLoadBuf.euclid!=0; for(int k=0;k<3;k++) drm::gLen[k]=(uint8_t)constrain(gdLoadBuf.len[k],1,32); }
    drm::seed=s.drmSeed_s; drm::poolSeed=s.drmPool_s; drm::genre=constrain((int)s.drmGenre_s,0,drm::GENRE_N-1); drm::complexity=s.drmCplx_s;
    { GenState g; memcpy(&g,&s.gen_s,sizeof g); genRestore(g); }
    if(engine==ENGINE_DRUMS) trigRegen=true;      // drums rebuild from their seeds (deterministic)
    if(grooveMode){                               // groovebox: SHRUB's voices, drums and bass from their seeds
        uint8_t w=grv::g.win; grv::g=grvLoadBuf; grv::g.win=w; grv::bOct=grvOctLoad;
        activeProfile=grv::PROF_SYN; drm::regen(); grv::syncProg(); grv::scene(); grv::lastSig=0; grv::undoOk=false;
        if(jiantMode && jtLoadOk){ jnt::j=jtLoadBuf; for(int t=0;t<jnt::T_N;t++) jnt::j.oct[t]=(int8_t)constrain((int)jnt::j.oct[t],-2,2); jnt::render(); jnt::undoOk=false; }
    }
    if(engine==ENGINE_ML185){                     // ML-185: its raw pattern (older slots: the saved notes become it)
        if(mlLoadOk){ ml=mlLoadBuf; mlOk=true; mlRender(rootNote); } else mlFromPattern(rootNote);
    }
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

// =============================================================================
// MANUAL MODE (I, same switch as Fn+M "CC OFF"): no automation at all, the sequencer
// sends only notes and their velocity. Energy is then a hand on the filter: Up / Down
// or the tilt send the cutoff (SHRUB: the energy curve of the part, closed at 0;
// other synths: the energy as the CC; groovebox: the 303 voice's BASS CUT too),
// only when it changes. Runs on the MIDI task, so it never races the sequencer's sends.
// =============================================================================
static volatile bool manualReset = false;
static void manualCutService(){
    static int lastS = -1, lastB = -1, lastE = -1; static uint16_t lastH = 0; static bool armed = false;
    if(!isMuteCC){ armed = false; return; }
    int e = rawEnergy, cs = -1, cb = -1;
    if((engine != ENGINE_DRUMS || grooveMode) && pCutoff() < CC_CACHE_SIZE)
        cs = shrubTarget() ? (int)cutClamp(cutAtEnergy(e, (float)max(12, (int)cutRule().enRange))) : e;   // by hand: at least an octave above the base too
    if(jiantMode){                                  // JIANT: the window's track (DRM: every melodic track), CC102
        if(manualReset || !armed){ manualReset = false; armed = true; lastE = e; lastH = energyHand; return; }
        uint16_t h = energyHand;
        if(h == lastH || e == lastE){ lastE = e; lastH = h; return; }
        lastE = e; lastH = h;
        int v = 25 + e * 95 / 127;                  // 0: 25 (nearly closed), 64: 73, 127: 120
        int w = grv::g.win;
        if(w == grv::W_DRM){ for(int t = 2; t <= 6; t++) jnt::cutByHand((uint8_t)t, v); }
        else jnt::cutByHand(grv::WIN_TRACK[w], v);
        return;
    }
    if(grooveMode)
        cb = constrain(e >= 64 ? grv::tone().cut + e / 3 : grv::tone().cut + 21 - (64 - e) * 51 / 64, 0, 127);
    if(manualReset || !armed){ manualReset = false; armed = true; lastS = cs; lastB = cb; lastE = e; lastH = energyHand; return; }   // switching to manual sends nothing
    // Only the hand (Up / Down, tilt) moves the filter. A new engine, mode, pattern, style or a
    // loaded slot shifts the curve or the energy, but sends nothing: it goes out with the next move.
    uint16_t h = energyHand;
    if(h == lastH || e == lastE){ lastS = cs; lastB = cb; lastE = e; lastH = h; return; }
    lastE = e; lastH = h;
    if(cs >= 0 && cs != lastS){ ccCache[pCutoff()] = 0xFF; mCC(pCutoff(), (uint8_t)cs); poly::lastCut = (uint8_t)cs; lastS = cs; }
    if(cb >= 0 && cb != lastB){ midiSend(grv::basBus(), (uint8_t)(0xB0 | grv::basCh()), 115, (uint8_t)cb, 3); grv::bcc[115] = (int16_t)cb; lastB = cb; }
}

// =============================================================================
// ONE CLOCK TICK / ONE 16th — shared by our own clock (timer) and the recorder's
// clock in REC (R): NoteOffs, rolls, ratchets, CCs; then the step and the next one.
// =============================================================================
static void tickWork(bool live){
    // Gate timer: NoteOff after N ticks (before the next step fires)
    if(gateLeft>0 && --gateLeft==0) noteOffCur();
    if((engine==ENGINE_DRUMS || grooveMode) && drmIdx>=0 && drmTick<5) drm::tick(++drmTick, drmIdx);   // NoteOffs, rolls
    poly::tick();                                           // chord NoteOffs
    stepTick++;
    if(ratN && curNote<0 && stepTick<6 && (stepTick % (6/ratN))==0){   // ML-185 ratchet: the next hit of the 16th
        int n=ratNote; mNoteOn((uint8_t)n,ratVel); curNote=n; gateLeft=ratGate;
        if(stepTick + 6/ratN >= 6) ratN=0;
    }
    if(grooveMode && stepTick<6) grv::tick(stepTick);         // bass NoteOffs and its CCs
    if(jiantMode && stepTick<6) jnt::tick(stepTick, grv::uiStep);   // JIANT tracks 4..6: NoteOffs, 32nds, filters
    if(isPolyEngine(engine)){ if(live && stepTick<6) polyMotion(globalStep, stepTick); }
    else if(engine!=ENGINE_DRUMS){
        if(stepTick>=4) ccQueueRun(5);                        // look-ahead CCs: ticks 4 and 5 (up to 10)
        else if(live) shrubMotion(globalStep, stepTick);   // SHRUB movement: ticks 1..3
    }
}
static void loadWork(){
    // ── Queued slot: applied on the 4-bar line, old note released on its own channel ──
    if(loadQueued>=0 && globalStep==0){
        loadApplying=true;
        if(loadQueued>=0){
            int8_t sl=loadQueued, oldProf=activeProfile;
            noteOffCur(); drm::allOff(); poly::allOff(); grv::allOff(); jnt::allOff(); drmIdx=-1;
            applyState(loadBuf);
            if(activeProfile!=oldProf) memset(ccCache,0xFF,sizeof(ccCache));
            ccqLoaded=false;
            prepareStep(0,currentBpm);   // step 0 from the loaded pattern
            loadQueued=-1; loadDoneSlot=sl;
        }
        loadApplying=false;
    }
}
static void stepWork(){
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

// =============================================================================
// REC (R): FOLLOW THE RECORDER'S CLOCK
// Short R stops our clock and waits for the recorder (FM-1, a DAW, a sequencer) to send
// MIDI clock and Start, on USB, DIN (TRS MIDI IN, if your breakout has one) or Bluetooth.
// After Start, every clock that comes in is one of our ticks: 6 make a 16th. With COUNT-IN
// the first 96 clocks (one bar: the recorder's count-in) only count; then REC_LEN bars play,
// and after the last step's last tick everything goes quiet (and, if asked, Stop goes out).
// Nothing drifts: there is no clock of ours, only theirs. Our own clock isn't sent meanwhile.
// =============================================================================
static uint32_t xLastUs = 0, xSumUs = 0; static uint8_t xSumN = 0;
static void xQuiet(){ noteOffCur(); drm::allOff(); poly::allOff(); grv::allOff(); jnt::allOff(); drmIdx=-1; ratN=0; uiStepIdx=-1; mAllOff(); }
static void xFinish(bool stopOut, uint8_t why){
    xQuiet(); if(stopOut) mStop();
    portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
    recActive=false; xRec=XR_OFF; xIdx=-1; xDone=why;
    currentBpm=internalBpm; globalStep=0; stepTick=0; prepareStep(0,currentBpm);
}
static void xByte(uint8_t b){
    if(xRec==XR_OFF) return;
    if(b==0xFA || b==0xFB){                              // Start (or Continue): bar 1 begins with the next clock
        if(xRec==XR_RUN){ xQuiet(); portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux); }
        globalStep=0; stepTick=0; dinRSReset(); ccqLoaded=false;
        prepareStep(0,currentBpm);
        recBars=REC_LEN[recLenIdx]; recLeft=recBars*16; recActive=false;
        xIdx=-1; xLastUs=0; xSumUs=0; xSumN=0; xRec=XR_RUN;
        return;
    }
    if(b==0xFC){ if(xRec==XR_RUN) xFinish(false, 2); return; }   // the recorder stopped: so do we
    if(b!=0xF8 || xRec!=XR_RUN) return;
    uint32_t now=micros();                               // the recorder's tempo, for the screen and the tails
    if(xLastUs){ uint32_t d=now-xLastUs; if(d>1000 && d<250000){ xSumUs+=d; if(++xSumN>=24){ currentBpm=constrain((int)(2500000.0f/(xSumUs/24.0f)+0.5f),20,400); xSumUs=0; xSumN=0; } } }
    xLastUs=now;
    xIdx++;
    int rel=xIdx-xCountTicks();
    if(rel<0) return;                                    // the count-in bar
    int total=recBars*96;
    if(rel==0){                                          // bar 1, step 1
        portENTER_CRITICAL_SAFE(&mux); isPlaying=true; portEXIT_CRITICAL_SAFE(&mux);
        recActive=true; stepWork(); return;
    }
    tickWork(true);
    if(rel>=total){ xFinish(recEndStop!=0, 1); return; }   // after the last step's last tick
    if(rel%6==0){ loadWork(); stepWork(); }
}
static void xService(){
    if(xCancelReq){ xCancelReq=false; if(xRec!=XR_OFF) xFinish(false, 0); }
    if(xRecReq && !stopPending && !startPending){        // armed: our clock is already stopped
        xRecReq=false;
        portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; tickCtr=0; stepPending=false; portEXIT_CRITICAL_SAFE(&timerMux);
        clkStop();
        while(MIDI_SERIAL.available()>0) MIDI_SERIAL.read();    // nothing stale
        xinT=xinH; usbmidi::readRT([](uint8_t){});
        xIdx=-1; xRec=XR_WAIT;
    }
    if(xRec==XR_OFF){                                    // not following: what comes in is dropped
        while(MIDI_SERIAL.available()>0) MIDI_SERIAL.read();
        xinT=xinH; usbmidi::readRT([](uint8_t){});
        return;
    }
    while(xinT!=xinH){ uint8_t b=xinBuf[xinT]; xinT=(uint8_t)((xinT+1)&63); xByte(b); }
    for(int k=0;k<64 && MIDI_SERIAL.available()>0;k++){ int b=MIDI_SERIAL.read(); if(b>=0xF8) xByte((uint8_t)b); }
    usbmidi::readRT([](uint8_t b){ xByte(b); });
}

static void MidiTaskFn(void* param) {
    clkInit(internalBpm);                   // here, so the timer interrupt is on core 0 with this task
    prepareStep(0,currentBpm);

    while(true){
        xService();                                      // REC (R): the recorder's clock, if we follow it
        // Drum kit levels/knobs: a couple of messages per pass, never blocking the clock
        if(engine==ENGINE_DRUMS || grooveMode) drm::serviceKit(2);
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

        // ── AUTO switched on (I / Fn+M): the whole automation picture goes out fresh ──
        { static bool wasManual = true;
          if(wasManual && !isMuteCC){
              memset(ccCache,0xFF,sizeof(ccCache)); ccqLoaded=false;
              if(grooveMode) grv::resetCC();
              if(engine!=ENGINE_DRUMS) shrubScene();
          }
          wasManual = isMuteCC; }
        manualCutService();

        // ── SHRUB preset (P window): Program Change on SHRUB's synth channel, then our CCs again ──
        if(pcPending>=0){
            int pc=pcPending; pcPending=-1;
            int sp=-1; for(int i=0;i<NUM_PROFILES;i++) if(PROFILES[i].flags & PF_SHRUB){ sp=i; break; }
            if(sp>=0){
                uint8_t pch = jiantMode ? grv::WIN_TRACK[grv::g.win] : PROFILES[sp].ch;   // JIANT: the window's track
                midiSend(fm1Bus(), (uint8_t)(0xC0 | ((pch-1)&0x0F)), (uint8_t)pc, 0, 2);
                memset(ccCache,0xFF,sizeof(ccCache)); ccqLoaded=false;   // the new preset has its own knobs: ours go again
                if(grooveMode) grv::resetCC();
                if(engine!=ENGINE_DRUMS) shrubScene();
            }
        }

        // ── STOP (before START: Space twice before this task ran = stop, then a clean start) ──
        // ── Settings > MIDI: a new channel. What sounds stops on the old one, CCs go out again. ──
        if(chReqSyn >= 0 || chReqDrm >= 0){
            noteOffCur(); drm::allOff(); poly::allOff(); ratN=0;
            if(chReqSyn >= 0){ mAllOff(); chSyn = (uint8_t)chReqSyn; chReqSyn = -1; memset(ccCache,0xFF,sizeof(ccCache)); ccqLoaded=false; if(!isMuteCC && engine!=ENGINE_DRUMS) shrubScene(); }
            if(chReqDrm >= 0){ drm::cc(123, 0); chDrm = (uint8_t)chReqDrm; chReqDrm = -1; drm::kitPos = 0; drm::kitPending = true; }
        }

        if(stopPending){
            stopPending=false;
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            clkStop();
            noteOffCur(); drm::allOff(); poly::allOff(); grv::allOff(); jnt::allOff(); drmIdx=-1; ratN=0;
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
                tickWork(allowClock && isPlaying);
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
                    noteOffCur(); drm::allOff(); poly::allOff(); grv::allOff(); jnt::allOff(); drmIdx=-1; uiStepIdx=-1;
                    mAllOff(); mStop();
                    portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
                    continue;
                }
                loadWork();
                // ── REC armed while playing: at the 4-bar line send Stop, then a fresh Start ──
                if(recArm && globalStep==0){
                    recBars=recArm; recLeft=recArm*16; recActive=true; recArm=0;
                    portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; portEXIT_CRITICAL_SAFE(&timerMux);
                    clkStop();
                    noteOffCur(); drm::allOff(); poly::allOff(); grv::allOff(); jnt::allOff(); drmIdx=-1;
                    mAllOff(); mStop();
                    delayMicroseconds(2000);           // let the receiver see Stop before Start
                    startPending=true;                 // golden start on the next pass, step 0 = take bar 1
                    continue;
                }

                stepWork();
            }
        }
    }
}

// =============================================================================
// ROOT / OCTAVE — transpose instead of regenerating (all engines)
// =============================================================================

// GRIDS: the map position by hand (Left / Right = X, Shift + Left / Right = Y)
static bool gridsHere(){ return drm::genre==drm::GENRE_GRIDS && (grooveMode ? grv::g.win==grv::W_DRM : engine==ENGINE_DRUMS); }
static void gridsNudge(bool yAxis, int d){
    uint8_t &v = yAxis ? drm::gy : drm::gx;
    v = (uint8_t)constrain((int)v + d*8, 0, 127);
    if(grooveMode) grv::tDrmRegen=true; else trigRegen=true;
    char b[12]; snprintf(b,sizeof b,"%c %d", yAxis?'Y':'X', v); uiFlash(b);
}
static void gridsChaos(){
    drm::gChaos = (uint8_t)((drm::gChaos + 32) % 160 > 127 ? 0 : (drm::gChaos + 32));
    if(grooveMode) grv::tDrmRegen=true; else trigRegen=true;
    char b[12]; snprintf(b,sizeof b,"CHAOS %d", drm::gChaos); uiFlash(b);
}
static void gridsMode(){
    drm::gEuclid=!drm::gEuclid; if(grooveMode) grv::tDrmRegen=true; else trigRegen=true;
    uiFlash(drm::gEuclid ? "EUCLID" : "MAP");
}

// One engine parameter one step on (Z / X / C, ENG_PARAMS); flashes the new value.
static void engParam(uint8_t ep){
    char b[16];
    switch(ep){
        case EP_SCALE:    curScale=(Scale)(((int)curScale+1)%SC_COUNT); trigRescale=true; uiFlash(SC_NAMES[curScale]); break;
        case EP_BSTYLE:   curBassGen=(BassGen)(((int)curBassGen+1)%BG_COUNT); trigRegen=true; uiFlash(BG_NAMES[curBassGen]); break;
        case EP_ELSTYLE:  elStyle=(uint8_t)((elStyle+1)%3); trigRegen=true; uiFlash(EL_NAMES[elStyle]); break;
        case EP_TRANGE:   tm.range=(uint8_t)((tm.range+1)%3); trigRescale=true; snprintf(b,sizeof b,"RANGE %d OCT",tm.range+1); uiFlash(b); break;
        case EP_ARPFIG:   arp.fig=(uint8_t)((arp.fig+1)%ARP_FIG_N); trigRescale=true; uiFlash(ARP_FIGS[arp.fig].name); break;
        case EP_ARPRATE:  arp.slow=!arp.slow; trigRescale=true; uiFlash(arp.slow?"RATE 1/8":"RATE 1/16"); break;
        case EP_STBCOL:   stb.colour=(uint8_t)((stb.colour+1)%4); trigRescale=true; uiFlash(STB_COLOURS[stb.colour]); break;
        case EP_PADSCENE: pad.scene=(uint8_t)((pad.scene+1)%4); trigRescale=true; uiFlash(PAD_SCENES[pad.scene]); break;
        case EP_PADENTRY: pad.entry=(uint8_t)((pad.entry+1)%4); trigRescale=true; snprintf(b,sizeof b,"ENTRY %s",PAD_ENTRY[pad.entry]); uiFlash(b); break;
        case EP_185MODE:  ml185Mode=(uint8_t)((ml185Mode+1)%M185_N); trigRescale=true; uiFlash(M185_NAMES[ml185Mode]); break;
        case EP_185LEN:   ml.lenFree=!ml.lenFree; trigRescale=true; uiFlash(ml.lenFree?"LEN FREE":"LEN 16"); break;
        case EP_185FX:    ml.fx=(uint8_t)((ml.fx+1)%MF_N); trigRescale=true; uiFlash(MF_NAMES[ml.fx]); break;
        case EP_GENRE:    drm::genre=(drm::genre+1)%drm::GENRE_N; trigRegen=true; uiFlash(drm::GENRES[drm::genre].name); break;
        case EP_CPLX:     if(drm::genre==drm::GENRE_GRIDS){ gridsMode(); break; }
                          drm::complexity=(drm::complexity+20)%120; trigRegen=true; snprintf(b,sizeof b,"CPLX %d",drm::complexity); uiFlash(b); break;
        case EP_GCHAOS:   if(drm::genre==drm::GENRE_GRIDS) gridsChaos(); else uiFlash("GRIDS ONLY"); break;
        default: break;
    }
}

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
    ui::header("BOOT", "SE-02 BRAIN v26", currentBpm, false);
    ui::text(DISP_W/2, 22, "MODE", 1, ui::FG, MC_DATUM);
    const char* title[4] = {"DIN", "USB", "GRV", "JNT"};
    const char* sub[4]   = {"ALL", USBMIDI_AVAILABLE ? "FM-1" : "NO USB", "SHRUB", "JIANT"};
    for(int i = 0; i < 4; i++){
        int x = 3 + i * 59, y = 32, w = 55, h = 46;
        bool on = (sel == i);
        if(on) sprite.fillRect(x, y, w, h, ui::FG); else sprite.drawRect(x, y, w, h, ui::FG);
        uint16_t c = on ? ui::BG : ui::FG;
        char k[4]; snprintf(k, sizeof(k), "%d", i + 1);
        ui::text(x + 5, y + 4, k, 1, c);
        ui::text(x + w/2, y + 22, title[i], 2, c, MC_DATUM);
        ui::text(x + w/2, y + 40, sub[i], 1, c, MC_DATUM);
        if(i == 1 && !USBMIDI_AVAILABLE) for(int d = 0; d < w; d += 3) sprite.drawPixel(x + d, y + h/2, c);   // greyed out
    }
    // where things go in the selected mode
    if(!USBMIDI_AVAILABLE && bootUsbAsked){
        ui::text(DISP_W/2, 83, "USB-MIDI IS NOT IN THIS BUILD", 1, ui::FG, TC_DATUM);
    } else if(sel == 3){
        ui::text(DISP_W/2, 83, USBMIDI_AVAILABLE ? "JIANT FM: 6 TRACKS CH1-6 ON USB" : "JIANT FM: 6 TRACKS CH1-6 ON DIN", 1, ui::FG, TC_DATUM);
    } else if(sel == 2){
        ui::text(DISP_W/2, 83, USBMIDI_AVAILABLE ? "SYNTH+303+DRUMS ON USB" : "SYNTH+303+DRUMS ON DIN", 1, ui::FG, TC_DATUM);
    } else if(sel == OUT_USB){
        ui::text(DISP_W/2, 83, "USB: FM-1   DIN: SE02 UNO TB3", 1, ui::FG, TC_DATUM);
    } else {
        ui::text(DISP_W/2, 83, "DIN: EVERY SYNTH + DRUMS", 1, ui::FG, TC_DATUM);
    }
    char r[12] = "";
    if(countdown > 0) snprintf(r, sizeof(r), "AUTO %d", countdown);
    ui::info("1-4 SELECT  ENTER START", r[0] ? r : nullptr);
    present();
}

// 0 DIN, 1 USB+DIN, 2 GROOVEBOX (SHRUB), 3 JIANT FM (both on USB when the build has it, else DIN)
static uint8_t bootMenu(){
    // Keys are read like in loop() (physical keys, press edges), not with isChange():
    // the ADV keyboard chip delivers one event per update, and a press could be missed.
    Preferences p;
    p.begin("se02cfg", true); uint8_t sel = p.getUChar("out", OUT_DIN); p.end();
    if(sel > 3 || (sel == OUT_USB && !USBMIDI_AVAILABLE)) sel = OUT_DIN;
    uint8_t first = sel;
    uint32_t t0 = millis(), lastDraw = 0;
    bool touched = false;
    int lastCd = -1;
    inp.init();
    while(true){
        M5Cardputer.update();
        uint32_t now = millis();
        inp.scan(now);
        if(inp.pressed('1')){ sel = OUT_DIN; touched = true; }
        if(inp.pressed('2')){ touched = true; if(USBMIDI_AVAILABLE) sel = OUT_USB; else bootUsbAsked = true; }
        if(inp.pressed('3')){ sel = 2; touched = true; }
        if(inp.pressed('4')){ sel = 3; touched = true; }
        for(int dir = -1; dir <= 1; dir += 2){
            if(!(dir < 0 ? (inp.pressed(BTN_LEFT) || inp.pressed(BTN_UP)) : (inp.pressed(BTN_RIGHT) || inp.pressed(BTN_DOWN)))) continue;
            touched = true;
            int n = ((int)sel + 4 + dir) % 4;
            if(n == OUT_USB && !USBMIDI_AVAILABLE){ bootUsbAsked = true; n = (n + 4 + dir) % 4; }
            sel = (uint8_t)n;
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
static bool lfoDirty=false;                            // LFO sync choice, saved when stopped

void setup(){
    // Power: 160 MHz is plenty (APB stays 80 MHz: the 40 MHz clock timer, UART and USB are unchanged).
    // Radio is never started. Speaker, amp, mic and IMU are not used, so they are never set up:
    // the ES8311 stays in its power-down reset state and the BMI270 in suspend.
    setCpuFrequencyMhz(160);
    auto cfg=M5.config();
    cfg.internal_spk=false; cfg.internal_mic=false; cfg.internal_imu=true;   // BMI270 on Cardputer-ADV (Opt tilt); none on the original, begin() then just finds nothing cfg.internal_rtc=false;
    M5Cardputer.begin(cfg,true);
    // Screen orientation: stored (Fn+O flips it 180 degrees). Library versions differ in the
    // panel's rotation offset, so landscape is checked, and the choice is kept in flash.
    { Preferences p; p.begin("se02cfg", true); scrRot = p.getUChar("rot", 1); lfoSync = p.getUChar("lsy", 0) != 0;
      ledMode = p.getUChar("led", LED_ON) ? LED_ON : LED_OFF; shrubPreset = constrain((int)p.getUChar("pst", 0), 0, 127); briLvl = constrain((int)p.getUChar("bri", 2), 0, BRI_N-1);
      chSyn = (uint8_t)constrain((int)p.getUChar("mch", 0), 0, 16); chDrm = (uint8_t)constrain((int)p.getUChar("dch", 0), 0, 16);
      recLenIdx = (uint8_t)constrain((int)p.getUChar("rln", 0), 0, 2); recCountIn = p.getUChar("rci", 1) ? 1 : 0; recEndStop = p.getUChar("rst", 0) ? 1 : 0;
      dimIdx = (uint8_t)constrain((int)p.getUChar("dim", 1), 0, 4); dimToIdx = (uint8_t)constrain((int)p.getUChar("dto", 1), 0, 2); p.end(); }
    if(scrRot != 1 && scrRot != 3) scrRot = 1;
    M5Cardputer.Display.setRotation(scrRot);
    if(M5Cardputer.Display.width() < M5Cardputer.Display.height()){            // came out portrait: the other axis
        for(uint8_t r = 0; r < 4; r++){ M5Cardputer.Display.setRotation(r); if(M5Cardputer.Display.width() > M5Cardputer.Display.height()){ scrRot = r; break; } }
    }
    M5Cardputer.Display.fillScreen(C_BLK);
    sprite.createSprite(DISP_W,DISP_H);
    sprite.setTextDatum(TL_DATUM);

    // ── MIDI output chosen at boot (USB stack can only start now) ──
    uint8_t mode = bootMenu();
    grooveMode = (mode == 2 || mode == 3);
    jiantMode  = (mode == 3);
    outMode = (mode == OUT_USB || (grooveMode && USBMIDI_AVAILABLE)) ? OUT_USB : OUT_DIN;
    if(outMode == OUT_USB){ usbmidi::begin(); usbOut = usbmidi::send; }
    ble::begin();                                       // Bluetooth MIDI: radio only if it was left ON

    Serial.begin(115200);
    MIDI_SERIAL.begin(MIDI_BAUD,SERIAL_8N1,MIDI_PIN_RX,MIDI_PIN_TX);
    delay(50);
    memset(ccCache,0xFF,sizeof(ccCache));
    timbre.reset();
    inp.init();
    rng.seed(esp_random());
    melEng.safeInit();
    if(grooveMode) grv::init(); else regeneratePattern();
    prepareStep(0,internalBpm);
    patMx=xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(MidiTaskFn,"MIDI",8192,NULL,configMAX_PRIORITIES-1,&midiTask,0);
    vTaskPrioritySet(NULL,configMAX_PRIORITIES-2);
    blFull=BRI[briLvl]; M5Cardputer.Display.setBrightness(blFull);
    ledTestUntil=millis()+600;
    renderUI();
}

// Battery: one ADC read every 5 s (tens of microseconds), smoothed, mapped with a Li-ion curve.
// While charging over USB the voltage reads high, so the icon shows near full.
// Battery: M5Stack's own reading for Cardputer and Cardputer-ADV (M5Unified Power_Class, as in
// M5Stack's battery example): ADC on GPIO10 x2 for the voltage, and their level
// (mV - 3300) * 100 / 800, i.e. 3.3 V = 0 %, 4.1 V = 100 %. Read every 2 s; the shown value is
// the median of the last three readings, so ADC noise doesn't make the icon flicker.
// The Cardputer can't tell when it is charging: on USB with the switch on the voltage reads
// high. With the switch off the battery is disconnected and nothing sensible can be read.
static void batteryPoll(uint32_t now){
    static uint32_t last = 0;
    static int8_t hist[3] = {-1, -1, -1}; static uint8_t hn = 0;
    if(last && now - last < 2000) return;
    last = now;
    int mv = M5.Power.getBatteryVoltage();
    int lv = M5.Power.getBatteryLevel();
    if(mv < 2500 || mv > 5000 || lv < 0) return;    // no battery / bad reading: keep the last value
    batMv = (int16_t)mv;
    static uint8_t hp = 0;                           // next slot (0..2); hn counts up to 3 and stays there
    hist[hp] = (int8_t)constrain(lv, 0, 100); hp = (uint8_t)((hp + 1) % 3);
    if(hn < 3) hn++;
    if(hn < 3){ batPct = hist[(hp + 2) % 3]; return; }
    int a = hist[0], b = hist[1], c = hist[2];
    batPct = (int8_t)max(min(a, b), min(max(a, b), c));   // median of three
    static uint32_t lastMin = 0;                     // one reading a minute for the trend (Settings > Energy saving)
    if(!lastMin || now - lastMin >= 60000){ lastMin = now; batMin[batMinP] = batPct; batMinP = (uint8_t)((batMinP + 1) % 16); if(batMinN < 16) batMinN++; }
}

// Backlight: dims after 30 s without a key, any key brings it back (the key still works).
static constexpr uint8_t  BL_DIM=12;
static constexpr uint32_t BL_IDLE_MS=30000;
static void backlight(uint32_t now, bool key){
    if(key){ lastKeyMs=now; blDim=false; }
    else if(!blDim && DIM_MS[dimIdx] && now-lastKeyMs>DIM_MS[dimIdx]) blDim=true;
    uint8_t want = blDim ? DIM_TO[dimToIdx] : blFull;
    if(ledShowing) want = 255;       // the LED's power is the backlight pin: it needs it steadily high
    static int cur = -1;
    if(want != cur){ cur = want; M5Cardputer.Display.setBrightness(want); }
}

// =============================================================================
// BLUETOOTH MENU (BtnGO): Bluetooth on/off, scan, pick a device, route, disconnect.
// The music keeps playing; the other keys wait until the menu is closed (GO again).
// =============================================================================

static bool uiForce=false;
// SHRUB preset window (P): Left / Right one preset, Up / Down ten; sent 250 ms after the
// last move (scrolling doesn't spam SHRUB with loads), Enter sends now, P closes.
static bool presetMenu=false, pcDue=false; static uint32_t pcMoveT=0;
static void presetKeys(uint32_t now){
    int d=0;
    if(inp.repeat(BTN_LEFT, &inp.rLt,now,300,70)) d-=1;
    if(inp.repeat(BTN_RIGHT,&inp.rRt,now,300,70)) d+=1;
    if(inp.repeat(BTN_DOWN, &inp.rDn,now,300,120)) d-=10;
    if(inp.repeat(BTN_UP,   &inp.rUp,now,300,120)) d+=10;
    if(d){ shrubPreset=((shrubPreset+d)%128+128)%128; pcDue=true; pcMoveT=now; }
    if(inp.pressed((char)KEY_ENTER) || (pcDue && now-pcMoveT>=250)){ pcPending=(int16_t)shrubPreset; pcDue=false; cfgDirty=true; uiFlash("SENT"); }
}     // redraw the main screen on the next frame (after the BT menu)
static constexpr int MENU_FIXED=4;   // BT page: BLUETOOTH SCAN ROUTE DISCONNECT, then the devices
static int bleRows(){ return MENU_FIXED + ble::devN; }
static void setBright(int lvl){
    briLvl=constrain(lvl,0,BRI_N-1); blFull=BRI[briLvl]; blDim=false; cfgDirty=true;   // backlight() applies it
}

// =============================================================================
// SETTINGS (BtnGO): BLUETOOTH, MIDI, ENERGY SAVING (MIDI MAPPING to come).
// Up / Down move, Enter or Right opens a page, Esc (`) or Del goes back, GO closes.
// Left / Right change a value. The music keeps playing; the other keys wait.
// =============================================================================
static constexpr int ROOT_ROWS=4, MIDI_ROWS=2, POWER_ROWS=4;
static int setRows(){
    switch(setPage){ case SP_BT: return bleRows(); case SP_MIDI: return MIDI_ROWS; case SP_POWER: return POWER_ROWS; case SP_MAP: return 1; default: return ROOT_ROWS; }
}
// Channel value: 0 ORIGINAL, 1..16
static void chStep(bool drum, int d){
    if(grooveMode){ uiFlash(jiantMode ? "JIANT: FIXED CH" : "GROOVEBOX: FIXED CH"); return; }
    int cur = drum ? (chReqDrm >= 0 ? chReqDrm : chDrm) : (chReqSyn >= 0 ? chReqSyn : chSyn);
    int nx = (cur + d + 17) % 17;
    if(drum) chReqDrm = (int8_t)nx; else chReqSyn = (int8_t)nx;   // the MIDI task switches (notes off first)
    cfgDirty = true;
}
static void btPageKeys(uint32_t now){
    if(!inp.pressed((char)KEY_ENTER)) return;
    bool ok=true;
    if(!ble::available() && setSel<4 && setSel!=2){ uiFlash("NEEDS NimBLE"); return; }
    switch(setSel){
        case 0: ok=ble::ask(ble::enabled ? ble::R_OFF : ble::R_ON); break;
        case 1: ok=ble::ask(ble::R_SCAN); break;
        case 2: ok=ble::ask(ble::R_ROUTE); break;
        case 3: ok=ble::ask(bleLink ? ble::R_DISCONNECT : ble::R_FORGET); break;
        default: ok=ble::ask(ble::R_CONNECT, setSel-MENU_FIXED); break;
    }
    if(!ok) uiFlash("BUSY");
}
static void settingsKeys(uint32_t now){
    int n=setRows();
    if(n<1) n=1;
    if(inp.repeat(BTN_UP,  &inp.rUp,now,300,90)) setSel=(setSel+n-1)%n;
    if(inp.repeat(BTN_DOWN,&inp.rDn,now,300,90)) setSel=(setSel+1)%n;
    if(setSel>=n) setSel=n-1;
    bool back = inp.pressed('`') || inp.pressed((char)KEY_BACKSPACE);
    if(setPage==SP_ROOT){
        if(back){ setMenu=false; uiForce=true; presentInvalidate(); return; }
        if(inp.pressed((char)KEY_ENTER) || inp.pressed(BTN_RIGHT)){
            static const uint8_t P[ROOT_ROWS]={SP_BT, SP_MIDI, SP_POWER, SP_MAP};
            setPage=P[setSel]; setSel=0; presentInvalidate();
        }
        return;
    }
    if(back){                                        // back to the root, on the page's own row
        static const uint8_t R[5]={0,0,1,2,3};
        int row=R[setPage]; setPage=SP_ROOT; setSel=row; presentInvalidate(); return;
    }
    int lr = inp.repeat(BTN_LEFT,&inp.rLt,now,300,120) ? -1 : inp.repeat(BTN_RIGHT,&inp.rRt,now,300,120) ? 1 : 0;
    bool ent = inp.pressed((char)KEY_ENTER);
    switch(setPage){
        case SP_BT: btPageKeys(now); break;
        case SP_MIDI:
            if(lr) chStep(setSel==1, lr);
            else if(ent) chStep(setSel==1, 1);
            break;
        case SP_POWER:
            if(setSel==0){ if(lr) setBright(briLvl+lr); else if(ent) setBright((briLvl+1)%BRI_N); }
            else if(setSel==1){ if(lr||ent){ ledMode=(uint8_t)((ledMode+LED_MODES+(lr?lr:1))%LED_MODES); cfgDirty=true; if(ledMode!=LED_OFF) ledTestUntil=now+600; } }
            else if(setSel==2){ if(lr||ent){ dimIdx=(uint8_t)((dimIdx+5+(lr?lr:1))%5); cfgDirty=true; } }
            else if(setSel==3){ if(lr||ent){ dimToIdx=(uint8_t)((dimToIdx+3+(lr?lr:1))%3); cfgDirty=true; } }
            break;
        default: break;
    }
}

// =============================================================================
// MANUAL (Esc = the ` key): the page of the current engine or window. Up / Down
// scroll, Esc (or Del) closes. The music keeps playing.
// =============================================================================
static void manualKeys(uint32_t now){
    int n=manLines(nullptr);
    int maxTop = n > MAN_ROWS ? n - MAN_ROWS : 0;
    if(inp.repeat(BTN_UP,  &inp.rUp,now,300,70)) manTop=max(0,manTop-1);
    if(inp.repeat(BTN_DOWN,&inp.rDn,now,300,70)) manTop=min(maxTop,manTop+1);
    if(inp.repeat(BTN_LEFT, &inp.rLt,now,300,120)) manTop=max(0,manTop-MAN_ROWS);
    if(inp.repeat(BTN_RIGHT,&inp.rRt,now,300,120)) manTop=min(maxTop,manTop+MAN_ROWS);
}

// =============================================================================
// GROOVEBOX KEYS (Groove.h): Tab = window SYN / BAS / DRM, V = new pattern of the
// window, V held = all three, A S D = mute bass / synth / drums at once (the
// sounding note finishes, no new one is sent)
// =============================================================================

static bool vLongDone=false;
static bool rLong=false;   // R held into the REC window: its release does nothing
static bool grooveUiChanged(){
    if(!grooveMode) return false;
    static uint32_t last=0;
    uint32_t h=grv::g.win | (grv::mute[0]<<2) | (grv::mute[1]<<3) | (grv::mute[2]<<4) | ((uint32_t)grv::g.arch<<5) | ((uint32_t)grv::g.km<<8)
              | ((uint32_t)drm::genre<<11) | ((uint32_t)drm::complexity<<16) | ((uint32_t)curScale<<24);
    if(jiantMode){ for(int k=0;k<jnt::T_N;k++) h = h*31u + jnt::j.z[k]*7u + jnt::j.x[k]*3u + jnt::j.c[k] + (uint32_t)(jnt::j.oct[k]+2)*131u + grv::mute[3+k]*977u; }
    bool ch = (h!=last) || grv::bassChanged || jnt::changed;
    last=h; grv::bassChanged=false; jnt::changed=false;
    return ch;
}
// JIANT tracks 4..6 (CHD / ARP / ACD windows): V new, F vary, Z / X / C the part's settings,
// Left / Right its octave, Up / Down energy, B undo
static void jiantWinKeys(uint32_t now){
    using namespace jnt;
    char m[20];
    int t = grv::g.win - grv::W_CHD;
    if(inp.released('v') && !vLongDone){ tNew[t]=true; snprintf(m,sizeof m,"NEW %s",TNAME[t]); uiFlash(m); }
    if(inp.pressed('f')){ tVary[t]=true; uiFlash("VARY"); }
    if(inp.pressed('b')){ if(undoOk){ tUndo=true; uiFlash("UNDO"); } else uiFlash("NO UNDO"); }
    const char* nm=nullptr;
    if(inp.pressed('z')){
        j.z[t]=(uint8_t)((j.z[t]+1)%(t==T_CHD?CR_N:t==T_ARP?AD_N:3));
        nm = t==T_CHD ? CR_NAMES[j.z[t]] : t==T_ARP ? AD_NAMES[j.z[t]] : DENS[j.z[t]];
    }
    if(inp.pressed('x')){
        j.x[t]=(uint8_t)((j.x[t]+1)%(t==T_CHD?CV_N:t==T_ARP?AR_N:3));
        if(t==T_ACD){ snprintf(m,sizeof m,"SLIDE %s",LMH[j.x[t]]); nm=m; } else nm = t==T_CHD ? CV_NAMES[j.x[t]] : AR_NAMES[j.x[t]];
    }
    if(inp.pressed('c')){
        j.c[t]=(uint8_t)((j.c[t]+1)%3);
        if(t==T_CHD){ snprintf(m,sizeof m,"GATE %s",CG_NAMES[j.c[t]]); nm=m; }
        else if(t==T_ARP) nm=RG_NAMES[j.c[t]];
        else { snprintf(m,sizeof m,"ACCENT %s",LMH[j.c[t]]); nm=m; }
    }
    if(nm){ tRender=true; uiFlash(nm); }
    if(inp.repeat(BTN_UP,  &inp.rUp,now,250,40)){ rawEnergy=constrain(rawEnergy+(tiltOn?0:2),0,127); energyHand++; grv::tDrmRegen=true; }
    if(inp.repeat(BTN_DOWN,&inp.rDn,now,250,40)){ rawEnergy=constrain(rawEnergy-(tiltOn?0:2),0,127); energyHand++; grv::tDrmRegen=true; }
    for(int dir=-1; dir<=1; dir+=2){
        bool hit = (dir<0) ? inp.repeat(BTN_LEFT,&inp.rLt,now,300,80) : inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80);
        if(!hit) continue;
        int o=constrain((int)j.oct[t]+dir,-2,2);
        if(o==j.oct[t]) uiFlash("LIMIT",C_ORG); else { j.oct[t]=(int8_t)o; snprintf(m,sizeof m,"%s OCT %+d",TNAME[t],o); uiFlash(m); changed=true; }
    }
}
static void grooveKeys(uint32_t now){
    using namespace grv;
    char m[20];
    static const char* const L[W_N]={"BASS","SYNTH","DRUMS","CHORDS","ARP","ACID"};
    if(inp.pressed((char)KEY_TAB)){
        if(jiantMode){ int t=WIN_TRACK[g.win]%6+1; g.win=TRACK_WIN[t]; snprintf(m,sizeof m,"T%d %s",t,L[g.win]); uiFlash(m); }   // T1..T6
        else { g.win=(uint8_t)((g.win+1)%3); uiFlash(L[g.win]); }
    }
    if(jiantMode){                                   // JIANT: 1..6 mute tracks T1..T6
        for(int t=1;t<=6;t++) if(inp.pressed((char)('0'+t))){
            int w=TRACK_WIN[t]; bool mu=!mute[w]; mute[w]=mu; if(w>=W_CHD) jnt::mute[w-W_CHD]=mu;
            snprintf(m,sizeof m,"T%d %s",t,mu?"MUTE":"ON"); uiFlash(m);
        }
    } else {
        static const char MK[3]={'a','s','d'};
        for(int w=0;w<3;w++) if(inp.pressed(MK[w])){ mute[w]=!mute[w]; snprintf(m,sizeof m,"%s %s",WIN_NAMES[w],mute[w]?"MUTE":"ON"); uiFlash(m); }
    }
    // V: the window's part, held: everything (in the drum style)
    if(inp.pressed('v')) vLongDone=false;
    if(!vLongDone && inp.heldFor('v',now)>=450){ vLongDone=true; tNewAll=true; uiFlash("NEW ALL"); }
    if(g.win>=W_CHD){ jiantWinKeys(now); return; }   // JIANT tracks 4..6: their own keys
    if(inp.released('v') && !vLongDone){
        if(g.win==W_SYN) tNewSyn=true; else if(g.win==W_BAS) tNewBas=true; else tNewDrm=true;
        snprintf(m,sizeof m,"NEW %s",WIN_NAMES[g.win]); uiFlash(m);
    }
    if(inp.pressed('b')){ if(undoOk){ tUndo=true; uiFlash("UNDO"); } else uiFlash("NO UNDO"); }
    if(inp.pressed('f')){
        if(g.win==W_SYN){ trigFlux=true; uiFlash("FLUX"); }
        else if(g.win==W_BAS){ tBasVary=true; uiFlash("VARY"); }
        else { tDrmFlux=true; uiFlash("FLUX"); }
    }
    // Z: style (DRM), bass pattern (BAS), synth part (SYN)
    if(inp.pressed('z')){
        if(g.win==W_DRM){ tStyleDir=1; tStyle=true; uiFlash(drm::GENRES[(drm::genre+1)%drm::GENRE_N].name); }
        else if(g.win==W_BAS){ g.arch=(uint8_t)((g.arch+1)%4); uiFlash(ARCH[archNow()].name); scene(); }
        else if(jiantMode){                          // T3: Melody, ML-185, Turing
            int k=0; for(int i=0;i<3;i++) if(JPARTS[i]==engine) k=i;
            int nx=JPARTS[(k+1)%3]; tPartEng=(int8_t)nx; uiFlash(ENG_LONG[nx]);
        }
        else {
            int k=0; for(int i=0;i<4;i++) if(PARTS[i]==engine) k=i;
            int nx=PARTS[(k+1)%4]; tPartEng=(int8_t)nx; uiFlash(ENG_LONG[nx]);
        }
    }
    // X: kick rule (BAS), the part's sound (SYN), complexity (DRM)
    if(inp.pressed('x') && g.win==W_DRM && gridsHere()) gridsMode();          // GRIDS: MAP / EUCLID
    else if(inp.pressed('x') && g.win==W_DRM){            // X on DRM: complexity
        drm::complexity=(drm::complexity+20)%120; tDrmRegen=true;
        snprintf(m,sizeof m,"CPLX %d",drm::complexity); uiFlash(m);
    }
    if(inp.pressed('x')){
        if(g.win==W_BAS){ g.km=(uint8_t)((g.km+1)%KM_N); snprintf(m,sizeof m,"KICK %s",KM_NAMES[g.km]); uiFlash(m); }
        else if(g.win==W_SYN && jiantMode){          // T3: the lead's own main setting
            if(engine==ENGINE_ML185) engParam(EP_185MODE); else if(engine==ENGINE_TURING) engParam(EP_TRANGE); else uiFlash("-");
        }
        else if(g.win==W_SYN){
            switch(engine){
                case ENGINE_STABS: stb.colour=(uint8_t)((stb.colour+1)%4); trigRescale=true; uiFlash(STB_COLOURS[stb.colour]); break;
                case ENGINE_PAD:   pad.scene=(uint8_t)((pad.scene+1)%4);   trigRescale=true; uiFlash(PAD_SCENES[pad.scene]); break;
                case ENGINE_ARP:   arp.fig=(uint8_t)((arp.fig+1)%ARP_FIG_N); trigRescale=true; uiFlash(ARP_FIGS[arp.fig].name); break;
                default: uiFlash("-"); break;
            }
        }
    }
    // C: the scale (BAS / SYN: one key for the whole groove's harmony)
    if(inp.pressed('c') && g.win==W_DRM && gridsHere()) gridsChaos();         // GRIDS: chaos
    if(inp.pressed('c') && g.win!=W_DRM){
        curScale=(Scale)(((int)curScale+1)%SC_COUNT); trigRescale=true; uiFlash(SC_NAMES[curScale]);
    }
    // Up / Down: energy for all three parts; Left / Right: style (DRM), bass octave (BAS), root (SYN)
    if(inp.repeat(BTN_UP,  &inp.rUp,now,250,40)){ rawEnergy=constrain(rawEnergy+(tiltOn?0:2),0,127); energyHand++; tDrmRegen=true; }
    if(inp.repeat(BTN_DOWN,&inp.rDn,now,250,40)){ rawEnergy=constrain(rawEnergy-(tiltOn?0:2),0,127); energyHand++; tDrmRegen=true; }
    for(int dir=-1; dir<=1; dir+=2){
        bool hit = (dir<0) ? inp.repeat(BTN_LEFT,&inp.rLt,now,300,80) : inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80);
        if(!hit) continue;
        if(g.win==W_DRM && gridsHere()) gridsNudge(false, dir);           // GRIDS: X on the map (Z: the style)
        else if(g.win==W_DRM){ tStyleDir=(int8_t)dir; tStyle=true; uiFlash(drm::GENRES[(drm::genre+drm::GENRE_N+dir)%drm::GENRE_N].name); }
        else if(g.win==W_BAS){                           // the bass: an octave down / up
            int o=constrain((int)bOct+dir,-2,2);
            if(o==bOct) uiFlash("LIMIT",C_ORG); else { bOct=(int8_t)o; snprintf(m,sizeof m,"BASS OCT %+d",o); uiFlash(m); }
        }
        else {                                           // the synth: the root, the bass follows the key
            int r=constrain(rootNote+dir,24,84);
            snprintf(m,sizeof m,"ROOT %s%d",NOTE_NAMES[((r%12)+12)%12],r/12-1); uiFlash(m);
            shiftRoot(dir);
        }
    }
}

// =============================================================================
// RGB LED (GPIO21, WS2812): what's going on, at a glance
//   tilt on:        the energy, green (0) -> yellow -> orange -> red (127)
//   Bluetooth on:   not connected: slow blink blue (1 Hz)
//                   connected, nothing sent: steady blue
//                   sending (packets in the last 150 ms): fast blink blue
//   otherwise off. The tilt wins when both are on. LED ON/OFF in the GO menu.
// =============================================================================
static constexpr uint8_t LED_PIN=21;          // WS2812 on Cardputer and Cardputer-ADV (StampS3 / S3A)
static constexpr uint8_t LED_MAX=60;          // of 255: bright enough, ~2-3 mA average
static void ledSet(uint8_t r, uint8_t g, uint8_t b){
    static int32_t last=-1; int32_t c=((int32_t)r<<16)|((int32_t)g<<8)|b;
    if(c==last) return; last=c;
    // Straight to the WS2812 with the core's own driver (RMT), not M5.Led: M5Unified maps
    // the Cardputer's LED only from 0.3.1 on, so with an older library M5.Led does nothing.
    neopixelWrite(LED_PIN, r, g, b);
}
static void ledService(uint32_t now){
    ledShowing = ledMode!=LED_OFF && (tiltOn || ble::enabled || (int32_t)(ledTestUntil-now)>0);
    if(ledMode==LED_OFF){ ledSet(0,0,0); return; }
    if((int32_t)(ledTestUntil-now)>0){ ledSet(LED_MAX,LED_MAX,LED_MAX); return; }
    if(tiltOn){
        int e=rawEnergy; int r,g;                 // 0 green, 42 yellow, 85 orange, 127 red
        if(e<42){ r=255*e/42; g=255; }
        else if(e<85){ r=255; g=255-127*(e-42)/43; }
        else { r=255; g=128-128*(e-85)/42; }
        ledSet((uint8_t)(r*LED_MAX/255),(uint8_t)(constrain(g,0,255)*LED_MAX/255),0);
        return;
    }
    if(ble::enabled){
        static uint32_t pk=0, txMs=0;
        if(ble::sentPk!=pk){ pk=ble::sentPk; txMs=now; }
        bool on;
        if(!bleLink)               on = (now%1000) < 500;           // looking for / waiting for a device
        else if(now-txMs < 150)    on = (now%120) < 60;             // packets going out
        else                       on = true;                        // linked, quiet
        ledSet(0,0,on?LED_MAX:0);
        return;
    }
    ledSet(0,0,0);
}

// =============================================================================
// TILT → ENERGY (Opt)
// Cardputer-ADV has a BMI270 (I2C G8/G9, same bus as the keyboard, read by
// M5Unified). Only the angle between the board and the table matters, not which
// edge it stands on: flat (gravity through the board) = 127, standing up = 0.
// 10 degrees at each end are dead zones so both ends are easy to hit.
// =============================================================================
static float    tiltF = -1.f;              // smoothed target, -1 = not started
static int      tiltRegenE = -1;           // energy the drums were last rebuilt at
static uint32_t tiltRegenT = 0;

static void tiltToggle(){
    if(!M5.Imu.isEnabled()){ tiltOn=false; uiFlash("NO GYRO"); return; }
    tiltOn=!tiltOn; tiltF=-1.f; tiltRegenE=rawEnergy;
    uiFlash(tiltOn ? "TILT ON" : "TILT OFF");
}

static void tiltPoll(uint32_t now){
    if(!tiltOn) return;
    float ax,ay,az;
    M5.Imu.update();
    if(!M5.Imu.getAccel(&ax,&ay,&az)) return;
    float g=sqrtf(ax*ax+ay*ay+az*az);
    if(g<0.7f || g>1.3f) return;                         // shaken or moving: keep the last value
    // GRIDS: the tilt walks the map instead (left / right = X, towards / away = Y, flat = the
    // middle), the energy stays where the keys put it. Rebuilt at most every beat.
    if(gridsHere()){
        static float fx=-1.f, fy=-1.f; static uint32_t gT=0;
        float tx=constrain(64.f+ax/g*110.f,0.f,127.f), ty=constrain(64.f+ay/g*110.f,0.f,127.f);
        fx = fx<0.f ? tx : fx+(tx-fx)*0.15f; fy = fy<0.f ? ty : fy+(ty-fy)*0.15f;
        int nx=(int)lroundf(fx), ny=(int)lroundf(fy);
        uint32_t beat = 60000UL/(uint32_t)(currentBpm>0?currentBpm:120);
        if((abs(nx-drm::gx)>=4 || abs(ny-drm::gy)>=4) && now-gT>=beat){
            drm::gx=(uint8_t)nx; drm::gy=(uint8_t)ny; gT=now;
            if(grooveMode) grv::tDrmRegen=true; else trigRegen=true;
        }
        return;
    }
    float c=fabsf(az)/g; if(c>1.f) c=1.f;
    float ang=acosf(c)*57.29578f;                        // 0 = flat, 90 = standing
    float x=(80.f-ang)/70.f; x=x<0.f?0.f:(x>1.f?1.f:x);
    float t=x*127.f;
    tiltF = tiltF<0.f ? t : tiltF+(t-tiltF)*0.15f;       // ~0.2 s to settle at 30 fps
    int e=(int)lroundf(tiltF);
    if(abs(e-rawEnergy)>=2 || (e!=rawEnergy && (e==0||e==127))){ rawEnergy=e; energyHand++; }
    // Drums are built from energy, so they are rebuilt, but at most once a bar
    // and only after a real move, not on every degree.
    bool drumsHere = grooveMode || engine==ENGINE_DRUMS;
    uint32_t bar = 240000UL/(uint32_t)(currentBpm>0?currentBpm:120);
    if(drumsHere && abs(rawEnergy-tiltRegenE)>=6 && now-tiltRegenT>=bar){
        tiltRegenE=rawEnergy; tiltRegenT=now;
        if(grooveMode) grv::tDrmRegen=true; else trigRegen=true;
    }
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
    bool goKey = M5Cardputer.BtnA.wasPressed();
    backlight(now, goKey || inp.anyPressed() || inp.modFn || inp.modShift || inp.modCtrl);
    batteryPoll(now);

    // ── Opt: tilt → energy ──
    if(inp.pressed(KEY_OPT_RAW)) tiltToggle();
    tiltPoll(now);
    ledService(now);

    // ── BtnGO: settings ──
    if(goKey){ setMenu=!setMenu; setPage=SP_ROOT; setSel=0; manOpen=false; presentInvalidate(); if(!setMenu) uiForce=true; }
    if(setMenu){
        settingsKeys(now);
        if(!isPlaying && !startPending){ patLock(); processPatternTriggers(false); patUnlock(); }
        commitSaves();
        if(setMenu) renderSettings();
        return;
    }

    // ── REC window (hold R): Up / Down a row, Left / Right or Enter its value, R / Esc / Enter on nothing closes ──
    if(recMenu){
        if(inp.repeat(BTN_UP,  &inp.rUp,now,300,120)) recSel=(recSel+2)%3;
        if(inp.repeat(BTN_DOWN,&inp.rDn,now,300,120)) recSel=(recSel+1)%3;
        int d = inp.pressed(BTN_LEFT) ? -1 : (inp.pressed(BTN_RIGHT) || inp.pressed((char)KEY_ENTER)) ? 1 : 0;
        if(d){
            if(recSel==0) recLenIdx=(uint8_t)((recLenIdx+3+d)%3);
            else if(recSel==1) recCountIn=!recCountIn;
            else recEndStop=!recEndStop;
            cfgDirty=true;
        }
        if(inp.pressed('`') || inp.pressed((char)KEY_BACKSPACE) || (inp.pressed('r') && !inp.modFn)){
            recMenu=false; rLong=true; presentInvalidate(); uiForce=true; return;   // this R's release does nothing
        }
        if(recMenu){
            if(!isPlaying && !startPending){ patLock(); processPatternTriggers(false); patUnlock(); }
            commitSaves();
            renderRecMenu();
            return;
        }
    }

    // ── Esc (`): the manual of this engine / window ──
    if(inp.pressed('`') && !inp.modFn){ manOpen=!manOpen; manTop=0; presentInvalidate(); if(!manOpen) uiForce=true; }
    else if(manOpen && inp.pressed((char)KEY_BACKSPACE)){ manOpen=false; presentInvalidate(); uiForce=true; }
    if(manOpen){
        manualKeys(now);
        if(!isPlaying && !startPending){ patLock(); processPatternTriggers(false); patUnlock(); }
        commitSaves();
        renderManual();
        return;
    }

    // ── P: the SHRUB preset window ──
    if(inp.pressed('p') && !inp.modFn && !inp.modShift && !inp.modCtrl){
        if(presetMenu && pcDue){ pcPending=(int16_t)shrubPreset; pcDue=false; cfgDirty=true; }
        presetMenu=!presetMenu; presentInvalidate(); if(!presetMenu) uiForce=true;
    }
    if(presetMenu){
        presetKeys(now);
        if(!isPlaying && !startPending){ patLock(); processPatternTriggers(false); patUnlock(); }
        commitSaves();
        renderPreset(shrubPreset, pcDue);
        return;
    }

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
        if(sh && !grooveMode && engine==ENGINE_ML185 && inp.pressed('c')) engParam(EP_185LEN);   // ML-185: Shift+C length 16 / FREE
        if(sh && gridsHere()){                                                  // GRIDS: Shift + Left / Right = Y
            if(inp.repeat(BTN_LEFT,&inp.rLt,now,300,80))  gridsNudge(true,-1);
            if(inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80)) gridsNudge(true, 1);
        }
    }

    // ── R: REC. Short: follow the recorder (stop, wait for its clock + Start); again: cancel.
    //    Held 0.6 s: the REC window (length, count-in, the end). ──
    if(!fn && !ct){
        if(inp.pressed('r')) rLong=false;
        if(!rLong && inp.heldFor('r',now)>=600){ rLong=true; recMenu=true; recSel=0; presentInvalidate(); }
        if(inp.released('r') && !rLong){
            if(xRec!=XR_OFF || xRecReq){ xRecReq=false; xCancelReq=true; uiFlash("REC OFF"); }
            else {
                if(isPlaying){                               // our own playback stops first
                    portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
                    portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; portEXIT_CRITICAL_SAFE(&timerMux);
                    clkStop(); stopPending=true;
                }
                recArm=0; recActive=false; xRecReq=true;
                char m[20]; snprintf(m,sizeof m,"REC %d WAIT",REC_LEN[recLenIdx]); uiFlash(m);
            }
        }
    }
    if(recDone){ recDone=false; uiFlash("REC DONE"); }
    if(xDone){ uiFlash(xDone==2 ? "REC STOPPED" : "REC DONE"); xDone=0; }
    if(loadDoneSlot>=0){ char m[14]; snprintf(m,sizeof m,"LOADED %d",loadDoneSlot+1); loadDoneSlot=-1; uiFlash(m); }
    if(rootLimit){ rootLimit=false; uiFlash("LIMIT",C_ORG); }
    if(loadQueued>=0 && !isPlaying && !startPending && !loadApplying){   // stopped before the phrase line
        int sl=loadQueued; loadQueued=-1; patLock(); applyState(loadBuf); patUnlock();
        char m[14]; snprintf(m,sizeof m,"LOADED %d",sl+1); uiFlash(m);
    }
    commitSaves();
    if(rotDirty && !isPlaying && !startPending){ Preferences p; p.begin("se02cfg", false); p.putUChar("rot", scrRot); p.end(); rotDirty=false; }
    if(cfgDirty && !isPlaying && !startPending){ Preferences p; p.begin("se02cfg", false); p.putUChar("led", ledMode); p.putUChar("pst", (uint8_t)shrubPreset); p.putUChar("bri", (uint8_t)briLvl);
        p.putUChar("mch", (uint8_t)(chReqSyn >= 0 ? chReqSyn : chSyn)); p.putUChar("dch", (uint8_t)(chReqDrm >= 0 ? chReqDrm : chDrm));
        p.putUChar("rln", recLenIdx); p.putUChar("rci", recCountIn); p.putUChar("rst", recEndStop);
        p.putUChar("dim", dimIdx); p.putUChar("dto", dimToIdx); p.end(); cfgDirty=false; }
    if(lfoDirty && !isPlaying && !startPending){ Preferences p; p.begin("se02cfg", false); p.putUChar("lsy", lfoSync ? 1 : 0); p.end(); lfoDirty=false; }

    // ── 1..9 engines, 0 drums ──
    if(plain && !grooveMode){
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
        if(inp.pressed('m')){ isMuteCC=!isMuteCC; manualReset=true; uiFlash(isMuteCC?"AUTO OFF":"AUTO ON"); }
        if(inp.pressed('l')){                                   // SHRUB LFO1: free (Hz) or BPM (sync) in the preset
            lfoSync = !lfoSync; tailUpdate(currentBpm); lfoDirty = true;
            uiFlash(lfoSync ? "LFO SYNC" : "LFO FREE");
        }
        if(inp.pressed('o')){                                   // flip the screen 180 degrees
            scrRot = (uint8_t)((scrRot + 2) & 3);
            M5Cardputer.Display.setRotation(scrRot);
            presentInvalidate(); rotDirty = true; uiFlash("ROTATE");
        }
    }

    if(plain){
        // ── Space: play / stop (Golden Sync) ──
        if(inp.pressed(' ') && (xRec!=XR_OFF || xRecReq)){ xRecReq=false; xCancelReq=true; uiFlash("REC OFF"); }
        else if(inp.pressed(' ')){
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

        if(grooveMode) grooveKeys(now);
        // ── V: generate ──
        if(!grooveMode && inp.pressed('v')){ trigFresh=true; uiFlash("NEW"); }

        // ── B: undo / redo the last V, F or scale change ──
        if(!grooveMode && inp.pressed('b')){
            if(canUndo()){ trigUndo=true; uiFlash("UNDO"); } else uiFlash("NO UNDO");
        }

        // ── F: flux (keep the idea, vary it) ──
        if(!grooveMode && inp.pressed('f')){ trigFlux=true; uiFlash("FLUX"); }

        // ── Z / X / C: the engine's parameters, Z the main one (ENG_PARAMS) ──
        if(!grooveMode){
            static const char KZXC[3]={'z','x','c'};
            for(int k=0;k<3;k++){
                if(!inp.pressed(KZXC[k])) continue;
                uint8_t ep=ENG_PARAMS[engine][k];
                if(ep==EP_NONE){ uiFlash("-"); continue; }
                engParam(ep);
            }
        }

        // ── Tab: target synth ──
        if(!grooveMode && inp.pressed((char)KEY_TAB) && pitched){
            int cur=(profilePending>=0)?profilePending:activeProfile;
            int nx=(cur+1)%NUM_PROFILES;
            while(PROFILES[nx].flags & PF_JIANT) nx=(nx+1)%NUM_PROFILES;   // JIANT's tracks: JIANT mode only
            profilePending=(int8_t)nx;
            uiFlash(PROFILES[nx].name);
        }

        // ── M: mute all ──
        if(inp.pressed('m')){ isMuteAll=!isMuteAll; uiFlash(isMuteAll?"MUTE":"UNMUTE"); }

        // ── I: manual mode (all automation off; energy = the cutoff by hand) ──
        if(inp.pressed('i')){ isMuteCC=!isMuteCC; manualReset=true; uiFlash(isMuteCC?"AUTO OFF":"AUTO ON"); }

        // ── - / = : octave down / up (one key, no modifier) ──
        if(pitched){
            if(inp.repeat('-',&inp.rOD,now,400,200)){ uiFlash("OCT-"); shiftRoot(-12); }
            if(inp.repeat('=',&inp.rOU,now,400,200)){ uiFlash("OCT+"); shiftRoot(12); }
        }

        // ── Up / Down: energy ──
        if(!grooveMode && engine==ENGINE_ML185){               // ML-185: Up / Down = the RAW notes an octave (3st's Coarse Tune)
            for(int d=-1; d<=1; d+=2){
                bool hit = d>0 ? inp.repeat(BTN_UP,&inp.rUp,now,400,250) : inp.repeat(BTN_DOWN,&inp.rDn,now,400,250);
                if(!hit) continue;
                int o=constrain((int)ml.oct+d,-2,2);
                if(o==ml.oct) uiFlash("LIMIT",C_ORG); else { ml.oct=(int8_t)o; trigRescale=true; char b[12]; snprintf(b,sizeof b,"RAW OCT %+d",o); uiFlash(b); }
            }
        } else {
        if(!grooveMode && inp.repeat(BTN_UP,  &inp.rUp,now,250,40)){ rawEnergy=constrain(rawEnergy+(tiltOn?0:2),0,127); energyHand++; if(drums) trigRegen=true; }
        if(!grooveMode && inp.repeat(BTN_DOWN,&inp.rDn,now,250,40)){ rawEnergy=constrain(rawEnergy-(tiltOn?0:2),0,127); energyHand++; if(drums) trigRegen=true; }
        }

        // ── Left / Right: root (pitched), genre (drums) ──
        for(int dir=-1; dir<=1 && !grooveMode; dir+=2){
            bool hit = (dir<0) ? inp.repeat(BTN_LEFT,&inp.rLt,now,300,80) : inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80);
            if(!hit) continue;
            if(drums && gridsHere()) gridsNudge(false, dir);          // GRIDS: X on the map (Z leaves the genre)
            else if(drums){ drm::genre=(drm::genre+drm::GENRE_N+dir)%drm::GENRE_N; trigRegen=true; uiFlash(drm::GENRES[drm::genre].name); }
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
                ||inp.modFn||loadArm>=0||saveFlash||uiForce||grooveUiChanged());
    uiForce=false;
    if(dirty){
        renderUI();
        uiPBat=batPct; uiPRec=recSig; uiPB=currentBpm; uiPS=globalStep; uiPE=energy; uiPR=rootNote;
        uiMode=(int)engine; uiPL=latencyComp; uiProf=activeProfile;
    }
}
