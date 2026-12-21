#ifndef INTERFACE_H
#define INTERFACE_H

// =============================================================================
// SE-02 BRAIN — Interface.h
// Digitakt-2 style monochrome UI, full screen. Widgets live in UiKit.h.
// renderSeq: engines 1..9 (chord engines show the current bar); renderDrums: 0.
// =============================================================================

#include "Definitions.h"
#include "Sequencer.h"     // melEng for the Melody view
#include "UiKit.h"
#include "UsbMidi.h"

// ─────────────────────────────────────────────────────────────────
// PRESENT: send only what changed. The whole frame is 64.8 KB, about 13 ms on the
// 40 MHz SPI bus with the CPU waiting. Each 5-row band gets a hash; only bands whose
// hash changed are pushed (through a clip rect), so a step change sends a few bands.
// ─────────────────────────────────────────────────────────────────
static constexpr int BAND_H = 5, BAND_N = DISP_H / BAND_H;
static uint32_t bandHash[BAND_N];
static bool     bandValid = false;
static uint32_t rowsPushed = 0;                 // statistics (tests)

static void presentInvalidate(){ bandValid = false; }

static void present(){
    const uint16_t* buf = (const uint16_t*)sprite.getBuffer();
    if(!buf){ sprite.pushSprite(0, 0); rowsPushed += DISP_H; return; }
    bool dirty[BAND_N];
    for(int b = 0; b < BAND_N; b++){
        const uint16_t* p = buf + b * BAND_H * DISP_W;          // 16-bit reads: no alignment assumption on the buffer
        uint32_t h = 2166136261u;
        for(int i = 0; i < BAND_H * DISP_W; i++) h = (h ^ p[i]) * 16777619u;
        dirty[b] = !bandValid || h != bandHash[b];
        bandHash[b] = h;
    }
    bandValid = true;
    for(int b = 0; b < BAND_N; ){
        if(!dirty[b]){ b++; continue; }
        int e = b; while(e < BAND_N && dirty[e]) e++;
        M5Cardputer.Display.setClipRect(0, b * BAND_H, DISP_W, (e - b) * BAND_H);
        sprite.pushSprite(0, 0);
        rowsPushed += (e - b) * BAND_H;
        b = e;
    }
    M5Cardputer.Display.clearClipRect();
}

// ─────────────────────────────────────────────────────────────────
// FLASH MESSAGE (colour argument kept for compatibility, UI is monochrome)
// ─────────────────────────────────────────────────────────────────

static void uiFlash(const char* msg, uint16_t color=C_WHT){
    (void)color;
    strncpy(flashMsg,msg,sizeof(flashMsg)-1);
    flashMsg[sizeof(flashMsg)-1]=0;
    flashTime=millis();
    flashColor=C_WHT;
}

// REC state for the info line: "REC 2/4" during a take, "REC ARM" while waiting for the 4-bar line
static bool recLabel(char* b, size_t n){
    if(recActive){ int done=recBars*16-recLeft; int bar=done/16+1; if(bar>recBars) bar=recBars;
                   snprintf(b, n, "REC %d/%d", bar, recBars); return true; }
    if(recArm){ snprintf(b, n, "REC ARM %d", recArm); return true; }
    if(loadQueued>=0){ snprintf(b, n, "LOAD %d >BAR1", loadQueued+1); return true; }
    if(slotDirty){ snprintf(b, n, "UNSTORED"); return true; }
    return false;
}

// "SHRB CH4 USB" when that synth is on USB; "USB?" while no USB host is connected
static const char* busTag(bool onUsb){
    if(!onUsb || outMode != OUT_USB) return "";
    return usbmidi::mounted() ? " USB" : " USB?";
}
static void synthLabel(char* out, size_t n, int prof){
    bool usb = (PROFILES[prof].flags & PF_USB) != 0;
    snprintf(out, n, "%s CH%d%s", PROFILES[prof].name, PROFILES[prof].ch, busTag(usb));
}

