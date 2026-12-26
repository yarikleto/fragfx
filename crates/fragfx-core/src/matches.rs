//! What happened in a demo: rounds, score, players and kills.
use crate::demo::{Contents, Demo, Event};
use serde::Serialize;
use std::collections::HashMap;

/// `reason` of the round end that the game sends when enough players have joined.
const GAME_COMMENCING: i64 = 16;

#[derive(Serialize, Clone, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Match {
    pub map: String,
    pub ticks: i64,
    pub tickrate: f64,
    /// False if the end of the file is missing or damaged.
    pub complete: bool,
    pub players: Vec<Player>,
    pub rounds: Vec<Round>,
    pub kills: Vec<Kill>,
    pub moments: Vec<Moment>,
}

#[derive(Serialize, Clone, Copy, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
pub enum Side {
    T,
    Ct,
}

#[derive(Serialize, Clone, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Player {
    pub name: String,
    /// SteamID64 in quotes, as in job files. None for a bot.
    pub steam_id: Option<String>,
    /// The side on which the player's team began. Teams change sides, so this is what tells them apart.
    pub team: Option<Side>,
    pub kills: usize,
}

#[derive(Serialize, Clone, PartialEq, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Round {
    pub number: usize,
    pub start: i64,
    /// When it was decided.
    pub end: i64,
    /// When the next one starts, or the end of the demo.
    pub until: i64,
    /// None if the demo ends before that.
    pub winner: Option<Side>,
    /// Won rounds of the team that began as T, and of the other one.
    pub score: [u32; 2],
}

#[derive(Serialize, Clone, Debug)]
#[serde(rename_all = "camelCase")]
pub struct Kill {
    /// Position in `rounds`.
    pub round: usize,
    pub tick: i64,
    /// Positions in `players`.
    pub killer: usize,
    pub victim: usize,
    pub killer_side: Option<Side>,
    pub victim_side: Option<Side>,
    pub weapon: String,
    pub headshot: bool,
    /// When the killer dies in this round. This can be before the kill, for example with a grenade.
    pub killer_death: Option<i64>,
}

/// The kills of one player in one round.
#[derive(Serialize, Clone, PartialEq, Debug)]
pub struct Moment {
    pub round: usize,
    pub player: usize,
    /// Positions in `kills`.
    pub kills: Vec<usize>,
}

impl Side {
    fn new(number: i64) -> Option<Side> {
        match number {
            2 => Some(Side::T),
            3 => Some(Side::Ct),
            _ => None,
        }
    }

    fn other(self) -> Side {
        if self == Side::T { Side::Ct } else { Side::T }
    }

    /// The team that is on this side, or the side of this team. `swapped`: the teams are not on their first sides.
    fn swap_if(self, swapped: bool) -> Side {
        if swapped { self.other() } else { self }
    }
}

/// What the events say, in their order. Players are user numbers, which change when somebody connects again.
#[derive(Clone, Debug)]
enum Note {
    MatchStart,
    MatchEnd,
    RoundStart,
    RoundEnd { winner: i64, reason: i64 },
    Team { user: i64, new: i64, old: i64 },
    Spawn { user: i64, team: i64 },
    Death { user: i64, killer: i64, weapon: String, headshot: bool },
}

const EVENTS: &[&str] = &[
    "begin_new_match",
    "cs_win_panel_match",
    "round_start",
    "round_end",
    "player_team",
    "player_spawn",
    "player_death",
];

impl Note {
    fn new(event: &Event) -> Option<Note> {
        let user = event.number("userid");
        Some(match event.name {
            "begin_new_match" => Note::MatchStart,
            "cs_win_panel_match" => Note::MatchEnd,
            "round_start" => Note::RoundStart,
            "round_end" => Note::RoundEnd { winner: event.number("winner"), reason: event.number("reason") },
            "player_team" => Note::Team { user, new: event.number("team"), old: event.number("oldteam") },
            "player_spawn" => Note::Spawn { user, team: event.number("teamnum") },
            "player_death" => Note::Death {
                user,
                killer: event.number("attacker"),
                weapon: event.text("weapon"),
                headshot: event.number("headshot") != 0,
            },
            _ => return None,
        })
    }
}

