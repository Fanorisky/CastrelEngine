// Uses the playground of the built site in Chromium. Usage: check-playground.mjs [screenshot folder]
// PLAYWRIGHT_PATH names the playwright package when it is not installed here.
import assert from 'node:assert/strict'
import { createServer } from 'node:http'
import { readFile } from 'node:fs/promises'
import { createRequire } from 'node:module'
import path from 'node:path'
import { samples } from '../.vitepress/theme/games.mjs'

const { chromium } = createRequire(import.meta.url)(process.env.PLAYWRIGHT_PATH || 'playwright')
const shots = process.argv[2]
const dist = path.resolve(import.meta.dirname, '../.vitepress/dist')
const types = { html: 'text/html', js: 'text/javascript', css: 'text/css', json: 'application/json', wasm: 'application/wasm', svg: 'image/svg+xml' }
const server = createServer(async (request, response) => {
  const name = decodeURIComponent(new URL(request.url, 'http://x').pathname).replace('/CastrelEngine/', '/')
  try {
    const data = await readFile(path.join(dist, path.normalize(name)))
    response.writeHead(200, { 'Content-Type': types[name.split('.').pop()] || 'application/octet-stream' }).end(data)
  } catch { response.writeHead(404).end() }
}).listen(0, '127.0.0.1')
await new Promise(done => server.on('listening', done))
const home = `http://127.0.0.1:${server.address().port}/CastrelEngine/playground.html`
const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] })

async function open(hash = '', options = {}, script) {
  const context = await browser.newContext({ viewport: { width: 1360, height: 860 }, ...options })
  if (script) await context.addInitScript(script)
  const page = await context.newPage()
  page.problems = []
  page.on('pageerror', error => page.problems.push(String(error)))
  await page.goto(home + hash)
  await page.waitForFunction(() => document.querySelector('.pg-text textarea')?.value)
  return page
}
const game = page => page.frames().find(frame => frame.url().includes('/play/'))
const output = page => page.locator('.pg-output').innerText()
const edit = (page, text) => page.locator('.pg-text textarea').fill(text)
const code = page => page.locator('.pg-text textarea').inputValue()
async function frames(page, count) {
  await page.waitForSelector('.player-screen iframe', { timeout: 30000 })
  await page.waitForFunction(count => (document.querySelector('.player-screen iframe')?.contentWindow.castrelFrame || 0) >= count, count, { timeout: 40000 })
}
const run = page => page.click('.pg-run')
const shoot = async (page, name) => { if (shots) await page.screenshot({ path: path.join(shots, name + '.png') }) }
const picture = async page => (await page.locator('.player-screen').screenshot()).toString('base64')

