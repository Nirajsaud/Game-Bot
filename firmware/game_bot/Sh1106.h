// Sh1106.h - a small driver for 1.3" 128x64 I2C OLEDs, which almost all use the SH1106 chip.
// It draws through Adafruit_GFX just like the 0.96" SSD1306 driver, so the eyes don't know the difference.
#pragma once
#include <Adafruit_GFX.h>
#include <Wire.h>
#include <string.h>

class Sh1106 : public Adafruit_GFX {
 public:
  Sh1106() : Adafruit_GFX(128, 64) {}

  bool begin(uint8_t addr) {
    addr_ = addr;
    Wire.setClock(400000);
    static const uint8_t init[] = {
        0xAE,        // display off while setting up
        0xD5, 0x80,  // clock
        0xA8, 0x3F,  // 64 rows
        0xD3, 0x00,  // no vertical offset
        0x40,        // start at row 0
        0xAD, 0x8B,  // built-in charge pump on
        0x33,        // charge pump at 9 V
        0xA1,        // mirror columns, so x = 0 is on the left
        0xC8,        // scan rows bottom-up, so y = 0 is at the top
        0xDA, 0x12,  // row wiring
        0x81, 0xFF,  // contrast
        0xD9, 0x1F,  // pre-charge
        0xDB, 0x40,  // VCOM level
        0xA4,        // show what's in memory
        0xA6,        // not inverted
    };
    if (!command(init, sizeof(init))) return false;
    clearDisplay();
    sentValid_ = false;  // the screen's memory is unknown: send all of it
    display();
    delay(100);
    const uint8_t on = 0xAF;
    return command(&on, 1);
  }

  void clearDisplay() { memset(buf_, 0, sizeof(buf_)); }
  // Send every piece next time, in case the screen lost its picture (a power blip) while still answering.
  void invalidate() { sentValid_ = false; }

  void fillScreen(uint16_t color) override { memset(buf_, color ? 0xFF : 0x00, sizeof(buf_)); }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= 128 || y >= 64) return;
    uint8_t& b = buf_[x + (y / 8) * 128];
    uint8_t bit = 1 << (y & 7);
    if (color) b |= bit;
    else b &= ~bit;
  }

  // Sends the picture to the screen in 16 pieces (8 strips of 8 pixel rows, each in two halves),
  // skipping any piece that hasn't changed since it was last sent. A full picture takes about
  // 23 ms over I2C; mostly-dark frames, or eyes holding still, take a fraction of that.
  // Returns how many of the 16 pieces were sent.
  uint8_t display() {
    uint8_t sent = 0;
    for (uint8_t page = 0; page < 8; page++) {
      for (uint8_t i = 0; i < 128; i += 64) {  // halves: Wire sends at most 128 bytes at a time
        uint16_t at = page * 128 + i;
        if (sentValid_ && memcmp(buf_ + at, sent_ + at, 64) == 0) continue;
        // The chip has 132 columns of memory and the visible 128 start at column 2.
        uint8_t col = 2 + i;
        const uint8_t pos[] = {(uint8_t)(0xB0 | page), (uint8_t)(col & 0x0F), (uint8_t)(0x10 | (col >> 4))};
        if (!command(pos, sizeof(pos))) {
          sentValid_ = false;  // the screen missed it: send everything next time
          return sent;
        }
        Wire.beginTransmission(addr_);
        Wire.write(0x40);  // picture data follows
        Wire.write(buf_ + at, 64);
        if (Wire.endTransmission() != 0) {
          sentValid_ = false;
          return sent;
        }
        memcpy(sent_ + at, buf_ + at, 64);
        sent++;
      }
    }
    sentValid_ = true;
    return sent;
  }

  void off() {
    const uint8_t cmd = 0xAE;
    command(&cmd, 1);
    sentValid_ = false;
  }

 private:
  uint8_t addr_ = 0x3C;
  uint8_t buf_[128 * 64 / 8];
  uint8_t sent_[128 * 64 / 8];  // what the screen is showing, so unchanged pieces can be skipped
  bool sentValid_ = false;

  bool command(const uint8_t* cmds, size_t n) {
    Wire.beginTransmission(addr_);
    Wire.write(0x00);  // commands follow
    Wire.write(cmds, n);
    return Wire.endTransmission() == 0;
  }
};
