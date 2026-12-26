//! Reads CS:GO demos: the header, and the few game events that FragFX needs. Everything else in the file is skipped.
//! Ported from counter-strike-demo-parser (MIT, see licenses/counter-strike-demo-parser.txt).
use std::collections::HashMap;
use std::fs::{self, File};
use std::io::Read;
use std::path::PathBuf;

const HEADER: usize = 1072;

#[derive(Clone)]
pub struct Demo {
    pub path: PathBuf,
    pub map: String,
    pub ticks: i64,
    pub tickrate: f64,
}

impl Demo {
    /// Reads only the header.
    pub fn read(path: PathBuf) -> Result<Demo, String> {
        let shown = path.display();
        let mut header = Vec::new();
        File::open(&path)
            .and_then(|f| f.take(HEADER as u64).read_to_end(&mut header))
            .map_err(|e| format!("demo: {}", crate::cannot_read(&path, &e)))?;
        if header.starts_with(b"PBDEMS2") {
            return Err(format!("demo: {shown} is a CS2 demo; only CS:GO demos can be rendered"));
        }
        if !header.starts_with(b"HL2DEMO") || header.len() < HEADER {
            return Err(format!("demo: {shown} is not a CS:GO demo"));
        }
        let four = |at: usize| [header[at], header[at + 1], header[at + 2], header[at + 3]];
        let seconds = f64::from(f32::from_le_bytes(four(1056)));
        let ticks = i32::from_le_bytes(four(1060));
        let tickrate = f64::from(ticks) / seconds;
        if !(seconds > 0.0 && seconds < 1e6 && (1.0..=1000.0).contains(&tickrate)) {
            return Err(format!("demo: {shown} is damaged or incomplete: its header has no usable length"));
        }
        let map = text(&header[536..796]);
        Ok(Demo { path, map, ticks: ticks.into(), tickrate })
    }

    /// Reads the whole file and reports the events with these names.
    pub(crate) fn events(&self, names: &[&str], on_event: &mut dyn FnMut(Event)) -> Result<Contents, String> {
        let file = fs::read(&self.path).map_err(|e| format!("demo: {}", crate::cannot_read(&self.path, &e)))?;
        let mut reader = Reader::new(names, on_event);
        let complete = reader.frames(file.get(HEADER..).unwrap_or_default()).is_some();
        Ok(Contents { players: reader.players, complete })
    }
}

pub(crate) struct Contents {
    /// Everybody who was on the server at some time, by the user number that events use.
    pub players: HashMap<i64, Player>,
    /// False if the file ends early or is damaged at some point. Everything before that was read.
    pub complete: bool,
}

#[derive(Clone, PartialEq, Debug)]
pub(crate) struct Player {
    pub name: String,
    /// SteamID64, or 0 for a bot.
    pub steam_id: u64,
}

pub(crate) struct Event<'a> {
    pub tick: i64,
    pub name: &'a str,
    values: Vec<(&'a str, Field<'a>)>,
}

impl Event<'_> {
    /// 0 if the event has no such number, as in the game.
    pub fn number(&self, key: &str) -> i64 {
        match self.values.iter().find(|v| v.0 == key) {
            Some((_, Field::Number(n))) => *n as i64,
            _ => 0,
        }
    }

    pub fn text(&self, key: &str) -> String {
        match self.values.iter().find(|v| v.0 == key) {
            Some((_, Field::Bytes(b))) => String::from_utf8_lossy(b).into_owned(),
            _ => String::new(),
        }
    }
}

/// The names of the values that an event has, in the order in which it sends them.
struct Descriptor {
    name: String,
    keys: Vec<String>,
}

struct Reader<'a> {
    names: &'a [&'a str],
    on_event: &'a mut dyn FnMut(Event),
    tick: i64,
    descriptors: HashMap<u64, Descriptor>,
    tables: Vec<Table>,
    players: HashMap<i64, Player>,
}

/// A string table. Only the one with the players is read.
struct Table {
    has_players: bool,
    index_bits: u32,
    /// The length of the data of each entry, if it is always the same.
    data_bits: Option<u32>,
}

