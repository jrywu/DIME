# Purpose: select the additional codes of the table cj (倉頡三代) from a list of LIME, and write them into
#   Tables/cangjie-more-codes.tsv. scripts/build_lime_db.py puts these rows behind all other rows of cj.
# Use: python scripts/select_cangjie_codes.py --pairs <file> --libcangjie <table.txt> --unihan <Unihan.zip>
#        [--seed installer/lime.db] [--output <file>] [--report <file>]
#   --pairs      The list of LIME: groups with a line "== <group> (<number>)", and then "<code> <word>" with tabs between
#   --libcangjie data/table.txt of libcangjie 1.4.0
#   --unihan     https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip
#   --seed       A lime.db without the additional codes. The script stops if it already has one of them.
#   --report     Also write each pair that is not selected, with the reason
# The script reads Cangjie3-Plus and Cangjie5 from the commit TABLES of lime-core (scripts/build_lime_db.py).
# It takes a pair only if a source with a free license has it. docs/CANGJIE_COMMON_TABLE.md explains the sources and rules.
import argparse
import contextlib
import hashlib
import io
import re
import sqlite3
import sys
import zipfile
from pathlib import Path

from build_lime_db import MORE_COLUMNS, MORE_CODES, ROOT, TABLES, git

SHA256 = {
    'libcangjie': 'a8921c7ece9e1445b4f19aa514b0b0c7545a8d53201d17ad4ab6e1e416f133f7',
    'unihan': '4c93ea9c1f636451729a840978f1667a53886af37ba854fdcce109721c63d43e',
}
NO_LICENSE = 'no source with a clear free license'
PUNCTUATION = 'the code is a punctuation key'
PREVIEW = 'another first candidate in the live list of an incomplete code'
SENTENCE = '智慧選字 can select it in place of a present candidate'


def checked(path, name):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256[name]:
        raise SystemExit(f'{path} does not have the expected SHA-256 value')
    return data


def read_pairs(text):
    """The groups of the list. The full-width space U+3000 is also a word, so do not strip the text."""
    groups = {}
    for match in re.finditer(r'^== (.+) \((\d+)\)\n(.*)$', text, re.M):
        pairs = []
        for field in match[3].split('\t'):
            code, word = field.split(' ', 1)
            pairs.append((code, word))
        if len(pairs) != int(match[2]) or len(set(pairs)) != len(pairs):
            raise SystemExit(f'{match[1]}: {len(pairs)} pairs, but the list says {match[2]}')
        groups[match[1]] = pairs
    return groups


def cangjie3_plus(text):
    return [(m[1], m[2]) for m in re.finditer(r'^([a-z]{1,5}) +(.)$', text.split('[DATA]\n', 1)[1], re.M)]


def cangjie5(text):
    return [(m[2], m[1]) for m in re.finditer(r'^(.)\t([a-z]{1,5})(?:\t.*)?$', text, re.M)]


def libcangjie(text, column):
    """Column 12 has the codes of version 3, and column 13 has the codes of version 5."""
    rows = [line.split(' ') for line in text.splitlines() if line and not line.startswith('#')]
    return [(code, row[0]) for row in rows if len(row) >= 14 for code in row[column - 1].split(',') if code != 'NA']


def unihan(text):
    return [(code.lower(), chr(int(m[1], 16))) for m in re.finditer(r'^U\+([0-9A-F]+)\tkCangjie\t(.+)$', text, re.M)
            for code in m[2].split()]


def in_big5(word):
    """The characters that DIME can show with the setting for Big5."""
    try:
        return bool(word.encode('cp950'))
    except UnicodeEncodeError:
        return False


def first_candidates(rows):
    """The first candidate for each start of a code, in the order of the live list: code, basescore, place."""
    first = {}
    for code, word, _ in sorted(rows, key=lambda row: (row[0], -row[2])):
        for size in range(1, len(code) + 1):
            first.setdefault(code[:size], (code, word))
    return first


def changes_preview(code, word, lists):
    """Tell if the live list for a start of this code gets another first word. The live list has the order of the codes, so
    a new code can come before the present ones. A digit key types a word of this list."""
    for keep, first in lists:
        if not keep(word):
            continue
        for size in range(1, len(code) + 1):
            present = first.get(code[:size])
            if present and present[1] != word and code < present[0]:
                return True
    return False


