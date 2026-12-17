//! Linux Setup shares the original per-user save folder while each game keeps its own settings and mods.

use build_base::fsx;
use build_base::lock::{SAVE_WAIT, SaveLock};
use build_core::user_folder::{journal_pending, shared_folder};
use sha2::{Digest, Sha256};
use std::fs::{self, File, OpenOptions, TryLockError};
use std::io;
use std::os::unix::ffi::OsStrExt;
use std::path::{Path, PathBuf};

const PENDING: &str = ".setup-save-import";
const USER_ID: &str = "5a3c9e1f0b7d24680000000000000001";

pub(crate) struct Saves {
    pub(crate) root: PathBuf,
    pub(crate) profile: PathBuf,
    _held: SaveLock,
}

impl Saves {
    pub(crate) fn open(program: &Path) -> Result<Self, String> {
        let data = shared_folder(&|name| std::env::var_os(name))
            .ok_or("Set HOME or XDG_DATA_HOME to an absolute path for the Longshot saves.")?;
        let game = program.parent().filter(|path| !path.as_os_str().is_empty()).unwrap_or_else(|| Path::new("."));
        let game = game.canonicalize().map_err(|e| format!("{}: {e}", game.display()))?;
        Self::open_in(&game, &data)
    }

    fn open_in(game: &Path, root: &Path) -> Result<Self, String> {
        // Keep this lock across the migration, the game and its restarts.
        let held = SaveLock::take_within(root, SAVE_WAIT)
            .map_err(|e| e.to_string())?
            .ok_or("Another Longshot Setup game is using these saves. Close it before you start again.")?;
        let root = root.canonicalize().map_err(|e| e.to_string())?;
        let profile = game.join("profile");
        check_location(game, &root)
            .and_then(|()| migrate(game, &profile, &root))
            .map_err(|error| format!("Could not use the saves in {}: {error}", root.display()))?;
        Ok(Self { root, profile, _held: held })
    }
}

/// A linked user save can point outside the shared folder, provided it stays outside the game folder.
fn check_location(game: &Path, root: &Path) -> io::Result<()> {
    for sub in ["", "save", "save-work", "modstore", "setup-save-backups", &format!("save/{USER_ID}")] {
        match root.join(sub).canonicalize() {
            Ok(path) if path.starts_with(game) => {
                return Err(io::Error::other(format!("{} points into the game folder", path.display())));
            }
            Ok(_) => {}
            Err(e) if e.kind() == io::ErrorKind::NotFound => {}
            Err(e) => return Err(e),
        }
    }
    Ok(())
}

fn migrate(game: &Path, profile: &Path, root: &Path) -> io::Result<()> {
    let pending = root.join(PENDING);
    if pending.exists() {
        let _owners = save_owners(root)?;
        finish_import(root, &pending)?;
    }

    let local = profile.join(launcher_profile::SAVES);
    let backup = root.join("setup-save-backups").join(format!("{:x}", Sha256::digest(game.as_os_str().as_bytes())));
    let finished = backup.join(".checked");
    if finished.is_file() {
        return Ok(());
    }

    // Keep an independent copy of the old Setup saves even when the shared folder already has progress.
    if populated(&local.join("save"))? && !backup.exists() {
        let _owners = save_owners(&local)?;
        let parent = backup.parent().expect("backup has a parent");
        fs::create_dir_all(parent)?;
        publish(&backup, |stage| {
            for name in ["save", "modstore"] {
                copy_entry(&local.join(name), &stage.join(name), name == "save")?;
            }
            Ok(())
        })?;
        eprintln!("Longshot Setup: previous game-folder saves copied to {}.", backup.display());
    }

    let destination = root.join("save");
    if !has_progress(root)?
        && !destination.is_symlink()
        && !root.join("modstore").is_symlink()
        && !root.join("modstore/save").is_symlink()
    {
        let portable = game.join("user");
        let from = if has_progress(&backup)? { &backup } else { &portable };
        if has_progress(from)? {
            let _shared_owners = save_owners(root)?;
            let _source_owners = (from == &portable).then(|| save_owners(from)).transpose()?;
            if !has_progress(root)? {
                // A restart completes this same import before it considers a different install's files.
                publish(&pending, |stage| {
                    let before = stage.join("before");
                    fs::create_dir(&before)?;
                    copy_entry(&from.join("save"), &stage.join("save"), true)?;
                    fs::create_dir(stage.join("modstore"))?;
                    let mods = stage.join("modstore/save");
                    copy_entry(&from.join("modstore/save"), &mods, false)?;
                    fs::create_dir_all(mods)?;
                    Ok(())
                })?;
                finish_import(root, &pending)?;
            }
        }
    }
    if backup.is_dir() {
        File::create(finished)?.sync_all()?;
        File::open(backup)?.sync_all()?;
    }
    Ok(())
}

