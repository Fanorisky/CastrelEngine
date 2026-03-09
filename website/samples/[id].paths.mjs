import { readFileSync } from 'node:fs'
import { samples } from '../.vitepress/theme/games.mjs'

export default {
  watch: ['./*.rook'],
  paths() {
    return Object.entries(samples).map(([id, sample]) => ({
      params: { id, title: sample.title, text: sample.text },
      content: '```rook\n' + readFileSync(new URL(id + '.rook', import.meta.url), 'utf8') + '```'
    }))
  }
}
