"""Test DIMESettings.exe --backup, --restore and --merge with temporary profiles.

Purpose: check the complete path from the command line to the files. Two temporary profiles
stand for two computers. The script does not read or write the profile of the signed-in user.

Use: build DIMESettings Release|Win32. Then run
    python scripts/test_backup_commands.py [--exe src/Release/DIMESettings.exe] [--seed installer/lime.db]
        [--old-table <the first version of installer/Array-Ext-B.cin>]

Without --old-table, the script gets this file from Git.

The script tests a copy with a different single-instance name. Thus an open settings window of the
user stays as it is. The script needs only the Python standard library. It takes some seconds. It deletes its
temporary folder at the end. The exit code is the number of failed checks.
"""
import argparse
import concurrent.futures
import ctypes
import hashlib
import json
import os
import pathlib
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
INSTANCE = "{B11F1FB2-3ECC-409E-A036-4162ADCEF1A3}"
# Each run has its own name, so more than one test can run at the same time.
TEST_INSTANCE = f"{{{os.getpid():08X}{INSTANCE[9:]}"
MODES = ("dayi", "array", "phonetic", "generic", "cangjie")
SMALL_TABLE = "%gen_inp\n%ename test\n%cname 測試\n%keyname begin\na 一\n%keyname end\n%chardef begin\na {}\n%chardef end\n"
# Learned rows of the two-key mode of Dayi: a selection, a corrected phrase, a phrase in sent text, and a word after a context.
TWO_KEY_ROWS = (("@#e/at", "\ue010"), ("*#e/at #e/lg", "\ue010\ue013"), ("+#e/at'lg", "\ue010\ue011"), ("\ue011", "@#e/at:\ue012"), ("!#e/at #e/lg", "\ue010\ue014"))
TWO_KEY_SETTINGS = ("DayiTwoCode", "DayiTwoCodeLiveList")
failures = 0


def check(name, good, detail=""):
    global failures
    failures += not good
    print(("PASS " if good else "FAIL ") + name + ("" if good else f": {detail}"))


def difference(first, second):
    """Name each table with different rows: the number of rows on both sides, and one row of each side."""
    result = []
    for table in sorted(first.keys() | second.keys()):
        a, b = set(first.get(table, ())), set(second.get(table, ()))
        if first.get(table) != second.get(table):
            result.append((table, len(a), len(b), *(r[:120] for side in (a - b, b - a) for r in sorted(side)[:1])))
    return result


# The tables that the form 3 of the common schema brings. The supplied file does not have them. The first start of DIME and the upgrade
# after each restore make them, so an empty one is no difference. A row in one of them is a difference.
FORM_TABLES = {"lime_core", "pair_decision", "phrase_time", "table_decision"}