fn has_progress(root: &Path) -> io::Result<bool> {
    for folder in [root.join("save"), root.join("save").join(USER_ID)] {
        if folder.try_exists()? {
            let files = fsx::files_under(&folder).map_err(|error| io::Error::other(error.to_string()))?;
            if files.iter().any(|file| file.file_name().is_some_and(|name| name == "progress.sav")) {
                return Ok(true);
            }
        }
    }
    Ok(false)
}

/// Publish the saved snapshot in order. A pre-existing shared file is kept in before/.
fn finish_import(root: &Path, pending: &Path) -> io::Result<()> {
    // An older build or a save tool can have added progress between attempts.
    if pending.join("save").try_exists()? && has_progress(root)? {
        return archive_import(root, pending);
    }
    let before = pending.join("before");
    for name in ["save", "modstore/save"] {
        let staged = pending.join(name);
        if !staged.try_exists()? {
            continue;
        }
        let current = root.join(name);
        if fs::symlink_metadata(&current).is_ok() {
            let previous = before.join(name);
            if previous.exists() || current.is_symlink() {
                return Err(io::Error::other(format!("{} changed during the save import", current.display())));
            }
            fs::create_dir_all(previous.parent().expect("a save folder has a parent"))?;
            move_synced(&current, &previous)?;
        }
        fs::create_dir_all(current.parent().expect("a save folder has a parent"))?;
        move_synced(&staged, &current)?;
    }
    archive_import(root, pending)
}

fn archive_import(root: &Path, pending: &Path) -> io::Result<()> {
    let backups = root.join("setup-save-backups");
    fs::create_dir_all(&backups)?;
    move_synced(pending, &fsx::temporary(&backups.join("before-import")).with_extension(""))
}

fn move_synced(from: &Path, to: &Path) -> io::Result<()> {
    fs::rename(from, to)?;
    for folder in [from.parent(), to.parent()].into_iter().flatten() {
        File::open(folder)?.sync_all()?;
    }
    Ok(())
}

fn populated(path: &Path) -> io::Result<bool> {
    match fs::read_dir(path) {
        Ok(mut entries) => Ok(entries.next().transpose()?.is_some()),
        Err(error) if error.kind() == io::ErrorKind::NotFound => Ok(false),
        Err(error) => Err(error),
    }
}

fn save_owners(root: &Path) -> io::Result<Vec<File>> {
    let mut owners = vec![save_owner(root)?];
    let profiles = root.join("save/.profiles");
    if profiles.try_exists()? {
        for entry in fs::read_dir(profiles)? {
            let entry = entry?;
            if entry.file_type()?.is_dir() {
                owners.push(save_owner(&entry.path())?);
            }
        }
    }
    Ok(owners)
}

