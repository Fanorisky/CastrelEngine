// Tests the navigation of the docs and every program that opens in the playground.
// Usage: check-docs.mjs [screenshot folder]. PLAYWRIGHT_PATH works as in check-playground.mjs.
import assert from 'node:assert/strict'
import { createServer } from 'node:http'
import { mkdir, readFile, readdir } from 'node:fs/promises'
import { createRequire } from 'node:module'
import path from 'node:path'

const { chromium } = createRequire(import.meta.url)(process.env.PLAYWRIGHT_PATH || 'playwright')
const site = path.resolve(import.meta.dirname, '../.vitepress/dist')
const shots = process.argv[2]
if (shots) await mkdir(shots, { recursive: true })
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm', '.json': 'application/json', '.svg': 'image/svg+xml', '.txt': 'text/plain', '.webp': 'image/webp', '.jpg': 'image/jpeg', '.mp4': 'video/mp4' }
const server = createServer(async (request, response) => {
  let name = decodeURIComponent(new URL(request.url, 'http://x').pathname).replace('/CastrelEngine/', '/')
  if (name.endsWith('/')) name += 'index.html'
  try {
    const data = await readFile(path.join(site, path.normalize(name)))
    response.writeHead(200, { 'Content-Type': types[path.extname(name)] || 'application/octet-stream' }).end(data)
  } catch { response.writeHead(404).end() }
}).listen(0, '127.0.0.1')
await new Promise(done => server.once('listening', done))
const root = `http://127.0.0.1:${server.address().port}/CastrelEngine/`
const browser = await chromium.launch()
const shoot = async (page, name) => { if (shots) await page.screenshot({ path: path.join(shots, 'docs-' + name + '.png') }) }

async function open(address, options = {}) {
  const context = await browser.newContext({ viewport: { width: 1360, height: 860 }, ...options })
  await context.grantPermissions(['clipboard-read', 'clipboard-write'])
  const page = await context.newPage()
  page.problems = []
  page.on('pageerror', error => page.problems.push(error.message))
  page.on('console', message => { if (message.type() === 'error') page.problems.push(message.text()) })
  await page.goto(root + address)
  await page.waitForSelector('html[data-ready], .VPNav, .pg-bar')
  await page.waitForTimeout(400)
  return page
}
const done = async page => {
  assert.deepEqual(page.problems, [], page.problems.join('\n'))
  await page.context().close()
}