impl Match {
    pub fn read(demo: &Demo) -> Result<Match, String> {
        let mut notes = Vec::new();
        let contents = demo.events(EVENTS, &mut |event| {
            if let Some(note) = Note::new(&event) {
                notes.push((event.tick, note));
            }
        })?;
        Ok(build(demo, &notes, &contents))
    }
}

/// A round while it is put together. `first` and `last` are positions in the notes.
struct Part {
    first: usize,
    start: i64,
    /// Position and time of its end, and who won.
    end: Option<(usize, i64, Side)>,
    /// Positions of the deaths.
    deaths: Vec<usize>,
}

/// Only the rounds that count: not the warmup, and not what was played before the match was started again.
fn find_rounds(notes: &[(i64, Note)]) -> Vec<Part> {
    let new = |first, start| Part { first, start, end: None, deaths: Vec::new() };
    let mut rounds: Vec<Part> = Vec::new();
    let mut before_restart = Vec::new();
    for (at, (tick, note)) in notes.iter().enumerate() {
        let open = rounds.last().is_some_and(|r| r.end.is_none());
        match note {
            Note::MatchStart => {
                if rounds.iter().any(|r| r.end.is_some()) {
                    before_restart = rounds;
                }
                rounds = vec![new(at, *tick)];
            }
            // Whatever follows is the next match or its warmup.
            Note::MatchEnd => break,
            Note::RoundStart => {
                if open {
                    rounds.pop(); // started again without an end
                }
                rounds.push(new(at, *tick));
            }
            Note::RoundEnd { winner, reason } => {
                if !open {
                    let start = rounds.last().map_or(0, |r| r.end.map_or(0, |e| e.1));
                    rounds.push(new(at, start)); // its start is not in the demo
                }
                match Side::new(*winner).filter(|_| *reason != GAME_COMMENCING) {
                    Some(winner) => rounds.last_mut().expect("just added").end = Some((at, *tick, winner)),
                    None => drop(rounds.pop()),
                }
            }
            Note::Death { .. } => {
                if rounds.is_empty() {
                    rounds.push(new(0, 0)); // the demo begins during a round
                }
                rounds.last_mut().expect("just added").deaths.push(at);
            }
            Note::Team { .. } | Note::Spawn { .. } => {}
        }
    }
    // A match that was only started again at the end of the demo has not replaced the one before.
    if !rounds.iter().any(|r| r.end.is_some()) && !before_restart.is_empty() {
        rounds = before_restart;
    }
    if rounds.last().is_some_and(|r| r.end.is_none() && r.deaths.is_empty()) {
        rounds.pop();
    }
    rounds
}

/// Who was on which side at what time.
struct Sides {
    /// For each player: positions in the notes from which on they were on a side, or on none.
    changes: Vec<Vec<(usize, Option<Side>)>>,
}

impl Sides {
    fn new(notes: &[(i64, Note)], people: &People) -> Sides {
        let mut changes = vec![Vec::new(); people.list.len()];
        for (at, (_, note)) in notes.iter().enumerate() {
            let (user, before, now) = match *note {
                Note::Team { user, new, old } => (user, Side::new(old), Side::new(new)),
                // Demos often begin after everybody has joined, so the first news about a player is often late.
                Note::Spawn { user, team } => (user, Side::new(team), Side::new(team)),
                _ => continue,
            };
            let Some(&player) = people.by_user.get(&user) else { continue };
            let changes: &mut Vec<_> = &mut changes[player];
            if changes.is_empty() {
                changes.push((0, before));
            }
            changes.push((at, now));
        }
        Sides { changes }
    }

    fn at(&self, player: usize, position: usize) -> Option<Side> {
        self.changes[player].iter().rev().find(|c| c.0 <= position)?.1
    }
}

/// Everybody once, also those who connected several times.
struct People {
    list: Vec<Player>,
    by_user: HashMap<i64, usize>,
}

