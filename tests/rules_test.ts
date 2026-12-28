import assert from 'node:assert/strict'
import { test } from 'node:test'
import { exceptionsOf, linesOf, lookFor, lookOfRow, moveLine, rows, setRow, setRule, showAlso, showEverybody, shownPlayers, showNoLonger, showOnly, type Rule } from '../app/src/rules.ts'

const row = (label: string) => rows.find((r) => r.label === label)!
const how = (rules: Rule[], label: string) => lookOfRow(rules, row(label)).how
const A = '76561198000000000', B = '76561198000000001'

test('one player stays the only one when they get a color', () => {
  const rules = setRule(showOnly([], A), { player: A }, { color: '#ff0000' })
  assert.deepEqual(rules, [{ player: A, color: '#ff0000' }, { part: 'figures', look: 'cover' }])
  assert.deepEqual(shownPlayers(rules), { who: 'some', players: [A] })
  assert.deepEqual(shownPlayers(setRow(rules, row('Sky'), 'hide')).players, [A])
  assert.deepEqual(showOnly(rules, B)[0], { player: B, color: '#ff0000' })
  assert.deepEqual(showEverybody(rules), [{ player: A, color: '#ff0000' }])
  assert.deepEqual(setRule(rules, { player: A })[0], { player: A, look: 'show' })
})
test('several players, and lists that no choice can say', () => {
  const two = showAlso(showOnly([], A), B)
  assert.deepEqual(shownPlayers(two).players, [A, B])
  assert.deepEqual(shownPlayers(showNoLonger(two, A)).players, [B])
  assert.equal(shownPlayers([{ part: 'weapons', color: '#ff0000' }, ...two]).who, 'mixed')
  assert.equal(shownPlayers(setRule(showOnly([], A), { player: A }, { look: 'hide' })).who, 'mixed')
  assert.deepEqual(shownPlayers(showOnly([{ player: B, color: '#ff0000' }], A)).players, [A])
  assert.deepEqual(shownPlayers(showOnly([{ player: A, look: 'hide' }], A)).players, [A])
})
test('a row says what is really drawn', () => {
  assert.equal(how([{ part: 'figures', team: 't', look: 'hide' }], 'Players'), 'mixed')
  assert.equal(how([{ look: 'hide' }], 'Map'), 'hide')
  assert.equal(how([{ part: 'figures', color: '#ff0000' }], 'Outlines'), 'color')
  assert.equal(how([{ part: 'map', color: '#ff0000', opacity: '0.5' }], 'Map'), 'mixed')
  assert.equal(exceptionsOf([{ player: A, look: 'hide' }], row('Players')), 1)
  assert.equal(exceptionsOf([{ player: A, look: 'hide' }], row('Map')), 0)
})
test('every choice works, whatever is in the list', () => {
  const lists: Rule[][] = [
    [], [{ look: 'hide' }], [{ part: 'figures', look: 'cover' }], [{ part: 'figures', team: 't', color: '#111111' }], [{ team: 'ct', look: 'hide' }, { part: 'map', color: '#222222' }],
    [{ part: 'sky', look: 'hide' }, { part: 'map', tint: '#333333' }, { material: 'a*', look: 'hide' }, { part: 'outlines', look: 'hide' }, { part: 'figures', color: '#444444' }], showOnly([], A),
  ]
  for (const list of lists) for (const r of rows) for (const choice of ['usual', 'hide', 'cover', 'color', 'tint', 'opacity', 'teams'] as const) {
    if (choice === 'teams' && !r.teams) continue
    const next = setRow(list, r, choice)
    assert.equal(lookOfRow(next, r).how, choice, `${r.label} ${choice} in ${JSON.stringify(list)}`)
    const apart = rows.filter((o) => !o.parts.some((p) => r.parts.includes(p)) && !(r.label === 'Players' && o.label === 'Outlines'))
    for (const other of apart) assert.deepEqual(lookOfRow(next, other), lookOfRow(list, other), `${r.label} ${choice} changes ${other.label} in ${JSON.stringify(list)}`)
    for (const rule of list.filter((x) => x.material)) assert.ok(next.includes(rule))
  }
})
test('a new color leaves the order alone', () => {
  const list = moveLine(setRow(setRow([], row('Sky'), 'color'), row('Map'), 'color'), 1, -1)
  const mixed = [list[2], list[5], list[0], list[1], list[3], list[4]]
  assert.deepEqual(setRow(mixed, row('Map'), 'color', '#123456').map((r) => r.part), mixed.map((r) => r.part))
})
test('the lines of the list', () => {
  const list = setRow(setRow([], row('Map'), 'color'), row('Sky'), 'hide')
  assert.deepEqual(linesOf(list), [{ from: 0, count: 5, label: 'Map' }, { from: 5, count: 1 }])
  assert.equal(moveLine(list, 1, -1)[0].part, 'sky')
  assert.equal(lookFor([{ part: 'map', material: 'a', look: 'hide' }], { part: 'map', material: 'a' }).how, 'hide')
})
