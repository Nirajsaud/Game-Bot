// Eyes.h - EMO-style animated eyes for a 128x64 monochrome OLED.
// Twin of preview/eyes.js (class Eyes): change one, change the other.
#pragma once
#include <Adafruit_GFX.h>
#include <math.h>
#include <string.h>
#include <initializer_list>

enum class Mood : uint8_t { Neutral, Happy, Sad, Angry, Surprised, Sleepy, Asleep, Love, Curious, Dizzy, Scared };
// Little habits it has when left alone (Brain picks them): a sneeze, a yawn, hiccups, a wet-puppy shake.
enum class Act : uint8_t { None, Sneeze, Yawn, Hiccup, Shake };

namespace eyes_detail {

// Target shape for each mood. Lids are fractions of the eye's height.
struct Shape { float w, h, r, lidIn, lidOut, lidTop, lidBot, moodY, heart, bob, breath, swirl, tremble; };
const Shape SHAPES[] = {
  //  w   h   r  lidIn lidOut lidTop lidBot moodY heart bob breath swirl tremble
  {36, 40, 10, 0,    0,    0,    0,     0,   0,   0,  0,  0, 0},  // neutral
  {38, 40, 12, 0,    0,    0,    0.72f, -2,  0,   1,  0,  0, 0},  // happy
  {34, 36, 10, 0,    0.45f, 0,   0,     5,   0,   0,  0,  0, 0},  // sad
  {36, 38,  8, 0.5f, 0,    0,    0,     2,   0,   0,  0,  0, 0},  // angry
  {40, 46, 16, 0,    0,    0,    0,    -3,   0,   0,  0,  0, 0},  // surprised
  {36, 40, 10, 0,    0.15f, 0.5f, 0,    4,   0,   0,  0,  0, 0},  // sleepy
  {34,  3,  1, 0,    0,    0,    0,     8,   0,   0,  1,  0, 0},  // asleep
  {36, 40, 10, 0,    0,    0,    0,     0,   1,   0,  0,  0, 0},  // love
  {36, 40, 10, 0,    0,    0,    0,     0,   0,   0,  0,  0, 0},  // curious (the tilt comes from Brain)
  {32, 32, 16, 0,    0,    0,    0,     0,   0,   0,  0,  1, 0},  // dizzy
  {32, 42, 12, 0,    0.2f, 0,    0,    -2,   0,   0,  0,  0, 1},  // scared
};

const int16_t EYE_CX[2] = {39, 89};
const int16_t EYE_CY = 32;
const uint32_t STEP_MS = 10;     // physics runs in fixed steps so it feels the same at any frame rate
const uint32_t Z_LIFE_MS = 2400;
const uint32_t WAVE_MS = 16000;  // every wobble below repeats a whole number of times in 16 s
const float TAU_F = 6.28318531f;
const float HEART_TIP = 2.2f;    // how far below the lobes the heart's point sits, in lobe radii

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int16_t rnd(float v) { return (int16_t)lroundf(v); }
inline float approach(float cur, float target, float dt, float rate) {
  return cur + (target - cur) * (1.0f - expf(-rate * dt));
}

struct Spring {
  float x, v, t;
  explicit Spring(float start) : x(start), v(0), t(start) {}
  void step(float dt, float k, float d) {
    v += ((t - x) * k - v * d) * dt;
    x += v * dt;
  }
};

}  // namespace eyes_detail

class Eyes {
 public:
  float tiltTarget = 0;    // -1..1, which eye grows when curious
  float jiggleTarget = 0;  // 0..1, the giggle while being petted
  float blushTarget = 0;   // 0..1, rosy cheeks (Brain sets it during petting, and when it is very fond of you)
  uint16_t heartCount = 0;  // hearts given while holding it, shown under the eyes (Brain counts them)
  bool dreamy = false;      // asleep and very fond of you: little hearts float up instead of z's

  // A few words under the eyes for a while ("I'm hungry...", "yum!").
  void say(const char* text, uint32_t now, uint16_t ms) {
    caption_ = text;
    captionUntil_ = now + ms;
  }

