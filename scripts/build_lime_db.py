# Purpose: make installer/lime.db, the database that the DIME installer supplies. It is the common database of DIME and
#   LIME: the language model, the related rows, the table cj, and the keyboard rows.
# Use: python scripts/build_lime_db.py --model <file> --keyboards <Database/lime.db of LIME> --cj <cj.tsv>
#        [--output installer/lime.db] [--tables <commit>] [--ngram-data <number>] [--previous <file>]
#        [--date YYYY-MM-DD] [--related-sha256 <value>] [--document <file>]
#   --model      A database of scripts/build_phrase_db.py, without learning
#   --cj         The file cj.tsv of scripts/pack_lime_tables.py in lime-core: the rows of the table cj with the base scores
#                from the language model. The script stops if its pairs are not the pairs of the commit in --tables.
#   --tables     The commit of lime-core with data/ and the scripts for cj and related. The default is TABLES below.
#   --ngram-data The version of the supplied model rows. The default is the number in the model, or 1. A release with
#                other rows needs a larger number than the last release. --previous checks this against the last seed.
#   --date       The date in the im rows. The default is the date of the commit in --tables.
#   --related-sha256  Stop if the related rows have a different SHA-256 value.
#   --document   Write the numbers and the SHA-256 values into this copy of docs/LIME_DB_SEED.md. Without --output, the
#                script changes docs/LIME_DB_SEED.md itself.
# Before the start: git submodule update --init, and git -C src/rust fetch origin. The submodule has the builder and the
# schema (scripts/build_common_seed.py). The script changes no input. The same inputs and the same SQLite version give
# the same file. docs/LIME_DB_SEED.md lists the content, the sources, and the licenses.
import argparse
import contextlib
import hashlib
import io
import re
import sqlite3
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CORE = ROOT / 'src' / 'rust'
# The data for cj and the scripts are on the branch jrywu/cangjie-tables of lime-core.
TABLES = '259a265'
CJ_SOURCE = '; basescore: DIME 智慧選字詞庫 (CC BY 4.0), https://creativecommons.org/licenses/by/4.0/'
# Only these tables can have rows. The Windows table dayi must never be in this file.
FILLED = {'android_metadata', 'cj', 'im', 'keyboard', 'metadata', 'ngram', 'related'}


def git(*arguments):
    return subprocess.run(['git', '-C', str(CORE), *arguments], check=True, capture_output=True).stdout


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def plain_model(source, target):
    """Copy the model and return its ngram_data. The seed builder accepts only the key model in metadata."""
    with contextlib.closing(sqlite3.connect(f'{source.resolve().as_uri()}?mode=ro', uri=True)) as model, \
            contextlib.closing(sqlite3.connect(target)) as copy:
        model.backup(copy)
        row = copy.execute("SELECT CAST(value AS INTEGER) FROM metadata WHERE key='ngram_data'").fetchone()
        copy.execute("DELETE FROM metadata WHERE key='ngram_data'")
        copy.commit()
        return row[0] if row else None


def take_values(folder, file):
    """Replace cj.tsv in the folder with the file, and give the im rows another version. DIME replaces the values in a
    personal database only if this version changes."""
    def rows(path):
        lines = path.read_text('utf-8-sig').splitlines()
        return lines[0], sorted((*fields[:4], fields[4]) for fields in (line.split('\t') for line in lines[1:]))

    if rows(folder / 'cj.tsv') != rows(file):
        raise SystemExit(f'{file.name} has other pairs than the table cj of the commit in --tables')
    (folder / 'cj.tsv').write_bytes(file.read_bytes())
    path = folder / 'im.tsv'
    text = path.read_bytes().decode('utf-8-sig')
    for title, addition in (('version', f'-{sha256(file)[:8]}'), ('source', CJ_SOURCE)):
        text, count = re.subn(rf'(?m)^(cj\t{title}\t[^\t\r\n]+)', lambda match: match[1] + addition, text)
        if count != 1:
            raise SystemExit(f'im.tsv has {count} rows for {title}')
    path.write_bytes(text.encode('utf-8'))


def run(script, *arguments):
    subprocess.run([sys.executable, str(script), *map(str, arguments)], check=True)


def check(path):
    with contextlib.closing(sqlite3.connect(f'{path.resolve().as_uri()}?mode=ro', uri=True)) as db:
        names = [name for name, in db.execute("SELECT name FROM sqlite_master WHERE type='table' AND sql NOT LIKE '%VIRTUAL%'")]
        names = [n for n in names if not n.startswith(('sqlite_', 'emoji_fts'))]
        counts = {n: db.execute(f'SELECT count(*) FROM [{n}]').fetchone()[0] for n in sorted(names)}
        codes = {code for code, in db.execute('SELECT DISTINCT code FROM im')}
    filled = {n for n, count in counts.items() if count}
    if not filled <= FILLED or codes - {'cj'}:
        raise SystemExit(f'The seed has other content: {sorted(filled - FILLED)}, im: {sorted(codes - {"cj"})}')
    return {n: counts[n] for n in sorted(filled)}


