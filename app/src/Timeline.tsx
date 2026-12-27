import { useCallback, useEffect, useLayoutEffect, useRef, useState, type PointerEvent as ReactPointerEvent } from 'react'
import type { Match } from './backend'
import { newStep, studio, studioFinish, studioLatest, studioNow, useStudio, type CameraPath, type Point, type Range } from './studio-state'

export const roundAt = (match: Match, tick: number) => match.rounds.findLast((r) => r.start <= tick) ?? match.rounds[0]
export const playerOf = (match: Match, steamId?: string) => (steamId ? match.players.find((p) => p.steamId === steamId) : undefined)

/** Minutes, seconds and tenths. */
export function clock(seconds: number) {
  const tenths = Math.round(Math.abs(seconds) * 10)
  return `${seconds < 0 && tenths ? '-' : ''}${Math.floor(tenths / 600)}:${String(Math.floor(tenths / 10) % 60).padStart(2, '0')}.${tenths % 10}`
}

const SHORTEST = 4, LONGEST = 180 // seconds that the timeline shows

export type View = ReturnType<typeof useView>

/** The part of the demo that the timeline shows. */
export function useView(match: Match) {
  const { ticks, tickrate } = match
  const [span, setSpan] = useState(24 * tickrate)
  const [from, setFrom] = useState(() => (studioNow()?.game.tick ?? 0) - 6 * tickrate)
  /** Where the game is going. */
  const [aim, setAim] = useState<number>()
  const aimNow = useRef(aim)
  aimNow.current = aim
  const moving = useStudio((s) => s.game.moving)
  useEffect(() => { if (!moving) setAim(undefined) }, [moving])

  const show = useCallback((tick: number) => setFrom((f) => (tick < f || tick > f + span ? tick - span / 4 : f)), [span])
  const go = useCallback((tick: number) => {
    const to = Math.round(Math.max(1, Math.min(ticks, tick)))
    setAim(to)
    show(to)
    studioLatest('jump', { do: 'jump', tick: to })
  }, [ticks, show])
  const zoom = useCallback((by: number) => setSpan((old) => {
    const next = Math.max(SHORTEST * tickrate, Math.min(LONGEST * tickrate, old * by))
    const middle = aimNow.current ?? studioNow()?.game.tick ?? 0
    setFrom((f) => (middle < f || middle > f + old ? f + (old - next) / 2 : middle - ((middle - f) / old) * next))
    return next
  }), [tickrate])
  const pan = useCallback((by: number) => setFrom((f) => Math.max(-span / 4, Math.min(ticks - span / 2, f + by * span))), [span, ticks])
  const aimed = useCallback(() => aimNow.current, [])
  return { from, span, aim, aimed, show, go, zoom, pan }
}

