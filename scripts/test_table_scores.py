# Purpose: check that new basescore values of array, array40, and phonetic change no list of DIME and lose no data of the user.
# Use: python -X utf8 scripts/test_table_scores.py --core <lime_core.dll of DIME> --before <lime.db of an earlier DIME> [<another one>]
#        [--seed installer/lime.db] [--lime-core <lime_core.dll of LIME 7>] [--lime-files <folder with the files for LIME>]
#   Build each DLL with `cargo build --release --features backup` in lime-core.
#   lists     The rows that DIME reads: complete codes, codes without tones, starts of codes, * and ?, and reverse lookup.
#   upgrade   A personal database from each --before gets the new values. The learning, the added phrases, and the counts stay.
#   lime      A backup of DIME goes into a database of LIME with lime_merge_files. The lists of LIME stay as they are.
# The script opens no window. It uses a temporary folder and does not read the profile of the user. The exit code is the number of failed checks.
import argparse
import collections
import contextlib
import ctypes
import random
import shutil
import sqlite3
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TABLES = ('array', 'array40', 'phonetic')
EXACT, TONELESS, CODES, PATTERN, WORD, BEGINNING = range(6)
SUPPLIED_ORDER, ENTERED = 0, 3
# The order of LIME for the typed code, and for the longer codes
LIME_ORDER = 'length(word)=1 AND (coalesce(score,0)>0 OR coalesce(basescore,0)>0) DESC,coalesce(score,0) DESC,coalesce(basescore,0) DESC,_id'
LONGER = 'coalesce(score,0) DESC,coalesce(basescore,0) DESC,_id'
LEARNING = 'SELECT context,word,userscore,customorder FROM ngram WHERE userscore<>0 OR customorder IS NOT NULL ORDER BY 1,2'
failures = 0


class Text(ctypes.Structure):
    """UTF-16 text of the C interface"""
    _fields_ = [('data', ctypes.c_void_p), ('size', ctypes.c_size_t)]

    @classmethod
    def of(cls, text):
        data = str(text).encode('utf-16-le')
        result = cls(None, len(data) // 2)
        result.keep = ctypes.create_string_buffer(data + b'\0\0')
        result.data = ctypes.addressof(result.keep)
        return result

    def __str__(self):
        return ctypes.string_at(self.data, self.size * 2).decode('utf-16-le') if self.size else ''


class Utf8(Text):
    @classmethod
    def of(cls, text):
        data = str(text).encode()
        result = cls(None, len(data))
        result.keep = ctypes.create_string_buffer(data)
        result.data = ctypes.addressof(result.keep)
        return result

    def __str__(self):
        return ctypes.string_at(self.data, self.size).decode() if self.size else ''


class Source(ctypes.Structure):
    _fields_ = [('name', Text), ('order', ctypes.c_int32), ('supplied', ctypes.c_int32)]


class Row(ctypes.Structure):
    _fields_ = [('table', ctypes.c_size_t), ('text', ctypes.c_size_t), ('id', ctypes.c_int32), ('place', ctypes.c_int32),
                ('score', ctypes.c_int32), ('base', ctypes.c_int32), ('code', Text), ('word', Text)]


class Profile(ctypes.Structure):
    _fields_ = [(name, Text) for name in ('database', 'legacy', 'seed', 'safety', 'installed', 'product', 'version')] + [
        ('files', ctypes.c_void_p), ('file_count', ctypes.c_size_t), ('supplied', ctypes.c_void_p), ('supplied_count', ctypes.c_size_t)]


class Result(ctypes.Structure):
    _fields_ = [('code', ctypes.c_int32), ('sqlite', ctypes.c_int32)]


VISIT = ctypes.CFUNCTYPE(ctypes.c_int32, ctypes.c_void_p, ctypes.POINTER(Row))
REPORT = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_int32, ctypes.c_int32, Text, Text)
LIME_REPORT = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_int32, ctypes.c_int32, Utf8, ctypes.c_uint64, ctypes.c_uint64,
                               ctypes.c_uint64, Utf8)


def check(name, good, detail=''):
    global failures
    failures += not good
    print(('PASS ' if good else 'FAIL ') + name + (f': {detail}' if detail != '' and not good else ''), flush=True)


def rows(path, sql):
    with contextlib.closing(sqlite3.connect(f'{Path(path).resolve().as_uri()}?mode=ro', uri=True)) as db:
        return db.execute(sql).fetchall()


