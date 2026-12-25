import { defineAsyncComponent, h } from 'vue'
import DefaultTheme from 'vitepress/theme'
import CommandUsage from './CommandUsage.vue'
import HlaeCommands from './HlaeCommands.vue'
import './style.css'

export default {
  extends: DefaultTheme,
  Layout: () =>
    h(DefaultTheme.Layout, null, {
      'layout-top': () => h('div', { class: 'backdrop', 'aria-hidden': 'true' }, [h('i'), h('i'), h('i')]),
    }),
  enhanceApp({ app }) {
    app.component('CommandUsage', CommandUsage)
    app.component('HlaeCommands', HlaeCommands)
    // The glass is React; it is loaded only by pages that use it.
    const glass = (name, load) =>
      app.component(
        name,
        defineAsyncComponent(async () => {
          const [{ island }, module] = await Promise.all([import('./island.js'), load()])
          return island(module[name])
        }),
      )
    glass('Home', () => import('./Home.tsx'))
    glass('Downloads', () => import('./Downloads.tsx'))
  },
}
