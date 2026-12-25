import { createContentLoader } from 'vitepress'
import { checkUsage, consoleSource, readCommands } from '../.vitepress/source.mjs'

const pages = createContentLoader('commands/afx_*.md')

export default {
  watch: [...[pages.watch].flat(), consoleSource],
  async load() {
    const frontmatter = Object.fromEntries((await pages.load()).map((page) => [page.frontmatter.title, page.frontmatter]))
    return readCommands().map((command) => {
      const { summary, usage, experimental } = frontmatter[command.name] ?? {}
      if (!summary || !usage) throw new Error(`docs/commands/${command.name}.md needs title, summary and usage at the top`)
      checkUsage(command, usage)
      return { name: command.name, summary, usage, experimental }
    })
  },
}
