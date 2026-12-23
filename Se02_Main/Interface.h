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
#include "BleMidi.h"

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
    if(onUsb && bleLink) return bleRoute ? " BLE+" : " BLE";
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
    ui::header(ENG_NAMES[engine], syn, currentBpm, isPlaying, isMuteAll, !isMuteCC);

    // ── Row 0: shared parameters ──
    char root[12]; snprintf(root, sizeof(root), "%s%d", NOTE_NAMES[rootNote%12], rootNote/12-1);
    ui::value(0, 0, "ROOT", root);
    if(engine==ENGINE_BASS)         ui::value(1, 0, "STYLE", BG_NAMES[curBassGen]);
    else if(engine==ENGINE_ELECTRO) ui::value(1, 0, "STYLE", EL_NAMES[elStyle % 3]);
    else if(engine==ENGINE_PAD)     ui::value(1, 0, "SCENE", PAD_SCENES[pad.scene % 4]);
    else if(engine==ENGINE_STABS)   ui::value(1, 0, "COLOR", STB_COLOURS[stb.colour % 4]);
    else                            ui::value(1, 0, "SCALE", SC_NAMES[curScale]);
    ui::knob(2, 0, tiltOn ? "TILT" : "ENRG", energy);
    ui::knob(3, 0, "CUT",  (isPolyEngine(engine) || shrubTarget()) ? poly::lastCut : timbre.cutoff);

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
    else { // ML-185 (3st): 8 stages, the current page of the rendered pass
        int cur  = (isPlaying && uiStepIdx >= 0) ? uiStepIdx : -1;
        int page = cur >= 0 ? (cur & 63) / 16 : 0;
        int stg  = cur >= 0 ? (mlFlag[cur & 63] >> 4) + 1 : 0;
        char ln[10]; if(ml.lenFree) snprintf(ln, sizeof ln, "FREE%d", mlLen); else snprintf(ln, sizeof ln, "16");
        auto md = [](const MlStage &g, char *o, size_t n){
            if(g.mode == MM_I) snprintf(o, n, "%dI", g.cnt); else if(g.mode == MM_II) snprintf(o, n, "%dM%d", g.cnt, g.div);
            else if(g.mode == MM_HOLD) snprintf(o, n, "%dH", g.cnt); else snprintf(o, n, "%d-", g.cnt); };
        char oc[6]; snprintf(oc, sizeof oc, ml.oct ? "%+d" : "0", (int)ml.oct);
        ui::value(0, 1, "MODE", M185_NAMES[ml185Mode % M185_N]);
        ui::value(1, 1, "LEN", ln);
        ui::value(2, 1, "OCT", oc);
        if(stg){ char gb[8]; md(ml.st[stg-1], gb, sizeof gb); ui::value(3, 1, "STAGE", gb); }
        else ui::value(3, 1, ml.fx ? "FX" : "STAGE", ml.fx ? MF_NAMES[ml.fx] : "-");
        for(int i=0;i<16;i++){
            int k = page * 16 + i;
            const Step &s = mlPat[k];
            ui::StepLook lk = ui::ST_EMPTY;
            if(s.velocity) lk = (mlFlag[k] & 1) ? ui::ST_TRIG_ALT : ui::ST_TRIG;
            else if(s.stage == ST_SKIP) lk = ui::ST_X;
            ui::step(i, lk, (mlFlag[k] & 2) != 0, (i % 4) == 0);          // above: a ratchet
        }
        // the stages: length and mode (I one, M2 every 2nd.., H held, - none)
        int o = 0; for(int st = 0; st < 8 && o < (int)sizeof(infoL) - 6; st++){ char t[8]; md(ml.st[st], t, sizeof t); o += snprintf(infoL + o, sizeof(infoL) - o, "%s%s", st ? " " : "", t); }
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
    ui::header("DRM", syn, currentBpm, isPlaying, isMuteAll, !isMuteCC);

    int cur  = (isPlaying && uiStepIdx >= 0) ? (grooveMode ? grv::uiStep : uiStepIdx) : -1;
    int page = cur >= 0 ? cur / 16 : 0;
    char bar[8]; snprintf(bar, sizeof(bar), "%d/4", page + 1);
    char cx[8];  snprintf(cx, sizeof(cx), "%d", drm::complexity);
    ui::value(0, 0, "GENRE", g.name);
    ui::knob (1, 0, (tiltOn && drm::genre != drm::GENRE_GRIDS) ? "TILT" : "ENRG",  rawEnergy);
    if(drm::genre == drm::GENRE_GRIDS){                  // the point on Grids' map
        ui::knob(2, 0, "X", drm::gx); ui::knob(3, 0, "Y", drm::gy);
    } else {
        ui::knob (2, 0, "CPLX",  drm::complexity * 127 / 100, cx);
        ui::value(3, 0, "BAR",   bar);
    }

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
    if(drm::genre == drm::GENRE_GRIDS){
        if(drm::gEuclid) snprintf(infoL, sizeof(infoL), "EUCLID %d/%d/%d%s", drm::gLen[0], drm::gLen[1], drm::gLen[2], tiltOn ? "  TILT=XY" : "");
        else             snprintf(infoL, sizeof(infoL), "MAP  CHAOS %d%s", drm::gChaos, tiltOn ? "  TILT=XY" : "");
    }
    char infoR[16]; ui::info(infoL, recLabel(infoR, sizeof(infoR)) ? infoR : nullptr);
    if(!recActive && !recArm) ui::pages(4, page);   // REC label takes the page dots' place (BAR shows the page anyway)
}

