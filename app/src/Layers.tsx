// The section Layers, in Studio and in the settings for clips.
import { invoke } from '@tauri-apps/api/core'
import { useEffect, useRef, useState, type KeyboardEvent, type ReactNode } from 'react'
import type { Player } from './backend'
import { Looks, type Hit } from './Looks'
import { Check, Choice, Icon, Slider, TextField } from './parts'
import { targetOf, type Rule } from './rules'

export type { Rule }
/** As in a job file: what is missing is as usual. */
export type Layer = { kind: string; name?: string; rules?: Rule[] } & Partial<Record<Setting, string>>
type Setting = 'record' | 'hud' | 'weapon' | 'background' | 'alpha' | 'near' | 'far' | 'curve' | 'as' | 'bloom' | 'blur' | 'sharp-from' | 'sharp-to' | 'blurred-until' | 'blurred-from' | 'blur-size' | 'smoke-veil' | 'hidden-parts' | 'variables'

const names: Record<string, [string, string]> = {
  clean: ['No HUD', 'The usual picture without the HUD'],
  world: ['Map', 'Without players and weapons'],
  players: ['Players', 'Cut out, the rest is transparent'],
  hud: ['HUD', 'Cut out, the rest is transparent'],
  mask: ['Mask', 'Players white, the rest black'],
  depth: ['Distance', 'Near is dark, far is bright'],
  'world-depth': ['Distance, map only', 'The same without players'],
  'players-depth': ['Distance, players only', 'Everything else is white'],
}
const most = 8
const nameOf = (layer: Layer) => layer.name ?? layer.kind
export const labelOf = (layer: Layer) => layer.name ?? names[layer.kind]?.[0] ?? layer.kind
export const layersText = (count: number) => `${count} ${count === 1 ? 'layer' : 'layers'}`

const asked = invoke<Layer[]>('layer_kinds')
function useKinds() {
  const [kinds, setKinds] = useState<Layer[]>([])
  useEffect(() => void asked.then(setKinds), [])
  return kinds
}

export type Picking = { layer: string; on: boolean; hits?: Hit[] }

