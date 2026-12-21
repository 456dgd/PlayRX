// Node 18+. Use a disposable, empty simulator profile, with only the R1 fixture:
//   check_hdz sim_hdz_R1
//   PlayRX_sim --port 18091 --sim-adapters 1 --sim sim_hdz_R1.cs16
//   node tools/check-hdz-receiver.cjs --sim --port 18091
'use strict';
const assert = require('node:assert/strict');
const {setTimeout: delay} = require('node:timers/promises');

const args = process.argv.slice(2);
const port = Number(args[2]);
if (args.length !== 3 || args[0] !== '--sim' || args[1] !== '--port' ||
    !/^\d+$/.test(args[2]) || port < 1024 || port > 65535 || port === 8090) {
  console.error('Usage: node tools/check-hdz-receiver.cjs --sim --port <non-default simulator port>');
  process.exit(2);
}
const base = 'http://127.0.0.1:' + port;
const name = 'hdz-check-' + process.pid + '-' + Date.now();

async function request(path, data) {
  const response = await fetch(base + path, {
    redirect: 'error', signal: AbortSignal.timeout(5000),
    ...(data ? {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(data)} : {})
  });
  assert.ok(response.ok, path + ' returned HTTP ' + response.status);
  return response;
}

async function slots() {
  const state = await (await request('/api/state')).json();
  assert.ok(state.sim === true && state.edition === 'rx' && state.port === port && state.lan === false,
            'Expected local PlayRX_sim on the supplied port, without LAN sharing');
  return state.slots.filter(p => p.used);
}

// JPEG frame header: precision, big-endian height and width. No browser or image library required.
async function size(n) {
  const data = Buffer.from(await (await request('/snapshot/' + n + '.jpg')).arrayBuffer());
  assert.equal(data.readUInt16BE(0), 0xffd8, 'missing JPEG header');
  for (let pos = 2; pos + 9 <= data.length && data[pos] === 0xff;) {
    const marker = data[pos + 1];
    if ([0xc0, 0xc1, 0xc2].includes(marker))
      return [data.readUInt16BE(pos + 7), data.readUInt16BE(pos + 5)];
    pos += 2 + data.readUInt16BE(pos + 2);
  }
  throw new Error('missing JPEG frame dimensions');
}

async function run() {
  assert.equal((await slots()).length, 0, 'Use a simulator without any active feeds');
  try {
    const {slot} = await (await request('/api/pilots', {name, system:'hdzero', channel:'R1', mhz:5658})).json();
    assert.ok(Number.isInteger(slot) && slot > 0);
    async function current() {
      const active = await slots();
      assert.ok(active.length === 1 && active[0].slot === slot && active[0].name === name,
                'Simulator feeds changed during test');
      return active[0];
    }
    async function change(fields) {
      await current();
      await request('/api/pilots/' + slot, fields);
    }
    async function waitFor(label, ready) {
      const until = Date.now() + 12000;
      let p;
      do {
        p = await current();
        if (ready(p)) return p;
        await delay(125);
      } while (Date.now() < until);
      throw new Error(label + ' timed out: ' + JSON.stringify(p));
    }
    async function picture(label) {
      const p = await waitFor(label, p => p.channel === 'R1' && p.system === 'hdzero' &&
        p.std === 'HDZero' && p.state === 'locked' && p.hdz?.sync && p.hdz.frames > 10 && p.fps > 0);
      assert.equal(p.hdz.msps, 40);
      assert.equal(p.hdz.usb3, true);
      assert.deepEqual(await size(slot), [960, 720]);
      await waitFor('moving video', next => next.hdz?.frames > p.hdz.frames + 5);
      console.log(label, {fps:p.fps, ...p.hdz});
    }
    await picture('R1 acquired');
    await change({channel:'R2', mhz:5695});
    const noSignal = p => p.channel === 'R2' && p.state === 'no_signal' && p.hdz?.frames === 0 &&
                          !p.hdz.sync && p.hdz.age_ms === -1 && p.fps === 0;
    await waitFor('R2 no signal', noSignal);
    await delay(600);
    assert.ok(noSignal(await current()), 'stale HDZero lock on the empty channel');
    assert.deepEqual(await size(slot), [720, 480], 'stale HDZero snapshot on the empty channel');
    console.log('R2 no signal, snapshot cleared');
    await change({channel:'R1', mhz:5658});
    await picture('R1 recovered');
    await change({system:'analog'});
    await delay(500);
    await waitFor('analog', p => p.system === 'analog' && !p.hdz && p.std !== 'HDZero');
    await change({system:'hdzero'});
    await picture('Same-frequency analog to HDZero');
  } finally {
    // Never remove an existing or renamed feed, including if the server was replaced mid-test.
    const own = (await slots()).find(p => p.name === name);
    if (own) await request('/api/pilots/' + own.slot + '/remove', {});
  }
}

run().catch(error => { console.error(error); process.exitCode = 1; });
