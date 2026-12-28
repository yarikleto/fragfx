// The rules of a layer, and the simple choices that stand for them. The list of rules is the only truth: every choice is read from it.
export type Rule = Partial<Record<'part' | 'material' | 'group' | 'shader' | 'model' | 'player' | 'team' | 'look' | 'color' | 'tint' | 'opacity' | 'swap', string>>
export type How = 'usual' | 'hide' | 'cover' | 'color' | 'tint' | 'opacity' | 'teams'
export type Look = { how: How | 'mixed'; value?: string; teams?: { t: string; ct: string } }
/** parts: what the row is about. write: the names for it in a rule. */
export type Row = { label: string; parts: string[]; write?: string[]; ofPlayers?: boolean; teams?: boolean; for: string[] }

export const mostRules = 32
const bodies = ['players', 'weapons', 'stickers', 'stattrak', 'shells', 'shell-smoke']
export const rows: Row[] = [
  { label: 'Map', parts: ['map', 'props', 'decals', 'ropes', 'models'], for: ['clean', 'world', 'depth', 'world-depth'] },
  { label: 'Sky', parts: ['sky'], for: ['clean', 'world'] },
  { label: 'Players', parts: bodies, write: ['figures'], ofPlayers: true, teams: true, for: ['clean', 'depth'] },
  { label: 'Bodies', parts: ['players'], ofPlayers: true, teams: true, for: ['players', 'mask', 'players-depth'] },
  { label: 'Weapons', parts: ['weapons', 'stickers', 'stattrak'], ofPlayers: true, teams: true, for: ['players', 'mask', 'players-depth'] },
  { label: 'Outlines', parts: ['outlines'], ofPlayers: true, teams: true, for: ['clean', 'players'] },
  { label: 'Smoke and fire', parts: ['particles'], for: ['clean', 'world'] },
]

const howKeys = ['look', 'color', 'tint', 'opacity', 'swap'] as const
const pick = (rule: Rule, isHow: boolean) => Object.fromEntries(Object.entries(rule).filter(([k]) => (howKeys as readonly string[]).includes(k) === isHow)) as Rule
export const targetOf = (rule: Rule) => pick(rule, false)
export const lookOf = (rule: Rule) => pick(rule, true)
const text = (rule: Rule) => JSON.stringify(Object.entries(rule).sort())
const same = (a: Rule, b: Rule) => text(a) === text(b)
const only = (rule: Rule, keys: string[]) => Object.keys(targetOf(rule)).every((k) => keys.includes(k))

const isWhole = (rule: Rule) => only(rule, ['part', 'team'])
const isPlayer = (rule: Rule) => !!rule.player && only(rule, ['player'])
const isGone = (rule: Rule) => rule.look === 'hide' || rule.look === 'cover'
const fits = (rule: Rule, part: string) => !rule.part || rule.part === part || (rule.part === 'figures' && (bodies.includes(part) || part === 'outlines'))
const isCover = (rule: Rule) => rule.part === 'figures' && isGone(rule) && only(rule, ['part'])

function read(rule?: Rule): Look {
  if (!rule) return { how: 'usual' }
  if (isGone(rule)) return { how: rule.look as How }
  const { look, opacity, ...rest } = lookOf(rule)
  const [first, ...others] = Object.entries({ ...rest, ...(opacity && +opacity < 1 && { opacity }) })
  return !first ? { how: 'usual' } : others.length || first[0] === 'swap' ? { how: 'mixed' } : { how: first[0] as How, value: first[1] }
}

/** How the row is really drawn, apart from rules for single players and materials. */
export function lookOfRow(rules: Rule[], row: Row): Look {
  const whole = rules.filter((r) => isWhole(r) && (row.ofPlayers || !r.team))
  const [t, ct] = ['t', 'ct'].map((team) => {
    const looks = row.parts.map((part) => read(whole.find((r) => fits(r, part) && (!r.team || r.team === team))))
    return looks.every((l) => l.how === looks[0].how && l.value === looks[0].value) ? looks[0] : { how: 'mixed' as const }
  })
  if (t.how === ct.how && t.value === ct.value) return t
  return t.how === 'color' && ct.how === 'color' ? { how: 'teams', teams: { t: t.value!, ct: ct.value! } } : { how: 'mixed' }
}
export const exceptionsOf = (rules: Rule[], row: Row) => rules.filter((r) => !isWhole(r) && (row.ofPlayers || !(r.player || r.team)) && row.parts.some((part) => fits(r, part))).length

const start: Partial<Record<How, string>> = { color: '#ff8000', tint: '#808080', opacity: '0.5' }
export const teamColors = { t: '#ff8000', ct: '#3080ff' }