  // A few words in a speech bubble at the top ("pat me?"). Keep it under 20 characters.
  void bubble(const char* text, uint32_t now, uint16_t ms) {
    bubble_ = text;
    bubbleAt_ = now;
    bubbleUntil_ = now + ms;
  }

  // One of its little habits. Act::None stops one in progress (it was touched).
  void act(Act a, uint32_t now) {
    act_ = a;
    actAt_ = now;
  }
  static uint16_t actMs(Act a) {
    switch (a) {
      case Act::Sneeze: return 1700;
      case Act::Yawn: return 2600;
      case Act::Hiccup: return 3200;
      case Act::Shake: return 1500;
      default: return 0;
    }
  }

  // The rare one: the eyes spell "I <3 U" for a moment.
  void showLoveYou(uint32_t now, uint16_t ms) { loveYouUntil_ = now + ms; }

  // Let go: every heart collected bursts out across the screen.
  void splash(uint32_t now, uint16_t hearts) {
    splashAt_ = now;
    splashCount_ = hearts;
  }

  Eyes() : w_(36), h_(40), r_(10), lookX_(0), lookY_(0), heart_(0) {
    // Where the heart's straight sides meet its round lobes, as a unit vector from a lobe's centre.
    float ang = atan2f(eyes_detail::HEART_TIP, 1) + acosf(1 / hypotf(1, eyes_detail::HEART_TIP));
    heartTx_ = cosf(ang);
    heartTy_ = sinf(ang);
  }

  Mood mood() const { return mood_; }

  void setMood(Mood m) {
    if (m == mood_) return;
    mood_ = m;
    const eyes_detail::Shape& s = eyes_detail::SHAPES[(uint8_t)m];
    w_.t = s.w;
    h_.t = s.h;
    r_.t = s.r;
    heart_.t = s.heart;
  }

  void lookAt(float x, float y) {
    lookX_.t = x;
    lookY_.t = y;
  }

  // Waking up: the eyes start as nothing and fade in shut, ready for Brain's wake-up routine.
  void wakeUp() {
    h_.x = 2;
    h_.v = 0;
    power_ = 0;
    powerTarget_ = 1;
  }

  // A big wake-up stretch: the eyes pull tall and thin, then spring back.
  void stretchUp() {
    h_.v += 300;
    w_.v -= 170;
  }

  // Switching off, the eyes shrink away to nothing (and come back if it's woken in time).
  void setPower(bool on) { powerTarget_ = on ? 1 : 0; }

  void blink(uint32_t now, uint16_t ms) {
    if (now - blinkStart_ < blinkMs_) return;
    blinkStart_ = now;
    blinkMs_ = ms;
  }

  // A pat on the head: squash down and spread out, then spring back.
  void squish() {
    h_.v -= 260;
    w_.v += 160;
  }

  void update(uint32_t now) {
    using namespace eyes_detail;
    if (!started_) {
      last_ = now;
      started_ = true;
    }
    uint32_t elapsed = now - last_;
    acc_ += elapsed > 100 ? 100 : elapsed;
    last_ = now;
    const Shape& s = SHAPES[(uint8_t)mood_];
    const float dt = STEP_MS / 1000.0f;
    for (; acc_ >= STEP_MS; acc_ -= STEP_MS) {
      w_.step(dt, 320, 22);
      h_.step(dt, 320, 22);
      r_.step(dt, 320, 22);
      lookX_.step(dt, 200, 20);
      lookY_.step(dt, 200, 20);
      heart_.step(dt, 260, 14);
      lidIn_ = approach(lidIn_, s.lidIn, dt, 14);
      lidOut_ = approach(lidOut_, s.lidOut, dt, 14);
      lidTop_ = approach(lidTop_, s.lidTop, dt, 10);
      lidBot_ = approach(lidBot_, s.lidBot, dt, 16);
      moodY_ = approach(moodY_, s.moodY, dt, 8);
      bob_ = approach(bob_, s.bob, dt, 6);
      breath_ = approach(breath_, s.breath, dt, 4);
      tilt_ = approach(tilt_, tiltTarget, dt, 8);
      jiggle_ = approach(jiggle_, jiggleTarget, dt, 12);
      swirl_ = approach(swirl_, s.swirl, dt, 5);
      tremble_ = approach(tremble_, s.tremble, dt, 10);
      power_ = approach(power_, powerTarget_, dt, 6);
      float wantBlush = blushTarget > 0 ? blushTarget : (mood_ == Mood::Love ? 1.0f : 0.0f);
      blush_ = approach(blush_, wantBlush, dt, 4);
      sad_ = approach(sad_, mood_ == Mood::Sad ? 1.0f : 0.0f, dt, 3);
    }
    if (mood_ == Mood::Asleep) {
      if (!asleepSince_) asleepSince_ = now;
    } else {
      asleepSince_ = 0;
    }
    if (act_ != Act::None && now - actAt_ >= actMs(act_)) act_ = Act::None;
    // Little z's drift up while asleep.
    if (mood_ == Mood::Asleep && now - lastZ_ > 1400 && zCount_ < 3) {
      zBorn_[zCount_++] = now;
      lastZ_ = now;
    }
    while (zCount_ && now - zBorn_[0] > Z_LIFE_MS) {
      for (uint8_t i = 1; i < zCount_; i++) zBorn_[i - 1] = zBorn_[i];
      zCount_--;
    }
  }

