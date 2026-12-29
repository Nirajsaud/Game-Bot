// Extras.h - everything beyond the eyes: tap gestures, what Game Bot remembers, hatching at the first
// switch-on, notes, pet milestones, a "missed you" hello and seven one-touch games.
//
// Gestures (all on the touch pad): 2 taps = a note, 3 or 4 = the games, 7 or 8 = reset, 9 or more =
// the battery check. 5 and 6 do nothing, so a few taps too many never land on reset. Holding is still
// petting, handled by the Brain. A dot appears under the eyes for each tap.
#pragma once
#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Preferences.h>
#include <time.h>
#include "Eyes.h"
#include "Words.h"
#include "Notes.h"

namespace extras_detail {

inline uint32_t hash(uint32_t i) {
  i ^= i >> 16;
  i *= 0x7feb352dUL;
  i ^= i >> 15;
  i *= 0x846ca68bUL;
  i ^= i >> 16;
  return i;
}

inline void heart(Adafruit_GFX& g, int16_t cx, int16_t cy, int16_t r) {
  if (r < 1) {
    g.drawPixel(cx, cy, 1);
    return;
  }
  g.fillCircle(cx - r, cy, r, 1);
  g.fillCircle(cx + r, cy, r, 1);
  g.fillTriangle(cx - 2 * r, cy + 1, cx + 2 * r, cy + 1, cx, cy + 3 * r, 1);
}

// Word-wraps s into lines of at most `cols` characters. Returns the line count, or 0 when it
// needs more than maxLines lines or a single word is longer than a line.
inline uint8_t wrap(const char* s, uint8_t cols, uint8_t maxLines, char out[][22]) {
  uint8_t n = 0, len = 0;
  out[0][0] = 0;
  const char* p = s;
  while (*p) {
    if (*p == ' ') {
      p++;
      continue;
    }
    if (*p == '\n') {
      p++;
      if (++n >= maxLines) return 0;
      len = 0;
      out[n][0] = 0;
      continue;
    }
    const char* w = p;
    while (*p && *p != ' ' && *p != '\n') p++;
    uint8_t wl = p - w;
    if (wl > cols) return 0;
    if (len && len + 1 + wl > cols) {
      if (++n >= maxLines) return 0;
      len = 0;
    }
    if (len) out[n][len++] = ' ';
    memcpy(out[n] + len, w, wl);
    len += wl;
    out[n][len] = 0;
  }
  return len ? n + 1 : n;
}

// Draws s centred between rows top and bottom: big letters if it fits, small otherwise.
inline void drawWrapped(Adafruit_GFX& g, const char* s, int16_t top, int16_t bottom) {
  static char lines[8][22];
  int16_t room = bottom - top;
  uint8_t size = 2, lineH = 17;
  uint8_t n = wrap(s, 10, room / lineH, lines);
  if (!n) {
    size = 1, lineH = 9;
    n = wrap(s, 21, room / lineH, lines);
  }
  g.setTextSize(size);
  g.setTextColor(1);
  if (!n) {  // too long even small: print it as it comes
    g.setTextWrap(true);
    g.setCursor(0, top);
    g.print(s);
    g.setTextWrap(false);
    return;
  }
  int16_t y = top + (room - n * lineH) / 2 + 1;
  for (uint8_t i = 0; i < n; i++, y += lineH) {
    int16_t w = strlen(lines[i]) * 6 * size;
    g.setCursor((128 - w) / 2, y);
    g.print(lines[i]);
  }
}

// Text screens wait for a tap, so there is time to read them; after READ_MAX_MS they move on anyway.
constexpr uint32_t READ_MIN_MS = 900, READ_MAX_MS = 120000;

// A small blinking arrow in the bottom-right corner: tap to go on.
inline void tapHint(Adafruit_GFX& g, uint32_t t) {
  if ((t / 500) % 2) g.fillTriangle(120, 58, 127, 58, 123, 62, 1);
}

inline void centred(Adafruit_GFX& g, const char* s, int16_t y, uint8_t size) {
  g.setTextSize(size);
  g.setTextColor(1);
  g.setCursor((128 - (int16_t)strlen(s) * 6 * size) / 2, y);
  g.print(s);
}

}  // namespace extras_detail

// Kept while Game Bot sleeps between pets, lost when the power switch goes off.
RTC_DATA_ATTR static uint32_t rtcLastPetSec = 0;  // seconds on the chip's clock at the last pet
RTC_DATA_ATTR static int16_t rtcLastNote = -1;

// Counts quick taps on the pad. A burst ends when the pad stays untouched for a moment; a press
// longer than a tap is petting and cancels the count.
class Taps {
 public:
  // Call every frame. Returns how many quick taps were in a burst that just ended, else 0.
  uint8_t update(bool down, uint32_t now) {
    // Some touch pads drop out for a moment while held. Once a touch lasts longer than a tap it is a
    // hold, and nothing counts as a tap until the pad has been let go of properly.
    if (down && !down_) pressAt_ = now;
    if (down && now - pressAt_ > TAP_MS) count_ = 0, holding_ = true;
    if (!down && down_) {
      upAt_ = now;
      if (!holding_ && now - pressAt_ <= TAP_MS && pressAt_ >= ignoreBefore_) count_++, releaseAt_ = now;
      else count_ = 0;
    }
    if (holding_ && !down && now - upAt_ > LET_GO_MS) holding_ = false;
    down_ = down;
    if (!down && count_ && now - releaseAt_ > GAP_MS) {
      uint8_t n = count_;
      count_ = 0;
      return n;
    }
    return 0;
  }
  void ignoreBefore(uint32_t t) { ignoreBefore_ = t; }
  void reset() { count_ = 0; }
  uint8_t counting() const { return count_; }  // taps so far in a burst that hasn't ended yet

 private:
  // Generous on purpose: a tap may last up to half a second, and a burst only ends after 0.65 s
  // without a touch, so a slightly slow third tap still belongs to the same burst.
  static constexpr uint32_t TAP_MS = 500, GAP_MS = 650, LET_GO_MS = 600;
  bool holding_ = false;
  uint32_t upAt_ = 0;
  bool down_ = false;
  uint8_t count_ = 0;
  uint32_t pressAt_ = 0, releaseAt_ = 0, ignoreBefore_ = 0;
};

// What Game Bot remembers even with the power switch off, in the chip's flash.
class Memory {
 public:
  uint32_t pets = 0;
  bool hatched = false;  // the egg only plays once
  // Best score in each game, higher is better: skip rope jumps, cake layers, walls flown through, pour points,
  // cookies sneaked, fish caught, moon hop points. New games go at the end, so saved scores stay put.
  static constexpr uint8_t GAMES = 7;
  uint16_t best[GAMES] = {};
  // Which of the notes in Notes.h have been found, one bit each, and how many.
  static constexpr uint16_t FOUND_BYTES = (COLLECT_COUNT + 7) / 8;
  uint8_t found[FOUND_BYTES] = {};
  uint16_t foundCount = 0;

  bool isFound(uint16_t i) const { return found[i / 8] & (1 << (i % 8)); }
  void setFound(uint16_t i) {
    if (isFound(i)) return;
    found[i / 8] |= 1 << (i % 8);
    foundCount++;
    prefs_.putBytes("found", found, FOUND_BYTES);
  }

  void begin() {
    prefs_.begin("gamebot", false);
    pets = prefs_.getUInt("pets", 0);
    hatched = prefs_.getBool("hatched", false);
    for (uint8_t i = 0; i < GAMES; i++) best[i] = prefs_.getUShort(KEYS[i], 0);
    if (prefs_.getBytesLength("found") == FOUND_BYTES) prefs_.getBytes("found", found, FOUND_BYTES);
    foundCount = 0;
    for (uint16_t i = 0; i < COLLECT_COUNT; i++) foundCount += isFound(i);
    savedPets_ = pets;
  }
  // The pet count is written at most every few seconds, to spare the flash.
  void saveSoon(uint32_t now) {
    if (pets != savedPets_ && now - savedAt_ > 3000) save(now);
  }
  void save(uint32_t now) {
    if (pets != savedPets_) prefs_.putUInt("pets", pets);
    savedPets_ = pets;
    savedAt_ = now;
  }
  void setHatched() {
    hatched = true;
    prefs_.putBool("hatched", true);
  }
  void setBest(uint8_t game, uint16_t v) {
    best[game] = v;
    prefs_.putUShort(KEYS[game], v);
  }
  // Back to brand new: it hatches again at the next switch-on.
  void reset() {
    prefs_.clear();
    pets = savedPets_ = 0;
    hatched = false;
    for (uint16_t& b : best) b = 0;
    memset(found, 0, sizeof(found));
    foundCount = 0;
    rtcLastPetSec = 0;
    rtcLastNote = -1;
  }

 private:
  static constexpr const char* KEYS[GAMES] = {"rope", "cake", "fly", "pour", "sneak", "fish", "moon"};
  Preferences prefs_;
  uint32_t savedPets_ = 0, savedAt_ = 0;
};

class Extras {
 public:
  Memory mem;

  bool active() const { return mode_ != Mode::None; }

  void begin(uint32_t now, bool wokeFromSleep) {
    mem.begin();
    taps_.ignoreBefore(now + 600);  // the pet that woke it isn't a tap
    if (!mem.hatched) {
      pending_ = Mode::Hatch, pendingAt_ = now;  // first switch-on: Game Bot is born
    } else if (wokeFromSleep && rtcLastPetSec && nowSec() - rtcLastPetSec > MISSED_AFTER_S) {
      pending_ = Mode::Missed, pendingAt_ = now + 4300;  // once it has finished waking up
    }
  }

  // Call every frame with the touch pad's state.
  void update(bool down, uint32_t now) {
    bool pressed = down && !down_, released = !down && down_;
    down_ = down;
    if (active()) {
      run(down, pressed, released, now);
      return;
    }
    // A pad that drops out for a moment mid-hold mustn't count as extra pets or end the pet early:
    // a touch only counts as new, and a pet as over, once the pad was let go of for LET_GO_MS.
    if (pressed && now - upAt_ > LET_GO_MS) {
      mem.pets++;
      rtcLastPetSec = nowSec();
      if (isMilestone(mem.pets)) milestone_ = mem.pets;
    }
    if (released) upAt_ = now;
    mem.saveSoon(now);  // within a few seconds of any new pet, so switching off doesn't lose it
    if (!down && milestone_ && now - upAt_ > LET_GO_MS) start(Mode::Milestone, now);
    uint8_t n = taps_.update(down, now);
    if (n == 2) start(Mode::Note, now);
    else if (n == 3 || n == 4) start(Mode::Menu, now);
    else if (n == 7 || n == 8) start(Mode::Reset, now);
    else if (n >= 9) start(Mode::Battery, now);
    if (!active() && pending_ != Mode::None && now >= pendingAt_) {
      Mode m = pending_;
      pending_ = Mode::None;
      start(m, now);
    }
  }

  // When a scene has just ended: the mood the eyes come back in, and for how long.
  bool takeExit(Mood& m, uint16_t& ms) {
    if (!exitReady_) return false;
    exitReady_ = false;
    m = exitMood_, ms = exitMs_;
    return true;
  }

  // Serial shortcuts for trying things out.
  void startHatch(uint32_t now) { start(Mode::Hatch, now); }
  void startNote(uint32_t now) { start(Mode::Note, now); }
  void previewNote(uint32_t now) {  // the notes that petting unlocks, in turn, for checking how they look
    static uint8_t next = 0;
    for (uint8_t tries = 0; tries < NOTE_COUNT; tries++) {
      uint8_t i = next;
      next = (next + 1) % NOTE_COUNT;
      if (NOTES[i].afterPets == 0) continue;
      forcedNote_ = i;
      Serial.printf("Showing the %u-pet note\n", NOTES[i].afterPets);
      start(Mode::Note, now);
      return;
    }
  }
  void startMenu(uint32_t now) { start(Mode::Menu, now); }

  // Over the eyes while a burst of taps is being counted: one dot per tap, to show it counting.
  void drawTapDots(Adafruit_GFX& g) const {
    uint8_t n = min<uint8_t>(taps_.counting(), 10);
    for (uint8_t i = 0; i < n; i++) g.fillCircle(64 - (n - 1) * 4 + i * 8, 61, 2, 1);
  }
  void startMissed(uint32_t now) { start(Mode::Missed, now); }
  void startBattery(uint32_t now) { start(Mode::Battery, now); }

  // What the battery reads, for the battery check (nine taps). The sketch passes it every frame.
  void setBattery(bool fitted, uint16_t mv, uint8_t pct, bool charging, uint16_t rawMv) {
    batFitted_ = fitted, batMv_ = mv, batPct_ = pct, batCharging_ = charging, batRawMv_ = rawMv;
  }
  void startReset(uint32_t now) { start(Mode::Reset, now); }

  // True once, after a reset from the touch pad: Game Bot should switch off, so it
  // hatches like new the next time it's switched on or petted awake.
  bool takeResetDone() {
    bool r = resetDone_;
    resetDone_ = false;
    return r;
  }

  void startMilestone(uint32_t now) {
    milestone_ = mem.pets ? mem.pets : 1;
    start(Mode::Milestone, now);
  }

