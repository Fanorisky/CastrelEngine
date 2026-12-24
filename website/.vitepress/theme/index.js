import DefaultTheme from 'vitepress/theme-without-fonts'
import { h } from 'vue'
import { useData } from 'vitepress'
import '@fontsource-variable/inter/wght.css'
import '@fontsource-variable/saira/wght.css'
import CastrelHome from './CastrelHome.vue'
import LiveSample from './LiveSample.vue'
import SampleIndex from './SampleIndex.vue'
import SamplePage from './SamplePage.vue'
import Showcase from './Showcase.vue'
import Playground from './Playground.vue'
import ApiDirectory from './ApiDirectory.vue'
import ApiFinder from './ApiFinder.vue'
import SiteFooter from './SiteFooter.vue'
import './style.css'

const Layout = {
  setup() {
    const { page } = useData()
    return () => h(DefaultTheme.Layout, null, {
      'sidebar-nav-before': () => page.value.relativePath.startsWith('api/') ? h(ApiFinder) : null,
      'layout-bottom': () => h(SiteFooter)
    })
  }
}

export default {
  extends: DefaultTheme,
  Layout,
  enhanceApp({ app }) {
    app.component('CastrelHome', CastrelHome)
    app.component('LiveSample', LiveSample)
    app.component('SampleIndex', SampleIndex)
    app.component('SamplePage', SamplePage)
    app.component('Showcase', Showcase)
    app.component('Playground', Playground)
    app.component('ApiDirectory', ApiDirectory)
  }
}
