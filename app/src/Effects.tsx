import { invoke } from '@tauri-apps/api/core'
import { useEffect, useState } from 'react'
import { backend } from './backend'
import type { Layer } from './Layers'
import { Check, Icon, Slider } from './parts'
import { studio, useStudio } from './studio-state'

export type EffectSetting = {
  name: string; label: string; help: string; category: string; type: 'switch' | 'whole' | 'fraction'
  value: number[]; usual: number[]; limits: [number, number] | null; step: number; choices: string[]; color: boolean
}
export type LayerEffects = {
  layer: string
  problem: string | null
  effects: { id: string; name: string; label: string; file: string; on: boolean; problem: string | null }[]
  files: { name: string; settings: EffectSetting[] }[]
}

const noFolders: string[] = []
const fileName = (path: string) => path.split('/').pop()!
const sentence = (text: string) => text[0].toUpperCase() + text.slice(1) + (text.endsWith('.') ? '' : '.')
export const targetOfChange = (change: string) => change.slice(0, change.lastIndexOf(' '))
const valueOfChange = (change: string) => change.slice(change.lastIndexOf(' ') + 1)
const hexOf = (value: number[]) => '#' + value.slice(0, 3).map((part) => Math.round(Math.min(1, Math.max(0, part)) * 255).toString(16).padStart(2, '0')).join('')
const partsOf = (hex: string) => [1, 3, 5].map((at) => +(parseInt(hex.slice(at, at + 2), 16) / 255).toFixed(4))

function stepOf({ step, type, limits }: EffectSetting) {
  if (type === 'whole') return Math.max(1, Math.round(step))
  if (step > 0) return step
  return limits ? 10 ** Math.floor(Math.log10((limits[1] - limits[0]) / 50)) : 0.01
}
const digitsOf = (step: number) => Math.min(4, Math.max(0, Math.ceil(-Math.log10(step) - 1e-6)))

function NumberField({ label, value, step, onChange }: { label: string; value: number; step: number; onChange: (value: number) => void }) {
  const [text, setText] = useState(String(value))
  useEffect(() => setText(String(value)), [value])
  const save = () => {
    const number = +text
    if (text.trim() === '' || !Number.isFinite(number)) return setText(String(value))
    if (number !== value) onChange(step === 1 ? Math.round(number) : number)
  }
  return (
    <label className="main-part">
      <span>{label}</span>
      <input className="number" inputMode="decimal" value={text} onChange={(e) => setText(e.target.value)} onBlur={save} onKeyDown={(e) => e.key === 'Enter' && save()} />
    </label>
  )
}

function Setting({ setting, value, onChange }: { setting: EffectSetting; value: number[]; onChange: (value: number[]) => void }) {
  const label = setting.label || setting.name
  const put = (at: number, part: number) => onChange(value.map((old, i) => (i === at ? part : old)))
  if (setting.type === 'switch') return value.map((on, i) => <Check key={i} label={value.length > 1 ? `${label}, ${i + 1}` : label} value={!!on} onChange={(yes) => put(i, +yes)} />)
  if (setting.choices.length > 0 && value.length === 1) {
    return (
      <label className="main-part">
        <span>{label}</span>
        <select value={value[0]} onChange={(e) => onChange([+e.target.value])}>
          {setting.choices.map((choice, i) => <option key={i} value={i}>{choice}</option>)}
        </select>
      </label>
    )
  }
  const isColor = setting.color && value.length >= 3
  const step = stepOf(setting)
  const numbers = value.map((part, i) => {
    if (isColor && i < 3) return null
    const name = isColor ? `${label}, strength` : value.length > 1 ? `${label}, ${i + 1}` : label
    if (!setting.limits) return <NumberField key={i} label={name} value={part} step={step} onChange={(now) => put(i, now)} />
    const [min, max] = setting.limits
    return <Slider key={i} label={name} value={part} min={min} max={max} step={step} digits={digitsOf(step)} unit="" live onChange={(now) => put(i, now)} />
  })
  if (!isColor) return numbers
  return (
    <>
      <label className="main-part">
        <span>{label}</span>
        <input type="color" className="swatch" value={hexOf(value)} onChange={(e) => onChange([...partsOf(e.target.value), ...value.slice(3)])} />
      </label>
      {numbers}
    </>
  )
}

