// Compiles programs for the playground, away from the page.
importScripts('compiler.js')

let ready
const load = () => (ready ??= createCompiler({ printErr: console.warn }))

function write(FS, root, files) {
  for (const [name, text] of Object.entries(files)) {
    const path = root + '/' + name
    FS.mkdirTree(path.slice(0, path.lastIndexOf('/')))
    FS.writeFile(path, text)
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

onmessage = async ({ data: { id, code, shaders, run } }) => {
  try {
    const compiler = await load()
    const { FS } = compiler
    FS.chdir('/')
    FS.mkdirTree('/work')
    clear(FS, '/work')
    FS.mkdirTree('/work/shaders')
    write(FS, '/work', code)
    write(FS, '/work/shaders', shaders)
    FS.chdir('/work/shaders')
    const problems = Object.keys(shaders).map(name => compiler.shader(name))
    problems.push(compiler.build('/work/main.rook', run ? '/work/game.rbc' : ''))
    const text = problems.join('\n').replaceAll('/work/', '').trim()
    const game = run && !text ? FS.readFile('/work/game.rbc') : null
    postMessage({ id, text, game }, game ? [game.buffer] : [])
  } catch (error) {
    ready = undefined
    postMessage({ id, text: 'The compiler stopped: ' + (error?.message || error), game: null })
  }
}
