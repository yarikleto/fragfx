//! The game saves the size of a changed display as if the player had chosen it. This puts its settings back.
use crate::setup::STEAM_APP;
use std::collections::HashSet;
use std::fs;
use std::io::ErrorKind;
use std::path::{Path, PathBuf};

/// The player's settings, and what the game last found right for the display. If the second one does not fit the display,
/// the next start of the game changes the first one.
const FILES: [&str; 2] = ["video.txt", "videodefaults.txt"];

/// The video settings of every Steam account. They are put back when this is dropped, so the game must have ended by then.
pub(crate) struct Kept(Vec<Account>);

struct Account {
    folder: PathBuf,
    files: [Saved; 2],
    changes: HashSet<PathBuf>,
}

struct Saved {
    file: PathBuf,
    /// None: the game had not saved any.
    content: Option<Vec<u8>>,
}

pub(crate) fn keep(steam_accounts: &Path) -> Kept {
    let accounts = fs::read_dir(steam_accounts).into_iter().flatten().flatten();
    let folders = accounts.map(|account| settings_folder(&account.path())).filter(|folder| folder.is_dir());
    Kept(folders.filter_map(Account::keep).collect())
}

impl Account {
    fn keep(folder: PathBuf) -> Option<Account> {
        let [settings, defaults] = FILES.map(|name| Saved::read(folder.join(name)));
        Some(Account { files: [settings?, defaults?], changes: changes(&folder), folder })
    }

    fn put_back(&self) {
        self.files.iter().for_each(Saved::put_back);
        for change in changes(&self.folder).difference(&self.changes) {
            let _ = fs::remove_file(change);
        }
    }
}

impl Saved {
    fn read(file: PathBuf) -> Option<Saved> {
        let content = match fs::read(&file) {
            Ok(content) => Some(content),
            Err(e) if e.kind() == ErrorKind::NotFound => None,
            Err(_) => return None, // what cannot be read cannot be put back
        };
        Some(Saved { file, content })
    }

    fn put_back(&self) {
        if fs::read(&self.file).ok() != self.content {
            let _ = match &self.content {
                Some(content) => fs::write(&self.file, content),
                None => fs::remove_file(&self.file),
            };
        }
    }
}

impl Drop for Kept {
    fn drop(&mut self) {
        self.0.iter().for_each(Account::put_back);
    }
}

fn settings_folder(account: &Path) -> PathBuf {
    account.join(STEAM_APP).join("local/cfg")
}

/// The game writes one such file each time it finds another display.
fn changes(folder: &Path) -> HashSet<PathBuf> {
    let files = fs::read_dir(folder).into_iter().flatten().flatten();
    let is_change = |name: &str| name.starts_with("video.change") && name.ends_with(".txt");
    files.filter(|file| is_change(&file.file_name().to_string_lossy())).map(|file| file.path()).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    struct Steam(tempfile::TempDir);

    impl Steam {
        fn new(accounts: &[&str]) -> Steam {
            let steam = Steam(tempfile::tempdir().unwrap());
            accounts
                .iter()
                .for_each(|account| fs::create_dir_all(settings_folder(&steam.0.path().join(account))).unwrap());
            steam
        }
        fn path(&self, account: &str, file: &str) -> PathBuf {
            settings_folder(&self.0.path().join(account)).join(file)
        }
        fn write(&self, account: &str, file: &str, text: &str) {
            fs::write(self.path(account, file), text).unwrap();
        }
        fn files(&self, account: &str) -> Vec<(String, String)> {
            let files = fs::read_dir(self.path(account, "")).unwrap().map(|file| file.unwrap().path());
            let mut files: Vec<_> = files
                .map(|file| {
                    (file.file_name().unwrap().to_string_lossy().into_owned(), fs::read_to_string(&file).unwrap())
                })
                .collect();
            files.sort();
            files
        }
    }

    #[test]
    fn settings_of_every_account_are_put_back() {
        let steam = Steam::new(&["1", "2"]);
        steam.write("1", "video.txt", "1710 x 1107");
        steam.write("1", "videodefaults.txt", "1710 x 1107");
        steam.write("2", "video.txt", "1280 x 960");
        steam.write("2", "videodefaults.txt", "1710 x 1107");
        let before = ["1", "2"].map(|account| steam.files(account));

        let kept = keep(steam.0.path());
        for (account, file) in
            [("1", "video.txt"), ("1", "videodefaults.txt"), ("2", "video.txt"), ("2", "videodefaults.txt")]
        {
            steam.write(account, file, "1920 x 1243");
        }
        drop(kept);

        assert_eq!(["1", "2"].map(|account| steam.files(account)), before);
    }

    #[test]
    fn only_new_files_about_changes_are_removed() {
        let steam = Steam::new(&["1"]);
        for file in ["video.txt", "video.change1.txt", "config.cfg"] {
            steam.write("1", file, "old");
        }
        let kept = keep(steam.0.path());
        steam.write("1", "video.change2.txt", "new");
        steam.write("1", "screenshots.txt", "new");
        drop(kept);

        let names: Vec<_> = steam.files("1").into_iter().map(|(name, _)| name).collect();
        assert_eq!(names, ["config.cfg", "screenshots.txt", "video.change1.txt", "video.txt"]);
    }

    #[test]
    fn settings_that_did_not_exist_are_removed() {
        let steam = Steam::new(&["1"]);
        let kept = keep(steam.0.path());
        steam.write("1", "video.txt", "1920 x 1243");
        steam.write("1", "videodefaults.txt", "1920 x 1243");
        drop(kept);
        assert_eq!(steam.files("1"), []);
    }

    #[test]
    fn unchanged_settings_are_not_written_again() {
        let steam = Steam::new(&["1"]);
        steam.write("1", "video.txt", "1710 x 1107");
        let changed = || fs::metadata(steam.path("1", "video.txt")).unwrap().modified().unwrap();
        let before = changed();
        drop(keep(steam.0.path()));
        assert_eq!(changed(), before);
    }

    #[test]
    fn steam_without_accounts_is_no_problem() {
        drop(keep(Path::new("/there/is/nothing")));
    }
}
