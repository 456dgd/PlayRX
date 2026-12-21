// USB-TTL receivers share the existing /ws/events socket with OBS and the main UI.
import {$, $$, get, ask, esc, copy, every, obsIdle} from './arx.js';
import {t, html} from './i18n.js';

const listeners = new Set();
export function elrsEvent(receiver) {
  if (!obsIdle()) for (const push of listeners) push(receiver);
}

// Snapshots recover missed connect/disconnect events. Never let an older HTTP reply
// replace a newer stick position. If the server disappears, clear the last position.
function watchElrs(draw, accepts = () => true) {
  const updated = new Map(), live = new Map();
  let closed = false, lastSnapshot = -Infinity;
  function push(r) {
    if (!accepts(r.slot)) return;
    updated.set(r.slot, performance.now());
    if (r.live) live.set(r.slot, r);
    else live.delete(r.slot);
    draw(r);
  }
  listeners.add(push);
  async function refresh() {
    const start = performance.now();
    lastSnapshot = start;
    const {receivers} = await get('/api/elrs');
    if (closed || obsIdle() || performance.now() - start > 600) return;
    for (const r of receivers) if (!updated.has(r.slot) || updated.get(r.slot) < start) push(r);
  }
  const stop = every(250, async () => {
    // A stalled socket can still have a healthy HTTP server. Poll more often
    // only during a stall, so recovery never alternates a live and blank OSD.
    const now = performance.now();
    if (now - lastSnapshot >= 2000 || [...live.keys()].some(slot => now - updated.get(slot) > 220)) await refresh();
  });
  const watchdog = setInterval(() => {
    for (const [slot, r] of live) {
      if (obsIdle() || performance.now() - updated.get(slot) > 600) {
        live.delete(slot);
        draw({...r, live: false, stale: true, channels: []});
      }
    }
  }, 150);
  return {refresh, close() { closed = true; stop(); clearInterval(watchdog); listeners.delete(push); }};
}

// The same SVG works at thumbnail size and as a transparent OBS browser source.
// CRSF AETR channels: roll, pitch, throttle, yaw. Modes 1 and 2 swap vertical axes.
const pad = `<svg viewBox="0 0 100 100" aria-hidden="true">
  <rect x="1" y="1" width="98" height="98" rx="12" fill="#101014" fill-opacity=".68" stroke="#fff" stroke-opacity=".72" stroke-width="1.5"/>
  <path d="M9 50H91M50 9V91M30 47V53M70 47V53M47 30H53M47 70H53" fill="none" stroke="#fff" stroke-opacity=".55"/>
  <g class="stick-tip"><line x1="50" y1="50" stroke="var(--accent)" stroke-width="2.5"/>
    <circle r="6" fill="var(--accent)" stroke="#fff" stroke-width="1.8"/></g></svg>`;
const axes = mode => mode === 1 ? [3, 1, 0, 2] : [3, 2, 0, 1];
const position = v => Math.max(-1, Math.min(1, (v - 992) / (v < 992 ? 820 : 819)));

function sticks(root) {
  root.innerHTML = pad + pad;
  const dots = $$('circle', root), lines = $$('line', root);
  return r => {
    root.classList.toggle('idle', !r.live);
    if (!r.live) return;
    const order = axes(r.mode);
    for (let i = 0; i < 2; i++) {
      const x = (50 + 40 * position(r.channels[order[2*i]])).toFixed(1);
      const y = (50 - 40 * position(r.channels[order[2*i+1]])).toFixed(1);
      dots[i].setAttribute('cx', x);
      dots[i].setAttribute('cy', y);
      lines[i].setAttribute('x2', x);
      lines[i].setAttribute('y2', y);
    }
  };
}

export function stickOverlay(hostFor) {
  const layers = new Map();
  const watch = watchElrs(r => {
    const host = hostFor(r.slot);
    let layer = layers.get(r.slot);
    if (layer && (layer.root.parentElement !== host || !r.connected || !r.show || !r.live)) {
      layer.root.remove();
      layers.delete(r.slot);
      layer = null;
    }
    if (!host || !r.connected || !r.show || !r.live) return;
    if (!layer) {
      const root = document.createElement('div');
      root.className = 'stick-pair stick-overlay';
      root.setAttribute('aria-label', t('ELRS sticks'));
      layer = {root, draw: sticks(root)};
      layers.set(r.slot, layer);
      host.append(root);
    }
    if (r.demo && !layer.root.hasAttribute('data-demo')) layer.root.dataset.demo = t('Demo');
    if (!r.demo && layer.root.hasAttribute('data-demo')) layer.root.removeAttribute('data-demo');
    layer.draw(r);
  }, hostFor);
  return {close() { watch.close(); for (const layer of layers.values()) layer.root.remove(); }};
}

