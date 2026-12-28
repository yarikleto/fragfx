// What a layer draws and how: the main parts with a choice beside each, all rules and the settings of the picture.
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { useEffect, useLayoutEffect, useRef, useState, type ReactNode } from 'react'
import type { Player } from './backend'
import type { Layer } from './Layers'
import { Check, Slider, Window } from './parts'
import { exceptionsOf, linesOf, lookFor, lookOf, lookOfRow, mostRules, moveLine, rows, ruleFor, setRow, setRule, showAlso, showEverybody, shownPlayers, showNoLonger, showOnly, targetOf, teamColors, type How, type Row, type Rule } from './rules'
import { Variables } from './Variables'

const partNames: Record<string, string> = {
  figures: 'Players with everything they carry', players: 'Bodies of players', weapons: 'Weapons', outlines: 'Outlines through walls',
  map: 'Walls and floors', sky: 'Sky', props: 'Things on the map', models: 'Movable things', decals: 'Marks on surfaces', ropes: 'Ropes', particles: 'Smoke, fire and sparks', sprites: 'Glow of lamps',
  shells: 'Shells', 'shell-smoke': 'Smoke of shells', stickers: 'Stickers', stattrak: 'Kill counters', screens: 'Screens', overlays: 'Effects over the picture',
}
const rareParts: Record<string, string> = { 'depth-only': 'Unseen, but covers other things', missing: 'Things without a material', other: 'Everything else' }
const nameOfPart = (part: string) => partNames[part] ?? rareParts[part] ?? part
const how: [How, string][] = [['usual', 'As usual'], ['hide', 'Hidden'], ['cover', 'Leaves a hole'], ['color', 'One color'], ['tint', 'Tinted'], ['opacity', 'See-through'], ['teams', 'Team colors']]
const shapeHow = ['usual', 'hide', 'cover']
const percent = (part: string) => `${Math.round(+part * 100)} %`

function describe(rule: Rule, nameOf: (player: string) => string) {
  const team = rule.team === 't' ? 'terrorists' : rule.team && 'counter-terrorists'
  const what = [rule.part && nameOfPart(rule.part), rule.player && nameOf(rule.player), team, ...(['material', 'model', 'group', 'shader'] as const).map((k) => rule[k] && `${k} ${rule[k]}`)].filter(Boolean).join(', ')
  const gone = rule.look === 'hide' ? 'hidden' : rule.look === 'cover' ? 'leaves a hole' : ''
  const looks = [rule.color && 'one color', rule.tint && 'tinted', rule.opacity && `${percent(rule.opacity)} solid`, rule.swap && `material ${rule.swap}`].filter(Boolean).join(', ')
  return [what || 'Everything', gone || looks || 'as usual'] as const
}

function Swatch({ label, value, onChange }: { label: string; value: string; onChange: (color: string) => void }) {
  return <input type="color" className="swatch" aria-label={label} title={value} value={value} onChange={(e) => onChange(e.target.value)} />
}

function LookChoice({ label, small, look, choices, onChange }: { label: string; small?: string; look: ReturnType<typeof lookOfRow>; choices: string[]; onChange: (how: How, value?: string, teams?: typeof teamColors) => void }) {
  const { how: now, value, teams } = look
  const isColor = (h: string) => h === 'color' || h === 'tint'
  return (
    <div className="main-part">
      <span>{label}{small && <small>{small}</small>}</span>
      {isColor(now) && <Swatch label={`Color of ${label}`} value={value!} onChange={(color) => onChange(now as How, color)} />}
      {teams && (['t', 'ct'] as const).map((team) => <Swatch key={team} label={team === 't' ? 'Color of the terrorists' : 'Color of the counter-terrorists'} value={teams[team]} onChange={(color) => onChange('teams', undefined, { ...teams, [team]: color })} />)}
      <select aria-label={label} value={now} onChange={(e) => onChange(e.target.value as How, isColor(now) && isColor(e.target.value) ? value : undefined)}>
        {how.filter(([v]) => choices.includes(v)).map(([v, text]) => <option key={v} value={v}>{text}</option>)}
        {!choices.includes(now) && <option value={now}>By rules</option>}
      </select>
      {now === 'opacity' && <Slider label="Solid" value={+value! * 100} min={0} max={95} step={5} unit="%" live onChange={(v) => onChange('opacity', String(v / 100))} />}
    </div>
  )
}