function EffectList({ seen, changes, onChange }: { seen: LayerEffects; changes: string[]; onChange: (changes: string[]) => void }) {
  const [open, setOpen] = useState('')
  const changeOf = (target: string) => changes.find((change) => targetOfChange(change) === target)
  const put = (target: string, value: string) => onChange(changeOf(target) ? changes.map((change) => (targetOfChange(change) === target ? `${target} ${value}` : change)) : [...changes, `${target} ${value}`])
  const settingsOf = (file: string, settings: EffectSetting[]) => settings.map((setting, i) => {
    const target = `${file} ${setting.name}`, change = changeOf(target)
    const value = change ? valueOfChange(change).split(',').map(Number) : setting.value
    return (
      <div key={setting.name} className="effect-setting" title={setting.help || undefined}>
        {setting.category && setting.category !== settings[i - 1]?.category && <h3>{setting.category}</h3>}
        <Setting setting={setting} value={value} onChange={(now) => put(target, now.join(','))} />
        {change && <button type="button" className="link" onClick={() => onChange(changes.filter((one) => one !== change))}>As in the preset</button>}
      </div>
    )
  })
  return (
    <ul className="rows effects">
      {seen.effects.map((effect) => {
        const change = changeOf(effect.id), label = effect.label || effect.name
        const isOn = change ? valueOfChange(change) === 'on' : effect.on
        const settings = (isOn && seen.files.find((file) => file.name === effect.file)?.settings) || []
        const isOpen = open === effect.id && settings.length > 0
        return (
          <li key={effect.id}>
            <div className="row">
              <span className="grow">{label} <small>{effect.file}</small></span>
              {settings.length > 0 && <button type="button" className="round" aria-label={`Settings of ${label}`} title="Settings" aria-expanded={isOpen} onClick={() => setOpen(isOpen ? '' : effect.id)}><Icon name="settings" /></button>}
              <input type="checkbox" role="switch" aria-label={label} checked={isOn} onChange={(e) => put(effect.id, e.target.checked ? 'on' : 'off')} />
            </div>
            {isOn && effect.problem && <p className="warning" role="status">Left out: {effect.problem}</p>}
            {isOpen && settingsOf(effect.file, settings)}
          </li>
        )
      })}
      {!seen.effects.length && <li>This preset has no effects.</li>}
    </ul>
  )
}

function Folders() {
  const folders = useStudio((s) => s.effectFolders) ?? noFolders
  return (
    <details className="more">
      <summary>Folders with effects{folders.length > 0 && ` (${folders.length})`}</summary>
      <p className="note">FragFX looks for effects next to the preset, and in these folders.</p>
      {folders.length > 0 && (
        <ul className="rows">
          {folders.map((folder) => (
            <li key={folder} className="one-line">
              <span>{folder}</span>
              <button type="button" className="link" aria-label={`Remove ${folder}`} onClick={() => studio({ do: 'removeEffectFolder', folder })}>Remove</button>
            </li>
          ))}
        </ul>
      )}
      <button type="button" className="small" onClick={() => invoke('add_effect_folder')}>Add a folder</button>
    </details>
  )
}

function useProblems(layer: Layer, isAsked: boolean) {
  const folders = useStudio((s) => s.effectFolders)
  const [problems, setProblems] = useState<string[]>([])
  useEffect(() => {
    if (!isAsked) return setProblems([])
    let old = false
    invoke<string[]>('effect_problems', { layer }).then((found) => { if (!old) setProblems(found) }, () => {})
    return () => { old = true }
  }, [isAsked, layer, folders])
  return problems
}

export function Effects({ layer, live, onChange }: { layer: Layer; live: boolean; onChange: (part: Partial<Layer>) => Promise<boolean> }) {
  const name = layer.name ?? layer.kind, preset = layer.effects, changes = layer.effect_changes ?? []
  const seen = useStudio((s) => s.effects)?.find((one) => one.layer === name)
  const [startsOpen] = useState(!!preset)
  const problems = useProblems(layer, !live && !!preset)
  const choose = async () => {
    const file = await invoke<string | null>('choose_preset')
    if (file) onChange({ effects: file, effect_changes: undefined })
  }
  const setChanges = (next: string[]) => onChange({ effect_changes: next.length ? next : undefined })
  const chosen = (preset: string) => (
    <>
      <div className="row">
        <span className="grow" title={preset}>{fileName(preset)}</span>
        <button type="button" className="link" onClick={choose}>Change</button>
        <button type="button" className="link" onClick={() => onChange({ effects: undefined, effect_changes: undefined, effect_folders: undefined })}>Remove</button>
      </div>
      {live && !seen && <p className="note" role="status">Opening the preset…</p>}
      {live && seen?.problem && <p className="warning" role="status">{sentence(seen.problem)}</p>}
      {live && seen && !seen.problem && <EffectList seen={seen} changes={changes} onChange={setChanges} />}
      {problems.length > 0 && <ul className="warning" role="status">{problems.map((problem) => <li key={problem}>{sentence(problem)}</li>)}</ul>}
      {!live && <p className="note">To switch single effects off or change their settings, do it in Studio and save a new preset there.</p>}
      {changes.length > 0 && (
        <p className="links">
          {live && <button type="button" className="link" onClick={() => invoke('save_preset', { layer: name, name: `${fileName(preset).replace(/\.[^.]*$/, '')} 2.ini` })}>Save as a new preset</button>}
          <button type="button" className="link" onClick={() => setChanges([])}>All as in the preset</button>
        </p>
      )}
      <Folders />
    </>
  )
  return (
    <details className="more" open={startsOpen}>
      <summary>Effects</summary>
      {preset ? chosen(preset) : (
        <>
          <p className="note">Use a preset that you have from ReShade, a file that ends with .ini. FragFX brings no effects of its own. <button type="button" className="link" onClick={() => backend.open('effects')}>Where to get effects</button></p>
          <button type="button" className="small" onClick={choose}>Choose a preset</button>
        </>
      )}
    </details>
  )
}
