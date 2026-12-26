import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useCallback, useEffect, useRef, useState, type ReactNode } from 'react'
import { backend, type Match, type Sound, type State } from './backend'
import { Check, Choice, HudChoice, Icon, MutedSounds, Slider, SwapButton } from './parts'
import { newStep, studio, studioDialogs, studioLatest, studioNow, studioWindow, useStudio, type Point, type StudioState } from './studio-state'
import { clock, playerOf, roundAt, Timeline, useView } from './Timeline'

const nothing: Point[] = []

export function Studio({ state, match, start, active }: { state: State; match: Match; /** Where to begin. */ start: number; active: boolean }) {
  const { pin } = state.settings.studio
  useEffect(() => void studioWindow(true, pin), [pin])
  const ready = useStudio((s) => s.link === 'on' && s.rightDemo)
  return (
    <main className="studio-place" inert={!active}>
      {ready ? <Desk state={state} match={match} active={active} /> : <Before state={state} start={start} />}
    </main>
  )
}

/** Until the game shows the demo. */
function Before({ state, start }: { state: State; start: number }) {
  const link = useStudio((s) => s.link)
  const moving = useStudio((s) => s.game.moving)
  const other = useStudio((s) => s.game.playing)
  const cannotOpen = useStudio((s) => s.cannotOpen)
  const open = () => studio({ do: 'open', tick: start })
  let title = 'Studio needs the game', text: ReactNode, action: ReactNode
  if (link === 'otherVersion') {
    title = 'Restart CS:GO'
    text = 'The game that is open belongs to another version of FragFX. Close it and start it again from here.'
  } else if (link === 'on' && moving) {
    title = 'CS:GO is opening the demo'
    text = 'This can take half a minute.'
  } else if (link === 'on') {
    title = cannotOpen ? 'CS:GO could not open this demo' : other ? 'The game shows another demo' : 'CS:GO is ready'
    text = cannotOpen ? 'It may be damaged, or its map may be missing. The console of the game says more.' : `Open ${state.demo?.name} to work with it here.`
    action = <SwapButton key="open" material="tinted" className="main-action" onClick={open}>{cannotOpen ? 'Try again' : 'Open this demo'}</SwapButton>
  } else if (state.game === 'other') {
    text = 'CS:GO is open, but it was not started with FragFX. Close it in the game first.'
  } else if (state.game === 'on') {
    title = 'CS:GO is starting'
    text = 'This can take a minute. Then the demo opens by itself.'
  } else {
    text = 'CS:GO opens in its own window and shows the picture. This window then controls the demo, the camera and the recording.'
    action = (
      <SwapButton key="start" material="tinted" className="main-action" disabled={state.game === 'closing' || state.rendering} onClick={() => open().then(backend.startGame)}>
        Start CS:GO
      </SwapButton>
    )
  }
  return (
    <div className="welcome">
      <div className="drop" role="status">
        <h1>{title}</h1>
        <p>{text}</p>
        {action}
        {state.rendering && <p className="note">Clips are being rendered. Studio works again when they are done.</p>}
        {state.settings.full_screen && <p className="note">The game is set to full screen. A window works better with Studio; change it under CS:GO.</p>}
      </div>
    </div>
  )
}

