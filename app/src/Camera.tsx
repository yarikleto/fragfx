// The parts of Studio for the free camera, the camera path and the stored views.
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { useRef, useState, type ReactNode } from 'react'
import type { Match } from './backend'
import { Check, Choice, Icon, Slider } from './parts'
import { newStep, noPath, studio, studioDialogs, studioLatest, studioNow, useStudio, type CameraPath, type FlightSetting, type Part, type Point, type StoredView } from './studio-state'
import { clock, roundAt } from './Timeline'

const noViews: Record<string, StoredView> = {}, noSettings: FlightSetting[] = []

/** What would be typed after afx_path and afx_cam. */
const path = (words: string) => studio({ do: 'pathCommand', words })
const fly = (words: string) => studio({ do: 'cameraCommand', words })

const turn = (degrees: number) => ((((degrees + 180) % 360) + 360) % 360) - 180
const short = (value: number) => String(Math.round(value * 100) / 100)
const words = (view: StoredView) => [...view.position, ...view.angles].join(' ')

/** One or more numbers with a button. A field that stays empty keeps its number. */
function Numbers({ label, names, now, unit, action, control, whole, onDo }: {
  label: string
  names: string[]
  now?: readonly number[]
  unit?: string
  action: string
  control: string
  /** All fields must be filled in. */
  whole?: boolean
  onDo: (values: string[]) => Promise<boolean>
}) {
  const [texts, setTexts] = useState<string[]>(names.map(() => ''))
  const filled = texts.filter((t) => t.trim()).length
  const right = texts.every((t) => !t.trim() || Number.isFinite(+t.replace(',', '.')))
  const ready = right && (whole ? filled === names.length : filled > 0)
  const run = async () => {
    if (ready && (await onDo(texts.map((t) => t.trim().replace(',', '.') || '*')))) setTexts(names.map(() => ''))
  }
  return (
    <div className="numbers" role="group" aria-label={label} data-control={control}>
      <span>{label}{unit && `, ${unit}`}</span>
      <div>
        {names.map((name, at) => (
          <input key={name} aria-label={name} title={name} inputMode="decimal" placeholder={now ? short(now[at]) : names.length > 1 ? name : '0'} value={texts[at]}
            onChange={(e) => setTexts(texts.map((t, i) => (i === at ? e.target.value : t)))} onKeyDown={(e) => { if (e.key === 'Enter') run() }} />
        ))}
        <button type="button" className="small" disabled={!ready} onClick={run}>{action}</button>
      </div>
    </div>
  )
}

const Do = ({ control, disabled, title, onClick, children }: { control: string; disabled?: boolean; title?: string; onClick: () => void; children: ReactNode }) => (
  <button type="button" className="small" data-control={control} disabled={disabled} title={title} onClick={onClick}>{children}</button>
)

