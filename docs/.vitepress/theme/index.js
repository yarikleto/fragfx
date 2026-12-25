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
    app.component(
      'HomePage',
      defineAsyncComponent(async () => {
        const [{ island }, { Home }] = await Promise.all([import('./island.js'), import('./Home.tsx')])
        return island(Home)
      }),
    )
  },
}
