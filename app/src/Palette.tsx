// Finds every command by what it does, by our name or by HLAE's.
import commands from 'virtual:commands'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useMemo, useState } from 'react'
import type { Place } from './App'
import { controls } from './controls'

type Entry = { title: string; detail: string; words: string; to?: { place: Place | 'game'; control: string } }

const places = { match: 'Match', studio: 'Studio', export: 'Export', game: 'CS:GO' }
const ours: Entry[] = Object.entries(controls).map(([control, { title, place, does, ...more }]) => {
  const uses = commands.ours.filter((c) => (does as readonly string[]).includes(c.command))
  const theirs = commands.hlae.filter((c) => uses.some((u) => u.command === c.available)).map((c) => c.command)
  const names = [...new Set([...does.map((d) => d.split(' ').slice(0, 2).join(' ')), ...theirs, ...('hlae' in more ? more.hlae : [])])]
  return { title, detail: names.join(', '), words: uses.map((u) => u.text).join(' '), to: { place, control } }
})
const missing: Entry[] = commands.missing.map((c) => ({ title: c.name, detail: c.text, words: '' }))
const all = [...ours, ...missing]

export function Palette({ onGo, onClose }: { onGo: (place: Place | 'game', control: string) => void; onClose: () => void }) {
  const [text, setText] = useState('')
  const [index, setIndex] = useState(0)
  const found = useMemo(() => {
    const wanted = text.toLowerCase().split(/\s+/).filter(Boolean)
    if (!wanted.length) return ours
    const rank = (e: Entry) => {
      const title = e.title.toLowerCase()
      return +!e.to * 4 + (title.startsWith(wanted[0]) ? 0 : title.includes(wanted[0]) ? 1 : e.detail.toLowerCase().includes(wanted[0]) ? 2 : 3)
    }
    return all.filter((e) => wanted.every((w) => `${e.title} ${e.detail} ${e.words}`.toLowerCase().includes(w))).sort((a, b) => rank(a) - rank(b)).slice(0, 30)
  }, [text])
  const go = (e?: Entry) => e?.to && onGo(e.to.place, e.to.control)
  return (
    <>
      <div className="shade" onClick={onClose} />
      <GlassCard role="dialog" aria-label="Find a command" tintAmount="tinted" className="palette rounded-[22px]">
        <input
          autoFocus role="combobox" aria-expanded aria-controls="found" aria-activedescendant={found.length ? `found-${index}` : undefined}
          placeholder="Camera, kill feed, mirv_campath" aria-label="Find a command" spellCheck={false} autoCorrect="off" autoCapitalize="off"
          value={text}
          onChange={(e) => { setText(e.target.value); setIndex(0) }}
          onBlur={(e) => e.currentTarget.focus()}
          onKeyDown={(e) => {
            const way = { ArrowDown: 1, ArrowUp: -1 }[e.key]
            if (way) {
              e.preventDefault()
              const next = Math.max(0, Math.min(found.length - 1, index + way))
              setIndex(next)
              document.getElementById(`found-${next}`)?.scrollIntoView({ block: 'nearest' })
            }
            if (e.key === 'Enter') go(found[index])
            if (e.key === 'Escape') onClose()
          }}
        />
        <ul id="found" role="listbox" aria-label="Commands">
          {found.map((e, i) => (
            <li key={e.title} id={`found-${i}`} role="option" aria-selected={i === index} aria-disabled={!e.to} className={i === index ? 'at' : ''}
              onMouseMove={() => setIndex(i)} onMouseDown={(event) => event.preventDefault()} onClick={() => go(e)}>
              <strong>{e.title}</strong><span>{e.detail}</span>
              <em>{e.to ? places[e.to.place] : 'In progress'}</em>
            </li>
          ))}
        </ul>
        {!found.length && <p className="empty">No command like this. Try another word, or the HLAE name, such as mirv_streams.</p>}
      </GlassCard>
    </>
  )
}
