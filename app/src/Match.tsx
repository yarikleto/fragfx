import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { memo, useCallback, useEffect, useMemo, useState } from 'react'
import { backend, type ClipSettings, type Match, type Moment, type Planned } from './backend'
import { Layers } from './Layers'
import { Choice, HudChoice, Icon, Slider } from './parts'

type Filter = 'multi' | 'headshots' | 'awp' | 'all'

export function MatchView({ match, name, settings, clips, drawings, filesOver, inert, hidden, onExport, onStudio }: {
  match: Match
  name: string
  settings: ClipSettings
  clips: number
  drawings: number
  filesOver: boolean
  inert: boolean
  hidden: boolean
  onExport: () => void
  onStudio: (tick: number) => void
}) {
  const [player, setPlayer] = useState<number>()
  const [filter, setFilter] = useState<Filter>('multi')
  const [chosen, setChosen] = useState<ReadonlySet<number>>(new Set())
  const [planned, setPlanned] = useState<Planned[]>([])
  const [added, setAdded] = useState(0)

  const shown = useMemo(() => {
    const kinds: Record<Filter, (m: Moment) => boolean> = {
      multi: (m) => m.kills.length >= 3,
      headshots: (m) => m.kills.some((k) => match.kills[k].headshot),
      awp: (m) => m.kills.some((k) => match.kills[k].weapon === 'AWP'),
      all: () => true,
    }
    return match.moments.filter((m) => (player === undefined || m.player === player) && kinds[filter](m))
  }, [match, player, filter])
  const toggle = useCallback((kills: number[]) => {
    setAdded(0)
    setChosen((old) => {
      const next = new Set(old)
      const all = kills.every((k) => old.has(k))
      kills.forEach((k) => (all ? next.delete(k) : next.add(k)))
      return next
    })
  }, [])

  const { before, after, slow } = settings
  useEffect(() => {
    if (!chosen.size) return setPlanned([])
    let old = false
    backend.planClips([...chosen]).then((clips) => { if (!old) setPlanned(clips) })
    return () => { old = true }
  }, [chosen, before, after, slow])

  const change = (part: Partial<ClipSettings>) => backend.changeSettings({ clips: part })
  const make = async () => {
    const made = await backend.makeClips([...chosen])
    if (!made) return
    setAdded(made)
    setChosen(new Set())
  }

  return (
    <main className={`match ${filesOver ? 'over' : ''}`} inert={inert} hidden={hidden}>
      <Players match={match} name={name} player={player} onPlayer={setPlayer} />
      <section className="moments" aria-label="Moments">
        <Strip match={match} player={player} chosen={chosen} />
        <div className="filters">
          <Choice<Filter> label="Show" value={filter} onChange={setFilter} options={[['multi', '3 and more kills'], ['headshots', 'Headshots'], ['awp', 'AWP'], ['all', 'Everything']]} />
          <span>{shown.length === 1 ? '1 moment' : `${shown.length} moments`}</span>
        </div>
        {shown.length ? <Moments match={match} shown={shown} chosen={chosen} onToggle={toggle} onStudio={onStudio} />
          : <p className="empty">{match.kills.length ? 'No moments like this. Choose “Everything” or another player.' : 'Nobody was killed in this demo, so there is nothing to choose.'}</p>}
      </section>
      <GlassCard className="panel rounded-[22px]">
        <div className="scroll">
          <h2>{planned.length ? `${planned.length === 1 ? '1 clip' : `${planned.length} clips`}, ${planned.reduce((sum, c) => sum + c.seconds, 0).toFixed(0)} s of video` : 'Choose kills to make clips'}</h2>
          <p>{planned.length ? 'Kills that follow each other closely share a clip.' : 'Click a kill, or the box in front of a moment.'}</p>
          <Slider label="Before the first kill" value={before} min={0.5} max={10} step={0.5} unit="s" onChange={(before) => change({ before })} />
          <Slider label="After the last kill" value={after} min={0.5} max={10} step={0.5} unit="s" onChange={(after) => change({ after })} />
          <div data-control="speed-of-clip"><Choice label="Speed" value={slow} onChange={(slow) => change({ slow })} options={[[1, 'Normal'], [2, '2x slower'], [5, '5x slower']]} /></div>
          <HudChoice value={settings.hud} onChange={(hud) => change({ hud })} />
          <details className="more">
            <summary>Layers{settings.layers.length > 0 && ` (${settings.layers.length})`}</summary>
            <Layers layers={settings.layers} drawings={drawings} players={match.players} onChange={async (layers) => !!(await change({ layers }))} />
          </details>
          <Deaths planned={planned} />
          <GlassButton size="lg" material="tinted" className="wide main-action" disabled={!planned.length} onClick={make}>
            {planned.length > 1 ? `Make ${planned.length} clips` : 'Make clip'}
          </GlassButton>
          <p className="note" aria-live="polite">
            {added > 0 && 'Added to Export. '}
            {clips > 0 && <button type="button" className="link" onClick={onExport}>{clips === 1 ? 'See the clip in Export' : `See all ${clips} in Export`}</button>}
          </p>
        </div>
      </GlassCard>
    </main>
  )
}

