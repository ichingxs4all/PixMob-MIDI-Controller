/*
  PixMob IR color sender - Arduino Leonardo, MIDI over USB
  --------------------------------------------------------
  Shows up on your computer as a USB MIDI device ("Arduino Leonardo").
  Send it MIDI CC messages from your DAW / controller software and it sends
  the matching color to PixMob wristbands over IR.

  Libraries (Library Manager):
    - "MIDI Library" by Francois Best / FortySevenEffects
    - "USB-MIDI" by lathoub   (also installs "MIDIUSB" by Arduino)
    - "IRremote" by Armin Joachimsmeyer (v4 or newer)

  Hardware:
    - Arduino Leonardo (also works on Micro / Pro Micro, ATmega32U4)
    - IR LED (with resistor / transistor) on pin 3 (change IR_LED_PIN).

  CC map (change the numbers below if you like):
    CC 20  Red        0-127  -> 0-252
    CC 21  Green      0-127  -> 0-252
    CC 22  Blue       0-127  -> 0-252
    CC 23  Palette    0-127  -> picks one of 16 preset colors (sets R, G and B)
    CC 24  Flash      any value > 0 sends the current color once
    CC 25  Hold       >= 64: keep re-sending the color so it stays on
                      <  64: off (the wristbands fade out after ~0.4 s)
    CC 26  Auto-send  >= 64 (default): every R/G/B/palette change is sent
                      immediately; < 64: only send on Flash / in Hold mode

  Protocol (jamesw343/PixMob_IR, "Display Single Color" command):
    0x80, checksum, flags, green>>2, red>>2, blue>>2
    Bytes 2..5 go through a 6-bit -> 8-bit table; checksum =
    TABLE[(sum of encoded bytes >> 2) & 0x3F]. Bits LSB first,
    one ~700 us slot per bit, 38 kHz carrier.
*/

#ifdef ARDUINO
#include <Arduino.h>
#include <USB-MIDI.h>
#include <IRremote.hpp>        // IRremote v4 or newer

// IR LED pin. IRremote (v4+) generates the 38 kHz carrier in software,
// so any digital pin works.
const uint8_t IR_LED_PIN = 5;

USBMIDI_CREATE_DEFAULT_INSTANCE();
#endif

#include <stdint.h>

// ---------------- Settings ----------------
const uint8_t MIDI_IN_CHANNEL = 0;     // 0 = listen on all channels (omni), or 1-16

const uint8_t CC_RED      = 20;
const uint8_t CC_GREEN    = 21;
const uint8_t CC_BLUE     = 22;
const uint8_t CC_PALETTE  = 23;
const uint8_t CC_FLASH    = 24;
const uint8_t CC_HOLD     = 25;
const uint8_t CC_AUTOSEND = 26;

// One IR packet takes ~27 ms. Don't send faster than this; incoming MIDI
// is buffered meanwhile and only the newest value gets sent.
const unsigned long MIN_SEND_INTERVAL_MS = 40;
// In Hold mode the color is repeated this often (the wristband shows a
// color for ~400 ms, so stay below that).
const unsigned long HOLD_INTERVAL_MS = 250;

// ---------------- PixMob encoder ----------------
const uint16_t PIXMOB_UNIT_US = 700;

static const uint8_t PIXMOB_TABLE[64] = {
  0x21, 0x32, 0x54, 0x65, 0xa9, 0x9a, 0x6d, 0x29,
  0x56, 0x92, 0xa1, 0xb4, 0xb2, 0x84, 0x66, 0x2a,
  0x4c, 0x6a, 0xa6, 0x95, 0x62, 0x51, 0x42, 0x24,
  0x35, 0x46, 0x8a, 0xac, 0x8c, 0x6c, 0x2c, 0x4a,
  0x59, 0x86, 0xa4, 0xa2, 0x91, 0x64, 0x55, 0x44,
  0x22, 0x31, 0xb1, 0x52, 0x85, 0x96, 0xa5, 0x69,
  0x5a, 0x2d, 0x4d, 0x89, 0x45, 0x34, 0x61, 0x25,
  0x36, 0xad, 0x94, 0xaa, 0x8d, 0x49, 0x99, 0x26
};

