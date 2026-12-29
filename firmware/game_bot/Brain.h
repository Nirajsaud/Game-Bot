// Brain.h - decides how Game Bot feels and where it looks.
// Twin of preview/eyes.js (class Brain): change one, change the other.
#pragma once
#include <Arduino.h>
#include <initializer_list>
#include "Eyes.h"
#include "Words.h"

class Brain {
 public:
  // Left alone it gets sleepy, then falls asleep, then switches itself off. Times are in ms
  // since anyone last played with it.
  Brain(Eyes& eyes, uint32_t sleepyAfterMs, uint32_t sleepAfterMs, uint32_t offAfterMs)
      : eyes_(eyes), sleepyAfter_(sleepyAfterMs), sleepAfter_(sleepAfterMs), offAfter_(offAfterMs) {}

  Mood mood() const { return mood_; }

  // Switched on or woken: it surfaces from sleep, blinks itself awake slowly, pops its eyes open
  // with a stretch, checks left and right, then says a happy "hi". A pet during this is held
  // until it's done, so the routine always plays out.
  void begin(uint32_t now) {
    lastActive_ = now;
    nextGlance_ = now + 5000;
    nextBlink_ = now + WAKE_SLEEP_MS + 450;  // one slow, heavy blink while still drowsy
    nextQuirk_ = now + random(12000, 25000);
    eyes_.wakeUp();
    stretchAt_ = now + WAKE_SLEEP_MS + WAKE_DROWSY_MS;
    introUntil_ = stretchAt_ + 350 + 380 + 380;
    play({L(Mood::Asleep, WAKE_SLEEP_MS, 0, 0), L(Mood::Sleepy, WAKE_DROWSY_MS, 0, 2),
          L(Mood::Surprised, 350, 0, -4), L(Mood::Curious, 380, -14, -1), L(Mood::Curious, 380, 14, -1),
          L(Mood::Happy, 1200, 0, -2)});
  }

  // True once it has finished switching off, and the device can power down.
  bool isOff(uint32_t now) const { return offAt_ != 0 && now - offAt_ >= OFF_ANIM_MS; }

  // Show a mood for a while, as if someone just played with it (serial commands, preview buttons).
  void react(Mood m, uint32_t now, uint16_t ms = 3500) {
    poke(now);
    wakeUntil_ = 0;
    play({S(m, ms)});
  }

  // A scene (note, game) took over the screen: a touch in progress ends quietly, with no reaction,
  // so the eyes come back in the mood the scene asked for.
  void cancelTouch() {
    touching_ = false;
    eyes_.heartCount = 0;
  }

  void touch(bool down, uint32_t now) {
    if (down == touching_) return;
    touching_ = down;
    if (now < introUntil_) {  // still waking up: let it finish, then the pet counts from there
      poke(now);
      touchStart_ = introUntil_;
      eyes_.heartCount = 0;
      missedYou_ = burst_ = false;
      return;
    }
    bool asleep = mood_ == Mood::Asleep;
    uint32_t idleBefore = now - lastActive_;
    poke(now);
    if (down) {
      touchStart_ = now;
      scriptLen_ = 0;
      stepUntil_ = 0;
      eyes_.heartCount = 0;
      missedYou_ = !asleep && idleBefore > LONELY_AFTER_MS;
      burst_ = false;
      eyes_.act(Act::None, now);  // a sneeze or yawn stops at a touch
      if (asleep) wake(now);
      else eyes_.squish();
      return;
    }
    uint32_t held = now - touchStart_;
    uint16_t hearts = eyes_.heartCount;
    eyes_.heartCount = 0;
    if (hearts) eyes_.splash(now, hearts);  // all the hearts burst across the screen
    if (!hearts && !grumpy_ && random(LOVE_YOU_ODDS) == 0) {  // once in a long while
      loveYou(now);
      missedYou_ = false;
      return;
    }
    if (grumpy_) {  // woken up and not happy about it... for a moment
      grumpy_ = false;
      int8_t side = random(2) ? 12 : -12;
      play({L(Mood::Angry, 1100, side, 3), S(Mood::Sleepy, 1000), L(Mood::Happy, 1500, 0, -2)});
    } else if (held > MELT_AFTER_MS) {  // a long cuddle: it melts
      play({S(Mood::Love, 2600), S(Mood::Sleepy, 1600), S(Mood::Happy, 1600)});
      blushUntil_ = now + 5000;
    } else if (missedYou_) {  // back after leaving it alone
      play({L(Mood::Surprised, 350, 0, -5), L(Mood::Happy, 1500, 0, -3), S(Mood::Love, 1600), S(Mood::Happy, 1200)});
      blushUntil_ = now + 4500;
    } else if (mood_ == Mood::Love) {
      play({S(Mood::Love, 2500), S(Mood::Happy, 1500)});
    } else if (random(4) == 0) {  // sometimes a shy, giggly little smile
      play({L(Mood::Happy, 1800, 0, 3)});
      blushUntil_ = now + 1800;
      giggleUntil_ = now + 1200;
    } else if (random(5) == 0) {  // now and then it says something sweet
      play({L(Mood::Happy, 2600, 0, 6)});
      saySomething(now, 2600);
      blushUntil_ = now + 2600;
    } else {
      play({S(Mood::Happy, 1800)});
    }
    missedYou_ = false;
  }

