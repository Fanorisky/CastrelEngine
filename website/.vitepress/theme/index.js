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
import DocTools from './DocTools.vue'
import GuideFilter from './GuideFilter.vue'
import DocActions from './DocActions.vue'
import Ecosystem from './Ecosystem.vue'
import Icon from './Icon.vue'
import NotFound from './NotFound.vue'
import VersionLink from './VersionLink.vue'
import PhoneMenu from './PhoneMenu.vue'
import './style.css'

const Layout = {
  setup() {
    const { page } = useData()
    return () => h(DefaultTheme.Layout, null, {
      'sidebar-nav-before': () => page.value.relativePath.startsWith('api/') ? h(ApiFinder) : h(GuideFilter),
      'doc-before': () => h(DocTools),
      'nav-screen-content-before': () => h(PhoneMenu),
      'nav-screen-content-after': () => h(VersionLink),
      'nav-bar-content-before': () => h(VersionLink),
      'aside-outline-after': () => h(DocActions),
      'not-found': () => h(NotFound),
      'layout-bottom': () => h(SiteFooter)
    })
  }
}

// Fades from one page to the next while the navigation stays.
function fade(router) {
  if (!document.startViewTransition) return
  let first = true
  router.onAfterPageLoad = () => {
    if (first || matchMedia('(prefers-reduced-motion: reduce)').matches) return void (first = false)
    return new Promise(render => {
      const transition = document.startViewTransition(() => {
        render()
        return new Promise(done => setTimeout(done))
      })
      transition.ready.catch(() => {})
      transition.finished.catch(() => {})
    })
  }
}

export default {
  extends: DefaultTheme,
  Layout,
  enhanceApp({ app, router }) {
    if (!import.meta.env.SSR) fade(router)
    app.component('CastrelHome', CastrelHome)
    app.component('Ecosystem', Ecosystem)
    app.component('Icon', Icon)
    app.component('LiveSample', LiveSample)
    app.component('SampleIndex', SampleIndex)
    app.component('SamplePage', SamplePage)
    app.component('Showcase', Showcase)
    app.component('Playground', Playground)
    app.component('ApiDirectory', ApiDirectory)
  }
}
