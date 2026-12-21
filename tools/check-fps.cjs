// Run on a dedicated localhost PlayRX_sim --hdzero-demo instance only.
const assert = require('node:assert/strict');
const {chromium} = require('playwright');
const {setTimeout: delay} = require('node:timers/promises');
const port = Number(process.argv[2] || 18090);
assert.ok(Number.isInteger(port) && port > 1023 && port < 65536 && port !== 8090);
const base = 'http://127.0.0.1:' + port;
const get = async path => (await fetch(base + '/api/' + path, {redirect:'error'})).json();
async function post(path, data, status = 200) {
  const r = await fetch(base + '/api/' + path, {method:'POST', redirect:'error',
    headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});
  assert.equal(r.status, status, 'POST ' + path);
  return r.json();
}

async function run() {
  const state = await get('state'), slot = state.slots[0];
  assert.ok(state.sim && state.port === port && !state.lan && !state.vcam.supported && !state.lowlat.slot);
  assert.ok(slot.system === 'hdzero' && slot.name === 'HDZero' && slot.channel === 'R1');
  assert.ok((await get('elrs')).receivers[0].demo && state.max_fps === 0);
  const browser = await chromium.launch({channel:'msedge',headless:true});
  const page = await browser.newPage({viewport:{width:1280,height:820}});
  const errors = [];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(5500);
  const find = selector => page.locator(selector);
  const shot = async name => {
    await page.screenshot({path:'build/ui-check/fps-' + name + '.png'});
    assert.deepEqual(await page.evaluate(()=>window.playrxMissingTranslations()),[]);
  };
  const select = async (value, custom = false) => {
    await find('#max-fps').selectOption(custom ? 'custom' : String(value));
    if (custom) {
      await find('#max-fps-custom').fill(String(value));
      await find('#max-fps-custom').press('Enter');
    }
    await find('#max-fps:enabled').waitFor();
    assert.equal((await get('settings')).max_fps, value);
  };
  try {
    await page.goto(base + '/#/live');
    await find('.tile-fps').click();
    await find('#max-fps').waitFor();
    assert.equal(await find('#max-fps').inputValue(),'0');
    await select(30);
    await shot('settings');
    await page.goto(base + '/#/live');
    await page.waitForFunction(()=>document.querySelector('.tile-fps')?.textContent.includes('/ 30 fps'));
    if (state.lowlat.supported) await post('lowlat',{slot:1});
    await delay(1400);
    // Count the video frames delivered to two independent viewers. The
    // input counter and the live OSD must continue to move at their own rate.
    const before = (await get('state')).slots[0], rc = (await get('elrs')).receivers[0];
    const rates = await page.evaluate(async () => {
      const sockets = ['', '&obs=1'].map(flag => new WebSocket('ws://'+location.host+'/ws/feed?slots=1'+flag));
      const counts = [0,0];
      await Promise.all(sockets.map((s,i)=>new Promise((resolve,reject)=>{
        s.onopen = resolve;
        s.onerror = reject;
        s.onmessage = () => ++counts[i];
      })));
      const start = performance.now();
      await new Promise(resolve=>setTimeout(resolve,3200));
      const elapsed = (performance.now()-start)/1000;
      sockets.forEach(s=>s.close());
      return counts.map(n=>n/elapsed);
    });
    const current = await get('state'), p = current.slots[0];
    console.log('30 fps cap', {rates, input:p.fps, output:p.output_fps, skipped:p.fps_skipped,
      presents:current.lowlat.presents});
    for (const fps of rates) assert.ok(fps>27 && fps<31);
    assert.ok(p.hdz.frames - before.hdz.frames > 140 && p.fps_skipped > before.fps_skipped + 60);
    assert.ok((await get('elrs')).receivers[0].frames - rc.frames > 115);
    if (state.lowlat.supported) {
      assert.ok(Math.abs(current.lowlat.presents - 30) <= 1);
      await post('lowlat',{slot:0});
    }
    await delay(500);
    await shot('live');
    await find('.tile-fps').click();
    await select(37, true);
    await delay(1400);
    assert.equal(await find('#max-fps-custom').inputValue(),'37');
    await shot('custom');
    assert.ok(Math.abs((await get('state')).slots[0].output_fps - 37) < 1.5);
    for (const invalid of [241, -1, 1.5, null, '30', false]) await post('settings',{max_fps:invalid},400);
    assert.equal((await get('settings')).max_fps,37);
    await page.goto(base + '/#/log');
    await find('#fps-stats tr').first().waitFor();
    await page.waitForFunction(()=>document.querySelector('#log')?.textContent.includes('最高帧率已设为 37'));
    await page.waitForFunction(()=>document.querySelector('#perf-sum')?.textContent.includes('%'));
    await shot('log');
    await page.goto(base + '/#/settings/picture');
    await select(1, true);
    const samples = [];
    for (let i=0;i<23;++i) {
      await delay(95);
      samples.push((await get('slots'))[0].live);
    }
    assert.ok(samples.every(Boolean));
    assert.ok(Math.abs((await get('state')).slots[0].output_fps - 1) < 0.1);
    await select(0);
    await delay(1400);
    const off = (await get('state')).slots[0];
    assert.ok(off.output_fps > 48 && off.fps_skipped === 0);
    assert.deepEqual(errors,[]);
    console.log('OK: live, OBS, low latency, settings, custom, invalid limits, log, 1 fps, unlimited',off.output_fps);
  } finally {
    if (state.lowlat.supported) await post('lowlat',{slot:0});
    await post('settings',{max_fps:0});
    await browser.close();
  }
}
run().catch(e=>{console.error(e);process.exitCode=1;});