// Below, None means that the file is damaged or ends too early.
impl<'a> Reader<'a> {
    fn new(names: &'a [&'a str], on_event: &'a mut dyn FnMut(Event)) -> Self {
        let (descriptors, players) = (HashMap::new(), HashMap::new());
        Reader { names, on_event, tick: 0, descriptors, tables: Vec::new(), players }
    }

    fn frames(&mut self, file: &[u8]) -> Option<()> {
        let mut bytes = Bytes(file);
        loop {
            let kind = bytes.byte()?;
            self.tick = bytes.int()?.into();
            bytes.take(1)?; // player slot
            match kind {
                1 | 2 => {
                    bytes.take(152 + 8)?; // camera and sequence numbers
                    self.packet(bytes.block()?)?;
                }
                3 => {}
                4 | 6 => drop(bytes.block()?),
                5 | 8 => {
                    bytes.take(4)?;
                    bytes.block()?;
                }
                7 => return Some(()),
                9 => self.all_tables(bytes.block()?)?,
                _ => return None,
            }
        }
    }

    fn packet(&mut self, data: &[u8]) -> Option<()> {
        let mut bytes = Bytes(data);
        while !bytes.0.is_empty() {
            let kind = bytes.varint()?;
            let size = bytes.varint()?;
            let message = bytes.take(size.try_into().ok()?)?;
            // The size is known, so a damaged message does no harm to the next ones.
            let _ = match kind {
                12 => self.new_table(message),
                13 => self.changed_table(message),
                25 => self.event(message),
                30 => self.event_list(message),
                _ => None,
            };
        }
        Some(())
    }

    fn event_list(&mut self, message: &[u8]) -> Option<()> {
        for (_, descriptor) in fields(message).filter(|f| f.0 == 1) {
            let (mut id, mut name, mut keys) = (0, String::new(), Vec::new());
            for (field, value) in fields(descriptor.bytes()?) {
                match field {
                    1 => id = value.number()?,
                    2 => name = String::from_utf8_lossy(value.bytes()?).into_owned(),
                    3 => {
                        let key = fields(value.bytes()?).find(|f| f.0 == 2)?.1;
                        keys.push(String::from_utf8_lossy(key.bytes()?).into_owned());
                    }
                    _ => {}
                }
            }
            if self.names.contains(&name.as_str()) {
                self.descriptors.insert(id, Descriptor { name, keys });
            }
        }
        Some(())
    }

    fn event(&mut self, message: &[u8]) -> Option<()> {
        let id = fields(message).find(|f| f.0 == 2)?.1.number()?;
        let descriptor = self.descriptors.get(&id)?;
        let sent = fields(message).filter(|f| f.0 == 3);
        let mut values = Vec::new();
        for (key, (_, value)) in descriptor.keys.iter().zip(sent) {
            // Field 1 is the type; the value is in one of the others.
            if let Some((_, value)) = fields(value.bytes()?).find(|f| f.0 != 1) {
                values.push((key.as_str(), value));
            }
        }
        (self.on_event)(Event { tick: self.tick, name: &descriptor.name, values });
        Some(())
    }

    fn new_table(&mut self, message: &[u8]) -> Option<()> {
        let field = |number| fields(message).find(|f| f.0 == number).map(|f| f.1);
        let number = |n| field(n).and_then(|v| v.number()).unwrap_or(0);
        let table = Table {
            has_players: field(1).and_then(|v| v.bytes()) == Some(b"userinfo"),
            index_bits: number(2).clamp(1, 1 << 20).next_power_of_two().trailing_zeros(),
            data_bits: (number(4) != 0).then_some(number(6) as u32),
        };
        // Other tables count too, because changes name a table by its position.
        self.tables.push(table);
        self.table_entries(self.tables.len() - 1, number(3), field(8)?.bytes()?)
    }

    fn changed_table(&mut self, message: &[u8]) -> Option<()> {
        let field = |number| fields(message).find(|f| f.0 == number).map(|f| f.1);
        let number = |n| field(n).and_then(|v| v.number()).unwrap_or(0);
        self.table_entries(number(1) as usize, number(2), field(3)?.bytes()?)
    }

    fn table_entries(&mut self, table: usize, count: u64, data: &[u8]) -> Option<()> {
        let &Table { has_players, index_bits, data_bits } = self.tables.get(table)?;
        if !has_players {
            return Some(());
        }
        let mut bits = Bits { data, at: 0 };
        if count > 0 && bits.flag()? {
            return None; // packed in a way that CS:GO does not use
        }
        for _ in 0..count {
            if !bits.flag()? {
                bits.take(index_bits)?;
            }
            if bits.flag()? {
                if bits.flag()? {
                    bits.take(5 + 5)?; // the name begins like an earlier one
                }
                while bits.take(8)? != 0 {}
            }
            if bits.flag()? {
                let length = match data_bits {
                    Some(length) => length,
                    None => bits.take(14)? * 8,
                };
                let whole = (0..length / 8).map(|_| bits.take(8).map(|b| b as u8)).collect::<Option<Vec<_>>>()?;
                bits.take(length % 8)?;
                self.player(&whole);
            }
        }
        Some(())
    }

    /// A copy of all tables, which some demos have at the start.
    fn all_tables(&mut self, data: &[u8]) -> Option<()> {
        let mut bytes = Bytes(data);
        for _ in 0..bytes.byte()? {
            let has_players = bytes.name()? == b"userinfo";
            for list in 0..2 {
                if list == 1 && bytes.byte()? == 0 {
                    break;
                }
                for _ in 0..bytes.short()? {
                    bytes.name()?;
                    let size = bytes.short()?;
                    let entry = bytes.take(size.into())?;
                    if has_players {
                        self.player(entry);
                    }
                }
            }
        }
        Some(())
    }

    /// The game's player_info_t. Its numbers have the highest byte first.
    fn player(&mut self, data: &[u8]) {
        let (Some(id), Some(name), Some(user), Some(bot)) =
            (data.get(8..16), data.get(16..144), data.get(144..148), data.get(316))
        else {
            return;
        };
        let number = |bytes: &[u8]| bytes.iter().fold(0, |n, b| n << 8 | u64::from(*b));
        let steam_id = if *bot == 0 { number(id) } else { 0 };
        self.players.insert(number(user) as i64, Player { name: text(name), steam_id });
    }
}

