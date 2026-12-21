const fs = require('fs');
const {chromium} = require(process.env.PLAYRX_TOOLS ? process.env.PLAYRX_TOOLS + '/node_modules/playwright' : 'playwright');
(async () => {
  fs.mkdirSync('build/ui-check', {recursive:true});
  const browser = await chromium.launch({channel:'msedge',headless:true});
  const page = await browser.newPage({viewport:{width:1440,height:1000}});
  const errors = [];
  page.on('pageerror',error=>errors.push(error.message));
  await page.goto('http://localhost:8090');
  await page.waitForTimeout(800);
  const results = [];
  for (const route of ['live','pilots','obs','node','adapters','settings/language','settings/receivers','settings/picture','settings/obs','settings/data','settings/updates','log']) {
    await page.goto('http://localhost:8090/#/'+route);
    await page.waitForTimeout(route==='log'?2300:450);
    const content = await page.locator('#view').innerText();
    const attributes = await page.locator('#view').evaluate(element=>[...element.querySelectorAll('[title],[placeholder]')].map(node=>[node.getAttribute('title'),node.getAttribute('placeholder')]).flat().filter(Boolean));
    results.push({route,content,attributes,missing:await page.evaluate(()=>window.playrxMissingTranslations())});
    await page.screenshot({path:'build/ui-check/'+route.replaceAll('/','-')+'.png',fullPage:true});
  }
  fs.writeFileSync('build/ui-check/results.json',JSON.stringify({errors,results},null,2));
  console.log(JSON.stringify({errors,pages:results.length,missing:[...new Set(results.flatMap(result=>result.missing))]},null,2));
  await browser.close();
})().catch(error=>{console.error(error);process.exit(1)});
