import DefaultTheme from 'vitepress/theme'
import CastrelHome from './CastrelHome.vue'
import './style.css'

export default {
  extends: DefaultTheme,
  enhanceApp({ app }) { app.component('CastrelHome', CastrelHome) }
}