export function Timeline({ match, view, path, range, onJump }: {
  match: Match
  view: View
  path: CameraPath
  range: Range | null
  onJump: (tick: number) => void
}) {
  const { from, span } = view
  const { tickrate } = match
  const lanes = useRef<HTMLDivElement>(null)
  /** What is being dragged, until the game has it. */
  const [drafts, setDrafts] = useState<{ playhead?: number; points?: Point[]; range?: Range; band?: Range }>({})
  const { points } = path
  const shownPoints = drafts.points ?? points
  const shownRange = drafts.range ?? range
  const x = (tick: number) => `${((tick - from) / span) * 100}%`
  const inside = (tick: number) => tick >= from - span * 0.1 && tick <= from + span

  useLayoutEffect(() => {
    const element = lanes.current!
    const onWheel = (e: WheelEvent) => {
      e.preventDefault()
      if (e.ctrlKey) view.zoom(Math.exp(e.deltaY / 100))
      else view.pan((e.deltaX + e.deltaY) / element.clientWidth)
    }
    element.addEventListener('wheel', onWheel, { passive: false })
    return () => element.removeEventListener('wheel', onWheel)
  }, [view.zoom, view.pan])

  const drag = (e: ReactPointerEvent, move: (tick: number) => void, done: (moved: boolean) => void) => {
    if (e.button) return
    e.stopPropagation()
    const target = e.currentTarget as HTMLElement
    target.setPointerCapture(e.pointerId)
    let moved = false
    const tickAt = (m: { clientX: number }) => {
      const box = lanes.current!.getBoundingClientRect()
      return Math.round(from + Math.max(0, Math.min(1, (m.clientX - box.left) / box.width)) * span)
    }
    const onMove = (m: PointerEvent) => {
      moved ||= Math.abs(m.clientX - e.clientX) > 3
      if (moved) move(tickAt(m))
    }
    const end = () => {
      target.removeEventListener('pointermove', onMove)
      target.removeEventListener('pointerup', end)
      target.removeEventListener('pointercancel', end)
      done(moved)
    }
    target.addEventListener('pointermove', onMove)
    target.addEventListener('pointerup', end)
    target.addEventListener('pointercancel', end)
    return tickAt(e)
  }

  const dragPlayhead = (e: ReactPointerEvent) => {
    let tick = drag(e, (to) => { tick = to; setDrafts({ playhead: to }) }, () => {
      setDrafts({})
      if (tick !== undefined) onJump(tick)
    })
    setDrafts({ playhead: tick })
  }
  const setPoints = (next: Point[], step: number) => ({ do: 'setPath', path: { ...path, points: next }, step }) as const
  const only = (at: number) => points.map((p, i) => ({ ...p, selected: i === at }))
  /** Moves the point, and with it all selected ones if it is one of them. With Shift it is only added or taken out. */
  const dragPoint = (e: ReactPointerEvent, at: number) => {
    const step = newStep()
    if (e.shiftKey) {
      e.stopPropagation()
      return void studio(setPoints(points.map((p, i) => (i === at ? { ...p, selected: !p.selected } : p)), step))
    }
    const together = points[at].selected && points.filter((p) => p.selected).length > 1
    const start = together ? points : only(at)
    let next = start
    const others = start.filter((p) => !p.selected), taken = start.filter((p) => p.selected)
    drag(e, (tick) => {
      let by = Math.max(tick - points[at].tick, 1 - taken[0].tick)
      const meets = (p: Point) => others.some((o) => Math.abs(o.tick - p.tick - by) < 0.5)
      while (taken.some(meets)) by++
      next = [...others, ...taken.map((p) => ({ ...p, tick: p.tick + by }))].sort((a, b) => a.tick - b.tick)
      setDrafts({ points: next })
      studioLatest('path', setPoints(next, step))
    }, async (moved) => {
      if (!moved) {
        await studio(setPoints(only(at), step))
        studio({ do: 'showPoint', position: at })
      } else {
        await studioFinish('path', setPoints(next, step)).catch(() => {})
        if (!together) await studio({ do: 'showPoint', position: next.findIndex((p) => p.selected) }).catch(() => {})
      }
      setDrafts({})
    })
  }
  /** Over the empty part of the path: a drag selects, a click moves the playhead and ends the selection. */
  const dragBand = (e: ReactPointerEvent) => {
    let band: Range | undefined
    const more = e.shiftKey, start = drag(e, (to) => {
      band = [Math.min(start!, to), Math.max(start!, to)]
      setDrafts({ band })
    }, () => {
      setDrafts({})
      if (!band) {
        if (points.some((p) => p.selected)) studio(setPoints(only(-1), newStep()))
        if (start !== undefined) onJump(start)
        return
      }
      const [from, to] = band
      studio(setPoints(points.map((p) => ({ ...p, selected: (more && p.selected) || (p.tick >= from && p.tick <= to) })), newStep()))
    })
  }
  const dragRange = (e: ReactPointerEvent, end: 0 | 1) => {
    if (!range) return
    let next = range
    const least = Math.round(tickrate / 2)
    drag(e, (tick) => {
      next = end ? [range[0], Math.max(tick, range[0] + least)] : [Math.max(1, Math.min(tick, range[1] - least)), range[1]]
      setDrafts({ range: next })
    }, async (moved) => {
      if (moved) await studio({ do: 'setRange', range: next }).catch(() => {})
      setDrafts({})
    })
  }

  const every = [0.5, 1, 2, 5, 10, 20, 30].find((s) => (span / tickrate) / s <= 14) ?? 60
  const marks = match.rounds.flatMap((r, i) => {
    const until = match.rounds[i + 1]?.start ?? match.ticks
    if (until < from || r.start > from + span) return []
    const first = Math.max(0, Math.ceil((from - r.start) / tickrate / every))
    const list = []
    for (let n = first; r.start + n * every * tickrate < Math.min(until, from + span); n++) list.push({ tick: r.start + n * every * tickrate, text: n ? clock(n * every).replace(/\.0$/, '') : `Round ${r.number}`, round: !n })
    return list
  })

  return (
    <div className="timeline" data-control="timeline">
      <div className="names"><span /><span>Kills</span><span>Camera path</span><span>Clip</span></div>
      <div className="lanes" ref={lanes} onPointerDown={dragPlayhead}>
        <div className="ruler">{marks.map((m) => <span key={m.tick} className={m.round ? 'round-start' : ''} style={{ left: x(m.tick) }}>{m.text}</span>)}</div>
        <div className="lane">
          {match.kills.map((k, at) => inside(k.tick) && (
            <button key={at} type="button" className={`mark ${k.killerSide ?? ''}`} style={{ left: x(k.tick), maxWidth: `min(120px, ${(((match.kills[at + 1]?.tick ?? match.ticks) - k.tick) / span) * 100}%)` }}
              title={`${match.players[k.killer].name}, ${k.weapon}, ${match.players[k.victim].name}`} aria-label={`Go to the kill by ${match.players[k.killer].name}`}
              onPointerDown={(e) => e.stopPropagation()} onClick={() => onJump(k.tick)}>{match.players[k.killer].name}</button>
          ))}
        </div>
        <div className="lane" onPointerDown={dragBand}>
          {drafts.band && <div className="band" style={{ left: x(drafts.band[0]), right: `calc(100% - ${x(drafts.band[1])})` }} />}
          {shownPoints.length > 1 && <div className="flight" style={{ left: x(shownPoints[0].tick), right: `calc(100% - ${x(shownPoints.at(-1)!.tick)})` }} />}
          {shownPoints.map((p, at) => (
            <button key={at} type="button" className="key" aria-pressed={!!p.selected} aria-label={`Point ${at + 1}`} style={{ left: x(p.tick) }}
              onPointerDown={(e) => dragPoint(e, at)}
              onKeyDown={(e) => {
                if (e.key !== 'Enter' && e.key !== ' ') return
                e.preventDefault()
                e.stopPropagation()
                if (e.shiftKey) return void studio(setPoints(points.map((q, i) => (i === at ? { ...q, selected: !q.selected } : q)), newStep()))
                studio(setPoints(only(at), newStep())).then(() => studio({ do: 'showPoint', position: at }))
              }} />
          ))}
        </div>
        <div className="lane">
          {shownRange && (
            <div className="range" style={{ left: x(shownRange[0]), right: `calc(100% - ${x(shownRange[1])})` }}>
              <i title="Start of the clip" onPointerDown={(e) => dragRange(e, 0)} />
              <i title="End of the clip" onPointerDown={(e) => dragRange(e, 1)} />
            </div>
          )}
        </div>
        <Playhead view={view} at={drafts.playhead} />
      </div>
    </div>
  )
}

function Playhead({ view, at }: { view: View; at?: number }) {
  const tick = useStudio((s) => s.game.tick) ?? 0
  const { from, span, aim } = view
  const shown = at ?? aim ?? tick
  useEffect(() => { if (at === undefined && aim === undefined) view.show(tick) }, [tick])
  return <div className="playhead" hidden={shown < from || shown > from + span} style={{ left: `${((shown - from) / span) * 100}%` }} />
}