def change(path, *statements):
    with contextlib.closing(sqlite3.connect(path)) as db, db:
        for sql in statements:
            db.execute(sql)


class Core:
    def __init__(self, path):
        self.dll = ctypes.CDLL(str(path))
        self.dll.lime_model_open.restype = ctypes.c_void_p
        self.dll.lime_model_open.argtypes = [Text, Text, ctypes.c_int32, ctypes.c_int32]
        self.dll.lime_model_close.argtypes = [ctypes.c_void_p]
        self.dll.lime_model_upgrade.argtypes = [Text, Text]
        self.dll.lime_model_table_rows.argtypes = [ctypes.c_void_p, ctypes.POINTER(Source), ctypes.c_size_t, ctypes.c_int32, Text, VISIT, ctypes.c_void_p]
        self.dll.lime_backup_create.argtypes = [ctypes.POINTER(Profile), Text, REPORT, ctypes.c_void_p]

    def upgrade(self, path, seed):
        return self.dll.lime_model_upgrade(Text.of(path), Text.of(seed))

    @contextlib.contextmanager
    def model(self, path, seed='', read_only=1, first_use=0):
        model = self.dll.lime_model_open(Text.of(path), Text.of(seed), read_only, first_use)
        if not model:
            raise SystemExit(f'cannot open {path}')
        try:
            yield model
        finally:
            self.dll.lime_model_close(model)

    def list(self, model, table, search, text, order=ENTERED):
        found = []
        visit = VISIT(lambda _, row: found.append((row[0].id, str(row[0].code), str(row[0].word), row[0].score)) or 1)
        name, value = Text.of(table), Text.of(text)  # The structure has only a pointer to the text of `name`.
        source = Source(name, order, 1)
        if self.dll.lime_model_table_rows(model, ctypes.byref(source), 1, search, value, visit, None) != 1:
            raise SystemExit(f'{table}: no list for {text!r}')
        return found

    def backup(self, database, seed, folder, output):
        notes = []
        report = REPORT(lambda _, part, status, name, detail: notes.append((part, status, str(name), str(detail))))
        texts = [Text.of(text) for text in (database, folder / 'none.db', seed, folder / 'safety', folder, 'DIME', '2.0')]
        code = self.dll.lime_backup_create(ctypes.byref(Profile(*texts, None, 0, None, 0)), Text.of(output), report, None)
        return code, notes


def inputs(path, table):
    """All codes of a table, and a part of the other inputs"""
    choose = random.Random(20261226)
    codes = [code for code, in rows(path, f'SELECT DISTINCT code FROM {table} ORDER BY 1')]
    words = [word for word, in rows(path, f'SELECT DISTINCT word FROM {table} ORDER BY 1')]
    starts = sorted({code[:size] for code in codes for size in range(1, len(code))})
    some = lambda values, amount: values if len(values) <= amount else sorted(choose.sample(values, amount))
    patterns = [f'{start}*' for start in some(starts, 150)] + [f'{code[:1]}?{code[2:]}' for code in some([c for c in codes if len(c) > 1], 150)]
    result = [(EXACT, code) for code in codes] + [(BEGINNING, start) for start in some(starts, 400)]
    result += [(kind, pattern) for kind in (PATTERN, CODES) for pattern in patterns] + [(WORD, word) for word in some(words, 400)]
    if table == 'phonetic':
        result += [(TONELESS, code) for code, in rows(path, 'SELECT DISTINCT code3r FROM phonetic ORDER BY 1') if code]
    return result


def test_lists(core, before, seed):
    with core.model(before) as old, core.model(seed) as new:
        for table in TABLES:
            tests = inputs(seed, table)
            wrong = [test for test in tests if core.list(old, table, *test) != core.list(new, table, *test)]
            check(f'lists: {table} of {before.name}: {len(tests):,} lists of DIME are the same', not wrong, wrong[:5])
            exact = [text for kind, text in tests if kind == EXACT]
            wrong = [code for code in exact if core.list(new, table, EXACT, code) != core.list(new, table, EXACT, code, SUPPLIED_ORDER)]
            check(f'lists: {table}: {len(exact):,} complete codes have the same order by basescore', not wrong, wrong[:5])


