// Check the actual site packs. Count operations instead of relying on frame times on CI.
import assert from 'node:assert/strict'
import path from 'node:path'
import { launchChromium, startServer } from '../../web/browser.mjs'

const browser = await launchChromium()
const { server, url } = await startServer(path.resolve(import.meta.dirname, '../public/play'))
try {
  for (const game of ['collisions', 'sprites', 'passes', 'decals']) {
    const page = await browser.newPage({ viewport: { width: 640, height: 360 }, deviceScaleFactor: 2 })
    const errors = []
    page.on('pageerror', error => errors.push(error.message))
    await page.addInitScript(() => {
      const gl = WebGL2RenderingContext.prototype
      const calls = window.calls = { width: 0, height: 0, readPixels: 0, getError: 0, createVertexArray: 0 }
      for (const name of ['renderbufferStorageMultisample', 'readPixels', 'getError', 'createVertexArray']) {
        const original = gl[name]
        gl[name] = function (...args) {
          if (name === 'renderbufferStorageMultisample') {
            calls.width = Math.max(calls.width, args[3])
            calls.height = Math.max(calls.height, args[4])
          } else if (window.castrelFrame >= 5) calls[name]++
          return original.apply(this, args)
        }
      }
    })
    await page.goto(url + '?game=' + game)
    await page.waitForFunction(() => window.castrelFrame >= 12 || window.__castrelError)
    assert.equal(await page.evaluate(() => window.__castrelError), undefined, game)
    if (game === 'sprites') {
      // Hold Right until the runner reaches the edge. Only its pose changes there.
      await page.keyboard.down('ArrowRight')
      await page.waitForFunction(start => castrelFrame >= start + 120, await page.evaluate(() => castrelFrame))
      await page.evaluate(() => {
        const report = Module.onCastrelFrame
        const pictures = new Set()
        const start = castrelFrame
        Module.onCastrelFrame = info => {
          report(info)
          if ((info.frame - start) % 4 === 0) pictures.add(Module.canvas.toDataURL())
          if (info.frame >= start + 24) {
            Module.onCastrelFrame = report
            window.poses = pictures.size
          }
        }
      })
      await page.waitForFunction(() => window.poses !== undefined)
      assert.ok(await page.evaluate(() => window.poses > 1), 'the run animation should advance')
    }
    if (game === 'decals') {
      // The next splash rebuilds a mesh after initialization.
      await page.waitForFunction(() => calls.createVertexArray > 0)
    }
    const calls = await page.evaluate(() => window.calls)
    if (game === 'collisions') assert.deepEqual([calls.width, calls.height], [640, 360])
    if (game === 'passes') assert.equal(calls.readPixels, 0, 'color the passes on the GPU')
    if (game === 'decals') assert.equal(calls.getError, 0, 'avoid blocking mesh upload checks')
    assert.deepEqual(errors, [], game)
    await page.close()
    console.log(game + ' passed')
  }
} finally {
  await browser.close()
  server.close()
}
