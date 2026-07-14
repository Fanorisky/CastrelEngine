// Compiles programs for the playground, away from the page, and answers its editor.
importScripts('compiler.js')

let ready
const load = () => (ready ??= createCompiler({ printErr: console.warn }))
let assets = []
const opened = new Map()

function write(FS, root, files) {
  for (const [name, data] of Object.entries(files)) {
    const path = root + '/' + name
    FS.mkdirTree(path.slice(0, path.lastIndexOf('/')))
    FS.writeFile(path, data)
  }
}

function clear(FS, folder) {
  for (const name of FS.readdir(folder)) {
    if (name === '.' || name === '..') continue
    const path = folder + '/' + name
    if (FS.isDir(FS.stat(path).mode)) {
      clear(FS, path)
      FS.rmdir(path)
    } else FS.unlink(path)
  }
}

const isShader = name => name.endsWith('.rksl')

// The compiler only needs to know which assets exist, so they are empty here.
function place({ FS }, files) {
  FS.chdir('/')
  FS.mkdirTree('/work')
  clear(FS, '/work')
  FS.mkdirTree('/work/assets')
  write(FS, '/work/assets', Object.fromEntries(assets.map(name => [name, ''])))
  for (const [name, text] of Object.entries(files)) write(FS, isShader(name) ? '/work/assets' : '/work', { [name]: text })
  FS.chdir('/work/assets')
}

const located = text => /^(?:\/work\/(?:assets\/)?)?([\w/-]+\.(?:rook|rksl)):(\d+):(\d+): (?:error: )?([^]*)$/.exec(text)

function lines(text) {
  return text.split('\n').filter(Boolean).map(line => {
    const at = located(line)
    return at ? { file: at[1], line: +at[2], column: +at[3], error: true, text: at[4] } : { error: true, text: line.replaceAll('/work/', '') }
  })
}

let serial = 0
const uri = name => 'file:///work/' + name
function ask(compiler, method, params) {
  return JSON.parse(compiler.language(JSON.stringify({ jsonrpc: '2.0', id: ++serial, method: 'textDocument/' + method, params })))
}

function open(compiler, name, text) {
  const textDocument = { uri: uri(name), version: ++serial, languageId: 'rook', text }
  const method = opened.has(name) ? 'didChange' : 'didOpen'
  opened.set(name, text)
  return ask(compiler, method, { textDocument, contentChanges: [{ text }] })
}

// The mistakes and warnings of every file.
function check(compiler, files) {
  const problems = []
  const add = problem => {
    if (!problems.some(p => p.text === problem.text && p.file === problem.file && p.line === problem.line)) problems.push(problem)
  }
  for (const name of Object.keys(files).filter(isShader)) lines(compiler.shader(name)).forEach(add)
  const code = Object.keys(files).filter(name => !isShader(name))
  for (const name of [...opened.keys()]) {
    if (name in files) continue
    ask(compiler, 'didClose', { textDocument: { uri: uri(name) } })
    opened.delete(name)
  }
  // A file may import another one, so with several of them all are up to date before the check counts.
  if (code.length > 1) for (const name of code) open(compiler, name, files[name])
  for (const name of code) {
    for (const { params } of open(compiler, name, files[name])) {
      for (const { range, severity, message } of params?.diagnostics || []) {
        const at = located(message)
        if (at) add({ file: at[1], line: +at[2], column: +at[3], error: true, text: at[4] })
        else add({ file: name, line: range.start.line + 1, column: range.start.character + 1, width: range.end.character - range.start.character, error: severity === 1, text: message })
      }
    }
  }
  return problems
}

const jobs = {
  assets(compiler, { names }) { assets = names },
  adopted(compiler, { version }) { compiler.adopted(version) },
  run(compiler, { files, version }) {
    place(compiler, files)
    const text = compiler.build('/work/main.rook', '/work/game.rbc', version, true)
    if (!text) return { game: compiler.FS.readFile('/work/game.rbc') }
    const problems = check(compiler, files)
    return { problems: problems.some(p => p.error) ? problems : lines(text) }
  },
  // With a version, also compiles the code for the running game.
  check(compiler, { files, version }) {
    place(compiler, files)
    const problems = check(compiler, files)
    if (!version) return { problems }
    const text = compiler.build('/work/main.rook', '/work/game.rbc', version, false)
    if (text.startsWith('restart: ')) return { problems, restart: text.slice(9) }
    return { problems, game: text ? undefined : compiler.FS.readFile('/work/game.rbc') }
  },
  language(compiler, { method, name, text, position }) {
    if (opened.get(name) !== text || !opened.has(name)) open(compiler, name, text)
    return ask(compiler, method, { textDocument: { uri: uri(name) }, position, options: {} })[0]?.result ?? null
  }
}

onmessage = async ({ data }) => {
  try {
    const result = jobs[data.job](await load(), data)
    postMessage({ id: data.id, result }, result?.game ? [result.game.buffer] : [])
  } catch (error) {
    ready = undefined
    opened.clear()
    postMessage({ id: data.id, error: 'The compiler stopped: ' + (error?.message || error) })
  }
}
