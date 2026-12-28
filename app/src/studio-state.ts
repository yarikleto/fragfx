// What the running game shows. It changes many times a second, so each part of the page takes only what it needs.
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { useSyncExternalStore } from 'react'
import type { Hud, Sound } from './backend'
import type { Layer } from './Layers'
import type { Hit } from './Looks'

export type StoredView = { position: [number, number, number]; angles: [number, number, number]; fov: number }
/** The tick can lie between two. */
export type Point = StoredView & { tick: number; selected?: boolean }
export type Part = 'position' | 'angles' | 'fov'
/** What is missing is as usual: curved, hold, no offset. */
export type CameraPath = { points: Point[]; smooth?: Partial<Record<Part, 'curve' | 'line'>>; hold?: boolean; /** In ticks. */ offset?: number }
export const noPath: CameraPath = { points: [] }
/** One of afx_cam set. Those with choices are no numbers. */
export type FlightSetting = { name: string; value: string; usual: boolean; least?: number; most?: number; choices?: [string, string] }
export type Range = [number, number]
/** Names and values, as the page of afx_killfeed describes them. */
export type KillOptions = [string, string][]
type Person = { number: number; /** SteamID64, or 0 for bots. */ player: string; name: string } | null
export type SeenKill = { id: number; tick: number; killer: Person; victim: Person; helper: Person; weapon: string; icons: string[]; shown: boolean; rule: number }
export type HeardSound = { name: string; muted: boolean }
export type StudioState = {
  link: 'none' | 'otherVersion' | 'on'
  busy: boolean
  rightDemo: boolean
  cannotOpen: boolean
  game: {
    playing: boolean
    tick: number
    paused: boolean
    moving: boolean
    camera: 'off' | 'free' | 'path' | ''
    position: [number, number, number]
    angles: [number, number, number]
    fov: number
    speed: number
    drawing?: { on: boolean; axes: boolean; cameras: boolean; /** Their height, 0 for none. */ numbers: number }
    watched: string
    hud: Hud | ''
    /** SteamID64 of the only player whose kills are shown, or 0. */
    kills: string
    keep: boolean
    /** SteamID64 of the player whose kills are marked, or 0. */
    mark: string
    /** 0: as the game has it. */
    killSeconds: number
    ownKillSeconds: number
    rules: KillOptions[]
    numbers: 'on' | 'only' | 'off' | ''
    muted: Sound[]
    mutedNames: string[]
    layers: Layer[]
    /** The name of a layer, all or none. */
    shownLayer: string
    drawings: number
    recording: string
    seconds: number
    /** For recordings: name=value,... or none. */
    variables: string
    /** The next click in the game's window picks what is there. */
    picking: boolean
  }
  path: CameraPath
  views: Record<string, StoredView>
  flight: FlightSetting[] | null
  range: Range | null
  canUndo: boolean
  recorded: { seconds: number; problem: string | null; /** The video and its layers. After a problem, what there is of them. */ files: string[] } | null
  /** Only while they are watched. */
  kills: SeenKill[] | null
  sounds: HeardSound[] | null
  picked: { layer: string; hits: Hit[] } | null
}
type Action =
  | { do: 'open' | 'jump'; tick: number }
  | { do: 'play' | 'camera' | 'playPath'; on: boolean }
  | { do: 'setCamera'; setting: 'fov' | 'roll' | 'speed'; value: number }
  | { do: 'hud'; choice: Hud }
  | { do: 'setLayers'; layers: Layer[] }
  | { do: 'showLayer'; name: string }
  | { do: 'pick'; layer: string; on: boolean }
  | { do: 'comeBack' }
  | { do: 'setVariables'; variables: string }
  | { do: 'killsOf'; player: string | null }
  | { do: 'keepKills'; on: boolean }
  | { do: 'markKillsOf'; player: string | null }
  | { do: 'killSeconds'; own: boolean; seconds: number | null }
  | { do: 'killNumbers'; choice: string }
  | { do: 'setKillRule'; position: number | null; rule: KillOptions }
  | { do: 'moveKillRule'; from: number; to: number }
  | { do: 'removeKillRule'; position: number | null }
  | { do: 'showFakeKill'; kill: KillOptions }
  | { do: 'mute'; sounds: Sound[] }
  | { do: 'muteSound'; name: string; on: boolean }
  | { do: 'watch'; kills: boolean; sounds: boolean }
  | { do: 'addPoint' | 'undo' | 'record' }
  | { do: 'setPath'; path: CameraPath; step: number }
  | { do: 'pathCommand' | 'cameraCommand'; words: string }
  | { do: 'showPoint'; position: number }
  | { do: 'setRange'; range: Range | null }
  | { do: 'useAsClip'; camera_path: boolean }

let current: StudioState | undefined
const readers = new Set<() => void>()
function keepSame<T extends object>(old: T, now: T, parts: (keyof T)[]) {
  for (const part of parts) if (JSON.stringify(old[part]) === JSON.stringify(now[part])) now[part] = old[part]
}
const show = (state: StudioState) => {
  // Parts that stayed the same must stay the same object, or everything would be drawn again.
  if (current) {
    keepSame(current, state, ['path', 'views', 'flight', 'range', 'recorded', 'kills', 'sounds', 'picked'])
    keepSame(current.game, state.game, ['muted', 'mutedNames', 'rules', 'layers', 'position', 'angles'])
  }
  current = state
  readers.forEach((tell) => tell())
}
listen<StudioState>('studio', (e) => show(e.payload)).then(() => invoke<StudioState>('studio_state')).then(show)
const subscribe = (tell: () => void) => {
  readers.add(tell)
  return () => { readers.delete(tell) }
}

export const studioNow = () => current

export function useStudio<T extends string | number | boolean | object | null | undefined>(select: (state: StudioState) => T): T | undefined {
  return useSyncExternalStore(subscribe, () => (current ? select(current) : undefined))
}

let last: Promise<unknown> = Promise.resolve()
export function studio(action: Action): Promise<boolean> {
  const next = last.then(() => invoke<boolean>('studio', { action }))
  last = next.catch(() => {})
  return next
}

let lastStep = Date.now()
/** Changes of the path with the same step are undone together. */
export const newStep = () => ++lastStep

type Line = { now: Promise<boolean>; next?: Action; later?: Promise<boolean> }
const lines = new Map<string, Line>()
function begin(key: string, action: Action) {
  const line: Line = { now: studio(action).catch(() => false) }
  lines.set(key, line)
  line.now.then(() => { if (!line.later) lines.delete(key) })
  return line.now
}

/** For sliders and dragging: while one change is on its way, only the newest of the next ones is kept. Tells whether it, or the one in its place, was taken. */
export function studioLatest(key: string, action: Action): Promise<boolean> {
  const line = lines.get(key)
  if (!line) return begin(key, action)
  line.next = action
  return (line.later ??= line.now.then(() => {
    if (line.next) return begin(key, line.next)
    lines.delete(key)
    return true
  }))
}

/** The last of such changes. It takes the place of one that still waits, and is done when the promise is. */
export function studioFinish(key: string, action: Action) {
  const line = lines.get(key)
  if (line) line.next = undefined
  return studio(action)
}

export const studioDialogs = {
  save: (kind: 'path' | 'views', hlae: boolean) => invoke('save_camera_file', { kind, hlae }),
  open: (kind: 'path' | 'views') => invoke('open_camera_file', { kind }),
  showRecording: () => invoke('show_recording'),
}
export const studioWindow = (on: boolean, pin: boolean) => invoke('studio_window', { on, pin })
