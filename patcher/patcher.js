// Applies the CW patch to the user's own copy of Icom's 1.42. No network, no dependencies.
"use strict";

const BODY_LENGTH = 0x1002c, BODY = 0x10030, SLOT_END = 0x21002c;
const WINDOW = 4096, FIRST = 0xfee, MIN = 3, MAX = 18, CHAIN = 128;

function sha256(data) {
  const primes = [], K = [], H = [];
  for (let n = 2; primes.length < 64; n++) if (primes.every(p => n % p)) primes.push(n);
  const fraction = x => Math.floor((x - Math.floor(x)) * 2 ** 32) | 0;
  primes.forEach((p, i) => { K.push(fraction(Math.cbrt(p))); if (i < 8) H.push(fraction(Math.sqrt(p))); });
  const padded = new Uint8Array((data.length + 72) & ~63), view = new DataView(padded.buffer);
  padded.set(data);
  padded[data.length] = 0x80;
  view.setUint32(padded.length - 8, Math.floor(data.length / 2 ** 29));
  view.setUint32(padded.length - 4, data.length << 3 >>> 0);
  const w = new Int32Array(64), turn = (x, n) => x >>> n | x << 32 - n;
  for (let at = 0; at < padded.length; at += 64) {
    for (let i = 0; i < 64; i++) {
      if (i < 16) { w[i] = view.getInt32(at + i * 4); continue; }
      const a = w[i - 15], b = w[i - 2];
      w[i] = w[i - 16] + (turn(a, 7) ^ turn(a, 18) ^ a >>> 3) + w[i - 7] + (turn(b, 17) ^ turn(b, 19) ^ b >>> 10);
    }
    let [a, b, c, d, e, f, g, h] = H;
    for (let i = 0; i < 64; i++) {
      const t1 = h + (turn(e, 6) ^ turn(e, 11) ^ turn(e, 25)) + (e & f ^ ~e & g) + K[i] + w[i] | 0;
      const t2 = (turn(a, 2) ^ turn(a, 13) ^ turn(a, 22)) + (a & b ^ a & c ^ b & c) | 0;
      h = g; g = f; f = e; e = d + t1 | 0; d = c; c = b; b = a; a = t1 + t2 | 0;
    }
    [a, b, c, d, e, f, g, h].forEach((x, i) => { H[i] = H[i] + x | 0; });
  }
  return H.map(x => (x >>> 0).toString(16).padStart(8, "0")).join("");
}

function decompress(data, start, length) {
  const out = new Uint8Array(length), ring = new Uint8Array(WINDOW);
  let cursor = FIRST, control = 0, at = start, n = 0;
  const emit = b => { out[n++] = b; ring[cursor] = b; cursor = cursor + 1 & 4095; };
  while (n < length) {
    control >>= 1;
    if (!(control & 0x100)) control = data[at++] | 0xff00;
    if (control & 1) { emit(data[at++]); continue; }
    const low = data[at++], high = data[at++], from = low | (high & 0xf0) << 4;
    for (let i = 0; i < (high & 15) + MIN && n < length; i++) emit(ring[from + i & 4095]);
    if (at > data.length) throw new Error("The firmware data ended early.");
  }
  return out;
}

// Same choices as Homebrew's lzss.py, so the output is byte for byte the same as the Linux build.
function compress(data) {
  const n = data.length, out = new Uint8Array(n + (n >> 3) + 2);
  const last = new Int32Array(1 << 24), before = new Int32Array(n);   // positions are stored + 1
  const key = i => data[i] | data[i + 1] << 8 | data[i + 2] << 16;
  let size = 0, control = 0, bit = 8, i = 0;
  while (i < n) {
    let best = 0, from = 0;
    if (i + MIN <= n) {
      const limit = Math.min(MAX, n - i);
      let p = last[key(i)];
      for (let tries = CHAIN; p && tries && i - p + 1 < WINDOW; p = before[p - 1], tries--) {
        let length = MIN;
        while (length < limit && data[p - 1 + length] === data[i + length]) length++;
        if (length > best) { best = length; from = p - 1; if (best === MAX) break; }
      }
    }
    if (bit === 8) { control = size++; out[control] = 0; bit = 0; }
    const step = best || 1;
    if (best) {
      const ring = FIRST + from & 4095;
      out[size++] = ring & 255;
      out[size++] = ring >> 4 & 0xf0 | best - MIN;
    } else {
      out[control] |= 1 << bit;
      out[size++] = data[i];
    }
    bit++;
    for (const end = i + step; i < end; i++) {
      if (i + MIN <= n) { const k = key(i); before[i] = last[k]; last[k] = i + 1; }
    }
  }
  return out.subarray(0, size);
}

const unbase64 = text => Uint8Array.from(atob(text), c => c.charCodeAt(0));

function applyPatch(stock, patch) {
  const hash = sha256(stock);
  if (hash === patch.result) throw new Error("This file already has the CW decoder. Use Icom's original file.");
  if (stock[0] === 0x50 && stock[1] === 0x4b) throw new Error("This is a ZIP file. Unzip it first, then choose 7300_142.dat.");
  if (hash !== patch.stock) {
    throw new Error("This is not Icom's 7300_142.dat, or the file is damaged. " +
      "Only version 1.42 for the original IC-7300 can be used.");
  }
  const view = new DataView(stock.buffer, stock.byteOffset, stock.length);
  const old = decompress(stock, BODY, view.getUint32(BODY_LENGTH, true));
  const added = unbase64(patch.loader);
  const body = new Uint8Array(patch.loaderAt + added.length);
  body.set(old);
  for (const [to, from, length] of patch.copy) body.set(old.subarray(from, from + length), to);
  for (const [at, data] of patch.write) body.set(unbase64(data), at);
  body.set(added, patch.loaderAt);

  const packed = compress(body);
  if (BODY + packed.length > SLOT_END) throw new Error("The patched firmware does not fit.");
  const out = stock.slice();
  new DataView(out.buffer).setUint32(BODY_LENGTH, body.length, true);
  out.fill(0, BODY, SLOT_END);
  out.set(packed, BODY);
  out.set(unbase64(patch.checksum), patch.checksumAt);
  if (sha256(out) !== patch.result) throw new Error("The finished file failed its check, so it was not saved.");
  return out;
}

if (typeof module !== "undefined") module.exports = { sha256, decompress, compress, applyPatch };
