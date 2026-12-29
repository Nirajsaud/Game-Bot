// Game Bot - EMO-style eyes on a 128x64 I2C OLED (1.3" or 0.96").
// Pet it (touch sensor) and it's happy; keep petting and it falls in love. Left alone it looks
// around, gets sleepy, falls asleep and then switches itself off. Petting it (or, on boards with
// one, pressing the button) wakes it up again.
// Boards: ESP32-C3 SuperMini, XIAO ESP32S3 or AI Thinker ESP32-CAM (pins in Board.h, wiring in README.md).
// Libraries: Adafruit SSD1306, Adafruit GFX.
// Try the eyes in a browser first: open ../../preview/index.html.

// Which screen: 1 for a 1.3" OLED (SH1106 chip, nearly all of them), 0 for a 0.96" OLED (SSD1306).
// If a 1.3" screen stays dark or shows noise, it has an SSD1306 inside: set this to 0.
#ifndef OLED_SH1106
#define OLED_SH1106 1
#endif

#include <Wire.h>
#include <Adafruit_GFX.h>
#if OLED_SH1106
#include "Sh1106.h"
#else
#include <Adafruit_SSD1306.h>
#endif
#include "esp_sleep.h"
#include "driver/gpio.h"
#if !CONFIG_IDF_TARGET_ESP32C3
#include "driver/rtc_io.h"
#endif
#include "Board.h"
#include "Eyes.h"
#include "Brain.h"
#include "Extras.h"
#include "Battery.h"

// 1: a TTP223 touch module, which also works through a plastic shell.
// 0: a bare copper-tape pad read by the chip itself (XIAO ESP32S3 and ESP32-CAM only).
#define TOUCH_MODULE 1
#define USE_TTP223 (TOUCH_MODULE || !BOARD_HAS_TOUCH)
// For a copper pad: how much a finger has to change the reading to count, as a share of the
// untouched reading. The serial 't' command shows live readings.
const float TOUCH_CHANGE = 0.25f;

// With nobody playing with it: sleepy after 1 minute, asleep after 1.5, switched off after 2.
const uint32_t SLEEPY_AFTER_MS = 60UL * 1000;
const uint32_t SLEEP_AFTER_MS = 90UL * 1000;
const uint32_t OFF_AFTER_MS = 120UL * 1000;
// Charging: how often and how many times it asks to be unplugged, and the longest it stays on.
const uint32_t FULL_ASK_EVERY_MS = 2UL * 60 * 1000, CHARGE_AWAKE_MAX_MS = 2UL * 60 * 60 * 1000;
const uint8_t FULL_ASKS = 5;

#if OLED_SH1106
Sh1106 display;
#else
Adafruit_SSD1306 display(128, 64, &Wire, -1, 400000UL, 400000UL);
#endif
Eyes eyes;
Brain brain(eyes, SLEEPY_AFTER_MS, SLEEP_AFTER_MS, OFF_AFTER_MS);
RTC_DATA_ATTR float rtcAffection = -1;  // how fond it is of you, kept through deep sleep
Battery battery(PIN_BATTERY);
uint32_t emptyAt = 0;      // when it said the battery is empty, then it switches off
const uint32_t EMPTY_SAY_MS = 4500;
int8_t fakeHunger = -1;  // serial k: pretend the battery is low, to see it
Extras extras;

uint32_t touchBaseline = 0;
uint32_t fakeTouchUntil = 0;  // the serial 'p' command pets it for a moment

bool readTouch() {
#if USE_TTP223
  return digitalRead(PIN_TOUCH) == HIGH;
#else
  if (!touchBaseline) return false;
  // A finger moves the reading a long way: down on the ESP32, up on the ESP32-S3.
  uint32_t v = touchRead(PIN_TOUCH);
  uint32_t change = v > touchBaseline ? v - touchBaseline : touchBaseline - v;
  return change > touchBaseline * TOUCH_CHANGE;
#endif
}

// A touch has to hold steady for 40 ms before it counts, so noise doesn't flicker the mood.
bool debouncedTouch(uint32_t now) {
  static bool stable = false, last = false;
  static uint32_t changedAt = 0;
  bool raw = readTouch();
  if (raw != last) {
    last = raw;
    changedAt = now;
  }
  if (now - changedAt >= 40) stable = last;
  return stable;
}

