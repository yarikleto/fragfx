import { existsSync, readdirSync, readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const path = (relative) => fileURLToPath(new URL(relative, import.meta.url))
export const consoleSource = path('../../src/core/console.cpp')
const pages = path('../commands/')

export const release = process.env.RELEASE?.replace(/^v/, '') || readFileSync(path('../../Makefile'), 'utf8').match(/^VERSION\s*:=\s*(\S+)/m)[1]

export function readCommands() {
  const source = readFileSync(consoleSource, 'utf8')
  const commands = [...source.matchAll(/"(afx_\w+)",\s*"((?:[^"\\]|\\.)*)"/g)]
    .map(([, name, help]) => ({ name, help }))
    .sort((a, b) => a.name.localeCompare(b.name))
  if (!commands.length) throw new Error(`No commands found in ${consoleSource}; update docs/.vitepress/source.mjs`)

  const names = new Set(commands.map((c) => c.name))
  const problems = [
    ...commands.filter((c) => !existsSync(`${pages}${c.name}.md`)).map((c) => `docs/commands/${c.name}.md is missing`),
    ...readdirSync(pages)
      .filter((f) => f.endsWith('.md') && f !== 'index.md' && !names.has(f.slice(0, -3)))
      .map((f) => `docs/commands/${f} describes a command that is not in src/core/console.cpp`),
  ]
  if (problems.length) throw new Error(`The site does not match the program:\n- ${problems.join('\n- ')}`)

  return commands
}

export function checkUsage({ name, help }, usage) {
  const first = (forms) => [...new Set(forms.flatMap((form) => form.split(' ')[0].split('|')).filter(Boolean))].sort().join(', ')
  const program = first([...help.matchAll(new RegExp(`${name} ([^,]+?)(?=[,.]|$)`, 'g'))].map((m) => m[1]))
  const page = first(usage.map((u) => u.args))
  if (program !== page)
    throw new Error(`docs/commands/${name}.md does not match the program.
  In the program: ${program}
  On the page: ${page}`)
}

export function readHlaeCommands() {
  const ours = new Set(readCommands().map((c) => c.name))
  return Object.fromEntries(
    ['csgo', 'cs2', 'goldsrc'].map((game) => {
      const commands = JSON.parse(readFileSync(`${pages}hlae/${game}.json`, 'utf8'))
      for (const { name, usage } of commands)
        for (const { args, available } of usage)
          if (available && !ours.has(available.split(' ')[0]))
            throw new Error(`docs/commands/hlae/${game}.json: "${name} ${args}" points to ${available}, which is not in src/core/console.cpp`)
      return [game, commands]
    }),
  )
}

export function readUsage() {
  const plain = (text) => JSON.parse(`"${text}"`)
  return readCommands().flatMap(({ name }) => {
    const top = readFileSync(`${pages}${name}.md`, 'utf8').split('---')[1]
    return [...top.matchAll(/- args: "(.*)"\s+text: "(.*)"/g)].map(([, args, text]) => ({ command: `${name} ${plain(args)}`.trim(), text: plain(text) }))
  })
}
