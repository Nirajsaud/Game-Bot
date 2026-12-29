// Battery.h - how full the battery is, and whether it's being charged, so the pet can get hungry
// and enjoy being fed instead of just going dark one day.
//
// Wiring (optional): two equal resistors, 100k each, in series from the SuperMini's 5V pin (the
// battery side of the switch) to GND, with their middle on PIN_BATTERY. The pin then sees half the
// battery voltage. Without the resistors all of this stays off (better still, wire the pin to G).
//
// The TP4056 board doesn't tell the chip it's charging, so that is worked out from the voltage:
// plugging the charger in lifts the battery voltage by a tenth of a volt or so within seconds.
#pragma once
#include <Arduino.h>

class Battery {
 public:
  enum class Level : uint8_t { Fine, Hungry, Starving };

  explicit Battery(int8_t pin) : pin_(pin) {}

  void begin(uint32_t now) {
    if (pin_ < 0) return;
    pinMode(pin_, INPUT);
    // Trusted only if four readings in a row look like a real battery and agree with each other.
    float v, lo = 99999, hi = 0, sum = 0;
    fitted_ = true;
    for (uint8_t i = 0; i < 4; i++) {
      if (i) delay(20);
      if (!read(v)) fitted_ = false;
      lo = min(lo, v), hi = max(hi, v), sum += v;
    }
    if (hi - lo > SPREAD_MV) fitted_ = false;
    goodRun_ = fitted_ ? GOOD_TO_FIT : 0;
    restart(fitted_ ? sum / 4 : 0);
    last_ = now - SAMPLE_MS;
  }

  void update(uint32_t now) {
    if (pin_ < 0 || now - last_ < SAMPLE_MS) return;
    last_ = now;
    float v;
    bool was = fitted_;
    // A real battery reads steady and in range; a pin with nothing on it drifts around at random,
    // and must never be taken for an empty battery (Game Bot would switch itself off).
    if (!read(v)) {
      fitted_ = false;
      goodRun_ = 0;
      return;
    }
    if (goodRun_ < GOOD_TO_FIT) goodRun_++;
    fitted_ = goodRun_ >= GOOD_TO_FIT;
    if (!fitted_) return;
    if (!was) restart(v);  // just appeared (or a loose wire came back): start from here, not from 0
    mv_ += (v - mv_) * 0.3f;
    uint16_t before = history_[slot_];  // about four seconds ago
    history_[slot_] = (uint16_t)mv_;
    slot_ = (slot_ + 1) % HISTORY;
    if (!charging_ && mv_ - before > STEP_MV) {
      charging_ = true;
      plugged_ = true;
      chargingSince_ = now;
      peak_ = mv_;
    } else if (charging_) {
      // A battery on charge never goes down, so a clear drop from the highest reading means the
      // charger came out. This also catches an unplug after the charger had already finished, when
      // there is no sudden step down to see.
      if (mv_ > peak_) peak_ = mv_;
      if (peak_ - mv_ > STEP_MV) charging_ = full_ = false;
    }
    if (charging_ && !full_ && mv_ > FULL_MV) full_ = fullNow_ = true;
    lowFor_ = !charging_ && mv_ < EMPTY_MV ? (lowFor_ < 255 ? lowFor_ + 1 : 255) : 0;
  }

  bool fitted() const { return fitted_; }
  bool charging() const { return charging_; }
  uint32_t chargingFor(uint32_t now) const { return charging_ ? now - chargingSince_ : 0; }
  uint16_t millivolts() const { return (uint16_t)mv_; }
  // The last raw reading of the pin, even one that didn't look like a battery (5000 on USB power).
  uint16_t rawMillivolts() const { return rawMv_; }

  // Roughly how full, 0..100, from the voltage (reads high while charging).
  uint8_t percent() const {
    static const uint16_t MV[] = {4200, 4000, 3800, (uint16_t)HUNGRY_MV, (uint16_t)STARVING_MV, (uint16_t)EMPTY_MV, 3300};
    static const uint8_t PC[] = {100, 80, 50, 20, 15, 10, 0};
    if (mv_ >= MV[0]) return 100;
    for (uint8_t i = 1; i < sizeof(MV) / sizeof(MV[0]); i++) {
      if (mv_ >= MV[i]) return PC[i] + (uint8_t)((mv_ - MV[i]) * (PC[i - 1] - PC[i]) / (MV[i - 1] - MV[i]));
    }
    return 0;
  }

