import tailwindcss from '@tailwindcss/vite'
import { defineConfig } from 'vitepress'
import { readCommands, readHlaeCommands, release } from './source.mjs'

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
  vite: {
    plugins: [tailwindcss()],
    define: { __RELEASE__: JSON.stringify(release) },
    esbuild: { jsx: 'automatic' },
    // The glass in ui/ has no packages of its own.
    resolve: { dedupe: ['react', 'react-dom', '@ui-sdk/core', '@ui-sdk/react'] },
    server: { fs: { allow: ['..'] } },
  },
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
      { text: 'Desktop App', link: '/desktop/', activeMatch: '/desktop/' },
      { text: 'Guides', link: '/guides/', activeMatch: '/guides/' },
      { text: 'Console Commands', link: '/commands/', activeMatch: '/commands/' },
      { text: 'FAQ', link: '/faq/' },
      { text: 'CLI', link: '/cli/', activeMatch: '/cli/' },
      { text: 'Original HLAE', link: 'https://github.com/advancedfx/advancedfx' },
      { text: `v${release}`, link: repo },
    ],
    sidebar: [
      {
        text: 'Start Here',
        items: [
          { text: 'Get Started', link: '/guides/' },
          { text: 'Download', link: '/guides/installation' },
        ],
      },
      {
        text: 'Desktop App',
        items: [
          { text: 'Install the App', link: '/desktop/' },
          { text: 'Use the App', link: '/desktop/guide' },
        ],
      },
      {
        text: 'Guides',
        items: [
          { text: 'Your First Recording', link: '/guides/first-recording' },
          { text: 'A Name Behind a Player', link: '/guides/name-behind-a-player' },
          { text: 'One Player in Color', link: '/guides/one-player-in-color' },
          { text: 'Render Many Clips', link: '/guides/render-jobs' },
          { text: 'Coming from HLAE', link: '/guides/from-hlae' },
          { text: 'HLAE on macOS and Linux', link: '/guides/hlae-on-macos-and-linux' },
        ],
      },
      {
        text: 'Console Commands',
        items: [
          { text: 'Overview', link: '/commands/' },
          ...readCommands().map(({ name }) => ({ text: name, link: `/commands/${name}` })),
        ],
      },
      {
        text: 'For Advanced Users: CLI',
        items: [
          { text: 'Install the CLI', link: '/cli/' },
          { text: 'CLI Reference', link: '/cli/reference' },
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