/// Use the game's lock for this account, including when the old Setup did not hold a transfer lock.
fn save_owner(root: &Path) -> io::Result<File> {
    let work = root.join("save-work");
    fs::create_dir_all(&work)?;
    let path = work.join(format!("{USER_ID}.lock"));
    if fs::symlink_metadata(&path).is_ok_and(|m| !m.is_file()) {
        return Err(io::Error::other(format!("{} must be a regular file", path.display())));
    }
    let file = OpenOptions::new().create(true).truncate(false).read(true).write(true).open(path)?;
    match file.try_lock() {
        Ok(()) => {}
        Err(TryLockError::WouldBlock) => {
            return Err(io::Error::other(format!("Close the Longshot game using {}", root.display())));
        }
        Err(TryLockError::Error(error)) => return Err(error),
    }
    if journal_pending(root) {
        return Err(io::Error::other(format!(
            "A save in {} needs recovery. Open and close it with the previous Longshot before you try again.",
            root.display()
        )));
    }
    Ok(file)
}

fn publish(to: &Path, copy: impl FnOnce(&Path) -> io::Result<()>) -> io::Result<()> {
    let stage = fsx::temporary(to);
    fs::create_dir(&stage)?;
    let result = (|| {
        copy(&stage)?;
        File::open(&stage)?.sync_all()?;
        move_synced(&stage, to)
    })();
    if result.is_err() {
        let _ = fs::remove_dir_all(&stage);
    }
    result
}

fn copy_children(from: &Path, to: &Path, user_links: bool) -> io::Result<()> {
    for entry in fs::read_dir(from)? {
        let entry = entry?;
        let path = entry.path();
        // Longshot accepts a link to the committed account directory. Copy its contents into the new save tree.
        let path = if user_links && entry.file_name() == USER_ID { path.canonicalize()? } else { path };
        copy_entry(&path, &to.join(entry.file_name()), false)?;
    }
    Ok(())
}

fn copy_entry(from: &Path, to: &Path, user_links: bool) -> io::Result<()> {
    let from = if user_links && from.is_symlink() { from.canonicalize()? } else { from.to_path_buf() };
    let kind = match fs::symlink_metadata(&from) {
        Ok(meta) => meta.file_type(),
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(()),
        Err(e) => return Err(e),
    };
    if kind.is_dir() {
        fs::create_dir(to)?;
        copy_children(&from, to, user_links)?;
    } else if kind.is_file() {
        fs::copy(from, to)?;
    } else {
        return Err(io::Error::new(io::ErrorKind::InvalidData, format!("Cannot copy {}", from.display())));
    }
    File::open(to)?.sync_all()
}

#[cfg(test)]
mod tests {
    use super::*;

    struct Install(PathBuf);

    impl Install {
        fn new() -> Self {
            let path = fsx::temporary(&std::env::temp_dir().join("setup-save-check"));
            fs::create_dir(&path).unwrap();
            Self(path)
        }

        fn put(&self, name: &str, data: &str) {
            let path = self.0.join(name);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path, data).unwrap();
        }

        fn progress(root: &str) -> String {
            format!("{root}/save/{USER_ID}/slot_00/progress.sav")
        }

        fn open(&self, game: &str) -> Result<Saves, String> {
            Saves::open_in(&self.0.join(game), &self.0.join("data"))
        }

        fn check(&self, name: &str, data: &str) {
            assert_eq!(fs::read_to_string(self.0.join(name)).unwrap(), data);
        }

