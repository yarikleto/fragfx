// Small controls that several places use.
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useEffect, useLayoutEffect, useRef, useState, type ComponentProps, type CSSProperties, type ReactNode } from 'react'
import { createPortal } from 'react-dom'
import type { Hud, Sound } from './backend'

/** A button that takes the place of its opposite, such as Stop after Render. The second half of a double click does nothing. */
export function SwapButton({ onClick, ...props }: Omit<ComponentProps<typeof GlassButton>, 'onClick'> & { onClick: () => void }) {
  const shown = useRef(0)
  useEffect(() => { shown.current = performance.now() }, [])
  return <GlassButton size="lg" {...props} onClick={() => { if (performance.now() - shown.current > 500) onClick() }} />
}

export function Choice<T extends string | number>({ label, value, options, onChange }: {
  label: string
  value: T
  options: [T, string][]
  onChange: (value: T) => void
}) {
  return (
    <fieldset className="choice">
      <legend>{label}</legend>
      <div>
        {options.map(([v, text]) => (
          <label key={v}>
            <input type="radio" name={label} checked={v === value} onChange={() => onChange(v)} />
            <span className={v === value ? 'on' : undefined}>{text}</span>
          </label>
        ))}
      </div>
    </fieldset>
  )
}

export function HudChoice({ value, onChange }: { value: Hud; onChange: (value: Hud) => void }) {
  return <Choice label="HUD" value={value} onChange={onChange} options={[['full', 'Full'], ['killfeed', 'Kill feed'], ['crosshair', 'Crosshair'], ['none', 'None']]} />
}

export function Check({ label, value, disabled, control, onChange }: { label: string; value: boolean; disabled?: boolean; control?: string; onChange: (value: boolean) => void }) {
  return (
    <label className="check">
      <input type="checkbox" data-control={control} checked={value} disabled={disabled} onChange={(e) => onChange(e.target.checked)} />
      {label}
    </label>
  )
}

const sounds: [Sound, string][] = [['radio', 'Radio messages'], ['announcer', 'Announcer'], ['music', 'Music'], ['voice', 'Voice chat']]

export function MutedSounds({ value, onChange }: { value: readonly Sound[]; onChange: (value: Sound[]) => void }) {
  return (
    <fieldset className="checks">
      <legend>Mute</legend>
      {sounds.map(([sound, label]) => (
        <Check key={sound} label={label} value={value.includes(sound)} onChange={(on) => onChange(on ? [...value, sound] : value.filter((s) => s !== sound))} />
      ))}
    </fieldset>
  )
}

/** Saved when the user is done typing, not after each letter. */
export function TextField({ label, value, placeholder, lines, onChange }: { label: string; value: string; placeholder: string; lines?: number; onChange: (value: string) => void }) {
  const [text, setText] = useState(value)
  useEffect(() => setText(value), [value])
  const save = () => text !== value && onChange(text)
  const last = useRef(save)
  last.current = save
  useEffect(() => () => void last.current(), []) // the panel can close before the field loses the focus
  const field = { placeholder, spellCheck: false, autoCorrect: 'off', autoCapitalize: 'off', value: text, onBlur: save }
  return (
    <label className="field">
      <span>{label}</span>
      {lines
        ? <textarea rows={lines} {...field} onChange={(e) => setText(e.target.value)} />
        : <input {...field} onChange={(e) => setText(e.target.value)} onKeyDown={(e) => e.key === 'Enter' && save()} />}
    </label>
  )
}

/** Follows the mouse at once, but tells the value only when it rests, because each change is saved. live: tells it at once. */
export function Slider({ label, value, min, max, step, unit, live, control, onChange }: {
  label: string
  value: number
  min: number
  max: number
  step: number
  unit: string
  live?: boolean
  /** Its name for the command search. */
  control?: string
  onChange: (value: number) => void
}) {
  const [at, setAt] = useState(value)
  const timer = useRef<ReturnType<typeof setTimeout>>(undefined)
  const changing = useRef(0)
  useEffect(() => {
    // Values that come back while the user still moves the slider are old.
    const wait = live ? changing.current + 400 - performance.now() : 0
    if (wait <= 0) return setAt(value)
    const later = setTimeout(() => setAt(value), wait)
    return () => clearTimeout(later)
  }, [value, live])
  const tell = (now: number) => {
    clearTimeout(timer.current)
    if (now !== value) onChange(now)
  }
  return (
    <label className="slider">
      <span>{label}</span>
      <output>{at.toFixed(step < 1 ? 1 : 0)}{unit === '°' ? unit : ` ${unit}`}</output>
      <input
        type="range" data-control={control} min={min} max={max} step={step} value={at}
        style={{ '--at': `${((at - min) / (max - min)) * 100}%` } as CSSProperties}
        onChange={(e) => {
          const now = +e.target.value
          setAt(now)
          changing.current = performance.now()
          if (live) return onChange(now)
          clearTimeout(timer.current)
          timer.current = setTimeout(() => tell(now), 150)
        }}
        onPointerUp={(e) => { if (!live) tell(+e.currentTarget.value) }}
        onBlur={(e) => { if (!live) tell(+e.currentTarget.value) }}
      />
    </label>
  )
}