// ─────────────────────────────────────────────────────────────────
// SEQUENCER PAGE (Melody / Bass / ML-185)
// ─────────────────────────────────────────────────────────────────

static void renderSeq(){
    char syn[24]; synthLabel(syn, sizeof(syn), activeProfile);
    ui::header(ENG_NAMES[engine], syn, currentBpm, isPlaying, isMuteAll, isMuteCC);

    // ── Row 0: shared parameters ──
    char root[12]; snprintf(root, sizeof(root), "%s%d", NOTE_NAMES[rootNote%12], rootNote/12-1);
    ui::value(0, 0, "ROOT", root);
    if(engine==ENGINE_BASS)         ui::value(1, 0, "STYLE", BG_NAMES[curBassGen]);
    else if(engine==ENGINE_ELECTRO) ui::value(1, 0, "STYLE", EL_NAMES[elStyle % 3]);
    else if(engine==ENGINE_PAD)     ui::value(1, 0, "SCENE", PAD_SCENES[pad.scene % 4]);
    else if(engine==ENGINE_STABS)   ui::value(1, 0, "COLOR", STB_COLOURS[stb.colour % 4]);
    else                            ui::value(1, 0, "SCALE", SC_NAMES[curScale]);
    ui::knob(2, 0, "ENRG", energy);
    ui::knob(3, 0, "CUT",  isPolyEngine(engine) ? poly::lastCut : timbre.cutoff);

    char b1[12], b2[12], b3[12], infoL[40], infoR[16]; infoR[0]=0;

    // ── Row 1 + steps: engine specific ──
    if(engine==ENGINE_MELODY){
        snprintf(b1, sizeof(b1), "%d/%d", melEng.hitsA, melEng.stepsA);
        snprintf(b2, sizeof(b2), "%d/%d", melEng.hitsB, melEng.stepsB);
        snprintf(b3, sizeof(b3), "%d",    melEng.phase);
        ui::value(0, 1, "EUC A", b1);
        ui::value(1, 1, "EUC B", b2);
        ui::value(2, 1, "PHASE", b3);
        ui::knob (3, 1, "DCY",   timbre.flt1Decay);
        for(int i=0;i<PAT_LEN;i++){
            const Step &s = pattern[i];
            ui::StepLook lk = s.velocity==0 ? ui::ST_EMPTY : (s.glide>0 ? ui::ST_TRIG_ALT : ui::ST_TRIG);
            bool acc = euclidHit(safeMod(i, melEng.stepsB), melEng.hitsB, melEng.stepsB);   // layer B accent
            ui::step(i, lk, acc, i==melEng.phase);                                           // dot below = bar start
        }
        snprintf(infoL, sizeof(infoL), "A %d/%d  B %d/%d", melEng.hitsA, melEng.stepsA, melEng.hitsB, melEng.stepsB);
    }
    else if(engine==ENGINE_BASS || engine==ENGINE_ELECTRO){
        int hits=0; for(int i=0;i<PAT_LEN;i++) if(pattern[i].velocity>0) hits++;
        snprintf(b1, sizeof(b1), "%d/16", hits);
        ui::value(0, 1, "HITS", b1);
        ui::knob (1, 1, "RES",  timbre.emphasis);
        ui::knob (2, 1, "CONT", timbre.contour);
        ui::knob (3, 1, "DCY",  timbre.flt1Decay);
        for(int i=0;i<PAT_LEN;i++){
            const Step &s = pattern[i];
            ui::StepLook lk = s.velocity==0 ? ui::ST_EMPTY : (s.glide>0 ? ui::ST_TRIG_ALT : ui::ST_TRIG);
            ui::step(i, lk, false, (i%4)==0);                                                // dot below = kick position
        }
        if(engine==ENGINE_BASS) snprintf(infoL, sizeof(infoL), "%s  RIFF %d  BAR4 END", BG_NAMES[curBassGen], bassRiff + 1);
        else                    snprintf(infoL, sizeof(infoL), "ELECTRO %s  RIFF %d", EL_NAMES[elStyle % 3], bassRiff + 1);
    }
    else if(engine==ENGINE_ACID){
        int na=0, ns=0, nn=0;
        for(int i=0;i<PAT_LEN;i++){ if(pattern[i].velocity>0) nn++; if(pattern[i].velocity>=110) na++; if(pattern[i].glide>0) ns++; }
        snprintf(b1, sizeof(b1), "%d", na); snprintf(b2, sizeof(b2), "%d", ns);
        ui::value(0, 1, "ACCNT", b1);
        ui::value(1, 1, "SLIDE", b2);
        ui::knob (2, 1, "RES",   timbre.emphasis);
        ui::knob (3, 1, "CONT",  timbre.contour);
        for(int i=0;i<PAT_LEN;i++){
            const Step &s = pattern[i];
            ui::StepLook lk = s.velocity==0 ? ui::ST_EMPTY : (s.glide>0 ? ui::ST_TRIG_ALT : ui::ST_TRIG);
            ui::step(i, lk, s.velocity>=110, (i%4)==0);                                      // accent above, beat below
        }
        snprintf(infoL, sizeof(infoL), "ACID  NOTES %d", nn);
    }
    else if(engine==ENGINE_TURING){
        snprintf(b1, sizeof(b1), "%d OCT", tm.range + 1);
        snprintf(b2, sizeof(b2), "%d%%", tmFlipPct());
        snprintf(b3, sizeof(b3), "%04X", tm.reg);
        ui::value(0, 1, "RANGE", b1);
        ui::value(1, 1, "FLIP",  b2);
        ui::value(2, 1, "REG",   b3);
        ui::knob (3, 1, "DCY",   timbre.flt1Decay);
        for(int i=0;i<PAT_LEN;i++){
            const Step &s = pattern[i];
            ui::StepLook lk = s.velocity==0 ? ui::ST_EMPTY : (s.glide>0 ? ui::ST_TRIG_ALT : ui::ST_TRIG);
            ui::step(i, lk, (tm.reg >> i) & 1, (i%4)==0);                                    // above: the register bit
        }
        char bits[17]; for(int i=0;i<16;i++) bits[i] = ((tm.reg >> (15 - i)) & 1) ? '1' : '0'; bits[16] = 0;
        snprintf(infoL, sizeof(infoL), "%s", tmFlipPct() ? bits : "LOCKED");
    }
    else if(engine==ENGINE_ARP || isPolyEngine(engine)){
        int cur  = (isPlaying && uiStepIdx >= 0) ? uiStepIdx : -1;
        int page = cur >= 0 ? cur / 16 : 0;
        int pi = engine==ENGINE_ARP ? arp.prog : (engine==ENGINE_STABS ? stb.prog : pad.prog);
        char ch[8]; chordName(pi, page, ch, sizeof ch);
        ui::value(0, 1, "CHORD", ch);
        if(engine==ENGINE_ARP){
            int hits = 0; for(int i=0;i<64;i++) if(arpPat[i].velocity) hits++;
            snprintf(b1, sizeof(b1), "%d", hits / 4);
            ui::value(1, 1, "FIG",  ARP_FIGS[arp.fig % ARP_FIG_N].name);
            ui::value(2, 1, "NOTES", b1);
            ui::value(3, 1, "RATE", arp.slow ? "1/8" : "1/16");
            for(int i=0;i<16;i++){
                const Step &s = arpPat[page*16+i];
                ui::step(i, s.velocity==0 ? ui::ST_EMPTY : ui::ST_TRIG, s.velocity>=100, (i%4)==0);
            }
        } else {
            int voices = min(profileVoices(), 4);
            snprintf(b1, sizeof(b1), "%d", voices);
            ui::value(1, 1, "VOICE", b1);
            if(engine==ENGINE_PAD){
                snprintf(b2, sizeof(b2), "%d", padSparkles(energy));
                ui::value(2, 1, "ENTRY", PAD_ENTRY[pad.entry % 4]);
                ui::value(3, 1, "SPARK", b2);
            } else {
                snprintf(b2, sizeof(b2), "%d", stb.len);
                int nst = 0; for(int k=0;k<poly::evN;k++) if(poly::ev[k].step/16==page && (!poly::ev[k].thr || energy>=poly::ev[k].thr)) nst++;
                snprintf(b3, sizeof(b3), "%d", nst);
                ui::value(2, 1, "STABS", b3);
                ui::value(3, 1, "GATE",  b2);
            }
            // steps of the current bar: a chord starts (filled), sounds on (dot), a sparkle / extra stab (notched)
            uint8_t look[16]; memset(look, 0, sizeof(look));
            for(int k=0;k<poly::evN;k++){
                const poly::Ev &e = poly::ev[k];
                if(e.thr && energy < e.thr) continue;
                int on = e.step, end = e.step + (e.len + 5) / 6;
                for(int st = on; st < end && st < 64; st++){
                    if(st/16 != page) continue;
                    uint8_t l = (st == on) ? (e.thr ? 2 : 3) : 1;
                    if(l > look[st%16]) look[st%16] = l;
                }
            }
            for(int i=0;i<16;i++) ui::step(i, look[i]==3 ? ui::ST_TRIG : (look[i]==2 ? ui::ST_TRIG_ALT : (look[i]==1 ? ui::ST_MUTED : ui::ST_EMPTY)), false, (i%4)==0);
        }
        char pr[28] = ""; {
            int n = PROGS[pi % PROG_N].n, len = 0;
            for(int k=0;k<n;k++){ char c2[6]; chordName(pi, k * 4 / n, c2, sizeof c2); len += snprintf(pr + len, sizeof(pr) - len, "%s%s", k ? "-" : "", c2); }
        }
        if(isPolyEngine(engine) && shrubTarget() && !isMuteCC) snprintf(infoL, sizeof(infoL), "%s  SHRUB FX", pr);
        else snprintf(infoL, sizeof(infoL), "%s", pr);
        if(!recActive && !recArm && loadQueued<0 && !slotDirty && latencyComp==0) ui::pages(4, page);
    }
    else { // ML-185
        int np=0,nr=0,ns=0,nk=0;
        for(int i=0;i<PAT_LEN;i++){
            switch(pattern[i].stage){case ST_PLAY:np++;break;case ST_REST:nr++;break;case ST_SLIDE:ns++;break;default:nk++;}
        }
        snprintf(b1, sizeof(b1), "%d", np); snprintf(b2, sizeof(b2), "%d", ns); snprintf(b3, sizeof(b3), "%d", nk);
        ui::value(0, 1, "MODE", ml185_legacy ? "RAW" : "SCL");
        ui::value(1, 1, "PLAY", b1);
        ui::value(2, 1, "SLIDE", b2);
        ui::value(3, 1, "SKIP", b3);
        for(int i=0;i<PAT_LEN;i++){
            ui::StepLook lk = ui::ST_EMPTY;
            switch(pattern[i].stage){
                case ST_PLAY:  lk = ui::ST_TRIG; break;
                case ST_SLIDE: lk = ui::ST_TRIG_ALT; break;
                case ST_SKIP:  lk = ui::ST_X; break;
                default:       lk = ui::ST_EMPTY; break;
            }
            ui::step(i, lk);
        }
        snprintf(infoL, sizeof(infoL), "P%d R%d S%d K%d", np, nr, ns, nk);
    }

    if(isPlaying && uiStepIdx>=0) ui::playhead(is64Engine(engine) ? uiStepIdx % 16 : uiStepIdx);

    if(recLabel(infoR, sizeof(infoR))) {}
    else if(latencyComp!=0)            snprintf(infoR, sizeof(infoR), "LAT %+d", latencyComp);
    else if(isPlaying && uiStepIdx>=0 && !is64Engine(engine)) snprintf(infoR, sizeof(infoR), "STEP %02d", uiStepIdx+1);
    ui::info(infoL, infoR[0] ? infoR : nullptr);
}

