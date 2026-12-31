# Purpose: add the input tables of 行列 and 注音 and the emoji to a common database, and compare each row with its source file.
# Use: python scripts/add_input_tables.py [--database installer/lime.db] [--output <file>] [--cin installer]
#        [--check] [--document <file>]
#   --database   The common database. scripts/build_lime_db.py makes it. The script replaces input tables that it has.
#   --output     The new file. The default replaces --database.
#   --cin        The folder with the .cin files. DIME reads the same files if it cannot read lime.db.
#   --check      Change nothing. Compare the tables with the source files, and stop if a row is different.
#   --document   The copy of docs/LIME_DB_SEED.md that gets the numbers. The default is that file, without --output.
# The definitions of the tables are in src/rust/src/common/schema.sql and desktop.sql. The same input and the same
# SQLite version give the same file. The version of a table in `im` has a hash of its rows, so DIME replaces the rows in a
# personal database only if they changed. docs/TABLES_IN_LIME_DB.md explains the tables.
# The basescore of `array`, `array40`, and `phonetic` comes from the language model in --database, with the rule of
# `cj`. The rule is in src/rust/scripts/lime_values.py. The order of the file wins, so the basescore never rises inside a code.
# A change of installer/lime.db also writes Tables/array-common-table.tsv and Tables/phonetic-common-table.tsv for LIME.
# The emoji come from src/rust/txt/emoji_rows.txt. DIME reads them only from the installed file, see docs/EMOJI_CANDIDATES.md.
import argparse
import collections
import contextlib
import hashlib
import os
import re
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCHEMA = ROOT / 'src' / 'rust' / 'src' / 'common'
EMOJI = ROOT / 'src' / 'rust' / 'txt' / 'emoji_rows.txt'
sys.path.append(str(ROOT / 'src' / 'rust' / 'scripts'))
sys.dont_write_bytecode = True  # The folder belongs to lime-core.
import lime_values
# lime-core has the same list in src/emoji/rows.rs.
GROUPS = ('Smileys & Emotion', 'People & Body', 'Animals & Nature', 'Food & Drink', 'Travel & Places', 'Activities', 'Objects',
          'Symbols', 'Flags')
ARRAY30, ARRAY40 = 'https://github.com/gontera/array30', 'https://github.com/gontera/array40'
# The table, the file, the start of the version, the name, and the source
TABLES = [
    ('array', 'Array.cin', 'lime-core-array-', '行列30', ARRAY30),
    ('array40', 'Array40.cin', 'lime-core-array-', '行列40', ARRAY40),
    ('phonetic', 'bpmf-ext.cin', 'lime-core-phonetic-', '注音', 'DIME'),
    ('array_ext_b', 'Array-Ext-B.cin', 'lime-core-array-', '行列30 Unicode Ext. B', ARRAY30),
    ('array_ext_cd', 'Array-Ext-CD.cin', 'lime-core-array-', '行列30 Unicode Ext. C, D', ARRAY30),
    ('array_ext_ej', 'Array-Ext-EF.cin', 'lime-core-array-', '行列30 Unicode Ext. E-J', ARRAY30),
    ('array_shortcode', 'Array-shortcode.cin', 'lime-core-array-', '行列30 簡碼', ARRAY30),
    ('array_special', 'Array-special.cin', 'lime-core-array-', '行列30 特別碼', ARRAY30),
    # The license permits this table only for a 行列 input method.
    ('array_phrase', 'Array-Phrase.cin', 'lime-core-array-', '行列30 詞庫', ARRAY30),
    ('phonetic_symbol', 'bpmf-punctuations.cin', 'lime-core-phonetic-symbol-', '注音標點', 'DIME'),
]
# These have the columns of a LIME table. The others have a position.
LIME = {'array', 'array40', 'phonetic'}
# LIME gets the rows of these two tables as files.
FOR_LIME = ('array', 'phonetic')
TONES = str.maketrans('', '', '3467 ')
FIELD = re.compile(r'"((?:\\.|[^"\\])*)"|(\S+)')


def fields(line):
    """The fields of a line. A field can have quotation marks, and \\" is a quotation mark inside them."""
    return [re.sub(r'\\(["\\])', r'\1', quoted) if quoted or not plain else plain for quoted, plain in FIELD.findall(line)]


