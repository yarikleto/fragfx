import { defineComponent, h, onBeforeUnmount, onMounted, onServerPrefetch, ref } from 'vue'
import { createElement } from 'react'

export const island = (component) =>
  defineComponent({
    setup() {
      const html = ref()
      const host = ref()
      let root
      if (import.meta.env.SSR)
        onServerPrefetch(async () => {
          const { renderToString } = await import('react-dom/server')
          html.value = renderToString(createElement(component))
        })
      onMounted(async () => {
        const { createRoot, hydrateRoot } = await import('react-dom/client')
        const element = createElement(component)
        if (!host.value) return
        document.head.append(...host.value.querySelectorAll('style[data-precedence]'))
        if (host.value.firstChild) root = hydrateRoot(host.value, element)
        else (root = createRoot(host.value)).render(element)
      })
      onBeforeUnmount(() => root?.unmount())
      return () => h('div', { ref: host, innerHTML: html.value })
    },
  })
