use super::*;
use std::path::PathBuf;

struct Fixture(PathBuf);

impl Fixture {
    fn new() -> Self {
        static ID: AtomicU64 = AtomicU64::new(0);
        let dir = std::env::temp_dir().join(format!(
            "dime-測試-{}-{}",
            std::process::id(),
            ID.fetch_add(1, Ordering::Relaxed)
        ));
        fs::create_dir(&dir).unwrap();
        Self(dir)
    }

    fn path(&self, name: &str) -> String {
        self.0.join(name).to_str().unwrap().to_string()
    }

    fn database(&self, name: &str) -> String {
        let path = self.path(name);
        File::create_new(&path).unwrap();
        let db = Connection::open(&path, false).unwrap();
        db.execute(c"CREATE TABLE ngram(context TEXT,word TEXT,basescore REAL,userscore INTEGER DEFAULT 0,customorder INTEGER,PRIMARY KEY(context,word)) WITHOUT ROWID", &[]).unwrap();
        db.execute(
            c"CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT)",
            &[],
        )
        .unwrap();
        db.execute(c"INSERT INTO metadata VALUES('model','3')", &[])
            .unwrap();
        db.execute(c"PRAGMA user_version=3", &[]).unwrap();
        db.execute(c"INSERT INTO ngram VALUES('','天氣',-2.75,0,NULL),('@wu0','天',-1.0,0,NULL),('~天','氣',-4.0,0,NULL)", &[]).unwrap();
        path
    }
}

impl Drop for Fixture {
    fn drop(&mut self) {
        for file in fs::read_dir(&self.0).unwrap() {
            fs::remove_file(file.unwrap().path()).unwrap();
        }
        fs::remove_dir(&self.0).unwrap();
    }
}

fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().collect()
}

#[test]
fn read_only_and_unusable_files() {
    let tmp = Fixture::new();
    let seed = tmp.database("seed.db");
    let path = tmp.path("missing.db");
    assert!(Model::open(&path, &seed, true, true).is_err());
    assert!(Model::open(&path, &seed, false, false).is_err());
    assert!(!Path::new(&path).exists());
    fs::write(&path, b"invalid sqlite data").unwrap();
    assert!(Model::open(&path, &seed, false, true).is_err());
    assert_eq!(fs::read(&path).unwrap(), b"invalid sqlite data");
    let before = fs::read(&seed).unwrap();
    let mut model = Model::open(&seed, "", true, false).unwrap();
    assert!(model.add(&wide("@wu0"), &wide("天")).is_err());
    assert!(model.learn(&[(&[], &wide("天"))], 1).is_err());
    model.sync(&wide("天"), &[&wide("晴")]).unwrap();
    assert_eq!(model.lookup(&[], &wide("天氣")).unwrap().base, -2.75);
    drop(model);
    assert_eq!(fs::read(seed).unwrap(), before);
}

#[test]
fn simultaneous_first_use_keeps_one_complete_profile() {
    let tmp = Fixture::new();
    let seed = tmp.database("seed.db");
    let file = tmp.path("Phrase.db");
    let barrier = std::sync::Barrier::new(8);
    std::thread::scope(|scope| {
        for _ in 0..8 {
            scope.spawn(|| {
                barrier.wait();
                let mut model = Model::open(&file, &seed, false, true).unwrap();
                assert_eq!(model.lookup(&[], &wide("天氣")).unwrap().base, -2.75);
            });
        }
    });
    assert_eq!(fs::read(&file).unwrap(), fs::read(&seed).unwrap());
    assert_eq!(fs::read_dir(&tmp.0).unwrap().count(), 2);
}