// True at the moment the button goes down. It starts out as "held", so the press that woke Game Bot
// up doesn't count twice.
[[maybe_unused]] bool buttonPressed(uint32_t now) {
  static bool last = true, stable = true;
  static uint32_t changedAt = 0;
  bool raw = digitalRead(PIN_BUTTON) == LOW;
  if (raw != last) {
    last = raw;
    changedAt = now;
  }
  if (now - changedAt < 30 || last == stable) return false;
  stable = last;
  return stable;
}

// These OLEDs answer at 0x3C, a few at 0x3D. display.begin() can't tell when nothing is there, so ask the bus.
uint8_t findOled() {
  const uint8_t addrs[] = {0x3C, 0x3D};
  for (uint8_t addr : addrs) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) return addr;
  }
  return 0;
}
uint8_t oledAddr = 0;
bool screenLost = false;

bool startScreen() {
#if OLED_SH1106
  return oledAddr && display.begin(oledAddr);
#else
  return oledAddr && display.begin(SSD1306_SWITCHCAPVCC, oledAddr);
#endif
}

// If a wire works loose for a moment the screen stops answering, and may come back blank. Check on
// it every second, and set it up again once it answers, so a bump never leaves the screen frozen.
void keepScreen(uint32_t now) {
  static uint32_t lastCheck = 0;
  if (now - lastCheck < 1000) return;
  lastCheck = now;
  Wire.beginTransmission(oledAddr);
  if (Wire.endTransmission() != 0) {
    if (!screenLost) Serial.println("Screen stopped answering (loose wire?), will reconnect");
    screenLost = true;
  } else if (screenLost && startScreen()) {
    screenLost = false;
    Serial.println("Screen back");
  }
#if OLED_SH1106
  // Only changed parts of the picture are sent, so now and then send all of it, in case a blip
  // wiped the screen's memory without it ever stopping answering.
  static uint8_t checks = 0;
  if (++checks % 3 == 0) display.invalidate();
#endif
}

// How busy the chip is, for the serial S command: per frame, the time spent working out and
// drawing the picture, and the time spent sending it to the screen, summed over a second.
const uint32_t FRAME_MS = 28;  // about 35 frames a second; the rest of each frame the chip idles
uint32_t loopStartUs = 0;
struct FrameStats {
  uint32_t frames = 0, workUs = 0, sendUs = 0, maxWorkUs = 0, maxSendUs = 0;
} statsNow, statsLast;

// Sends the frame, unless the screen is missing: then every send would fail and flood the log.
// Then waits out the rest of the frame, so it runs at a steady pace and the chip rests in between.
void show() {
  uint32_t t0 = micros();
  if (!screenLost) display.display();
  uint32_t t1 = micros();
  FrameStats& f = statsNow;
  uint32_t work = t0 - loopStartUs, send = t1 - t0;
  f.frames++;
  f.workUs += work, f.sendUs += send;
  f.maxWorkUs = max(f.maxWorkUs, work), f.maxSendUs = max(f.maxSendUs, send);
  static uint32_t windowAt = 0;
  if (millis() - windowAt >= 1000) {
    windowAt = millis();
    statsLast = statsNow;
    statsNow = FrameStats();
  }
  uint32_t spent = (t1 - loopStartUs) / 1000;
  if (spent < FRAME_MS) delay(FRAME_MS - spent);
}

void printStats() {
  const FrameStats& f = statsLast;
  uint32_t n = f.frames ? f.frames : 1;
  float busy = (f.workUs + f.sendUs) / 10000.0f;  // share of the last second, in %
  Serial.printf("CPU %lu MHz. Last second: %lu frames, work %.1f ms avg (%.1f max), screen %.1f ms avg (%.1f max), busy %.0f%%\n",
                (unsigned long)getCpuFrequencyMhz(), (unsigned long)f.frames, f.workUs / 1000.0f / n,
                f.maxWorkUs / 1000.0f, f.sendUs / 1000.0f / n, f.maxSendUs / 1000.0f, busy);
  Serial.printf("RAM: %lu KB free of %lu KB (lowest so far %lu KB). Program: %lu KB of %lu KB.\n",
                (unsigned long)ESP.getFreeHeap() / 1024, (unsigned long)ESP.getHeapSize() / 1024,
                (unsigned long)ESP.getMinFreeHeap() / 1024, (unsigned long)ESP.getSketchSize() / 1024,
                (unsigned long)(ESP.getSketchSize() + ESP.getFreeSketchSpace()) / 1024);
}

