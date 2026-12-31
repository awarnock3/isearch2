//! What a search needs from files that others may change while it runs: the lock
//! of src/dblock.cxx, the documents, and whether FGDC files are still the same.

use std::collections::{BTreeSet, HashMap};
use std::fs::File;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use crate::Error;

fn with(stem: &Path, ext: &str) -> PathBuf {
    let mut name = stem.as_os_str().to_owned();
    name.push(ext);
    PathBuf::from(name)
}

/// DBREADER in src/dblock.cxx: as long as a program has the lock of `<stem>.use`,
/// Iindex and Iutil do not put new files in the place of those of the database.
/// Without that, a search can read some of the old files and some of the new ones.
pub struct InUse(#[allow(dead_code)] Option<File>);

impl InUse {
    /// Waits while the files are being exchanged. That takes a moment.
    pub fn take(stem: &Path) -> InUse {
        // Nobody has exchanged the files yet if this is not there.
        let Ok(file) = File::open(with(stem, ".use")) else { return InUse(None) };
        // Every reader needs this one for a moment, so that Iindex can stop new
        // ones from coming.
        let gate = File::open(with(stem, ".dbi")).ok();
        if let Some(gate) = &gate {
            wait_for_lock(gate);
        }
        wait_for_lock(&file);
        InUse(Some(file))
    }
}

/// If a program was stopped in the middle, a search that may fail is better than
/// one that never ends.
fn wait_for_lock(file: &File) {
    let end = Instant::now() + Duration::from_secs(20);
    while matches!(file.try_lock_shared(), Err(std::fs::TryLockError::WouldBlock)) && Instant::now() < end {
        std::thread::sleep(Duration::from_millis(2));
    }
}

/// How much of a document is read at once. A search needs 32 bytes in each place,
/// and often several places close together.
const WINDOW: usize = 4096;

/// The file of a document, and the part of it that was read last. It is not mapped
/// into memory: it can get shorter at any time.
struct SourceFile {
    file: File,
    start: u64,
    window: Vec<u8>,
}

impl SourceFile {
    fn open(path: &Path) -> std::io::Result<SourceFile> {
        Ok(SourceFile { file: File::open(path)?, start: 0, window: Vec::new() })
    }

    /// At most `len` bytes from `at` on; fewer if the file ends there.
    fn read(&mut self, at: u64, len: usize) -> &[u8] {
        let inside = |from: u64, have: usize| from <= at && at + len as u64 <= from + have as u64;
        if !inside(self.start, self.window.len()) {
            self.start = at - at % WINDOW as u64;
            let need = (at - self.start) as usize + len;
            self.window.resize(need.next_multiple_of(WINDOW), 0);
            let mut have = 0;
            while have < self.window.len() {
                match read_at(&self.file, &mut self.window[have..], self.start + have as u64) {
                    Ok(0) => break,
                    Ok(n) => have += n,
                    Err(e) if e.kind() == std::io::ErrorKind::Interrupted => {}
                    Err(_) => break,
                }
            }
            self.window.truncate(have);
        }
        let from = ((at - self.start) as usize).min(self.window.len());
        &self.window[from..(from + len).min(self.window.len())]
    }
}

#[cfg(unix)]
fn read_at(file: &File, to: &mut [u8], at: u64) -> std::io::Result<usize> {
    std::os::unix::fs::FileExt::read_at(file, to, at)
}

#[cfg(windows)]
fn read_at(file: &File, to: &mut [u8], at: u64) -> std::io::Result<usize> {
    std::os::windows::fs::FileExt::seek_read(file, to, at)
}

/// The files of documents that are open. A system allows only so many.
#[derive(Default)]
pub struct SourceFiles {
    open: HashMap<u32, SourceFile>,
    /// Those that cannot be opened. There is one message for each.
    missing: BTreeSet<u32>,
}

impl SourceFiles {
    const MOST: usize = 200;

    /// Gives `f` at most `len` bytes of file `id`, from `at` on. None if the file
    /// cannot be opened: the C++ prints the error, and there is no text then.
    pub fn read<R>(&mut self, id: u32, path: &Path, at: u64, len: usize, f: impl FnOnce(&[u8]) -> R) -> Option<R> {
        if self.missing.contains(&id) {
            return None;
        }
        if !self.open.contains_key(&id) {
            if self.open.len() >= Self::MOST {
                self.open.clear();
            }
            match SourceFile::open(path) {
                Ok(file) => self.open.insert(id, file),
                Err(e) => {
                    crate::db::say_why(path, &e);
                    self.missing.insert(id);
                    return None;
                }
            };
        }
        Some(f(self.open.get_mut(&id)?.read(at, len)))
    }
}

/// CheckSnapshots in src/idb.cxx: whether these files are as they were when they
/// were indexed. `<stem>.fgdc-sources` has the size and the time of each.
#[cfg(unix)]
pub fn check_sources(stem: &Path, names: &BTreeSet<Vec<u8>>) -> Result<(), Error> {
    use std::os::unix::{ffi::OsStrExt, fs::MetadataExt};
    if with(stem, ".fgdc-pending").symlink_metadata().is_ok() {
        return Err(Error::new("ERROR: FGDC indexing was interrupted; rebuild the index".into()));
    }
    let outdated = |problem: String| {
        Err(Error::new(format!(
            "ERROR: {problem}; bring the database up to date with Iindex -update, or rebuild it"
        )))
    };
    let Some(known) = std::fs::read(with(stem, ".fgdc-sources")).ok().and_then(|data| read_sources(&data)) else {
        return outdated("FGDC source metadata is missing or unreadable".into());
    };
    for name in names {
        let path = Path::new(std::ffi::OsStr::from_bytes(name));
        let now = path
            .metadata()
            .ok()
            .filter(|m| m.is_file() && File::open(path).is_ok())
            .map(|m| [m.size() as i64, m.mtime(), m.mtime_nsec()]);
        if now.is_none() || known.get(name) != now.as_ref() {
            return outdated(format!("FGDC source has changed or is unreadable: {}", path.display()));
        }
    }
    Ok(())
}

#[cfg(not(unix))]
pub fn check_sources(_stem: &Path, _names: &BTreeSet<Vec<u8>>) -> Result<(), Error> {
    Ok(())
}

/// ReadSnapshots in src/idb.cxx: for each file its size, and the seconds and
/// nanoseconds of its time.
fn read_sources(data: &[u8]) -> Option<HashMap<Vec<u8>, [i64; 3]>> {
    fn number(rest: &mut &[u8]) -> Option<i64> {
        let (first, others) = rest.split_first_chunk()?;
        *rest = others;
        Some(i64::from_ne_bytes(*first))
    }
    let mut rest = data.strip_prefix(b"FGDCSRC2")?;
    let mut found = HashMap::new();
    for _ in 0..number(&mut rest)? {
        let length = usize::try_from(number(&mut rest)?).ok()?;
        let (name, others) = rest.split_at_checked(length)?;
        rest = others;
        let values = [number(&mut rest)?, number(&mut rest)?, number(&mut rest)?];
        if name.is_empty() || found.insert(name.to_vec(), values).is_some() {
            return None;
        }
    }
    rest.is_empty().then_some(found)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sources() {
        let mut data = b"FGDCSRC2".to_vec();
        data.extend(1i64.to_ne_bytes());
        data.extend(4i64.to_ne_bytes());
        data.extend(b"/a/b");
        for n in [253i64, 1_798_700_000, 5] {
            data.extend(n.to_ne_bytes());
        }
        assert_eq!(read_sources(&data).unwrap()[&b"/a/b"[..]], [253, 1_798_700_000, 5]);
        assert!((0..data.len()).all(|n| read_sources(&data[..n]).is_none()));
        data.push(0);
        assert!(read_sources(&data).is_none());
    }

    #[test]
    fn windows() {
        let path = std::env::temp_dir().join(format!("isearch-rs-window-{}", std::process::id()));
        let text: Vec<u8> = (0..10_000u32).map(|n| (n % 251) as u8).collect();
        std::fs::write(&path, &text).unwrap();
        let mut file = SourceFile::open(&path).unwrap();
        for (at, len) in [(0, 32), (4090, 32), (4096, 4096), (9_990, 32), (9_999, 1), (10_000, 5), (70_000, 5), (3, 9_997)] {
            let end = (at + len).min(text.len());
            assert_eq!(file.read(at as u64, len), &text[at.min(end)..end], "{at} {len}");
        }
        // The file gets shorter while it is open.
        std::fs::write(&path, b"short").unwrap();
        assert!(file.read(8_200, 32).len() <= 32 && file.read(50_000, 32).is_empty());
        std::fs::remove_file(&path).unwrap();
    }
}