// ─────────────────────────────────────────────────────────────────
// GROOVEBOX: the header shows the style and the three parts
// (filled = the window on screen, a line through = muted)
// ─────────────────────────────────────────────────────────────────

static void grooveStrip(){
    sprite.fillRect(28, 0, 124, 12, ui::BG);
    ui::text(31, 2, drm::GENRES[drm::genre].name);
    for(int w = 0; w < grv::W_N; w++){
        int x = 70 + w * 26, y = 0, bw = 23;
        bool on = (grv::g.win == w);
        if(on) sprite.fillRect(x, y, bw, 11, ui::FG); else sprite.drawRect(x, y, bw, 11, ui::FG);
        uint16_t c = on ? ui::BG : ui::FG;
        ui::text(x + bw/2, y + 6, grv::WIN_NAMES[w], 1, c, MC_DATUM);
        if(grv::mute[w]){ sprite.drawLine(x + 1, y + 9, x + bw - 2, y + 1, c); sprite.drawLine(x + 1, y + 10, x + bw - 2, y + 2, c); }
    }
}

// The bass window: pattern, kick rule, energy, bar; the line over the bar with the kick under it
static void renderGrvBass(){
    using namespace grv;
    char syn[24]; synthLabel(syn, sizeof(syn), PROF_BAS);
    ui::header("BAS", syn, currentBpm, isPlaying, isMuteAll, !isMuteCC);
    int cur  = (isPlaying && uiStepIdx >= 0) ? uiStep : -1;
    int page = cur >= 0 ? cur / 16 : 0;
    (void)page;
    char oc[6]; snprintf(oc, sizeof(oc), bOct ? "%+d" : "0", (int)bOct);
    ui::value(0, 0, "PATTERN", ARCH[archNow()].name);
    ui::value(1, 0, "KICK",    KM_NAMES[g.km % KM_N]);
    ui::knob (2, 0, tiltOn ? "TILT" : "ENRG",    rawEnergy);
    ui::value(3, 0, "OCT",     oc);

    // the line: a bar per note at its pitch (2 octaves), held steps joined, kick ticks under it
    int top = ui::cellY(1) + 2, h = 30, lo = style().lo - 7;
    for(int i = 0; i < 16; i++){
        int k = page * 16 + i, x = ui::stepX(i);
        const BStep &b = bpat[k];
        if(b.fl & (B_ON | B_TIE)){
            int n = b.note;
            if(b.fl & B_TIE){ for(int j = k; j >= 0; j--) if(bpat[j].fl & B_ON){ n = bpat[j].note; break; } }
            int y = top + h - 2 - constrain((n - lo) * (h - 3) / 33, 0, h - 3);
            if(b.fl & B_ON) sprite.fillRect(x, y, ui::STEP_W, 3, ui::FG);
            else sprite.fillRect(x - 2, y + 1, ui::STEP_W + 2, 1, ui::FG);
        }
        if(kick(k)) sprite.fillRect(x + 3, top + h + 3, ui::STEP_W - 6, 3, ui::FG);
        else sprite.drawPixel(x + ui::STEP_W / 2, top + h + 4, ui::FG);
    }
    for(int i = 0; i < 16; i++){
        const BStep &b = bpat[page * 16 + i];
        ui::StepLook lk = (b.fl & B_ON) ? ((b.fl & B_SLD) ? ui::ST_TRIG_ALT : ui::ST_TRIG) : ((b.fl & B_TIE) ? ui::ST_MUTED : ui::ST_EMPTY);
        ui::step(i, lk, (b.fl & B_ACC) != 0);
    }
    if(cur >= 0) ui::playhead(cur % 16);
    char pr[28] = ""; {
        int n = PROGS[g.prog % PROG_N].n, len = 0;
        for(int k = 0; k < n; k++){ char c2[6]; chordName(g.prog, k * 4 / n, c2, sizeof c2); len += snprintf(pr + len, sizeof(pr) - len, "%s%s", k ? "-" : "", c2); }
    }
    char infoR[16]; ui::info(pr, recLabel(infoR, sizeof(infoR)) ? infoR : nullptr);
    if(!recActive && !recArm) ui::pages(4, page);
}

