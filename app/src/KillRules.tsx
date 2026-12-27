// The window in which a rule for the kill feed, or a made-up kill, is put together.
import { GlassButton } from '@ui/liquid-glass/glass-button'
import { GlassCard } from '@ui/liquid-glass/glass-card'
import { useState, type ReactNode } from 'react'
import { createPortal } from 'react-dom'
import type { Match } from './backend'
import type { KillOptions } from './studio-state'
import { playerOf } from './Timeline'

const people = [['killer', 'Killer'], ['victim', 'Victim'], ['helper', 'Helper']] as const
const icons = [
  ['headshot', 'Headshot'], ['wall', 'Through a wall'], ['noscope', 'No scope'], ['smoke', 'Through smoke'], ['blind', 'Blind killer'],
  ['flash', 'Flash of the helper'], ['dominated', 'Domination'], ['revenge', 'Revenge'], ['wipe', 'Squad wipe'],
] as const
const weapons = ['ak47', 'm4a1', 'm4a1_silencer', 'awp', 'ssg08', 'deagle', 'usp_silencer', 'hkp2000', 'glock', 'p250', 'fiveseven', 'tec9', 'galilar', 'famas', 'aug', 'sg556', 'mp9', 'mac10', 'mp7', 'mp5sd', 'ump45', 'p90', 'nova', 'xm1014', 'hegrenade', 'inferno', 'taser', 'knife', 'knife_karambit', 'world']

type Values = Record<string, string>
export type Edited = { fake: boolean; position?: number; start: KillOptions }

const nameOf = (match: Match, who: string) =>
  who === 'watched' ? 'the watched player' : who === 'none' ? 'nobody' : who === '*' ? 'anybody' : (playerOf(match, who)?.name ?? who)
const labels: Values = {
  ...Object.fromEntries([...people, ...icons].flatMap(([key, label]) => [[key, label], [`set-${key}`, label], [`${key}-name`, `${label}’s name`], [`mark-${key}`, `red frame for the ${label.toLowerCase()}`]])),
  weapon: 'Weapon', 'set-weapon': 'Weapon', seconds: 'seconds',
}

/** A rule in a few words. */
export function describe(match: Match, rule: KillOptions) {
  const conditions: string[] = [], changes: string[] = []
  for (const [name, written] of rule) {
    const not = written.startsWith('!') && !name.endsWith('-name')
    const value = not ? written.slice(1) : written
    const isPerson = people.some(([key]) => name === key || name === `set-${key}`)
    const says = isPerson ? nameOf(match, value) : value
    if (name === 'show') changes.push(value === 'yes' ? 'shown' : 'hidden')
    else if (name === 'continue') { if (value === 'yes') changes.push('then the next rules') }
    else if (name === 'seconds') changes.push(`${value} seconds`)
    else {
      const text = value === 'yes' ? labels[name] : value === 'no' ? `no ${labels[name].toLowerCase()}` : `${labels[name]} ${not ? 'not ' : ''}${says || 'empty'}`
      const isCondition = name === 'weapon' || [...people, ...icons].some(([key]) => name === key)
      ;(isCondition ? conditions : changes).push(text)
    }
  }
  return `${conditions.join(', ') || 'All kills'}: ${changes.join(', ')}`
}