// ─────────────────────────────────────────────────────────────────
// SHRUB DRUMS PAGE: genre / energy / complexity / bar, 8-lane grid, trig row
// ─────────────────────────────────────────────────────────────────

static void renderDrums(){
    static const char* const KIT_NAMES[drm::KIT_N] = {"909","808","CLICK","INDUS","DUB","BREAK"};
    static const char* const LANE_TAG[drm::L_N] = {"BD","SD","CP","CH","OH","TM","RS","CB"};
    const drm::Genre &g = drm::GENRES[drm::genre];
    char syn[24]; snprintf(syn, sizeof(syn), "SHRUB CH%d%s", drm::CH, busTag(true));
    ui::header("DRM", syn, currentBpm, isPlaying, isMuteAll, isMuteCC);

    int cur  = (isPlaying && uiStepIdx >= 0) ? uiStepIdx : -1;
    int page = cur >= 0 ? cur / 16 : 0;
    char bar[8]; snprintf(bar, sizeof(bar), "%d/4", page + 1);
    char cx[8];  snprintf(cx, sizeof(cx), "%d", drm::complexity);
    ui::value(0, 0, "GENRE", g.name);
    ui::knob (1, 0, "ENRG",  rawEnergy);
    ui::knob (2, 0, "CPLX",  drm::complexity * 127 / 100, cx);
    ui::value(3, 0, "BAR",   bar);

    // 8 lanes x 16 steps of the current bar: accent 3 px, hit 2 px, ghost 1 px, empty a dot
    int y0 = ui::cellY(1) + 1;
    for(int l = 0; l < drm::L_N; l++){
        int y = y0 + l * 4 + (l >= 3 ? 2 : 0);          // a gap between the kit (BD SD CP) and the top end
        for(int i = 0; i < 16; i++){
            const drm::DStep &s = drm::pat[page * 16 + i];
            int x = ui::stepX(i);
            if(s.hit & (1u << l)){
                int h = (s.acc & (1u << l)) ? 3 : (s.vel < 50 ? 1 : 2);
                sprite.fillRect(x, y + 3 - h, ui::STEP_W, h, ui::FG);
            } else {                                     // track baseline: a dot every other pixel, denser on beats
                for(int k = ((i & 3) == 0 ? 0 : 1); k < ui::STEP_W; k += ((i & 3) == 0 ? 2 : 4)) sprite.drawPixel(x + k, y + 2, ui::FG);
            }
        }
    }
    (void)LANE_TAG;

    // trig row: any hit filled, kick steps with the notch-free fill, accents marked above
    for(int i = 0; i < 16; i++){
        const drm::DStep &s = drm::pat[page * 16 + i];
        ui::StepLook lk = !s.hit ? ui::ST_EMPTY : ((s.hit & 1u) ? ui::ST_TRIG : ui::ST_TRIG_ALT);
        ui::step(i, lk, s.acc != 0);
    }
    if(cur >= 0) ui::playhead(cur % 16);

    char infoL[40]; snprintf(infoL, sizeof(infoL), "KIT %s  BPM %d-%d", KIT_NAMES[g.kit], g.bpmLo, g.bpmHi);   // the genre's tempo range
    char infoR[16]; ui::info(infoL, recLabel(infoR, sizeof(infoR)) ? infoR : nullptr);
    if(!recActive && !recArm) ui::pages(4, page);   // REC label takes the page dots' place (BAR shows the page anyway)
}

