// Give the real web runtime controlled display timestamps. Count game updates
// separately from draws, since 60 draws can hide 30 repeated positions.
import assert from 'node:assert/strict';
import path from 'node:path';
import { launchChromium, startServer } from './browser.mjs';

const browser = await launchChromium();
const { server, url } = await startServer(path.resolve(process.argv[2]));
try {
  for (const variant of ['', '?compat']) {
    const page = await browser.newPage({ viewport: { width: 128, height: 72 } });
    const frames = [];
    page.on('console', message => {
      const line = message.text().match(/^\[castrel\] steps (.*)$/);
      if (line) frames.push(line[1].split(' ').map(Number));
    });
    await page.addInitScript(() => {
      let now = 1000, id = 0;
      const pending = new Map();
      performance.now = () => now;
      window.requestAnimationFrame = fn => {
        pending.set(++id, fn);
        return id;
      };
      window.cancelAnimationFrame = key => pending.delete(key);
      const channel = new MessageChannel();
      window.refresh = async time => {
        now = Math.max(now, time);
        const callbacks = [...pending.values()];
        pending.clear();
        for (const callback of callbacks) callback(time);
        // Both JSPI and Asyncify must finish the draw and request the next callback.
        await new Promise(resolve => {
          channel.port1.onmessage = resolve;
          channel.port2.postMessage(0);
        });
      };
      window.waiting = () => pending.size;
    });
    await page.goto(url + variant);
    await page.waitForFunction(() => window.__castrel?.frame === 1, null, { polling: 50 });
    const runtime = await page.locator('script[src]').getAttribute('src');
    assert.equal(runtime, variant ? 'index.compat.js' : 'index.js',
      'the default pacing test needs a browser with JSPI support');
    const counts = await page.evaluate(async () => {
      // This callback predates the game. It must not produce a negative frame duration.
      await refresh(990);
      const start = __castrel.frame;
      // An initial 12 ms gap used to leave the accumulator at a phase where the
      // game alternated two updates with none for the rest of the 90 Hz run.
      for (let i = 0; i <= 360; ++i) await refresh(1012 + i * 1000 / 90);
      const first = __castrel.frame;
      for (let i = 1; i <= 144; ++i) await refresh(5012 + i * 1000 / 144);
      const second = __castrel.frame;
      await refresh(6012 + 1000 / 30);
      await refresh(6012 + 1000 / 30 + 500);
      const stalled = __castrel.frame;
      const resume = 6012 + 1000 / 30 + 500;
      for (let i = 1; i <= 160; ++i) await refresh(resume + i * 1000 / 30);
      const slow = __castrel.frame;
      // Twenty seconds at 59.94 Hz crosses the point where a rigid 60 Hz
      // deadline would count an extra update on an ordinary display interval.
      const begin = resume + 160 * 1000 / 30;
      for (let i = 1; i <= 1200; ++i) await refresh(begin + i * 1001 / 60);
      const near = __castrel.frame;
      // Displays that are a little faster than they say.
      const then = begin + 1200 * 1001 / 60;
      for (let i = 1; i <= 1200; ++i) await refresh(then + i * 1000 / 60.6);
      const fast = __castrel.frame;
      const visibility = [true, false].map(hidden => {
        Object.defineProperty(document, 'hidden', { value: hidden, configurable: true });
        document.dispatchEvent(new Event('visibilitychange'));
        return waiting();
      });
      return { start, first, second, stalled, slow, near, fast, visibility };
    });
    assert.equal(frames.length, counts.fast);
    const steady = frames.slice(counts.start + 1, counts.second);
    assert.ok(steady.every(([steps]) => steps === 1), 'one update per scheduled frame');
    assert.equal(counts.start, 1, 'ignore old display callbacks at startup');
    assert.equal(counts.first, 242, 'initial draw, first refresh and 240 capped frames');
    assert.equal(counts.second - counts.first, 60, 'one second at 144 Hz');
    assert.ok(steady.some(([, ms]) => ms < 13) && steady.some(([, ms]) => ms > 21),
      'the game can still measure the real display intervals');
    assert.ok(frames[counts.first - 1][2] > frames[0][2], 'steady 60 FPS allows sharper rendering');
    assert.deepEqual(frames.slice(counts.second, counts.stalled).map(f => f[0]), [2, 8]);
    assert.equal(counts.slow - counts.stalled, 160);
    assert.ok(frames.slice(counts.stalled, counts.slow).every(([steps]) => steps === 2));
    assert.equal(frames[counts.slow - 1][2], 0.5, 'sustained 30 FPS lowers quality');
    assert.equal(counts.near - counts.slow, 1200);
    assert.ok(frames.slice(counts.slow).every(([steps]) => steps === 1), 'no drift at 59.94 Hz');
    assert.equal(counts.fast - counts.near, 1200, 'no lost frame at 60.6 Hz');
    assert.deepEqual(counts.visibility, [0, 1], 'a single callback after resuming');
    await page.close();
    console.log(`Frame pacing (${variant || 'default'}) passed`);
  }
} finally {
  await browser.close();
  server.close();
}
