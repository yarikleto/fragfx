// The section Layers, in Studio and in the settings for clips.
import { invoke } from '@tauri-apps/api/core'
import { useEffect, useState } from 'react'
import { Check, Choice, Icon, Slider, TextField } from './parts'

/** As in a job file: what is missing is as usual. */
export type Layer = { kind: string; name?: string } & Partial<Record<Setting, string>>
type Setting = 'record' | 'hud' | 'weapon' | 'background' | 'alpha' | 'near' | 'far' | 'curve' | 'as'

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

export function Layers({ layers, drawings, shown, onChange, onShow }: {
  layers: Layer[]
  /** How many times the game draws each picture. */
  drawings: number
  shown?: string
  onChange: (layers: Layer[]) => void
  /** Only where a game runs. */
  onShow?: (name: string) => void
}) {
  const kinds = useKinds()
  // While a layer gets another name, both are here, because the new one can be refused.
  const [open, setOpen] = useState<string[]>([])
  const full = layers.length >= most
  const files = layers.filter((l) => l.record !== 'off').length
  const add = ({ kind }: Layer, again: boolean) => {
    let name = kind
    for (let n = 2; again && layers.some((l) => nameOf(l) === name); n++) name = `${kind} ${n}`
    onChange([...layers, name === kind ? { kind } : { kind, name }])
    if (again) setOpen([name])
  }
  const change = (layer: Layer, usual: Layer, part: Partial<Layer>) => {
    const next = Object.entries({ ...layer, ...part }).filter(([name, value]) => name === 'kind' || (value !== undefined && value !== usual[name as Setting] && !(name === 'name' && value === layer.kind)))
    const changed = Object.fromEntries(next) as Layer
    onChange(layers.map((l) => (l === layer ? changed : l)))
    setOpen([nameOf(layer), nameOf(changed)])
  }
  const remove = (layer: Layer) => {
    if (shown === nameOf(layer)) onShow?.('none')
    onChange(layers.filter((l) => l !== layer))
  }
  const move = (layer: Layer, by: number) => {
    const others = layers.filter((l) => l !== layer)
    others.splice(layers.indexOf(layer) + by, 0, layer)
    onChange(others)
  }
  const row = (usual: Layer, layer?: Layer) => {
    const [title, text] = names[usual.kind] ?? [usual.kind, '']
    const name = layer ? nameOf(layer) : usual.kind, label = layer ? labelOf(layer) : title, isShown = !!layer && shown === name
    const about = layer?.record === 'off' ? 'Only to look at, not recorded' : layer?.name ? title : text
    return (
      <li key={name}>
        <div className="layer">
          <label className="check">
            <input type="checkbox" checked={!!layer} disabled={!layer && full} onChange={() => (layer ? remove(layer) : add(usual, false))} />
            <span><b>{label}</b><small>{about}</small></span>
          </label>
          {layer && onShow && (
            <button type="button" className="round" aria-pressed={isShown} aria-label={`Show ${label} in the game`} title={isShown ? 'Show the usual picture again' : 'Show in the game’s window'} onClick={() => onShow(isShown ? 'none' : name)}>
              <Icon name="eye" />
            </button>
          )}
          {layer && <button type="button" className="round" aria-expanded={open.includes(name)} aria-label={`Settings of ${label}`} title="Settings" onClick={() => setOpen(open.includes(name) ? [] : [name])}><Icon name="settings" /></button>}
        </div>
        {layer && open.includes(name) && (
          <LayerSettings layer={layer} usual={usual} live={!!onShow} full={full} onChange={(part) => change(layer, usual, part)} onAdd={() => add(usual, true)}
            place={layers.indexOf(layer)} count={layers.length} onMove={onShow && ((by) => move(layer, by))} />
        )}
      </li>
    )
  }
  const one = layers.find((l) => nameOf(l) === shown)
  return (
    <>
      {layers.length > 0 && onShow && (
        <Choice label="The game’s window shows" value={shown === 'all' ? 'all' : one ? 'one' : 'none'} onChange={(choice) => choice !== 'one' && onShow(choice)}
          options={[['none', 'Usual picture'], ['all', 'All layers'], ...(one ? [['one', labelOf(one)] as ['one', string]] : [])]} />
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
    </>
  )
}

function LayerSettings({ layer, usual, live, full, place, count, onChange, onAdd, onMove }: {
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
      <button type="button" className="link" disabled={full} onClick={onAdd}>Add another one with other settings</button>
    </div>
  )
}