// ─────────────────────────────────────────────────────────────────
// KEY MAP (hold Fn): what every key does in the current engine
// ─────────────────────────────────────────────────────────────────

static void renderHelp(){
    sprite.fillSprite(C_BLK);
    char bv[10] = ""; if(batMv > 0) snprintf(bv, sizeof(bv), "%d.%02dV", batMv / 1000, (batMv % 1000) / 10);
    ui::header("KEYS", ENG_NAMES[engine], currentBpm, isPlaying, false, false, bv[0] ? bv : nullptr);
    const char* L[9];
    int n = 0;
    L[n++] = "SPC PLAY  V NEW  B UNDO  F FLUX";
    if(engine==ENGINE_DRUMS){
        L[n++] = "Z </> GENRE   C COMPLEXITY";
        L[n++] = "UP/DN ENERGY (SAME GROOVE)";
    } else {
        const char* z = "E SCALE  TAB SYNTH";
        switch(engine){
            case ENGINE_BASS: case ENGINE_ELECTRO: z = "Z STYLE  E SCALE  TAB SYNTH"; break;
            case ENGINE_ML185:  z = "E SCALE  X RAW/SCL  TAB SYNTH"; break;
            case ENGINE_TURING: z = "Z RANGE  E SCALE  TAB SYNTH"; break;
            case ENGINE_ARP:    z = "Z FIGURE  X RATE  E SCL  TAB"; break;
            case ENGINE_STABS:  z = "Z COLOR  E SCALE  TAB SYNTH"; break;
            case ENGINE_PAD:    z = "Z SCENE  X ENTRY  E SCL  TAB"; break;
            default: break;
        }
        L[n++] = z;
        L[n++] = engine==ENGINE_TURING ? "UP/DN ENERGY = FLIP  </> ROOT" : "UP/DN ENERGY </> ROOT -= OCT";
    }
    L[n++] = "1-9 ENGINE 0 DRUMS  M MUTE [ ]BPM";
    L[n++] = "SHIFT+1-8 SAVE";
    L[n++] = "CTRL+1-8 LOAD, ENTER CONFIRMS";
    L[n++] = "R REC 4 BARS  SHIFT+R 8  R AGAIN OFF";
    L[n++] = "FN+[ ]LAT FN+R LAT0 FN+M CC FN+O ROT";
    for(int i = 0; i < n; i++) ui::text(4, 17 + i * 13, L[i]);
    char j[40];
    if(isPlaying) snprintf(j, sizeof(j), "CLOCK JIT %lu/%luus  NOTE +%luus", (unsigned long)jitMaxUs, (unsigned long)jitAvgUs, (unsigned long)noteLagMaxUs);
    else          snprintf(j, sizeof(j), "CLOCK JIT: PRESS PLAY");
    ui::text(2, 124, j);
    present();
}