export function Camera({ match, onRemove, onAdd, onPlayPath }: { match: Match; onRemove: () => void; onAdd: () => void; onPlayPath: () => void }) {
  const camera = useStudio((s) => s.game.camera)
  const shown = useStudio((s) => s.path) ?? noPath
  const fov = useStudio((s) => s.game.fov) ?? 90
  const roll = useStudio((s) => s.game.angles[2]) ?? 0
  const speed = useStudio((s) => s.game.speed) ?? 400
  const plays = useStudio((s) => s.game.camera === 'path' && !s.game.paused)
  const step = useRef({ id: 0, what: '', at: 0 })
  const { points } = shown
  const chosen = points.flatMap((p, at) => (p.selected ? [at] : []))
  const first = points[chosen[0]] as Point | undefined
  const on = camera !== 'off'
  const edit = (what: string, change: (p: Point) => Point) => {
    const now = performance.now(), s = step.current, key = `${what} ${chosen}`
    if (s.what !== key || now - s.at > 1000) s.id = newStep()
    s.what = key
    s.at = now
    studioLatest('path', { do: 'setPath', path: { ...shown, points: points.map((p) => (p.selected ? change(p) : p)) }, step: s.id })
  }
  const heading = !first ? 'Camera now' : chosen.length > 1 ? `${chosen.length} points` : `Point ${chosen[0] + 1} at ${clock((first.tick - (roundAt(match, first.tick)?.start ?? 0)) / match.tickrate)}`
  return (
    <>
      <div className="switch">
        <h2 id="free-camera">Free camera</h2>
        <input type="checkbox" role="switch" data-control="camera" aria-labelledby="free-camera" checked={on} onChange={(e) => studio({ do: 'camera', on: e.target.checked })} />
      </div>
      <p>{on ? <>Click the game window, then fly with WASD and the mouse. <kbd>⌘Tab</kbd> brings you back here.</> : 'The game shows the player’s own view.'}</p>
      <fieldset disabled={!on} className="plain">
        <h3>{heading}</h3>
        <Slider live control="fov" label="Zoom (field of view)" value={first?.fov ?? fov} min={1} max={170} step={1} unit="°"
          onChange={(value) => (first ? edit('fov', (p) => ({ ...p, fov: value })) : studioLatest('fov', { do: 'setCamera', setting: 'fov', value }))} />
        <Slider live control="roll" label="Tilt" value={turn(first?.angles[2] ?? roll)} min={-180} max={180} step={1} unit="°"
          onChange={(value) => (first ? edit('roll', (p) => ({ ...p, angles: [p.angles[0], p.angles[1], value] })) : studioLatest('roll', { do: 'setCamera', setting: 'roll', value }))} />
        <Slider live control="speed" label="Flying speed" value={speed} min={10} max={5000} step={10} unit="" onChange={(value) => studioLatest('speed', { do: 'setCamera', setting: 'speed', value })} />
      </fieldset>
      <Flying />
      <Views free={camera === 'free'} />
      <div className="switch">
        <h2>Camera path</h2>
        <span className="note">{points.length === 1 ? '1 point' : `${points.length} points`}{chosen.length > 0 && `, ${chosen.length} selected`}</span>
      </div>
      <div className="pair">
        <GlassButton size="md" data-control="add-point" onClick={onAdd}>Add point</GlassButton>
        <GlassButton size="md" data-control="play-path" disabled={points.length < 2} onClick={onPlayPath}>{plays ? 'Stop path' : 'Play path'}</GlassButton>
      </div>
      <p className="links">
        <button type="button" className="link" data-control="delete-point" disabled={!first} onClick={onRemove}>{chosen.length > 1 ? 'Delete points' : 'Delete point'}</button>
        <button type="button" className="link" data-control="delete-all" disabled={!points.length} onClick={() => studio({ do: 'setPath', path: { ...shown, points: [], offset: 0 }, step: newStep() })}>Delete all</button>
        <button type="button" className="link" data-control="save-path" disabled={points.length < 2} onClick={() => studioDialogs.save('path', false)}>Save path</button>
        <button type="button" className="link" disabled={points.length < 2} title="An XML file for mirv_campath" onClick={() => studioDialogs.save('path', true)}>Save for HLAE</button>
        <button type="button" className="link" data-control="open-path" title="From FragFX or from HLAE" onClick={() => studioDialogs.open('path')}>Open path</button>
      </p>
      <p className="links" data-control="select">
        <button type="button" className="link" disabled={!points.length} onClick={() => path('select all')}>Select all</button>
        <button type="button" className="link" disabled={!first} onClick={() => path('select none')}>None</button>
        <button type="button" className="link" disabled={!first} onClick={() => path('select invert')}>The others</button>
      </p>
      <Arrange path={shown} chosen={chosen} rate={match.tickrate} />
      <Movement path={shown} />
      <InTheGame />
    </>
  )
}

