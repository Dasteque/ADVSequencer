#ifndef USBMIDI_LITE_H
#define USBMIDI_LITE_H

// =============================================================================
// SE-02 BRAIN — UsbMidi.h
// Class-compliant USB-MIDI device on the Cardputer's USB-C (ESP32-S3 native USB),
// so a USB host such as the M-VAVE FM-1 running SHRUB (v1.50+: USB host for
// class-compliant MIDI keyboards) plays straight from the Cardputer.
//
// arduino-esp32 2.0.x has no USBMIDI class yet (it came in 3.x), but its
// TinyUSB is built with the MIDI class (CONFIG_TINYUSB_MIDI_ENABLED). This file
// registers the MIDI interface the same way 3.x's USBMIDI.cpp does.
//
// ARDUINO IDE SETTINGS (Tools menu) needed for USB mode:
//   USB Mode:         USB-OTG (TinyUSB)
//   USB CDC On Boot:  Disabled       (the USB stack is started by the boot menu)
// Flashing then needs download mode: hold G0 while plugging in USB.
// With other settings the sketch still builds and runs, DIN only.
// =============================================================================

#include "Definitions.h"

// USB CDC On Boot must be off too: with it on, the core starts USB before setup() and the
// MIDI interface can no longer be added (the boot menu then says what to change in the IDE).
#if !(defined(ARDUINO_USB_MODE) && (ARDUINO_USB_MODE == 0))
  #define USBMIDI_AVAILABLE 0
  #define USBMIDI_WHY "IDE: USB-OTG"
#elif defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
  #define USBMIDI_AVAILABLE 0
  #define USBMIDI_WHY "IDE: CDC OFF"
#elif defined(CONFIG_TINYUSB_ENABLED) && CONFIG_TINYUSB_ENABLED && defined(CONFIG_TINYUSB_MIDI_ENABLED) && CONFIG_TINYUSB_MIDI_ENABLED
  #define USBMIDI_AVAILABLE 1
  #define USBMIDI_WHY ""
  #include "USB.h"
  #include "esp32-hal-tinyusb.h"
#else
  #define USBMIDI_AVAILABLE 0
  #define USBMIDI_WHY "NO USB MIDI"
#endif

namespace usbmidi {

static bool started = false;

#if USBMIDI_AVAILABLE

static bool descLoaded = false;

extern "C" uint16_t se02_midi_load_descriptor(uint8_t *dst, uint8_t *itf){
    if(descLoaded) return 0;
    descLoaded = true;
    uint8_t str = tinyusb_add_string_descriptor("SE-02 BRAIN MIDI");
    uint8_t ep_in  = tinyusb_get_free_in_endpoint();
    uint8_t ep_out = tinyusb_get_free_out_endpoint();
    if(!ep_in || !ep_out) return 0;
    uint8_t d[TUD_MIDI_DESC_LEN] = { TUD_MIDI_DESCRIPTOR(*itf, str, ep_out, (uint8_t)(0x80 | ep_in), 64) };
    *itf += 2;
    memcpy(dst, d, TUD_MIDI_DESC_LEN);
    return TUD_MIDI_DESC_LEN;
}

// Must run BEFORE USB.begin()
static void begin(){
    if(started) return;
    tinyusb_enable_interface(USB_INTERFACE_MIDI, TUD_MIDI_DESC_LEN, se02_midi_load_descriptor);
    USB.productName("SE-02 BRAIN");
    USB.manufacturerName("Cardputer");
    USB.begin();
    started = true;
}

static inline bool mounted(){ return started && tud_mounted(); }
// What the host sent us: only the realtime bytes (clock, Start, Continue, Stop) are handed on
template<class F> static void readRT(F f){
    if(!mounted()) return;
    uint8_t pkt[4];
    for(int k = 0; k < 32 && tud_midi_available(); k++){
        if(!tud_midi_packet_read(pkt)) break;
        if(pkt[1] >= 0xF8) f(pkt[1]);
    }
}

// One MIDI message -> one 4-byte USB-MIDI packet (cable 0).
// Never blocks the clock: if nobody is listening the message is dropped,
// if the 64-byte FIFO is full it waits at most ~2 ms.
static void send(uint8_t st, uint8_t d1, uint8_t d2, uint8_t n){
    if(!mounted()) return;
    uint8_t cin = (st >= 0xF8) ? 0x0F : (uint8_t)(st >> 4);   // real-time = single byte, else channel message
    uint8_t pkt[4] = { cin, st, (uint8_t)(n > 1 ? d1 : 0), (uint8_t)(n > 2 ? d2 : 0) };
    if(st == 0xFA || st == 0xFB || st == 0xFC) pkt[0] = 0x0F;  // start / continue / stop
    for(int tries = 0; tries < 20; tries++){
        if(tud_midi_packet_write(pkt)) return;
        delayMicroseconds(100);
    }
}

#else   // no TinyUSB MIDI in this build: USB mode is unavailable, everything goes to DIN

static void begin(){}
static inline bool mounted(){ return false; }
static void send(uint8_t, uint8_t, uint8_t, uint8_t){}
template<class F> static void readRT(F){}

#endif

} // namespace usbmidi

#endif // USBMIDI_LITE_H