// ─────────────────────────────────────────────────────────────────
// BLUETOOTH MENU (BtnGO)
// ─────────────────────────────────────────────────────────────────

static void renderBle(int sel){
    sprite.fillSprite(C_BLK);
    ui::header("GO", ble::status, currentBpm, isPlaying, isMuteAll, !isMuteCC);
    char r[6][34];
    snprintf(r[0], sizeof r[0], "BLUETOOTH      %s", ble::enabled ? "ON" : "OFF");
    snprintf(r[1], sizeof r[1], "%s", ble::scanning ? "SCANNING..." : "SCAN");
    snprintf(r[2], sizeof r[2], "ROUTE          %s", bleRoute ? "BLE + USB/DIN" : "BLE ONLY");
    if(bleLink) snprintf(r[3], sizeof r[3], "DISCONNECT     %.14s", ble::linkName);
    else if(ble::savedAddr[0]) snprintf(r[3], sizeof r[3], "FORGET         %.14s", ble::savedName);
    else snprintf(r[3], sizeof r[3], "DISCONNECT");
    { static const char* const LM[LED_MODES] = {"OFF", "ON (SCREEN 100%)"}; snprintf(r[4], sizeof r[4], "LED            %s", LM[ledMode]); }
    { char bar[8]; for(int i = 0; i < BRI_N; i++) bar[i] = i <= briLvl ? '#' : '.'; bar[BRI_N] = 0;
      snprintf(r[5], sizeof r[5], "BRIGHTNESS  < %s > %d%%", bar, (BRI[briLvl] * 100 + 127) / 255); }
    int rows = 6 + ble::devN, first = sel > 6 ? sel - 6 : 0;
    for(int i = first, y = 15; i < rows && y < 104; i++, y += 14){
        char line[40];
        if(i < 6) snprintf(line, sizeof line, "%s", r[i]);
        else {
            const ble::Dev &d = ble::dev[i - 6];
            bool cur = bleLink && !strcmp(d.addr, ble::savedAddr);
            snprintf(line, sizeof line, "%c %-16.16s %4d %s", cur ? '*' : ' ', d.name, d.rssi, d.midi ? "MIDI" : "");
        }
        if(i == sel){ sprite.fillRect(0, y - 1, DISP_W, 13, ui::FG); ui::text(4, y + 2, line, 1, ui::BG); }
        else ui::text(4, y + 2, line);
        if(i == 3 || (i == 5 && rows > 6)) ui::hdots(0, y + 12, DISP_W);
    }
    char info[40];
    if(!ble::available()) snprintf(info, sizeof info, "INSTALL NimBLE-Arduino FOR BT");
    else if(bleLink) snprintf(info, sizeof info, "%.1f MS  PK %lu  LOST %lu", ble::linkIntervalUs / 1000.0f, (unsigned long)ble::sentPk, (unsigned long)(ble::lost + ble::failPk));
    else snprintf(info, sizeof info, "^v MOVE  ENTER OK  GO CLOSE");
    ui::hdots(0, 116, DISP_W);                         // (not ui::info: its rule would cross the list)
    ui::text(2, ui::INFO_Y - 1, info);
    present();
}

