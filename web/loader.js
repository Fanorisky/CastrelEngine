// Unpacks game.data into /game before main() starts. src/runtime/pack.hpp describes the format.
// A page can set Module.castrelData to the bytes of such a file, or a promise of them. It can change
// an asset of the running game with Module.castrelWrite(name, text).
const castrelFail = (message) => {
  globalThis.__castrelError = message;
  Module['onCastrelError']?.(message);
};
if (location.protocol === 'file:') {
  // Browsers refuse to fetch local files. Skip the download so this message stays visible.
  Module['instantiateWasm'] = () => ({});
  castrelFail('This game needs a web server. Start it with `rook run --target web`.');
}
Module['preRun'] = [].concat(Module['preRun'] || [], () => {
  addRunDependency('castrel-game');
  Module['castrelWrite'] = (name, text) => FS.writeFile('/game/assets/' + name, text);
  const download = async () => {
    const name = 'game.data';
    const response = await fetch(Module['locateFile']?.(name, '') ?? name);
    if (!response.ok) throw new Error('Cannot load game.data (HTTP ' + response.status + ')');
    // The size is unknown to the page when the host compresses the file.
    const total = response.headers.get('Content-Encoding') ? 0
      : Number(response.headers.get('Content-Length'));
    const chunks = [];
    let received = 0;
    for (const reader = response.body.getReader();;) {
      const { done, value } = await reader.read();
      if (done) break;
      chunks.push(value);
      received += value.length;
      if (total) Module['setStatus']?.(`Downloading data... (${received}/${total})`);
    }
    return new Uint8Array(await new Blob(chunks).arrayBuffer());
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
