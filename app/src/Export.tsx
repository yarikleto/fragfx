import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useEffect, useRef, useState } from 'react'
import { backend, useVideo, type Clip, type ClipSettings, type Job, type State } from './backend'
import { labelOf } from './Layers'
import { Check, Choice, Icon, MutedSounds, PathField, PictureSize, SwapButton, TextField } from './parts'

const huds = { full: 'full HUD', killfeed: 'kill feed only', crosshair: 'kill feed and crosshair', none: 'no HUD' }
const formats = { h264: 'H.264', prores: 'ProRes 422 HQ' }
const count = (n: number) => (n === 1 ? '1 clip' : `${n} clips`)

/** The game lists the players of a demo in one line: name (SteamID64), name (SteamID64). */
const lines = (note: string) => note.replace(/Players: (?=.*\(7656\d{13}\))/, 'Players:\n').replace(/(\(7656\d{13}\)), /g, '$1\n')

export function Export({ state, filesOver, inert, onMatch }: { state: State; filesOver: boolean; inert: boolean; onMatch: () => void }) {
  const [playing, setPlaying] = useState<string>()
  if (!state.jobs.length) {
    return (
      <main className="welcome" inert={inert}>
        <div className={`drop ${filesOver ? 'over' : ''}`}>
          <h1>No clips yet</h1>
          <p>Choose kills in Match, or drop a job file here.</p>
          <GlassButton size="lg" material="tinted" className="main-action" onClick={onMatch}>Choose kills</GlassButton>
        </div>
      </main>
    )
  }
  const clips = state.jobs.flatMap((j) => j.clips)
  const ready = clips.filter((c) => c.state === 'ready').length
  const failed = clips.filter((c) => c.state === 'failed').length
  const left = clips.length - ready
  const title = state.rendering
    ? `Rendering, ${ready} of ${clips.length} ready`
    : failed
      ? `${count(failed)} failed`
      : left ? `${count(left)} to render` : 'All clips are ready'
  const seconds = clips.reduce((sum, c) => sum + c.seconds, 0)

  return (
    <main className="export" inert={inert}>
      <section className={filesOver ? 'over' : ''}>
        <h1 aria-live="polite">{title}</h1>
        <div className="jobs">
          {state.jobs.map((job) => (
            <section key={job.id}>
              <h2>{job.name} <span>{job.map}, {job.width} x {job.height}, {job.fps} fps, {formats[job.preset]}</span></h2>
              <ol>
                {job.clips.map((clip) => (
                  <Row key={clip.number} job={job} clip={clip} rendering={state.rendering} playing={playing === clip.output} onPlay={(on) => setPlaying(on ? clip.output : undefined)} />
                ))}
              </ol>
            </section>
          ))}
        </div>
      </section>
      <GlassCard className="panel rounded-[22px]">
        <div className="scroll">
          <h2>{count(clips.length)}, {seconds.toFixed(0)} s of video</h2>
          {(state.demo || state.jobs.some((j) => j.made)) && <Settings state={state} />}
          {!state.rendering && left > 0 && <DisplayNotice state={state} />}
          {state.rendering ? (
            <SwapButton key="stop" className="wide" disabled={state.stopping} onClick={backend.stop}>{state.stopping ? 'Stopping' : 'Stop'}</SwapButton>
          ) : left > 0 && (
            <SwapButton key="render" material="tinted" className="wide main-action" onClick={backend.render}>
              {failed === left && failed ? 'Try again' : `Render ${count(left)}`}
            </SwapButton>
          )}
          <GlassButton size="lg" className="wide" onClick={backend.openJobs}>Add job files</GlassButton>
          <p className="note">
            {state.rendering
              ? 'Leave the game window alone while it records. You can add more clips. Finished clips stay if you stop.'
              : left ? 'The game opens by itself and closes when it is done.' : 'Play the clips here, or drag them into your editor.'}
          </p>
        </div>
      </GlassCard>
    </main>
  )
}

/** The window of the game may need more room than the display has now. */
function DisplayNotice({ state }: { state: State }) {
  const [changes, setChanges] = useState(false)
  const { change_display } = state.settings
  const sizes = state.jobs.map((j) => `${j.width} x ${j.height} ${j.clips.some((c) => c.state !== 'ready')}`).join()
  useEffect(() => {
    let old = false
    backend.changesDisplay().then((changes) => { if (!old) setChanges(changes) })
    return () => { old = true }
  }, [sizes, change_display])
  return (
    <>
      <Check label="Fit the display to large videos" value={change_display} onChange={(change_display) => backend.changeSettings({ change_display })} />
      {changes && <p className="note" role="status">This size does not fit your display. While the clips are rendered, everything on it looks smaller. Then it changes back by itself.</p>}
    </>
  )
}

