// The other half of the app is crates/fragfx-app. It knows everything; these are its commands and its state.
import { convertFileSrc, invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { useEffect, useState } from 'react'
import type { Layer } from './Layers'

export type Settings = {
  game_dir: string | null
  width: number
  height: number
  full_screen: boolean
  game_options: string
  look_for_updates: boolean
  change_display: boolean
  clips: ClipSettings
  studio: { pin: boolean }
  recent_demos: { file: string; map: string; score: [number, number] }[]
}
export type ClipSettings = {
  before: number
  after: number
  hud: Hud
  own_kills: boolean
  keep_kills: boolean
  layers: Layer[]
  mute: Sound[]
  game_settings: string
  slow: number
  preset: Preset
  crf: number
  fps: number
  width: number
  height: number
  folder: string | null
}
type Changes = Partial<Omit<Settings, 'clips'>> & { clips?: Partial<ClipSettings> }
export type Hud = 'full' | 'killfeed' | 'crosshair' | 'none'
export type Sound = 'radio' | 'announcer' | 'music' | 'voice'
export type Preset = 'h264' | 'prores'
export type Clip = {
  number: number
  output: string
  name: string
  camera: boolean
  hud: Hud
  slow: number
  seconds: number
  state: 'waiting' | 'now' | 'ready' | 'failed'
  share: number
  note: string | null
  layers: Layer[]
}
/** made: the app has made this list from a demo. */
export type Job = { id: number; made: boolean; name: string; map: string; preset: Preset; width: number; height: number; fps: number; clips: Clip[] }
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
  demo: { id: number; name: string } | null
  /** The demo that is being read. */
  reading: string | null
  clipFolder: string
  /** How many times the game draws each picture of the clips that are made now. */
  drawings: number
  problem: string | null
}

export type Side = 't' | 'ct'
export type Player = { name: string; /** Bots have none. */ steamId: string | null; team: Side | null; kills: number }
export type Kill = { round: number; tick: number; killer: number; victim: number; killerSide: Side | null; victimSide: Side | null; weapon: string; headshot: boolean }
export type Moment = { round: number; player: number; kills: number[] }
/** Numbers instead of rounds, players and kills are positions in these lists. */
export type Match = {
  map: string
  ticks: number
  tickrate: number
  complete: boolean
  players: Player[]
  rounds: { number: number; start: number; until: number; winner: Side | null; score: [number, number] }[]
  kills: Kill[]
  moments: Moment[]
}
export type Planned = { name: string; seconds: number; dead: number | null }

/** Commands run side by side, but what is made must follow the settings that were changed just before. */
let last: Promise<unknown> = Promise.resolve()
function inOrder<T>(command: string, values: Record<string, unknown>): Promise<T> {
  const next = last.then(() => invoke<T>(command, values))
  last = next.catch(() => {})
  return next
}

export const backend = {
  check: () => invoke('check'),
  changeSettings: (changes: Changes) => inOrder('change_settings', { changes }),
  chooseGameFolder: () => invoke('choose_game_folder'),
  startGame: () => invoke('start_game'),
  closeGame: () => invoke('close_game'),
  openJobs: () => invoke('open_jobs'),
  openDemo: () => invoke('open_demo'),
  openRecent: (position: number) => invoke('open_recent', { position }),
  closeDemo: () => invoke('close_demo'),
  planClips: (kills: number[]) => inOrder<Planned[]>('plan_clips', { kills }),
  makeClips: (kills: number[]) => inOrder<number>('make_clips', { kills }),
  chooseClipFolder: () => invoke('choose_clip_folder'),
  removeClip: (job: number, clip: number) => invoke('remove_clip', { job, clip }),
  render: () => invoke('render'),
  changesDisplay: () => inOrder<boolean>('changes_display', {}),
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

/** The match of the open demo. */
export function useMatch(demo?: number) {
  const [match, setMatch] = useState<{ demo: number; data: Match }>()
  useEffect(() => {
    if (demo === undefined) return setMatch(undefined)
    let old = false
    invoke<Match | null>('match_data').then((data) => { if (!old && data) setMatch({ demo, data }) })
    return () => { old = true }
  }, [demo])
  return match?.demo === demo ? match : undefined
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