// Fills `out` (room for 48 entries) with mark/space durations, starting
// with a mark. Returns the number of entries.
uint8_t pixmobEncodeColor(uint8_t r, uint8_t g, uint8_t b, uint16_t *out) {
  uint8_t bytes[6];
  bytes[0] = 0x80;
  bytes[2] = PIXMOB_TABLE[0];          // flags = 0 -> "display single color"
  bytes[3] = PIXMOB_TABLE[g >> 2];     // order is G, R, B
  bytes[4] = PIXMOB_TABLE[r >> 2];
  bytes[5] = PIXMOB_TABLE[b >> 2];
  uint16_t sum = bytes[2] + bytes[3] + bytes[4] + bytes[5];
  bytes[1] = PIXMOB_TABLE[(sum >> 2) & 0x3F];

  uint8_t bits[48];
  uint8_t n = 0;
  for (uint8_t i = 0; i < 6; i++) {
    uint8_t v = bytes[i];
    for (uint8_t j = 0; j < 8; j++) {
      if (n > 0 || (v & 1)) bits[n++] = v & 1;   // skip leading zeros
      v >>= 1;
    }
  }
  while (n > 0 && bits[n - 1] == 0) n--;          // drop trailing zeros

  uint8_t len = 0;
  uint8_t run = 1;
  for (uint8_t i = 1; i < n; i++) {
    if (bits[i] == bits[i - 1]) run++;
    else { out[len++] = run * PIXMOB_UNIT_US; run = 1; }
  }
  out[len++] = run * PIXMOB_UNIT_US;
  return len;
}

#ifdef ARDUINO

// ---------------- Palette (for CC_PALETTE) ----------------
struct RGB { uint8_t r, g, b; };

const RGB PALETTE[] = {
  {252,   0,   0},   // red
  {252,  80,   0},   // orange
  {252, 140,   0},   // amber
  {252, 220,   0},   // yellow
  {140, 252,   0},   // lime
  {  0, 252,   0},   // green
  {  0, 252, 100},   // mint
  {  0, 252, 252},   // cyan
  {  0, 120, 252},   // sky blue
  {  0,   0, 252},   // blue
  {120,   0, 252},   // purple
  {252,   0, 252},   // magenta
  {252,   0, 100},   // hot pink
  {252,  60, 120},   // pink
  {252, 180,  80},   // warm white
  {252, 252, 252},   // white
};
const uint8_t PALETTE_SIZE = sizeof(PALETTE) / sizeof(PALETTE[0]);

// ---------------- State ----------------
uint8_t curR = 0, curG = 0, curB = 0;
bool holdMode   = false;
bool autoSend   = true;
bool sendPending = false;
unsigned long lastSend = 0;

// MIDI 0-127 -> 0-252 (the protocol only uses the upper 6 bits)
uint8_t ccToColor(uint8_t v) {
  return (uint8_t)((v * 63 / 127) << 2);
}

void sendCurrentColor() {
  uint16_t buf[48];
  uint8_t len = pixmobEncodeColor(curR, curG, curB, buf);
  IrSender.sendRaw(buf, len, 38);   // 38 kHz carrier
  lastSend = millis();
  sendPending = false;
}

void handleControlChange(byte channel, byte number, byte value) {
  if (MIDI_IN_CHANNEL != 0 && channel != MIDI_IN_CHANNEL) return;

  switch (number) {
    case CC_RED:   curR = ccToColor(value); if (autoSend) sendPending = true; break;
    case CC_GREEN: curG = ccToColor(value); if (autoSend) sendPending = true; break;
    case CC_BLUE:  curB = ccToColor(value); if (autoSend) sendPending = true; break;

    case CC_PALETTE: {
      uint8_t idx = (uint16_t)value * PALETTE_SIZE / 128;   // 0-127 -> 0-15
      curR = PALETTE[idx].r;
      curG = PALETTE[idx].g;
      curB = PALETTE[idx].b;
      if (autoSend) sendPending = true;
      break;
    }

    case CC_FLASH:
      if (value > 0) sendPending = true;
      break;

    case CC_HOLD:
      holdMode = (value >= 64);
      if (holdMode) sendPending = true;
      break;

    case CC_AUTOSEND:
      autoSend = (value >= 64);
      break;
  }
}

void setup() {
  IrSender.begin(IR_LED_PIN);
  MIDI.setHandleControlChange(handleControlChange);
  MIDI.begin(MIDI_CHANNEL_OMNI);   // channel filtering is done in the handler
  MIDI.turnThruOff();              // don't echo MIDI back to the computer
}

void loop() {
  // Read all waiting MIDI messages first, so only the latest value is sent
  while (MIDI.read()) { }

  unsigned long now = millis();

  if (sendPending && now - lastSend >= MIN_SEND_INTERVAL_MS) {
    sendCurrentColor();
  } else if (holdMode && now - lastSend >= HOLD_INTERVAL_MS) {
    sendCurrentColor();
  }
}

#endif