  void draw(Adafruit_GFX& g, uint32_t now) {
    g.fillScreen(0);
    g.setTextWrap(false);
    uint32_t t = now - startedAt_;
    switch (mode_) {
      case Mode::Hatch: drawHatchScene(g, now, t); break;
      case Mode::Note: drawNote(g, t); break;
      case Mode::Milestone: drawMilestone(g, t); break;
      case Mode::Missed: drawMissed(g, t); break;
      case Mode::Battery: drawBattery(g, t); break;
      case Mode::Menu: drawMenu(g, now); break;
      case Mode::Hop: drawHop(g, now, t); break;
      case Mode::Cake: drawCakeGame(g, now); break;
      case Mode::Fly: drawFly(g, now); break;
      case Mode::Pour: drawPour(g, now); break;
      case Mode::Sneak: drawSneak(g, now); break;
      case Mode::Fish: drawFishing(g, now); break;
      case Mode::Moon: drawMoonHop(g, now); break;
      case Mode::Result: drawResult(g, now, t); break;
      case Mode::Reset: drawReset(g, now, t); break;
      case Mode::None: break;
    }
  }

 private:
  enum class Mode : uint8_t { None, Hatch, Note, Milestone, Missed, Menu, Hop, Cake, Fly, Pour, Sneak, Fish, Moon, Result, Reset, Battery };
  bool batFitted_ = false, batCharging_ = false;
  uint16_t batMv_ = 0, batRawMv_ = 0;
  uint8_t batPct_ = 0;
  static constexpr uint32_t MISSED_AFTER_S = 12UL * 3600;  // asleep this long and it missed you
  static constexpr uint32_t READ_MIN_MS = extras_detail::READ_MIN_MS, READ_MAX_MS = extras_detail::READ_MAX_MS;

  Taps taps_;
  Mode mode_ = Mode::None, pending_ = Mode::None;
  uint32_t pendingAt_ = 0, startedAt_ = 0;
  bool down_ = false;
  uint32_t upAt_ = 0;
  static constexpr uint32_t LET_GO_MS = 600;  // a dropout shorter than this is still the same touch
  uint32_t milestone_ = 0;
  bool exitReady_ = false;
  Mood exitMood_ = Mood::Happy;
  uint16_t exitMs_ = 2000;

  static uint32_t nowSec() { return (uint32_t)time(nullptr); }

  static bool isMilestone(uint32_t n) {
    static const uint16_t marks[] = {10, 25, 50, 100, 200, 300, 400, 500, 750, 1000, 1500, 2000, 3000, 5000, 7500, 10000};
    for (uint16_t m : marks) {
      if (n == m) return true;
    }
    return n > 10000 && n % 5000 == 0;
  }

  static constexpr uint32_t GAME_IDLE_MS = 30000;
  uint32_t playedAt_ = 0;

  void start(Mode m, uint32_t now) {
    mode_ = m;
    startedAt_ = playedAt_ = now;
    taps_.reset();
    switch (m) {
      case Mode::Hatch: hatchStart(now); break;
      case Mode::Note: pickNote(); break;
      case Mode::Menu: menuTouchAt_ = now; break;
      case Mode::Reset: resetHoldFrom_ = resetWipedAt_ = 0; break;
      case Mode::Hop: hopStart(now); break;
      case Mode::Cake: cakeStart(now); break;
      case Mode::Fly: flyStart(now); break;
      case Mode::Pour: pourStart(now); break;
      case Mode::Sneak: sneakStart(now); break;
      case Mode::Fish: fishStart(now); break;
      case Mode::Moon: moonStart(now); break;
      default: break;
    }
  }

  void finish(Mood m, uint16_t ms) {
    mode_ = Mode::None;
    milestone_ = 0;
    exitReady_ = true;
    exitMood_ = m, exitMs_ = ms;
  }

  void run(bool down, bool pressed, bool released, uint32_t now) {
    uint32_t t = now - startedAt_;
    // A game left alone (nobody is playing any more) ends, so Game Bot can go back to sleep.
    if (mode_ >= Mode::Hop && mode_ <= Mode::Moon) {
      if (pressed) playedAt_ = now;
      else if (now - playedAt_ > GAME_IDLE_MS) return finish(Mood::Sleepy, 2500);
    }
    switch (mode_) {
      case Mode::Hatch: runHatch(pressed, now, t); break;
      case Mode::Note:
        if ((pressed && t > 800 + READ_MIN_MS) || t > 800 + READ_MAX_MS) finish(Mood::Love, 3000);
        break;
      case Mode::Milestone:
        if (pressed && t > 1500 && noteAt(milestone_) >= 0) {  // a tap opens the note it just unlocked
          forcedNote_ = noteAt(milestone_);
          milestone_ = 0;
          start(Mode::Note, now);
        } else if ((pressed && t > 1500) || t > READ_MAX_MS) {
          finish(Mood::Love, 3000);
        }
        break;
      case Mode::Missed:
        if ((pressed && t > 1500) || t > READ_MAX_MS) finish(Mood::Love, 3500);
        break;
      case Mode::Battery:
        if ((pressed && t > 800) || t > 10000) finish(Mood::Happy, 1500);
        break;
      case Mode::Menu: runMenu(down, pressed, released, now); break;
      case Mode::Hop: runHop(pressed, now); break;
      case Mode::Cake: runCake(pressed, now); break;
      case Mode::Fly: runFly(pressed, now); break;
      case Mode::Pour: runPour(down, now); break;
      case Mode::Sneak: runSneak(down, now); break;
      case Mode::Fish: runFish(down, pressed, now); break;
      case Mode::Moon: runMoon(down, now); break;
      case Mode::Result: runResult(down, pressed, released, now, t); break;
      case Mode::Reset: runReset(down, pressed, released, now, t); break;
      case Mode::None: break;
    }
  }

  // ---------- reset, from the touch pad ----------
  // Seven or eight quick taps ask "Reset?". Holding the pad for 3 seconds wipes its memory (pets, best
  // scores, found notes), as the serial R command does, for when it's sealed in its case.
  // Letting go early, or not touching it for 10 seconds, leaves everything as it was.
  static constexpr uint32_t RESET_IGNORE_MS = 700, RESET_HOLD_MS = 3000, RESET_WAIT_MS = 10000, RESET_DONE_MS = 2500;
  uint32_t resetHoldFrom_ = 0, resetWipedAt_ = 0;
  bool resetDone_ = false;

  void runReset(bool down, bool pressed, bool released, uint32_t now, uint32_t t) {
    if (resetWipedAt_) {
      if (now - resetWipedAt_ > RESET_DONE_MS) {
        resetDone_ = true;
        finish(Mood::Sleepy, 1000);
      }
      return;
    }
    if (t < RESET_IGNORE_MS) return;  // the last of the taps isn't the start of a hold
    if (pressed) resetHoldFrom_ = now;
    if (down && resetHoldFrom_ && now - resetHoldFrom_ >= RESET_HOLD_MS) {
      mem.reset();
      resetWipedAt_ = now;
      Serial.println(F("Memory reset from the touch pad. Switching off."));
    } else if ((released && resetHoldFrom_) || (!resetHoldFrom_ && t > RESET_WAIT_MS)) {
      finish(Mood::Happy, 1500);  // not reset
    }
  }

  void drawReset(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    using namespace extras_detail;
    if (resetWipedAt_) {
      centred(g, "Done!", 14, 2);
      centred(g, "Game Bot is like new", 40, 1);
      return;
    }
    centred(g, "Reset?", 4, 2);
    centred(g, "wipes pets + scores", 22, 1);
    if (resetHoldFrom_) {
      uint32_t held = min<uint32_t>(RESET_HOLD_MS, now - resetHoldFrom_);
      g.drawRect(14, 34, 100, 10, 1);
      g.fillRect(16, 36, (int16_t)(96 * held / RESET_HOLD_MS), 6, 1);
      centred(g, "keep holding...", 52, 1);
    } else if (t >= RESET_IGNORE_MS) {
      centred(g, "hold 3 s: yes", 34, 1);
      centred(g, "let go: no", 48, 1);
    }
  }

  // ---------- hatching ----------
  // The very first time it's switched on: a heartbeat in the dark, an egg that cracks a little more
  // with every tap, then Game Bot pops out, blinks and says hi. It plays once; a reset brings it back.
  static constexpr uint32_t EGG_BEAT_MS = 2800, EGG_GROW_MS = 1600, AUTO_CRACK_MS = 9000, HATCH_MS = 3400;
  static constexpr int16_t EGG_CX = 64, EGG_CY = 29, CRACK_Y = 27;
  uint8_t cracks_ = 0;
  uint32_t crackAt_ = 0, hatchedAt_ = 0, introAt_ = 0;

  void hatchStart(uint32_t now) {
    cracks_ = 0;
    hatchedAt_ = introAt_ = 0;
    crackAt_ = now + EGG_BEAT_MS + EGG_GROW_MS;
  }

  void runHatch(bool pressed, uint32_t now, uint32_t t) {
    if (introAt_) {
      uint32_t i = now - introAt_;
      if ((pressed && i > 1600 + READ_MIN_MS) || i > READ_MAX_MS) finish(Mood::Love, 5000);
    } else if (!hatchedAt_) {
      bool eggReady = t > EGG_BEAT_MS + EGG_GROW_MS;
      if (eggReady && (pressed || now - crackAt_ > AUTO_CRACK_MS)) {
        cracks_++;
        crackAt_ = now;
        if (cracks_ >= 3) hatchedAt_ = now;
      }
    } else if (now - hatchedAt_ > HATCH_MS) {
      introAt_ = now;
      if (!mem.hatched) mem.setHatched();  // only now: switched off halfway, it all plays again
    }
  }

  void drawIntro(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    using namespace extras_detail;
    static char name[24];
    snprintf(name, sizeof(name), "%s!", PET_NAME);
    centred(g, "Hi! I'm", 4, 2);
    if (t > 700) centred(g, name, 24, strlen(name) > 10 ? 1 : 2);
    if (t > 1600) {
      centred(g, "nice to meet you", 48, 1);
      heart(g, 64, 59, ((now / 400) % 2) ? 2 : 1);
      if (t > 1600 + READ_MIN_MS) tapHint(g, t);
    }
  }

  // An egg, a little pointier on top. Only rows from..to of the shell, moved by ox, oy.
  void drawEgg(Adafruit_GFX& g, float cx, float s, int16_t from, int16_t to, int16_t ox, int16_t oy) {
    float rx = 19 * s, top = 25 * s, bot = 19 * s;
    for (int16_t y = EGG_CY - (int16_t)top; y <= EGG_CY + (int16_t)bot; y++) {
      if (y < from || y >= to) continue;
      float r = (y - EGG_CY) / (y < EGG_CY ? top : bot);
      float hw = rx * sqrtf(max(0.0f, 1 - r * r));
      g.drawFastHLine((int16_t)(cx - hw) + ox, y + oy, (int16_t)(2 * hw) + 1, 1);
    }
  }

  void drawCrack(Adafruit_GFX& g, float cx, uint8_t level) {
    static const int8_t zig[11] = {0, -3, 2, -2, 3, -3, 1, -2, 3, -1, 0};
    uint8_t segs = level >= 3 ? 10 : level * 3 + 1;
    for (uint8_t i = 0; i < segs && i < 10; i++) {
      int16_t x0 = (int16_t)cx - 20 + i * 4, x1 = x0 + 4;
      g.drawLine(x0, CRACK_Y + zig[i], x1, CRACK_Y + zig[i + 1], 0);
      g.drawLine(x0, CRACK_Y + zig[i] + 1, x1, CRACK_Y + zig[i + 1] + 1, 0);
    }
  }

  void drawHatch(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    using namespace extras_detail;
    if (t < EGG_BEAT_MS) {  // a heartbeat in the dark: two quick beats, then a rest
      uint32_t p = t % 1000;
      int16_t r = (p < 110 || (p > 220 && p < 330)) ? 3 : 1;
      if (t > 300) g.fillCircle(EGG_CX, EGG_CY, r, 1);
      return;
    }
    if (!hatchedAt_) {
      float s = 1;
      if (t < EGG_BEAT_MS + EGG_GROW_MS) {
        float a = (t - EGG_BEAT_MS) / (float)EGG_GROW_MS;
        s = 0.1f + 0.9f * (1 - (1 - a) * (1 - a));
      }
      // Rocks gently, and jolts when it's tapped.
      float since = now - crackAt_;
      float jolt = (cracks_ && since < 600) ? 3 * expf(-since / 200) : 0;
      float sway = 0.8f * sinf(now / 450.0f);
      float cx = EGG_CX + (jolt + sway) * sinf(now / 45.0f) * (jolt > 0.1f ? 1 : 0.4f);
      drawEgg(g, cx, s, -100, 100, 0, 0);
      if (cracks_) drawCrack(g, cx, cracks_);
      if (s >= 1) {
        static const char* hints[3] = {"touch the egg", "again!", "almost..."};
        if (cracks_ > 0 || (now / 700) % 2) centred(g, hints[min<uint8_t>(cracks_, 2)], 55, 1);
      }
      return;
    }
    uint32_t h = now - hatchedAt_;
    float hs = h / 1000.0f;
    // The top of the shell pops off and tumbles away.
    if (h < 1400) drawEgg(g, EGG_CX, 1, -100, CRACK_Y, (int16_t)(hs * 55), (int16_t)(-60 * hs + 40 * hs * hs));
    // Little eyes peek over the bottom half, blink, then grow into Game Bot's.
    float grow = h < 1600 ? 0 : min(1.0f, (h - 1600) / 1400.0f);
    grow = 1 - (1 - grow) * (1 - grow);
    float open = h < 400 ? 0 : min(1.0f, (h - 400) / 300.0f);
    if (h > 900 && h < 1050) open = 0.15f;  // a first blink
    int16_t ew = 6 + (int16_t)(22 * grow), eh = (int16_t)((8 + 20 * grow) * open);
    int16_t ey = (int16_t)(CRACK_Y - 9 + (32 - (CRACK_Y - 9)) * grow);
    int16_t gap = 7 + (int16_t)(17 * grow);
    if (eh > 0) {
      g.fillRoundRect(64 - gap - ew / 2, ey - eh / 2, ew, max<int16_t>(eh, 1), min<int16_t>(ew, eh) / 3, 1);
      g.fillRoundRect(64 + gap - ew / 2, ey - eh / 2, ew, max<int16_t>(eh, 1), min<int16_t>(ew, eh) / 3, 1);
    }
    // The bottom half stays a moment, then drops away.
    int16_t drop = h < 1600 ? 0 : (int16_t)((h - 1600) * (h - 1600) / 20000);
    if (drop < 40) {
      g.fillRect(0, CRACK_Y + drop - 1, 128, 3, 0);  // a clean edge where it broke
      drawEgg(g, EGG_CX, 1, CRACK_Y + 2, 100, 0, drop);
    }
  }

