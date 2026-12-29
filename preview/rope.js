// Skip rope, the browser version. Twin of "Skip rope" and "results" in firmware/game_bot/Extras.h:
// same rules, speed and pixels. Two little friends turn a rope; tap to jump as it comes down to the
// feet. Every jump is a point, and the rope turns a little faster each time.
(function () {
  'use strict';

  const GROUND_Y = 60, NW = 24, NH = 20, NX = 64 - NW / 2;
  const HAND_LX = 18, HAND_RX = 110, HAND_Y = 37;
  const READY_MS = 1600, CRASH_MS = 1300, JUMP_BUFFER_MS = 160;
  const JUMP_V = 230, GRAVITY = 1150;
  const RESULT_IGNORE_MS = 900, RESULT_IDLE_MS = 15000, PICK_HOLD_MS = 600;
  const TAU = Math.PI * 2;
  const int = Math.trunc;

  function heart(g, cx, cy, r) {
    g.fillCircle(cx - r, cy, r, 1);
    g.fillCircle(cx + r, cy, r, 1);
    g.fillTriangle(cx - 2 * r, cy + 1, cx + 2 * r, cy + 1, cx, cy + 3 * r, 1);
  }

  function centred(g, s, y, size) {
    g.text(s, int((128 - s.length * 6 * size) / 2), y, size, 1);
  }

  class SkipRope {
    constructor() {
      this.active = false;
      this.best = 0; // kept until the page is reloaded
      this.score = 0;
      this.newBest = false;
    }

    start(now) {
      now = Math.floor(now);
      this.active = true;
      this.resultAt = 0;
      this.height = 0; // above the ground, up is positive
      this.speed = 0;
      this.phase = 0; // rope position in turns: 0 over the head, 0.5 under the feet
      this.turns = 0.55; // turns per second
      this.score = 0;
      this.last = now;
      this.acc = 0;
      this.readyAt = now + READY_MS;
      this.jumpAsk = this.landAt = this.crashAt = this.cheerAt = this.heartAt = 0;
      this.cheer = 0;
      this.down = false;
      this.pickFrom = 0;
    }

    stop() {
      this.active = false;
    }

    get over() {
      return this.resultAt !== 0;
    }

    get onGround() {
      return this.height <= 0.01;
    }

    touch(down, now) {
      now = Math.floor(now);
      if (down === this.down) return;
      this.down = down;
      if (!this.over) {
        if (down && !this.crashAt) this.jumpAsk = now;
        return;
      }
      // Touches in the first moment are ignored, so a last frantic tap doesn't pick anything.
      if (now - this.resultAt < RESULT_IGNORE_MS) return;
      this.touchedAt = now;
      if (down) {
        this.pickFrom = now;
      } else if (this.pickFrom) {
        this.pickFrom = 0;
        this.choice ^= 1;
      }
    }

    update(now) {
      now = Math.floor(now);
      if (this.over) return this.updateResult(now);
      if (this.crashAt) { // tangled up for a moment, then the score
        if (now - this.crashAt > CRASH_MS) this.finishRound(now);
        return;
      }
      this.acc += Math.min(now - this.last, 100);
      this.last = now;
      const dt = 0.01;
      for (; this.acc >= 10; this.acc -= 10) {
        if (this.jumpAsk && this.onGround) {
          // A tap a moment before landing still counts as the next jump.
          if (now - this.jumpAsk <= JUMP_BUFFER_MS) this.speed = JUMP_V;
          this.jumpAsk = 0;
        }
        const wasUp = !this.onGround;
        this.speed -= GRAVITY * dt;
        this.height += this.speed * dt;
        if (this.height < 0) this.height = this.speed = 0;
        if (wasUp && this.onGround) this.landAt = now;
        if (now < this.readyAt) continue;
        const before = this.phase;
        this.phase += this.turns * dt;
        if (before < 0.5 && this.phase >= 0.5) { // the rope sweeps under its feet right now
          if (this.height < 3) {
            this.crashAt = now;
            this.phase = 0.5;
            return;
          }
          this.score++;
          this.turns = Math.min(1.55, 0.55 + this.score * 0.025);
          if (this.score % 10 === 0) {
            this.cheer = this.score;
            this.cheerAt = now;
          } else if (this.score % 5 === 0) {
            this.heartAt = now;
          }
        }
        if (this.phase >= 1) this.phase -= 1;
      }
    }

    finishRound(now) {
      this.newBest = this.score > this.best;
      if (this.newBest) this.best = this.score;
      this.choice = 0; // 0 play again, 1 exit
      this.pickFrom = 0;
      this.resultAt = this.touchedAt = now;
    }

    updateResult(now) {
      if (this.down && this.pickFrom && now - this.pickFrom > PICK_HOLD_MS) {
        if (this.choice === 0) this.start(now);
        else this.stop();
      } else if (!this.down && now - this.touchedAt > RESULT_IDLE_MS) {
        this.stop();
      }
    }

    draw(g, now) {
      now = Math.floor(now);
      g.fillScreen(0);
      if (this.over) return this.drawResult(g, now);
      const shake = this.crashAt && now - this.crashAt < 300 ? (int(now / 40) % 2 ? 2 : -2) : 0;
      const front = this.phase < 0.5;
      g.drawFastHLine(0, GROUND_Y + 1, 128, 1);
      if (!front) this.drawRope(g, false, shake);
      const a = this.phase * TAU;
      const dx = int(3 * Math.sin(a)), handY = HAND_Y - int(3 * Math.cos(a));
      this.drawFriend(g, 4, HAND_LX + dx, handY, now);
      this.drawFriend(g, 113, HAND_RX - dx, handY, now);
      this.drawBot(g, now, shake);
      if (front) this.drawRope(g, true, shake);
      const score = String(this.score);
      g.text(score, 124 - score.length * 6, 0, 1, 1);
      if (this.heartAt && now - this.heartAt < 800) heart(g, 64, 6 - int((now - this.heartAt) / 160), 2);
      if (this.cheerAt && now - this.cheerAt < 900 && !this.crashAt) centred(g, this.cheer + '!', 0, 1);
      if (now < this.readyAt) centred(g, now + 600 < this.readyAt ? 'ready...' : 'go!', 0, 1);
      if (this.crashAt && now - this.crashAt > 350) centred(g, 'oops!', 0, 1);
    }

    // A curve from hand to hand through a middle point that circles from over the heads (phase 0)
    // down in front of Game Bot to the ground (0.5) and back up behind it.
    drawRope(g, front, shake) {
      const a = this.phase * TAU;
      const my = 36 - 25 * Math.cos(a); // 11 over the head, 61 at the feet
      const lx = HAND_LX + int(3 * Math.sin(a)), ly = HAND_Y - int(3 * Math.cos(a));
      const rx = HAND_RX - int(3 * Math.sin(a)), ry = ly;
      const cy = 2 * my - (ly + ry) / 2; // control point that makes the curve pass through my
      let px = lx, py = ly;
      for (let i = 1; i <= 16; i++) {
        const t = i / 16, u = 1 - t;
        const x = int(u * u * lx + 2 * t * u * 64 + t * t * rx);
        const y = Math.min(int(u * u * ly + 2 * t * u * cy + t * t * ry), GROUND_Y + 2);
        if (front) { // a black edge so it shows across Game Bot's body
          g.drawLine(px + shake, py - 1, x + shake, y - 1, 0);
          g.drawLine(px + shake, py + 1, x + shake, y + 1, 0);
          g.drawLine(px + shake, py, x + shake, y, 1);
        } else if (i % 2) { // behind: dotted, and Game Bot covers it
          g.drawLine(px + shake, py, x + shake, y, 1);
        }
        px = x;
        py = y;
      }
    }

    drawFriend(g, x, handX, handY, now) {
      g.fillRoundRect(x, GROUND_Y - 14, 11, 14, 4, 1);
      const blink = (now + x * 37) % 3100 < 120;
      g.fillRect(x + 3, GROUND_Y - 11, 2, blink ? 1 : 3, 0);
      g.fillRect(x + 7, GROUND_Y - 11, 2, blink ? 1 : 3, 0);
      g.drawLine(x + (x < 64 ? 10 : 0), GROUND_Y - 8, handX, handY, 1);
    }

    drawBot(g, now, shake) {
      let w = NW, h = NH, x = NX + shake;
      const up = !this.onGround;
      if (!this.crashAt && this.landAt && now - this.landAt < 120) { // squash on landing
        w += 4; h -= 3; x -= 2;
      } else if (up && this.speed > 60) { // stretch going up
        w -= 2; h += 2; x += 1;
      }
      const y = GROUND_Y - h - int(this.height);
      g.fillRoundRect(x, y, w, h, 7, 1);
      const eyes = [x + w / 2 - 7, x + w / 2 + 3], ey = y + 5;
      for (const ex of eyes) {
        if (this.crashAt) {
          g.drawLine(ex, ey, ex + 4, ey + 4, 0);
          g.drawLine(ex + 4, ey, ex, ey + 4, 0);
        } else if (up) { // happy ^ ^ in the air
          g.drawLine(ex, ey + 4, ex + 2, ey + 1, 0);
          g.drawLine(ex + 2, ey + 1, ex + 4, ey + 4, 0);
        } else if (now % 2800 < 130) {
          g.drawFastHLine(ex, ey + 3, 5, 0);
        } else {
          g.fillRoundRect(ex, ey, 5, 7, 2, 0);
        }
      }
      if (this.crashAt) return;
      if (up) {
        g.drawFastHLine(NX + 6, GROUND_Y + 2, NW - 12, 1); // shadow on the ground below
      } else {
        g.drawFastHLine(x + 4, GROUND_Y, 5, 1); // feet
        g.drawFastHLine(x + w - 9, GROUND_Y, 5, 1);
      }
    }

    drawResult(g, now) {
      centred(g, 'game over', 0, 1);
      centred(g, this.score + ' jumps', 11, 2);
      if (this.newBest) {
        if (int(now / 350) % 2) centred(g, 'NEW BEST!', 29, 1);
        heart(g, 30, 32, 1);
        heart(g, 98, 32, 1);
      } else {
        centred(g, 'best: ' + this.best, 29, 1);
      }
      if (now - this.resultAt < RESULT_IGNORE_MS) return;
      this.drawButton(g, 4, 70, 'play again', this.choice === 0);
      this.drawButton(g, 80, 44, 'exit', this.choice === 1);
      if (this.pickFrom && now - this.pickFrom > 100) { // hold bar fills up
        g.drawRect(13, 56, 102, 7, 1);
        g.fillRect(14, 57, Math.min(100, int(((now - this.pickFrom) * 100) / PICK_HOLD_MS)), 5, 1);
      } else {
        centred(g, 'tap:switch hold:pick', 56, 1);
      }
    }

    drawButton(g, x, w, label, on) {
      if (on) g.fillRoundRect(x, 40, w, 13, 3, 1);
      else g.drawRoundRect(x, 40, w, 13, 3, 1);
      g.text(label, x + int((w - label.length * 6) / 2), 43, 1, on ? 0 : 1);
    }
  }

  window.SkipRope = SkipRope;
})();
