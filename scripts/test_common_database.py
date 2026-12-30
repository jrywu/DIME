"""Test the common database of DIME and LIME with the programs of DIME.

Purpose: check the start with the new lime.db, the upgrade of an earlier profile while other processes type, the
restore of LIME backups, and the round trip from DIME to LIME and back. Temporary folders stand for the computers
and the phones. The script does not read or write the profile of the signed-in user.

Use: build DIMESettings Release|Win32. Run scripts/build_common_database_test.ps1 for
the two test programs. Then run
    python scripts/test_common_database.py --tools <folder> [--exe src/Release/DIMESettings.exe]
        [--seed installer/lime.db] [--old-seed <lime.db of an earlier DIME>] [--only upgrade table lime-table renew restore trip pairs states measure]

The group "table" checks that a profile with an earlier version of the table cj gets the new base scores and keeps the
scores of the user. The group "lime-table" checks that the tables of a LIME user stay. The group "pairs" checks that
the word pairs of a LIME user from a text file stay. The group "renew" needs --old-seed with an earlier model. It checks that an earlier profile gets the new model and keeps
the data of the user. The group "measure" needs typing_client_baseline.exe and --old-seed. It compares the times of the earlier DIME and of
this version. Run it alone, because other programs change the times. The groups can run at the same time in more than one
process. The script needs only the Python standard library, and its SQLite must have FTS4. Some Conda versions of
Python do not have it. The exit code is the number of failed checks.
"""
import argparse
import ctypes
import json
import os
import pathlib
import shutil
import sqlite3
import statistics
import subprocess
import sys
import tempfile
import time
import zipfile

import test_backup_commands as commands
from test_backup_commands import ROOT, Computer, check, difference, items

# The LIME tables that DIME fills from its own source. The table of LIME gets the second name.
KEPT = {"cj": "lime_cj", "cj5": "lime_cj5", "dayi": "lime_dayi", "phonetic": "lime_phonetic"}
ANDROID = ("databases/lime.db", "shared_prefs.bak", "preferences/lime_prefs.json")
OLD_ANDROID = ("/databases/lime.db", "/shared_prefs.bak", "preferences/lime_prefs.json")
IOS = ("lime.db", "shared_prefs.bak", "preferences/lime_prefs.json")
LEARNED = "SELECT context,word,basescore,userscore,customorder FROM ngram WHERE userscore<>0 OR customorder IS NOT NULL OR basescore IS NULL ORDER BY 1,2"
SCHEMA = ROOT / "src/rust/src/common/schema.sql"
# Words that only the earlier model has. Two models can differ in very few words, so the group "renew" adds these words to the earlier
# one. The characters are rare, and no supplied text has them in this order.
ONLY_EARLIER = [chr(0x3400 + i) + chr(0x3B00 + i) + chr(0x4500 + i) for i in range(1000)]


def sql(path, *statements):
    db = sqlite3.connect(path)
    for statement in statements:
        db.execute(statement)
    db.commit()
    db.close()


def rows(path, query):
    db = sqlite3.connect(path)
    result = db.execute(query).fetchall()
    db.close()
    return result


def one(path, query):
    return rows(path, query)[0][0]


def version3(seed, target, learned=True):
    """Write the database of an earlier DIME: the seed without the LIME tables, and data of the user."""
    shutil.copyfile(seed, target)
    db = sqlite3.connect(target)
    db.execute("DROP TABLE IF EXISTS emoji_fts")
    for (name,) in db.execute("SELECT name FROM sqlite_master WHERE type='table' AND name NOT IN('ngram','metadata') "
                              "AND name NOT LIKE 'sqlite_%'").fetchall():
        db.execute(f"DROP TABLE [{name}]")
    db.execute("DELETE FROM metadata WHERE key IN('ngram_schema','ngram_data','related_rows')")
    if learned:
        db.execute("INSERT OR REPLACE INTO metadata VALUES('generation','4')")
        # A supplied row keeps its score.
        db.executemany("INSERT INTO ngram(context,word,userscore,customorder) VALUES(?,?,?,?) ON CONFLICT(context,word) "
                       "DO UPDATE SET userscore=excluded.userscore,customorder=excluded.customorder", [
            ("@#d/a #d/b", "甲乙", 3, 1), ("#d/a:甲", "@#d/b:丙", 2, None), ("@ru83 u3", "甲乙", 0, -2),
            ("", "自訂的詞", 5, None), ("@wu0:天", "@fu4:器", 4, None)])
        db.execute("UPDATE ngram SET userscore=9 WHERE context='' AND word IN('天氣','世界','輸入法')")
        # DIME makes these two tables with the columns of LIME.
        statements = SCHEMA.read_text(encoding="utf-8-sig").split(";")
        for start in ("CREATE TABLE IF NOT EXISTS [dayi]", "CREATE TABLE IF NOT EXISTS im("):
            db.execute(next(s for s in statements if s.strip().startswith(start)))
        db.executemany("INSERT INTO dayi(code,word) VALUES(?,?)", [("a", "日"), ("b", "月")])
        db.executemany("INSERT INTO im(code,title,desc) VALUES('dayi',?,?)",
                       [("native", "2"), ("amount", "2"), ("version", "dime-dayi-2-test")])
    db.execute("PRAGMA user_version=3")
    db.commit()
    db.execute("VACUUM")
    db.close()


def lime(path):
    """Write the database of a released LIME with learning."""
    db = sqlite3.connect(path)
    db.executescript(SCHEMA.read_text(encoding="utf-8-sig"))
    db.executescript("""PRAGMA user_version=105;
        INSERT INTO phonetic(code,word,score) VALUES('su3cl3','你好',5),('su3','你',9);
        INSERT INTO im(code,title,desc) VALUES('phonetic','version','p1'),('custom','name','我的碼表');
        INSERT INTO cj(code,word,score) VALUES('a','日',4),('xx','日',2);
        INSERT INTO dayi(code,word,score) VALUES('1f','詩',3);
        INSERT INTO custom(code,word,score) VALUES('q','自建',1);
        INSERT INTO related(pword,cword,score) VALUES('你','好',6);""")
    db.close()


def write(path, *entries):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as file:
        for name, data in entries:
            info = zipfile.ZipInfo("x", (2026, 1, 2, 3, 4, 6))
            info.filename, info.compress_type = name, zipfile.ZIP_DEFLATED
            file.writestr(info, data)


class Text(ctypes.Structure):
    _fields_ = [("data", ctypes.c_char_p), ("size", ctypes.c_size_t)]


class Result(ctypes.Structure):
    _fields_ = [("code", ctypes.c_int32), ("sqlite", ctypes.c_int32)]


