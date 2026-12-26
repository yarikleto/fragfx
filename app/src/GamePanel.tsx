import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useEffect, useRef } from 'react'
import { backend, type Settings, type State } from './backend'
import { useStudio } from './studio-state'
import { Check, Choice, PathField, PictureSize, SwapButton, TextField } from './parts'

export function GamePanel({ state, problems, onClose }: { state: State; problems: State['checks']; onClose: () => void }) {
  const { settings } = state
  const change = (part: Partial<Settings>) => backend.changeSettings(part)
  // ffmpeg is needed for recording only.
  const blocked = problems.some((p) => p.name !== 'ffmpeg')

  const connected = useStudio((s) => s.link === 'on')

  const panel = useRef<HTMLDivElement>(null)
  useEffect(() => { panel.current?.querySelector<HTMLElement>('[role=dialog]')?.focus() }, [])

  return (
    <div ref={panel}>
      <div className="shade" onClick={onClose} />
      <GlassCard role="dialog" tabIndex={-1} aria-label="CS:GO" tintAmount="tinted" className="panel game rounded-[22px]">
        <div className="scroll">
          {problems.map((p) => (
            <div key={p.name} className="problem">
              <strong>{p.name}</strong>
              <p>{p.text}</p>
              {p.name === 'Steam' && <button type="button" className="link" onClick={() => backend.open('steam')}>Open Steam</button>}
              {(p.name === 'ffmpeg' || p.name === 'Rosetta') && <button type="button" className="link" onClick={() => backend.open('help')}>Show me how</button>}
            </div>
          ))}
          {!problems.length && <p className="ready">Everything that FragFX needs is there.</p>}
          <PathField label="Game folder" path={state.gameDir} onChoose={backend.chooseGameFolder}>
            {settings.game_dir && <button type="button" className="link" onClick={() => change({ game_dir: null })}>Use Steam’s usual folder</button>}
          </PathField>
          <PictureSize width={settings.width} height={settings.height} onChange={change} />
          <Choice label="Show as" value={settings.full_screen ? 'full' : 'window'} onChange={(v) => change({ full_screen: v === 'full' })} options={[['window', 'Window'], ['full', 'Full screen']]} />
          <TextField label="More game options" placeholder="+exec movie.cfg" value={settings.game_options} onChange={(game_options) => change({ game_options })} />
          {state.game === 'other' && !connected ? (
            <p className="ready">CS:GO is open, but not from here. Close it in the game first.</p>
          ) : state.game !== 'off' ? (
            <SwapButton key="close" className="wide" disabled={state.game === 'closing'} onClick={backend.closeGame}>{state.game === 'closing' ? 'Closing CS:GO' : 'Close CS:GO'}</SwapButton>
          ) : (
            <SwapButton key="start" material="tinted" className="wide main-action" disabled={blocked || state.rendering} onClick={backend.startGame}>Start CS:GO</SwapButton>
          )}
          <p className="note">Always starts with -insecure, for demos and movies only. Your normal CS:GO stays as it is.</p>
          <Check label="Tell me about new FragFX versions" value={settings.look_for_updates} onChange={(look_for_updates) => change({ look_for_updates })} />
          <p className="note" data-control="version" tabIndex={-1}>FragFX {state.version}{connected && ', connected to the game'}</p>
        </div>
      </GlassCard>
    </div>
  )
}
