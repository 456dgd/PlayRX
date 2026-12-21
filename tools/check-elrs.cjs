// Run from the repository root with node tools/check-elrs.cjs.
// All HTTP and WebSocket paths are mocked. No running receiver or serial device is used.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require(process.env.PLAYRX_TOOLS ? process.env.PLAYRX_TOOLS + '/node_modules/playwright' : 'playwright');

async function check(browser) {
  const page = await browser.newPage({viewport:{width:1280, height:820}});
  page.setDefaultTimeout(4000);
  const errors = [], requests = [], feeds = [];
  page.on('pageerror', error => errors.push(error.message));
  const slots = [{slot:1, used:true, channel:'R1', mhz:5658, system:'hdzero', name:'FPV <1>', state:'no_adapter'},
    {slot:2, used:true, channel:'R2', mhz:5695, name:'FPV 2', state:'no_adapter'}];
  const receivers = Array.from({length:8}, (_,i) => ({slot:i+1, live:false, connected:false, demo:false,
    show:true, mode:2, port:'', baud:420000, age_ms:-1, bytes:0, frames:0, crc_errors:0, lq:-1, channels:Array(16).fill(0)}));
  const channels = [172, 1811, 172, 992, ...Array(12).fill(992)];
  const r = receivers[0];
  let ws, language = 'zh-CN', ports = [], snapshot = true;
  const emit = () => ws.send(JSON.stringify({type:'elrs', ...r}));
  await page.routeWebSocket('**/ws/**', route => {
    if (route.url().endsWith('/events')) ws = route;
    else feeds.push(route.url());
  });
  await page.route('**/*', route => {
    const req = route.request(), path = new URL(req.url()).pathname;
    if (!path.startsWith('/api/')) {
      const file = path === '/' ? 'index.html' : path.startsWith('/pilot/') ? 'pilot.html' : path.slice('/ui/'.length);
      return route.fulfill({path:'web/' + file});
    }
    if (req.method() === 'POST') {
      const data = req.postDataJSON();
      requests.push({path, data, header:req.headers()['x-playrx']});
      if (path === '/api/elrs/connect') Object.assign(r, data, {connected:true, live:data.port==='demo', demo:data.port==='demo', channels});
      if (path === '/api/elrs/display') Object.assign(r, data);
      if (path === '/api/elrs/disconnect') Object.assign(r, {connected:false,live:false,demo:false,port:''});
      return route.fulfill({json:{ok:true}});
    }
    if (path === '/api/elrs' && !snapshot) return route.abort();
    return route.fulfill({json:({
      '/api/settings':{language,bands:['R']}, '/api/state':{slots, edition:'rx', adapters:[]},
      '/api/race':{pilots:[{},{}]}, '/api/slots':slots, '/api/uiver':{v:1, obs:true},
      '/api/channels':[{name:'R1',band:'R',mhz:5658}], '/api/elrs':{receivers}, '/api/elrs/ports':{ports}
    })[path] || {}});
  });

  const base = 'http://playrx.test';
  const find = selector => page.locator(selector);
  const positions = () => find('.stick-pair circle').evaluateAll(nodes => nodes.map(n => [Number(n.getAttribute('cx')),Number(n.getAttribute('cy'))]));
  const waitReady = () => find('#rc-demo:enabled').waitFor({state:'attached'});
  const waitCoordinates = y => page.waitForFunction(y => Number(document.querySelector('.stick-pair circle')?.getAttribute('cy'))===y, y);
  await page.goto(base + '/#/osd');
  await waitReady();
  assert.equal(await find('h1').innerText(), '外置 OSD');
  assert.ok(await find('#rc-connect').isDisabled());
  assert.ok(await find('#rc-bind').isDisabled());
  await find('#rc-slot').selectOption('8');
  assert.equal(await find('#rc-url').innerText(), base+'/pilot/8?osd=only');
  assert.ok(await find('#rc-live').isHidden());
  await find('#rc-slot').selectOption('1');
  await find('#rc-demo').click();
  await waitCoordinates(90);
  assert.ok(await find('#rc-bind').isDisabled());
  assert.deepEqual(await positions(), [[50,90],[10,10]]);
  await find('#rc-mode').selectOption('1');
  await waitCoordinates(10);
  assert.deepEqual(await positions(), [[50,10],[10,90]]);
  await find('#rc-show').uncheck();
  await waitReady();
  assert.equal(r.show,false);
  await find('#rc-show').check();
  await waitReady();
  await find('#rc-connect').click();
  await find('#rc-demo').waitFor();
  ports = ['COM3','COM4'];
  await find('#rc-scan').click();
  await find('#rc-port').selectOption('COM4');
  await find('#rc-connect').click();
  await find('#rc-bind:enabled').waitFor();
  await find('#rc-slot').selectOption('2');
  assert.deepEqual(await find('#rc-port option').allTextContents(), ['COM3']);
  await find('#rc-slot').selectOption('1');
  await find('#rc-bind').click();
  await find('[data-a=no]').click();
  assert.equal(requests.some(x => x.path.endsWith('/bind')),false);
  // A link can become active while confirmation is open. Re-check before sending.
  await find('#rc-bind').click();
  r.live = true;
  emit();
  await find('#rc-bind:disabled').waitFor();
  await find('[data-a=yes]').click();
  assert.equal(requests.some(x => x.path.endsWith('/bind')),false);
  r.live = false;
  emit();
  await find('#rc-bind:enabled').waitFor();
  await find('#rc-bind').click();
  await find('[data-a=yes]').click();
  await find('#rc-message').waitFor();
  assert.deepEqual(requests.at(-1),{path:'/api/elrs/bind',data:{slot:1,port:'COM4',confirm:true},header:'1'});
  assert.match(await find('#rc-message').innerText(), /双闪/);
  assert.ok(requests.every(x => x.header==='1'));
  Object.assign(r,{live:true,lq:96,rssi:-74,snr:8,age_ms:2,frames:920,bytes:23101,crc_errors:2});
  await find('#rc-debug summary').click();
  emit();
  await find('#rc-sticks:not(.idle)').waitFor();
  assert.ok(await find('#rc-bind').isDisabled());
  assert.equal(await find('.rc-values b').first().innerText(),'172');
  fs.mkdirSync('build/ui-check', {recursive:true});
  await page.screenshot({path:'build/ui-check/elrs.png'});
  Object.assign(r,{live:false,age_ms:950});
  emit();
  await find('#rc-sticks.idle').waitFor();
  assert.equal(await find('.rc-values b').first().innerText(),'—');
  assert.ok(await find('#rc-sticks .stick-tip').first().isHidden());
  assert.deepEqual(await page.evaluate(()=>window.playrxMissingTranslations()), []);

  await find('[data-view=pilots]').click();
  await find('.sl-card[data-slot="1"] a[href="#/osd/1"]').click();
  await waitReady();
  assert.equal(await find('#rc-slot').inputValue(),'1');
  r.live = true;
  r.age_ms = 2;
  await find('#rc-live').click();
  await find('.tile .stick-overlay').waitFor();
  assert.equal(await find('.tile .stick-overlay').count(), 1);
  r.show = false;
  emit();
  await find('.stick-overlay').waitFor({state:'detached'});
  r.show = true;
  emit();
  await find('.stick-overlay').waitFor();
  snapshot = false;
  await find('.stick-overlay').waitFor({state:'detached', timeout:1600});
  snapshot = true;
  const videos = feeds.length;
  await page.goto(base+'/pilot/1?osd=only');
  await find('.osd-only .stick-overlay').waitFor();
  assert.equal(await find('canvas').count(), 0);
  assert.equal(feeds.length, videos);
  assert.equal(await find('.osd-only').evaluate(el=>getComputedStyle(el).backgroundColor),'rgba(0, 0, 0, 0)');
  await page.goto(base+'/pilot/1?osd=0');
  await find('#nm').waitFor();
  assert.equal(await find('.stick-overlay').count(),0);
  await page.goto(base+'/pilot/1');
  await find('.bc-pilot .stick-overlay').waitFor();
  assert.equal(await find('canvas').count(),1);
  language = 'en';
  await page.goto(base+'/#/osd');
  await waitReady();
  assert.equal(await find('h1').innerText(), 'External OSD');
  assert.deepEqual(errors, []);
  console.log('ELRS UI passed: serial, bind protection, sticks, both modes, slot isolation, loss, OBS, zh-CN/en.');
}

(async () => {
  const browser = await chromium.launch({channel:'msedge', headless:true});
  try { await check(browser); } finally { await browser.close(); }
})().catch(error => {console.error(error); process.exitCode = 1;});