function Desk({ state, match, active }: { state: State; match: Match; active: boolean }) {
  const { tickrate } = match
  const points = useStudio((s) => s.points) ?? nothing
  const range = useStudio((s) => s.range) ?? null
  const camera = useStudio((s) => s.game.camera)
  const [chosen, setChosen] = useState<number>()
  const [clipShows, setClipShows] = useState<'path' | 'player'>()
  const [told, setTold] = useState('')
  const view = useView(match)
  const point = chosen === undefined ? undefined : points[chosen]
  useEffect(() => { if (camera === 'off') setChosen(undefined) }, [camera])

  const jump = useCallback((tick: number) => {
    setChosen(undefined)
    view.go(tick)
  }, [view.go])
  const here = () => view.aimed() ?? studioNow()!.game.tick
  const toKill = (way: 1 | -1) => {
    const tick = here(), apart = tickrate / 20
    const next = way > 0 ? match.kills.find((k) => k.tick > tick + apart) : match.kills.findLast((k) => k.tick < tick - apart)
    if (next) jump(next.tick)
  }
  const play = () => studio({ do: 'play', on: studioNow()!.game.paused })
  const playPath = () => {
    setChosen(undefined)
    studio({ do: 'playPath', on: !(camera === 'path' && !studioNow()!.game.paused) })
  }
  const add = () => {
    setChosen(undefined)
    studio({ do: 'addPoint' })
  }
  const remove = () => {
    if (chosen === undefined) return
    setChosen(undefined)
    studio({ do: 'setPoints', points: points.filter((_, at) => at !== chosen), step: newStep() })
  }
  const mark = (end: 0 | 1) => {
    const tick = here(), usual = Math.round(5 * tickrate), least = Math.round(tickrate / 2)
    const next: [number, number] = end ? [range ? Math.min(range[0], tick - least) : tick - usual, tick] : [tick, range ? Math.max(range[1], tick + least) : tick + usual]
    studio({ do: 'setRange', range: [Math.max(1, next[0]), next[1]] })
  }

  useEffect(() => {
    if (!active) return
    const onKey = (e: KeyboardEvent) => {
      const at = e.target as HTMLElement
      if (at.matches('input:not([type=range], [type=radio], [type=checkbox]), select')) return
      if (e.metaKey && e.key === 'z' && !e.shiftKey) {
        e.preventDefault()
        setChosen(undefined)
        return studio({ do: 'undo' })
      }
      if (e.metaKey || e.ctrlKey || e.altKey) return
      if (e.key === ' ' && at.matches('button, input')) return
      if (e.key.startsWith('Arrow') && at.matches('input')) return
      const small = Math.max(1, Math.round(tickrate / 10))
      const actions: Record<string, () => void> = {
        ' ': play, i: () => mark(0), o: () => mark(1), k: add, l: playPath, v: () => studio({ do: 'record' }), Backspace: remove, Escape: () => setChosen(undefined),
        ArrowLeft: () => jump(here() - small), ArrowRight: () => jump(here() + small), ArrowUp: () => toKill(-1), ArrowDown: () => toKill(1),
        '+': () => view.zoom(0.7), '=': () => view.zoom(0.7), '-': () => view.zoom(1 / 0.7),
      }
      const action = actions[e.key.length === 1 ? e.key.toLowerCase() : e.key]
      if (!action || (e.repeat && !e.key.startsWith('Arrow'))) return
      e.preventDefault()
      action()
    }
    addEventListener('keydown', onKey)
    return () => removeEventListener('keydown', onKey)
  })

  return (
    <div className="studio">
      <section className="deck">
        <div className="transport">
          <Time match={match} aim={view.aim} />
          <div className="row">
            <button type="button" className="round" aria-label="Previous kill" title="Previous kill" onClick={() => toKill(-1)}><Icon name="previous" /></button>
            <PlayButton onClick={play} />
            <button type="button" className="round" aria-label="Next kill" title="Next kill" onClick={() => toKill(1)}><Icon name="next" /></button>
            <UndoButton />
          </div>
          <Record state={state} />
        </div>
        <Timeline match={match} view={view} points={points} range={range} chosen={chosen} onChoose={setChosen} onJump={jump} />
        <ClipRow match={match} points={points} range={range} shows={clipShows} onShows={setClipShows} state={state} told={told} onTold={setTold} />
        <ul className="hints">
          {[['Space', 'play'], ['I', 'O', 'clip start and end'], ['K', 'add point'], ['L', 'play path'], ['V', 'record'], ['⌫', 'delete point'], ['↑', '↓', 'kills'], ['⌘Z', 'undo']].map((hint) => (
            <li key={hint[0]}>{hint.slice(0, -1).map((k) => <kbd key={k}>{k}</kbd>)}{hint.at(-1)}</li>
          ))}
        </ul>
      </section>
      <GlassCard className="panel rounded-[22px]">
        <div className="scroll">
          <Camera match={match} points={points} chosen={point && chosen} onRemove={remove} onAdd={add} onPlayPath={playPath} />
          <Look match={match} />
          <Check label="Keep this window above the game" value={state.settings.studio.pin} onChange={(pin) => studioWindow(true, pin)} />
        </div>
      </GlassCard>
    </div>
  )
}

function Time({ match, aim }: { match: Match; aim?: number }) {
  const tick = useStudio((s) => s.game.tick) ?? 0
  const moving = useStudio((s) => s.game.moving)
  const busy = useStudio((s) => s.busy)
  const round = roundAt(match, aim ?? tick)
  return (
    <div className="time">
      <strong title={`Tick ${aim ?? tick}`}>{clock(((aim ?? tick) - (round?.start ?? 0)) / match.tickrate)}</strong>
      <span role="status">{moving ? 'Going there' : busy ? 'CS:GO is busy' : round ? `Round ${round.number}` : ''}</span>
    </div>
  )
}

