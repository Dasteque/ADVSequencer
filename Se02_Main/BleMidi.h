#ifndef BLEMIDI_H
#define BLEMIDI_H

// =============================================================================
// SE-02 BRAIN — BleMidi.h
// Bluetooth LE MIDI: the Cardputer is the central, it scans, you pick a device in
// the BtnGO menu, it connects and sends the FM-1's traffic (the SHRUB profiles,
// drums, the groovebox, clock) there: instead of USB/DIN, or as well (ROUTE).
//
// Standard BLE-MIDI (MIDI 1.0 over BLE): service 03B80E5A-EDE8-4B33-A751-6CE34EC4C700,
// characteristic 7772E5DB-3868-4112-A1A9-F2669D106BF3, write without response.
// Each packet: a header byte (bit 7 + timestamp bits 12..7), then for every message
// a timestamp byte (bit 7 + bits 6..0) and the message with its status byte. The
// timestamp is the millisecond the MIDI task sent the message, so the receiver can
// play the messages with their real spacing even though BLE delivers them in bursts
// (SHRUB plays each message a fixed time after its timestamp, ~19 ms from a Mac).
//
// The MIDI task only puts messages into a lock-free queue (never waits for the radio);
// a separate task on core 1 packs them into packets every 2 ms and writes them, and
// does the scanning and connecting. The radio is only started when Bluetooth is ON
// (menu, kept in flash); OFF stops it and frees its memory.
// Needs the library NimBLE-Arduino (h2zero, 2.x) for Bluetooth. Without it the sketch
// still builds and the menu says so.
// =============================================================================

#include "Definitions.h"
#include <Preferences.h>

#if defined(SE02_BLE) && SE02_BLE && __has_include(<NimBLEDevice.h>)
  #include <NimBLEDevice.h>
  #define BLE_AVAILABLE 1
#else
  #define BLE_AVAILABLE 0
#endif