function Arrange({ path: { points, offset = 0 }, chosen, rate }: { path: CameraPath; chosen: number[]; rate: number }) {
  const views = useStudio((s) => s.views) ?? noViews
  const [from, setFrom] = useState('point'), [to, setTo] = useState('here')
  const changed = chosen.length ? chosen.map((at) => points[at]) : points
  const none = !points.length, lead = chosen[0] ?? 0
  const middle = [0, 1, 2].map((axis) => {
    const all = changed.map((p) => p.position[axis])
    return all.length ? (Math.min(...all) + Math.max(...all)) / 2 : 0
  })
  const seconds = changed.length > 1 ? (changed.at(-1)!.tick - changed[0].tick) / rate : 0
  const signed = (text: string) => (/^[+-]/.test(text) ? text : `+${text}`)
  const what = !chosen.length ? 'the whole path' : chosen.length === 1 ? `point ${lead + 1}` : `${chosen.length} points`
  const viewWords = (name: string) => (views[name] ? words(views[name]) : 'here')
  return (
    <details className="more">
      <summary>Arrange</summary>
      <fieldset className="plain" disabled={none}>
        <h3>Changes {what}</h3>
        <div className="buttons">
          <Do control="move-points" title="The first of these points comes to the playhead" onClick={() => path('move now')}>Start here</Do>
          <Do control="place" title="Their middle comes to the camera" onClick={() => path('place here')}>Move to the camera</Do>
          <Do control="angles" onClick={() => path('angles here')}>Look as now</Do>
          <Do control="point-fov" onClick={() => path('fov here')}>Zoom as now</Do>
        </div>
        <Numbers control="move-points" label="Move in time" unit="seconds" names={['Seconds, negative for earlier']} action="Move" onDo={([s]) => path(`move ${signed(s)}`)} />
        <Numbers control="length" label="Length" unit="seconds" names={['Seconds']} now={[seconds]} action="Set" onDo={([s]) => path(`length ${s}`)} />
        <Numbers control="place" label="Middle" names={['x', 'y', 'z']} now={middle} action="Set" onDo={(v) => path(`place ${v.join(' ')}`)} />
        <Numbers control="angles" label="Direction" names={['Down', 'Left', 'Tilt']} now={changed[0]?.angles} action="Set" onDo={(v) => path(`angles ${v.join(' ')}`)} />
        <Numbers control="turn" label="Turn around the middle" unit="degrees" names={['Down', 'Left', 'Tilt']} action="Turn"
          onDo={(v) => path(`turn ${v.map((n) => (n === '*' ? '0' : n)).join(' ')}`)} />
        <div className="numbers" role="group" aria-label="Fit to another view" data-control="fit">
          <span>Fit without changing the shape</span>
          <div>
            <select aria-label="From" value={from} onChange={(e) => setFrom(e.target.value)}>
              <option value="point">Point {lead + 1}</option>
              {Object.keys(views).map((name) => <option key={name} value={`view ${name}`}>{name}</option>)}
            </select>
            <span>to</span>
            <select aria-label="To" value={to} onChange={(e) => setTo(e.target.value)}>
              <option value="here">Camera now</option>
              {Object.keys(views).map((name) => <option key={name} value={`view ${name}`}>{name}</option>)}
            </select>
            <button type="button" className="small" onClick={() => path(`anchor ${from === 'point' ? lead + 1 : viewWords(from.slice(5))} ${to === 'here' ? 'here' : viewWords(to.slice(5))}`)}>Fit</button>
          </div>
        </div>
        <div className="shift" data-control="shift">
          <h3>Shift the whole path{offset !== 0 && `: ${offset > 0 ? '+' : ''}${short(offset / rate)} s`}</h3>
          <div className="buttons">
            <Do control="shift" onClick={() => path(`offset now#${lead + 1}`)}>Point {lead + 1} is now</Do>
            <Do control="shift" disabled={offset === 0} onClick={() => path('offset none')}>Take the shift back</Do>
          </div>
          <Numbers control="shift" label="Shift by" unit="seconds" names={['Seconds, negative for earlier']} action="Shift" onDo={([s]) => path(`offset ${signed(s)}`)} />
        </div>
      </fieldset>
    </details>
  )
}

const parts: [Part, string][] = [['position', 'Position'], ['angles', 'Direction'], ['fov', 'Zoom']]

function Movement({ path: { smooth, hold = true } }: { path: CameraPath }) {
  return (
    <details className="more">
      <summary>Movement</summary>
      <div className="plain" data-control="smooth">
        {parts.map(([part, label]) => (
          <Choice key={part} label={label} value={smooth?.[part] ?? 'curve'} options={[['curve', 'Curved'], ['line', 'Straight']]} onChange={(way) => path(`smooth ${part} ${way}`)} />
        ))}
        <Check control="hold" label="Stay at the first and last point" value={hold} onChange={(on) => path(`hold ${on ? 'on' : 'off'}`)} />
        {!hold && <p className="note">Before and after the path the game shows the player’s view.</p>}
      </div>
    </details>
  )
}

const sizes: [number, string][] = [[0, 'None'], [16, 'Small'], [24, 'Medium'], [40, 'Large'], [80, 'Very large']]

