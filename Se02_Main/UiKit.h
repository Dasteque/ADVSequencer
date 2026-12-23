#ifndef UIKIT_H
#define UIKIT_H

// =============================================================================
// SE-02 BRAIN — UiKit.h
// Monochrome Elektron Digitakt-2 style widgets: black screen, white pixels.
// Full 240x135 layout shared by every engine:
//
//   y   0..11   header    [ENG] synth chN ..............  BPM 124  >
//   y  13       dotted rule
//   y  15..90   2 x 4 parameter cells (knob or value)
//   y  92       dotted rule
//   y  95..116  16-step trig row (+ playhead bar)
//   y 121..134  info line
// =============================================================================

#include "Definitions.h"

namespace ui {

static const uint16_t FG = C_WHT;
static const uint16_t BG = C_BLK;

// ── Geometry ──
static const int HEAD_H   = 12;
static const int CELL_Y   = 15;
static const int CELL_W   = 60;
static const int CELL_H   = 38;
static const int RULE1_Y  = 13;
static const int RULE2_Y  = 93;
static const int STEP_Y   = 99;
static const int STEP_W   = 12;
static const int STEP_H   = 12;
static const int INFO_Y   = 124;

// ── Text helpers (default 6x8 font) ──
static void text(int x, int y, const char* s, uint8_t size=1, uint16_t col=FG, textdatum_t d=TL_DATUM){
    sprite.setTextSize(size);
    sprite.setTextColor(col);
    sprite.setTextDatum(d);
    sprite.drawString(s, x, y);
    sprite.setTextDatum(TL_DATUM);
}

static void hdots(int x, int y, int w){ for(int i=0;i<w;i+=2) sprite.drawPixel(x+i, y, FG); }

// Inverted label box: white block, black text (Elektron "active" look)
static void badge(int x, int y, int w, const char* s){
    sprite.fillRect(x, y, w, 11, FG);
    text(x + w/2, y + 6, s, 1, BG, MC_DATUM);
}

// ── Header ──
// badge = engine name, left = synth/channel, right flags handled by caller args
// Battery: frame 15x8 plus a tip, three white sections inside (one per third of charge).
// Below 20 % the frame and tip turn red, so a low battery is seen at a glance.
static void battery(int x, int y, int pct){
    bool low = pct < 20;
    uint16_t fr = low ? C_RED : FG;
    sprite.drawRect(x, y, 15, 8, fr);
    if(low) sprite.drawRect(x + 1, y + 1, 13, 6, fr);          // double red frame
    sprite.fillRect(x + 15, y + 2, 2, 4, fr);
    int n = pct >= 67 ? 3 : pct >= 34 ? 2 : pct >= 10 ? 1 : 0;
    for(int k = 0; k < n; k++) sprite.fillRect(x + 2 + k * 4, y + 2, 3, 4, FG);
}

static void header(const char* eng, const char* left, int bpm, bool playing,
                   bool muteAll=false, bool autoOn=false, const char* extra=nullptr){
    badge(0, 0, 26, eng);
    text(31, 2, left);
    if(extra) text(150, 2, extra, 1, FG, TR_DATUM);
    int fx = 156;
    if(autoOn){ badge(fx, 0, 9, "A"); fx += 11; }   // A = automation is running
    if(muteAll){ badge(fx, 0, 9, "M"); }
    if(batPct >= 0) battery(177, 2, batPct);
    char b[12]; snprintf(b, sizeof(b), "%d.0", bpm);     // Digitakt shows tempo as 124.0
    text(228, 2, b, 1, FG, TR_DATUM);
    // play / stop icon at the far right
    if(playing) sprite.fillTriangle(232, 1, 232, 10, 239, 5, FG);
    else        sprite.fillRect(232, 2, 7, 7, FG);
    hdots(0, RULE1_Y, DISP_W);
}

// ── Parameter cells ──
static inline int cellX(int col){ return col * CELL_W; }
static inline int cellY(int row){ return CELL_Y + row * (CELL_H + 1); }

// Cell label: plain, or inverted when focused
static void cellLabel(int x, int y, const char* label, bool focus){
    if(focus) badge(x + 6, y, CELL_W - 12, label);
    else      text(x + CELL_W/2, y + 6, label, 1, FG, MC_DATUM);
}

// Knob: dotted track 135°..405°, solid value arc, pointer dot, value in the middle
static void knob(int col, int row, const char* label, int v127, const char* valStr=nullptr, bool focus=false){
    int x = cellX(col), y = cellY(row);
    cellLabel(x, y, label, focus);
    int cx = x + CELL_W/2, cy = y + 25, r = 12;
    v127 = constrain(v127, 0, 127);
    // dotted track
    for(int a = 135; a <= 405; a += 15){
        float rad = a * 0.0174533f;
        sprite.drawPixel(cx + (int)lroundf(cosf(rad) * r), cy + (int)lroundf(sinf(rad) * r), FG);
    }
    // value arc (2 px thick), split at 360 to stay inside 0..360
    float end = 135.0f + 270.0f * v127 / 127.0f;
    if(v127 > 0){
        if(end <= 360.0f) sprite.fillArc(cx, cy, r, r - 2, 135.0f, end, FG);
        else { sprite.fillArc(cx, cy, r, r - 2, 135.0f, 360.0f, FG); sprite.fillArc(cx, cy, r, r - 2, 0.0f, end - 360.0f, FG); }
    }
    float er = end * 0.0174533f;
    sprite.fillCircle(cx + (int)lroundf(cosf(er) * r), cy + (int)lroundf(sinf(er) * r), 2, FG);
    char b[8];
    if(!valStr){ snprintf(b, sizeof(b), "%d", v127); valStr = b; }
    text(cx, cy, valStr, 1, FG, MC_DATUM);
}

// Value cell: label + big value (size 2)
static void value(int col, int row, const char* label, const char* val, bool focus=false){
    int x = cellX(col), y = cellY(row);
    cellLabel(x, y, label, focus);
    uint8_t sz = (strlen(val) <= 5) ? 2 : 1;      // 5 chars x 12 px = cell width
    text(x + CELL_W/2, y + 26, val, sz, FG, MC_DATUM);
}

// ── Step row ──
enum StepLook : uint8_t {
    ST_EMPTY,    // outline only
    ST_TRIG,     // filled
    ST_TRIG_ALT, // filled with a black notch (slide / glide)
    ST_X,        // outline with X (skip)
    ST_MUTED     // single dot (disabled / outside length)
};

// Group of 4 gets a wider gap, like the Digitakt trig keys
// 16*12 + 15*2 + 3*3 = 231 px -> 4 px margin each side
static inline int stepX(int i){ return 4 + i * (STEP_W + 2) + (i / 4) * 3; }

static void step(int i, StepLook look, bool markAbove=false, bool markBelow=false){
    int x = stepX(i), y = STEP_Y;
    switch(look){
        case ST_EMPTY:    sprite.drawRect(x, y, STEP_W, STEP_H, FG); break;
        case ST_TRIG:     sprite.fillRect(x, y, STEP_W, STEP_H, FG); break;
        case ST_TRIG_ALT: sprite.fillRect(x, y, STEP_W, STEP_H, FG);
                          sprite.fillTriangle(x + 3, y + STEP_H - 3, x + STEP_W - 3, y + STEP_H - 3, x + STEP_W - 3, y + 3, BG); break;
        case ST_X:        sprite.drawRect(x, y, STEP_W, STEP_H, FG);
                          sprite.drawLine(x + 2, y + 2, x + STEP_W - 3, y + STEP_H - 3, FG);
                          sprite.drawLine(x + STEP_W - 3, y + 2, x + 2, y + STEP_H - 3, FG); break;
        case ST_MUTED:    sprite.drawPixel(x + STEP_W/2, y + STEP_H/2, FG); break;
    }
    if(markAbove) sprite.fillRect(x + STEP_W/2 - 1, y - 4, 3, 2, FG);   // accent
    if(markBelow) sprite.drawFastHLine(x + STEP_W/2 - 1, y + STEP_H + 6, 3, FG);   // beat / kick / bar start
}

// Playhead: bar under the step that sounded
static void playhead(int i){
    if(i < 0 || i > 15) return;
    int x = stepX(i);
    sprite.fillRect(x, STEP_Y + STEP_H + 2, STEP_W, 2, FG);
}

// Page dots (for 32-step patterns): ▪▫ like the Digitakt page LEDs
static void pages(int count, int current){
    int x = DISP_W - 6 - count * 8;
    for(int p = 0; p < count; p++){
        if(p == current) sprite.fillRect(x + p*8, INFO_Y + 1, 6, 4, FG);
        else             sprite.drawRect(x + p*8, INFO_Y + 1, 6, 4, FG);
    }
}

static void info(const char* left, const char* right=nullptr){
    hdots(0, RULE2_Y, DISP_W);
    if(left)  text(2, INFO_Y - 1, left);
    if(right) text(DISP_W - 2, INFO_Y - 1, right, 1, FG, TR_DATUM);
}

// Popup: black box, white double frame, centred text (Elektron message style)
static void popup(const char* msg){
    int w = max(70, (int)strlen(msg) * 12 + 16), h = 26;
    int x = (DISP_W - w) / 2, y = 40;
    sprite.fillRect(x, y, w, h, BG);
    sprite.drawRect(x, y, w, h, FG);
    sprite.drawRect(x + 2, y + 2, w - 4, h - 4, FG);
    text(DISP_W/2, y + h/2 + 1, msg, 2, FG, MC_DATUM);
}

// Horizontal progress bar
// Row of tabs, current one inverted (category / page selector)
static void tabs(int y, const char* const* names, int count, int current){
    int w = DISP_W / count;
    for(int i = 0; i < count; i++){
        int x = i * w;
        if(i == current){ sprite.fillRect(x + 1, y, w - 2, 13, FG); text(x + w/2, y + 7, names[i], 1, BG, MC_DATUM); }
        else            { sprite.drawRect(x + 1, y, w - 2, 13, FG); text(x + w/2, y + 7, names[i], 1, FG, MC_DATUM); }
    }
}

static void progress(int x, int y, int w, int h, int num, int den){
    sprite.drawRect(x, y, w, h, FG);
    int fw = (den > 0) ? (w - 4) * num / den : 0;
    if(fw > 0) sprite.fillRect(x + 2, y + 2, fw, h - 4, FG);
}

} // namespace ui

#endif // UIKIT_H