function PlayButton({ onClick }: { onClick: () => void }) {
  const paused = useStudio((s) => s.game.paused)
  return <button type="button" className="round big" aria-label={paused ? 'Play' : 'Pause'} onClick={onClick}><Icon name={paused ? 'play' : 'pause'} /></button>
}

function UndoButton() {
  const can = useStudio((s) => s.canUndo)
  return <button type="button" className="round" aria-label="Undo" title="Undo a change to the camera path" disabled={!can} onClick={() => studio({ do: 'undo' })}><Icon name="undo" /></button>
}

const isRecording = (s: StudioState) => s.game.recording !== 'off' && s.game.recording !== ''

function Record({ state }: { state: State }) {
  const on = useStudio(isRecording)
  const seconds = useStudio((s) => (isRecording(s) ? Math.floor(s.game.seconds * 10) / 10 : 0))
  const recorded = useStudio((s) => s.recorded)
  const { preset, fps, slow } = state.settings.clips
  return (
    <div className="row end">
      <span className="note" aria-live="polite">
        {on ? `${seconds!.toFixed(1)} s of video`
          : recorded?.problem ? <span className="warning">{recorded.problem}</span>
            : recorded ? <>Saved {recorded.file.split('/').at(-1)}. <button type="button" className="link" onClick={studioDialogs.showRecording}>Show in Finder</button></>
              : <span className="format">{preset === 'prores' ? 'ProRes' : 'H.264'}, {fps} fps{slow > 1 && `, ${slow}x slower`}</span>}
      </span>
      <button type="button" className="record" data-control="record" aria-pressed={!!on} title={`Videos are saved in ${state.clipFolder}. Format and folder are chosen in Export, the speed in Match.`} onClick={() => studio({ do: 'record' })}>
        <i />{on ? 'Stop' : 'Record'}
      </button>
    </div>
  )
}

function ClipRow({ match, points, range, shows, onShows, state, told, onTold }: {
  match: Match
  points: Point[]
  range: [number, number] | null
  shows?: 'path' | 'player'
  onShows: (shows: 'path' | 'player') => void
  state: State
  told: string
  onTold: (told: string) => void
}) {
  const watched = useStudio((s) => s.game.watched)
  const player = playerOf(match, watched)
  const now = shows ?? (points.length >= 2 || !player ? 'path' : 'player')
  const missing = now === 'path' && points.length < 2 ? 'The camera path needs two points.'
    : now === 'player' && !player ? 'Watch a player in the game to use their view.'
      : !range ? 'Mark the clip with I and O.' : ''
  useEffect(() => onTold(''), [range, now])
  const { slow } = state.settings.clips
  const seconds = range ? ((range[1] - range[0]) / match.tickrate) * slow : 0
  return (
    <div className="clip-row">
      <Choice label="Clip shows" value={now} onChange={onShows} options={[['path', 'Camera path'], ['player', player ? `${player.name}’s view` : 'A player’s view']]} />
      <span className="note" aria-live="polite">{told || missing}</span>
      <GlassButton size="md" material="tinted" className="main-action" disabled={!!missing} onClick={async () => { if (await studio({ do: 'useAsClip', camera_path: now === 'path' })) onTold('Added to Export.') }}>
        {range ? `Use as clip, ${seconds.toFixed(1)} s` : 'Use as clip'}
      </GlassButton>
    </div>
  )
}

