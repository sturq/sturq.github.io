// Checks both versions of the scene in headless Chromium, on the CPU:
//   PLAYWRIGHT=/path/to/playwright-core node scripts/check-scene.mjs [OUTPUT_DIR] [ORIGINAL_SITE_DIR]
// With ORIGINAL_SITE_DIR the 2D version must match that copy of the site pixel for pixel.
import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {readFile, mkdir} from 'node:fs/promises';
import {createRequire} from 'node:module';
import path from 'node:path';
const {chromium} = createRequire(import.meta.url)(process.env.PLAYWRIGHT || 'playwright-core');
const root = path.resolve(import.meta.dirname, '..'), [out = 'scene-check', original] = process.argv.slice(2);
await mkdir(out, {recursive: true});
const types = {'.html': 'text/html', '.css': 'text/css', '.js': 'text/javascript', '.svg': 'image/svg+xml', '.webp': 'image/webp', '.woff2': 'font/woff2'};
const serve = dir => new Promise(done => {
  const s = createServer(async (q, r) => {
    let p;
    try { p = decodeURIComponent(new URL(q.url, 'http://x').pathname); } catch { r.writeHead(400); r.end(); return; }
    if (p.includes('\\') || p.split('/').includes('..')) { r.writeHead(400); r.end(); return; }
    if (p.endsWith('/')) p += 'index.html'; if (p === '/favicon.ico') { r.writeHead(204); r.end(); return; }
    try { const d = await readFile(path.join(dir, p)); r.writeHead(200, {'content-type': types[path.extname(p)] || 'application/octet-stream'}); r.end(d); } catch { r.writeHead(404); r.end(); }
  }).listen(0, 'localhost', () => done({url: `http://localhost:${s.address().port}`, close: () => s.close()}));
});
const site = await serve(root), old = original && await serve(original);
const browser = await chromium.launch({executablePath: process.env.CHROMIUM || '/usr/bin/chromium-browser', args: ['--no-sandbox', '--disable-dev-shm-usage', '--use-angle=swiftshader', '--enable-unsafe-swiftshader']});
const SIZES = {desktop: {viewport: {width: 1440, height: 900}}, mobile: {viewport: {width: 390, height: 844}, isMobile: true, hasTouch: true, deviceScaleFactor: 2}};
async function open(url, options = {}, init, arg) {
  const context = await browser.newContext(options), page = await context.newPage(), bad = [];
  page.on('pageerror', e => bad.push(String(e))); page.on('console', m => m.type() === 'error' && bad.push(m.text() + ' ' + m.location().url));
  page.on('request', q => { if (!/^(http:\/\/localhost|data:|blob:)/.test(q.url())) bad.push('external ' + q.url()); });
  if (init) await page.addInitScript(init, arg);
  await page.goto(url, {waitUntil: 'load', timeout: 90000});
  return {page, bad, close: () => context.close()};
}
const live = (page, on = true) => page.waitForFunction(on => (document.querySelector('.space').dataset.scene === '3d') === on, on, {timeout: 90000, polling: 100});
const state = page => page.evaluate(() => ({
  scene: document.querySelector('.space').dataset.scene || '2d', canvases: document.querySelectorAll('.camera canvas').length,
  stills: [...document.querySelectorAll(['rings', 'totem', 'thorn', 'bloom', 'blob', 'near'].map(n => 'img.' + n).join())].filter(i => i.checkVisibility({visibilityProperty: true}) && i.naturalWidth).length,
  overflow: document.documentElement.scrollWidth - innerWidth}));