  void draw(Adafruit_GFX& g, uint32_t now) {
    using namespace eyes_detail;
    g.fillScreen(0);
    if (now < loveYouUntil_) {
      drawLoveYou(g, now);
      return;
    }
    float t = (now % WAVE_MS) / 1000.0f;
    float blink = blinkAmount(now);
    float shrink = clampf(1 - heart_.x, 0, 1);
    float stretch = fabsf(lookX_.v) * 0.02f;
    if (stretch > 5) stretch = 5;
    float bobY = bob_ * 1.5f * sinf(t * TAU_F) + jiggle_ * 2 * sinf(t * TAU_F * 7);
    float breathW = breath_ * 2 * sinf(t * TAU_F / 3.2f);
    float nx = clampf(lookX_.x / 20, -1, 1);
    float heart = heart_.x > 0.05f ? heart_.x * heartbeat(now) : 0;
    float trembleX = tremble_ * 1.2f * sinf(t * TAU_F * 13);
    float aDx = 0, aDy = 0, aW = 1, aH = 1;  // what a habit (sneeze, yawn...) does to the eyes
    actPose(now, aDx, aDy, aW, aH);
    for (uint8_t i = 0; i < 2; i++) {
      float side = i == 0 ? -1 : 1;
      // The eye nearer the look direction grows a little, as if it's closer to you.
      float persp = 1 + 0.1f * nx * side;
      // Dizzy: the eyes roll around in circles, half a turn apart.
      float roll = t * TAU_F * 1.25f + (i == 0 ? 0 : TAU_F / 2);
      float w = (w_.x + stretch + breathW) * (1 + 0.06f * blink) * shrink * power_;
      float h = (h_.x - stretch * 0.6f) * persp * (1 + 0.15f * tilt_ * side) * (1 - blink);
      w *= aW;
      h *= aH;
      if (h < 2) h = 2;
      h *= shrink;
      float cx = EYE_CX[i] + lookX_.x + trembleX + swirl_ * 7 * cosf(roll) + aDx;
      float cy = EYE_CY + lookY_.x + moodY_ + bobY + swirl_ * 5 * sinf(roll) + aDy;
      drawEye(g, cx, cy, w, h, side);
      if (heart > 0) drawHeart(g, cx, cy, heart);
      if (power_ > 0.8f) drawFeelings(g, now, cx, cy, w, side);
    }
    drawActExtras(g, now);
    bool dreaming = false;
    if (powerTarget_ > 0) dreaming = drawSleep(g, now);
    if (powerTarget_ > 0 && !dreaming) drawZs(g, now);
    drawHeartCount(g, now);
    drawSplash(g, now);
    drawCaption(g, now);
    drawBubble(g, now);
  }