REPORT = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_int32, ctypes.c_int32, Text, ctypes.c_uint64,
                          ctypes.c_uint64, ctypes.c_uint64, Text)


class Phone:
    """The next release of LIME. It calls the same functions as LIME on Android and iOS."""

    def __init__(self, root, name, tools, database=None):
        self.home = root / name
        (self.home / "temp").mkdir(parents=True)
        self.database = self.home / "lime.db"  # It has the tables and the learning.
        if database:
            shutil.copyfile(database, self.database)
        else:
            lime(self.database)
        self.core = ctypes.CDLL(str(tools / "lime_core.dll"))

    def call(self, name, *paths):
        lines = []

        def report(_, part, status, item, added, changed, skipped, detail):
            text = [ctypes.string_at(t.data, t.size).decode() if t.size else "" for t in (item, detail)]
            lines.append((part, status, text[0], text[1]))

        def text(value):
            data = str(value).encode()
            return Text(data, len(data))

        function = getattr(self.core, name)
        function.restype = Result
        function.argtypes = [Text] * len(paths) + [ctypes.c_void_p, REPORT, ctypes.c_void_p]
        result = function(*map(text, paths), None, REPORT(report), None)
        return result.code, lines

    def convert(self):
        return self.call("lime_convert_files", self.database)

    def merge(self, package):
        return self.call("lime_merge_files", self.database, package, self.home / "temp")

    def backup(self, package):
        settings = self.home / "lime_prefs.json"
        settings.write_text("{}")
        return self.call("lime_package_write", self.database, settings, package)


class Client:
    """typing_client.exe with the folders of one computer."""

    def __init__(self, computer, tools, name="typing_client.exe"):
        self.path = tools / name
        self.environment = computer.environment()
        self.environment.update(ProgramW6432=str(computer.programs), ProgramFiles=str(computer.programs))

    def start(self, *arguments):
        return subprocess.Popen([str(self.path), *map(str, arguments)], env=self.environment, stdout=subprocess.PIPE)

    def json(self, *arguments):
        return json.loads(self.start(*arguments).communicate(timeout=180)[0])

    def trace(self):
        return self.start("trace").communicate(timeout=60)[0].decode()


def group_upgrade(root, options):
    seed = options.seed
    # The first start of a new user.
    new = Computer(root, "新電腦", options.exe)
    client = Client(new, options.tools)
    first = client.json("start")
    live = new.personal / "lime.db"
    # The supplied file has the earlier form of the common schema. The first start writes the form 3, and the next one has nothing to do.
    form = "SELECT value FROM metadata WHERE key='common_schema'"
    check("the first start copies the new database", first["good"] == 1 and first["result"] in (-1, 2)
          and one(live, "PRAGMA user_version") == 105 and one(live, "SELECT count(*) FROM cj") > 100000, first)
    second = client.json("start")
    check("the second start has nothing to do", second["result"] == 1 and one(live, form) == "3", second)
    check("the first start has no Dayi rows", one(live, "SELECT count(*) FROM dayi") == 0)

    # An earlier profile. Two processes type during the upgrade.
    old = Computer(root, "舊電腦", options.exe)
    live = old.personal / "lime.db"
    version3(seed, live)
    client = Client(old, options.tools)
    trace, learned = client.trace(), rows(live, LEARNED)
    table = rows(live, "SELECT code,word FROM dayi ORDER BY _id")
    check("the trace has candidates", len(trace) > 800 and "天氣" in trace, (len(trace), trace[:200]))
    typing = [client.start("type", 6) for _ in range(2)]
    time.sleep(1)
    result = client.json("start")
    done = [json.loads(process.communicate(timeout=60)[0]) for process in typing]
    check("the upgrade is successful while two processes type", result["result"] == 2 and result["good"] == 1, result)
    check("the start does not wait for the upgrade", result["call"] < 20 and result["key"] < 200, result)
    check("no key failed during the upgrade", all(d["failed"] == 0 and d["keys"] > 200 for d in done), done)
    print("INFO keys during the upgrade", json.dumps(done), "upgrade", json.dumps(result))
    check("no learned word is lost", one(live, "SELECT userscore FROM ngram WHERE word='打字測試'") == sum(d["learned"] for d in done), done)
    check("the database is a common database", one(live, "PRAGMA user_version") == 105
          and one(live, "SELECT value FROM metadata WHERE key='ngram_schema'") == "3" and one(live, "PRAGMA quick_check") == "ok")
    check("the learning and the phrases are the same", [r for r in rows(live, LEARNED) if r[1] != "打字測試"] == learned)
    check("the Dayi table is the same", rows(live, "SELECT code,word FROM dayi ORDER BY _id") == table
          and one(live, "SELECT desc FROM im WHERE code='dayi' AND title='version'") == "dime-dayi-2-test")
    check("the candidates and their order are the same", client.trace() == trace)
    check("the next start has nothing to do", client.json("start")["result"] == 1)

    # A failure. The next start tries again.
    version3(seed, live)
    lock = sqlite3.connect(live)
    lock.execute("BEGIN IMMEDIATE")
    result = client.json("start")
    lock.execute("ROLLBACK")
    lock.close()
    check("a locked database stops the upgrade only", result["result"] == 0 and result["good"] == 1 and result["key"] < 200, result)
    check("the old database is the same and usable", one(live, "PRAGMA user_version") == 3
          and rows(live, LEARNED) == learned and client.trace() == trace)
    check("the next start tries again", client.json("start")["result"] == 2 and client.trace() == trace)


