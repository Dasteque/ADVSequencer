// =============================================================================
// SE-02 BRAIN v16.0 — "Hybrid Interactive Mind"
// M5Stack Cardputer -> Roland SE-02
//
// CONTROLS:
//   Space = Play/Stop (Golden Sync)
//   1 = Melody  2 = Bass  3 = ML-185  4 = Brain  5 = Volca Kick
//   V = Generate (Fresh pattern / Brain preset)
//   F = Flux (soft mutate, sequencer only)
//   Z = Sub-preset (Bass: TH/DH/TEK, Others: scale cycle)
//   E = Scale cycle   X = ML-185 RAW/SCALE toggle
//   C = Complexity (Brain: SAFE/BOLD/WILD)
//   L/R = Root note (sequencer) / Category (Brain)
//   Up/Down = Energy   O+Up/Down = Octave
//   Y = Like (Brain)   N = Dislike (Brain)
//   Q = Device profile   M = Mute all   A = Mute CCs
//   [ ] = BPM   9 0 = Latency comp
//   Shift+1-8 = Save   Ctrl+1-8 = Load
//   R = Reset latency
// =============================================================================

#include "Definitions.h"
#include "Sequencer.h"
#include "SoundEngine.h"
#include "Interface.h"
#include "VolcaEngine.h"

// =============================================================================
// HARDWARE TIMER ISR
// =============================================================================

void IRAM_ATTR onClockISR() {
    portENTER_CRITICAL_ISR(&timerMux);
    // Gate: SE-02 ISR does NOTHING when Volca owns the MIDI bus
    if(engine==ENGINE_VOLCA){
        portEXIT_CRITICAL_ISR(&timerMux);
        return;
    }
    if(allowClock && isPlaying){
        BaseType_t w=pdFALSE;
        vTaskNotifyGiveIndexedFromISR(midiTask,0,&w);
        tickCtr++;
        if(tickCtr>=TICKS_PER_16TH){
            if(latencyComp!=0){
                nextStepUs=micros()+latencyComp;
                useLatComp=true;
            } else useLatComp=false;
            stepPending=true; tickCtr=0;
        }
        if(w) portYIELD_FROM_ISR();
    }
    portEXIT_CRITICAL_ISR(&timerMux);
}

static void timerInit(int bpm){
    if(hwTimer){timerEnd(hwTimer); hwTimer=NULL;}
    uint64_t iv=60000000ULL/((uint64_t)bpm*PPQN);
    hwTimer=timerBegin(0,80,true);
    timerAttachInterrupt(hwTimer,&onClockISR,true);
    timerAlarmWrite(hwTimer,iv,true);
}

static void timerStart(){
    if(!hwTimer) return;
    portENTER_CRITICAL_SAFE(&timerMux);
    tickCtr=0; stepPending=false;
    portEXIT_CRITICAL_SAFE(&timerMux);
    timerAlarmEnable(hwTimer);
}

static void timerStop(){
    if(hwTimer) timerAlarmDisable(hwTimer);
}

static void timerUpdate(int bpm){
    if(!hwTimer) return;
    timerAlarmDisable(hwTimer);
    uint64_t iv=60000000ULL/((uint64_t)bpm*PPQN);
    timerAlarmWrite(hwTimer,iv,true);
    if(isPlaying) timerAlarmEnable(hwTimer);
}

// =============================================================================
// MIDI TASK — Golden Sync Protocol (Core 0)
// =============================================================================

static void MidiTaskFn(void* param) {
    int lastNote=-1;
    prepareStep(0,currentBpm);

    while(true){
        // Gate: SE-02 task sleeps when Volca owns the MIDI bus
        if(engine==ENGINE_VOLCA){
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        // ── GOLDEN SYNC: Atomic startup ──
        if(startPending){
            startPending=false;
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);

            globalStep=0;
            mStart();
            delayMicroseconds(3000);  // SE-02 guard time

            prepareStep(0,currentBpm);

            StepEvent ev;
            portENTER_CRITICAL_SAFE(&timerMux);
            memcpy(&ev,&nextEvent,sizeof(StepEvent));
            portEXIT_CRITICAL_SAFE(&timerMux);

            if(!isMuteAll && ev.trigger){
                if(!isMuteCC) sendStepCCs(&ev);
                if(lastNote>=0) mNoteOff((uint8_t)lastNote);
                mNoteOn(ev.note,ev.velocity); lastNote=ev.note;
            }

            globalStep=1;
            prepareStep(1,currentBpm);

            // IGNITION
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=true; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            timerStart();
        }

        // ── STOP ──
        if(stopPending){
            stopPending=false;
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            timerStop();
            if(lastNote>=0){mNoteOff((uint8_t)lastNote); lastNote=-1;}
            mAllOff(); mStop();
        }

        // ── CLOCK TICK ──
        if(ulTaskNotifyTakeIndexed(0,pdTRUE,1)>0){
            if(allowClock && isPlaying) mClock();

            if(stepPending){
                if(useLatComp)
                    while((int32_t)(micros()-nextStepUs)<0)
                        delayMicroseconds(1);
                stepPending=false;

                if(!isMuteAll){
                    StepEvent ev;
                    portENTER_CRITICAL_SAFE(&timerMux);
                    memcpy(&ev,&nextEvent,sizeof(StepEvent));
                    portEXIT_CRITICAL_SAFE(&timerMux);

                    if(ev.trigger){
                        if(ev.microOffUs>0) delayMicroseconds(ev.microOffUs);
                        if(!isMuteCC) sendStepCCs(&ev);
                        if(lastNote>=0) mNoteOff((uint8_t)lastNote);
                        mNoteOn(ev.note,ev.velocity); lastNote=ev.note;
                    }
                }

                globalStep=(globalStep+1)%64;
                if(trigPhaseReset){
                    trigPhaseReset=false; globalStep=0;
                    portENTER_CRITICAL_SAFE(&timerMux);
                    tickCtr=0;
                    portEXIT_CRITICAL_SAFE(&timerMux);
                }
                prepareStep(globalStep,currentBpm);
            }
        }
    }
}