 private:
  eyes_detail::Spring w_, h_, r_, lookX_, lookY_, heart_;
  float lidIn_ = 0, lidOut_ = 0, lidTop_ = 0, lidBot_ = 0;
  float moodY_ = 0, bob_ = 0, breath_ = 0, tilt_ = 0, jiggle_ = 0;
  float swirl_ = 0, tremble_ = 0, power_ = 1, powerTarget_ = 1;
  float blush_ = 0, sad_ = 0;
  uint32_t splashAt_ = 0;
  uint16_t splashCount_ = 0;
  const char* caption_ = nullptr;
  uint32_t captionUntil_ = 0, loveYouUntil_ = 0;
  float heartTx_, heartTy_;
  Mood mood_ = Mood::Neutral;
  uint32_t blinkStart_ = 0, blinkMs_ = 1;
  uint32_t last_ = 0, acc_ = 0, lastZ_ = 0;
  bool started_ = false;
  uint32_t zBorn_[3];
  uint8_t zCount_ = 0;
  const char* bubble_ = nullptr;
  uint32_t bubbleAt_ = 0, bubbleUntil_ = 0;
  Act act_ = Act::None;
  uint32_t actAt_ = 0, asleepSince_ = 0;

  // How a habit moves and squashes the eyes, at this moment.
  void actPose(uint32_t now, float& dx, float& dy, float& ws, float& hs) const {
    if (act_ == Act::None) return;
    float e = now - actAt_;
    switch (act_) {
      case Act::Sneeze:  // a... a... (squinting, head going back), then ACHOO! and a shudder
        if (e < 900) {
          float k = e / 900;
          hs = 1 - 0.5f * k;
          dy = -3 * k;
          if (e > 450) dx = sinf(e * 0.2f);
        } else if (e < 1000) {
          hs = 0.08f, ws = 1.15f, dy = 5;
        } else {
          float k = (e - 1000) / 700;
          hs = 0.08f + 0.92f * k * k;
          dy = 5 * (1 - k);
          dx = 3 * sinf(e * 0.09f) * (1 - k);
        }
        break;
      case Act::Yawn:  // eyes squeeze happily shut while a big mouth opens, then a sleepy tear
        if (e < 400) hs = 1 + 0.1f * e / 400;
        else if (e < 2000) hs = 1.1f - 0.85f * fminf(1, (e - 400) / 400), dy = 2;
        else hs = 0.25f + 0.75f * (e - 2000) / 600, dy = 2 * (1 - (e - 2000) / 600);
        break;
      case Act::Hiccup:  // four little hops, each with a surprised widening of the eyes
        for (float at : {0.0f, 800.0f, 1500.0f, 2400.0f}) {
          float q = e - at;
          if (q >= 0 && q < 350) {
            dy = -8 * sinf(3.14159f * q / 350);
            if (q < 150) hs = 1.2f, ws = 0.92f;
          }
        }
        break;
      case Act::Shake: {  // shakes like a wet puppy, eyes screwed shut
        float fade = e < 900 ? 1 : (e < 1100 ? (1100 - e) / 200 : 0);
        dx = 9 * sinf(e * 0.05f) * fade;
        if (e < 150) hs = 1 - 0.75f * e / 150;
        else if (e < 1100) hs = 0.25f;
        else hs = 0.25f + 0.75f * (e - 1100) / 400;
        break;
      }
      default:
        break;
    }
  }

  static void centreText(Adafruit_GFX& g, const char* s, int16_t y, uint8_t size) {
    int16_t w = 6 * size * (int16_t)strlen(s);
    g.setTextSize(size);
    g.setTextColor(1);
    g.fillRect(64 - w / 2 - 2, y - 1, w + 4, 8 * size + 2, 0);
    g.setCursor(64 - w / 2, y);
    g.print(s);
    g.setTextSize(1);
  }