  // How fond it is of you, 0..1: grows with petting and slowly fades without it.
  float affection() const { return affection_; }
  void setAffection(float a) { affection_ = a < 0 ? 0 : (a > 1 ? 1 : a); }

  // How hungry it is, from the battery: 0 fine, 1 hungry, 2 starving.
  void setHunger(uint8_t h) { hunger_ = h; }

  // The charger was just plugged in: dinner!
  void eat(uint32_t now) {
    poke(now);
    play({L(Mood::Surprised, 400, 0, -4), S(Mood::Happy, 2600), S(Mood::Love, 1600), S(Mood::Happy, 1200)});
    eyes_.say("nom nom nom...", now, 3000);
    giggleUntil_ = now + 3000;
    blushUntil_ = now + 5800;
  }

  // The battery is down to about 10%: it says so, just before it switches itself off. `again`: it
  // was woken while still that empty.
  void empty(uint32_t now, bool again) {
    poke(now);
    play({S(Mood::Sad, 1500), S(Mood::Sleepy, 3000)});
    eyes_.say(again ? "please charge me" : "too hungry... zzz", now, 3500);
  }

  // The battery is about 80% full: asks to be unplugged.
  void full(uint32_t now) {
    poke(now);
    play({S(Mood::Happy, 3000)});
    eyes_.say("I'm full! unplug me", now, 3000);
  }

  // The rare "I <3 U".
  void loveYou(uint32_t now) {
    poke(now);
    eyes_.showLoveYou(now, 3600);
    play({S(Mood::Love, 3600), S(Mood::Happy, 1500)});
    blushUntil_ = now + 5100;
  }

  // The button was pressed while it's already on.
  void press(uint32_t now) {
    bool asleep = mood_ == Mood::Asleep;
    poke(now);
    if (asleep) {
      wake(now);
    } else {
      eyes_.blink(now, 150);
      play({S(Mood::Surprised, 300)});
    }
  }

