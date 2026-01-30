import DefaultTheme from 'vitepress/theme'
import { h } from 'vue'
import CastrelHome from './CastrelHome.vue'
import ApiDirectory from './ApiDirectory.vue'
import ApiFinder from './ApiFinder.vue'
import './style.css'

export default {
  extends: DefaultTheme,
  Layout() {
    return h(DefaultTheme.Layout, null, {
      'nav-bar-content-before': () => h(ApiFinder)
    })
  },
  enhanceApp({ app }) {
    app.component('CastrelHome', CastrelHome)
    app.component('ApiDirectory', ApiDirectory)
  }
}