// =============================================================================
// SAVE / LOAD (8 slots, CRC32 verified)
// =============================================================================

struct SavedState {
    int energy_s, rootNote_s, bpm_s;
    int8_t scale_s, engine_s, bassGen_s, profile_s;
    int8_t ml185_legacy_s;
    int16_t latency_s;
    Step pat_s[PAT_LEN];
    int melStepsA, melHitsA, melStepsB, melHitsB, melPhase;
    int melPool[POOL_SIZE];
    uint32_t crc;
} __attribute__((packed));

static void saveSlot(int slot){
    SavedState s;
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
    s.crc=crc32_le(0,(uint8_t*)&s,sizeof(s)-4);
    char key[12]; snprintf(key,sizeof(key),"se_%d",slot);
    prefs.begin("se02v9",false); prefs.putBytes(key,&s,sizeof(s)); prefs.end();
    saveFlash=true; saveTime=millis();
}

static void loadSlot(int slot){
    char key[12]; snprintf(key,sizeof(key),"se_%d",slot);
    prefs.begin("se02v9",true);
    if(prefs.isKey(key)){
        SavedState s;
        if(prefs.getBytes(key,&s,sizeof(s))==sizeof(s)){
            if(crc32_le(0,(uint8_t*)&s,sizeof(s)-4)==s.crc){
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
                timerUpdate(internalBpm);
                saveFlash=true; saveTime=millis();
            }
        }
    }
    prefs.end();
}

// =============================================================================
// SETUP
// =============================================================================

void setup(){
    auto cfg=M5.config();
    M5Cardputer.begin(cfg,true);
    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Display.fillScreen(C_BLK);
    sprite.createSprite(DISP_W,DISP_H);
    sprite.setTextDatum(TL_DATUM);
    Serial.begin(115200);
    MIDI_SERIAL.begin(MIDI_BAUD,SERIAL_8N1,MIDI_PIN_RX,MIDI_PIN_TX);
    delay(50);
    memset(ccCache,0xFF,sizeof(ccCache));
    timbre.reset();
    inp.init();
    rng.seed(esp_random());
    melEng.safeInit();
    learnLoad();
    regeneratePattern();
    prepareStep(0,internalBpm);
    timerInit(internalBpm);
    xTaskCreatePinnedToCore(MidiTaskFn,"MIDI",8192,NULL,configMAX_PRIORITIES-1,&midiTask,0);
    Volca::init();  // Create Volca MIDI task (sleeps until engine==ENGINE_VOLCA)
    vTaskPrioritySet(NULL,configMAX_PRIORITIES-2);
    renderUI();
}

// =============================================================================
// MAIN LOOP
// =============================================================================