def group_table(root, options):
    """A profile with another version of the table cj gets the values of the seed. The user keeps the learned scores."""
    values = "SELECT code,code3r,word,related,basescore FROM cj ORDER BY 1,3"
    learning = "SELECT code,word,score FROM cj WHERE score<>0 ORDER BY 1,2"
    information = "SELECT title,desc,keyboard FROM im WHERE code='cj' ORDER BY 1"
    computer = Computer(root, "電腦", options.exe)
    live = computer.personal / "lime.db"
    shutil.copyfile(options.seed, live)
    # Other values in a third of the rows, another place for a fifth of the rows, one pair less, and one old pair
    sql(live, "UPDATE cj SET _id=_id+1000000 WHERE _id%5=0", "UPDATE cj SET basescore=basescore*2+1 WHERE _id%3=0", "DELETE FROM cj WHERE code='a' AND word='曰'",
        "INSERT INTO cj(code,word,score,basescore) VALUES('a','舊',0,7),('a','學',2,0)",
        "UPDATE cj SET score=5 WHERE code='ab' AND _id%2=0", "UPDATE cj SET score=3 WHERE code='a' AND word='日'",
        "UPDATE im SET desc='lime-core-cj-4-test' WHERE code='cj' AND title='version'")
    learned, model = rows(live, learning), rows(live, LEARNED)
    start = root / "earlier.db"
    shutil.copyfile(live, start)
    # DIME shows the characters of a code in this order. 學 of the user comes after the characters of the seed.
    order = "SELECT code,word FROM cj WHERE NOT (code='a' AND word='學') ORDER BY code,basescore DESC,_id"
    expected = sorted(rows(options.seed, values) + [("a", None, "學", None, 0)], key=lambda row: (row[0].encode(), row[2].encode()))

    def same(name):
        check(f"{name}: the values and the pairs are those of the seed", rows(live, values) == expected)
        check(f"{name}: the order of the characters is that of the seed", rows(live, order) == rows(options.seed, order))
        check(f"{name}: the learned scores stay", len(learned) > 2 and rows(live, learning) == learned, learned)
        check(f"{name}: the version is new", rows(live, information) == rows(options.seed, information))
        check(f"{name}: the database has no damage", one(live, "PRAGMA quick_check") == "ok")
        check(f"{name}: the next start has nothing to do", client.json("start")["result"] == 1)

    client = Client(computer, options.tools)
    typing = [client.start("type", 6) for _ in range(2)]
    time.sleep(1)
    result = client.json("start")
    done = [json.loads(process.communicate(timeout=60)[0]) for process in typing]
    print("INFO keys during the new table", json.dumps(done), "table", json.dumps(result))
    check("the new table comes while two processes type", result["result"] == 2 and result["good"] == 1, result)
    check("the start does not wait for the table", result["call"] < 20 and result["key"] < 200, result)
    check("no key failed", all(d["failed"] == 0 and d["keys"] > 200 for d in done), done)
    same("new table")
    # The start copies the selections of 倉頡 into `ngram`. The column `score` keeps them for an earlier DIME.
    check("the model and its learning are the same", [r for r in rows(live, LEARNED) if r[1] != "打字測試" and not r[0].startswith("@#cj/")] == model)
    check("the lists of 倉頡 have the learned scores", sorted(rows(live, "SELECT context,word,userscore FROM ngram WHERE context GLOB '@#cj/*'")) ==
          sorted((f"@#cj/{code}", word, score) for code, word, score in learned))
    for wait in (0.1, 0.3, 0.6):
        shutil.copyfile(start, live)
        process = client.start("start")
        time.sleep(wait)
        process.kill()
        process.wait()
        check(f"stop after {wait} s: the learned scores stay", rows(live, learning) == learned)
        check(f"stop after {wait} s: the next start continues", client.json("start")["result"] in (1, 2))
        same(f"stop after {wait} s")


def group_lime_table(root, options):
    """Tables that DIME did not supply: `cj` with another version, and the tables of LIME after a restore."""
    state = lambda path, table: (rows(path, f"SELECT * FROM {table} ORDER BY _id"), rows(path, f"SELECT * FROM im WHERE code='{table}' ORDER BY _id"))
    for number, version in enumerate(("cj.cin", "倉頡(香港字集)", "lime-core-cj-6-41ff4f3dcd-small-model-36a4ebf5-lime", None)):
        computer = Computer(root, f"電腦 {number}", options.exe)
        live = computer.personal / "lime.db"
        shutil.copyfile(options.seed, live)
        sql(live, "DELETE FROM cj WHERE _id%2=0", "UPDATE cj SET basescore=basescore/2+_id%7", "INSERT INTO cj(code,word,score,basescore) VALUES('a','舊',0,7)",
            "INSERT INTO cj5(code,word,score,basescore) VALUES('a','曰',0,3),('a','日',2,1)",
            f"UPDATE im SET desc={'NULL' if version is None else repr(version)} WHERE code='cj' AND title='version'",
            "INSERT INTO im(code,title,desc) VALUES('cj5','version','cj5.cin')")
        for table in ("cj", "cj5"):
            sql(live, f"CREATE TABLE lime_{table} AS SELECT * FROM {table}", f"INSERT INTO im(code,title,desc) VALUES('lime_{table}','version','{table}.cin')")
        before = [state(live, table) for table in ("cj", "cj5", "lime_cj", "lime_cj5")]
        # The first start writes the form 3 of the common schema. No row of these tables changes, see below.
        result = Client(computer, options.tools).json("start")
        check(f"{version}: the first start writes the form of the schema", result["result"] == 2 and result["good"] == 1, result)
        result = Client(computer, options.tools).json("start")
        check(f"{version}: the start has nothing to do", result["result"] == 1 and result["good"] == 1, result)
        check(f"{version}: the four tables and their information stay", [state(live, table) for table in ("cj", "cj5", "lime_cj", "lime_cj5")] == before)
        # The supplied table is a different case: only `cj` changes.
        sql(live, "UPDATE im SET desc='lime-core-cj-4-test' WHERE code='cj' AND title='version'")
        result = Client(computer, options.tools).json("start")
        check(f"{version}: a supplied table changes, and the tables of LIME stay", result["result"] == 2
              and [state(live, table) for table in ("cj5", "lime_cj", "lime_cj5")] == before[1:])