  void drawHatchScene(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    if (introAt_) drawIntro(g, now, now - introAt_);
    else drawHatch(g, now, t);
  }

  // ---------- notes ----------
  const char* note_ = "";
  int16_t forcedNote_ = -1;  // set when a milestone opens the note it unlocked
  bool newNote_ = false;     // the note on screen has just been found
  static constexpr int16_t COLLECT_BASE = 1000;  // rtcLastNote for note i in Notes.h is COLLECT_BASE + i

  void pickNote() {
    newNote_ = false;
    if (forcedNote_ >= 0) {
      rtcLastNote = forcedNote_;
      note_ = NOTES[forcedNote_].text;
      forcedNote_ = -1;
      return;
    }
    // Half the time, a note nobody has seen yet, while there are any left.
    uint16_t left = COLLECT_COUNT - mem.foundCount;
    if (left && random(2) == 0) {
      uint16_t k = random(left);
      for (uint16_t i = 0; i < COLLECT_COUNT; i++) {
        if (mem.isFound(i)) continue;
        if (k-- == 0) {
          mem.setFound(i);
          rtcLastNote = COLLECT_BASE + i;
          note_ = COLLECT_NOTES[i];
          newNote_ = true;
          return;
        }
      }
    }
    // Otherwise one already found, from Notes.h or from the notes in Words.h, never the
    // same as last time.
    uint16_t pool = 0;
    for (uint8_t i = 0; i < NOTE_COUNT; i++) pool += NOTES[i].afterPets <= mem.pets && i != rtcLastNote;
    uint16_t foundPool = mem.foundCount - (rtcLastNote >= COLLECT_BASE ? 1 : 0);
    if (pool + foundPool) {
      uint16_t k = random(pool + foundPool);
      if (k >= pool) {
        k -= pool;
        for (uint16_t i = 0; i < COLLECT_COUNT; i++) {
          if (!mem.isFound(i) || i + COLLECT_BASE == rtcLastNote) continue;
          if (k-- == 0) {
            rtcLastNote = COLLECT_BASE + i;
            note_ = COLLECT_NOTES[i];
            return;
          }
        }
      }
    }
    uint8_t open[32], n = 0;
    for (uint8_t i = 0; i < NOTE_COUNT && n < 32; i++) {
      if (NOTES[i].afterPets <= mem.pets && !(i == rtcLastNote && NOTE_COUNT > 1)) open[n++] = i;
    }
    if (!n) {
      for (uint8_t i = 0; i < NOTE_COUNT && n < 32; i++) {
        if (NOTES[i].afterPets <= mem.pets) open[n++] = i;
      }
    }
    if (!n) {
      note_ = "Pet me some more!";
    } else {
      uint8_t i = open[random(n)];
      rtcLastNote = i;
      note_ = NOTES[i].text;
    }
  }

  void drawNote(Adafruit_GFX& g, uint32_t t) {
    using namespace extras_detail;
    if (t < 800) {  // an envelope opens
      g.drawRect(38, 22, 52, 32, 1);
      float a = t / 800.0f;  // 0 shut, 1 open
      int16_t tipY = 22 + (int16_t)(18 * (1 - 2 * a));
      g.drawLine(38, 22, 64, tipY, 1);
      g.drawLine(90, 22, 64, tipY, 1);
      g.drawLine(38, 53, 58, 38, 1);
      g.drawLine(89, 53, 70, 38, 1);
      heart(g, 64, 40 - (int16_t)(a * 14), 2);
      return;
    }
    if (newNote_) {  // "new note! 13/60", then the note under it
      char head[24];
      snprintf(head, sizeof(head), "new note! %u/%u", mem.foundCount, COLLECT_COUNT);
      centred(g, head, 0, 1);
      heart(g, 3, 3, (t / 400) % 2 ? 2 : 1);
      heart(g, 124, 3, (t / 400) % 2 ? 1 : 2);
      g.drawFastHLine(10, 9, 108, 1);
      drawWrapped(g, note_, 11, 60);
    } else {
      drawWrapped(g, note_, 0, 56);
    }
    if (t > 800 + READ_MIN_MS) tapHint(g, t);
  }

  // ---------- milestones and hello ----------
  // The note that unlocks at exactly this many pets, or -1.
  int16_t noteAt(uint32_t pets) const {
    for (uint8_t i = 0; i < NOTE_COUNT; i++) {
      if (NOTES[i].afterPets == pets) return i;
    }
    return -1;
  }

  void drawBurst(Adafruit_GFX& g, uint32_t t, int16_t cy) {
    float a = (t % 1400) / 1400.0f;
    for (uint8_t i = 0; i < 8; i++) {
      float ang = i * 0.785f + 0.3f;
      int16_t r = 10 + (int16_t)(a * 46);
      extras_detail::heart(g, 64 + (int16_t)(cosf(ang) * r), cy + (int16_t)(sinf(ang) * r * 0.6f), a < 0.7f ? 2 : 1);
    }
  }

  void drawMilestone(Adafruit_GFX& g, uint32_t t) {
    using namespace extras_detail;
    drawBurst(g, t, 26);
    static char num[12];
    snprintf(num, sizeof(num), "%lu", (unsigned long)milestone_);
    g.fillRect(64 - (int16_t)strlen(num) * 9 - 2, 10, (int16_t)strlen(num) * 18 + 4, 34, 0);
    centred(g, num, 12, 3);
    centred(g, "pets!", 36, 1);
    if (t > 1500) tapHint(g, t);
    if (noteAt(milestone_) >= 0) centred(g, "new note unlocked!", 55, 1);
  }

  // ---------- battery check ----------
  // Nine taps: the battery's voltage and about how full it is, to check against a multimeter
  // (measure across the battery, or OUT+ and OUT- on the charger board). A tap or 10 s goes back.
  void drawBattery(Adafruit_GFX& g, uint32_t t) {
    using namespace extras_detail;
    centred(g, "- battery -", 0, 1);
    char line[22];
    if (!batFitted_ && batRawMv_ > 4500) {  // the pin sees USB's 5 V, more than any battery
      snprintf(line, sizeof(line), "on USB power: %u.%02uV", batRawMv_ / 1000, (batRawMv_ % 1000) / 10);
      centred(g, line, 18, 1);
      centred(g, "unplug USB and switch", 34, 1);
      centred(g, "on to read the battery", 44, 1);
    } else if (!batFitted_) {  // nothing sensible on the pin
      centred(g, "no battery reading", 20, 1);
      centred(g, "check the resistors", 34, 1);
      centred(g, "and the GPIO4 wire", 44, 1);
    } else {
      snprintf(line, sizeof(line), "%u.%02uV", batMv_ / 1000, (batMv_ % 1000) / 10);
      centred(g, line, 14, 2);
      snprintf(line, sizeof(line), "%u%%", batPct_);
      centred(g, line, 34, 2);
      if (batCharging_) centred(g, "charging: reads high", 55, 1);
    }
    if (t > 1500 && !batCharging_) tapHint(g, t);
  }

  void drawMissed(Adafruit_GFX& g, uint32_t t) {
    using namespace extras_detail;
    for (uint8_t i = 0; i < 6; i++) {
      uint32_t h = hash(i + 7);
      int16_t y = 64 - (int16_t)((t * (18 + (h & 15)) / 1000 + (h >> 8) % 64) % 72);
      heart(g, 8 + i * 22, y, 1 + (h >> 20) % 2);
    }
    g.fillRect(14, 14, 100, 36, 0);
    centred(g, "I missed", 16, 2);
    centred(g, "you!", 34, 2);
    if (t > 1500) tapHint(g, t);
  }

  // ---------- menu ----------
  // The seven games. Tap to go to the next one, hold to pick it. Left alone it goes back to the eyes.
  struct MenuItem {
    const char* name;
    Mode mode;
    uint8_t game;  // index into Memory::best
  };
  static constexpr uint8_t MENU_ITEMS = 7;
  static constexpr MenuItem MENU[MENU_ITEMS] = {
      {"Skip rope", Mode::Hop, 0}, {"Cake stack", Mode::Cake, 1},
      {"Fly Bot", Mode::Fly, 2},  {"Pour drink", Mode::Pour, 3},
      {"Sneak up", Mode::Sneak, 4}, {"Fishing", Mode::Fish, 5},
      {"Moon hop", Mode::Moon, 6},
  };
  static constexpr Mode GAME_MODES[Memory::GAMES] = {Mode::Hop,   Mode::Cake, Mode::Fly, Mode::Pour,
                                                   Mode::Sneak, Mode::Fish, Mode::Moon};
  uint8_t item_ = 0;
  uint32_t menuTouchAt_ = 0, holdFrom_ = 0;

  void runMenu(bool down, bool pressed, bool released, uint32_t now) {
    if (pressed) holdFrom_ = now, menuTouchAt_ = now;
    if (down && holdFrom_ && now - holdFrom_ > 600) {
      holdFrom_ = 0;
      start(MENU[item_].mode, now);
      return;
    }
    if (released && holdFrom_) {
      holdFrom_ = 0;
      item_ = (item_ + 1) % MENU_ITEMS;
      menuTouchAt_ = now;
    }
    if (!down && now - menuTouchAt_ > 9000) finish(Mood::Neutral, 1200);
  }

  void drawMenu(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    const MenuItem& it = MENU[item_];
    centred(g, "- games -", 0, 1);
    centred(g, it.name, 16, 2);
    for (uint8_t i = 0; i < MENU_ITEMS; i++) g.fillCircle(64 - (MENU_ITEMS - 1) * 4 + i * 8, 10, i == item_ ? 2 : 1, 1);
    static char line[28];
    if (mem.best[it.game]) snprintf(line, sizeof(line), "best: %u %s", mem.best[it.game], GAME_UNITS[it.game]);
    else snprintf(line, sizeof(line), "best: not yet");
    centred(g, line, 38, 1);
    if (holdFrom_ && now - holdFrom_ > 100) {  // hold bar fills up
      int16_t w = (int16_t)min<uint32_t>(100, (now - holdFrom_) * 100 / 600);
      g.drawRect(13, 54, 102, 8, 1);
      g.fillRect(14, 55, w, 6, 1);
    } else {
      centred(g, "tap: next  hold: pick", 55, 1);
    }
  }

  // ---------- Skip rope (Mode::Hop) ----------
  // Two little friends turn a rope; Game Bot stands in the middle. Tap to jump as the rope comes down
  // to its feet. Every jump is a point, and the rope turns a little faster each time. A tap a
  // moment before Game Bot lands still counts as the next jump.
  static constexpr int16_t GROUND_Y = 60, NW = 24, NH = 20, NX = 64 - NW / 2;
  static constexpr int16_t HAND_LX = 18, HAND_RX = 110, HAND_Y = 37;
  static constexpr uint32_t HOP_READY_MS = 1600, CRASH_MS = 1300, JUMP_BUFFER_MS = 160;
  static constexpr float JUMP_V = 230, GRAVITY = 1150;
  float jy_ = 0, vy_ = 0;       // Game Bot's height above the ground (up is positive), and its speed
  float phase_ = 0, turns_ = 0.55f;  // rope position in turns (0 over the head, 0.5 under the feet), turns per second
  uint16_t score_ = 0;
  uint32_t lastStep_ = 0, acc_ = 0, hopReadyAt_ = 0, jumpAsk_ = 0, landAt_ = 0, crashAt_ = 0, cheerAt_ = 0, heartAt_ = 0;
  uint16_t cheer_ = 0;
  bool newBest_ = false;
  uint16_t resultValue_ = 0;