class Computer:
    def __init__(self, root, name, exe):
        self.home = root / name
        self.exe = exe
        self.programs = root / "programs"
        self.local = self.home / "AppData" / "Local" / "DIME"
        self.roaming = self.home / "AppData" / "Roaming" / "DIME"
        self.personal = self.roaming / "Private"
        for folder in (self.local, self.roaming, self.personal, self.home / "Temp"):
            folder.mkdir(parents=True)

    def environment(self):
        environment = dict(os.environ, USERPROFILE=str(self.home),
                           APPDATA=str(self.roaming.parent), LOCALAPPDATA=str(self.local.parent),
                           TEMP=str(self.home / "Temp"), TMP=str(self.home / "Temp"))
        # The installed lime.db of these computers. Without it, DIMESettings uses the installed DIME.
        if self.programs.exists():
            environment.update(ProgramW6432=str(self.programs), ProgramFiles=str(self.programs))
        return environment

    def run(self, *arguments):
        return subprocess.run([str(self.exe), *map(str, arguments)], env=self.environment(),
                              capture_output=True, timeout=60)

    def json(self, *arguments):
        done = self.run(*arguments, "--json")
        return done.returncode, json.loads(done.stdout)

    def settings(self, mode):
        return self.run("--mode", mode, "--get-all").stdout

    def database(self):
        with sqlite3.connect(self.personal / "lime.db") as db:
            tables = [r[0] for r in db.execute("SELECT name FROM sqlite_master WHERE type='table' ORDER BY 1")]
            rows = {t: sorted(map(repr, db.execute(f'SELECT * FROM "{t}"'))) for t in tables}
        db.close()
        # The first start of DIME writes the form of the common schema. The supplied file does not have it, and each backup has it.
        rows["metadata"] = [r for r in rows["metadata"] if "'generation'" not in r and r != "('common_schema', '3')"]
        return {table: found for table, found in rows.items() if found or table not in FORM_TABLES}

    def content(self):
        """The data that a restore keeps: the rows in their order, without the row numbers.

        A backup has no supplied rows. The restore reads them again, so their row numbers can change.
        DIME reads the emoji only from the installed database, so a restored database has none of them.
        The table `im` has names and values, and their order has no effect.
        """
        db = sqlite3.connect(self.personal / "lime.db")
        tables = [r[0] for r in db.execute("SELECT name FROM sqlite_master WHERE type='table' ORDER BY 1")]
        rows = {}
        for table in tables:
            if table.startswith(("emoji_data", "emoji_fts")) or table == "sqlite_sequence":
                continue
            columns = [c[1] for c in db.execute(f'PRAGMA table_info("{table}")')]
            ordered = "_id" in columns and table != "im"
            names = ",".join(f'"{c}"' for c in columns if c != "_id")
            found = map(repr, db.execute(f'SELECT {names} FROM "{table}"' + (" ORDER BY _id" if ordered else "")))
            rows[table] = list(found) if ordered else sorted(found)
        db.close()
        # The first start of DIME writes the form of the common schema. The supplied file does not have it, and each backup has it.
        rows["metadata"] = [r for r in rows["metadata"] if "'generation'" not in r and r != "('common_schema', '3')"]
        return {table: found for table, found in rows.items() if found or table not in FORM_TABLES}

    def generation(self):
        db = sqlite3.connect(self.personal / "lime.db")
        row = db.execute("SELECT value FROM metadata WHERE key='generation'").fetchone()
        db.close()
        return int(row[0]) if row else 0

    def execute(self, sql, *values):
        db = sqlite3.connect(self.personal / "lime.db")
        db.execute(sql, values)
        db.commit()
        db.close()

    def files(self):
        return {str(p.relative_to(self.home)): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in self.home.rglob("*") if p.is_file()}


def items(report, part, status):
    return sorted(i["name"] for i in report["items"] if i["part"] == part and i["status"] == status)


def rewrite(source, target, change):
    """Copy a package. The function gets the names and contents and can change them."""
    with zipfile.ZipFile(source) as old:
        content = {n: old.read(n) for n in old.namelist()}
    change(content)
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as new:
        for name, data in content.items():
            new.writestr(name, data)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "src/Release/DIMESettings.exe")
    parser.add_argument("--seed", type=pathlib.Path, default=ROOT / "installer/lime.db")
    parser.add_argument("--old-table", type=pathlib.Path)
    options = parser.parse_args()
    root = pathlib.Path(tempfile.mkdtemp(prefix="DIME 備份測試 "))
    try:
        code = options.exe.read_bytes()
        name = INSTANCE.encode("utf-16-le")
        check("the program has the single-instance name", name in code)
        # The window tells the user about the limit of the safety backups, and about the learning of Enter.
        for text, count in (("只保留最近 5 份", 2), ("Enter 會學習送出的文字。", 1)):
            check(f"the program shows: {text}", code.count(text.encode("utf-16-le")) == count, code.count(text.encode("utf-16-le")))
        exe = root / "DIMESettings.exe"
        exe.write_bytes(code.replace(name, TEST_INSTANCE.encode("utf-16-le")))
        test(root, exe, options.seed, options.old_table)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print(f"Failures: {failures}")
    sys.exit(failures)


