# Purpose: check the emoji of DIME without a window: the data in lime.db, the search, the order, and the counts of the use.
# Use: python scripts/check_emoji_search.py [--database installer/lime.db] [--words 20000]
#   The script compiles lime-core of src/rust as a library in a temporary folder. It writes only there.
# The comparison is emoji.bin and txt/emoji_flag_cases.txt of lime-core. A separate calculation made the flag cases.
# The check of the font needs Windows with the font of the user, so the DIMETests `Emoji…` in the VM have that part.
import argparse
import contextlib
import ctypes
import os
import shutil
import sqlite3
import statistics
import subprocess
import sys
import tempfile
import time
from ctypes import POINTER, Structure, byref, c_char_p, c_int, c_int64, c_size_t, c_void_p, c_wchar_p
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lime_build_header import write_header

ROOT = Path(__file__).resolve().parent.parent
CORE = ROOT / 'src' / 'rust'
CANDIDATE, PANEL = 0, 1


class Text(Structure):
    _fields_ = [('data', c_wchar_p), ('size', c_size_t)]


class Utf8(Structure):
    _fields_ = [('data', c_void_p), ('size', c_size_t)]


class Result(Structure):
    _fields_ = [('code', c_int), ('sqlite', c_int)]


class Row(Structure):
    _fields_ = [('emoji', Utf8), ('name_en', Utf8), ('name_tw', Utf8), ('group', c_int), ('version', c_int)]


class Use(Structure):
    _fields_ = [('emoji', Utf8), ('last_used', c_int64)]


VISIT = ctypes.CFUNCTYPE(None, c_void_p, POINTER(Row), c_size_t)
SHOW = ctypes.CFUNCTYPE(c_int, c_void_p, POINTER(Row))
RECENT = ctypes.CFUNCTYPE(None, c_void_p, Utf8, c_int64)  # The text is UTF-16 here.


