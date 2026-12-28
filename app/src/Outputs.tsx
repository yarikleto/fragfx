import { GlassButton } from '@ui/liquid-glass/glass-button'
import { invoke } from '@tauri-apps/api/core'
import { createContext, useContext, useEffect, useState } from 'react'
import { backend, type ClipSettings, type SoundChoice } from './backend'
import type { Layer } from './Layers'
import { Choice, Slider, Window } from './parts'

export type OwnFormat = { name: string; ending: string; options: string }
export type KnownFormat = OwnFormat & { builtIn: boolean; pictures: boolean; transparent: boolean }

const texts: Record<string, [string, string, string]> = {
  prores: ['Editing', 'ProRes', 'ProRes 422 HQ, .mov. Large files that cut smoothly in every editor.'],
  h264: ['Sharing', 'H.264', 'H.264, .mp4. Small files for sending and uploading.'],
  hevc: ['Small, high quality', 'HEVC', 'HEVC with 10 bit, .mp4. Smaller than H.264 at the same quality.'],
  prores4444: ['Editing, full color', 'ProRes 4444', 'ProRes 4444, .mov. Keeps every color edge. Very large files.'],
  lossless: ['Lossless', 'Lossless', 'FFV1, .mkv. Exactly what the game drew, for an archive.'],
  png: ['Pictures', 'PNG', 'A folder with one PNG for each picture, for Blender and After Effects.'],
}
const order = Object.keys(texts)
const titleOf = (name: string) => texts[name]?.[0] ?? name
const aboutOf = (format: KnownFormat) => texts[format.name]?.[2] ?? `Own format, ${format.pictures ? `a folder with .${format.ending} pictures` : `.${format.ending}`}.`
export const shortNames = (preset: string) => preset.split(',').map((name) => texts[name]?.[1] ?? name).join(', ').replace(/, ([^,]*)$/, ' and $1')
const most = 4

const Known = createContext<KnownFormat[]>([])
export const KnownFormats = Known.Provider

export function useKnownFormats(own: OwnFormat[] = []) {
  const [known, setKnown] = useState<KnownFormat[]>([])
  const words = JSON.stringify(own)
  useEffect(() => {
    let old = false
    const place = (format: KnownFormat) => (format.builtIn ? order.indexOf(format.name) : order.length)
    invoke<KnownFormat[]>('formats', { own }).then((all) => { if (!old) setKnown(all.sort((a, b) => place(a) - place(b))) })
    return () => { old = true }
  }, [words])
  return known
}

function FormatList({ label, names, usual, clear, onChange }: { label: string; names: string[]; usual?: string; clear?: boolean; onChange: (names: string[]) => void }) {
  const all = useContext(Known)
  const rows = names.length ? names : ['']
  const set = (at: number, name: string) => onChange(name ? rows.map((n, i) => (i === at ? name : n === name ? rows[at] : n)) : names.filter((_, i) => i !== at))
  const fits = (format: KnownFormat) => !clear || format.transparent
  const next = all.find((format) => fits(format) && !names.includes(format.name))
  return (
    <>
      {rows.map((name, i) => (
        <div key={i} className="field">
          <span>{i ? 'Also as' : label}</span>
          <select aria-label={i ? `Format ${i + 1}` : label} value={name} onChange={(e) => set(i, e.target.value)}>
            {!i && usual && <option value="">{usual}</option>}
            {all.map((f) => <option key={f.name} value={f.name} disabled={!fits(f)}>{titleOf(f.name)}{!fits(f) && ', has no transparency'}</option>)}
          </select>
          {i > 0 && <button type="button" className="link" onClick={() => set(i, '')}>Remove</button>}
        </div>
      ))}
      {names.length > 0 && names.length < most && next && <button type="button" className="link" onClick={() => onChange([...names, next.name])}>{names.length > 1 ? 'Add another file' : 'Add a second file'}</button>}
    </>
  )
}

export function LayerFormat({ layer, usual, onChange }: { layer: Layer; usual: Layer; onChange: (part: Partial<Layer>) => void }) {
  const clear = (layer.background ?? usual.background) === 'clear'
  const names = !layer.format || layer.format === 'default' ? [] : layer.format.split(',')
  return <FormatList label="Format" names={names} clear={clear} usual={clear ? 'Usual, ProRes 4444' : 'Like the video'} onChange={(names) => onChange({ format: names.join(',') || undefined })} />
}