  // The bits a habit adds around the eyes: words, a yawning mouth, spray, drops.
  void drawActExtras(Adafruit_GFX& g, uint32_t now) {
    if (act_ == Act::None) return;
    uint32_t e = now - actAt_;
    switch (act_) {
      case Act::Sneeze:
        if (e > 150 && e < 900) centreText(g, e > 550 ? "a... ah..." : "a...", 54, 1);
        if (e >= 900 && e < 1100) {  // spray
          for (uint8_t i = 0; i < 14; i++) {
            uint32_t h = (i + 7) * 2654435761UL;
            float ang = 3.14159f * (0.15f + 0.7f * (h % 100) / 100.0f);
            float d = (e - 900) * (0.08f + (h >> 8) % 10 * 0.01f);
            g.drawPixel((int16_t)(64 + cosf(ang) * d * 1.6f), (int16_t)(44 + sinf(ang) * d * 0.6f), 1);
          }
        }
        if (e >= 900 && e < 1550) centreText(g, "ACHOO!", 46, 2);
        break;
      case Act::Yawn:
        if (e > 400 && e < 2000) {
          float m = sinf(3.14159f * (e - 400) / 1600);
          int16_t mh = (int16_t)(1 + 7 * m), mw = (int16_t)(2 + 4 * m);
          g.fillRoundRect(64 - mw - 1, 49 - mh - 1, 2 * mw + 2, 2 * mh + 2, mw, 1);
          if (mh > 2 && mw > 2) g.fillRoundRect(64 - mw + 1, 49 - mh + 1, 2 * mw - 2, 2 * mh - 2, mw - 1, 0);
          centreText(g, "*yawn*", 1, 1);
        }
        if (e >= 2000) {  // a sleepy tear in the corner of one eye
          float q = (e - 2000) / 600.0f;
          drawDrop(g, 39 - 21, (int16_t)(34 + 8 * q), 2);
        }
        break;
      case Act::Hiccup: {
        uint8_t n = 0;
        for (float at : {0.0f, 800.0f, 1500.0f, 2400.0f}) {
          float q = e - at;
          if (q >= 0 && q < 550) {
            g.fillRect(n % 2 ? 2 : 96, 0, 28, 11, 0);
            g.setTextSize(1);
            g.setTextColor(1);
            g.setCursor(n % 2 ? 4 : 98, 2);
            g.print(F("hic!"));
          }
          n++;
        }
        break;
      }
      case Act::Shake:  // drops fly off both sides
        for (uint8_t i = 0; i < 10; i++) {
          int32_t q = (int32_t)e - 120 - i * 90;
          if (q < 0 || q > 450) continue;
          float k = q / 1000.0f;
          int8_t side = i % 2 ? 1 : -1;
          int16_t x = (int16_t)(64 + side * (34 + 110 * k));
          int16_t y = (int16_t)(26 + (i % 3) * 6 - 60 * k + 160 * k * k);
          drawDrop(g, x, y, 1 + (i % 2));
        }
        break;
      default:
        break;
    }
  }

  // Asleep: a snot bubble at its nose grows and pops, and now and then it dreams, in a thought
  // bubble: a heart, a slice of cake, or the moon. True while a dream is showing.
  bool drawSleep(Adafruit_GFX& g, uint32_t now) {
    if (!asleepSince_ || mood_ != Mood::Asleep) return false;
    uint32_t a = now - asleepSince_;
    int32_t ds = (int32_t)a - 4000;
    if (ds >= 0 && ds % 11000 < 4000) {
      uint32_t d = ds % 11000;
      uint8_t which = (ds / 11000 + asleepSince_ / 7) % 3;
      float pop = d < 300 ? d / 300.0f : (d > 3700 ? (4000 - d) / 300.0f : 1);
      g.fillCircle(84, 32, 1, 1);
      if (pop > 0.3f) g.drawCircle(90, 26, 2, 1);
      int16_t r = (int16_t)(13 * pop);
      if (r < 2) return true;
      g.fillCircle(106, 14, r, 0);
      g.drawCircle(106, 14, r, 1);
      if (pop < 1) return true;
      if (which == 0) {
        smallHeart(g, 106, 11, 3 + ((now / 450) % 2));
      } else if (which == 1) {  // a slice of cake with a cherry
        g.fillTriangle(98, 13, 113, 9, 113, 13, 1);
        g.fillRect(98, 13, 16, 8, 1);
        g.drawFastHLine(98, 16, 16, 0);
        g.fillCircle(109, 7, 1, 1);
      } else {  // a crescent moon and a twinkling star
        g.fillCircle(105, 14, 7, 1);
        g.fillCircle(108, 12, 6, 0);
        if ((now / 400) % 2) g.drawPixel(111, 10, 1);
        else g.drawFastHLine(110, 10, 3, 1), g.drawFastVLine(111, 9, 3, 1);
      }
      return true;
    }
    if (a > 3000) {  // snot bubble
      uint32_t c = (a - 3000) % 3000;
      if (c < 2400) {
        int16_t r = 1 + (int16_t)(6 * c / 2400);
        g.drawCircle(64, 47, r, 1);
        if (r > 3) g.drawPixel(64 - r / 2, 47 - r / 2, 1);
      } else if (c < 2700) {  // pop!
        for (uint8_t i = 0; i < 6; i++) {
          float ang = i * 1.047f;
          g.drawLine((int16_t)(64 + cosf(ang) * 5), (int16_t)(47 + sinf(ang) * 5), (int16_t)(64 + cosf(ang) * 8),
                     (int16_t)(47 + sinf(ang) * 8), 1);
        }
      }
    }
    return false;
  }