async function desktop() {
  const page = await open('guide/')
  await shoot(page, 'front')
  const groups = page.locator('.VPSidebar section.VPSidebarItem.level-0:not(.collapsed)')
  assert.deepEqual(await groups.locator('h2').allInnerTexts(), ['Start'])
  for (const link of await page.locator('.doc-cards a').evaluateAll(all => all.map(a => a.href))) assert.equal((await page.request.get(link)).status(), 200, link)

  await page.fill('.guide-filter input', 'light')
  const names = await page.locator('.guide-filter li a').evaluateAll(all => all.map(a => a.firstChild.textContent))
  assert.deepEqual(names, ['Light and shadow', 'Lights'])
  assert.equal(await page.locator('.VPSidebar .group').first().isVisible(), false)
  await page.click('.guide-filter li a >> nth=1')
  await page.waitForURL('**/guide/lights.html')
  await page.waitForFunction(() => document.querySelector('.doc-tools [aria-current]')?.textContent === 'Lights')
  assert.equal(await page.locator('.guide-filter input').inputValue(), '')
  assert.deepEqual(await groups.locator('h2').allInnerTexts(), ['3D graphics'])
  assert.equal(await page.locator('.doc-tools nav').innerText().then(text => text.replace(/\s+/g, ' ')), 'Docs 3D graphics Lights')
  await shoot(page, 'page')

  await page.click('.aside .doc-actions button')
  assert.equal(await page.evaluate(() => navigator.clipboard.readText()), root + 'guide/lights.html')
  const plain = await page.request.get(await page.locator('.aside .doc-actions a:has-text("Markdown")').evaluate(a => a.href))
  assert.match(await plain.text(), /^# Lights/m)
  assert.match(await page.locator('.aside .doc-actions a:has-text("GitHub")').getAttribute('href'), /edit\/main\/website\/guide\/lights\.md$/)

  await page.evaluate(() => scrollTo(0, innerHeight * 1.5))
  await page.click('.back-to-top')
  await page.waitForFunction(() => scrollY === 0)
  await page.locator('.back-to-top').waitFor({ state: 'detached' })

  // Leaves a page right after a scroll, while the outline still waits to answer it.
  await page.evaluate(() => new Promise(done => {
    const scroll = setInterval(() => dispatchEvent(new Event('scroll')), 10)
    new MutationObserver((_, watch) => {
      if (document.querySelector('.VPDocAsideOutline')) return
      watch.disconnect()
      clearInterval(scroll)
      done()
    }).observe(document, { childList: true, subtree: true })
    setTimeout(() => document.querySelector('.VPNavBarMenu a[href*="ecosystem"]').click(), 50)
  }))
  await page.waitForTimeout(300)
  await page.goBack()
  await page.locator('.open-code').first().waitFor()

  const code = await page.locator('.open-code').first().evaluate(button => button.parentElement.querySelector('pre code').textContent)
  await page.click('.open-code >> nth=0')
  await page.waitForFunction(() => document.querySelector('.pg-code')?.view?.state.doc.length)
  assert.equal((await page.locator('.pg-code').evaluate(host => host.view.state.doc.toString())).trim(), code.trim())
  await done(page)
}

async function frameReport() {
  const page = await open('guide/frame-times.html')
  const report = page.locator('.frame-report')
  const openFile = content => report.locator('input[type=file]').setInputFiles({
    name: 'report.json', mimeType: 'application/json', buffer: Buffer.from(content)
  })
  const find = text => report.getByText(text, { exact: true }).waitFor()
  await find('Frame 144')
  await report.getByText('Most GC time').click()
  await find('Frame 11')
  await find('7.89 ms')
  await shoot(page, 'frame')
  await openFile('{"columns":["millis"],"frames":[[24]]}')
  await report.getByRole('alert').getByText(/lacks/).waitFor()
  await openFile('incomplete')
  await report.getByRole('alert').getByText(/complete frame/).waitFor()
  await find('Frame 11')

  // Recordings can have additional columns and their order can change.
  const columns = ['wait', 'millis', 'gcMillis', 'wanted', 'gcSweepMillis', 'swapMillis', 'allocations', 'previewReadbacks', 'extra']
  const frames = [[10, 23, 0, 16.67, 0, 2, 356, 1, false], [2, 15, 4.1, 16.67, 0.25, 1, 520, 0, true]]
  await openFile(JSON.stringify({ columns, frames }))
  await find('Frame 1')
  await find('23.00 ms')
  await report.getByRole('slider').press('ArrowRight')
  await find('Frame 2')
  await find('4.10 ms')
  await report.getByText('Slowest frame').click()
  await find('Frame 1')
  await report.getByText('Most GC time').click()
  await find('Frame 2')
  await page.setViewportSize({ width: 360, height: 780 })
  assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth))
  await report.getByText('Use example').click()
  await find('Frame 144')
  assert.equal(await report.getByRole('alert').count(), 0)
  await done(page)
}

async function phone() {
  const page = await open('guide/drawing.html', { viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true })
  assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), 'No sideways scrolling')
  await shoot(page, 'phone')
  assert.ok(await page.locator('.vp-doc h1').evaluate(h => h.getBoundingClientRect().bottom < 300), 'The title shows at once')
  assert.equal(await page.locator('.VPDocFooter .doc-actions a:visible, .VPDocFooter .doc-actions button:visible').count(), 3)

  // The button at the top right always opens the menu of the site, and the one on the left lists the pages.
  const main = ['Samples', 'Playground', 'Showcase', 'Docs', 'API', 'Ecosystem']
  await page.tap('.VPNavBarHamburger')
  await page.waitForTimeout(350)
  assert.deepEqual((await page.locator('.VPNavScreenMenuLink').allInnerTexts()).map(text => text.trim()), main)
  assert.equal(await page.locator('.VPNavScreen a:has-text("Sprites")').count(), 0)
  await shoot(page, 'phone-main')
  await page.touchscreen.tap(20, 500)
  await page.waitForSelector('.VPNavScreen', { state: 'detached' })

  const list = page.locator('.VPSidebar.open')
  assert.equal((await page.locator('.VPLocalNav .menu').innerText()).trim(), 'Pages')
  await page.tap('.VPLocalNav .menu')
  await list.locator('.is-active a:has-text("Drawing")').waitFor()
  await page.waitForTimeout(500)
  await shoot(page, 'phone-docs')
  await page.tap('.sidebar-title button')
  await list.waitFor({ state: 'detached' })
  await page.tap('.VPLocalNav .menu')
  await list.waitFor()
  await page.waitForTimeout(500)
  await page.touchscreen.tap(380, 500)
  await list.waitFor({ state: 'detached' })
  await page.tap('.VPLocalNav .menu')
  await page.waitForTimeout(500)
  await list.locator('a:has-text("Sprites")').tap()
  await page.waitForURL('**/guide/sprites.html')
  await list.waitFor({ state: 'detached' })

  for (const other of ['api/', '']) {
    await page.goto(root + other)
    await page.tap('.VPNavBarHamburger')
    await page.waitForTimeout(350)
    assert.deepEqual((await page.locator('.VPNavScreenMenuLink').allInnerTexts()).map(text => text.trim()), main, other || 'front page')
  }
  await done(page)
}