type Change = (part: Partial<ClipSettings>) => Promise<unknown>
const change: Change = (part) => backend.changeSettings({ clips: part })

export function Formats({ clips }: { clips: ClipSettings }) {
  const all = useContext(Known)
  const [edits, setEdits] = useState<KnownFormat | 'new'>()
  const names = clips.preset.split(',')
  const first = all.find((f) => f.name === names[0])
  const own = all.filter((f) => !f.builtIn)
  return (
    <div className="group" data-control="formats">
      <FormatList label="Made for" names={names} onChange={(names) => change({ preset: names.join(',') })} />
      {first && <p className="note">{aboutOf(first)}</p>}
      {names.includes('h264') && <Choice label="Quality" value={clips.crf} onChange={(crf) => change({ crf })} options={[[23, 'Small file'], [16, 'High'], [12, 'Highest']]} />}
      <p className="links">
        <button type="button" className="link" onClick={() => setEdits('new')}>Make an own format</button>
        {own.map((format) => <button key={format.name} type="button" className="link" onClick={() => setEdits(format)}>Change {format.name}</button>)}
      </p>
      {edits && <FormatWindow clips={clips} format={edits === 'new' ? undefined : edits} onClose={() => setEdits(undefined)} />}
    </div>
  )
}

const encoders: Record<string, [string, string, [string, string, string]]> = {
  libx264: ['H.264', 'mp4', ['-crf 26', '-crf 18', '-crf 12']],
  hevc_videotoolbox: ['HEVC', 'mp4', ['-b:v 20M -tag:v hvc1', '-b:v 60M -tag:v hvc1', '-b:v 120M -tag:v hvc1']],
  prores_ks: ['ProRes', 'mov', ['-profile:v 1', '-profile:v 2', '-profile:v 3']],
  ffv1: ['Lossless', 'mkv', ['-level 3', '-level 3', '-level 3']],
}
const endings = ['mp4', 'mov', 'mkv', 'png', 'tga', 'bmp', 'tiff']
const optionsOf = (encoder: string, quality: number) => `-c:v ${encoder} ${encoders[encoder][2][quality]}`

function FormatWindow({ clips, format, onClose }: { clips: ClipSettings; format?: OwnFormat; onClose: () => void }) {
  const { own } = clips.outputs, names = clips.preset.split(',')
  const [name, setName] = useState(format?.name ?? '')
  const [quality, setQuality] = useState(1)
  const [ending, setEnding] = useState(format?.ending ?? 'mp4')
  const [options, setOptions] = useState(format?.options ?? optionsOf('libx264', 1))
  const [problem, setProblem] = useState('')
  const encoder = Object.keys(encoders).find((id) => options.includes(`-c:v ${id}`)) ?? ''
  const next = { name, ending, options: options.trim().replace(/\s+/g, ' ') }
  const others = own.filter((f) => f.name !== format?.name)
  useEffect(() => {
    let old = false
    const tell = (problem: string) => { if (!old) setProblem(problem) }
    const known = { ...next, name: name || 'a' }
    invoke('formats', { own: [...others, known] }).then(() => tell(''), (e) => tell(String(e).replace(`the format ${known.name}: `, '')))
    return () => { old = true }
  }, [name, ending, options])
  const make = (encoder: string, quality: number) => {
    setQuality(quality)
    setOptions(optionsOf(encoder, quality))
    setEnding(encoders[encoder][1])
  }
  const send = async (own: OwnFormat[], preset: string[]) => {
    await change({ outputs: { ...clips.outputs, own }, preset: preset.join(',') || 'prores' })
    onClose()
  }
  const save = () => send(format ? own.map((f) => (f.name === name ? next : f)) : [...own, next], format || names.length >= most ? names : [...names, name])
  return (
    <Window label="Own format" onClose={onClose}>
      <form className="scroll" onSubmit={(e) => { e.preventDefault(); if (name && !problem) save() }}>
        <h2>{format ? `Format ${format.name}` : 'Own format'}</h2>
        {!format && <label className="field"><span>Name</span><input autoFocus value={name} placeholder="small" spellCheck={false} onChange={(e) => setName(e.target.value.trim().toLowerCase())} /></label>}
        <Choice label="Encoder" value={encoder} onChange={(encoder) => make(encoder, quality)} options={Object.entries(encoders).map(([id, [title]]) => [id, title])} />
        {encoder && encoder !== 'ffv1' && <Choice label="Quality" value={encoders[encoder][2].findIndex((one) => options.endsWith(one))} onChange={(quality) => make(encoder, quality)} options={[[0, 'Small file'], [1, 'High'], [2, 'Highest']]} />}
        <details className="more">
          <summary>Options for FFmpeg, for those who know them</summary>
          <label className="field"><span>Options</span><textarea rows={2} spellCheck={false} value={options} onChange={(e) => setOptions(e.target.value)} /></label>
          <label className="field"><span>File ending</span><select value={ending} onChange={(e) => setEnding(e.target.value)}>{endings.map((one) => <option key={one}>{one}</option>)}</select></label>
        </details>
        <p className={problem ? 'warning' : 'note'} role="status">{problem ? problem.replace(/^./, (c) => c.toUpperCase()).replace(/\.?$/, '.') : 'FragFX tries the format before it records.'}</p>
        <div className="row end">
          {format && <button type="button" className="link" onClick={() => send(others, names.filter((one) => one !== format.name))}>Remove</button>}
          <GlassButton size="md" type="button" onClick={onClose}>Cancel</GlassButton>
          <GlassButton size="md" type="submit" material="tinted" className="main-action" disabled={!name || !!problem}>Save</GlassButton>
        </div>
      </form>
    </Window>
  )
}