function Deaths({ planned }: { planned: Planned[] }) {
  const deaths = planned.filter((c) => c.dead)
  if (!deaths.length) return null
  return (
    <div className="warning" role="status">
      <p>The player dies before the end, and the game then shows someone else:</p>
      <ul>{deaths.map((c, i) => <li key={i}>{c.name}, {c.dead!.toFixed(1)} s before the end</li>)}</ul>
    </div>
  )
}

const teams = [['t', 'Started as Terrorists'], ['ct', 'Started as Counter-Terrorists'], [null, 'Other players']] as const

const Players = memo(function Players({ match, name, player, onPlayer }: { match: Match; name: string; player?: number; onPlayer: (player?: number) => void }) {
  const list = match.players.map((p, at) => ({ ...p, at })).sort((a, b) => b.kills - a.kills)
  const score = match.rounds.at(-1)?.score ?? [0, 0]
  return (
    <aside className="players">
      <h1>{match.map}</h1>
      <p>{score.join(' : ')}, {match.rounds.length === 1 ? '1 round' : `${match.rounds.length} rounds`}</p>
      <p>{name}</p>
      <button type="button" className="link" onClick={backend.closeDemo}>Open another demo</button>
      {!match.complete && <p className="warning">The end of this demo is missing. You see what could be read.</p>}
      {teams.map(([team, title]) => {
        const members = list.filter((p) => p.team === team && (team || p.kills))
        return members.length > 0 && (
          <section key={title}>
            <h2 className={team ?? ''}>{title}</h2>
            {members.map((p) => (
              <button key={p.at} type="button" aria-pressed={player === p.at} onClick={() => onPlayer(player === p.at ? undefined : p.at)}>
                <span>{p.name}</span><span className="number">{p.kills}</span>
              </button>
            ))}
          </section>
        )
      })}
      <p className="hint">The number is kills. Choose a player to see only their moments.</p>
    </aside>
  )
})

const Strip = memo(function Strip({ match, player, chosen }: { match: Match; player?: number; chosen: ReadonlySet<number> }) {
  return (
    <div className="strip" role="img" aria-label="All kills of the match by round">
      {match.rounds.map((r, round) => (
        <div key={round} style={{ flexGrow: r.until - r.start }}>
          {match.kills.map((k, at) => k.round === round && (
            <i key={at} className={`${k.killerSide ?? ''} ${chosen.has(at) ? 'chosen' : ''} ${player !== undefined && k.killer !== player ? 'quiet' : ''}`} style={{ left: `${((k.tick - r.start) / (r.until - r.start)) * 100}%` }} />
          ))}
          <span className={r.winner ?? ''}>{r.number}</span>
        </div>
      ))}
    </div>
  )
})

const Moments = memo(function Moments({ match, shown, chosen, onToggle, onStudio }: { match: Match; shown: Moment[]; chosen: ReadonlySet<number>; onToggle: (kills: number[]) => void; onStudio: (tick: number) => void }) {
  return (
    <ol>
      {shown.map((m) => {
        const kills = m.kills.map((at) => ({ ...match.kills[at], at }))
        const { name, steamId } = match.players[m.player]
        const { number } = match.rounds[m.round]
        const some = m.kills.some((k) => chosen.has(k))
        const all = m.kills.every((k) => chosen.has(k))
        const seconds = (kills.at(-1)!.tick - kills[0].tick) / match.tickrate
        return (
          <li key={m.kills[0]} className={some ? 'chosen' : ''} title={steamId ? undefined : 'Clips can only be made of players, not of bots.'}>
            <input type="checkbox" aria-label={`Round ${number}, ${name}`} disabled={!steamId} checked={all} ref={(box) => { if (box) box.indeterminate = some && !all }} onChange={() => onToggle(m.kills)} />
            <div className="when">
              <strong className={kills[0].killerSide ?? ''}>{name}{!steamId && ' (bot)'}</strong>
              <span>Round {number}, {kills.length === 1 ? '1 kill' : `${kills.length} kills in ${seconds.toFixed(1)}\u00a0s`}</span>
            </div>
            <div className="feed">
              {kills.map((k) => (
                <button key={k.at} type="button" className="kill" disabled={!steamId} aria-pressed={chosen.has(k.at)} onClick={() => onToggle([k.at])}>
                  <span>{k.weapon}</span>
                  {k.headshot && <><Icon name="headshot" /><span className="sr-only">headshot</span></>}
                  <b className={k.victimSide ?? ''}>{match.players[k.victim].name}</b>
                </button>
              ))}
            </div>
            <button type="button" className="link" onClick={() => onStudio(kills[0].tick)}>Open in Studio</button>
          </li>
        )
      })}
    </ol>
  )
})