impl People {
    fn new(contents: &Contents) -> People {
        let mut users: Vec<_> = contents.players.iter().collect();
        users.sort_unstable_by_key(|u| u.0);
        let mut people = People { list: Vec::new(), by_user: HashMap::new() };
        for (&user, player) in users {
            let steam_id = (player.steam_id != 0).then(|| player.steam_id.to_string());
            let same = |p: &Player| p.steam_id == steam_id && (steam_id.is_some() || p.name == player.name);
            let at = people.list.iter().position(same).unwrap_or_else(|| {
                people.list.push(Player { name: String::new(), steam_id: steam_id.clone(), team: None, kills: 0 });
                people.list.len() - 1
            });
            people.list[at].name = player.name.clone(); // the newest one
            people.by_user.insert(user, at);
        }
        people
    }
}

fn build(demo: &Demo, notes: &[(i64, Note)], contents: &Contents) -> Match {
    let mut people = People::new(contents);
    for (_, note) in notes {
        if let Note::Death { user, killer, .. } = note {
            for user in [user, killer].into_iter().filter(|u| **u != 0) {
                people.by_user.entry(*user).or_insert_with(|| {
                    let name = format!("Player {user}"); // the demo does not say who this is
                    people.list.push(Player { name, steam_id: None, team: None, kills: 0 });
                    people.list.len() - 1
                });
            }
        }
    }
    let sides = Sides::new(notes, &people);
    let parts = find_rounds(notes);
    let everybody = 0..people.list.len();

    // A round is looked at when it ends: at its start, some players may not have changed sides yet.
    let last_note = |p: &Part| p.end.map(|e| e.0).or(p.deaths.last().copied()).unwrap_or(p.first);
    let mut swapped = vec![false; parts.len()];
    for i in 1..parts.len() {
        let (before, now) = (last_note(&parts[i - 1]), last_note(&parts[i]));
        let both = everybody.clone().filter_map(|p| Some((sides.at(p, before)?, sides.at(p, now)?)));
        let (changed, stayed): (Vec<_>, Vec<_>) = both.partition(|(before, now)| before != now);
        swapped[i] = swapped[i - 1] != (changed.len() > stayed.len());
    }

    let mut team: Vec<Option<Side>> = everybody
        .map(|p| {
            let known = |(i, part): (usize, &Part)| Some(sides.at(p, last_note(part))?.swap_if(swapped[i]));
            parts.iter().enumerate().rev().find_map(known)
        })
        .collect();

    // (round, position in the notes, victim, killer)
    let mut deaths = Vec::new();
    for (round, part) in parts.iter().enumerate() {
        for &at in &part.deaths {
            let Note::Death { user, killer, .. } = &notes[at].1 else { continue };
            deaths.push((round, at, people.by_user[user], people.by_user.get(killer).copied()));
        }
    }
    // Those about whom the demo says nothing are on the other side than the players they fought.
    let mut learned = true;
    while learned {
        learned = false;
        for &(_, _, victim, killer) in &deaths {
            let Some(killer) = killer.filter(|k| *k != victim) else { continue };
            for (unknown, known) in [(victim, killer), (killer, victim)] {
                if let (None, Some(side)) = (team[unknown], team[known]) {
                    team[unknown] = Some(side.other());
                    learned = true;
                }
            }
        }
    }

    let mut kills = Vec::new();
    for &(round, at, victim, killer) in &deaths {
        let (tick, Note::Death { weapon, headshot, .. }) = &notes[at] else { continue };
        let Some(killer) = killer.filter(|k| *k != victim) else { continue };
        let side = |p: usize| sides.at(p, at).or(team[p].map(|t| t.swap_if(swapped[round])));
        let (killer_side, victim_side) = (side(killer), side(victim));
        if killer_side.is_some() && killer_side == victim_side {
            continue;
        }
        let killer_death = deaths.iter().find(|d| (d.0, d.2) == (round, killer)).map(|d| notes[d.1].0);
        let (weapon, headshot) = (weapon_name(weapon), *headshot);
        kills.push(Kill {
            round,
            tick: *tick,
            killer,
            victim,
            killer_side,
            victim_side,
            weapon,
            headshot,
            killer_death,
        });
        people.list[killer].kills += 1;
    }

    let mut moments: Vec<Moment> = Vec::new();
    for (i, kill) in kills.iter().enumerate() {
        match moments.iter_mut().find(|m| (m.round, m.player) == (kill.round, kill.killer)) {
            Some(moment) => moment.kills.push(i),
            None => moments.push(Moment { round: kill.round, player: kill.killer, kills: vec![i] }),
        }
    }

    let last_tick = notes.last().map_or(0, |n| n.0);
    let mut score = [0, 0];
    let rounds = parts.iter().enumerate().map(|(i, part)| {
        let winner = part.end.map(|e| e.2);
        if let Some(winner) = winner {
            score[winner.swap_if(swapped[i]) as usize] += 1;
        }
        let end = part.end.map_or(last_tick, |e| e.1);
        let until = parts.get(i + 1).map_or(demo.ticks, |next| next.start).max(end);
        Round { number: i + 1, start: part.start, end, until, winner, score }
    });
    let rounds = rounds.collect();

    let mut players = people.list;
    for (player, team) in players.iter_mut().zip(team) {
        player.team = team;
    }
    let (map, ticks, tickrate) = (demo.map.clone(), demo.ticks, demo.tickrate);
    Match { map, ticks, tickrate, complete: contents.complete, players, rounds, kills, moments }
}

