// Board.h - pins for the boards Game Bot runs on. The block that matches the board picked in
// Tools -> Board is used automatically.
#pragma once
#include <Arduino.h>

#if defined(CONFIG_IDF_TARGET_ESP32C3)
// ESP32-C3 SuperMini. Board "Nologo ESP32C3 Super Mini".
// The C3 can't sense touch by itself, so petting always uses a TTP223 module.
#define BOARD_HAS_TOUCH 0
const char BOARD_NAME[] = "ESP32-C3 SuperMini";
const uint8_t PIN_SDA = 5;    // the OLED (pins 8 and 9 are left alone: 8 drives the blue LED
const uint8_t PIN_SCL = 6;    // and 9 is the BOOT button)
const uint8_t PIN_TOUCH = 0;  // TTP223 I/O (also labelled OUT or SIG)
#define WAKE_ON_TOUCH 1       // no button: petting wakes it (only GPIO 0-5 can wake the C3 from sleep)
const uint8_t PIN_BUTTON = 0;  // unused
const int8_t PIN_HOLD_LOW = -1;
const int8_t PIN_CAMERA_OFF = -1;
const int8_t PIN_BATTERY = 4;  // middle of two 100k resistors from the 5V pin to GND (optional)

#elif defined(ARDUINO_XIAO_ESP32S3)
// Seeed XIAO ESP32S3 (plain or Sense). Board "XIAO_ESP32S3".
#define BOARD_HAS_TOUCH 1
#define WAKE_ON_TOUCH 0
const char BOARD_NAME[] = "XIAO ESP32S3";
const uint8_t PIN_SDA = D4;    // GPIO5
const uint8_t PIN_SCL = D5;    // GPIO6
const uint8_t PIN_TOUCH = D0;  // GPIO1
const uint8_t PIN_BUTTON = D1;  // GPIO2, power button to GND
const int8_t PIN_HOLD_LOW = -1;
const int8_t PIN_CAMERA_OFF = -1;
const int8_t PIN_BATTERY = -1;

#else
// AI Thinker ESP32-CAM. Board "AI Thinker ESP32-CAM". Don't use the microSD slot: it shares these pins.
#define BOARD_HAS_TOUCH 1
#define WAKE_ON_TOUCH 0
const char BOARD_NAME[] = "AI Thinker ESP32-CAM";
const uint8_t PIN_SDA = 14;
const uint8_t PIN_SCL = 15;
const uint8_t PIN_TOUCH = 13;
const uint8_t PIN_BUTTON = 2;  // power button to GND
const int8_t PIN_HOLD_LOW = 4;  // the bright flash LED
const int8_t PIN_CAMERA_OFF = 32;  // if the camera is still plugged in, holding this high keeps it off
const int8_t PIN_BATTERY = -1;
#endif