void loop(){
    static uint32_t lastFrame=0;
    uint32_t now=millis();
    if(now-lastFrame<FRAME_TIME_MS){taskYIELD();return;}
    lastFrame=now;

    M5Cardputer.update();
    inp.scan(now);

    // ── Engine select (1-5) — MUST be first to route correctly ──
    if(!inp.modShift && !inp.modCtrl){
        if(inp.pressed('1')&&engine!=ENGINE_MELODY){
            if(engine==ENGINE_VOLCA) Volca::stop();
            engine=ENGINE_MELODY; trigRegen=true; uiFlash("MELODY");
        }
        if(inp.pressed('2')&&engine!=ENGINE_BASS){
            if(engine==ENGINE_VOLCA) Volca::stop();
            engine=ENGINE_BASS; trigRegen=true; uiFlash("BASS");
        }
        if(inp.pressed('3')&&engine!=ENGINE_ML185){
            if(engine==ENGINE_VOLCA) Volca::stop();
            engine=ENGINE_ML185; trigRegen=true; uiFlash("ML-185");
        }
        if(inp.pressed('4')&&engine!=ENGINE_PRESET){
            if(engine==ENGINE_VOLCA) Volca::stop();
            engine=ENGINE_PRESET; brainDone=false; brainActive=false; uiFlash("BRAIN");
        }
        if(inp.pressed('5')&&engine!=ENGINE_VOLCA){
            // FULL SE-02 SHUTDOWN: stop playback, disable timer, kill pending
            if(isPlaying){
                portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
                stopPending=true;
            }
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            timerStop();
            engine=ENGINE_VOLCA;
            memset(ccCache,0xFF,sizeof(ccCache));
            Volca::updateUI();
        }
    }

    // ── VOLCA ENGINE: route ALL input to Volca, bypass SE-02 entirely ──
    if(engine==ENGINE_VOLCA){
        Volca::handleInput();
        return;
    }

    // ── Play/Stop (Golden Sync) — SE-02 only (Volca returned above) ──
    if(inp.pressed(' ')){
        portENTER_CRITICAL_SAFE(&mux);
        isPlaying=!isPlaying; bool p=isPlaying;
        portEXIT_CRITICAL_SAFE(&mux);
        if(p){
            timerStop();
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false; tickCtr=0; stepPending=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            globalStep=0; startPending=true;
            uiFlash("PLAY");
        } else {
            portENTER_CRITICAL_SAFE(&timerMux);
            allowClock=false;
            portEXIT_CRITICAL_SAFE(&timerMux);
            timerStop(); stopPending=true;
            uiFlash("STOP");
        }
    }

    // ── V = Fresh (seq) / Generate (brain) ──
    if(inp.pressed('v')){
        if(engine==ENGINE_PRESET){
            // Brain v16: 5-Layer Pipeline
            if(isPlaying){
                portENTER_CRITICAL_SAFE(&mux); isPlaying=false; portEXIT_CRITICAL_SAFE(&mux);
                portENTER_CRITICAL_SAFE(&timerMux); allowClock=false; portEXIT_CRITICAL_SAFE(&timerMux);
                timerStop(); stopPending=true;
            }
            canRate = false;

            uint8_t ccOut[PARAM_COUNT_V15 + 1];
            int     ccList[PARAM_COUNT_V15 + 1];
            int     ccCount = brainGenerate(ccOut, ccList);

            brainActive=true; brainDone=false; brainProgress=0;
            brainTotal=ccCount;
            memset(ccCache, 0xFF, sizeof(ccCache));
            renderUI();

            for(int i=0; i<ccCount; i++){
                mCC((uint8_t)ccList[i], ccOut[i]);
                brainProgress = i + 1;
                renderUI();
                delay(150);  // 150ms per CC — SE-02 safe
            }

            brainActive=false; brainDone=true; brainDoneTime=millis();
            canRate=true;
            renderUI();
            uiFlash("RATE?", C_YLW);
        } else {
            trigFresh=true; uiFlash("FRESH");
        }
    }

    // F = Soft mutate (sequencer only)
    if(inp.pressed('f')){trigFlux=true; uiFlash("FLUX");}

    // ── Z = sub-preset toggle, E = scale ──
    if(inp.pressed('z')){
        if(engine==ENGINE_BASS){
            curBassGen=(BassGen)(((int)curBassGen+1)%BG_COUNT);
            trigRegen=true; uiFlash(BG_NAMES[curBassGen]);
        } else {
            curScale=(Scale)(((int)curScale+1)%SC_COUNT);
            trigRegen=true; uiFlash(SC_NAMES[curScale]);
        }
    }
    if(inp.pressed('e')){
        curScale=(Scale)(((int)curScale+1)%SC_COUNT);
        if(engine!=ENGINE_BASS) trigRegen=true;
        uiFlash(SC_NAMES[curScale]);
    }

    // ── Q = Device profile, X = ML-185 RAW/SCALE ──
    if(inp.pressed('q')){
        activeProfile=(activeProfile+1)%NUM_PROFILES;
        memset(ccCache,0xFF,sizeof(ccCache));
        uiFlash(PROFILES[activeProfile].name);
    }
    if(inp.pressed('x')){
        if(engine!=ENGINE_PRESET){
            ml185_legacy=!ml185_legacy;
            if(engine==ENGINE_ML185) trigRegen=true;
            uiFlash(ml185_legacy?"RAW":"SCALE");
        }
    }

    // ── C = Complexity (brain), A = CC mute (sequencer) ──
    if(inp.pressed('c')){
        if(engine==ENGINE_PRESET){
            complexity=(Complexity)(((int)complexity+1)%(int)CX_COUNT);
            uiFlash(CX_NAMES[complexity], CX_COLORS[complexity]);
        }
    }
    if(inp.pressed('a')){
        if(engine!=ENGINE_PRESET){
            isMuteCC=!isMuteCC;
            uiFlash(isMuteCC?"CC MT":"CC ON");
        }
    }

    // ── Y/N = Rate patch (brain mode) ──
    if(engine==ENGINE_PRESET && canRate){
        if(inp.pressed('y')){
            learnPositive(); learnSave();
            canRate=false; uiFlash("LINKED+", C_GRN);
        }
        if(inp.pressed('n')){
            learnNegative(); learnSave();
            canRate=false; uiFlash("AVOIDED", C_RED);
        }
    }

    // ── Utility ──
    if(inp.pressed('g')) uiFlash("GLITCH");
    if(inp.pressed('m')){isMuteAll=!isMuteAll; uiFlash(isMuteAll?"MUTE":"UNMUT");}
    if(inp.pressed('r')){latencyComp=0; uiFlash("LAT 0");}

    // ── Save/Load (Shift/Ctrl + 1-8) ──
    if(inp.modShift||inp.modCtrl){
        for(int i=0;i<8;i++){
            if(inp.pressed('1'+i)){
                if(inp.modShift) saveSlot(i);
                else loadSlot(i);
            }
        }
    }

    // ── Auto-repeat: Octave (O+up/down), Energy, Root, BPM, Latency ──
    if(inp.modO){
        if(inp.repeat(BTN_UP,  &inp.rUp,now,400,200)){rootNote=constrain(rootNote+12,24,84); if(engine!=ENGINE_ML185)trigRegen=true; else transposePattern(12);  uiFlash("OCT+");}
        if(inp.repeat(BTN_DOWN,&inp.rDn,now,400,200)){rootNote=constrain(rootNote-12,24,84); if(engine!=ENGINE_ML185)trigRegen=true; else transposePattern(-12); uiFlash("OCT-");}
    } else {
        if(inp.repeat(BTN_UP,  &inp.rUp,now,250,40)) rawEnergy=constrain(rawEnergy+2,0,127);
        if(inp.repeat(BTN_DOWN,&inp.rDn,now,250,40)) rawEnergy=constrain(rawEnergy-2,0,127);
        if(inp.repeat(BTN_LEFT, &inp.rLt,now,300,80)){
            if(engine==ENGINE_PRESET){
                brainCategory=(brainCategory+BRAIN_CAT_COUNT-1)%BRAIN_CAT_COUNT;
                brainDone=false; canRate=false;
                uiFlash(BRAIN_CAT_NAMES[brainCategory]);
            } else {
                rootNote=constrain(rootNote-1,24,84);
                if(engine!=ENGINE_ML185) trigRegen=true;
                else transposePattern(-1);
            }
        }
        if(inp.repeat(BTN_RIGHT,&inp.rRt,now,300,80)){
            if(engine==ENGINE_PRESET){
                brainCategory=(brainCategory+1)%BRAIN_CAT_COUNT;
                brainDone=false; canRate=false;
                uiFlash(BRAIN_CAT_NAMES[brainCategory]);
            } else {
                rootNote=constrain(rootNote+1,24,84);
                if(engine!=ENGINE_ML185) trigRegen=true;
                else transposePattern(1);
            }
        }
    }

    if(inp.repeat(']',&inp.rBU,now,300,60)){internalBpm=constrain(internalBpm+1,40,300); currentBpm=internalBpm; timerUpdate(internalBpm);}
    if(inp.repeat('[',&inp.rBD,now,300,60)){internalBpm=constrain(internalBpm-1,40,300); currentBpm=internalBpm; timerUpdate(internalBpm);}
    if(inp.repeat('9',&inp.rL9,now,300,50)) latencyComp=constrain(latencyComp-LAT_STEP,LAT_MIN,LAT_MAX);
    if(inp.repeat('0',&inp.rL0,now,300,50)) latencyComp=constrain(latencyComp+LAT_STEP,LAT_MIN,LAT_MAX);

    // ── UI refresh ──
    if(engine==ENGINE_PRESET && brainDone && (millis()-brainDoneTime > 3000)){
        brainDone=false;  // Clear DONE after 3s
    }
    bool dirty=(currentBpm!=uiPB||globalStep!=uiPS||energy!=uiPE||rootNote!=uiPR
                ||(int)engine!=uiMode||latencyComp!=uiPL||activeProfile!=uiProf||flashMsg[0]!=0);
    if(dirty){
        renderUI();
        uiPB=currentBpm; uiPS=globalStep; uiPE=energy; uiPR=rootNote;
        uiMode=(int)engine; uiPL=latencyComp; uiProf=activeProfile;
    }
}