def group_renew(root, options):
    """An earlier profile gets the new model. The result is a new database and the data of the user."""
    learning = "SELECT context,word,userscore,customorder FROM ngram WHERE userscore<>0 OR customorder IS NOT NULL ORDER BY 1,2"
    model = "SELECT context,word,basescore,userscore,customorder FROM ngram WHERE word<>'打字測試' ORDER BY 1,2"
    old = Computer(root, "舊電腦", options.exe)
    live = old.personal / "lime.db"
    version3(options.old_seed, live)
    # Learning for supplied rows that the new model does not have. The real words come first.
    db = sqlite3.connect(live)
    db.executemany("INSERT INTO ngram(context,word,basescore) VALUES('',?,-6)", [(word,) for word in ONLY_EARLIER])
    db.execute("ATTACH ? AS seed", (str(options.seed),))
    gone = db.execute("SELECT context,word FROM main.ngram AS m WHERE context='' AND basescore IS NOT NULL AND length(word)>=2 "
                      "AND NOT EXISTS(SELECT 1 FROM seed.ngram AS s WHERE s.context=m.context AND s.word=m.word)").fetchall()
    added = set(ONLY_EARLIER)
    print("INFO words that only the earlier model has:", sum(word not in added for _, word in gone), "real,", sum(word in added for _, word in gone), "added")
    gone = sorted(gone, key=lambda row: (row[1] in added, row[1]))[:5]
    db.executemany("UPDATE main.ngram SET userscore=6 WHERE context=? AND word=?", gone)
    db.commit()
    db.close()
    check("the earlier model has rows that the new model does not have", len(gone) == 5, gone)
    learned = rows(live, learning)
    start = pathlib.Path(root / "earlier.db")
    shutil.copyfile(live, start)

    new = Computer(root, "新電腦", options.exe)
    wanted = new.personal / "lime.db"
    shutil.copyfile(options.seed, wanted)
    db = sqlite3.connect(wanted)
    db.executemany("INSERT INTO ngram(context,word,userscore,customorder) VALUES(?,?,?,?) ON CONFLICT(context,word) "
                   "DO UPDATE SET userscore=excluded.userscore,customorder=excluded.customorder", learned)
    db.commit()
    db.close()
    trace, expected = Client(new, options.tools).trace(), rows(wanted, model)

    client = Client(old, options.tools)
    typing = [client.start("type", 12) for _ in range(2)]
    time.sleep(1)
    result = client.json("start")
    done = [json.loads(process.communicate(timeout=60)[0]) for process in typing]
    print("INFO keys during the renewal", json.dumps(done), "renewal", json.dumps(result))
    check("the renewal is successful while two processes type", result["result"] == 2 and result["good"] == 1, result)
    check("the start does not wait for the renewal", result["call"] < 20 and result["key"] < 200, result)
    check("no key failed during the renewal", all(d["failed"] == 0 and d["keys"] > 200 for d in done), done)
    check("no learned word is lost during the renewal", one(live, "SELECT userscore FROM ngram WHERE word='打字測試'") == sum(d["learned"] for d in done), done)

    def same(name):
        check(f"{name}: the database is a new database with the data of the user", rows(live, model) == expected)
        check(f"{name}: the learning, the phrases, and the import order stay",
              [r for r in rows(live, learning) if r[1] != "打字測試"] == learned)
        check(f"{name}: the number of the model is new", one(live, "SELECT value FROM metadata WHERE key='ngram_data'")
              == one(options.seed, "SELECT value FROM metadata WHERE key='ngram_data'"))
        check(f"{name}: the generation is the same", one(live, "SELECT value FROM metadata WHERE key='generation'") == "4")
        check(f"{name}: the Dayi table is the same", rows(live, "SELECT code,word FROM dayi ORDER BY _id") == [("a", "日"), ("b", "月")])
        check(f"{name}: the database has no damage", one(live, "PRAGMA quick_check") == "ok")
        check(f"{name}: the next start has nothing to do", client.json("start")["result"] == 1)

    same("renewal")
    check("the candidates are those of a new database with the data of the user", client.trace() == trace)

    # The text of the old supplied rows must not stay in unused parts of the file or of a backup.
    # A word with learning stays, so it is no old text.
    words = [{r[0] for r in rows(path, "SELECT word FROM ngram WHERE context='' AND basescore IS NOT NULL AND userscore=0 AND length(word)>=3")}
             for path in (start, options.seed)]
    supplied, before, after = options.seed.read_bytes(), start.read_bytes(), live.read_bytes()
    old_words = [w.encode() for w in sorted(words[0] - words[1]) if w.encode() not in supplied]
    package = root / "renewed.limedb"
    code, report = old.json("--backup", package)
    with zipfile.ZipFile(package) as content:
        copy = content.read("databases/dime.sqlite")
    found = [sum(word in data for word in old_words) for data in (before, after, copy)]
    print(f"INFO old supplied words in the file: {found[0]} of {len(old_words)} before, {found[1]} after, {found[2]} in the backup")
    check("the renewed file has almost no old text", found[0] > 500 and found[1] <= len(old_words) // 100, found)
    check("the backup has no old text", code == 0 and not found[2], (found, report))

    # Stop the process at different places. The database stays usable, and the next start completes the renewal.
    for wait in (0.3, 1, 2):
        shutil.copyfile(start, live)
        process = client.start("start")
        time.sleep(wait)
        process.kill()
        process.wait()
        check(f"stop after {wait} s: the learning stays and the candidates are available", rows(live, learning) == learned and len(client.trace()) > 800)
        check(f"stop after {wait} s: the next start continues", client.json("start")["result"] in (1, 2))
        same(f"stop after {wait} s")

    # A backup from the earlier profile brings the earlier model. The restore replaces it again.
    shutil.copyfile(start, live)
    package = root / "earlier.limedb"
    code, report = old.json("--backup", package)
    check("backup of the earlier profile", code == 0, report)
    code, report = old.json("--restore", package)
    check("restore of the earlier backup", code == 0 and report["result"] == "ok", report)
    check("restore: the database is a new database with the data of the user", rows(live, model) == expected)
    check("restore: the learning, the phrases, and the import order stay", rows(live, learning) == learned)

    # The settings window replaces the model too. It opens at once, and it closes during the work. The work needs
    # more than 6 s. Without this work, the window needs up to 1.4 s to close on one PC.
    shutil.copyfile(start, live)
    opened, closed, ended = settings_window(old, 0)
    print(f"INFO settings window: open after {opened:.2f} s, closed after {closed:.2f} s, process ended after {ended:.2f} s")
    check("the settings window does not wait for the renewal", opened < 3 and closed < 3, (opened, closed))
    check("the closed window completes the renewal", rows(live, model) == expected and rows(live, learning) == learned)

    # DIME.dll leaves the related pairs of a user. The settings program completes them.
    shutil.copyfile(options.seed, live)
    sql(live, "UPDATE metadata SET value='0' WHERE key='ngram_data'", "UPDATE related SET score=7 WHERE _id=5")
    pair = rows(live, "SELECT pword,cword,score FROM related WHERE _id=5")[0]
    result = client.json("start")
    left = "SELECT count(*) FROM metadata WHERE key='related_data'"
    check("DIME leaves the related pairs of the user", result["result"] == 2 and one(live, left) == 1, result)
    settings_window(old, 3)
    check("the settings window completes the related pairs", one(live, left) == 0)
    check("the related pair of the user stays", pair in rows(live, "SELECT pword,cword,score FROM related WHERE score<>0")
          and one(live, "SELECT count(*) FROM related") == one(options.seed, "SELECT count(*) FROM related"))


def settings_window(computer, wait):
    """Open DIMESettings, wait, and close the window. Return the three times in seconds."""
    user = ctypes.WinDLL("user32")
    kind = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
    user.PostMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_void_p, ctypes.c_void_p]
    user.GetClassNameW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]
    user.GetWindowThreadProcessId.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    user.IsWindowVisible.argtypes = [ctypes.c_void_p]
    start = time.perf_counter()
    process = subprocess.Popen([str(computer.exe), "--mode", "dayi"], env=computer.environment())

    def find():
        found = []

        def visit(window, _):
            name, owner = ctypes.create_unicode_buffer(64), ctypes.c_uint32()
            user.GetClassNameW(window, name, 64)
            user.GetWindowThreadProcessId(window, ctypes.byref(owner))
            if owner.value == process.pid and name.value == "DIMESettingsMainClass" and user.IsWindowVisible(window):
                found.append(window)
            return 1

        user.EnumWindows(kind(visit), None)
        return found

    try:
        while not find() and time.perf_counter() - start < 30:
            time.sleep(0.02)
        opened = time.perf_counter()
        time.sleep(wait)
        close = time.perf_counter()
        for window in find():
            user.PostMessageW(window, 0x0010, None, None)  # WM_CLOSE
        while find() and time.perf_counter() - close < 30:
            time.sleep(0.02)
        closed = time.perf_counter()
        process.wait(60)
        return opened - start, closed - close, time.perf_counter() - close
    finally:
        process.kill()