async function editing() {
  const page = await open()
  await run(page)
  await frames(page, 20)
  await shoot(page, 'waves')
  const marker = await game(page).evaluate(() => (globalThis.marker = Math.random()))
  const source = await code(page)
  await edit(page, source.replace('return Vec4(color', 'return Vec4(1, 0, 0, 1) * 1 + 0 * Vec4(color'))
  await page.waitForFunction(() => {
    const canvas = document.querySelector('.player-screen iframe').contentWindow
    return canvas.castrelFrame > 60
  }, null, { timeout: 30000 })
  await page.waitForTimeout(1500)
  const pixel = await page.evaluate(async data => {
    const image = await createImageBitmap(await (await fetch('data:image/png;base64,' + data)).blob())
    const context = new OffscreenCanvas(image.width, image.height).getContext('2d')
    context.drawImage(image, 0, 0)
    return [...context.getImageData(image.width / 2, image.height / 2, 1, 1).data]
  }, await picture(page))
  assert(pixel[0] > 240 && pixel[1] < 20, 'A shader edit changes the running game: ' + pixel)
  assert.equal(await game(page).evaluate(() => globalThis.marker), marker, 'A shader edit keeps the game')

  await edit(page, source.replace('fbm(p +', 'fbm(oops +'))
  await page.waitForSelector('.pg-output .bad')
  assert.match(await output(page), /waves\.rksl:\d+:\d+: .*oops/)
  const before = await game(page).evaluate(() => globalThis.castrelFrame)
  await frames(page, before + 5)
  await shoot(page, 'error')
  await page.click('.pg-output .bad')
  assert.match(await page.evaluate(() => { const t = document.activeElement; return t.value.slice(t.selectionStart, t.selectionEnd) }), /oops/)

  await page.click('.pg-tabs button:has-text("main.rook")')
  await edit(page, 'import game\nfn main() {\n    window(64, 48, "x", 1)\n    print("hello <b>")\n    while running() { clear(0); present() }\n}\n')
  await page.click('.pg-tabs button:has-text("waves.rksl")')
  page.once('dialog', dialog => dialog.accept())
  await page.click('.pg-tabs button:has-text("Remove")')
  await run(page)
  await frames(page, 5)
  assert.equal(await output(page), 'hello <b>')

  await edit(page, 'import game\nfn main() { let x: Int = "no" }\n')
  await run(page)
  await page.waitForSelector('.pg-output .bad')
  assert.match(await output(page), /main\.rook:2:\d+: error/)
  assert.equal(await page.locator('.player-screen iframe').count(), 0)

  await edit(page, 'import game\nfn main() {\n    window(64, 48, "x", 1)\n    present()\n    while true { }\n}\n')
  await run(page)
  await page.waitForFunction(() => document.querySelector('.pg-output').innerText.includes('never ends'), null, { timeout: 60000 })
  assert.equal((await output(page)).match(/main\.rook:5/g).length, 1)
  await shoot(page, 'loop')
  await page.click('.pg-bar button:has-text("Stop")')

  const text = 'import game\n// Olá 🎮\nfn main() { window(64, 48, "x", 1); while running() { present() } }\n'
  await edit(page, text)
  await page.click('.pg-bar button:has-text("Copy link")')
  await page.waitForFunction(() => location.hash.startsWith('#code='))
  const shared = await open(new URL(page.url()).hash)
  assert.equal(await code(shared), text)
  assert.equal(await shared.locator('.player-screen iframe').count(), 0, 'A shared program waits for Run')
  await page.reload()
  await page.waitForFunction(() => document.querySelector('.pg-text textarea')?.value)
  assert.equal(await code(page), text)
  assert.deepEqual([...page.problems, ...shared.problems], [])
}

// A click below the code that fits must reach the last line.
async function lastLine(options) {
  const page = await open('#dialog', options)
  const length = (await code(page)).length
  await page.locator('.pg-code').evaluate(pane => {
    pane.scrollIntoView({ block: 'center' })
    pane.scrollTop = pane.scrollHeight
  })
  const box = await page.locator('.pg-lines span').last().boundingBox()
  await page.mouse.click(box.x + box.width + 40, box.y + box.height / 2)
  await page.keyboard.type('// end')
  const text = await code(page)
  assert.equal(text.length, length + 6)
  assert.ok(text.endsWith('// end'), 'typed into another line')
  const shown = await page.locator('.pg-code').evaluate(pane => pane.scrollHeight - pane.clientHeight - pane.scrollTop)
  assert.ok(shown < 2, 'the last line is out of view')
  await page.context().close()
}

async function example(id, options, script) {
  const page = await open('#' + id, options, script)
  await run(page)
  try {
    await frames(page, 3)
    assert.equal(await page.locator('.pg-output .bad').count(), 0, id + ': ' + await output(page))
    assert.deepEqual(page.problems, [], id)
    if (['swarm', 'sea', 'dissolve', 'sprites'].includes(id)) {
      await frames(page, 30)
      await shoot(page, id + (script ? '-compat' : options ? '-phone' : ''))
    }
  } catch (error) {
    throw new Error(id + ': ' + error.message + '\n' + await output(page))
  }
  await page.context().close()
}

const old = () => { delete WebAssembly.Suspending; delete WebAssembly.promising }
const phone = { viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true }
const jobs = [editing, () => lastLine(), () => lastLine(phone), () => example('swarm', {}, old), () => example('waves', {}, old),
  () => example('sprites', phone),
  ...['dissolve', 'swarm', 'sea', ...Object.keys(samples)].map(id => () => example(id))]
const total = jobs.length
const failures = []
await Promise.all(Array.from({ length: 3 }, async () => {
  while (jobs.length) await jobs.shift()().catch(error => failures.push(error))
}))
await browser.close()
server.close()
for (const error of failures) console.error(error)
if (failures.length) process.exit(1)
console.log(`Playground checks passed: ${total} programs`)