def first_table():
    """The first version of installer/Array-Ext-B.cin."""
    def git(*arguments):
        return subprocess.run(["git", "-C", str(ROOT), *arguments], capture_output=True, check=True).stdout

    first = git("log", "--format=%H", "--reverse", "--", "installer/Array-Ext-B.cin").decode().split()[0]
    return git("show", f"{first}:installer/Array-Ext-B.cin")


def test(root, exe, seed, old_table=None):
    a, b = Computer(root, "電腦 A", exe), Computer(root, "電腦 B", exe)
    for computer in (a, b):
        shutil.copy(seed, computer.personal / "lime.db")
    # A backup has no supplied rows. The restore reads them from the installed database of the computers in this test.
    (a.programs / "DIME").mkdir(parents=True)
    shutil.copy(seed, a.programs / "DIME/lime.db")

    # Computer A: learning, settings, tables of the user, and files that are not user data.
    a.execute("INSERT INTO ngram(context,word,userscore) VALUES('','\ue000\ue001',7)")
    a.execute("INSERT INTO ngram(context,word,customorder) VALUES('@test','\ue002',1)")
    a.execute("CREATE TABLE IF NOT EXISTS dayi(_id INTEGER PRIMARY KEY AUTOINCREMENT,code TEXT,word TEXT)")
    a.execute("INSERT INTO dayi(code,word) VALUES('a','日')")
    for number, (context, word) in enumerate(TWO_KEY_ROWS):
        a.execute("INSERT INTO ngram(context,word,userscore) VALUES(?,?,?)", context, word, 1 + number)
    # Each option gets a value that is different from its default. Thus the check sees a lost value.
    b.run("--mode", "dayi", "--get-all")
    defaults = {k: b"%s=1" % k.encode() in b.settings("dayi") for k in TWO_KEY_SETTINGS}
    for key in TWO_KEY_SETTINGS:
        done = a.run("--mode", "dayi", "--set", key, int(not defaults[key]))
        check(f"set {key}", done.returncode == 0, done)
    for number, mode in enumerate(MODES):
        done = a.run("--mode", mode, "--set", "FontSize", 20 + number, "--set", "MakePhrase", number % 2)
        check(f"set the {mode} settings", done.returncode == 0, done)
    ini = a.roaming / "DayiConfig.ini"
    text = ini.read_text(encoding="utf-16")
    lines = [l for l in text.splitlines() if not l.startswith("FontFaceName")]
    ini.write_bytes(("\r\n".join(lines + ["FontFaceName = No Such Font", "FutureSetting = 5", ""])).encode("utf-16"))
    (a.roaming / "Generic.cin").write_bytes(SMALL_TABLE.format("人").encode("utf-16"))
    (a.roaming / "Cangjie.cin").write_bytes(SMALL_TABLE.format("金").encode("utf-16"))
    (a.roaming / "CANGJIE-CUSTOM.txt").write_bytes("a 自訂\r\n".encode("utf-16"))
    (a.roaming / "CANGJIE-CUSTOM.cin").write_bytes(SMALL_TABLE.format("自訂").encode("utf-16"))
    a.execute("INSERT INTO ngram(context,word,userscore) VALUES('@#cj/a','曰',3)")
    (a.roaming / "DAYI-CUSTOM.txt").write_bytes("a 自訂\r\n".encode("utf-16"))
    (a.roaming / "Array-special.cin").write_bytes(SMALL_TABLE.format("木").encode("utf-16"))
    shutil.copy(ROOT / "installer/Array.cin", a.roaming)
    (a.roaming / "Array-Ext-B.cin").write_bytes(old_table.read_bytes() if old_table else first_table())
    (a.roaming / "TableTextServiceDaYi.txt").write_text("not a user file")
    (a.roaming / "Dayi-Big5.cin").write_text("not a user file")
    (a.roaming / "debug.log").write_text("not a user file")

    package = root / "我的 備份.limedb"
    before = a.files()
    code, report = a.json("--backup", package)
    check("backup", code == 0 and report["result"] == "ok", report)
    check("a backup changes no file of the profile", a.files() == before, "")
    expected = ["databases/dime.sqlite", "manifest.json", "preferences/windows/ArrayConfig.ini",
                "preferences/windows/CangjieConfig.ini",
                "preferences/windows/DayiConfig.ini", "preferences/windows/GenericConfig.ini",
                "preferences/windows/PhoneConfig.ini", "tables/Array-special.cin",
                "tables/CANGJIE-CUSTOM.cin", "tables/CANGJIE-CUSTOM.txt", "tables/Cangjie.cin",
                "tables/DAYI-CUSTOM.txt", "tables/Generic.cin"]
    with zipfile.ZipFile(package) as file:
        names, manifest = sorted(file.namelist()), file.read("manifest.json").decode()
        copy = root / "copy.db"
        copy.write_bytes(file.read("databases/dime.sqlite"))
    check("the package has only user data", names == expected, names)
    check("supplied tables are in the report", items(report, "table", "supplied") ==
          ["tables/Array-Ext-B.cin", "tables/Array.cin"], report)
    private = [str(root), "Users", os.environ.get("USERNAME", "?"), os.environ.get("COMPUTERNAME", "?"), "電腦"]
    check("the manifest has no path and no name", not any(p in manifest for p in private), manifest)
    db = sqlite3.connect(copy)
    rows = db.execute("SELECT count(*) FROM ngram").fetchone()[0], db.execute("SELECT count(*) FROM dayi").fetchone()[0]
    picked = db.execute("SELECT context,word,userscore FROM ngram WHERE context GLOB '@#cj/*' AND userscore>0").fetchall()
    db.close()
    check("the package has the selections of 倉頡", picked == [("@#cj/a", "曰", 3)], picked)
    check("the package has all rows", rows == tuple(len(a.database()[t]) for t in ("ngram", "dayi")), rows)
    # Android accepts a ZIP file with a name that ends in lime.db. The table import accepts one file.
    check("a released LIME version refuses the package",
          len(names) > 1 and not any(n.endswith("lime.db") for n in names), names)
    # The table import of LIME for iOS takes the first entry with one of these endings.
    check("no entry looks like a table of LIME", not any(n.lower().endswith((".db", ".limedb")) for n in names), names)

    # Computer B: different data, and one table that the package does not have.
    b.execute("INSERT INTO ngram(context,word,userscore) VALUES('','\ue003',3)")
    b.run("--mode", "dayi", "--set", "FontSize", 40)
    (b.roaming / "Phone.cin").write_bytes(SMALL_TABLE.format("水").encode("utf-16"))
    (b.roaming / "Generic.cin").write_bytes(SMALL_TABLE.format("火").encode("utf-16"))
    state, old = b.files(), b.content()

    # Refused files.
    def damage(content):
        content["tables/Generic.cin"] += b"x"

    def newer(content):
        content["manifest.json"] = re.sub(rb'"format":\s*\d+', b'"format":99', content["manifest.json"])

    def unsafe(content):
        content["../evil.txt"] = b"x"

    refused = root / "refused.limedb"
    for name, change, code, result in (("damaged", damage, 3, "damaged"), ("newer", newer, 3, "newer-version"),
                                       ("unsafe", unsafe, 3, "unsafe")):
        rewrite(package, refused, change)
        done = b.json("--restore", refused)
        check(f"a {name} package is refused", done[0] == code and done[1]["result"] == result, done)
    with zipfile.ZipFile(refused, "w") as file:
        file.write(copy, "dayi.db")
    done = b.json("--restore", refused)
    check("a table package of LIME is refused", done[0] == 3 and done[1]["result"] == "not-a-backup", done)
    refused.write_bytes(package.read_bytes()[:-1000])
    done = b.json("--restore", refused)
    check("a truncated package is refused", done[0] == 3, done)
    done = b.json("--restore", root / "missing.limedb")
    check("a missing file is an I/O error", done[0] == 2 and done[1]["result"] == "io-error", done)
    done = b.json("--backup", b.personal / "lime.db")
    check("the live database is not a target", done[0] == 1 and done[1]["result"] == "live-file", done)
    check("--restore needs a file", b.run("--restore").returncode == 1)
    check("one command only", b.run("--backup", refused, "--restore", refused).returncode == 1)
    check("a refused command changes no file", b.files() == state)

    # The restore.
    generation = b.generation()
    code, report = b.json("--restore", package)
    check("restore", code == 0 and report["result"] == "ok", report)
    check("the database is the same", b.content() == a.content(), difference(b.content(), a.content()))
    with sqlite3.connect(b.personal / "lime.db") as db:
        form = db.execute("SELECT value FROM metadata WHERE key='common_schema'").fetchall()
        tables = {r[0] for r in db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
    db.close()
    check("the restored database has the tables of the form 3", FORM_TABLES <= tables, FORM_TABLES - tables)
    check("the restored database has the form 3 of the common schema", form == [("3",)], form)
    learned = b.database()["ngram"]
    check("the learned rows of the two-key mode are the same", all(
        [r for r in learned if repr(c) in r and repr(w) in r and str(1 + n) in r]
        for n, (c, w) in enumerate(TWO_KEY_ROWS)), "")
    value = b.settings("dayi")
    check("the settings of the two-key mode are the same", all(
        f"{k}={int(not defaults[k])}".encode() in value for k in TWO_KEY_SETTINGS), value)
    check("the generation is new", b.generation() == generation + 1, b.generation())
    same = [n for n in expected if not n.startswith(("databases", "manifest"))]
    check("the settings and tables are the same", all(
        (a.roaming / pathlib.Path(n).name).read_bytes() == (b.roaming / pathlib.Path(n).name).read_bytes() for n in same))
    check("a table that is not in the package stays", items(report, "table", "kept") == ["tables/Phone.cin"]
          and (b.roaming / "Phone.cin").exists(), report)
    for number, mode in enumerate(MODES):
        value = b.settings(mode)
        check(f"the {mode} settings have the same effect", value == a.settings(mode)
              and f"FontSize={20 + number}".encode() in value, value)
    check("no temporary file stays", not [n for n in b.files() if "staging" in n or n.endswith((".tmp", ".old", ".dime-old", ".lock"))],
          b.files())

    # The safety backup brings back the earlier state.
    backups = [i["name"] for i in report["items"] if i["part"] == "safety-backup"]
    check("the report has the name of the safety backup", [str(p) for p in b.personal.glob("BeforeRestore*")] == backups
          and re.fullmatch(r"BeforeRestore-\d{8}-\d{6}\.limedb", pathlib.Path(backups[0]).name), backups)
    safety = pathlib.Path(backups[0])
    done = b.run("--restore", safety)
    check("the safety backup restores the earlier database", done.returncode == 0 and b.content() == old, difference(b.content(), old))
    check("the safety backup restores the earlier settings", b"FontSize=40" in b.settings("dayi"))
    check("the text output has one line for each part", b"database=done" in done.stdout and b"result=ok" in done.stdout, done)

    check("the undo keeps its input and makes one more safety backup",
          safety.exists() and len(list(b.personal.glob("BeforeRestore-*.limedb"))) == 2)

    # An open settings window.
    state = b.files()
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = ctypes.c_void_p
    window = kernel.CreateMutexW(None, False, TEST_INSTANCE)
    done = b.json("--restore", package)
    kernel.CloseHandle(ctypes.c_void_p(window))
    check("an open settings window stops the restore", done == (2, {"result": "settings-open", "items": []})
          and b.files() == state, done)

    # Another task holds the lock of the maintenance work. An update of the word database also holds the second file.
    kernel.CreateFileW.restype = ctypes.c_void_p
    names = ["maintenance.lock"]
    for wanted, text in ("busy", "稍後再試一次"), ("updating", "正在更新詞庫。請在一分鐘後再試一次"):
        held = [kernel.CreateFileW(str(b.personal / name), 0x40010000, 0, None, 4, 0x04000000, None) for name in names]
        with concurrent.futures.ThreadPoolExecutor() as pool:
            done = list(pool.map(lambda command: b.json(*command), [("--restore", package), ("--backup", root / "busy.limedb")]))
        for handle in held:
            kernel.CloseHandle(ctypes.c_void_p(handle))
        check(f"a restore and a backup report {wanted}", all(d[0] == 2 and d[1]["result"] == wanted for d in done)
              and text in done[0][1]["message"] and b.files() == state and not (root / "busy.limedb").exists(), done)
        names.append("database-update.lock")
    # A program that shares nothing stops the safety backup. The restore must stop, keep all data, and tell the user the cause.
    held = kernel.CreateFileW(str(b.personal / "lime.db"), 0xC0000000, 0, None, 3, 0, None)
    done = b.json("--restore", package)
    kernel.CloseHandle(ctypes.c_void_p(held))
    check("a restore without a safety backup stops, names the cause, and changes nothing",
          done[0] == 2 and [pathlib.Path(n) for n in items(done[1], "safety-backup", "failed")] == [b.personal]
          and "無法建立這份備份" in done[1]["message"] and b.files() == state, done)
    done = b.json("--backup", root / "busy.limedb")
    check("the backup is successful after the update", done[0] == 0, done)

    # A backup into a data folder.
    for target in (b.personal / "new.limedb", b.roaming / "new.limedb"):
        done = b.json("--backup", target)
        check(f"no backup into {target.parent.parent.name}", done[0] == 1 and done[1]["result"] == "live-file", done)

    # A backup of LIME with data of a later version. The text names each reason and each table.
    text = (ROOT / "src/DIMESettings/Backup.cpp").read_text(encoding="utf-8-sig")
    header = (ROOT / "src/rust/include/dbserver.h").read_text(encoding="utf-8")
    known = set(re.findall(r'\{ L"([a-z-]+)", +L"[^"]*", +L" 筆|\{ L"([a-z-]+)", +L"[^"]*", +L" 個', text))
    known = {name for pair in known for name in pair if name}
    warnings = header[header.index("//     other-table:"):header.index("//     only-in-lime-table:")]
    warnings = set(re.findall(r"^//     ([a-z, -]+?)(?:=<rows>)?:", warnings, re.M))
    warnings = {name for names in warnings for name in names.split(", ")}
    check("DIME has a text for each warning of the core", "unknown-column" in warnings and warnings <= known, warnings - known)
    later = root / "later.db"
    shutil.copy(seed, later)
    db = sqlite3.connect(later)
    db.executescript("""DELETE FROM ngram; DELETE FROM metadata; ALTER TABLE ngram ADD COLUMN place INTEGER;
        INSERT INTO ngram(context,word,userscore,customorder,place) VALUES('','測新詞',7,NULL,3),('@z','測移除',0,-2,NULL),('@z','測以後',0,-9,NULL);
        CREATE TABLE later_data(pword TEXT,cword TEXT); INSERT INTO later_data VALUES('你','們');""")
    db.close()
    with zipfile.ZipFile(refused, "w", zipfile.ZIP_DEFLATED) as new:
        new.write(later, "databases/lime.db")
    e = Computer(root, "電腦 E", exe)
    shutil.copy(seed, e.personal / "lime.db")
    code, report = e.json("--restore", refused)
    message = report.get("message", "")
    check("a restore of a later LIME is partial", code == 0 and report["result"] == "partial", report)
    for part in ("學習紀錄：1 筆資料含有這個版本不認得的欄位", "較新的版本標記了 1 個詞", "備份檔有 1 個資料表是這個版本不認得的，因此沒有還原"):
        check(f"the message has: {part}", part in message, message)
    with sqlite3.connect(e.personal / "lime.db") as db:
        rows = db.execute("SELECT context,word,userscore,customorder FROM ngram WHERE userscore<>0 OR customorder IS NOT NULL ORDER BY context,word").fetchall()
    db.close()
    check("only the known data is in the database", rows == [("", "測新詞", 7, None), ("@z", "測移除", 0, -2)], rows)

    # Only a table is unknown.
    db = sqlite3.connect(later)
    db.executescript("DELETE FROM ngram; INSERT INTO ngram(context,word,userscore) VALUES('','測新詞',8);")
    db.close()
    with zipfile.ZipFile(refused, "w", zipfile.ZIP_DEFLATED) as new:
        new.write(later, "databases/lime.db")
    code, report = e.json("--restore", refused)
    check("a restore without one table is partial", code == 0 and report["result"] == "partial"
          and "備份檔有 1 個資料表是這個版本不認得的，因此沒有還原" in report["message"] and "認得的欄位" not in report["message"], report)

    # A live database without a header.
    damaged = bytes(len((b.personal / "lime.db").read_bytes()))
    (b.personal / "lime.db").write_bytes(damaged)
    done = b.json("--backup", refused)
    check("a backup names the damaged database", done[0] == 2 and done[1]["result"] == "live-database", done)
    code, report = b.json("--restore", package)
    entry = report["items"][0]
    check("a restore repairs the damaged database", code == 0 and b.content() == a.content()
          and entry["detail"] == "damaged", (difference(b.content(), a.content()), report))
    with zipfile.ZipFile(entry["name"]) as file:
        check("the safety backup has the damaged bytes", file.read("databases/dime.sqlite") == damaged)

    # A backup of trial 2.0.804 has the old name of the database.
    def old_name(content):
        content["databases/dime.db"] = content.pop("databases/dime.sqlite")
        content["manifest.json"] = content["manifest.json"].replace(b"databases/dime.sqlite", b"databases/dime.db")

    rewrite(package, refused, old_name)
    d = Computer(root, "電腦 D", exe)
    code, report = d.json("--restore", refused)
    check("a restore accepts the old name of the database", code == 0 and d.content() == a.content(), difference(d.content(), a.content()))

    # A new computer without a database.
    c = Computer(root, "電腦 C", exe)
    code, report = c.json("--restore", package)
    check("restore on a computer without DIME data", code == 0 and c.content() == a.content(), difference(c.content(), a.content()))

    merge(root, exe, seed, a, package)
    generic_table(root, exe, seed)


def merge(root, exe, seed, a, package):
    """--merge keeps the data of this computer and adds the data of the package."""
    f = Computer(root, "電腦 F", exe)
    shutil.copy(seed, f.personal / "lime.db")
    f.execute("INSERT INTO ngram(context,word,userscore) VALUES('','\ue000\ue001',3)")
    f.execute("INSERT INTO ngram(context,word,userscore) VALUES('','\ue004',5)")
    f.run("--mode", "dayi", "--set", "FontSize", 33)
    own = SMALL_TABLE.format("火").encode("utf-16")
    (f.roaming / "Generic.cin").write_bytes(own)
    (f.roaming / "DAYI-CUSTOM.txt").write_bytes("b 這裡\r\n".encode("utf-16"))
    table = "SELECT code,word FROM cj ORDER BY _id"

    def rows(sql):
        db = sqlite3.connect(f.personal / "lime.db")
        found = db.execute(sql).fetchall()
        db.close()
        return found

    # Each failure leaves the data as it is.
    refused = root / "refused-merge.limedb"
    refused.write_bytes(package.read_bytes()[:-1000])
    state = f.files()
    done = f.json("--merge", refused)
    check("a truncated package is not merged", done[0] == 3 and f.files() == state, done)
    done = f.json("--merge", root / "missing.limedb")
    check("a merge names a missing file", done[0] == 2 and done[1]["result"] == "io-error" and f.files() == state, done)
    check("--merge needs a file", f.run("--merge").returncode == 1)
    check("--merge and --restore are two commands", f.run("--merge", package, "--restore", package).returncode == 1)
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = kernel.CreateFileW.restype = ctypes.c_void_p
    window = kernel.CreateMutexW(None, False, TEST_INSTANCE)
    done = f.json("--merge", package)
    kernel.CloseHandle(ctypes.c_void_p(window))
    check("an open settings window stops the merge", done == (2, {"result": "settings-open", "items": []}) and f.files() == state, done)
    held = kernel.CreateFileW(str(f.personal / "lime.db"), 0xC0000000, 0, None, 3, 0, None)
    done = f.json("--merge", package)
    kernel.CloseHandle(ctypes.c_void_p(held))
    check("a merge without a safety backup stops and changes nothing", done[0] == 2 and items(done[1], "safety-backup", "failed")
          and "才能合併，但無法建立這份備份" in done[1]["message"] and f.files() == state, done)

    order, generation, old = rows(table), f.generation(), f.content()
    code, report = f.json("--merge", package)
    check("merge", code == 0 and report["result"] in ("ok", "partial"), report)
    counts = dict(rows("SELECT word,userscore FROM ngram WHERE context='' AND userscore>0"))
    check("the larger count of both computers stays", counts == {"\ue000\ue001": 7, "\ue004": 5}, counts)
    learned = rows("SELECT context,word,userscore FROM ngram WHERE userscore>0")
    check("the learning of the package is there", all((c, w, 1 + n) in learned for n, (c, w) in enumerate(TWO_KEY_ROWS))
          and ("@#cj/a", "曰", 3) in learned, learned)
    check("no row of a table moves", rows(table) == order)
    check("the generation stays", f.generation() == generation, f.generation())
    check("the settings stay", b"FontSize=33" in f.settings("dayi"))
    check("an own table with other content stays, and the report names it",
          (f.roaming / "Generic.cin").read_bytes() == own and "tables/Generic.cin" in items(report, "table", "ignored"), report)
    text = (f.roaming / "DAYI-CUSTOM.txt").read_text(encoding="utf-16").split()
    check("自建詞庫 has the lines of both computers", text == ["b", "這裡", "a", "自訂"], text)
    backups = [pathlib.Path(i["name"]) for i in report["items"] if i["part"] == "safety-backup"]
    check("a merge writes a safety backup first", backups == list(f.personal.glob("BeforeRestore-*.limedb")) and len(backups) == 1, backups)
    check("the message names the safety backup of the merge", "合併前的資料已備份到" in report["message"], report)
    after = f.content()
    done = f.json("--merge", package)
    check("a second merge changes no data", done[0] == 0 and f.content() == after, difference(f.content(), after))
    done = f.json("--restore", backups[0])
    check("the safety backup brings back the data before the merge", done[0] == 0 and f.content() == old, difference(f.content(), old))


def generic_table(root, exe, seed):
    """自建 takes a table with rows in the word database. The command refuses each other name."""
    g = Computer(root, "電腦 G", exe)
    shutil.copy(seed, g.personal / "lime.db")

    def value(key):
        return g.run("--mode", "generic", "--get", key).stdout.decode("ascii", "replace").strip()

    g.run("--mode", "generic", "--set", "MaxCodes", 5)
    for name, reason in ("cj5", "no rows"), ("cj", "倉頡 is an input method of DIME"), ("nothing", "no table"):
        done = g.run("--mode", "generic", "--set", "GenericTable", name)
        check(f"GenericTable refuses {name}: {reason}", done.returncode == 1 and not value("GenericTable").endswith(name), done)
    g.execute("INSERT INTO cj5(code,word) VALUES('abcdefg','日')")
    done = g.run("--mode", "generic", "--set", "GenericTable", "cj5")
    check("GenericTable takes a table with rows", done.returncode == 0 and value("GenericTable").endswith("cj5"), done)
    check("MaxCodes goes up to the longest code", value("MaxCodes").endswith("7"), value("MaxCodes"))
    done = g.run("--mode", "dayi", "--set", "GenericTable", "cj5")
    check("only 自建 has GenericTable", done.returncode == 3, done)
    done = g.run("--mode", "generic", "--set", "GenericTable", "")
    check("an empty value selects Generic.cin", done.returncode == 0 and not value("GenericTable").endswith("cj5"), done)
    check("the change back keeps MaxCodes", value("MaxCodes").endswith("7"), value("MaxCodes"))


if __name__ == "__main__":
    main()
