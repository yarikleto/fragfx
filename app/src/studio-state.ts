// What the running game shows. It changes many times a second, so each part of the page takes only what it needs.
import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { useSyncExternalStore } from 'react'
import type { Hud, Sound } from './backend'

export type Point = { tick: number; position: [number, number, number]; angles: [number, number, number]; fov: number }
export type Range = [number, number]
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
    angles: [number, number, number]
    fov: number
    speed: number
    watched: string
    hud: Hud | ''
    /** SteamID64 of the only player whose kills are shown, or 0. */
    kills: string
    keep: boolean
    muted: Sound[]
    recording: string
    seconds: number
  }
  points: Point[]
  range: Range | null
  canUndo: boolean
  recorded: { file: string; seconds: number; problem: string | null } | null
}
type Action =
  | { do: 'open' | 'jump'; tick: number }
  | { do: 'play' | 'camera' | 'playPath'; on: boolean }
  | { do: 'setCamera'; setting: 'fov' | 'roll' | 'speed'; value: number }
  | { do: 'hud'; choice: Hud }
  | { do: 'killsOf'; player: string | null }
  | { do: 'keepKills'; on: boolean }
  | { do: 'mute'; sounds: Sound[] }
  | { do: 'addPoint' | 'undo' | 'record' }
  | { do: 'setPoints'; points: Point[]; step: number }
  | { do: 'showPoint'; position: number }
  | { do: 'setRange'; range: Range | null }
  | { do: 'useAsClip'; camera_path: boolean }

let current: StudioState | undefined
const readers = new Set<() => void>()
const show = (state: StudioState) => {
  // Parts that stayed the same must stay the same object, or everything would be drawn again.
  for (const part of ['points', 'range', 'recorded'] as const)
    if (current && JSON.stringify(current[part]) === JSON.stringify(state[part])) Object.assign(state, { [part]: current[part] })
  if (current && current.game.muted.join() === state.game.muted.join()) state.game.muted = current.game.muted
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

/** For sliders and dragging: while one change is on its way, only the newest of the next ones is kept. */
const waiting = new Map<string, Action | null>()
export async function studioLatest(key: string, action: Action) {
  if (waiting.has(key)) return void waiting.set(key, action)
  for (let next: Action | null = action; next; next = waiting.get(key) ?? null) {
    waiting.set(key, null)
    await studio(next).catch(() => {})
  }
  waiting.delete(key)
}

export const studioDialogs = {
  savePath: () => invoke('save_path'),
  openPath: () => invoke('open_path'),
  showRecording: () => invoke('show_recording'),
}
export const studioWindow = (on: boolean, pin: boolean) => invoke('studio_window', { on, pin })