/// Text in a field of fixed size.
fn text(field: &[u8]) -> String {
    String::from_utf8_lossy(field.split(|&b| b == 0).next().unwrap_or_default()).into_owned()
}

struct Bytes<'a>(&'a [u8]);

impl<'a> Bytes<'a> {
    fn take(&mut self, count: usize) -> Option<&'a [u8]> {
        let (taken, rest) = self.0.split_at_checked(count)?;
        self.0 = rest;
        Some(taken)
    }

    fn byte(&mut self) -> Option<u8> {
        Some(self.take(1)?[0])
    }

    fn short(&mut self) -> Option<u16> {
        Some(u16::from_le_bytes(self.take(2)?.try_into().ok()?))
    }

    fn int(&mut self) -> Option<i32> {
        Some(i32::from_le_bytes(self.take(4)?.try_into().ok()?))
    }

    /// Data with its length before it.
    fn block(&mut self) -> Option<&'a [u8]> {
        let length = self.int()?;
        self.take(length.try_into().ok()?)
    }

    fn name(&mut self) -> Option<&'a [u8]> {
        let length = self.0.iter().position(|&b| b == 0)?;
        let name = self.take(length)?;
        self.take(1)?;
        Some(name)
    }

    fn varint(&mut self) -> Option<u64> {
        let mut value = 0;
        for shift in (0..64).step_by(7) {
            let byte = self.byte()?;
            value |= u64::from(byte & 0x7f) << shift;
            if byte < 0x80 {
                return Some(value);
            }
        }
        None
    }
}

/// Numbers with the lowest bit first, as string tables have them.
struct Bits<'a> {
    data: &'a [u8],
    at: usize,
}

impl Bits<'_> {
    /// At most 32 bits.
    fn take(&mut self, count: u32) -> Option<u32> {
        let mut value = 0;
        for bit in 0..count {
            let byte = self.data.get(self.at / 8)?;
            value |= u32::from(byte >> (self.at % 8) & 1) << bit;
            self.at += 1;
        }
        Some(value)
    }

    fn flag(&mut self) -> Option<bool> {
        Some(self.take(1)? == 1)
    }
}

/// A value of a protobuf message.
#[derive(Clone, Copy)]
enum Field<'a> {
    Number(u64),
    Bytes(&'a [u8]),
}

impl<'a> Field<'a> {
    fn number(self) -> Option<u64> {
        if let Field::Number(n) = self { Some(n) } else { None }
    }