namespace ble {

// ── Message queue and BLE-MIDI packets (testable without a radio) ──
struct QMsg { uint16_t ts; uint8_t n, b[3]; };
static const int QN = 256;
static QMsg q[QN];
static volatile uint16_t qh = 0, qt = 0;            // the MIDI task writes qh, the BLE task qt
static volatile uint32_t lost = 0, sentPk = 0, failPk = 0;

static inline uint16_t stamp(){ return (uint16_t)(millis() & 0x1FFF); }
static void push(uint8_t st, uint8_t d1, uint8_t d2, uint8_t n){
    uint16_t h = qh, nh = (uint16_t)((h + 1) % QN);
    if(nh == qt){ lost++; return; }                  // full: drop rather than block the clock
    QMsg &m = q[h]; m.ts = stamp(); m.n = n; m.b[0] = st; m.b[1] = d1 & 0x7F; m.b[2] = d2 & 0x7F;
    __atomic_store_n(&qh, nh, __ATOMIC_RELEASE);
}
static void clear(){ qt = qh; }
// Packs queued messages into one BLE-MIDI packet of at most maxLen bytes; 0 = nothing queued.
// A new packet starts when the timestamp's high bits change (the header carries them).
static int pack(uint8_t* out, int maxLen){
    uint16_t h = __atomic_load_n(&qh, __ATOMIC_ACQUIRE);
    if(qt == h || maxLen < 5) return 0;
    int len = 0, hi = -1;
    while(qt != h){
        const QMsg &m = q[qt];
        int th = (m.ts >> 7) & 0x3F;
        if(len == 0){ out[len++] = (uint8_t)(0x80 | th); hi = th; }
        else if(th != hi || len + 1 + m.n > maxLen) break;
        out[len++] = (uint8_t)(0x80 | (m.ts & 0x7F));
        for(int i = 0; i < m.n; i++) out[len++] = m.b[i];
        qt = (uint16_t)((qt + 1) % QN);
    }
    return len;
}
static void out(uint8_t st, uint8_t d1, uint8_t d2, uint8_t n){ if(bleLink) push(st, d1, d2, n); }

// ── State shown in the menu ──
static const char* MIDI_SVC = "03B80E5A-EDE8-4B33-A751-6CE34EC4C700";
static const char* MIDI_CHR = "7772E5DB-3868-4112-A1A9-F2669D106BF3";
static const int DEV_MAX = 10;
struct Dev { char name[22]; char addr[18]; uint8_t type; int8_t rssi; bool midi; };
static Dev dev[DEV_MAX];
static volatile int devN = 0;
static volatile bool enabled = false, scanning = false, connecting = false;
static char linkName[22] = "";
static char savedAddr[18] = ""; static uint8_t savedType = 0; static char savedName[22] = "";
static volatile uint16_t linkIntervalUs = 0;          // the connection interval (x 1.25 ms units -> us)
static char status[32] = "OFF";
// Requests from the menu (loop), done by the BLE task
enum Req : uint8_t { R_NONE, R_ON, R_OFF, R_SCAN, R_CONNECT, R_DISCONNECT, R_FORGET, R_ROUTE };
static volatile uint8_t req = R_NONE; static volatile int reqDev = -1;
static volatile bool userDisc = false;

static void loadPrefs(){
    Preferences p; p.begin("se02cfg", true);
    enabled = p.getUChar("bt", 0) != 0;
    bleRoute = p.getUChar("btr", 0);
    p.getString("bta", savedAddr, sizeof savedAddr);
    p.getString("btn", savedName, sizeof savedName);
    savedType = p.getUChar("btt", 0);
    p.end();
}
static void savePrefs(){
    Preferences p; p.begin("se02cfg", false);
    p.putUChar("bt", enabled ? 1 : 0); p.putUChar("btr", bleRoute);
    p.putString("bta", savedAddr); p.putString("btn", savedName); p.putUChar("btt", savedType);
    p.end();
}

#if BLE_AVAILABLE
static NimBLEClient* client = nullptr;
static NimBLERemoteCharacteristic* chr = nullptr;
static volatile bool up = false;                       // the stack is running
static uint32_t lastTry = 0;

class ClientCB : public NimBLEClientCallbacks {
    void onDisconnect(NimBLEClient*, int) override { bleLink = false; chr = nullptr; snprintf(status, sizeof status, "DISCONNECTED"); }
};
static ClientCB clientCB;

static void stackOn(){
    if(up) return;
    NimBLEDevice::init("SE02-BRAIN");
    NimBLEDevice::setPower(3);                         // +3 dBm: a room, little power
    NimBLEDevice::setSecurityAuth(true, false, true);  // bonding if the device asks, no PIN
    up = true; snprintf(status, sizeof status, "ON");
}
static void stackOff(){
    bleLink = false; chr = nullptr;
    if(!up) return;
    if(client){ if(client->isConnected()) client->disconnect(); NimBLEDevice::deleteClient(client); client = nullptr; }
    NimBLEDevice::deinit(true);
    up = false; snprintf(status, sizeof status, "OFF");
}
// Scanning runs in the background (4 s), so a connected device keeps getting its MIDI
static void scanStart(){
    devN = 0; scanning = true; snprintf(status, sizeof status, "SCANNING...");
    NimBLEScan* sc = NimBLEDevice::getScan();
    sc->setActiveScan(true); sc->setInterval(45); sc->setWindow(30); sc->setDuplicateFilter(true);
    sc->clearResults();
    if(!sc->start(4000, false, true)){ scanning = false; snprintf(status, sizeof status, "SCAN FAILED"); }
}
static void scanCollect(){
    NimBLEScan* sc = NimBLEDevice::getScan();
    if(sc->isScanning()) return;
    NimBLEScanResults res = sc->getResults();
    NimBLEUUID svc(MIDI_SVC);
    int n = 0;
    for(int i = 0; i < res.getCount() && n < DEV_MAX; i++){
        const NimBLEAdvertisedDevice* d = res.getDevice(i);
        if(!d) continue;
        std::string nm = d->getName();
        bool midi = d->isAdvertisingService(svc);
        if(nm.empty() && !midi) continue;                 // unnamed beacons: not a synth
        Dev &e = dev[n++];
        snprintf(e.name, sizeof e.name, "%s", nm.empty() ? "(MIDI)" : nm.c_str());
        snprintf(e.addr, sizeof e.addr, "%s", d->getAddress().toString().c_str());
        e.type = d->getAddress().getType(); e.rssi = (int8_t)d->getRSSI(); e.midi = midi;
    }
    // MIDI devices first, then the strongest
    for(int a = 1; a < n; a++) for(int b = a; b > 0; b--){
        const Dev &x = dev[b - 1], &y = dev[b];
        bool swap = (!x.midi && y.midi) || (x.midi == y.midi && x.rssi < y.rssi);
        if(!swap) break;
        Dev t = dev[b]; dev[b] = dev[b - 1]; dev[b - 1] = t;
    }
    sc->clearResults();
    devN = n; scanning = false;
    if(bleLink) snprintf(status, sizeof status, "CONNECTED, %d FOUND", n);
    else snprintf(status, sizeof status, n ? "%d FOUND" : "NOTHING FOUND", n);
}
// BLE-MIDI packet in: header, then [timestamp][status][data..] ...; only the realtime
// bytes (F8 clock, FA Start, FB Continue, FC Stop) are kept, for REC (R)
static void onNotify(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool){
    size_t i = 1;
    while(i < n){
        uint8_t ts = d[i++];
        if(!(ts & 0x80)){ while(i < n && !(d[i] & 0x80)) i++; continue; }   // running-status data
        if(i >= n) break;
        uint8_t st = d[i++];
        if(st >= 0xF8){ xinPush(st); continue; }
        while(i < n && !(d[i] & 0x80)) i++;                                    // the message's data
    }
}

static bool doConnect(const char* addr, uint8_t type, const char* name){
    connecting = true; snprintf(status, sizeof status, "CONNECTING...");
    if(client && client->isConnected()) client->disconnect();
    bleLink = false; chr = nullptr;
    if(!client){ client = NimBLEDevice::createClient(); client->setClientCallbacks(&clientCB, false); }
    client->setConnectionParams(6, 12, 0, 300);        // 7.5..15 ms, as BLE-MIDI asks
    client->setConnectTimeout(5000);
    bool ok = client->connect(NimBLEAddress(std::string(addr), type), true);
    NimBLERemoteService* s = ok ? client->getService(MIDI_SVC) : nullptr;
    NimBLERemoteCharacteristic* c = s ? s->getCharacteristic(MIDI_CHR) : nullptr;
    if(!c || !(c->canWriteNoResponse() || c->canWrite())){
        if(client->isConnected()) client->disconnect();
        connecting = false; snprintf(status, sizeof status, ok ? "NOT A MIDI DEVICE" : "CONNECT FAILED");
        return false;
    }
    if(c->canNotify()) c->subscribe(true, onNotify);   // its clock / Start / Stop for REC (R)
    chr = c; clear();
    snprintf(linkName, sizeof linkName, "%s", name);
    snprintf(savedAddr, sizeof savedAddr, "%s", addr); savedType = type; snprintf(savedName, sizeof savedName, "%s", name);
    savePrefs();
    linkIntervalUs = (uint16_t)(client->getConnInfo().getConnInterval() * 1250u);
    connecting = false; userDisc = false;
    bleLink = true; snprintf(status, sizeof status, "CONNECTED");
    return true;
}

static void task(void*){
    static uint8_t buf[244];
    for(;;){
        uint8_t r = req; req = R_NONE;
        switch(r){
            case R_ON:  enabled = true;  savePrefs(); stackOn(); break;
            case R_OFF: enabled = false; savePrefs(); stackOff(); break;
            case R_SCAN: if(!up) stackOn(); if(!scanning) scanStart(); break;
            case R_ROUTE: bleRoute = bleRoute ? 0 : 1; savePrefs(); break;
            case R_CONNECT:
                if(!up) stackOn();
                if(scanning){ NimBLEDevice::getScan()->stop(); scanning = false; }
                if(reqDev >= 0 && reqDev < devN){ Dev d = dev[reqDev]; doConnect(d.addr, d.type, d.name); }
                break;
            case R_DISCONNECT: userDisc = true; bleLink = false; chr = nullptr; if(client && client->isConnected()) client->disconnect(); snprintf(status, sizeof status, "DISCONNECTED"); break;
            case R_FORGET: userDisc = true; savedAddr[0] = 0; savedName[0] = 0; savePrefs(); if(client && client->isConnected()) client->disconnect(); bleLink = false; snprintf(status, sizeof status, "FORGOTTEN"); break;
            default: break;
        }
        if(scanning && up) scanCollect();
        // back to the last device when it drops or after power-on (every 5 s)
        if(up && enabled && !bleLink && !userDisc && !scanning && savedAddr[0] && millis() - lastTry > 5000){
            lastTry = millis(); doConnect(savedAddr, savedType, savedName);
        }
        // send what the MIDI task queued
        if(bleLink && chr){
            int mx = client ? (int)client->getMTU() - 3 : 20;
            if(mx > (int)sizeof buf) mx = sizeof buf;
            if(mx < 20) mx = 20;
            for(int guard = 0; guard < 8; guard++){
                int n = pack(buf, mx);
                if(n <= 0) break;
                if(chr->writeValue(buf, n, false)) sentPk++; else failPk++;
            }
        } else clear();
        vTaskDelay(2);
    }
}
#endif

static inline bool available(){ return BLE_AVAILABLE != 0; }
// The menu asks; the BLE task does it (one request at a time)
static bool ask(uint8_t r, int d = -1){
    if(req != R_NONE) return false;
#if !BLE_AVAILABLE
    if(r == R_ROUTE){ bleRoute = bleRoute ? 0 : 1; savePrefs(); return true; }
    return false;
#else
    reqDev = d; req = r; return true;
#endif
}
static void begin(){
    loadPrefs();
#if BLE_AVAILABLE
    bleOut = out;
    xTaskCreatePinnedToCore(task, "BLE", 6144, nullptr, 2, nullptr, 1);
    if(enabled) req = R_ON;
#else
    snprintf(status, sizeof status, "NO BLE LIBRARY");
#endif
}

} // namespace ble

#endif // BLEMIDI_H
