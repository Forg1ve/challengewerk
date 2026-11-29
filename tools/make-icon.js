'use strict';
// Erzeugt assets/icon.png (256x256, goldene Raute) ohne Abhaengigkeiten.
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const N = 256, px = Buffer.alloc(N * N * 4);
const box = (x, y, cx, cy, hw, hh, r) => { const dx = Math.abs(x - cx) - hw + r, dy = Math.abs(y - cy) - hh + r; return Math.min(Math.max(dx, dy), 0) + Math.hypot(Math.max(dx, 0), Math.max(dy, 0)) - r; };
const cov = d => Math.max(0, Math.min(1, 0.5 - d));
function blend(i, r, g, b, a) {
  const o = px[i + 3] / 255, na = a + o * (1 - a); if (na <= 0) return;
  px[i] = (r * a + px[i] * o * (1 - a)) / na; px[i + 1] = (g * a + px[i + 1] * o * (1 - a)) / na; px[i + 2] = (b * a + px[i + 2] * o * (1 - a)) / na; px[i + 3] = na * 255;
}
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  const i = (y * N + x) * 4, X = x + .5, Y = y + .5, t = (X + Y) / (2 * N);
  blend(i, 16 + 20 * t, 24 + 30 * t, 40 + 40 * t, cov(box(X, Y, 128, 128, 116, 116, 52)));
  // Raute (Challenge-Kristall): gold aussen, tuerkis innen
  const r = (Math.abs(X - 128) + Math.abs(Y - 128)) / Math.SQRT2;
  blend(i, 200 + 40 * (1 - t), 170 + 30 * (1 - t), 110, cov(r - 62));
  blend(i, 10, 200, 185, cov(r - 30));
}
const crc = b => { let c = ~0; for (const v of b) { c ^= v; for (let k = 0; k < 8; k++) c = c >>> 1 ^ (0xEDB88320 & -(c & 1)); } return ~c >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
const raw = Buffer.alloc(N * (N * 4 + 1));
for (let y = 0; y < N; y++) px.copy(raw, y * (N * 4 + 1) + 1, y * N * 4, (y + 1) * N * 4);
const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(N, 0); ihdr.writeUInt32BE(N, 4); ihdr[8] = 8; ihdr[9] = 6;
const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
fs.mkdirSync(path.join(__dirname, '..', 'assets'), { recursive: true });
fs.writeFileSync(path.join(__dirname, '..', 'assets', 'icon.png'), png);
console.log('assets/icon.png geschrieben');