export function Layers({ layers: taken, drawings, shown, players, watched, free, picking, onPick, onChange, onShow }: {
  players: Player[]
  watched?: Player
  free?: boolean
  picking?: Picking
  onPick?: (layer: string, on: boolean) => void
  layers: Layer[]
  /** How many times the game draws each picture. */
  drawings: number
  shown?: string
  /** Whether the change was taken. */
  onChange: (layers: Layer[]) => Promise<boolean>
  /** Only where a game runs. */
  onShow?: (name: string) => void
}) {
  const kinds = useKinds()
  // Each change begins with the list before it, also while the game has not taken that one yet.
  const [ahead, setAhead] = useState<Layer[]>()
  const newest = useRef(ahead)
  const send = async (next: Layer[]) => {
    setAhead((newest.current = next))
    const done = await onChange(next)
    if (newest.current === next) setAhead((newest.current = undefined))
    return done
  }
  const layers = ahead ?? taken
  // While a layer gets another name, both are here, because the new one can be refused.
  const [open, setOpen] = useState<string[]>([])
  const full = layers.length >= most
  const files = layers.filter((l) => l.record !== 'off').length
  const removed = useRef<Record<string, Layer>>({})
  const past = useRef<{ layers: Layer[]; what: string; at: number }[]>([])
  /** what: changes of the same thing in a row, such as those of a slider, are undone together. */
  const tell = (next: Layer[], what = '') => {
    const last = past.current.at(-1), now = performance.now()
    const step = { layers, what, at: now }
    if (what && last?.what === what && now - last.at < 1000) last.at = now
    else past.current = [...past.current.slice(-49), step]
    return send(next).then((done) => {
      if (!done) past.current = past.current.filter((s) => s !== step)
      return done
    })
  }
  const undo = () => {
    const last = past.current.pop()
    if (last) send(last.layers)
  }
  const add = ({ kind }: Layer, again?: Layer) => {
    let name = again ? nameOf(again) : (removed.current[kind]?.name ?? kind)
    for (let n = 2, first = name.replace(/ \d+$/, ''); layers.some((l) => nameOf(l) === name); n++) name = `${first} ${n}`
    const { kind: _, ...rest } = again ?? removed.current[kind] ?? { kind }
    tell([...layers, name === kind ? { ...rest, kind } : { ...rest, kind, name }])
    if (again) setOpen([name])
  }
  const change = (layer: Layer, usual: Layer, part: Partial<Layer>) => {
    const next = Object.entries({ ...layer, ...part }).filter(([name, value]) => name === 'kind' || (value !== undefined && value !== usual[name as Setting] && !(name === 'name' && value === layer.kind)))
    const changed = Object.fromEntries(next) as Layer
    setOpen([nameOf(layer), nameOf(changed)])
    return tell(layers.map((l) => (l === layer ? changed : l)), JSON.stringify([nameOf(layer), Object.keys(part), part.rules?.map(targetOf)]))
  }
  const remove = (layer: Layer) => {
    if (shown === nameOf(layer)) onShow?.('none')
    removed.current[layer.kind] = layer
    tell(layers.filter((l) => l !== layer))
    setOpen([])
  }
  const move = (layer: Layer, by: number) => {
    const others = layers.filter((l) => l !== layer)
    others.splice(layers.indexOf(layer) + by, 0, layer)
    tell(others)
  }
  const row = (usual: Layer, layer?: Layer) => {
    const [title, text] = names[usual.kind] ?? [usual.kind, '']
    const name = layer ? nameOf(layer) : usual.kind, label = layer ? labelOf(layer) : title, isShown = !!layer && shown === name
    const about = layer?.record === 'off' ? 'Only to look at, not recorded' : layer?.name ? title : text
    return (
      <li key={name}>
        <div className="layer">
          <label className="check">
            <input type="checkbox" checked={!!layer} disabled={!layer && full} onChange={() => (layer ? remove(layer) : add(usual))} />
            <span><b>{label}</b><small>{about}</small></span>
          </label>
          {layer && onShow && (
            <button type="button" className="round" aria-pressed={isShown} aria-label={`Show ${label} in the game`} title={isShown ? 'Show the usual picture again' : 'Show in the game’s window'} onClick={() => onShow(isShown ? 'none' : name)}>
              <Icon name="eye" />
            </button>
          )}
          {layer && <button type="button" className="round" aria-label={`Settings of ${label}`} title="Settings" onClick={() => setOpen([name])}><Icon name="settings" /></button>}
        </div>
      </li>
    )
  }
  const settings = (layer: Layer, usual: Layer) => {
    const name = nameOf(layer), isShown = shown === name
    return (
      <div className="layer-view" onKeyDown={onKeyDown}>
        <div className="layer">
          <button type="button" className="round" autoFocus aria-label="Back to all settings" title="Back" onClick={() => setOpen([])}><Icon name="back" /></button>
          <h2 className="grow">{labelOf(layer)}{layer.name && <small>{names[layer.kind]?.[0]}</small>}</h2>
          {undoButton}
          {onShow && <button type="button" className="round" aria-pressed={isShown} aria-label={`Show ${labelOf(layer)} in the game`} title={isShown ? 'Show the usual picture again' : 'Show in the game’s window'} onClick={() => onShow(isShown ? 'none' : name)}><Icon name="eye" /></button>}
        </div>
        {onShow && !isShown && <p className="note">The game’s window does not show this layer. <button type="button" className="link" onClick={() => onShow(name)}>Show it</button></p>}
        <LayerSettings layer={layer} usual={usual} live={!!onShow} full={full} onChange={(part) => change(layer, usual, part)} onAdd={() => add(usual, layer)}
          looks={layer.kind === 'hud' ? null : (
            <Looks layer={layer} usual={usual} players={players} watched={watched} free={free} onChange={(part) => change(layer, usual, part)}
              hits={picking?.layer === name ? picking.hits : undefined} picking={picking?.on && picking.layer === name} onPick={onPick && ((on) => { if (on && !isShown) onShow?.(name); onPick(name, on) })} />
          )}
          place={layers.indexOf(layer)} count={layers.length} onMove={onShow && ((by) => move(layer, by))} />
      </div>
    )
  }
  const one = layers.find((l) => nameOf(l) === shown)
  const onKeyDown = (e: KeyboardEvent) => {
    if (!e.metaKey || e.key !== 'z' || e.shiftKey || (e.target as HTMLElement).matches('input:not([type=range], [type=radio], [type=checkbox], [type=color])')) return
    e.preventDefault()
    e.stopPropagation()
    undo()
  }
  const undoButton = <button type="button" className="round" aria-label="Undo the last change of the layers" title="Undo (⌘Z)" disabled={!past.current.length} onClick={undo}><Icon name="undo" /></button>
  const opened = layers.find((l) => open.includes(nameOf(l))), openedUsual = opened && kinds.find((k) => k.kind === opened.kind)
  if (opened && openedUsual) return settings(opened, openedUsual)
  return (
    <div className="all-layers" onKeyDown={onKeyDown}>
      {layers.length > 0 && onShow && (
        <Choice label="The game’s window shows" value={shown === 'all' ? 'all' : one ? 'one' : 'none'} onChange={(choice) => choice !== 'one' && onShow(choice)}
          options={[['none', 'Usual picture'], ['all', 'All layers'], ...(one ? [['one', 'One layer'] as ['one', string]] : [])]} />
      )}
      <ul className="layers">
        {kinds.flatMap((usual) => {
          const own = layers.filter((l) => l.kind === usual.kind)
          return own.length ? own.map((l) => row(usual, l)) : [row(usual)]
        })}
      </ul>
      <p className="note" aria-live="polite">
        {layers.length
          ? `${files === 1 ? '1 more file' : `${files} more files`} next to the video. ${drawings > 1 ? `The game draws each picture ${drawings} times, so recording takes longer.` : 'Recording takes hardly longer.'}`
          : 'Get parts of the picture as files of their own, for example to put a name behind a player.'}
      </p>
      {past.current.length > 0 && <p className="links"><button type="button" className="link" onClick={undo}>Undo the last change of the layers</button></p>}
    </div>
  )
}