// ─────────────────────────────────────────────────────────────────
// MAIN RENDER
// ─────────────────────────────────────────────────────────────────

static void renderUI(){
    if(inp.modFn){ renderHelp(); return; }
    sprite.fillSprite(C_BLK);

    if(engine==ENGINE_DRUMS) renderDrums();
    else                          renderSeq();

    uint32_t now=millis();
    if(loadArm>=0){
        char m[16]; snprintf(m, sizeof(m), "LOAD %d?", loadArm + 1);
        int x = 50, y = 36, w = 140, h = 46;
        sprite.fillRect(x, y, w, h, ui::BG);
        sprite.drawRect(x, y, w, h, ui::FG); sprite.drawRect(x + 2, y + 2, w - 4, h - 4, ui::FG);
        ui::text(DISP_W/2, y + 17, m, 2, ui::FG, MC_DATUM);
        ui::text(DISP_W/2, y + 34, "ENTER = YES", 1, ui::FG, MC_DATUM);
    }
    else if(saveFlash && (now-saveTime<800)){
        char m[16]; snprintf(m, sizeof(m), "SAVED %d%s", lastSaved + 1, (slotDirty & (1 << lastSaved)) ? "*" : "");
        ui::popup(m);
    }
    else {
        saveFlash=false;
        if(flashMsg[0] && (now-flashTime<600)) ui::popup(flashMsg);
        else flashMsg[0]=0;
    }

    present();
}

#endif // INTERFACE_H