def with_learning(path):
    """The data of a user: counts, a correction, added and removed phrases, a word of the user, counts in cj, and an own table"""
    word = "SELECT word FROM ngram WHERE context='' AND length(word)=2 ORDER BY basescore DESC LIMIT 40"
    change(path, f'UPDATE ngram SET userscore=userscore+3 WHERE context=\'\' AND word IN ({word})',
           "INSERT INTO ngram(context,word,basescore,userscore,customorder) VALUES('','測試詞組',NULL,2,NULL),('@#a/aj #a/b','測試',NULL,1,-1),('今天','測試',NULL,4,NULL)",
           "UPDATE cj SET score=7 WHERE code='a' AND word='曰'",
           "INSERT INTO custom(code,word,score,basescore) VALUES('zz','自己的詞',3,0)",
           "INSERT INTO im(code,title,desc) VALUES('custom','version','mine')")


def test_upgrade(core, before, seed, folder):
    name = before.name
    # A backup cannot go into the folder of the profile.
    live = folder / f'profile-{before.stem}' / 'lime.db'
    live.parent.mkdir()
    shutil.copyfile(before, live)
    with_learning(live)
    kept = {sql: rows(live, sql) for sql in (LEARNING, "SELECT code,word,score FROM cj WHERE score<>0 ORDER BY 1,2", 'SELECT * FROM custom')}
    result = [core.upgrade(live, seed)]
    while result[-1] == 2 and len(result) < 9:
        result.append(core.upgrade(live, seed))
    check(f'upgrade: {name}: the first call has work, and the last one has nothing to do', len(result) > 1 and result[-1] == 1, result)
    for table in TABLES:
        sql = f'SELECT _id,code,code3r,word,score,basescore FROM {table} ORDER BY _id'
        check(f'upgrade: {name}: {table} has the rows and the values of the seed', rows(live, sql) == rows(seed, sql))
        sql = f"SELECT title,desc FROM im WHERE code='{table}' ORDER BY 1"
        check(f'upgrade: {name}: {table} has the version of the seed', rows(live, sql) == rows(seed, sql))
    # The upgrade copies the count of 倉頡 into `ngram`. The column `score` keeps it.
    kept[LEARNING] = sorted(kept[LEARNING] + [('@#cj/a', '曰', 7, None)], key=lambda row: (row[0].encode(), row[1].encode()))
    for sql, wanted in kept.items():
        check(f'upgrade: {name}: the data of the user stays ({len(wanted)} rows)', wanted and rows(live, sql) == wanted, (wanted[:3], rows(live, sql)[:3]))
    check(f'upgrade: {name}: no damage', rows(live, 'PRAGMA integrity_check') == [('ok',)])
    return live


def lime_lists(path, table):
    """The lists of LIME: the typed code, and the longer codes for each start"""
    exact, longer = collections.defaultdict(list), collections.defaultdict(list)
    for code, word in rows(path, f'SELECT code,word FROM {table} ORDER BY {LIME_ORDER}'):
        exact[code].append(word)
    for code, word in rows(path, f'SELECT code,word FROM {table} ORDER BY {LONGER}'):
        for size in range(1, len(code)):
            longer[code[:size]].append((code, word))
    return exact, longer


def supplied_lime(files, folder, table):
    """The database with the rows of the common table for LIME"""
    path = folder / f'files-{table}.db'
    path.unlink(missing_ok=True)
    lines = [line.split('\t') for line in (files / f'{table}-common-table.tsv').read_text('utf-8').split('\n')[:-1]]
    with contextlib.closing(sqlite3.connect(path)) as db, db:
        db.execute(f'CREATE TABLE {table}(_id INTEGER PRIMARY KEY,code TEXT,word TEXT,score INTEGER,basescore INTEGER)')
        db.executemany(f'INSERT INTO {table}(code,word,score,basescore) VALUES(?,?,0,?)', ((c, w, int(b)) for c, w, b in lines))
    return path