function LayerSettings({ layer, usual, live, full, looks, place, count, onChange, onAdd, onMove }: {
  looks: ReactNode
  layer: Layer
  /** All settings that this kind has, as they usually are. */
  usual: Layer
  /** The game shows each change at once. */
  live: boolean
  full: boolean
  place: number
  count: number
  onChange: (part: Partial<Layer>) => void
  onAdd: () => void
  onMove?: (by: number) => void
}) {
  const now = { ...usual, ...layer }
  const near = Number(now.near), far = Number(now.far)
  const toggle = (setting: Setting, label: string, on: string, off: string) =>
    now[setting] && <Check label={label} value={now[setting] === on} onChange={(yes) => onChange({ [setting]: yes ? on : off })} />
  return (
    <div className="layer-settings">
      {toggle('hud', 'With the HUD', 'on', 'off')}
      {toggle('weapon', 'With the weapon in the hands', 'on', 'off')}
      {looks}
      {now.background && (
        <>
          <Choice label="Background" value={now.background} onChange={(background) => onChange({ background })} options={[['clear', 'None'], ['green', 'Green'], ['black', 'Black'], ['white', 'White']]} />
          {now.background === 'clear' && toggle('alpha', 'For programs that show dark edges', 'premultiplied', 'straight')}
        </>
      )}
      {now.as && (
        <>
          <Choice label="File" value={now.as} onChange={(as) => onChange({ as })} options={[['video', 'Video'], ['exr', 'EXR pictures']]} />
          {now.as === 'exr' && <p className="note">A folder with a picture for each frame. Each pixel is the exact distance, for programs such as Blender or After Effects.</p>}
          {(now.as === 'video' || live) && (
            <>
              <Slider label="Black at" value={near} min={1} max={Math.max(1000, near)} step={1} unit="units" live={live} onChange={(value) => onChange({ near: String(Math.min(value, far - 1)) })} />
              <Slider label="White at" value={far} min={50} max={Math.max(10000, far)} step={50} unit="units" live={live} onChange={(value) => onChange({ far: String(Math.max(value, near + 1)) })} />
              <Choice label="Shades" value={now.curve!} onChange={(curve) => onChange({ curve })} options={[['linear', 'Even'], ['log', 'More near'], ['inverse', 'Most near']]} />
              <p className="note">A player is 72 units tall.{now.as === 'exr' && ' This changes only what the window shows.'}</p>
            </>
          )}
        </>
      )}
      <TextField label="Name in the file" value={nameOf(layer)} placeholder={layer.kind} onChange={(name) => onChange({ name: name.trim() || undefined })} />
      {live && toggle('record', 'Record this layer', 'on', 'off')}
      {onMove && count > 1 && (
        <div className="row">
          <span className="note">Place {place + 1} of {count} in All layers</span>
          <button type="button" className="link" disabled={!place} onClick={() => onMove(-1)}>Earlier</button>
          <button type="button" className="link" disabled={place === count - 1} onClick={() => onMove(1)}>Later</button>
        </div>
      )}
      <button type="button" className="link" disabled={full} onClick={onAdd}>Copy this layer</button>
    </div>
  )
}
