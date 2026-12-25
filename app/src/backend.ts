// The other half of the app is crates/fragfx-app. It knows everything; these are its commands and its state.
import { convertFileSrc, invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { useEffect, useState } from 'react'

export type Settings = {
  game_dir: string | null
  width: number
  height: number
  full_screen: boolean
  game_options: string
  look_for_updates: boolean
}
export type Clip = {
  number: number
  output: string
  name: string
  camera: boolean
  hud: 'full' | 'killfeed' | 'none'
  seconds: number
  state: 'waiting' | 'now' | 'ready' | 'failed'
  share: number
  note: string | null
}
export type Job = { id: number; name: string; map: string; preset: 'h264' | 'prores'; width: number; height: number; fps: number; clips: Clip[] }
export type State = {
  version: string
  settings: Settings
  gameDir: string
  checks: { name: string; ok: boolean; text: string }[]
  /** other: it runs, but FragFX did not start it. */
  game: 'off' | 'on' | 'closing' | 'other'
  rendering: boolean
  stopping: boolean
  jobs: Job[]
  problem: string | null
}

export const backend = {
  check: () => invoke('check'),
  changeSettings: (changes: Partial<Settings>) => invoke('change_settings', { changes }),
  chooseGameFolder: () => invoke('choose_game_folder'),
  startGame: () => invoke('start_game'),
  closeGame: () => invoke('close_game'),
  openJobs: () => invoke('open_jobs'),
  removeClip: (job: number, clip: number) => invoke('remove_clip', { job, clip }),
  render: () => invoke('render'),
  stop: () => invoke('stop'),
  closeProblem: () => invoke('close_problem'),
  showInFolder: (job: number, clip: number) => invoke('show_in_folder', { job, clip }),
  drag: (job: number, clip: number) => invoke('drag', { job, clip }),
  open: (place: 'steam' | 'guide' | 'help' | 'release') => invoke('open', { place }),
}

export function useBackend() {
  const [state, setState] = useState<State>()
  const [filesOver, setFilesOver] = useState(false)
  useEffect(() => {
    const listening = [listen<State>('state', (e) => setState(e.payload)), listen<boolean>('files-over', (e) => setFilesOver(e.payload))]
    // Ask only once nothing can be missed.
    Promise.all(listening).then(() => invoke<State>('state')).then(setState).then(backend.check)
    return () => listening.forEach((l) => l.then((stop) => stop()))
  }, [])
  return { state, filesOver }
}

/** The address of a finished video for the page. */
export function useVideo(job: number, clip: Clip) {
  const [address, setAddress] = useState<string>()
  const ready = clip.state === 'ready'
  useEffect(() => {
    if (ready) invoke<string>('video', { job, clip: clip.number }).then((file) => setAddress(convertFileSrc(file)), () => setAddress(undefined))
  }, [job, clip.number, ready])
  return ready ? address : undefined
}