async function home() {
  const page = await open('')
  assert.ok(await page.evaluate(() => document.documentElement.scrollHeight) < 4500, 'The front page stays short')
  assert.equal(await page.evaluate(() => performance.getEntriesByType('resource').filter(entry => /chunks\/editor/.test(entry.name)).length), 0, 'The editor loads only in the playground')
  await page.evaluate(async () => {
    for (let y = 0; y < document.body.scrollHeight; y += 300) { scrollTo(0, y); await new Promise(done => setTimeout(done, 60)) }
  })
  await page.waitForFunction(() => !document.querySelector('.waiting'))
  await shoot(page, 'home')
  await page.click('.hero button')
  await page.waitForSelector('.game-dialog[open] iframe')
  await page.context().close()
}

// The menu fits at every width where it is shown, which includes phones that ask for desktop pages.
async function menu() {
  const wrong = []
  await Promise.all(['', 'guide/', 'api/', 'samples/', 'playground.html'].map(async address => {
    const page = await open(address)
    for (const width of [768, 800, 860, 959, 960, 980, 1024, 1099, 1100, 1151, 1279, 1280, 1366, 1440, 1920]) {
      await page.setViewportSize({ width, height: 860 })
      await page.waitForTimeout(80)
      const problem = await page.evaluate(() => {
        const parts = [...document.querySelectorAll('.pg-bar > *, .VPNavBarTitle .title, .VPNavBarSearch button, .VPNavBarMenu > *, .VPNavBarExtra, .VPNavBarAppearance, .VPNavBarSocialLinks')]
          .map(part => part.getBoundingClientRect()).filter(box => box.width).sort((a, b) => a.left - b.left)
        if (document.documentElement.scrollWidth > innerWidth) return 'the page scrolls sideways'
        if (parts.length < (document.querySelector('.pg-bar') ? innerWidth > 800 ? 8 : 6 : 9)) return 'only ' + parts.length + ' parts'
        if (parts.at(-1).right > innerWidth) return 'cut off by ' + Math.round(parts.at(-1).right - innerWidth)
        if (parts.some((box, i) => i && box.left < parts[i - 1].right - 1)) return 'parts overlap'
      })
      if (problem) wrong.push(`${address || 'home'} at ${width}: ${problem}`)
      if (width === 980) await shoot(page, 'menu-' + (address.replace(/\W/g, '') || 'home'))
    }
    await done(page)
  }))
  assert.deepEqual(wrong.sort(), [])
}

// Every program with the button compiles in the playground.
async function programs() {
  const page = await open('')
  const all = []
  for (const name of (await readdir(path.join(site, 'guide'))).filter(name => name.endsWith('.html'))) {
    const html = await readFile(path.join(site, 'guide', name), 'utf8')
    all.push(...await page.evaluate(html => {
      const text = new DOMParser().parseFromString(html, 'text/html')
      return [...text.querySelectorAll('.open-code')].map(button => button.parentElement.querySelector('pre.shiki code').textContent)
    }, html).then(codes => codes.map(code => [name, code])))
  }
  assert.ok(all.length > 90, 'Found ' + all.length + ' programs')
  const wrong = await page.evaluate(async all => {
    const packs = await (await fetch('/CastrelEngine/play/packs.json')).json()
    const worker = new Worker('/CastrelEngine/play/worker.js')
    let id = 0
    const ask = (job, data) => new Promise(done => {
      worker.onmessage = ({ data }) => done(data.error ? { problems: [{ text: data.error }] } : data.result)
      worker.postMessage({ id: ++id, job, ...data })
    })
    await ask('assets', { names: [...new Set(Object.values(packs).flatMap(pack => pack.assets))] })
    const wrong = []
    for (const [name, code] of all) {
      const { problems } = await ask('check', { files: { 'main.rk': code } })
      if (problems.length) wrong.push([name, code.split('\n')[0], problems[0]])
    }
    return wrong
  }, all)
  assert.deepEqual(wrong, [])
  console.log(all.length + ' programs of the guide open in the playground')
  await done(page)
}

const results = await Promise.allSettled([desktop(), phone(), home(), menu(), programs(), frameReport()])
await browser.close()
server.close()
const failures = results.filter(result => result.status === 'rejected')
for (const { reason } of failures) console.error(reason)
if (failures.length) process.exit(1)
console.log('Docs checks passed')