  // Shared by the games. Physics runs in fixed 10 ms steps so it plays the same at any frame rate:
  // how many steps are due since the last call.
  uint8_t gameSteps(uint32_t now) {
    uint32_t el = now - lastStep_;
    lastStep_ = now;
    acc_ += el > 100 ? 100 : el;
    uint8_t n = acc_ / 10;
    acc_ %= 10;
    return n;
  }
  static void drawScore(Adafruit_GFX& g, unsigned score) {  // top right
    static char sc[8];
    snprintf(sc, sizeof(sc), "%u", score);
    g.setTextSize(1);
    g.setCursor(124 - (int16_t)strlen(sc) * 6, 0);
    g.print(sc);
  }
  void drawCheer(Adafruit_GFX& g) const {  // "10!", "20!"... at the top
    static char ch[8];
    snprintf(ch, sizeof(ch), "%u!", cheer_);
    extras_detail::centred(g, ch, 0, 1);
  }

  void hopStart(uint32_t now) {
    jy_ = vy_ = 0;
    phase_ = 0, turns_ = 0.55f, score_ = 0;
    lastStep_ = now, acc_ = 0;
    hopReadyAt_ = now + HOP_READY_MS;
    jumpAsk_ = landAt_ = crashAt_ = cheerAt_ = heartAt_ = 0;
  }

  bool onGround() const { return jy_ <= 0.01f; }

  void runHop(bool pressed, uint32_t now) {
    if (crashAt_) {  // tangled up for a moment, then the score
      if (now - crashAt_ > CRASH_MS) gameOver(0, score_, now);
      return;
    }
    if (pressed) jumpAsk_ = now;
    for (uint8_t n = gameSteps(now); n; n--) {
      const float dt = 0.01f;
      if (jumpAsk_ && onGround()) {
        if (now - jumpAsk_ <= JUMP_BUFFER_MS) vy_ = JUMP_V;
        jumpAsk_ = 0;
      }
      bool wasUp = !onGround();
      vy_ -= GRAVITY * dt;
      jy_ += vy_ * dt;
      if (jy_ < 0) jy_ = 0, vy_ = 0;
      if (wasUp && onGround()) landAt_ = now;
      if (now < hopReadyAt_) continue;
      float before = phase_;
      phase_ += turns_ * dt;
      if (before < 0.5f && phase_ >= 0.5f) {  // the rope sweeps under its feet right now
        if (jy_ < 3) {
          crashAt_ = now;
          phase_ = 0.5f;
          return;
        }
        score_++;
        turns_ = min(1.55f, 0.55f + score_ * 0.025f);
        if (score_ % 10 == 0) cheer_ = score_, cheerAt_ = now;
        else if (score_ % 5 == 0) heartAt_ = now;
      }
      if (phase_ >= 1) phase_ -= 1;
    }
  }

  // The rope: a curve from hand to hand through a middle point that circles from over the heads
  // (phase 0) down in front of Game Bot to the ground (0.5) and back up behind it.
  void drawRope(Adafruit_GFX& g, bool front, int16_t shake) {
    float a = phase_ * TWO_PI;
    float my = 36 - 25 * cosf(a);  // 11 over the head, 61 at the feet
    int16_t lx = HAND_LX + (int16_t)(3 * sinf(a)), ly = HAND_Y - (int16_t)(3 * cosf(a));
    int16_t rx = HAND_RX - (int16_t)(3 * sinf(a)), ry = ly;
    float cy = 2 * my - (ly + ry) / 2.0f;  // control point that makes the curve pass through my
    int16_t px = lx, py = ly;
    for (uint8_t i = 1; i <= 16; i++) {
      float t = i / 16.0f;
      int16_t x = (int16_t)((1 - t) * (1 - t) * lx + 2 * t * (1 - t) * 64 + t * t * rx);
      int16_t y = (int16_t)((1 - t) * (1 - t) * ly + 2 * t * (1 - t) * cy + t * t * ry);
      if (y > GROUND_Y + 2) y = GROUND_Y + 2;
      if (front) {  // in front: a black edge so it shows across Game Bot's white body
        g.drawLine(px + shake, py - 1, x + shake, y - 1, 0);
        g.drawLine(px + shake, py + 1, x + shake, y + 1, 0);
        g.drawLine(px + shake, py, x + shake, y, 1);
      } else if (i % 2) {  // behind: dotted, and Game Bot covers it
        g.drawLine(px + shake, py, x + shake, y, 1);
      }
      px = x, py = y;
    }
  }

  void drawFriend(Adafruit_GFX& g, int16_t x, int16_t handX, int16_t handY, uint32_t now) {
    g.fillRoundRect(x, GROUND_Y - 14, 11, 14, 4, 1);
    bool blink = (now + x * 37) % 3100 < 120;
    g.fillRect(x + 3, GROUND_Y - 11, 2, blink ? 1 : 3, 0);
    g.fillRect(x + 7, GROUND_Y - 11, 2, blink ? 1 : 3, 0);
    g.drawLine(x + (x < 64 ? 10 : 0), GROUND_Y - 8, handX, handY, 1);
  }

  void drawBotSkipping(Adafruit_GFX& g, uint32_t now, int16_t shake) {
    int16_t w = NW, h = NH, x = NX + shake;
    if (!crashAt_ && landAt_ && now - landAt_ < 120) w += 4, h -= 3, x -= 2;  // squash on landing
    else if (!onGround() && vy_ > 60) w -= 2, h += 2, x += 1;                  // stretch going up
    int16_t y = GROUND_Y - h - (int16_t)jy_;
    g.fillRoundRect(x, y, w, h, 7, 1);
    int16_t e1 = x + w / 2 - 7, e2 = x + w / 2 + 3, ey = y + 5;
    if (crashAt_) {
      for (int16_t ex : {e1, e2}) {
        g.drawLine(ex, ey, ex + 4, ey + 4, 0);
        g.drawLine(ex + 4, ey, ex, ey + 4, 0);
      }
    } else if (!onGround()) {  // happy ^ ^ in the air
      for (int16_t ex : {e1, e2}) {
        g.drawLine(ex, ey + 4, ex + 2, ey + 1, 0);
        g.drawLine(ex + 2, ey + 1, ex + 4, ey + 4, 0);
      }
    } else if ((now % 2800) < 130) {
      g.drawFastHLine(e1, ey + 3, 5, 0);
      g.drawFastHLine(e2, ey + 3, 5, 0);
    } else {
      g.fillRoundRect(e1, ey, 5, 7, 2, 0);
      g.fillRoundRect(e2, ey, 5, 7, 2, 0);
    }
    if (onGround() && !crashAt_) {  // a little shadow-line of feet
      g.drawFastHLine(x + 4, GROUND_Y, 5, 1);
      g.drawFastHLine(x + w - 9, GROUND_Y, 5, 1);
    } else if (!crashAt_) {
      g.drawFastHLine(NX + 6, GROUND_Y + 2, NW - 12, 1);  // shadow on the ground below
    }
  }

  void drawHop(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    using namespace extras_detail;
    (void)t;
    int16_t shake = crashAt_ && now - crashAt_ < 300 ? ((now / 40) % 2 ? 2 : -2) : 0;
    bool front = phase_ < 0.5f;
    g.drawFastHLine(0, GROUND_Y + 1, 128, 1);
    if (!front) drawRope(g, false, shake);
    float a = phase_ * TWO_PI;
    drawFriend(g, 4, HAND_LX + (int16_t)(3 * sinf(a)), HAND_Y - (int16_t)(3 * cosf(a)), now);
    drawFriend(g, 113, HAND_RX - (int16_t)(3 * sinf(a)), HAND_Y - (int16_t)(3 * cosf(a)), now);
    drawBotSkipping(g, now, shake);
    if (front) drawRope(g, true, shake);
    drawScore(g, score_);
    if (heartAt_ && now - heartAt_ < 800) heart(g, 64, 6 - (int16_t)((now - heartAt_) / 160), 2);
    if (cheerAt_ && now - cheerAt_ < 900 && !crashAt_) drawCheer(g);
    if (now < hopReadyAt_) {
      centred(g, now + 600 < hopReadyAt_ ? "ready..." : "go!", 0, 1);
    }
    if (crashAt_ && now - crashAt_ > 350) centred(g, "oops!", 0, 1);
  }

  // ---------- Cake stack (Mode::Cake) ----------
  // A cake layer slides back and forth over the cake. Tap to drop it: whatever hangs over the edge
  // is cut off and falls, so the layers get narrower. Land it right on top for "perfect!" and the
  // layer grows back a little. Miss the cake completely and the game is over.
  static constexpr int16_t LAYER_H = 6, PLATE_Y = 62, CAKE_TOP_ROW = 30;
  static constexpr uint8_t MAX_LAYERS = 64;
  int16_t layerX_[MAX_LAYERS], layerW_[MAX_LAYERS];
  uint8_t layers_ = 0;     // layers on the cake, counting the bottom one
  float slideX_ = 0, slideV_ = 45;
  int16_t slideW_ = 60;
  float view_ = 0;         // how far the view has scrolled up, in pixels
  float chunkX_ = 0, chunkY_ = 0, chunkVy_ = 0;
  int16_t chunkW_ = 0;     // the piece that was cut off, falling; 0 when none
  uint32_t cakeOverAt_ = 0, perfectAt_ = 0;

  void cakeStart(uint32_t now) {
    layers_ = 1;
    layerW_[0] = 60, layerX_[0] = 34;
    slideW_ = 60, slideX_ = 0, slideV_ = 45;
    view_ = 0, chunkW_ = 0;
    cakeOverAt_ = perfectAt_ = cheerAt_ = 0;
    lastStep_ = now, acc_ = 0;
  }

  int16_t layerY(uint8_t i) const { return PLATE_Y - (i + 1) * LAYER_H + (int16_t)view_; }

  void runCake(bool pressed, uint32_t now) {
    if (cakeOverAt_) {
      if (now - cakeOverAt_ > CRASH_MS) gameOver(1, layers_ - 1, now);
    } else if (pressed) {
      uint8_t top = layers_ - 1;
      int16_t sx = (int16_t)(slideX_ + 0.5f);
      int16_t left = max(sx, layerX_[top]), right = min<int16_t>(sx + slideW_, layerX_[top] + layerW_[top]);
      if (right - left <= 0) {  // missed the cake: it falls off
        chunkX_ = sx, chunkW_ = slideW_, chunkY_ = layerY(layers_), chunkVy_ = 0;
        cakeOverAt_ = now;
      } else {
        int16_t w = right - left;
        if (abs(sx - layerX_[top]) <= 1) {  // perfect: snap on, and it grows back a little
          left = layerX_[top];
          w = min<int16_t>(60, layerW_[top] + 2);
          if (left + w > 128) left = 128 - w;
          perfectAt_ = now;
        } else {  // cut off what hangs over, and let it fall
          chunkW_ = slideW_ - w;
          chunkX_ = sx < layerX_[top] ? sx : left + w;
          chunkY_ = layerY(layers_), chunkVy_ = 0;
        }
        if (layers_ < MAX_LAYERS) {
          layerX_[layers_] = left, layerW_[layers_] = w;
          layers_++;
        }
        slideW_ = w;
        slideV_ = (slideV_ > 0 ? 1 : -1) * min(120.0f, 45 + (layers_ - 1) * 4.0f);
        slideX_ = slideV_ > 0 ? 0 : 128 - slideW_;
        uint16_t n = layers_ - 1;
        if (n % 10 == 0) cheer_ = n, cheerAt_ = now;
        if (layers_ >= MAX_LAYERS) cakeOverAt_ = now;  // the tallest cake there is
      }
    }
    for (uint8_t n = gameSteps(now); n; n--) {
      const float dt = 0.01f;
      if (!cakeOverAt_) {
        slideX_ += slideV_ * dt;
        if (slideX_ < 0) slideX_ = 0, slideV_ = -slideV_;
        if (slideX_ + slideW_ > 128) slideX_ = 128 - slideW_, slideV_ = -slideV_;
      }
      // Scroll up so the top of the cake stays around CAKE_TOP_ROW.
      float want = max(0, (layers_ + 1) * LAYER_H - (PLATE_Y - CAKE_TOP_ROW));
      view_ += (want - view_) * 6 * dt;
      if (chunkW_) {
        chunkVy_ += 600 * dt;
        chunkY_ += chunkVy_ * dt;
        if (chunkY_ > 70) chunkW_ = 0;
      }
    }
  }

  void drawLayer(Adafruit_GFX& g, int16_t x, int16_t y, int16_t w, uint8_t i) {
    g.fillRect(x, y, w, LAYER_H - 1, 1);
    if (i % 2) {  // cream layer: a wavy line of frosting
      for (int16_t px = x + 1; px < x + w - 1; px += 3) g.drawPixel(px, y + 2 + (px / 3) % 2, 0);
    } else {      // sponge: little sprinkles
      for (int16_t px = x + 2 + i % 3; px < x + w - 2; px += 5) g.drawPixel(px, y + 2, 0);
    }
  }