const capital = (text: string) => text[0].toUpperCase() + text.slice(1)

export type Hit = { part: string; player?: string; name?: string; material: string; group: string; shader: string; model?: string }

export function Looks({ layer, usual, players, watched, free, hits, picking, onPick, onChange }: {
  layer: Layer
  usual: Layer
  players: Player[]
  /** Where a game runs: the player who is watched. */
  watched?: Player
  /** The camera flies, so nobody is watched. */
  free?: boolean
  hits?: Hit[]
  picking?: boolean
  onPick?: (on: boolean) => void
  onChange: (part: Partial<Layer>) => Promise<boolean>
}) {
  const [edited, setEdited] = useState<{ position?: number; start: Rule }>()
  const list = useRef<HTMLOListElement>(null)
  const [focus, setFocus] = useState<{ line: number; by: number }>()
  useLayoutEffect(() => {
    if (!focus) return
    const buttons = [...(list.current?.children[focus.line]?.querySelectorAll<HTMLButtonElement>('[data-move]') ?? [])]
    ;(buttons.find((b) => !b.disabled && +b.dataset.move! === focus.by) ?? buttons.find((b) => !b.disabled))?.focus()
  }, [focus])
  const stop = useRef<() => void>(undefined)
  stop.current = picking ? () => onPick?.(false) : undefined
  useEffect(() => () => stop.current?.(), [])
  useEffect(() => {
    if (!picking) return
    const onKey = (e: KeyboardEvent) => e.key === 'Escape' && stop.current?.()
    addEventListener('keydown', onKey)
    return () => removeEventListener('keydown', onKey)
  }, [picking])

  const rules = layer.rules ?? []
  const live = !!onPick, shape = !['clean', 'world', 'players'].includes(layer.kind)
  const [tooMany, setTooMany] = useState(false)
  const setRules = async (next: Rule[]) => {
    setTooMany(next.length > mostRules)
    return next.length <= mostRules && onChange({ rules: next.length ? next : undefined })
  }
  const inDemo = players.filter((p) => p.steamId)
  const nameOf = (player: string) => (player === 'watched' ? 'the player who is watched' : player === 'clip' ? 'the player of the clip' : (inDemo.find((p) => p.steamId === player)?.name ?? (player.startsWith('#') ? `player ${player}` : player.startsWith('key:') ? `the player of key ${player.slice(4)}` : 'a player who is not in this demo')))
  const { who, players: chosen } = shownPlayers(rules)
  const withPlayers = ['players', 'mask', 'players-depth'].includes(layer.kind)
  const main = rows.filter((m) => m.for.includes(layer.kind))
  const choicesFor = (row?: Row) => how.map(([h]) => h).filter((h) => (h !== 'teams' || row?.teams) && (!shape || shapeHow.includes(h)))
  const special: [string, string] = live ? ['watched', 'Whoever is watched'] : ['clip', 'The player of the clip']
  const first = live ? inDemo.filter((p) => p === watched) : [], others = inDemo.filter((p) => !first.includes(p))
  const people = (not: string[] = []) => {
    const option = (p: Player) => <option key={p.steamId} value={p.steamId!}>{p.name}</option>
    const named = (list: Player[]) => list.filter((p) => !not.includes(p.steamId!)).map(option)
    const one = !not.includes(special[0]) && <option value={special[0]}>{special[1]}</option>
    return live ? <>{named(first)}{one}{named(others)}</> : <>{one}<optgroup label="In this demo only">{named(others)}</optgroup></>
  }
  const unknown = chosen.filter((p) => !['watched', 'clip'].includes(p) && !/^(#|key:)/.test(p) && !inDemo.some((q) => q.steamId === p))
  const used = main.map((row) => lookOfRow(rules, row).how)
  const hasColor = rules.some((r) => r.color), hasHole = used.includes('cover')
  const save = async (rule: Rule) => {
    const done = await setRules(edited!.position === undefined ? [rule, ...rules] : rules.map((r, i) => (i === edited!.position ? rule : r)))
    if (done) setEdited(undefined)
    return done
  }
  return (
    <>
      {withPlayers && (
        <>
          <label className="field">
            <span>Which players</span>
            <select value={who === 'some' ? chosen[0] : who} onChange={(e) => setRules(e.target.value === 'all' ? showEverybody(rules) : showOnly(rules, e.target.value))}>
              <option value="all">Everybody</option>
              {who === 'mixed' && <option value="mixed">By rules</option>}
              {who === 'some' && chosen[0] !== special[0] && !inDemo.some((p) => p.steamId === chosen[0]) && <option value={chosen[0]}>{capital(nameOf(chosen[0]))}</option>}
              {people()}
            </select>
          </label>
          {chosen.slice(1).map((p) => <div key={p} className="row"><span className="grow">and {nameOf(p)}</span><button type="button" className="link" onClick={() => setRules(showNoLonger(rules, p))}>Remove</button></div>)}
          {who === 'some' && (
            <label className="field"><span className="sr-only">Add another player</span>
              <select value="" onChange={(e) => setRules(showAlso(rules, e.target.value))}><option value="">Add another player</option>{people(chosen)}</select>
            </label>
          )}
          {unknown.length > 0 && <p className="warning" role="status">{unknown.length === chosen.length ? 'This file stays empty with this demo. Choose a player of this demo.' : 'One of these players is not in this demo.'}</p>}
          {chosen.includes('watched') && <p className={free ? 'warning' : 'note'} role="status">With the free camera nobody is watched, and this file is empty. For a camera path, choose the player by name.</p>}
          {who === 'some' && !shape && chosen.map((p) => (
            <LookChoice key={p} label={p === 'watched' || p === 'clip' ? 'This player' : nameOf(p)} look={lookFor(rules, { player: p })} choices={['usual', 'color', 'tint', 'opacity']}
              onChange={(h, value) => setRules(setRule(rules, { player: p }, h === 'usual' ? undefined : { [h]: value ?? (h === 'color' ? '#ff8000' : h === 'tint' ? '#808080' : '0.5') }))} />
          ))}
        </>
      )}
      {main.length > 0 && who !== 'some' && (
        <fieldset className="main-parts">
          <legend>What it shows</legend>
          {main.map((row) => {
            const count = exceptionsOf(rules, row)
            return <LookChoice key={row.label} label={row.label} small={count ? (count === 1 ? '1 exception' : `${count} exceptions`) : undefined} look={lookOfRow(rules, row)} choices={choicesFor(row)} onChange={(h, value, teams) => setRules(setRow(rules, row, h, value, teams))} />
          })}
        </fieldset>
      )}
      {hasHole && who !== 'some' && <p className="note">A hole still covers what is behind it. Hidden shows what is behind.</p>}
      {hasColor && usual.bloom && (layer.bloom ?? usual.bloom) === 'on' && (
        <p className="note">The game still changes these colors a little. <button type="button" className="link" onClick={() => onChange({ bloom: 'off' })}>Make them exact</button></p>
      )}
      {tooMany && <p className="warning" role="status">A layer can have {mostRules} rules. Delete some first.</p>}
      {onPick && (
        <div className="pick">
          <button type="button" className="small" aria-pressed={!!picking} onClick={() => onPick(!picking)}>{picking ? 'Stop picking' : 'Pick something in the game'}</button>
          {picking && <p className="note" role="status">Click it in the game’s window. Esc stops.</p>}
          {hits && !picking && <Hits hits={hits} shape={shape} rules={rules} onRules={setRules} onEdit={(start) => setEdited({ start })} />}
        </div>
      )}
      <details className="more">
        <summary>All rules{rules.length > 0 && ` (${rules.length})`}</summary>
        <p className="note">{rules.length ? 'The first rule that fits is used, so exceptions belong at the top.' : 'No rules yet. Each choice above becomes one, and you can write your own.'}</p>
        <ol className="rows" ref={list}>
          {linesOf(rules).map(({ from, count, label }, line, all) => {
            const rule = rules[from], [what, looks] = describe(rule, nameOf)
            const move = (by: -1 | 1) => { setRules(moveLine(rules, line, by)); setFocus({ line: line + by, by }) }
            return (
              <li key={line}>
                <span>{line + 1}. {label ?? what}: {(rule.color ?? rule.tint) && <i className="dot" style={{ background: rule.color ?? rule.tint }} />} {looks}</span>
                <span className="links">
                  {!label && <button type="button" className="link" onClick={() => setEdited({ position: from, start: rule })}>Edit</button>}
                  <button type="button" className="link" data-move={-1} disabled={!line} onClick={() => move(-1)}>Up</button>
                  <button type="button" className="link" data-move={1} disabled={line === all.length - 1} onClick={() => move(1)}>Down</button>
                  <button type="button" className="link" onClick={() => setRules(rules.filter((_, i) => i < from || i >= from + count))}>Delete</button>
                </span>
              </li>
            )
          })}
        </ol>
        <p className="links">
          <button type="button" className="link" disabled={rules.length >= mostRules} onClick={() => setEdited({ start: {} })}>New rule</button>
          <button type="button" className="link" disabled={!rules.length} onClick={() => setRules([])}>Delete all</button>
        </p>
      </details>
      {usual.bloom && <PictureSettings layer={layer} usual={usual} live={live} onChange={onChange} />}
      {edited && <RuleEditor {...edited} shape={shape} players={inDemo} special={special} nameOf={nameOf} onClose={() => setEdited(undefined)} onSave={save} />}
    </>
  )
}

function Hits({ hits, shape, rules, onRules, onEdit }: { hits: Hit[]; shape: boolean; rules: Rule[]; onRules: (rules: Rule[]) => void; onEdit: (rule: Rule) => void }) {
  if (!hits.length) return <p className="note">There is nothing at this place in this layer.</p>
  const all = hits.flatMap((hit): { title: string; about: string; target: Rule; hit: Hit }[] => {
    if (!hit.player) return [{ title: nameOfPart(hit.part), about: `Everything with ${hit.material}`, target: { part: hit.part, material: hit.material }, hit }]
    const whole = { title: hit.name ?? 'Player', about: 'The whole player', target: { player: hit.player }, hit }
    return hit.part === 'players' ? [whole] : [whole, { title: nameOfPart(hit.part), about: `Only of ${hit.name ?? 'this player'}`, target: { part: hit.part, player: hit.player }, hit }]
  })
  const targets = all.filter((a, i) => all.findIndex((b) => JSON.stringify(b.target) === JSON.stringify(a.target)) === i)
  return (
    <ul className="rows hits">
      {targets.map(({ title, about, target, hit }) => {
        const now = lookFor(rules, target)
        return (
          <li key={JSON.stringify(target)}>
            <span title={`${hit.material}\n${hit.group}, ${hit.shader}${hit.model ? `\n${hit.model}` : ''}`}><b>{title}</b> <small>{about}</small></span>
            <span className="links">
              {now.how === 'usual' ? (
                <>
                  <button type="button" className="link" onClick={() => onRules(setRule(rules, target, { look: 'hide' }))}>Hide</button>
                  {!shape && <button type="button" className="link" onClick={() => onRules(setRule(rules, target, { color: '#ff8000' }))}>Color</button>}
                </>
              ) : (
                <>
                  <span>{describe(ruleFor(rules, target)!, String)[1]}</span>
                  {(now.how === 'color' || now.how === 'tint') && <Swatch label={`Color of ${title}`} value={now.value!} onChange={(color) => onRules(setRule(rules, target, { [now.how]: color }))} />}
                  <button type="button" className="link" onClick={() => onRules(setRule(rules, target))}>As usual again</button>
                </>
              )}
              {!ruleFor(rules, target) && <button type="button" className="link" onClick={() => onEdit(target)}>More</button>}
            </span>
          </li>
        )
      })}
    </ul>
  )
}

const distances = ['blurred-until', 'sharp-from', 'sharp-to', 'blurred-from'] as const
function PictureSettings({ layer, usual, live, onChange }: { layer: Layer; usual: Layer; live: boolean; onChange: (part: Partial<Layer>) => void }) {
  const now = { ...usual, ...layer }
  const changed = (['bloom', 'blur', 'smoke-veil', 'hidden-parts', 'variables'] as const).filter((k) => layer[k] !== undefined).length
  const near = +now['sharp-from']! > 0
  const set = (key: (typeof distances)[number], value: number) =>
    onChange(Object.fromEntries(distances.map((k, i) => [k, String(k === key ? value : i < distances.indexOf(key) ? Math.min(+now[k]!, value) : Math.max(+now[k]!, value))])))
  const units = (key: (typeof distances)[number], label: string, max: number, step = 20) => <Slider label={label} value={+now[key]!} min={0} max={Math.max(max, +now[key]!)} step={step} unit="units" live={live} onChange={(v) => set(key, v)} />
  return (
    <details className="more">
      <summary>Picture{changed > 0 && ` (${changed})`}</summary>
      <Check label="Glow and color correction, off for exact colors" value={now.bloom === 'on'} onChange={(on) => onChange({ bloom: on ? 'on' : 'off' })} />
      <Check label="Blur what is far away" value={now.blur === 'on'} onChange={(on) => onChange({ blur: on ? 'on' : 'off' })} />
      {now.blur === 'on' && (
        <>
          {units('sharp-to', 'Sharp until', 3000)}
          {units('blurred-from', 'Most blurred from', 6000)}
          <Slider label="Strength" value={+now['blur-size']!} min={0} max={10} step={0.5} unit="" live={live} onChange={(v) => onChange({ 'blur-size': String(v) })} />
          <Check label="Blur what is very near too" value={near} onChange={(on) => (on ? set('sharp-from', 60) : onChange({ 'blurred-until': undefined, 'sharp-from': undefined }))} />
          {near && <>{units('blurred-until', 'Most blurred until', 500, 5)}{units('sharp-from', 'Sharp from', 500, 5)}</>}
          <p className="note">A player is 72 units tall.</p>
        </>
      )}
      <Slider label="Gray veil inside smoke" value={+now['smoke-veil']! * 100} min={0} max={100} step={5} unit="%" live={live} onChange={(v) => onChange({ 'smoke-veil': String(v / 100) })} />
      <Check label="Also draw the map behind walls" value={now['hidden-parts'] === 'on'} onChange={(on) => onChange({ 'hidden-parts': on ? 'on' : 'off' })} />
      <Variables value={now.variables!} note="Numbers of the game, only for this layer. For example, r_drawdecals 0 takes away bullet holes." onChange={(variables) => onChange({ variables })} />
    </details>
  )
}

function RuleEditor({ position, start, shape, players, special, nameOf, onSave, onClose }: { position?: number; start: Rule; shape: boolean; players: Player[]; special: [string, string]; nameOf: (player: string) => string; onSave: (rule: Rule) => Promise<boolean>; onClose: () => void }) {
  const [rule, setNow] = useState(start)
  const [refused, setRefused] = useState(false)
  const set = (name: keyof Rule, value?: string) => setNow(({ [name]: _, ...rest }) => (value ? { ...rest, [name]: value } : rest))
  const select = (name: keyof Rule, label: string, none: string, options: ReactNode) => (
    <label className="field"><span>{label}</span><select value={rule[name] ?? ''} onChange={(e) => set(name, e.target.value)}><option value="">{none}</option>{options}</select></label>
  )
  const options = (all: [string, string][]) => all.map(([v, text]) => <option key={v} value={v}>{text}</option>)
  const field = (name: keyof Rule, label: string, placeholder: string, never: RegExp, disabled = false) => (
    <label className="field"><span>{label}</span><input disabled={disabled} maxLength={200} placeholder={placeholder} spellCheck={false} autoCorrect="off" autoCapitalize="off" value={disabled ? '' : (rule[name] ?? '')} onChange={(e) => set(name, e.target.value.replace(never, ''))} /></label>
  )
  const isGone = rule.look === 'hide' || rule.look === 'cover', noSwap = ['ropes', 'sprites', 'particles'].includes(rule.part ?? '')
  const paint = rule.color ? 'color' : rule.tint ? 'tint' : ''
  const isStranger = rule.player && ![special[0], ...players.map((p) => p.steamId)].includes(rule.player)
  const { swap, ...plain } = rule
  const ready: Rule = isGone ? { ...targetOf(rule), look: rule.look } : noSwap ? plain : rule
  const save = async () => setRefused(!(await onSave(Object.keys(lookOf(ready)).length ? ready : { ...ready, look: 'show' })))
  const group = (title: string, fields: ReactNode) => <fieldset className="fields"><legend>{title}</legend>{fields}</fieldset>
  return (
    <Window label="Rule for a layer" onClose={onClose}>
      <form className="scroll" onSubmit={(e) => { e.preventDefault(); save() }}>
        <h2>{position === undefined ? 'New rule' : 'Change the rule'}</h2>
        {group('What it is for', <>
          {select('part', 'Part of the picture', 'Everything', <>{options(Object.entries(partNames))}<optgroup label="Rare">{options(Object.entries(rareParts))}</optgroup></>)}
          {select('player', 'Player', 'Anybody', <>{isStranger && <option value={rule.player}>{nameOf(rule.player!)}</option>}{options([special, ...players.map((p): [string, string] => [p.steamId!, p.name])])}</>)}
          {select('team', 'Team', 'Both', options([['t', 'Terrorists'], ['ct', 'Counter-terrorists']]))}
        </>)}
        <details className="more" open={['material', 'model', 'group', 'shader'].some((k) => start[k as keyof Rule]) || undefined}>
          <summary>Exact names in the game, advanced</summary>
          <p className="note">Pick something in the game to get these names. * stands for any text.</p>
          <div className="fields">
            {field('material', 'Material', 'Any', /["[\]|]/g)}{field('model', 'Model', 'Any', /["[\]|]/g)}{field('group', 'Group of materials', 'Any', /["[\]|]/g)}{field('shader', 'Shader', 'Any', /["[\]|]/g)}
            {!shape && !isGone && field('swap', 'Draw with another material', noSwap ? 'Not for this part' : 'As it is', /["[\]|* ]/g, noSwap)}
          </div>
        </details>
        {group('How it is drawn', <>
          {select('look', 'Show it', 'Yes', options([['hide', 'No, show what is behind'], ['cover', 'No, leave a hole']]))}
          {!shape && !isGone && (
            <>
              <label className="field"><span>Color</span>
                <select value={paint} onChange={(e) => setNow(({ color, tint, ...rest }) => (e.target.value ? { ...rest, [e.target.value]: color ?? tint ?? '#ff8000' } : rest))}><option value="">As usual</option><option value="color">One color</option><option value="tint">Tinted</option></select>
              </label>
              {paint && <div className="field"><span>{paint === 'color' ? 'Which color' : 'Which tint'}</span><Swatch label="Color" value={rule[paint]!} onChange={(c) => set(paint, c)} /></div>}
              <Slider label="Solid" value={+(rule.opacity ?? 1) * 100} min={0} max={100} step={5} unit="%" live onChange={(v) => set('opacity', v < 100 ? String(v / 100) : undefined)} />
            </>
          )}
        </>)}
        {refused && <p className="warning" role="alert">The rule was not taken. Nothing has changed.</p>}
        <div className="pair">
          <GlassButton size="md" type="button" onClick={onClose}>Cancel</GlassButton>
          <GlassButton size="md" type="submit" material="tinted" className="main-action" disabled={!Object.keys(rule).length}>Save rule</GlassButton>
        </div>
      </form>
    </Window>
  )
}