function InTheGame() {
  const on = useStudio((s) => s.game.drawing?.on) ?? false
  const axes = useStudio((s) => s.game.drawing?.axes) ?? false
  const cameras = useStudio((s) => s.game.drawing?.cameras) ?? true
  const numbers = useStudio((s) => s.game.drawing?.numbers) ?? 24
  const all = sizes.some(([size]) => size === numbers) ? sizes : [...sizes, [numbers, `${numbers}`] as [number, string]]
  return (
    <details className="more">
      <summary>In the game</summary>
      <div className="plain" data-control="draw">
        <Check label="Draw the path" value={on} onChange={(on) => path(`draw ${on ? 'on' : 'off'}`)} />
        <Check label="Cameras" value={cameras} disabled={!on} onChange={(on) => path(`draw cameras ${on ? 'on' : 'off'}`)} />
        <Check label="Axes" value={axes} disabled={!on} onChange={(on) => path(`draw axes ${on ? 'on' : 'off'}`)} />
        <label className="field">
          <span>Numbers</span>
          <select value={numbers} disabled={!on} onChange={(e) => path(`draw numbers ${+e.target.value || 'off'}`)}>
            {all.map(([size, label]) => <option key={size} value={size}>{label}</option>)}
          </select>
        </label>
        <p className="note">You see it behind walls too, but not while the path plays. It is never in a recording.</p>
      </div>
    </details>
  )
}

const settingNames: Record<string, string> = {
  'smooth-move': 'Smooth: movement, s', 'smooth-turn': 'Smooth: direction, s', 'smooth-zoom': 'Smooth: zoom, s', keys: 'All keys', mouse: 'All of the mouse',
  'key-forward': 'W', 'key-back': 'S', 'key-left': 'A', 'key-right': 'D', 'key-up': 'Space', 'key-down': 'C',
  'key-look-up': 'Arrow up, ° a second', 'key-look-down': 'Arrow down, ° a second', 'key-look-left': 'Arrow left, ° a second', 'key-look-right': 'Arrow right, ° a second',
  'key-roll-left': 'Q, ° a second', 'key-roll-right': 'E, ° a second', 'key-zoom-in': 'R, ° a second', 'key-zoom-out': 'F, ° a second',
  'mouse-turn': 'Mouse sideways', 'mouse-look': 'Mouse up and down', 'mouse-forward': 'Button: forward', 'mouse-back': 'Button: back', 'mouse-left': 'Button: left',
  'mouse-right': 'Button: right', 'mouse-up': 'Button: up', 'mouse-down': 'Button: down', 'mouse-zoom-in': 'Wheel: zoom in, °', 'mouse-zoom-out': 'Wheel: zoom out, °', 'wheel-step': 'Wheel: speed step',
}

function Setting({ setting: { name, value, usual, least, most } }: { setting: FlightSetting }) {
  const [text, setText] = useState<string>()
  const save = async () => {
    if (text !== undefined && text.trim() !== value) await fly(`set ${name} ${text.trim().replace(',', '.') || 'default'}`)
    setText(undefined)
  }
  return (
    <label className="setting" title={`${name}, from ${least} to ${most}`}>
      <span>{settingNames[name] ?? name}</span>
      <input inputMode="decimal" className={usual ? undefined : 'changed'} value={text ?? value} onChange={(e) => setText(e.target.value)} onBlur={save} onKeyDown={(e) => { if (e.key === 'Enter') save() }} />
    </label>
  )
}

