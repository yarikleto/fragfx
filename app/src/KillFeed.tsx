// The parts of Studio for the kill feed and the sounds.
import { useEffect, useState } from 'react'
import type { Match, Sound } from './backend'
import { describe, KillEditor, type Edited } from './KillRules'
import { Check, Icon, MutedSounds } from './parts'
import { studio, useStudio, type HeardSound, type KillOptions, type SeenKill } from './studio-state'
import { clock, playerOf, roundAt } from './Timeline'

const noRules: KillOptions[] = [], noKills: SeenKill[] = [], noSounds: HeardSound[] = [], noNames: string[] = [], noKinds: Sound[] = []
const usualSeconds = [1, 2, 3, 5, 8, 10, 15, 20, 30]

const personOf = (p: SeenKill['killer']) => (!p ? 'none' : p.player === '0' ? `#${p.number}` : p.player)

function Seconds({ label, own, value }: { label: string; own: boolean; value: number }) {
  const all = [...new Set([...usualSeconds, ...(value ? [value] : [])])].sort((a, b) => a - b)
  return (
    <label className="field">
      <span>{label}</span>
      <select value={value} onChange={(e) => studio({ do: 'killSeconds', own, seconds: +e.target.value || null })}>
        <option value={0}>As usual</option>
        {all.map((s) => <option key={s} value={s}>{s} seconds</option>)}
      </select>
    </label>
  )
}

export function KillFeed({ match, disabled }: { match: Match; disabled: boolean }) {
  const kills = useStudio((s) => s.game.kills) || '0'
  const mark = useStudio((s) => s.game.mark) || '0'
  const keep = useStudio((s) => s.game.keep) ?? false
  const seconds = useStudio((s) => s.game.killSeconds) ?? 0
  const ownSeconds = useStudio((s) => s.game.ownKillSeconds) ?? 0
  const numbers = useStudio((s) => s.game.numbers) || 'off'
  const watched = playerOf(match, useStudio((s) => s.game.watched))
  const nameOf = (player: string) => (player === '0' ? undefined : (playerOf(match, player)?.name ?? player))
  const chosen = nameOf(kills), marked = nameOf(mark)
  return (
    <fieldset className="checks" disabled={disabled}>
      <legend>Kill feed</legend>
      <Check control="kills-of" label={chosen ? `Only kills of ${chosen}` : watched ? `Only kills of ${watched.name}` : 'Only one player’s kills. Watch the player first'}
        value={!!chosen} disabled={!chosen && !watched?.steamId} onChange={(on) => studio({ do: 'killsOf', player: on ? watched!.steamId : null })} />
      <Check control="mark-kills" label={marked ? `Red frame for ${marked}` : watched ? `Red frame for ${watched.name}` : 'Red frame for one player. Watch the player first'}
        value={!!marked} disabled={!marked && !watched?.steamId} onChange={(on) => studio({ do: 'markKillsOf', player: on ? watched!.steamId : null })} />
      <Check control="keep-kills" label="Kills stay" value={keep} onChange={(on) => studio({ do: 'keepKills', on })} />
      <div className="pair" data-control="kill-seconds">
        <Seconds label="On the screen for" own={false} value={seconds} />
        <Seconds label="With a red frame" own value={ownSeconds} />
      </div>
      <label className="field">
        <span>Numbers of the players</span>
        <select data-control="kill-numbers" value={numbers} onChange={(e) => studio({ do: 'killNumbers', choice: e.target.value })}>
          <option value="off">Not shown</option>
          <option value="on">In front of the names</option>
          <option value="only">Instead of the names</option>
        </select>
      </label>
      <Rules match={match} />
    </fieldset>
  )
}