  void drawCakeGame(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    int16_t plateY = PLATE_Y + (int16_t)view_;
    if (plateY < 64) g.drawFastHLine(20, plateY, 88, 1);
    for (uint8_t i = 0; i < layers_; i++) {
      int16_t y = layerY(i);
      if (y > 64 || y < -LAYER_H) continue;
      drawLayer(g, layerX_[i], y, layerW_[i], i);
    }
    // A cherry on top.
    uint8_t top = layers_ - 1;
    int16_t cx = layerX_[top] + layerW_[top] / 2, cy = layerY(top);
    g.fillCircle(cx, cy - 3, 2, 1);
    g.drawLine(cx, cy - 5, cx + 2, cy - 7, 1);
    if (!cakeOverAt_) drawLayer(g, (int16_t)(slideX_ + 0.5f), layerY(layers_) - 8, slideW_, layers_);
    if (chunkW_) g.fillRect((int16_t)chunkX_, (int16_t)chunkY_, chunkW_, LAYER_H - 1, 1);
    drawScore(g, (unsigned)(layers_ - 1));
    if (cakeOverAt_) {
      if (now - cakeOverAt_ > 350) centred(g, "oops!", 0, 1);
    } else if (perfectAt_ && now - perfectAt_ < 700) centred(g, "perfect!", 0, 1);
    else if (cheerAt_ && now - cheerAt_ < 900) drawCheer(g);
    else if (layers_ == 1) centred(g, "tap to drop", 0, 1);
  }

  // ---------- Fly Bot (Mode::Fly) ----------
  // Tap to flap. Game Bot flies through the gaps in the walls; each wall is a point. The gaps shrink
  // and the walls speed up as the score grows. It waits, bobbing, until the first tap.
  static constexpr int16_t FX = 26, FW = 11, FH = 9, WALL_W = 8;
  struct Wall {
    float x;
    int16_t gapY, gapH;
    bool passed, live;
  };
  Wall walls_[3];
  float fy_ = 28, fvy_ = 0, flySpeed_ = 38, nextWall_ = 0;
  bool flying_ = false;
  uint32_t flapAt_ = 0;

  void flyStart(uint32_t now) {
    for (Wall& w : walls_) w.live = false;
    fy_ = 28, fvy_ = 0, flySpeed_ = 38, nextWall_ = 0;
    flying_ = false, flapAt_ = 0;
    score_ = 0, crashAt_ = 0, cheerAt_ = 0;
    lastStep_ = now, acc_ = 0;
  }

  void runFly(bool pressed, uint32_t now) {
    if (crashAt_) {
      for (uint8_t n = gameSteps(now); n; n--) {  // Game Bot tumbles to the ground, then the score
        fvy_ += 500 * 0.01f;
        fy_ = min<float>(64 - FH, fy_ + fvy_ * 0.01f);
      }
      if (now - crashAt_ > CRASH_MS) gameOver(2, score_, now);
      return;
    }
    if (pressed) {
      flying_ = true;
      fvy_ = -140;
      flapAt_ = now;
    }
    for (uint8_t n = gameSteps(now); n; n--) {
      const float dt = 0.01f;
      if (!flying_) {  // bobbing in place, waiting for the first tap
        fy_ = 28 + 3 * sinf(now / 220.0f);
        continue;
      }
      fvy_ += 480 * dt;
      fy_ += fvy_ * dt;
      if (fy_ < 0) fy_ = 0, fvy_ = 0;
      if (fy_ > 64 - FH) {  // hit the ground
        fy_ = 64 - FH;
        crashAt_ = now;
        return;
      }
      float rightmost = -100;
      for (Wall& w : walls_) {
        if (!w.live) continue;
        w.x -= flySpeed_ * dt;
        if (w.x + WALL_W < 0) w.live = false;
        if (w.x > rightmost) rightmost = w.x;
        if (!w.passed && w.x + WALL_W < FX) {
          w.passed = true;
          score_++;
          flySpeed_ = min(70.0f, 38 + score_ * 1.5f);
          if (score_ % 10 == 0) cheer_ = score_, cheerAt_ = now;
        }
        // Hit a wall: a pixel or two of forgiveness all round.
        bool inX = w.x < FX + FW - 2 && w.x + WALL_W > FX + 2;
        bool inGap = fy_ + 1 >= w.gapY && fy_ + FH - 1 <= w.gapY + w.gapH;
        if (w.live && inX && !inGap) {
          crashAt_ = now;
          fvy_ = 0;
          return;
        }
      }
      if (rightmost < 128 - 58) {
        for (Wall& w : walls_) {
          if (w.live) continue;
          int16_t gh = max(21, 30 - score_ / 3);
          w = {130, (int16_t)random(4, 60 - gh), gh, false, true};
          break;
        }
      }
    }
  }

  void drawFly(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    int16_t shake = crashAt_ && now - crashAt_ < 300 ? ((now / 40) % 2 ? 2 : -2) : 0;
    for (const Wall& w : walls_) {
      if (!w.live) continue;
      int16_t x = (int16_t)w.x + shake;
      if (w.gapY > 0) g.fillRect(x, 0, WALL_W, w.gapY, 1);
      g.fillRect(x, w.gapY + w.gapH, WALL_W, 64 - w.gapY - w.gapH, 1);
      // Lips on the wall ends, like little pipes.
      g.fillRect(x - 1, w.gapY - 3, WALL_W + 2, 3, 1);
      g.fillRect(x - 1, w.gapY + w.gapH, WALL_W + 2, 3, 1);
    }
    int16_t x = FX + shake, y = (int16_t)fy_;
    g.fillRoundRect(x, y, FW, FH, 4, 1);
    if (crashAt_) {
      g.drawLine(x + 2, y + 2, x + 4, y + 4, 0);
      g.drawLine(x + 4, y + 2, x + 2, y + 4, 0);
      g.drawLine(x + 6, y + 2, x + 8, y + 4, 0);
      g.drawLine(x + 8, y + 2, x + 6, y + 4, 0);
    } else {
      g.fillRect(x + 3, y + 2, 2, 3, 0);
      g.fillRect(x + 7, y + 2, 2, 3, 0);
      // A little wing: flaps up right after a tap, droops otherwise.
      bool up = flapAt_ && now - flapAt_ < 140;
      g.drawLine(x - 1, y + 4, x - 4, y + (up ? 1 : 7), 1);
      g.drawLine(x - 1, y + 5, x - 4, y + (up ? 2 : 8), 1);
    }
    drawScore(g, score_);
    if (!flying_) centred(g, "tap to flap", 52, 1);
    if (cheerAt_ && now - cheerAt_ < 900 && !crashAt_) drawCheer(g);
    if (crashAt_ && now - crashAt_ > 350) centred(g, "oops!", 20, 2);
  }

  // ---------- Pour drink (Mode::Pour) ----------
  // Hold to pour Game Bot a drink, let go to stop. Five glasses, each with its line at a new height, and
  // the pour gets a little quicker each time. The nearer the line, the more points. Game Bot watches
  // from the side: unsatisfied if it's short, happy when it's close, angry when it's too much.
  static constexpr uint8_t POUR_ROUNDS = 5;
  static constexpr int16_t GLASS_L = 24, GLASS_R = 68, GLASS_TOP = 16, GLASS_BOT = 61, GLASS_TAPER = 4;
  static constexpr int16_t FULL = GLASS_BOT - GLASS_TOP - 2;  // liquid height when it reaches the brim
  static constexpr int16_t STREAM_X = 45;
  static constexpr uint32_t POUR_GRACE_MS = 350, JUDGE_MS = 2000;
  enum class Verdict : uint8_t { Perfect, Great, Good, Close, Short, TooMuch, Spilled };
  enum class PPhase : uint8_t { Ready, Pouring, Judge };
  PPhase pPhase_ = PPhase::Ready;
  Verdict verdict_ = Verdict::Good;
  uint8_t glass_ = 0;
  float level_ = 0;  // liquid height above the bottom of the glass, px
  int16_t line_ = 20;  // where the line is, px above the bottom
  bool streaming_ = false, armed_ = false;  // armed: the pad was let go since this glass came up
  uint32_t lastDownAt_ = 0, judgeAt_ = 0;

  void nextGlass(uint32_t now) {
    int16_t old = line_;
    do line_ = random(10, FULL - 7); while (abs(line_ - old) < 6);
    level_ = 0;
    pPhase_ = PPhase::Ready;
    streaming_ = armed_ = false;
    judgeAt_ = now;
  }

  void pourStart(uint32_t now) {
    glass_ = 0, score_ = 0, line_ = 0;
    lastStep_ = now, acc_ = 0;
    nextGlass(now);
  }

  void judgePour(uint32_t now) {
    int16_t err = (int16_t)lroundf(level_) - line_;
    static const uint8_t POINTS[] = {10, 6, 3, 1, 0, 0, 0};
    if (level_ >= FULL) verdict_ = Verdict::Spilled;
    else if (abs(err) <= 1) verdict_ = Verdict::Perfect;
    else if (abs(err) <= 3) verdict_ = Verdict::Great;
    else if (abs(err) <= 6) verdict_ = Verdict::Good;
    else if (abs(err) <= 9) verdict_ = Verdict::Close;
    else verdict_ = err < 0 ? Verdict::Short : Verdict::TooMuch;
    score_ += POINTS[(uint8_t)verdict_];
    pPhase_ = PPhase::Judge;
    streaming_ = false;
    judgeAt_ = now;
  }

  void runPour(bool down, uint32_t now) {
    if (down) lastDownAt_ = now;
    switch (pPhase_) {
      case PPhase::Ready:
        if (!down) armed_ = true;  // a finger still down from the menu or the last glass doesn't pour
        else if (armed_) pPhase_ = PPhase::Pouring;
        break;
      case PPhase::Pouring:
        // A touch pad that drops out for a moment only pauses the pour; letting go properly ends it.
        if (!down && now - lastDownAt_ > POUR_GRACE_MS) judgePour(now);
        break;
      case PPhase::Judge:
        if (now - judgeAt_ > JUDGE_MS) {
          if (++glass_ >= POUR_ROUNDS) return gameOver(3, score_, now);
          nextGlass(now);
        }
        break;
    }
    streaming_ = pPhase_ == PPhase::Pouring && down;
    float rate = 11 + glass_ * 2.5f;  // px per second
    for (uint8_t n = gameSteps(now); n; n--) {
      if (!streaming_) continue;
      level_ += rate * 0.01f;
      if (level_ >= FULL) {
        level_ = FULL;
        judgePour(now);
        break;
      }
    }
  }

  // Where the glass's inner walls are on row y (it narrows a little toward the bottom).
  static int16_t glassInset(int16_t y) { return GLASS_TAPER * (y - GLASS_TOP) / (GLASS_BOT - GLASS_TOP); }

  // Game Bot watching from the side, pulling big cartoon faces. ft: ms since this face came up.
  enum class Face : uint8_t { Thirsty, Excited, Panic, Beg, Meh, Grin, Ecstatic, Furious, Shocked };

  // Sweat drops flying off both sides of the face.
  static void sweat(Adafruit_GFX& g, uint32_t now, int16_t x0, int16_t x1, int16_t y) {
    for (uint8_t i = 0; i < 2; i++) {
      int16_t s = (int16_t)((now + i * 260) % 520);
      int16_t dy = y + i * 8 - s / 40 + (s * s) / 9000;  // up, then falling
      g.fillCircle(x0 - 3 - s / 45, dy, 1, 1);
      g.fillCircle(x1 + 3 + s / 45, dy, 1, 1);
    }
  }

