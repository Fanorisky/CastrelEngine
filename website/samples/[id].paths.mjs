import { existsSync, readFileSync } from 'node:fs'
import { samples } from '../.vitepress/theme/games.mjs'

export default {
  watch: ['./*.rook', './*.rksl'],
  paths() {
    return Object.entries(samples).map(([id, sample]) => {
      const source = new URL(id + '.rook', import.meta.url)
      const shader = new URL(id + '.rksl', import.meta.url)
      let content = '```rook\n' + readFileSync(source, 'utf8') + '```'
      if (existsSync(shader)) {
        content += '\n\n`assets/' + id + '.rksl`\n\n```rksl\n' + readFileSync(shader, 'utf8') + '```'
      }
      return { params: { id, title: sample.title, text: sample.text }, content }
    })
  }
}
