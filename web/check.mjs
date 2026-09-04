#!/usr/bin/env node
// Check shaders and WebSocket in both web runtimes. The page draws one green box per check.
// Usage: node web/check.mjs --rook PATH [--screenshot FILE]
import { execFileSync, spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';
import { launchChromium, startServer } from './browser.mjs';

const option = (name) => {
  const index = process.argv.indexOf(`--${name}`);
  return index < 0 ? '' : path.resolve(process.argv[index + 1]);
};
const rook = option('rook');
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'castrel-web-check-'));
const peer = spawn(rook, ['run', path.join(root, 'web/check/server.rook')],
  { stdio: ['ignore', 'pipe', 'inherit'] });
let server, browser;
try {
  const address = await new Promise((resolve, reject) => {
    createInterface({ input: peer.stdout }).once('line', resolve);
    setTimeout(() => reject(new Error('the WebSocket server did not start')), 30000).unref();
    peer.once('exit', () => reject(new Error('the WebSocket server stopped')));
  });
  const game = path.join(work, 'game');
  fs.cpSync(path.join(root, 'web/check'), game, { recursive: true });
  fs.cpSync(path.join(root, 'tests/cases/shaders'), path.join(game, 'assets'), { recursive: true });
  fs.writeFileSync(path.join(game, 'assets/server.txt'), `${address}\n`);
  // A 2x1 PNG with a red and a blue pixel.
  fs.writeFileSync(path.join(game, 'assets/pair.png'), Buffer.from(
    'iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAIAAAB7QOjdAAAAD0lEQVR4nGP4z8DAwPAfAAcAAf9+CLHQAAAAAElFTkSu' +
    'QmCC', 'base64'));
  fs.writeFileSync(path.join(game, 'assets/green.png'), Buffer.from(
    'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAA' +
    'AADElEQVR4nGNg+M8AAAICAQB7CYF4AAAAAElFTkSuQmCC', 'base64'));
  execFileSync(rook, ['build', game, '--target', 'web', '-o', path.join(work, 'dist')],
    { stdio: 'inherit' });
  server = await startServer(path.join(work, 'dist'));
  browser = await launchChromium();
  for (const query of ['', '?compat']) {
    const page = await browser.newPage({ viewport: { width: 1200, height: 640 } });
    const log = [];
    page.on('console', (message) => log.push(message.text()));
    page.on('pageerror', (error) => log.push(String(error)));
    await page.addInitScript(() => {
      // The canvas is mirrored, so x counts from the right.
      const points = { sprite: [100, 20], surface: [60, 32], main: [35, 20], loop: [15, 20],
        stack: [105, 50], kernel: [55, 50], copies: [80, 50],
        mask: [13, 52] };
      globalThis.__onCastrelFrame = (info, canvas) => {
        const gl = canvas.getContext('webgl2');
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
        const scale = gl.drawingBufferWidth / 120;
        globalThis.__colors = Object.fromEntries(Object.entries(points).map(([name, [x, y]]) => {
          const pixel = new Uint8Array(4);
          gl.readPixels(x * scale, gl.drawingBufferHeight - y * scale, 1, 1, gl.RGBA,
            gl.UNSIGNED_BYTE, pixel);
          return [name, [...pixel].slice(0, 3).join()];
        }));
      };
    });
    await page.goto(server.url + query);
    const green = '0,255,0';
    const expected = { sprite: green, surface: '255,0,255', main: green, loop: green, stack: green,
      kernel: green, copies: green, mask: green };
    try {
      await page.waitForFunction((wanted) => {
        const colors = globalThis.__colors;
        return colors && Object.keys(wanted).every((key) => colors[key] === wanted[key]);
      }, expected, { timeout: 30000 });
    } catch {
      const colors = await page.evaluate(() => globalThis.__colors);
      throw new Error(`${query || 'default'}: ${JSON.stringify(colors)}\n${log.join('\n')}`);
    }
    if (option('screenshot')) await page.screenshot({ path: option('screenshot') });
    await page.close();
    console.log(`${query || 'default'}: ok`);
  }
} finally {
  await browser?.close();
  server?.server.close();
  peer.kill();
  fs.rmSync(work, { recursive: true, force: true });
}