def group_restore(root, options):
    for number, (name, names) in enumerate((("Android", ANDROID), ("old Android", OLD_ANDROID), ("iOS", IOS))):
        a = Computer(root, f"電腦 {number}", options.exe)
        live = a.personal / "lime.db"
        # The first computer has an earlier profile. The restore upgrades it.
        if number:
            shutil.copyfile(options.seed, live)
            sql(live, "INSERT INTO ngram(context,word,userscore) VALUES('','自訂的詞',5)",
                "INSERT INTO dayi(code,word) VALUES('a','日'),('b','月')")
        else:
            version3(options.seed, live)
        supplied = one(live, "SELECT count(basescore) FROM ngram"), one(live, "SELECT total(basescore) FROM ngram")
        source = root / f"lime-{number}.db"
        lime(source)
        package = root / f"backup-{number}.zip"
        write(package, (names[0], source.read_bytes()), (names[1], b"old settings"), (names[2], b"{}"))
        a.run("--mode", "dayi", "--set", "FontSize", 33)
        generation = a.generation()
        code, report = a.json("--restore", package)
        check(f"{name}: restore", code == 0 and report["result"] == "ok", report)
        check(f"{name}: the learning of both is there",
              rows(live, "SELECT word,userscore FROM ngram WHERE context='' AND word IN('自訂的詞','你好') ORDER BY 1") ==
              [("你好", 5), ("自訂的詞", 5)] and rows(live, "SELECT userscore FROM ngram WHERE context='你' AND word='好'") == [(6,)])
        check(f"{name}: the tables of LIME stay under their own names",
              all(rows(live, f"SELECT code,word,score FROM {new} ORDER BY _id") == rows(source, f"SELECT code,word,score FROM {old} ORDER BY _id")
                  for old, new in KEPT.items() if old != "cj5") and rows(live, "SELECT code,word FROM custom") == [("q", "自建")])
        # 倉頡 reads the table cj. It gets the selections of the user, and the table of LIME stays separate.
        check(f"{name}: 倉頡 has the selections of LIME", rows(live, "SELECT code,word,score FROM cj WHERE score>0 ORDER BY code") ==
              [("a", "日", 4), ("xx", "日", 2)] and one(live, "SELECT count(*) FROM cj") > 100000
              and rows(live, "SELECT context,word,userscore FROM ngram WHERE context GLOB '@#cj/*' ORDER BY 1") == [("@#cj/a", "日", 4), ("@#cj/xx", "日", 2)])
        check(f"{name}: the Dayi table of DIME is the same", rows(live, "SELECT code,word FROM dayi ORDER BY _id") == [("a", "日"), ("b", "月")])
        check(f"{name}: the supplied rows are the same",
              supplied == (one(live, "SELECT count(basescore) FROM ngram"), one(live, "SELECT total(basescore) FROM ngram")))
        check(f"{name}: the settings stay", b"FontSize=33" in a.settings("dayi"))
        check(f"{name}: the open applications keep their generation", a.generation() == generation)
        check(f"{name}: the report has a line for each table", {"ngram", "cj", "dayi", "lime_phonetic", "custom", "related"} <= set(items(report, "rows", "done")), report)
        message = report["message"]
        check(f"{name}: the message is a complete result", "已併入 LIME 的資料" in message and "只還原了一部分" not in message
              and "=" not in message.replace("BeforeRestore", "") and "lime_" not in message, message)
        if not number:
            print("INFO message:", message)
        # A second restore changes nothing.
        before = a.database()
        code, report = a.json("--restore", package)
        check(f"{name}: a second restore changes no row", code == 0 and a.database() == before, report)
        # A backup of DIME has these tables too.
        copy, b = root / f"dime-{number}.limedb", Computer(root, f"別的電腦 {number}", options.exe)
        code, report = a.json("--backup", copy)
        check(f"{name}: backup of DIME", code == 0, report)
        code, report = b.json("--restore", copy)
        check(f"{name}: a backup of DIME keeps the tables of LIME", code == 0 and b.content() == a.content(), difference(b.content(), a.content()))