const only = process.env.ONLY;
const check = async (name, run) => { if (only && !name.includes(only)) return; await run(); console.log('ok', name); };
// Pretends the software renderer is a real GPU, with an adjustable cost per frame.
const pretend = cost => {
  const get = HTMLCanvasElement.prototype.getContext;
  HTMLCanvasElement.prototype.getContext = function (kind, o) { return get.call(this, kind, kind === 'webgl2' ? {...o, failIfMajorPerformanceCaveat: false} : o); };
  Object.defineProperty(navigator, 'hardwareConcurrency', {get: () => 8}); Object.defineProperty(navigator, 'deviceMemory', {get: () => 8});
  window.cost = cost; window.draws = 0;
  const P = WebGL2RenderingContext.prototype, clear = P.clear;
  P.clear = function (m) { window.draws++; const until = performance.now() + window.cost; while (performance.now() < until); return clear.call(this, m); };
  const real = P.drawElements; let first = 0; P.drawElements = function (...a) { if (first++ < 8) real.apply(this, a); };   // cheap after the first frame
  // A CPU cannot composite this page at 60 Hz, so the fast device gets an even clock instead of the real one.
  if (!cost) {
    const pen = CanvasRenderingContext2D.prototype, copy = pen.drawImage; let copies = 0; pen.drawImage = function (...a) { if (copies++ < 12) copy.apply(this, a); };
    P.clear = function (m) { if (window.draws++ < 2) clear.call(this, m); };
    let clock = 1000; window.frames = 0; window.requestAnimationFrame = f => setTimeout(() => { window.frames++; f(clock += window.hitch || 16.7); window.hitch = 0; }, 4); window.cancelAnimationFrame = clearTimeout; }
};
try {
  await check('speed rule', async () => {
    const {page, close} = await open(site.url + '/?scene=2d');
    const r = await page.evaluate(async () => {
      const {slowness} = await import('/sculptures.js');
      const play = steps => { const w = slowness(); let t = 1000; for (const [n, ms] of steps) { if (!n) { w.pause(); t += ms; continue; } for (let i = 0; i < n; i++) if (w.tick(t += ms)) return Math.round(t); } return 0; };
      return {fast: play([[2000, 16.7]]), thirty: play([[1000, 33.4]]), hitch: play([[200, 16.7], [1, 6000], [600, 16.7]]), warmup: play([[10, 140], [600, 16.7]]),
        spells: play([[200, 16.7], [40, 60], [200, 16.7], [40, 60], [200, 16.7]]), hidden: play([[300, 16.7], [0, 60000], [300, 16.7]]), slow: play([[400, 55]]), crawl: play([[20, 2500]])};
    });
    assert.ok(r.slow > 5000 && r.slow < 8500 && r.crawl); for (const k of ['fast', 'thirty', 'hitch', 'warmup', 'spells', 'hidden']) assert.equal(r[k], 0, k);
    await close();
  });
  for (const [size, options] of Object.entries(SIZES)) for (const where of ['/', '/projects/']) {
    const tag = size + (where === '/' ? '-home' : '-projects');
    await check(`3D ${tag}`, async () => {
      const {page, bad, close} = await open(site.url + where + '?scene=3d', options); await live(page);
      assert.deepEqual(await state(page), {scene: '3d', canvases: 6, stills: 0, overflow: 0});
      const ink = () => page.evaluate(() => [...document.querySelectorAll('.camera canvas')].map(c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let n = 0, h = 0; for (let i = 3; i < d.length; i += 4) { n += d[i] > 200; h = (h*31 + d[i-1]) | 0; } return [+(n/(d.length/4)).toFixed(3), h]; }));
      const a = await ink();
      for (const part of [0, .25, .5, .75, 1]) {
        await page.evaluate(k => scrollTo({top: k*(document.documentElement.scrollHeight - innerHeight), behavior: 'instant'}), part); await page.waitForTimeout(1500);
        await page.screenshot({path: `${out}/${tag}-3d-${part*100}.png`, timeout: 90000});
      }
      const b = await ink(); assert.ok(a.some((v, i) => v[1] !== b[i][1]), 'meshes move'); console.log('  opaque share', b.map(v => v[0]).join(' '));
      assert.deepEqual(bad, []); await close();
    });
    await check(`2D ${tag}`, async () => {                        // plain headless Chromium has no GPU, so it gets the stills by itself
      const {page, bad, close} = await open(site.url + where, options); await page.waitForTimeout(2500);
      assert.deepEqual(await state(page), {scene: '2d', canvases: 0, stills: 6, overflow: 0});
      await page.screenshot({path: `${out}/${tag}-2d.png`, timeout: 90000}); assert.deepEqual(bad.filter(m => !/WebGL/.test(m)), []); await close();
      if (!old) return;
      const shots = [];
      for (const s of [site, old, old]) { const v = await open(s.url + where, {...options, reducedMotion: 'reduce'}); await v.page.evaluate(() => document.fonts.ready); await v.page.evaluate(() => Promise.all([...document.images].map(i => i.decode().catch(() => {})))); await v.page.waitForTimeout(1500); shots.push(await v.page.screenshot()); await v.close(); }
      // Text antialiasing in software Chromium varies by a level between identical loads, so the
      // original is shot twice and the new page may differ from it no more than it differs from itself.
      const blank = await open('about:blank'), [now, noise] = await blank.page.evaluate(async list => {
        const px = async b => { const i = await createImageBitmap(await (await fetch('data:image/png;base64,' + b)).blob()), c = new OffscreenCanvas(i.width, i.height), g = c.getContext('2d'); g.drawImage(i, 0, 0); return g.getImageData(0, 0, i.width, i.height).data; };
        const [a, b, c] = await Promise.all(list.map(px)), diff = (x, y) => { let n = 0, m = 0; for (let i = 0; i < x.length; i++) { const d = Math.abs(x[i] - y[i]); if (d) { n++; m = Math.max(m, d); } } return {n, m}; };
        return [diff(a, b), diff(b, c)];
      }, shots.map(b => b.toString('base64'))); await blank.close();
      console.log(`  2D vs original: ${now.n} channel values differ, by at most ${now.m}; original vs itself: ${noise.n}, at most ${noise.m}`);
      assert.ok(now.m <= Math.max(1, noise.m) && now.n <= Math.max(64, 2*noise.n), 'same pixels as the original');
    });
  }
  await check('close-ups', async () => {
    const {page, close} = await open(site.url + '/?scene=3d', SIZES.desktop); await live(page);
    const tiles = await page.evaluate(() => [...document.querySelectorAll('.camera canvas')].map(c => [c.className, c.toDataURL()]));
    const {writeFile} = await import('node:fs/promises'); for (const [n, d] of tiles) await writeFile(`${out}/tile-${n}.png`, Buffer.from(d.split(',')[1], 'base64'));
    await close();
  });
  await check('slow device falls back and stays there', async () => {
    const {page, close} = await open(site.url + '/', SIZES.mobile, pretend, 70); await live(page); const t = Date.now(); await live(page, false);
    console.log(`  after ${((Date.now()-t)/1000).toFixed(1)} s`);
    assert.deepEqual(await state(page), {scene: '2d', canvases: 0, stills: 6, overflow: 0});
    const n = await page.evaluate(() => window.draws); await page.waitForTimeout(1500); assert.equal(await page.evaluate(() => window.draws), n, 'rendering stopped');
    await page.goto(site.url + '/projects/'); await page.waitForTimeout(2500); assert.equal((await state(page)).scene, '2d'); assert.equal(await page.evaluate(() => window.draws), 0);
    await close();
  });
  await check('fast device keeps 3D, one hitch is forgiven', async () => {
    const {page, close} = await open(site.url + '/', SIZES.mobile, pretend, 0); await live(page);
    const pass = n => page.evaluate(n => new Promise(done => { const end = window.frames + n, look = () => window.frames < end ? setTimeout(look, 50) : done(); look(); }), n);
    await pass(350); await page.evaluate(() => { window.hitch = 5000; }); await pass(600);
    assert.equal((await state(page)).scene, '3d');
    await page.emulateMedia({reducedMotion: 'reduce'}); await live(page, false); assert.equal((await state(page)).stills, 6);
    await page.emulateMedia({reducedMotion: 'no-preference'}); await live(page); await close();
  });
  await check('lost context falls back', async () => {
    const {page, close} = await open(site.url + '/', SIZES.mobile, () => {
      const get = HTMLCanvasElement.prototype.getContext; HTMLCanvasElement.prototype.getContext = function (k, o) { const c = get.call(this, k, k === 'webgl2' ? {...o, failIfMajorPerformanceCaveat: false} : o); if (k === 'webgl2') window.gl = c; return c; };
      Object.defineProperty(navigator, 'hardwareConcurrency', {get: () => 8});
    });
    await live(page); await page.evaluate(() => window.gl.getExtension('WEBGL_lose_context').loseContext()); await live(page, false); assert.equal((await state(page)).stills, 6); await close();
  });
} finally { await browser.close(); site.close(); old?.close(); }
