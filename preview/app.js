// Runs the eye engine in the browser and paints its framebuffer like an OLED.
(function () {
  'use strict';

  const { MOOD, MOOD_NAMES, Eyes, Brain } = window.GameBot;
  const S = 6; // canvas pixels per OLED pixel
  const COLOURS = {
    blue: { on: '#3ec8ff', glow: '#3ec8ff', soft: 'rgba(62, 200, 255, 0.35)' },
    white: { on: '#eef6ff', glow: '#cfe6ff', soft: 'rgba(220, 235, 255, 0.28)' },
    // Two-tone modules have a yellow strip across the top 16 rows, which slices the eyes in two.
    twotone: { on: '#3ec8ff', top: '#ffd447', glow: '#3ec8ff', soft: 'rgba(62, 200, 255, 0.3)' },
  };
  // The device waits 1, 1.5 and 2 minutes; the preview is impatient so you can watch it switch off.
  const SLEEPY_AFTER_MS = 20000;
  const SLEEP_AFTER_MS = 30000;
  const OFF_AFTER_MS = 40000;

  const gfx = new window.Gfx();
  // Like the chip after waking from deep sleep, everything starts fresh each time it's switched on.
  let eyes, brain;
  let on = false;
  const rope = new window.SkipRope();

  const glass = document.getElementById('glass');
  const ctx = document.getElementById('eyes').getContext('2d');
  const status = document.getElementById('status');
  const moodBar = document.getElementById('moods');
  const power = document.getElementById('power');
  const play = document.getElementById('play');
  const hint = document.getElementById('hint');
  let colour = COLOURS.blue;

  function switchOn(now) {
    eyes = new Eyes();
    brain = new Brain(eyes, SLEEPY_AFTER_MS, SLEEP_AFTER_MS, OFF_AFTER_MS);
    brain.begin(now);
    on = true;
  }

  // The unlit pixel grid never changes, so draw it once underneath.
  (function drawGrid() {
    const g = document.getElementById('grid').getContext('2d');
    g.fillStyle = '#0a0d10';
    for (let y = 0; y < 64; y++) {
      for (let x = 0; x < 128; x++) g.fillRect(x * S, y * S, S - 1, S - 1);
    }
  })();

  function paint() {
    ctx.clearRect(0, 0, 128 * S, 64 * S);
    if (!on) return; // the screen is off
    const buf = gfx.buf;
    for (let y = 0; y < 64; y++) {
      ctx.fillStyle = colour.top && y < 16 ? colour.top : colour.on;
      const row = y * 128;
      for (let x = 0; x < 128; x++) {
        if (buf[row + x]) ctx.fillRect(x * S, y * S, S - 1, S - 1);
      }
    }
  }

  // Mood buttons, in the same order as the firmware's serial commands.
  const moodButtons = MOOD_NAMES.map((name, m) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.textContent = name[0].toUpperCase() + name.slice(1);
    b.setAttribute('aria-pressed', 'false');
    b.addEventListener('click', () => {
      rope.stop();
      if (on) brain.react(m, performance.now(), m === MOOD.ASLEEP ? 6000 : 3500);
    });
    moodBar.appendChild(b);
    return b;
  });

  document.getElementById('colours').addEventListener('click', (ev) => {
    const b = ev.target.closest('button');
    if (!b) return;
    colour = COLOURS[b.dataset.colour];
    for (const other of b.parentNode.children) other.setAttribute('aria-pressed', String(other === b));
    document.documentElement.style.setProperty('--glow', colour.glow);
    document.documentElement.style.setProperty('--glow-soft', colour.soft);
  });

  // The button wakes it when it's off; when it's on, Game Bot just notices the press.
  power.addEventListener('click', () => {
    const now = performance.now();
    rope.stop();
    if (on) brain.press(now);
    else switchOn(now);
  });

  play.addEventListener('click', () => {
    const now = performance.now();
    if (rope.active) {
      rope.stop();
      brain.react(MOOD.HAPPY, now, 2500);
      return;
    }
    if (!on) switchOn(now);
    brain.touch(false, now);
    rope.start(now);
    glass.focus({ preventScroll: true }); // so Space jumps
    glass.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
  });

  // Petting, or playing: the pointer or Space on the screen.
  function setTouch(down) {
    if (down && !on) return switchOn(performance.now()); // a pet wakes it, as on the device
    glass.classList.toggle('pressed', down && on);
    if (rope.active) rope.touch(down, performance.now());
    else if (on) brain.touch(down, performance.now());
  }
  glass.addEventListener('pointerdown', (ev) => {
    glass.setPointerCapture(ev.pointerId);
    setTouch(true);
  });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
    glass.addEventListener(type, () => setTouch(false));
  }
  glass.addEventListener('keydown', (ev) => {
    if (ev.code !== 'Space' && ev.code !== 'Enter') return;
    ev.preventDefault();
    if (!ev.repeat) setTouch(true);
  });
  glass.addEventListener('keyup', (ev) => {
    if (ev.code === 'Space' || ev.code === 'Enter') setTouch(false);
  });
  glass.addEventListener('blur', () => setTouch(false));

  let shown = null;
  function showStatus() {
    const label = rope.active ? (rope.over ? 'over' : 'playing') : !on ? 'off' : brain.mood === MOOD.LOVE ? 'in love' : MOOD_NAMES[brain.mood];
    if (label === shown) return;
    shown = label;
    const playing = rope.active;
    play.textContent = playing ? 'Stop playing' : 'Play Skip rope';
    play.setAttribute('aria-pressed', String(playing));
    hint.textContent = playing
      ? (rope.over ? 'Tap to switch, hold to pick.' : 'Tap the screen (or Space) to jump as the rope comes down.')
      : 'Press and hold the screen (or Space) to pet. Keep going for hearts.';
    glass.setAttribute('aria-label', playing ? 'Skip rope: press to jump' : 'Pet Game Bot: press and hold');
    if (playing) status.innerHTML = rope.over ? 'Score <b>' + rope.score + '</b>, best <b>' + rope.best + '</b>' : 'Playing <b>Skip rope</b>';
    else status.innerHTML = on ? 'Game Bot is <b>' + label + '</b>' : 'Game Bot is <b>off</b>. Pet it to wake it.';
    power.dataset.on = String(on);
    moodButtons.forEach((b, m) => b.setAttribute('aria-pressed', String(on && !playing && m === brain.mood)));
  }

  function frame(now) {
    if (rope.active) {
      rope.update(now);
      if (rope.active) rope.draw(gfx, now);
      else brain.react(rope.newBest ? MOOD.LOVE : MOOD.HAPPY, now, 2500); // back to the eyes
    } else if (on) {
      brain.tick(now);
      eyes.update(now);
      eyes.draw(gfx, now);
      if (brain.isOff(now)) on = false; // fully asleep: the device powers down here
    }
    paint();
    showStatus();
    requestAnimationFrame(frame);
  }

  switchOn(performance.now());
  requestAnimationFrame(frame);
})();
