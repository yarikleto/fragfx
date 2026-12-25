// Small controls that several places use.
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { useEffect, useRef, type ComponentProps, type ReactNode } from 'react'

/** A button that takes the place of its opposite, such as Stop after Render. The second half of a double click does nothing. */
export function SwapButton({ onClick, ...props }: Omit<ComponentProps<typeof GlassButton>, 'onClick'> & { onClick: () => void }) {
  const shown = useRef(0)
  useEffect(() => { shown.current = performance.now() }, [])
  return <GlassButton size="lg" {...props} onClick={() => { if (performance.now() - shown.current > 500) onClick() }} />
}

export function Choice<T extends string>({ label, value, options, onChange }: {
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
            <span>{text}</span>
          </label>
        ))}
      </div>
    </fieldset>
  )
}

const icons = {
  play: <path d="M5 3.2v9.6l8-4.8z" fill="currentColor" stroke="none" />,
  close: <path d="M4 4l8 8M12 4l-8 8" />,
  folder: <path d="M1.8 12.5v-9h4l1.5 1.8h6.9v7.2z" />,
  grip: <path d="M6 3.5v.01M10 3.5v.01M6 8v.01M10 8v.01M6 12.5v.01M10 12.5v.01" strokeWidth="2" />,
} satisfies Record<string, ReactNode>

export const Icon = ({ name }: { name: keyof typeof icons }) => (
  <svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true" fill="none" stroke="currentColor" strokeWidth="1.6" strokeLinecap="round" strokeLinejoin="round">
    {icons[name]}
  </svg>
)