    fn bytes(self) -> Option<&'a [u8]> {
        if let Field::Bytes(b) = self { Some(b) } else { None }
    }
}

/// The fields of a protobuf message, up to the first damaged one.
fn fields(message: &[u8]) -> impl Iterator<Item = (u64, Field<'_>)> {
    let mut bytes = Bytes(message);
    std::iter::from_fn(move || {
        let key = bytes.varint()?;
        let value = match key & 7 {
            0 => Field::Number(bytes.varint()?),
            1 => Field::Bytes(bytes.take(8)?),
            2 => {
                let length = bytes.varint()?;
                Field::Bytes(bytes.take(length.try_into().ok()?)?)
            }
            5 => Field::Bytes(bytes.take(4)?),
            _ => return None,
        };
        Some((key >> 3, value))
    })
}

/// Builds small demos, because real ones are large and show real people.
#[cfg(any(test, feature = "samples"))]
pub mod samples {
    use super::*;

    pub enum Value<'a> {
        Number(i64),
        Text(&'a str),
    }

    pub struct Sample {
        packets: Vec<u8>,
        events: Vec<String>,
        pub ticks: i32,
    }

    fn varint(mut n: u64) -> Vec<u8> {
        let mut bytes = Vec::new();
        while n >= 0x80 {
            bytes.push(n as u8 | 0x80);
            n >>= 7;
        }
        bytes.push(n as u8);
        bytes
    }

    fn number(field: u64, value: i64) -> Vec<u8> {
        [varint(field << 3), varint(value as u64)].concat()
    }

    fn block(field: u64, data: &[u8]) -> Vec<u8> {
        [&varint(field << 3 | 2), &varint(data.len() as u64), data].concat()
    }

    fn player_info(user: i32, name: &str, steam_id: u64) -> Vec<u8> {
        let mut info = vec![0; 340];
        info[8..16].copy_from_slice(&steam_id.to_be_bytes());
        info[16..16 + name.len()].copy_from_slice(name.as_bytes());
        info[144..148].copy_from_slice(&user.to_be_bytes());
        info[316] = u8::from(steam_id == 0);
        info
    }

    #[derive(Default)]
    struct BitWriter(Vec<bool>);

    impl BitWriter {
        fn put(&mut self, value: u32, count: u32) -> &mut Self {
            self.0.extend((0..count).map(|bit| value >> bit & 1 == 1));
            self
        }

        fn bytes(&self) -> Vec<u8> {
            self.0.chunks(8).map(|c| c.iter().enumerate().fold(0, |b, (i, on)| b | u8::from(*on) << i)).collect()
        }
    }

    impl Sample {
        pub fn new(ticks: i32) -> Sample {
            let mut sample = Sample { packets: Vec::new(), events: Vec::new(), ticks };
            let other = [block(1, b"downloadables"), number(2, 8192), block(8, &[])].concat();
            sample.message(0, 12, &other);
            sample.message(0, 12, &[block(1, b"userinfo"), number(2, 256), number(3, 0), block(8, &[])].concat());
            sample
        }

        fn frame(&mut self, kind: u8, tick: i32, data: &[u8]) {
            self.packets.push(kind);
            self.packets.extend(tick.to_le_bytes());
            self.packets.push(0);
            self.packets.extend(data);
        }

        pub fn message(&mut self, tick: i32, kind: u64, data: &[u8]) {
            let message = [varint(kind), varint(data.len() as u64), data.to_vec()].concat();
            let length = (message.len() as i32).to_le_bytes();
            self.frame(2, tick, &[&[0; 160][..], &length, &message].concat());
        }

        pub fn player(&mut self, tick: i32, user: i32, name: &str, steam_id: u64) {
            let mut bits = BitWriter::default();
            bits.put(0, 1); // not packed
            bits.put(0, 1).put(user as u32, 8); // position
            bits.put(1, 1).put(1, 1).put(3, 5).put(2, 5).put(u32::from(b'7'), 8).put(0, 8); // name of the entry
            bits.put(1, 1).put(340, 14);
            for byte in player_info(user, name, steam_id) {
                bits.put(byte.into(), 8);
            }
            self.message(tick, 13, &[number(1, 1), number(2, 1), block(3, &bits.bytes())].concat());
        }

