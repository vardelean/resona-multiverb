// SPDX-License-Identifier: GPL-3.0-or-later
// The Multiverb App's editor protocol (SysEx) and what the editor needs to know about the
// reverbs and their controls. Keep in step with ../../src/app.cpp and ../../../dsp/src/params.h.
//
//   F0 7D 4D 56 <version> <command> <data...> F7
//   editor -> box: 01 hello | 02 p v0 v1 v2 (set) | 03 m (reverb) | 04 b (on) | 05 c (channel)
//   box -> editor: 10 m on ch, then parameters 1..8 as v0 v1 v2 (value x 100, 7 bits each)

export const SX_ID = [0x7d, 0x4d, 0x56];
export const SX_VERSION = 1;
export const CMD = Object.freeze({hello: 0x01, set: 0x02, mode: 0x03, on: 0x04, channel: 0x05, state: 0x10});

export const MODES = [
  'Warm Plate', 'Long Plate', 'Short Plate', 'Silver Plate', 'Small Room', 'Large Room',
  'Studio', 'Hall', 'Large Hall', 'Cavern', 'Slapback', 'Spring', 'Cloud', 'Shimmer'];
export const SHIMMER = 13;
export const GROUPS = [
  {name: 'Plates', modes: [0, 1, 2, 3]},
  {name: 'Rooms & Halls', modes: [4, 5, 6, 7, 8, 9, 10]},
  {name: 'Special', modes: [11, 12, 13]},
];

// Parameters 1..8, as in params.h (0 is MODE). step: the knob's resolution; log: RATE.
export const PARAMS = {
  1: {key: 'predelay', name: 'Pre-delay', min: 0, max: 300, def: 0, unit: 'ms', decimals: 0, step: 1},
  2: {key: 'decay', name: 'Decay', min: 0, max: 10, def: 7.1, unit: '', decimals: 1, step: 0.1},
  3: {key: 'size', name: 'Size', min: 0.5, max: 2, def: 1.34, unit: '×', decimals: 2, step: 0.01},
  4: {key: 'mix', name: 'Mix', min: 0, max: 100, def: 20, unit: '%', decimals: 0, step: 1},
  5: {key: 'hf', name: 'HF Damp', min: 0, max: 10, def: 4.8, unit: '', decimals: 1, step: 0.1},
  6: {key: 'lf', name: 'LF Damp', min: 0, max: 10, def: 7.7, unit: '', decimals: 1, step: 0.1},
  7: {key: 'motion', name: 'Motion', min: 0, max: 10, def: 6.7, unit: '', decimals: 1, step: 0.1},
  8: {key: 'rate', name: 'Rate', min: 0.25, max: 4, def: 1, unit: '×', decimals: 2, step: 0.01, log: true},
};
export const P = Object.freeze({predelay: 1, decay: 2, size: 3, mix: 4, hf: 5, lf: 6, motion: 7, rate: 8});

// The order the controls are shown in, as on the box (Shimmer brings its own two forward).
export function layout(mode) {
  return mode === SHIMMER
    ? [P.mix, P.decay, P.lf, P.hf, P.size, P.predelay, P.motion, P.rate]
    : [P.mix, P.decay, P.size, P.predelay, P.hf, P.lf, P.motion, P.rate];
}

export function label(mode, p) {
  if (mode === SHIMMER && p === P.hf) return 'Air';
  if (mode === SHIMMER && p === P.lf) return 'Shimmer';
  return PARAMS[p].name;
}

const frame = (cmd, data = []) => [0xf0, ...SX_ID, SX_VERSION, cmd, ...data, 0xf7];

export const encodeHello = () => frame(CMD.hello);
export const encodeMode = m => frame(CMD.mode, [m & 0x7f]);
export const encodeOn = on => frame(CMD.on, [on ? 1 : 0]);
export const encodeChannel = ch => frame(CMD.channel, [Math.max(0, Math.min(16, ch))]);
export function encodeSet(p, value) {
  const u = Math.max(0, Math.round(value * 100));
  return frame(CMD.set, [p, u & 0x7f, (u >> 7) & 0x7f, (u >> 14) & 0x7f]);
}

function isOurs(b) {
  return b.length >= 7 && b[0] === 0xf0 && b[b.length - 1] === 0xf7 &&
    b[1] === SX_ID[0] && b[2] === SX_ID[1] && b[3] === SX_ID[2] && b[4] === SX_VERSION;
}

// The box's state message, or null for anything else.
export function decodeState(b) {
  if (!isOurs(b) || b[5] !== CMD.state || b.length < 7 + 3 + 3 * 8) return null;
  const values = {};
  for (let p = 1; p <= 8; ++p) {
    const o = 9 + 3 * (p - 1);
    values[p] = (b[o] | (b[o + 1] << 7) | (b[o + 2] << 14)) / 100;
  }
  return {mode: b[6], on: b[7] !== 0, channel: b[8], values};
}

// An editor -> box message, for the demo box: {cmd, data} or null.
export function decodeRequest(b) {
  if (!isOurs(b)) return null;
  return {cmd: b[5], data: Array.from(b.slice(6, b.length - 1))};
}

// Knob travel 0..1 <-> value (RATE on a log scale), and the value as text.
export function toTravel(p, v) {
  const d = PARAMS[p];
  const t = d.log ? Math.log(v / d.min) / Math.log(d.max / d.min) : (v - d.min) / (d.max - d.min);
  return Math.max(0, Math.min(1, t));
}
export function fromTravel(p, t) {
  const d = PARAMS[p];
  t = Math.max(0, Math.min(1, t));
  const v = d.log ? d.min * Math.pow(d.max / d.min, t) : d.min + t * (d.max - d.min);
  return Math.max(d.min, Math.min(d.max, Math.round(v / d.step) * d.step));
}
export const formatValue = (p, v) => v.toFixed(PARAMS[p].decimals);