/** Keeps the keyboard inside, also from what the window belongs to in React, and gives the focus back when it closes. */
export function Window({ label, onClose, children }: { label: string; onClose: () => void; children: ReactNode }) {
  const dialog = useRef<HTMLDialogElement>(null)
  useLayoutEffect(() => {
    const now = dialog.current!
    now.showModal()
    return () => now.close()
  }, [])
  return createPortal(
    <dialog ref={dialog} className="window" aria-label={label} onKeyDown={(e) => e.stopPropagation()} onCancel={(e) => { e.preventDefault(); onClose() }}>
      <GlassCard tintAmount="tinted" className="editor rounded-[22px]">{children}</GlassCard>
    </dialog>,
    document.body,
  )
}

const sizes = [[1280, 720], [1920, 1080], [2560, 1440], [3840, 2160]]

export function PictureSize({ width, height, onChange }: { width: number; height: number; onChange: (size: { width: number; height: number }) => void }) {
  const size = `${width} x ${height}`
  const known = sizes.map(([w, h]) => `${w} x ${h}`)
  return (
    <label className="field">
      <span>Picture size</span>
      <select value={size} onChange={(e) => { const [width, height] = e.target.value.split(' x ').map(Number); onChange({ width, height }) }}>
        {(known.includes(size) ? known : [size, ...known]).map((s) => <option key={s}>{s}</option>)}
      </select>
    </label>
  )
}

/** A file path. Its button chooses another one. */
export function PathField({ label, path, onChoose, children }: { label: string; path: string; onChoose: () => void; children?: ReactNode }) {
  return (
    <div className="field">
      <span>{label}</span>
      <button type="button" className="path" title={path} onClick={onChoose}><bdi>{path}</bdi></button>
      {children}
    </div>
  )
}

const icons = {
  play: <path d="M5 3.2v9.6l8-4.8z" fill="currentColor" stroke="none" />,
  pause: <path d="M4.5 3.5v9M11.5 3.5v9" strokeWidth="2.6" />,
  previous: <path d="M12.5 3.5L6 8l6.5 4.5zM3.8 3.5v9" />,
  next: <path d="M3.5 3.5L10 8l-6.5 4.5zM12.2 3.5v9" />,
  back: <path d="M10 3L5 8l5 5" />,
  undo: <path d="M5.5 3L2.5 6l3 3M2.5 6h7a3.7 3.7 0 010 7.4H6" />,
  search: <path d="M7 12A5 5 0 107 2a5 5 0 000 10zM10.6 10.6L14 14" />,
  close: <path d="M4 4l8 8M12 4l-8 8" />,
  folder: <path d="M1.8 12.5v-9h4l1.5 1.8h6.9v7.2z" />,
  grip: <path d="M6 3.5v.01M10 3.5v.01M6 8v.01M10 8v.01M6 12.5v.01M10 12.5v.01" strokeWidth="2" />,
  eye: <><path d="M1.5 8S4 3.5 8 3.5 14.5 8 14.5 8 12 12.5 8 12.5 1.5 8 1.5 8z" /><circle cx="8" cy="8" r="2" /></>,
  settings: <><path d="M2 5h6M12 5h2M2 11h2M8 11h6" /><circle cx="10" cy="5" r="1.8" /><circle cx="6" cy="11" r="1.8" /></>,
  headshot: <><circle cx="8" cy="8" r="4.2" /><path d="M8 1v4M8 11v4M1 8h4M11 8h4" /></>,
} satisfies Record<string, ReactNode>

export const Icon = ({ name }: { name: keyof typeof icons }) => (
  <svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true" fill="none" stroke="currentColor" strokeWidth="1.6" strokeLinecap="round" strokeLinejoin="round">
    {icons[name]}
  </svg>
)
