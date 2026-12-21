// From the repository root: node tools/check-updates.cjs
// All requests are intercepted. No receiver process, GitHub account or network is needed.
const assert = require('node:assert/strict');
const {chromium} = require(process.env.PLAYRX_TOOLS ? process.env.PLAYRX_TOOLS + '/node_modules/playwright' : 'playwright');

const base = 'http://127.0.0.1:18055';
const latest = 'https://api.github.com/repos/456dgd/PlayRX/releases/latest';
const releases = 'https://github.com/456dgd/PlayRX/releases';
const release = tag => ({
  tag_name: tag, name: 'Play RX ' + tag, draft: false, prerelease: false,
  // The download link must be derived from the validated tag, never this URL.
  html_url: 'https://untrusted.invalid/' + tag,
  published_at: '2026-12-12T00:00:00Z', body: 'Offline fixture', assets: []
});

async function check(browser) {
  const context = await browser.newContext({serviceWorkers:'block'});
  // Block even requests from unexpected tabs. None of the following routes fall through.
  const errors = [], unexpected = [];
  await context.route('**/*', route => { unexpected.push(route.request().url()); return route.abort(); });
  await context.routeWebSocket('**/*', () => {});
  const page = await context.newPage();
  page.setDefaultTimeout(5000);
  page.on('pageerror', error => errors.push(error.message));
  const start = Date.parse('2026-12-20T09:00:00Z'), hour = 3600000;
  await page.clock.install({time:start});

  let language = 'zh-CN', reply = {json:release('v0.9.3.100')}, requests = 0, sim = false;
  await page.route(base + '/**', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({path:'web/index.html'});
    if (path.startsWith('/ui/')) return route.fulfill({path:'web/' + path.slice(4)});
    const payloads = {
      '/api/settings':{language, bands:['R'], port:18055, obs_sources:true},
      '/api/state':{edition:'rx', product:'Play RX', version:'0.9.3.48', sim, slots:[], adapters:[], port:18055},
      '/api/race':{pilots:[]}, '/api/channels':[{name:'R1',band:'R',mhz:5658}], '/api/elrs':{receivers:[]},
      '/api/usb_check':{running:false, ran:false}
    };
    if (Object.hasOwn(payloads, path)) return route.fulfill({json:payloads[path]});
    unexpected.push(path);
    return route.abort();
  });
  await page.route(latest, route => {
    requests++;
    if (route.request().method() !== 'GET') unexpected.push(route.request().method() + ' ' + latest);
    if (!reply) return route.abort('internetdisconnected');
    return route.fulfill({...reply, headers:{'access-control-allow-origin':'*'}});
  });

  const badge = page.locator('#update-badge'), status = page.locator('#update-status');
  const manual = page.locator('#update-check'), auto = page.locator('#update-auto');
  const ignore = page.locator('#update-ignore'), link = page.locator('#update-link');
  const route = '#/settings/updates';
  async function load(path = '#/live') {
    // Force a document navigation even if only the hash changed.
    await page.goto('about:blank');
    await page.goto(base + '/' + path);
    await page.locator('#view h1').waitFor();
    await page.clock.fastForward(5000);
  }
  async function checkNow(mock, result) {
    reply = mock;
    const before = requests;
    await manual.click();
    await page.locator('#update-check:enabled').waitFor();
    assert.equal(requests, before + 1, 'Manual checks must bypass the daily cache');
    assert.match(await status.innerText(), result);
  }
  async function noBadge() {
    await badge.waitFor({state:'attached'});
    assert.ok(await badge.isHidden(), 'No update badge expected');
  }
  async function noMissingTranslations() {
    assert.deepEqual(await page.evaluate(() => window.playrxMissingTranslations()), []);
  }

  // Numeric version comparison: .100 sorts before .48 lexically.
  await load();
  await badge.waitFor();
  assert.equal(await badge.getAttribute('href'), route);
  assert.equal(await badge.innerText(), '发现新版本 v0.9.3.100');
  assert.equal(requests, 1);
  await badge.click();
  await page.waitForURL(base + '/' + route);
  await status.filter({hasText:'0.9.3.100'}).waitFor();
  assert.equal(await page.locator('#update-version').innerText(), 'Play RX v0.9.3.48');
  assert.equal(await manual.innerText(), '检查更新');
  assert.equal(await link.getAttribute('href'), releases + '/tag/v0.9.3.100');
  assert.ok(await auto.isChecked());
  await noMissingTranslations();

  // The cache must survive a full page reload and expire after 24 hours.
  reply = {json:release('v0.9.3.101')};
  await page.clock.setSystemTime(start + 24 * hour - 60000);
  await load();
  await badge.filter({hasText:'0.9.3.100'}).waitFor();
  assert.equal(requests, 1, 'Unexpected automatic check within 24 hours');
  await page.clock.setSystemTime(start + 24 * hour + 60000);
  await load();
  await badge.filter({hasText:'0.9.3.101'}).waitFor();
  assert.equal(requests, 2);
  await badge.click();
  await ignore.click();
  assert.match(await status.innerText(), /已忽略 v0\.9\.3\.101/);
  assert.ok(await ignore.isHidden());
  await noBadge();
  await load();
  await noBadge();
  assert.equal(requests, 2);

  // A later release is still offered after ignoring the previous tag.
  await page.locator('#brand-ver').click();
  await checkNow({json:release('v0.9.3.102')}, /0\.9\.3\.102/);
  await badge.waitFor();
  await auto.uncheck();
  await page.clock.setSystemTime(start + 50 * hour);
  await load(route);
  assert.equal(requests, 3, 'Disabled automatic checks must stay disabled across restarts');
  assert.ok(!await auto.isChecked());
  await checkNow({json:release('v0.9.3.48')}, /已是最新版本/);
  await noBadge();

  for (const mock of [
    {json:{...release('v0.9.3.200'),prerelease:true}},
    {json:{...release('v0.9.3.200'),draft:true}},
    {json:release('v0.9.3.200-beta')},
    {status:404,json:{message:'Not Found'}}
  ]) {
    await checkNow(mock, /暂未发现正式发布/);
    await noBadge();
    assert.equal(await link.getAttribute('href'), releases);
  }
  for (const mock of [{json:[]}, {json:release('v0.9.3.200xyz')}, {status:503,json:{}}, null]) {
    await checkNow(mock, /检查更新失败.*网络/);
    await noBadge();
  }
  await noMissingTranslations();

  language = 'en';
  await load(route);
  assert.equal(await page.locator('html').getAttribute('lang'), 'en');
  assert.equal(await manual.innerText(), 'Check for updates');
  assert.ok(!await auto.isChecked());
  await checkNow({json:release('v0.9.3.47')}, /up to date/i);
  await noBadge();
  await checkNow({json:release('v0.9.3.103')}, /0\.9\.3\.103/);
  assert.equal(await badge.innerText(), 'New version v0.9.3.103');
  await checkNow(null, /Could not check for updates/);
  assert.equal(await badge.innerText(), 'New version v0.9.3.103', 'Network failure must preserve a previously verified release');
  await auto.check();
  assert.ok(await auto.isChecked());
  sim = true;
  const before = requests;
  await page.clock.setSystemTime(start + 75 * hour);
  await load(route);
  assert.equal(requests, before, 'The simulator must not query GitHub automatically');
  assert.ok(await auto.isDisabled());
  await checkNow({json:release('v0.9.3.48')}, /up to date/i);
  await noBadge();

  assert.deepEqual(errors, []);
  assert.deepEqual(unexpected, []);
  await context.close();
  console.log('Update UI passed: numeric versions, badge, ignore, 24 h cache, manual checks, offline errors, zh-CN/en.');
}

(async () => {
  const browser = await chromium.launch({channel:'msedge',headless:true});
  try { await check(browser); } finally { await browser.close(); }
})().catch(error => {console.error(error); process.exitCode = 1;});