  void drawBubble(Adafruit_GFX& g, uint32_t now) {
    if (!bubble_ || (int32_t)(bubbleUntil_ - now) <= 0) return;
    int16_t w = 6 * (int16_t)strlen(bubble_) + 8;
    if (w > 128) w = 128;
    int16_t x = 64 - w / 2;
    int16_t up = now - bubbleAt_ < 120 ? (int16_t)(6 - (now - bubbleAt_) / 20) : 0;  // pops up into place
    g.fillRoundRect(x, -up, w, 13, 4, 0);
    g.drawRoundRect(x, -up, w, 13, 4, 1);
    g.fillTriangle(59, 12 - up, 69, 12 - up, 64, 17 - up, 0);
    g.drawLine(59, 12 - up, 64, 17 - up, 1);
    g.drawLine(69, 12 - up, 64, 17 - up, 1);
    g.setTextSize(1);
    g.setTextColor(1);
    g.setCursor(x + 4, 3 - up);
    g.print(bubble_);
  }

  float blinkAmount(uint32_t now) const {
    float p = (float)(now - blinkStart_) / blinkMs_;
    if (p >= 1) return 0;
    if (p < 0.35f) {  // snap shut
      float q = p / 0.35f;
      return q * q;
    }
    if (p < 0.5f) return 1;  // hold
    float q = (p - 0.5f) / 0.5f;
    return 1 - q * (2 - q);  // ease open
  }

  // Lub-dub.
  static float heartbeat(uint32_t now) {
    float p = (now % 900) / 900.0f;
    float a = (p - 0.1f) / 0.05f, b = (p - 0.3f) / 0.05f;
    return 1 + 0.16f * (expf(-a * a) + 0.6f * expf(-b * b));
  }

  void drawEye(Adafruit_GFX& g, float cx, float cy, float w, float h, float side) {
    using eyes_detail::rnd;
    int16_t W = rnd(w), H = rnd(h);
    if (W < 2 || H < 1) return;
    int16_t x = rnd(cx - w / 2), y = rnd(cy - h / 2);
    int16_t r = rnd(r_.x);
    g.fillRoundRect(x, y, W, H, r > 0 ? r : 0, 1);

    // Eyelids are black shapes drawn over the eye.
    int16_t xl = x - 1, xr = x + W, yt = y - 1;
    int16_t inPx = rnd(H * lidIn_), outPx = rnd(H * lidOut_);
    if (inPx > 0) g.fillTriangle(xl, yt, xr, yt, side < 0 ? xr : xl, yt + inPx, 0);   // angry: slopes to the nose
    if (outPx > 0) g.fillTriangle(xl, yt, xr, yt, side < 0 ? xl : xr, yt + outPx, 0); // sad, tired: slopes outward
    int16_t topPx = rnd(H * lidTop_);
    if (topPx > 0) g.fillRect(xl, yt, W + 2, topPx + 1, 0);
    // Happy: a round lid pushed up from below leaves an upside-down U, like ^ ^.
    int16_t botPx = rnd(H * lidBot_);
    if (botPx > 0) g.fillRoundRect(xl, y + H - botPx, W + 2, H, (W + 2) >> 1, 0);
  }

