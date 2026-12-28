import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useEffect, useRef, useState, type ReactNode } from 'react'
import { backend, type Match, type State } from './backend'
import { Camera, select } from './Camera'
import { KillFeed, Sounds } from './KillFeed'
import { Layers, type Layer } from './Layers'
import { Blur, Formats, OutputLine, SoundFiles } from './Outputs'
import { Check, Choice, HudChoice, Icon, SwapButton } from './parts'
import { newStep, noPath, studio, studioDialogs, studioLatest, studioNow, studioWindow, useStudio, type Point, type StudioState } from './studio-state'
import { clock, playerOf, roundAt, Timeline, useView } from './Timeline'
import { Variables } from './Variables'

export function Studio({ state, match, start, active }: { state: State; match: Match; start: number; active: boolean }) {
  const { pin } = state.settings.studio
  useEffect(() => void studioWindow(true, pin), [pin])
  const ready = useStudio((s) => s.link === 'on' && s.rightDemo)
  return (
    <main className="studio-place" inert={!active}>
      {ready ? <Desk state={state} match={match} active={active} /> : <Before state={state} start={start} />}
    </main>
  )
}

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
  const path = useStudio((s) => s.path) ?? noPath
  const { points } = path
  const range = useStudio((s) => s.range) ?? null
  const camera = useStudio((s) => s.game.camera)
  const [clipShows, setClipShows] = useState<'path' | 'player'>()
  const [told, setTold] = useState('')
  const view = useView(match)

  const jump = view.go
  const here = () => view.aimed() ?? studioNow()!.game.tick
  const toKill = (way: 1 | -1) => {
    const tick = here(), apart = tickrate / 20
    const next = way > 0 ? match.kills.find((k) => k.tick > tick + apart) : match.kills.findLast((k) => k.tick < tick - apart)
    if (next) jump(next.tick)
  }
  const play = () => studio({ do: 'play', on: studioNow()!.game.paused })
  const playPath = () => studio({ do: 'playPath', on: !(camera === 'path' && !studioNow()!.game.paused) })
  const add = () => studio({ do: 'addPoint' })
  const anySelected = points.some((p) => p.selected)
  const selectNone = () => { if (anySelected) select(() => false) }
  const remove = () => {
    if (anySelected) studio({ do: 'setPath', path: { ...path, points: points.filter((p) => !p.selected) }, step: newStep() })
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
      if (at.matches('input:not([type=range], [type=radio], [type=checkbox]), select') || document.querySelector('[role=dialog], dialog[open]')) return
      if (e.metaKey && e.key === 'z' && !e.shiftKey) {
        e.preventDefault()
        return studio({ do: 'undo' })
      }
      if (e.metaKey || e.ctrlKey || e.altKey) return
      if (e.key === ' ' && at.matches('button, input, summary')) return
      if (e.key.startsWith('Arrow') && at.matches('input')) return
      const small = Math.max(1, Math.round(tickrate / 10))
      const actions: Record<string, () => void> = {
        ' ': play, i: () => mark(0), o: () => mark(1), k: add, l: playPath, v: () => studio({ do: 'record' }), Backspace: remove, Escape: selectNone,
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
        <Timeline match={match} view={view} path={path} range={range} onJump={jump} />
        <ClipRow match={match} points={points} range={range} shows={clipShows} onShows={setClipShows} state={state} told={told} onTold={setTold} />
        <ul className="hints">
          {[['Space', 'play'], ['I', 'O', 'clip start and end'], ['K', 'add point'], ['L', 'play path'], ['V', 'record'], ['⇧', 'select more points'], ['⌫', 'delete points'], ['↑', '↓', 'kills'], ['⌘Z', 'undo']].map((hint) => (
            <li key={hint[0]}>{hint.slice(0, -1).map((k) => <kbd key={k}>{k}</kbd>)}{hint.at(-1)}</li>
          ))}
        </ul>
      </section>
      <GlassCard className="panel rounded-[22px]">
        <div className="scroll">
          <Camera match={match} onRemove={remove} onAdd={add} onPlayPath={playPath} />
          <Look match={match} />
          <details className="more" data-control="recording">
            <summary>Recording</summary>
            <Formats clips={state.settings.clips} />
            <Blur clips={state.settings.clips} />
            <SoundFiles clips={state.settings.clips} />
          </details>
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
  const layers = useStudio((s) => s.game.layers) ?? noLayers
  const showInFinder = <button type="button" className="link" onClick={studioDialogs.showRecording}>Show in Finder</button>
  return (
    <div className="row end">
      <span className="note" aria-live="polite">
        {on ? `${seconds!.toFixed(1)} s of video`
          : recorded?.problem ? <><span className="warning">{recorded.problem.replace(/\.?$/, '.')}</span>{recorded.files.length > 0 && <> What was recorded until then is saved. {showInFinder}</>}</>
            : recorded ? <>Saved {recorded.files[0]?.split('/').at(-1)}{recorded.files.length > 1 && ` and ${recorded.files.length === 2 ? '1 more file' : `${recorded.files.length - 1} more files`}`}. {showInFinder}</>
              : <OutputLine clips={state.settings.clips} layers={layers} />}
      </span>
      <button type="button" className="record" data-control="record" aria-pressed={!!on} title={`Videos are saved in ${state.clipFolder}. The folder is chosen in Export, the speed in Match.`} onClick={() => studio({ do: 'record' })}>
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

const noLayers: Layer[] = []

function StudioLayers({ match }: { match: Match }) {
  const watched = playerOf(match, useStudio((s) => s.game.watched))
  const free = !['off', ''].includes(useStudio((s) => s.game.camera) ?? '')
  const isPicking = useStudio((s) => s.game.picking) ?? false
  const picked = useStudio((s) => s.picked)
  const [picksIn, setPicksIn] = useState('')
  const seen = useRef(picked)
  useEffect(() => {
    if (picked && picked !== seen.current) studio({ do: 'comeBack' })
    seen.current = picked
  }, [picked])
  const pick = (layer: string, on: boolean) => { setPicksIn(layer); studio({ do: 'pick', layer, on }) }
  const layers = useStudio((s) => s.game.layers) ?? noLayers
  const shown = useStudio((s) => s.game.shownLayer)
  const drawings = useStudio((s) => s.game.drawings) ?? 1
  return (
    <details className="more" data-control="layers">
      <summary>Layers{layers.length > 0 && ` (${layers.length})`}</summary>
      <Layers layers={layers} drawings={drawings} shown={shown} free={free} onChange={(layers) => studioLatest('layers', { do: 'setLayers', layers })} onShow={(name) => studio({ do: 'showLayer', name })}
        players={match.players} watched={watched} picking={isPicking ? { layer: picksIn, on: true } : picked ? { ...picked, on: false } : undefined} onPick={pick} />
    </details>
  )
}

function Look({ match }: { match: Match }) {
  const hud = useStudio((s) => s.game.hud) || 'full'
  const variables = useStudio((s) => s.game.variables) || 'none'
  return (
    <>
      <div data-control="hud"><HudChoice value={hud} onChange={(choice) => studio({ do: 'hud', choice })} /></div>
      <StudioLayers match={match} />
      <KillFeed match={match} disabled={hud === 'none'} />
      <Sounds />
      <Variables control="record-variables" value={variables} note="Numbers of the game while you record. Afterwards they are as before." onChange={(variables) => studio({ do: 'setVariables', variables })} />
    </>
  )
}
