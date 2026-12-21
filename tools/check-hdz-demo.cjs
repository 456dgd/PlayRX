// Run only against a dedicated PlayRX_sim --hdzero-demo instance on localhost.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright');
const {setTimeout: delay} = require('node:timers/promises');
const port = Number(process.argv[2] || 18090);
assert.ok(Number.isInteger(port) && port > 1023 && port < 65536 && port !== 8090);
const base = 'http://127.0.0.1:' + port;
const get = path => fetch(base + '/api/' + path, {redirect:'error'}).then(r => r.json());
async function post(path, data, status = 200, local = true) {
  const r = await fetch(base + '/api/' + path, {
    redirect:'error', method:'POST', body:JSON.stringify(data),
    headers:local ? {'X-PlayRX':'1'} : {}
  });
  assert.equal(r.status, status, path + ' expected ' + status);
  return r.json();
}
async function test() {
  const state = await get('state'), slot = state.slots[0];
  const rx = async () => (await get('elrs')).receivers[0];
  assert.ok(state.sim && state.port === port && !state.lan && !state.vcam.supported);
  assert.ok(slot.system === 'hdzero' && slot.name === 'HDZero' && slot.channel === 'R1');
  assert.ok((await rx()).demo && (await rx()).live && !(await get('log')).debug);
  await post('debug',{enabled:true},403,false);
  await post('elrs/bind',{slot:1,port:'demo'},400);
  await post('elrs/bind',{slot:1,port:'demo',confirm:true},409);
  await post('elrs/connect',{slot:2,port:'invalid-device-path'},409);
  const browser = await chromium.launch({channel:'msedge',headless:true});
  const page = await browser.newPage({viewport:{width:1280,height:820}});
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  page.setDefaultTimeout(8000);
  const find = sel => page.locator(sel);
  const shot = async name => {
    await delay(350);
    await page.screenshot({path:'build/ui-check/hdz-' + name + '.png'});
    assert.deepEqual(await page.evaluate(()=>window.playrxMissingTranslations()),[]);
  };
  try {
    await page.goto(base + '/#/live');
    await find('.tile .stick-overlay circle').first().waitFor();
    await page.waitForFunction(()=>document.querySelector('.tile canvas')?.dataset.at);
    const sample = () => page.evaluate(()=>[document.querySelector('.tile canvas').dataset.at,
      document.querySelector('.stick-overlay circle').getAttribute('cx')]);
    const a = await sample();
    await shot('live');
    const b = await sample();
    assert.ok(+b[0] > +a[0] && a[1] !== b[1], 'video and sticks should both move');
    assert.equal(await find('#live-system').inputValue(), 'hdzero');
    await find('.tile-sel').selectOption('R2');
    await page.waitForFunction(()=>document.querySelector('.tile canvas')?.dataset.source?.includes('/5695/'));
    await delay(600);
    assert.equal(await find('.tile canvas').getAttribute('data-at'),null);
    assert.equal(await find('.tile canvas').evaluate(c=>c.getContext('2d').getImageData(10,10,1,1).data[3]),0);
    await find('.tile-sel').selectOption('R1');
    await page.waitForFunction(()=>document.querySelector('.tile canvas')?.dataset.at);
    await page.goto(base + '/#/osd/1');
    await find('#rc-sticks:not(.idle) circle').first().waitFor();
    assert.ok(await find('#rc-bind').isDisabled());
    await find('#rc-debug summary').click();
    await shot('osd');
    await find('#rc-mode').selectOption('1');
    await find('#rc-show:enabled').waitFor();
    assert.equal((await rx()).mode,1);
    await find('#rc-show').uncheck();
    await find('#rc-show:enabled').waitFor();
    assert.equal((await rx()).show,false);
    await find('#rc-show').check();
    await find('#rc-mode').selectOption('2');
    await find('#rc-show:enabled').waitFor();
    assert.equal((await rx()).mode,2);
    await page.goto(base + '/#/log');
    await find('#log-debug:enabled').waitFor();
    await find('#log-debug').check();
    await page.waitForFunction(()=>[...document.querySelectorAll('#log .D')].some(x=>x.textContent.includes('[ELRS]')));
    await shot('log');
    assert.match(await find('#hdz-stats').innerText(),/40 MS\/s/);
    await find('#log-raw').check();
    assert.match(await find('#log').innerText(),/debug logging on/);
    await find('#log-raw').uncheck();
    const download = page.waitForEvent('download');
    await find('#log-export').click();
    const file = await download;
    const bytes = fs.readFileSync(await file.path());
    assert.equal(bytes.subarray(0,3).toString('hex'),'efbbbf');
    assert.match(bytes.toString('utf8'),/已开启详细调试日志/);
    await find('#log-debug').uncheck();
    await page.goto(base + '/pilot/1?osd=only');
    await find('.osd-only .stick-overlay').waitFor();
    assert.equal(await find('canvas').count(),0);
    await page.goto(base + '/pilot/1?osd=0');
    await find('canvas').waitFor();
    assert.equal(await find('.stick-overlay').count(),0);
    await page.goto(base + '/pilot/1');
    await find('.bc-pilot .stick-overlay').waitFor();
    if (state.lowlat.supported) {
      for (let k=0;k<2;k++) {
        await post('lowlat',{slot:1});
        await delay(1900);
        const ll = (await get('state')).lowlat;
        console.log('D3D',ll);
        assert.ok(ll.slot === 1 && !ll.error && ll.presents > 0 && ll.lines > 0);
        await post('lowlat',{slot:0});
        assert.equal((await get('state')).lowlat.slot,0);
      }
    }
    assert.deepEqual(errors,[]);
    console.log('OK',state.version,(await get('state')).slots[0].hdz,'ELRS frames',(await rx()).frames);
  } finally {
    await browser.close();
    if ((await get('state')).slots[0].channel === 'R2') await post('pilots/1',{channel:'R1',mhz:5658});
    if (state.lowlat.supported) await post('lowlat',{slot:0});
    await post('elrs/display',{slot:1,mode:2,show:true});
    await post('debug',{enabled:false});
  }
}
test().catch(e=>{console.error(e); process.exitCode=1;});