  static void smallHeart(Adafruit_GFX& g, int16_t x, int16_t y, int16_t r) {
    if (r < 1) {
      g.drawPixel(x, y, 1);
      return;
    }
    g.fillCircle(x - r, y, r, 1);
    g.fillCircle(x + r, y, r, 1);
    g.fillTriangle(x - 2 * r, y + 1, x + 2 * r, y + 1, x, y + 2 * r + 2, 1);
  }

  // While it is held in love: a heart and the count, ticking up under the eyes.
  void drawHeartCount(Adafruit_GFX& g, uint32_t now) {
    if (!heartCount) return;
    char buf[8];
    snprintf(buf, sizeof(buf), "%u", heartCount);
    int16_t w = 10 + 6 * (int16_t)strlen(buf);
    int16_t x = 64 - w / 2;
    g.fillRect(x - 3, 53, w + 6, 11, 0);
    smallHeart(g, x + 3, 57, (now / 300) % 2 ? 2 : 1);  // beats as each heart lands
    g.setTextSize(1);
    g.setTextColor(1);
    g.setCursor(x + 10, 55);
    g.print(buf);
  }

  // The hearts fly out from the middle in every direction, then fall away.
  void drawSplash(Adafruit_GFX& g, uint32_t now) {
    static const uint32_t SPLASH_MS = 2200;
    if (!splashCount_) return;
    uint32_t e = now - splashAt_;
    if (e > SPLASH_MS) {
      splashCount_ = 0;
      return;
    }
    float t = e / 1000.0f;
    uint16_t n = splashCount_ < 12 ? 12 : (splashCount_ > 60 ? 60 : splashCount_);
    for (uint16_t i = 0; i < n; i++) {
      uint32_t h = (i + 1) * 2654435761UL;
      float ang = i * 2.39996f + (h % 100) / 100.0f;
      float speed = 45 + (h >> 8) % 70;
      float x = 64 + cosf(ang) * speed * t;
      float y = 34 + sinf(ang) * speed * t * 0.8f - 30 * t + 70 * t * t;
      if (x < -6 || x > 134 || y > 70) continue;
      int16_t r = 1 + (h >> 16) % 3;
      if (e > SPLASH_MS - 400) r = r * (SPLASH_MS - e) / 400;
      smallHeart(g, (int16_t)x, (int16_t)y, r);
    }
    if (e < 1400) {  // how many there were
      char buf[12];
      snprintf(buf, sizeof(buf), "+%u \x03", splashCount_);
      int16_t w = 6 * (int16_t)strlen(buf);
      g.fillRect(64 - w / 2 - 2, 0, w + 4, 10, 0);
      g.setTextSize(1);
      g.setTextColor(1);
      g.setCursor(64 - w / 2, 1);
      g.print(buf);
    }
  }

  static void drawDrop(Adafruit_GFX& g, int16_t x, int16_t y, int16_t r) {
    if (r < 1) return;
    g.fillCircle(x, y, r, 1);
    g.fillTriangle(x - r, y, x + r, y, x, y - 2 * r - 1, 1);
  }

