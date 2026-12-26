// Writes what counter-strike-demo-parser finds in a demo, to compare it with FragFX:
//   node tests/match_reference.mjs <folder of the parser> <demo>...
//   FRAGFX_DEMOS=<folder of the demos> cargo test --release --package fragfx-core -- --ignored --nocapture
import fs from 'node:fs'
import path from 'node:path'

const [folder, ...demos] = process.argv.slice(2)
const { parseDemo } = await import(path.resolve(folder, 'dist/index.js'))
for (const file of demos) {
  const demo = await parseDemo(file)
  const rounds = demo.rounds.filter((r) => !r.voided)
  const id = (p) => demo.players[p.index].steamId64 ?? demo.players[p.index].steamId ?? p.steamId ?? p.name
  const kills = demo.kills
    .filter((k) => k.attacker && k.attacker.index !== k.victim.index && k.attacker.team !== k.victim.team && k.tick >= rounds[0].startTick)
    .map((k) => [k.tick, String(id(k.attacker)), k.attacker.team, String(id(k.victim)), k.victim.team, k.headshot])
  const reference = { kills, rounds: rounds.map((r) => [r.startTick, r.endTick, r.winner]), score: rounds.at(-1).score }
  fs.writeFileSync(`${file}.reference.json`, JSON.stringify(reference))
  console.log(path.basename(file), kills.length, 'kills', rounds.length, 'rounds', JSON.stringify(reference.score), JSON.stringify(kills[0]))
}
