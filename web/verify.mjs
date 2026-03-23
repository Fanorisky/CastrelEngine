#!/usr/bin/env node
import http from 'node:http';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);

function loadPlaywright() {
  const candidates = [
    process.env.PLAYWRIGHT_PATH,
    'playwright',
    path.join(os.homedir(), '.cache/castrel-toolchains/browser-test/node_modules/playwright'),
  ].filter(Boolean);
  for (const candidate of candidates) {
    try {
      return require(candidate);
    } catch {
      // try next
    }
  }
  throw new Error('Playwright module not found. Set PLAYWRIGHT_PATH or install playwright.');
}

const args = process.argv.slice(2);
let distDir = '/tmp/castrel-web-build/dist';
let screenshotPath = '';
let mode = 'platformer';
let compat = false;
let phone = false;

for (let i = 0; i < args.length; i++) {
  if (args[i] === '--dist' && args[i + 1]) distDir = path.resolve(args[++i]);
  else if (args[i] === '--screenshot' && args[i + 1]) screenshotPath = path.resolve(args[++i]);
  else if (args[i] === '--mode' && args[i + 1]) mode = args[++i];
  else if (args[i] === '--compat') compat = true;
  else if (args[i] === '--phone') phone = true;
}

if (!fs.existsSync(path.join(distDir, 'index.html'))) {
  console.error(`Missing web bundle at ${path.join(distDir, 'index.html')}`);
  process.exit(1);
}

const mimeTypes = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.mjs': 'application/javascript; charset=utf-8',
  '.wasm': 'application/wasm',
  '.data': 'application/octet-stream',
  '.png': 'image/png',
  '.css': 'text/css; charset=utf-8',
};

function startServer(root) {
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      const urlPath = (req.url || '/').split('?')[0];
      const rel = urlPath === '/' ? 'index.html' : urlPath.replace(/^\/+/, '');
      const fullPath = path.resolve(root, rel);
      if (!fullPath.startsWith(root) || !fs.existsSync(fullPath) || fs.statSync(fullPath).isDirectory()) {
        res.writeHead(404);
        res.end('Not found');
        return;
      }
      const ext = path.extname(fullPath);
      res.writeHead(200, { 'Content-Type': mimeTypes[ext] || 'application/octet-stream' });
      fs.createReadStream(fullPath).pipe(res);
    });
    server.listen(0, '127.0.0.1', () => {
      const addr = server.address();
      resolve({ server, url: `http://127.0.0.1:${addr.port}/` });
    });
  });
}