  // The little extras that make a feeling read at a glance: rosy cheeks, tears, a nervous sweat
  // drop, a cross little anger mark.
  void drawFeelings(Adafruit_GFX& g, uint32_t now, float cx, float cy, float w, float side) {
    using eyes_detail::rnd;
    // Blush: up to three short strokes on each cheek, just under the eye.
    int16_t strokes = rnd(blush_ * 3);
    if (strokes > 0) {
      float by = mood_ == Mood::Love ? cy + 13 : cy - h_.x / 2 + h_.x * (1 - lidBot_) + 5;
      int16_t bx = rnd(cx + side * 9) - strokes * 2;
      for (int16_t i = 0; i < strokes; i++) g.drawLine(bx + i * 4 + 3, rnd(by), bx + i * 4, rnd(by) + 3, 1);
    }
    // Tears roll down beside each eye, one after the other.
    if (sad_ > 0.6f) {
      uint32_t p = (now + (side > 0 ? 900 : 0)) % 1800;
      int16_t x = rnd(cx + side * (w / 2 + 3));
      if (p < 500) {
        drawDrop(g, x, rnd(cy + 2), (int16_t)(p / 170));
      } else {
        float q = (p - 500) / 1300.0f;
        drawDrop(g, x, rnd(cy + 2 + 40 * q * q), 2);
      }
    }
    if (side < 0) return;
    // Scared: a sweat drop slides down by the right eye.
    if (mood_ == Mood::Scared) {
      float q = (now % 1600) / 1600.0f;
      drawDrop(g, rnd(cx + w / 2 + 6), rnd(cy - 12 + 8 * q), 2);
    }
    // Angry: a throbbing cross mark above the right eye.
    if (mood_ == Mood::Angry) {
      int16_t x = rnd(cx + w / 2 + 3), y = 7, s = (now / 180) % 2 ? 4 : 3;
      g.drawFastHLine(x - s - 1, y - 1, s, 1);
      g.drawFastVLine(x - 1, y - s - 1, s, 1);
      g.drawFastHLine(x + 2, y - 1, s, 1);
      g.drawFastVLine(x + 1, y - s - 1, s, 1);
      g.drawFastHLine(x - s - 1, y + 1, s, 1);
      g.drawFastVLine(x - 1, y + 2, s, 1);
      g.drawFastHLine(x + 2, y + 1, s, 1);
      g.drawFastVLine(x + 1, y + 2, s, 1);
    }
  }

  void drawHeart(Adafruit_GFX& g, float cx, float cy, float s) {
    using eyes_detail::rnd;
    float R = 8 * s;
    if (R < 1) return;
    float top = cy - 0.6f * R;  // lobe centres, placed so the whole heart is centred on the eye
    float lx = cx - R, rx = cx + R, tipY = top + eyes_detail::HEART_TIP * R;
    int16_t ri = rnd(R);
    g.fillCircle(rnd(lx), rnd(top), ri, 1);
    g.fillCircle(rnd(rx), rnd(top), ri, 1);
    g.fillTriangle(rnd(lx), rnd(top), rnd(rx), rnd(top), rnd(cx), rnd(tipY), 1);
    g.fillTriangle(rnd(lx + R * heartTx_), rnd(top + R * heartTy_), rnd(rx - R * heartTx_),
                   rnd(top + R * heartTy_), rnd(cx), rnd(tipY), 1);
  }

  void drawCaption(Adafruit_GFX& g, uint32_t now) {
    if (!caption_ || (int32_t)(captionUntil_ - now) <= 0) return;
    int16_t w = 6 * (int16_t)strlen(caption_);
    g.fillRect(64 - w / 2 - 2, 54, w + 4, 10, 0);
    g.setTextSize(1);
    g.setTextColor(1);
    g.setCursor(64 - w / 2, 55);
    g.print(caption_);
  }

  // "I", a beating heart, "U", in the default font at five times size (glyphs are 30 x 35 px).
  void drawLoveYou(Adafruit_GFX& g, uint32_t now) {
    g.setTextSize(5);
    g.setTextColor(1);
    g.setCursor(18, 15);  // the I's stroke is the middle of its cell: centred at x 30
    g.print('I');
    g.setCursor(86, 15);  // the U fills its cell: centred at x 98
    g.print('U');
    drawHeart(g, 64, 30, 1.15f * heartbeat(now));
  }

  void drawZs(Adafruit_GFX& g, uint32_t now) {
    using eyes_detail::rnd;
    for (uint8_t i = 0; i < zCount_; i++) {
      float a = (float)(now - zBorn_[i]) / eyes_detail::Z_LIFE_MS;
      int16_t s = rnd(3 + 4 * a);
      int16_t x = rnd(98 + 14 * a + 2 * sinf(a * 9)), y = rnd(30 - 26 * a);
      if (dreamy) {  // sweet dreams
        smallHeart(g, x + s / 2, y, s / 3 + 1);
        continue;
      }
      g.drawFastHLine(x, y, s, 1);
      g.drawLine(x + s - 1, y, x, y + s - 1, 1);
      g.drawFastHLine(x, y + s - 1, s, 1);
    }
  }
};
