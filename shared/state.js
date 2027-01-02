// SPDX-License-Identifier: GPL-3.0-or-later
// What the editor knows about the box. The box's state messages are the truth; local changes
// show at once and are sent at most every SEND_MS, the latest value per control.
import {PARAMS, decodeState, encodeChannel, encodeHello, encodeMode, encodeOn, encodeSet} from './protocol.js';

const SEND_MS = 25;
const HELLO_TIMEOUT_MS = 3000;

export class EditorState extends EventTarget {
  connected = false;
  ready = false;          // the box has answered with its state
  transport = null;
  mode = 0;
  on = true;
  channel = 0;
  values = {};
  held = new Set();       // controls being dragged: the box's echo does not move them
  #queue = new Map();
  #timer = null;
  #hello = null;

  constructor() {
    super();
    for (let p = 1; p <= 8; ++p) this.values[p] = PARAMS[p].def;
  }

  #changed() { this.dispatchEvent(new Event('change')); }

  receive(bytes) {
    const s = decodeState(bytes);
    if (!s) return;
    this.mode = s.mode;
    this.on = s.on;
    this.channel = s.channel;
    for (let p = 1; p <= 8; ++p) {
      if (!this.held.has(p) && !this.#queue.has(p)) this.values[p] = s.values[p];
    }
    this.ready = true;
    this.#hello?.resolve();
    this.#hello = null;
    this.#changed();
  }

  // Say hello and wait for the box's first state.
  async attach(transport) {
    this.transport = transport;
    this.connected = true;
    const answered = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#hello = null;
        reject(Error('The Box did not answer. Install Multiverb App 0.4.0 or later on it.'));
      }, HELLO_TIMEOUT_MS);
      this.#hello = {resolve: () => { clearTimeout(timer); resolve(); }};
    });
    await this.#send(encodeHello());
    return answered;
  }

  async #send(bytes) {
    if (!this.connected || !this.transport) return;
    try {
      await this.transport.send(bytes);
    } catch (e) {
      this.dispatchEvent(new CustomEvent('error', {detail: e}));
    }
  }

  #flush() {
    this.#timer = null;
    for (const [p, v] of this.#queue) this.#send(encodeSet(p, v));
    this.#queue.clear();
  }

  setValue(p, v) {
    this.values[p] = v;
    this.#queue.set(p, v);
    if (!this.#timer) this.#timer = setTimeout(() => this.#flush(), SEND_MS);
    this.#changed();
  }

  setMode(m) {
    if (m === this.mode) return;
    this.mode = m;
    this.#send(encodeMode(m));
    this.#changed();
  }

  setOn(on) {
    this.on = on;
    this.#send(encodeOn(on));
    this.#changed();
  }

  setChannel(ch) {
    this.channel = ch;
    this.#send(encodeChannel(ch));
    this.#changed();
  }

  disconnect() {
    clearTimeout(this.#timer);
    this.#timer = null;
    this.#queue.clear();
    this.connected = false;
    this.ready = false;
    this.transport = null;
    this.#changed();
  }
}