/** Rules keep their places. New ones go above a wider rule that would win. */
export function setRow(rules: Rule[], row: Row, how: How, value?: string, teams = teamColors): Rule[] {
  const write = row.write ?? row.parts
  const isOwn = (r: Rule) => isWhole(r) && !!r.part && write.includes(r.part)
  const isWider = (r: Rule) => isWhole(r) && !isOwn(r) && (row.ofPlayers || !r.team) && row.parts.some((part) => fits(r, part))
  const look: Rule = how === 'usual' ? { look: 'show' } : how === 'hide' || how === 'cover' ? { look: how } : { [how]: value ?? (how === 'color' && !row.ofPlayers ? '#000000' : start[how]) }
  const wanted: Rule[] = how === 'teams' ? write.flatMap((part) => Object.entries(teams).map(([team, color]) => ({ part, team, color }))) : write.map((part) => ({ part, ...look }))
  const insert = (into: Rule[], added: Rule[], limit = into.length) => {
    const wider = into.findIndex(isWider), at = Math.min(limit, wider < 0 ? into.length : wider)
    return [...into.slice(0, at), ...added, ...into.slice(at)]
  }
  const others = rules.filter((r) => !isOwn(r))
  if (how === 'usual') return lookOfRow(others, row).how === 'usual' ? others : insert(others, wanted)
  let left = wanted
  const kept = rules.flatMap((r) => {
    if (!isOwn(r)) return [r]
    const now = left.find((w) => same(targetOf(w), targetOf(r)))
    left = left.filter((w) => w !== now)
    return now ? [now] : []
  })
  const first = rules.findIndex(isOwn)
  const next = insert(kept, left, first < 0 ? undefined : first)
  const got = lookOfRow(next, row)
  return got.how === how && got.value === lookOfRow(wanted, row).value ? next : insert(others, wanted)
}

/** Which players a layer shows: all, only some, or something that only the rules can say. */
export function shownPlayers(rules: Rule[]): { who: 'all' | 'some' | 'mixed'; players: string[] } {
  const end = rules.findIndex(isCover)
  if (end < 0) return { who: 'all', players: [] }
  const above = rules.slice(0, end).filter((r) => !isGone(r))
  const players = above.filter(isPlayer).map((r) => r.player!)
  const isExtra = above.some((r) => bodies.some((part) => fits(r, part)) && !(r.player && players.includes(r.player)))
  return players.length && !isExtra ? { who: 'some', players } : { who: 'mixed', players: [] }
}
export function showEverybody(rules: Rule[]): Rule[] {
  const { players } = shownPlayers(rules)
  return rules.filter((r) => !isCover(r) && !(isPlayer(r) && players.includes(r.player!) && read(r).how === 'usual'))
}
export function showOnly(rules: Rule[], player: string): Rule[] {
  const { players } = shownPlayers(rules)
  const from = !players.includes(player) && players.length === 1 ? players[0] : ''
  const rest = rules.filter((r) => !isCover(r)).map((r) => (from && isPlayer(r) && r.player === from ? { ...r, player } : r))
  const own = rest.filter((r) => r.player === player), plain = own.find(isPlayer)
  const ready = !plain ? [...own, { player, look: 'show' }] : own.map((r) => (r === plain && isGone(r) ? { player, look: 'show' } : r))
  return [...ready, { part: 'figures', look: 'cover' }, ...rest.filter((r) => r.player !== player)]
}
export function showAlso(rules: Rule[], player: string): Rule[] {
  const kept = rules.filter((r) => !(isPlayer(r) && r.player === player)), old = rules.find((r) => isPlayer(r) && r.player === player && !isGone(r))
  const end = kept.findIndex(isCover)
  return [...kept.slice(0, end), old ?? { player, look: 'show' }, ...kept.slice(end)]
}
export function showNoLonger(rules: Rule[], player: string): Rule[] {
  const moved = rules.filter((r) => r.player === player && read(r).how !== 'usual')
  return [...rules.filter((r) => r.player !== player), ...moved]
}

/** What the list says about exactly this target, and how to say something else about it. */
export const ruleFor = (rules: Rule[], target: Rule) => rules.find((r) => same(targetOf(r), target))
export const lookFor = (rules: Rule[], target: Rule) => read(ruleFor(rules, target))
export function setRule(rules: Rule[], target: Rule, look?: Rule): Rule[] {
  const at = rules.findIndex((r) => same(targetOf(r), target))
  const isNeeded = !!target.player && shownPlayers(rules).players.includes(target.player) && only(target, ['player'])
  if (!look && !isNeeded) return rules.filter((_, i) => i !== at)
  const next = { ...target, ...(look ?? { look: 'show' }) }
  if (at >= 0 && !rules.slice(0, at).some(isWhole)) return rules.map((r, i) => (i === at ? next : r))
  return [next, ...rules.filter((_, i) => i !== at)]
}

/** Neighbors that were written by one choice are one line. */
export function linesOf(rules: Rule[]): { from: number; count: number; label?: string }[] {
  const lines: { from: number; count: number; label?: string }[] = []
  for (let from = 0; from < rules.length; ) {
    const row = rows.find(({ parts, write }) => !write && parts.length > 1 && parts.every((part, i) => rules[from + i] && same(targetOf(rules[from + i]), { part }) && same(lookOf(rules[from + i]), lookOf(rules[from]))))
    lines.push(row ? { from, count: row.parts.length, label: row.label } : { from, count: 1 })
    from += lines.at(-1)!.count
  }
  return lines
}
export function moveLine(rules: Rule[], line: number, by: -1 | 1): Rule[] {
  const all = linesOf(rules).map(({ from, count }) => rules.slice(from, from + count))
  all.splice(line + by, 0, ...all.splice(line, 1))
  return all.flat()
}
