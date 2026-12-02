/*
  PixMob IR color sender
  ----------------------
  Builds the IR timing array for ANY RGB color on the fly, so you are not
  limited to hand-captured codes.

  Protocol (from jamesw343/PixMob_IR, "Display Single Color" command):
    byte0 = 0x80 (magic), byte1 = checksum, byte2 = flags,
    byte3 = green>>2, byte4 = red>>2, byte5 = blue>>2
  Bytes 2..5 go through a 6-bit -> 8-bit lookup table, the checksum is
  TABLE[(sum of encoded bytes >> 2) & 0x3F]. Bits are sent LSB first, each bit
  is one ~700 us slot (1 = IR on, 0 = IR off), on a 38 kHz carrier.

  Color resolution is 6 bits per channel: values are rounded down to a
  multiple of 4 (0, 4, 8 ... 252).

  Library: IRremote (v4 or newer) by Armin Joachimsmeyer.
  Wiring:  IR LED (with resistor / transistor) on IR_LED_PIN.
*/

#ifdef ARDUINO
#include <Arduino.h>
#include <IRremote.hpp>        // IRremote v4 or newer

// IR LED pin. IRremote (v4+) generates the 38 kHz carrier in software,
// so any digital pin works.
const uint8_t IR_LED_PIN = 5;
#endif

#include <stdint.h>

const uint16_t PIXMOB_UNIT_US = 700;   // 694 also works; 700 matches your captures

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

// Fills `out` with mark/space durations (starts with a mark).
// `out` needs room for at least 48 entries. Returns the number of entries.
uint8_t pixmobEncodeColor(uint8_t r, uint8_t g, uint8_t b, uint16_t *out) {
  uint8_t bytes[6];
  bytes[0] = 0x80;
  bytes[2] = PIXMOB_TABLE[0];          // flags = 0 -> "display single color"
  bytes[3] = PIXMOB_TABLE[g >> 2];     // note the order: G, R, B
  bytes[4] = PIXMOB_TABLE[r >> 2];
  bytes[5] = PIXMOB_TABLE[b >> 2];
  uint16_t sum = bytes[2] + bytes[3] + bytes[4] + bytes[5];
  bytes[1] = PIXMOB_TABLE[(sum >> 2) & 0x3F];

  // Collect bits LSB first, skipping leading zeros
  uint8_t bits[48];
  uint8_t n = 0;
  for (uint8_t i = 0; i < 6; i++) {
    uint8_t v = bytes[i];
    for (uint8_t j = 0; j < 8; j++) {
      if (n > 0 || (v & 1)) bits[n++] = v & 1;
      v >>= 1;
    }
  }
  while (n > 0 && bits[n - 1] == 0) n--;   // drop trailing zeros

  // Turn runs of equal bits into durations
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

void sendColor(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t buf[48];
  uint8_t len = pixmobEncodeColor(r, g, b, buf);
  IrSender.sendRaw(buf, len, 38);   // 38 kHz
}

struct NamedColor { const char *name; uint8_t r, g, b; };

const NamedColor PALETTE[] = {
  {"red",       252,   0,   0},
  {"orange",    252,  80,   0},
  {"amber",     252, 140,   0},
  {"yellow",    252, 220,   0},
  {"lime",      140, 252,   0},
  {"green",       0, 252,   0},
  {"mint",        0, 252, 100},
  {"cyan",        0, 252, 252},
  {"skyBlue",     0, 120, 252},
  {"blue",        0,   0, 252},
  {"purple",    120,   0, 252},
  {"magenta",   252,   0, 252},
  {"hotPink",   252,   0, 100},
  {"pink",      252,  60, 120},
  {"warmWhite", 252, 180,  80},
  {"white",     252, 252, 252},
};
const uint8_t PALETTE_SIZE = sizeof(PALETTE) / sizeof(PALETTE[0]);

void setup() {
  Serial.begin(115200);
  IrSender.begin(IR_LED_PIN);
  Serial.println(F("PixMob sender ready."));
  Serial.println(F("Type a color name (e.g. 'cyan') or 'r,g,b' (e.g. '255,40,0')."));
}

void loop() {
  // Serial control
  if (Serial.available()) {
    String s = Serial.readStringUntil('\n');
    s.trim();
    int c1 = s.indexOf(','), c2 = s.lastIndexOf(',');
    if (c1 > 0 && c2 > c1) {
      int r = s.substring(0, c1).toInt();
      int g = s.substring(c1 + 1, c2).toInt();
      int b = s.substring(c2 + 1).toInt();
      sendColor(constrain(r, 0, 255), constrain(g, 0, 255), constrain(b, 0, 255));
      Serial.println(F("sent RGB"));
    } else {
      for (uint8_t i = 0; i < PALETTE_SIZE; i++) {
        if (s.equalsIgnoreCase(PALETTE[i].name)) {
          sendColor(PALETTE[i].r, PALETTE[i].g, PALETTE[i].b);
          Serial.print(F("sent ")); Serial.println(PALETTE[i].name);
        }
      }
    }
    return;
  }

  // Demo: cycle through the palette when nothing is typed
  static uint8_t idx = 0;
  static unsigned long last = 0;
  if (millis() - last > 1000) {
    last = millis();
    sendColor(PALETTE[idx].r, PALETTE[idx].g, PALETTE[idx].b);
    idx = (idx + 1) % PALETTE_SIZE;
  }
}

#endif