def read(path):
    """The rows, the control values, and the key names of a .cin file."""
    data = path.read_bytes()
    text = data.decode('utf-16' if data[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8-sig')
    rows, values, names, section = [], {}, [], None
    for number, line in enumerate(text.splitlines(), 1):
        if not line.strip() or section is None and line.startswith('#'):
            continue
        found = fields(line)
        if re.fullmatch(r'%(chardef|keyname)\s+(begin|end)', line.strip()):
            section = found[0] if found[1] == 'begin' else None
        elif line.startswith('%') and section is None:
            values[found[0][1:]] = found[1] if len(found) > 1 else ''
        elif section is None or len(found) != 2 or not all(found):
            raise ValueError(f'{path.name}, line {number}: {line!r}')
        else:
            (rows if section == '%chardef' else names).append(tuple(found))
    if not rows or any(code != code.lower() for code, _ in rows):
        raise ValueError(f'{path.name}: no rows, or a code with an uppercase letter')
    return rows, values, names


def places(rows):
    count = collections.Counter()
    for code, word in rows:
        count[code] += 1
        yield code, count[code], word


def grouped(rows):
    codes = collections.defaultdict(list)
    for code, word in rows:
        codes[code].append(word)
    return codes


def is_private(word):
    return any(0xE000 <= ord(c) <= 0xF8FF or ord(c) >= 0xF0000 for c in word)


def scores(db, table, rows):
    """The basescore of each row. In `phonetic`, a character has another amount for each reading. A character without an amount in the
    model gets 0. If a later row of a code has a higher value than a row before it, these rows get a common value."""
    words = dict(db.execute("SELECT word,basescore FROM ngram WHERE context='' AND basescore IS NOT NULL"))
    amounts = lime_values.character_amounts(words)
    highest = amounts[lime_values.MOST_COMMON]
    if table == 'phonetic':
        readings = lime_values.model_readings(db.execute("SELECT context,word FROM ngram WHERE context LIKE '@%'"))
        found = lime_values.reading_amounts(words, readings, rows)
    else:
        found = {(code, word): amounts.get(word, 0) for code, word in rows}
    codes = collections.defaultdict(list)
    for number, (code, word) in enumerate(rows):
        codes[code].append((number, None if is_private(word) else lime_values.whole_number(found[code, word], highest, 0)))
    result = [0] * len(rows)
    for group in codes.values():
        for (number, _), value in zip(group, lime_values.with_private([value for _, value in group])):
            result[number] = value
    return result


def emoji_rows():
    """The rows of emoji_data. lime-core makes its search words from the names and the tags."""
    lines = [line.split('\t') for line in EMOJI.read_text('utf-8-sig').splitlines() if not line.startswith('# ')]
    return [(emoji, ' '.join(f'{ord(c):X}' for c in emoji), GROUPS[int(group)], '', order, name_en, name_tw, tags_en, tags_tw,
             int(version) / 10)
            for order, (emoji, group, version, name_en, name_tw, tags_en, tags_tw) in enumerate(lines, 1)]


def add_emoji(db):
    db.execute('DELETE FROM emoji_data')
    db.executemany('INSERT INTO emoji_data VALUES(?,?,?,?,?,?,?,?,?,?)', emoji_rows())
    # The index belongs to the rows, and `PRAGMA integrity_check` compares them.
    db.execute("INSERT INTO emoji_fts(emoji_fts) VALUES('rebuild')")


def add(db, folder):
    statements = [s for name in ('schema.sql', 'desktop.sql')
                  for s in (SCHEMA / name).read_text('utf-8-sig').split(';') if 'EXISTS' in s and ' VIRTUAL ' not in s]
    db.execute('BEGIN')
    for table, *_ in TABLES:
        db.execute(f'DROP TABLE IF EXISTS [{table}]')
        db.execute('DELETE FROM im WHERE code=?', (table,))
    # A second run must give the same numbers.
    db.execute("UPDATE sqlite_sequence SET seq=(SELECT max(_id) FROM im) WHERE name='im'")
    for sql in statements:
        if ' INDEX ' not in sql:
            db.execute(sql)
    for table, file, start, name, source in TABLES:
        rows, values, names = read(folder / file)
        if table in LIME:
            # The search for one code takes the largest basescore first, and then the first row. This is the order of the file.
            values_of_rows = scores(db, table, rows)
            db.executemany(f'INSERT INTO [{table}](code,code3r,word,score,basescore) VALUES(?,?,?,0,?)',
                           ((code, code.translate(TONES) if table == 'phonetic' else None, word, value)
                            for (code, word), value in zip(rows, values_of_rows)))
        else:
            db.executemany(f'INSERT INTO [{table}](code,position,word) VALUES(?,?,?)', places(rows))
        # New scores need a new version. The other tables keep the version that they had before the scores.
        scored = [(*row, str(value)) for row, value in zip(rows, values_of_rows)] if table in LIME else rows
        content = '\n'.join('\t'.join(row) for row in [*scored, *names, *sorted(values.items())])
        info = {'name': name, 'version': start + hashlib.sha256(content.encode()).hexdigest()[:16], 'source': source,
                'amount': str(len(rows))}
        info.update((title, values[title]) for title in ('selkey', 'endkey') if title in values)
        if names:
            info['imkeys'] = ''.join(key for key, _ in names)
            info['imkeynames'] = '|'.join(value for _, value in names)
        db.executemany('INSERT INTO im(code,title,desc) VALUES(?,?,?)', ((table, *row) for row in info.items()))
    for sql in statements:
        if ' INDEX ' in sql:
            db.execute(sql)
    add_emoji(db)
    db.execute('COMMIT')


def check(db, folder):
    """Compare each code of each file with the order of the search. Return the number of rows."""
    counts = {}
    for table, file, *_ in TABLES:
        rows, _, _ = read(folder / file)
        order = 'basescore DESC,_id' if table in LIME else 'position'
        wanted = grouped(rows)
        found = grouped(db.execute(f'SELECT code,word FROM [{table}] ORDER BY code,{order}'))
        wrong = [code for code in wanted.keys() | found.keys() if wanted.get(code) != found.get(code)]
        if wrong:
            raise SystemExit(f'{table}: {len(wrong)} codes are different from {file}, for example {sorted(wrong)[:5]}')
        if [*db.execute(f'SELECT code,word FROM [{table}] ORDER BY _id')] != rows:
            raise SystemExit(f'{table}: the rows have another order than {file}')
        if table in LIME and [value for value, in db.execute(f'SELECT basescore FROM [{table}] ORDER BY _id')] != scores(db, table, rows):
            raise SystemExit(f'{table}: a basescore is different from the language model')
        counts[table] = len(rows)
        print(f'  {table}: {len(rows):,} rows, {len(wanted):,} codes, equal to {file}')
    emoji = emoji_rows()
    if [*db.execute('SELECT * FROM emoji_data ORDER BY sort_order')] != emoji:
        raise SystemExit(f'emoji_data: the rows are different from {EMOJI.name}')
    counts['emoji_data'] = len(emoji)
    print(f'  emoji_data: {len(emoji):,} rows, equal to {EMOJI.name}')
    if db.execute('PRAGMA integrity_check').fetchone()[0] != 'ok':
        raise SystemExit('the check of the database failed')
    return counts


def update_document(path, counts, amount, digest):
    """Replace the numbers in docs/LIME_DB_SEED.md. Each line must exist one time."""
    text = path.read_bytes().decode('utf-8')
    changes = [(rf'(\| `{name}` \| )[\d,]+( \|)', f'{count:,}') for name, count in [*counts.items(), ('im', amount)]]
    changes.append((r'(\| Result \| )[^|]+?( \|)', f'SHA-256 `{digest}`'))
    for pattern, value in changes:
        text, count = re.subn(pattern, lambda match: match[1] + value + match[2], text)
        if count != 1:
            raise SystemExit(f'{path.name}: {count} lines match {pattern}')
    path.write_bytes(text.encode('utf-8'))


def write_rows(db, folder):
    """The rows for LIME: code, word, and basescore in the order of _id, without a byte order mark."""
    for table in FOR_LIME:
        content = ''.join('\t'.join(map(str, row)) + '\n' for row in db.execute(f'SELECT code,word,basescore FROM [{table}] ORDER BY _id')).encode()
        path = folder / f'{table}-common-table.tsv'
        path.write_bytes(content)
        print(f'{path.name}: SHA-256 {hashlib.sha256(content).hexdigest()}')


def main():
    parser = argparse.ArgumentParser(description='Add the input tables of 行列 and 注音 and the emoji to a common database.')
    parser.add_argument('--database', type=Path, default=ROOT / 'installer' / 'lime.db')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--cin', type=Path, default=ROOT / 'installer')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--document', type=Path)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    source = f'{args.database.resolve().as_uri()}?mode=ro'
    if args.check:
        with contextlib.closing(sqlite3.connect(source, uri=True)) as db:
            check(db, args.cin)
        return
    document = args.document or (None if args.output else ROOT / 'docs' / 'LIME_DB_SEED.md')
    output = args.output or args.database
    new = output.with_name(output.name + '.tmp')
    new.unlink(missing_ok=True)
    try:
        with contextlib.closing(sqlite3.connect('file::memory:', uri=True)) as db:
            with contextlib.closing(sqlite3.connect(source, uri=True)) as old:
                if old.execute('PRAGMA user_version').fetchone()[0] != 105:
                    raise SystemExit(f'{args.database.name} is not a common database')
                old.backup(db)
            db.isolation_level = None
            add(db, args.cin)
            # The file has the number of changes of the tables. It must not depend on earlier runs.
            db.execute('PRAGMA schema_version=1')
            db.execute('VACUUM INTO ?', (str(new),))
        with contextlib.closing(sqlite3.connect(f'{new.resolve().as_uri()}?mode=ro', uri=True)) as db:
            counts = check(db, args.cin)
            amount = db.execute('SELECT count(*) FROM im').fetchone()[0]
            if not args.output:
                write_rows(db, ROOT / 'Tables')
        os.replace(new, output)
    finally:
        new.unlink(missing_ok=True)
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    print(f'{output.name}: {output.stat().st_size:,} bytes, SHA-256 {digest}')
    if document:
        update_document(document, counts, amount, digest)
        print(f'updated: {document}')


if __name__ == '__main__':
    main()