// Fully asleep: screen off, then the chip sleeps until it's petted (or the button is pressed).
// Waking up restarts the sketch from setup().
void powerOff() {
  extras.mem.save(millis());
  rtcAffection = brain.affection();
  Serial.println(WAKE_ON_TOUCH ? F("Asleep. Switching off; pet Game Bot to wake it.")
                               : F("Asleep. Switching off; press the button to wake Game Bot."));
  display.clearDisplay();
  display.display();
#if OLED_SH1106
  display.off();
#else
  display.ssd1306_command(SSD1306_DISPLAYOFF);
#endif
#if WAKE_ON_TOUCH
  while (digitalRead(PIN_TOUCH) == HIGH) delay(10);  // a finger still on the pad would wake it straight back up
  esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_TOUCH, ESP_GPIO_WAKEUP_GPIO_HIGH);
#elif CONFIG_IDF_TARGET_ESP32C3
  while (digitalRead(PIN_BUTTON) == LOW) delay(10);  // a held button would wake it straight back up
  esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_BUTTON, ESP_GPIO_WAKEUP_GPIO_LOW);
#else
  while (digitalRead(PIN_BUTTON) == LOW) delay(10);
  rtc_gpio_pullup_en((gpio_num_t)PIN_BUTTON);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_BUTTON);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BUTTON, 0);
  if (PIN_CAMERA_OFF >= 0) gpio_hold_en((gpio_num_t)PIN_CAMERA_OFF);  // keep an unused camera off
#endif
  Serial.flush();
  esp_deep_sleep_start();
}

void printHelp() {
  Serial.println(F("Game Bot: n neutral, h happy, s sad, a angry, o surprised, y sleepy, z asleep, l love,"));
  Serial.println(F("      c curious, d dizzy, x scared, p pet, b button, q switch off, t touch"));
  Serial.println(F("Habits: 1 sneeze, 2 yawn, 3 hiccups, 4 shake, 5 a saying"));
  Serial.println(F("Feelings: e eat (charger in), k pretend low battery, v battery voltage, L \"I <3 U\""));
  Serial.println(F("Extras: H hatch, N note, P next unlocked note, G games, M milestone, W missed you, I memory,"));
  Serial.println(F("        R reset memory (hatches again at the next switch-on), X the reset screen,"));
  Serial.println(F("        C battery check, S memory and how busy the chip is"));
}

void printMemory() {
  Serial.printf("Notes found: %u of %u\n", extras.mem.foundCount, COLLECT_COUNT);
  Serial.printf("Pets %lu, hatching %s, best Skip rope %u, Cake stack %u, Fly Bot %u, Pour drink %u, "
                "Sneak up %u, Fishing %u, Moon hop %u\n",
                (unsigned long)extras.mem.pets, extras.mem.hatched ? "already shown" : "plays at next switch-on",
                extras.mem.best[0], extras.mem.best[1], extras.mem.best[2], extras.mem.best[3],
                extras.mem.best[4], extras.mem.best[5], extras.mem.best[6]);
}