  void tick(uint32_t now) {
    float dt = lastTick_ ? (now - lastTick_) / 1000.0f : 0;
    if (dt > 0.2f) dt = 0.2f;
    lastTick_ = now;
    if (touching_) affection_ += dt / 10;    // about ten seconds of petting fills it up
    else affection_ -= dt / 400;             // and it fades over several minutes alone
    affection_ = affection_ < 0 ? 0 : (affection_ > 1 ? 1 : affection_);
    // Holding it once the eyes are hearts: hearts pile up, counted under the eyes. At 20 (one
    // beat after it shows 20) they burst across the screen on their own, and it just glows.
    if (stretchAt_ && now >= stretchAt_) {
      eyes_.stretchUp();
      stretchAt_ = 0;
    }
    bool held = touching_ && now >= introUntil_;
    if (held && !grumpy_ && !burst_ && now - touchStart_ > LOVE_AFTER_MS) {
      uint16_t n = 1 + (now - touchStart_ - LOVE_AFTER_MS) / HEART_EVERY_MS;
      if (n > MAX_HEARTS) {
        burst_ = true;
        eyes_.heartCount = 0;
        eyes_.splash(now, MAX_HEARTS);
        eyes_.squish();
      } else {
        eyes_.heartCount = n;
      }
    }
    Mood m;
    bool look = false, canBlink = true;
    float lx = 0, ly = 0;
    if (now < wakeUntil_) {
      m = Mood::Surprised;
      look = true, ly = -3;
      canBlink = false;
    } else if (held) {
      m = grumpy_ ? Mood::Sleepy : (now - touchStart_ > LOVE_AFTER_MS ? Mood::Love : Mood::Happy);
      look = true, ly = -2;
      canBlink = false;
    } else {
      if (now >= stepUntil_ && scriptLen_) {
        step_ = script_[0];
        for (uint8_t i = 1; i < scriptLen_; i++) script_[i - 1] = script_[i];
        scriptLen_--;
        stepUntil_ = now + step_.ms;
      }
      if (now < stepUntil_) {
        m = step_.mood;
        look = step_.look, lx = step_.lx, ly = step_.ly;
      } else {
        m = idleMood(now);
        if (m == Mood::Asleep && mood_ == Mood::Sleepy) eyes_.say("night night \x03", now, 2600);
        if (m == Mood::Neutral && now >= nextQuirk_) quirk(now, now - lastActive_ > LONELY_AFTER_MS);
        if (m == Mood::Asleep && !offAt_ && now - lastActive_ > offAfter_) {
          offAt_ = now;  // fully asleep: time to switch off
          eyes_.setPower(false);
        }
      }
    }
    mood_ = m;
    eyes_.setMood(m);
    eyes_.tiltTarget = m == Mood::Curious ? curiousSide_ : 0;
    eyes_.dreamy = affection_ > 0.7f;
    eyes_.jiggleTarget = (held && m == Mood::Happy) || now < giggleUntil_ ? 1 : 0;
    if (held && !grumpy_ && now - touchStart_ > 700) eyes_.blushTarget = 1;
    else if (now < blushUntil_) eyes_.blushTarget = 1;
    else if (m == Mood::Happy && affection_ > 0.6f) eyes_.blushTarget = 0.67f;
    else eyes_.blushTarget = 0;

    bool still = m == Mood::Asleep || m == Mood::Love || m == Mood::Dizzy;
    if (look) eyes_.lookAt(lx, ly);
    else if (still) eyes_.lookAt(0, 0);
    else if (now >= nextGlance_) glance(now, m == Mood::Sleepy);

    if (canBlink && m != Mood::Asleep && m != Mood::Love) {
      if (now >= nextBlink_) {
        bool slow = m == Mood::Sleepy;
        eyes_.blink(now, slow ? 420 : 170);
        secondBlinkAt_ = !slow && random(5) == 0 ? now + 240 : 0;
        nextBlink_ = now + (slow ? random(3500, 7000) : random(2200, 5500));
      } else if (secondBlinkAt_ && now >= secondBlinkAt_) {
        eyes_.blink(now, 150);
        secondBlinkAt_ = 0;
      }
    }
  }

 private:
  static const uint32_t LOVE_AFTER_MS = 2000;  // keep petting this long and the eyes turn to hearts
  static const uint32_t OFF_ANIM_MS = 900;     // how long the eyes take to fade away when it switches off
  static const uint32_t HEART_EVERY_MS = 200;  // while held in love, one more heart this often
  static const uint16_t MAX_HEARTS = 20;       // then they burst
  static const uint16_t LOVE_YOU_ODDS = 200;   // about one pet in this many gets an "I <3 U"
  static const uint16_t WAKE_SLEEP_MS = 800;    // wake-up: still asleep as the screen fades in
  static const uint16_t WAKE_DROWSY_MS = 1100;  // then drowsy, half-open, before the eyes pop open
  uint32_t stretchAt_ = 0, introUntil_ = 0;
  uint8_t hunger_ = 0;
  static const uint32_t MELT_AFTER_MS = 6000;  // a cuddle this long and it melts (a TTP223 lets go of a still finger after ~7 s)
  static const uint32_t LONELY_AFTER_MS = 30000;  // left alone this long, it starts to miss you
  bool grumpy_ = false, missedYou_ = false, burst_ = false;
  float affection_ = 0.3f;
  uint32_t lastTick_ = 0, blushUntil_ = 0, giggleUntil_ = 0;