export function KillEditor({ match, edited, onSave, onClose }: { match: Match; edited: Edited; onSave: (options: KillOptions) => Promise<boolean>; onClose: () => void }) {
  const { fake, position } = edited
  const [values, setValues] = useState<Values>(() => Object.fromEntries(edited.start))
  const set = (name: string, value: string | undefined) => setValues(({ [name]: _, ...rest }) => (value === undefined ? rest : { ...rest, [name]: value }))
  const save = async () => { if (await onSave(Object.entries(values))) onClose() }

  const text = (name: string, label: string, placeholder: string, list?: string) => (
    <label className="field" key={name}>
      <span>{label}</span>
      <input list={list} placeholder={placeholder} spellCheck={false} autoCorrect="off" autoCapitalize="off" value={values[name] ?? ''} onChange={(e) => set(name, e.target.value.replaceAll('"', '') || undefined)} />
    </label>
  )
  const choice = (name: string, label: string, options: [string, string][], none: string) => {
    const value = values[name]
    const known = value === undefined || options.some(([v]) => v === value)
    return (
      <label className="field" key={name}>
        <span>{label}</span>
        <select value={value ?? ''} onChange={(e) => set(name, e.target.value || undefined)}>
          <option value="">{none}</option>
          {!known && <option value={value}>{value}</option>}
          {options.map(([v, shown]) => <option key={v} value={v}>{shown}</option>)}
        </select>
      </label>
    )
  }
  const everybody: [string, string][] = [
    ...match.players.filter((p) => p.steamId).map((p): [string, string] => [p.steamId!, p.name]), ['watched', 'The player who is watched'], ['none', 'Nobody'],
  ]
  const others = everybody.map(([v, shown]): [string, string] => [`!${v}`, `Not ${shown === 'Nobody' ? 'nobody' : shown === everybody.at(-2)![1] ? 'the player who is watched' : shown}`])
  const yesNo: [string, string][] = [['yes', 'Yes'], ['no', 'No']]
  const iconFields = (prefix: string, none: string) => icons.map(([key, label]) => choice(prefix + key, label, yesNo, none))
  const names = people.map(([key, label]) => text(`${key}-name`, `${label}’s name`, fake ? 'Real name' : 'As it is'))
  const marks = people.map(([key, label]) => choice(`mark-${key}`, `Red frame for the ${label.toLowerCase()}`, yesNo, 'As it is'))
  const seconds = text('seconds', 'Seconds on the screen', 'As usual')
  const group = (title: string, fields: ReactNode) => <fieldset className="fields"><legend>{title}</legend>{fields}</fieldset>
  return createPortal(
    <>
      <div className="shade" onClick={onClose} />
      <GlassCard role="dialog" aria-label={fake ? 'Made-up kill' : 'Rule for the kill feed'} tintAmount="tinted" className="editor rounded-[22px]">
        <form className="scroll" onSubmit={(e) => { e.preventDefault(); save() }} onKeyDown={(e) => e.key === 'Escape' && onClose()}>
          <h2 tabIndex={-1} ref={(title) => title?.focus()}>{fake ? 'Made-up kill' : position === undefined ? 'New rule' : `Rule ${position + 1}`}</h2>
          <datalist id="weapons">{weapons.map((weapon) => <option key={weapon} value={weapon} />)}</datalist>
          {fake ? (
            <>
              {group('The kill', <>
                {people.map(([key, label]) => choice(key, label, everybody, key === 'victim' ? 'Choose a player' : 'Nobody'))}
                {text('weapon', 'Weapon', 'ak47', 'weapons')}
                {iconFields('', 'No')}
              </>)}
              {group('How it looks', <>{names}{seconds}{marks}</>)}
            </>
          ) : (
            <>
              {group('For which kills', <>
                {people.map(([key, label]) => choice(key, label, [...everybody, ...others], 'Anybody'))}
                {text('weapon', 'Weapon, * for any text', 'Any', 'weapons')}
                {iconFields('', 'Any')}
              </>)}
              {group('What happens to them', <>
                {choice('show', 'Show them', [['no', 'No, hide them'], ['yes', 'Yes']], 'As usual')}
                {names}
                {text('set-weapon', 'Another weapon', 'As it is', 'weapons')}
                {seconds}
                {iconFields('set-', 'As it is')}
                {marks}
                {people.map(([key, label]) => choice(`set-${key}`, `Another ${label.toLowerCase()}`, everybody, 'As it is'))}
                {choice('continue', 'Then try the next rules', yesNo, 'No')}
              </>)}
            </>
          )}
          <div className="pair">
            <GlassButton size="md" type="button" onClick={onClose}>Cancel</GlassButton>
            <GlassButton size="md" type="submit" material="tinted" className="main-action">{fake ? 'Show it now' : 'Save rule'}</GlassButton>
          </div>
        </form>
      </GlassCard>
    </>,
    document.body,
  )
}
