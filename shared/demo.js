// SPDX-License-Identifier: GPL-3.0-or-later
// ?demo=1: a pretend Multiverb box in the page, speaking the same SysEx as the real one.
import {CMD, PARAMS, SX_ID, SX_VERSION, decodeRequest} from './protocol.js';

export function openDemo(onMessage) {
  const values = [];
  for (let m = 0; m < 14; ++m) {
    values[m] = {};
    for (let p = 1; p <= 8; ++p) values[m][p] = PARAMS[p].def;
  }
  const box = {mode: 0, on: true, channel: 0};
  function state() {
    const b = [0xf0, ...SX_ID, SX_VERSION, CMD.state, box.mode, box.on ? 1 : 0, box.channel];
    for (let p = 1; p <= 8; ++p) {
      const u = Math.round(values[box.mode][p] * 100);
      b.push(u & 0x7f, (u >> 7) & 0x7f, (u >> 14) & 0x7f);
    }
    b.push(0xf7);
    setTimeout(() => onMessage(new Uint8Array(b)), 15);
  }
  return {
    transport: 'demo',
    async send(bytes) {
      const r = decodeRequest(bytes);
      if (!r) return;
      const d = r.data;
      if (r.cmd === CMD.set && d[0] >= 1 && d[0] <= 8) {
        const p = PARAMS[d[0]];
        values[box.mode][d[0]] = Math.max(p.min, Math.min(p.max, (d[1] | (d[2] << 7) | (d[3] << 14)) / 100));
      } else if (r.cmd === CMD.mode && d[0] < 14) {
        box.mode = d[0];
      } else if (r.cmd === CMD.on) {
        box.on = d[0] !== 0;
      } else if (r.cmd === CMD.channel) {
        box.channel = Math.min(16, d[0]);
      }
      state();
    },
    close() {},
  };
}
