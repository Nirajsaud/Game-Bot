// EMO-style eyes and the little brain that drives them.
// Twin of firmware/game_bot/Eyes.h and Brain.h, without their newest habits and dreams.
(function () {
  'use strict';

  const MOOD = Object.freeze({
    NEUTRAL: 0, HAPPY: 1, SAD: 2, ANGRY: 3, SURPRISED: 4, SLEEPY: 5, ASLEEP: 6, LOVE: 7, CURIOUS: 8,
    DIZZY: 9, SCARED: 10,
  });
  const MOOD_NAMES = ['neutral', 'happy', 'sad', 'angry', 'surprised', 'sleepy', 'asleep', 'love', 'curious',
    'dizzy', 'scared'];

  // Target shape for each mood. Lids are fractions of the eye's height.
  const SHAPES = [
    // w   h   r  lidIn lidOut lidTop lidBot moodY heart bob breath swirl tremble
    [36, 40, 10, 0,    0,    0,    0,    0,  0, 0, 0, 0, 0], // neutral
    [38, 40, 12, 0,    0,    0,    0.72, -2, 0, 1, 0, 0, 0], // happy
    [34, 36, 10, 0,    0.45, 0,    0,    5,  0, 0, 0, 0, 0], // sad
    [36, 38,  8, 0.5,  0,    0,    0,    2,  0, 0, 0, 0, 0], // angry
    [40, 46, 16, 0,    0,    0,    0,   -3,  0, 0, 0, 0, 0], // surprised
    [36, 40, 10, 0,    0.15, 0.5,  0,    4,  0, 0, 0, 0, 0], // sleepy
    [34,  3,  1, 0,    0,    0,    0,    8,  0, 0, 1, 0, 0], // asleep
    [36, 40, 10, 0,    0,    0,    0,    0,  1, 0, 0, 0, 0], // love
    [36, 40, 10, 0,    0,    0,    0,    0,  0, 0, 0, 0, 0], // curious (the tilt comes from Brain)
    [32, 32, 16, 0,    0,    0,    0,    0,  0, 0, 0, 1, 0], // dizzy
    [32, 42, 12, 0,    0.2,  0,    0,   -2,  0, 0, 0, 0, 1], // scared
  ];

  const EYE_CX = [39, 89];
  const EYE_CY = 32;
  const STEP_MS = 10; // physics runs in fixed steps so it feels the same at any frame rate
  const Z_LIFE_MS = 2400;
  const WAVE_MS = 16000; // every wobble below repeats a whole number of times in 16 s
  const TAU = Math.PI * 2;
  const HEART_TIP = 2.2; // how far below the lobes the heart's point sits, in lobe radii
  // Where the heart's straight sides meet its round lobes, as a unit vector from a lobe's centre.
  const HEART_ANG = Math.atan2(HEART_TIP, 1) + Math.acos(1 / Math.hypot(1, HEART_TIP));
  const HEART_TX = Math.cos(HEART_ANG);
  const HEART_TY = Math.sin(HEART_ANG);
  const LOVE_AFTER_MS = 2000; // keep petting this long and the eyes turn to hearts
  const OFF_ANIM_MS = 900; // how long the eyes take to fade away when it switches off

  const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
  // Round half away from zero, like lroundf() on the ESP32.
  const rnd = (v) => (v < 0 ? -Math.round(-v) : Math.round(v));
  const approach = (cur, target, dt, rate) => cur + (target - cur) * (1 - Math.exp(-rate * dt));
  // Arduino's random(lo, hi): an integer in [lo, hi).
  const random = (lo, hi) => lo + Math.floor(Math.random() * (hi - lo));
  const randFloat = (lo, hi) => lo + (hi - lo) * Math.random();

  class Spring {
    constructor(x) {
      this.x = x;
      this.v = 0;
      this.t = x;
    }

    step(dt, k, d) {
      this.v += ((this.t - this.x) * k - this.v * d) * dt;
      this.x += this.v * dt;
    }
  }

  class Eyes {
    constructor() {
      this.tiltTarget = 0; // -1..1, which eye grows when curious
      this.jiggleTarget = 0; // 0..1, the giggle while being petted
      this.w = new Spring(36);
      this.h = new Spring(40);
      this.r = new Spring(10);
      this.lookX = new Spring(0);
      this.lookY = new Spring(0);
      this.heart = new Spring(0);
      this.lidIn = 0; this.lidOut = 0; this.lidTop = 0; this.lidBot = 0;
      this.moodY = 0; this.bob = 0; this.breath = 0; this.tilt = 0; this.jiggle = 0;
      this.swirl = 0; this.tremble = 0; this.power = 1; this.powerTarget = 1;
      this.mood = MOOD.NEUTRAL;
      this.blinkStart = -1e6;
      this.blinkMs = 1;
      this.last = null;
      this.acc = 0;
      this.lastZ = -1e6;
      this.zBorn = [];
    }

    setMood(m) {
      if (m === this.mood) return;
      this.mood = m;
      const s = SHAPES[m];
      this.w.t = s[0];
      this.h.t = s[1];
      this.r.t = s[2];
      this.heart.t = s[8];
    }

    lookAt(x, y) {
      this.lookX.t = x;
      this.lookY.t = y;
    }

    // Waking up: the eyes start shut and spring open.
    wakeUp() {
      this.h.x = 2;
      this.h.v = 0;
      this.power = 1;
      this.powerTarget = 1;
    }

    // Switching off, the eyes shrink away to nothing (and come back if it's woken in time).
    setPower(on) {
      this.powerTarget = on ? 1 : 0;
    }

    blink(now, ms) {
      if (now - this.blinkStart < this.blinkMs) return;
      this.blinkStart = now;
      this.blinkMs = ms;
    }

    // A pat on the head: squash down and spread out, then spring back.
    squish() {
      this.h.v -= 260;
      this.w.v += 160;
    }

    update(now) {
      if (this.last === null) this.last = now;
      this.acc += Math.min(now - this.last, 100);
      this.last = now;
      const s = SHAPES[this.mood];
      const dt = STEP_MS / 1000;
      for (; this.acc >= STEP_MS; this.acc -= STEP_MS) {
        this.w.step(dt, 320, 22);
        this.h.step(dt, 320, 22);
        this.r.step(dt, 320, 22);
        this.lookX.step(dt, 200, 20);
        this.lookY.step(dt, 200, 20);
        this.heart.step(dt, 260, 14);
        this.lidIn = approach(this.lidIn, s[3], dt, 14);
        this.lidOut = approach(this.lidOut, s[4], dt, 14);
        this.lidTop = approach(this.lidTop, s[5], dt, 10);
        this.lidBot = approach(this.lidBot, s[6], dt, 16);
        this.moodY = approach(this.moodY, s[7], dt, 8);
        this.bob = approach(this.bob, s[9], dt, 6);
        this.breath = approach(this.breath, s[10], dt, 4);
        this.tilt = approach(this.tilt, this.tiltTarget, dt, 8);
        this.jiggle = approach(this.jiggle, this.jiggleTarget, dt, 12);
        this.swirl = approach(this.swirl, s[11], dt, 5);
        this.tremble = approach(this.tremble, s[12], dt, 10);
        this.power = approach(this.power, this.powerTarget, dt, 6);
      }
      // Little z's drift up while asleep.
      if (this.mood === MOOD.ASLEEP && now - this.lastZ > 1400 && this.zBorn.length < 3) {
        this.zBorn.push(now);
        this.lastZ = now;
      }
      while (this.zBorn.length && now - this.zBorn[0] > Z_LIFE_MS) this.zBorn.shift();
    }

    draw(g, now) {
      g.fillScreen(0);
      const t = (now % WAVE_MS) / 1000;
      const blink = this.blinkAmount(now);
      const shrink = clamp(1 - this.heart.x, 0, 1);
      const stretch = Math.min(Math.abs(this.lookX.v) * 0.02, 5);
      const bobY = this.bob * 1.5 * Math.sin(t * TAU) + this.jiggle * 2 * Math.sin(t * TAU * 7);
      const breathW = this.breath * 2 * Math.sin((t * TAU) / 3.2);
      const nx = clamp(this.lookX.x / 20, -1, 1);
      const heart = this.heart.x > 0.05 ? this.heart.x * this.heartbeat(now) : 0;
      const trembleX = this.tremble * 1.2 * Math.sin(t * TAU * 13);
      for (let i = 0; i < 2; i++) {
        const side = i === 0 ? -1 : 1;
        // The eye nearer the look direction grows a little, as if it's closer to you.
        const persp = 1 + 0.1 * nx * side;
        // Dizzy: the eyes roll around in circles, half a turn apart.
        const roll = t * TAU * 1.25 + (i === 0 ? 0 : Math.PI);
        const w = (this.w.x + stretch + breathW) * (1 + 0.06 * blink) * shrink * this.power;
        let h = (this.h.x - stretch * 0.6) * persp * (1 + 0.15 * this.tilt * side) * (1 - blink);
        if (h < 2) h = 2;
        h *= shrink;
        const cx = EYE_CX[i] + this.lookX.x + trembleX + this.swirl * 7 * Math.cos(roll);
        const cy = EYE_CY + this.lookY.x + this.moodY + bobY + this.swirl * 5 * Math.sin(roll);
        this.drawEye(g, cx, cy, w, h, side);
        if (heart > 0) this.drawHeart(g, cx, cy, heart);
      }
      if (this.powerTarget > 0) this.drawZs(g, now);
    }

    blinkAmount(now) {
      const p = (now - this.blinkStart) / this.blinkMs;
      if (p >= 1) return 0;
      if (p < 0.35) { // snap shut
        const q = p / 0.35;
        return q * q;
      }
      if (p < 0.5) return 1; // hold
      const q = (p - 0.5) / 0.5;
      return 1 - q * (2 - q); // ease open
    }

    // Lub-dub.
    heartbeat(now) {
      const p = (now % 900) / 900;
      const a = (p - 0.1) / 0.05;
      const b = (p - 0.3) / 0.05;
      return 1 + 0.16 * (Math.exp(-a * a) + 0.6 * Math.exp(-b * b));
    }

    drawEye(g, cx, cy, w, h, side) {
      const W = rnd(w);
      const H = rnd(h);
      if (W < 2 || H < 1) return;
      const x = rnd(cx - w / 2);
      const y = rnd(cy - h / 2);
      const r = rnd(this.r.x);
      g.fillRoundRect(x, y, W, H, r > 0 ? r : 0, 1);

      // Eyelids are black shapes drawn over the eye.
      const xl = x - 1;
      const xr = x + W;
      const yt = y - 1;
      const inPx = rnd(H * this.lidIn);
      const outPx = rnd(H * this.lidOut);
      if (inPx > 0) g.fillTriangle(xl, yt, xr, yt, side < 0 ? xr : xl, yt + inPx, 0); // angry: slopes to the nose
      if (outPx > 0) g.fillTriangle(xl, yt, xr, yt, side < 0 ? xl : xr, yt + outPx, 0); // sad, tired: slopes outward
      const topPx = rnd(H * this.lidTop);
      if (topPx > 0) g.fillRect(xl, yt, W + 2, topPx + 1, 0);
      // Happy: a round lid pushed up from below leaves an upside-down U, like ^ ^.
      const botPx = rnd(H * this.lidBot);
      if (botPx > 0) g.fillRoundRect(xl, y + H - botPx, W + 2, H, (W + 2) >> 1, 0);
    }

    drawHeart(g, cx, cy, s) {
      const R = 8 * s;
      if (R < 1) return;
      const top = cy - 0.6 * R; // lobe centres, placed so the whole heart is centred on the eye
      const lx = cx - R;
      const rx = cx + R;
      const tipY = top + HEART_TIP * R;
      const ri = rnd(R);
      g.fillCircle(rnd(lx), rnd(top), ri, 1);
      g.fillCircle(rnd(rx), rnd(top), ri, 1);
      g.fillTriangle(rnd(lx), rnd(top), rnd(rx), rnd(top), rnd(cx), rnd(tipY), 1);
      g.fillTriangle(rnd(lx + R * HEART_TX), rnd(top + R * HEART_TY), rnd(rx - R * HEART_TX),
        rnd(top + R * HEART_TY), rnd(cx), rnd(tipY), 1);
    }

    drawZs(g, now) {
      for (const born of this.zBorn) {
        const a = (now - born) / Z_LIFE_MS;
        const s = rnd(3 + 4 * a);
        const x = rnd(98 + 14 * a + 2 * Math.sin(a * 9));
        const y = rnd(30 - 26 * a);
        g.drawFastHLine(x, y, s, 1);
        g.drawLine(x + s - 1, y, x, y + s - 1, 1);
        g.drawFastHLine(x, y + s - 1, s, 1);
      }
    }
  }

  class Brain {
    // Left alone it gets sleepy, then falls asleep, then switches itself off. Times are in ms
    // since anyone last played with it.
    constructor(eyes, sleepyAfterMs, sleepAfterMs, offAfterMs) {
      this.eyes = eyes;
      this.sleepyAfter = sleepyAfterMs;
      this.sleepAfter = sleepAfterMs;
      this.offAfter = offAfterMs;
      this.mood = MOOD.NEUTRAL;
      this.touching = false;
      this.touchStart = 0;
      this.lastActive = 0; // last time anyone petted or pressed it
      this.wakeUntil = 0;
      this.offAt = 0; // when it started switching off, or 0
      this.script = []; // steps: [mood, ms] or [mood, ms, lookX, lookY]
      this.step = [MOOD.NEUTRAL, 0];
      this.stepUntil = 0;
      this.nextGlance = 0;
      this.nextBlink = 0;
      this.secondBlinkAt = 0;
      this.nextQuirk = 0;
      this.curiousSide = 1;
    }

    // Switched on: the eyes open, then a happy "hi".
    begin(now) {
      this.lastActive = now;
      this.nextGlance = now + 2000;
      this.nextBlink = now + 2500;
      this.nextQuirk = now + random(12000, 25000);
      this.eyes.wakeUp();
      this.play([[MOOD.NEUTRAL, 450, 0, 0], [MOOD.HAPPY, 900, 0, -2]]);
    }

    // True once it has finished switching off, and the device can power down.
    isOff(now) {
      return this.offAt !== 0 && now - this.offAt >= OFF_ANIM_MS;
    }

    // Show a mood for a while, as if someone just played with it (serial commands, preview buttons).
    react(m, now, ms = 3500) {
      this.poke(now);
      this.wakeUntil = 0;
      this.play([[m, ms]]);
    }

    touch(down, now) {
      if (down === this.touching) return;
      this.touching = down;
      const asleep = this.mood === MOOD.ASLEEP;
      this.poke(now);
      if (down) {
        this.touchStart = now;
        this.script = [];
        this.stepUntil = 0;
        if (asleep) this.wake(now);
        else this.eyes.squish();
      } else if (this.mood === MOOD.LOVE) {
        this.play([[MOOD.LOVE, 2500], [MOOD.HAPPY, 1500]]);
      } else {
        this.play([[MOOD.HAPPY, 1800]]);
      }
    }

    // The button was pressed while it's already on.
    press(now) {
      const asleep = this.mood === MOOD.ASLEEP;
      this.poke(now);
      if (asleep) {
        this.wake(now);
      } else {
        this.eyes.blink(now, 150);
        this.play([[MOOD.SURPRISED, 300]]);
      }
    }

    tick(now) {
      const e = this.eyes;
      let m;
      let look = null;
      let canBlink = true;
      if (now < this.wakeUntil) {
        m = MOOD.SURPRISED;
        look = [0, -3];
        canBlink = false;
      } else if (this.touching) {
        m = now - this.touchStart > LOVE_AFTER_MS ? MOOD.LOVE : MOOD.HAPPY;
        look = [0, -2];
        canBlink = false;
      } else {
        if (now >= this.stepUntil && this.script.length) {
          this.step = this.script.shift();
          this.stepUntil = now + this.step[1];
        }
        if (now < this.stepUntil) {
          m = this.step[0];
          if (this.step.length > 2) look = [this.step[2], this.step[3]];
        } else {
          m = this.idleMood(now);
          if (m === MOOD.NEUTRAL && now >= this.nextQuirk) this.quirk(now);
          if (m === MOOD.ASLEEP && !this.offAt && now - this.lastActive > this.offAfter) {
            this.offAt = now; // fully asleep: time to switch off
            e.setPower(false);
          }
        }
      }
      this.mood = m;
      e.setMood(m);
      e.tiltTarget = m === MOOD.CURIOUS ? this.curiousSide : 0;
      e.jiggleTarget = this.touching && m === MOOD.HAPPY ? 1 : 0;

      const still = m === MOOD.ASLEEP || m === MOOD.LOVE || m === MOOD.DIZZY;
      if (look) e.lookAt(look[0], look[1]);
      else if (still) e.lookAt(0, 0);
      else if (now >= this.nextGlance) this.glance(now, m === MOOD.SLEEPY);

      if (canBlink && m !== MOOD.ASLEEP && m !== MOOD.LOVE) {
        if (now >= this.nextBlink) {
          const slow = m === MOOD.SLEEPY;
          e.blink(now, slow ? 420 : 170);
          this.secondBlinkAt = !slow && random(0, 5) === 0 ? now + 240 : 0;
          this.nextBlink = now + (slow ? random(3500, 7000) : random(2200, 5500));
        } else if (this.secondBlinkAt && now >= this.secondBlinkAt) {
          e.blink(now, 150);
          this.secondBlinkAt = 0;
        }
      }
    }

    play(steps) {
      this.script = steps.slice();
      this.stepUntil = 0;
    }

    // Anything someone does to it keeps it awake, stops it switching off, and puts off its next quirk.
    poke(now) {
      this.lastActive = now;
      this.nextQuirk = now + random(15000, 35000);
      if (this.offAt) {
        this.offAt = 0;
        this.eyes.setPower(true);
      }
    }

    wake(now) {
      this.wakeUntil = now + 650; // startled awake
      this.script = [];
      this.stepUntil = 0;
      this.poke(now);
    }

    idleMood(now) {
      const idle = now - this.lastActive;
      if (idle > this.sleepAfter) return MOOD.ASLEEP;
      if (idle > this.sleepyAfter) return MOOD.SLEEPY;
      return MOOD.NEUTRAL;
    }

    glance(now, sleepy) {
      if (random(0, 5) < 2) {
        this.eyes.lookAt(0, 0);
      } else {
        const reach = sleepy ? 0.45 : 1;
        const x = (random(0, 2) ? -1 : 1) * randFloat(8, 18) * reach;
        this.eyes.lookAt(x, randFloat(-8, 7) * reach);
      }
      this.nextGlance = now + (sleepy ? random(2500, 6000) : random(1000, 3800));
    }

    // Every so often, when nobody's playing with it, it does something on its own.
    quirk(now) {
      this.curiousSide = random(0, 2) ? -1 : 1;
      const side = this.curiousSide;
      switch (random(0, 4)) {
        case 0: // look around
          this.play([[MOOD.NEUTRAL, 450, -18, 0], [MOOD.NEUTRAL, 500, 18, 0], [MOOD.NEUTRAL, 300, 0, 0]]);
          break;
        case 1:
          this.play([[MOOD.CURIOUS, 1800, 14 * side, -3]]);
          break;
        case 2: // notices something
          this.play([[MOOD.SURPRISED, 400, 10 * side, -6], [MOOD.NEUTRAL, 900, 10 * side, -6]]);
          break;
        default:
          this.play([[MOOD.HAPPY, 1400, 0, -2]]);
          break;
      }
      this.nextQuirk = now + random(15000, 35000);
    }
  }

  window.GameBot = { MOOD, MOOD_NAMES, Eyes, Brain };
})();