#[test]
fn upgrade_preserves_personal_rows_and_rolls_back_on_error() {
    let tmp = Fixture::new();
    let seed = tmp.database("seed.db");
    for version in [1, 2] {
        let file = tmp.database(&format!("v{version}.db"));
        let db = Connection::open(&file, false).unwrap();
        db.execute(
            if version == 1 {
                c"PRAGMA user_version=1"
            } else {
                c"PRAGMA user_version=2"
            },
            &[],
        )
        .unwrap();
        db.execute(
            c"UPDATE ngram SET basescore=-8,userscore=4,customorder=2",
            &[],
        )
        .unwrap();
        db.execute(c"CREATE TRIGGER reject BEFORE UPDATE ON metadata BEGIN SELECT RAISE(ABORT,'reject'); END", &[]).unwrap();
        let mut model = Model::open(&file, &seed, false, false).unwrap();
        assert_eq!(model.db.number(c"PRAGMA user_version"), Ok(version));
        assert_eq!(model.lookup(&wide("@wu0"), &wide("天")).unwrap().base, -8.0);
        drop(model);
        db.execute(c"DROP TRIGGER reject", &[]).unwrap();
        let mut model = Model::open(&file, &seed, false, false).unwrap();
        assert_eq!(model.db.number(c"PRAGMA user_version"), Ok(3));
        assert_eq!(
            model.lookup(&wide("@wu0"), &wide("天")).unwrap(),
            Entry {
                base: -1.0,
                uses: 4,
                order: 2
            }
        );
        assert_eq!(model.lookup(&wide("~天"), &wide("氣")).unwrap().base, -4.0);
        assert_eq!(model.lookup(&[], &wide("天氣")).unwrap().base, -8.0);
    }
}

#[test]
fn cache_invalidation_and_failed_writes() {
    let tmp = Fixture::new();
    let file = tmp.database("profile.db");
    let mut reader = Model::open(&file, "", false, false).unwrap();
    let mut writer = Model::open(&file, "", false, false).unwrap();
    let word = wide("𠀀天");
    reader.begin().unwrap();
    assert_eq!(reader.lookup(&[], &word).unwrap().base, -100.0);
    reader.end().unwrap();
    writer.learn(&[(&[], &word)], 1).unwrap();
    reader.begin().unwrap();
    assert_eq!(reader.lookup(&[], &word).unwrap().uses, 1);
    reader.end().unwrap();
    assert!(reader.learn(&[(&[], &word), (&[], &[])], 2).is_err());
    assert_eq!(reader.lookup(&[], &word).unwrap().uses, 1);
    assert_eq!(reader.db.number(c"PRAGMA busy_timeout"), Ok(1000));
    reader.db.execute(c"BEGIN IMMEDIATE", &[]).unwrap();
    let mut busy = Model::open(&file, "", false, false).unwrap();
    assert_eq!(busy.db.number(c"PRAGMA busy_timeout"), Ok(30));
    assert!(busy.sync(&wide("𠀀"), &[&wide("天")]).is_err());
    reader.end().unwrap();
    busy.sync(&wide("𠀀"), &[&wide("天"), &wide("天")]).unwrap();
    assert_eq!(busy.lookup(&[], &word).unwrap().order, 2);
    busy.sync(&wide("𠀀"), &[]).unwrap();
    assert_eq!(
        busy.lookup(&[], &word).unwrap(),
        Entry {
            base: -100.0,
            uses: 1,
            order: 0
        }
    );
}

#[test]
fn corrections_replace_only_the_matching_reading() {
    let tmp = Fixture::new();
    let file = tmp.database("profile.db");
    let mut model = Model::open(&file, "", false, false).unwrap();
    let context = wide("前");
    let a = wide("@a:甲");
    let b = wide("@b:乙");
    let c = wide("@a:丙");
    model
        .learn(&[(&context, &a), (&context, &b), (&context, &c)], 0)
        .unwrap();
    assert_eq!(model.lookup(&context, &a).unwrap().uses, 0);
    assert_eq!(model.lookup(&context, &b).unwrap().uses, 1);
    assert_eq!(model.lookup(&context, &c).unwrap().uses, 1);
}