/** For clips made from a demo. Job files from elsewhere have their own. */
function Settings({ state }: { state: State }) {
  const { clips } = state.settings
  const change = (part: Partial<ClipSettings>) => backend.changeSettings({ clips: part })
  return (
    <fieldset className="settings" disabled={state.rendering}>
      <legend>{state.jobs.some((j) => !j.made) ? 'For clips from Match. Job files keep their own settings.' : 'For all clips that are not recorded yet'}</legend>
      <Choice label="Made for" value={clips.preset} onChange={(preset) => change({ preset })} options={[['prores', 'Editing'], ['h264', 'Sharing']]} />
      <p>{clips.preset === 'prores' ? 'ProRes 422 HQ, .mov. Large files that cut smoothly in every editor.' : 'H.264, .mp4. Small files for sending and uploading.'}</p>
      {clips.preset === 'h264' && <Choice label="Quality" value={clips.crf} onChange={(crf) => change({ crf })} options={[[23, 'Small file'], [16, 'High'], [12, 'Highest']]} />}
      <Choice label="Your timeline" value={clips.fps} onChange={(fps) => change({ fps })} options={[[24, '24 fps'], [30, '30 fps'], [60, '60 fps']]} />
      <PictureSize width={clips.width} height={clips.height} onChange={change} />
      <PathField label="Save in" path={state.clipFolder} onChoose={backend.chooseClipFolder}>
        {clips.folder && <button type="button" className="link" onClick={() => change({ folder: null })}>Use the usual folder</button>}
      </PathField>
      <details className="more">
        <summary>Kill feed, sounds, game settings</summary>
        <fieldset className="checks">
          <legend>Kill feed</legend>
          <Check label="Only the kills of the clip’s player" value={clips.own_kills} onChange={(own_kills) => change({ own_kills })} />
          <Check label="Kills stay until the end" value={clips.keep_kills} onChange={(keep_kills) => change({ keep_kills })} />
        </fieldset>
        <MutedSounds value={clips.mute} onChange={(mute) => change({ mute })} />
        <TextField label="Game settings, one in each line" lines={3} placeholder="viewmodel_fov 68" value={clips.game_settings} onChange={(game_settings) => change({ game_settings })} />
      </details>
    </fieldset>
  )
}

function Row({ job, clip, rendering, playing, onPlay }: { job: Job; clip: Clip; rendering: boolean; playing: boolean; onPlay: (on: boolean) => void }) {
  const video = useVideo(job.id, clip)
  const pressed = useRef<{ x: number; y: number }>(undefined)
  const { state } = clip
  return (
    <li
      className={state}
      onMouseDown={(e) => { if (state === 'ready' && !(e.target as Element).closest('button, video[controls], .what-note')) pressed.current = { x: e.clientX, y: e.clientY } }}
      onMouseUp={() => { pressed.current = undefined }}
      onMouseMove={(e) => {
        const from = pressed.current
        if (!from || e.buttons !== 1 || Math.hypot(e.clientX - from.x, e.clientY - from.y) < 5) return
        pressed.current = undefined
        backend.drag(job.id, clip.number)
      }}
    >
      <div className="thumb">
        {video && <video key={video} src={`${video}#t=0.1`} preload="metadata" muted playsInline />}
        {video && <button type="button" aria-label={playing ? `Close ${clip.name}` : `Play ${clip.name}`} onClick={() => onPlay(!playing)}><Icon name={playing ? 'close' : 'play'} /></button>}
      </div>
      <div className="what">
        <strong title={clip.output}>{clip.name}</strong>
        <span>{clip.camera ? 'Camera path' : 'Player’s view'}, {huds[clip.hud]}{clip.slow > 1 && `, ${clip.slow}x slower`}{clip.layers.length > 0 && `, layers: ${clip.layers.map(labelOf).join(', ')}`}</span>
        {state === 'now' && <div className="progress" role="progressbar" aria-label={`Recording ${clip.name}`} aria-valuenow={Math.round(clip.share * 100)}><i style={{ width: `${clip.share * 100}%` }} /></div>}
      </div>
      <span className="number">{clip.seconds.toFixed(1)} s</span>
      <span className="status">
        {state === 'ready' && <><Icon name="grip" />Drag into your editor</>}
        {state === 'waiting' && 'Waiting'}
        {state === 'failed' && 'Failed'}
        {state === 'now' && (clip.share ? `${Math.round(clip.share * 100)} %` : 'Getting ready')}
      </span>
      <div className="actions">
        {state === 'ready' && <button type="button" className="round" aria-label={`Show ${clip.name} in its folder`} title="Show in its folder" onClick={() => backend.showInFolder(job.id, clip.number)}><Icon name="folder" /></button>}
        <button type="button" className="round" aria-label={`Remove ${clip.name} from the list`} title="Remove from the list" disabled={rendering && state !== 'ready'} onClick={() => backend.removeClip(job.id, clip.number)}><Icon name="close" /></button>
      </div>
      {clip.note && <p className="what-note">{lines(clip.note)}</p>}
      {playing && video && <video className="player" src={video} controls autoPlay playsInline />}
    </li>
  )
}