const usualBlur = { samples: 8, shutter: 180, trail: 0 }

export function Blur({ clips }: { clips: ClipSettings }) {
  const { blur } = clips.outputs
  const [own, setOwn] = useState(false)
  const set = (part: Partial<typeof usualBlur> | null) => change({ outputs: { ...clips.outputs, blur: part && { ...usualBlur, ...blur, ...part } } })
  const isUsual = !blur || (!own && [8, 16].includes(blur.samples))
  const choose = (samples: number) => {
    setOwn(samples < 0)
    set(samples ? { samples: samples < 0 ? (blur?.samples ?? 32) : samples } : null)
  }
  return (
    <div className="group" data-control="motion-blur">
      <Choice label="Motion blur" value={isUsual ? (blur?.samples ?? 0) : -1} onChange={choose} options={[[0, 'Off'], [8, 'Good'], [16, 'Very good'], [-1, 'Own']]} />
      {blur && (
        <>
          {!isUsual && <Slider label="Drawings for each picture" value={blur.samples} min={2} max={64} step={1} digits={0} unit="" onChange={(samples) => set({ samples })} />}
          <Slider label="Shutter" value={blur.shutter} min={15} max={360} step={15} digits={0} unit="°" onChange={(shutter) => set({ shutter })} />
          <details className="more">
            <summary>Trails{blur.trail > 0 && ` (${blur.trail} %)`}</summary>
            <Slider label="Keep of the picture before" value={blur.trail} min={0} max={90} step={5} digits={0} unit="%" onChange={(trail) => set({ trail })} />
          </details>
          <p className="note">180° looks like a film camera. The game draws each picture {blur.samples} times, so recording takes up to {blur.samples} times as long.</p>
        </>
      )}
    </div>
  )
}

export function SoundFiles({ clips }: { clips: ClipSettings }) {
  const { outputs } = clips
  return (
    <div data-control="sound-files">
      <Choice<SoundChoice> label="Sound" value={outputs.sound} onChange={(sound) => change({ outputs: { ...outputs, sound } })} options={[['video', 'In the video'], ['file', 'WAV file'], ['both', 'Both'], ['off', 'None']]} />
    </div>
  )
}

export function OutputLine({ clips, layers }: { clips: ClipSettings; layers: Layer[] }) {
  const all = useContext(Known)
  const { preset, fps, slow, outputs: { blur, sound } } = clips
  const names = preset.split(',')
  const ofLayers = layers.filter((l) => l.record !== 'off').reduce((sum, l) => sum + (l.format && l.format !== 'default' ? l.format.split(',').length : 1), 0)
  const hasVideo = names.some((name) => !all.find((f) => f.name === name)?.pictures)
  const files = names.length + ofLayers + (['file', 'both'].includes(sound) || (sound === 'video' && !hasVideo) ? 1 : 0)
  return <span className="format">{shortNames(preset)}, {fps} fps{slow > 1 && `, ${slow}x slower`}{blur && `, blur ${blur.shutter}°`}{files > 1 && `, ${files} files`}{blur && `, takes up to ${blur.samples}x longer`}</span>
}