function Flying() {
  const settings = useStudio((s) => s.flight) ?? noSettings
  const at = Object.fromEntries(settings.map((s) => [s.name, s]))
  const position = useStudio((s) => s.game.position), angles = useStudio((s) => s.game.angles)
  const free = useStudio((s) => s.game.camera === 'free')
  if (!settings.length) return null
  const check = (name: string, label: string) => <Check label={label} value={at[name]?.value === 'on'} onChange={(on) => fly(`set ${name} ${on ? 'on' : 'off'}`)} />
  return (
    <details className="more">
      <summary>How it flies</summary>
      <div className="plain" data-control="flight">
        {check('smooth', 'Smooth flying')}
        {at.smooth?.value === 'on' && (
          <Slider label="Half of the way takes" value={+at['smooth-move'].value} min={0} max={3} step={0.1} unit="s" onChange={(value) => fly(`set smooth-time ${value.toFixed(1)}`)} />
        )}
        <Slider label="Mouse" value={+at.mouse.value} min={0.1} max={5} step={0.1} unit="x" onChange={(value) => fly(`set mouse ${value.toFixed(1)}`)} />
        {check('mouse-buttons', 'Fly with the mouse buttons')}
        {at['mouse-buttons']?.value === 'on' && <p className="note">Hold the left button and move the mouse to fly forward, back and sideways, the right one for up and down.</p>}
        {check('turn-with-tilt', 'Turn along with a tilted camera')}
        <Choice label="Mouse wheel" value={at.wheel.value} options={[['speed', 'Speed'], ['zoom', 'Zoom']]} onChange={(value) => fly(`set wheel ${value}`)} />
        <details className="more">
          <summary>Every key and direction</summary>
          <p className="note">Without a unit: times the usual speed. A negative number for the mouse reverses it.</p>
          <div className="settings-list">{settings.filter((s) => !s.choices).map((s) => <Setting key={s.name} setting={s} />)}</div>
        </details>
        <button type="button" className="link" disabled={settings.every((s) => s.usual)} onClick={() => fly('set default')}>All as usual</button>
        <fieldset className="plain" disabled={!free}>
          <Numbers control="camera-position" label="Position of the camera" names={['x', 'y', 'z']} now={position} action="Go" onDo={(v) => fly(`position ${v.join(' ')}`)} />
          <Numbers control="camera-angles" label="Direction of the camera" names={['Down', 'Left', 'Tilt']} now={angles} action="Turn" onDo={(v) => fly(`angles ${v.join(' ')}`)} />
        </fieldset>
      </div>
    </details>
  )
}

function Views({ free }: { free: boolean }) {
  const views = useStudio((s) => s.views) ?? noViews
  const [name, setName] = useState('')
  const names = Object.keys(views)
  const add = async () => {
    const wanted = name.trim() || `View ${[...Array(names.length + 1)].findIndex((_, at) => !views[`View ${at + 1}`]) + 1}`
    if (await fly(`views add "${wanted}"`)) setName('')
  }
  const show = async (view: string, part = '') => {
    if (free || (await studio({ do: 'camera', on: true }))) fly(`views show "${view}"${part}`)
  }
  return (
    <details className="more">
      <summary>Stored views{names.length > 0 && ` (${names.length})`}</summary>
      <div className="plain" data-control="views">
        <div className="numbers">
          <div>
            <input aria-label="Name of the view" placeholder="Name" maxLength={30} value={name} onChange={(e) => setName(e.target.value.replace(/["\\]/g, ''))} onKeyDown={(e) => { if (e.key === 'Enter') add() }} />
            <button type="button" className="small" onClick={add}>Store this view</button>
          </div>
        </div>
        <ul className="rows">
          {names.map((view) => (
            <li key={view}>
              <button type="button" className="link" title="Go to this view" onClick={() => show(view)}>{view}</button>
              <span className="links">
                <button type="button" className="link" onClick={() => show(view, ' position')}>Place</button>
                <button type="button" className="link" onClick={() => show(view, ' angles')}>Direction</button>
                <button type="button" className="link" onClick={() => show(view, ' fov')}>Zoom</button>
                <button type="button" className="round" aria-label={`Delete ${view}`} onClick={() => fly(`views remove "${view}"`)}><Icon name="close" /></button>
              </span>
            </li>
          ))}
        </ul>
        <p className="links">
          <button type="button" className="link" disabled={!names.length} onClick={() => fly('views clear')}>Delete all</button>
          <button type="button" className="link" disabled={!names.length} onClick={() => studioDialogs.save('views', false)}>Save</button>
          <button type="button" className="link" disabled={!names.length} title="An XML file for mirv_input" onClick={() => studioDialogs.save('views', true)}>Save for HLAE</button>
          <button type="button" className="link" title="From FragFX or from HLAE" onClick={() => studioDialogs.open('views')}>Open</button>
        </p>
      </div>
    </details>
  )
}

/** The path as it is now, with other points selected. */
export function select(chosen: (point: Point, at: number) => boolean) {
  const now = studioNow()?.path ?? noPath
  return studio({ do: 'setPath', path: { ...now, points: now.points.map((p, at) => ({ ...p, selected: chosen(p, at) })) }, step: newStep() })
}
