#ifndef INTERFACE_H
#define INTERFACE_H

// =============================================================================
// SE-02 BRAIN v16.0 — Interface.h
// UI: Brain full-screen view + v13.5 sequencer visualizer (verbatim)
// =============================================================================

#include "Definitions.h"
#include "Sequencer.h"     // for melEng (Marbles visualizer needs it)

// ─────────────────────────────────────────────────────────────────
// FLASH MESSAGE
// ─────────────────────────────────────────────────────────────────

static void uiFlash(const char* msg, uint16_t color=C_WHT){
    strncpy(flashMsg,msg,sizeof(flashMsg)-1);
    flashMsg[sizeof(flashMsg)-1]=0;
    flashTime=millis();
    flashColor=color;
}

// ─────────────────────────────────────────────────────────────────
// MAIN RENDER
// ─────────────────────────────────────────────────────────────────

static void renderUI(){
    sprite.fillSprite(C_BLK);

    // ══════════════════════════════════════════════════════════════
    // ENGINE_PRESET: Brain v16 Full-Screen UI
    // ══════════════════════════════════════════════════════════════
    if(engine==ENGINE_PRESET){
        // Title: BRAIN [complexity]
        sprite.setTextColor(CX_COLORS[complexity]); sprite.setTextSize(2);
        sprite.setCursor(4,2);
        sprite.printf("BRAIN [%s]", CX_NAMES[complexity]);

        // Device + Root info
        sprite.setTextColor(C_GRY); sprite.setTextSize(1);
        sprite.setCursor(4,22);
        sprite.printf("Device: %s  Root: %s%d  E:%d",
            PROFILES[activeProfile].name, NOTE_NAMES[rootNote%12], rootNote/12-1, rawEnergy);

        // Category selector with arrows
        sprite.setTextColor(C_WHT); sprite.setTextSize(2);
        sprite.setCursor(4,38);
        sprite.printf("< %s >", BRAIN_CAT_NAMES[brainCategory]);

        // Sync/Wave state from last generation
        if(brainDone) {
            sprite.setTextColor(C_DGRY); sprite.setTextSize(1);
            sprite.setCursor(140,42);
            sprite.printf("Sync:%s Wave:%s",
                genSyncOn ? "ON" : "OFF",
                genWaveChoice==1 ? "SAW" : (genWaveChoice==2 ? "SQR" : "---"));
        }

        // Progress bar
        int barX=4, barY=60, barW=230, barH=12;
        sprite.drawRect(barX,barY,barW,barH,C_GRY);
        if(brainActive || brainDone){
            int fillW;
            if(brainDone) fillW = barW-2;
            else fillW = (brainTotal>0) ? (barW-2)*brainProgress/brainTotal : 0;
            sprite.fillRect(barX+1,barY+1,fillW,barH-2, CX_COLORS[complexity]);
        }

        // Status + Rating prompt
        sprite.setTextSize(2); sprite.setCursor(4,78);
        if(brainDone){
            if(canRate){
                sprite.setTextColor(C_YLW); sprite.print("RATE: ");
                sprite.setTextColor(C_GRN); sprite.print("Y");
                sprite.setTextColor(C_WHT); sprite.print("/");
                sprite.setTextColor(C_RED); sprite.print("N");
            } else {
                sprite.setTextColor(C_GRN); sprite.print("DONE");
            }
        } else if(brainActive){
            sprite.setTextColor(C_ORG); sprite.print("UPLOADING...");
        } else {
            sprite.setTextColor(C_DGRY);
            sprite.print("V=Generate");
        }

        // Controls hint
        sprite.setTextSize(1); sprite.setTextColor(C_DGRY);
        sprite.setCursor(4,DISP_H-10);
        sprite.printf("C=%s  </>=Cat  1-3=Seq", CX_NAMES[complexity]);

        sprite.pushSprite(0,0);
        return;  // Skip sequencer UI
    }

    // ══════════════════════════════════════════════════════════════
    // STANDARD SEQUENCER UI (Engines 1-3) — verbatim from v13.5
    // ══════════════════════════════════════════════════════════════

    // ── Header ──
    sprite.setTextColor(C_WHT); sprite.setTextSize(2);
    sprite.setCursor(2,2); sprite.printf("%3d",currentBpm);

    // Engine badge (colored)
    uint16_t ec2=(engine==ENGINE_BASS)?C_MAG:(engine==ENGINE_ML185)?C_YLW:C_CYN;
    sprite.fillRect(46,1,24,16,ec2);
    sprite.setTextColor(C_BLK); sprite.setTextSize(1);
    sprite.setCursor(48,5); sprite.print(ENG_NAMES[engine]);

    // Sub-preset
    sprite.setTextColor(C_GRY); sprite.setCursor(74,8);
    if(engine==ENGINE_BASS) sprite.print(BG_NAMES[curBassGen]);
    else sprite.print(SC_NAMES[curScale]);

    // Root note
    int ni=rootNote%12, oc=rootNote/12-1;
    sprite.setTextColor(C_WHT); sprite.setTextSize(2);
    sprite.setCursor(100,2); sprite.printf("%s%d",NOTE_NAMES[ni],oc);

    // Device profile
    sprite.setTextSize(1); sprite.setTextColor(C_ORG);
    sprite.setCursor(138,8); sprite.print(PROFILES[activeProfile].name);

    // Energy meter
    uint16_t ec=energy>90?C_RED:(energy>50?C_ORG:C_GRN);
    sprite.setTextColor(ec); sprite.setTextSize(2);
    sprite.setCursor(160,2); sprite.printf("E%3d",energy);

    // Status icons
    sprite.setTextSize(1); sprite.setTextColor(C_WHT);
    if(isMuteCC) sprite.drawString("A",210,8);
    if(isMuteAll) sprite.drawString("M",222,8);
    if(isPlaying) sprite.fillTriangle(230,3,230,17,238,10,C_GRN);
    else sprite.drawRect(230,3,8,14,C_WHT);

    // ── Timbre Visualizer (4 panels) ──
    int vy=HDR_H, vw=58, vh=VIZ_H-2;

    // Panel 1: Energy bar
    sprite.drawRect(1,vy+1,vw,vh,C_DGRY);
    int bh=constrain((vh-4)*energy/127,0,vh-4);
    sprite.fillRect(3,vy+vh-1-bh,vw-4,bh,ec);
    sprite.setTextSize(1); sprite.setTextColor(C_GRY);
    sprite.setCursor(4,vy+vh-8); sprite.printf("E:%d",energy);

    // Panel 2: Cutoff circle
    int acx=vw+4+vw/2, acy=vy+vh/2;
    sprite.drawCircle(acx,acy,14,C_DGRY); sprite.fillCircle(acx,acy,12,C_BLK);
    sprite.fillCircle(acx,acy,constrain(12*timbre.cutoff/127,0,12),
        timbre.cutoff>80?C_ORG:C_CYN);
    sprite.setCursor(vw+5,vy+vh-8); sprite.printf("CF:%d",timbre.cutoff);

    // Panel 3: XMod waveform
    int wx=(vw+1)*2+1; sprite.drawRect(wx,vy+1,vw,vh,C_DGRY);
    int mid=vy+1+vh/2, amp=map(timbre.xmod,0,127,1,vh/2-2);
    for(int i=2;i<vw-2;i+=2)
        sprite.drawPixel(wx+i,mid+((i%4==0)?amp:-amp),timbre.xmod>60?C_RED:C_WHT);
    sprite.setCursor((vw+1)*2+4,vy+vh-8); sprite.printf("XM:%d",timbre.xmod);

    // Panel 4: Decay envelope
    int ex2=(vw+1)*3+1; sprite.drawRect(ex2,vy+1,vw,vh,C_DGRY);
    int dp=map(timbre.flt1Decay,0,127,vw/6,vw-4);
    sprite.drawLine(ex2+2,vy+vh-1,ex2+4,vy+3,C_WHT);
    sprite.drawLine(ex2+4,vy+3,ex2+dp,vy+vh-1,C_CYN);
    sprite.setCursor((vw+1)*3+4,vy+vh-8); sprite.printf("DC:%d",timbre.flt1Decay);

    // ── Step Grid ──
    int gy=GRID_Y, cw=14, ch=18, gap=1;
    int curS=globalStep%PAT_LEN;

    if(engine==ENGINE_MELODY){
        // ── Marbles-style Visualizer ──
        // Blue bars = Layer A rhythm, Magenta dots = Layer B accents,
        // Orange marker = current phase offset
        for(int i=0;i<PAT_LEN;i++){
            int cx=i*(cw+gap), cy=gy;
            bool cur=(i==curS)&&isPlaying;
            int phaseIdx=(i+melEng.phase)%PAT_LEN;

            // Layer A: main rhythm bars
            bool trigA=euclidHit(phaseIdx,melEng.hitsA,melEng.stepsA);
            if(trigA){
                int bh2=map(pattern[i].velocity,0,127,3,ch);
                if(cur) sprite.fillRect(cx,cy,cw,ch,C_WHT);
                else    sprite.fillRect(cx,cy+ch-bh2,cw,bh2,C_BLU);
            } else {
                if(cur) sprite.drawRect(cx,cy,cw,ch,C_WHT);
                else    sprite.drawRect(cx,cy,cw,ch,C_DGRY);
            }

            // Layer B: polyrhythmic accent dots (magenta, top of cell)
            bool trigB=euclidHit(safeMod(i, melEng.stepsB),melEng.hitsB,melEng.stepsB);
            if(trigB) sprite.fillCircle(cx+cw/2, cy+3, 2, C_MAG);

            // Phase offset marker (orange tick at bottom)
            if(i==melEng.phase) sprite.fillRect(cx, cy+ch-2, cw, 2, C_ORG);
        }
    } else {
        // Standard grid for Bass and ML-185
        for(int i=0;i<PAT_LEN;i++){
            int cx=i*(cw+gap), cy=gy;
            Step *s=&pattern[i];
            bool cur=(i==curS)&&isPlaying;
            bool has=(s->velocity>0);

            if(engine==ENGINE_ML185){
                // ML-185: color by stage type
                uint16_t stc=C_DGRY;
                if(s->stage==ST_PLAY)  stc=C_GRN;
                else if(s->stage==ST_SLIDE) stc=C_CYN;
                else if(s->stage==ST_SKIP)  stc=C_RED;
                if(cur) sprite.fillRect(cx,cy,cw,ch,C_WHT);
                else if(has) sprite.fillRect(cx,cy,cw,ch,stc);
                else sprite.drawRect(cx,cy,cw,ch,stc);
                // Stage letter
                sprite.setTextSize(1);
                sprite.setTextColor(cur?C_BLK:C_WHT);
                sprite.setCursor(cx+4,cy+5);
                sprite.print(ST_CHARS[s->stage]);
            } else {
                // Bass engine: kick/offbeat/ghost coloring
                bool isOff=(i==2||i==6||i==10||i==14);
                bool isKick=(i==0||i==4||i==8||i==12);
                if(cur) sprite.fillRect(cx,cy,cw,ch,C_WHT);
                else if(isKick) sprite.drawRect(cx,cy,cw,ch,C_RED);
                else if(has&&isOff) sprite.fillRect(cx,cy,cw,ch,C_GRN);
                else if(has) sprite.fillRect(cx,cy,cw,ch,C_CYN);
                else sprite.drawRect(cx,cy,cw,ch,C_DGRY);
            }
        }
    }

    // ── Info Bar ──
    int iby=gy+ch+3;
    sprite.setTextSize(1); sprite.setTextColor(C_WHT); sprite.setCursor(2,iby);
    if(engine==ENGINE_ML185){
        int np=0,nr=0,ns=0,nk=0;
        for(int i=0;i<PAT_LEN;i++){
            if(pattern[i].stage==ST_PLAY) np++;
            else if(pattern[i].stage==ST_REST) nr++;
            else if(pattern[i].stage==ST_SLIDE) ns++;
            else nk++;
        }
        sprite.printf("P%d R%d S%d K%d %s",np,nr,ns,nk,ml185_legacy?"[RAW]":"[SCL]");
    } else if(engine==ENGINE_MELODY){
        sprite.printf("E%d/%d P%d/%d ph%d",
            melEng.hitsA,melEng.stepsA,melEng.hitsB,melEng.stepsB,melEng.phase);
    } else {
        int hits=0; for(int i=0;i<PAT_LEN;i++) if(pattern[i].velocity>0) hits++;
        sprite.printf("HITS:%d/16 %s",hits,BG_NAMES[curBassGen]);
    }

    // Latency indicator
    if(latencyComp!=0){
        sprite.setTextSize(1);
        sprite.setTextColor(latencyComp>0?C_ORG:C_GRN);
        sprite.setCursor(2,DISP_H-10);
        sprite.printf("LAT:%+dus",latencyComp);
    }

    // ── Flash Message Overlay ──
    uint32_t now=millis();
    if(flashMsg[0]&&(now-flashTime<600)){
        sprite.fillRect(80,58,80,18,flashColor);
        sprite.setTextColor(flashColor==C_WHT?C_BLK:C_WHT);
        sprite.setTextSize(1);
        sprite.drawString(flashMsg,86,62);
    } else flashMsg[0]=0;

    // Save confirmation overlay
    if(saveFlash&&(now-saveTime<800)){
        sprite.fillRect(95,60,50,16,C_WHT);
        sprite.setTextColor(C_BLK); sprite.setTextSize(1);
        sprite.drawString("SAVED",102,64);
    } else saveFlash=false;

    sprite.pushSprite(0,0);
}

#endif // INTERFACE_H