async function command(action, body) {
  const response = await fetch('/api/elrs/' + action, {
    method: 'POST', headers: {'X-PlayRX': '1', 'Content-Type': 'application/json'}, body: JSON.stringify(body)
  });
  const result = await response.json().catch(() => ({}));
  if (!response.ok || !result.ok) throw new Error(result.error ||
    (response.status === 403 ? t('Manage receivers on the Play RX computer.') : t('Receiver command failed.')));
}

const inUse = r => !!(r?.connected || r?.reconnecting);
function status(r) {
  if (!r || r.stale) return [t('Waiting for receiver status'), 'pill-warn'];
  if (r.reconnecting) return [t('Reconnecting'), 'pill-warn'];
  if (r.error) return [t('Serial port error'), 'pill-bad'];
  if (!r.connected) return [t('Disconnected'), ''];
  if (r.demo) return [t('Demo'), 'pill-accent'];
  if (r.live) return [t('RC signal'), 'pill-good'];
  return [r.age_ms < 0 ? t('Waiting for CRSF') : t('RC signal lost'), 'pill-warn'];
}

export function mountOsd(el, requested, usedSlots, onState) {
  const names = [t('Roll'), t('Pitch'), t('Throttle'), t('Yaw')];
  el.innerHTML = html`
    <div class="view-head"><h1>External OSD</h1><span class="sub">ELRS · USB-TTL · CRSF</span>
      <div class="spacer"></div><a class="btn btn-ghost" href="#/log">Log</a></div>
    <div class="osd-grid"><div>
      <section class="card">
        <div class="card-h"><h3>Receiver</h3><div class="spacer"></div><span id="rc-status" role="status"></span></div>
        <div class="card-b stack">
          <label class="field"><span>Target slot</span><select id="rc-slot" class="select"></select></label>
          <div class="row rc-inputs">
            <label class="field"><span>Serial port</span><select id="rc-port" class="select"></select></label>
            <label class="field"><span>Baud rate</span><select id="rc-baud" class="select">
              ${[420000,400000,115200,460800,921600].map(n => `<option>${n}</option>`).join('')}</select></label>
            <button class="btn" id="rc-scan">Rescan</button>
          </div>
          <div class="row">
            <button class="btn btn-primary" id="rc-connect">Connect</button>
            <button class="btn" id="rc-demo">Run demo</button>
            <div class="spacer"></div><button class="btn" id="rc-bind">Bind receiver</button>
          </div>
          <div id="rc-message" role="status" class="hidden"></div>
          <div class="setting-d">Receiver TX → USB-TTL RX, GND → GND. For binding also connect USB-TTL TX → receiver RX. Check the voltage and select CRSF output.</div>
          <div class="setting-d">To bind, turn off the active radio link first. Requires an ELRS 3.4.0+ receiver.</div>
        </div>
      </section>
      <section class="card">
        <div class="card-h"><h3>Stick overlay</h3><div class="spacer"></div>
          <label class="row"><span>Show sticks</span><input id="rc-show" class="switch" type="checkbox"></label></div>
        <div class="card-b stack">
          <div class="row"><select id="rc-mode" class="select" aria-label="Stick mode">
            <option value="2">Mode 2 · Left throttle</option><option value="1">Mode 1 · Right throttle</option></select>
            <span class="muted">AETR</span><div class="spacer"></div><a id="rc-live" class="btn">Open feed</a></div>
          <div class="setting-d">Shown on Live, the low latency window and the matching OBS pilot feed. Empty slots work for preview and transparent OBS overlays.</div>
          <div class="o-url"><span class="mono o-urlbox" id="rc-url"></span>
            <button class="btn btn-sm" id="rc-copy">Copy overlay URL</button></div>
        </div>
      </section>
    </div>
    <section class="card"><div class="card-h"><h3>Stick preview</h3><div class="spacer"></div><span class="mono muted" id="rc-preview-source"></span></div>
      <div class="card-b stack">
        <div class="stick-pair idle" id="rc-sticks"></div>
        <div id="rc-axes"></div>
        <div class="rc-stats">
          ${[t('Link quality'), 'RSSI', 'SNR', t('Last RC frame'), t('Bytes read'), t('Frames'), t('CRC errors')].map(label =>
            html`<div><span>${esc(label)}</span><b>—</b></div>`).join('')}
        </div>
        <details id="rc-debug"><summary>CRSF channel values</summary>
          <div class="rc-values">${Array.from({length:16}, (_,i) => `<div>CH${i+1} <b>—</b></div>`).join('')}</div>
        </details>
      </div>
    </section></div>`;
  const byId = id => $('#rc-' + id, el);
  const select = byId('slot'), port = byId('port'), baud = byId('baud'), mode = byId('mode'), show = byId('show');
  const connect = byId('connect'), demo = byId('demo'), bind = byId('bind'), scan = byId('scan');
  const preview = sticks(byId('sticks')), stats = $$('.rc-stats b', el), values = $$('.rc-values b', el);
  const receivers = new Map();
  let slot = Number.isInteger(requested) && requested >= 1 && requested <= 8 ? requested : usedSlots()[0]?.slot || 1;
  let ports = [], busy = false, scanning = false, closed = false;
  let slotKey, controlKey, portKey, note = '', error = false, lastStats = 0;
  const current = () => receivers.get(slot);
  const canBind = r => r?.connected && !r.demo && !r.live && !r.error && !r.stale;

  function fillSlots() {
    const feeds = usedSlots();
    const list = Array.from({length:8}, (_, i) => {
      const n = i+1, feed = feeds.find(s => s.slot === n), r = receivers.get(n);
      const source = inUse(r) ? ' · ' + (r.demo ? t('Demo') : r.port) : '';
      return t('Slot {0}', [n]) + ' · ' + (feed?.name || t('Empty slot')) + source;
    });
    const key = JSON.stringify([slot, list]);
    if (key === slotKey) return;
    slotKey = key;
    select.replaceChildren(...list.map((s, i) => new Option(s, i+1)));
    select.value = slot;
    byId('live').classList.toggle('hidden', !feeds.some(s => s.slot === slot));
    byId('live').href = '#/live/' + slot;
    byId('url').textContent = location.origin + '/pilot/' + slot + '?osd=only';
  }

  function controls() {
    const r = current(), active = inUse(r), disabled = busy || !r || !!r.stale;
    const preferred = active ? r.port : port.value;
    const available = ports.filter(p => ![...receivers.values()].some(x => x.slot !== slot && inUse(x) && x.port === p));
    const key = JSON.stringify([slot, active, active && r.port, available]);
    if (key !== portKey) {
      portKey = key;
      if (active) port.replaceChildren(new Option(r.demo ? t('Demo') : r.port, r.port));
      else {
        port.replaceChildren(...available.map(p => new Option(p, p)));
        if (!available.length) port.append(new Option(t('No free port'), ''));
        else if (available.length > 1) port.prepend(new Option(t('Choose…'), '', true, true));
        if (available.includes(preferred)) port.value = preferred;
      }
    }
    if (active) baud.value = r.baud || 420000;
    select.disabled = busy;
    port.disabled = baud.disabled = disabled || active;
    scan.disabled = busy || scanning;
    mode.disabled = show.disabled = disabled;
    connect.disabled = disabled || (!active && (!port.value || scanning));
    connect.classList.toggle('btn-primary', !active);
    connect.textContent = active ? (r.demo ? t('Stop demo') : t('Disconnect')) : t('Connect');
    demo.classList.toggle('hidden', active);
    demo.disabled = disabled;
    bind.disabled = disabled || !canBind(r);
    const [text, color] = status(r);
    byId('status').className = 'pill ' + color;
    byId('status').textContent = text;
    byId('preview-source').textContent = active ? (r.demo ? t('Demo') : r.port) : '';
    const msg = byId('message');
    msg.textContent = r?.error || note;
    msg.classList.toggle('hidden', !msg.textContent);
    msg.classList.toggle('rc-error', error || !!r?.error);
    if (!busy) {
      mode.value = r?.mode || 2;
      show.checked = r?.show !== false;
    }
    const order = axes(Number(mode.value));
    byId('axes').innerHTML = [0, 2].map(i => html`<span>↔ ${esc(names[order[i]])} · ↕ ${esc(names[order[i+1]])}</span>`).join('');
  }

  function draw(r) {
    const prev = receivers.get(r.slot);
    receivers.set(r.slot, r);
    if (inUse(r) !== inUse(prev) || r.port !== prev?.port) { fillSlots(); if (r.slot !== slot) controls(); }
    if (r.slot !== slot) return;
    if (r.live && !prev?.live) note = '';
    const key = [slot, r.connected, r.reconnecting, r.port, r.baud, r.mode, r.show, r.live, r.demo, r.error, r.stale, r.age_ms < 0].join('|');
    const changed = controlKey !== key;
    if (changed) { controlKey = key; controls(); }
    preview(r);
    // Keep counters legible without touching all their DOM nodes for every RC frame.
    const now = performance.now();
    if (!changed && now - lastStats < 150) return;
    lastStats = now;
    const link = r.live && r.lq >= 0;
    const metrics = [link ? r.lq+'%' : '—', link ? r.rssi+' dBm' : '—', link ? r.snr+' dB' : '—',
      r.age_ms >= 0 && !r.stale ? r.age_ms+' ms' : '—', r.bytes, r.frames, r.crc_errors];
    stats.forEach((node,i) => node.textContent = metrics[i] ?? '—');
    if (!r.live || byId('debug').open) values.forEach((node,i) => node.textContent = r.live ? r.channels[i] : '—');
  }

  async function rescan() {
    scanning = true;
    note = '';
    controls();
    try { ports = (await get('/api/elrs/ports')).ports; }
    catch { ports = []; note = t('Could not list serial ports. Open Play RX on this computer.'); error = true; }
    finally { scanning = false; if (!closed) controls(); }
  }
  async function run(action, data) {
    if (busy || closed) return;
    busy = true;
    note = '';
    controls();
    try {
      await command(action, {slot, ...data});
      if (action === 'bind') note = t('Command sent. Look for a double blink on the receiver, then choose Bind in the ExpressLRS Lua script.');
      error = false;
    } catch (e) { note = e instanceof TypeError ? t('Receiver command failed.') : e.message; error = true; }
    await watch.refresh().catch(() => {});
    busy = false;
    if (!closed) controls();
  }
  select.onchange = () => {
    slot = Number(select.value);
    note = '';
    baud.value = 420000;
    history.replaceState(null, '', '#/osd/' + slot);
    fillSlots();
    if (current()) draw(current());
    else { controls(); preview({live:false}); }
  };
  port.onchange = controls;
  scan.onclick = rescan;
  connect.onclick = () => inUse(current()) ? run('disconnect', {}) : run('connect', {port: port.value, baud: Number(baud.value)});
  demo.onclick = () => run('connect', {port: 'demo', baud: 420000});
  mode.onchange = show.onchange = () => run('display', {mode: Number(mode.value), show: show.checked});
  byId('copy').onclick = () => copy(byId('url').textContent);
  bind.onclick = async () => {
    const r = current();
    if (!canBind(r)) return;
    const ok = await ask({title: t('Bind the receiver on {0}?', [r.port]),
      text: esc(t('This interrupts control. Remove propellers and check the wiring. Never bind in flight.')),
      ok: t('Send bind command'), danger:true});
    if (!ok || closed) return;
    if (r.slot === slot && canBind(current()) && current().port === r.port) run('bind', {port:r.port, confirm:true});
  };
  fillSlots();
  rescan();
  const scanTimer = setInterval(async () => {
    if (busy || scanning || document.hidden || document.activeElement === port || inUse(current())) return;
    try {
      const result = await get('/api/elrs/ports');
      if (!closed && !busy && !scanning && document.activeElement !== port) { ports = result.ports; controls(); }
    } catch { /* Keep the last list; manual rescan displays the error. */ }
  }, 5000);
  const watch = watchElrs(draw), off = onState(fillSlots);
  return {unmount() { closed = true; clearInterval(scanTimer); off(); watch.close(); }};
}
