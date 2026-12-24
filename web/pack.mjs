#!/usr/bin/env node
// Usage: pack.mjs GAME.rbc ASSETS_DIR OUTPUT, where either input can be empty. Writes the format read by loader.js.
import fs from 'node:fs';
import path from 'node:path';

const [rbc, assets, output] = process.argv.slice(2);
const files = rbc ? [['game.rbc', fs.readFileSync(rbc)]] : [];
const add = (dir, name) => {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const from = path.join(dir, entry.name);
    if (entry.isDirectory()) add(from, `${name}/${entry.name}`);
    else if (entry.isFile()) files.push([`${name}/${entry.name}`, fs.readFileSync(from)]);
  }
};
if (assets) add(assets, 'assets');
const index = Buffer.from(JSON.stringify(files.map(([name, data]) => [name, data.length])));
const size = Buffer.alloc(4);
size.writeUInt32LE(index.length);
fs.writeFileSync(output, Buffer.concat([Buffer.from('CSTL'), size, index, ...files.map((f) => f[1])]));
