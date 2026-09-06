// Uses the playground of the built site in Chromium. Usage: check-playground.mjs [screenshot folder]
// PLAYWRIGHT_PATH names the playwright package when it is not installed here.
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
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
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  return page
}
const game = page => page.frames().find(frame => frame.url().includes('/play/'))
const output = page => page.locator('.pg-output').innerText()
const problems = page => page.locator('.pg-problems').textContent()
const edit = (page, text) => page.locator('.pg-code').evaluate(({ view }, text) => view.dispatch({ changes: { from: 0, to: view.state.doc.length, insert: text } }), text)
const code = page => page.locator('.pg-code').evaluate(({ view }) => view.state.doc.toString())
const until = (page, text) => page.waitForFunction(text => document.querySelector('.pg-state').textContent === text, text, { timeout: 30000 })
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
  await page.waitForSelector('.pg-problems .bad', { state: 'attached' })
  assert.match(await problems(page), /waves\.rksl:\d+:\d+: .*oops/)
  const before = await game(page).evaluate(() => globalThis.castrelFrame)
  await frames(page, before + 5)
  await shoot(page, 'error')
  await page.click('.pg-panel [role=tab]:has-text("Problems")')
  await page.click('.pg-problems .bad')
  assert.match(await page.locator('.pg-code').evaluate(({ view }) => view.state.sliceDoc(view.state.selection.main.from, view.state.selection.main.to)), /oops/)

  await page.click('.pg-tabs button:has-text("main.rook")')
  await edit(page, 'import game\nfn main() {\n    window(64, 48, "x", 1)\n    print("hello <b>")\n    while running() { clear(0); present() }\n}\n')
  await page.click('.pg-tabs button:has-text("waves.rksl")')
  page.once('dialog', dialog => dialog.accept())
  await page.click('.pg-tabs [aria-label="Remove waves.rksl"]')
  assert.equal(await page.locator('.pg-tabs [aria-label^="Remove"]').count(), 0, 'main.rook cannot be removed')
  await run(page)
  await frames(page, 5)
  assert.equal(await output(page), 'hello <b>')

  await edit(page, 'import game\nfn main() { let x: Int = "no" }\n')
  await run(page)
  await page.waitForSelector('.pg-problems .bad')
  assert.match(await problems(page), /main\.rook:2:\d+: expected/)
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
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  assert.equal(await code(page), text)
  assert.deepEqual([...page.problems, ...shared.problems], [])
}

const program = (word, extra = '') => `import game
class Game extends App {
    var ticks: Int = 0
${extra}    override fn update(dt: Float) {
        this.ticks += 1
        if this.ticks % 30 == 0 { print("${word} \${this.ticks}") }
    }
    override fn draw() { clear(0) }
}
fn main() { run(Game(), 64, 48, "x", 1) }
`

// Changed code reaches the running game, which keeps its values.
async function reload() {
  const page = await open()
  await page.click('.pg-tabs button:has-text("main.rook")')
  await edit(page, program('first'))
  await run(page)
  await page.waitForFunction(() => /first 90/.test(document.querySelector('.pg-output').innerText), null, { timeout: 30000 })
  const marker = await game(page).evaluate(() => (globalThis.marker = Math.random()))
  await edit(page, program('second'))
  await page.waitForFunction(() => /second \d+/.test(document.querySelector('.pg-output').innerText), null, { timeout: 30000 })
  const ticks = +/second (\d+)/.exec(await output(page))[1]
  assert(ticks > 90, 'The game keeps its values: ' + ticks)
  assert.equal(await game(page).evaluate(() => globalThis.marker), marker, 'The same game goes on')
  await until(page, 'Running with your changes')

  await edit(page, program('third').replace('print(', 'prnt('))
  await until(page, 'Running the last version that worked')
  const last = (await output(page)).split('\n').length
  await page.waitForFunction(last => document.querySelector('.pg-output').innerText.split('\n').length > last + 1, last)
  assert.ok(!(await output(page)).includes('third'), 'Broken code does not reach the game')

  await edit(page, program('fourth', '    var more: Int = 5\n'))
  await until(page, 'The code has changed since Run')
  await shoot(page, 'restart')
  await page.click('.pg-status button')
  await page.waitForFunction(() => /fourth 30/.test(document.querySelector('.pg-output').innerText), null, { timeout: 30000 })
  assert.deepEqual(page.problems, [])
  await page.context().close()
}