  struct Step {
    Mood mood;
    uint16_t ms;
    bool look;
    int8_t lx, ly;
  };
  static Step S(Mood m, uint16_t ms) { return {m, ms, false, 0, 0}; }
  static Step L(Mood m, uint16_t ms, int8_t lx, int8_t ly) { return {m, ms, true, lx, ly}; }

  Eyes& eyes_;
  uint32_t sleepyAfter_, sleepAfter_, offAfter_;
  Mood mood_ = Mood::Neutral;
  bool touching_ = false;
  uint32_t touchStart_ = 0;
  uint32_t lastActive_ = 0;  // last time anyone petted or pressed it
  uint32_t wakeUntil_ = 0;
  uint32_t offAt_ = 0;  // when it started switching off, or 0
  Step script_[6];
  uint8_t scriptLen_ = 0;
  Step step_ = {Mood::Neutral, 0, false, 0, 0};
  uint32_t stepUntil_ = 0;
  uint32_t nextGlance_ = 0, nextBlink_ = 0, secondBlinkAt_ = 0, nextQuirk_ = 0;
  float curiousSide_ = 1;

  uint8_t lastSaying_ = 255;

  // One of the sayings in Words.h, never the same twice in a row.
  void saySomething(uint32_t now, uint16_t ms) {
    uint8_t i = random(SAYING_COUNT);
    if (i == lastSaying_ && SAYING_COUNT > 1) i = (i + 1) % SAYING_COUNT;
    lastSaying_ = i;
    eyes_.bubble(SAYINGS[i], now, ms);
  }

  // A habit: the eyes do it, while the Brain holds still and looks ahead.
  void doHabit(Act a, uint32_t now) {
    eyes_.act(a, now);
    if (a == Act::Shake) play({L(Mood::Neutral, Eyes::actMs(a), 0, 0), S(Mood::Happy, 900)});
    else play({L(Mood::Neutral, Eyes::actMs(a), 0, 0)});
  }

 public:
  // For the serial monitor: 1 sneeze, 2 yawn, 3 hiccups, 4 shake, 5 a saying.
  void habit(uint8_t n, uint32_t now) {
    poke(now);
    if (n >= 1 && n <= 4) doHabit((Act)n, now);
    else {
      play({L(Mood::Happy, 2600, 0, 6)});
      saySomething(now, 2600);
    }
  }

 private:
  static float randFloat(float lo, float hi) { return lo + (hi - lo) * (random(10001) / 10000.0f); }

  void play(std::initializer_list<Step> steps) {
    scriptLen_ = 0;
    for (const Step& s : steps) {
      if (scriptLen_ < 6) script_[scriptLen_++] = s;
    }
    stepUntil_ = 0;
  }

  // Anything someone does to it keeps it awake, stops it switching off, and puts off its next quirk.
  void poke(uint32_t now) {
    lastActive_ = now;
    nextQuirk_ = now + random(15000, 35000);
    if (offAt_) {
      offAt_ = 0;
      eyes_.setPower(true);
    }
  }

  void wake(uint32_t now) {
    wakeUntil_ = now + 650;  // startled awake
    grumpy_ = random(3) == 0;  // now and then it wakes up grumpy
    scriptLen_ = 0;
    stepUntil_ = 0;
    poke(now);
  }

  Mood idleMood(uint32_t now) const {
    uint32_t idle = now - lastActive_;
    if (idle > sleepAfter_) return Mood::Asleep;
    if (idle > sleepyAfter_) return Mood::Sleepy;
    return Mood::Neutral;
  }

  void glance(uint32_t now, bool sleepy) {
    if (random(5) < 2) {
      eyes_.lookAt(0, 0);
    } else {
      float reach = sleepy ? 0.45f : 1;
      float x = (random(2) ? -1 : 1) * randFloat(8, 18) * reach;
      eyes_.lookAt(x, randFloat(-8, 7) * reach);
    }
    nextGlance_ = now + (sleepy ? random(2500, 6000) : random(1000, 3800));
  }