def update_document(path, counts, metadata, inputs):
    """Replace the numbers in docs/LIME_DB_SEED.md. Each line must exist one time."""
    text = path.read_bytes().decode('utf-8')
    changes = [(rf'(\| `{name}` \| )[\d,]+( \|)', f'{counts[name]:,}') for name in ('ngram', 'related', 'cj', 'im', 'keyboard')]
    changes.append((r'(\| `metadata`, `android_metadata` \| )\d+, \d+( \|)', f"{counts['metadata']}, {counts['android_metadata']}"))
    changes += [(rf'(\| `{name}` in `metadata` \| )\d+(, )', metadata[name]) for name in ('ngram_data', 'related_rows')]
    changes += [(rf'(\| {re.escape(name)} \| )[^|]+?( \|)', value) for name, value in inputs.items()]
    for pattern, value in changes:
        text, count = re.subn(pattern, lambda match: match[1] + value + match[2], text)
        if count != 1:
            raise SystemExit(f'{path.name}: {count} lines match {pattern}')
    path.write_bytes(text.encode('utf-8'))


def main():
    parser = argparse.ArgumentParser(description='Make installer/lime.db.')
    parser.add_argument('--model', type=Path, required=True)
    parser.add_argument('--keyboards', type=Path, required=True)
    parser.add_argument('--cj', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--document', type=Path)
    parser.add_argument('--tables', default=TABLES)
    parser.add_argument('--ngram-data', type=int)
    parser.add_argument('--previous', type=Path)
    parser.add_argument('--date')
    parser.add_argument('--related-sha256')
    args = parser.parse_args()
    document = args.document or (None if args.output else ROOT / 'docs' / 'LIME_DB_SEED.md')
    args.output = args.output or ROOT / 'installer' / 'lime.db'
    sys.stdout.reconfigure(encoding='utf-8', line_buffering=True)
    commit = git('rev-parse', f'{args.tables}^{{commit}}').decode().strip()
    date = args.date or git('show', '-s', '--format=%cs', commit).decode().strip()
    with tempfile.TemporaryDirectory(prefix='dime-seed-') as folder:
        folder = Path(folder)
        with tarfile.open(fileobj=io.BytesIO(git('archive', commit, 'data', 'scripts'))) as archive:
            archive.extractall(folder / 'core', filter='data')
        model = folder / 'model.db'
        number = plain_model(args.model, model)
        # The related rows depend on the content of the model only.
        run(folder / 'core/scripts/build_cangjie_tables.py', folder / 'cj')
        take_values(folder / 'cj', args.cj)
        run(folder / 'core/scripts/build_related_table.py', args.model.resolve(), folder / 'related')
        related = folder / 'related' / 'related.tsv'
        if args.related_sha256 and sha256(related) != args.related_sha256.lower():
            raise SystemExit(f'related.tsv has the SHA-256 value {sha256(related)}')
        previous = ['--previous', args.previous.resolve()] if args.previous else []
        run(CORE / 'scripts/build_common_seed.py', args.output.resolve(), '--model', model, '--keyboards',
            args.keyboards.resolve(), '--cangjie', folder / 'cj', '--related', related, '--date', date,
            '--ngram-data', args.ngram_data or number or 1, *previous)
        related = sha256(related)
        print(f'related.tsv: {related}')
    counts = check(args.output)
    print(f'model: {sha256(args.model)}\nkeyboards: {sha256(args.keyboards)}\ntables: {commit}\ndate: {date}')
    print(f'{args.output.name}: {sha256(args.output)}')
    print('\n'.join(f'  {name}: {count:,}' for name, count in counts.items()))
    if document:
        with contextlib.closing(sqlite3.connect(f'{args.output.resolve().as_uri()}?mode=ro', uri=True)) as db:
            metadata = dict(db.execute('SELECT key,value FROM metadata'))
        update_document(document, counts, metadata, {
            'Language model': f'`{args.model.name}`, SHA-256 `{sha256(args.model)}`',
            'Scripts and data for `cj` and `related`': f'lime-core `{commit[:7]}`',
            '`cj.tsv`': f'SHA-256 `{sha256(args.cj)}`',
            '`related.tsv`': f'SHA-256 `{related}`',
            '`lime.db` of LIME': f'SHA-256 `{sha256(args.keyboards)}`',
            'Result': f'SHA-256 `{sha256(args.output)}`'})
        print(f'updated: {document}')
    # The input tables of 行列 and 注音 come last, because `check` stops if a table without a known source has rows.
    run(ROOT / 'scripts/add_input_tables.py', '--database', args.output.resolve(), '--output', args.output.resolve(),
        *(['--document', document.resolve()] if document else []))


if __name__ == '__main__':
    main()
