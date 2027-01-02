// SPDX-License-Identifier: GPL-3.0-or-later
// The Multiverb editor: reverb selector, knobs, on/off and MIDI channel. Used by both
// the web and the mobile page; the layout follows the screen width.
import {EditorState} from './state.js';
import {openDevice} from './device.js';
import {target} from './target.js';
import {GROUPS, MODES, PARAMS, P, formatValue, fromTravel, layout, toTravel} from './protocol.js';

const SVG = 'http://www.w3.org/2000/svg';
const START = -135, SWEEP = 270;   // the knob's travel, degrees from 12 o'clock

function el(tag, cls, text) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text != null) e.textContent = text;
  return e;
}

function svg(tag, attrs) {
  const e = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  return e;
}

function polar(deg, r) {
  const a = (deg - 90) * Math.PI / 180;
  return [50 + r * Math.cos(a), 50 + r * Math.sin(a)];
}

function arcPath(r) {
  const [x0, y0] = polar(START, r), [x1, y1] = polar(START + SWEEP, r);
  return `M ${x0.toFixed(2)} ${y0.toFixed(2)} A ${r} ${r} 0 1 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
}

// One detent of the mouse wheel or an arrow key, as on the box.
function nudge(p, v, dir) {
  if (p === P.rate) return fromTravel(p, toTravel(p, v) + dir / 32);
  const step = p === P.predelay ? (v + (dir > 0 ? 0 : -1) >= 50 ? 5 : 1)
    : p === P.size ? 0.02 : PARAMS[p].step;
  const d = PARAMS[p];
  const n = Math.round(v / step) * step + dir * step;
  return Math.max(d.min, Math.min(d.max, Math.round(n / d.step) * d.step));
}

class Knob {
  constructor(state) {
    this.state = state;
    this.p = P.mix;
    this.root = el('div', 'knob');
    this.root.tabIndex = 0;
    this.root.setAttribute('role', 'slider');
    const s = svg('svg', {viewBox: '0 0 100 100', 'aria-hidden': 'true'});
    s.append(svg('path', {d: arcPath(40), class: 'knob-track', pathLength: 100}));
    this.arc = svg('path', {d: arcPath(40), class: 'knob-arc', pathLength: 100});
    s.append(this.arc);
    s.append(svg('circle', {cx: 50, cy: 50, r: 29, class: 'knob-cap'}));
    this.pointer = svg('line', {x1: 50, y1: 30, x2: 50, y2: 23, class: 'knob-pointer'});
    s.append(this.pointer);
    this.value = el('div', 'knob-value');
    this.num = el('span', 'knob-num');
    this.unit = el('span', 'knob-unit');
    this.value.append(this.num, this.unit);
    this.label = el('div', 'knob-label');
    const face = el('div', 'knob-face');
    face.append(s, this.value);
    this.root.append(face, this.label);
    this.#bind();
  }

  #set(v) { this.state.setValue(this.p, v); }

  #bind() {
    let startY = 0, startT = 0, id = null;
    this.root.addEventListener('pointerdown', e => {
      if (!this.state.ready) return;
      id = e.pointerId;
      this.root.setPointerCapture(id);
      startY = e.clientY;
      startT = toTravel(this.p, this.state.values[this.p]);
      this.state.held.add(this.p);
      this.root.classList.add('active');
      e.preventDefault();
    });
    this.root.addEventListener('pointermove', e => {
      if (e.pointerId !== id) return;
      const range = e.shiftKey ? 1200 : 220;   // pixels for the whole travel (Shift: fine)
      this.#set(fromTravel(this.p, startT + (startY - e.clientY) / range));
    });
    const end = e => {
      if (e.pointerId !== id) return;
      id = null;
      this.state.held.delete(this.p);
      this.root.classList.remove('active');
    };
    this.root.addEventListener('pointerup', end);
    this.root.addEventListener('pointercancel', end);
    this.root.addEventListener('wheel', e => {
      if (!this.state.ready) return;
      e.preventDefault();
      this.#set(nudge(this.p, this.state.values[this.p], e.deltaY < 0 ? 1 : -1));
    }, {passive: false});
    this.root.addEventListener('keydown', e => {
      if (!this.state.ready) return;
      const dir = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10}[e.key];
      if (!dir) return;
      e.preventDefault();
      let v = this.state.values[this.p];
      for (let k = 0; k < Math.abs(dir); ++k) v = nudge(this.p, v, Math.sign(dir));
      this.#set(v);
    });
  }

  show(p) {
    this.p = p;
    const d = PARAMS[p], v = this.state.values[p], t = toTravel(p, v);
    const name = d.name;
    this.label.textContent = name;
    this.num.textContent = formatValue(p, v);
    this.unit.textContent = d.unit;
    this.arc.style.strokeDasharray = `${(t * 100).toFixed(2)} 100`;
    this.pointer.setAttribute('transform', `rotate(${(START + SWEEP * t).toFixed(1)} 50 50)`);
    this.root.setAttribute('aria-label', name);
    this.root.setAttribute('aria-valuemin', d.min);
    this.root.setAttribute('aria-valuemax', d.max);
    this.root.setAttribute('aria-valuenow', v);
    this.root.setAttribute('aria-valuetext', `${formatValue(p, v)} ${d.unit}`.trim());
  }
}

export function mountEditor(root) {
  const state = new EditorState();
  const demo = new URLSearchParams(location.search).get('demo') === '1';

  // Header: logo, name, connection.
  const top = el('header', 'mv-top');
  const logo = el('img', 'mv-logo');
  logo.src = '../assets/icon.png';
  logo.alt = '';
  const brand = el('div', 'mv-brand');
  brand.append(el('h1', null, 'Multiverb'), el('span', 'mv-sub', 'Reverb editor'));
  const conn = el('div', 'mv-conn');
  const status = el('span', 'mv-status', 'Not connected');
  status.setAttribute('role', 'status');
  const connect = el('button', 'mv-button', 'Connect');
  connect.type = 'button';
  conn.append(status, connect);
  top.append(logo, brand, conn);

  // Reverb selector.
  const reverbs = el('section', 'mv-reverbs');
  reverbs.setAttribute('aria-label', 'Reverb');
  const chips = [];
  for (const g of GROUPS) {
    const group = el('div', 'mv-group');
    group.append(el('h2', null, g.name));
    const row = el('div', 'mv-chips');
    for (const m of g.modes) {
      const b = el('button', 'mv-chip', MODES[m]);
      b.type = 'button';
      b.addEventListener('click', () => state.ready && state.setMode(m));
      chips[m] = b;
      row.append(b);
    }
    group.append(row);
    reverbs.append(group);
  }

  // The panel: the reverb's name, on/off, and the knobs.
  const panel = el('section', 'mv-panel');
  const head = el('div', 'mv-panel-head');
  const title = el('h2', 'mv-title');
  const bypass = el('button', 'mv-bypass', 'On');
  bypass.type = 'button';
  bypass.addEventListener('click', () => state.ready && state.setOn(!state.on));
  head.append(title, bypass);
  const knobsEl = el('div', 'mv-knobs');
  const knobs = [];
  for (let k = 0; k < 8; ++k) {
    knobs.push(new Knob(state));
    knobsEl.append(knobs[k].root);
  }
  panel.append(head, knobsEl);

  // Footer: MIDI channel and a note.
  const foot = el('footer', 'mv-foot');
  const chLabel = el('label', 'mv-channel', 'MIDI channel ');
  const ch = el('select');
  ch.append(new Option('Omni', '0'));
  for (let c = 1; c <= 16; ++c) ch.append(new Option(String(c), String(c)));
  ch.addEventListener('change', () => state.setChannel(Number(ch.value)));
  chLabel.append(ch);
  foot.append(chLabel, el('span', 'mv-note', 'Every change is saved on the Box automatically.'));

  root.append(top, reverbs, panel, foot);

  function render() {
    const ready = state.ready;
    root.classList.toggle('offline', !ready);
    root.classList.toggle('bypassed', ready && !state.on);
    chips.forEach((b, m) => {
      b.classList.toggle('selected', m === state.mode);
      b.setAttribute('aria-pressed', m === state.mode ? 'true' : 'false');
      b.disabled = !ready;
    });
    title.textContent = MODES[state.mode];
    bypass.textContent = state.on ? 'On' : 'Bypass';
    bypass.classList.toggle('off', !state.on);
    bypass.disabled = !ready;
    bypass.setAttribute('aria-pressed', state.on ? 'true' : 'false');
    const order = layout(state.mode);
    knobs.forEach((k, i) => {
      k.root.hidden = i >= order.length;
      if (i < order.length) k.show(order[i]);
    });
    ch.value = String(state.channel);
    ch.disabled = !ready;
  }
  state.addEventListener('change', render);
  state.addEventListener('error', e => { status.textContent = e.detail.message; });
  render();

  let opening = false, device = null;
  async function open() {
    if (opening || state.connected) return;
    opening = true;
    connect.disabled = true;
    status.textContent = 'Connecting…';
    try {
      device = await openDevice(target, b => state.receive(b), () => {
        state.disconnect();
        status.textContent = 'Disconnected';
        connect.hidden = !!window.CreatorHost;
      });
      await state.attach(device);
      status.textContent = device.transport === 'demo' ? 'Demo' : 'Connected';
      connect.hidden = true;
    } catch (e) {
      device?.close();
      state.disconnect();
      status.textContent = e.message;
    } finally {
      opening = false;
      connect.disabled = false;
    }
  }
  connect.addEventListener('click', open);

  if (window.CreatorHost) {
    // The companion app connects the Box; follow it.
    connect.hidden = true;
    window.addEventListener('creatorstatechange', e => {
      if (e.detail.connected) open();
      else { device?.close(); state.disconnect(); status.textContent = 'Connect your Box in the companion app.'; }
    });
    window.creator.connection().then(s => { if (s.connected) open(); });
  }
  if (demo) open();
}