void handleSerial(uint32_t now) {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'n': brain.react(Mood::Neutral, now); break;
      case 'h': brain.react(Mood::Happy, now); break;
      case 's': brain.react(Mood::Sad, now); break;
      case 'a': brain.react(Mood::Angry, now); break;
      case 'o': brain.react(Mood::Surprised, now); break;
      case 'y': brain.react(Mood::Sleepy, now); break;
      case 'z': brain.react(Mood::Asleep, now, 6000); break;
      case 'l': brain.react(Mood::Love, now); break;
      case 'c': brain.react(Mood::Curious, now); break;
      case 'd': brain.react(Mood::Dizzy, now); break;
      case 'x': brain.react(Mood::Scared, now); break;
      case 'p': fakeTouchUntil = now + 600; break;
      case 'b': brain.press(now); break;
      case 'q': powerOff(); break;
      case 'e': brain.eat(now); break;
      case 'L': brain.loveYou(now); break;
      case 'k':
        fakeHunger = fakeHunger >= 2 ? -1 : fakeHunger + 1;
        Serial.printf("Pretend hunger: %s\n", fakeHunger < 0 ? "off (real battery)" : fakeHunger == 0 ? "fine" : fakeHunger == 1 ? "hungry" : "starving");
        break;
      case 'v':
        if (battery.fitted())
          Serial.printf("Battery %u mV, about %u%%%s\n", battery.millivolts(), battery.percent(),
                        battery.charging() ? " (charging: reads a little high)" : "");
        else Serial.println("No battery resistors on the battery pin");
        break;
      case 'V':  // raw battery pin readings, then the same with the chip's pull-down switched on
        if (PIN_BATTERY >= 0) {
          Serial.print("Battery pin raw mV:");
          for (int i = 0; i < 8; i++) Serial.printf(" %lu", (unsigned long)analogReadMilliVolts(PIN_BATTERY));
          pinMode(PIN_BATTERY, INPUT_PULLDOWN);
          delay(5);
          Serial.print("\nWith pull-down:");
          for (int i = 0; i < 8; i++) Serial.printf(" %lu", (unsigned long)analogReadMilliVolts(PIN_BATTERY));
          Serial.printf("\nDigital with pull-down: %d\n", digitalRead(PIN_BATTERY));
          pinMode(PIN_BATTERY, INPUT);
        }
        break;
      case 't':
#if USE_TTP223
        Serial.printf("TTP223 output %s\n", digitalRead(PIN_TOUCH) ? "HIGH (touched)" : "LOW");
#else
        Serial.printf("touch %lu, untouched %lu, counts as touched beyond %lu either way\n",
                      (unsigned long)touchRead(PIN_TOUCH), (unsigned long)touchBaseline,
                      (unsigned long)(touchBaseline * TOUCH_CHANGE));
#endif
        break;
      case 'H': extras.startHatch(now); break;
      case 'N': extras.startNote(now); break;
      case 'P': extras.previewNote(now); break;
      case 'G': extras.startMenu(now); break;
      case 'M': extras.startMilestone(now); break;
      case 'W': extras.startMissed(now); break;
      case 'I': printMemory(); break;
      case 'X': extras.startReset(now); break;
      case 'C': extras.startBattery(now); break;
      case 'S': printStats(); break;
      case '1': case '2': case '3': case '4': case '5': brain.habit(c - '0', now); break;
      case 'R':
        extras.mem.reset();
        Serial.println(F("Memory reset: pets 0, notes and best scores cleared, hatches again at the next switch-on."));
        break;
      case '?': printHelp(); break;
    }
  }
}

void setup() {
  setCpuFrequencyMhz(80);  // plenty for the eyes, and easier on the battery
  Serial.begin(115200);
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  bool woken = cause == ESP_SLEEP_WAKEUP_GPIO || cause == ESP_SLEEP_WAKEUP_EXT0;
  Serial.printf("Game Bot on %s, %s\n", BOARD_NAME,
                !woken ? "powered on" : WAKE_ON_TOUCH ? "woken by a pet" : "woken by the button");

#if !WAKE_ON_TOUCH
#if !CONFIG_IDF_TARGET_ESP32C3
  rtc_gpio_deinit((gpio_num_t)PIN_BUTTON);  // the wake-up setup left it as a low-power pin
#endif
  pinMode(PIN_BUTTON, INPUT_PULLUP);
#endif
  if (PIN_HOLD_LOW >= 0) {
    pinMode(PIN_HOLD_LOW, OUTPUT);
    digitalWrite(PIN_HOLD_LOW, LOW);
  }
  if (PIN_CAMERA_OFF >= 0) {
    gpio_hold_dis((gpio_num_t)PIN_CAMERA_OFF);
    pinMode(PIN_CAMERA_OFF, OUTPUT);
    digitalWrite(PIN_CAMERA_OFF, HIGH);
  }

  Wire.begin(PIN_SDA, PIN_SCL);
  oledAddr = findOled();
  bool started = startScreen();
  if (!started) {
    Serial.printf("OLED not found. Check SDA->GPIO%u, SCL->GPIO%u, VCC->3V3, GND->GND.\n", PIN_SDA, PIN_SCL);
    Serial.println("Carrying on without it; it will be set up as soon as it answers.");
    if (!oledAddr) oledAddr = 0x3C;
    screenLost = true;
  }
  else Serial.printf("OLED found at 0x%02X, driving it as %s\n", oledAddr, OLED_SH1106 ? "1.3\" SH1106" : "0.96\" SSD1306");

#if USE_TTP223
  pinMode(PIN_TOUCH, INPUT);
#else
  for (int i = 0; i < 16; i++) {
    touchBaseline += touchRead(PIN_TOUCH);
    delay(5);
  }
  touchBaseline /= 16;
  Serial.printf("Touch baseline %lu (don't touch the pad while it boots)\n", (unsigned long)touchBaseline);
  if (!touchBaseline) Serial.println(F("Touch pad reads 0: petting is off. Check the pad's wire."));
#endif

  printHelp();
  brain.begin(millis());
  battery.begin(millis());
  if (battery.tooLowToStart()) {  // still empty: say so, then straight back to sleep
    Serial.printf("Battery %u mV: too low to start. Charge it.\n", battery.millivolts());
    brain.empty(millis(), true);
    emptyAt = millis();
  }
  if (woken && rtcAffection >= 0) brain.setAffection(rtcAffection * 0.8f);  // a nap fades it a little
  extras.begin(millis(), woken);
}

