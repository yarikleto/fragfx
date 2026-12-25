import logo from '@ui/logo.svg'
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { useEffect, useState } from 'react'
import { backend, useBackend } from './backend'
import { Export } from './Export'
import { GamePanel } from './GamePanel'
import { Icon } from './parts'
import { useNewerVersion } from './updates'

export function App() {
  const { state, filesOver } = useBackend()
  const [panel, setPanel] = useState(false)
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

  if (!state) return null
  const problems = state.checks.filter((c) => !c.ok)
  const game = { off: problems.length ? 'CS:GO needs attention' : 'CS:GO', on: 'CS:GO is running', closing: 'Closing CS:GO', other: 'CS:GO is running' }[state.game]
  return (
    <div className="app">
      <div className="backdrop" aria-hidden="true"><i /><i /><i /></div>
      <header data-tauri-drag-region>
        <div className="name"><img src={logo} alt="" width="22" height="22" /><strong>Frag<span className="fx">FX</span></strong></div>
        <div className="tools">
          {newer && <button type="button" className="link" onClick={() => backend.open('release')}>FragFX {newer} is available</button>}
          <GlassButton id="game-button" size="sm" aria-expanded={panel} onClick={() => setPanel(!panel)}>
            <span className={`dot ${state.game !== 'off' ? 'on' : problems.length ? 'problem-dot' : ''}`} />
            {game}
          </GlassButton>
        </div>
      </header>
      {state.jobs.length ? <Export state={state} filesOver={filesOver} inert={panel} /> : <Welcome filesOver={filesOver} inert={panel} />}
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

function Welcome({ filesOver, inert }: { filesOver: boolean; inert: boolean }) {
  return (
    <main className="welcome" inert={inert}>
      <div className={`drop ${filesOver ? 'over' : ''}`}>
        <h1>Drop job files here</h1>
        <p>A job file lists the clips to make from a demo. FragFX checks it, and the game records the clips.</p>
        <GlassButton size="lg" material="tinted" className="main-action" onClick={backend.openJobs}>Open job files</GlassButton>
        <button type="button" className="link" onClick={() => backend.open('guide')}>How to write a job file</button>
      </div>
    </main>
  )
}