def wide(text):
    return Text(text, len(text.encode('utf-16-le')) // 2)


def view(data):
    return Utf8(ctypes.cast(c_char_p(data), c_void_p), len(data))


def read(text):
    return ctypes.string_at(text.data, text.size).decode()


class Core:
    def __init__(self, path):
        self.dll = ctypes.CDLL(str(path))
        for name, result, arguments in (
                ('lime_model_open', c_void_p, [Text, Text, c_int, c_int]), ('lime_model_close', None, [c_void_p]),
                ('lime_model_emoji_open', c_void_p, [c_void_p]), ('lime_model_emoji_use', c_int, [c_void_p, Text, c_int64]),
                ('lime_model_emoji_recent', c_int, [c_void_p, c_size_t, RECENT, c_void_p]),
                ('lime_emoji_open', Result, [c_char_p, c_size_t, POINTER(c_void_p)]), ('lime_emoji_close', Result, [c_void_p]),
                ('lime_emoji_filter', Result, [c_void_p, SHOW, c_void_p]),
                ('lime_emoji_set_used', Result, [c_void_p, POINTER(Use), c_size_t]),
                ('lime_emoji_search', Result, [c_void_p, c_int, Utf8, c_size_t, VISIT, c_void_p]),
                ('lime_emoji_group', Result, [c_void_p, c_int, VISIT, c_void_p])):
            function = getattr(self.dll, name)
            function.restype, function.argtypes = result, arguments

    @contextlib.contextmanager
    def model(self, path, read_only=True):
        model = self.dll.lime_model_open(wide(str(path)), wide(''), int(read_only), 0)
        try:
            yield model
        finally:
            self.dll.lime_model_close(model)

    def from_database(self, path):
        with self.model(path) as model:
            return self.dll.lime_model_emoji_open(model)

    def from_file(self, data):
        session = c_void_p()
        good(self.dll.lime_emoji_open(data, len(data), byref(session)))
        return session.value

    def collect(self, call):
        found = []
        visit = VISIT(lambda _, rows, count: found.extend(
            (read(r.emoji), read(r.name_en), read(r.name_tw), r.group, r.version) for r in rows[:count]))
        good(call(visit))
        return found

    def rows(self, session):
        return [self.collect(lambda visit: self.dll.lime_emoji_group(session, group, visit, None)) for group in range(9)]

    def search(self, session, mode, text, limit=8):
        data = text.encode()
        return [row[0] for row in self.collect(lambda visit: self.dll.lime_emoji_search(session, mode, view(data), limit, visit, None))]

    def set_used(self, session, uses):
        names = [emoji.encode() for emoji, _ in uses]
        rows = (Use * len(uses))(*(Use(view(name), used) for name, (_, used) in zip(names, uses)))
        good(self.dll.lime_emoji_set_used(session, rows, len(uses)))

    def recent(self, model):
        found = []
        visit = RECENT(lambda _, text, used: found.append((ctypes.wstring_at(text.data, text.size), used)))
        assert self.dll.lime_model_emoji_recent(model, 200, visit, None), 'the uses cannot be read'
        return found


def good(result):
    if result.code:
        raise SystemExit(f'lime-core: error {result.code}')


def show(name, message):
    print(f'{name}: {message}')


def check(core, database, words, folder):
    data = (CORE / 'src/emoji/emoji.bin').read_bytes()
    times = []
    for _ in range(10):
        start = time.perf_counter()
        session = core.from_database(database)
        times.append(time.perf_counter() - start)
        assert session, 'lime.db has no emoji'
        core.dll.lime_emoji_close(session)
    session, file = core.from_database(database), core.from_file(data)

    rows = core.rows(session)
    assert rows == core.rows(file), 'the rows are different'
    show('data', f'{sum(map(len, rows)):,} emoji in 9 groups, equal to emoji.bin; open {statistics.median(times) * 1000:.1f} ms (median)')

    found, times = 0, []
    uses = [('✈️', 50), ('❤️', 90), ('😂', 70)]
    for used in ([], uses):
        for one in (session, file):
            core.set_used(one, used)
        for word in words:
            for mode in (CANDIDATE, PANEL):
                start = time.perf_counter()
                result = core.search(session, mode, word)
                times.append(time.perf_counter() - start)
                assert result == core.search(file, mode, word), word
                found += bool(result)
    show('search', f'{len(times):,} searches, {found:,} with emoji, no difference; {statistics.median(times) * 1000:.3f} ms (median, with Python)')

    flags = {row[0] for row in rows[8] if row[1].startswith('flag: ')}
    lines = [line.split('\t') for line in (CORE / 'txt/emoji_flag_cases.txt').read_text('utf-8-sig').splitlines()]
    cases = [line for line in lines if len(line) == 5]
    for mode, text, used, hidden, wanted in cases:
        can_show = SHOW(lambda _, row: int(hidden != 'flags' or read(row.contents.emoji) not in flags))
        good(core.dll.lime_emoji_filter(session, can_show, None))
        picked = [] if used == '-' else used.split()
        core.set_used(session, [(emoji, len(picked) - place) for place, emoji in enumerate(picked)])
        result = core.search(session, PANEL if mode == 'panel' else CANDIDATE, text)
        assert result == ([] if wanted == '-' else wanted.split()), (mode, text, result, wanted)
    core.dll.lime_emoji_filter(session, SHOW(), None)
    show('order', f'{len(cases)} cases of the flags and of the last used emoji')

    # The emoji of the whole word come first, and the last used one is the first of its part.
    core.set_used(session, [])
    whole, part = core.search(session, PANEL, '飛機', 2000), core.search(session, PANEL, '飛', 2000)
    everything = core.search(session, CANDIDATE, '飛機', 2000)
    others = [emoji for emoji in part if emoji not in whole]
    assert whole and others and everything == whole + others, everything
    core.set_used(session, [(whole[-1], 5), (others[-1], 9)])
    after = core.search(session, CANDIDATE, '飛機', 2000)
    assert after == [whole[-1], *whole[:-1], others[-1], *others[:-1]], after
    show('order', f'飛機 {" ".join(everything[:8])}; after a use of {whole[-1]} and {others[-1]}: {" ".join(after[:8])}')

    copy = folder / 'personal.db'
    shutil.copyfile(database, copy)
    with core.model(copy, read_only=False) as model, core.model(copy) as other:
        for emoji, used in (('😂', 100), ('✈️', 200), ('😂', 300)):
            assert core.dll.lime_model_emoji_use(model, wide(emoji), used), emoji
        assert core.recent(other) == [('😂', 300), ('✈️', 200)], core.recent(other)
        assert not core.dll.lime_model_emoji_use(other, wide('😂'), 400), 'a read-only model must not write'
    with contextlib.closing(sqlite3.connect(copy)) as db:
        assert db.execute('SELECT value,use_count FROM emoji_user ORDER BY value').fetchall() == [('✈️', 1), ('😂', 2)]
        assert db.execute('PRAGMA integrity_check').fetchone() == ('ok',)
        assert db.execute('PRAGMA foreign_key_check').fetchall() == []
        db.execute('DELETE FROM emoji_data')
        db.commit()
    show('use', 'the counts are in emoji_user, another connection sees them, and the database is good')
    assert not core.from_database(copy), 'a database without rows has no emoji'
    with contextlib.closing(sqlite3.connect(copy)) as db:
        db.execute('DROP TABLE emoji_data')
    assert not core.from_database(copy) and not core.from_database(folder / 'missing.db')
    show('errors', 'no rows, no table, and no file give no emoji')
    for one in (session, file):
        core.dll.lime_emoji_close(one)


def size(database, folder):
    copy = folder / 'without.db'
    with contextlib.closing(sqlite3.connect(f'{database.resolve().as_uri()}?mode=ro', uri=True)) as db:
        with contextlib.closing(sqlite3.connect(copy)) as other:
            db.backup(other)
            other.execute('DELETE FROM emoji_data')
            other.execute("INSERT INTO emoji_fts(emoji_fts) VALUES('rebuild')")
            other.commit()
            other.execute('VACUUM')
    full, empty = database.stat().st_size, copy.stat().st_size
    show('size', f'{full:,} bytes, {empty:,} without the emoji, difference {full - empty:,}')


def main():
    parser = argparse.ArgumentParser(description='Check the emoji of DIME without a window.')
    parser.add_argument('--database', type=Path, default=ROOT / 'installer' / 'lime.db')
    parser.add_argument('--words', type=int, default=20000)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    with contextlib.closing(sqlite3.connect(f'{args.database.resolve().as_uri()}?mode=ro', uri=True)) as db:
        words = [word for word, in db.execute("SELECT word FROM ngram WHERE context='' ORDER BY basescore DESC LIMIT ?", (args.words,))]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as name:
        folder = Path(name)
        library = folder / 'lime_core.dll'
        write_header(CORE)
        subprocess.run(['rustc', '--edition', '2024', '--crate-name', 'lime_core', '--crate-type', 'cdylib', '-O', str(CORE / 'src/lib.rs'),
                        '-o', str(library)], check=True, env={**os.environ, 'CARGO_PKG_VERSION': '0'})
        core = Core(library)
        try:
            check(core, args.database, words, folder)
            size(args.database, folder)
        finally:
            handle = core.dll._handle
            del core
            ctypes.windll.kernel32.FreeLibrary(c_void_p(handle))
    print('all checks passed')


if __name__ == '__main__':
    main()