// Completion, hover and warnings come from the compiler.
async function editor() {
  const page = await open()
  await page.click('.pg-tabs button:has-text("main.rook")')
  const type = async (text, first, at) => {
    const whole = `import game\nimport game.ui as ui\nclass Hero extends App {\n    var root: ui.Root = ui.Root()\n    override fn init() {\n        \n    }\n}\nfn main() { run(Hero(), 64, 48, "x", 1) }\n`
    await edit(page, whole)
    await until(page, 'Ready')
    await page.locator('.pg-code').evaluate(({ view }) => {
      view.focus()
      view.dispatch({ selection: { anchor: view.state.doc.line(6).to } })
    })
    await page.keyboard.type(text, { delay: 20 })
    // The list of the word before stays until the compiler has answered.
    await page.waitForFunction(first => document.querySelector('.cm-completionLabel')?.textContent === first, first, { timeout: 15000 })
    const labels = await page.locator('.cm-completionLabel').allInnerTexts()
    if (at) await shoot(page, at)
    return labels
  }
  let labels = await type('this.', 'dispose', 'complete')
  assert.ok(labels.includes('root') && labels.includes('scene') && !labels.includes('while'), labels.join())
  labels = await type('this.root.fo', 'focus')
  assert.equal(labels[0], 'focus')
  labels = await type('let b = ui.But', 'Button')
  assert.equal(labels[0], 'Button')
  await page.waitForTimeout(150)
  await page.keyboard.press('Enter')
  assert.match(await code(page), /let b = ui\.Button\n/)
  labels = await type('if down("poi', 'pointer')
  assert.equal(labels[0], 'pointer')
  labels = await type('texture("shi', 'ship.png')
  assert.ok(labels.includes('ship.png'), labels.join())

  await edit(page, 'import game\nfn main() {\n    window(64, 48, "x", 1)\n    if down("spcae") { print("no") }\n}\n')
  await page.waitForSelector('.pg-problems .odd', { state: 'attached' })
  assert.match(await problems(page), /main\.rook:4:13: there is no key named "spcae"\. Did you mean "space"\?/)
  assert.equal(await page.locator('.cm-lintRange-warning').count(), 1)
  await page.locator('.cm-line:has-text("window(")').hover({ position: { x: 50, y: 10 } })
  await page.waitForSelector('.pg-hover')
  assert.match(await page.locator('.pg-hover').innerText(), /^fn window\(/)
  assert.deepEqual(page.problems, [])
  await page.context().close()
}

// Programs stay in the browser, also the one from the first version of this page.
async function library() {
  const page = await open('', {}, () => {
    if (!localStorage.getItem('castrel-playground-programs')) localStorage.setItem('castrel-playground', JSON.stringify({ 'main.rook': '// old\n' }))
  })
  assert.equal(await code(page), '// old\n')
  const answers = ['Renamed']
  page.on('dialog', dialog => dialog.accept(answers.shift()))
  await page.click('[aria-label="Rename My program"]')
  await page.click('.pg-new')
  assert.match(await code(page), /class Game extends App/)
  await shoot(page, 'library')
  await page.fill('.pg-library input', 'sprit')
  await page.click('.pg-entry button:has-text("Sprites")')
  await frames(page, 3)
  assert.deepEqual(await page.locator('.pg-library [aria-label^="Rename"]').evaluateAll(all => all.map(one => one.previousElementSibling.innerText)), ['My program', 'Renamed'])
  await page.click('.pg-entry button:has-text("Renamed")')
  await page.reload()
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  assert.equal(await code(page), '// old\n')
  await page.click('[aria-label="Delete Renamed"]')
  assert.match(await code(page), /class Game extends App/)

  await page.click('[aria-label="More"]')
  const [download] = await Promise.all([page.waitForEvent('download'), page.click('.pg-menu button:has-text("Download")')])
  assert.equal(download.suggestedFilename(), 'my_program.zip')
  const names = execFileSync('unzip', ['-Z1', await download.path()], { encoding: 'utf8' }).split('\n')
  execFileSync('unzip', ['-tq', await download.path()])
  assert.ok(names.includes('my_program/rook.json') && names.includes('my_program/src/main.rook'), names.join())
  assert.deepEqual(page.problems, [])
  await page.context().close()
}

async function onPhone() {
  const page = await open('#sprites', phone)
  const fits = () => page.evaluate(() => document.documentElement.scrollWidth <= innerWidth && document.documentElement.scrollHeight <= innerHeight + 1)
  assert.ok(await fits(), 'The page does not scroll')
  await shoot(page, 'phone-code')
  await page.locator('.cm-content').tap()
  await page.tap('.pg-symbols button:has-text("{")')
  await until(page, 'Not ready to run')
  await page.keyboard.press('Control+z')
  await page.tap('.pg-run')
  await frames(page, 3)
  assert.ok(await page.locator('.pg-game .player-keys button').count() > 0, 'An edited example keeps its touch keys')
  const marker = await game(page).evaluate(() => (globalThis.marker = Math.random()))
  const [screen, editor] = await Promise.all(['.pg-game .player-screen', '.pg-code'].map(part => page.locator(part).boundingBox()))
  assert.ok(screen.height > 150 && editor.height > 150 && screen.y + screen.height <= editor.y, 'The game and the code share the screen')
  await shoot(page, 'phone-game')
  await page.tap('[aria-label="Enlarge the game"]')
  assert.ok((await page.locator('.pg-game').boundingBox()).height > 600)
  await page.tap('[aria-label="Make the game smaller"]')

  // Opens and closes the keyboard, which only shrinks the visual viewport.
  const keyboard = size => page.evaluate(size => {
    Object.defineProperty(visualViewport, 'height', { configurable: true, get: () => innerHeight - size })
    visualViewport.dispatchEvent(new Event('resize'))
  }, size)
  await page.locator('.cm-content').tap()
  await keyboard(300)
  await page.waitForFunction(() => getComputedStyle(document.querySelector('.pg-game')).visibility === 'hidden')
  assert.ok((await page.locator('.pg-code').boundingBox()).height > 200, 'The code has room above the keyboard')
  await shoot(page, 'phone-keyboard')
  await keyboard(0)
  await page.waitForFunction(() => getComputedStyle(document.querySelector('.pg-game')).visibility === 'visible')

  assert.ok(!await page.locator('.pg-output').isVisible())
  await page.tap('.pg-panel [role=tab]:has-text("Output")')
  assert.ok(await page.locator('.pg-output').isVisible())
  await shoot(page, 'phone-output')
  await frames(page, await game(page).evaluate(() => globalThis.castrelFrame) + 3)
  assert.equal(await game(page).evaluate(() => globalThis.marker), marker, 'The same game goes on')
  assert.ok(await fits(), 'The page does not scroll while the game runs')
  assert.equal(await page.locator('.cm-lineWrapping').count(), 1, 'Long lines wrap on a phone')

  for (const leave of [() => page.tap('[aria-label="Close the list of programs"]'), () => page.touchscreen.tap(380, 400), () => page.keyboard.press('Escape')]) {
    await page.tap('.pg-list')
    await page.waitForSelector('.pg-library')
    await leave()
    await page.waitForSelector('.pg-library', { state: 'detached' })
  }
  assert.deepEqual(page.problems, [])
  await page.context().close()
}

// The panels, the menus and what the page remembers.
async function panels() {
  const page = await open('', { permissions: ['clipboard-read', 'clipboard-write'] })
  await page.click('[aria-label="Castrel pages"]')
  const links = await page.locator('nav.pg-menu a').allInnerTexts()
  assert.deepEqual(links.slice(0, 6).map(text => text.trim()), ['Samples', 'Playground', 'Showcase', 'Docs', 'API', 'Ecosystem'])
  await page.keyboard.press('Escape')
  assert.equal(await page.locator('.pg-menu').count(), 0)
  await page.click('.pg-status button:has-text("Shortcuts")')
  await page.click('.pg-shortcuts button')

  await page.click('.pg-entry button:has-text("Sprites")')
  await frames(page, 3)
  assert.ok(await page.locator('.pg-library').isVisible(), 'The list stays after a choice')
  await page.click('.pg-list')

  await edit(page, 'import game\nfn main() {\n    window(64, 48, "x", 1)\n    print("one")\n    print("two")\n    while running() { present() }\n}\n')
  await run(page)
  await page.waitForFunction(() => document.querySelector('.pg-output').innerText.includes('two'), null, { timeout: 30000 })
  await page.fill('.pg-tools input', 'TW')
  assert.equal(await output(page), 'two')
  await page.click('[aria-label="Copy the output"]')
  await page.waitForFunction(() => document.querySelector('.pg-bar p').innerText === 'Output copied')
  assert.equal(await page.evaluate(() => navigator.clipboard.readText()), 'two')

  assert.equal(await page.locator('.cm-lineWrapping').count(), 0)
  await page.click('.pg-head [aria-label="Settings"]')
  await page.check('.pg-menu input')
  assert.equal(await page.locator('.cm-lineWrapping').count(), 1)
  page.once('dialog', dialog => dialog.accept('glow.rksl'))
  await page.click('[aria-label="Add a file"]')
  assert.equal(await page.locator('.cm-lineWrapping').count(), 1, 'Another file wraps too')

  await page.click('.pg-fold')
  assert.ok(!await page.locator('.pg-output').isVisible())
  await page.reload()
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  assert.equal(await page.locator('.pg-library').count(), 0, 'The folded list is remembered')
  assert.equal(await page.locator('.cm-lineWrapping').count(), 1, 'Wrapped lines are remembered')
  assert.ok(!await page.locator('.pg-output').isVisible(), 'The folded results are remembered')
  await edit(page, 'import game\nfn main() { let x: Int = "no" }\n')
  await run(page)
  await page.waitForSelector('.pg-problems .bad')

  await page.click('[aria-label="Castrel pages"]')
  await page.click('nav.pg-menu a:has-text("Docs")')
  await page.waitForSelector('.VPNavBarMenu')
  await page.click('.VPNavBarMenu a:has-text("Playground")')
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  assert.equal(await page.locator('.VPNav').count(), 0)
  assert.equal((await page.locator('.playground').boundingBox()).y, 0)
  assert.deepEqual(page.problems, [])
  await page.context().close()
}

async function embedded() {
  const page = await open('?embed#sprites')
  assert.equal(await page.locator('.VPNav').isVisible(), false)
  assert.equal(await page.locator('.pg-list, .pg-library, [aria-label="Castrel pages"]').count(), 0)
  await run(page)
  await frames(page, 3)
  await shoot(page, 'embed')
  await page.context().close()
}

// A click below the code that fits must reach the last line.
async function lastLine(options) {
  const page = await open('#dialog', options)
  const length = (await code(page)).length
  await page.locator('.cm-scroller').evaluate(pane => { pane.scrollTop = pane.scrollHeight })
  await page.waitForTimeout(200)
  const box = await page.locator('.cm-line').last().boundingBox()
  await page.mouse.click(box.x + 40, box.y + box.height / 2)
  await page.keyboard.type('// end')
  const text = await code(page)
  assert.equal(text.length, length + 6)
  assert.ok(text.endsWith('// end'), 'typed into another line')
  const shown = await page.locator('.cm-scroller').evaluate(pane => pane.scrollHeight - pane.clientHeight - pane.scrollTop)
  assert.ok(shown < 2, 'the last line is out of view')
  await page.context().close()
}

async function example(id, options, script) {
  const page = await open('#' + id, options, script)
  await run(page)
  try {
    await frames(page, 3)
    assert.equal(await page.locator('.pg-output .bad, .pg-problems .bad').count(), 0, id + ': ' + await output(page) + await problems(page))
    assert.deepEqual(page.problems, [], id)
    if (['swarm', 'sea', 'dissolve', 'sprites'].includes(id)) {
      await frames(page, 30)
      await shoot(page, id + (script ? '-compat' : options ? '-phone' : ''))
    }
  } catch (error) {
    throw new Error(id + ': ' + error.message + '\n' + await output(page) + await problems(page))
  }
  await page.context().close()
}

const old = () => { delete WebAssembly.Suspending; delete WebAssembly.promising }
const phone = { viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true }
const jobs = [editing, reload, editor, library, panels, onPhone, embedded, () => lastLine(), () => lastLine(phone), () => example('swarm', {}, old), () => example('waves', {}, old),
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