def compare_lime(name, path, files, folder):
    for table in ('array', 'phonetic', 'phonetic.limedb'):
        if table.endswith('.limedb'):
            other = folder / 'package.db'
            with zipfile.ZipFile(files / table) as archive:
                other.write_bytes(archive.read(archive.namelist()[0]))
        else:
            other = supplied_lime(files, folder, table)
        (exact, longer), (exact2, longer2) = (lime_lists(file, table.split('.')[0]) for file in (path, other))
        wrong = [code for code in exact.keys() | exact2.keys() if exact.get(code) != exact2.get(code)]
        check(f'{name}: {table}: {len(exact2):,} complete codes are as in the file for LIME', not wrong, (len(wrong), sorted(wrong)[:5]))
        wrong = [code for code in longer.keys() | longer2.keys() if longer.get(code) != longer2.get(code)]
        places = [next((i for i, (a, b) in enumerate(zip(longer[c], longer2[c]), 1) if a != b), 0) for c in wrong]
        if table.endswith('.limedb'):
            # The package keeps the present values of LIME for characters that the model does not have.
            print(f'INFO {name}: {table}: {len(wrong)} of {len(longer2):,} incomplete codes have another order, {sum(place == 1 for place in places)} another first word')
            continue
        check(f'{name}: {table}: {len(longer2):,} incomplete codes are as in the file for LIME', not wrong,
              (len(wrong), sorted(wrong)[:5], 'another first word', sum(place == 1 for place in places)))


def test_lime(core, lime, live, seed, files, folder):
    name = live.parent.name
    package = folder / f'{name}.limedb'
    code, notes = core.backup(live, seed, live.parent, package)
    check(f'lime: {name}: the backup of DIME is ready', code == 0, notes)
    with zipfile.ZipFile(package) as archive:
        inside = folder / 'inside.db'
        inside.write_bytes(archive.read('databases/dime.sqlite'))
    print('INFO tables with rows in the backup:', [table for table, in rows(inside, "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE '%fts%' AND sql NOT LIKE '%VIRTUAL%'")
                                               if rows(inside, f'SELECT 1 FROM [{table}] LIMIT 1')])
    phone = folder / 'phone.db'
    shutil.copyfile(seed, phone)
    states = {table: rows(phone, f'SELECT * FROM {table} ORDER BY _id') for table in (*TABLES, 'cj')}
    lines = []
    report = LIME_REPORT(lambda _, part, status, name, added, changed, skipped, detail: lines.append((part, status, str(name), added, changed, skipped, str(detail))))
    for function in ('lime_learning_update', 'lime_merge_files'):
        call = getattr(lime, function)
        call.restype = Result
        paths = [Utf8.of(phone)] + ([Utf8.of(package), Utf8.of(folder)] if function == 'lime_merge_files' else [])
        call.argtypes = [Utf8] * len(paths) + [ctypes.c_void_p, LIME_REPORT, ctypes.c_void_p]
        result = call(*paths, None, report, None)
        check(f'lime: {name}: {function} is successful', result.code == 0, (result.code, result.sqlite, lines))
    print('INFO', name, lines)
    for table, state in states.items():
        if table != 'cj':
            check(f'lime: {name}: {table} of LIME stays the same', rows(phone, f'SELECT * FROM {table} ORDER BY _id') == state)
    check(f'lime: {name}: the learning of DIME arrives', rows(phone, "SELECT userscore FROM ngram WHERE context='' AND word='測試詞組'") == [(2,)])
    compare_lime(f'lime: {name}: after the restore', phone, files, folder)


def main():
    parser = argparse.ArgumentParser(description='Check the basescore values of 行列 and 注音.')
    parser.add_argument('--core', type=Path, required=True)
    parser.add_argument('--before', type=Path, nargs='+', required=True)
    parser.add_argument('--seed', type=Path, default=ROOT / 'installer/lime.db')
    parser.add_argument('--lime-core', type=Path)
    parser.add_argument('--lime-files', type=Path)
    args = parser.parse_args()
    core = Core(args.core.resolve())
    lime = ctypes.CDLL(str(args.lime_core.resolve())) if args.lime_core else None
    with tempfile.TemporaryDirectory(prefix='dime_scores_') as name:
        folder = Path(name)
        first = folder / 'first.db'
        with core.model(first, args.seed.resolve(), 0, 1):
            pass
        for table in TABLES:
            sql = f'SELECT * FROM {table} ORDER BY _id'
            check(f'upgrade: a profile without a database gets {table} of the seed', rows(first, sql) == rows(args.seed, sql))
        if args.lime_files:
            compare_lime('common database', args.seed, args.lime_files, folder)
        for before in args.before:
            test_lists(core, before.resolve(), args.seed.resolve())
            live = test_upgrade(core, before.resolve(), args.seed.resolve(), folder)
            if lime and args.lime_files:
                test_lime(core, lime, live, args.seed.resolve(), args.lime_files, folder)
    print(f'Failures {failures}')
    raise SystemExit(min(failures, 100))


if __name__ == '__main__':
    main()