def group_pairs(root, options):
    """A LIME user imported 5,000 own word pairs from a text file. All of them stay after a restore, a start, and a new model."""
    installed = root / "programs/DIME/lime.db"
    supplied = rows(options.seed, "SELECT pword,cword FROM related WHERE _id%37=0 ORDER BY _id LIMIT 2500")
    own = supplied + [(f"自{i}", "己") for i in range(2500)]
    # The model before the renewal also has 1,000 of the own pairs.
    earlier = root / "earlier.db"
    shutil.copyfile(options.seed, earlier)
    db = sqlite3.connect(earlier)
    db.executemany("INSERT INTO related(pword,cword,score,basescore) VALUES(?,?,0,?)", [(*pair, 1 + i % 2 * 500) for i, pair in enumerate(own[2500:3500])])
    db.execute("UPDATE metadata SET value=(SELECT count(*) FROM related) WHERE key='related_rows'")
    db.execute("UPDATE metadata SET value='0' WHERE key='ngram_data'")
    db.commit()
    db.close()

    def lost(path):
        found = set(rows(path, "SELECT pword,cword FROM related"))
        return sum(pair not in found for pair in own)

    def renewed(name, computer):
        """Check the pairs after the next start, and after the renewal with the model of this version."""
        live = computer.personal / "lime.db"
        client = Client(computer, options.tools)
        client.json("start")
        settings_window(computer, 0)
        check(f"{name}: 0 own pairs are lost after the next start", lost(live) == 0, lost(live))
        shutil.copyfile(options.seed, installed)
        result = client.json("start")
        settings_window(computer, 3)
        number = "SELECT value FROM metadata WHERE key='ngram_data'"
        check(f"{name}: the model is new", one(live, number) == one(options.seed, number) and one(live, "SELECT count(*) FROM metadata WHERE key='related_data'") == 0, result)
        check(f"{name}: 0 own pairs are lost after the new model", lost(live) == 0, lost(live))
        check(f"{name}: the new supplied pairs are there", one(live, "SELECT count(*) FROM related") >= one(options.seed, "SELECT count(*) FROM related") + 2500)
        check(f"{name}: the database has no damage", one(live, "PRAGMA quick_check") == "ok")

    for number in (0, 1):
        name = f"pairs with the number {number}"
        computer = Computer(root, name, options.exe)
        phone, package = root / f"phone {number}.db", root / f"lime6 {number}.limedb"
        lime(phone)
        db = sqlite3.connect(phone)
        db.executemany("INSERT INTO related(pword,cword,score,basescore) VALUES(?,?,0,?)", [(*pair, number) for pair in own])
        db.commit()
        db.close()
        write(package, ("databases/lime.db", phone.read_bytes()), ("shared_prefs.bak", b"x"))
        shutil.copyfile(earlier, installed)
        shutil.copyfile(earlier, computer.personal / "lime.db")
        code, report = computer.json("--restore", package)
        check(f"{name}: DIME restores the package", code == 0, report)
        check(f"{name}: 0 of {len(own)} own pairs are lost after the restore", lost(computer.personal / "lime.db") == 0, lost(computer.personal / "lime.db"))
        renewed(name, computer)

    # LIME 7 writes the list of its supplied pairs. A later table then gives the marks for the pairs that the user edited.
    name = "the list and the marks of LIME 7"
    phone, published, later = Phone(root, "LIME 7", options.tools), root / "published.db", root / "later.db"

    def with_list(path, number, *statements):
        """The supplied pairs as LIME publishes them. The list of the pairs comes last. DIME needs no list, so its file has none.
        LIME refuses a table with a lower number than the present one, so the later table has the larger number."""
        shutil.copyfile(options.seed, path)
        sql(path, *statements)
        subprocess.run([sys.executable, "-I", ROOT / "src/rust/scripts/build_related_base.py", "--into", path, str(number)], check=True, stdout=subprocess.DEVNULL)

    code, lines = phone.call("lime_related_update", phone.database, options.seed)
    check(f"{name}: LIME refuses a file without the list", code != 0 and lines[-1][3] == "no-list", (code, lines))
    with_list(published, 1000)
    code, lines = phone.call("lime_related_update", phone.database, published)
    check(f"{name}: LIME takes the supplied pairs", code == 0 and one(phone.database, "SELECT count(*) FROM lime_related_base") > 0, lines)
    raised = rows(phone.database, """SELECT max(_id),pword,cword,(SELECT max(basescore) FROM related AS m WHERE m.pword=r.pword) FROM related AS r
        WHERE score=0 AND basescore<(SELECT max(basescore) FROM related AS m WHERE m.pword=r.pword) GROUP BY pword ORDER BY 1 LIMIT 300""")
    db = sqlite3.connect(phone.database)
    db.executemany("UPDATE related SET basescore=? WHERE _id=?", [(largest + 1, row) for row, _, _, largest in raised])
    db.executemany("INSERT INTO related(pword,cword,score,basescore) VALUES(?,?,0,?)", [(*pair, i % 2) for i, pair in enumerate(own[2500:])])
    db.commit()
    db.close()
    # The later table is without some pairs, and it has other numbers.
    with_list(later, 1001, "DELETE FROM related WHERE _id%50=0", "UPDATE related SET basescore=basescore*2+3")
    code, lines = phone.call("lime_related_update", phone.database, later)
    check(f"{name}: LIME writes the marks", code == 0 and one(phone.database, "SELECT count(*) FROM lime_related_base WHERE part>=1000000") > 0, lines)
    package = root / "lime7.limedb"
    code, lines = phone.backup(package)
    check(f"{name}: LIME writes the package", code == 0, lines)
    computer = Computer(root, name, options.exe)
    shutil.copyfile(earlier, installed)
    shutil.copyfile(earlier, computer.personal / "lime.db")
    code, report = computer.json("--restore", package)
    live = computer.personal / "lime.db"
    check(f"{name}: DIME restores the package", code == 0, report)
    check(f"{name}: 0 own pairs are lost after the restore", lost(live) == 0, lost(live))

    def moved(path):
        """The raised pairs that are not the first ones of their word."""
        first = {}
        for word, second in rows(path, "SELECT pword,cword FROM related ORDER BY score DESC,basescore DESC,_id"):
            first.setdefault(word, second)
        return [pair for _, *pair, _ in raised if first.get(pair[0]) != pair[1]]

    check(f"{name}: {len(raised)} raised pairs are the first ones after the restore", raised and not moved(live), moved(live)[:9])
    renewed(name, computer)
    check(f"{name}: the raised pairs are the first ones after the new model", not moved(live), moved(live)[:9])


