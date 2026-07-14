<script setup>
import { withBase } from 'vitepress'
import { useSidebar } from 'vitepress/theme'

const { hasSidebar } = useSidebar()
const groups = [
  { title: 'Castrel', links: [
    ['Documentation', '/guide/'], ['Samples', '/samples/'], ['Showcase', '/showcase.html'],
    ['Quick start', '/guide/quick-start.html'], ['API reference', '/api/']
  ] },
  { title: 'Rook and CastleVM', links: [
    ['Rook website', 'https://fanorisky.github.io/RookLang/'], ['Rook on GitHub', 'https://github.com/Fanorisky/RookLang'],
    ['CastleVM on GitHub', 'https://github.com/Fanorisky/CastleVM'], ['How they fit together', '/ecosystem.html']
  ] },
  { title: 'Project', links: [
    ['Castrel on GitHub', 'https://github.com/Fanorisky/CastrelEngine'],
    ['Changelog', 'https://github.com/Fanorisky/CastrelEngine/blob/main/CHANGELOG.md'],
    ['Report a bug', 'https://github.com/Fanorisky/CastrelEngine/issues'],
    ['Third-party notices', 'https://github.com/Fanorisky/CastrelEngine/blob/main/THIRD_PARTY_NOTICES.md'],
    ['Licenses in the browser demos', '/play/licenses.txt'],
    ['Licenses in the editor', '/generated/editor-licenses.txt']
  ] }
]
</script>

<template>
  <footer v-if="!hasSidebar" class="site-footer">
    <div class="wrap">
      <div>
        <a class="footer-brand" :href="withBase('/')"><img :src="withBase('/generated/castrel.svg')" width="40" height="40" alt="">Castrel</a>
        <p>Free and open source under the MIT License.</p>
      </div>
      <nav v-for="group in groups" :key="group.title" :aria-label="group.title">
        <p>{{ group.title }}</p>
        <a v-for="[text, url] in group.links" :key="text" :href="url.startsWith('/') ? withBase(url) : url">{{ text }}</a>
      </nav>
    </div>
  </footer>
</template>
