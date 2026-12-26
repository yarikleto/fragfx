import logo from '@ui/logo.svg'
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassTabs } from '@ui/liquid-glass/glass-tabs'
import { useEffect, useRef, useState } from 'react'
import { backend, useBackend, useMatch, type State } from './backend'
import { Export } from './Export'
import { GamePanel } from './GamePanel'
import { MatchView } from './Match'
import { Icon } from './parts'
import { useNewerVersion } from './updates'

export function App() {
  const { state, filesOver } = useBackend()
  const [panel, setPanel] = useState(false)
  const [place, setPlace] = useState<'match' | 'export'>()
  const match = useMatch(state?.demo?.id)
  const newer = useNewerVersion(state?.version, state?.settings.look_for_updates)

  useEffect(() => {
    addEventListener('focus', backend.check) // the user may have started Steam in the meantime
    return () => removeEventListener('focus', backend.check)
  }, [])
  useEffect(() => {
    if (!panel) return
    const timer = setInterval(backend.check, 3000)
    const onKey = (e: KeyboardEvent) => { if (e.key === 'Escape') { setPanel(false); document.getElementById('game-button')?.focus() } }
    addEventListener('keydown', onKey)
    return () => {
      clearInterval(timer)
      removeEventListener('keydown', onKey)
    }
  }, [panel])

  // What was opened last is shown.
  const demo = state?.demo?.id
  const jobFiles = state?.jobs.filter((j) => !j.made).length ?? 0
  const before = useRef(0)
  useEffect(() => { if (demo !== undefined) setPlace('match') }, [demo])
  useEffect(() => {
    if (jobFiles > before.current) setPlace('export')
    before.current = jobFiles
  }, [jobFiles])
  const tabs = !!state && (!!state.demo || state.jobs.length > 0)
  useEffect(() => {
    if (!tabs) return setPlace(undefined)
    const onKey = (e: KeyboardEvent) => {
      if (!e.metaKey || (e.key !== '1' && e.key !== '2')) return
      e.preventDefault()
      setPlace(e.key === '1' ? 'match' : 'export')
    }
    addEventListener('keydown', onKey)
    return () => removeEventListener('keydown', onKey)
  }, [tabs])

  if (!state) return null
  const at = place ?? (state.jobs.length ? 'export' : 'match')
  const clips = state.jobs.flatMap((j) => j.clips)
  const waiting = clips.filter((c) => c.state !== 'ready').length
  const problems = state.checks.filter((c) => !c.ok)
  const game = { off: problems.length ? 'CS:GO needs attention' : 'CS:GO', on: 'CS:GO is running', closing: 'Closing CS:GO', other: 'CS:GO is running' }[state.game]
  return (
    <div className="app">
      <div className="backdrop" aria-hidden="true"><i /><i /><i /></div>
      <header data-tauri-drag-region>
        <div className="name"><img src={logo} alt="" width="22" height="22" /><strong>Frag<span className="fx">FX</span></strong></div>
        {tabs && (
          <GlassTabs aria-label="Place" value={at} onValueChange={setPlace} options={[{ value: 'match', label: 'Match' }, { value: 'export', label: waiting ? `Export (${waiting})` : 'Export' }]} />
        )}
        <div className="tools">
          {newer && <button type="button" className="link" onClick={() => backend.open('release')}>FragFX {newer} is available</button>}
          <GlassButton id="game-button" size="sm" aria-expanded={panel} onClick={() => setPanel(!panel)}>
            <span className={`dot ${state.game !== 'off' ? 'on' : problems.length ? 'problem-dot' : ''}`} />
            {game}
          </GlassButton>
        </div>
      </header>
      {/* Stays while Export is shown, so that nothing chosen is lost. */}
      {match && <MatchView key={match.demo} match={match.data} name={state.demo!.name} settings={state.settings.clips} clips={clips.length} filesOver={filesOver} inert={panel} hidden={at !== 'match'} onExport={() => setPlace('export')} />}
      {at === 'match' && !state.demo && <Welcome state={state} filesOver={filesOver} inert={panel} />}
      {at === 'export' && <Export state={state} filesOver={filesOver} inert={panel} onMatch={() => setPlace('match')} />}
      {state.reading && <p className="reading" role="status">Reading {state.reading}</p>}
      {panel && <GamePanel state={state} problems={problems} onClose={() => setPanel(false)} />}
      {state.problem && (
        <div className="notice" role="alert">
          <p>{state.problem}</p>
          <button type="button" className="round" aria-label="Close" onClick={backend.closeProblem}><Icon name="close" /></button>
        </div>
      )}
    </div>
  )
}

function Welcome({ state, filesOver, inert }: { state: State; filesOver: boolean; inert: boolean }) {
  const recent = state.settings.recent_demos
  return (
    <main className="welcome" inert={inert}>
      <div className={`drop ${filesOver ? 'over' : ''}`}>
        <h1>Drop a CS:GO demo here</h1>
        <p>FragFX finds the kills, you choose the moments, and the game records them.</p>
        <GlassButton size="lg" material="tinted" className="main-action" onClick={backend.openDemo}>Open a demo</GlassButton>
        <p className="note">
          You can also <button type="button" className="link" onClick={backend.openJobs}>open job files</button>. <button type="button" className="link" onClick={() => backend.open('guide')}>What is a job file?</button>
        </p>
      </div>
      {recent.length > 0 && (
        <section className="recent">
          <h2>Recent demos</h2>
          {recent.map((d, i) => (
            <button key={d.file} type="button" title={d.file} onClick={() => backend.openRecent(i)}>
              <strong>{d.map}</strong><span>{d.score.join(' : ')}</span><span>{d.file.split('/').at(-1)}</span>
            </button>
          ))}
        </section>
      )}
    </main>
  )
}
