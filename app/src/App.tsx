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
    const onKey = (e: KeyboardEvent) => e.key === 'Escape' && setPanel(false)
    addEventListener('keydown', onKey)
    return () => {
      clearInterval(timer)
      removeEventListener('keydown', onKey)
    }
  }, [panel])

  if (!state) return null
  const problems = state.checks.filter((c) => !c.ok)
  return (
    <div className="app">
      <div className="backdrop" aria-hidden="true"><i /><i /><i /></div>
      <header data-tauri-drag-region>
        <div className="name"><img src={logo} alt="" width="22" height="22" /><strong>Frag<span className="fx">FX</span></strong></div>
        <div className="tools">
          {newer && <button type="button" className="link" onClick={() => backend.open('release')}>FragFX {newer} is available</button>}
          <GlassButton size="sm" aria-expanded={panel} onClick={() => setPanel(!panel)}>
            <span className={`dot ${state.gameRuns ? 'on' : problems.length ? 'problem-dot' : ''}`} />
            {state.gameRuns ? 'CS:GO is running' : problems.length ? 'CS:GO needs attention' : 'CS:GO'}
          </GlassButton>
        </div>
      </header>
      {state.jobs.length ? <Export state={state} /> : <Welcome filesOver={filesOver} />}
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

function Welcome({ filesOver }: { filesOver: boolean }) {
  return (
    <main className="welcome">
      <div className={`drop ${filesOver ? 'over' : ''}`}>
        <h1>Drop job files here</h1>
        <p>A job file lists the clips to make from a demo. FragFX checks it, and the game records the clips.</p>
        <GlassButton size="lg" material="tinted" className="main-action" onClick={backend.openJobs}>Open job files</GlassButton>
        <button type="button" className="link" onClick={() => backend.open('guide')}>How to write a job file</button>
      </div>
    </main>
  )
}
