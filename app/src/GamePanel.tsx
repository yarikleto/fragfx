import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useEffect, useRef, useState } from 'react'
import { backend, type Settings, type State } from './backend'
import { Choice, SwapButton } from './parts'

const sizes = [[1280, 720], [1920, 1080], [2560, 1440], [3840, 2160]]

export function GamePanel({ state, problems, onClose }: { state: State; problems: State['checks']; onClose: () => void }) {
  const { settings } = state
  const change = (part: Partial<Settings>) => backend.changeSettings(part)
  const size = `${settings.width} x ${settings.height}`
  const known = sizes.map(([w, h]) => `${w} x ${h}`)
  // ffmpeg is needed for recording only.
  const blocked = problems.some((p) => p.name !== 'ffmpeg')

  const panel = useRef<HTMLDivElement>(null)
  useEffect(() => { panel.current?.querySelector<HTMLElement>('[role=dialog]')?.focus() }, [])

  return (
    <div ref={panel}>
      <div className="shade" onClick={onClose} />
      <GlassCard role="dialog" tabIndex={-1} aria-label="CS:GO" tintAmount="tinted" className="game rounded-[22px] p-5">
        {problems.map((p) => (
          <div key={p.name} className="problem">
            <strong>{p.name}</strong>
            <p>{p.text}</p>
            {p.name === 'Steam' && <button type="button" className="link" onClick={() => backend.open('steam')}>Open Steam</button>}
            {(p.name === 'ffmpeg' || p.name === 'Rosetta') && <button type="button" className="link" onClick={() => backend.open('help')}>Show me how</button>}
          </div>
        ))}
        {!problems.length && <p className="ready">Everything that FragFX needs is there.</p>}
        <div className="field">
          <span>Game folder</span>
          <button type="button" className="path" title={state.gameDir} onClick={backend.chooseGameFolder}><bdi>{state.gameDir}</bdi></button>
          {settings.game_dir && <button type="button" className="link" onClick={() => change({ game_dir: null })}>Use Steam’s usual folder</button>}
        </div>
        <label className="field">
          <span>Picture size</span>
          <select value={size} onChange={(e) => { const [width, height] = e.target.value.split(' x ').map(Number); change({ width, height }) }}>
            {(known.includes(size) ? known : [size, ...known]).map((s) => <option key={s}>{s}</option>)}
          </select>
        </label>
        <Choice label="Show as" value={settings.full_screen ? 'full' : 'window'} onChange={(v) => change({ full_screen: v === 'full' })} options={[['window', 'Window'], ['full', 'Full screen']]} />
        <GameOptions value={settings.game_options} onChange={(game_options) => change({ game_options })} />
        {state.game === 'other' ? (
          <p className="ready">CS:GO is open, but not from here. Close it in the game first.</p>
        ) : state.game !== 'off' ? (
          <SwapButton key="close" className="wide" disabled={state.game === 'closing'} onClick={backend.closeGame}>{state.game === 'closing' ? 'Closing CS:GO' : 'Close CS:GO'}</SwapButton>
        ) : (
          <SwapButton key="start" material="tinted" className="wide main-action" disabled={blocked || state.rendering} onClick={backend.startGame}>Start CS:GO</SwapButton>
        )}
        <p className="note">Always starts with -insecure, for demos and movies only. Your normal CS:GO stays as it is.</p>
        <label className="check">
          <input type="checkbox" checked={settings.look_for_updates} onChange={(e) => change({ look_for_updates: e.target.checked })} />
          Tell me about new FragFX versions
        </label>
      </GlassCard>
    </div>
  )
}

/** Saved when the user is done typing, not after each letter. */
function GameOptions({ value, onChange }: { value: string; onChange: (value: string) => void }) {
  const [text, setText] = useState(value)
  useEffect(() => setText(value), [value])
  const save = () => text !== value && onChange(text)
  const last = useRef(save)
  last.current = save
  useEffect(() => () => void last.current(), []) // the panel can close before the field loses the focus
  return (
    <label className="field">
      <span>More game options</span>
      <input placeholder="+exec movie.cfg" spellCheck={false} autoCorrect="off" autoCapitalize="off" value={text} onChange={(e) => setText(e.target.value)} onBlur={save} onKeyDown={(e) => e.key === 'Enter' && save()} />
    </label>
  )
}