  // Every so often, when nobody's playing with it, it does something on its own.
  // What it gets up to depends on how it feels: missing you, fond of you, or just itself.
  void quirk(uint32_t now, bool lonely) {
    curiousSide_ = random(2) ? -1 : 1;
    int8_t side = (int8_t)curiousSide_;
    if (hunger_ && random(hunger_ > 1 ? 1 : 2) == 0) {  // the battery is getting low
      play({L(Mood::Sad, 2600, 0, 6), S(Mood::Sleepy, 1200)});
      eyes_.say(hunger_ > 1 ? "feed me... charge me" : "I'm hungry...", now, 3400);
      nextQuirk_ = now + (hunger_ > 1 ? random(6000, 10000) : random(10000, 20000));
      return;
    }
    if (lonely) {
      switch (random(3)) {
        case 0:  // looks around for you, then gives up
          play({L(Mood::Neutral, 600, -18, 0), L(Mood::Neutral, 600, 18, 0), L(Mood::Sad, 2600, 0, 5)});
          break;
        case 1:  // a sigh
          play({L(Mood::Sad, 2800, 6 * side, 6)});
          break;
        default:  // puppy eyes, looking up at you
          play({L(Mood::Sad, 2200, 0, -6), S(Mood::Neutral, 400)});
          break;
      }
      nextQuirk_ = now + random(7000, 12000);
      return;
    }
    // Fond of you: more smiles and love; not so much: more grumbles.
    // 10-13 are habits (sneeze, yawn, hiccups, shake), 14 a saying.
    static const uint8_t FOND[] = {3, 3, 7, 9, 9, 1, 0, 4, 14, 14, 14, 10, 11, 12, 13};
    static const uint8_t PLAIN[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14};
    static const uint8_t COOL[] = {0, 1, 2, 4, 5, 6, 8, 8, 10, 11, 11, 13};
    uint8_t pick;
    if (affection_ > 0.6f) pick = FOND[random(sizeof(FOND))];
    else if (affection_ < 0.25f) pick = COOL[random(sizeof(COOL))];
    else pick = PLAIN[random(sizeof(PLAIN))];
    switch (pick) {
      case 0:  // look around
        play({L(Mood::Neutral, 450, -18, 0), L(Mood::Neutral, 500, 18, 0), L(Mood::Neutral, 300, 0, 0)});
        break;
      case 1:
        play({L(Mood::Curious, 1800, 14 * side, -3)});
        break;
      case 2:  // notices something
        play({L(Mood::Surprised, 400, 10 * side, -6), L(Mood::Neutral, 900, 10 * side, -6)});
        break;
      case 3:  // a happy little smile
        play({L(Mood::Happy, 1600, 0, -2)});
        if (affection_ > 0.6f) blushUntil_ = now + 1600;
        break;
      case 4:  // drowsy
        play({S(Mood::Sleepy, 1500), S(Mood::Neutral, 300)});
        break;
      case 5:  // something spooks it, it hides, then laughs it off
        play({L(Mood::Surprised, 300, 16 * side, -4), L(Mood::Scared, 1500, -12 * side, 3), S(Mood::Neutral, 300),
              S(Mood::Happy, 1000)});
        break;
      case 6:  // chases a fly until it's dizzy
        play({L(Mood::Curious, 500, 16, -6), L(Mood::Curious, 450, -16, -6), L(Mood::Neutral, 350, 16, 5),
              L(Mood::Neutral, 350, -16, 5), S(Mood::Dizzy, 1500), S(Mood::Happy, 900)});
        break;
      case 7:  // a little dance
        play({L(Mood::Happy, 450, -10, 0), L(Mood::Happy, 450, 10, 0), L(Mood::Happy, 450, -10, 0),
              L(Mood::Happy, 450, 10, 0), L(Mood::Happy, 400, 0, -2)});
        break;
      case 8:  // hmph
        play({L(Mood::Angry, 1100, 12 * side, 2), S(Mood::Neutral, 300)});
        break;
      case 10:
      case 11:
      case 12:
      case 13:
        doHabit((Act)(pick - 9), now);
        break;
      case 14:
        play({L(Mood::Happy, 2800, 0, 6)});
        saySomething(now, 2800);
        if (affection_ > 0.6f) blushUntil_ = now + 2800;
        break;
      default:  // looks at you and melts a little
        play({L(Mood::Neutral, 700, 0, 0), S(Mood::Love, 1500), S(Mood::Happy, 800)});
        blushUntil_ = now + 3000;
        break;
    }
    nextQuirk_ = now + random(12000, 28000);
  }
};