void loop() {
  loopStartUs = micros();
  uint32_t now = millis();
  handleSerial(now);
  keepScreen(now);
  bool touched = debouncedTouch(now) || now < fakeTouchUntil;

  // Battery down to about 10% (and not charging): it says so, then switches itself off, even in
  // the middle of a game, so the battery never runs flat.
  battery.update(now);
  if (battery.charging()) emptyAt = 0;
  else if (!emptyAt && battery.empty()) {
    Serial.printf("Battery %u mV: about 10%% left. Switching off.\n", battery.millivolts());
    brain.empty(now, false);
    emptyAt = now;
  }
  if (emptyAt) {
    if (now - emptyAt > EMPTY_SAY_MS) powerOff();
    brain.tick(now);
    eyes.update(now);
    eyes.draw(display, now);
    show();
    return;
  }

  // Taps, memory, hatching, notes and games. While one of those is on screen it gets
  // the touch pad and the screen; when it ends, the eyes come back in the mood it asks for.
  static uint32_t lastTouchedAt = 0;
  extras.setBattery(battery.fitted(), battery.millivolts(), battery.percent(), battery.charging(),
                    battery.rawMillivolts());
  extras.update(touched, now);
  Mood backIn;
  uint16_t backFor;
  if (extras.takeExit(backIn, backFor)) brain.react(backIn, now, backFor);
  if (extras.takeResetDone()) {  // wiped from the touch pad: switch off, like new
    brain.setAffection(0.3f);
    powerOff();
  }
  if (extras.active()) {
    brain.cancelTouch();
    lastTouchedAt = 0;
    extras.draw(display, now);
    show();
    return;
  }

  // The eyes get the touch with the same forgiveness: a dropout shorter than this is still a hold.
  if (touched) lastTouchedAt = now;
  brain.touch(touched || (lastTouchedAt && now - lastTouchedAt < 600), now);
#if !WAKE_ON_TOUCH
  if (buttonPressed(now)) brain.press(now);
#endif

  brain.setHunger(fakeHunger >= 0 ? fakeHunger : (uint8_t)battery.level());
  if (battery.takePlugged()) brain.eat(now);
  // At about 80% it asks to be unplugged, then asks again every 2 minutes, up to 5 times.
  static uint32_t askedAt = 0;
  static uint8_t asked = 0;
  if (!battery.charging()) asked = 0;
  if (battery.takeFull() || (asked && asked < FULL_ASKS && now - askedAt > FULL_ASK_EVERY_MS)) {
    brain.full(now);
    askedAt = now;
    asked++;
  }
  brain.tick(now);
  eyes.update(now);
  eyes.draw(display, now);
  extras.drawTapDots(display);
  show();  // about 25 ms over I2C, so this runs at roughly 35 fps

  // While charging it stays on (screen dark) until it has asked to be unplugged, so it can say so.
  // Capped, in case an unplug wasn't noticed, so it can never stay on for ever.
  bool waitToAsk = battery.charging() && battery.chargingFor(now) < CHARGE_AWAKE_MAX_MS && asked < FULL_ASKS;
  if (brain.isOff(now) && !waitToAsk) powerOff();
}
