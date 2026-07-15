// Tests the loading bar with a slow server, with and without compression.
// Usage: check-loading.mjs [folder of the demos] [screenshot]. PLAYWRIGHT_PATH works as in check-playground.mjs.
import assert from 'node:assert/strict'
import { createServer } from 'node:http'
import { readFile } from 'node:fs/promises'
import { createRequire } from 'node:module'
import { gzipSync } from 'node:zlib'
import path from 'node:path'

const { chromium } = createRequire(import.meta.url)(process.env.PLAYWRIGHT_PATH || 'playwright')
const play = path.resolve(process.argv[2] || path.join(import.meta.dirname, '../public/play'))
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' }
const packed = new Map()
const server = createServer(async (request, response) => {
  const { pathname } = new URL(request.url, 'http://x')
  const [, mode, name] = pathname.split('/')
  try {
    let data = await readFile(path.join(play, path.basename(name)))
    const headers = { 'Content-Type': types[path.extname(name)] || 'application/octet-stream' }
    if (mode === 'gzip') {
      if (!packed.has(name)) packed.set(name, gzipSync(data, { level: 1 }))
      data = packed.get(name)
      headers['Content-Encoding'] = 'gzip'
    }
    response.writeHead(200, { ...headers, 'Content-Length': data.length })
    const step = Math.ceil(data.length / 25)
    for (let at = 0; at < data.length; at += step) {
      response.write(data.subarray(at, at + step))
      if (data.length > 1e6) await new Promise(done => setTimeout(done, 60))
    }
    response.end()
  } catch { response.writeHead(404).end() }
}).listen(0, '127.0.0.1')
await new Promise(done => server.once('listening', done))
const browser = await chromium.launch()

async function load(mode, query) {
  const page = await browser.newPage({ viewport: { width: 640, height: 360 } })
  await page.addInitScript(() => {
    globalThis.seen = []
    addEventListener('DOMContentLoaded', () => {
      const status = document.getElementById('status')
      const note = () => {
        const width = parseFloat(document.querySelector('#bar i').style.width) || 0
        const text = document.getElementById('label').textContent
        const last = seen.at(-1)
        if (!status.hidden && (last?.width !== width || last.text !== text)) seen.push({ width, text })
      }
      new MutationObserver(note).observe(status, { subtree: true, childList: true, attributes: true, characterData: true })
      note()
    })
  })
  await page.goto(`http://127.0.0.1:${server.address().port}/${mode}/index.html?game=mercusuar${query}`)
  if (process.argv[3] && mode === 'gzip' && !query) {
    await page.waitForFunction(() => seen.at(-1)?.width > 40)
    await page.screenshot({ path: process.argv[3] })
  }
  await page.waitForFunction(() => globalThis.castrelFrame >= 1, null, { timeout: 60000 })
  const seen = await page.evaluate(() => globalThis.seen)
  await page.close()
  const widths = seen.map(step => step.width)
  const name = mode + query
  assert.ok(new Set(widths.map(Math.round)).size > 12, `${name}: the bar moves in steps, not ${[...new Set(widths)]}`)
  assert.ok(widths.every((width, i) => !i || width >= widths[i - 1]), name + ': the bar never goes back')
  assert.equal(widths.at(-1), 100, name + ': the bar is full before the game appears')
  assert.ok(seen.some(step => /^Loading Mercusuar \d+%$/.test(step.text)), name + ': the text has a percentage')
  assert.equal(seen.at(-1).text, 'Starting Mercusuar')
}

const results = await Promise.allSettled([load('gzip', ''), load('plain', ''), load('gzip', '&compat')])
await browser.close()
server.close()
const failures = results.filter(result => result.status === 'rejected')
for (const { reason } of failures) console.error(reason.message)
if (failures.length) process.exit(1)
console.log('Loading checks passed')
