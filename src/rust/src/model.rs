//! DIME v3 model storage. The host selects the profile, seed, and access policy.
use crate::sqlite::{Connection, Result, Statement};
use std::collections::HashMap;
use std::fs::{self, File};
use std::os::windows::ffi::OsStrExt;
use std::path::Path;
use std::sync::atomic::{AtomicU64, Ordering};

#[cfg(test)]
mod tests;

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Entry {
    pub base: f64,
    pub uses: i32,
    pub order: i32,
}

impl Entry {
    fn read(stmt: &Statement<'_>, index: i32) -> Self {
        Self {
            base: stmt.base(index),
            uses: stmt.int(index + 1),
            order: stmt.int(index + 2),
        }
    }
}

pub type Rows = Vec<(Vec<u16>, Entry)>;

pub struct Model {
    pub db: Connection,
    pub valid: bool,
    read_only: bool,
    version: i32,
    cache: HashMap<(Vec<u16>, Vec<u16>), Entry>,
}

// Publish only a complete copy. MoveFileW cannot replace another process's winner.
fn initialize(profile: &Path, seed: &Path) -> std::io::Result<()> {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn MoveFileW(from: *const u16, to: *const u16) -> i32;
    }
    static NEXT: AtomicU64 = AtomicU64::new(0);
    let mut source = File::open(seed)?;
    if let Some(parent) = profile.parent() {
        fs::create_dir_all(parent)?;
    }
    let (tmp, mut output) = loop {
        let n = NEXT.fetch_add(1, Ordering::Relaxed);
        let path = profile.with_extension(format!("db.{}.{}", std::process::id(), n));
        match File::create_new(&path) {
            Ok(file) => break (path, file),
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => continue,
            Err(e) => return Err(e),
        }
    };
    let copied = std::io::copy(&mut source, &mut output);
    drop(output);
    let wide = |p: &Path| p.as_os_str().encode_wide().chain([0]).collect::<Vec<_>>();
    if copied.is_ok() && unsafe { MoveFileW(wide(&tmp).as_ptr(), wide(profile).as_ptr()) } != 0 {
        return Ok(());
    }
    let error = std::io::Error::last_os_error();
    let _ = fs::remove_file(tmp);
    copied?;
    if profile.exists() { Ok(()) } else { Err(error) }
}

const EXACT: &std::ffi::CStr =
    c"SELECT basescore,userscore,customorder FROM ngram WHERE context=? AND word=?";
const FOLLOWING: &std::ffi::CStr =
    c"SELECT word,basescore,userscore,customorder FROM ngram WHERE context=?";
const RANGE: &std::ffi::CStr = c"SELECT word,basescore,userscore,customorder FROM ngram WHERE context='' AND word>? AND word<?";
fn upper(head: &[u16]) -> Vec<u16> {
    [head, &[0xdbff, 0xdfff]].concat()
}