/// The name that players know.
fn weapon_name(name: &str) -> String {
    let known = match name.strip_suffix("_off").unwrap_or(name) {
        "ak47" => "AK-47",
        "aug" => "AUG",
        "awp" => "AWP",
        "bizon" => "PP-Bizon",
        "cz75a" => "CZ75-Auto",
        "deagle" => "Desert Eagle",
        "decoy" => "Decoy",
        "elite" => "Dual Berettas",
        "famas" => "FAMAS",
        "fiveseven" => "Five-SeveN",
        "flashbang" => "Flashbang",
        "g3sg1" => "G3SG1",
        "galilar" => "Galil AR",
        "glock" => "Glock-18",
        "hegrenade" => "HE Grenade",
        "hkp2000" => "P2000",
        "inferno" | "molotov" | "incgrenade" => "Fire",
        "m249" => "M249",
        "m4a1" => "M4A4",
        "m4a1_silencer" => "M4A1-S",
        "mac10" => "MAC-10",
        "mag7" => "MAG-7",
        "mp5sd" => "MP5-SD",
        "mp7" => "MP7",
        "mp9" => "MP9",
        "negev" => "Negev",
        "nova" => "Nova",
        "p250" => "P250",
        "p90" => "P90",
        "revolver" => "R8 Revolver",
        "sawedoff" => "Sawed-Off",
        "scar20" => "SCAR-20",
        "sg556" => "SG 553",
        "smokegrenade" => "Smoke",
        "ssg08" => "SSG 08",
        "taser" => "Zeus x27",
        "tec9" => "Tec-9",
        "ump45" => "UMP-45",
        "usp_silencer" => "USP-S",
        "xm1014" => "XM1014",
        other if other.starts_with("knife") || other == "bayonet" => "Knife",
        other => other,
    };
    known.into()
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::demo;

    /// A match of two against two: users 1 and 2 begin as T, 3 and 4 as CT.
    struct Story {
        notes: Vec<(i64, Note)>,
        players: HashMap<i64, demo::Player>,
        tick: i64,
    }

    const T: i64 = 2;
    const CT: i64 = 3;

    impl Story {
        fn new() -> Story {
            let mut story = Story { notes: Vec::new(), players: HashMap::new(), tick: 0 };
            (1..=4).for_each(|user| story.join(user, &format!("p{user}"), 76561198000000000 + user as u64));
            story
        }

        fn with_teams() -> Story {
            let mut story = Story::new();
            for (user, new) in [(1, T), (2, T), (3, CT), (4, CT)] {
                story.note(Note::Team { user, new, old: 0 });
            }
            story
        }

        fn join(&mut self, user: i64, name: &str, steam_id: u64) {
            self.players.insert(user, demo::Player { name: name.into(), steam_id });
        }

        fn note(&mut self, note: Note) -> &mut Story {
            self.tick += 100;
            self.notes.push((self.tick, note));
            self
        }

        fn kill(&mut self, killer: i64, user: i64) -> &mut Story {
            self.note(Note::Death { user, killer, weapon: "ak47".into(), headshot: false })
        }

        fn round(&mut self, winner: i64, kills: &[(i64, i64)]) -> &mut Story {
            self.note(Note::RoundStart);
            for &(killer, user) in kills {
                self.kill(killer, user);
            }
            self.note(Note::RoundEnd { winner, reason: 9 })
        }

        fn swap(&mut self, users: &[(i64, i64)]) -> &mut Story {
            for &(user, new) in users {
                self.note(Note::Team { user, new, old: 5 - new });
            }
            self
        }

        fn end(&self) -> Match {
            let demo = Demo { path: "a.dem".into(), map: "de_dust2".into(), ticks: self.tick + 1000, tickrate: 128.0 };
            build(&demo, &self.notes, &Contents { players: self.players.clone(), complete: true })
        }
    }

    fn sides(m: &Match) -> Vec<(Option<Side>, Option<Side>)> {
        m.kills.iter().map(|k| (k.killer_side, k.victim_side)).collect()
    }

    const TERROR: Option<Side> = Some(Side::T);
    const COUNTER: Option<Side> = Some(Side::Ct);

    #[test]
    fn warmup_and_restarts_do_not_count() {
        let mut story = Story::with_teams();
        story.round(T, &[(1, 3)]).round(CT, &[(3, 1)]).note(Note::RoundStart).note(Note::MatchStart);
        story.kill(1, 4).note(Note::RoundEnd { winner: T, reason: 9 }).round(CT, &[(4, 2)]);
        let m = story.end();
        assert_eq!(m.rounds.iter().map(|r| (r.number, r.score)).collect::<Vec<_>>(), [(1, [1, 0]), (2, [1, 1])]);
        assert_eq!(m.kills.len(), 2);

        // Nothing was played after this start, so the match before it is still the one to show.
        assert_eq!(story.note(Note::MatchStart).end().rounds.len(), 2);
        // After the end, the server warms up for the next match.
        story.round(T, &[]).note(Note::MatchEnd).note(Note::MatchStart).round(CT, &[(1, 3)]);
        assert_eq!(story.end().rounds.len(), 1);
    }

    #[test]
    fn a_round_that_only_commences_the_game_does_not_count() {
        let mut story = Story::with_teams();
        story.note(Note::RoundEnd { winner: 1, reason: GAME_COMMENCING }).round(T, &[(1, 3)]);
        assert_eq!(story.end().rounds.len(), 1);
    }

    #[test]
    fn teams_keep_their_score_when_they_change_sides() {
        let mut story = Story::new(); // as in most demos, the first news about the teams comes at half-time
        story.note(Note::MatchStart).kill(1, 3).note(Note::RoundEnd { winner: T, reason: 9 });
        story.swap(&[(1, CT), (2, CT), (3, T), (4, T)]).round(CT, &[(1, 3)]);
        story.swap(&[(1, T), (2, T), (3, CT), (4, CT)]).round(CT, &[(3, 1)]).round(CT, &[(4, 1)]); // overtime
        let m = story.end();
        assert_eq!(m.rounds.last().unwrap().score, [2, 2]);
        assert_eq!(m.players.iter().map(|p| p.team).collect::<Vec<_>>(), [TERROR, TERROR, COUNTER, COUNTER]);
        assert_eq!(sides(&m), [(TERROR, COUNTER), (COUNTER, TERROR), (COUNTER, TERROR), (COUNTER, TERROR)]);
    }

    #[test]
    fn sides_are_known_in_a_demo_that_ends_before_half_time() {
        let mut story = Story::new();
        story.note(Note::MatchStart).kill(3, 1).kill(2, 3).note(Note::RoundEnd { winner: CT, reason: 9 });
        assert_eq!(sides(&story.end()), [(None, None), (None, None)]);
        story.note(Note::Spawn { user: 1, team: T }); // the others follow from who fought whom
        assert_eq!(sides(&story.end()), [(COUNTER, TERROR), (TERROR, COUNTER)]);
    }

    #[test]
    fn only_kills_of_enemies_are_kills() {
        let mut story = Story::with_teams();
        story.note(Note::RoundStart).kill(1, 2).kill(0, 3).kill(4, 4).kill(1, 4);
        let m = story.note(Note::RoundEnd { winner: T, reason: 9 }).end();
        assert_eq!(m.kills.iter().map(|k| (k.killer, k.victim)).collect::<Vec<_>>(), [(0, 3)]);
    }

    #[test]
    fn a_demo_can_begin_and_end_during_a_round() {
        let mut story = Story::with_teams();
        story.kill(1, 3).note(Note::RoundEnd { winner: T, reason: 9 }).kill(1, 4); // the last kill comes after the end
        story.note(Note::RoundStart).kill(3, 1);
        let m = story.end();
        assert_eq!(m.rounds.iter().map(|r| r.winner).collect::<Vec<_>>(), [TERROR, None]);
        assert_eq!(m.moments.iter().map(|m| (m.round, m.kills.len())).collect::<Vec<_>>(), [(0, 2), (1, 1)]);
        assert_eq!((m.rounds[0].start, m.rounds[0].until, m.rounds[1].until), (0, m.rounds[1].start, m.ticks));
    }

    #[test]
    fn who_connects_again_is_listed_once() {
        let mut story = Story::with_teams();
        story.round(T, &[(1, 3)]);
        story.join(9, "new name", 76561198000000001);
        story.note(Note::Team { user: 1, new: 0, old: T }).note(Note::Team { user: 9, new: T, old: 0 });
        let m = story.round(T, &[(9, 4)]).end();
        assert_eq!(m.players.len(), 4);
        assert_eq!((m.players[0].name.as_str(), m.players[0].kills, m.players[0].team), ("new name", 2, TERROR));
    }

    #[test]
    fn bots_have_no_steam_id() {
        let mut story = Story::with_teams();
        story.join(5, "BOT Kyle", 0);
        story.join(6, "BOT Moe", 0);
        story.note(Note::Team { user: 5, new: T, old: 0 }).note(Note::Team { user: 6, new: CT, old: 0 });
        let m = story.round(T, &[(5, 6)]).end();
        assert_eq!((m.players[m.kills[0].killer].steam_id.clone(), m.players.len()), (None, 6));
    }

    #[test]
    fn deaths_of_killers_are_noted_for_their_round() {
        let mut story = Story::with_teams();
        let m = story.round(CT, &[(1, 3), (4, 1)]).round(CT, &[(4, 1)]).end();
        assert_eq!(m.kills.iter().map(|k| k.killer_death).collect::<Vec<_>>(), [Some(m.kills[1].tick), None, None]);
    }

    #[test]
    #[ignore = "needs real demos; see tests/match_reference.mjs"]
    fn real_demos_give_the_same_as_the_reference() {
        let folder = std::env::var("FRAGFX_DEMOS").expect("FRAGFX_DEMOS is the folder of the demos");
        for file in std::fs::read_dir(folder).unwrap().map(|f| f.unwrap().path()) {
            if file.extension().is_none_or(|e| e != "dem") {
                continue;
            }
            let began = std::time::Instant::now();
            let m = Match::read(&Demo::read(file.clone()).unwrap()).unwrap();
            println!("{}: {} kills, {:?}", file.display(), m.kills.len(), began.elapsed());
            let number = |side: Option<Side>| side.map_or(0, |s| s as i64 + 2);
            let id = |player: usize| m.players[player].steam_id.clone().unwrap_or_else(|| panic!("{:?}", m.players));
            let kills = m.kills.iter().map(|k| {
                let (killer, victim) = (id(k.killer), id(k.victim));
                serde_json::json!([k.tick, killer, number(k.killer_side), victim, number(k.victim_side), k.headshot])
            });
            let kills = kills.collect::<Vec<_>>();
            let rounds = m.rounds.iter().map(|r| serde_json::json!([r.start, r.end, number(r.winner)]));
            let reference = std::fs::read(format!("{}.reference.json", file.display())).unwrap();
            let reference: serde_json::Value = serde_json::from_slice(&reference).unwrap();
            assert_eq!(serde_json::json!(kills), reference["kills"]);
            assert_eq!(serde_json::Value::from_iter(rounds), reference["rounds"]);
            // The reference has the score by side, and FragFX by team.
            let mut score = m.rounds.last().unwrap().score.map(u64::from);
            let mut expected = ["ct", "t"].map(|side| reference["score"][side].as_u64().unwrap());
            score.sort_unstable();
            expected.sort_unstable();
            assert_eq!(score, expected);
            assert!(m.complete);
        }
    }
}