function Camera({ match, points, chosen, onRemove, onAdd, onPlayPath }: { match: Match; points: Point[]; chosen?: number; onRemove: () => void; onAdd: () => void; onPlayPath: () => void }) {
  const camera = useStudio((s) => s.game.camera)
  const fov = useStudio((s) => s.game.fov) ?? 90
  const roll = useStudio((s) => s.game.angles[2]) ?? 0
  const speed = useStudio((s) => s.game.speed) ?? 400
  const plays = useStudio((s) => s.game.camera === 'path' && !s.game.paused)
  const step = useRef({ id: 0, what: '', at: 0 })
  const on = camera !== 'off'
  const point = chosen === undefined ? undefined : points[chosen]
  const edit = (what: string, change: (p: Point) => Point) => {
    const now = performance.now(), s = step.current
    if (s.what !== `${what} ${chosen}` || now - s.at > 1000) s.id = newStep()
    s.what = `${what} ${chosen}`
    s.at = now
    studioLatest('points', { do: 'setPoints', points: points.map((p, at) => (at === chosen ? change(p) : p)), step: s.id })
  }
  const round = point && roundAt(match, point.tick)
  return (
    <>
      <div className="switch">
        <h2 id="free-camera">Free camera</h2>
        <input type="checkbox" role="switch" data-control="camera" aria-labelledby="free-camera" checked={on} onChange={(e) => studio({ do: 'camera', on: e.target.checked })} />
      </div>
      <p>{on ? <>Click the game window, then fly with WASD and the mouse. <kbd>⌘Tab</kbd> brings you back here.</> : 'The game shows the player’s own view.'}</p>
      <fieldset disabled={!on} className="plain">
        <h3>{point ? `Point ${chosen! + 1} at ${clock((point.tick - (round?.start ?? 0)) / match.tickrate)}` : 'Camera now'}</h3>
        <Slider live control="fov" label="Zoom (field of view)" value={point?.fov ?? fov} min={1} max={170} step={1} unit="°"
          onChange={(value) => (point ? edit('fov', (p) => ({ ...p, fov: value })) : studioLatest('fov', { do: 'setCamera', setting: 'fov', value }))} />
        <Slider live control="roll" label="Tilt" value={turn(point?.angles[2] ?? roll)} min={-180} max={180} step={1} unit="°"
          onChange={(value) => (point ? edit('roll', (p) => ({ ...p, angles: [p.angles[0], p.angles[1], value] })) : studioLatest('roll', { do: 'setCamera', setting: 'roll', value }))} />
        <Slider live control="speed" label="Flying speed" value={speed} min={10} max={5000} step={10} unit="" onChange={(value) => studioLatest('speed', { do: 'setCamera', setting: 'speed', value })} />
      </fieldset>
      <div className="switch">
        <h2>Camera path</h2>
        <span className="note">{points.length === 1 ? '1 point' : `${points.length} points`}</span>
      </div>
      <div className="pair">
        <GlassButton size="md" data-control="add-point" onClick={onAdd}>Add point</GlassButton>
        <GlassButton size="md" data-control="play-path" disabled={points.length < 2} onClick={onPlayPath}>{plays ? 'Stop path' : 'Play path'}</GlassButton>
      </div>
      <p className="links">
        <button type="button" className="link" data-control="delete-point" disabled={!point} onClick={onRemove}>Delete point</button>
        <button type="button" className="link" data-control="delete-all" disabled={!points.length} onClick={() => studio({ do: 'setPoints', points: [], step: newStep() })}>Delete all</button>
        <button type="button" className="link" data-control="save-path" disabled={points.length < 2} onClick={studioDialogs.savePath}>Save path</button>
        <button type="button" className="link" data-control="open-path" onClick={studioDialogs.openPath}>Open path</button>
      </p>
    </>
  )
}

const turn = (degrees: number) => ((((degrees + 180) % 360) + 360) % 360) - 180

const nothingMuted: Sound[] = []

function Look({ match }: { match: Match }) {
  const hud = useStudio((s) => s.game.hud) || 'full'
  const kills = useStudio((s) => s.game.kills) || '0'
  const keep = useStudio((s) => s.game.keep) ?? false
  const muted = useStudio((s) => s.game.muted) ?? nothingMuted
  const watched = playerOf(match, useStudio((s) => s.game.watched))
  const chosen = kills === '0' ? undefined : (playerOf(match, kills)?.name ?? kills)
  return (
    <>
      <div data-control="hud"><HudChoice value={hud} onChange={(choice) => studio({ do: 'hud', choice })} /></div>
      <fieldset className="checks" disabled={hud === 'none'}>
        <legend>Kill feed</legend>
        <Check control="kills-of" label={chosen ? `Only kills of ${chosen}` : watched ? `Only kills of ${watched.name}` : 'Only one player’s kills. Watch the player first'}
          value={!!chosen} disabled={!chosen && !watched?.steamId} onChange={(on) => studio({ do: 'killsOf', player: on ? watched!.steamId : null })} />
        <Check control="keep-kills" label="Kills stay" value={keep} onChange={(on) => studio({ do: 'keepKills', on })} />
      </fieldset>
      <div data-control="mute"><MutedSounds value={muted} onChange={(sounds) => studio({ do: 'mute', sounds })} /></div>
    </>
  )
}