  void drawPourBot(Adafruit_GFX& g, uint32_t now, Face f, uint32_t ft) {
    const int16_t bottom = 53;
    int16_t w = 42, h = 34, dx = 0, dy = 0;
    switch (f) {  // the whole face moves too
      case Face::Excited: dy = -(int16_t)(3 * fabsf(sinf(now / 70.0f))); break;
      case Face::Grin: dy = -(int16_t)(3 * fabsf(sinf(now / 110.0f))); break;
      case Face::Ecstatic: dy = -(int16_t)(6 * fabsf(sinf(now / 120.0f))), w = 44; break;
      case Face::Panic: dx = (now / 50) % 2 ? 1 : -1; break;
      case Face::Furious: dx = (now / 35) % 2 ? 2 : -2, w = 42 + (int16_t)((now / 90) % 2) * 2, h = 35; break;
      case Face::Shocked: w = 38, h = 34 + (int16_t)min<uint32_t>(8, ft / 25); break;  // the jaw drops
      case Face::Beg: dy = (now / 300) % 2; break;
      default: break;
    }
    const int16_t cx = 103 + dx, x0 = cx - w / 2, y0 = bottom - h + dy;
    const int16_t e1 = cx - 10, e2 = cx + 10, ey = y0 + 12, my = y0 + 25;
    g.fillRoundRect(x0, y0, w, h, 10, 1);
    // The mouth goes first: its white cut-outs mustn't wipe the eyes.
    switch (f) {
      case Face::Thirsty: {  // panting, tongue lolling out, drooling
        int16_t tl = (now / 130) % 2 ? 9 : 7;
        g.fillRoundRect(cx - 6, my - 3, 12, 7, 3, 0);
        g.fillRoundRect(cx - 3, my, 7, tl, 3, 1);
        g.drawFastVLine(cx, my + 2, tl - 4, 0);
        uint32_t d = now % 1100;
        int16_t dropY = my + tl + (int16_t)(d / 60);
        if (d > 300 && dropY < 56) g.fillCircle(cx + 2, dropY, 1, 1);
        break;
      }
      case Face::Excited:  // big open grin
        g.fillCircle(cx, my - 2, 7, 0);
        g.fillRect(cx - 8, my - 10, 17, 8, 1);
        break;
      case Face::Panic:  // screaming
        g.fillRoundRect(cx - 5, my - 3, 11, 9 + (int16_t)((now / 70) % 2), 4, 0);
        break;
      case Face::Beg: {  // a trembling pout
        int16_t wob = (now / 90) % 2;
        g.fillCircle(cx, my + 5 + wob, 5, 0);
        g.fillCircle(cx, my + 6 + wob, 3, 1);
        g.fillRect(cx - 6, my + 6 + wob, 13, 6, 1);
        break;
      }
      case Face::Meh:  // flat, off to one side
        g.fillRect(cx - 1, my + 1, 10, 2, 0);
        g.drawPixel(cx + 9, my, 0);
        break;
      case Face::Grin:  // ear to ear, with teeth
        g.fillCircle(cx, my - 4, 12, 0);
        g.fillRect(cx - 13, my - 17, 27, 13, 1);
        g.fillRect(cx - 10, my - 4, 21, 3, 1);
        break;
      case Face::Ecstatic:  // wide open, tongue and all
        g.fillCircle(cx, my - 4, 12, 0);
        g.fillRect(cx - 13, my - 17, 27, 13, 1);
        g.fillCircle(cx, my + 5, 4, 1);  // tongue
        break;
      case Face::Furious:  // gritted teeth
        g.fillRoundRect(cx - 9, my - 3, 19, 9, 2, 0);
        g.fillRect(cx - 7, my - 1, 15, 5, 1);
        g.drawFastHLine(cx - 7, my + 1, 15, 0);
        for (int16_t tx = cx - 4; tx <= cx + 4; tx += 4) g.drawFastVLine(tx, my - 1, 5, 0);
        break;
      case Face::Shocked:  // jaw on the floor
        g.fillRoundRect(cx - 5, y0 + 21, 11, 6 + (int16_t)min<uint32_t>(12, ft / 30), 5, 0);
        break;
    }
    // Eyes, brows and the rest.
    for (int16_t ex : {e1, e2}) {
      bool left = ex == e1;
      int16_t in = left ? 1 : -1;  // toward the middle of the face
      switch (f) {
        case Face::Thirsty:  // staring at the drink
          g.fillCircle(ex, ey, 5, 0);
          g.fillCircle(ex - 2, ey + 1, 1, 1);
          break;
        case Face::Excited:  // sparkly
          g.fillCircle(ex, ey, 6, 0);
          g.fillCircle(ex - 2, ey - 2, 2, 1);
          g.fillCircle(ex + 2, ey + 2, 1, 1);
          break;
        case Face::Panic: {  // bulging, tiny jittery pupils
          g.fillCircle(ex, ey, 7, 0);
          g.fillCircle(ex, ey, 5, 1);
          g.fillCircle(ex + ((now / 60) % 2 ? 1 : -1), ey, 1, 0);
          break;
        }
        case Face::Beg:  // puppy eyes under worried brows
          g.fillCircle(ex, ey + 1, 6, 0);
          g.fillCircle(ex - 2, ey - 1, 2, 1);
          g.fillCircle(ex + 2, ey + 3, 1, 1);
          for (int16_t k = 0; k < 2; k++) g.drawLine(ex - 6 * in, ey - 7 + k, ex + 4 * in, ey - 10 + k, 0);
          for (int16_t k = 0; k < 3; k++) {  // tears streaming down
            int16_t ty = ey + 5 + (int16_t)((now / 40 + k * 6) % 17);
            g.fillRect(ex - 6 * in - (left ? 1 : 0), ty, 2, 3, 0);
          }
          break;
        case Face::Meh: {  // half-lidded, one eyebrow way up
          g.fillCircle(ex, ey + 1, 5, 0);
          g.fillRect(ex - 6, ey - 5, 13, 5, 1);
          g.drawFastHLine(ex - 6, ey, 13, 0);
          g.drawPixel(ex, ey + 3, 1);
          if (left) g.drawFastHLine(ex - 5, ey - 4, 11, 0);
          else {
            int16_t up = (now / 450) % 2;
            g.drawLine(ex - 5, ey - 8 - up, ex + 5, ey - 11 - up, 0);
            g.drawLine(ex - 5, ey - 7 - up, ex + 5, ey - 10 - up, 0);
          }
          break;
        }
        case Face::Grin:  // ^ ^ and blushing
          for (int16_t k = 0; k < 2; k++) {
            g.drawLine(ex - 5, ey + 2 + k, ex, ey - 3 + k, 0);
            g.drawLine(ex, ey - 3 + k, ex + 5, ey + 2 + k, 0);
          }
          for (int16_t k = 0; k < 3; k++) g.drawLine(ex - 4 + k * 3, ey + 7, ex - 2 + k * 3, ey + 5, 0);
          break;
        case Face::Ecstatic: {  // pulsing heart eyes
          int16_t r = (now / 150) % 2 ? 4 : 3;
          g.fillCircle(ex - r + 1, ey - 1, r, 0);
          g.fillCircle(ex + r - 1, ey - 1, r, 0);
          g.fillTriangle(ex - 2 * r + 1, ey, ex + 2 * r - 1, ey, ex, ey + 2 * r + 1, 0);
          break;
        }
        case Face::Furious:  // slit eyes under slammed-down brows
          g.fillCircle(ex, ey + 1, 4, 0);
          g.fillTriangle(ex - 6 * in, ey - 5, ex + 6 * in, ey - 5, ex + 6 * in, ey + 1, 1);
          for (int16_t k = 0; k < 3; k++) g.drawLine(ex - 6 * in, ey - 7 + k, ex + 6 * in, ey - 1 + k, 0);
          break;
        case Face::Shocked: {  // eyes popping out
          int16_t r = 5 + (int16_t)min<uint32_t>(2, ft / 80), sey = y0 + 11;
          g.fillCircle(ex, sey, r, 0);
          g.fillCircle(ex, sey, r - 2, 1);
          g.fillCircle(ex, sey, 1, 0);
          break;
        }
      }
    }
    // Extras around the face.
    if (f == Face::Panic || f == Face::Shocked) sweat(g, now, x0, x0 + w, y0 + 8);
    if (f == Face::Furious) {
      if ((now / 200) % 2) {  // a throbbing vein on the forehead
        const int16_t vx = cx, vy = y0 + 4;
        for (int16_t sx : {-1, 1}) {
          for (int16_t sy : {-1, 1}) {
            g.drawFastHLine(sx < 0 ? vx - 3 : vx + 2, vy + sy, 2, 0);
            g.drawFastVLine(vx + sx, sy < 0 ? vy - 3 : vy + 2, 2, 0);
          }
        }
      }
      for (uint8_t i = 0; i < 2; i++) {  // steam puffing out of its head
        int16_t s = (int16_t)((now + i * 400) % 800);
        g.drawCircle((i ? x0 + w - 8 : x0 + 8) + (i ? 1 : -1) * s / 200, y0 - 2 - s / 90, 1 + s / 300, 1);
      }
    }
    if (f == Face::Ecstatic) {  // sparkles
      const int16_t px[4] = {(int16_t)(x0 - 4), (int16_t)(x0 + w + 2), (int16_t)(x0 - 3), (int16_t)(x0 + w + 1)};
      const int16_t py[4] = {(int16_t)(y0 + 4), (int16_t)(y0 + 8), (int16_t)(y0 + h - 6), (int16_t)(y0 + h - 12)};
      for (uint8_t i = 0; i < 4; i++) {
        if ((now / 160 + i) % 3 == 0) continue;
        g.drawFastHLine(px[i] - 2, py[i], 5, 1);
        g.drawFastVLine(px[i], py[i] - 2, 5, 1);
      }
    }
  }

  void drawPour(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    // The jug, tipped while it pours, and the stream.
    int16_t tip = streaming_ ? 3 : 0;
    g.fillRoundRect(26, 1 + tip, 18, 10, 3, 1);
    g.fillTriangle(42, 3 + tip, 42, 9 + tip, STREAM_X + 3, 9 + tip * 2, 1);
    int16_t surface = GLASS_BOT - 2 - (int16_t)level_;
    if (streaming_) g.fillRect(STREAM_X, 11 + tip, 2, surface - 11 - tip, 1);
    // The glass.
    g.drawLine(GLASS_L, GLASS_TOP, GLASS_L + GLASS_TAPER, GLASS_BOT, 1);
    g.drawLine(GLASS_R, GLASS_TOP, GLASS_R - GLASS_TAPER, GLASS_BOT, 1);
    g.drawFastHLine(GLASS_L + GLASS_TAPER, GLASS_BOT, GLASS_R - GLASS_L - 2 * GLASS_TAPER + 1, 1);
    g.drawFastHLine(GLASS_L + GLASS_TAPER, GLASS_BOT - 1, GLASS_R - GLASS_L - 2 * GLASS_TAPER + 1, 1);
    // The drink, with a few bubbles rising through it.
    for (int16_t y = GLASS_BOT - 2; y > surface; y--) {
      int16_t in = glassInset(y);
      g.drawFastHLine(GLASS_L + in + 2, y, GLASS_R - GLASS_L - 2 * in - 3, 1);
    }
    for (uint8_t i = 0; i < 4 && level_ > 4; i++) {
      int16_t by = GLASS_BOT - 3 - (int16_t)((now / (40 + i * 13) + i * 17) % (uint32_t)max(1, (int)level_ - 3));
      g.drawPixel(GLASS_L + 12 + i * 7, by, 0);
    }
    // The line: dashes across, black where they cross the drink, and arrows outside.
    int16_t lineY = GLASS_BOT - 2 - line_;
    int16_t in = glassInset(lineY);
    for (int16_t x = GLASS_L + in + 2; x < GLASS_R - in - 1; x += 4) g.drawFastHLine(x, lineY, 2, lineY > surface ? 0 : 1);
    g.fillTriangle(GLASS_L - 5, lineY - 3, GLASS_L - 5, lineY + 3, GLASS_L - 1, lineY, 1);
    g.fillTriangle(GLASS_R + 5, lineY - 3, GLASS_R + 5, lineY + 3, GLASS_R + 1, lineY, 1);
    // Spilled: drops run down the outside.
    if (pPhase_ == PPhase::Judge && verdict_ == Verdict::Spilled) {
      uint32_t s = now - judgeAt_;
      for (uint8_t i = 0; i < 3; i++) {
        int16_t dy = (int16_t)((s / 12 + i * 15) % 46);
        g.fillRect(GLASS_L - 3 - i, GLASS_TOP + dy, 2, 2, 1);
        g.fillRect(GLASS_R + 2 + i, GLASS_TOP + dy, 2, 2, 1);
      }
    }
    // Game Bot's face: during the pour it gets thirsty, then excited near the line, then panics past it.
    Face face = Face::Thirsty;
    const char* word = nullptr;
    int16_t err = (int16_t)lroundf(level_) - line_;
    if (pPhase_ == PPhase::Judge) {
      static const Face FACES[] = {Face::Ecstatic, Face::Grin, Face::Grin, Face::Meh, Face::Beg, Face::Furious, Face::Shocked};
      static const char* WORDS[] = {"perfect!", "great!", "good", "almost", "more...", "too much!", "spilled!"};
      face = FACES[(uint8_t)verdict_];
      word = WORDS[(uint8_t)verdict_];
      if (verdict_ == Verdict::Close && err > 0) face = Face::Furious;  // a little over: grumpy, not thirsty
    } else if (pPhase_ == PPhase::Pouring) {
      face = err > 0 ? Face::Panic : (err > -6 ? Face::Excited : Face::Thirsty);
      if (err > 0 && (now / 200) % 2) word = "STOP!";
    } else if (glass_ == 0) {
      word = "hold=pour";  // under Game Bot, clear of the jug
    }
    drawPourBot(g, now, face, now - judgeAt_);
    // Which glass on the left, the score on the right, and under Game Bot its verdict.
    static char top[8];
    snprintf(top, sizeof(top), "%u/%u", min<uint8_t>(glass_ + 1, POUR_ROUNDS), POUR_ROUNDS);
    g.setTextSize(1);
    g.setCursor(0, 0);
    g.print(top);
    drawScore(g, score_);
    if (word) {
      int16_t w = (int16_t)strlen(word) * 6;
      g.setCursor(min<int16_t>(128 - w, 103 - w / 2), 56);
      g.print(word);
    }
  }

  // ---------- Sneak up (Mode::Sneak) ----------
  // Red light, green light. Game Bot naps next to a cookie and a little mouse is after it. Hold to tiptoe
  // closer, let go to freeze. Game Bot stirs just before it wakes: still moving once its eyes are open and
  // the mouse is caught. Every cookie is a point, and Game Bot sleeps more lightly after each one.
  static constexpr int16_t MOUSE_X0 = 4, COOKIE_X = 82, SNEAK_BOT_X = 91;
  static constexpr float SNEAK_SPEED = 18;  // px per second
  static constexpr uint32_t SNEAK_GRACE_MS = 250, YUM_MS = 1100;
  enum class SPhase : uint8_t { Asleep, Stirring, Awake, Yum, Caught };
  SPhase sPhase_ = SPhase::Asleep;
  uint32_t sAt_ = 0, sLen_ = 0;  // when this phase began, and how long it lasts
  float mouseX_ = MOUSE_X0;
  bool sneaking_ = false;

  void sneakPhase(SPhase p, uint32_t len, uint32_t now) {
    sPhase_ = p, sAt_ = now, sLen_ = len;
  }
  void sneakSleep(uint32_t now) {  // naps get shorter with the score, but never predictable
    int32_t cut = min<int32_t>(score_, 12) * 90;
    sneakPhase(SPhase::Asleep, random(1100, 3300 - cut), now);
  }