function Rules({ match }: { match: Match }) {
  const rules = useStudio((s) => s.game.rules) ?? noRules
  const kills = useStudio((s) => s.kills) ?? noKills
  const [open, setOpen] = useState(false)
  const [edited, setEdited] = useState<Edited>()
  useWatching('kills', open)
  const like = (kill: SeenKill): KillOptions => [['killer', personOf(kill.killer)], ['weapon', kill.weapon]]
  const add = () => setEdited({ fake: false, start: [] })
  return (
    <details className="more" onToggle={(e) => setOpen(e.currentTarget.open)}>
      <summary>Rules and single kills{rules.length > 0 && ` (${rules.length})`}</summary>
      <div data-control="last-kills">
        <h3>Last kills</h3>
        {!kills.length && <p className="note">Play the demo. Kills appear here, and you can hide or change others like them.</p>}
        <ul className="rows">
          {[...kills].reverse().map((kill) => (
            <li key={kill.id} className={kill.shown ? undefined : 'hidden-kill'}>
              <span title={[`Tick ${kill.tick}`, ...kill.icons, ...(kill.rule ? [`rule ${kill.rule}`] : [])].join(', ')}>
                <time>{clock((kill.tick - (roundAt(match, kill.tick)?.start ?? 0)) / match.tickrate)}</time> {kill.killer && kill.killer.number !== kill.victim?.number ? `${kill.killer.name} killed ` : ''}{kill.victim?.name}, {kill.weapon}
              </span>
              <span className="links">
                <button type="button" className="link" title="Hides all kills of this player with this weapon" onClick={() => studio({ do: 'setKillRule', position: null, rule: [...like(kill), ['show', 'no']] })}>Hide kills like this</button>
                <button type="button" className="link" onClick={() => setEdited({ fake: false, start: [...like(kill), ['victim', personOf(kill.victim)]] })}>Change</button>
              </span>
            </li>
          ))}
        </ul>
      </div>
      <div>
        <h3>Rules</h3>
        <p className="note">For each kill, the first rule that fits is used.</p>
        <ol className="rows">
          {rules.map((rule, i) => (
            <li key={i}>
              <span>{i + 1}. {describe(match, rule)}</span>
              <span className="links">
                <button type="button" className="link" onClick={() => setEdited({ fake: false, position: i, start: rule })}>Edit</button>
                <button type="button" className="link" disabled={!i} onClick={() => studio({ do: 'moveKillRule', from: i, to: i - 1 })}>Up</button>
                <button type="button" className="link" disabled={i === rules.length - 1} onClick={() => studio({ do: 'moveKillRule', from: i, to: i + 1 })}>Down</button>
                <button type="button" className="link" onClick={() => studio({ do: 'removeKillRule', position: i })}>Delete</button>
              </span>
            </li>
          ))}
        </ol>
        <p className="links">
          <button type="button" className="link" data-control="kill-rules" onClick={add}>New rule</button>
          <button type="button" className="link" disabled={!rules.length} onClick={() => studio({ do: 'removeKillRule', position: null })}>Delete all</button>
          <button type="button" className="link" data-control="fake-kill" onClick={() => setEdited({ fake: true, start: [] })}>Make up a kill</button>
        </p>
      </div>
      {edited && (
        <KillEditor match={match} edited={edited} onClose={() => setEdited(undefined)}
          onSave={(options) => studio(edited.fake ? { do: 'showFakeKill', kill: options } : { do: 'setKillRule', position: edited.position ?? null, rule: options })} />
      )}
    </details>
  )
}

export function Sounds() {
  const kinds = useStudio((s) => s.game.muted) ?? noKinds
  const names = useStudio((s) => s.game.mutedNames) ?? noNames
  const sounds = useStudio((s) => s.sounds) ?? noSounds
  const [open, setOpen] = useState(false)
  const [text, setText] = useState('')
  useWatching('sounds', open)
  const mute = (name: string, on: boolean) => studio({ do: 'muteSound', name, on })
  return (
    <>
      <div data-control="mute"><MutedSounds value={kinds} onChange={(sounds) => studio({ do: 'mute', sounds })} /></div>
      <details className="more" onToggle={(e) => setOpen(e.currentTarget.open)}>
        <summary>Single sounds{names.length > 0 && ` (${names.length})`}</summary>
        <form onSubmit={async (e) => { e.preventDefault(); if (text.trim() && (await mute(text.trim(), true))) setText('') }}>
          <label className="field">
            <span>Mute by a part of the name</span>
            <input data-control="mute-sound" placeholder="weapons/awp" spellCheck={false} autoCorrect="off" autoCapitalize="off" value={text} onChange={(e) => setText(e.target.value)} />
          </label>
        </form>
        <ul className="rows" aria-label="Muted names">
          {names.map((name) => (
            <li key={name} className="one-line">
              <span>{name}</span>
              <button type="button" className="round" aria-label={`Do not mute ${name}`} title="Do not mute" onClick={() => mute(name, false)}><Icon name="close" /></button>
            </li>
          ))}
        </ul>
        <div data-control="last-sounds">
          <h3>Last sounds</h3>
          <p className="note">{sounds.length ? 'Click one to mute it from the next time on.' : 'Play the demo. Sounds appear here, and you can mute them.'}</p>
          <ul className="rows sounds">
            {sounds.map(({ name, muted }) => {
              const own = names.includes(name)
              return (
                <li key={name}>
                  <button type="button" aria-pressed={own || muted} disabled={muted && !own} title={muted && !own ? 'Muted by its kind or by a part of its name' : undefined} onClick={() => mute(name, !own)}>{name}</button>
                </li>
              )
            })}
          </ul>
        </div>
      </details>
    </>
  )
}

const watching = { kills: false, sounds: false }
/** The game tells its last kills and sounds only while somebody looks at them. */
function useWatching(what: keyof typeof watching, open: boolean) {
  useEffect(() => {
    if (!open) return
    const tell = (on: boolean) => {
      watching[what] = on
      studio({ do: 'watch', ...watching })
    }
    tell(true)
    return () => tell(false)
  }, [what, open])
}
