import tailwindcss from '@tailwindcss/vite'
import { defineConfig } from 'vitepress'
import { readCommands, readHlaeCommands, version } from './source.mjs'

const repo = `https://github.com/${process.env.GITHUB_REPOSITORY ?? 'yarikleto/fragfx'}`
// The public address; the workflow gets it from GitHub Pages. Local builds and pull requests do not need one.
const site = process.env.SITE_URL && `${process.env.SITE_URL.replace(/\/$/, '')}/`
const hlae = readHlaeCommands()
const base = site ? new URL(site).pathname : '/'

export default defineConfig({
  title: 'FragFX',
  description: 'Make movies from CS:GO demos natively on macOS, with Linux and Windows planned. Inspired by HLAE (advancedfx).',
  lang: 'en',
  base,
  cleanUrls: true,
  vite: { plugins: [tailwindcss()], esbuild: { jsx: 'automatic' } },
  head: [['link', { rel: 'icon', type: 'image/svg+xml', href: `${base}logo.svg` }]],
  sitemap: site ? { hostname: site } : undefined,
  // What search engines and link previews show.
  transformHead({ pageData, title, description }) {
    if (!site || pageData.isNotFound) return []
    const url = site + pageData.relativePath.replace(/(index)?\.md$/, '')
    return [
      ['link', { rel: 'canonical', href: url }],
      ['meta', { property: 'og:type', content: 'website' }],
      ['meta', { property: 'og:site_name', content: 'FragFX' }],
      ['meta', { property: 'og:url', content: url }],
      ['meta', { property: 'og:title', content: title }],
      ['meta', { property: 'og:description', content: description }],
      ['meta', { property: 'og:image', content: `${site}preview.jpg` }],
      ['meta', { name: 'twitter:card', content: 'summary_large_image' }],
    ]
  },
  themeConfig: {
    logo: '/logo.svg',
    siteTitle: 'Frag<span class="fx">FX</span>',
    nav: [
      { text: 'Guides', link: '/guides/', activeMatch: '/guides/' },
      { text: 'Commands', link: '/commands/', activeMatch: '/commands/' },
      { text: 'FAQ', link: '/faq/' },
      { text: 'Original HLAE', link: 'https://github.com/advancedfx/advancedfx' },
      { text: `v${version}`, link: repo },
    ],
    sidebar: [
      {
        text: 'Guides',
        items: [
          { text: 'Get Started', link: '/guides/' },
          { text: 'HLAE on macOS and Linux', link: '/guides/hlae-on-macos-and-linux' },
          { text: 'Installation', link: '/guides/installation' },
          { text: 'Your First Recording', link: '/guides/first-recording' },
          { text: 'Rendering Clips from a Job File', link: '/guides/render-jobs' },
          { text: 'Command Line and Environment', link: '/guides/command-line' },
          { text: 'Coming from HLAE', link: '/guides/from-hlae' },
        ],
      },
      {
        text: 'Commands',
        items: [
          { text: 'Overview', link: '/commands/' },
          ...readCommands().map(({ name }) => ({ text: name, link: `/commands/${name}` })),
        ],
      },
      {
        text: 'HLAE Commands',
        items: [
          { text: 'CS:GO', link: '/commands/hlae/csgo' },
          { text: 'Counter-Strike 2', link: '/commands/hlae/cs2' },
          { text: 'CS 1.6 and GoldSrc', link: '/commands/hlae/goldsrc' },
        ],
      },
      { text: 'FAQ', link: '/faq/' },
    ],
    outline: [2, 3],
    search: {
      provider: 'local',
      options: {
        // The HLAE pages are filled from data, so the search would not find their commands by itself.
        async _render(source, env, md) {
          const html = md.render(source, env)
          if (env.frontmatter?.search === false) return ''
          const game = env.relativePath.match(/^commands\/hlae\/(\w+)\.md$/)?.[1]
          const commands = hlae[game] ?? []
          return html + md.render(commands.map((c) => `## ${c.name} {#${c.name}}\n\n${c.summary}`).join('\n\n'), env)
        },
      },
    },
    socialLinks: [{ icon: 'github', link: repo }],
    editLink: { pattern: `${repo}/edit/main/docs/:path`, text: 'Edit this page on GitHub' },
    footer: {
      message:
        'Independent project inspired by <a href="https://github.com/advancedfx/advancedfx">HLAE (advancedfx)</a>. Not an official HLAE release.',
      copyright: 'Not affiliated with Valve. Counter-Strike is a trademark of Valve Corporation.',
    },
  },
})