        fn backup(&self, game: &str) -> String {
            format!("data/setup-save-backups/{:x}", Sha256::digest(self.0.join(game).as_os_str().as_bytes()))
        }
    }

    impl Drop for Install {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    #[test]
    fn keeps_shared_progress_and_backs_up_each_games_saves() {
        let t = Install::new();
        t.put(&Install::progress("data"), "original progress");
        for game in ["first", "second"] {
            let local = format!("{game}/profile/saves");
            t.put(&Install::progress(&local), game);
            let opened = t.open(game).unwrap();
            assert_eq!(opened.root, t.0.join("data"));
            assert_eq!(opened.profile, t.0.join(game).join("profile"));
            t.check(&Install::progress(&t.backup(game)), game);
            t.check(&Install::progress(&local), game);
        }
        t.check(&Install::progress("data"), "original progress");
    }

    #[test]
    fn imports_once_into_an_empty_shared_folder_and_copies_linked_saves() {
        let t = Install::new();
        t.put("external/slot_00/progress.sav", "recent progress");
        let local = t.0.join("game/profile/saves/save");
        fs::create_dir_all(&local).unwrap();
        std::os::unix::fs::symlink(t.0.join("external"), local.join(USER_ID)).unwrap();
        t.put("game/profile/saves/modstore/save/mod-data", "saved mod data");
        t.put(&format!("data/save/{USER_ID}/account.sav"), "old account with no progress");
        t.put("data/modstore/global/settings", "global mod data");
        t.put("data/modstore/profile/settings", "profile mod data");
        t.put(&Install::progress("game/user"), "older portable progress");
        let opened = t.open("game").unwrap();
        t.check(&Install::progress("data"), "recent progress");
        t.check("data/modstore/save/mod-data", "saved mod data");
        t.check("data/modstore/global/settings", "global mod data");
        t.check("data/modstore/profile/settings", "profile mod data");
        assert!(!t.0.join("data").join("save").join(USER_ID).is_symlink());
        assert!(SaveLock::take(&opened.root).unwrap().is_none());

        t.put(&Install::progress("data"), "new progress");
        drop(opened);
        let _opened = t.open("game").unwrap();
        t.check(&Install::progress("data"), "new progress");
    }

    #[test]
    fn imports_an_older_portable_save_into_the_shared_folder() {
        let t = Install::new();
        t.put(&Install::progress("game/user"), "portable progress");
        let _opened = t.open("game").unwrap();
        t.check(&Install::progress("data"), "portable progress");
        t.check(&Install::progress("game/user"), "portable progress");
    }

    #[test]
    fn resumes_the_same_import_from_another_install() {
        let t = Install::new();
        t.put(&Install::progress("data"), "original snapshot");
        t.put(&format!("data/{PENDING}/modstore/save/mod-data"), "matched mod data");
        fs::create_dir_all(t.0.join("data").join(PENDING).join("before")).unwrap();
        t.put(&Install::progress("another/profile/saves"), "another install");
        let _opened = t.open("another").unwrap();
        t.check(&Install::progress("data"), "original snapshot");
        t.check("data/modstore/save/mod-data", "matched mod data");
        assert!(!t.0.join("data").join(PENDING).exists());
    }

    #[test]
    fn keeps_shared_progress_created_after_an_interrupted_import() {
        let t = Install::new();
        t.put(&Install::progress("data"), "new shared progress");
        t.put(&Install::progress(&format!("data/{PENDING}")), "pending snapshot");
        t.put(&format!("data/{PENDING}/modstore/save/mod-data"), "pending mod data");
        let _opened = t.open("game").unwrap();
        t.check(&Install::progress("data"), "new shared progress");
        assert!(!t.0.join("data/modstore/save/mod-data").exists());
        assert!(!t.0.join("data").join(PENDING).exists());
    }

    #[test]
    fn does_not_replace_a_shared_mod_save_held_by_an_older_game() {
        let t = Install::new();
        t.put(&Install::progress("game/profile/saves"), "recent progress");
        let special = t.0.join("data/save/.profiles/separate");
        let _owner = save_owner(&special).unwrap();
        let Some(error) = t.open("game").err() else { panic!("opened a save tree in use") };
        assert!(error.contains("Close the Longshot game"), "{error}");
        assert!(!t.0.join("data").join(PENDING).exists());
    }

    #[test]
    fn does_not_copy_a_save_held_by_an_older_game() {
        let t = Install::new();
        t.put(&Install::progress("game/profile/saves"), "recent progress");
        let _owner = save_owner(&t.0.join("game/profile/saves")).unwrap();
        let Some(error) = t.open("game").err() else { panic!("opened a save in use") };
        assert!(error.contains("Close the Longshot game"), "{error}");
        assert!(!t.0.join("data/save").exists());
    }
}