  void sneakStart(uint32_t now) {
    score_ = 0, mouseX_ = MOUSE_X0;
    sneaking_ = armed_ = false;
    lastStep_ = now, acc_ = 0;
    sneakPhase(SPhase::Asleep, 2600, now);
  }

  void runSneak(bool down, uint32_t now) {
    if (!down) armed_ = true;  // a finger still down from the menu doesn't move the mouse
    uint32_t in = now - sAt_;
    switch (sPhase_) {
      case SPhase::Asleep:
        if (in > sLen_) sneakPhase(SPhase::Stirring, 650 - min<int32_t>(score_, 12) * 22, now);
        break;
      case SPhase::Stirring:
        if (in > sLen_) sneakPhase(SPhase::Awake, random(800, 1900), now);
        break;
      case SPhase::Awake:
        if (down && armed_ && in > SNEAK_GRACE_MS) sneakPhase(SPhase::Caught, CRASH_MS, now);
        else if (in > sLen_) sneakSleep(now);
        break;
      case SPhase::Yum:
        if (in > sLen_) {
          mouseX_ = MOUSE_X0;
          sneakSleep(now);
        }
        break;
      case SPhase::Caught:
        if (in > sLen_) return gameOver(4, score_, now);
        break;
    }
    sneaking_ = down && armed_ && sPhase_ != SPhase::Yum && sPhase_ != SPhase::Caught;
    for (uint8_t n = gameSteps(now); n; n--) {
      if (!sneaking_) continue;
      mouseX_ += SNEAK_SPEED * 0.01f;
      if (mouseX_ + 13 >= COOKIE_X - 3) {  // got it
        score_++;
        sneaking_ = false;
        sneakPhase(SPhase::Yum, YUM_MS, now);
      }
    }
  }

  void drawCookie(Adafruit_GFX& g, int16_t x, int16_t y) {
    g.fillCircle(x, y, 4, 1);
    g.drawPixel(x - 2, y - 1, 0);
    g.drawPixel(x + 1, y - 2, 0);
    g.drawPixel(x + 2, y + 1, 0);
    g.drawPixel(x - 1, y + 2, 0);
  }

  void drawSneak(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    uint32_t in = now - sAt_;
    bool caught = sPhase_ == SPhase::Caught, yum = sPhase_ == SPhase::Yum;
    g.drawFastHLine(0, GROUND_Y + 1, 128, 1);
    // Game Bot: breathing slowly asleep, trembling as it stirs, bolt upright awake.
    bool open = sPhase_ == SPhase::Awake || caught;
    int16_t nx = SNEAK_BOT_X, nh = 30;
    if (open) nh = 33;
    else if (sPhase_ == SPhase::Stirring) nx += (now / 60) % 2 ? 1 : -1;
    else nh += (now / 700) % 2;
    int16_t ny = GROUND_Y - nh;
    g.fillRoundRect(nx, ny, 34, nh + 1, 9, 1);
    for (int16_t ex : {nx + 6, nx + 20}) {
      if (open) {  // wide, looking at the mouse
        g.fillRoundRect(ex, ny + 7, 8, 12, 3, 0);
        g.fillRect(ex + 1, ny + 11, 3, 3, 1);
      } else if (sPhase_ == SPhase::Stirring) {
        g.fillRoundRect(ex, ny + 12, 8, 4, 1, 0);
      } else {
        g.fillRect(ex, ny + 14, 8, 2, 0);
      }
    }
    if (caught) g.fillCircle(nx + 17, ny + 24, 3, 0);
    // Above its head: snoring, wondering, or "!".
    g.setTextSize(1);
    if (open) {
      g.setTextSize(2);
      g.setCursor(nx + 12, 10);
      g.print("!");
      g.setTextSize(1);
    } else if (sPhase_ == SPhase::Stirring) {
      g.setCursor(nx + 14, 18);
      g.print("?");
    } else {
      int16_t rise = (int16_t)((now / 110) % 14);
      g.setCursor(nx + 8 + rise / 2, 22 - rise);
      g.print(rise > 7 ? "Z" : "z");
    }
    // The mouse: feet tiptoeing while it moves, ears down when caught, off with the cookie on a win.
    int16_t mx = (int16_t)mouseX_;
    if (yum) mx -= (int16_t)(in * 70 / YUM_MS);
    if (caught && in < 300) mx += (now / 40) % 2 ? 1 : -1;
    bool step = (sneaking_ || yum) && (now / 110) % 2;
    int16_t my = GROUND_Y - 10 - (step ? 1 : 0);
    g.fillRoundRect(mx, my, 13, 9, 4, 1);
    g.fillCircle(mx + 3, my - (caught ? 0 : 1), 2, 1);
    g.fillCircle(mx + 9, my - (caught ? 0 : 1), 2, 1);
    g.fillRect(mx + 5, my + 3, 2, caught ? 3 : 2, 0);
    g.fillRect(mx + 9, my + 3, 2, caught ? 3 : 2, 0);
    g.drawLine(mx - 1, my + 6, mx - 4, my + (step ? 3 : 5), 1);  // tail
    g.drawFastHLine(mx + (step ? 1 : 3), GROUND_Y, 3, 1);
    g.drawFastHLine(mx + (step ? 9 : 7), GROUND_Y, 3, 1);
    if (yum) drawCookie(g, mx + 6, my - 6);
    else drawCookie(g, COOKIE_X, GROUND_Y - 4);
    drawScore(g, score_);
    const char* word = nullptr;
    if (caught) word = "caught!";
    else if (yum) word = "yum!";
    else if (score_ == 0) word = open ? "let go!" : "hold: sneak";
    if (word) {  // on the left, clear of Game Bot
      g.setCursor(2, 0);
      g.print(word);
    }
  }

  // ---------- Fishing (Mode::Fish) ----------
  // Game Bot fishes from a jetty. Wait for the float to go right under, then tap to hook the fish. Hold to
  // reel it in, let go to ease the line: too tight and it snaps, slack for too long and the fish is
  // off. Tapping early only scares the fish. Three get away and it's over; every catch is a point.
  static constexpr uint8_t BAITS = 3;
  static constexpr int16_t WATER_Y = 36, FLOAT_X = 84, ROD_X = 46, ROD_Y = 10;
  static constexpr uint32_t FISH_END_MS = 1500, SLACK_MS = 1600, SCARED_MS = 900;
  enum class HPhase : uint8_t { Wait, Bite, Reel, Landed, Lost };
  HPhase hPhase_ = HPhase::Wait;
  uint32_t hAt_ = 0, hLen_ = 0, nibbleAt_ = 0, scaredAt_ = 0, slackAt_ = 0, tugAt_ = 0;
  uint8_t baits_ = BAITS;
  float tension_ = 0, away_ = 1;  // how tight the line is, and how far off the fish still is (0 to 1)
  const char* fishWord_ = nullptr;

  void fishPhase(HPhase p, uint32_t len, uint32_t now) {
    hPhase_ = p, hAt_ = now, hLen_ = len;
  }
  void fishWait(uint32_t now) {
    fishPhase(HPhase::Wait, random(1800, 5200), now);
    nibbleAt_ = now + random(700, 2600);  // a little bob that isn't a bite
  }
  void fishLost(const char* why, uint32_t now) {
    fishWord_ = why;
    baits_--;
    fishPhase(HPhase::Lost, FISH_END_MS, now);
  }

  void fishStart(uint32_t now) {
    score_ = 0, baits_ = BAITS;
    scaredAt_ = 0, armed_ = false;
    lastStep_ = now, acc_ = 0;
    fishWait(now);
  }

  bool tugging(uint32_t now) const { return now >= tugAt_ && now - tugAt_ < 600; }

  void runFish(bool down, bool pressed, uint32_t now) {
    uint32_t in = now - hAt_;
    switch (hPhase_) {
      case HPhase::Wait:
        if (pressed) {
          scaredAt_ = now;
          fishWait(now);
        } else if (in > hLen_) {
          fishPhase(HPhase::Bite, 1200 - min<int32_t>(score_, 10) * 50, now);
        }
        break;
      case HPhase::Bite:
        if (pressed) {
          tension_ = 0.3f, away_ = 1, slackAt_ = now;
          tugAt_ = now + random(700, 1800);
          fishPhase(HPhase::Reel, 0, now);
        } else if (in > hLen_) {
          fishLost("too slow", now);
        }
        break;
      case HPhase::Reel:
        if (tension_ > 0) slackAt_ = now;
        else if (now - slackAt_ > SLACK_MS) fishLost("got away", now);
        if (now > tugAt_ + 600) tugAt_ = now + random(900, 2400);
        break;
      case HPhase::Landed:
        if (in > hLen_) fishWait(now);
        break;
      case HPhase::Lost:
        if (in > hLen_) {
          if (baits_ == 0) return gameOver(5, score_, now);
          fishWait(now);
        }
        break;
    }
    for (uint8_t n = gameSteps(now); n; n--) {
      const float dt = 0.01f;
      if (hPhase_ != HPhase::Reel) continue;
      if (down) {
        float pull = min(1.1f, 0.45f + score_ * 0.05f);
        tension_ += (tugging(now) ? pull + 0.35f : pull) * dt;
        away_ -= 0.28f * dt;
      } else {
        tension_ = max(0.0f, tension_ - 0.8f * dt);
        away_ = min(1.0f, away_ + 0.04f * dt);
      }
      if (away_ <= 0) {
        score_++;
        fishPhase(HPhase::Landed, FISH_END_MS, now);
      } else if (tension_ >= 1) {
        fishLost("snap!", now);
      }
    }
  }

  // A fish with its nose at (x, y), facing left.
  void drawOneFish(Adafruit_GFX& g, int16_t x, int16_t y, bool flick) {
    g.fillRoundRect(x, y - 4, 14, 9, 4, 1);
    g.fillTriangle(x + 12, y, x + 19, y - (flick ? 5 : 3), x + 19, y + (flick ? 3 : 5), 1);
    g.fillRect(x + 3, y - 2, 2, 2, 0);
    g.drawFastVLine(x + 7, y - 1, 3, 0);
  }

  void drawFishing(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    bool bite = hPhase_ == HPhase::Bite, reel = hPhase_ == HPhase::Reel;
    bool landed = hPhase_ == HPhase::Landed, lost = hPhase_ == HPhase::Lost;
    // The water, rippling, and the jetty.
    for (int16_t x = 34; x < 128; x += 2) g.drawPixel(x, WATER_Y + (int16_t)lroundf(sinf(x * 0.22f + now / 420.0f)), 1);
    g.fillRect(0, WATER_Y - 5, 33, 3, 1);
    g.fillRect(5, WATER_Y - 2, 3, 30, 1);
    g.fillRect(25, WATER_Y - 2, 3, 30, 1);
    // Game Bot on it. It leans back while it reels.
    int16_t nx = reel && down_ ? 4 : 6, ny = WATER_Y - 23;
    if (landed) ny -= (int16_t)(4 * fabsf(sinf(now / 110.0f)));
    g.fillRoundRect(nx, ny, 22, 18, 6, 1);
    for (int16_t ex : {nx + 7, nx + 15}) {
      if (landed) {  // ^ ^
        g.drawLine(ex - 1, ny + 8, ex + 1, ny + 6, 0);
        g.drawLine(ex + 1, ny + 6, ex + 3, ny + 8, 0);
      } else if (lost) {
        g.drawFastHLine(ex - 1, ny + 8, 4, 0);
      } else {
        g.fillRoundRect(ex, ny + (bite ? 4 : 5), 4, bite ? 8 : 6, 1, 0);
      }
    }
    // The rod bends with the pull.
    int16_t rx = ROD_X, ry = ROD_Y;
    if (reel) ry += (int16_t)(8 * tension_), rx += (int16_t)(2 * tension_);
    g.drawLine(nx + 21, ny + 12, rx, ry, 1);
    g.drawLine(nx + 21, ny + 13, rx, ry + 1, 1);
    if (reel) {
      int16_t fx = 52 + (int16_t)(away_ * 52), fy = 46 + (int16_t)(2 * sinf(now / 130.0f));
      if (tugging(now)) fx += (now / 50) % 2 ? 2 : 0;
      g.drawLine(rx, ry, fx, fy, 1);
      drawOneFish(g, fx, fy, (now / 90) % 2);
      // How tight the line is: past the mark is danger, and it flashes.
      g.drawRect(52, 0, 56, 7, 1);
      if (tension_ < 0.75f || (now / 80) % 2) g.fillRect(53, 1, (int16_t)(54 * min(1.0f, tension_)), 5, 1);
      g.drawFastVLine(52 + 42, 0, 9, 1);
    } else if (landed) {
      int16_t hy = 26 + (int16_t)(2 * sinf(now / 90.0f));
      g.drawLine(rx, ry, rx + 10, hy, 1);
      drawOneFish(g, rx + 10, hy, (now / 90) % 2);
    } else if (!lost) {
      int16_t fy = WATER_Y - 2 + (int16_t)lroundf(sinf(now / 420.0f));
      if (bite) fy = WATER_Y + 7 + (now / 60) % 2;
      else if (now >= nibbleAt_ && now - nibbleAt_ < 220) fy += 2;
      g.drawLine(rx, ry, FLOAT_X, fy - 3, 1);
      g.fillCircle(FLOAT_X, fy, 3, 1);
      g.drawFastHLine(FLOAT_X - 3, fy, 7, 0);
      if (bite) {
        for (int16_t r : {6, 11}) g.drawFastHLine(FLOAT_X - r, WATER_Y + (r == 6 ? 1 : -2), 2 * r, 1);
        centredAt(g, "!", FLOAT_X, 12, 2);
      } else {  // a shadow of a fish nosing about below
        int16_t sx = 70 + (int16_t)(26 * sinf(now / 1300.0f));
        g.drawRoundRect(sx, 48, 13, 6, 3, 1);
        g.drawLine(sx + 13, 51, sx + 16, 48, 1);
        g.drawLine(sx + 13, 51, sx + 16, 53, 1);
      }
    } else {
      g.drawLine(rx, ry, rx + 3, ry + 9, 1);  // the bare end of the line
    }
    for (uint8_t i = 0; i < BAITS; i++) {  // tries left
      if (i < baits_) g.fillCircle(3 + i * 8, 3, 2, 1);
      else g.drawCircle(3 + i * 8, 3, 2, 1);
    }
    drawScore(g, score_);
    const char* word = nullptr;
    if (landed) word = "got it!";
    else if (lost) word = fishWord_;
    else if (scaredAt_ && now - scaredAt_ < SCARED_MS) word = "too soon";
    else if (bite) word = "tap!";
    else if (score_ == 0) word = reel ? "hold, ease off" : "wait for it...";
    if (word) centredAt(g, word, 80, 56, 1);
  }