  // About 10% left, for 10 seconds in a row (so a short dip doesn't count): time to switch off
  // before the battery is run flat.
  bool empty() const { return fitted_ && lowFor_ >= EMPTY_SAMPLES; }

  // Just switched on: still too empty to start? A resting battery creeps back up a little, so it
  // needs a bit more than the switch-off level, or it would wake, switch off, wake...
  bool tooLowToStart() const { return fitted_ && mv_ < EMPTY_MV + RESTART_MARGIN_MV; }

  Level level() const {
    if (!fitted_ || charging_) return Level::Fine;
    if (mv_ < STARVING_MV) return Level::Starving;
    if (mv_ < HUNGRY_MV) return Level::Hungry;
    return Level::Fine;
  }

  // True once, when the charger has just been plugged in.
  bool takePlugged() {
    bool p = plugged_;
    plugged_ = false;
    return p;
  }

  // True once, when the battery is about 80% full: time to unplug it (the charger itself would go on
  // to 100%, and a lithium battery lasts longer if it isn't kept full).
  bool takeFull() {
    bool f = fullNow_;
    fullNow_ = false;
    return f;
  }

 private:
  static constexpr uint32_t SAMPLE_MS = 500;
  static constexpr uint8_t HISTORY = 8;                        // 8 x 500 ms: compare with 4 s ago
  static constexpr float STEP_MV = 70;
  // What counts as a real battery: between these, and steady (8 quick readings within SPREAD_MV).
  // A running Game Bot can't be below 3 V (its regulator would have given up), nor a LiPo above 4.5 V.
  static constexpr float MIN_MV = 3000, MAX_MV = 4500, SPREAD_MV = 120;
  static constexpr uint8_t GOOD_TO_FIT = 4;  // good readings in a row before it's trusted
  // How full a small LiPo is, roughly, from its voltage at rest: 4.2 V 100%, 4.0 V 80%, 3.8 V 50%,
  // 3.72 V 20%, 3.67 V 15%, 3.62 V 10%. Game Bot's normal life is 80% down to 20%: hungry at 20%,
  // starving at 15%, and at 10% it switches itself off so the battery is never run flat.
  // While charging the voltage reads about 0.1 V high, so 4.1 V then is roughly 80%.
  static constexpr float HUNGRY_MV = 3720, STARVING_MV = 3670, EMPTY_MV = 3620, FULL_MV = 4100;
  static constexpr float RESTART_MARGIN_MV = 50;
  static constexpr uint8_t EMPTY_SAMPLES = 20;  // 20 x 500 ms = 10 s
  // If "v" in the Serial Monitor and a multimeter on the 5V and G pins disagree, set this to
  // multimeter / "v" (for example 4.02 / 3.95 = 1.018). The 20/15/10% steps are only 50 mV apart.
  static constexpr float CALIBRATION = 1.0f;

  int8_t pin_;
  bool fitted_ = false, charging_ = false, plugged_ = false, full_ = false, fullNow_ = false;
  float mv_ = 0, peak_ = 0;
  uint16_t history_[HISTORY] = {};
  uint8_t slot_ = 0, lowFor_ = 0, goodRun_ = 0;
  uint32_t last_ = 0, chargingSince_ = 0;
  uint16_t rawMv_ = 0;

  void restart(float v) {
    mv_ = v;
    for (uint16_t& h : history_) h = (uint16_t)v;
  }

  // The battery voltage in v; false if it doesn't look like a real battery.
  bool read(float& v) {
    uint32_t sum = 0, lo = UINT32_MAX, hi = 0;
    for (uint8_t i = 0; i < 8; i++) {
      uint32_t r = analogReadMilliVolts(pin_);
      sum += r, lo = min(lo, r), hi = max(hi, r);
    }
    v = sum / 8.0f * 2 * CALIBRATION;  // the resistors halve it
    rawMv_ = (uint16_t)v;
    return v >= MIN_MV && v <= MAX_MV && (hi - lo) * 2 * CALIBRATION <= SPREAD_MV;
  }
};
