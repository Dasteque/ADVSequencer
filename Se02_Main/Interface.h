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
    if(xRec == XR_WAIT){ snprintf(b, n, "REC WAIT"); return true; }
    if(xRec == XR_RUN && xIdx < xCountTicks()){ snprintf(b, n, "COUNT %d/4", (xIdx < 0 ? 0 : xIdx) / 24 + 1); return true; }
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
    int ch = (prof == activeProfile) ? synChNum() : PROFILES[prof].ch;
    snprintf(out, n, "%s CH%d%s", PROFILES[prof].name, ch, busTag(usb));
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
    char syn[24]; snprintf(syn, sizeof(syn), "%s CH%d%s", jiantMode ? "JIANT" : "SHRUB", drm::ch(), busTag(true));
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
    if(jiantMode){                                       // JIANT: the six tracks T1..T6
        for(int t = 1; t <= 6; t++){
            int w = grv::TRACK_WIN[t], x = 72 + (t - 1) * 13, bw = 12;
            bool on = (grv::g.win == w);
            if(on) sprite.fillRect(x, 0, bw, 11, ui::FG); else sprite.drawRect(x, 0, bw, 11, ui::FG);
            uint16_t c = on ? ui::BG : ui::FG;
            char d[2] = {(char)('0' + t), 0};
            ui::text(x + bw/2, 6, d, 1, c, MC_DATUM);
            if(grv::mute[w]) sprite.drawLine(x + 1, 9, x + bw - 2, 1, c);
        }
        return;
    }
    for(int w = 0; w < 3; w++){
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
// JIANT TRACKS 4..6 (CHD / ARP / ACD): settings, the current bar, the progression
// ─────────────────────────────────────────────────────────────────

static void renderJnt(int t){
    using namespace jnt;
    char syn[24]; snprintf(syn, sizeof(syn), "JIANT T%d CH%d%s", TCH[t], TCH[t], busTag(true));
    ui::header(TNAME[t], syn, currentBpm, isPlaying, isMuteAll, !isMuteCC);
    int cur  = (isPlaying && uiStepIdx >= 0) ? grv::uiStep : -1;
    int page = cur >= 0 ? cur / 16 : 0;
    char oc[6]; snprintf(oc, sizeof(oc), j.oct[t] ? "%+d" : "0", (int)j.oct[t]);
    if(t == T_CHD){
        ui::value(0, 0, "RHYTHM", CR_NAMES[j.z[t] % CR_N]); ui::value(1, 0, "VOICING", CV_NAMES[j.x[t] % CV_N]);
        ui::value(2, 0, "GATE", CG_NAMES[j.c[t] % CG_N]);
    } else if(t == T_ARP){
        ui::value(0, 0, "DIR", AD_NAMES[j.z[t] % AD_N]); ui::value(1, 0, "RATE", AR_NAMES[j.x[t] % AR_N]);
        ui::value(2, 0, "RANGE", RG_NAMES[j.c[t] % 3]);
    } else {
        ui::value(0, 0, "DENSITY", DENS[j.z[t] % 3]); ui::value(1, 0, "SLIDE", LMH[j.x[t] % 3]);
        ui::value(2, 0, "ACCENT", LMH[j.c[t] % 3]);
    }
    ui::value(3, 0, "OCT", oc);

    // the bar: chords as blocks over their gate, arp and acid as notes at their pitch (2 octaves)
    int top = ui::cellY(1) + 2, h = 34;
    int ak = 0;
    for(int i = 0; i < 16; i++){
        int k = page * 16 + i, x = ui::stepX(i);
        if(t == T_CHD){
            if(cGate[k]){ int len = constrain((cGate[k] * ui::STEP_W + 5) / 6, ui::STEP_W - 2, ui::STEP_W * (16 - i) - 1); sprite.fillRect(x, top + 8, len, h - 16, ui::FG); sprite.drawRect(x, top + 8, len, h - 16, ui::BG); }
        } else if(t == T_ARP){
            if(aHit[k] & 1){
                int lo = 67 + 12 * j.oct[t];
                int n = arpNote(k, ak++), y = top + h - 3 - constrain((n - lo) * (h - 4) / 36, 0, h - 4);
                sprite.fillRect(x, y, (aHit[k] & 2) ? ui::STEP_W / 2 - 1 : ui::STEP_W, 3, ui::FG);
                if(aHit[k] & 2){ int n2 = arpNote(k, ak++), y2 = top + h - 3 - constrain((n2 - lo) * (h - 4) / 36, 0, h - 4); sprite.fillRect(x + ui::STEP_W / 2, y2, ui::STEP_W / 2, 3, ui::FG); }
            }
        } else if(dFl[k] & A_ON){
            int lo = 43 + 12 * j.oct[t];
            int n = acidNote(k), y = top + h - 3 - constrain((n - lo) * (h - 4) / 26, 0, h - 4);
            sprite.fillRect(x, y, ui::STEP_W, 3, ui::FG);
            if(dFl[k] & A_SLD) sprite.fillRect(x + ui::STEP_W - 2, y + 1, 4, 1, ui::FG);
        }
    }
    for(int i = 0; i < 16; i++){
        int k = page * 16 + i;
        bool on = t == T_CHD ? cGate[k] != 0 : t == T_ARP ? (aHit[k] & 1) != 0 : (dFl[k] & A_ON) != 0;
        bool acc = t == T_CHD ? cVel[k] >= 100 : t == T_ARP ? aVel[k] >= 100 : (dFl[k] & A_ACC) != 0;
        ui::StepLook lk = !on ? ui::ST_EMPTY : (t == T_ACD && (dFl[k] & A_SLD)) || (t == T_ARP && (aHit[k] & 2)) ? ui::ST_TRIG_ALT : ui::ST_TRIG;
        ui::step(i, lk, acc);
    }
    if(cur >= 0) ui::playhead(cur % 16);
    char pr[28] = ""; {
        int n = PROGS[grv::g.prog % PROG_N].n, len = 0;
        for(int k = 0; k < n; k++){ char c2[6]; chordName(grv::g.prog, k * 4 / n, c2, sizeof c2); len += snprintf(pr + len, sizeof(pr) - len, "%s%s", k ? "-" : "", c2); }
    }
    char infoR[16]; ui::info(pr, recLabel(infoR, sizeof(infoR)) ? infoR : nullptr);
    if(!recActive && !recArm) ui::pages(4, page);
}

// ─────────────────────────────────────────────────────────────────
// SETTINGS (BtnGO): root list and pages
// ─────────────────────────────────────────────────────────────────

static void setRow(int i, int sel, int y, const char* line){
    if(i == sel){ sprite.fillRect(0, y - 1, DISP_W, 13, ui::FG); ui::text(4, y + 2, line, 1, ui::BG); }
    else ui::text(4, y + 2, line);
}
static void setFoot(const char* info){
    ui::hdots(0, 116, DISP_W);                         // (not ui::info: its rule would cross the list)
    ui::text(2, ui::INFO_Y - 1, info);
}
static void chName(char* o, size_t n, int v, int orig){
    if(v == 0) snprintf(o, n, "ORIGINAL (CH%d)", orig); else snprintf(o, n, "CH %d", v);
}
// The battery's trend from the minute readings: %/h, or -999 while measuring
static int batRate(int* mins){
    *mins = batMinN - 1;
    if(batMinN < 6) return -999;
    int oldest = batMin[(batMinP + 16 - batMinN) % 16], newest = batMin[(batMinP + 15) % 16];
    return (newest - oldest) * 60 / *mins;
}

static void renderSettings(){
    sprite.fillSprite(C_BLK);
    static const char* const TITLE[5] = {"SETTINGS", "BLUETOOTH", "MIDI", "ENERGY SAVING", "MIDI MAPPING"};
    ui::header("SET", setPage == SP_BT ? ble::status : TITLE[setPage], currentBpm, isPlaying, isMuteAll, !isMuteCC);
    char line[44];
    if(setPage == SP_ROOT){
        char v[4][20];
        snprintf(v[0], sizeof v[0], "%s%s", ble::enabled ? "ON" : "OFF", bleLink ? " LINKED" : "");
        { int ss = chReqSyn >= 0 ? chReqSyn : chSyn; if(grooveMode) snprintf(v[1], sizeof v[1], "FIXED CH"); else if(ss) snprintf(v[1], sizeof v[1], "SYN CH %d", ss); else snprintf(v[1], sizeof v[1], "ORIGINAL"); }
        if(batPct >= 0) snprintf(v[2], sizeof v[2], "%d%% %d.%02dV", batPct, batMv / 1000, (batMv % 1000) / 10); else snprintf(v[2], sizeof v[2], "-");
        snprintf(v[3], sizeof v[3], "SOON");
        for(int i = 0; i < 4; i++){
            snprintf(line, sizeof line, "%-15s%14s  >", TITLE[i + 1], v[i]);
            setRow(i, setSel, 15 + i * 14, line);
        }
        setFoot("^v MOVE  ENTER OPEN  ESC/GO CLOSE");
        present(); return;
    }
    if(setPage == SP_BT){
        char r[4][34];
        snprintf(r[0], sizeof r[0], "BLUETOOTH      %s", ble::enabled ? "ON" : "OFF");
        snprintf(r[1], sizeof r[1], "%s", ble::scanning ? "SCANNING..." : "SCAN");
        snprintf(r[2], sizeof r[2], "ROUTE          %s", bleRoute ? "BLE + USB/DIN" : "BLE ONLY");
        if(bleLink) snprintf(r[3], sizeof r[3], "DISCONNECT     %.14s", ble::linkName);
        else if(ble::savedAddr[0]) snprintf(r[3], sizeof r[3], "FORGET         %.14s", ble::savedName);
        else snprintf(r[3], sizeof r[3], "DISCONNECT");
        int rows = 4 + ble::devN, first = setSel > 6 ? setSel - 6 : 0;
        for(int i = first, y = 15; i < rows && y < 104; i++, y += 14){
            if(i < 4) snprintf(line, sizeof line, "%s", r[i]);
            else {
                const ble::Dev &d = ble::dev[i - 4];
                bool cur = bleLink && !strcmp(d.addr, ble::savedAddr);
                snprintf(line, sizeof line, "%c %-16.16s %4d %s", cur ? '*' : ' ', d.name, d.rssi, d.midi ? "MIDI" : "");
            }
            setRow(i, setSel, y, line);
            if(i == 3 && rows > 4) ui::hdots(0, y + 12, DISP_W);
        }
        char info[40];
        if(!ble::available()) snprintf(info, sizeof info, "INSTALL NimBLE-Arduino FOR BT");
        else if(bleLink) snprintf(info, sizeof info, "%.1f MS  PK %lu  LOST %lu", ble::linkIntervalUs / 1000.0f, (unsigned long)ble::sentPk, (unsigned long)(ble::lost + ble::failPk));
        else snprintf(info, sizeof info, "ENTER OK  ESC BACK  GO CLOSE");
        setFoot(info);
        present(); return;
    }
    if(setPage == SP_MIDI){
        char a[24], b[24];
        chName(a, sizeof a, chReqSyn >= 0 ? chReqSyn : chSyn, PROFILES[activeProfile].ch);
        chName(b, sizeof b, chReqDrm >= 0 ? chReqDrm : chDrm, drm::CH);
        snprintf(line, sizeof line, "SYNTH CH   < %s >", a); setRow(0, setSel, 15, line);
        snprintf(line, sizeof line, "DRUM CH    < %s >", b); setRow(1, setSel, 29, line);
        ui::hdots(0, 42, DISP_W);
        if(grooveMode){
            ui::text(4, 48, jiantMode ? "JIANT MODE: TRACK N ON CH N (1-6)." : "GROOVEBOX: SHRUB CH 4 / 5 / 10.");
            ui::text(4, 60, "THESE APPLY TO THE SINGLE ENGINES");
            ui::text(4, 72, "(BOOT DIN OR USB).");
        } else {
            char t[40]; snprintf(t, sizeof t, "ORIGINAL = THE PROFILE (%s CH%d)", PROFILES[activeProfile].name, PROFILES[activeProfile].ch);
            ui::text(4, 48, t);
            ui::text(4, 60, "SYNTH CH: ENGINES 1-9, NOTES + CC.");
            ui::text(4, 72, "DRUM CH: ENGINE 0 (SHRUB DRUMS 10).");
            ui::text(4, 84, "TAB STILL PICKS THE CC MAP.");
        }
        setFoot("</> CHANGE  ESC BACK  GO CLOSE");
        present(); return;
    }
    if(setPage == SP_POWER){
        { char bar[8]; for(int i = 0; i < BRI_N; i++) bar[i] = i <= briLvl ? '#' : '.'; bar[BRI_N] = 0;
          snprintf(line, sizeof line, "BRIGHTNESS < %s > %d%%", bar, (BRI[briLvl] * 100 + 127) / 255); setRow(0, setSel, 15, line); }
        { static const char* const LM[LED_MODES] = {"OFF", "ON (SCREEN 100%)"}; snprintf(line, sizeof line, "LED        < %s >", LM[ledMode]); setRow(1, setSel, 29, line); }
        snprintf(line, sizeof line, "DIM AFTER  < %s >", DIM_NAMES[dimIdx]); setRow(2, setSel, 43, line);
        snprintf(line, sizeof line, "DIM TO     < %s >", DIMTO_NAMES[dimToIdx]); setRow(3, setSel, 57, line);
        ui::hdots(0, 70, DISP_W);
        if(batPct >= 0) snprintf(line, sizeof line, "BATTERY  %d.%02d V   %d %%", batMv / 1000, (batMv % 1000) / 10, batPct);
        else snprintf(line, sizeof line, "BATTERY  NO READING");
        ui::text(4, 76, line);
        int mins, rate = batRate(&mins);
        if(rate == -999) snprintf(line, sizeof line, "TREND    MEASURING (%d/5 MIN)", mins < 0 ? 0 : mins);
        else if(rate > 0) snprintf(line, sizeof line, "TREND    +%d %%/H  CHARGING (USB)", rate);
        else if(rate == 0) snprintf(line, sizeof line, "TREND    STEADY (USB OR < 1 %%/H)");
        else { int left = batPct * 60 / -rate; snprintf(line, sizeof line, "TREND    %d %%/H  ~%dH %02dM LEFT", rate, left / 60, left % 60); }
        ui::text(4, 88, line);
        uint32_t up = millis() / 60000; snprintf(line, sizeof line, "UP       %luH %02luM", (unsigned long)(up / 60), (unsigned long)(up % 60));
        ui::text(4, 100, line);
        setFoot("</> CHANGE  ESC BACK  GO CLOSE");
        present(); return;
    }
    // SP_MAP
    ui::text(4, 20, "MIDI MAPPING: COMING SOON");
    ui::text(4, 36, "YOUR OWN CC MAP PER SYNTH: LEARNED");
    ui::text(4, 48, "FROM THE SYNTH'S KNOBS (MIDI IN)");
    ui::text(4, 60, "OR TYPED IN, WITH A MANUAL PAGE.");
    setFoot("ESC BACK  GO CLOSE");
    present();
}

// ─────────────────────────────────────────────────────────────────
// MANUAL (Esc): one page per engine / groovebox window / JIANT track
// ─────────────────────────────────────────────────────────────────

static constexpr int MAN_ROWS = 8;
static const char* const MAN_MEL[] = {
 "MELODY: EUCLIDEAN LEAD",
 "A Euclidean rhythm, a second one for",
 "the accents; it turns a step a bar.",
 "Pitches walk the scale: mostly steps,",
 "a leap answered by a step back, the",
 "accents on root, 3rd or 5th, the loop",
 "ends on root or 5th.",
 "",
 "V    new pattern",
 "F    new line, same rhythm",
 "Z    scale",
 "UP/DN energy: density + filter",
 "</>  root   - =  octave",
};
static const char* const MAN_BAS[] = {
 "BASS: RIFFS",
 "A one-bar riff from the style's set",
 "(tech house, deep, techno), 1-4 steps",
 "changed the same way every bar: a",
 "ghost, an octave, a dropped note.",
 "Bar 4 ends differently (approach,",
 "octave run, breath).",
 "",
 "V    new riff     F  new variation",
 "Z    style        X  scale",
 "UP/DN energy: more changes + filter",
 "</>  root   - =  octave",
};
static const char* const MAN_185[] = {
 "ML-185: STOCHASTIC STAGES (3ST)",
 "8 stages: pitch, velocity, length",
 "1-8 and a mode: 0 none, I one hit,",
 "II every pulse (division 1-4),",
 "I- one hit held. Info line: 3I 5M2..",
 "",
 "V    new notes (3st Random)",
 "F    new layout, same notes",
 "Z    RAW / SCALE / GATE",
 "     (as is / to the scale / only",
 "     the stages in the scale)",
 "X    scale",
 "C    PLAIN / PROB / RATCH / PROB+RAT",
 "SH+C length 16 / FREE (polymetric)",
 "UP/DN RAW octave  </> root",
};
static const char* const MAN_ACD[] = {
 "ACID: 303 LINES",
 "Pitches from the scale: root most,",
 "then octave, 7th, 5th, 3rd, 2nd.",
 "Beats always play, the rest by",
 "chance. 3-5 accents (open the",
 "filter), 2-3 slides as overlapping",
 "notes: real slides on TB-3 / SHRUB.",
 "",
 "V    new line",
 "F    new pitches, same rhythm",
 "Z    scale",
 "UP/DN energy: density + filter",
 "</>  root   - =  octave",
};
static const char* const MAN_ELC[] = {
 "ELECTRO: RIFFS",
 "DREX: 16ths with octave jumps.",
 "ROBO: straight, mechanical figures.",
 "BRKS: space and pushes.",
 "Short gates, accents open the",
 "filter, bar 4 ends differently.",
 "",
 "V    new riff     F  variation",
 "Z    style        X  scale",
 "UP/DN energy  </> root  - = octave",
};
static const char* const MAN_TUR[] = {
 "TURING: SHIFT REGISTER LOOP",
 "A 16-bit register: pitch, gate,",
 "accent and slide come from its bits.",
 "Each pass a bit may flip: 30% x",
 "(energy/127)^2. Energy low = locked",
 "loop, high = it keeps changing.",
 "",
 "V    new register",
 "F    flip 2-3 bits by hand",
 "Z    range 1-3 octaves",
 "X    scale",
 "UP/DN energy = flip chance",
 "</>  root",
};
static const char* const MAN_ARP[] = {
 "ARP: 16 FIGURES OVER CHORDS",
 "Detroit / trance progressions.",
 "Holes, ghosts, ties repeat every bar,",
 "bar 4 its own; starts over on each",
 "chord.",
 "",
 "V    new pattern",
 "F    new holes / ghosts / ties",
 "Z    figure (UP UPDN ALBRT GLASS..)",
 "X    rate (normal / half)",
 "C    scale",
 "UP/DN energy  </> root  - = octave",
};
static const char* const MAN_STB[] = {
 "STABS: DUB TECHNO CHORDS",
 "The dub figure (and-of-1 + more) or",
 "offbeat stabs, chords moving in",
 "parallel. Energy adds stabs on fixed",
 "places. On SHRUB a dub echo scene.",
 "",
 "V    new pattern",
 "F    flux",
 "Z    colour: m7 / m9 / min / sus",
 "X    scale",
 "UP/DN energy  </> root  - = octave",
};
static const char* const MAN_PAD[] = {
 "PAD: ATMOSPHERES",
 "Deep / Detroit chords, held; shared",
 "tones keep sounding. Sparkles",
 "between the changes, more with",
 "energy. On SHRUB a full scene.",
 "",
 "V    new pattern",
 "Z    scene: DUB / AIR / DARK / GLASS",
 "X    entry: on the change or late",
 "C    scale",
 "UP/DN energy  </> root  - = octave",
};
static const char* const MAN_DRM[] = {
 "DRUMS: 16 GENRES + GRIDS",
 "8 lanes (kick snare clap hats tom",
 "rim cowbell); a step hits when its",
 "level clears the density. Hat lines,",
 "ghosts, bar 2/4 variations, a fill",
 "in bar 4. Energy sweeps the same",
 "groove denser or sparser.",
 "",
 "V    new pattern   F  flux",
 "Z    genre (or </>)",
 "X    complexity",
 "UP/DN energy",
 "Channel: SHRUB drums 10 (SETTINGS)",
};
static const char* const MAN_GRD[] = {
 "GRIDS (MUTABLE INSTRUMENTS)",
 "A 5x5 map of drum patterns: X / Y",
 "pick a point, the pattern is mixed",
 "from the 4 nodes around it. Energy",
 "is the fill: kick first, then hats,",
 "then snare. Level >192 = accent.",
 "",
 "</>     X        SHIFT+</>  Y",
 "X key   MAP / EUCLID",
 "C       chaos 0/32/64/96/127",
 "V       new point (Euclid lengths)",
 "F       new chaos",
 "OPT     tilt = X / Y",
};
static const char* const MAN_GBAS[] = {
 "GROOVEBOX BASS",
 "Written against the kick: it reads",
 "the drums and answers them. Each V",
 "a riff on the pattern; bars 2 and 4",
 "answer, bar 4 a turnaround.",
 "",
 "V    new riff     F  vary",
 "Z    pattern      X  kick reading",
 "C    scale",
 "</>  octave -2..+2",
 "UP/DN energy",
 "A S D mute bass / synth / drums",
};
static const char* const MAN_GSYN[] = {
 "GROOVEBOX SYNTH",
 "Stabs, Pad, Arp or Melody over the",
 "style's progression. It leaves room",
 "when the bass is busy.",
 "",
 "V    new part     F  flux",
 "Z    part         X  sound",
 "C    scale",
 "</>  root (the bass follows)",
 "UP/DN energy   - =  octave",
};
static const char* const MAN_GDRM[] = {
 "GROOVEBOX DRUMS",
 "The drum style drives everything:",
 "tempo range, bass, synth part,",
 "progression.",
 "",
 "V    new pattern  F  flux",
 "Z    style (or </>)",
 "X    complexity",
 "UP/DN energy",
 "HOLD V  new everything",
 "TAB  next window   M  mute all",
};
static const char* const MAN_JSYN[] = {
 "JIANT T3: LEAD (CH 3)",
 "Melody, ML-185 or Turing over the",
 "groovebox harmony.",
 "",
 "V    new lead     F  flux",
 "Z    MELODY / ML-185 / TURING",
 "X    the lead's mode (185 / Turing)",
 "C    scale",
 "</>  root (everything follows)",
 "UP/DN energy",
 "1-6  mute T1-T6   TAB next track",
};
static const char* const MAN_JCHD[] = {
 "JIANT T4: CHORDS (CH 4)",
 "The progression's chord, voiced near",
 "the last one.",
 "",
 "Z    rhythm: STAB OFFBEAT PUMP DUB",
 "     PAD SYNC",
 "X    voicing: TRIAD 7TH SUS OPEN",
 "C    gate: SHORT MED LONG",
 "V    new rhythm   F  vary",
 "</>  octave       UP/DN energy",
 "Auto (I): CC102 breathes over 4 bars",
};
static const char* const MAN_JARP[] = {
 "JIANT T5: ARP (CH 5)",
 "The chord's tones over 1-3 octaves,",
 "a 2-bar figure, bar 4 its own.",
 "",
 "Z    UP DOWN UP-DN RANDOM PEDAL",
 "X    rate 1/16  1/8  1/32",
 "C    range 1-3 octaves",
 "V    new figure   F  vary",
 "</>  octave       UP/DN energy",
 "Auto (I): CC102 sweeps over 2 bars",
};
static const char* const MAN_JACD[] = {
 "JIANT T6: ACID (CH 6)",
 "A 303 line on the chord's root: root",
 "most, octave, 5th, 3rd, 7th, 9th.",
 "Accents open the filter, slides are",
 "overlapping notes.",
 "",
 "Z    density SPARSE MID BUSY",
 "X    slides LOW MID HIGH",
 "C    accents LOW MID HIGH",
 "V    new line     F  vary",
 "</>  octave       UP/DN energy",
 "Auto (I): CC102/103/104",
};
static const char* const MAN_COMMON[] = {
 "",
 "-- EVERYWHERE --",
 "SPACE play/stop   [ ] BPM",
 "I     automation on/off (A badge)",
 "M     mute   B undo   P preset",
 "R     REC: follow the recorder",
 "      (hold R: length, count-in)",
 "OPT   tilt -> energy",
 "SHIFT+1-8 save  CTRL+1-8 load",
 "FN    key map    GO settings",
 "ESC   this manual",
};
#define MANPAGE(a) { a, (int)(sizeof(a) / sizeof(a[0])) }
struct ManPage { const char* const* l; int n; };
static ManPage manPage(){
    if(grooveMode){
        int w = grv::g.win;
        if(w == grv::W_DRM) return drm::genre == drm::GENRE_GRIDS ? ManPage MANPAGE(MAN_GRD) : ManPage MANPAGE(MAN_GDRM);
        if(w == grv::W_BAS) return ManPage MANPAGE(MAN_GBAS);
        if(jiantMode){
            if(w == grv::W_CHD) return ManPage MANPAGE(MAN_JCHD);
            if(w == grv::W_ARP) return ManPage MANPAGE(MAN_JARP);
            if(w == grv::W_ACD) return ManPage MANPAGE(MAN_JACD);
            return ManPage MANPAGE(MAN_JSYN);
        }
        return ManPage MANPAGE(MAN_GSYN);
    }
    switch(engine){
        case ENGINE_MELODY:  return ManPage MANPAGE(MAN_MEL);
        case ENGINE_BASS:    return ManPage MANPAGE(MAN_BAS);
        case ENGINE_ML185:   return ManPage MANPAGE(MAN_185);
        case ENGINE_ACID:    return ManPage MANPAGE(MAN_ACD);
        case ENGINE_ELECTRO: return ManPage MANPAGE(MAN_ELC);
        case ENGINE_TURING:  return ManPage MANPAGE(MAN_TUR);
        case ENGINE_ARP:     return ManPage MANPAGE(MAN_ARP);
        case ENGINE_STABS:   return ManPage MANPAGE(MAN_STB);
        case ENGINE_PAD:     return ManPage MANPAGE(MAN_PAD);
        default:             return drm::genre == drm::GENRE_GRIDS ? ManPage MANPAGE(MAN_GRD) : ManPage MANPAGE(MAN_DRM);
    }
}
// Lines of the current page (the common keys appended); line(i) fills *out if given
static int manLines(const char** out, int i = -1){
    ManPage p = manPage();
    int n = p.n + (int)(sizeof(MAN_COMMON) / sizeof(MAN_COMMON[0]));
    if(out && i >= 0 && i < n) *out = i < p.n ? p.l[i] : MAN_COMMON[i - p.n];
    return n;
}
static void renderManual(){
    sprite.fillSprite(C_BLK);
    const char* nm = grooveMode ? grv::WIN_NAMES[grv::g.win] : ENG_NAMES[engine];
    char t[20]; snprintf(t, sizeof t, "MANUAL  %s", nm);
    ui::header("MAN", t, currentBpm, isPlaying, isMuteAll, !isMuteCC);
    int n = manLines(nullptr);
    if(manTop > n - MAN_ROWS) manTop = max(0, n - MAN_ROWS);
    for(int k = 0; k < MAN_ROWS && manTop + k < n; k++){
        const char* l = ""; manLines(&l, manTop + k);
        bool title = (manTop + k == 0) || (l[0] == '-' && l[1] == '-');
        if(title && manTop + k == 0){ sprite.fillRect(0, 14 + k * 12, DISP_W, 12, ui::FG); ui::text(4, 16 + k * 12, l, 1, ui::BG); }
        else ui::text(4, 16 + k * 12, l);
    }
    if(n > MAN_ROWS){                                  // scroll bar
        int h = 96 * MAN_ROWS / n, y = 14 + 96 * manTop / n;
        sprite.fillRect(DISP_W - 3, y, 2, max(h, 6), ui::FG);
    }
    char f[40]; snprintf(f, sizeof f, "^v SCROLL  </> PAGE  ESC CLOSE  %d/%d", min(n, manTop + MAN_ROWS), n);
    setFoot(f);
    present();
}

// ─────────────────────────────────────────────────────────────────
// REC (hold R): length, count-in, the end; and how it works
// ─────────────────────────────────────────────────────────────────
static void renderRecMenu(){
    sprite.fillSprite(C_BLK);
    ui::header("REC", "FOLLOW THE RECORDER", currentBpm, isPlaying, isMuteAll, !isMuteCC);
    char line[44];
    snprintf(line, sizeof line, "LENGTH     < %d BARS >", REC_LEN[recLenIdx]); setRow(0, recSel, 15, line);
    snprintf(line, sizeof line, "COUNT-IN   < %s >", recCountIn ? "1 BAR (16 STEPS)" : "OFF"); setRow(1, recSel, 29, line);
    snprintf(line, sizeof line, "AT THE END < %s >", recEndStop ? "SEND STOP" : "QUIET"); setRow(2, recSel, 43, line);
    ui::hdots(0, 56, DISP_W);
    ui::text(4, 61, "R: STOP, WAIT FOR CLOCK + START (USB,");
    ui::text(4, 72, "DIN IN OR BT). COUNT-IN: SKIP 1 BAR,");
    ui::text(4, 83, "THEN PLAY THE BARS ON THEIR CLOCK AND");
    ui::text(4, 94, "GO QUIET AFTER THE LAST STEP. R AGAIN");
    ui::text(4, 105, "OR SPACE: CANCEL.");
    setFoot("^v ROW  </> CHANGE  R/ESC CLOSE");
    present();
}

// ─────────────────────────────────────────────────────────────────
// SHRUB PRESET (P): the number big, the neighbours small
// ─────────────────────────────────────────────────────────────────
static void renderPreset(int sel, bool pending){
    sprite.fillSprite(C_BLK);
    char who[16]; if(jiantMode) snprintf(who, sizeof who, "JIANT T%d", grv::WIN_TRACK[grv::g.win]); else snprintf(who, sizeof who, "SHRUB");
    ui::header("PRE", who, currentBpm, isPlaying, isMuteAll, !isMuteCC);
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
    if(jiantMode){
        int w = grv::g.win;
        L[n++] = "SPC PLAY  V NEW  HOLD V ALL  B UNDO";
        L[n++] = "TAB T1-T6  1-6 MUTE  M ALL  I AUTO";
        L[n++] = w==grv::W_DRM ? "Z </> STYLE  X CPLX  F FLUX" : w==grv::W_BAS ? "Z PATTERN  X KICK  C SCALE  F VARY" :
                 w==grv::W_SYN ? "Z LEAD  X MODE  C SCALE  F FLUX" : w==grv::W_CHD ? "Z RHYTHM  X VOICING  C GATE  F VARY" :
                 w==grv::W_ARP ? "Z DIR  X RATE  C RANGE  F VARY" : "Z DENSITY  X SLIDE  C ACCENT  F VARY";
        L[n++] = w==grv::W_DRM ? "UP/DN ENERGY  </> STYLE" : w==grv::W_SYN ? "UP/DN ENERGY  </> ROOT  -= OCT" : "UP/DN ENERGY  </> OCTAVE";
        L[n++] = "JIANT: ROUTE CH1-6, DRUM ON T1";
        L[n++] = "[ ] BPM SHIFT+1-8 SAVE OPT TILT";
        L[n++] = "CTRL+1-8 LOAD, ENTER CONFIRMS";
        L[n++] = "FN+[ ]LAT +R LAT0 +M AUTO +O ROT";
    } else if(grooveMode){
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
        else if(grv::g.win>=grv::W_CHD) renderJnt(grv::g.win - grv::W_CHD);
        else                            renderSeq();
        grooveStrip();
    }
    else if(engine==ENGINE_DRUMS) renderDrums();
    else                          renderSeq();

    uint32_t now=millis();
    if(xRec != XR_OFF && !(xRec == XR_RUN && xIdx >= xCountTicks())){   // REC: waiting / counting in
        int x = 30, y = 30, w = 180, h = 62;
        sprite.fillRect(x, y, w, h, ui::BG);
        sprite.drawRect(x, y, w, h, ui::FG); sprite.drawRect(x + 2, y + 2, w - 4, h - 4, ui::FG);
        char m[24];
        if(xRec == XR_WAIT){
            snprintf(m, sizeof m, "REC %d BARS", REC_LEN[recLenIdx]);
            ui::text(DISP_W/2, y + 15, m, 2, ui::FG, MC_DATUM);
            ui::text(DISP_W/2, y + 34, "WAITING FOR CLOCK + START", 1, ui::FG, MC_DATUM);
            ui::text(DISP_W/2, y + 48, recCountIn ? "COUNT-IN 1 BAR   R CANCEL" : "NO COUNT-IN   R CANCEL", 1, ui::FG, MC_DATUM);
        } else {
            int beat = (xIdx < 0 ? 0 : xIdx) / 24 + 1;
            snprintf(m, sizeof m, "COUNT-IN %d", beat);
            ui::text(DISP_W/2, y + 20, m, 2, ui::FG, MC_DATUM);
            snprintf(m, sizeof m, "THEN %d BARS   %d BPM", REC_LEN[recLenIdx], currentBpm);
            ui::text(DISP_W/2, y + 44, m, 1, ui::FG, MC_DATUM);
        }
    }
    else if(loadArm>=0){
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
