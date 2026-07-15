// Unpacks game.data into /game before main() starts. src/runtime/pack.hpp describes the format.
// A page can set Module.castrelData to the bytes of such a file, or a promise of them. It can change
// an asset of the running game with Module.castrelWrite(name, text).
// Module.setStatus gets "Downloading... (RECEIVED/TOTAL)" in bytes, for the runtime and the game
// together. The total comes from Module.castrelSizes = { wasm, data }, because hosts that compress
// files hide their size. Without it the text is "Downloading... 1.2 MB".
const castrelFail = (message) => {
  globalThis.__castrelError = message;
  Module['onCastrelError']?.(message);
};
if (location.protocol === 'file:') {
  // Browsers refuse to fetch local files. Skip the download so this message stays visible.
  Module['instantiateWasm'] = () => ({});
  castrelFail('This game needs a web server. Start it with `rook run --target web`.');
}
const castrelReceived = { wasm: 0, data: 0 };
// Counts a copy, because browsers keep compiled code only for responses that nobody changed.
const castrelFetch = async (file, part) => {
  const response = await fetch(file);
  if (!response.ok) throw new Error('Cannot load ' + file + ' (HTTP ' + response.status + ')');
  const sizes = Module['castrelSizes'];
  const total = sizes ? sizes['data'] + sizes['wasm'] : 0;
  const count = async () => {
    for (const reader = response.clone().body.getReader();;) {
      const { done, value } = await reader.read();
      if (done) break;
      castrelReceived[part] += value.length;
      const received = castrelReceived['wasm'] + castrelReceived['data'];
      Module['setStatus']?.('Downloading... ' + (total ? `(${Math.min(received, total)}/${total})`
        : (received / 1e6).toFixed(1) + ' MB'));
    }
  };
  count().catch(() => {});
  return response;
};
Module['instantiateWasm'] ??= (imports, done) => {
  castrelFetch(findWasmBinary(), 'wasm')
    .then(async (response) => response.headers.get('Content-Type')?.startsWith('application/wasm')
      ? WebAssembly.instantiateStreaming(response, imports)
      : WebAssembly.instantiate(await response.arrayBuffer(), imports))
    .then(({ instance, module }) => done(instance, module))
    .catch((error) => castrelFail(error.message));
  return {};
};
Module['preRun'] = [].concat(Module['preRun'] || [], () => {
  addRunDependency('castrel-game');
  Module['castrelWrite'] = (name, text) => FS.writeFile('/game/assets/' + name, text);
  const download = async () => {
    const name = 'game.data';
    const response = await castrelFetch(Module['locateFile']?.(name, '') ?? name, 'data');
    return new Uint8Array(await response.arrayBuffer());
  };
  const load = async () => {
    const bytes = await (Module['castrelData'] ?? download());
    const decode = (from, to) => new TextDecoder().decode(bytes.subarray(from, to));
    if (decode(0, 4) !== 'CSTL') throw new Error('game.data is damaged');
    const indexSize = new DataView(bytes.buffer).getUint32(4, true);
    const start = 8 + indexSize;
    let next = start;
    FS.mkdirTree('/game/assets');
    for (const [name, size, , at] of JSON.parse(decode(8, start))) {
      const offset = at === undefined ? next : start + at;
      const path = '/game/' + name;
      if (offset + size > bytes.length) throw new Error('game.data is incomplete');
      FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
      FS.writeFile(path, bytes.subarray(offset, offset + size));
      if (at === undefined) next += size;
    }
    removeRunDependency('castrel-game');
  };
  if (location.protocol !== 'file:') load().catch((error) => castrelFail(error.message));
});