impl Model {
    pub fn open(path: &str, seed: &str, read_only: bool, first_use: bool) -> Result<Self> {
        let file = Path::new(path);
        if path.is_empty() || path.contains('\0') || seed.contains('\0') {
            return Err(14);
        }
        if first_use && !read_only && !file.exists() {
            initialize(file, Path::new(seed)).map_err(|_| 14)?;
        }
        let mut db = Connection::open(path, read_only)?;
        db.execute(c"PRAGMA busy_timeout=30", &[])?;
        if !read_only
            && matches!(db.number(c"PRAGMA user_version")?, 1 | 2)
            && Path::new(seed).is_file()
        {
            // A failed optional upgrade leaves the old model available.
            let seed: Vec<_> = seed.encode_utf16().collect();
            if db.execute(c"ATTACH DATABASE ? AS seed", &[&seed]).is_ok() {
                if db.number(c"PRAGMA seed.user_version") == Ok(3) {
                    let _ = db.write(|db| {
                        db.execute(c"INSERT INTO main.ngram(context,word,basescore)
                            SELECT context,word,basescore FROM seed.ngram WHERE context LIKE '@%' OR context LIKE '~%'
                            ON CONFLICT(context,word) DO UPDATE SET basescore=excluded.basescore", &[])?;
                        db.execute(c"UPDATE main.metadata SET value='3' WHERE key='model'", &[])?;
                        db.execute(c"PRAGMA main.user_version=3", &[])
                    });
                }
                let _ = db.execute(c"DETACH DATABASE seed", &[]);
            }
        }
        db.query(EXACT, &[&[], &[]])?;
        Ok(Self {
            db,
            valid: true,
            read_only,
            version: -1,
            cache: HashMap::new(),
        })
    }

    pub fn begin(&mut self) -> Result<()> {
        self.db.execute(c"BEGIN", &[])?;
        let version = self.db.number(c"PRAGMA data_version").unwrap_or(-1);
        if version < 0 || version != self.version || self.cache.len() > 4096 {
            self.cache.clear();
        }
        self.version = version;
        Ok(())
    }

    pub fn end(&mut self) -> Result<()> {
        self.db.execute(c"ROLLBACK", &[])
    }

    pub fn lookup(&mut self, context: &[u16], word: &[u16]) -> Result<Entry> {
        let key = (context.to_vec(), word.to_vec());
        if let Some(entry) = self.cache.get(&key) {
            return Ok(*entry);
        }
        let mut stmt = self.db.query(EXACT, &[context, word])?;
        let entry = if stmt.next()? {
            Entry::read(&stmt, 0)
        } else {
            Entry {
                base: -100.0,
                uses: 0,
                order: 0,
            }
        };
        self.cache.insert(key, entry);
        Ok(entry)
    }

    pub fn scan(&mut self, context: &[u16], head: &[u16]) -> Result<Rows> {
        let mut stmt = if context.is_empty() {
            self.db.query(RANGE, &[head, &upper(head)])?
        } else {
            self.db.query(FOLLOWING, &[context])?
        };
        let mut rows = Vec::new();
        while stmt.next()? {
            rows.push((stmt.text(0)?, Entry::read(&stmt, 1)));
        }
        Ok(rows)
    }

    pub fn add(&mut self, reading: &[u16], word: &[u16]) -> Result<()> {
        if self.read_only {
            return Err(8);
        }
        self.db.execute(
            c"INSERT INTO ngram(context,word,customorder) VALUES(?,?,1)
            ON CONFLICT(context,word) DO UPDATE SET customorder=1",
            &[reading, word],
        )?;
        self.cache.clear();
        Ok(())
    }

    pub fn learn(&mut self, changes: &[(&[u16], &[u16])], word_count: usize) -> Result<()> {
        if self.read_only || changes.is_empty() || word_count > changes.len() {
            return Err(1);
        }
        self.db.execute(c"PRAGMA busy_timeout=1000", &[])?;
        self.cache.clear();
        self.db.write(|db| {
            for (i, &(context, word)) in changes.iter().enumerate() {
                if word.is_empty() {
                    return Err(1);
                }
                if i >= word_count
                    && (context.starts_with(&[b'@' as u16]) || word.starts_with(&[b'@' as u16]))
                {
                    // Only a correction replaces earlier choices for this reading.
                    let prefix = &word[..word
                        .iter()
                        .rposition(|&ch| ch == b':' as u16)
                        .map_or(0, |i| i + 1)];
                    db.query(
                        c"UPDATE ngram SET userscore=0 WHERE context=? AND word<>?
                        AND userscore>0 AND substr(word,1,length(?))=?",
                        &[context, word, prefix, prefix],
                    )?
                    .finish()?;
                }
                db.query(
                    c"INSERT INTO ngram(context,word,userscore) VALUES(?,?,1)
                    ON CONFLICT(context,word) DO UPDATE SET userscore=min(userscore+1,1000000)",
                    &[context, word],
                )?
                .finish()?;
            }
            Ok(())
        })
    }

    pub fn sync(&mut self, head: &[u16], suffixes: &[&[u16]]) -> Result<()> {
        if self.read_only {
            return Ok(());
        }
        let end = upper(head);
        let bounds = &[head, end.as_slice()];
        let words: Vec<_> = suffixes.iter().map(|s| [head, *s].concat()).collect();
        {
            let mut stmt = self.db.query(
                c"SELECT word FROM ngram WHERE context='' AND customorder IS NOT NULL
                AND word>? AND word<? ORDER BY customorder",
                bounds,
            )?;
            let mut same = true;
            let mut count = 0;
            while stmt.next()? {
                same &= words.get(count) == Some(&stmt.text(0)?);
                count += 1;
            }
            if same && count == words.len() {
                return Ok(());
            }
        }
        self.cache.clear();
        self.db.write(|db| {
            db.execute(c"UPDATE ngram SET customorder=NULL WHERE context='' AND customorder IS NOT NULL AND word>? AND word<?", bounds)?;
            db.execute(c"DELETE FROM ngram WHERE context='' AND word>? AND word<?
                AND basescore IS NULL AND userscore=0 AND customorder IS NULL", bounds)?;
            for (i, word) in words.iter().enumerate() {
                let order: Vec<_> = (i + 1).to_string().encode_utf16().collect();
                db.query(c"INSERT INTO ngram(context,word,customorder) VALUES('',?,CAST(? AS INTEGER))
                    ON CONFLICT(context,word) DO UPDATE SET customorder=excluded.customorder", &[word, &order])?.finish()?;
            }
            Ok(())
        })
    }

    #[cfg(feature = "model-tests")]
    pub fn clear(&mut self) -> Result<()> {
        if self.read_only {
            return Err(8);
        }
        self.cache.clear();
        self.db.write(|db| {
            db.execute(c"UPDATE ngram SET userscore=0 WHERE userscore<>0", &[])?;
            db.execute(
                c"DELETE FROM ngram WHERE basescore IS NULL AND customorder IS NULL",
                &[],
            )
        })
    }

    #[cfg(feature = "model-tests")]
    pub fn complete(&mut self, head: &[u16]) -> Result<Rows> {
        let mut stmt = self.db.query(c"SELECT word,basescore,userscore,customorder FROM ngram
            WHERE context='' AND word>? AND word<? AND (basescore IS NOT NULL OR customorder IS NOT NULL OR userscore>0)
            ORDER BY userscore DESC,customorder IS NULL,customorder,basescore DESC,word LIMIT 100", &[head, &upper(head)])?;
        let mut rows = Vec::new();
        while stmt.next()? {
            rows.push((stmt.text(0)?[head.len()..].to_vec(), Entry::read(&stmt, 1)));
        }
        Ok(rows)
    }
}
