// A port of the Adafruit_GFX drawing routines the firmware uses, drawing into a
// 1-bit 128x64 framebuffer like the SSD1306's. Same algorithms, same pixels.
(function () {
  'use strict';

  const W = 128;
  const H = 64;

  class Gfx {
    constructor() {
      this.width = W;
      this.height = H;
      this.buf = new Uint8Array(W * H);
    }

    fillScreen(c) {
      this.buf.fill(c);
    }

    drawPixel(x, y, c) {
      if (x < 0 || y < 0 || x >= W || y >= H) return;
      this.buf[y * W + x] = c;
    }

    drawFastVLine(x, y, h, c) {
      for (let i = 0; i < h; i++) this.drawPixel(x, y + i, c);
    }

    drawFastHLine(x, y, w, c) {
      for (let i = 0; i < w; i++) this.drawPixel(x + i, y, c);
    }

    fillRect(x, y, w, h, c) {
      for (let i = x; i < x + w; i++) this.drawFastVLine(i, y, h, c);
    }

    drawLine(x0, y0, x1, y1, c) {
      const steep = Math.abs(y1 - y0) > Math.abs(x1 - x0);
      let t;
      if (steep) {
        t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
      }
      if (x0 > x1) {
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
      }
      const dx = x1 - x0;
      const dy = Math.abs(y1 - y0);
      let err = Math.trunc(dx / 2);
      const ystep = y0 < y1 ? 1 : -1;
      for (; x0 <= x1; x0++) {
        if (steep) this.drawPixel(y0, x0, c);
        else this.drawPixel(x0, y0, c);
        err -= dy;
        if (err < 0) {
          y0 += ystep;
          err += dx;
        }
      }
    }

    fillCircle(x0, y0, r, c) {
      this.drawFastVLine(x0, y0 - r, 2 * r + 1, c);
      this.fillCircleHelper(x0, y0, r, 3, 0, c);
    }

    fillCircleHelper(x0, y0, r, corners, delta, c) {
      let f = 1 - r;
      let ddFx = 1;
      let ddFy = -2 * r;
      let x = 0;
      let y = r;
      let px = x;
      let py = y;
      delta++;
      while (x < y) {
        if (f >= 0) {
          y--;
          ddFy += 2;
          f += ddFy;
        }
        x++;
        ddFx += 2;
        f += ddFx;
        if (x < y + 1) {
          if (corners & 1) this.drawFastVLine(x0 + x, y0 - y, 2 * y + delta, c);
          if (corners & 2) this.drawFastVLine(x0 - x, y0 - y, 2 * y + delta, c);
        }
        if (y !== py) {
          if (corners & 1) this.drawFastVLine(x0 + py, y0 - px, 2 * px + delta, c);
          if (corners & 2) this.drawFastVLine(x0 - py, y0 - px, 2 * px + delta, c);
          py = y;
        }
        px = x;
      }
    }

    fillRoundRect(x, y, w, h, r, c) {
      const maxR = Math.trunc((w < h ? w : h) / 2);
      if (r > maxR) r = maxR;
      this.fillRect(x + r, y, w - 2 * r, h, c);
      this.fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, c);
      this.fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, c);
    }

    drawRect(x, y, w, h, c) {
      this.drawFastHLine(x, y, w, c);
      this.drawFastHLine(x, y + h - 1, w, c);
      this.drawFastVLine(x, y, h, c);
      this.drawFastVLine(x + w - 1, y, h, c);
    }

    drawCircleHelper(x0, y0, r, corner, c) {
      let f = 1 - r;
      let ddFx = 1;
      let ddFy = -2 * r;
      let x = 0;
      let y = r;
      while (x < y) {
        if (f >= 0) {
          y--;
          ddFy += 2;
          f += ddFy;
        }
        x++;
        ddFx += 2;
        f += ddFx;
        if (corner & 4) { this.drawPixel(x0 + x, y0 + y, c); this.drawPixel(x0 + y, y0 + x, c); }
        if (corner & 2) { this.drawPixel(x0 + x, y0 - y, c); this.drawPixel(x0 + y, y0 - x, c); }
        if (corner & 8) { this.drawPixel(x0 - y, y0 + x, c); this.drawPixel(x0 - x, y0 + y, c); }
        if (corner & 1) { this.drawPixel(x0 - y, y0 - x, c); this.drawPixel(x0 - x, y0 - y, c); }
      }
    }

    drawRoundRect(x, y, w, h, r, c) {
      this.drawFastHLine(x + r, y, w - 2 * r, c);
      this.drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
      this.drawFastVLine(x, y + r, h - 2 * r, c);
      this.drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
      this.drawCircleHelper(x + r, y + r, r, 1, c);
      this.drawCircleHelper(x + w - r - 1, y + r, r, 2, c);
      this.drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, c);
      this.drawCircleHelper(x + r, y + h - r - 1, r, 8, c);
    }

    // Text in the device's font, with nothing drawn behind it.
    text(s, x, y, size, c) {
      for (let n = 0; n < s.length; n++) {
        const glyph = (s.charCodeAt(n) - 32) * 5;
        for (let i = 0; i < 5; i++) {
          for (let j = 0; j < 8; j++) {
            if ((window.FONT_5X7[glyph + i] >> j) & 1) {
              this.fillRect(x + (n * 6 + i) * size, y + j * size, size, size, c);
            }
          }
        }
      }
    }

    fillTriangle(x0, y0, x1, y1, x2, y2, c) {
      let t;
      // Sort by y so y0 <= y1 <= y2.
      if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
      if (y1 > y2) { t = y2; y2 = y1; y1 = t; t = x2; x2 = x1; x1 = t; }
      if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

      if (y0 === y2) {
        let a = x0;
        let b = x0;
        if (x1 < a) a = x1;
        else if (x1 > b) b = x1;
        if (x2 < a) a = x2;
        else if (x2 > b) b = x2;
        this.drawFastHLine(a, y0, b - a + 1, c);
        return;
      }

      const dx01 = x1 - x0, dy01 = y1 - y0;
      const dx02 = x2 - x0, dy02 = y2 - y0;
      const dx12 = x2 - x1, dy12 = y2 - y1;
      let sa = 0;
      let sb = 0;
      let y, a, b;
      // Upper half. A flat-bottomed triangle includes scanline y1 here; otherwise the lower half draws it.
      const last = y1 === y2 ? y1 : y1 - 1;
      for (y = y0; y <= last; y++) {
        a = x0 + Math.trunc(sa / dy01);
        b = x0 + Math.trunc(sb / dy02);
        sa += dx01;
        sb += dx02;
        if (a > b) { t = a; a = b; b = t; }
        this.drawFastHLine(a, y, b - a + 1, c);
      }
      sa = dx12 * (y - y1);
      sb = dx02 * (y - y0);
      for (; y <= y2; y++) {
        a = x1 + Math.trunc(sa / dy12);
        b = x0 + Math.trunc(sb / dy02);
        sa += dx12;
        sb += dx02;
        if (a > b) { t = a; a = b; b = t; }
        this.drawFastHLine(a, y, b - a + 1, c);
      }
    }
  }

  window.Gfx = Gfx;
})();