// ─────────────────────────────────────────────────────────────────
// SHRUB PRESET (P): the number big, the neighbours small
// ─────────────────────────────────────────────────────────────────
static void renderPreset(int sel, bool pending){
    sprite.fillSprite(C_BLK);
    ui::header("PRE", "SHRUB", currentBpm, isPlaying, isMuteAll, !isMuteCC);
    char num[6]; snprintf(num, sizeof num, "%03d", sel + 1);
    ui::text(DISP_W / 2, 62, num, 5, ui::FG, MC_DATUM);
    char a[8], b[8];
    snprintf(a, sizeof a, "< %03d", (sel + 127) % 128 + 1);
    snprintf(b, sizeof b, "%03d >", (sel + 1) % 128 + 1);
    ui::text(4, 62, a, 1, ui::FG, ML_DATUM);
    ui::text(DISP_W - 4, 62, b, 1, ui::FG, MR_DATUM);
    ui::hdots(0, 116, DISP_W);
    ui::text(2, ui::INFO_Y - 1, pending ? "< > 1  ^v 10  ...sending" : "< > 1  ^v 10  ENTER SEND  P CLOSE");
    present();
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
    if(grooveMode){
        L[n++] = "SPC PLAY  V NEW  HOLD V ALL  B UNDO";
        L[n++] = "TAB BAS/SYN/DRM A S D MUTE M ALL I MAN";
        L[n++] = grv::g.win==grv::W_DRM ? (drm::genre == drm::GENRE_GRIDS ? "Z STYLE </> X SH</> Y X MODE C CHAOS" : "Z </> STYLE  X CPLX  F FLUX") :
                 grv::g.win==grv::W_BAS ? "Z PATTERN  X KICK  C SCALE  F VARY" : "Z PART  X SOUND  C SCALE  F FLUX";
        L[n++] = grv::g.win==grv::W_DRM ? "UP/DN ENERGY  </> STYLE" :
                 grv::g.win==grv::W_BAS ? "UP/DN ENERGY  </> BASS OCTAVE" : "UP/DN ENERGY  </> ROOT  -= OCT";
        L[n++] = "[ ] BPM SHIFT+1-8 SAVE OPT TILT P PRE";
        L[n++] = "CTRL+1-8 LOAD, ENTER CONFIRMS";
        L[n++] = "R REC 4 BARS  SHIFT+R 8  R AGAIN OFF";
        L[n++] = (lfoSync ? "FN+[ ]LAT +R LAT0 +M MAN +O ROT +L SYNC" : "FN+[ ]LAT +R LAT0 +M MAN +O ROT +L FREE");
    } else {
    L[n++] = "SPC PLAY  V NEW  B UNDO  F FLUX";
    static char zl[40];                                // Z / X / C of this engine, from ENG_PARAMS
    { int o = 0; static const char K[3] = {'Z','X','C'};
      for(int k = 0; k < 3; k++){ uint8_t ep = ENG_PARAMS[engine][k]; if(!ep) continue;
          o += snprintf(zl + o, sizeof(zl) - o, "%s%c %s", o ? "  " : "", K[k], EP_NAMES[ep]); }
      if(engine != ENGINE_DRUMS && o < 30) snprintf(zl + o, sizeof(zl) - o, "  TAB SYNTH"); }
    if(engine==ENGINE_DRUMS){
        L[n++] = zl;
        L[n++] = drm::genre == drm::GENRE_GRIDS ? "UP/DN FILL  </> X  SHIFT+</> Y" : "UP/DN ENERGY  </> GENRE";
    } else {
        L[n++] = zl;
        L[n++] = engine==ENGINE_TURING ? "UP/DN ENERGY = FLIP  </> ROOT" : engine==ENGINE_ML185 ? "UP/DN RAW OCT  SHIFT+C LEN  </> ROOT" : "UP/DN ENERGY </> ROOT -= OCT";
    }
    L[n++] = "1-9 ENG 0 DRM  M MUTE  I MANUAL  [ ]BPM";
    L[n++] = "SHIFT+1-8 SAVE  OPT TILT  P PRESET";
    L[n++] = "CTRL+1-8 LOAD, ENTER CONFIRMS";
    L[n++] = "R REC 4 BARS  SHIFT+R 8  R AGAIN OFF";
    L[n++] = (lfoSync ? "FN+[ ]LAT +R LAT0 +M MAN +O ROT +L SYNC" : "FN+[ ]LAT +R LAT0 +M MAN +O ROT +L FREE");
    }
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

    if(grooveMode){
        if(grv::g.win==grv::W_DRM)      renderDrums();
        else if(grv::g.win==grv::W_BAS) renderGrvBass();
        else                            renderSeq();
        grooveStrip();
    }
    else if(engine==ENGINE_DRUMS) renderDrums();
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
