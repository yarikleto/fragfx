// Numbers of the game that change its picture, for one layer or for a whole recording.
import { useState } from 'react'

const known: [string, string][] = [
  ['mat_postprocess_enable', 'All color changes at the end'], ['mat_colorcorrection', 'Colors of the map'], ['mat_force_tonemap_scale', 'Brightness, 0 is by itself'],
  ['r_drawdecals', 'Bullet holes and blood'], ['r_drawropes', 'Ropes and cables'], ['fog_enable', 'Fog'], ['r_drawtracers_firstperson', 'Tracers of the own shots'],
]
const most = 16
const read = (text: string) => (text === 'none' ? [] : text.split(',').map((one) => one.split('=') as [string, string]))

export function Variables({ value, note, control, onChange }: { value: string; note: string; /** Its name for the command search. */ control?: string; onChange: (value: string) => void }) {
  const [name, setName] = useState(''), [number, setNumber] = useState('0')
  const all = read(value)
  const write = (next: [string, string][]) => onChange(next.map((one) => one.join('=')).join(',') || 'none')
  const isNumber = (text: string) => text.trim() !== '' && Number.isFinite(+text)
  const problem = name && !/^(mat|r|fog|cl|glow)_[a-z0-9_]*$/.test(name) ? 'Names begin with mat_, r_, fog_, cl_ or glow_.' : !isNumber(number) ? 'The value is a number.' : ''
  const add = () => { write([...all.filter(([n]) => n !== name), [name, String(+number)]]); setName(''); setNumber('0') }
  return (
    <details className="more" data-control={control}>
      <summary>Game variables, advanced{all.length > 0 && ` (${all.length})`}</summary>
      <p className="note">{note}</p>
      <datalist id="variables">{known.map(([n, about]) => <option key={n} value={n}>{about}</option>)}</datalist>
      {all.length > 0 && (
        <ul className="rows">
          {all.map(([n, v]) => <li key={n} className="one-line"><span>{n} = {v}</span><button type="button" className="link" aria-label={`Remove ${n}`} onClick={() => write(all.filter(([other]) => other !== n))}>Remove</button></li>)}
        </ul>
      )}
      {all.length < most ? (
        <form className="variable" onSubmit={(e) => { e.preventDefault(); if (name && !problem) add() }}>
          <input list="variables" aria-label="Name of the variable" placeholder="r_drawdecals" spellCheck={false} autoCorrect="off" autoCapitalize="off" value={name} onChange={(e) => setName(e.target.value.trim())} />
          <input aria-label="Value" inputMode="decimal" value={number} onChange={(e) => setNumber(e.target.value)} />
          <button type="submit" className="link" disabled={!name || !!problem}>Add</button>
        </form>
      ) : <p className="note">There can be {most} at most.</p>}
      {name && problem && <p className="warning" role="status">{problem}</p>}
    </details>
  )
}