  static void centredAt(Adafruit_GFX& g, const char* s, int16_t cx, int16_t y, uint8_t size) {
    g.setTextSize(size);
    g.setTextColor(1);
    g.setCursor(cx - (int16_t)strlen(s) * 3 * size, y);
    g.print(s);
  }

  // ---------- Moon hop (Mode::Moon) ----------
  // Hold to charge a jump, let go to leap to the next moon: the longer the hold, the further it goes.
  // Landing is a point, right in the middle is two. The moons get smaller. A jump too short to leave
  // the moon does no harm; a miss and Game Bot drifts off into space.
  static constexpr int16_t MOON_X = 20, MOON_TOP = 44, MOON_SIZE = 14;
  static constexpr uint32_t CHARGE_MAX_MS = 1150, CHARGE_GRACE_MS = 120, LEAP_MS = 700, GLIDE_MS = 380;
  enum class MPhase : uint8_t { Stand, Charge, Leap, Glide, Miss };
  MPhase mPhase_ = MPhase::Stand;
  uint32_t mAt_ = 0, chargeFrom_ = 0;
  int16_t moonR_ = 13, nextR_ = 13, nextD_ = 60;  // this moon, the next one, and how far apart they are
  float leapD_ = 0;
  uint16_t moonN_ = 0;  // moons landed on, for the difficulty and how each one looks

  void nextMoon() {
    int16_t r = 13 - min<int16_t>(7, moonN_ / 3);
    nextR_ = random(r, r + 2);
    nextD_ = random(44, 92);
  }

  void moonStart(uint32_t now) {
    score_ = 0, moonN_ = 0;
    moonR_ = 13, leapD_ = 0, armed_ = false;
    perfectAt_ = 0;
    mPhase_ = MPhase::Stand, mAt_ = now;
    nextMoon();
  }

  uint32_t chargeMs() const { return min<uint32_t>(CHARGE_MAX_MS, lastDownAt_ - chargeFrom_); }

  void runMoon(bool down, uint32_t now) {
    if (down) lastDownAt_ = now;
    uint32_t in = now - mAt_;
    switch (mPhase_) {
      case MPhase::Stand:
        if (!down) armed_ = true;
        else if (armed_) mPhase_ = MPhase::Charge, mAt_ = chargeFrom_ = now;
        break;
      case MPhase::Charge:
        // A touch pad that drops out for a moment doesn't set the jump off.
        if (!down && now - lastDownAt_ > CHARGE_GRACE_MS) {
          leapD_ = chargeMs() * 0.1f;
          mPhase_ = MPhase::Leap, mAt_ = now;
        }
        break;
      case MPhase::Leap: {
        if (in < LEAP_MS) break;
        float off = fabsf(leapD_ - nextD_);
        mAt_ = now;
        if (leapD_ <= moonR_ + 1) {  // only a little hop: back where it was
          leapD_ = 0;
          mPhase_ = MPhase::Stand;
        } else if (off <= nextR_ + 1) {
          score_ += off <= 2.5f ? 2 : 1;
          if (off <= 2.5f) perfectAt_ = now;
          moonN_++;
          mPhase_ = MPhase::Glide;
        } else {
          mPhase_ = MPhase::Miss;
        }
        break;
      }
      case MPhase::Glide:  // the view moves along to the moon it landed on
        if (in < GLIDE_MS) break;
        moonR_ = nextR_, leapD_ = 0;
        nextMoon();
        mPhase_ = MPhase::Stand, mAt_ = now;
        break;
      case MPhase::Miss:
        if (in > CRASH_MS) return gameOver(6, score_, now);
        break;
    }
  }

  void drawMoon(Adafruit_GFX& g, int16_t x, int16_t r, uint16_t n) {
    int16_t y = MOON_TOP + r;
    g.fillCircle(x, y, r, 1);
    switch (n % 3) {
      case 0:  // craters
        g.drawCircle(x - r / 3, y - r / 4, 2, 0);
        g.fillCircle(x + r / 3, y + r / 4, 1, 0);
        break;
      case 1:  // stripes
        g.drawFastHLine(x - r, y - r / 3, 2 * r, 0);
        g.drawFastHLine(x - r, y + r / 4, 2 * r, 0);
        break;
      default:  // a ring
        g.drawLine(x - r - 4, y + 3, x + r + 4, y - 3, 0);
        g.drawLine(x - r - 4, y + 4, x + r + 4, y - 2, 1);
        break;
    }
  }

  // How far below MOON_TOP the ground is, `off` pixels from the middle of a moon.
  static int16_t moonDip(float off, int16_t r) {
    float o = min(fabsf(off), (float)r);
    return r - (int16_t)sqrtf(r * r - o * o);
  }

  void drawMoonHop(Adafruit_GFX& g, uint32_t now) {
    using namespace extras_detail;
    uint32_t in = now - mAt_;
    for (uint8_t i = 0; i < 14; i++) {  // stars, a few of them twinkling
      uint32_t h = hash(i + 91);
      if ((now / 400 + i) % 7 == 0) continue;
      g.drawPixel(h % 128, 9 + (h >> 9) % 52, 1);
    }
    float glide = mPhase_ == MPhase::Glide ? min(1.0f, in / (float)GLIDE_MS) : 0;
    int16_t shift = (int16_t)(nextD_ * glide);
    drawMoon(g, MOON_X - shift, moonR_, moonN_ - (mPhase_ == MPhase::Glide ? 1 : 0));
    drawMoon(g, MOON_X + nextD_ - shift, nextR_, moonN_ + (mPhase_ == MPhase::Glide ? 0 : 1));
    // Game Bot: squashes as it charges, stretches in the air, tumbles if it missed.
    float x = MOON_X, y = MOON_TOP;
    int16_t w = MOON_SIZE, h = 12;
    bool air = false;
    switch (mPhase_) {
      case MPhase::Stand: break;
      case MPhase::Charge: {
        int16_t c = (int16_t)(chargeMs() * 5 / CHARGE_MAX_MS);
        h -= c, w += c;
        if (chargeMs() >= CHARGE_MAX_MS) x += (now / 40) % 2 ? 1 : -1;
        break;
      }
      case MPhase::Leap: {
        float p = min(1.0f, in / (float)LEAP_MS);
        x += leapD_ * p;
        y -= 4 * (8 + leapD_ * 0.2f) * p * (1 - p);
        h += 1, air = true;
        break;
      }
      case MPhase::Glide: {
        float off = (leapD_ - nextD_) * (1 - glide);  // and it shuffles to the middle
        x += nextD_ - shift + off;
        y += moonDip(off, nextR_);
        break;
      }
      case MPhase::Miss:
        x += leapD_ + in * 0.012f;
        y += in * in / 26000.0f;
        air = true;
        break;
    }
    int16_t nx = (int16_t)x - w / 2, ny = (int16_t)y - h;
    g.fillRoundRect(nx - 1, ny - 1, w + 2, h + 2, 5, 0);  // a black edge, so it shows against a moon
    g.fillRoundRect(nx, ny, w, h, 4, 1);
    int16_t e1 = nx + w / 2 - 4, e2 = nx + w / 2 + 2, ey = ny + h / 2 - 2;
    for (int16_t ex : {e1, e2}) {
      if (mPhase_ == MPhase::Miss) {
        g.drawLine(ex, ey, ex + 2, ey + 2, 0);
        g.drawLine(ex + 2, ey, ex, ey + 2, 0);
      } else if (air) {
        g.drawLine(ex, ey + 2, ex + 1, ey, 0);
        g.drawLine(ex + 1, ey, ex + 2, ey + 2, 0);
      } else {
        g.fillRect(ex, ey, 2, 4, 0);
      }
    }
    if (mPhase_ == MPhase::Charge) {  // the power, filling up
      g.drawRect(1, 20, 40, 5, 1);
      g.fillRect(2, 21, (int16_t)(chargeMs() * 38 / CHARGE_MAX_MS), 3, 1);
    }
    drawScore(g, score_);
    if (mPhase_ == MPhase::Miss) {
      if (in > 350) centred(g, "oops!", 0, 1);
    } else if (perfectAt_ && now - perfectAt_ < 800) {
      centred(g, "perfect! +2", 0, 1);
    } else if (score_ == 0) {
      centred(g, "hold, let go", 0, 1);
    }
  }

  // ---------- results ----------
  uint8_t lastGame_ = 0;
  static constexpr const char* GAME_UNITS[Memory::GAMES] = {"jumps", "layers", "walls", "points", "cookies", "fish", "points"};

  // After a game: "play again" or "exit". Tap switches between them, hold picks one (as in the
  // games menu). Touches in the first moment are ignored, so a last frantic tap doesn't pick
  // anything, and left alone it goes back to the eyes.
  static constexpr uint32_t RESULT_IGNORE_MS = 900, RESULT_IDLE_MS = 15000, PICK_HOLD_MS = 600;
  uint8_t choice_ = 0;  // 0 play again, 1 exit
  uint32_t pickFrom_ = 0, resultTouchAt_ = 0;

  void gameOver(uint8_t game, uint16_t value, uint32_t now) {
    lastGame_ = game;
    resultValue_ = value;
    newBest_ = value > mem.best[game];
    if (newBest_) mem.setBest(game, value);
    choice_ = 0, pickFrom_ = 0, resultTouchAt_ = now;
    start(Mode::Result, now);
  }

  void runResult(bool down, bool pressed, bool released, uint32_t now, uint32_t t) {
    if (t < RESULT_IGNORE_MS) return;
    if (pressed) pickFrom_ = now, resultTouchAt_ = now;
    if (down && pickFrom_ && now - pickFrom_ > PICK_HOLD_MS) {
      pickFrom_ = 0;
      if (choice_ == 0) {
        start(GAME_MODES[lastGame_], now);
      } else {
        finish(newBest_ ? Mood::Love : Mood::Happy, 2500);
      }
      return;
    }
    if (released && pickFrom_) {
      pickFrom_ = 0;
      choice_ ^= 1;
      resultTouchAt_ = now;
    }
    if (!down && now - resultTouchAt_ > RESULT_IDLE_MS) finish(newBest_ ? Mood::Love : Mood::Happy, 2500);
  }

  void drawButton(Adafruit_GFX& g, int16_t x, int16_t w, const char* label, bool on) {
    const int16_t y = 40, h = 13;
    if (on) g.fillRoundRect(x, y, w, h, 3, 1);
    else g.drawRoundRect(x, y, w, h, 3, 1);
    g.setTextSize(1);
    g.setTextColor(on ? 0 : 1);
    g.setCursor(x + (w - (int16_t)strlen(label) * 6) / 2, y + 3);
    g.print(label);
    g.setTextColor(1);
  }

  void drawResult(Adafruit_GFX& g, uint32_t now, uint32_t t) {
    using namespace extras_detail;
    static char line[24];
    snprintf(line, sizeof(line), "%u %s", resultValue_, GAME_UNITS[lastGame_]);
    centred(g, "game over", 0, 1);
    centred(g, line, 11, 2);
    if (newBest_) {
      if ((now / 350) % 2) centred(g, "NEW BEST!", 29, 1);
      heart(g, 30, 32, 1);
      heart(g, 98, 32, 1);
    } else {
      snprintf(line, sizeof(line), "best: %u", mem.best[lastGame_]);
      centred(g, line, 29, 1);
    }
    if (t < RESULT_IGNORE_MS) return;
    drawButton(g, 4, 70, "play again", choice_ == 0);
    drawButton(g, 80, 44, "exit", choice_ == 1);
    if (pickFrom_ && now - pickFrom_ > 100) {  // hold bar fills up
      int16_t w = (int16_t)min<uint32_t>(100, (now - pickFrom_) * 100 / PICK_HOLD_MS);
      g.drawRect(13, 56, 102, 7, 1);
      g.fillRect(14, 57, w, 5, 1);
    } else {
      centred(g, "tap:switch hold:pick", 56, 1);
    }
  }
};