def group_trip(root, options):
    """DIME, the next LIME, and DIME."""
    a, b = Computer(root, "電腦 A", options.exe), Computer(root, "電腦 B", options.exe)
    live = a.personal / "lime.db"
    shutil.copyfile(options.seed, live)
    db = sqlite3.connect(live)
    db.executemany("INSERT OR REPLACE INTO ngram(context,word,userscore,customorder) VALUES(?,?,?,?)", [
        ("", "往返的詞", 7, None), ("@ru83 u3", "甲乙", 0, 1), ("@#d/a #d/b", "丙丁", 2, -1), ("@#e/a #e/b", "二碼", 0, -3)])
    db.executemany("INSERT INTO dayi(code,word) VALUES(?,?)", [("a", "日"), ("b", "月")])
    db.executemany("INSERT INTO im(code,title,desc) VALUES('dayi',?,?)", [("native", "2"), ("amount", "2"), ("version", "dime-dayi-2-test")])
    db.commit()
    db.close()
    first, second, third = (root / f"{n}.limedb" for n in ("from-dime", "from-lime", "again"))
    code, report = a.json("--backup", first)
    check("trip: backup of DIME", code == 0, report)
    phone = Phone(root, "電話", options.tools)
    code, lines = phone.merge(first)
    check("trip: LIME merges the backup of DIME", code == 0 and not [l for l in lines if l[1] == 1], (code, lines))
    print("INFO report of LIME:", lines)
    wanted = [("", "你好", 5, None), ("", "往返的詞", 7, None), ("", "自建", 1, None), ("@#d/a #d/b", "丙丁", 2, -1), ("@#e/a #e/b", "二碼", 0, -3), ("@ru83 u3", "甲乙", 0, -1)]
    query = "SELECT context,word,userscore,customorder FROM ngram WHERE (userscore>0 AND context='') OR customorder IS NOT NULL ORDER BY 1,2"

    def same(path):
        # A positive number and -1 are the same mark: an added phrase. The merge writes -1.
        return [r[:3] + (-1 if (r[3] or 0) > 0 else r[3],) for r in rows(path, query)] == wanted

    check("trip: LIME has the learning of both", same(phone.database), rows(phone.database, query))
    check("trip: the Windows Dayi table does not go to LIME", rows(phone.database, "SELECT code,word FROM dayi") == [("1f", "詩")])
    code, lines = phone.backup(second)
    check("trip: backup of LIME", code == 0, (code, lines))
    with zipfile.ZipFile(second) as file:
        check("trip: the backup of LIME has its format", {"databases/lime.db", "manifest.json"} <= set(file.namelist())
              and "databases/learning.sqlite" not in file.namelist(), file.namelist())
    for name, computer in (("the first computer", a), ("a new computer", b)):
        if computer is b:
            shutil.copyfile(options.seed, b.personal / "lime.db")
        code, report = computer.json("--restore", second)
        check(f"trip: {name} restores the backup of LIME", code == 0 and report["result"] in ("ok", "partial"), report)
        print("INFO", name, json.dumps([i for i in report["items"] if i["part"] == "rows"], ensure_ascii=False))
        check(f"trip: {name} has the learning of both", same(computer.personal / "lime.db"), rows(computer.personal / "lime.db", query))
    check("trip: the first computer has its Dayi table", rows(live, "SELECT code,word FROM dayi ORDER BY _id") == [("a", "日"), ("b", "月")]
          and rows(live, "SELECT code,word FROM lime_dayi") == [("1f", "詩")])
    before = a.database()
    a.json("--backup", third)
    phone.merge(third)
    phone.backup(second := root / "from-lime-2.limedb")
    code, report = a.json("--restore", second)
    check("trip: a second trip changes no row of DIME", code == 0 and a.database() == before, report)
    check("trip: LIME still has the learning of both", same(phone.database), rows(phone.database, query))


def group_states(root, options):
    """The states of the report: partial, repaired, interrupted, read-only, and refused files."""
    a = Computer(root, "電腦", options.exe)
    live = a.personal / "lime.db"
    shutil.copyfile(options.seed, live)
    source, package = root / "lime.db", root / "backup.zip"
    lime(source)
    # This computer has a different table for 自建.
    sql(live, "INSERT INTO custom(code,word,score) VALUES('w','別的',0)", "INSERT INTO im(code,title,desc) VALUES('custom','name','別的碼表')")
    sql(source, "UPDATE custom SET score=0 WHERE code='q'", "INSERT INTO custom(code,word,score) VALUES('r','第二',0)")
    write(package, (ANDROID[0], source.read_bytes()))
    code, report = a.json("--restore", package)
    check("a partial restore has the exit code 0", code == 0 and report["result"] in ("ok", "partial"), report)
    print("INFO partial:", json.dumps(report, ensure_ascii=False))
    partial = items(report, "rows", "partial")
    check("the message names the partial table and the reason", report["result"] == "partial" and partial == ["custom"]
          and "只還原了一部分" in report["message"] and "自建" in report["message"], report)

    # LIME wrote its backup during a change. The journal repairs the copy.
    source.unlink()
    lime(source)
    db = sqlite3.connect(source, isolation_level=None)
    db.execute("WITH RECURSIVE c(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM c WHERE n<5000) INSERT INTO ez(code,word,score) SELECT 'c'||n,'字',1 FROM c")
    db.execute("PRAGMA cache_size=1")
    db.execute("BEGIN IMMEDIATE")
    db.execute("UPDATE ez SET score=77")
    data, journal = source.read_bytes(), pathlib.Path(f"{source}-journal").read_bytes()
    db.execute("ROLLBACK")
    db.close()
    write(package, (ANDROID[0], data), (ANDROID[0] + "-journal", journal))
    code, report = a.json("--restore", package)
    check("a repaired backup is complete", code == 0 and "已修復" in report["message"]
          and rows(live, "SELECT score,count(*) FROM ez GROUP BY 1") == [(1, 5000)], report["message"])
    # The size of the database in this journal is not correct.
    journal = bytearray(1024)
    journal[:8] = bytes.fromhex("d9d505f920a163d7")
    for place, value in ((16, 500000), (20, 512), (24, 4096)):
        journal[place:place + 4] = value.to_bytes(4, "big")
    write(package, (ANDROID[0], source.read_bytes()), (ANDROID[0] + "-journal", bytes(journal)))
    code, report = a.json("--restore", package)
    check("an interrupted change is in the message", code == 0 and report["result"] == "partial" and "可能不完整" in report["message"], report)

    # Refused files change nothing.
    before = a.files()
    newer = root / "newer.db"
    shutil.copyfile(source, newer)
    sql(newer, "PRAGMA user_version=106")
    write(package, (ANDROID[0], newer.read_bytes()))
    code, report = a.json("--restore", package)
    check("a newer LIME is refused", code == 3 and report["result"] == "newer-version" and "請先更新 DIME" in report["message"], report)
    write(package, (ANDROID[0], source.read_bytes()[:300]))
    code, report = a.json("--restore", package)
    check("a damaged LIME backup is refused", code == 3 and report["result"] == "damaged", report)
    write(package, ("custom.db", source.read_bytes()))
    code, report = a.json("--restore", package)
    check("a table of LIME is not a backup", code == 3 and report["result"] == "not-a-backup" and "LIME" in report["message"], report)
    check("a refused file changes nothing", a.files() == before)

    write(package, (ANDROID[0], source.read_bytes()))
    live.chmod(0o444)
    code, report = a.json("--restore", package)
    live.chmod(0o666)
    check("a read-only database has its own result", code == 2 and report["result"] == "read-only" and "唯讀" in report["message"], report)
    done = a.run("--restore", package)
    check("the text output has the same lines", done.returncode == 0 and b"rows=done ngram" in done.stdout, done.stdout[:400])


