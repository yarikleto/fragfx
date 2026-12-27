// Gives the command search the commands that the site describes, and checks that each one has a control.
import { readdirSync, readFileSync } from 'node:fs'
import { fileURLToPath, pathToFileURL } from 'node:url'
import type { Plugin } from 'vite'

const path = (relative: string) => fileURLToPath(new URL(relative, import.meta.url))
const id = 'virtual:commands'

export function commands(): Plugin {
  return {
    name: 'fragfx-commands',
    resolveId: (source) => (source === id ? `\0${id}` : undefined),
    async load(source) {
      if (source !== `\0${id}`) return
      const { readHlaeCommands, readUsage } = await import(pathToFileURL(path('../docs/.vitepress/source.mjs')).href)
      const { controls } = await import(pathToFileURL(path('src/controls.ts')).href)
      const ours: { command: string; text: string }[] = readUsage()
      check(ours.map((u) => u.command), controls)

      const byApp = Object.values(controls as Record<string, { hlae?: string[] }>).flatMap((c) => c.hlae ?? [])
      const known = (available: string) =>
        (ours.find((u) => u.command === available || u.command.startsWith(`${available} `)) ?? ours.find((u) => fits(u.command, available)))?.command
      const hlae = readHlaeCommands().csgo as { name: string; summary?: string; usage: { args: string; text: string; available?: string }[] }[]
      const found = hlae.flatMap((c) => c.usage.filter((u) => u.available).map((u) => ({ command: `${c.name} ${u.args}`.trim(), available: known(u.available!) })))
      const missing = hlae.filter((c) => !c.usage.some((u) => u.available) && !byApp.includes(c.name)).map((c) => ({ name: c.name, text: c.summary ?? c.usage[0]?.text ?? '' }))
      return `export default ${JSON.stringify({ ours, hlae: found, missing })}`
    },
  }
}

/** Whether the counterpart is this command with values filled in, or one of its choices. */
function fits(command: string, available: string) {
  const parts = command.replace('[add] ', '').split(' ')
  return available.split(' ').every((word, at) => parts[at]?.startsWith('<') || parts[at]?.split('|').includes(word))
}

function check(all: string[], controls: Record<string, { does: readonly string[] }>) {
  const page = readdirSync(path('src')).filter((f) => f.endsWith('.tsx')).map((f) => readFileSync(path(`src/${f}`), 'utf8')).join('\n')
  const done = Object.values(controls).flatMap((c) => c.does)
  const problems = [
    ...all.filter((c) => !done.includes(c)).map((c) => `"${c}" has no control`),
    ...done.filter((c) => !all.includes(c)).map((c) => `"${c}" is not a command in docs/commands/`),
    ...Object.keys(controls).filter((c) => !new RegExp(`control="${c}"`).test(page)).map((c) => `nothing on the page is the control "${c}"`),
  ]
  if (problems.length) throw new Error(`Everything that a console command does must be possible in the app. See app/src/controls.ts:\n- ${problems.join('\n- ')}`)
}
