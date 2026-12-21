const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require(process.env.PLAYRX_TOOLS ? process.env.PLAYRX_TOOLS + '/node_modules/playwright' : 'playwright');

async function main() {
  const root = path.resolve(__dirname, '..');
  const source = fs.readFileSync(path.join(root, 'web/icon.svg'), 'utf8');
  const sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256];
  const browser = await chromium.launch({channel: 'msedge', headless: true});
  const frames = [];
  try {
    const page = await browser.newPage({deviceScaleFactor: 1});
    await page.setContent(`<style>html,body{margin:0;background:transparent}svg{display:block;width:100vw;height:100vh}</style>${source}`);
    for (const size of [...sizes, 512]) {
      await page.setViewportSize({width: size, height: size});
      const png = await page.screenshot({omitBackground: true});
      if (size === 512) fs.writeFileSync(path.join(root, 'web/icon.png'), png);
      else frames.push({size, png});
    }
  } finally {
    await browser.close();
  }
  const header = Buffer.alloc(6 + 16 * frames.length);
  header.writeUInt16LE(1, 2);
  header.writeUInt16LE(frames.length, 4);
  let offset = header.length;
  frames.forEach(({size, png}, index) => {
    const entry = 6 + 16 * index;
    header[entry] = size === 256 ? 0 : size;
    header[entry + 1] = size === 256 ? 0 : size;
    header.writeUInt16LE(1, entry + 4);
    header.writeUInt16LE(32, entry + 6);
    header.writeUInt32LE(png.length, entry + 8);
    header.writeUInt32LE(offset, entry + 12);
    offset += png.length;
  });
  fs.writeFileSync(path.join(root, 'web/icon.ico'), Buffer.concat([header, ...frames.map(frame => frame.png)]));
  console.log(`Built web/icon.ico (${sizes.join(', ')} px) and web/icon.png (512 px)`);
}

main().catch(error => { console.error(error); process.exitCode = 1; });