        /// As it is in the copy of all tables.
        pub fn player_in_copy(&mut self, user: i32, name: &str, steam_id: u64) {
            let info = player_info(user, name, steam_id);
            let mut data = vec![2];
            data.extend(b"other\0\x01\0key\0\x02\0ab\0"); // one entry, no list for the client
            data.extend(b"userinfo\0\x01\x000\0");
            data.extend((info.len() as u16).to_le_bytes());
            data.extend(info);
            data.push(0);
            self.frame(9, 0, &[&(data.len() as i32).to_le_bytes()[..], &data].concat());
        }

        pub fn event(&mut self, tick: i32, name: &str, values: &[(&str, Value)]) {
            let id = self.events.iter().position(|e| e == name).unwrap_or_else(|| {
                let id = self.events.len();
                let keys = values.iter().flat_map(|v| block(3, &[number(1, 4), block(2, v.0.as_bytes())].concat()));
                let descriptor = [number(1, id as i64), block(2, name.as_bytes()), keys.collect()].concat();
                self.message(tick, 30, &block(1, &descriptor));
                self.events.push(name.into());
                id
            });
            let values = values.iter().flat_map(|(_, value)| {
                let value = match value {
                    Value::Number(n) => [number(1, 4), number(4, *n)].concat(),
                    Value::Text(t) => [number(1, 1), block(2, t.as_bytes())].concat(),
                };
                block(3, &value)
            });
            let message = [number(2, id as i64), values.collect()].concat();
            self.message(tick, 25, &message);
        }

        pub fn file(&self) -> Vec<u8> {
            let mut file = vec![0; HEADER];
            file[..7].copy_from_slice(b"HL2DEMO");
            file[536..544].copy_from_slice(b"de_dust2");
            file[1056..1060].copy_from_slice(&(self.ticks as f32 / 128.0).to_le_bytes());
            file[1060..1064].copy_from_slice(&self.ticks.to_le_bytes());
            file.extend(&self.packets);
            file.extend([7, 0, 0, 0, 0, 0]);
            file
        }
    }
}

#[cfg(test)]
mod tests {
    use super::samples::{Sample, Value::*};
    use super::*;

    type Seen = (Vec<(i64, i64, String)>, Contents);

    fn read(file: &[u8]) -> Seen {
        let folder = tempfile::tempdir().unwrap();
        let path = folder.path().join("a.dem");
        fs::write(&path, file).unwrap();
        let mut seen = Vec::new();
        let demo = Demo::read(path).unwrap();
        let contents = demo.events(&["player_death"], &mut |e| {
            seen.push((e.tick, e.number("attacker"), e.text("weapon")));
        });
        (seen, contents.unwrap())
    }

    fn sample() -> Vec<u8> {
        let mut sample = Sample::new(12800);
        sample.player_in_copy(3, "Аня", 76561198000000003);
        sample.player(10, 7, "bob", 76561198000000007);
        sample.player(10, 8, "BOT Kyle", 0);
        sample.event(400, "weapon_fire", &[("userid", Number(3))]);
        sample.event(500, "player_death", &[("attacker", Number(3)), ("weapon", Text("ak47"))]);
        sample.event(900, "player_death", &[("attacker", Number(7)), ("weapon", Text("awp"))]);
        sample.file()
    }

    #[test]
    fn players_and_events_are_read() {
        let (seen, contents) = read(&sample());
        assert_eq!(seen, [(500, 3, "ak47".into()), (900, 7, "awp".into())]);
        assert!(contents.complete);
        let player = |user| (contents.players[&user].name.as_str(), contents.players[&user].steam_id);
        assert_eq!(player(3), ("Аня", 76561198000000003));
        assert_eq!(player(7), ("bob", 76561198000000007));
        assert_eq!(player(8), ("BOT Kyle", 0));
    }

    #[test]
    fn a_file_that_ends_early_keeps_what_it_has() {
        let file = sample();
        let (seen, contents) = read(&file[..file.len() - 60]);
        assert_eq!(seen.len(), 1);
        assert!(!contents.complete);
    }

    #[test]
    fn damaged_files_never_stop_the_program() {
        let file = sample();
        for at in HEADER..file.len() {
            read(&file[..at]);
            for wrong in [0, 0x7f, 0xff] {
                let mut file = file.clone();
                file[at] = wrong;
                read(&file);
            }
        }
    }
}