def order(pair):
    code, word = pair
    compatibility = 0xF900 <= ord(word) <= 0xFAFF
    return code, not in_big5(word), compatibility, not 0x4E00 <= ord(word) <= 0x9FFF, ord(word)


def select(groups, sources, rows, known):
    """rows: code, word, basescore of the present table, sorted by _id. known: the characters of the language model.
    Return the selected rows (code, word, source) and the pairs with a reason (group, code, word, reason)."""
    present = {(code, word) for code, word, _ in rows}
    codes = {code for code, _, _ in rows}
    lists = [(lambda word: True, first_candidates(rows)),
             (in_big5, first_candidates([row for row in rows if in_big5(row[1])]))]
    places = {name: set(pairs) for name, pairs in sources.items()}
    selected, others = {}, []
    for group, pairs in groups.items():
        for code, word in pairs:
            if (code, word) in present:
                raise SystemExit(f'the table already has {code} {word}')
            source = next((name for name, found in places.items() if (code, word) in found), None)
            if not re.fullmatch('[a-z]{1,5}', code):
                reason = PUNCTUATION
            elif not source:
                reason = NO_LICENSE
            elif changes_preview(code, word, lists):
                reason = PREVIEW
            elif code in codes and word in known:
                reason = SENTENCE
            else:
                selected[code, word] = source
                continue
            others.append((group, code, word, reason))
    # The symbols keep the order of their source. The other rows are sorted by code, and then the common characters come first.
    symbols = [pair for pair in dict.fromkeys(next(iter(sources.values()))) if pair in selected and pair[0][0] == 'z']
    rest = sorted(selected.keys() - set(symbols), key=order)
    return [(*pair, selected[pair]) for pair in rest + symbols], others


def main():
    parser = argparse.ArgumentParser(description='Select the additional codes of the table cj.')
    parser.add_argument('--pairs', type=Path, required=True)
    parser.add_argument('--libcangjie', type=Path, required=True)
    parser.add_argument('--unihan', type=Path, required=True)
    parser.add_argument('--seed', type=Path, default=ROOT / 'installer' / 'lime.db')
    parser.add_argument('--output', type=Path, default=MORE_CODES)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    table = checked(args.libcangjie, 'libcangjie').decode('utf-8')
    with zipfile.ZipFile(io.BytesIO(checked(args.unihan, 'unihan'))) as archive:
        readings = archive.read('Unihan_DictionaryLikeData.txt').decode('utf-8')

    def core(name):
        return git('show', f'{TABLES}:data/{name}').decode('utf-8').replace('\r\n', '\n')

    # The first source that has a pair supplies it.
    sources = {
        'Cangjie3-Plus 41ff4f3 cj3.txt': cangjie3_plus(core('cangjie3-plus/cj3.txt')),
        'libcangjie 1.4.0 data/table.txt, version 3': libcangjie(table, 12),
        'libcangjie 1.4.0 data/table.txt, version 5': libcangjie(table, 13),
        'Cangjie5 c9b64e7 Cangjie5_TC.txt': cangjie5(core('cangjie5/Cangjie5_TC.txt')),
        'Unihan 18.0.0 kCangjie': unihan(readings),
    }
    with contextlib.closing(sqlite3.connect(f'{args.seed.resolve().as_uri()}?mode=ro', uri=True)) as db:
        rows = db.execute('SELECT code,word,basescore FROM cj ORDER BY _id').fetchall()
        known = set().union(*(word for word, in db.execute('SELECT DISTINCT word FROM ngram')))
    selected, others = select(read_pairs(args.pairs.read_text('utf-8-sig')), sources, rows, known)
    lines = ['\t'.join(MORE_COLUMNS), *('\t'.join(row) for row in selected)]
    args.output.write_bytes(('\n'.join(lines) + '\n').encode('utf-8-sig'))
    if args.report:
        lines = ['group\tcode\tword\treason', *('\t'.join(row) for row in others)]
        args.report.write_bytes(('\n'.join(lines) + '\n').encode('utf-8-sig'))
    print(f'selected: {len(selected)}')
    for name in sources:
        print(f'  {name}: {sum(source == name for *_, source in selected)}')
    for reason in (NO_LICENSE, PUNCTUATION, PREVIEW, SENTENCE):
        print(f'not selected, {reason}: {sum(row[3] == reason for row in others)}')


if __name__ == '__main__':
    main()