async function run() {
  const { chromium, devices } = loadPlaywright();
  const { server, url: root } = await startServer(distDir);
  const url = root + (compat ? '?compat' : '');
  const browser = await chromium.launch({
    headless: true,
    args: [
      '--use-gl=angle',
      '--use-angle=swiftshader',
      '--enable-webgl',
      '--enable-unsafe-swiftshader',
      '--ignore-gpu-blocklist',
      '--autoplay-policy=no-user-gesture-required',
    ],
  });

  const consoleErrors = [];
  const pageErrors = [];
  const consoleLogs = [];
  const gameplay = [];

  try {
    const context = await browser.newContext(
      phone ? devices['Pixel 7 landscape'] : { viewport: { width: 1280, height: 820 } });
    const page = await context.newPage();

    page.on('console', (msg) => {
      const text = msg.text();
      consoleLogs.push(`[${msg.type()}] ${text}`);
      if (mode === 'physics' && text.includes('Pinfall ')) gameplay.push(text);
      if (msg.type() === 'error') consoleErrors.push(text);
    });
    page.on('pageerror', (err) => {
      pageErrors.push(String(err));
    });

    // Install synchronous per-frame WebGL2 pixel readback hook right after Device::present()
    // before the browser compositor clears the default drawing buffer.
    await page.addInitScript(() => {
      globalThis.__castrelCaptures = {};
      globalThis.__castrelCaptureRequest = null;

      globalThis.__onCastrelFrame = (info, canvas) => {
        const tag = globalThis.__castrelCaptureRequest;
        if (!tag || !canvas) return;
        globalThis.__castrelCaptureRequest = null;
        try {
          const gl = canvas.getContext('webgl2');
          if (!gl) {
            globalThis.__castrelCaptures[tag] = { error: 'no webgl2 context' };
            return;
          }
          const w = gl.drawingBufferWidth;
          const h = gl.drawingBufferHeight;
          const prevRead = gl.getParameter(gl.READ_FRAMEBUFFER_BINDING);
          gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
          const pixels = new Uint8Array(w * h * 4);
          gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
          gl.bindFramebuffer(gl.READ_FRAMEBUFFER, prevRead);

          // Downsample a 64x36 grid for compact pixel diff + diversity metrics.
          const cols = 64;
          const rows = 36;
          const sample = [];
          const unique = new Set();
          let nonBlack = 0;
          let sumR = 0, sumG = 0, sumB = 0;
          for (let ry = 0; ry < rows; ry++) {
            const py = Math.min(h - 1, Math.floor((ry + 0.5) * h / rows));
            for (let rx = 0; rx < cols; rx++) {
              const px = Math.min(w - 1, Math.floor((rx + 0.5) * w / cols));
              const idx = (py * w + px) * 4;
              const r = pixels[idx], g = pixels[idx + 1], b = pixels[idx + 2], a = pixels[idx + 3];
              sample.push(r, g, b);
              if (r > 8 || g > 8 || b > 8) nonBlack++;
              unique.add((r >> 3) << 10 | (g >> 3) << 5 | (b >> 3));
              sumR += r; sumG += g; sumB += b;
              void a;
            }
          }
          const total = cols * rows;
          globalThis.__castrelCaptures[tag] = {
            frame: info.frame,
            width: w,
            height: h,
            draws: info.draws,
            triangles: info.triangles,
            driver: info.driver,
            nonBlackRatio: nonBlack / total,
            uniqueColors: unique.size,
            avgRgb: [
              Math.round(sumR / total),
              Math.round(sumG / total),
              Math.round(sumB / total),
            ],
            sample,
          };
        } catch (err) {
          globalThis.__castrelCaptures[tag] = { error: String(err) };
        }
      };
    });

    await page.goto(url, { waitUntil: 'domcontentloaded', timeout: 30000 });

    // Wait for Castrel WebGL2 game loop to initialize and render initial frames.
    await page.waitForFunction(() => globalThis.__castrel && globalThis.__castrel.frame >= 15, null, {
      timeout: 30000,
    });

    const captureFrame = async (tag) => {
      await page.evaluate((t) => {
        globalThis.__castrelCaptureRequest = t;
      }, tag);
      await page.waitForFunction((t) => Boolean(globalThis.__castrelCaptures[t]), tag, {
        timeout: 15000,
      });
      return page.evaluate((t) => globalThis.__castrelCaptures[t], tag);
    };

    const before = await captureFrame('before');
    if (before.error) throw new Error(`WebGL2 pixel readback failed (before): ${before.error}`);

    // Focus canvas and send real gameplay input.
    const canvas = page.locator('#canvas');
    await canvas.click();

    if (mode === 'physics' && !gameplay.some((line) => /Pinfall score [1-9]/.test(line))) {
      // The initial marble must land before the input under test.
      await page.waitForEvent('console', {
        predicate: (msg) => /Pinfall score [1-9]/.test(msg.text()),
        timeout: 45000,
      });
    }

    if (mode === 'platformer') {
      // Press Enter to start from Title -> Playing, then run right and jump to collect shards.
      await page.keyboard.press('Enter');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 10, before.frame, {
        timeout: 15000,
      });
      await page.keyboard.down('ArrowRight');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 22, before.frame, {
        timeout: 15000,
      });
      await page.keyboard.down('Space');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 32, before.frame, {
        timeout: 15000,
      });
      await page.keyboard.up('Space');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 55, before.frame, {
        timeout: 15000,
      });
      await page.keyboard.up('ArrowRight');
    } else if (mode === 'physics') {
      await page.keyboard.press('Space');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 20, before.frame, {
        timeout: 30000,
      });
      if (gameplay.filter((line) => line.includes('Pinfall score ')).length < 2) {
        await page.waitForEvent('console', {
          predicate: (msg) => /Pinfall score [1-9]/.test(msg.text()),
          timeout: 45000,
        });
      }
    } else {
      await page.keyboard.down('ArrowRight');
      await page.waitForFunction((startFrame) => globalThis.__castrel.frame >= startFrame + 35, before.frame, {
        timeout: 15000,
      });
      await page.keyboard.up('ArrowRight');
    }

    const after = await captureFrame('after');
    if (after.error) throw new Error(`WebGL2 pixel readback failed (after): ${after.error}`);

    // Compute pixel difference ratio between before (title) and after (active gameplay).
    let changedSamples = 0;
    const sampleCount = before.sample.length / 3;
    for (let i = 0; i < before.sample.length; i += 3) {
      const dr = Math.abs(before.sample[i] - after.sample[i]);
      const dg = Math.abs(before.sample[i + 1] - after.sample[i + 1]);
      const db = Math.abs(before.sample[i + 2] - after.sample[i + 2]);
      if (dr + dg + db > 15) changedSamples++;
    }
    const pixelDiffRatio = changedSamples / sampleCount;

    if (screenshotPath) {
      fs.mkdirSync(path.dirname(screenshotPath), { recursive: true });
      await page.screenshot({ path: screenshotPath });
    }

    const fatalError = await page.evaluate(() => globalThis.__castrelError || null);
    const screen = await page.evaluate(() => ({
      runtime: document.querySelector('script[src]').getAttribute('src'),
      width: Math.round(innerWidth * devicePixelRatio),
      height: Math.round(innerHeight * devicePixelRatio),
    }));

    const summary = {
      ok: true,
      url,
      mode,
      runtime: screen.runtime,
      driver: after.driver,
      canvasSize: [after.width, after.height],
      frameBefore: before.frame,
      frameAfter: after.frame,
      frameDelta: after.frame - before.frame,
      drawsAfter: after.draws,
      trianglesAfter: after.triangles,
      nonBlackRatioBefore: Number(before.nonBlackRatio.toFixed(4)),
      nonBlackRatioAfter: Number(after.nonBlackRatio.toFixed(4)),
      uniqueColorsBefore: before.uniqueColors,
      uniqueColorsAfter: after.uniqueColors,
      avgRgbBefore: before.avgRgb,
      avgRgbAfter: after.avgRgb,
      pixelDiffRatio: Number(pixelDiffRatio.toFixed(4)),
      consoleErrorCount: consoleErrors.length,
      pageErrorCount: pageErrors.length,
      fatalError,
      screenshotPath: screenshotPath || null,
      ...(mode === 'physics' && { gameplay }),
    };

    const failures = [];
    if (mode === 'physics') {
      const scores = gameplay.filter((line) => line.includes('Pinfall score '))
        .map((line) => Number(line.split('Pinfall score ')[1]));
      if (!gameplay.some((line) => line.includes('Pinfall ready')) ||
          !gameplay.some((line) => line.includes('Pinfall drop 2')) ||
          scores.length < 2 || !(scores[0] > 0 && scores[1] > scores[0])) {
        failures.push('Expected a second drop and an increased SQLite score');
      }
    }
    if ((screen.runtime === 'index.compat.js') !== compat) failures.push(`Unexpected runtime ${screen.runtime}`);
    if (Math.abs(after.width - screen.width) > 1 || Math.abs(after.height - screen.height) > 1) {
      failures.push(`The canvas does not fill the ${screen.width}x${screen.height} screen: ${after.width}x${after.height}`);
    }
    if (fatalError) failures.push(`Castrel fatal error: ${fatalError}`);
    if (consoleErrors.length > 0) failures.push(`Console errors: ${consoleErrors.join('; ')}`);
    if (pageErrors.length > 0) failures.push(`Page errors: ${pageErrors.join('; ')}`);
    if (!String(after.driver).includes('WebGL')) failures.push(`Expected WebGL driver, got: ${after.driver}`);
    if (after.frame <= before.frame + 10) failures.push(`Game loop did not advance enough: ${before.frame} -> ${after.frame}`);
    if (before.nonBlackRatio < 0.2 || after.nonBlackRatio < 0.2) failures.push(`Rendered canvas looks blank (nonBlackRatio: ${before.nonBlackRatio}, ${after.nonBlackRatio})`);
    if (before.uniqueColors < 10 || after.uniqueColors < 10) failures.push(`Rendered canvas lacks visual diversity (uniqueColors: ${before.uniqueColors}, ${after.uniqueColors})`);
    if (pixelDiffRatio < 0.03) failures.push(`Canvas did not visibly respond to input/progression (pixelDiffRatio=${pixelDiffRatio.toFixed(4)})`);

    if (failures.length > 0) {
      summary.ok = false;
      summary.failures = failures;
      console.error(JSON.stringify(summary, null, 2));
      process.exitCode = 1;
      return;
    }

    console.log(JSON.stringify(summary, null, 2));
  } finally {
    await browser.close();
    server.close();
  }
}

run().catch((err) => {
  console.error(err);
  process.exit(1);
});