def group_measure(root, options):
    """Compare the earlier DIME with this version."""
    variants = {}
    for name, program, seed, live, upgraded in (
            ("earlier DIME", "typing_client_baseline.exe", options.old_seed, "old", False),
            ("this DIME, before the upgrade", "typing_client.exe", options.old_seed, "old", False),
            ("this DIME, after the upgrade", "typing_client.exe", options.seed, "old", True),
            ("this DIME, new user", "typing_client.exe", options.seed, "new", True)):
        base = root / name
        base.mkdir()
        (base / "programs/DIME").mkdir(parents=True)
        shutil.copyfile(seed, base / "programs/DIME/lime.db")
        computer = Computer(base, "電腦", options.exe)
        target = computer.personal / "lime.db"
        client = Client(computer, options.tools, program)
        if live == "old":
            shutil.copyfile(options.old_seed, target)
        first = client.json("start")
        if name == "this DIME, before the upgrade":
            # The installed database is from the earlier DIME, so the upgrade cannot start.
            check("the database is not upgraded", one(target, "PRAGMA user_version") == 3)
        elif upgraded:
            check(f"{name}: the database is a common database", one(target, "PRAGMA user_version") == 105, first)
        variants[name] = client, first, [], [], client.trace()
    # The order changes in each round, so a change of the load has the same effect on each variant.
    names = list(variants)
    for turn in range(8):
        for name in names[turn % 4:] + names[:turn % 4]:
            client, _, starts, types, _ = variants[name]
            starts.extend(client.json("start") for _ in range(5))
            # One second has only 64 keys, and its p99 is the longest key. A key that starts 2 to 5 ms after a learned word waits up to
            # 15 ms for the lock of SQLite, in each version.
            types.append(client.json("type", 3))
    print(f"{'milliseconds (median)':34}{'first use':>11}{'open':>8}{'first key':>11}{'key':>8}{'p95':>8}{'p99':>8}{'longest':>9}{'size MB':>9}")
    table = {}
    for name, (client, first, starts, types, _) in variants.items():
        middle = lambda values, key: statistics.median(v[key] for v in values)
        size = (pathlib.Path(client.environment["APPDATA"]) / "DIME/Private/lime.db").stat().st_size / 1e6
        value = [first["open"] + first["call"] + first["key"], middle(starts, "open"), middle(starts, "key"),
                 middle(types, "median"), middle(types, "p95"), middle(types, "p99"), max(t["longest"] for t in types), size]
        table[name] = value
        print(f"{name:34}{value[0]:11.2f}{value[1]:8.2f}{value[2]:11.2f}{value[3]:8.3f}{value[4]:8.3f}{value[5]:8.3f}{value[6]:9.2f}{value[7]:9.1f}")
    # The same keys while the upgrade changes the database. The upgrade starts after the client, and the client stops soon after it.
    base = root / "during"
    (base / "programs/DIME").mkdir(parents=True)
    shutil.copyfile(options.seed, base / "programs/DIME/lime.db")
    computer = Computer(base, "電腦", options.exe)
    shutil.copyfile(options.old_seed, computer.personal / "lime.db")
    client = Client(computer, options.tools)
    typing = client.start("type", max(1, variants["this DIME, after the upgrade"][1]["upgrade"] / 1000))
    print("INFO during the upgrade", client.json("start"), json.loads(typing.communicate(timeout=180)[0]))
    print("INFO upgrade", variants["this DIME, after the upgrade"][1])
    traces = [v[4] for v in variants.values()]
    # This version gives phrases with keys 0.75 more. The best path can also change, and then the difference is smaller.
    # Each line has the text and then the candidates in the form word/score.
    old, new = ([line.split(" ") for line in trace.splitlines()] for trace in traces[:2])
    words = lambda trace: [[line[0]] + [item.rpartition("/")[0] for item in line[1:]] for line in trace]
    same = words(old) == words(new)
    check("the candidates are the same before the upgrade", same and len(traces[0]) > 800)
    pairs = [(before, after) for lines in zip(old, new) for before, after in zip(lines[0][1:], lines[1][1:])] if same else []
    scores = [(before, after, float(after.rpartition("/")[2]) - float(before.rpartition("/")[2])) for before, after in pairs]
    wrong = [score for score in scores if not -0.0001 <= score[2] <= 0.7501]
    check("each score is from 0 to 0.75 larger", len(scores) > 100 and not wrong, wrong[:5])
    print("INFO scores", len(scores), "larger", sorted(round(score[2], 4) for score in scores if abs(score[2]) > 0.0001))
    check("an existing profile without learning has the candidates of a new user after the upgrade", traces[2] == traces[3] and len(traces[2]) > 800)
    old = table["earlier DIME"]
    for name in names[1:]:
        check(f"{name}: no clear slowdown", table[name][3] <= old[3] * 1.3 + 0.1 and table[name][1] + table[name][2] <= (old[1] + old[2]) * 1.3 + 1, table[name])


def main():
    groups = {"upgrade": group_upgrade, "table": group_table, "lime-table": group_lime_table, "renew": group_renew, "restore": group_restore, "trip": group_trip, "pairs": group_pairs, "states": group_states, "measure": group_measure}
    parser = argparse.ArgumentParser()
    parser.add_argument("--tools", type=pathlib.Path, required=True)
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "src/Release/DIMESettings.exe")
    parser.add_argument("--seed", type=pathlib.Path, default=ROOT / "installer/lime.db")
    parser.add_argument("--old-seed", type=pathlib.Path)
    parser.add_argument("--only", nargs="+", choices=groups, default=["upgrade", "table", "lime-table", "restore", "trip", "pairs", "states"])
    options = parser.parse_args()
    if {"measure", "renew"} & set(options.only) and not options.old_seed:
        parser.error("measure and renew need --old-seed")
    options.tools = options.tools.resolve()
    folder = pathlib.Path(tempfile.mkdtemp(prefix="DIME 共用詞庫 "))
    try:
        # A copy with a different name for the single instance. An open settings window of the user has no effect.
        exe = folder / "DIMESettings.exe"
        exe.write_bytes(options.exe.read_bytes().replace(commands.INSTANCE.encode("utf-16-le"), commands.TEST_INSTANCE.encode("utf-16-le")))
        options.exe = exe
        for name in options.only:
            root = folder / name
            (root / "programs/DIME").mkdir(parents=True)
            shutil.copyfile(options.seed, root / "programs/DIME/lime.db")
            start = time.perf_counter()
            groups[name](root, options)
            print(f"INFO {name}: {time.perf_counter() - start:.1f} s")
    finally:
        shutil.rmtree(folder, ignore_errors=True)
    print(f"Failures: {commands.failures}")
    sys.exit(commands.failures)


if __name__ == "__main__":
    main()
